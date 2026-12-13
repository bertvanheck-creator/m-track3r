#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include <algorithm>
#include <atomic>
#include <map>
#include <vector>
#if JUCE_WINDOWS
 #pragma comment (lib, "winmm.lib")
 extern "C" __declspec (dllimport) unsigned int __stdcall timeBeginPeriod (unsigned int);   // (declared here: <windows.h> defines a macro called small)
 extern "C" __declspec (dllimport) unsigned int __stdcall timeEndPeriod (unsigned int);
#endif

namespace tk
{
// MIDI output to hardware (ext.Hardware instruments). The audio thread (or the screen) only queues a message with the wall-clock
// time at which it must leave; a thread of its own opens the ports by name, keeps the messages in time order and sends each one on
// time (1 ms timer resolution, the last millisecond waited for by spinning). Nothing here blocks the audio thread.
struct HwEvent
{
    double wall = 0.0;              // juce::Time::getMillisecondCounterHiRes() at which to send (in the past = at once)
    juce::uint8 b[3] {};
    juce::uint8 len = 0;
    char port[60] {};
};

class HardwareMidi : private juce::Thread
{
public:
    HardwareMidi() : juce::Thread ("MIDI out") { startThread (juce::Thread::Priority::highest); }
    ~HardwareMidi() override { stopThread (2000); }

    // Queues a message (len 1..3 bytes) for the port with this name. Safe from any thread.
    void send (const juce::String& port, int a, int b, int c, int len, double wall)
    {
        if (port.isEmpty() || len < 1 || len > 3) return;
        HwEvent e;
        e.wall = wall; e.b[0] = (juce::uint8) a; e.b[1] = (juce::uint8) b; e.b[2] = (juce::uint8) c; e.len = (juce::uint8) len;
        port.copyToUTF8 (e.port, sizeof (e.port));
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            if (count < kCap) { ring[(head + count) % kCap] = e; ++count; }
        }
        wake.signal();
    }
    void noteOn (const juce::String& port, int ch, int note, int vel, double wall) { send (port, 0x90 | ((ch - 1) & 15), note & 127, vel & 127, 3, wall); }
    void noteOff (const juce::String& port, int ch, int note, double wall) { send (port, 0x80 | ((ch - 1) & 15), note & 127, 0, 3, wall); }
    void cc (const juce::String& port, int ch, int num, int val, double wall) { send (port, 0xB0 | ((ch - 1) & 15), num & 127, val & 127, 3, wall); }

    // The ports the computer has right now (names), and whether one of them is there.
    static juce::StringArray availablePorts()
    {
        juce::StringArray s;
        for (auto& d : juce::MidiOutput::getAvailableDevices()) s.addIfNotAlreadyThere (d.name);
        return s;
    }
    // Close every port and open them again when next needed (a device was plugged in, or another program let go of it).
    void reconnect() { reopen = true; wake.signal(); }
    // When did a message last leave (hi-res ms): the activity light.
    double lastSent() const { return lastSend.load(); }
    // 1 = open, 0 = not opened yet / not found
    bool isOpen (const juce::String& name) const { const juce::ScopedLock sl (statusLock); auto it = opened.find (name); return it != opened.end() && it->second; }
    // For the self-test: messages for a port named "(test...)" are collected here instead of being sent.
    std::vector<HwEvent> takeCaptured() { const juce::ScopedLock sl (statusLock); auto v = std::move (captured); captured.clear(); return v; }

private:
    static constexpr int kCap = 8192;

    void run() override
    {
#if JUCE_WINDOWS
        timeBeginPeriod (1);
#endif
        std::vector<HwEvent> pending;
        while (! threadShouldExit())
        {
            {
                const juce::SpinLock::ScopedLockType sl (lock);
                while (count > 0) { pending.push_back (ring[head]); head = (head + 1) % kCap; --count; }
            }
            if (reopen.exchange (false)) { ports.clear(); retryAt.clear(); const juce::ScopedLock sl (statusLock); opened.clear(); }
            double now = juce::Time::getMillisecondCounterHiRes();
            if (! pending.empty())
            {
                std::stable_sort (pending.begin(), pending.end(), [] (const HwEvent& a, const HwEvent& b) { return a.wall < b.wall; });
                size_t k = 0;
                while (k < pending.size() && pending[k].wall <= now + 0.3) { out (pending[k], now); ++k; }
                if (k > 0) pending.erase (pending.begin(), pending.begin() + (std::ptrdiff_t) k);
            }
            double until = 8.0;
            if (! pending.empty()) until = juce::jlimit (0.0, 8.0, pending.front().wall - now);
            if (until > 1.6) wake.wait ((int) (until - 1.0));
            else if (until > 0.05) juce::Thread::yield();   // the last millisecond: spin, so the message leaves on time
            else if (pending.empty()) wake.wait (1);
        }
#if JUCE_WINDOWS
        timeEndPeriod (1);
#endif
        ports.clear();
    }

    void out (const HwEvent& e, double now)
    {
        const auto name = juce::String::fromUTF8 (e.port);
        if (name.startsWith ("(test")) { const juce::ScopedLock sl (statusLock); captured.push_back (e); lastSend = now; return; }
        auto it = ports.find (name);
        if (it == ports.end())
        {
            auto ra = retryAt.find (name);
            if (ra != retryAt.end() && now < ra->second) return;   // not there: look again in two seconds, not on every message
            std::unique_ptr<juce::MidiOutput> mo;
            for (auto& d : juce::MidiOutput::getAvailableDevices())
                if (d.name == name) { mo = juce::MidiOutput::openDevice (d.identifier); break; }
            if (mo == nullptr) { retryAt[name] = now + 2000.0; const juce::ScopedLock sl (statusLock); opened[name] = false; return; }
            { const juce::ScopedLock sl (statusLock); opened[name] = true; }
            it = ports.emplace (name, std::move (mo)).first;
        }
        it->second->sendMessageNow (juce::MidiMessage (e.b, (int) e.len, 0.0));
        lastSend = now;
    }

    juce::SpinLock lock;
    std::vector<HwEvent> ring = std::vector<HwEvent> ((size_t) kCap);
    int head = 0, count = 0;
    juce::WaitableEvent wake;
    std::atomic<bool> reopen { false };
    std::atomic<double> lastSend { 0.0 };
    std::map<juce::String, std::unique_ptr<juce::MidiOutput>> ports;   // (only touched by the thread)
    std::map<juce::String, double> retryAt;
    mutable juce::CriticalSection statusLock;
    std::map<juce::String, bool> opened;
    std::vector<HwEvent> captured;
};
}
