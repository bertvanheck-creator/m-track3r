#pragma once
#include <juce_core/juce_core.h>
#include <complex>
#include "AudioToNotes.h"
#include "VisualSettings.h"

// The listening part of the Visual synth (until 0.3.223 in VisualSynth.h): it makes the numbers of one frame from the newest samples, the settings and
// the song position. No graphics: the tests and the video export run it alone.
namespace tk
{
constexpr int kVisTexW = 256, kVisTexH = 64, kVisHistRow = 8, kVisHistRows = kVisTexH - kVisHistRow;

// Everything the drawing needs for one frame
struct VisFrame
{
    VisualSettings settings;                       // with the scene that is shown now ("Change scene" moves it on)
    float time = 0, angle = 0, hue = 0, driftX = 0, driftY = 0;
    float beat = 0, bass = 0, mid = 0, treble = 0, level = 0;
    float clock = 0;                               // plain seconds, for the filters (they keep moving when the speed is 0)
    float step = 1;                                // sixtieths of a second since the frame before: the trails fade by time, not by frames
    float seed = 0;
    std::array<juce::uint8, kVisTexW * kVisTexH> audio {};   // row 0 spectrum, 1 waveform, 2 left, 3 right, 8.. earlier spectra
};

struct VisTransport
{
    bool playing = false; double beats = 0.0; float bpm = 125.0f;
    bool autoScene = true;    // false: the brain does "Change scene" itself, with a real transition
    bool sceneFade = true;    // false: a changed scene needs no trail (the brain crossfades it)
};

class VisualDriver
{
public:
    static constexpr int kSamples = 2048;

    VisualDriver() { reset(); }
    void reset()
    {
        out = VisFrame {};
        bands.fill (0.0f);
        history.fill (0);
        for (int row = 1; row < 4; ++row) std::fill_n (out.audio.begin() + row * kVisTexW, kVisTexW, (juce::uint8) 128);
        bassSlow = pulse = sinceBeat = waveGain = time = spin = hueTurned = driftX = driftY = historyDue = autoBars = transition = clock = 0.0;
        sceneStep = 0; lastScene = -1; heard = false; centring = 0.0;
    }
    const VisFrame& frame() const { return out; }
    bool kicked() const { return heard; }   // the low end jumped in the last step
    // Where the movement is (time, turn, colour turn, drift): the live "stutter" jumps back to a moment it kept
    struct Motion { double time = 0, spin = 0, hue = 0, driftX = 0, driftY = 0; };
    Motion getMotion() const { return { time, spin, hueTurned, driftX, driftY }; }
    void setMotion (const Motion& m) { time = m.time; spin = m.spin; hueTurned = m.hue; driftX = m.driftX; driftY = m.driftY; }
    // A look that does not slide or turn (or cycle its colours) by itself starts in the middle, upright and in its own colours, not where an earlier look
    // left off (0.3.268)
    void settle (const VisualSettings& s)
    {
        if (s.get (vpDriftX) == 0.0f) driftX = 0.0;
        if (s.get (vpDriftY) == 0.0f) driftY = 0.0;
        if (s.get (vpSpin) == 0.0f) spin = 0.0;
        if (s.get (vpHueCycle) == 0.0f) hueTurned = 0.0;
    }
    // Glides back to the middle and upright; `turnedBy` (radians) is a fixed angle that was just taken off the look: it glides away too
    void centre (double turnedBy = 0.0) { spin += turnedBy; centring = 1.6; }
    bool isCentred() const { return std::abs (wrapped (spin, juce::MathConstants<double>::twoPi)) < 1.0e-3 && std::abs (wrapped (driftX, 2.0)) < 1.0e-3 && std::abs (wrapped (driftY, 2.0)) < 1.0e-3; }
    int shownScene() const { return out.settings.choice (vpScene); }
    void restartSceneChange() { autoBars = 0.0; sceneStep = 0; }

    // `l` / `r`: the newest kSamples samples of the output, `dt`: seconds since the last call
    void advance (const VisualSettings& s, const float* l, const float* r, double sampleRate, float dt, const VisTransport& tr)
    {
        dt = juce::jlimit (0.0f, 0.25f, dt);
        const float react = s.get (vpReact), smooth = s.get (vpSmooth);

        // ---- the spectrum, in 256 bands from 30 Hz to 16 kHz (each a fixed part of an octave)
        std::vector<std::complex<float>> a ((size_t) kSamples);
        double power = 0.0;
        for (int i = 0; i < kSamples; ++i)
        {
            float m = (l[i] + r[i]) * 0.5f;
            if (! std::isfinite (m)) m = 0.0f;
            power += (double) m * m;
            const float window = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) (kSamples - 1));
            a[(size_t) i] = { m * window, 0.0f };
        }
        a2nFft (a);
        std::array<float, kSamples / 2> mag {};
        for (int i = 0; i < kSamples / 2; ++i) mag[(size_t) i] = std::abs (a[(size_t) i]) * 4.0f / (float) kSamples;   // a full-scale sine reads 1

        const double binHz = juce::jmax (8000.0, sampleRate) / (double) kSamples;
        const float up = 1.0f - std::exp (-dt / (0.004f + smooth * 0.06f)), down = 1.0f - std::exp (-dt / (0.03f + smooth * 0.4f));
        float sums[3] = {}; int counts[3] = {};
        for (int b = 0; b < kVisTexW; ++b)
        {
            const double f0 = bandHz (b), f1 = bandHz (b + 1);
            const double p0 = f0 / binHz, p1 = f1 / binHz;
            float m = 0.0f;
            if (p1 - p0 < 1.0)   // narrower than one bin (the low bands): between the two bins round it
            {
                const double mid = (p0 + p1) * 0.5;
                const int i = juce::jlimit (0, kSamples / 2 - 2, (int) mid);
                const float t = (float) (mid - i);
                m = mag[(size_t) i] * (1.0f - t) + mag[(size_t) i + 1] * t;
            }
            else
                for (int i = juce::jlimit (0, kSamples / 2 - 1, (int) p0); i < juce::jmin (kSamples / 2, (int) std::ceil (p1)); ++i) m = juce::jmax (m, mag[(size_t) i]);
            const float tilt = (float) juce::jlimit (-4.0, 15.0, 3.0 * std::log2 (f0 / 250.0));   // music has less energy up high: lift it, so the whole width moves
            const float db = 20.0f * std::log10 (m + 1.0e-7f) + tilt;
            const float v = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 54.0f * react);
            float& held = bands[(size_t) b];
            held += (v - held) * (v > held ? up : down);
            out.audio[(size_t) b] = byteOf (held);
            const int group = f0 < 150.0 ? 0 : f0 < 2000.0 ? 1 : 2;
            sums[group] += held; ++counts[group];
        }
        out.bass   = counts[0] > 0 ? sums[0] / (float) counts[0] : 0.0f;
        out.mid    = counts[1] > 0 ? sums[1] / (float) counts[1] : 0.0f;
        out.treble = counts[2] > 0 ? sums[2] / (float) counts[2] : 0.0f;
        out.level  = juce::jlimit (0.0f, 1.0f, (float) std::sqrt (power / kSamples) * 2.0f * react);

        // ---- the waveform: from a rising zero crossing, so that a steady note stands still
        constexpr int kShown = 1024;
        int start = kSamples - kShown;
        for (int i = kSamples - kShown; i > kSamples - kShown - 768; --i)
            if (l[i - 1] + r[i - 1] < 0.0f && l[i] + r[i] >= 0.0f) { start = i; break; }
        float peak = 0.0f;
        for (int i = start; i < start + kShown; ++i) peak = juce::jmax (peak, std::abs (l[i]), std::abs (r[i]));
        if (! std::isfinite (peak)) peak = 0.0f;
        waveGain = juce::jmax ((double) peak, waveGain * std::exp (-dt / 1.5));
        const float gain = 0.85f / (float) juce::jmax (0.08, waveGain) * juce::jmin (1.5f, react);
        for (int i = 0; i < kVisTexW; ++i)
        {
            float sl = 0.0f, sr = 0.0f;
            for (int k = 0; k < kShown / kVisTexW; ++k) { const int at = start + i * (kShown / kVisTexW) + k; sl += l[at]; sr += r[at]; }
            sl *= gain * (float) kVisTexW / (float) kShown; sr *= gain * (float) kVisTexW / (float) kShown;
            out.audio[(size_t) (kVisTexW + i)]     = byteOf ((sl + sr) * 0.25f + 0.5f);
            out.audio[(size_t) (kVisTexW * 2 + i)] = byteOf (sl * 0.5f + 0.5f);
            out.audio[(size_t) (kVisTexW * 3 + i)] = byteOf (sr * 0.5f + 0.5f);
        }

        // ---- the beat: from the song position, or from jumps in the low end
        float low = 0.0f;
        for (int i = (int) (30.0 / binHz); i <= (int) (150.0 / binHz) && i < kSamples / 2; ++i) low += mag[(size_t) i] * mag[(size_t) i];
        low = std::sqrt (low);
        sinceBeat += dt;
        heard = low > bassSlow * 1.35 + 0.015 && sinceBeat > 0.22;
        if (heard) { pulse = 1.0; sinceBeat = 0.0; }
        else pulse *= std::exp (-dt / 0.14);
        bassSlow += (low - bassSlow) * (1.0 - std::exp (-dt / 0.35));
        const float bpm = juce::jlimit (20.0f, 999.0f, tr.bpm);
        const bool fromSong = tr.playing && s.choice (vpBeatSync) == 1;
        if (fromSong)
        {
            const double phase = tr.beats - std::floor (tr.beats);
            out.beat = (float) std::exp (-phase * 60.0 / bpm / 0.14);
        }
        else out.beat = (float) pulse * juce::jmin (1.0f, react);

        // ---- the scene (and "Change scene")
        const int chosen = s.choice (vpScene);
        if (chosen != lastScene) { restartSceneChange(); }
        static constexpr int everyBars[] = { 0, 4, 8, 16, 32 };
        const int every = tr.autoScene ? everyBars[juce::jlimit (0, 4, s.choice (vpAuto))] : 0;
        if (every > 0)
        {
            autoBars += dt * bpm / 240.0;
            while (autoBars >= every) { autoBars -= every; ++sceneStep; transition = 1.0; }
        }
        else { autoBars = 0.0; sceneStep = 0; }
        if (lastScene >= 0 && chosen != lastScene && tr.sceneFade) transition = 1.0;
        lastScene = chosen;
        out.settings = s;
        out.settings.set (vpScene, (float) (chosen == kVisCameraScene ? chosen : (chosen + sceneStep) % kNumVisDrawnScenes));
        // a change of scene fades over: the old picture stays behind as a trail for a moment
        transition *= std::exp (-dt / 0.35);
        if (transition > 0.02) out.settings.set (vpTrails, juce::jmax (s.get (vpTrails), (float) transition * 0.9f));

        // ---- movement
        const double speed = s.get (vpSpeed) * (fromSong ? bpm / 120.0 : 1.0);
        time = std::fmod (time + dt * speed, 3600.0);
        spin = std::fmod (spin + dt * s.get (vpSpin) * 1.5, juce::MathConstants<double>::twoPi);
        hueTurned = std::fmod (hueTurned + dt * s.get (vpHueCycle) * 0.25, 1.0);
        driftX = std::fmod (driftX + dt * s.get (vpDriftX) * 0.3, 2.0);
        driftY = std::fmod (driftY + dt * s.get (vpDriftY) * 0.3, 2.0);
        if (centring > 0.0)
        {
            centring -= dt;
            const double keep = centring <= 0.0 ? 0.0 : std::exp (-dt / 0.2);
            spin = wrapped (spin, juce::MathConstants<double>::twoPi) * keep;
            driftX = wrapped (driftX, 2.0) * keep; driftY = wrapped (driftY, 2.0) * keep;   // (the picture repeats every 2: the nearest middle)
        }
        clock = std::fmod (clock + dt, 600.0);
        out.clock = (float) clock;
        out.time = (float) time;
        out.angle = juce::degreesToRadians (s.get (vpRotate)) + (float) spin;
        out.hue = s.get (vpHue) + (float) hueTurned;
        out.driftX = (float) driftX; out.driftY = (float) driftY;
        out.step = dt * 60.0f;
        out.seed = (float) random.nextInt (997);

        // ---- the earlier spectra: a new row about twenty times a second (slower or faster with the speed)
        historyDue += dt * 20.0 * s.get (vpSpeed);
        for (int n = 0; historyDue >= 1.0 && n < 4; ++n)
        {
            historyDue -= 1.0;
            std::memmove (history.data() + kVisTexW, history.data(), (size_t) (kVisTexW * (kVisHistRows - 1)));
            std::memcpy (history.data(), out.audio.data(), (size_t) kVisTexW);
        }
        historyDue = std::fmod (historyDue, 1.0);
        std::memcpy (out.audio.data() + kVisTexW * kVisHistRow, history.data(), history.size());
    }

    static double bandHz (int b) { return 30.0 * std::pow (16000.0 / 30.0, (double) b / (double) kVisTexW); }

private:
    static double wrapped (double v, double period) { return v - period * std::round (v / period); }
    static juce::uint8 byteOf (float v) { return (juce::uint8) juce::jlimit (0, 255, juce::roundToInt (v * 255.0f)); }

    VisFrame out;
    std::array<float, kVisTexW> bands {};
    std::array<juce::uint8, (size_t) (kVisTexW * kVisHistRows)> history {};
    double bassSlow = 0, pulse = 0, sinceBeat = 0, waveGain = 0, time = 0, spin = 0, hueTurned = 0, driftX = 0, driftY = 0, historyDue = 0, autoBars = 0, transition = 0, clock = 0, centring = 0;
    int sceneStep = 0, lastScene = -1;
    bool heard = false;
    juce::Random random { 7 };
};
} // namespace tk
