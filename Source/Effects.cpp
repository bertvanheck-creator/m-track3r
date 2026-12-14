#include "Effects.h"
#include "Transport.h"
#include <cmath>
#include <complex>

namespace tk
{
using juce::MathConstants;

static const EffectDef kDefs[kNumEffects] = {
    { "-", 0, {} },
    { "Filter", 5, { { "Type", 0, 2, 0, 0, "" },
                     { "Cutoff", 20, 20000, 8000, 1000, "Hz" },
                     { "Reso", 0.5f, 12, 0.7f, 1.5f, "Q" },
                     { "Model", 0, 2, 0, 0, "" },
                     { "Drive", 0, 1, 0, 0, "" } } },
    { "Delay", 7, { { "Time", 0.0625f, 4, 0.75f, 0.75f, "beat" },
                    { "Feedback", 0, 0.95f, 0.4f, 0, "" },
                    { "Mix", 0, 1, 0.3f, 0, "" },
                    { "PingPong", 0, 1, 0, 0, "" },
                    { "Spread", 0, 1, 0, 0, "" },
                    { "Tone", 500, 20000, 20000, 4000, "Hz" },
                    { "Low cut", 20, 2000, 20, 200, "Hz" } } },
    { "Reverb", 5, { { "Size", 0, 1, 0.6f, 0, "" },
                     { "Damping", 0, 1, 0.4f, 0, "" },
                     { "Mix", 0, 1, 0.25f, 0, "" },
                     { "Width", 0, 1, 1, 0, "" },
                     { "PreDelay", 0, 200, 0, 40, "ms" } } },
    { "Chorus", 5, { { "Rate", 0.05f, 8, 0.6f, 0.8f, "Hz" },
                     { "Depth", 0, 10, 3, 0, "ms" },
                     { "Delay", 1, 30, 12, 0, "ms" },
                     { "Feedback", -0.9f, 0.9f, 0, 0, "" },
                     { "Mix", 0, 1, 0.5f, 0, "" } } },
    { "Distort", 4, { { "Drive", 0, 1, 0.5f, 0, "" },
                      { "Tone", 200, 20000, 8000, 3000, "Hz" },
                      { "Mix", 0, 1, 1, 0, "" },
                      { "Level", 0, 1.5f, 0.7f, 0, "" } } },
    { "Compress", 7, { { "Thresh", -60, 0, -18, 0, "dB" },
                       { "Ratio", 1, 20, 4, 4, ":1" },
                       { "Attack", 0.1f, 100, 10, 10, "ms" },
                       { "Release", 10, 1000, 120, 150, "ms" },
                       { "Makeup", 0, 24, 0, 0, "dB" },
                       { "Knee", 0, 24, 0, 0, "dB" },
                       { "Mix", 0, 1, 1, 0, "" } } },
    { "DividedTime", 12, { { "Loop", 0.125f, 32, 4, 2, "beat" },
                        { "Speed", 0.25f, 1, 0.5f, 0, "x" },
                        { "Ramp", 0, 1, 0, 0, "" },
                        { "Tone", 500, 20000, 20000, 4000, "Hz" },
                        { "Mix", 0, 1, 1, 0, "" },
                        { "Fade in", 0, 1, 0, 0, "" },
                        { "Fade out", 0, 1, 0, 0, "" },
                        { "Smooth", 0, 1, 0.41f, 0, "" },
                        { "Band low", 20, 20000, 20, 630, "Hz" },
                        { "Band high", 20, 20000, 20000, 630, "Hz" },
                        { "Solo", 0, 1, 0, 0, "" },
                        { "Power", 0, 1, 1, 0, "" } } },
    { "Limiter", 3, { { "Gain", 0, 24, 0, 0, "dB" },
                      { "Ceiling", -12, 0, -1, 0, "dB" },
                      { "Release", 10, 1000, 100, 150, "ms" } } },
    { "Phaser", 6, { { "Rate", 0.02f, 8, 0.4f, 0.6f, "Hz" },
                     { "Depth", 0, 1, 0.8f, 0, "" },
                     { "Centre", 100, 5000, 800, 800, "Hz" },
                     { "Feedback", -0.9f, 0.9f, 0.5f, 0, "" },
                     { "Stages", 2, 12, 6, 0, "" },
                     { "Mix", 0, 1, 0.5f, 0, "" } } },
    { "Flanger", 6, { { "Rate", 0.02f, 8, 0.25f, 0.6f, "Hz" },
                      { "Depth", 0, 1, 0.8f, 0, "" },
                      { "Delay", 0.1f, 10, 1.0f, 2, "ms" },
                      { "Feedback", -0.95f, 0.95f, 0.6f, 0, "" },
                      { "Stereo", 0, 1, 0.5f, 0, "" },
                      { "Mix", 0, 1, 0.5f, 0, "" } } },
    { "Gate", 5, { { "Thresh", -80, 0, -36, 0, "dB" },
                   { "Attack", 0.1f, 50, 1, 5, "ms" },
                   { "Hold", 0, 500, 40, 80, "ms" },
                   { "Release", 5, 1000, 120, 150, "ms" },
                   { "Range", -80, 0, -60, 0, "dB" } } },
    { "Multiband", 6, { { "Thresh", -60, 0, -24, 0, "dB" },
                        { "Ratio", 1, 20, 3, 4, ":1" },
                        { "Low", -12, 12, 0, 0, "dB" },
                        { "Mid", -12, 12, 0, 0, "dB" },
                        { "High", -12, 12, 0, 0, "dB" },
                        { "Release", 20, 800, 150, 150, "ms" } } },
    { "Convolver", 7, { { "Space", 0, 4, 1, 0, "" },
                        { "Length", 0.2f, 4, 1.6f, 1.2f, "s" },
                        { "PreDelay", 12, 200, 20, 50, "ms" },
                        { "Tone", 1000, 20000, 9000, 5000, "Hz" },
                        { "Width", 0, 1, 1, 0, "" },
                        { "Mix", 0, 1, 0.3f, 0, "" },
                        { "Own file", 0, 1, 0, 0, "" } } },
    { "Stretch", 11, { { "Stretch", 1, 100, 8, 8, "x" },
                       { "Window", 50, 1000, 250, 250, "ms" },
                       { "Pitch", -24, 24, 0, 0, "st" },
                       { "Spread", 0, 1, 0, 0, "" },
                       { "Octave", 0, 1, 0, 0, "" },
                       { "Freeze", 0, 1, 0, 0, "" },
                       { "Catch up", 1, 30, 8, 8, "s" },
                       { "Low cut", 20, 2000, 20, 200, "Hz" },
                       { "High cut", 500, 20000, 20000, 4000, "Hz" },
                       { "Width", 0, 1, 1, 0, "" },
                       { "Mix", 0, 1, 1, 0, "" } } },
    { "Spectral", 27, { { "Fundamental", -48, 12, 0, 0, "dB" },     // (the order is spectral::Param)
                        { "Harmonics", -48, 12, 0, 0, "dB" },
                        { "Noise", -48, 12, 0, 0, "dB" },
                        { "Gen amount", 0, 1, 0.3f, 0, "" },
                        { "Mix", 0, 1, 1, 0, "" },
                        { "Output", -24, 12, 0, 0, "dB" },
                        { "Odd", -48, 12, 0, 0, "dB" },
                        { "Even", -48, 12, 0, 0, "dB" },
                        { "Tilt odd", -12, 12, 0, 0, "dB/oct" },
                        { "Tilt even", -12, 12, 0, 0, "dB/oct" },
                        { "Fund dyn", -1, 1, 0, 0, "" },
                        { "Fund thr", -60, 0, -20, 0, "dB" },
                        { "Harm dyn", -1, 1, 0, 0, "" },
                        { "Harm thr", -60, 0, -20, 0, "dB" },
                        { "Noise dyn", -1, 1, 0, 0, "" },
                        { "Noise thr", -60, 0, -20, 0, "dB" },
                        { "Generator", 0, 1, 0, 0, "" },
                        { "Odd/even", -1, 1, 0, 0, "" },
                        { "Decay", 0, 1, 0.5f, 0, "" },
                        { "Sub", 0, 1, 0, 0, "" },
                        { "Fund+", 0, 1, 0, 0, "" },
                        { "Partials", 1, 32, 16, 0, "" },
                        { "Pitch from", 0, 2, 0, 0, "" },
                        { "Note", 24, 96, 40, 0, "" },
                        { "Stereo mode", 0, 1, 0, 0, "" },
                        { "Monitor", 0, 3, 0, 0, "" },
                        { "Auto gain", 0, 1, 0, 0, "" } } },
};
static_assert (spectral::kNumParams == 27 && kMaxFxParams >= spectral::kNumParams, "Spectral: its settings and spectral::Param");

const EffectDef& effectDef (int type) { return kDefs[type < 0 || type >= kNumEffects ? 0 : type]; }

void resetSlot (EffectSlot& s, int type)
{
    s.type = type == kPluginFx ? kPluginFx : juce::jlimit (0, kNumEffects - 1, type);
    s.bypass = false;
    s.side = -1; s.impulse = nullptr;
    if (s.type != kPluginFx) s.plugin = PluginRef {};
    const auto& d = effectDef (s.type);
    for (int i = 0; i < kMaxFxParams; ++i) s.p[i] = i < d.numParams ? d.params[i].def : 0.0f;
}

float normToValue (const ParamDef& d, float n)
{
    juce::NormalisableRange<float> r (d.min, d.max);
    if (d.mid > d.min && d.mid < d.max) r.setSkewForCentre (d.mid);
    return r.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, n));
}

float valueToNorm (const ParamDef& d, float v)
{
    juce::NormalisableRange<float> r (d.min, d.max);
    if (d.mid > d.min && d.mid < d.max) r.setSkewForCentre (d.mid);
    return r.convertTo0to1 (juce::jlimit (d.min, d.max, v));
}

bool isToggleParam (const ParamDef& d)
{
    const juce::String n (d.name);
    return n == "Solo" || n == "Power" || n == "Freeze" || n == "Generator" || n == "Auto gain" || n == "Own file";
}

juce::String valueText (const ParamDef& d, float v)
{
    const juce::String unit (d.unit);
    if (juce::String (d.name) == "Type") return v < 0.5f ? "Lowpass" : v < 1.5f ? "Highpass" : "Bandpass";
    if (juce::String (d.name) == "Model") return v < 0.5f ? "Clean" : v < 1.5f ? "Ladder" : "OTA";
    if (juce::String (d.name) == "Space") { static const char* n[] = { "Room", "Hall", "Plate", "Spring", "Cathedral" }; return n[juce::jlimit (0, 4, juce::roundToInt (v))]; }
    if (isToggleParam (d)) return v < 0.5f ? "Off" : "On";
    if (juce::String (d.name) == "Loop")
    {
        for (int i = 0; i < kNumHalfLoops; ++i) if (std::abs (v / halfLoopBeats (i) - 1.0f) < 0.02f) return juce::String (halfLoopName (i)) + (i < 5 ? "" : i == 5 ? " bar" : " bars");
        return juce::String (v, 2) + " beat";
    }
    if (juce::String (d.name) == "Speed") return v >= 0.995f ? juce::String ("1x") : juce::String (1.0f / juce::jmax (0.01f, v), std::abs (1.0f / v - std::round (1.0f / v)) < 0.01f ? 0 : 2) + "x slower";
    if (juce::String (d.name) == "Stretch") return juce::String (v, v < 10.0f ? 2 : 1) + " x";
    if (juce::String (d.name) == "Stages") return juce::String (juce::roundToInt (v / 2.0f) * 2);
    // Spectral (0.3.260)
    {
        const juce::String nm (d.name);
        if (nm == "Pitch from") { static const char* t[] = { "Auto", "Manual", "MIDI" }; return t[juce::jlimit (0, 2, juce::roundToInt (v))]; }
        if (nm == "Stereo mode") return v < 0.5f ? "Stereo" : "M/S";
        if (nm == "Monitor") { const int m = juce::jlimit (0, 3, juce::roundToInt (v)); return m == 0 ? juce::String ("Off") : m == 1 ? juce::String ("Wet") : juce::String::fromUTF8 (m == 2 ? "\xce\x94+" : "\xce\x94\xe2\x88\x92"); }
        if (nm == "Partials") return juce::String (juce::roundToInt (v));
        if (nm == "Note") { static const char* t[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; const int k = juce::roundToInt (v); return juce::String (t[((k % 12) + 12) % 12]) + juce::String (k / 12 - 1); }
        if (unit == "dB" && d.min <= spectral::kOffDb && v <= spectral::kOffDb + 0.05f && (nm == "Fundamental" || nm == "Harmonics" || nm == "Noise" || nm == "Odd" || nm == "Even")) return "Off";
    }
    const int dec = (d.max - d.min) > 200 ? 0 : (d.max - d.min) > 20 ? 1 : 2;
    return juce::String (v, dec) + (unit.isEmpty() ? "" : " " + unit);
}

static const ParamDef kVol { "Volume", 0.0f, 1.5f, 0.8f, 0.6f, "" };
static const ParamDef kPan { "Pan", -1.0f, 1.0f, 0.0f, 0.0f, "" };
const ParamDef& volumeDef() { return kVol; }
const ParamDef& panDef() { return kPan; }
ParamDef tempoDef (float songBpm)
{
    const float b = juce::jlimit (1.0f, 999.0f, songBpm);
    return { "Tempo", b * 0.5f, b * 2.0f, b, b, "BPM" };   // (the middle of the range is the song's own tempo)
}

bool describeParam (const Song& s, int track, int param, ParamDef& out, juce::String& label)
{
    if (param == 0) { out = kVol; label = "Volume"; return true; }
    if (param == 1 && track >= 0) { out = kPan; label = "Pan"; return true; }
    if (param == kTempoParam && track == -1) { out = tempoDef (s.bpm); label = "Tempo (BPM)"; return true; }
    if (isMpeLane (param))
    {
        if (track < 0) return false;
        static const ParamDef kB { "MPE bend", -kMpeLaneBendRange, kMpeLaneBendRange, 0.0f, 0.0f, "st" };
        static const ParamDef kP { "MPE pressure", 0.0f, 1.0f, 0.0f, 0.0f, "" };
        static const ParamDef kS { "MPE slide", -1.0f, 1.0f, 0.0f, 0.0f, "" };
        const int kind = mpeLaneKind (param);
        out = kind == 0 ? kB : kind == 1 ? kP : kS;
        label = juce::String (kind == 0 ? "MPE pitch bend" : kind == 1 ? "MPE pressure" : "MPE slide (up / down)")
              + (s.columnsOf (track) > 1 ? " - note column " + juce::String (mpeLaneColumn (param) + 1) : juce::String());
        return true;
    }
    if (param == kWheelLane && track >= 0) { static const ParamDef kW { "Mod wheel", 0.0f, 1.0f, 0.0f, 0.0f, "" }; out = kW; label = "Mod wheel"; return true; }
    if (param < 2) return false;
    if (! isFxParamId (param)) return false;
    const int slot = fxIdSlot (param), n = fxIdIndex (param);
    const auto& fx = track < 0 ? s.masterFx[slot] : s.tracks[track].fx[slot];
    const auto& d = effectDef (fx.type);
    if (fx.type == 0 || fx.type >= kNumEffects || n >= d.numParams) return false;
    out = d.params[n];
    label = "Fx" + juce::String (slot + 1) + " " + d.name + " - " + out.name;
    return true;
}

//==============================================================================
// Convolution reverb: the dry input (mono) is convolved with a stereo impulse response of a space that is made here (no files needed). It works in
// blocks of 512 samples (uniformly partitioned, overlap-save); that block time is part of the pre-delay (which is at least 12 ms), so nothing is late.
struct ConvState
{
    static constexpr int B = 512, N = 1024, H = N / 2 + 1;
    using Cx = std::complex<float>;
    double sr = 44100.0;
    // the impulse response that plays, cut into blocks, and the memory of the input that goes with it
    struct IrSet { std::vector<Cx> ir[2], fdl; int parts = 0; };
    int space = -1, lenStep = -1, pos = 0, head = 0, sinceBuild = 1 << 30;
    juce::int64 fileId = 0;
    std::unique_ptr<IrSet> now = std::make_unique<IrSet>(), next = std::make_unique<IrSet>();
    // While the app plays, a new one is made by the worker thread (0.3.264): 0 nothing to do, 1 wanted, 2 ready to take
    std::atomic<int> state { 0 };
    int wantSpace = 0, wantStep = 0;
    ImpulseRef wantFile;
    std::vector<Cx> tw;
    std::vector<float> in, prev, out[2], pre;
    int pw = 0;
    float lp[2] = { 0, 0 };

    void fft (Cx* a, bool inverse) const
    {
        for (int i = 1, j = 0; i < N; ++i)
        {
            int bit = N >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap (a[i], a[j]);
        }
        for (int len = 2; len <= N; len <<= 1)
        {
            const int step = N / len;
            for (int i = 0; i < N; i += len)
                for (int k = 0; k < len / 2; ++k)
                {
                    const Cx w = inverse ? std::conj (tw[(size_t) (k * step)]) : tw[(size_t) (k * step)];
                    const Cx u = a[i + k], t = a[i + k + len / 2];
                    const Cx v (t.real() * w.real() - t.imag() * w.imag(), t.real() * w.imag() + t.imag() * w.real());
                    a[i + k] = u + v;
                    a[i + k + len / 2] = u - v;
                }
        }
    }

    // The impulse response of a space (decaying noise with its own colour, build-up and early reflections, the same every time), or the user's own file
    void make (IrSet& o, int sp, int step, const ImpulseFile* file) const
    {
        const double secs = 0.1 * step;
        std::vector<float> h[2];
        if (file != nullptr) convImpulse (*file, secs, sr, h); else convImpulse (sp, secs, sr, h);
        const int n = juce::jmax (B, (int) h[0].size());
        const int np = (n + B - 1) / B;
        std::vector<Cx> tmp ((size_t) N);
        for (int c = 0; c < 2; ++c)
        {
            o.ir[c].assign ((size_t) np * H, Cx());
            for (int p = 0; p < np; ++p)
            {
                std::fill (tmp.begin(), tmp.end(), Cx());
                for (int i = 0; i < B && p * B + i < (int) h[c].size(); ++i) tmp[(size_t) i] = h[c][(size_t) (p * B + i)];
                fft (tmp.data(), false);
                std::copy (tmp.begin(), tmp.begin() + H, o.ir[c].begin() + (std::ptrdiff_t) p * H);
            }
        }
        o.parts = np; o.fdl.assign ((size_t) np * H, Cx());
    }
    void take()   // `next` starts to play (the same length: the sound that is ringing goes on in the new room)
    {
        if (next->parts == now->parts) std::swap (next->fdl, now->fdl); else head = 0;
        std::swap (now, next);
    }
    void want (int sp, int step, const ImpulseRef* file, bool live)
    {
        const juce::int64 id = file != nullptr && *file != nullptr ? (*file)->id : 0;
        if (state.load (std::memory_order_acquire) != 0) return;   // the worker is busy with the last wish
        if (space >= 0 && ((sp == space && step == lenStep && id == fileId) || sinceBuild <= (int) (sr * 0.25))) return;
        space = sp; lenStep = step; fileId = id; sinceBuild = 0;
        if (! live) { make (*next, sp, step, id != 0 ? file->get() : nullptr); take(); return; }
        wantSpace = sp; wantStep = step; wantFile = id != 0 ? *file : nullptr;
        state.store (1, std::memory_order_release);
    }

    void block()
    {
        if (state.load (std::memory_order_acquire) == 2) { take(); state.store (0, std::memory_order_release); }
        const int parts = now->parts;
        if (parts == 0) { prev = in; for (auto& o : out) std::fill (o.begin(), o.end(), 0.0f); return; }   // (the first one is still being made)
        auto& fdl = now->fdl; auto& ir = now->ir;
        std::vector<Cx>& a = work;
        for (int i = 0; i < B; ++i) { a[(size_t) i] = prev[(size_t) i]; a[(size_t) (B + i)] = in[(size_t) i]; }
        fft (a.data(), false);
        head = head == 0 ? parts - 1 : head - 1;
        std::copy (a.begin(), a.begin() + H, fdl.begin() + (std::ptrdiff_t) head * H);
        prev = in;
        float yr[2][H] = {}, yi[2][H] = {};
        for (int p = 0; p < parts; ++p)
        {
            const int s = (head + p) % parts;
            const Cx* x = fdl.data() + (std::ptrdiff_t) s * H;
            for (int c = 0; c < 2; ++c)
            {
                const Cx* h = ir[c].data() + (std::ptrdiff_t) p * H;
                for (int k = 0; k < H; ++k)
                {
                    yr[c][k] += x[k].real() * h[k].real() - x[k].imag() * h[k].imag();
                    yi[c][k] += x[k].real() * h[k].imag() + x[k].imag() * h[k].real();
                }
            }
        }
        // both sides through one inverse transform: left in the real part, right in the imaginary part
        for (int k = 0; k < H; ++k) a[(size_t) k] = Cx (yr[0][k] - yi[1][k], yi[0][k] + yr[1][k]);
        for (int k = 1; k < N / 2; ++k) a[(size_t) (N - k)] = Cx (yr[0][k] + yi[1][k], -yi[0][k] + yr[1][k]);
        fft (a.data(), true);
        for (int i = 0; i < B; ++i) { out[0][(size_t) i] = a[(size_t) (B + i)].real() / (float) N; out[1][(size_t) i] = a[(size_t) (B + i)].imag() / (float) N; }
    }
    std::vector<Cx> work;
};

void convImpulse (int sp, double secs, double sr, std::vector<float> (&h)[2])
{
    const int n = juce::jmax (ConvState::B, (int) (secs * sr));
    for (int c = 0; c < 2; ++c)
    {
        juce::Random rnd (9001 + 77 * sp + c);
        h[c].assign ((size_t) n, 0.0f);
        //                       room   hall   plate  spring cathedral
        static const double buildMs[] = { 4.0, 25.0, 1.0, 2.0, 90.0 };
        static const double hi0[] = { 7000.0, 9000.0, 14000.0, 5000.0, 6000.0 };
        static const double hi1[] = { 1800.0, 2500.0, 7000.0, 1500.0, 1200.0 };
        double z = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / sr, x = (double) i / n;
            const double env = std::exp (-6.9 * t / secs) * (1.0 - std::exp (-t / (0.001 * buildMs[sp])));
            const double f = juce::jmin (sr * 0.45, hi0[sp] + (hi1[sp] - hi0[sp]) * x);
            const double a = 1.0 - std::exp (-MathConstants<double>::twoPi * f / sr);
            z += a * ((rnd.nextDouble() * 2.0 - 1.0) - z);
            double v = z * env;
            if (sp == 3)   // spring: the echoes come back as little chirps
            {
                const double period = 0.037 + 0.004 * c, u = std::fmod (t, period);
                v = v * 0.35 + env * std::sin (MathConstants<double>::twoPi * (2800.0 * u - 32000.0 * u * u)) * std::exp (-u * 260.0);
            }
            h[c][(size_t) i] = (float) v;
        }
        if (sp == 0 || sp == 1 || sp == 4)   // a few clear early reflections
        {
            const double spread = sp == 0 ? 0.018 : sp == 1 ? 0.045 : 0.080;
            for (int k = 0; k < 8; ++k)
            {
                const int at = (int) ((0.002 + spread * rnd.nextDouble()) * sr);
                if (at < n) h[c][(size_t) at] += (float) ((rnd.nextBool() ? 0.5 : -0.5) * (1.0 - k / 10.0));
            }
        }
        const int fade = juce::jmin (n / 8, (int) (sr * 0.05));
        for (int i = 0; i < fade; ++i) h[c][(size_t) (n - 1 - i)] *= (float) i / (float) fade;
        double e = 0.0; for (float v : h[c]) e += (double) v * v;
        const float g = e > 0.0 ? (float) (1.0 / std::sqrt (e)) : 0.0f;
        for (float& v : h[c]) v *= g;
    }
}

// The user's own impulse response at the rate of the song: from its first sound on, at most `secs` long, as loud as the built-in spaces
void convImpulse (const ImpulseFile& f, double secs, double sr, std::vector<float> (&h)[2])
{
    const int len = f.audio.getNumSamples(), nc = f.audio.getNumChannels();
    for (auto& x : h) x.assign ((size_t) ConvState::B, 0.0f);
    if (len < 2 || nc < 1 || ! (f.rate > 0.0)) return;
    float peak = 0.0f;
    for (int c = 0; c < juce::jmin (2, nc); ++c) peak = juce::jmax (peak, f.audio.getMagnitude (c, 0, len));
    if (! (peak > 0.0f)) return;
    int first = 0;
    for (bool on = false; first < len && ! on;) { for (int c = 0; c < juce::jmin (2, nc); ++c) on = on || std::abs (f.audio.getSample (c, first)) > 0.02f * peak; if (! on) ++first; }
    first = juce::jmax (0, first - 8);
    const double step = f.rate / sr;
    const int n = juce::jlimit (ConvState::B, juce::jmax (ConvState::B, (int) (secs * sr)), (int) ((len - first) / step));
    hq::SincRead rd;
    for (auto& x : h) x.assign ((size_t) n, 0.0f);
    for (int i = 0; i < n; ++i)
    {
        rd.set (first + i * step, step);
        h[0][(size_t) i] = rd.at (f.audio.getReadPointer (0), len);
        h[1][(size_t) i] = nc > 1 ? rd.at (f.audio.getReadPointer (1), len) : h[0][(size_t) i];
    }
    const int fade = juce::jmin (n / 8, (int) (sr * 0.05));
    double e = 0.0;
    for (auto& x : h)
    {
        for (int i = 0; i < fade; ++i) x[(size_t) (n - 1 - i)] *= (float) i / (float) fade;
        for (float v : x) e += (double) v * v;
    }
    const float g = e > 0.0 ? (float) std::sqrt (2.0 / e) : 0.0f;
    for (auto& x : h) for (float& v : x) v *= g;
}

// Makes impulse responses next to the audio thread (a long one takes many times the length of an audio block)
class ConvWorker : private juce::Thread, private juce::DeletedAtShutdown
{
public:
    static void add (const std::shared_ptr<ConvState>& c)
    {
        static juce::CriticalSection once;
        const juce::ScopedLock sl (once);
        if (self() == nullptr) self() = new ConvWorker();
        { const juce::ScopedLock sl2 (self()->lock); self()->list.push_back (c); }
        self()->notify();
    }
private:
    static ConvWorker*& self() { static ConvWorker* w = nullptr; return w; }
    ConvWorker() : juce::Thread ("impulse responses") { list.reserve (256); startThread (juce::Thread::Priority::normal); }
    ~ConvWorker() override { stopThread (5000); self() = nullptr; }
    void run() override
    {
        while (! threadShouldExit())
        {
            std::vector<std::shared_ptr<ConvState>> now;
            {
                const juce::ScopedLock sl (lock);
                list.erase (std::remove_if (list.begin(), list.end(), [] (const std::weak_ptr<ConvState>& w) { return w.expired(); }), list.end());
                for (auto& w : list) if (auto s = w.lock()) now.push_back (std::move (s));
            }
            for (auto& s : now)
                if (s->state.load (std::memory_order_acquire) == 1)
                {
                    s->make (*s->next, s->wantSpace, s->wantStep, s->wantFile.get());
                    s->wantFile = nullptr;
                    s->state.store (2, std::memory_order_release);
                }
            const bool idle = now.empty();
            now.clear();
            wait (idle ? -1 : 12);
        }
    }
    juce::CriticalSection lock;
    std::vector<std::weak_ptr<ConvState>> list;
};

static std::shared_ptr<ConvState> makeConvState (double sr)
{
    auto c = std::make_shared<ConvState>();
    c->sr = sr;
    c->tw.resize (ConvState::N / 2);
    for (int k = 0; k < ConvState::N / 2; ++k) c->tw[(size_t) k] = std::polar (1.0f, (float) (-MathConstants<double>::twoPi * k / ConvState::N));
    c->in.assign (ConvState::B, 0.0f); c->prev.assign (ConvState::B, 0.0f);
    for (auto& o : c->out) o.assign (ConvState::B, 0.0f);
    c->work.assign (ConvState::N, {});
    c->pre.assign ((size_t) (sr * 0.21) + 4, 0.0f);
    return c;
}

stretch::Params stretchParams (const float* p)
{
    stretch::Params q;
    q.stretch = p[0]; q.windowMs = p[1]; q.pitch = p[2]; q.spread = p[3]; q.octave = p[4];
    q.lowCut = p[7]; q.highCut = p[8]; q.width = p[9];
    return q;
}

//==============================================================================
void EffectProcessor::prepare (double sampleRate) { sr = sampleRate; if (hscope == nullptr) hscope = std::make_unique<HalfScope>(); }

void EffectProcessor::setType (int t, bool hqSound)
{
    type = t; hqOn = hqSound;
    fCut = -1.0f; fType = fModel = -1; fCtl = 0; sv1[0] = sv1[1] = sv2[0] = sv2[1] = 0.0;
    for (int c = 0; c < 2; ++c) { fs[c].reset(); fls[c].reset(); fsh[c] = {}; dLp[c] = dHp[c] = 0.0f; }
    dNow = dOld = -1.0; dFade = 1.0f;
    dense.reset(); dist.reset();
    for (auto& v : rvPre) { v.clear(); v.shrink_to_fit(); }
    rvW = 0;
    if (t == 5 && hqOn) dist = std::make_unique<hq::DistCore>();
    if (t == 3 && hqOn) { dense = std::make_unique<hq::DenseReverb>(); dense->prepare (sr); for (auto& v : rvPre) v.assign (4096, 0.0f); }
    if (t == 3 && ! hqOn) rvPre[0].assign ((size_t) (sr * 0.21) + 4, 0.0f);
    if (t != 0 && t != kFxHalftime && scope == nullptr) { scope = std::make_unique<FxScope>(); shared.store (scope.get(), std::memory_order_release); }
    if (scope != nullptr)
    {
        for (int i = 0; i < FxScope::kHist; ++i) { scope->histIn[i] = 0.0f; scope->histOut[i] = 0.0f; for (auto& a : scope->aux) a[i] = 0.0f; }
        for (int i = 0; i < FxScope::kWave; ++i) { scope->waveIn[i] = 0.0f; scope->waveOut[i] = 0.0f; }
        for (auto& m : scope->meter) m = 0.0f;
        scope->slices = 0; scope->samples = 0; scope->tick = 0;
        const float secs = t == kFxStretch ? 0.125f : 0.0125f;   // (Stretch can lag half a minute behind: longer slices)
        sliceLen = juce::jmax (1, (int) (secs * sr));
        scope->sliceSecs = (float) (sliceLen / sr); scope->rate = (float) sr;
    }
    slice = written = 0; fill = 0;
    bq = {};
    lastType = lastCut = lastQ = -1;
    for (auto& v : dl) { v.clear(); v.shrink_to_fit(); }
    for (auto& v : cl) { v.clear(); v.shrink_to_fit(); }
    dw = cw = 0;
    lfo = 0.0;
    cfb[0] = cfb[1] = 0.0f;
    toneZ[0] = toneZ[1] = 0.0f;
    compEnv = 0.0f; compGain = 1.0f;
    lg.clear(); lim = 0; lgs = 1.0f;
    for (auto& v : hb) { v.clear(); v.shrink_to_fit(); }
    hw = 0; hr = hr2 = hphase = hprev = 0.0; hxf = 0; hxfLen = 1; hpend = false; hlp[0] = hlp[1] = 0.0f; hloop = hpow = -1.0f;
    for (auto& q : hbq) q = {};
    hLow = hHigh = -1.0f;
    if (hscope != nullptr) for (int i = 0; i < HalfScope::kBins; ++i) { hscope->in[i] = 0.0f; hscope->out[i] = 0.0f; }
    hbin = -1;
    spc.reset();
    if (t == kFxSpectral) { spc = std::make_shared<spectral::Live>(); spc->prepare (sr); }
    if (scope != nullptr) for (auto& row : scope->spec) for (auto& v : row) v = -120.0f;
    st.reset();
    if (t == kFxStretch) { st = std::make_shared<stretch::Live>(); st->prepare (sr); }
    for (int c = 0; c < 2; ++c) { std::fill (std::begin (phz[c]), std::end (phz[c]), 0.0f); phFb[c] = phA[c] = 0.0f; }
    gateEnv = 0.0f; gateGain = 1.0f; gateHold = 0;
    for (auto& q : mbq) q = {};
    mbEnv[0] = mbEnv[1] = mbEnv[2] = 0.0f; mbRate = 0.0;
    conv.reset();
    if (t == 10) for (auto& v : cl) v.assign ((size_t) (sr * 0.02) + 4, 0.0f);
    if (t == 13) { conv = makeConvState (sr); if (live) ConvWorker::add (conv); }
    if (t == 8)
    {
        lim = juce::jmax (8, (int) (sr * 0.002));   // 2 ms look-ahead
        for (auto& v : dl) v.assign ((size_t) lim + 1, 0.0f);
        lg.assign ((size_t) lim + 1, 1.0f);
    }
    if (t == kFxHalftime)   // long enough for a loop of 8 bars at slow tempos
    {
        const int len = juce::nextPowerOfTwo ((int) (sr * 26.0));
        for (auto& v : hb) v.assign ((size_t) len, 0.0f);
        hmask = (unsigned) len - 1u;
    }

    if (t == 2)
        for (auto& v : dl) v.assign ((size_t) (sr * 4.0) + 2, 0.0f);
    else if (t == 3 && ! hqOn)
    {
        const auto& comb = fxmath::kReverbComb;
        static const int ap[4] = { 556, 441, 341, 225 };
        for (int c = 0; c < 2; ++c)
        {
            const int spread = c * 23;
            for (int i = 0; i < 8; ++i)
            {
                combs[c][i].buf.assign ((size_t) ((comb[i] + spread) * sr / 44100.0) + 1, 0.0f);
                combs[c][i].idx = 0; combs[c][i].store = 0.0f;
            }
            for (int i = 0; i < 4; ++i)
            {
                aps[c][i].buf.assign ((size_t) ((ap[i] + spread) * sr / 44100.0) + 1, 0.0f);
                aps[c][i].idx = 0;
            }
        }
    }
    else if (t == 4)
        for (auto& v : cl) v.assign ((size_t) (sr * 0.08) + 2, 0.0f);
}

// The sound for the panel: before the effect (out = false, which also opens the slices) and after it (the same samples again).
void EffectProcessor::tap (const float* l, const float* r, int n, bool out)
{
    auto& s = *scope;
    juce::uint32 at = slice;
    int f = fill;
    auto* wave = out ? s.waveOut : s.waveIn;
    auto* hist = out ? s.histOut : s.histIn;
    for (int i = 0; i < n; ++i)
    {
        const float a = l[i], b = r[i], peak = juce::jmax (std::abs (a), std::abs (b));
        wave[(written + (juce::uint32) i) % FxScope::kWave].store (0.5f * (a + b), std::memory_order_relaxed);
        const int k = (int) (at % FxScope::kHist);
        if (f == 0 && ! out)
        {
            s.histIn[k].store (0.0f, std::memory_order_relaxed); s.histOut[k].store (0.0f, std::memory_order_relaxed);
            for (auto& x : s.aux) x[k].store (0.0f, std::memory_order_relaxed);
        }
        if (peak > hist[k].load (std::memory_order_relaxed)) hist[k].store (peak, std::memory_order_relaxed);
        if (++f >= sliceLen) { f = 0; ++at; }
    }
    if (! out) return;
    slice = at; fill = f; written += (juce::uint32) n;
    s.slices.store (at + (f > 0 ? 1u : 0u), std::memory_order_relaxed);
    s.samples.store (written, std::memory_order_relaxed);
    s.tick.fetch_add (1, std::memory_order_relaxed);
}

void EffectProcessor::process (const float* p, float* l, float* r, int n, double bpm)
{
    const bool watched = scope != nullptr && type != 0 && type != kFxHalftime && n > 0 && n < sliceLen * (FxScope::kHist - 2);
    if (watched) tap (l, r, n, false);
    switch (type)
    {
        case 1: if (hqOn || p[3] > 0.5f || p[4] > 0.0f) processFilterHq (p, l, r, n); else processFilter (p, l, r, n); break;
        case 2: processDelay (p, l, r, n, bpm); break;
        case 3: if (dense != nullptr) processReverbHq (p, l, r, n); else processReverb (p, l, r, n); break;
        case 4: processChorus (p, l, r, n); break;
        case 5: if (dist != nullptr) processDistHq (p, l, r, n); else processDist (p, l, r, n); break;
        case 6: processComp (p, l, r, n); break;
        case 7: processHalftime (p, l, r, n, bpm); break;
        case 8: processLimit (p, l, r, n); break;
        case 9: processPhaser (p, l, r, n); break;
        case 10: processFlanger (p, l, r, n); break;
        case 11: processGate (p, l, r, n); break;
        case 12: processMultiband (p, l, r, n); break;
        case 13: processConvolver (p, l, r, n); break;
        case kFxStretch: processStretch (p, l, r, n); break;
        case kFxSpectral: processSpectral (p, l, r, n); break;
        default: break;
    }
    if (watched) tap (l, r, n, true);
}

void EffectProcessor::processFilter (const float* p, float* l, float* r, int n)
{
    const float ft = std::round (p[0]);
    const float cut = juce::jlimit (20.0f, (float) (sr * 0.45), p[1]);
    const float q = juce::jmax (0.3f, p[2]);
    if (ft != lastType || cut != lastCut || q != lastQ)
    {
        lastType = ft; lastCut = cut; lastQ = q;
        const auto k = fxmath::filterCoefs (ft, cut, q, sr);
        bq.b0 = k.b0; bq.b1 = k.b1; bq.b2 = k.b2; bq.a1 = k.a1; bq.a2 = k.a2;
    }
    for (int i = 0; i < n; ++i) { l[i] = bq.process (0, l[i]); r[i] = bq.process (1, r[i]); }
}

// The Filter with the new sound or an analog model (0.3.264). Clean: the same curve as before, made by a structure that can be swept without steps. Ladder:
// the transistor ladder of the synth (low-pass; as high- or band-pass two OTA stages), OTA: its 12 dB state-variable filter. Drive pushes the input.
void EffectProcessor::processFilterHq (const float* p, float* l, float* r, int n)
{
    const int ft = juce::jlimit (0, 2, juce::roundToInt (p[0])), model = juce::jlimit (0, 2, juce::roundToInt (p[3]));
    const float cut = std::log2 (juce::jlimit (20.0f, (float) (sr * 0.45), p[1])), q = juce::jmax (0.3f, p[2]), drv = p[4];
    if (fCut < 0.0f || ft != fType || model != fModel) { if (fModel != model) for (int c = 0; c < 2; ++c) { fs[c].reset(); fls[c].reset(); sv1[c] = sv2[c] = 0.0; } fCut = cut; fRes = q; fDrv = drv; fCtl = 0; }
    fType = ft; fModel = model;
    const float glide = 1.0f - (float) std::exp (-8.0 / (0.006 * sr));
    float* io[2] = { l, r };
    double g = 0.0, k = 1.0, a1 = 1.0;
    float dg = 1.0f, dn = 1.0f;
    auto coefs = [&]
    {
        const float hz = std::exp2 (fCut), push = 1.0f + 2.0f * fDrv;
        g = std::tan (MathConstants<double>::pi * hz / sr); k = 1.0 / fRes; a1 = 1.0 / (1.0 + g * (g + k));
        dg = 1.0f + 6.0f * fDrv; dn = 1.0f / std::tanh (dg);
        if (model == 1 && ft == 0) flk.setK (hz, (float) sr, fxmath::ladderK (fRes), 4, 0.75f, 0.1f * push);
        else if (model > 0) fk.setK (hz, (float) sr, 1.0f / fRes, 0.12f * push);
    };
    coefs();
    for (int i = 0; i < n; ++i)
    {
        if (fCtl-- <= 0)
        {
            fCtl = 7;
            if (fCut != cut || fRes != q || fDrv != drv)
            {
                fCut += glide * (cut - fCut); fRes += glide * (q - fRes); fDrv += glide * (drv - fDrv);
                if (std::abs (cut - fCut) < 1.0e-4f && std::abs (q - fRes) < 1.0e-4f && std::abs (drv - fDrv) < 1.0e-4f) { fCut = cut; fRes = q; fDrv = drv; }
                coefs();
            }
        }
        for (int c = 0; c < 2; ++c)
        {
            float x = io[c][i];
            if (fDrv > 0.0f) x = fsh[c].tanh ((double) x * dg) * dn;
            if (model == 0)
            {
                const double v3 = x - sv2[c], v1 = a1 * (sv1[c] + g * v3), v2 = sv2[c] + g * v1;
                sv1[c] = 2.0 * v1 - sv1[c]; sv2[c] = 2.0 * v2 - sv2[c];
                io[c][i] = (float) (ft == 0 ? v2 : ft == 1 ? x - k * v1 - v2 : k * v1);
                if (! std::isfinite (io[c][i])) { io[c][i] = 0.0f; sv1[c] = sv2[c] = 0.0; }
            }
            else if (model == 1 && ft == 0) io[c][i] = fls[c].process (flk, x);
            else
            {
                float lp, bp, hp;
                fs[c].run (fk, x, lp, bp, hp, ft == 2 ? fk.k : 1.0f);
                io[c][i] = ft == 0 ? lp : ft == 1 ? hp : bp;
            }
        }
    }
}

void EffectProcessor::processDelay (const float* p, float* l, float* r, int n, double bpm)
{
    if (dl[0].empty()) return;
    const int len = (int) dl[0].size();
    const int dt = juce::jlimit (1, len - 1, (int) (p[0] * 60.0 / bpm * sr));
    const float fb = p[1], mix = p[2], ping = p[3];
    const bool toneOn = p[5] < 19900.0f, lowOn = p[6] > 20.5f;   // (0.3.264) every echo a little darker / thinner than the one before it
    const float lpA = 1.0f - std::exp (-MathConstants<float>::twoPi * juce::jmin (p[5], (float) (sr * 0.45)) / (float) sr), hpA = 1.0f - std::exp (-MathConstants<float>::twoPi * p[6] / (float) sr);
    if (! hqOn || dNow < 0.0) { dNow = dOld = dt; dFade = 1.0f; }
    else if (dFade >= 1.0f && (int) dNow != dt) { dOld = dNow; dNow = dt; dFade = 0.0f; }
    const float fadeStep = (float) (1.0 / (0.03 * sr));
    const float spread = juce::jlimit (0.0f, 1.0f, p[4]);   // the sound goes into the left echo only (as loud in total): with PingPong a centred sound swings left and right
    for (int i = 0; i < n; ++i)
    {
        int rp = dw - (int) dNow;
        if (rp < 0) rp += len;
        float dL = dl[0][(size_t) rp], dR = dl[1][(size_t) rp];
        if (dFade < 1.0f)   // a new time: from the old echo to the new one without a click
        {
            int ro = dw - (int) dOld; if (ro < 0) ro += len;
            const float f = dFade * dFade * (3.0f - 2.0f * dFade);
            dL = dL * f + dl[0][(size_t) ro] * (1.0f - f); dR = dR * f + dl[1][(size_t) ro] * (1.0f - f);
            dFade += fadeStep;
        }
        if (toneOn) { dLp[0] += lpA * (dL - dLp[0]); dLp[1] += lpA * (dR - dLp[1]); dL = dLp[0]; dR = dLp[1]; }
        if (lowOn) { dHp[0] += hpA * (dL - dHp[0]); dHp[1] += hpA * (dR - dHp[1]); dL -= dHp[0]; dR -= dHp[1]; }
        const float fL = (1.0f - ping) * dL + ping * dR, fR = (1.0f - ping) * dR + ping * dL;
        const float side = 0.7071068f * (l[i] + r[i]);
        dl[0][(size_t) dw] = l[i] + spread * (side - l[i]) + fb * fL;
        dl[1][(size_t) dw] = r[i] - spread * r[i] + fb * fR;
        l[i] += dL * mix;
        r[i] += dR * mix;
        if (++dw >= len) dw = 0;
    }
}

void EffectProcessor::processReverb (const float* p, float* l, float* r, int n)
{
    if (combs[0][0].buf.empty()) return;
    const float room = fxmath::reverbFeedback (p[0]), damp = fxmath::reverbDamp (p[1]), mix = p[2];
    const float wet1 = p[3] * 0.5f + 0.5f, wet2 = (1.0f - p[3]) * 0.5f;
    const int pl = (int) rvPre[0].size(), pd = juce::jlimit (0, pl - 1, (int) (p[4] * 0.001f * (float) sr));
    for (int i = 0; i < n; ++i)
    {
        float in = (l[i] + r[i]) * 0.015f;
        rvPre[0][(size_t) rvW] = in;
        if (pd > 0) { int q = rvW - pd; if (q < 0) q += pl; in = rvPre[0][(size_t) q]; }
        if (++rvW >= pl) rvW = 0;
        float out[2] = { 0, 0 };
        for (int c = 0; c < 2; ++c)
        {
            for (auto& cb : combs[c])
            {
                const float o = cb.buf[(size_t) cb.idx];
                cb.store = o * (1.0f - damp) + cb.store * damp;
                cb.buf[(size_t) cb.idx] = in + cb.store * room;
                if (++cb.idx >= (int) cb.buf.size()) cb.idx = 0;
                out[c] += o;
            }
            for (auto& ap : aps[c])
            {
                const float bo = ap.buf[(size_t) ap.idx];
                const float o = -out[c] + bo;
                ap.buf[(size_t) ap.idx] = out[c] + bo * 0.5f;
                if (++ap.idx >= (int) ap.buf.size()) ap.idx = 0;
                out[c] = o;
            }
        }
        const float wl = out[0] * wet1 + out[1] * wet2, wr = out[1] * wet1 + out[0] * wet2;
        l[i] = l[i] * (1.0f - mix * 0.5f) + wl * mix * 3.0f;
        r[i] = r[i] * (1.0f - mix * 0.5f) + wr * mix * 3.0f;
    }
}

// The new Reverb (0.3.264): the same knobs and the same length of the tail
void EffectProcessor::processReverbHq (const float* p, float* l, float* r, int n)
{
    const float secs = (float) fxmath::reverbSeconds (p[0], 0.0f, false), mix = p[2];
    const float wet1 = p[3] * 0.5f + 0.5f, wet2 = (1.0f - p[3]) * 0.5f;
    for (int at = 0; at < n;)
    {
        const int m = juce::jmin (n - at, (int) rvPre[0].size());
        float* wl = rvPre[0].data(); float* wr = rvPre[1].data();
        dense->process (l + at, r + at, wl, wr, m, secs, p[1], p[4]);
        for (int i = 0; i < m; ++i)
        {
            const float a = wl[i] * wet1 + wr[i] * wet2, b = wr[i] * wet1 + wl[i] * wet2;
            l[at + i] = l[at + i] * (1.0f - mix * 0.5f) + a * mix;
            r[at + i] = r[at + i] * (1.0f - mix * 0.5f) + b * mix;
        }
        at += m;
    }
}

void EffectProcessor::processChorus (const float* p, float* l, float* r, int n)
{
    if (cl[0].empty()) return;
    const int len = (int) cl[0].size();
    const double rate = p[0] / sr;
    const float depth = p[1], base = p[2], fb = p[3], mix = p[4];
    float* io[2] = { l, r };
    for (int i = 0; i < n; ++i)
    {
        lfo += rate;
        if (lfo >= 1.0) lfo -= 1.0;
        for (int c = 0; c < 2; ++c)
        {
            const double dly = juce::jlimit (1.0, (double) len - 2.0, fxmath::chorusDelayMs (base, depth, lfo, c) * sr / 1000.0);
            double rp = cw - dly;
            if (rp < 0) rp += len;
            const int i0 = (int) rp, i1 = (i0 + 1) % len;
            const float f = (float) (rp - i0);
            const float d = cl[c][(size_t) i0] + (cl[c][(size_t) i1] - cl[c][(size_t) i0]) * f;
            const float in = io[c][i];
            cl[c][(size_t) cw] = in + d * fb;
            io[c][i] = in * (1.0f - mix) + d * mix;
        }
        if (++cw >= len) cw = 0;
    }
    meter (0, (float) lfo);
}

void EffectProcessor::processDist (const float* p, float* l, float* r, int n)
{
    const float k = 1.0f + p[0] * 40.0f, norm = 1.0f / std::tanh (k);
    const float a = (float) std::exp (-MathConstants<double>::twoPi * p[1] / sr);
    const float mix = p[2], level = p[3];
    float* io[2] = { l, r };
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < n; ++i)
        {
            const float dry = io[c][i];
            const float y = std::tanh (dry * k) * norm;
            toneZ[c] = (1.0f - a) * y + a * toneZ[c];
            io[c][i] = dry * (1.0f - mix) + toneZ[c] * level * mix;
        }
}

// Distort at four times the rate, with the curve averaged between the samples (0.3.264). The clean part waits for the distorted one.
void EffectProcessor::processDistHq (const float* p, float* l, float* r, int n)
{
    const float k = 1.0f + p[0] * 40.0f, norm = 1.0f / std::tanh (k);
    const float a = (float) std::exp (-MathConstants<double>::twoPi * p[1] / sr);
    const float mix = p[2], level = p[3];
    float* io[2] = { l, r };
    constexpr int D = hq::DistCore::kDelay;
    for (int i = 0; i < n; ++i)
    {
        for (int c = 0; c < 2; ++c)
        {
            const float x = io[c][i];
            auto& d = dist->dry[c];
            d[(size_t) dist->dw] = x;
            const float dry = d[(size_t) ((dist->dw - D) & 63)];
            toneZ[c] = (1.0f - a) * dist->wet (c, x, k, norm) + a * toneZ[c];
            io[c][i] = dry * (1.0f - mix) + toneZ[c] * level * mix;
        }
        dist->dw = (dist->dw + 1) & 63;
    }
}

void EffectProcessor::processComp (const float* p, float* l, float* r, int n)
{
    const float thresh = p[0], ratio = p[1], makeup = p[4];
    const float att = (float) std::exp (-1.0 / (juce::jmax (0.05f, p[2]) * 0.001 * sr));
    const float rel = (float) std::exp (-1.0 / (juce::jmax (1.0f, p[3]) * 0.001 * sr));
    const float knee = p[5], mix = p[6];
    const float *kl = sideL != nullptr ? sideL : l, *kr = sideR != nullptr ? sideR : r;   // (the side chain: it listens to another track)
    for (int i = 0; i < n; ++i)
    {
        const float x = juce::jmax (std::abs (kl[i]), std::abs (kr[i]));
        compEnv = x > compEnv ? att * compEnv + (1.0f - att) * x : rel * compEnv + (1.0f - rel) * x;
        const float db = 20.0f * std::log10 (compEnv + 1.0e-9f);
        const float cut = fxmath::compReductionDb (db, thresh, ratio, knee);
        const float gdb = cut + makeup;
        note (i, 0, -cut);
        if (i == n - 1) { meter (0, db); meter (1, -cut); }
        float g = std::exp (gdb * 0.11512925f);
        if (mix < 1.0f) g = 1.0f - mix + mix * g;   // (parallel compression)
        l[i] *= g;
        r[i] *= g;
    }
}

//==============================================================================
void EffectProcessor::processPhaser (const float* p, float* l, float* r, int n)
{
    const double rate = p[0] / sr;
    const float depth = p[1], centre = p[2], fb = juce::jlimit (-0.9f, 0.9f, p[3]), mix = p[5];
    const int stages = fxmath::phaserStages (p[4]);
    float* io[2] = { l, r };
    for (int i = 0; i < n; ++i)
    {
        if ((i & 15) == 0)
            for (int c = 0; c < 2; ++c)
            {
                const double m = std::sin (MathConstants<double>::twoPi * (lfo + c * 0.25));
                phA[c] = fxmath::phaserCoef (fxmath::phaserSweepHz (centre, depth, m, sr), sr);
            }
        lfo += rate; if (lfo >= 1.0) lfo -= 1.0;
        for (int c = 0; c < 2; ++c)
        {
            const float dry = io[c][i];
            float x = dry + phFb[c] * fb;
            for (int k = 0; k < stages; ++k)
            {
                const float y = phA[c] * x + phz[c][k];
                phz[c][k] = x - phA[c] * y;
                x = y;
            }
            phFb[c] = x;
            io[c][i] = dry * (1.0f - mix) + x * mix;
        }
    }
    meter (0, (float) lfo);
}

void EffectProcessor::processFlanger (const float* p, float* l, float* r, int n)
{
    if (cl[0].empty()) return;
    const int len = (int) cl[0].size();
    const double rate = p[0] / sr;
    const float depth = p[1], base = p[2], fb = juce::jlimit (-0.95f, 0.95f, p[3]), stereo = p[4], mix = p[5];
    float* io[2] = { l, r };
    for (int i = 0; i < n; ++i)
    {
        lfo += rate; if (lfo >= 1.0) lfo -= 1.0;
        for (int c = 0; c < 2; ++c)
        {
            const double dly = juce::jlimit (1.0, (double) len - 2.0, fxmath::flangerDelayMs (base, depth, stereo, lfo, c) * sr / 1000.0);
            double rp = cw - dly; if (rp < 0) rp += len;
            const int i0 = (int) rp, i1 = (i0 + 1) % len;
            const float f = (float) (rp - i0);
            const float d = cl[c][(size_t) i0] + (cl[c][(size_t) i1] - cl[c][(size_t) i0]) * f;
            const float in = io[c][i];
            cl[c][(size_t) cw] = in + d * fb;
            io[c][i] = in * (1.0f - mix) + d * mix;
        }
        if (++cw >= len) cw = 0;
    }
    meter (0, (float) lfo);
}

void EffectProcessor::processGate (const float* p, float* l, float* r, int n)
{
    const float open = std::pow (10.0f, p[0] / 20.0f), closed = p[4] <= -79.5f ? 0.0f : std::pow (10.0f, p[4] / 20.0f);
    const float att = 1.0f - std::exp (-1.0f / (juce::jmax (0.05f, p[1]) * 0.001f * (float) sr));
    const float rel = 1.0f - std::exp (-1.0f / (juce::jmax (1.0f, p[3]) * 0.001f * (float) sr));
    const float fall = std::exp (-1.0f / (0.010f * (float) sr));   // the level detector: rises at once, falls in 10 ms
    const int hold = (int) (p[2] * 0.001f * (float) sr);
    const float *kl = sideL != nullptr ? sideL : l, *kr = sideR != nullptr ? sideR : r;
    for (int i = 0; i < n; ++i)
    {
        const float x = juce::jmax (std::abs (kl[i]), std::abs (kr[i]));
        gateEnv = x > gateEnv ? x : gateEnv * fall;
        if (gateEnv >= open) gateHold = hold + 1;
        const bool on = gateHold > 0;
        if (on && gateEnv < open) --gateHold;
        const float target = on ? 1.0f : closed;
        gateGain += (target - gateGain) * (target > gateGain ? att : rel);
        l[i] *= gateGain;
        r[i] *= gateGain;
        note (i, 0, gateGain);
    }
    meter (0, 20.0f * std::log10 (gateEnv + 1.0e-9f)); meter (1, gateGain);
}

void EffectProcessor::processMultiband (const float* p, float* l, float* r, int n)
{
    // Linkwitz-Riley crossovers (two Butterworth filters in a row) at 160 Hz and 2.8 kHz; the low band goes through the second crossover as an all-pass,
    // so the three bands add up flat again
    if (mbRate != sr)
    {
        mbRate = sr;
        auto set = [this] (Biquad& q, double f, bool high)
        {
            const double w = MathConstants<double>::twoPi * juce::jmin (f, sr * 0.45) / sr, cs = std::cos (w), al = std::sin (w) / (2.0 * 0.70710678), a0 = 1.0 + al;
            q.b0 = (float) ((high ? 1.0 + cs : 1.0 - cs) * 0.5 / a0); q.b1 = (float) ((high ? -(1.0 + cs) : 1.0 - cs) / a0); q.b2 = q.b0;
            q.a1 = (float) (-2.0 * cs / a0); q.a2 = (float) ((1.0 - al) / a0);
        };
        for (int k = 0; k < 2; ++k)
        {
            set (mbq[k], fxmath::kMultiLowHz, false); set (mbq[2 + k], fxmath::kMultiLowHz, true);
            set (mbq[4 + k], fxmath::kMultiHighHz, false); set (mbq[6 + k], fxmath::kMultiHighHz, true);
            set (mbq[8 + k], fxmath::kMultiHighHz, false); set (mbq[10 + k], fxmath::kMultiHighHz, true);
        }
    }
    const float thresh = p[0], ratio = juce::jmax (1.0f, p[1]);
    const float rel = std::exp (-1.0f / (juce::jmax (5.0f, p[5]) * 0.001f * (float) sr));
    const float att[3] = { std::exp (-1.0f / (0.015f * (float) sr)), std::exp (-1.0f / (0.006f * (float) sr)), std::exp (-1.0f / (0.002f * (float) sr)) };
    for (int i = 0; i < n; ++i)
    {
        float band[3][2];
        const float in[2] = { l[i], r[i] };
        for (int c = 0; c < 2; ++c)
        {
            const float lo = mbq[1].process (c, mbq[0].process (c, in[c]));
            const float rest = mbq[3].process (c, mbq[2].process (c, in[c]));
            band[0][c] = mbq[5].process (c, mbq[4].process (c, lo)) + mbq[7].process (c, mbq[6].process (c, lo));
            band[1][c] = mbq[9].process (c, mbq[8].process (c, rest));
            band[2][c] = mbq[11].process (c, mbq[10].process (c, rest));
        }
        float o[2] = { 0.0f, 0.0f };
        for (int b = 0; b < 3; ++b)
        {
            const float x = juce::jmax (std::abs (band[b][0]), std::abs (band[b][1]));
            mbEnv[b] = x > mbEnv[b] ? att[b] * mbEnv[b] + (1.0f - att[b]) * x : rel * mbEnv[b] + (1.0f - rel) * x;
            const float db = 20.0f * std::log10 (mbEnv[b] + 1.0e-9f);
            const float cut = fxmath::compReductionDb (db, thresh, ratio);
            note (i, b, -cut);
            if (i == n - 1) meter (b, db);
            const float g = std::exp ((cut + p[2 + b]) * 0.11512925f);
            o[0] += band[b][0] * g; o[1] += band[b][1] * g;
        }
        l[i] = o[0]; r[i] = o[1];
    }
}

void EffectProcessor::processConvolver (const float* p, float* l, float* r, int n)
{
    if (conv == nullptr) return;
    auto& c = *conv;
    const int space = juce::jlimit (0, 4, juce::roundToInt (p[0])), step = juce::jlimit (2, 40, juce::roundToInt (p[1] * 10.0f));
    // a new space, length or file makes a new impulse response (at most four times a second, so turning the dial stays smooth)
    c.want (space, step, p[6] > 0.5f ? impulse : nullptr, live);
    c.sinceBuild = juce::jmin (1 << 30, c.sinceBuild + n);
    const int preLen = (int) c.pre.size();
    const int pre = juce::jlimit (0, preLen - 1, (int) (p[2] * 0.001 * sr) - ConvState::B);
    const float a = 1.0f - std::exp (-MathConstants<float>::twoPi * juce::jmin (p[3], (float) (sr * 0.45)) / (float) sr);
    const float width = p[4], mix = p[5];
    for (int i = 0; i < n; ++i)
    {
        const float wl = c.out[0][(size_t) c.pos], wr = c.out[1][(size_t) c.pos];
        c.pre[(size_t) c.pw] = 0.5f * (l[i] + r[i]);
        int rp = c.pw - pre; if (rp < 0) rp += preLen;
        c.in[(size_t) c.pos] = c.pre[(size_t) rp];
        if (++c.pw >= preLen) c.pw = 0;
        c.lp[0] += a * (wl - c.lp[0]); c.lp[1] += a * (wr - c.lp[1]);
        const float mid = 0.5f * (c.lp[0] + c.lp[1]), side = 0.5f * (c.lp[0] - c.lp[1]) * width;
        l[i] = l[i] * (1.0f - mix * 0.5f) + (mid + side) * mix * 1.6f;
        r[i] = r[i] * (1.0f - mix * 0.5f) + (mid - side) * mix * 1.6f;
        if (++c.pos >= ConvState::B) { c.pos = 0; c.block(); }
    }
}

// Cableguys-style halftime: every cycle the sound is replayed at (up to) half speed, an octave down, then snaps back.
void EffectProcessor::processLimit (const float* p, float* l, float* r, int n)
{
    if (dl[0].empty() || lg.empty()) return;
    const float gain = std::pow (10.0f, p[0] / 20.0f), ceil = std::pow (10.0f, juce::jmin (0.0f, p[1]) / 20.0f);
    const float rel = 1.0f - std::exp (-1.0f / (juce::jmax (10.0f, p[2]) * 0.001f * (float) sr));
    const float atk = 1.0f - std::exp (-5.0f / (float) lim);   // reaches the needed gain within the look-ahead
    const int len = (int) dl[0].size();
    for (int i = 0; i < n; ++i)
    {
        const float xl = l[i] * gain, xr = r[i] * gain;
        const float pk = juce::jmax (std::abs (xl), std::abs (xr));
        dl[0][(size_t) dw] = xl; dl[1][(size_t) dw] = xr;
        lg[(size_t) dw] = pk > ceil ? ceil / pk : 1.0f;
        float m = 1.0f;
        for (int k = 0; k < len; ++k) m = juce::jmin (m, lg[(size_t) k]);   // the strongest reduction needed by anything still in the delay
        lgs += (m - lgs) * (m < lgs ? atk : rel);
        const float down = -20.0f * std::log10 (lgs + 1.0e-9f);
        note (i, 0, down);
        if (i == n - 1) meter (1, down);
        const int rp = dw + 1 >= len ? 0 : dw + 1;                          // the oldest sample: what plays now
        l[i] = juce::jlimit (-ceil, ceil, dl[0][(size_t) rp] * lgs);
        r[i] = juce::jlimit (-ceil, ceil, dl[1][(size_t) rp] * lgs);
        dw = rp;
    }
}

void EffectProcessor::processHalftime (const float* p, float* l, float* r, int n, double bpm)
{
    if (hb[0].empty() || hscope == nullptr) return;
    const double loop = juce::jlimit (0.125, 32.0, (double) p[0]);
    const float speed = juce::jlimit (0.25f, 1.0f, p[1]);
    const double ramp = juce::jlimit (0.0, 1.0, (double) p[2]);
    const float tone = juce::jlimit (200.0f, (float) (sr * 0.45), p[3]);
    const float mix = juce::jlimit (0.0f, 1.0f, p[4]);
    const double fadeIn = juce::jlimit (0.0, 1.0, (double) p[5]), fadeOut = juce::jlimit (0.0, 1.0, (double) p[6]);
    const float smooth = juce::jlimit (0.0f, 1.0f, p[7]);
    const float lo = juce::jlimit (20.0f, 20000.0f, p[8]), hi = juce::jlimit (lo, 20000.0f, p[9]);
    const bool solo = p[10] > 0.5f, cutLow = lo > 22.0f, cutHigh = hi < 19900.0f;
    const float powerTo = p[11] > 0.5f ? 1.0f : 0.0f, powerStep = 1.0f - std::exp (-1.0f / (0.005f * (float) sr));
    if (hpow < 0.0f) hpow = powerTo;
    const float lpA = 1.0f - std::exp (-MathConstants<float>::twoPi * tone / (float) sr);
    const double dPh = bpm / 60.0 / sr / loop;
    // smooth: from half a millisecond (the hits stay sharp) to a tenth of a second (no clicks in sustained sounds)
    const int loopSamples = juce::jmax (16, (int) (loop * 60.0 / juce::jmax (1.0, bpm) * sr));
    const int xfLen = juce::jlimit (8, juce::jmax (8, loopSamples / 2), (int) (0.0005 * std::pow (200.0, (double) smooth) * sr));

    if ((cutLow && lo != hLow) || (cutHigh && hi != hHigh))
    {
        auto set = [this] (Biquad& q, double f, bool high)
        {
            const double w = MathConstants<double>::twoPi * juce::jmin (f, sr * 0.45) / sr, cs = std::cos (w), al = std::sin (w) / (2.0 * 0.70710678), a0 = 1.0 + al;
            q.b0 = (float) ((high ? 1.0 + cs : 1.0 - cs) * 0.5 / a0); q.b1 = (float) ((high ? -(1.0 + cs) : 1.0 - cs) / a0); q.b2 = q.b0;
            q.a1 = (float) (-2.0 * cs / a0); q.a2 = (float) ((1.0 - al) / a0);
        };
        for (int k = 0; k < 2; ++k)
        {
            set (hbq[k], lo, false); set (hbq[2 + k], lo, true);
            set (hbq[4 + k], hi, false); set (hbq[6 + k], hi, true);
            set (hbq[8 + k], hi, false); set (hbq[10 + k], hi, true);
        }
        hLow = lo; hHigh = hi;
    }

    // line the loop up with the song position while it plays; free-run otherwise
    double ph = hphase;
    bool restart = hpend || (hloop >= 0.0f && hloop != (float) loop);
    hpend = false;
    hloop = (float) loop;
    if (tk::hostTransport.playing.load())
    {
        const double x = tk::hostTransport.ppq.load() / loop;
        ph = x - std::floor (x);
        if (ph < hprev - 0.5) restart = true; // wrapped since the last chunk
    }

    const double maxLag = (double) hmask - 4.0;
    auto rd = [&] (int c, double pos)
    {
        pos = juce::jlimit (juce::jmax (0.0, (double) hw - maxLag), juce::jmax (0.0, (double) hw - 1.0), pos);
        const juce::uint64 i0 = (juce::uint64) pos;
        const float f = (float) (pos - (double) i0);
        const float a = hb[c][(unsigned) i0 & hmask], b = hb[c][(unsigned) (i0 + 1) & hmask];
        return a + (b - a) * f;
    };

    for (int i = 0; i < n; ++i)
    {
        if (restart)
        {
            hr2 = hr; hxf = hxfLen = xfLen;
            hr = (double) hw;
            restart = false;
        }
        const float in[2] = { l[i], r[i] };
        float band[2], outside[2] = { 0.0f, 0.0f };
        for (int c = 0; c < 2; ++c)
        {
            float x = in[c], low = 0.0f, high = 0.0f;
            if (cutLow)
            {
                low = hbq[1].process (c, hbq[0].process (c, x));
                x = hbq[3].process (c, hbq[2].process (c, x));
                if (cutHigh) low = hbq[9].process (c, hbq[8].process (c, low)) + hbq[11].process (c, hbq[10].process (c, low));   // (so the three parts add up flat)
            }
            if (cutHigh)
            {
                high = hbq[7].process (c, hbq[6].process (c, x));
                x = hbq[5].process (c, hbq[4].process (c, x));
            }
            band[c] = x; outside[c] = low + high;
        }
        hb[0][(unsigned) hw & hmask] = band[0];
        hb[1][(unsigned) hw & hmask] = band[1];
        ++hw;

        const double sm = ramp > 0.0 ? juce::jmin (1.0, ph / ramp) : 1.0;
        const double sh = sm * sm * (3.0 - 2.0 * sm);
        const double rate = 1.0 - (1.0 - (double) speed) * sh;
        float wet[2] = { rd (0, hr), rd (1, hr) };
        hr += rate;
        if (hxf > 0)
        {
            const float f = (float) hxf / (float) hxfLen;
            wet[0] = wet[0] * (1.0f - f) + rd (0, hr2) * f;
            wet[1] = wet[1] * (1.0f - f) + rd (1, hr2) * f;
            hr2 += rate;
            --hxf;
        }
        double fade = 1.0;   // fade in at the start of every loop, fade out towards its end
        if (fadeIn > 0.0 && ph < fadeIn) { const double x = ph / fadeIn; fade = x * x * (3.0 - 2.0 * x); }
        if (fadeOut > 0.0 && 1.0 - ph < fadeOut) { const double x = juce::jmax (0.0, (1.0 - ph) / fadeOut); fade *= x * x * (3.0 - 2.0 * x); }
        hpow += (powerTo - hpow) * powerStep;
        if (std::abs (powerTo - hpow) < 1.0e-5f) hpow = powerTo;
        const float amount = mix * (float) fade;
        for (int c = 0; c < 2; ++c)
        {
            hlp[c] += lpA * (wet[c] - hlp[c]);
            const float done = (solo ? 0.0f : outside[c]) + band[c] + (hlp[c] - band[c]) * amount;
            (c == 0 ? l : r)[i] = in[c] + (done - in[c]) * hpow;
        }

        const int bin = juce::jlimit (0, HalfScope::kBins - 1, (int) (ph * HalfScope::kBins));
        if (bin != hbin) { hbin = bin; hbinIn = hbinOut = 0.0f; }
        hbinIn = juce::jmax (hbinIn, std::abs (in[0]), std::abs (in[1]));
        hbinOut = juce::jmax (hbinOut, std::abs (l[i]), std::abs (r[i]));
        hscope->in[bin].store (hbinIn, std::memory_order_relaxed);
        hscope->out[bin].store (hbinOut, std::memory_order_relaxed);

        ph += dPh;
        if (ph >= 1.0) { ph -= std::floor (ph); restart = true; }
    }
    hphase = ph;
    hprev = ph;
    hpend = restart;
    const double now = ph - std::floor (ph);
    hscope->phase.store ((float) now, std::memory_order_relaxed);
    hscope->source.store ((float) juce::jlimit (0.0, 1.0, now - ((double) hw - hr) / (loop * 60.0 / juce::jmax (1.0, bpm) * sr)), std::memory_order_relaxed);
    hscope->tick.fetch_add (1, std::memory_order_relaxed);
}

void EffectProcessor::processStretch (const float* p, float* l, float* r, int n)
{
    if (st == nullptr) return;
    st->process (stretchParams (p), p[5] > 0.5f, p[6], juce::jlimit (0.0f, 1.0f, p[10]), sr, l, r, n);
    meter (0, st->started ? (float) ((double) (st->written - st->lastRead) / sr) : 0.0f);
    meter (1, (float) (st->core.size() / sr));
    meter (2, p[5] > 0.5f ? 1.0f : 0.0f);
}
//==============================================================================
// Spectral (0.3.260): Spectral.h does the work; here what it found goes to the panel
void EffectProcessor::processSpectral (const float* p, float* l, float* r, int n)
{
    if (spc == nullptr) return;
    spc->process (p, l, r, n, noteHint);
    if (scope == nullptr) return;
    meter (0, spc->conf > 0.02f ? spc->f0 : 0.0f);
    for (int k = 0; k < 4; ++k) meter (1 + k, spc->level[k]);
    meter (5, spc->conf);
    meter (6, p[spectral::pAuto] > 0.5f ? spc->autoDb : 0.0f);
    meter (7, (float) (1000.0 * spc->latency() / sr));
    for (int c = 0; c < 4; ++c) for (int b = 0; b < spectral::kBands; ++b) scope->spec[c][b].store (spc->spec[c][b], std::memory_order_relaxed);
}
} // namespace tk
