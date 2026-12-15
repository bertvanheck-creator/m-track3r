#pragma once
// Audio to notes: a hummed, sung or whistled take becomes notes; a beatboxed or tapped take (or a drum loop) becomes a drum pattern.
//   melody   a pitch tracker (YIN: the difference function of the signal with itself, normalised, first clear dip) follows the fundamental every
//            10 ms. The track is smoothed and cut into notes where the voice stops, where the pitch moves to another note, or where the level
//            jumps again on the same pitch (the existing onset detector, detectSlices). A note is the median pitch of its middle part;
//            "follow my tuning" removes a constant flat / sharp offset of the whole take before the pitches are rounded to semitones.
//   drums    the onset detector finds the hits; every hit is sorted by where its energy lies (low = kick, high = hi-hat, long and high = open
//            hat, the rest = snare) and gets a velocity from its level.
// Everything here is plain arithmetic on a buffer, so the dialog and the tests use the same functions.
#include "BeatGen.h"
#include "TrackerGrid.h"
#include "Harmony.h"
#include "Audition.h"
#include "Slicer.h"
#include "Tempo.h"
#include "Audition.h"
#include <complex>

namespace tk
{
// The voice an audition plays with: the selected synth / sampler instrument, else a soft triangle (it was part of the melody builder until 0.3.222)
inline Instrument melodyAuditionInstrument (const Song& song, int selected)
{
    if (selected >= 0 && selected < (int) song.instruments.size())
        if (const auto& in = song.instruments[(size_t) selected]; in.type == Instrument::Synth || in.type == Instrument::Sampler) return in;
    Instrument in;
    in.name = "Audition";
    in.wave = Instrument::Triangle;
    in.attack = 0.004f; in.decay = 0.35f; in.sustain = 0.45f; in.release = 0.25f;
    in.gain = 0.45f;
    return in;
}

struct A2NParams
{
    int mode = 0;                       // 0 melody, 1 drums, 2 chords / polyphonic
    int voices = 5;                     // polyphonic: the most notes found at once
    float sens = 0.5f;                  // 0..1: higher hears quieter notes / softer hits
    int minNoteMs = 70;                 // shorter sounds are not notes
    int octave = 0;                     // shift of the result in octaves
    bool followTuning = true;
    int scaleRoot = 0, scaleType = -1;  // snap the notes to this scale (-1 = off)
    int loNote = 36, hiNote = 96;       // the range the pitch tracker looks in (C2 .. C7)
};
struct A2NNote { double t0 = 0.0, t1 = 0.0; int note = 60; float vel = 0.8f; };   // seconds
struct A2NHit { double t = 0.0; int voice = 0; float vel = 0.8f; float low = 0.0f, sharp = 0.0f, rise = 0.0f; };   // voice: index of the beat kit (0 kick, 1 snare, 2 hat, 4 open hat); low / sharp: what it was told apart by
struct A2NFrame { float midi = 0.0f, level = 0.0f, conf = 0.0f; bool voiced = false; };
struct A2NTrack { std::vector<A2NFrame> f; double hop = 0.01, t0 = 0.0; };         // frame i is centred at t0 + i * hop seconds

struct A2NResult
{
    std::vector<A2NNote> notes;
    std::vector<A2NHit> hits;
    double seconds = 0.0, tuningCents = 0.0;
    juce::String message;
};

inline std::vector<float> a2nMono (const juce::AudioBuffer<float>& b)
{
    const int n = b.getNumSamples(), nc = b.getNumChannels();
    std::vector<float> m ((size_t) juce::jmax (0, n), 0.0f);
    if (nc == 0) return m;
    for (int c = 0; c < nc; ++c) { const float* r = b.getReadPointer (c); for (int i = 0; i < n; ++i) m[(size_t) i] += r[i]; }
    if (nc > 1) for (auto& v : m) v /= (float) nc;
    return m;
}

// One frame of YIN: the difference function of p[0 .. W + tauMax) with itself in d, normalised in cm (both tauMax + 2 long), and the lag of its first clear
// dip (-1: no clear period). Shared by the take as a whole (below) and the voice that plays live (LiveVoice.h). Allocates nothing.
inline int a2nDip (const float* p, int W, int tauMin, int tauMax, float thr, float* d, float* cm)
{
    for (int tau = 1; tau <= tauMax; ++tau)
    {
        float s = 0.0f;
        for (int j = 0; j < W; ++j) { const float v = p[j] - p[j + tau]; s += v * v; }
        d[tau] = s;
    }
    cm[0] = 1.0f;
    float run = 0.0f;
    for (int tau = 1; tau <= tauMax; ++tau) { run += d[tau]; cm[tau] = run > 1.0e-12f ? d[tau] * (float) tau / run : 1.0f; }
    for (int t = tauMin; t < tauMax; ++t)
        if (cm[t] < thr)
        {
            while (t + 1 < tauMax && cm[t + 1] < cm[t]) ++t;
            return t;
        }
    int mn = tauMin;   // no clear dip: the deepest one, when it is nearly clear
    for (int t = tauMin; t < tauMax; ++t) if (cm[t] < cm[mn]) mn = t;
    return cm[mn] < thr + 0.08f ? mn : -1;
}
inline float a2nLag (const float* cm, int best, int tauMax)   // the bottom of the dip, between the samples
{
    float tau = (float) best;
    if (best > 1 && best < tauMax)
    {
        const float a = cm[best - 1], b = cm[best], c = cm[best + 1], den = a - 2.0f * b + c;
        if (den > 1.0e-9f) tau += juce::jlimit (-0.5f, 0.5f, 0.5f * (a - c) / den);
    }
    return tau;
}

// The fundamental every 10 ms (YIN on a signal reduced to about 11 kHz). Frames below the gate (a level relative to the loud parts) or
// without a clear periodic dip are unvoiced.
inline A2NTrack a2nPitchTrack (const std::vector<float>& mono, double sr, float sens, int loNote, int hiNote)
{
    A2NTrack out;
    if (mono.size() < 4096 || sr < 8000.0) return out;
    sens = juce::jlimit (0.0f, 1.0f, sens);
    const int dec = juce::jmax (1, (int) std::lround (sr / 11025.0));
    const double rd = sr / (double) dec;
    std::vector<float> x (mono.size() / (size_t) dec);
    for (size_t i = 0; i < x.size(); ++i) { float s = 0.0f; for (int k = 0; k < dec; ++k) s += mono[i * (size_t) dec + (size_t) k]; x[i] = s / (float) dec; }
    { const float a = 1.0f - std::exp (-6.2831853f * 40.0f / (float) rd); float lp = 0.0f; for (auto& v : x) { lp += a * (v - lp); v -= lp; } }   // no DC / rumble

    const double fLo = 440.0 * std::pow (2.0, (loNote - 69) / 12.0), fHi = 440.0 * std::pow (2.0, (hiNote - 69) / 12.0);
    const int tauMin = juce::jmax (2, (int) std::floor (rd / fHi)), tauMax = juce::jmin ((int) std::ceil (rd / fLo), 700);
    const int W = juce::jmax (tauMax * 2, (int) (rd * 0.02));
    const int hop = juce::jmax (1, (int) std::lround (rd * 0.01));
    const int nf = ((int) x.size() - W - tauMax) / hop;
    if (nf < 4 || tauMax <= tauMin + 2) return out;
    out.hop = (double) hop / rd;
    out.t0 = ((double) W * 0.5) / rd;
    out.f.assign ((size_t) nf, A2NFrame {});

    std::vector<float> lev ((size_t) nf);
    for (int f = 0; f < nf; ++f)
    {
        const float* p = x.data() + (size_t) f * (size_t) hop;
        double e = 0.0;
        for (int j = 0; j < W; ++j) e += (double) p[j] * (double) p[j];
        lev[(size_t) f] = (float) std::sqrt (e / (double) W);
        out.f[(size_t) f].level = lev[(size_t) f];
    }
    auto sorted = lev; std::sort (sorted.begin(), sorted.end());
    const float ref = sorted[(size_t) ((double) (sorted.size() - 1) * 0.9)];
    const float gate = juce::jmax (1.0e-4f, ref * std::pow (10.0f, (-24.0f - 18.0f * sens) / 20.0f));
    const float thr = 0.10f + 0.15f * (1.0f - sens);

    std::vector<float> d ((size_t) tauMax + 2, 0.0f), cm ((size_t) tauMax + 2, 1.0f);
    for (int f = 0; f < nf; ++f)
    {
        if (lev[(size_t) f] < gate) continue;
        const float* p = x.data() + (size_t) f * (size_t) hop;
        const int best = a2nDip (p, W, tauMin, tauMax, thr, d.data(), cm.data());
        if (best < 0) continue;
        const float tau = a2nLag (cm.data(), best, tauMax);
        auto& fr = out.f[(size_t) f];
        fr.midi = (float) (69.0 + 12.0 * std::log2 ((rd / (double) tau) / 440.0));
        fr.conf = 1.0f - cm[(size_t) best];
        fr.voiced = true;
    }
    return out;
}

inline void a2nFft (std::vector<std::complex<float>>& a)   // in place, size a power of two
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const float ang = -6.2831853f / (float) len;
        const std::complex<float> wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<float> w (1.0f);
            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v; a[i + k + len / 2] = u - v; w *= wl;
            }
        }
    }
}

inline float a2nMedian (std::vector<float> v)
{
    if (v.empty()) return 0.0f;
    std::sort (v.begin(), v.end());
    return v[v.size() / 2];
}

// Notes of a sung / hummed / whistled take.
inline A2NResult a2nMelody (const juce::AudioBuffer<float>& b, double sr, const A2NParams& pr)
{
    A2NResult res;
    res.seconds = sr > 0.0 ? (double) b.getNumSamples() / sr : 0.0;
    const auto tr = a2nPitchTrack (a2nMono (b), sr, pr.sens, pr.loNote, pr.hiNote);
    const int n = (int) tr.f.size();
    if (n < 4) { res.message = "The audio is too short (or too quiet) to find notes in."; return res; }

    // five-frame median over the voiced neighbours: one wrong frame does not make a note
    std::vector<float> sm ((size_t) n, 0.0f);
    for (int i = 0; i < n; ++i)
    {
        if (! tr.f[(size_t) i].voiced) continue;
        std::vector<float> v;
        for (int k = -2; k <= 2; ++k) if (i + k >= 0 && i + k < n && tr.f[(size_t) (i + k)].voiced) v.push_back (tr.f[(size_t) (i + k)].midi);
        sm[(size_t) i] = a2nMedian (v);
    }
    // where the level jumps again (a new syllable on the same pitch)
    std::vector<char> onset ((size_t) n, 0);
    for (int s : detectSlices (b, sr, pr.sens, 4000))
    {
        const int f = (int) std::lround (((double) s / sr - tr.t0) / tr.hop) + 1;
        if (f >= 1 && f < n) onset[(size_t) f] = 1;
    }

    struct Seg { int a, e; };   // frames [a, e)
    std::vector<Seg> segs;
    int start = -1, last = -1, gap = 0, dev = 0;
    std::vector<float> cur;
    auto finish = [&] (int endFrame) { if (start >= 0 && endFrame > start) segs.push_back ({ start, endFrame }); start = -1; cur.clear(); dev = 0; };
    for (int i = 0; i < n; ++i)
    {
        if (! tr.f[(size_t) i].voiced)
        {
            if (start >= 0 && ++gap >= 3) { finish (last + 1); gap = 0; }
            continue;
        }
        gap = 0;
        if (start < 0) { start = i; last = i; cur = { sm[(size_t) i] }; dev = 0; continue; }
        if (std::abs (sm[(size_t) i] - a2nMedian (cur)) > 0.75f) ++dev; else dev = 0;
        if (dev >= 4)   // the pitch has moved to another note: the new one started at the first frame that moved
        {
            const int at = i - 3;
            finish (at);
            start = at; cur.clear();
            for (int k = at; k <= i; ++k) if (tr.f[(size_t) k].voiced) cur.push_back (sm[(size_t) k]);
            last = i; dev = 0;
            continue;
        }
        if (onset[(size_t) i] != 0 && i - start >= 6) { finish (i); start = i; last = i; cur = { sm[(size_t) i] }; continue; }
        cur.push_back (sm[(size_t) i]); last = i;
    }
    finish (last + 1);

    // the loudness of the take (the 90th percentile of the voiced frames), the length filter, a pitch per note
    std::vector<float> voicedLev;
    for (auto& f : tr.f) if (f.voiced) voicedLev.push_back (f.level);
    if (voicedLev.empty()) { res.message = "No notes found. Sing or hum a little louder, or raise the sensitivity."; return res; }
    std::sort (voicedLev.begin(), voicedLev.end());
    const float loud = juce::jmax (1.0e-6f, voicedLev[(size_t) ((double) (voicedLev.size() - 1) * 0.9)]);
    struct Cand { double t0, t1; float pitch, vel; };
    std::vector<Cand> cands;
    for (auto& sg : segs)
    {
        const double t0 = tr.t0 + (double) sg.a * tr.hop - 0.5 * tr.hop, t1 = tr.t0 + (double) sg.e * tr.hop - 0.5 * tr.hop;
        if ((t1 - t0) * 1000.0 < (double) pr.minNoteMs) continue;
        std::vector<float> v, lv;
        for (int i = sg.a; i < sg.e; ++i) if (tr.f[(size_t) i].voiced) { v.push_back (sm[(size_t) i]); lv.push_back (tr.f[(size_t) i].level); }
        if (v.size() < 3) continue;
        std::sort (v.begin(), v.end()); std::sort (lv.begin(), lv.end());
        const size_t lo = v.size() / 5, hi = juce::jmax (lo + 1, v.size() - v.size() / 5);
        float sum = 0.0f; for (size_t i = lo; i < hi; ++i) sum += v[i];
        const float level = lv[(lv.size() * 3) / 4];
        cands.push_back ({ t0, t1, sum / (float) (hi - lo), (float) std::pow (juce::jlimit (0.15, 1.0, (double) level / (double) loud), 0.7) });
    }
    if (cands.empty()) { res.message = "No notes found. Notes shorter than " + juce::String (pr.minNoteMs) + " ms are ignored; sing them longer or lower that limit."; return res; }

    // a constant flat / sharp offset of the whole take (the circular mean of the fractional parts, when the notes agree on it)
    double shift = 0.0;
    if (pr.followTuning)
    {
        double sx = 0.0, sy = 0.0, w = 0.0;
        for (auto& c : cands) { const double wt = c.t1 - c.t0, a = 6.283185307179586 * (double) c.pitch; sx += wt * std::cos (a); sy += wt * std::sin (a); w += wt; }
        if (w > 0.0 && std::sqrt (sx * sx + sy * sy) / w > 0.6) shift = std::atan2 (sy, sx) / 6.283185307179586;
    }
    res.tuningCents = shift * 100.0;
    int mask = 0xfff;
    if (pr.scaleType >= 0 && pr.scaleType < (int) melodyScales().size())
    {
        mask = 0;
        for (int d : melodyScales()[(size_t) pr.scaleType].notes) mask |= 1 << (((pr.scaleRoot + d) % 12 + 12) % 12);
        if (mask == 0) mask = 0xfff;
    }
    for (auto& c : cands)
    {
        int note = (int) std::lround ((double) c.pitch - shift);
        for (int k = 0; k < 12; ++k)   // the nearest note of the scale (a tie goes down)
        {
            if (((mask >> (((note - k) % 12 + 12) % 12)) & 1) != 0) { note -= k; break; }
            if (((mask >> (((note + k) % 12 + 12) % 12)) & 1) != 0) { note += k; break; }
        }
        note = juce::jlimit (0, 127, note + 12 * pr.octave);
        res.notes.push_back ({ c.t0, c.t1, note, c.vel });
    }
    int lo = 127, hi = 0;
    for (auto& nn : res.notes) { lo = juce::jmin (lo, nn.note); hi = juce::jmax (hi, nn.note); }
    res.message = "Found " + juce::String ((int) res.notes.size()) + (res.notes.size() == 1 ? " note" : " notes") + " from " + juce::String (pitchClassName (lo % 12)) + juce::String (lo / 12 - 1)
                + " to " + juce::String (pitchClassName (hi % 12)) + juce::String (hi / 12 - 1) + " in " + juce::String (res.seconds, 1) + " s"
                + (std::abs (res.tuningCents) >= 5.0 ? ", sung " + juce::String (std::abs ((int) std::lround (res.tuningCents))) + " cents " + (res.tuningCents > 0 ? "sharp" : "flat") + (pr.followTuning ? " (corrected)" : "") : juce::String());
    return res;
}

// Notes of a chord / piano / guitar / full-mix take (polyphonic: several notes at once).
//   The audio is reduced to 11 kHz and cut into windows of 4096 samples every 320 samples. Each window gets a spectrum, "whitened" (what stands out from the
//   local average is kept, so every partial counts the same, not only the loud low ones). A note's SALIENCE is the sum of its first eight harmonics in that
//   spectrum (the lower ones count more). The strongest note is taken, its harmonics are taken out of the spectrum (a note and its octave or fifth do not
//   get taken twice) and the search goes on, up to `voices` notes or until what is left is weak. A global search finds a constant flat / sharp offset of the
//   take first. A note is a pitch that stays found for a while (gaps of two windows are closed); its start is moved to the nearest onset of the level
//   detector (a window that is 370 ms long hears a note early), and a note that ends where a new onset begins is cut there.
inline A2NResult a2nPoly (const juce::AudioBuffer<float>& b, double sr, const A2NParams& pr)
{
    A2NResult res;
    res.seconds = sr > 0.0 ? (double) b.getNumSamples() / sr : 0.0;
    const auto mono = a2nMono (b);
    const double tsr = 11025.0, ratio = sr / tsr;
    constexpr int N = 4096, HOP = 320, NB = N / 2, kHarm = 8;
    if (sr < 8000.0 || mono.size() < (size_t) (ratio * (N + 4 * HOP))) { res.message = "The audio is too short to find chords in (it needs about two seconds)."; return res; }

    // 1. down to 11 kHz (the average over each output sample's span of the input)
    const int nOut = (int) std::floor ((double) mono.size() / ratio);
    std::vector<double> cs (mono.size() + 1, 0.0);
    for (size_t i = 0; i < mono.size(); ++i) cs[i + 1] = cs[i] + (double) mono[i];
    auto cumAt = [&] (double p) { const size_t i = juce::jmin (mono.size() - 1, (size_t) p); return cs[i] + (p - (double) i) * (double) mono[i]; };
    std::vector<float> x ((size_t) nOut);
    for (int i = 0; i < nOut; ++i) x[(size_t) i] = (float) ((cumAt ((double) (i + 1) * ratio) - cumAt ((double) i * ratio)) / ratio);

    // 2. a whitened spectrum per window
    const int nF = (nOut - N) / HOP + 1;
    std::vector<float> win ((size_t) N);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) N);
    std::vector<float> spec ((size_t) nF * NB, 0.0f), eng ((size_t) nF, 0.0f);
    {
        std::vector<std::complex<float>> a ((size_t) N);
        std::vector<float> m ((size_t) NB), pre ((size_t) NB + 1);
        for (int f = 0; f < nF; ++f)
        {
            const float* src = x.data() + (size_t) f * HOP;
            for (int i = 0; i < N; ++i) a[(size_t) i] = { src[i] * win[(size_t) i], 0.0f };
            a2nFft (a);
            double e = 0.0;
            for (int k = 0; k < NB; ++k) { m[(size_t) k] = std::abs (a[(size_t) k]); e += (double) m[(size_t) k] * (double) m[(size_t) k]; }
            eng[(size_t) f] = (float) e;
            pre[0] = 0.0f; for (int k = 0; k < NB; ++k) pre[(size_t) k + 1] = pre[(size_t) k] + m[(size_t) k];
            float* w = spec.data() + (size_t) f * NB;
            for (int k = 2; k < NB; ++k)
            {
                const int lo = juce::jmax (0, k - 24), hi = juce::jmin (NB, k + 25);
                const float mean = (pre[(size_t) hi] - pre[(size_t) lo]) / (float) (hi - lo);
                w[k] = std::sqrt (juce::jmax (0.0f, m[(size_t) k] - 1.2f * mean));
            }
        }
    }
    std::vector<float> es (eng); std::sort (es.begin(), es.end());
    const float loudE = juce::jmax (1.0e-12f, es[(size_t) ((double) (es.size() - 1) * 0.9)]);
    const float gate = loudE * (float) (0.05 - 0.048 * (double) pr.sens);
    if (es.back() < 1.0e-9f) { res.message = "No notes found: the audio is silent."; return res; }

    // 3. a constant flat / sharp offset: the long-term spectrum is searched for the shift that puts most energy on the harmonics of the semitones
    const int lo = juce::jlimit (24, 100, pr.loNote), hi = juce::jlimit (lo + 1, 104, pr.hiNote);
    const int nm = hi - lo + 1;
    auto binOf = [&] (double f) { return f * (double) N / tsr; };
    double cents = 0.0;
    if (pr.followTuning)
    {
        std::vector<float> avg ((size_t) NB, 0.0f);
        int cnt = 0;
        for (int f = 0; f < nF; ++f) if (eng[(size_t) f] > gate) { const float* w = spec.data() + (size_t) f * NB; for (int k = 0; k < NB; ++k) avg[(size_t) k] += w[k]; ++cnt; }
        if (cnt > 0)
        {
            auto at = [&] (double bin) { if (bin < 1.0 || bin >= NB - 2) return 0.0; const int i = (int) bin; const double fr = bin - i; return (double) avg[(size_t) i] * (1.0 - fr) + (double) avg[(size_t) i + 1] * fr; };
            auto score = [&] (double c)
            {
                double s = 0.0;
                for (int m = 40; m <= 88; ++m)
                    for (int h = 1; h <= 4; ++h)
                    {
                        const double fq = 440.0 * std::pow (2.0, ((double) m - 69.0) / 12.0 + c / 1200.0) * (double) h;
                        if (fq < 5000.0) s += at (binOf (fq)) / (double) h;
                    }
                return s;
            };
            double best = -1.0, bc = 0.0; const double s0 = score (0.0);
            for (int c = -45; c <= 45; c += 5) { const double s = score ((double) c); if (s > best) { best = s; bc = (double) c; } }
            if (best > 1.04 * s0) cents = bc;
        }
    }
    res.tuningCents = cents;
    const double fA = 440.0 * std::pow (2.0, cents / 1200.0);

    // 4. the harmonic windows of every note
    struct Part { int a, e; float g; };
    std::vector<std::array<Part, kHarm>> parts ((size_t) nm);
    std::vector<int> nParts ((size_t) nm, 0);
    const double tol = std::pow (2.0, 0.4 / 12.0) - 1.0;
    for (int i = 0; i < nm; ++i)
    {
        const double f0 = fA * std::pow (2.0, ((double) (lo + i) - 69.0) / 12.0);
        for (int h = 1; h <= kHarm; ++h)
        {
            const double fq = f0 * (double) h;
            if (fq > 5000.0) break;
            const double cb = binOf (fq), hw = juce::jmax (1.0, cb * tol);
            const int a = juce::jmax (2, (int) std::floor (cb - hw)), e = juce::jmin (NB - 1, (int) std::ceil (cb + hw));
            if (e <= a) break;
            parts[(size_t) i][(size_t) nParts[(size_t) i]++] = { a, e, (float) ((f0 + 52.0) / ((double) h * f0 + 320.0)) };
        }
    }

    // 5. the notes of every window
    const int voices = juce::jlimit (1, 8, pr.voices);
    const float relStop = (float) (0.55 - 0.3 * (double) pr.sens);
    struct Pick { int m; float s; };
    std::vector<std::vector<Pick>> picks ((size_t) nF);
    std::vector<float> top;   // the first (strongest) salience of every active window
    {
        std::vector<float> w ((size_t) NB), sal ((size_t) nm);
        for (int f = 0; f < nF; ++f)
        {
            if (eng[(size_t) f] <= gate) continue;
            std::memcpy (w.data(), spec.data() + (size_t) f * NB, sizeof (float) * (size_t) NB);
            float first = 0.0f, floorS = 0.0f;
            for (int k = 0; k < voices; ++k)
            {
                int bestI = -1; float bestS = 0.0f, sumS = 0.0f;
                for (int i = 0; i < nm; ++i)
                {
                    float s = 0.0f, mx = 0.0f, v1 = 0.0f;
                    for (int h = 0; h < nParts[(size_t) i]; ++h)
                    {
                        const auto& pt = parts[(size_t) i][(size_t) h];
                        float v = 0.0f; for (int q = pt.a; q <= pt.e; ++q) v = juce::jmax (v, w[(size_t) q]);
                        if (h == 0) v1 = v;
                        if (h < 4) mx = juce::jmax (mx, v);
                        s += pt.g * v;
                    }
                    if (v1 < 0.25f * mx) s *= 0.5f;   // no fundamental: probably the octave below of something that is really there
                    sal[(size_t) i] = s; sumS += s;
                    if (s > bestS) { bestS = s; bestI = i; }
                }
                if (bestI < 0 || bestS <= 0.0f) break;
                if (k == 0)
                {
                    floorS = sumS / (float) nm;   // what noise gives: a window with a real note has a peak far above the average of all notes
                    if (bestS < 2.6f * floorS) break;
                    first = bestS;
                }
                else if (bestS < relStop * first || bestS < 2.0f * floorS) break;
                picks[(size_t) f].push_back ({ lo + bestI, bestS });
                // take out what the note itself explains: its partials, as far as a natural fall-off of the partials predicts them (what is more
                // is another note that shares the partial: the octave, the fifth above)
                {
                    float vmax = 0.0f;
                    for (int h = 0; h < juce::jmin (3, nParts[(size_t) bestI]); ++h)
                    {
                        const auto& pt = parts[(size_t) bestI][(size_t) h];
                        for (int q = pt.a; q <= pt.e; ++q) vmax = juce::jmax (vmax, w[(size_t) q]);
                    }
                    for (int h = 0; h < nParts[(size_t) bestI]; ++h)
                    {
                        const auto& pt = parts[(size_t) bestI][(size_t) h];
                        const float pred = 0.85f * vmax * std::pow ((float) (h + 1), -0.8f);
                        for (int q = pt.a; q <= pt.e; ++q) w[(size_t) q] = juce::jmax (w[(size_t) q] * 0.12f, w[(size_t) q] - pred);
                    }
                }
            }
            if (first > 0.0f) top.push_back (first);
        }
    }
    if (top.empty()) { res.message = "No notes found. Play a little louder, or raise the sensitivity."; return res; }
    std::sort (top.begin(), top.end());
    const float ref = top[(size_t) ((double) (top.size() - 1) * 0.9)];
    const float minRel = (float) (0.22 - 0.16 * (double) pr.sens);

    // 6. a note is a pitch that stays found
    std::vector<float> act ((size_t) nF * (size_t) nm, 0.0f);
    for (int f = 0; f < nF; ++f) for (auto& p : picks[(size_t) f]) if (p.s >= minRel * ref) act[(size_t) f * (size_t) nm + (size_t) (p.m - lo)] = p.s / ref;
    std::vector<int> onsets;
    for (int s : detectSlices (b, sr, pr.sens, 4000)) onsets.push_back (s);
    auto tOf = [&] (double frame) { return (frame * (double) HOP + 0.5 * (double) N) / tsr; };   // the middle of a window, in seconds
    struct Cand { double t0, t1; int m; float lev; };
    std::vector<Cand> cands;
    for (int i = 0; i < nm; ++i)
    {
        int start = -1, last = -1, gap = 0, count = 0;
        std::vector<float> lv;
        auto finish = [&]
        {
            if (start >= 0 && count >= 3)
            {
                double t0 = tOf ((double) start), t1 = tOf ((double) last) + 0.5 * (double) HOP / tsr;
                std::sort (lv.begin(), lv.end());
                // a window hears the start early: the nearest onset of the level detector just after it is the real start
                double snap = -1.0;
                for (int o : onsets) { const double ot = (double) o / sr; if (ot >= t0 - 0.05 && ot <= t0 + 0.25) { snap = ot; break; } }
                if (snap >= 0.0) t0 = snap;
                // and the end is heard late: a new onset near the end cuts the note
                for (int o : onsets) { const double ot = (double) o / sr; if (ot > t0 + 0.08 && ot >= t1 - 0.25 && ot <= t1 + 0.02) { t1 = ot; break; } }
                if (t1 - t0 > 0.02) cands.push_back ({ t0, t1, lo + i, lv[lv.size() / 2] });
            }
            start = -1; last = -1; gap = 0; count = 0; lv.clear();
        };
        for (int f = 0; f < nF; ++f)
        {
            const float a = act[(size_t) f * (size_t) nm + (size_t) i];
            if (a > 0.0f) { if (start < 0) start = f; last = f; gap = 0; ++count; lv.push_back (a); }
            else if (start >= 0 && ++gap > 2) finish();
        }
        finish();
    }
    std::vector<float> levs; for (auto& c : cands) levs.push_back (c.lev);
    if (levs.empty()) { res.message = "No notes found. Notes shorter than " + juce::String (pr.minNoteMs) + " ms are ignored; play them longer, or raise the sensitivity."; return res; }
    std::sort (levs.begin(), levs.end());
    const float loud = juce::jmax (1.0e-6f, levs[(size_t) ((double) (levs.size() - 1) * 0.9)]);

    int mask = 0xfff;
    if (pr.scaleType >= 0 && pr.scaleType < (int) melodyScales().size())
    {
        mask = 0;
        for (int d : melodyScales()[(size_t) pr.scaleType].notes) mask |= 1 << (((pr.scaleRoot + d) % 12 + 12) % 12);
        if (mask == 0) mask = 0xfff;
    }
    for (auto& c : cands)
    {
        if ((c.t1 - c.t0) * 1000.0 < (double) pr.minNoteMs) continue;
        int note = c.m;
        for (int k = 0; k < 12; ++k)
        {
            if (((mask >> (((note - k) % 12 + 12) % 12)) & 1) != 0) { note -= k; break; }
            if (((mask >> (((note + k) % 12 + 12) % 12)) & 1) != 0) { note += k; break; }
        }
        note = juce::jlimit (0, 127, note + 12 * pr.octave);
        res.notes.push_back ({ c.t0, c.t1, note, (float) std::pow (juce::jlimit (0.15, 1.0, (double) c.lev / (double) loud), 0.7) });
    }
    if (res.notes.empty()) { res.message = "No notes found. Notes shorter than " + juce::String (pr.minNoteMs) + " ms are ignored; play them longer, or lower that limit."; return res; }
    std::sort (res.notes.begin(), res.notes.end(), [] (const A2NNote& p, const A2NNote& q) { return p.t0 < q.t0 || (p.t0 == q.t0 && p.note < q.note); });
    int most = 0, lowest = 127, highest = 0;
    for (auto& n : res.notes)
    {
        int c = 0; for (auto& o : res.notes) if (o.t0 <= n.t0 + 0.001 && o.t1 > n.t0 + 0.001) ++c;
        most = juce::jmax (most, c); lowest = juce::jmin (lowest, n.note); highest = juce::jmax (highest, n.note);
    }
    res.message = "Found " + juce::String ((int) res.notes.size()) + (res.notes.size() == 1 ? " note" : " notes") + " (up to " + juce::String (most) + " at once) from " + juce::String (pitchClassName (lowest % 12)) + juce::String (lowest / 12 - 1)
                + " to " + juce::String (pitchClassName (highest % 12)) + juce::String (highest / 12 - 1) + " in " + juce::String (res.seconds, 1) + " s"
                + (std::abs (cents) >= 5.0 ? ", tuned " + juce::String (std::abs ((int) std::lround (cents))) + " cents " + (cents > 0 ? "sharp" : "flat") + " (corrected)" : juce::String());
    return res;
}

// Hits of a beatboxed / tapped take or a drum loop.
//   Two onset detectors run: one on the whole signal (kicks and every loud hit) and one on the signal without its lows (a hi-hat or a snare that lands
//   on the long tail of an 808 kick is only a small jump in the whole signal, but a clear one without the tail). Their hits are merged.
//   A hit is a kick when the low end (below ~200 Hz) holds most of its energy AND that low end got louder at the onset (not the tail of the hit before).
//   Anything else is told apart by the spectrum of what is new at the onset (the ring of the hit before is taken away): nearly all above 6 kHz is a
//   hi-hat (an open one when the hiss is still there 80-160 ms later), the rest is a snare.
inline A2NResult a2nDrums (const juce::AudioBuffer<float>& b, double sr, const A2NParams& pr)
{
    A2NResult res;
    const auto mono = a2nMono (b);
    const int n = (int) mono.size();
    res.seconds = sr > 0.0 ? (double) n / sr : 0.0;
    if (n < (int) (sr * 0.1)) { res.message = "The audio is too short."; return res; }

    // the signal without its lows: two one-pole high-pass stages at about 600 Hz
    std::vector<float> hp ((size_t) n);
    juce::AudioBuffer<float> hpBuf (1, n);
    float maxPeak = 1.0e-6f, maxPeakH = 1.0e-6f;
    {
        const float ah = 1.0f - std::exp (-6.2831853f * 600.0f / (float) sr);
        float lp1 = 0.0f, lp2 = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float v = mono[(size_t) i];
            lp1 += ah * (v - lp1); const float h1 = v - lp1;
            lp2 += ah * (h1 - lp2); const float h2 = h1 - lp2;
            hp[(size_t) i] = h2; hpBuf.setSample (0, i, h2);
            maxPeak = juce::jmax (maxPeak, std::abs (v)); maxPeakH = juce::jmax (maxPeakH, std::abs (h2));
        }
    }
    // (dense loops hide a hat or a ghost snare in the ring of the sounds around it, so the detectors run more eagerly than the slider says;
    //  what is not new at an onset is dropped further down, by the check on the fresh part of its spectrum)
    const float sd = juce::jlimit (0.0f, 1.0f, 0.4f + 1.2f * pr.sens);
    auto starts = detectSlices (b, sr, sd, 4000);
    auto startsH = detectSlices (hpBuf, sr, sd, 4000);
    auto strip = [] (std::vector<int>& v) { if (! v.empty() && v.front() == 0) v.erase (v.begin()); };   // (slice 0 is only a hit when the take begins with one)
    strip (starts); strip (startsH);
    {
        float pk = 0.0f; for (int i = 0; i < juce::jmin (n, (int) (0.04 * sr)); ++i) pk = juce::jmax (pk, std::abs (mono[(size_t) i]));
        if (pk >= 0.25f * maxPeak) starts.insert (starts.begin(), 0);
    }
    // merge: an onset of the second detector within 45 ms of one of the first is the same hit (the earlier time counts)
    const int tol = (int) (0.045 * sr);
    for (int s : startsH)
    {
        bool near = false;
        for (int& t : starts) if (std::abs (t - s) < tol) { t = juce::jmin (t, s); near = true; break; }
        if (! near) starts.push_back (s);
    }
    std::sort (starts.begin(), starts.end());
    { std::vector<int> kept; for (int s : starts) if (kept.empty() || s - kept.back() >= tol) kept.push_back (s); starts = std::move (kept); }

    const int win = (int) (0.06 * sr), before = (int) (0.04 * sr);
    const float a1 = 1.0f - std::exp (-6.2831853f * 200.0f / (float) sr);
    int counts[kBeatVoices] = {};
    for (size_t k = 0; k < starts.size(); ++k)
    {
        const int s = starts[k], e = juce::jmin (n, s + win);
        if (e - s < 64) continue;
        float l1 = 0.0f, pk = 0.0f, pkH = 0.0f;
        double eLowA = 0.0, eLowB = 0.0, eAll = 0.0;
        int nA = 0, nB = 0;
        for (int i = juce::jmax (0, s - before - 256); i < e; ++i)
        {
            const float v = mono[(size_t) i];
            l1 += a1 * (v - l1);
            if (i < s - before) continue;                    // (the filter settling)
            if (i < s) { eLowB += (double) l1 * l1; ++nB; continue; }
            eAll += (double) v * v; eLowA += (double) l1 * l1; ++nA;
            pk = juce::jmax (pk, std::abs (v)); pkH = juce::jmax (pkH, std::abs (hp[(size_t) i]));
        }
        if (eAll < 1.0e-12 || nA < 64) continue;
        // lowFrac: the share of the energy below ~200 Hz. rise: how much louder the low end is than just before (a kick starts it, a tail only carries on).
        const double lowFrac = eLowA / eAll;
        const double rise = (eLowA / (double) nA) / (eLowB / (double) juce::jmax (1, nB) + 1.0e-9);
        // (a kick that comes back quickly starts on the tail of the one before, so its low end rises less: a clearly low hit may rise less)
        const bool kick = (lowFrac > 0.5 && rise > 2.0) || (lowFrac > 0.7 && rise > 1.4);
        // highShare: the share above 6 kHz of the spectrum of the first ~25 ms, without what was already ringing (the 25 ms before)
        double highShare = 0.0;
        if (! kick)
        {
            int N = 1; while (N < (int) (0.025 * sr)) N <<= 1;
            N = juce::jlimit (256, 4096, N);
            std::vector<std::complex<float>> x ((size_t) N), y ((size_t) N);
            for (int i = 0; i < N; ++i)
            {
                const float w = 0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) N);
                x[(size_t) i] = s + i < n ? mono[(size_t) (s + i)] * w : 0.0f;
                y[(size_t) i] = s - N + i >= 0 ? mono[(size_t) (s - N + i)] * w : 0.0f;
            }
            a2nFft (x); a2nFft (y);
            const double fHi = juce::jmin (6000.0, 0.27 * sr);
            double hi = 0.0, fresh = 0.0, total = 0.0, freshLo = 0.0;
            for (int q = 1; q < N / 2; ++q)
            {
                const double f = (double) q * sr / (double) N;
                if (f < 120.0) continue;
                const double ex = (double) std::norm (x[(size_t) q]), en = juce::jmax (0.0, ex - (double) std::norm (y[(size_t) q]));
                total += ex; fresh += en; if (f >= fHi) hi += en; if (f < 500.0) freshLo += en;
            }
            if (total > 0.0 && fresh < 0.01 * total) continue;   // nothing new at this onset: the ring of the hit before
            if (lowFrac > 0.9 && rise < 0.95 && freshLo > 0.6 * fresh) continue;   // all low and the low end did not get louder: the wobble of a long kick tail, not a hit
            highShare = fresh > 0.0 ? hi / fresh : 0.0;
        }
        int voice = 1;
        if (kick) voice = 0;
        else if (highShare > 0.55)
        {
            voice = 2;
            const int next = k + 1 < starts.size() ? starts[k + 1] : n;
            if (next - s > (int) (0.2 * sr) && s + (int) (0.16 * sr) <= n)   // a long hiss that is still there 80-160 ms later is an open hat
            {
                auto rms = [&] (int a, int c) { double q = 0.0; for (int i = a; i < c; ++i) q += (double) hp[(size_t) i] * hp[(size_t) i]; return std::sqrt (q / juce::jmax (1, c - a)); };
                const double head = rms (s, s + (int) (0.04 * sr)), tail = rms (s + (int) (0.08 * sr), s + (int) (0.16 * sr));
                if (head > 1.0e-9 && tail / head > 0.3) voice = 4;
            }
        }
        const double level = kick ? (double) pk / (double) maxPeak : (double) pkH / (double) maxPeakH;
        res.hits.push_back ({ (double) s / sr, voice, (float) std::pow (juce::jlimit (0.15, 1.0, level), 0.7), (float) lowFrac, (float) highShare, (float) juce::jmin (rise, 99.0) });
        ++counts[voice];
    }
    if (res.hits.empty()) { res.message = "No hits found. Raise the sensitivity, or make the hits clearer."; return res; }
    res.message = "Found " + juce::String ((int) res.hits.size()) + " hits: " + juce::String (counts[0]) + " kick, " + juce::String (counts[1]) + " snare, " + juce::String (counts[2]) + " hi-hat"
                + (counts[4] > 0 ? ", " + juce::String (counts[4]) + " open hat" : juce::String()) + " in " + juce::String (res.seconds, 1) + " s";
    return res;
}

//==============================================================================
// Time -> pattern rows
struct A2NGrid
{
    double bpm = 125.0;
    int lpb = 4, ticks = 6;
    int gridRows = 1;       // 0 = keep the timing (the part of a row is a delay), 1 = every row, 2 = every 2 rows, lpb = every beat
};
inline void a2nRow (double t, const A2NGrid& g, int& row, int& delay)
{
    const double rows = t * g.bpm * (double) g.lpb / 60.0;
    if (g.gridRows >= 1) { row = (int) std::lround (rows / (double) g.gridRows) * g.gridRows; delay = 0; return; }
    row = (int) std::floor (rows);
    delay = (int) std::lround ((rows - (double) row) * (double) juce::jmax (1, g.ticks));
    if (delay >= g.ticks) { ++row; delay = 0; }
}

struct A2NWriteResult { int written = 0, dropped = 0, rows = 0; bool grown = false; };

// Writes the notes into one column (monophonic: a new note ends the one before). row0 = where the take begins; times are seconds from there.
inline A2NWriteResult a2nWriteMelody (Pattern& p, int col, int row0, const std::vector<A2NNote>& notes, const A2NGrid& g, int inst, bool grow, bool clear)
{
    A2NWriteResult res;
    struct W { int r, delay, end, note; float vel; };
    std::vector<W> w;
    for (const auto& nn : notes)
    {
        int r, d, e, ed;
        a2nRow (nn.t0, g, r, d); a2nRow (nn.t1, g, e, ed);
        r = juce::jmax (0, r);
        if (e <= r) e = r + 1;
        if (! w.empty() && r <= w.back().r) { ++res.dropped; continue; }   // two notes on one row: one column holds one note
        if (! w.empty() && w.back().end > r) w.back().end = r;
        w.push_back ({ r, d, e, nn.note, nn.vel });
    }
    int lastRow = 0;
    for (auto& x : w) lastRow = juce::jmax (lastRow, x.end);
    res.rows = lastRow;
    if (row0 + lastRow + 1 > p.numRows && grow)
    {
        const int target = juce::jmin (512, row0 + lastRow + 1);
        if (target > p.numRows) { p.resize (target); res.grown = true; }
    }
    if (clear) for (int r = row0; r < juce::jmin (p.numRows, row0 + lastRow + 1); ++r) p.at (r, col) = Cell {};
    for (auto& x : w)
    {
        const int r = row0 + x.r;
        if (r >= p.numRows) { ++res.dropped; continue; }
        Cell c; c.note = x.note; c.inst = inst; c.vol = juce::jlimit (1, 128, (int) std::lround (30.0f + 98.0f * x.vel));
        if (x.delay > 0) fxc::setDelay (c, x.delay);
        p.at (r, col) = c; ++res.written;
        const int e = row0 + x.end;
        if (e < p.numRows && e > r && p.at (e, col).isEmpty()) { Cell off; off.note = kNoteOff; p.at (e, col) = off; }
    }
    return res;
}

// Several notes at once: every note goes into the first column that is free (a column holds one note at a time), up to maxCols columns.
struct A2NPolyItem { int col = 0, r = 0, delay = 0, end = 0, note = 60; float vel = 0.8f; };
inline std::vector<A2NPolyItem> a2nPolyLayout (const std::vector<A2NNote>& notes, const A2NGrid& g, int maxCols, int& cols, int& dropped)
{
    std::vector<A2NPolyItem> out;
    std::vector<int> freeAt;   // per column: the row where its last note ends
    cols = 0; dropped = 0;
    std::vector<A2NNote> sorted (notes);
    std::stable_sort (sorted.begin(), sorted.end(), [] (const A2NNote& a, const A2NNote& b) { return a.t0 < b.t0; });
    for (const auto& nn : sorted)
    {
        int r, d, e, ed;
        a2nRow (nn.t0, g, r, d); a2nRow (nn.t1, g, e, ed);
        r = juce::jmax (0, r);
        if (e <= r) e = r + 1;
        int col = -1;
        for (int c = 0; c < (int) freeAt.size(); ++c) if (freeAt[(size_t) c] <= r) { col = c; break; }
        if (col < 0 && (int) freeAt.size() < maxCols) { freeAt.push_back (0); col = (int) freeAt.size() - 1; }
        if (col < 0) { ++dropped; continue; }
        // the same pitch twice in one row is one note
        bool dup = false; for (auto& o : out) if (o.r == r && o.note == nn.note) { dup = true; break; }
        if (dup) { ++dropped; continue; }
        freeAt[(size_t) col] = e;
        out.push_back ({ col, r, d, e, nn.note, nn.vel });
    }
    cols = (int) freeAt.size();
    return out;
}

inline A2NWriteResult a2nWritePoly (Pattern& p, int lead, int row0, const std::vector<A2NPolyItem>& items, int cols, int inst, bool grow, bool clear)
{
    A2NWriteResult res;
    int lastRow = 0;
    for (auto& x : items) lastRow = juce::jmax (lastRow, x.end);
    res.rows = lastRow;
    if (row0 + lastRow + 1 > p.numRows && grow)
    {
        const int target = juce::jmin (512, row0 + lastRow + 1);
        if (target > p.numRows) { p.resize (target); res.grown = true; }
    }
    if (clear) for (int c = 0; c < cols && lead + c < kMaxTracks; ++c) for (int r = row0; r < juce::jmin (p.numRows, row0 + lastRow + 1); ++r) p.at (r, lead + c) = Cell {};
    for (auto& x : items)
    {
        const int r = row0 + x.r, col = lead + x.col;
        if (r >= p.numRows || col >= kMaxTracks) { ++res.dropped; continue; }
        Cell c; c.note = x.note; c.inst = inst; c.vol = juce::jlimit (1, 128, (int) std::lround (30.0f + 98.0f * x.vel));
        if (x.delay > 0) fxc::setDelay (c, x.delay);
        p.at (r, col) = c; ++res.written;
        const int e = row0 + x.end;
        if (e < p.numRows && e > r && p.at (e, col).isEmpty()) { Cell off; off.note = kNoteOff; p.at (e, col) = off; }
    }
    return res;
}

// Writes the hits into the drum lanes of a beat kit (voices 0..voices-1 have a lane)
inline A2NWriteResult a2nWriteDrums (Pattern& p, const std::array<int, kBeatVoices>& lanes, const std::array<int, kBeatVoices>& inst, int voices, int row0,
                                     const std::vector<A2NHit>& hits, const A2NGrid& g, bool grow, bool clear)
{
    A2NWriteResult res;
    struct W { int r, delay, voice; float vel; };
    std::vector<W> w;
    for (const auto& h : hits)
    {
        if (h.voice < 0 || h.voice >= juce::jlimit (1, kBeatVoices, voices)) { ++res.dropped; continue; }
        int r, d; a2nRow (h.t, g, r, d);
        r = juce::jmax (0, r);
        bool dup = false;
        for (auto& x : w) if (x.r == r && x.voice == h.voice) { dup = true; if (h.vel > x.vel) x.vel = h.vel; }
        if (dup) { ++res.dropped; continue; }
        w.push_back ({ r, d, h.voice, h.vel });
    }
    int lastRow = 0;
    for (auto& x : w) lastRow = juce::jmax (lastRow, x.r);
    res.rows = lastRow;
    if (row0 + lastRow + 1 > p.numRows && grow)
    {
        const int target = juce::jmin (512, row0 + lastRow + 1);
        if (target > p.numRows) { p.resize (target); res.grown = true; }
    }
    if (clear)
        for (int v = 0; v < juce::jlimit (1, kBeatVoices, voices); ++v)
            for (int r = row0; r < juce::jmin (p.numRows, row0 + lastRow + 1); ++r) p.at (r, lanes[(size_t) v]) = Cell {};
    for (auto& x : w)
    {
        const int r = row0 + x.r;
        if (r >= p.numRows) { ++res.dropped; continue; }
        Cell c; c.note = 60; c.inst = inst[(size_t) x.voice]; c.vol = juce::jlimit (16, 128, (int) std::lround (24.0f + 104.0f * x.vel));
        if (x.delay > 0) fxc::setDelay (c, x.delay);
        p.at (r, lanes[(size_t) x.voice]) = c; ++res.written;
    }
    return res;
}

// How many beat-kit voices the hits need (kick, snare, hat, rim = 4; an open hat makes it 5)
inline int a2nVoicesNeeded (const std::vector<A2NHit>& hits)
{
    for (auto& h : hits) if (h.voice >= 4) return 5;
    return 4;
}

// A song of its own for hearing the result (nothing of the user's song is touched)
inline std::unique_ptr<Song> a2nAuditionSong (const A2NResult& r, int mode, const A2NGrid& g, double shift)
{
    auto s = std::make_unique<Song>();
    s->initEmpty();
    s->instruments.clear();
    s->bpm = (float) g.bpm; s->lpb = g.lpb; s->ticks = g.ticks;
    double last = 0.0;
    std::vector<A2NNote> notes = r.notes; std::vector<A2NHit> hits = r.hits;
    for (auto& nn : notes) { nn.t0 -= shift; nn.t1 -= shift; last = juce::jmax (last, nn.t1); }
    for (auto& h : hits) { h.t -= shift; last = juce::jmax (last, h.t + 0.2); }
    int rows = 16; { int rr, dd; a2nRow (last, g, rr, dd); rows = juce::jlimit (16, 512, rr + 2 * juce::jmax (1, g.lpb)); }
    s->patterns[0] = Pattern (rows);
    if (mode == 2)
    {
        s->instruments.push_back (melodyAuditionInstrument (*s, -1));
        int cols = 1, dropped = 0;
        const auto items = a2nPolyLayout (notes, g, 8, cols, dropped);
        s->numTracks = juce::jmax (1, cols);
        for (int c = 0; c < s->numTracks; ++c) s->tracks[c].inst = 0;
        a2nWritePoly (s->patterns[0], 0, 0, items, cols, 0, false, false);
    }
    else if (mode == 0)
    {
        s->instruments.push_back (melodyAuditionInstrument (*s, -1));
        s->numTracks = 1; s->tracks[0].inst = 0;
        a2nWriteMelody (s->patterns[0], 0, 0, notes, g, 0, false, false);
    }
    else
    {
        const int nv = a2nVoicesNeeded (hits);
        std::array<int, kBeatVoices> lanes {}, inst {};
        s->numTracks = nv;
        for (int v = 0; v < nv; ++v) { s->instruments.push_back (beatKitInstrument (v, "909")); s->tracks[v].inst = v; lanes[(size_t) v] = v; inst[(size_t) v] = v; }
        a2nWriteDrums (s->patterns[0], lanes, inst, nv, 0, hits, g, false, false);
    }
    return s;
}

//==============================================================================
// The take as the converter heard it: the notes (pitch up) or the hits (one row per drum) over time
class A2NPreview : public juce::Component
{
public:
    const A2NResult* result = nullptr;
    int mode = 0;
    double shift = 0.0;
    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        g.setColour (th.field); g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
        g.setColour (th.border); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 4.0f, 1.0f);
        if (result == nullptr || (result->notes.empty() && result->hits.empty()))
        {
            g.setColour (th.textDim); g.setFont (uiFont (12.5f));
            g.drawText ("Pick the audio and press Analyse", getLocalBounds(), juce::Justification::centred);
            return;
        }
        const auto r = getLocalBounds().reduced (8, 6);
        const double secs = juce::jmax (0.5, result->seconds - shift);
        auto xOf = [&] (double t) { return (float) r.getX() + (float) ((t - shift) / secs * r.getWidth()); };
        if (mode == 0)
        {
            int lo = 127, hi = 0;
            for (auto& n : result->notes) { lo = juce::jmin (lo, n.note); hi = juce::jmax (hi, n.note); }
            lo = juce::jmax (0, lo - 1); hi = juce::jmin (127, hi + 1);
            const int extra = juce::jmax (0, 11 - (hi - lo));   // at least an octave tall
            lo = juce::jmax (0, lo - extra / 2); hi = juce::jmin (127, hi + (extra - extra / 2));
            const float rowH = (float) r.getHeight() / (float) (hi - lo + 1);
            for (int nn = lo; nn <= hi; ++nn)
            {
                const bool black = nn % 12 == 1 || nn % 12 == 3 || nn % 12 == 6 || nn % 12 == 8 || nn % 12 == 10;
                if (black) { g.setColour (th.grid.withAlpha (0.35f)); g.fillRect ((float) r.getX(), (float) r.getBottom() - rowH * (float) (nn - lo + 1), (float) r.getWidth(), rowH); }
            }
            for (auto& n : result->notes)
            {
                const float x0 = xOf (n.t0), x1 = juce::jmax (x0 + 3.0f, xOf (n.t1)), y = (float) r.getBottom() - rowH * (float) (n.note - lo + 1);
                g.setColour (th.accent.withAlpha (0.45f + 0.5f * n.vel)); g.fillRoundedRectangle (x0, y + 1.0f, x1 - x0, juce::jmax (3.0f, rowH - 2.0f), 2.0f);
            }
            g.setColour (th.textDim); g.setFont (uiFont (10.5f));
            g.drawText (juce::String (pitchClassName (hi % 12)) + juce::String (hi / 12 - 1), r.getX() + 2, r.getY(), 40, 12, juce::Justification::topLeft);
            g.drawText (juce::String (pitchClassName (lo % 12)) + juce::String (lo / 12 - 1), r.getX() + 2, r.getBottom() - 12, 40, 12, juce::Justification::bottomLeft);
        }
        else
        {
            static const char* nm[kBeatVoices] = { "kick", "snare", "hat", "rim", "open hat", "clap" };
            const int lanes = 5;
            const float rowH = (float) r.getHeight() / (float) lanes;
            for (int v = 0; v < lanes; ++v)
            {
                g.setColour (th.grid.withAlpha (0.4f)); g.fillRect ((float) r.getX(), (float) r.getY() + rowH * (float) v, (float) r.getWidth(), 1.0f);
                g.setColour (th.textDim); g.setFont (uiFont (10.5f)); g.drawText (nm[v], r.getX() + 2, (int) ((float) r.getY() + rowH * (float) v + 1.0f), 60, 12, juce::Justification::topLeft);
            }
            for (auto& h : result->hits)
            {
                const float x = xOf (h.t), y = (float) r.getY() + rowH * (float) juce::jmin (4, h.voice);
                g.setColour (th.accent2.withAlpha (0.4f + 0.55f * h.vel)); g.fillRoundedRectangle (x - 2.0f, y + 3.0f, 5.0f, rowH - 6.0f, 2.0f);
            }
        }
    }
};

//==============================================================================
class AudioToNotesDialog : public juce::Component, private juce::Timer
{
public:
    // what the main window does for the dialog
    std::function<int()> prepareMelody;     // makes sure there is a track under the cursor; returns it (or -1)
    std::function<bool (std::array<int, kBeatVoices>&, std::array<int, kBeatVoices>&, int, const juce::String&)> prepareDrums;
    std::function<void (int)> setTempo;
    std::function<void (const juce::String&)> status;
    std::function<void (const juce::String&, std::function<void (const juce::File&)>, juce::Component*)> pickFile;
    std::function<void (std::shared_ptr<const juce::AudioBuffer<float>>)> playAudition;
    std::function<void()> stopAudition;
    std::function<double()> auditionRate;
    std::function<bool()> auditionActive;
    std::function<void()> changed;          // the pattern was edited (the grid shows it)
    std::function<int (int, int)> ensureColumns;   // (leader track, columns wanted): adds columns to the track; returns how many it has now

    AudioToNotesDialog (Song& s, TrackerGrid& g) : song (s), grid (g)
    {
        const auto th = Config::get().theme();
        auto lbl = [&] (juce::Label& l, const juce::String& t, float size = 13.0f, bool bold = false)
        {
            l.setText (t, juce::dontSendNotification); l.setColour (juce::Label::textColourId, th.text); l.setFont (uiFont (size, bold)); addAndMakeVisible (l);
        };
        auto slider = [&] (juce::Slider& sl, double lo, double hi, double step, double v)
        {
            sl.setSliderStyle (juce::Slider::LinearHorizontal); sl.setTextBoxStyle (juce::Slider::TextBoxRight, false, 44, 22);
            sl.setRange (lo, hi, step); sl.setValue (v, juce::dontSendNotification); addAndMakeVisible (sl);
        };
        lbl (titleL, "Audio to notes", 16.0f, true);
        lbl (hintL, "Hum, sing or whistle a melody, play chords (piano, guitar, a full mix), or beatbox / tap a rhythm, and turn it into notes. Record it first (Instrument > Record audio into a new instrument, Ctrl+Shift+R) or open an audio file.", 12.0f);
        hintL.setMinimumHorizontalScale (1.0f);
        lbl (sourceL, "Audio");
        sourceBox.onChange = [this] { clearResult(); };
        addAndMakeVisible (sourceBox);
        openBtn.setButtonText ("Open file...");
        openBtn.onClick = [this] { openFile(); };
        addAndMakeVisible (openBtn);
        lbl (modeL, "Convert to");
        modeBox.addItem ("Melody (hum, sing, whistle, a lead)", 1); modeBox.addItem ("Drums (beatbox, tapping, a drum loop)", 2); modeBox.addItem ("Chords (polyphonic: piano, guitar, a full mix)", 3);
        modeBox.setSelectedId (1, juce::dontSendNotification);
        modeBox.onChange = [this] { clearResult(); updateEnabled(); };
        addAndMakeVisible (modeBox);
        lbl (sensL, "Sensitivity"); slider (sens, 0, 100, 1, 50); sens.onValueChange = [this] { clearResult(); };
        sens.setTooltip ("Higher hears quieter notes and softer hits (and more mistakes). Lower is stricter.");
        lbl (voicesL, "Notes at once"); slider (voices, 2, 8, 1, 5); voices.onValueChange = [this] { clearResult(); };
        voices.setTooltip ("Chords mode: the most notes that are looked for at the same moment. Fewer is cleaner, more finds big chords.");
        lbl (minL, "Shortest note (ms)"); slider (minLen, 30, 300, 5, 70); minLen.onValueChange = [this] { clearResult(); };
        lbl (octL, "Octave");
        for (int o = -2; o <= 2; ++o) octBox.addItem (o == 0 ? "As sung" : (o > 0 ? "+" : "") + juce::String (o), o + 3);
        octBox.setSelectedId (3, juce::dontSendNotification);
        octBox.onChange = [this] { clearResult(); };
        addAndMakeVisible (octBox);
        tuneBtn.setButtonText ("Follow my tuning"); tuneBtn.setToggleState (true, juce::dontSendNotification);
        tuneBtn.setTooltip ("Removes a constant flat or sharp offset of the whole take before the notes are rounded to semitones");
        tuneBtn.onClick = [this] { clearResult(); };
        addAndMakeVisible (tuneBtn);
        snapBtn.setButtonText ("Snap to the song's scale");
        snapBtn.setEnabled (song.scaleType >= 0);
        snapBtn.setTooltip (song.scaleType >= 0 ? "Moves every note to the nearest note of the song's key" : "Set the song's key first (piano roll > Scale)");
        snapBtn.onClick = [this] { clearResult(); };
        addAndMakeVisible (snapBtn);
        lbl (tempoL, "Tempo");
        tempoBox.addItem ("The song's tempo", 1); tempoBox.addItem ("Detect from the audio (sets the song tempo)", 2);
        tempoBox.setSelectedId (1, juce::dontSendNotification);
        addAndMakeVisible (tempoBox);
        lbl (gridL, "Quantise");
        gridBox.addItem ("Every row", 1); gridBox.addItem ("Every 2 rows", 2); gridBox.addItem ("Every beat", 3); gridBox.addItem ("Off (keep the timing)", 4);
        gridBox.setSelectedId (1, juce::dontSendNotification);
        addAndMakeVisible (gridBox);
        alignBtn.setButtonText ("First sound on the first row"); alignBtn.setToggleState (true, juce::dontSendNotification);
        alignBtn.setTooltip ("Starts the notes at the cursor row even when the take began with some silence");
        addAndMakeVisible (alignBtn);
        replaceBtn.setButtonText ("Replace what is there"); replaceBtn.setToggleState (true, juce::dontSendNotification);
        addAndMakeVisible (replaceBtn);
        growBtn.setButtonText ("Make the pattern longer if needed"); growBtn.setToggleState (true, juce::dontSendNotification);
        addAndMakeVisible (growBtn);
        preview.result = &result;
        addAndMakeVisible (preview);
        lbl (infoL, {}, 12.0f);
        infoL.setJustificationType (juce::Justification::topLeft);
        analyseBtn.setButtonText ("Analyse"); analyseBtn.onClick = [this] { analyse(); };
        addAndMakeVisible (analyseBtn);
        heardBtn.setButtonText ("Hear the result"); heardBtn.onClick = [this] { hear (false); };
        heardBtn.setTooltip ("Plays what would be written, as a loop, without writing anything. Click again to stop.");
        addAndMakeVisible (heardBtn);
        origBtn.setButtonText ("Hear the original"); origBtn.onClick = [this] { hear (true); };
        addAndMakeVisible (origBtn);
        writeBtn.setButtonText ("Write to the pattern"); writeBtn.onClick = [this] { write(); };
        writeBtn.setTooltip ("Melody: into the track under the cursor, from the cursor row. Chords: the same, with one extra column for every note that sounds at the same time. Drums: into new drum tracks from the cursor track.");
        addAndMakeVisible (writeBtn);
        closeBtn.setButtonText ("Close");
        closeBtn.onClick = [this] { stopHearing(); if (auto* dw = findParentComponentOfClass<juce::DialogWindow>()) dw->setVisible (false); };
        addAndMakeVisible (closeBtn);
        refreshSources (-1);
        updateEnabled();
        startTimerHz (4);
        setSize (700, 594);
    }
    ~AudioToNotesDialog() override { stopTimer(); }

    // dev (the snapshot flag): put a take in the window as if it was opened, and convert it
    void testShow (const juce::AudioBuffer<float>& b, double sr, const juce::String& name, int mode)
    {
        fileBuf = std::make_shared<juce::AudioBuffer<float>> (b); fileSr = sr; fileName = name;
        refreshSources (0);
        modeBox.setSelectedId (mode + 1, juce::dontSendNotification);
        updateEnabled();
        clearResult();
        analyse();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16);
        titleL.setBounds (r.removeFromTop (26));
        hintL.setBounds (r.removeFromTop (34)); r.removeFromTop (4);
        auto row = r.removeFromTop (28);
        openBtn.setBounds (row.removeFromRight (110)); row.removeFromRight (8);
        sourceL.setBounds (row.removeFromLeft (110)); sourceBox.setBounds (row);
        r.removeFromTop (6);
        row = r.removeFromTop (28);
        modeL.setBounds (row.removeFromLeft (110)); modeBox.setBounds (row);
        r.removeFromTop (6);
        row = r.removeFromTop (26);
        sensL.setBounds (row.removeFromLeft (110)); sens.setBounds (row.removeFromLeft (row.getWidth() / 2 - 8)); row.removeFromLeft (16);
        minL.setBounds (row.removeFromLeft (120)); minLen.setBounds (row);
        r.removeFromTop (6);
        row = r.removeFromTop (26);
        voicesL.setBounds (row.removeFromLeft (110)); voices.setBounds (row.removeFromLeft (row.getWidth() / 2 - 8));
        r.removeFromTop (6);
        row = r.removeFromTop (28);
        octL.setBounds (row.removeFromLeft (110)); octBox.setBounds (row.removeFromLeft (150)); row.removeFromLeft (16);
        tuneBtn.setBounds (row.removeFromLeft (160)); snapBtn.setBounds (row);
        r.removeFromTop (6);
        row = r.removeFromTop (28);
        tempoL.setBounds (row.removeFromLeft (110)); tempoBox.setBounds (row.removeFromLeft (290)); row.removeFromLeft (16);
        gridL.setBounds (row.removeFromLeft (64)); gridBox.setBounds (row);
        r.removeFromTop (6);
        row = r.removeFromTop (24);
        alignBtn.setBounds (row.removeFromLeft (210)); replaceBtn.setBounds (row.removeFromLeft (190)); growBtn.setBounds (row);
        r.removeFromTop (10);
        auto bottom = r.removeFromBottom (30);
        closeBtn.setBounds (bottom.removeFromRight (90)); bottom.removeFromRight (8);
        writeBtn.setBounds (bottom.removeFromRight (170)); bottom.removeFromRight (8);
        analyseBtn.setBounds (bottom.removeFromLeft (100)); bottom.removeFromLeft (8);
        heardBtn.setBounds (bottom.removeFromLeft (130)); bottom.removeFromLeft (8);
        origBtn.setBounds (bottom.removeFromLeft (140));
        r.removeFromBottom (8);
        infoL.setBounds (r.removeFromBottom (36)); r.removeFromBottom (4);
        preview.setBounds (r);
    }
    void paint (juce::Graphics& g) override { g.fillAll (Config::get().theme().card); }

    // (dev / tests)
    A2NParams params() const
    {
        A2NParams p;
        p.mode = modeBox.getSelectedId() - 1;
        p.sens = (float) sens.getValue() / 100.0f; p.minNoteMs = (int) minLen.getValue(); p.voices = (int) voices.getValue();
        p.octave = octBox.getSelectedId() - 3; p.followTuning = tuneBtn.getToggleState();
        if (snapBtn.getToggleState() && song.scaleType >= 0) { p.scaleRoot = song.scaleRoot; p.scaleType = song.scaleType; }
        return p;
    }

private:
    struct Source { juce::String label; int instrument = -1; };   // instrument -1: the opened file

    void timerCallback() override
    {
        const bool on = auditionActive && auditionActive();
        if (! on && (heardBtn.getButtonText() == "Stop" || origBtn.getButtonText() == "Stop")) { heardBtn.setButtonText ("Hear the result"); origBtn.setButtonText ("Hear the original"); }
        checkSources();
    }

    // which sampler instruments can be a source, and how long they are (a take recorded while this window is open changes it)
    juce::int64 sourceSignature() const
    {
        juce::int64 h = fileBuf != nullptr ? 7 : 0;
        for (int i = 0; i < (int) song.instruments.size(); ++i)
        {
            const auto& in = song.instruments[(size_t) i];
            if (in.type == Instrument::Sampler && in.sample.getNumSamples() > 2048 && in.sampleRate > 0.0 && ! in.source.startsWith ("builtin:"))
                h = h * 1000003 + (juce::int64) i * 7919 + (juce::int64) in.sample.getNumSamples() + (juce::int64) in.name.hashCode();
        }
        return h;
    }

    // A take that was recorded (or an instrument that was loaded) while the window is open joins the list, and is picked when it is new.
    void checkSources()
    {
        const juce::ScopedTryLock tl (song.lock);
        if (! tl.isLocked() || sourceSignature() == lastSig) return;
        const int sel = sourceBox.getSelectedId() - 1;
        const int keepInst = sel >= 0 && sel < (int) sources.size() ? sources[(size_t) sel].instrument : -2;   // (-1 is the opened file)
        const size_t before = sources.size();
        refreshSources (-1);
        if (sources.empty()) { clearResult(); return; }
        int pick = 0;
        if (sources.size() > before) pick = (int) sources.size() - 1;
        else for (int i = 0; i < (int) sources.size(); ++i) if (sources[(size_t) i].instrument == keepInst) { pick = i; break; }
        sourceBox.setSelectedId (pick + 1, juce::dontSendNotification);
        if (sources[(size_t) pick].instrument != keepInst) clearResult();
    }

    void refreshSources (int select)
    {
        sources.clear(); sourceBox.clear (juce::dontSendNotification);
        if (fileBuf != nullptr) sources.push_back ({ "File: " + fileName, -1 });
        {
            const juce::ScopedLock sl (song.lock);
            for (int i = 0; i < (int) song.instruments.size(); ++i)
            {
                const auto& in = song.instruments[(size_t) i];
                if (in.type == Instrument::Sampler && in.sample.getNumSamples() > 2048 && in.sampleRate > 0.0 && ! in.source.startsWith ("builtin:"))
                    sources.push_back ({ juce::String (i + 1) + "  " + in.name + "  (" + juce::String ((double) in.sample.getNumSamples() / in.sampleRate, 1) + " s)", i });
            }
        }
        for (int i = 0; i < (int) sources.size(); ++i) sourceBox.addItem (sources[(size_t) i].label, i + 1);
        if (sources.empty()) sourceBox.setTextWhenNothingSelected ("No audio yet: record a take or open a file");
        sourceBox.setSelectedId (select >= 0 ? select + 1 : (sources.empty() ? 0 : 1), juce::dontSendNotification);
        lastSig = sourceSignature();
    }

    void openFile()
    {
        if (! pickFile) return;
        juce::Component::SafePointer<AudioToNotesDialog> safe (this);
        pickFile ("Audio to convert", [safe] (const juce::File& f)
        {
            if (safe == nullptr || ! f.existsAsFile()) return;
            Instrument in;
            if (! in.loadSource (f.getFullPathName()) || in.sample.getNumSamples() < 2048) { safe->infoL.setText ("That file could not be read.", juce::dontSendNotification); return; }
            safe->fileBuf = std::make_shared<juce::AudioBuffer<float>> (std::move (in.sample));
            safe->fileSr = in.sampleRate; safe->fileName = f.getFileName();
            safe->refreshSources (0);
            safe->clearResult();
        }, this);
    }

    // the audio that is selected (a copy: the song keeps playing while this is analysed)
    std::shared_ptr<juce::AudioBuffer<float>> currentAudio (double& sr) const
    {
        const int sel = sourceBox.getSelectedId() - 1;
        if (sel < 0 || sel >= (int) sources.size()) return nullptr;
        const auto& s = sources[(size_t) sel];
        if (s.instrument < 0) { sr = fileSr; return fileBuf; }
        const juce::ScopedLock sl (song.lock);
        if (s.instrument >= (int) song.instruments.size()) return nullptr;
        const auto& in = song.instruments[(size_t) s.instrument];
        sr = in.sampleRate;
        return std::make_shared<juce::AudioBuffer<float>> (in.sample);
    }

    void clearResult() { stopHearing(); result = {}; shift = 0.0; preview.mode = modeBox.getSelectedId() == 2 ? 1 : 0; preview.repaint(); }
    void updateEnabled()
    {
        const bool mel = modeBox.getSelectedId() != 2, poly = modeBox.getSelectedId() == 3;
        voices.setEnabled (poly);
        minLen.setEnabled (mel); octBox.setEnabled (mel); tuneBtn.setEnabled (mel); snapBtn.setEnabled (mel && song.scaleType >= 0);
        preview.mode = mel ? 0 : 1; preview.repaint();
    }

    void analyse()
    {
        double sr = 44100.0;
        const auto buf = currentAudio (sr);
        if (buf == nullptr || buf->getNumSamples() < 2048) { infoL.setText ("Pick some audio first (record a take or open a file).", juce::dontSendNotification); return; }
        const auto p = params();
        const int maxN = (int) (sr * 90.0);   // (a longer take would keep the window busy for seconds: only its first 90 s are analysed)
        const bool cutShort = buf->getNumSamples() > maxN;
        juce::AudioBuffer<float> head;
        if (cutShort) { head.setSize (buf->getNumChannels(), maxN); for (int c = 0; c < head.getNumChannels(); ++c) head.copyFrom (c, 0, *buf, c, 0, maxN); }
        const auto& src = cutShort ? head : *buf;
        result = p.mode == 0 ? a2nMelody (src, sr, p) : p.mode == 2 ? a2nPoly (src, sr, p) : a2nDrums (src, sr, p);
        if (cutShort) result.message << " (only the first 90 s were analysed)";
        double first = 1.0e9;
        for (auto& n : result.notes) first = juce::jmin (first, n.t0);
        for (auto& h : result.hits) first = juce::jmin (first, h.t);
        shift = (alignBtn.getToggleState() && first < 1.0e8) ? first : 0.0;
        preview.mode = p.mode == 1 ? 1 : 0; preview.shift = shift; preview.repaint();
        infoL.setText (result.message, juce::dontSendNotification);
        if (status) status (result.message);
    }

    A2NGrid makeGrid (double bpm) const
    {
        A2NGrid g; g.bpm = bpm; g.lpb = juce::jmax (1, song.lpb); g.ticks = juce::jmax (1, song.ticks);
        switch (gridBox.getSelectedId()) { case 2: g.gridRows = 2; break; case 3: g.gridRows = g.lpb; break; case 4: g.gridRows = 0; break; default: g.gridRows = 1; break; }
        return g;
    }

    double chosenTempo (const juce::AudioBuffer<float>* buf, double sr, bool apply)
    {
        double bpm = song.bpm;
        if (tempoBox.getSelectedId() == 2 && buf != nullptr)
        {
            const auto d = detectBpm (*buf, sr);
            if (d.bpm > 0.0f && d.confidence >= 0.5f) { bpm = std::round ((double) d.bpm); if (apply && setTempo) setTempo ((int) bpm); }
            else if (apply) infoL.setText ("No steady tempo found in the audio: the song's tempo is used.", juce::dontSendNotification);
        }
        return bpm;
    }

    void hear (bool original)
    {
        if (auditionActive && auditionActive()) { stopHearing(); return; }
        if (! playAudition) return;
        double sr = 44100.0;
        const auto buf = currentAudio (sr);
        if (buf == nullptr) return;
        if (original)
        {
            // resampled to the output rate is not needed for a quick listen: the player plays frames as they are, so the pitch follows the rate ratio
            const double rate = auditionRate ? auditionRate() : 44100.0;
            const double ratio = sr > 0.0 ? rate / sr : 1.0;
            if (std::abs (ratio - 1.0) < 0.001) playAudition (buf);
            else
            {
                const int n = juce::jmax (1, (int) ((double) buf->getNumSamples() * ratio));
                auto out = std::make_shared<juce::AudioBuffer<float>> (buf->getNumChannels(), n);
                for (int c = 0; c < buf->getNumChannels(); ++c)
                    for (int i = 0; i < n; ++i)
                    {
                        const double pos = (double) i / ratio; const int i0 = juce::jmin (buf->getNumSamples() - 1, (int) pos); const int i1 = juce::jmin (buf->getNumSamples() - 1, i0 + 1);
                        const float f = (float) (pos - i0);
                        out->setSample (c, i, buf->getSample (c, i0) * (1.0f - f) + buf->getSample (c, i1) * f);
                    }
                playAudition (out);
            }
            origBtn.setButtonText ("Stop");
            return;
        }
        if (result.notes.empty() && result.hits.empty()) analyse();
        if (result.notes.empty() && result.hits.empty()) return;
        const auto g = makeGrid (chosenTempo (buf.get(), sr, false));
        const auto tmp = a2nAuditionSong (result, modeBox.getSelectedId() - 1, g, shift);
        playAudition (renderLoop (*tmp, auditionRate ? auditionRate() : 44100.0));
        heardBtn.setButtonText ("Stop");
    }
    void stopHearing()
    {
        if (stopAudition && auditionActive && auditionActive()) stopAudition();
        heardBtn.setButtonText ("Hear the result"); origBtn.setButtonText ("Hear the original");
    }

    void write()
    {
        stopHearing();
        double sr = 44100.0;
        const auto buf = currentAudio (sr);
        if (result.notes.empty() && result.hits.empty()) analyse();
        if (result.notes.empty() && result.hits.empty() || buf == nullptr) return;
        const int mode = modeBox.getSelectedId() - 1;
        const auto g = makeGrid (chosenTempo (buf.get(), sr, true));
        auto* p = grid.pat();
        if (p == nullptr) return;
        const int row0 = grid.cursorRow;
        const bool grow = growBtn.getToggleState(), clear = replaceBtn.getToggleState();
        auto notes = result.notes; auto hits = result.hits;
        for (auto& n : notes) { n.t0 -= shift; n.t1 -= shift; }
        for (auto& h : hits) h.t -= shift;
        A2NWriteResult wr;
        if (mode == 0)
        {
            const int lead = prepareMelody ? prepareMelody() : -1;
            if (lead < 0) return;
            const int inst = song.tracks[(size_t) lead].inst >= 0 ? kNone : grid.currentInst;
            grid.edit ([&] (Pattern& pp) { wr = a2nWriteMelody (pp, lead, row0, notes, g, inst, grow, clear); });
        }
        else if (mode == 2)
        {
            const int lead = prepareMelody ? prepareMelody() : -1;
            if (lead < 0) return;
            int cols = 1, dropped = 0;
            const auto items = a2nPolyLayout (notes, g, 8, cols, dropped);
            const int have = ensureColumns ? ensureColumns (lead, cols) : 1;
            const int inst = song.tracks[(size_t) lead].inst >= 0 ? kNone : grid.currentInst;
            const int use = juce::jmax (1, juce::jmin (cols, have));
            std::vector<A2NPolyItem> fit; for (auto& it : items) if (it.col < use) fit.push_back (it);
            grid.edit ([&] (Pattern& pp) { wr = a2nWritePoly (pp, lead, row0, fit, use, inst, grow, clear); });
            wr.dropped += dropped + (int) (items.size() - fit.size());
        }
        else
        {
            std::array<int, kBeatVoices> lanes {}, inst {};
            const int nv = a2nVoicesNeeded (hits);
            if (! prepareDrums || ! prepareDrums (lanes, inst, nv, "909")) return;
            grid.edit ([&] (Pattern& pp) { wr = a2nWriteDrums (pp, lanes, inst, nv, row0, hits, g, grow, clear); });
        }
        juce::String msg = "Wrote " + juce::String (wr.written) + (mode != 1 ? " notes" : " hits") + " (" + juce::String (wr.rows + 1) + " rows"
                         + (wr.grown ? ", the pattern was made longer" : "") + ")";
        if (wr.dropped > 0) msg << "; " << wr.dropped << " did not fit (the same row twice, no free column, or past the end of the pattern)";
        infoL.setText (msg, juce::dontSendNotification);
        if (status) status (msg);
        if (changed) changed();
    }

    Song& song;
    TrackerGrid& grid;
    std::vector<Source> sources;
    juce::int64 lastSig = 0;
    std::shared_ptr<juce::AudioBuffer<float>> fileBuf;
    double fileSr = 44100.0;
    juce::String fileName;
    A2NResult result;
    double shift = 0.0;
    juce::Label titleL, hintL, sourceL, modeL, sensL, voicesL, minL, octL, tempoL, gridL, infoL;
    juce::ComboBox sourceBox, modeBox, octBox, tempoBox, gridBox;
    juce::Slider sens, minLen, voices;
    juce::ToggleButton tuneBtn, snapBtn, alignBtn, replaceBtn, growBtn;
    A2NPreview preview;
    juce::TextButton openBtn, analyseBtn, heardBtn, origBtn, writeBtn, closeBtn;
};
}
