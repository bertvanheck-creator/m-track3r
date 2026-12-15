#include "KeyPressure.h"
#include <algorithm>
#include <deque>
#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <setupapi.h>
 #include <hidsdi.h>
 #pragma comment (lib, "setupapi.lib")
 #pragma comment (lib, "hid.lib")
#endif

namespace tk
{
KeySpot keySpotOfCode (int code)
{
   #if JUCE_WINDOWS
    if (code <= 32 || code > 0xFFFF) return {};
    const SHORT vk = VkKeyScanW ((WCHAR) juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) code));
    if (vk == -1) return {};
    return keySpotOfScan ((int) MapVirtualKeyW ((UINT) (vk & 0xFF), MAPVK_VK_TO_VSC));
   #else
    juce::ignoreUnused (code);
    return {};
   #endif
}

KeyPressureReader::KeyPressureReader() : juce::Thread ("Key pressure") {}
KeyPressureReader::~KeyPressureReader() { stop(); }
void KeyPressureReader::stop() { signalThreadShouldExit(); notify(); stopThread (3000); present = false; perSecond = 0; for (auto& d : depth) d = 0; }

void KeyPressureReader::start()
{
   #if JUCE_WINDOWS
    if (! isThreadRunning()) startThread (juce::Thread::Priority::high);
   #endif
}

void KeyPressureReader::follow (int asker, const std::vector<KeySpot>& keys)
{
    {
        const juce::ScopedLock sl (lock);
        auto& mine = asked[juce::jlimit (0, 1, asker)];
        if (mine == keys) return;
        mine = keys;
        std::vector<KeySpot> all;
        for (auto& a : asked) for (auto& k : a) if (k.ok() && std::find (all.begin(), all.end(), k) == all.end()) all.push_back (k);
        if (! faked) for (auto& k : all) if (std::find (wanted.begin(), wanted.end(), k) == wanted.end()) depth[index (k)] = 0;   // (what was read of it the last time is old)
        wanted = all;
    }
    notify();
}

int KeyPressureReader::strike (KeySpot s)
{
    if (faked) return testStrike;
    if (! s.ok() || ! present.load()) return -1;
    { const juce::ScopedLock sl (lock); hit = {}; hit.on = true; hit.spot = s; }
    hitDone.reset(); notify();
    hitDone.wait (14.0);
    const juce::ScopedLock sl (lock);
    hit.on = false;
    return hit.speed < 0.0f ? -1 : keyStrikeVelocity (hit.speed);
}

// (the thread) A depth came in: the key that was just hit is timed over the next look of the keyboard, 3 ms later
void KeyPressureReader::measured (KeySpot k, int d)
{
    depth[index (k)].store (d, std::memory_order_relaxed);
    const juce::ScopedLock sl (lock);
    if (testLog && testLooks.size() < 400000) testLooks.push_back ({ juce::Time::getMillisecondCounterHiRes(), k.row, k.col, d });
    if (! hit.on || ! (hit.spot == k) || hit.speed >= 0.0f) return;
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (hit.first < 0)
    {
        if (d <= 0) return;                                                  // (an answer from before it went down)
        hit.first = hit.last = d; hit.firstMs = now;
        if (d >= 235) hit.speed = 1400.0f;                                   // home already
    }
    else
    {
        if (d != hit.last) { ++hit.looks; hit.last = d; }                    // another look: 3 ms further
        const int way = d - hit.first; const bool late = now - hit.firstMs > 6.5;
        if (way < -2) hit.speed = 300.0f;                                    // on its way up again: a short tap
        else if (d >= 235 && hit.looks == 1) hit.speed = (float) juce::jmax (way, hit.first - 60) / kKeyUnits / 0.003f;   // it came home in between: at least as fast as it had been
        else if (way >= 12 || (late && way > 2)) hit.speed = (float) way / kKeyUnits / (0.003f * (float) juce::jmax (1, hit.looks));
        else if (late) hit.speed = 10.0f;                                    // it hardly moves
    }
    if (hit.speed >= 0.0f) hitDone.signal();
}

#if JUCE_WINDOWS
struct KeyPressureReader::Port   // the raw HID interface (usage page FF60, usage 61), with reads and writes that can time out
{
    HANDLE h = INVALID_HANDLE_VALUE, er = CreateEventW (nullptr, TRUE, FALSE, nullptr), ew = CreateEventW (nullptr, TRUE, FALSE, nullptr);
    ~Port() { close(); CloseHandle (er); CloseHandle (ew); }
    void close() { if (h != INVALID_HANDLE_VALUE) CloseHandle (h); h = INVALID_HANDLE_VALUE; }
    bool open()
    {
        close();
        GUID g; HidD_GetHidGuid (&g);
        auto set = SetupDiGetClassDevsW (&g, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
        if (set == INVALID_HANDLE_VALUE) return false;
        SP_DEVICE_INTERFACE_DATA d {}; d.cbSize = sizeof (d);
        for (DWORD i = 0; h == INVALID_HANDLE_VALUE && SetupDiEnumDeviceInterfaces (set, nullptr, &g, i, &d); ++i)
        {
            DWORD need = 0; SetupDiGetDeviceInterfaceDetailW (set, &d, nullptr, 0, &need, nullptr);
            if (need < sizeof (SP_DEVICE_INTERFACE_DETAIL_DATA_W)) continue;
            std::vector<char> mem (need); auto* det = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*> (mem.data()); det->cbSize = sizeof (SP_DEVICE_INTERFACE_DETAIL_DATA_W);
            if (! SetupDiGetDeviceInterfaceDetailW (set, &d, det, need, nullptr, nullptr)) continue;
            if (! juce::String (det->DevicePath).containsIgnoreCase ("vid_3434&pid_0ea1")) continue;   // (the model that was measured: others can have their keys in other places)
            auto q = CreateFileW (det->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
            if (q == INVALID_HANDLE_VALUE) continue;
            PHIDP_PREPARSED_DATA pre = nullptr; HIDP_CAPS caps {};
            if (HidD_GetPreparsedData (q, &pre)) { HidP_GetCaps (pre, &caps); HidD_FreePreparsedData (pre); }
            CloseHandle (q);
            if (caps.UsagePage != 0xFF60 || caps.Usage != 0x61 || caps.InputReportByteLength != 33 || caps.OutputReportByteLength != 33) continue;
            h = CreateFileW (det->DevicePath, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        }
        SetupDiDestroyDeviceInfoList (set);
        return h != INVALID_HANDLE_VALUE;
    }
    // 1 = done, 0 = nothing within the time, -1 = the keyboard is gone
    int transfer (bool write, unsigned char* b, DWORD ms)
    {
        OVERLAPPED o {}; o.hEvent = write ? ew : er; ResetEvent (o.hEvent); DWORD n = 0;
        if (! (write ? WriteFile (h, b, 33, nullptr, &o) : ReadFile (h, b, 33, nullptr, &o)) && GetLastError() != ERROR_IO_PENDING) return -1;
        if (WaitForSingleObject (o.hEvent, ms) != WAIT_OBJECT_0) { CancelIoEx (h, &o); return GetOverlappedResult (h, &o, &n, TRUE) && n == 33 ? 1 : 0; }   // (always waited for: the buffer is ours)
        return GetOverlappedResult (h, &o, &n, TRUE) && n == 33 ? 1 : -1;
    }
    bool ask (KeySpot s) { unsigned char b[33] {}; b[1] = 0xA9; b[2] = 0x30; b[3] = (unsigned char) s.row; b[4] = (unsigned char) s.col; return transfer (true, b, 200) == 1; }   // the only thing that is ever sent
};

void KeyPressureReader::run()
{
    Port port; std::deque<KeySpot> out; size_t next = 0; int count = 0, silent = 0; auto second = juce::Time::getMillisecondCounter();
    while (! threadShouldExit())
    {
        if (! present.load()) { if (! port.open()) { wait (2000); continue; } present = true; out.clear(); silent = 0; }   // (plugged in later: found within two seconds)
        std::vector<KeySpot> keys;
        { const juce::ScopedLock sl (lock); if (hit.on && hit.speed < 0.0f) keys = { hit.spot }; else keys = wanted; }
        if (const auto now = juce::Time::getMillisecondCounter(); now - second >= 1000) { perSecond = (int) ((juce::int64) count * 1000 / (now - second)); count = 0; second = now; }
        if (keys.empty() && out.empty()) { wait (250); continue; }
        bool ok = true;
        while (ok && ! keys.empty() && out.size() < 4) { const auto k = keys[next++ % keys.size()]; ok = port.ask (k); out.push_back (k); }
        unsigned char b[33] {};
        const int got = ok ? port.transfer (false, b, 60) : -1;
        if (got < 0 || (got == 0 && ++silent > 20)) { port.close(); present = false; perSecond = 0; for (auto& d : depth) d = 0; wait (500); continue; }   // pulled out, or it does not answer
        if (got == 0) { out.clear(); continue; }
        if (b[1] != 0xA9 || b[2] != 0x30 || b[3] != 0) continue;             // (the answer to another program: the Keychron page in a browser, say)
        const KeySpot k { b[4], b[5] };
        if (std::find (out.begin(), out.end(), k) == out.end()) continue;
        while (! (out.front() == k)) out.pop_front();
        out.pop_front(); silent = 0; ++count;
        measured (k, b[7]);
    }
}
#else
struct KeyPressureReader::Port {};
void KeyPressureReader::run() {}   // (Windows only for now)
#endif
}
