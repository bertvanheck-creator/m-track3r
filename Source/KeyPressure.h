#pragma once
// Key pressure of a Hall-effect computer keyboard (0.3.269): how deep the held note keys are, read over the raw HID channel of a Keychron K10 HE on its USB cable.
// It only ever sends one request, "how deep is this key" (A9 30 row column), and only for the keys of notes that are held; nothing that changes the keyboard is in here.
// Measured with the keyboard's own firmware (v1.0.0): some 1000 answers a second with four requests on their way; the keyboard itself looks at a key every 3 ms.
// Here: the arithmetic (no sound, no window) and the thread. The Windows part is in KeyPressure.cpp. What the app does with it: MainComponent::keyPressureTick.
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace tk
{
struct KeySpot   // the place of a key in the keyboard
{
    int row = -1, col = -1;
    bool ok() const { return row >= 0 && col >= 0; }
    bool operator== (const KeySpot& o) const { return row == o.row && col == o.col; }
};

// From the scan code of a key (its place, whatever letter is on it). K10 HE ISO, from Keychron's own layout file.
inline KeySpot keySpotOfScan (int scan)
{
    if (scan >= 0x02 && scan <= 0x0D) return { 1, scan - 0x01 };   // 1 .. =
    if (scan >= 0x10 && scan <= 0x1B) return { 2, scan - 0x0F };   // Q .. ]
    if (scan >= 0x1E && scan <= 0x28) return { 3, scan - 0x1D };   // A .. '
    if (scan == 0x2B) return { 3, 12 };
    if (scan == 0x56) return { 4, 1 };                              // the ISO key beside the left Shift
    if (scan >= 0x2C && scan <= 0x35) return { 4, scan - 0x2A };   // Z .. /
    return {};
}
KeySpot keySpotOfCode (int juceKeyCode);   // (asks Windows where the letter is; nothing on other systems)

constexpr float kKeyUnits = 60.0f;       // the keyboard counts 60 steps in a millimetre, 0 .. 245
constexpr float kKeyFullMm = 3.8f;       // full pressure: a key that is pushed home reads 3.9 to 4.1

// Depth to 0 .. 1: nothing above `startMm`, everything at 3.8 mm
inline float keyDepthNorm (int travel, float startMm)
{
    const float from = juce::jlimit (0.5f, 3.4f, startMm) * kKeyUnits;
    return juce::jlimit (0.0f, 1.0f, ((float) travel - from) / (kKeyFullMm * kKeyUnits - from));
}
inline float keyCurve (float x, float curve) { return std::pow (juce::jlimit (0.0f, 1.0f, x), juce::jlimit (0.3f, 4.0f, curve)); }   // (1 = straight)

// One held key. The strike itself always goes to the bottom, so taking its depth as pressure would put every note that is simply played at the maximum. Mode 1 waits until the
// key has come to rest after the strike (or is let up a little) and counts from the highest point it was let up to since: playing leaves the sound alone, pushing after the strike
// moves it. Mode 2 is the depth as it is.
struct KeyTouch
{
    int code = 0, track = 0, note = 0;
    KeySpot spot;
    float value = 0.0f;          // the pressure now (0 .. 1)
    float told = -1.0f; double toldMs = 0.0;   // (the app: what went out last, and when it last changed)
    bool struck = false;         // the strike is over

    float feed (int travel, double ms, int mode, float startMm, float curve)
    {
        if (travel <= 0) { if (top > 0) value = 0.0f; return value; }   // (not read yet, or let go)
        if (top == 0) { mark = travel; markMs = ms; low = 1.0f; }
        top = juce::jmax (top, travel);
        const float x = keyDepthNorm (travel, startMm);
        if (mode == 2) return value = keyCurve (x, curve);
        if (! struck)
        {
            if (travel - mark >= 12) { mark = travel; markMs = ms; }              // still on its way: faster than 5 mm a second
            if (travel < top - 6 || ms - markMs > 40.0) struck = true;
            low = x;
            return value = 0.0f;
        }
        low = juce::jmin (low, x);
        const float p = (x - low) / juce::jmax (0.35f, 1.0f - low);               // (let up a third of the way is enough for the whole range)
        return value = keyCurve ((p - 0.04f) / 0.96f, curve);                     // (a still finger is not quite still)
    }

private:
    int top = 0, mark = 0; double markMs = 0.0; float low = 1.0f;
};

// How fast the key went down (mm a second) to a velocity 1 .. 127. Measured while somebody played: soft notes 55 to 120 mm/s, ordinary ones 90 to 250, a hit 800 and up (the whole way
// within one look of the keyboard), a key that is laid down 15 to 45.
inline int keyStrikeVelocity (float mmPerSec)
{
    static constexpr double at[][2] = { { 15.0, 20.0 }, { 70.0, 48.0 }, { 150.0, 80.0 }, { 300.0, 105.0 }, { 700.0, 127.0 } };
    const double v = juce::jlimit (15.0, 700.0, (double) mmPerSec);
    for (int i = 0; i < 4; ++i)
        if (v <= at[i + 1][0]) return juce::roundToInt (at[i][1] + (at[i + 1][1] - at[i][1]) * std::log (v / at[i][0]) / std::log (at[i + 1][0] / at[i][0]));
    return 127;
}

class KeyPressureReader : private juce::Thread
{
public:
    KeyPressureReader();
    ~KeyPressureReader() override;
    void start();
    void stop();
    bool running() const { return isThreadRunning() || faked; }
    bool connected() const { return present.load() || faked; }
    int rate() const { return perSecond.load(); }                  // answers in the last second

    // Message thread: the keys to follow. Two askers (0 the notes that are held, 1 the meter of the settings). No keys: the keyboard is left alone.
    void follow (int asker, const std::vector<KeySpot>& keys);
    int travel (KeySpot s) const { return s.ok() ? depth[index (s)].load (std::memory_order_relaxed) : 0; }
    // A key that went down just now: how hard it was hit, 1 .. 127; -1 = not known. Waits for two looks of the keyboard, some 4 to 8 ms, at most 14.
    int strike (KeySpot);

    static constexpr const char* model = "Keychron K10 HE (ISO)";
    void testDepth (KeySpot s, int t) { faked = true; depth[index (s)] = t; }   // (the self-test: no keyboard)
    int testStrike = -1;
    struct Look { double ms; int row, col, depth; };
    std::vector<Look> testLooks; bool testLog = false;            // (dev: every answer, for --try-keypress)
    const std::vector<KeySpot>& testWanted() const { return wanted; }

private:
    struct Port;
    static size_t index (KeySpot s) { return (size_t) (juce::jlimit (0, 7, s.row) * 32 + juce::jlimit (0, 31, s.col)); }
    void run() override;
    void measured (KeySpot, int travel);

    juce::CriticalSection lock;
    std::vector<KeySpot> asked[2], wanted;
    std::array<std::atomic<int>, 256> depth {};
    std::atomic<bool> present { false };
    std::atomic<int> perSecond { 0 };
    bool faked = false;
    struct Hit { bool on = false; KeySpot spot; int first = -1, last = -1, looks = 0; double firstMs = 0.0; float speed = -1.0f; } hit;   // (under the lock)
    juce::WaitableEvent hitDone;
};
}
