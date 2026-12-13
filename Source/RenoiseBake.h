#pragma once
#include "Song.h"
#include <cmath>
#include <map>
#include <vector>
#include <algorithm>

// Renders the sound of a Renoise instrument for one note (0.3.190): every sample layer that is mapped to the note, its modulation set
// (envelopes, faders, LFOs, filter) and its sample effect chain (with the sends between chains and the LFO / Hydra devices that move the
// effects). The importer puts the result in a zone of a sampler instrument, so the notes of an imported song stay ordinary, editable notes.
// The effects are this program's own versions of Renoise's: close, not identical.
namespace tk
{
namespace rns
{
constexpr double kRate = 44100.0;
constexpr int kBlock = 32;

// Renoise's stored 0..1 numbers (read off Renoise 3.5.4)
inline double filterHz (double x) { return 22050.0 * (std::pow (100.0, juce::jlimit (0.0, 1.0, x)) - 1.0) / 99.0; }
inline double ringHz (double x) { return 22050.0 * (std::pow (20000.0, juce::jlimit (0.0, 1.0, x)) - 1.0) / 19999.0; }
inline double ahdsrSec (double x) { return x * x * x * 60.0; }
inline double faderSec (double x) { return x * x * x * 32.0; }

// The progress (0..1) of a fader at the part u (0..1) of its time, per "Scaling"
inline double faderShape (const juce::String& scaling, double u)
{
    u = juce::jlimit (0.0, 1.0, u);
    // "Log Slow" from 1 to 0 as Renoise draws it
    auto logSlow = [] (double t)
    {
        static const double pt[][2] = { { 0.0, 1.0 }, { 0.007, 0.93 }, { 0.02, 0.818 }, { 0.06, 0.715 }, { 0.133, 0.612 }, { 0.233, 0.51 }, { 0.34, 0.431 },
                                        { 0.46, 0.352 }, { 0.6, 0.259 }, { 0.733, 0.167 }, { 0.867, 0.082 }, { 0.93, 0.044 }, { 1.0, 0.0 } };
        for (int i = 1; i < 13; ++i)
            if (t <= pt[i][0]) return 1.0 - (pt[i - 1][1] + (pt[i][1] - pt[i - 1][1]) * (t - pt[i - 1][0]) / (pt[i][0] - pt[i - 1][0]));
        return 1.0;
    };
    auto logFast = [&] (double t) { const double v = 1.0 - logSlow (t); return 1.0 - v * v; };
    if (scaling.equalsIgnoreCase ("Log Slow")) return logSlow (u);
    if (scaling.equalsIgnoreCase ("Log Fast")) return logFast (u);
    if (scaling.equalsIgnoreCase ("Exp Slow")) return 1.0 - logSlow (1.0 - u);
    if (scaling.equalsIgnoreCase ("Exp Fast")) return 1.0 - logFast (1.0 - u);
    return u;
}

//==============================================================================
struct Dev
{
    juce::String type;                          // the XML tag without "Device" / "ModulationDevice"
    std::map<juce::String, juce::String> v;     // every setting as text
    std::vector<std::pair<double, double>> pts; // the points of its envelope (position, value)
    bool active = true;
    juce::String str (const char* k, const char* def = "") const { auto it = v.find (k); return it == v.end() ? juce::String (def) : it->second; }
    double num (const char* k, double def = 0.0) const { auto it = v.find (k); return it == v.end() || it->second.isEmpty() ? def : it->second.getDoubleValue(); }
    bool flag (const char* k) const { return str (k).equalsIgnoreCase ("true"); }
};

inline void readPoints (const juce::XmlElement& e, std::vector<std::pair<double, double>>& out)
{
    for (auto* c = e.getFirstChildElement(); c != nullptr; c = c->getNextElement())
    {
        if (c->hasTagName ("Point"))
        {
            const auto t = c->getAllSubText().trim();
            out.push_back ({ t.upToFirstOccurrenceOf (",", false, false).getDoubleValue(), t.fromFirstOccurrenceOf (",", false, false).getDoubleValue() });
        }
        else readPoints (*c, out);
    }
}

// An element that holds only text (JUCE keeps the text as a child element of its own)
inline bool isPlain (const juce::XmlElement& e) { return e.getFirstChildElement() == nullptr || e.getFirstChildElement()->isTextElement(); }

inline Dev readDev (const juce::XmlElement& e)
{
    Dev d;
    d.type = e.getTagName().replace ("ModulationDevice", "").replace ("Device", "");
    if (d.type.startsWith ("Sample") && d.type != "SampleMixer") d.type = d.type.substring (6);
    for (auto* c = e.getFirstChildElement(); c != nullptr; c = c->getNextElement())
    {
        const auto tag = c->getTagName();
        if (auto* val = c->getChildByName ("Value")) d.v[tag] = val->getAllSubText().trim();
        else if (isPlain (*c)) d.v[tag] = c->getAllSubText().trim();
        else if (tag == "Nodes" || tag == "CustomEnvelope" || tag == "Envelope")
        {
            readPoints (*c, d.pts);
            for (auto* g = c->getFirstChildElement(); g != nullptr; g = g->getNextElement())
                if (isPlain (*g)) d.v[tag + "." + g->getTagName()] = g->getAllSubText().trim();
        }
    }
    d.active = d.num ("IsActive", 1.0) > 0.5;
    return d;
}

struct Sample
{
    juce::AudioBuffer<float> audio;
    double rate = 44100.0;
    juce::String name;
    float volume = 1.0f, pan = 0.5f;
    int transpose = 0, finetune = 0, base = 48, lo = 0, hi = 119, vlo = 0, vhi = 127;
    int loop = 0, ls = 0, le = 0;     // 0 off, 1 forward, 2 backward, 3 ping-pong
    int mod = -1, chain = -1;
    int nna = 0;                      // what a new note does to this one: 0 cut, 1 note off, 2 continue
    bool beatSync = false; int syncLines = 16;
    bool keyToPitch = true, velToVol = true, noteOnLayer = true, alias = false;
    std::vector<int> slices;
};

struct ModSet { std::vector<Dev> devs; int filterType = 0, bank = 3; };
struct Chain { std::vector<Dev> devs; };

struct PNote { int col = 0, note = kNone, vol = kNone, delay = 0; juce::String volCmd, sfx; int sfxVal = 0; juce::String panCmd; };
struct PLine { std::vector<PNote> notes; std::vector<std::pair<juce::String, int>> fx; };
struct Phrase { int lpb = 4, lines = 0, startLine = 0; bool loops = true; std::vector<PLine> data; };

struct Instr
{
    juce::String name;
    std::vector<Sample> samples;
    std::vector<ModSet> mods;
    std::vector<Chain> chains;
    float volume = 1.0f;
    int transpose = 0;
    bool mono = false;
    std::vector<Phrase> phrases;
    int phrase = -1;                  // the phrase every note plays (Renoise "Program" mode); -1 = notes play the samples

    bool velTracking (int mod) const
    {
        if (mod >= 0 && mod < (int) mods.size())
            for (auto& d : mods[(size_t) mod].devs) if (d.type == "VelocityTracking" && d.active) return true;
        return false;
    }
};

//==============================================================================
// Modulation: the value of every target at a time after the note started
struct ModOut { double vol = 1.0, pan = 0.0, pitch = 0.0, cutoff = 1.0, res = 0.0, drive = 0.0; };

// pos: where the faders and envelopes start (0..1 of their length, the "0Exx" command)
inline ModOut modAt (const ModSet* m, double t, double lineSec, double pos01 = 0.0)
{
    ModOut o;
    if (m == nullptr) return o;
    double range = 12.0;
    for (const auto& d : m->devs)
        if (d.type == "SampleMixer")
        {
            o.vol = d.num ("Volume", 1.0); o.pan = d.num ("Panning", 0.0); o.pitch = d.num ("Pitch", 0.0);
            range = d.num ("PitchModulationRange", 12.0);
            o.cutoff = d.num ("Cutoff", 127.0) / 127.0; o.res = d.num ("Resonance", 0.0) / 127.0; o.drive = d.num ("Drive", 0.0);
        }
    for (const auto& d : m->devs)
    {
        if (! d.active || d.type == "SampleMixer" || d.type == "VelocityTracking" || d.type == "Stepper" || d.type == "KeyTracking") continue;
        const auto target = d.str ("Target", "Volume");
        const bool bipolar = d.flag ("Bipolar");
        double x = 0.0;
        if (d.type == "Ahdsr")
        {
            const double a = ahdsrSec (d.num ("Attack")), h = ahdsrSec (d.num ("Hold")), dc = ahdsrSec (d.num ("Decay")), s = d.num ("Sustain", 1.0);
            if (t < a) x = t / a;
            else if (t < a + h) x = 1.0;
            else if (t < a + h + dc) x = 1.0 + (s - 1.0) * (t - a - h) / dc;
            else x = s;
        }
        else if (d.type == "Fader")
        {
            const double delay = faderSec (d.num ("Delay")), dur = faderSec (d.num ("Duration"));
            const double ft = t + pos01 * (delay + dur);
            if (ft < delay) continue;   // (before its delay a fader does nothing)
            const double from = d.num ("From", 1.0), to = d.num ("To", 0.0);
            x = from + (to - from) * faderShape (d.str ("Scaling", "Linear"), dur > 0.0 ? (ft - delay) / dur : 1.0);
            if (bipolar) x = x * 2.0 - 1.0;
        }
        else if (d.type == "Operand") x = d.num ("Value", 0.0) - (bipolar ? 1.0 : 0.0);   // (a bipolar operand rests at 1: measured against Renoise's render of the demo song)
        else if (d.type == "Lfo")
        {
            const auto mode = d.str ("Mode", "Sin");
            if (mode.equalsIgnoreCase ("Random")) continue;   // (a different value for every note: cannot be part of one rendered sound)
            const double period = juce::jmax (0.02, d.flag ("TempoSynced") ? d.num ("Frequency") * 64.0 * lineSec : ahdsrSec (d.num ("Frequency", 0.4)));
            const double w = std::sin (juce::MathConstants<double>::twoPi * (t / period + d.num ("Dephase") / 360.0));
            x = bipolar ? w * d.num ("Amplitude") : (0.5 + 0.5 * w) * d.num ("Amplitude");
        }
        else if (d.type == "Envelope")
        {
            if (d.pts.empty()) continue;
            // tempo synced envelopes count 1/32 lines, free ones milliseconds
            const double pos = (d.flag ("TempoSynced") ? t / lineSec * 32.0 : t * 1000.0) + pos01 * d.pts.back().first;
            x = d.pts.front().second;
            for (size_t i = 1; i < d.pts.size(); ++i)
            {
                if (pos >= d.pts[i].first) { x = d.pts[i].second; continue; }
                if (pos > d.pts[i - 1].first) x = d.pts[i - 1].second + (d.pts[i].second - d.pts[i - 1].second) * (pos - d.pts[i - 1].first) / juce::jmax (1.0e-9, d.pts[i].first - d.pts[i - 1].first);
                break;
            }
        }
        else continue;
        const auto op = d.str ("Operator", "*");
        double* dst = target == "Volume" ? &o.vol : target == "Panning" ? &o.pan : target == "Pitch" ? &o.pitch
                    : target == "Cutoff" ? &o.cutoff : target == "Resonance" ? &o.res : target == "Drive" ? &o.drive : nullptr;
        if (dst == nullptr) continue;
        if (dst == &o.pitch) x *= range;
        if (op == "+") *dst += x;
        else if (op == "-") *dst -= x;
        else if (op == "/") { if (std::abs (x) > 1.0e-6) *dst /= x; }
        else *dst *= x;
    }
    o.vol = juce::jlimit (0.0, 4.0, o.vol);
    o.pan = juce::jlimit (-1.0, 1.0, o.pan);
    o.cutoff = juce::jlimit (0.0, 1.0, o.cutoff);
    o.res = juce::jlimit (0.0, 1.0, o.res);
    o.drive = juce::jlimit (0.0, 1.0, o.drive);
    return o;
}

//==============================================================================
// Filters and effects
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1[2] {}, z2[2] {};
    enum Kind { LP, HP, BP, Notch, Peak, LowShelf, HighShelf, AllPass };
    void set (Kind k, double f, double q, double dB = 0.0)
    {
        f = juce::jlimit (10.0, kRate * 0.49, f); q = juce::jmax (0.05, q);
        const double w = juce::MathConstants<double>::twoPi * f / kRate, c = std::cos (w), s = std::sin (w), al = s / (2.0 * q), A = std::pow (10.0, dB / 40.0);
        double n0 = 1, n1 = 0, n2 = 0, d0 = 1, d1 = 0, d2 = 0;
        switch (k)
        {
            case LP: n0 = (1 - c) / 2; n1 = 1 - c; n2 = n0; d0 = 1 + al; d1 = -2 * c; d2 = 1 - al; break;
            case HP: n0 = (1 + c) / 2; n1 = -(1 + c); n2 = n0; d0 = 1 + al; d1 = -2 * c; d2 = 1 - al; break;
            case BP: n0 = al; n1 = 0; n2 = -al; d0 = 1 + al; d1 = -2 * c; d2 = 1 - al; break;
            case Notch: n0 = 1; n1 = -2 * c; n2 = 1; d0 = 1 + al; d1 = -2 * c; d2 = 1 - al; break;
            case Peak: n0 = 1 + al * A; n1 = -2 * c; n2 = 1 - al * A; d0 = 1 + al / A; d1 = -2 * c; d2 = 1 - al / A; break;
            case AllPass: n0 = 1 - al; n1 = -2 * c; n2 = 1 + al; d0 = 1 + al; d1 = -2 * c; d2 = 1 - al; break;
            case LowShelf: case HighShelf:
            {
                const double sh = k == LowShelf ? 1.0 : -1.0, sq = 2.0 * std::sqrt (A) * (s / std::sqrt (2.0));
                n0 = A * ((A + 1) - sh * (A - 1) * c + sq); n1 = sh * 2 * A * ((A - 1) - sh * (A + 1) * c); n2 = A * ((A + 1) - sh * (A - 1) * c - sq);
                d0 = (A + 1) + sh * (A - 1) * c + sq; d1 = -sh * 2 * ((A - 1) + sh * (A + 1) * c); d2 = (A + 1) + sh * (A - 1) * c - sq;
                break;
            }
        }
        b0 = n0 / d0; b1 = n1 / d0; b2 = n2 / d0; a1 = d1 / d0; a2 = d2 / d0;
    }
    float run (int ch, float x)
    {
        const double y = b0 * x + z1[ch];
        z1[ch] = b1 * x - a1 * y + z2[ch];
        z2[ch] = b2 * x - a2 * y;
        return (float) y;
    }
};

// The magnitude (linear) of a biquad at a frequency: the importer fits the track equaliser to the response of Renoise's
inline double magnitude (const Biquad& q, double f)
{
    const double w = juce::MathConstants<double>::twoPi * f / kRate;
    const double nr = q.b0 + q.b1 * std::cos (w) + q.b2 * std::cos (2 * w), ni = -(q.b1 * std::sin (w) + q.b2 * std::sin (2 * w));
    const double dr = 1.0 + q.a1 * std::cos (w) + q.a2 * std::cos (2 * w), di = -(q.a1 * std::sin (w) + q.a2 * std::sin (2 * w));
    return std::sqrt ((nr * nr + ni * ni) / juce::jmax (1.0e-20, dr * dr + di * di));
}

inline double octQ (double bw) { const double p = std::pow (2.0, juce::jlimit (0.05, 6.0, bw)); return std::sqrt (p) / (p - 1.0); }

// The biquads of an equaliser device (EQ 5, EQ 10, Mixer EQ)
inline std::vector<Biquad> eqBands (const Dev& d)
{
    std::vector<Biquad> r;
    if (d.type == "MixerEq")
    {
        Biquad lo, mid, hi;
        lo.set (Biquad::LowShelf, 250.0, 0.707, d.num ("LowGain"));
        mid.set (Biquad::Peak, 200.0 * std::pow (40.0, d.num ("MidFreq", 0.5)), 0.4 + d.num ("MidQ", 0.5), d.num ("MidGain"));
        hi.set (Biquad::HighShelf, 4000.0, 0.707, d.num ("HiGain"));
        r = { lo, mid, hi };
        return r;
    }
    const int n = d.type == "Eq10" ? 10 : 5;
    for (int i = 0; i < n; ++i)
    {
        const double g = d.num (("Gain" + juce::String (i)).toRawUTF8()), f = d.num (("Frequency" + juce::String (i)).toRawUTF8(), 1000.0);
        const double bw = d.num (("BandWidth" + juce::String (i)).toRawUTF8(), 1.0);
        if (std::abs (g) < 0.05) continue;
        Biquad b;
        if (i == 0) b.set (Biquad::LowShelf, f, 0.707, g);
        else if (i == n - 1) b.set (Biquad::HighShelf, f, 0.707, g);
        else b.set (Biquad::Peak, f, octQ (bw), g);
        r.push_back (b);
    }
    return r;
}

// The parameter a number of a meta device (LFO, Hydra) stands for
inline const char* paramName (const juce::String& type, int n)
{
    auto pick = [n] (std::initializer_list<const char*> l) -> const char* { return n >= 1 && n <= (int) l.size() ? *(l.begin() + (n - 1)) : nullptr; };
    if (type == "Filter3") return pick ({ "Type", "Frequency", "Q", "Gain" });
    if (type == "AnalogFilter") return pick ({ "Type", "Cutoff", "Resonance", "Inertia", "Drive" });
    if (type == "DigitalFilter") return pick ({ "Type", "Cutoff", "Q", "Ripple" });
    if (type == "RingMod") return pick ({ "OscillatorType", "Frequency", "Amount" });
    if (type == "Lofi2") return pick ({ "Bits", "Rate", "Noise", "WetOut", "DryOut" });
    if (type == "Hydra") return pick ({ "InputValue" });
    if (type == "Gainer") return pick ({ "Volume", "Panning" });
    if (type == "Lfo") return pick ({ "DestTrack", "DestEffect", "DestParameter", "Amplitude", "Offset", "Frequency" });
    return nullptr;
}

// What the 0..1 value of a meta device (or of a pattern command) means for a setting
inline double fromNorm (const juce::String& type, const juce::String& name, double n)
{
    if (type == "Gainer" && name == "Volume") return n * 4.0;
    if (type == "Lfo" && name == "Frequency") return n * 15.0;
    if (type == "Lfo" && name == "Offset") return n - 0.5;
    return n;
}

// An LFO device: the (normalised) value it writes at a phase (in cycles; Renoise shows 60 / Frequency lines per cycle)
inline double lfoAt (const Dev& d, double ph)
{
    const bool once = d.flag ("CustomEnvelopeOneShot");
    ph = once ? juce::jmin (ph, 1.0) : ph - std::floor (ph);
    double w = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * ph);
    const int type = (int) d.num ("Type", 0.0);
    if (type == 1) w = ph;
    else if (type == 2) w = 1.0 - ph;
    else if (type == 3) w = ph < 0.5 ? 1.0 : 0.0;
    else if (type == 4 && ! d.pts.empty())
    {
        const double len = juce::jmax (1.0, d.num ("CustomEnvelope.Length", 64.0)), pos = ph * len;
        w = d.pts.front().second;
        for (size_t i = 1; i < d.pts.size(); ++i)
        {
            if (pos >= d.pts[i].first) { w = d.pts[i].second; continue; }
            if (pos > d.pts[i - 1].first) w = d.pts[i - 1].second + (d.pts[i].second - d.pts[i - 1].second) * (pos - d.pts[i - 1].first) / juce::jmax (1.0e-9, d.pts[i].first - d.pts[i - 1].first);
            break;
        }
    }
    return juce::jlimit (0.0, 1.0, 0.5 + d.num ("Offset") + d.num ("Amplitude", 1.0) * (w - 0.5));
}

// One device of a chain while it runs
struct Run
{
    Dev d;
    Biquad bq[10];
    std::vector<Biquad> eq;
    std::vector<float> dl[2];
    int dw = 0;
    double ph = 0.0, env = 0.0;
    float hold[2] {}, lp[2] {}, fb[2] {};
    double holdPh = 1.0;
    unsigned rng = 0x12345678u;
    std::unique_ptr<juce::Reverb> verb;

    float rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (float) (rng & 0xffffff) / 8388608.0f - 1.0f; }

    void filterBlock (float* const* x, int n, Biquad::Kind kind, double hz, double q, int stages, double res, double dB = 0.0)
    {
        static const double bw4[2] = { 0.5412, 1.3066 }, bw8[4] = { 0.5098, 0.6013, 0.9000, 2.5629 };
        for (int s = 0; s < stages; ++s)
        {
            double sq = q;
            if (kind == Biquad::LP || kind == Biquad::HP)
            {
                sq = stages == 4 ? bw8[s] : stages == 2 ? bw4[s] : 0.707;
                if (s == stages - 1) sq += res * 8.0;
            }
            bq[s].set (kind, hz, sq, dB);
        }
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
                for (int s = 0; s < stages; ++s) x[c][i] = bq[s].run (c, x[c][i]);
    }

    void process (float* const* x, int n, double t, double lineSec)
    {
        const auto& ty = d.type;
        if (ty == "Gainer")
        {
            const float g = (float) d.num ("Volume", 1.0), p = (float) d.num ("Panning", 0.5) * 2.0f - 1.0f;
            const float gl = g * (p > 0 ? 1.0f - p : 1.0f) * (d.flag ("LPhaseInvert") ? -1.0f : 1.0f), gr = g * (p < 0 ? 1.0f + p : 1.0f) * (d.flag ("RPhaseInvert") ? -1.0f : 1.0f);
            for (int i = 0; i < n; ++i) { x[0][i] *= gl; x[1][i] *= gr; }
        }
        else if (ty == "Filter3")
        {
            static const Biquad::Kind k[6] = { Biquad::LP, Biquad::HighShelf, Biquad::BP, Biquad::Notch, Biquad::LowShelf, Biquad::HP };
            const int type = juce::jlimit (0, 5, (int) d.num ("Type"));
            const double q = d.num ("Q", 0.7), res = juce::jlimit (0.0, 1.0, q / 14.0);
            const bool shelf = type == 1 || type == 4;
            filterBlock (x, n, k[type], filterHz (d.num ("Frequency", 1.0)), type == 3 ? q : type == 2 ? juce::jmax (0.7, q * 0.5) : 0.707, shelf ? 1 : 2, res, shelf ? d.num ("Gain") : 0.0);
        }
        else if (ty == "DigitalFilter")
        {
            const int type = (int) d.num ("Type");
            const auto model = d.str ("Model");
            const int stages = model.contains ("8n") ? 4 : model.contains ("2n") ? 1 : 2;
            filterBlock (x, n, type == 3 || type == 1 ? Biquad::HP : type == 2 ? Biquad::BP : Biquad::LP, filterHz (d.num ("Cutoff", 1.0)), 0.707, stages, 0.0);
        }
        else if (ty == "AnalogFilter")
        {
            const int stages = d.str ("Model").startsWith ("2P") ? 1 : 2;
            const double drive = d.num ("Drive");
            if (drive > 0.001)
            {
                const float g = (float) (1.0 + drive * 4.0), nm = 1.0f / g;
                for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) x[c][i] = std::tanh (x[c][i] * g) * (nm + (1.0f - nm) * 0.7f);
            }
            filterBlock (x, n, (int) d.num ("Type") == 2 ? Biquad::HP : (int) d.num ("Type") == 1 ? Biquad::BP : Biquad::LP, filterHz (d.num ("Cutoff", 1.0)), 0.707, stages, d.num ("Resonance") * 0.8);
        }
        else if (ty == "Eq5" || ty == "Eq10" || ty == "MixerEq")
        {
            if (eq.empty()) eq = eqBands (d);
            for (auto& b : eq) for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) x[c][i] = b.run (c, x[c][i]);
        }
        else if (ty == "RingMod")
        {
            const double f = ringHz (d.num ("Frequency", 0.5)), am = d.num ("Amount", 1.0);
            const int type = (int) d.num ("OscillatorType");
            for (int i = 0; i < n; ++i)
            {
                const double p = ph - std::floor (ph);
                const double o = type == 1 ? 1.0 - 4.0 * std::abs (p - 0.5) : type == 3 ? 2.0 * p - 1.0 : type == 4 ? (p < 0.5 ? 1.0 : -1.0) : std::sin (juce::MathConstants<double>::twoPi * p);
                const float g = (float) (1.0 - am + am * o);
                x[0][i] *= g; x[1][i] *= g;
                ph += f / kRate;
            }
        }
        else if (ty == "Lofi2")
        {
            const float noise = (float) d.num ("Noise"), wet = (float) d.num ("WetOut", 1.0), dry = (float) d.num ("DryOut");
            const double rate = d.num ("Rate", 1.0), step = rate < 0.999 ? juce::jmax (0.002, rate * 22050.0 / kRate) : 1.0;
            const double bits = d.num ("Bits", 16.0);
            const float q = bits < 15.5 ? (float) std::pow (2.0, bits - 1.0) : 0.0f;
            for (int i = 0; i < n; ++i)
            {
                holdPh += step;
                const bool take = holdPh >= 1.0;
                if (take) holdPh -= std::floor (holdPh);
                const float r = rnd();
                for (int c = 0; c < 2; ++c)
                {
                    if (take)
                    {
                        float s = x[c][i] + noise * std::abs (x[c][i]) * r;
                        if (q > 0.0f) s = std::round (s * q) / q;
                        hold[c] = s;
                    }
                    x[c][i] = dry * x[c][i] + wet * hold[c];
                }
            }
        }
        else if (ty == "Distortion2" || ty == "Distortion")
        {
            const float drive = (float) d.num ("Drive", 0.2), wet = (float) d.num ("WetOut", 1.0), dry = (float) d.num ("DryOut");
            const float g = 1.0f + drive * 12.0f, nm = 1.0f / std::tanh (g);
            const float a = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * (500.0 * std::pow (36.0, d.num ("Tone", 0.7))) / kRate));
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                {
                    lp[c] += a * (std::tanh (x[c][i] * g) * nm - lp[c]);
                    x[c][i] = dry * x[c][i] + wet * lp[c];
                }
        }
        else if (ty == "Compressor" || ty == "BusCompressor")
        {
            const bool bus = ty == "BusCompressor";
            const double thr = bus ? d.num ("Threshold", -20.0) : (d.num ("LogThreshold", 12.0) - 12.0) * 6.0206;
            const double ratio = bus ? 1.0 / (1.0 - juce::jlimit (0.0, 0.95, d.num ("Ratio", 0.5))) : juce::jmax (1.0, d.num ("Ratio", 4.0));
            const double atk = bus ? 10.0 : juce::jmax (0.1, d.num ("Attack", 2.0)), rel = bus ? 150.0 : juce::jmax (5.0, d.num ("Release", 10.0) * 4.0);
            const double mk = bus ? std::pow (10.0, d.num ("MakeUp") / 20.0) : d.num ("Gain", 1.0);
            const double ca = std::exp (-1.0 / (atk * 0.001 * kRate)), cr = std::exp (-1.0 / (rel * 0.001 * kRate));
            for (int i = 0; i < n; ++i)
            {
                const double in = juce::jmax (std::abs (x[0][i]), std::abs (x[1][i]));
                env = in + (env - in) * (in > env ? ca : cr);
                const double lv = 20.0 * std::log10 (env + 1.0e-9);
                const float g = (float) (mk * (lv > thr ? std::pow (10.0, (thr - lv) * (1.0 - 1.0 / ratio) / 20.0) : 1.0));
                x[0][i] *= g; x[1][i] *= g;
            }
        }
        else if (ty == "Chorus2" || ty == "Chorus" || ty == "Flanger2")
        {
            const bool two = ty != "Chorus";
            const double rate = two ? d.num ("Rate", 0.5) : d.num ("LfoRate", 0.5), depth = two ? d.num ("Depth", 0.25) : d.num ("LfoDepth", 0.5);
            const double fbk = juce::jlimit (-0.9, 0.9, d.num ("Feedback")), mix = d.num ("DryWetMix", 0.5);
            const double base = (12.0 + d.num ("Delay") * 0.2) * 0.001 * kRate;
            if (dl[0].empty()) { dl[0].assign (4096, 0.0f); dl[1].assign (4096, 0.0f); }
            for (int i = 0; i < n; ++i)
            {
                for (int c = 0; c < 2; ++c)
                {
                    const double m = std::sin (juce::MathConstants<double>::twoPi * (ph + c * 0.25));
                    double rd = (double) dw - (base + m * depth * 6.0 * 0.001 * kRate);
                    while (rd < 0.0) rd += 4096.0;
                    const int a = (int) rd; const float fr = (float) (rd - a);
                    const float y = dl[c][(size_t) (a & 4095)] * (1.0f - fr) + dl[c][(size_t) ((a + 1) & 4095)] * fr;
                    dl[c][(size_t) dw] = x[c][i] + (float) fbk * y;
                    x[c][i] = (float) ((1.0 - mix) * x[c][i] + mix * y);
                }
                dw = (dw + 1) & 4095;
                ph += rate / kRate;
            }
        }
        else if (ty == "Phaser" || ty == "Phaser2")
        {
            const double lo = juce::jmax (30.0, d.num ("Floor", 400.0)), hi = juce::jmax (lo, d.num ("Ceilling", 2000.0));
            const double rate = d.num ("LFORate", 0.3), fbk = juce::jlimit (-0.9, 0.9, d.num ("Feedback", 0.4));
            const int stages = juce::jlimit (2, 10, (int) d.num ("Stages", 6.0));
            const double hz = lo * std::pow (hi / lo, 0.5 + 0.5 * std::sin (juce::MathConstants<double>::twoPi * ph));
            for (int s = 0; s < stages; ++s) bq[s].set (Biquad::AllPass, hz, 0.6);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                {
                    float y = x[c][i] + (float) fbk * fb[c];
                    for (int s = 0; s < stages; ++s) y = bq[s].run (c, y);
                    fb[c] = y;
                    x[c][i] = 0.5f * (x[c][i] + y);
                }
            ph += rate * n / kRate;
        }
        else if (ty == "Reverb3" || ty == "Reverb2" || ty == "Reverb")
        {
            const bool old = ty == "Reverb";
            const float dry = (float) d.num ("DryMix", old ? 0.0 : 1.0), wet = (float) d.num ("WetMix", old ? 1.0 : 0.25);
            if (verb == nullptr)
            {
                verb = std::make_unique<juce::Reverb>();
                verb->setSampleRate (kRate);
                juce::Reverb::Parameters p;
                p.roomSize = (float) juce::jlimit (0.0, 0.98, old ? d.num ("RoomSize", 0.5) : 0.35 + d.num ("ReverbTime", 30.0) / 100.0);
                p.damping = (float) (old ? d.num ("Damp", 0.5) : 0.4);
                p.width = (float) juce::jlimit (0.0, 1.0, d.num ("Width", 1.0));
                p.wetLevel = (old ? (float) d.num ("Send", 1.0) : wet) * 0.33f; p.dryLevel = 0.0f;
                verb->setParameters (p);
            }
            float tl[kBlock], tr[kBlock];
            for (int i = 0; i < n; ++i) { tl[i] = x[0][i]; tr[i] = x[1][i]; }
            verb->processStereo (tl, tr, n);
            const float dg = dry, wg = old ? 1.0f : 1.0f;
            for (int i = 0; i < n; ++i) { x[0][i] = dg * x[0][i] + wg * tl[i]; x[1][i] = dg * x[1][i] + wg * tr[i]; }
        }
        else if (ty == "Delay")
        {
            const bool sync = d.num ("LineSync") > 0.5;
            const int cap = (int) (kRate * 4.0);
            const double tl = sync ? d.num ("LSyncTime", 4.0) * lineSec : d.num ("LDelay", 250.0) * 0.001, tr = sync ? d.num ("RSyncTime", 4.0) * lineSec : d.num ("RDelay", 250.0) * 0.001;
            const int nd[2] = { juce::jlimit (1, cap - 1, (int) (tl * kRate)), juce::jlimit (1, cap - 1, (int) (tr * kRate)) };
            const float f[2] = { (float) d.num ("LFeedback", 0.4), (float) d.num ("RFeedback", 0.4) };
            const bool muteDry = d.num ("MuteDrySignal") > 0.5;
            const float send = (float) juce::jlimit (0.0, 1.0, d.num ("TrackSend", 127.0) / 127.0);
            if (dl[0].empty()) { dl[0].assign ((size_t) cap, 0.0f); dl[1].assign ((size_t) cap, 0.0f); }
            for (int i = 0; i < n; ++i)
            {
                float y[2];
                for (int c = 0; c < 2; ++c)
                {
                    y[c] = dl[c][(size_t) ((dw - nd[c] + cap) % cap)];
                    dl[c][(size_t) dw] = x[c][i] + f[c] * y[c];
                }
                for (int c = 0; c < 2; ++c) x[c][i] = (muteDry ? 0.0f : x[c][i]) + send * y[c];
                dw = (dw + 1) % cap;
            }
        }
        else if (ty == "StereoExpander")
        {
            const float w = (float) d.num ("StereoWidth", 1.0);
            for (int i = 0; i < n; ++i) { const float m = 0.5f * (x[0][i] + x[1][i]), s = 0.5f * (x[0][i] - x[1][i]) * w; x[0][i] = m + s; x[1][i] = m - s; }
        }
        juce::ignoreUnused (t);
    }
};

//==============================================================================
inline bool coversNote (const Sample& s, int note) { return s.noteOnLayer && ! s.alias && s.audio.getNumSamples() > 0 && note >= s.lo && note <= s.hi; }

// Renders `seconds` of the held note (Renoise note number: C-4 = 48)
inline juce::AudioBuffer<float> render (const Instr& in, int note, double seconds, double bpm, int lpb, double envPos = 0.0)
{
    const double lineSec = 60.0 / juce::jmax (20.0, bpm) / juce::jmax (1, lpb);
    const int total = juce::jmax (kBlock, (int) (seconds * kRate));
    juce::AudioBuffer<float> out (2, total);
    out.clear();

    struct Voice { const Sample* s; double pos; int dir; bool alive; Biquad f[2]; };
    std::vector<Voice> voices;
    for (const auto& s : in.samples)
        if (coversNote (s, note)) voices.push_back ({ &s, s.loop == 2 ? (double) s.audio.getNumSamples() - 1 : 0.0, 1, true, {} });

    const int nc = (int) in.chains.size();
    std::vector<std::vector<std::unique_ptr<Run>>> runs ((size_t) nc);
    for (int k = 0; k < nc; ++k)
        for (const auto& d : in.chains[(size_t) k].devs)
        {
            auto r = std::make_unique<Run>();
            r->d = d;
            r->rng += (unsigned) (note * 977 + k * 131 + (int) runs[(size_t) k].size() * 17);
            runs[(size_t) k].push_back (std::move (r));
        }
    std::vector<juce::AudioBuffer<float>> bus ((size_t) nc);
    for (auto& b : bus) b.setSize (2, kBlock);
    juce::AudioBuffer<float> direct (2, kBlock), voiceBuf (2, kBlock);

    int quiet = 0;
    for (int at = 0; at < total; at += kBlock)
    {
        const int n = juce::jmin ((int) kBlock, total - at);
        const double t = at / kRate;
        direct.clear();
        for (auto& b : bus) b.clear();
        bool anyVoice = false;

        for (auto& v : voices)
        {
            if (! v.alive) continue;
            const Sample& s = *v.s;
            const ModSet* ms = s.mod >= 0 && s.mod < (int) in.mods.size() ? &in.mods[(size_t) s.mod] : nullptr;
            const ModOut m = modAt (ms, t, lineSec, envPos), m1 = modAt (ms, t + n / kRate, lineSec, envPos);
            const int len = s.audio.getNumSamples();
            double inc;
            if (s.beatSync && s.syncLines > 0) inc = (double) len / (s.syncLines * lineSec * kRate);
            else
            {
                const double st = (s.keyToPitch ? note - s.base : 0) + s.transpose + in.transpose + s.finetune / 128.0 + m.pitch;
                inc = std::pow (2.0, st / 12.0) * s.rate / kRate;
            }
            const float* d0 = s.audio.getReadPointer (0);
            const float* d1 = s.audio.getNumChannels() > 1 ? s.audio.getReadPointer (1) : d0;
            const int ls = juce::jlimit (0, len - 1, s.ls), le = juce::jlimit (ls + 1, len, s.le);
            const bool looped = s.loop != 0 && s.le > s.ls;
            auto wrap = [&] (int i)
            {
                if (looped && i >= le) i = s.loop == 3 ? juce::jmax (ls, 2 * le - 1 - i) : ls + (i - ls) % (le - ls);
                return juce::jlimit (0, len - 1, i);
            };
            auto cubic = [&] (const float* d, double p)
            {
                const int i = (int) p; const float fr = (float) (p - i);
                const float y0 = d[wrap (juce::jmax (0, i - 1))], y1 = d[wrap (i)], y2 = d[wrap (i + 1)], y3 = d[wrap (i + 2)];
                return y1 + 0.5f * fr * (y2 - y0 + fr * (2.0f * y0 - 5.0f * y1 + 4.0f * y2 - y3 + fr * (3.0f * (y1 - y2) + y3 - y0)));
            };
            voiceBuf.clear();
            for (int i = 0; i < n; ++i)
            {
                const double a = (double) i / n;
                const double p = juce::jlimit (-1.0, 1.0, (s.pan * 2.0 - 1.0) + m.pan + (m1.pan - m.pan) * a);
                const float g = (float) ((m.vol + (m1.vol - m.vol) * a) * s.volume);
                voiceBuf.setSample (0, i, cubic (d0, v.pos) * g * (float) (p > 0 ? 1.0 - p : 1.0));
                voiceBuf.setSample (1, i, cubic (d1, v.pos) * g * (float) (p < 0 ? 1.0 + p : 1.0));
                v.pos += inc * v.dir;
                if (looped)
                {
                    if (s.loop == 1) { if (v.pos >= le) v.pos = ls + std::fmod (v.pos - ls, (double) (le - ls)); }
                    else if (s.loop == 2) { if (v.dir > 0 && v.pos >= le) { v.dir = -1; v.pos = le - 1; } if (v.dir < 0 && v.pos < ls) v.pos = le - 1; }
                    else
                    {
                        if (v.pos >= le) { v.dir = -1; v.pos = juce::jmax ((double) ls, 2.0 * le - v.pos - 1.0); }
                        else if (v.dir < 0 && v.pos < ls) { v.dir = 1; v.pos = juce::jmin ((double) le - 1, 2.0 * ls - v.pos); }
                    }
                }
                else if (v.pos >= len) { v.alive = false; break; }
            }
            anyVoice = true;
            if (ms != nullptr)
            {
                if (m.drive > 0.001)
                {
                    const float g = (float) (1.0 + m.drive * 6.0);
                    for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) voiceBuf.setSample (c, i, std::tanh (voiceBuf.getSample (c, i) * g) / std::tanh (g));
                }
                if (ms->filterType != 0)
                {
                    const double hz = juce::jmax (25.0, filterHz (ms->bank < 3 ? std::pow (m.cutoff, 0.62) : m.cutoff));   // (the old filter bank opens further at low settings: measured on the demo song's pad)
                    v.f[0].set (Biquad::LP, hz, 0.5412);
                    v.f[1].set (Biquad::LP, hz, 1.3066 + m.res * 7.0);
                    for (int c = 0; c < 2; ++c)
                    {
                        float* x = voiceBuf.getWritePointer (c);
                        for (int i = 0; i < n; ++i) x[i] = v.f[1].run (c, v.f[0].run (c, x[i]));
                    }
                }
            }
            auto& dst = s.chain >= 0 && s.chain < nc ? bus[(size_t) s.chain] : direct;
            for (int c = 0; c < 2; ++c) dst.addFrom (c, 0, voiceBuf, c, 0, n);
        }

        for (int k = 0; k < nc; ++k)
        {
            auto& chain = runs[(size_t) k];
            if (chain.empty()) { for (int c = 0; c < 2; ++c) direct.addFrom (c, 0, bus[(size_t) k], c, 0, n); continue; }
            // the meta devices set their targets first
            const double lines = t / lineSec;
            for (auto& r : chain)
            {
                if (! r->d.active) continue;
                auto put = [&] (int effect, int param, double value)
                {
                    if (effect < 0 || effect >= (int) chain.size()) return;
                    auto& td = chain[(size_t) effect]->d;
                    if (auto* name = paramName (td.type, param)) td.v[name] = juce::String (fromNorm (td.type, name, value), 9);
                };
                if (r->d.type == "Lfo" && (int) r->d.num ("DestTrack", -1.0) < 0) put ((int) r->d.num ("DestEffect", -1.0), (int) r->d.num ("DestParameter", -1.0), lfoAt (r->d, lines * juce::jmax (0.0, r->d.num ("Frequency", 4.0)) / 60.0));
                else if (r->d.type == "Hydra")
                    for (int o = 1; o <= 9; ++o)
                    {
                        const juce::String p = "Out" + juce::String (o);
                        const int eff = (int) r->d.num ((p + "DestEffect").toRawUTF8(), -1.0);
                        if (eff < 0 || (int) r->d.num ((p + "DestTrack").toRawUTF8(), -1.0) >= 0) continue;
                        const double lo = r->d.num ((p + "Min").toRawUTF8()), hi = r->d.num ((p + "Max").toRawUTF8(), 1.0);
                        put (eff, (int) r->d.num ((p + "DestParameter").toRawUTF8(), -1.0), lo + (hi - lo) * faderShape (r->d.str ((p + "Scaling").toRawUTF8(), "Linear"), r->d.num ("InputValue")));
                    }
            }
            float* x[2] = { bus[(size_t) k].getWritePointer (0), bus[(size_t) k].getWritePointer (1) };
            float post = 1.0f;
            for (auto& r : chain)
            {
                if (! r->d.active) continue;
                if (r->d.type == "SampleMixer")
                {
                    const float g = (float) r->d.num ("Volume", 1.0), p = (float) r->d.num ("Panning", 0.5) * 2.0f - 1.0f;
                    for (int i = 0; i < n; ++i) { x[0][i] *= g * (p > 0 ? 1.0f - p : 1.0f); x[1][i] *= g * (p < 0 ? 1.0f + p : 1.0f); }
                    post = (float) r->d.num ("PostVolume", 1.0);
                }
                else if (r->d.type == "Send")
                {
                    const int to = (int) r->d.num ("DestSendTrack", -1.0);
                    const float amt = (float) r->d.num ("SendAmount", 1.0);
                    if (to > k && to < nc)
                    {
                        for (int c = 0; c < 2; ++c) bus[(size_t) to].addFrom (c, 0, x[c], n, amt);
                        if (r->d.flag ("MuteSource")) for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::clear (x[c], n);
                    }
                }
                else r->process (x, n, t, lineSec);
            }
            for (int c = 0; c < 2; ++c) direct.addFrom (c, 0, bus[(size_t) k], c, 0, n, post);
        }
        direct.applyGain (in.volume);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, at, direct, c, 0, n);

        quiet = direct.getMagnitude (0, n) < 2.0e-4f ? quiet + n : 0;
        if (quiet > (int) (kRate * (anyVoice ? 1.5 : 0.4))) { out.setSize (2, juce::jmax (kBlock, at + n - quiet + (int) (kRate * 0.05)), true); break; }
    }
    // a value that is not a number would silence the whole mix: never let one through
    for (int c = 0; c < 2; ++c)
    {
        float* x = out.getWritePointer (c);
        for (int i = 0; i < out.getNumSamples(); ++i) if (! std::isfinite (x[i])) x[i] = 0.0f; else x[i] = juce::jlimit (-16.0f, 16.0f, x[i]);
    }
    return out;
}

// How long the effects of the chains go on ringing after the note (seconds), a rough measure for the release of the note
inline double effectTail (const Instr& in, double lineSec)
{
    double t = 0.0;
    for (const auto& c : in.chains)
        for (const auto& d : c.devs)
        {
            if (! d.active) continue;
            if (d.type.startsWith ("Reverb")) t = juce::jmax (t, d.type == "Reverb" ? 0.4 + d.num ("RoomSize", 0.5) : 2.0);
            if (d.type == "Delay")
            {
                const double step = d.num ("LineSync") > 0.5 ? d.num ("LSyncTime", 4.0) * lineSec : d.num ("LDelay", 250.0) * 0.001;
                const double f = juce::jlimit (0.0, 0.95, d.num ("LFeedback", 0.4));
                t = juce::jmax (t, step * (f > 0.01 ? std::log (0.05) / std::log (f) : 1.0));
            }
        }
    return juce::jmin (4.0, t);
}
} // namespace rns
} // namespace tk
