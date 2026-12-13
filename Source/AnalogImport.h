#pragma once
#include "Engine.h"
#include "AnalogPresets.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <map>
#include <set>
#include <tuple>

// Importing Yamaha AN1x voice banks (.syx) as presets of the analog engine (0.3.76), and keeping the user's presets in a file of their own.
// The translation is the one that made the WCOG banks that 0.3.75 and 0.3.76 had built in (tools/an1x_import/an1x_map.py), written again in C++: the byte layout of a voice comes from the
// open-source QAN1xEditor (one 1953-byte message per voice: common 1640 + scene 116 x 2 + sequencer 70 bytes), the parameter meanings from the owner's manual.
// An AN1x voice is a different instrument, so the translation is lossy (see the manual); a voice that comes out silent or very quiet is simplified step by step.
namespace tk
{
static constexpr float kVaTargetRms = 0.1f;   // loudest tenth of a second of a held note of every preset: -20 dBFS
static constexpr float kVaPeakCap = 0.7f;     // a very short sound (a clap, a click) gets less rms than that rather than a peak above this

// ---------------------------------------------------------------- loudness: one note of a preset through the engine (the same measurement that made the built-in gains)
inline std::vector<float> vaImportRender (const Instrument& in, int note, double hold, double total)
{
    auto sp = std::make_unique<Song>(); Song& s = *sp;
    s.initEmpty();
    s.bpm = 240.0f; s.lpb = 4; s.ticks = 6;
    s.instruments.clear(); s.instruments.push_back (Instrument {});
    s.patterns.clear(); s.patterns.emplace_back (256);
    s.order.assign (2, 0);
    s.tracks[0].inst = 0;
    s.instruments.push_back (in);
    s.tracks[1].inst = 1;
    s.patterns[0].at (0, 1) = { note, 1, kNone, 0, 0 };
    s.patterns[0].at ((int) std::lround (hold / 0.0625), 1) = { kNoteOff, 1, kNone, 0, 0 };
    auto eh = std::make_unique<Engine> (s);
    Engine& e = *eh;
    e.prepareToPlay (512, 44100.0);
    e.play (0, 0);
    std::vector<float> out;
    juce::AudioBuffer<float> buf (2, 512);
    for (double t = 0; t < total; t += 512.0 / 44100.0)
    {
        buf.clear();
        juce::AudioSourceChannelInfo info (&buf, 0, 512);
        e.getNextAudioBlock (info);
        for (int i = 0; i < 512; ++i) out.push_back (0.5f * (buf.getSample (0, i) + buf.getSample (1, i)));
    }
    return out;
}

inline float vaImportRms (const std::vector<float>& v, double a, double b)
{
    const size_t i0 = (size_t) (a * 44100.0), i1 = juce::jmin (v.size(), (size_t) (b * 44100.0));
    double s = 0.0; size_t n = 0;
    for (size_t i = i0; i < i1; ++i) { s += (double) v[i] * v[i]; ++n; }
    return n ? (float) std::sqrt (s / (double) n) : 0.0f;
}

// the note a preset is measured on: the one where its louder oscillator sounds at C4 (C2 for a bass), so patches that play two or three octaves away from the key are not measured at a silly pitch
inline int vaImportTestNote (const Instrument& in, const juce::String& name)
{
    const float eff = in.lvl1 >= in.mix2 ? (float) in.octave * 12.0f + (float) in.semi1 : in.semi2;
    return juce::jlimit (24, 96, (name.containsIgnoreCase ("bass") ? 36 : 60) - (int) std::lround (eff));
}

// the gain that brings the preset to the target loudness (before the limits 0.02 .. 1.5: a silent preset gives 1000)
inline float vaImportRawGain (Instrument in, const juce::String& name)
{
    // the voice gain is linear, but the master limiter after it is not: a very loud sound measured at the first gain is held back there and would come
    // out too loud. So: measure, scale, and measure again at the new gain until it settles (0.3.263; as --syn-gain-gen does)
    const double hold = juce::jmax (1.5, (double) in.attack * 1.6 + 0.8);
    float g = 0.25f;
    for (int it = 0; it < 5; ++it)
    {
        const float used = juce::jlimit (0.02f, 1.5f, g);
        in.gain = used;
        const auto x = vaImportRender (in, vaImportTestNote (in, name), hold, hold + 1.0);
        float r = 0.0f;
        for (double t = 0.0; t + 0.1 < (double) x.size() / 44100.0; t += 0.025) r = juce::jmax (r, vaImportRms (x, t, t + 0.1));
        float pk = 0.0f; for (float v : x) pk = juce::jmax (pk, std::abs (v));
        if (r <= 1.0e-6f) return 1000.0f;
        const float next = juce::jmin (used * kVaTargetRms / r, pk > 1.0e-6f ? used * kVaPeakCap / pk : 1.5f);
        const bool settled = std::abs (next / used - 1.0f) < 0.01f || (used >= 1.5f && next >= 1.5f) || (used <= 0.02f && next <= 0.02f);
        g = next;
        if (settled) break;
    }
    return g;
}

// ---------------------------------------------------------------- the AN1x voice
namespace an1x
{
// the parameters of a scene in the order of the bytes (a two-byte parameter takes its own byte and the next: X.. are those second bytes)
enum Sc { S_PolyMode, S_PitchUp, S_PitchDown, S_PEGDecay, S_PEGDepth, S_PEGSwitch, S_PortaMode, S_PortaTime, S_LFOReset, S_LFO1Wave, S_LFO1Speed, S_X11, S_LFODelay, S_LFO2Speed, S_X14,
          S_FMAlgo, S_SyncPitch, S_SyncDepth, S_SyncSrc, S_SyncModSw, S_FMDepth, S_FMSrc1, S_FMSrc2,
          S_VCO1Wave, S_VCO1Pitch, S_VCO1Fine, S_VCO1Edge, S_VCO1PW, S_VCO1PWMDepth, S_VCO1PWMSrc, S_VCO1PitchMod, S_X31,
          S_VCO2Wave, S_VCO2Pitch, S_VCO2Fine, S_VCO2Edge, S_VCO2PW, S_VCO2PWMDepth, S_VCO2PWMSrc, S_VCO2PitchMod, S_X40,
          S_MixVCO1, S_MixVCO2, S_MixRing, S_MixNoise, S_FEGA, S_FEGD, S_FEGS, S_FEGR, S_HPF, S_FType, S_FCut, S_FRes, S_FEGDepth, S_X54,
          S_FVel, S_FKey, S_FMod, S_AEGA, S_AEGD, S_AEGS, S_AEGR, S_Feedback, S_Volume, S_AVel, S_AMod, S_VariFxDW, S_X67, S_Count };

constexpr int kMessageSize = 1953, kCommonSize = 1640, kSceneSize = 116, kDataSize = kCommonSize + 2 * kSceneSize + 70;

struct Voice
{
    juce::String name;
    int layer = 0, sceneSel = 1, detune = 0, porta = 0, fxType = 0;
    int sc[2][S_Count] {};   // the two scenes, every value as the AN1x shows it (stored value minus its offset)
};

inline bool isPlaceholder (int i) { return i == S_X11 || i == S_X14 || i == S_X31 || i == S_X40 || i == S_X54 || i == S_X67; }
inline bool isTwoByte (int i) { return i == S_LFO1Speed || i == S_LFO2Speed || i == S_VCO1PitchMod || i == S_VCO2PitchMod || i == S_FEGDepth; }
inline const int* offsets()
{
    static const std::array<int, S_Count> t = [] { std::array<int, S_Count> a {};
        a[S_PEGSwitch] = 1; a[S_SyncModSw] = 1;
        for (int i : { S_PEGDepth, S_PEGDecay, S_SyncPitch, S_SyncDepth, S_FMDepth, S_VCO1Pitch, S_VCO2Pitch, S_VCO1Fine, S_VCO2Fine, S_VCO1PWMDepth, S_VCO2PWMDepth, S_AVel, S_AMod, S_FMod, S_FVel }) a[(size_t) i] = 64;
        a[S_FKey] = 32; a[S_FRes] = 25; a[S_LFO1Speed] = -1; a[S_LFO2Speed] = -1; a[S_VCO1PitchMod] = 128; a[S_VCO2PitchMod] = 128; a[S_FEGDepth] = 128;
        return a; }();
    return t.data();
}

inline void parseScene (const uint8_t* b, int* out)
{
    const int* off = offsets();
    for (int i = 0; i < S_Count; ++i)
    {
        if (isPlaceholder (i)) { out[i] = 0; continue; }
        const int raw = isTwoByte (i) ? b[i] * 128 + b[i + 1] : b[i];
        out[i] = raw - off[i];
    }
}

// every voice of a bank dump (other messages, a damaged message and a voice with a wrong checksum are skipped and counted)
inline std::vector<Voice> parseBank (const uint8_t* d, size_t n, int& badChecksum, int& otherMessages)
{
    std::vector<Voice> out;
    badChecksum = otherMessages = 0;
    size_t i = 0;
    while (i < n)
    {
        if (d[i] != 0xF0) { ++i; continue; }
        size_t j = i; while (j < n && d[j] != 0xF7) ++j;
        if (j >= n) break;
        const size_t len = j - i + 1;
        const uint8_t* m = d + i;
        i = j + 1;
        if (len != (size_t) kMessageSize || m[6] != 0x11) { ++otherMessages; continue; }
        int sum = 0; for (size_t k = 4; k < len - 2; ++k) sum += m[k];
        if (((-sum) & 0x7F) != m[len - 2]) { ++badChecksum; continue; }
        const uint8_t* body = m + 9;
        Voice v;
        juce::String nm;
        for (int k = 0; k < 10; ++k) if (body[k] >= 0x20 && body[k] <= 0x7e) nm << (juce::juce_wchar) body[k];
        v.name = nm;
        v.sceneSel = body[11]; v.layer = body[12]; v.detune = body[15]; v.porta = body[19]; v.fxType = body[26];
        parseScene (body + kCommonSize, v.sc[0]);
        parseScene (body + kCommonSize + kSceneSize, v.sc[1]);
        out.push_back (v);
    }
    return out;
}

inline double clampd (double x, double lo, double hi) { return juce::jmax (lo, juce::jmin (hi, x)); }
inline double round3 (double x) { return std::round (x * 1000.0) / 1000.0; }
inline double egTime (double raw, double lo, double hi) { return clampd (0.0015 * std::exp (raw / 127.0 * std::log (4000.0)), lo, hi); }   // 0..127 -> seconds, exponential (1.5 ms .. 6 s)
inline double cutHz (double raw) { return 30.0 * std::pow (20000.0 / 30.0, raw / 127.0); }
inline double hpfHz (double raw) { return 20.0 * std::pow (300.0, raw / 127.0); }   // the manual gives no frequencies for the high-pass: 20 Hz .. 6 kHz is a guess, kept gentle
inline double lfoHz (double v) { return v <= 110 ? 0.08 + 0.0845 * (v - 1) : 9.3 + 0.55 * (v - 110); }
inline int pyRound (double x) { return (int) std::nearbyint (x); }   // (round half to even, like the script that made the built-in banks)

inline int waveOf (int w, int edge, bool sync)
{
    static const int ws[5] = { 2, 3, 2, 3, 1 }, wn[4] = { 2, 3, 2, 2 };
    const int base = sync ? (w >= 0 && w < 5 ? ws[w] : 2) : (w >= 0 && w < 4 ? wn[w] : 2);
    if (edge < 20) return 0;   // a sine
    if (edge < 56) return 1;   // rounded: a triangle
    return base;
}

// the controls of the analog engine by name, as numbers (the values of the base voice at first)
struct Controls
{
    std::vector<double> v;
    explicit Controls (const Instrument& base) { for (const auto& k : vaKeys()) v.push_back ((double) k.get (base)); }
    double& operator[] (const char* key) { const auto* p = vaFindKey (key); jassert (p != nullptr); return v[(size_t) (p - vaKeys().data())]; }
};

// One scene of a voice -> controls of the analog engine. relax > 0 is the repair for a voice that rendered silent or very quiet:
// 1 = no high-pass, 2 = also a floor under the cutoff, 3 = also plain mixing (no sync / ring / FM), 4 = also a low-pass in place of a band-pass / high-pass / notch.
// silent is set when nothing is mixed in (the voice makes no sound by itself: it waits for a controller).
inline Controls mapVoice (const Voice& p, int relax, bool& silent)
{
    static const int kFilt[6] = { 0, 1, 2, 4, 3, 5 };   // LPF24 LPF18 LPF12 BPF HPF12 BEF -> ladder 24, ladder 18, LP12, BP, HP, notch
    static const int kLfoShape[21] = { 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 2, 2, 2, 5, 5, 4, 4, 3, 3, 6, 6 };
    const Instrument base = vaBase();
    Controls k (base);
    const int* s = p.sc[p.sceneSel == 2 ? 1 : 0];
    const int layer = p.layer;
    const double v1 = s[S_MixVCO1] / 127.0, v2 = s[S_MixVCO2] / 127.0, ring = s[S_MixRing] / 127.0, nz = s[S_MixNoise] / 127.0;
    const int algo = s[S_FMAlgo];
    const bool sync = algo != 0 && (std::abs (s[S_SyncPitch]) >= 1 || ((s[S_SyncSrc] == 1 || s[S_SyncSrc] == 2) && std::abs (s[S_SyncDepth]) >= 4)) && v1 >= 0.5 * v2 && v1 >= 0.05;   // (a sync master nobody mixes in is not a sync sound)
    const int w1 = waveOf (s[S_VCO1Wave], s[S_VCO1Edge], algo != 0);
    const double pw1 = clampd (s[S_VCO1PW] / 127.0, 0.05, 0.95);
    const int p1 = s[S_VCO1Pitch], p2 = s[S_VCO2Pitch];
    const int octv = (int) clampd (pyRound (p1 / 12.0), -3, 3);
    k["oct"] = octv;
    k["semi1"] = (int) clampd (p1 - 12 * octv, -24, 24);
    k["fine1"] = s[S_VCO1Fine];
    k["wave"] = w1;
    k["pw"] = w1 == 3 ? pw1 : 0.5;
    const int peD = s[S_PEGDepth], peDec = s[S_PEGDecay], peSw = s[S_PEGSwitch];
    bool syncSweep = false;

    if (sync)
    {
        k["o2m"] = 2;
        k["wave2"] = w1;
        k["pw2"] = w1 == 3 ? pw1 : 0.5;
        k["semi2"] = clampd (p1 + s[S_SyncPitch], -24, 24);
        k["fine2"] = s[S_VCO1Fine];
        k["lvl1"] = round3 (0.12 * v1);
        k["mix2"] = v1;
        if ((s[S_SyncSrc] == 1 || s[S_SyncSrc] == 2) && std::abs (s[S_SyncDepth]) >= 4)
        {
            k["pe2"] = clampd (s[S_SyncDepth] / 63.0 * 24.0, -48, 48);
            if (s[S_SyncSrc] == 1) k["pt"] = peDec != 0 ? clampd (0.01 * std::exp (std::abs (peDec) / 63.0 * std::log (150.0)), 0.01, 1.5) : 0.2;
            else k["pt"] = egTime (s[S_FEGD], 0.02, 1.5);
            syncSweep = true;
        }
    }
    else
    {
        const int w2 = waveOf (s[S_VCO2Wave], s[S_VCO2Edge], false);
        k["wave2"] = w2;
        k["pw2"] = w2 == 3 ? clampd (s[S_VCO2PW] / 127.0, 0.05, 0.95) : 0.5;
        k["semi2"] = clampd (p2, -24, 24);
        k["fine2"] = s[S_VCO2Fine];
        k["lvl1"] = v1;
        k["mix2"] = v2;
        if (ring >= 0.5 * juce::jmax (v1, v2, 0.001) && ring > 0.1)
        {
            // our ring mode is oscillator 1 faded into oscillator 1 x oscillator 2 (mix 2 = the ring part), all at the level of oscillator 1
            k["o2m"] = 1;
            k["lvl1"] = juce::jmax (v1, ring);
            k["mix2"] = clampd (ring / (ring + v1), 0.0, 1.0);
        }
        if (std::abs (s[S_FMDepth]) >= 3 && s[S_FMSrc2] == 0)
        {
            const double amt = clampd (std::abs (s[S_FMDepth]) / 63.0, 0, 1);
            if (s[S_FMSrc1] == 2) { k["fm"] = 0.05; k["fmenv"] = clampd (amt * 0.9, -1, 1); }
            else k["fm"] = round3 (amt * 0.5);
        }
    }
    k["noise"] = nz;

    // unison
    if (layer == 1 || layer == 3 || layer == 5)
    {
        k["uv"] = (s[S_PolyMode] == 1 || s[S_PolyMode] == 2) ? 3 : 2;
        k["ud"] = clampd (p.detune * 0.35, 3, 60);
        k["us"] = 0.6;
    }

    // pitch envelope (a positive decay: the note starts PEG depth semitones away and falls to its pitch)
    if (peDec > 0 && std::abs (peD) >= 1)
    {
        const double depth = clampd (peD, -48, 48);
        const double t = clampd (0.01 * std::exp (peDec / 63.0 * std::log (150.0)), 0.01, 1.5);
        if (! syncSweep) k["pt"] = t;
        if (peSw == 2 || sync) k["pe"] = depth;
        else if (peSw == 0) { k["pe"] = depth; k["pe2"] = clampd (-depth, -48, 48); }   // oscillator 1 only: cancel on oscillator 2
        else k["pe2"] = depth;                                                         // oscillator 2 only
    }

    // filter
    k["flt"] = kFilt[juce::jlimit (0, 5, s[S_FType])];
    double cut = cutHz (s[S_FCut]);
    // the envelope depth is in cutoff steps (127 steps = the whole cutoff range of about 9.4 octaves); our depth knob reaches six octaves, so a deeper sweep raises the starting cutoff to keep the peak
    const double rise = clampd (s[S_FEGDepth] / 127.0 * 8.0, -8, 8);
    if (rise > 6) cut = cut * std::pow (2.0, rise - 6);
    k["cut"] = cut;
    k["res"] = clampd (s[S_FRes] / 105.0, 0, 1);
    k["fenv"] = clampd (rise / 6.0, -1, 1);
    k["fatk"] = s[S_FEGA] > 2 ? egTime (s[S_FEGA], 0, 4) : 0;
    k["fdec"] = egTime (s[S_FEGD], 0.005, 6);
    k["fsus"] = s[S_FEGS] / 127.0;
    k["frel"] = egTime (s[S_FEGR], 0.005, 6);
    const int kt = s[S_FKey] - 32;   // (the data holds -32..63 in the shown value)
    k["fkey"] = clampd (kt / 64.0, 0, 1.5);
    k["fvel"] = clampd (s[S_FVel] / 63.0, -1, 1);
    if (relax >= 2)
    {
        cut = juce::jmax (cut, 1500.0); k["cut"] = cut;
        if (k["fenv"] < 0) k["fenv"] *= 0.3;
    }
    if (relax >= 4) { const int f = (int) k["flt"]; if (f == 3 || f == 4 || f == 5) k["flt"] = 0; }   // a band-pass / high-pass / notch main filter becomes the plain low-pass
    if (relax >= 3)
    {
        k["res"] = juce::jmin (k["res"], 0.5);
        k["o2m"] = 0;
        k["fm"] = 0; k["fmenv"] = 0;
        k["lvl1"] = juce::jmax (k["lvl1"], 0.5);
    }
    if (s[S_HPF] >= 8 && relax < 1)
    {
        const double hz = hpfHz (s[S_HPF]);
        k["f2"] = 2; k["f2m"] = 0; k["r2"] = 0.0;
        // our filter 2 follows filter 1 (it is an offset from it), the AN1x high-pass stays where it is: aim at the middle of the sweep and stay clearly below the low-pass
        const double mid = cut * std::pow (2.0, clampd (rise, -6, 6) / 2.0);
        k["f2o"] = clampd (std::log2 (hz / mid), -4, -1.2);
    }

    // amplifier
    k["a"] = s[S_AEGA] > 2 ? egTime (s[S_AEGA], 0, 4) : 0.001;
    k["d"] = egTime (s[S_AEGD], 0.001, 6);
    k["s"] = s[S_AEGS] / 127.0;
    k["r"] = egTime (s[S_AEGR], 0.002, 6);
    k["avel"] = clampd (0.4 + s[S_AVel] / 63.0 * 0.6, 0, 1);
    k["drive"] = clampd (s[S_Feedback] / 127.0 * 0.55, 0, 1);

    // LFOs: LFO 1 gets the strongest of vibrato / wah / tremolo, LFO 2 the pulse width (LFO 1 or 2 as the source) or the second one
    const double l1hz = clampd (lfoHz (s[S_LFO1Speed]), 0.05, 30);
    const int l1shape = kLfoShape[juce::jlimit (0, 20, s[S_LFO1Wave])];
    const double l2hz = clampd (lfoHz (s[S_LFO2Speed]), 0.01, 30);
    const double pitchD = juce::jmax (std::abs (s[S_VCO1PitchMod]), std::abs (s[S_VCO2PitchMod])) / 127.0;
    std::vector<std::tuple<double, int, double>> cand;   // (weight, our target, depth)
    if (pitchD > 0.02) cand.emplace_back (pitchD * 4.0, 0, clampd (pitchD * 4.0, 0, 1));
    if (std::abs (s[S_FMod]) / 63.0 > 0.06) cand.emplace_back (std::abs (s[S_FMod]) / 63.0, 1, clampd (std::abs (s[S_FMod]) / 63.0, 0, 1));
    if (std::abs (s[S_AMod]) / 63.0 > 0.06) cand.emplace_back (std::abs (s[S_AMod]) / 63.0 * 0.8, 2, clampd (std::abs (s[S_AMod]) / 63.0, 0, 1));
    std::sort (cand.begin(), cand.end(), std::greater<std::tuple<double, int, double>>());
    bool havePw = false; int pwD = 0, pwS = 0;
    const int pwDepth[2] = { s[S_VCO1PWMDepth], s[S_VCO2PWMDepth] }, pwSrc[2] = { s[S_VCO1PWMSrc], s[S_VCO2PWMSrc] };
    const int pwWave[2] = { (int) k["wave"], (int) k["wave2"] };
    for (int o = 0; o < 2; ++o)
        if (std::abs (pwDepth[o]) >= 6 && pwSrc[o] >= 3 && pwSrc[o] <= 6 && pwWave[o] == 3 && (! havePw || std::abs (pwDepth[o]) > std::abs (pwD))) { havePw = true; pwD = pwDepth[o]; pwS = pwSrc[o]; }
    if (! cand.empty())
    {
        k["l1t"] = std::get<1> (cand[0]); k["l1d"] = std::get<2> (cand[0]); k["l1r"] = l1hz; k["l1s"] = l1shape;
        k["lfade"] = s[S_LFODelay] > 6 ? clampd (std::pow (s[S_LFODelay] / 127.0, 2.0) * 5.0, 0, 5) : 0;
    }
    if (havePw)
    {
        k["l2t"] = 0; k["l2d"] = clampd (std::abs (pwD) / 63.0 * 1.2, 0, 1);
        if (pwS == 3) { k["l2r"] = l1hz; k["l2s"] = l1shape; }
        else { k["l2r"] = clampd (l2hz * (pwS == 6 ? 1.1 : 1.0), 0.01, 30); k["l2s"] = 1; }
    }
    else if (cand.size() > 1)
    {
        const int t = std::get<1> (cand[1]);
        k["l2t"] = t == 0 ? 1 : t == 1 ? 2 : 3;
        k["l2d"] = std::get<2> (cand[1]); k["l2r"] = l1hz; k["l2s"] = l1shape;
    }

    // portamento
    if (p.porta != 0 && s[S_PortaTime] > 0) k["glide"] = clampd (0.004 + std::pow (s[S_PortaTime] / 127.0, 2.0) * 0.4, 0, 1);

    // the vari effect: chorus-like effects -> chorus, distortion-like -> drive
    const int fx = p.fxType;
    const double wet = clampd ((s[S_VariFxDW] - 1) / 126.0, 0, 1);
    if (fx >= 0 && fx <= 3 && wet > 0.05) k["chorus"] = round3 (clampd (wet * 0.85, 0, 1));
    else if (fx == 4 && wet > 0.05) k["chorus"] = round3 (clampd (wet * 0.4, 0, 1));
    else if ((fx == 11 || fx == 12 || fx == 13) && wet > 0.05) { k["drive"] = clampd (k["drive"] + wet * 0.5, 0, 1); k["drvm"] = fx == 11 ? 1 : fx == 12 ? 0 : 3; }
    silent = juce::jmax (v1, v2, ring, nz) < 0.02;
    return k;
}

inline std::string formatKey (const VaKey& key, double v)
{
    v = clampd (v, (double) key.lo, (double) key.hi);
    if (key.isInt || std::strcmp (key.key, "cut") == 0) return std::to_string ((long long) std::nearbyint (v));
    char buf[48]; std::snprintf (buf, sizeof buf, "%.3f", v);
    std::string s = buf;
    while (! s.empty() && s.back() == '0') s.pop_back();
    while (! s.empty() && s.back() == '.') s.pop_back();
    if (s.rfind ("0.", 0) == 0) s = s.substr (1);
    else if (s.rfind ("-0.", 0) == 0) s = "-" + s.substr (2);
    return s.empty() || s == "-0" ? "0" : s;
}

// "key=value ..." for the controls that differ from the base voice (the form of the built-in presets)
inline std::string paramsOf (const Controls& k)
{
    static const Controls base (vaBase());
    std::string out;
    const auto& keys = vaKeys();
    for (size_t i = 0; i < keys.size(); ++i)
    {
        const auto& key = keys[i];
        if (std::strcmp (key.key, "gain") == 0) continue;
        const double v = clampd (k.v[i], (double) key.lo, (double) key.hi), b = base.v[i];
        if (key.isInt) { if (std::nearbyint (v) == std::nearbyint (b)) continue; }
        else if (std::abs (v - b) < (std::strcmp (key.key, "cut") == 0 ? 0.5 : 0.0008)) continue;
        if (! out.empty()) out += ' ';
        out += key.key; out += '='; out += formatKey (key, v);
    }
    return out;
}

// the name a voice gets: printable characters only, no quotes, at most 22 characters; an empty name, "Q" and "Init..." are not presets
inline juce::String cleanName (const juce::String& raw)
{
    juce::String n;
    for (auto c : raw) if (c >= 0x20 && c <= 0x7e) n << c;
    n = n.trim();
    juce::StringArray parts; parts.addTokens (n, " ", "");
    parts.removeEmptyStrings();
    n = parts.joinIntoString (" ");
    n = n.replaceCharacter ('"', '\'').replaceCharacter ('\\', '/');
    if (n.isEmpty() || n == "Q" || n.startsWithIgnoreCase ("init")) return {};
    return n.substring (0, 22);
}
}

// ---------------------------------------------------------------- importing a bank
struct VaImportItem { juce::String name, params; float gain = 0.3f; };
struct VaImportReport
{
    int voices = 0, added = 0, unnamed = 0, silent = 0, duplicates = 0, badChecksum = 0, otherMessages = 0, repaired = 0;
    juce::String text() const
    {
        juce::String t = juce::String (added) + " preset" + (added == 1 ? "" : "s") + " added from " + juce::String (voices) + " voice" + (voices == 1 ? "" : "s") + ".";
        if (duplicates > 0) t << " " << duplicates << " identical after translation.";
        if (unnamed > 0) t << " " << unnamed << " unnamed or Init.";
        if (silent > 0) t << " " << silent << " silent (nothing mixed in).";
        if (badChecksum > 0) t << " " << badChecksum << " with a wrong checksum skipped.";
        if (repaired > 0) t << " " << repaired << " simplified to make them audible.";
        return t;
    }
};

// Translates the voices of one bank dump; the result is not added to the preset list yet (vaImportCommit). Names are made unique against every preset that exists
// (and each other). progress(done, total) may return false to stop.
inline std::vector<VaImportItem> vaImportBank (const void* data, size_t size, VaImportReport& rep, const std::function<bool (int, int)>& progress = {})
{
    std::vector<VaImportItem> out;
    rep = {};
    const auto voices = an1x::parseBank ((const uint8_t*) data, size, rep.badChecksum, rep.otherMessages);
    rep.voices = (int) voices.size();
    std::set<juce::String> used;
    for (int i = 0; i < vaNumPresets(); ++i) used.insert (juce::String (vaPresetName (i)).toLowerCase());
    std::set<std::string> seen;
    int done = 0;
    for (const auto& v : voices)
    {
        if (progress && ! progress (done++, (int) voices.size())) break;
        juce::String nm = an1x::cleanName (v.name);
        if (nm.isEmpty()) { ++rep.unnamed; continue; }
        bool silent = false;
        const auto k0 = an1x::mapVoice (v, 0, silent);
        if (silent) { ++rep.silent; continue; }
        const std::string ps0 = an1x::paramsOf (k0);
        if (! seen.insert (ps0).second) { ++rep.duplicates; continue; }   // two voices that translate to the same sound are one preset
        const juce::String baseName = nm;
        for (int n = 2; used.count (nm.toLowerCase()) != 0; ++n) nm = baseName.substring (0, 20) + " " + juce::String (n);
        used.insert (nm.toLowerCase());
        std::string ps = ps0; float gain = 1.0f;
        for (int relax = 0; relax <= 4; ++relax)
        {
            if (relax > 0) { bool s2 = false; ps = an1x::paramsOf (an1x::mapVoice (v, relax, s2)); }
            Instrument in = vaBase(); vaApplyParams (in, ps.c_str());
            const float g = vaImportRawGain (in, nm);
            gain = juce::jlimit (0.02f, 1.5f, g);
            if (! (g > 1.5f || g < 0.02f)) { if (relax > 0) ++rep.repaired; break; }   // loud enough: done; too quiet (or silent): simplify and measure again
            if (relax == 4) ++rep.repaired;
        }
        out.push_back ({ nm, juce::String (ps), std::round (gain * 10000.0f) / 10000.0f });
    }
    rep.added = (int) out.size();
    return out;
}

// puts the translated presets into a new bank of the user's presets; returns the number of that bank (as a category), or -1 when there was nothing to add
inline int vaImportCommit (const std::vector<VaImportItem>& items, const juce::String& bankName)
{
    if (items.empty()) return -1;
    const int b = vaUserAddBank (bankName);
    for (const auto& it : items) vaUserAddPreset (b, it.name, it.params, it.gain);
    return kVaFirstUserCategory + b;
}

// ---------------------------------------------------------------- the user's presets in a file (kept between runs)
inline juce::File& vaUserFileOverride() { static juce::File f; return f; }   // the self-test points this at a temporary file
inline juce::File vaUserFile()
{
    const auto& o = vaUserFileOverride();
    return o != juce::File() ? o : juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("TrackerDAW").getChildFile ("analog_user_presets.json");
}
inline bool& vaUserLoadedFlag() { static bool b = false; return b; }

inline bool vaUserSave()
{
    const auto f = vaUserFile();
    const auto& u = vaUser();
    if (u.presets.empty()) { if (f.existsAsFile()) f.deleteFile(); return true; }
    juce::Array<juce::var> banks;
    for (int b = 0; b < (int) u.banks.size(); ++b)
    {
        juce::Array<juce::var> list;
        for (const auto& p : u.presets)
            if (p.bank == b)
            {
                auto* o = new juce::DynamicObject();
                o->setProperty ("name", juce::String (p.name)); o->setProperty ("params", juce::String (p.params)); o->setProperty ("gain", (double) p.gain);
                list.add (juce::var (o));
            }
        auto* bo = new juce::DynamicObject();
        bo->setProperty ("name", juce::String (u.banks[(size_t) b])); bo->setProperty ("presets", list);
        banks.add (juce::var (bo));
    }
    auto* root = new juce::DynamicObject();
    root->setProperty ("version", 1); root->setProperty ("banks", banks);
    f.getParentDirectory().createDirectory();
    return f.replaceWithText (juce::JSON::toString (juce::var (root)));
}

// Replaces the list of user presets with the saved one (a damaged file gives what is readable; a preset with an unknown key or an out-of-range value is dropped). Returns how many were loaded.
inline int vaUserLoad()
{
    vaUserClear();
    vaUserLoadedFlag() = true;
    const auto v = juce::JSON::parse (vaUserFile());
    if (! v.isObject()) return 0;
    std::set<juce::String> used;
    for (int i = 0; i < kVaNumPresets; ++i) used.insert (juce::String (vaPresetName (i)).toLowerCase());
    int n = 0;
    if (auto* banks = v["banks"].getArray())
        for (const auto& bv : *banks)
        {
            int bank = -1;
            if (auto* list = bv["presets"].getArray())
                for (const auto& pv : *list)
                {
                    juce::String nm = pv["name"].toString().trim().substring (0, 26), ps = pv["params"].toString();
                    if (nm.isEmpty() || ps.length() > 3000) continue;
                    Instrument tmp; if (! vaApplyParams (tmp, ps.toRawUTF8(), nullptr, true)) continue;
                    const juce::String baseName = nm;
                    for (int k = 2; used.count (nm.toLowerCase()) != 0; ++k) nm = baseName.substring (0, 22) + " " + juce::String (k);
                    used.insert (nm.toLowerCase());
                    if (bank < 0) bank = vaUserAddBank (bv["name"].toString());
                    vaUserAddPreset (bank, nm, ps, pv.hasProperty ("gain") ? (float) (double) pv["gain"] : 0.3f);
                    ++n;
                }
        }
    return n;
}
inline void vaUserEnsureLoaded() { if (! vaUserLoadedFlag()) vaUserLoad(); }
}
