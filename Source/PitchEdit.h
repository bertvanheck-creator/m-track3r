#pragma once
// Pitch editor for samples (in the spirit of Melodyne's polyphonic editing): the notes inside a recording are found (chords, a guitar, a piano, a
// sung line), shown as blobs (their thickness is the loudness, the line inside is the real pitch, vibrato and drift included) on a pitch grid, and
// every note can be dragged to another pitch on its own while the other notes keep sounding as they are.
//
//   find     the polyphonic note finder of "Audio to notes" (a2nPoly; a2nMelody for a single voice) gives every note's start, end and semitone; then the
//            pitch of every note is followed every 10 ms on its own partials (the first four harmonics, parabolic peak interpolation), which gives the
//            pitch line, the exact centre pitch (the median) and the loudness line of the note.
//   change   a phase vocoder with peak shifting: the signal is cut into overlapping frames (4096 samples, 8x overlap). In every frame the partials of
//            the edited notes (their harmonics, found at multiples of the followed pitch) are moved to the new pitch: the bins around each partial are
//            shifted and their phase is rotated so that the partial goes on with the new frequency from frame to frame. Everything that belongs to no
//            edited note (the other notes, noise, the attack of a pluck) stays exactly where it was. A note that is not touched is not changed at all.
//   drift    "straighten" takes the pitch line of a note towards a flat line: the amount of shift is different in every frame (the vibrato goes away).
//   limit    a partial that two notes share (a note and its octave or fifth) belongs to the first note that claims it, like in any spectral editor.
#include "AudioToNotes.h"
#include "Engine.h"
#include "Config.h"
#include "Look.h"

namespace tk
{
struct PedNote
{
    double t0 = 0.0, t1 = 0.0;   // seconds from the start of the analysed range
    double src = 60.0;           // the centre pitch found, in fractional MIDI notes
    double dst = 60.0;           // the centre pitch wanted
    float gain = 1.0f;           // 0 removes the note, 1 leaves its level
    float straight = 0.0f;       // 0 keeps the vibrato / drift of the pitch line, 1 makes it flat
    double step = 0.01;          // seconds between the points of env and curve
    std::vector<float> env;      // loudness of the note, 0..1 (relative to the loudest note)
    std::vector<float> curve;    // the pitch of the note over time, fractional MIDI notes

    bool edited() const { return std::abs (dst - src) > 1.0e-4 || std::abs (gain - 1.0f) > 1.0e-3f || straight > 1.0e-3f; }
    bool moves() const { return std::abs (dst - src) > 1.0e-4 || straight > 1.0e-3f; }
    template <typename V> static double lerpAt (const V& v, double x, double def)
    {
        if (v.empty()) return def;
        if (x <= 0.0) return (double) v.front();
        const int i = (int) x;
        if (i >= (int) v.size() - 1) return (double) v.back();
        const double f = x - (double) i;
        return (double) v[(size_t) i] * (1.0 - f) + (double) v[(size_t) i + 1] * f;
    }
    double curveAt (double t) const { return lerpAt (curve, (t - t0) / step, src); }
    double envAt (double t) const { return lerpAt (env, (t - t0) / step, 0.5); }
    double shownAt (double t) const { return dst + (curveAt (t) - src) * (1.0 - (double) straight); }   // the pitch the note is going to have
};

namespace ped
{
constexpr int kMaxH = 200;   // partials per note that are moved (up to 16 kHz for any note above about 80 Hz)

inline double hzOf (double midi) { return 440.0 * std::pow (2.0, (midi - 69.0) / 12.0); }
inline double midiOf (double hz) { return 69.0 + 12.0 * std::log2 (hz / 440.0); }

inline void ifft (std::vector<std::complex<float>>& a)
{
    for (auto& v : a) v = std::conj (v);
    a2nFft (a);
    const float s = 1.0f / (float) a.size();
    for (auto& v : a) v = std::conj (v) * s;
}

inline int frameSize (double sr) { return sr > 60000.0 ? 8192 : 4096; }

// Follows the pitch and the loudness of every note every 10 ms, and sets the centre pitch of the note from it.
inline void analyseMono (const std::vector<float>& mono, double sr, std::vector<PedNote>& notes, bool normalise, bool setPitch = true)
{
    const int N = frameSize (sr);
    if ((int) mono.size() < N) return;
    std::vector<float> win ((size_t) N);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) N);
    std::vector<std::complex<float>> a ((size_t) N);
    std::vector<float> mag ((size_t) N / 2 + 1);
    float loudest = 1.0e-9f;
    for (auto& n : notes)
    {
        const int cnt = juce::jmax (2, (int) std::ceil ((n.t1 - n.t0) / n.step) + 1);
        n.curve.assign ((size_t) cnt, (float) n.src);
        n.env.assign ((size_t) cnt, 0.0f);
        std::vector<char> got ((size_t) cnt, 0);
        double prev = n.src;
        for (int i = 0; i < cnt; ++i)
        {
            const double t = n.t0 + (double) i * n.step;
            const int start = (int) std::lround (t * sr) - N / 2;
            if (start < 0 || start + N > (int) mono.size()) { n.curve[(size_t) i] = (float) prev; continue; }
            for (int k = 0; k < N; ++k) a[(size_t) k] = { mono[(size_t) (start + k)] * win[(size_t) k], 0.0f };
            a2nFft (a);
            for (int k = 0; k <= N / 2; ++k) mag[(size_t) k] = std::abs (a[(size_t) k]);
            double sum = 0.0, wsum = 0.0, level = 0.0;
            const int hMax = hzOf (prev) < 200.0 ? 8 : 4;   // (a low note has no partial a window can resolve below ~250 Hz: more partials)
            for (int h = 1; h <= hMax; ++h)
            {
                const double cb = hzOf (prev) * (double) h * (double) N / sr;
                const double hwB = juce::jmax (0.034 * cb, 1.7);   // (half the search band, in bins: at least enough bins for a peak)
                if (hwB > 0.07 * cb * 1.5) continue;           // (the band would reach into the neighbouring semitones)
                const int lo = juce::jmax (2, (int) std::floor (cb - hwB)), hi = juce::jmin (N / 2 - 2, (int) std::ceil (cb + hwB));
                if (hi <= lo) continue;
                int p = lo; for (int k = lo; k <= hi; ++k) if (mag[(size_t) k] > mag[(size_t) p]) p = k;
                if (p <= lo || p >= hi || mag[(size_t) p] < 1.0e-6f) continue;
                const double la = std::log (mag[(size_t) p - 1] + 1.0e-12), lb = std::log (mag[(size_t) p] + 1.0e-12), lc = std::log (mag[(size_t) p + 1] + 1.0e-12);
                const double den = la - 2.0 * lb + lc;
                const double d = std::abs (den) < 1.0e-9 ? 0.0 : juce::jlimit (-0.5, 0.5, 0.5 * (la - lc) / den);
                const double m = midiOf (((double) p + d) * sr / (double) N / (double) h);
                const double w = (double) mag[(size_t) p] / (double) h;
                sum += m * w; wsum += w; level += (double) mag[(size_t) p];
            }
            if (wsum > 0.0)
            {
                const double m = sum / wsum;
                if (std::abs (m - n.src) < 1.2) { prev = m; got[(size_t) i] = 1; }
                n.curve[(size_t) i] = (float) prev;
                n.env[(size_t) i] = (float) level;
            }
            else n.curve[(size_t) i] = (float) prev;
        }
        // a short gap keeps the last pitch; smooth both lines a little
        for (int pass = 0; pass < 2; ++pass)
        {
            std::vector<float> c2 (n.curve), e2 (n.env);
            for (int i = 1; i + 1 < cnt; ++i) { c2[(size_t) i] = (n.curve[(size_t) i - 1] + 2.0f * n.curve[(size_t) i] + n.curve[(size_t) i + 1]) * 0.25f; e2[(size_t) i] = (n.env[(size_t) i - 1] + 2.0f * n.env[(size_t) i] + n.env[(size_t) i + 1]) * 0.25f; }
            n.curve = c2; n.env = e2;
        }
        std::vector<float> v; for (int i = 0; i < cnt; ++i) if (got[(size_t) i]) v.push_back (n.curve[(size_t) i]);
        if (v.size() >= 3) { const double m = a2nMedian (v); if (setPitch && std::abs (m - n.src) < 0.5) { n.src = n.dst = m; } }
        for (float e : n.env) loudest = juce::jmax (loudest, e);
    }
    if (normalise) for (auto& n : notes) for (auto& e : n.env) e = juce::jlimit (0.0f, 1.0f, e / loudest);
}
inline void analyse (const juce::AudioBuffer<float>& b, double sr, std::vector<PedNote>& notes) { analyseMono (a2nMono (b), sr, notes, true); }

// The exact pitch of a note (fractional MIDI): a long window (370 ms, so even a bass note has its partials apart), three places in the note, and
// the candidate within 1.5 semitones of the found pitch whose first ten partials carry the most energy. Gives `def` when nothing can be measured.
inline double measurePitch (const std::vector<float>& mono, double sr, double t0, double t1, double def)
{
    int NN = 1; while ((double) NN < 0.37 * sr) NN <<= 1;
    if ((int) mono.size() < NN || t1 - t0 < 0.1) return def;
    std::vector<float> win ((size_t) NN);
    for (int i = 0; i < NN; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) NN);
    std::vector<std::complex<float>> a ((size_t) NN);
    constexpr int C = 61;
    std::vector<double> score (C, 0.0);
    int used = 0;
    for (double fr : { 0.3, 0.5, 0.7 })
    {
        const int start = juce::jlimit (0, (int) mono.size() - NN, (int) std::lround ((t0 + (t1 - t0) * fr) * sr) - NN / 2);
        for (int i = 0; i < NN; ++i) a[(size_t) i] = { mono[(size_t) (start + i)] * win[(size_t) i], 0.0f };
        a2nFft (a);
        std::vector<float> mag ((size_t) NN / 2 + 1);
        for (int k = 0; k <= NN / 2; ++k) mag[(size_t) k] = std::abs (a[(size_t) k]);
        double ref = 0.0; int cnt = 0;
        for (int k = (int) (50.0 * NN / sr); k < (int) (5000.0 * NN / sr) && k < NN / 2; ++k) { ref += mag[(size_t) k]; ++cnt; }
        ref = ref / juce::jmax (1, cnt) + 1.0e-9;
        for (int ci = 0; ci < C; ++ci)
        {
            const double f0 = hzOf (def - 1.5 + 0.05 * (double) ci);
            double sc = 0.0;
            for (int h = 1; h <= 10; ++h)
            {
                const double bin = f0 * (double) h * (double) NN / sr;
                if (bin >= NN / 2 - 2) break;
                const int k = (int) bin; const double fx = bin - (double) k;
                const double m = (double) mag[(size_t) k] * (1.0 - fx) + (double) mag[(size_t) k + 1] * fx;
                sc += std::log (1.0 + m / ref) / std::sqrt ((double) h);
            }
            score[(size_t) ci] += sc;
        }
        ++used;
    }
    if (used == 0) return def;
    int b = 0; for (int i = 1; i < C; ++i) if (score[(size_t) i] > score[(size_t) b]) b = i;
    double d = 0.0;
    if (b > 0 && b < C - 1) { const double la = score[(size_t) b - 1], lb = score[(size_t) b], lc = score[(size_t) b + 1], den = la - 2.0 * lb + lc; if (den < -1.0e-12) d = juce::jlimit (-0.5, 0.5, 0.5 * (la - lc) / den); }
    return def - 1.5 + 0.05 * ((double) b + d);
}

// Cleans up the notes the finder gave, with every note's own loudness line (the sum of its first four partials, followed every 10 ms):
//   merge   two pieces of one pitch with no real dip between them are one note (a long note that was cut in parts),
//   cut     a deep dip, or a new attack (the level jumps up) inside a note starts a new note (a repeated note that was taken as one),
//   edges   the start and the end are put where the note's own level begins and ends: trimmed where it is not there yet, stretched while it is
//           still clearly there and falling (the tail of a ring, the start of an attack),
//   weak    notes whose level is far below the loudest are dropped (the sensitivity sets how far).
inline void refine (const std::vector<float>& mono, double sr, std::vector<PedNote>& notes, float sens)
{
    const double len = (double) mono.size() / sr;
    if (notes.empty() || len < 0.3) return;
    auto rawEnv = [&] (PedNote& n) { std::vector<PedNote> v { n }; analyseMono (mono, sr, v, false); n = v[0]; };
    auto atT = [] (const PedNote& n, double t) { return juce::jlimit (0, (int) n.env.size() - 1, (int) std::lround ((t - n.t0) / n.step)); };

    // merge
    for (bool again = true; again;)
    {
        again = false;
        std::sort (notes.begin(), notes.end(), [] (const PedNote& a, const PedNote& b) { return a.t0 < b.t0; });
        for (size_t i = 0; i < notes.size() && ! again; ++i)
            for (size_t j = 0; j < notes.size() && ! again; ++j)
            {
                if (i == j) continue;
                auto &a = notes[i], &b = notes[j];
                if (std::abs (a.src - b.src) > 0.45 || b.t0 < a.t0 || b.t0 - a.t1 > 0.35 || (b.t0 == a.t0 && j < i)) continue;
                PedNote m = a; m.t0 = a.t0; m.t1 = juce::jmax (a.t1, b.t1);
                rawEnv (m);
                const int ia = atT (m, a.t1), ib = atT (m, b.t0);
                float gap = 1.0e30f, la = 0.0f, lb = 0.0f;
                for (int k = juce::jmin (ia, ib) - 1; k <= juce::jmax (ia, ib) + 1; ++k) if (k >= 0 && k < (int) m.env.size()) gap = juce::jmin (gap, m.env[(size_t) k]);
                for (int k = ia - 6; k <= ia; ++k) if (k >= 0 && k < (int) m.env.size()) la = juce::jmax (la, m.env[(size_t) k]);
                for (int k = ib; k <= ib + 6; ++k) if (k >= 0 && k < (int) m.env.size()) lb = juce::jmax (lb, m.env[(size_t) k]);
                if (gap >= 0.55f * juce::jmin (la, lb) && la > 0.0f && lb > 0.0f)
                {
                    m.src = m.dst = (a.src * (a.t1 - a.t0) + b.src * (b.t1 - b.t0)) / juce::jmax (1.0e-6, (a.t1 - a.t0) + (b.t1 - b.t0));
                    notes[i] = m; notes.erase (notes.begin() + (long) j); again = true;
                }
            }
    }

    // cut and edges
    std::vector<PedNote> out;
    for (auto& n0 : notes)
    {
        double lo = 0.0, hi = len;   // the neighbours of the same pitch limit how far the note may stretch
        for (auto& o : notes) if (&o != &n0 && std::abs (o.src - n0.src) < 0.6) { if (o.t1 <= n0.t0 + 0.01) lo = juce::jmax (lo, o.t1); else if (o.t0 >= n0.t1 - 0.01) hi = juce::jmin (hi, o.t0); }
        PedNote e = n0; e.t0 = juce::jmax (lo, n0.t0 - 0.15); e.t1 = juce::jmin (hi, n0.t1 + 0.2);
        if (e.t1 - e.t0 < 0.06) { out.push_back (n0); continue; }
        rawEnv (e);
        const auto& en = e.env;
        const int cnt = (int) en.size();
        float peak = 0.0f; for (float v : en) peak = juce::jmax (peak, v);
        if (peak <= 0.0f || cnt < 4) { out.push_back (n0); continue; }
        int i0 = atT (e, n0.t0), i1 = atT (e, n0.t1);
        // the cuts inside the original range
        std::vector<int> cuts;
        std::vector<float> lm ((size_t) cnt), rm ((size_t) cnt);
        for (int i = 0; i < cnt; ++i) lm[(size_t) i] = juce::jmax (i > 0 ? lm[(size_t) i - 1] : 0.0f, en[(size_t) i]);
        for (int i = cnt - 1; i >= 0; --i) rm[(size_t) i] = juce::jmax (i + 1 < cnt ? rm[(size_t) i + 1] : 0.0f, en[(size_t) i]);
        int lastCut = i0;
        for (int i = i0 + 3; i < i1 - 3; ++i)
        {
            if (i - lastCut < 8) continue;
            const float side = juce::jmin (lm[(size_t) i], rm[(size_t) i]);
            bool dip = side > 0.2f * peak && en[(size_t) i] < 0.3f * side && en[(size_t) i] <= en[(size_t) i - 1] && en[(size_t) i] <= en[(size_t) i + 1];
            float mn = 1.0e30f; for (int k = i - 8; k < i; ++k) if (k >= 0) mn = juce::jmin (mn, en[(size_t) k]);
            const bool attack = en[(size_t) i] > 3.0f * mn && en[(size_t) i] > 0.4f * peak && en[(size_t) i - 1] <= en[(size_t) i];
            if (dip || attack) { cuts.push_back (attack && ! dip ? i - 1 : i); lastCut = i; }
        }
        std::vector<std::pair<int, int>> segs;
        int s = i0;
        for (int c : cuts) { segs.push_back ({ s, c }); s = c + 1; }
        segs.push_back ({ s, i1 });
        for (size_t q = 0; q < segs.size(); ++q)
        {
            int a = segs[q].first, b = segs[q].second;
            if (b <= a) continue;
            float sp = 0.0f; for (int k = a; k <= b; ++k) sp = juce::jmax (sp, en[(size_t) k]);
            while (a < b && en[(size_t) a] < 0.12f * sp) ++a;
            while (b > a && en[(size_t) b] < 0.10f * sp) --b;
            const int minA = q == 0 ? 0 : segs[q - 1].second + 1, maxB = q + 1 < segs.size() ? segs[q + 1].first - 1 : cnt - 1;
            while (a > minA && en[(size_t) a - 1] <= en[(size_t) a] * 1.05f && en[(size_t) a - 1] >= 0.15f * sp) --a;
            while (b < maxB && en[(size_t) b + 1] <= en[(size_t) b] * 1.05f && en[(size_t) b + 1] >= 0.10f * sp) ++b;
            PedNote p = n0;
            p.t0 = e.t0 + (double) a * e.step; p.t1 = e.t0 + (double) (b + 1) * e.step;
            if (p.t1 - p.t0 < (segs.size() > 1 ? 0.2 : 0.09) || (segs.size() > 1 && sp < 0.25f * peak)) continue;   // (a piece made by a cut has to be a whole note)
            out.push_back (p);
        }
    }
    notes = out;

    // weak notes
    std::vector<float> peaks;
    float all = 0.0f;
    for (auto& n : notes) { PedNote m = n; rawEnv (m); float pk = 0.0f; for (float v : m.env) pk = juce::jmax (pk, v); peaks.push_back (pk); all = juce::jmax (all, pk); }
    const float rel = 0.06f - 0.045f * juce::jlimit (0.0f, 1.0f, sens);
    std::vector<PedNote> keep; std::vector<float> kp;
    for (size_t i = 0; i < notes.size(); ++i)
        if (peaks[i] >= rel * all && ! (notes[i].t1 - notes[i].t0 < 0.15 && peaks[i] < 2.0f * rel * all)) { keep.push_back (notes[i]); kp.push_back (peaks[i]); }
    // overtone ghosts: a note that starts and ends with a clearly louder one, an octave / twelfth / two octaves / ... above it, and is far
    // weaker, is most likely its 2nd, 3rd, 4th ... partial (a sax or a guitar has strong ones) and not a note of its own
    {
        std::vector<PedNote> kept2;
        for (size_t i = 0; i < keep.size(); ++i)
        {
            bool ghost = false;
            for (size_t j = 0; j < keep.size() && ! ghost; ++j)
            {
                if (i == j || kp[j] <= kp[i] || kp[i] >= 0.4f * kp[j]) continue;
                if (std::abs (keep[i].t0 - keep[j].t0) > 0.08 || std::abs (keep[i].t1 - keep[j].t1) > 0.15) continue;
                const double d = keep[i].src - keep[j].src;
                for (int k = 2; k <= 12; ++k) if (std::abs (d - 12.0 * std::log2 ((double) k)) < 0.45) ghost = true;
            }
            if (! ghost) kept2.push_back (keep[i]);
        }
        keep = kept2;
    }
    notes = keep;
    for (auto& n : notes) { n.src = n.dst = measurePitch (mono, sr, n.t0, n.t1, n.src); }   // (the finder's semitone is a good start, the long window gives the exact pitch)
    std::sort (notes.begin(), notes.end(), [] (const PedNote& a, const PedNote& b) { return a.t0 < b.t0 || (a.t0 == b.t0 && a.src < b.src); });
}

// The notes of a recording. mode 0: chords / polyphonic, 1: one voice.
inline std::vector<PedNote> detect (const juce::AudioBuffer<float>& b, double sr, float sens, int mode, juce::String& message, bool refineNotes = true)
{
    A2NParams pr;
    pr.mode = mode == 1 ? 0 : 2;
    pr.sens = sens;
    pr.voices = 6;
    pr.minNoteMs = 90;
    pr.followTuning = true;
    pr.loNote = 36; pr.hiNote = 96;
    const auto res = mode == 1 ? a2nMelody (b, sr, pr) : a2nPoly (b, sr, pr);
    message = res.message;
    std::vector<PedNote> out;
    for (auto& n : res.notes)
    {
        PedNote p; p.t0 = n.t0; p.t1 = n.t1; p.src = p.dst = (double) n.note + res.tuningCents / 100.0;
        out.push_back (p);
    }
    const auto mono = a2nMono (b);
    if (refineNotes) { analyseMono (mono, sr, out, false); refine (mono, sr, out, sens); }
    // The pitch of a note is the median of its own 10 ms pitch line when that agrees with the first guess (the long-window measure of the
    // clean-up, or the finder's): that is exact for a steady note and for a voice with vibrato (the long window smears a vibrato by up to
    // 30 cents). Only where they disagree by half a semitone or more (a bass note whose line follows the wrong partial) the guess stays.
    analyseMono (mono, sr, out, true, true);
    return out;
}

// The audio with the edited notes at their new pitch / level. The result has exactly the length of the input.
//   - the partials of a note are found on the sum of all channels and moved the same way in every channel (the stereo image stays);
//   - the phase of every partial is turned by the amount the pitch change asks (h * f0 * (ratio - 1) per second), not measured, so the partials
//     keep the phase relation they had (no "phasing" or hollow sound) and every channel gets the same turn;
//   - keepTimbre: the loudness of every partial follows the spectral envelope of the note (the envelope through its own partials), so a moved voice
//     or instrument keeps its formants / body instead of sounding like a smaller or bigger one;
//   - the shifted sound fades in over 30 ms after the start of the note and out before its end, the attack of the note stays as recorded.
inline juce::AudioBuffer<float> render (const juce::AudioBuffer<float>& in, double sr, const std::vector<PedNote>& notes, bool keepTimbre = true, int solo = -1)
{
    juce::AudioBuffer<float> out (in);
    const int len = in.getNumSamples(), nc = in.getNumChannels();
    std::vector<int> idx;
    for (int i = 0; i < (int) notes.size(); ++i) if (notes[(size_t) i].edited() || solo >= 0) idx.push_back (i);   // (solo: only that note is kept, everything else is cut)
    const int N = frameSize (sr);
    if (idx.empty() || len < N / 2 || sr <= 0.0 || nc == 0) return out;
    const int hop = N / 8, pad = N;
    const int total = len + 2 * pad;
    const int frames = (total - N + hop - 1) / hop + 1;
    const int L = (frames - 1) * hop + N;
    const double binHz = sr / (double) N, twoPi = 6.283185307179586;

    std::vector<float> win ((size_t) N);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) N);
    std::vector<float> norm ((size_t) L, 0.0f);
    for (int t = 0; t < frames; ++t) for (int i = 0; i < N; ++i) norm[(size_t) (t * hop + i)] += win[(size_t) i] * win[(size_t) i];

    struct Part { int p, kLo, kHi, id, sb; double f; float lm; bool moved; std::complex<float> shifted; float keep; };
    std::vector<std::vector<std::complex<float>>> X ((size_t) nc, std::vector<std::complex<float>> ((size_t) N));
    std::vector<std::complex<float>> Y ((size_t) N / 2 + 1), full ((size_t) N);
    std::vector<int> owner ((size_t) N / 2 + 1);
    std::vector<float> mag ((size_t) N / 2 + 1);
    std::vector<std::vector<float>> x ((size_t) nc, std::vector<float> ((size_t) L, 0.0f)), y ((size_t) nc, std::vector<float> ((size_t) L, 0.0f));
    for (int c = 0; c < nc; ++c) std::memcpy (x[(size_t) c].data() + pad, in.getReadPointer (c), sizeof (float) * (size_t) len);
    std::vector<double> turn (idx.size(), 0.0);   // the extra phase the fundamental of every note has been turned by
    std::vector<Part> parts;
    auto smooth = [] (double v) { v = juce::jlimit (0.0, 1.0, v); return v * v * (3.0 - 2.0 * v); };

    for (int t = 0; t < frames; ++t)
    {
        const int start = t * hop;
        const double tc = ((double) start + 0.5 * (double) N - (double) pad) / sr;
        std::fill (mag.begin(), mag.end(), 0.0f);
        for (int c = 0; c < nc; ++c)
        {
            auto& Xc = X[(size_t) c];
            for (int i = 0; i < N; ++i) Xc[(size_t) i] = { x[(size_t) c][(size_t) (start + i)] * win[(size_t) i], 0.0f };
            a2nFft (Xc);
            for (int k = 1; k <= N / 2; k += 2) Xc[(size_t) k] = -Xc[(size_t) k];   // zero-phase window: the frame's centre is the time reference
            for (int k = 0; k <= N / 2; ++k) mag[(size_t) k] += std::norm (Xc[(size_t) k]);
        }
        for (int k = 0; k <= N / 2; ++k) mag[(size_t) k] = std::sqrt (mag[(size_t) k] / (float) nc);
        std::fill (owner.begin(), owner.end(), 0);
        parts.clear();
        for (size_t ii = 0; ii < idx.size(); ++ii)
        {
            auto n = notes[(size_t) idx[ii]];
            if (solo >= 0 && idx[ii] != solo) n.gain = 0.0f;
            const bool active = tc >= n.t0 && tc < n.t1;
            if (! active) { turn[ii] = 0.0; continue; }
            const double now = n.curveAt (tc);                  // the pitch the note has in this frame
            const double f0 = hzOf (now);
            const double ratio = std::pow (2.0, (n.dst - n.src - (double) n.straight * (now - n.src)) / 12.0);   // what it is moved by
            const bool moved = n.moves();
            if (moved) turn[ii] += twoPi * (double) hop * f0 * (ratio - 1.0) / sr;
            const double w = moved ? smooth ((tc - n.t0) / 0.03) * smooth ((n.t1 - tc) / 0.03) : 1.0;
            const int hw = juce::jlimit (2, 30, (int) std::lround (0.45 * f0 / binHz));
            const size_t first = parts.size();
            for (int h = 1; h <= kMaxH; ++h)
            {
                const double f = f0 * (double) h;
                if (f > 0.45 * sr || f > 16000.0) break;
                const int cb = (int) std::lround (f / binHz);
                int p = juce::jlimit (2, N / 2 - 3, cb);
                for (int k = juce::jmax (2, cb - 2); k <= juce::jmin (N / 2 - 3, cb + 2); ++k) if (mag[(size_t) k] > mag[(size_t) p]) p = k;
                if (owner[(size_t) p] != 0 || mag[(size_t) p] < 1.0e-9f) continue;
                // the partial's own bins: outwards from its peak until a clear valley (so a neighbour's partial between two of ours is left alone)
                auto extent = [&] (int dir)
                {
                    const float thr = 0.15f * mag[(size_t) p];
                    int k = p;
                    for (int step = 1; step <= hw; ++step)
                    {
                        const int q = p + dir * step;
                        if (q < 2 || q > N / 2 - 2) break;
                        k = q;
                        if (step >= 4 && mag[(size_t) q] < thr && mag[(size_t) q] <= mag[(size_t) (q - 1)] && mag[(size_t) q] <= mag[(size_t) (q + 1)]) break;
                    }
                    return k;
                };
                Part pt;
                pt.p = p; pt.kLo = extent (-1); pt.kHi = extent (1); pt.id = (int) parts.size() + 1; pt.f = f; pt.moved = moved;
                pt.lm = std::log (mag[(size_t) p] + 1.0e-9f);
                pt.sb = (int) std::lround (f * (ratio - 1.0) / binHz);
                for (int k = pt.kLo; k <= pt.kHi; ++k) if (k >= 1 && k <= N / 2 && owner[(size_t) k] == 0) owner[(size_t) k] = pt.id;
                parts.push_back (pt);
            }
            // the envelope through the partials, and the gain that keeps it
            const int cntP = (int) (parts.size() - first);
            std::vector<double> ef, el;
            if (moved && keepTimbre && cntP >= 3)
                for (int i = 0; i < cntP; ++i)
                    { ef.push_back (parts[first + (size_t) i].f); el.push_back ((double) parts[first + (size_t) i].lm); }   // (a resonance is only a harmonic or two wide: no smoothing)
            auto envAt = [&] (double fr)
            {
                if (fr <= ef.front()) return el.front();
                for (size_t i = 1; i < ef.size(); ++i) if (fr <= ef[i]) return el[i - 1] + (el[i] - el[i - 1]) * (fr - ef[i - 1]) / juce::jmax (1.0e-9, ef[i] - ef[i - 1]);
                return el.back();
            };
            for (size_t q = first; q < parts.size(); ++q)
            {
                auto& pt = parts[q];
                double g = 1.0;
                if (! ef.empty()) g = std::exp (juce::jlimit (-1.04, 1.04, envAt (pt.f * ratio) - envAt (pt.f)));
                pt.shifted = std::polar ((float) (w * g) * n.gain, (float) std::fmod ((double) (pt.f / f0) * turn[ii], twoPi));   // (the h-th partial turns h times as far as the fundamental)
                pt.keep = (float) (1.0 - w) * n.gain;
            }
        }
        for (int c = 0; c < nc; ++c)
        {
            const auto& Xc = X[(size_t) c];
            std::fill (Y.begin(), Y.end(), std::complex<float> (0.0f, 0.0f));
            for (int k = 0; k <= N / 2; ++k) if (owner[(size_t) k] == 0 && solo < 0) Y[(size_t) k] += Xc[(size_t) k];
            for (const auto& pt : parts)
                for (int k = pt.kLo; k <= pt.kHi; ++k)
                {
                    if (k < 1 || k > N / 2 || owner[(size_t) k] != pt.id) continue;
                    if (! pt.moved) { Y[(size_t) k] += Xc[(size_t) k] * pt.shifted.real(); continue; }   // (a level change only: no turn)
                    if (pt.keep > 0.0f) Y[(size_t) k] += Xc[(size_t) k] * pt.keep;
                    const int kk = k + pt.sb;
                    if (kk >= 1 && kk <= N / 2) Y[(size_t) kk] += Xc[(size_t) k] * pt.shifted;
                }
            Y[0] = { Y[0].real(), 0.0f }; Y[(size_t) N / 2] = { Y[(size_t) N / 2].real(), 0.0f };
            for (int k = 1; k <= N / 2; k += 2) Y[(size_t) k] = -Y[(size_t) k];
            for (int k = 0; k <= N / 2; ++k) full[(size_t) k] = Y[(size_t) k];
            for (int k = 1; k < N / 2; ++k) full[(size_t) (N - k)] = std::conj (Y[(size_t) k]);
            ifft (full);
            auto& yc = y[(size_t) c];
            for (int i = 0; i < N; ++i) yc[(size_t) (start + i)] += full[(size_t) i].real() * win[(size_t) i];
        }
    }
    for (int c = 0; c < nc; ++c)
    {
        float* o = out.getWritePointer (c);
        for (int i = 0; i < len; ++i) { const float nv = norm[(size_t) (pad + i)]; o[i] = nv > 1.0e-4f ? y[(size_t) c][(size_t) (pad + i)] / nv : 0.0f; }
    }
    return out;
}

inline const char* noteName (int pc) { static const char* n[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; return n[((pc % 12) + 12) % 12]; }

inline juce::String noteLabel (double midi)
{
    const int m = (int) std::lround (midi);
    const int cents = (int) std::lround ((midi - (double) m) * 100.0);
    return juce::String (noteName (m)) + juce::String (m / 12 - 1) + (cents != 0 ? (cents > 0 ? " +" : " ") + juce::String (cents) + " ct" : juce::String());
}

struct Scale { const char* name; std::vector<int> steps; };
inline const std::vector<Scale>& scales()
{
    static const std::vector<Scale> s {
        { "Chromatic (all notes)", { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } }, { "Major", { 0, 2, 4, 5, 7, 9, 11 } }, { "Minor", { 0, 2, 3, 5, 7, 8, 10 } },
        { "Dorian", { 0, 2, 3, 5, 7, 9, 10 } }, { "Mixolydian", { 0, 2, 4, 5, 7, 9, 10 } }, { "Major pentatonic", { 0, 2, 4, 7, 9 } },
        { "Minor pentatonic", { 0, 3, 5, 7, 10 } }, { "Blues", { 0, 3, 5, 6, 7, 10 } } };
    return s;
}
inline int maskOf (int root, int scale)
{
    int m = 0;
    for (int d : scales()[(size_t) juce::jlimit (0, (int) scales().size() - 1, scale)].steps) m |= 1 << (((root + d) % 12 + 12) % 12);
    return m;
}
// the key the notes are in (major or minor, by how many of the played note lengths fit)
inline void detectKey (const std::vector<PedNote>& notes, int& root, int& scale)
{
    double hist[12] = {};
    for (auto& n : notes) hist[((int) std::lround (n.src) % 12 + 12) % 12] += (n.t1 - n.t0);
    double best = -1.0; root = 0; scale = 1;
    for (int sc = 1; sc <= 2; ++sc)
        for (int r = 0; r < 12; ++r)
        {
            const int mk = maskOf (r, sc);
            double s = 0.0; for (int pc = 0; pc < 12; ++pc) if ((mk >> pc) & 1) s += hist[pc];
            s += 0.15 * hist[r] + (sc == 2 ? 0.05 * hist[(r + 3) % 12] : 0.05 * hist[(r + 4) % 12]);   // the tonic and the third decide between relative keys
            if (s > best + 1.0e-9) { best = s; root = r; scale = sc; }
        }
}
} // namespace ped

//==============================================================================
// The note grid: blobs over time (across) and pitch (up). The thickness of a blob is the loudness of the note, the line inside is its pitch.
// Drag a note up or down to change its pitch (it snaps to the scale; hold Alt for free movement), mouse wheel for fine tuning, double-click to put
// it back, Delete removes it. Click the ruler or an empty place to set the marker where the preview starts.
class PitchGrid : public juce::Component
{
public:
    std::vector<PedNote> notes;
    double seconds = 1.0;
    int sel = -1;
    double startPos = 0.0, playPos = -1.0;   // the marker (where the preview starts), the playing position (-1: not playing)
    std::function<void()> onChanged, onSelect, onMarker, onSpace;
    std::function<void (int)> onSolo;   // right click on a note: listen to that note alone

    PitchGrid() { setWantsKeyboardFocus (true); setScale (0, 0); }

    void setScale (int root, int scale) { rootPc = root; scaleIdx = scale; mask = ped::maskOf (root, scale); repaint(); }
    bool inScale (int midi) const { return ((mask >> (((midi % 12) + 12) % 12)) & 1) != 0; }
    double snap (double m) const   // the nearest note of the scale
    {
        const int r = (int) std::lround (m);
        for (int k = 0; k < 8; ++k)
        {
            const bool up = (double) (r + k) - m >= m - (double) (r - k);   // (the nearer side first)
            if (inScale (r + (up ? -k : k))) return (double) (r + (up ? -k : k));
            if (inScale (r + (up ? k : -k))) return (double) (r + (up ? k : -k));
        }
        return (double) r;
    }

    void setNotes (std::vector<PedNote> n, double secs) { notes = std::move (n); seconds = juce::jmax (0.1, secs); sel = -1; startPos = 0.0; playPos = -1.0; zoomFit(); repaint(); }

    // everything in view again
    void zoomFit() { viewT0 = 0.0; viewSpan = seconds; userZoomed = false; fit(); repaint(); }
    // while playing: the view follows the playing position
    void followPlay()
    {
        if (playPos < 0.0 || viewSpan >= seconds - 1.0e-6) return;
        if (playPos > viewT0 + viewSpan * 0.95 || playPos < viewT0) { viewT0 = juce::jlimit (0.0, seconds - viewSpan, playPos - viewSpan * 0.1); }
    }

    void fit()
    {
        if (userZoomed) return;
        double lo = 60.0, hi = 72.0;
        if (! notes.empty())
        {
            lo = 1.0e9; hi = -1.0e9;
            for (auto& n : notes) { lo = juce::jmin (lo, n.dst, n.src); hi = juce::jmax (hi, n.dst, n.src); }
        }
        lo = std::floor (lo) - 4.0; hi = std::ceil (hi) + 5.0;
        while (hi - lo < 24.0) { lo -= 1.0; hi += 1.0; }
        lowM = lo; highM = hi;
    }

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        const float labelW = 44.0f;
        g.fillAll (th.field);
        const float rowH = plotH() / (float) (highM - lowM);
        // the rows: notes of the scale light, the others dark; the names of the notes at the left
        for (int m = (int) std::floor (lowM); m < (int) std::ceil (highM); ++m)
        {
            const float y = yOf ((double) m + 0.5);
            const bool in = inScale (m);
            g.setColour (in ? th.card.interpolatedWith (th.text, th.dark ? 0.06f : 0.0f) : th.window.interpolatedWith (th.field, 0.4f));
            g.fillRect (labelW, y, (float) getWidth() - labelW, rowH);
            g.setColour (th.border.withAlpha (0.35f)); g.fillRect (labelW, y + rowH - 1.0f, (float) getWidth() - labelW, 1.0f);
            g.setColour (in ? th.panel : th.field);
            g.fillRect (0.0f, y, labelW - 1.0f, rowH);
            if (in && rowH >= 9.0f)
            {
                g.setColour (((m % 12) + 12) % 12 == rootPc ? th.accent : th.textDim);
                g.setFont (uiFont (juce::jmin (11.5f, rowH * 0.8f), ((m % 12) + 12) % 12 == rootPc));
                g.drawText (juce::String (ped::noteName (m)) + (((m % 12) + 12) % 12 == 0 ? juce::String (m / 12 - 1) : juce::String()), 2, (int) y, (int) labelW - 8, (int) rowH, juce::Justification::centredRight);
            }
        }
        // the ruler with the seconds
        g.setColour (th.panel); g.fillRect (0, 0, getWidth(), (int) kRuler);
        g.setColour (th.border); g.fillRect (0.0f, kRuler - 1.0f, (float) getWidth(), 1.0f);
        g.setFont (uiFont (10.5f));
        {
            g.saveState();
            g.reduceClipRegion (44, 0, getWidth() - 44, getHeight());
            static const double steps[] = { 0.02, 0.05, 0.1, 0.2, 0.5, 1.0, 2.0, 5.0, 10.0, 20.0, 30.0, 60.0 };
            const double want = viewSpan * 90.0 / (double) juce::jmax (100, getWidth() - 50);
            double stepS = 60.0; for (double s : steps) if (s >= want) { stepS = s; break; }
            const int dec = stepS < 0.1 ? 2 : stepS < 1.0 ? 1 : 0;
            for (double t = std::floor (viewT0 / stepS) * stepS; t < viewT0 + viewSpan; t += stepS)
            {
                if (t < 0.0 || t > seconds) continue;
                const float x = xOf (t);
                g.setColour (th.border.withAlpha (0.45f)); g.fillRect (x, kRuler, 1.0f, (float) getHeight() - kRuler);
                g.setColour (th.textDim); g.fillRect (x, kRuler - 6.0f, 1.0f, 5.0f);
                g.drawText (juce::String (t, dec) + " s", (int) x + 3, 2, 60, (int) kRuler - 4, juce::Justification::centredLeft);
            }
            g.restoreState();
        }
        if (notes.empty())
        {
            g.setColour (th.textDim); g.setFont (uiFont (14.0f));
            g.drawText (emptyText, getLocalBounds().withTrimmedTop ((int) kRuler).reduced (30), juce::Justification::centred);
            return;
        }
        g.saveState();
        g.reduceClipRegion (44, (int) kRuler, getWidth() - 44, getHeight() - (int) kRuler);
        for (int pass = 0; pass < 2; ++pass)
            for (int i = 0; i < (int) notes.size(); ++i)
            {
                const bool isSel = i == sel;
                if ((pass == 1) != isSel) continue;
                const auto& n = notes[(size_t) i];
                if (n.t1 < viewT0 || n.t0 > viewT0 + viewSpan) continue;
                drawNote (g, th, n, isSel);
            }
        g.restoreState();
        // the marker and the playing position
        g.saveState();
        g.reduceClipRegion (44, 0, getWidth() - 44, getHeight());
        {
            const float x = xOf (startPos);
            g.setColour (th.text.withAlpha (0.85f));
            g.fillRect (x, 0.0f, 1.0f, (float) getHeight());
            juce::Path tri; tri.addTriangle (x - 6.0f, 1.0f, x + 7.0f, 1.0f, x + 0.5f, 11.0f);
            g.fillPath (tri);
            if (playPos >= 0.0)
            {
                const float px = xOf (juce::jmin (playPos, seconds));
                g.setColour (th.accent2);
                g.fillRect (px - 0.5f, kRuler, 2.0f, (float) getHeight() - kRuler);
                juce::Path p2; p2.addTriangle (px - 5.0f, kRuler - 9.0f, px + 6.0f, kRuler - 9.0f, px + 0.5f, kRuler - 1.0f);
                g.fillPath (p2);
            }
        }
        g.restoreState();
        if (viewSpan < seconds - 1.0e-6)   // where the view is inside the whole sample
        {
            const float w = (float) (getWidth() - 50);
            g.setColour (th.textDim.withAlpha (0.5f));
            g.fillRect (44.0f + w * (float) (viewT0 / seconds), (float) getHeight() - 4.0f, juce::jmax (6.0f, w * (float) (viewSpan / seconds)), 3.0f);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        if (e.mods.isMiddleButtonDown() || e.mods.isRightButtonDown()) { rightDown = e.mods.isRightButtonDown() ? hit (e.position) : -1; panning = true; panT0 = viewT0; panLow = lowM; dragging = false; return; }   // (drag with the right or middle button: move the view)
        if (e.position.y < kRuler) { if (e.getNumberOfClicks() >= 2) { zoomFit(); return; } placeMarker (e.position.x); return; }
        if (e.position.x < 44.0f) return;
        sel = hit (e.position);
        if (sel >= 0)
        {
            dragY = e.position.y; dragDst = notes[(size_t) sel].dst; dragging = true;
            if (e.getNumberOfClicks() >= 2) { auto& n = notes[(size_t) sel]; n.dst = n.src; n.gain = 1.0f; n.straight = 0.0f; dragging = false; if (onChanged) onChanged(); }
        }
        else placeMarker (e.position.x);
        if (onSelect) onSelect();
        repaint();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (panning)
        {
            viewT0 = juce::jlimit (0.0, juce::jmax (0.0, seconds - viewSpan), panT0 - (double) e.getDistanceFromDragStartX() / (double) (getWidth() - 50) * viewSpan);
            const double rowsPerPx = (highM - lowM) / (double) plotH();
            const double span = highM - lowM;
            lowM = panLow + (double) e.getDistanceFromDragStartY() * rowsPerPx; highM = lowM + span;
            userZoomed = true; repaint(); return;
        }
        if (e.mouseDownPosition.y < kRuler && ! dragging) { placeMarker (e.position.x, true); return; }
        if (! dragging || sel < 0) return;
        const float rowH = plotH() / (float) (highM - lowM);
        double d = dragDst - (double) (e.position.y - dragY) / (double) rowH;
        d = e.mods.isAltDown() ? d : snap (d);
        d = juce::jlimit (12.0, 120.0, d);
        auto& n = notes[(size_t) sel];
        if (std::abs (n.dst - d) > 1.0e-9) { n.dst = d; if (onChanged) onChanged(); repaint(); }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (panning && rightDown >= 0 && e.getDistanceFromDragStart() < 4) { sel = rightDown; if (onSelect) onSelect(); repaint(); if (onSolo) onSolo (rightDown); }
        dragging = false; panning = false; rightDown = -1;
    }
    // wheel: zoom in time around the mouse; Ctrl + wheel: zoom the pitch axis; Shift + wheel: move along the time; Alt + wheel: tune the selected note
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (e.mods.isAltDown())
        {
            if (sel < 0) return;
            notes[(size_t) sel].dst += (w.deltaY > 0 ? 0.05 : -0.05);
            if (onChanged) onChanged();
            if (onSelect) onSelect();
            repaint();
            return;
        }
        const double amount = w.deltaY != 0.0f ? (double) w.deltaY : (double) w.deltaX;
        if (e.mods.isShiftDown())
        {
            viewT0 = juce::jlimit (0.0, juce::jmax (0.0, seconds - viewSpan), viewT0 - amount * viewSpan * 1.5);
            repaint(); return;
        }
        const double f = std::pow (0.7, juce::jlimit (-2.0, 2.0, amount * 8.0));   // < 1: closer
        if (e.mods.isCtrlDown() || e.mods.isCommandDown())
        {
            const double at = highM - (double) (e.position.y - kRuler) / (double) plotH() * (highM - lowM);
            const double span = juce::jlimit (10.0, 110.0, (highM - lowM) * f);
            const double rel = (highM - at) / (highM - lowM);
            highM = at + rel * span; lowM = highM - span;
            userZoomed = true;
        }
        else
        {
            const double at = tOf (e.position.x);
            const double rel = (at - viewT0) / viewSpan;
            viewSpan = juce::jlimit (juce::jmin (0.25, seconds), seconds, viewSpan * f);
            viewT0 = juce::jlimit (0.0, juce::jmax (0.0, seconds - viewSpan), at - rel * viewSpan);
        }
        repaint();
    }
    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::spaceKey) { if (onSpace) onSpace(); return true; }
        if (sel < 0) return false;
        auto& n = notes[(size_t) sel];
        if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) { n.gain = n.gain <= 0.001f ? 1.0f : 0.0f; }
        else if (k == juce::KeyPress::upKey) n.dst = k.getModifiers().isShiftDown() ? n.dst + 12.0 : snap (std::round (n.dst) + 1.0);
        else if (k == juce::KeyPress::downKey) n.dst = k.getModifiers().isShiftDown() ? n.dst - 12.0 : snap (std::round (n.dst) - 1.0);
        else return false;
        if (onChanged) onChanged();
        if (onSelect) onSelect();
        repaint();
        return true;
    }

    juce::String emptyText = "Press Find notes to look for the notes in the sample.";

private:
    static constexpr float kRuler = 22.0f;
    int rootPc = 0, scaleIdx = 0, mask = 0xfff;
    double lowM = 48.0, highM = 84.0;
    double viewT0 = 0.0, viewSpan = 1.0, panT0 = 0.0, panLow = 0.0;   // the part of the time axis that is shown
    int rightDown = -1;
    bool userZoomed = false, panning = false;                          // (the pitch axis is no longer fitted to the notes once it was zoomed or moved)
    float dragY = 0.0f; double dragDst = 0.0; bool dragging = false;
    float plotH() const { return (float) getHeight() - kRuler; }
    float xOf (double t) const { return 44.0f + (float) ((t - viewT0) / viewSpan) * (float) (getWidth() - 50); }
    double tOf (float x) const { return juce::jlimit (0.0, seconds, viewT0 + (double) (x - 44.0f) / (double) (getWidth() - 50) * viewSpan); }
    float yOf (double midi) const { return kRuler + plotH() * (float) ((highM - midi) / (highM - lowM)); }   // the y of the pitch `midi` (its row is centred on it)
    void placeMarker (float x, bool drag = false)
    {
        startPos = tOf (x);
        if (onMarker) onMarker();
        (void) drag;
        repaint();
    }
    juce::Rectangle<float> bounds (const PedNote& n) const
    {
        const float rowH = plotH() / (float) (highM - lowM);
        const float x0 = xOf (n.t0), x1 = juce::jmax (x0 + 4.0f, xOf (n.t1));
        const float cy = yOf (n.dst);
        return { x0, cy - rowH * 0.5f, x1 - x0, rowH };
    }
    int hit (juce::Point<float> p) const
    {
        for (int i = (int) notes.size() - 1; i >= 0; --i)
        {
            const auto& n = notes[(size_t) i];
            const auto r = bounds (n);
            if (p.x < r.getX() || p.x > r.getRight()) continue;
            const double t = n.t0 + (double) (p.x - xOf (n.t0)) / (double) (xOf (n.t1) - xOf (n.t0) + 1.0e-6f) * (n.t1 - n.t0);
            const float cy = yOf (n.shownAt (t));
            const float half = halfH (n, t);
            if (std::abs (p.y - cy) <= juce::jmax (half, 5.0f) + 2.0f) return i;
        }
        return -1;
    }
    float halfH (const PedNote& n, double t) const
    {
        const float rowH = plotH() / (float) (highM - lowM);
        return rowH * (0.18f + 0.62f * std::sqrt ((float) juce::jlimit (0.0, 1.0, n.envAt (t))));
    }

    // a note as a blob: thickness = loudness, a line inside = pitch
    void drawNote (juce::Graphics& g, const Theme& th, const PedNote& n, bool isSel) const
    {
        const float x0 = xOf (n.t0), x1 = juce::jmax (x0 + 4.0f, xOf (n.t1));
        const double ta = juce::jmax (n.t0, viewT0 - 0.02 * viewSpan), tb = juce::jmin (n.t1, viewT0 + viewSpan * 1.02);   // (only the visible part is drawn)
        const float xa = xOf (ta), xb = juce::jmax (xa + 2.0f, xOf (tb));
        const int steps = juce::jlimit (2, 500, (int) ((xb - xa) / 2.5f));
        const bool removed = n.gain <= 0.001f;
        auto shape = [&] (bool shifted, juce::Path& body, juce::Path& line)
        {
            std::vector<juce::Point<float>> pts ((size_t) steps + 1);
            std::vector<float> halves ((size_t) steps + 1);
            for (int i = 0; i <= steps; ++i)
            {
                const double t = ta + (tb - ta) * (double) i / (double) steps;
                const float x = xa + (xb - xa) * (float) i / (float) steps;
                pts[(size_t) i] = { x, yOf (shifted ? n.shownAt (t) : n.curveAt (t)) };
                halves[(size_t) i] = halfH (n, t) * (shifted ? juce::jlimit (0.15f, 1.4f, n.gain) * 0.6f + 0.4f : 1.0f);
                if (i == 0) line.startNewSubPath (pts[0]); else line.lineTo (pts[(size_t) i]);
            }
            juce::Path closed;   // the top edge left to right, then the bottom edge right to left
            for (int i = 0; i <= steps; ++i) { const auto p = pts[(size_t) i]; if (i == 0) closed.startNewSubPath (p.x, p.y - halves[(size_t) i]); else closed.lineTo (p.x, p.y - halves[(size_t) i]); }
            for (int i = steps; i >= 0; --i) closed.lineTo (pts[(size_t) i].x, pts[(size_t) i].y + halves[(size_t) i]);
            closed.closeSubPath();
            body = closed.createPathWithRoundedCorners (3.0f);
        };
        if (n.moves())   // where it was recorded: an outline
        {
            juce::Path b, l; shape (false, b, l);
            g.setColour (th.textDim.withAlpha (0.55f));
            g.strokePath (b, juce::PathStrokeType (1.0f));
        }
        juce::Path body, line; shape (true, body, line);
        const bool edit = n.edited();
        const auto edge = removed ? th.textDim.withAlpha (0.3f) : edit ? juce::Colour (0xffe0457b) : th.accent;
        const auto mid = removed ? th.textDim.withAlpha (0.2f) : edit ? juce::Colour (0xffffc15e) : th.accent2.brighter (0.25f);
        const auto bb = body.getBounds();
        juce::ColourGradient cg (edge, 0.0f, bb.getY(), edge, 0.0f, bb.getBottom(), false);
        cg.addColour (0.5, mid);
        g.setGradientFill (cg);
        g.fillPath (body);
        g.setColour (isSel ? th.text : edge.brighter (0.15f));
        g.strokePath (body, juce::PathStrokeType (isSel ? 2.0f : 1.0f));
        if (! removed)
        {
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            g.strokePath (line, juce::PathStrokeType (1.4f));
        }
        // the borders of the note
        g.setColour (th.textDim.withAlpha (0.6f));
        const float cy0 = yOf (n.shownAt (n.t0)), cy1 = yOf (n.shownAt (n.t1));
        g.fillRect (x0, cy0 - 12.0f, 1.0f, 24.0f); g.fillRect (x1 - 1.0f, cy1 - 12.0f, 1.0f, 24.0f);
        if (isSel || (x1 - x0) > 70.0f)
        {
            g.setFont (uiFont (10.5f, true));
            g.setColour (th.text.withAlpha (isSel ? 1.0f : 0.7f));
            const float lx = juce::jmax (x0, 46.0f);
            g.drawText (removed ? juce::String ("removed") : ped::noteLabel (n.dst), (int) lx + 2, (int) (yOf (n.shownAt (juce::jmax (n.t0, tOf (lx)))) - 26.0f), 90, 13, juce::Justification::centredLeft);
        }
    }
};

//==============================================================================
// The window: find the notes, drag them, listen, apply.
class PitchEditPanel : public juce::Component, private juce::Timer
{
public:
    std::function<void()> onApplied, onClose, onBeforeApply;

    PitchEditPanel (Song& s, Engine& e, int inst, int a, int b, std::function<juce::File()> folderFn)
        : song (s), engine (e), instrument (inst), selA (a), selB (b), folder (std::move (folderFn))
    {
        const auto th = Config::get().theme();
        grid.onChanged = [this] { cacheValid = false; stopPreview(); updateInfo(); };
        grid.onSelect = [this] { updateInfo(); };
        grid.onMarker = [this] { if (previewing) startPreview (lastEdited); };
        grid.onSolo = [this] (int i) { startPreview (true, i); };
        grid.onSpace = [this] { if (previewing) stopPreview(); else startPreview (true); };
        addAndMakeVisible (grid);
        modeBox.addItem ("Chords / several notes", 1); modeBox.addItem ("One voice (melody)", 2);
        modeBox.setSelectedId (1, juce::dontSendNotification);
        modeBox.setTooltip ("What kind of recording this is: chords, guitar, piano (several notes at once), or a single sung / played line");
        modeBox.setWantsKeyboardFocus (false);
        addAndMakeVisible (modeBox);
        for (int i = 0; i < 12; ++i) rootBox.addItem (ped::noteName (i), i + 1);
        rootBox.setSelectedId (1, juce::dontSendNotification);
        rootBox.setTooltip ("The key (root note) the grid and the snapping use. Found from the notes automatically; change it if it is wrong.");
        rootBox.setWantsKeyboardFocus (false);
        rootBox.onChange = [this] { grid.setScale (rootBox.getSelectedId() - 1, scaleBox.getSelectedId() - 1); };
        addAndMakeVisible (rootBox);
        for (size_t i = 0; i < ped::scales().size(); ++i) scaleBox.addItem (ped::scales()[i].name, (int) i + 1);
        scaleBox.setSelectedId (1, juce::dontSendNotification);
        scaleBox.setTooltip ("The scale: the light rows are its notes, and a dragged note snaps to them. Chromatic: every semitone.");
        scaleBox.setWantsKeyboardFocus (false);
        scaleBox.onChange = [this] { grid.setScale (rootBox.getSelectedId() - 1, scaleBox.getSelectedId() - 1); };
        addAndMakeVisible (scaleBox);
        sens.setSliderStyle (juce::Slider::LinearHorizontal);
        sens.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        sens.setRange (0.0, 1.0, 0.01); sens.setValue (0.5, juce::dontSendNotification);
        sens.setTooltip ("Sensitivity of the note finder: higher hears quieter notes (and some that are not there)");
        sens.setWantsKeyboardFocus (false);
        addAndMakeVisible (sens);
        for (auto* l : { &sensLabel, &info, &status, &volLabel, &driftLabel })
        {
            l->setColour (juce::Label::textColourId, th.textDim);
            addAndMakeVisible (*l);
        }
        sensLabel.setText ("Sensitivity", juce::dontSendNotification);
        info.setColour (juce::Label::textColourId, th.text);
        info.setFont (uiFont (13.0f, true));
        auto setup = [this] (juce::TextButton& b, const char* text, const char* tip, std::function<void()> fn)
        {
            b.setButtonText (text); b.setTooltip (tip); b.onClick = std::move (fn); b.setWantsKeyboardFocus (false); addAndMakeVisible (b);
        };
        setup (findBtn, "Find notes", "Look for the notes in the sample (this forgets your changes)", [this] { find(); });
        setup (snapBtn, "Snap all", "Put every note on the nearest note of the scale: the pitch is corrected, vibrato and glides inside a note stay", [this] { for (auto& n : grid.notes) if (n.gain > 0.001f) n.dst = grid.snap (n.src); changed(); });
        setup (snapSelBtn, "Snap note", "Put the selected note on the nearest note of the scale", [this] { if (grid.sel >= 0) { auto& n = grid.notes[(size_t) grid.sel]; n.dst = grid.snap (n.dst); changed(); } });
        setup (flatBtn, "Straighten all", "Take the vibrato and the drift out of the pitch line of every note (the line inside a note becomes flat)", [this] { for (auto& n : grid.notes) n.straight = 1.0f; changed(); });
        setup (resetBtn, "Reset", "Put every note back as it was recorded", [this] { for (auto& n : grid.notes) { n.dst = n.src; n.gain = 1.0f; n.straight = 0.0f; } changed(); });
        setup (fitBtn, "Show all", "Zoom out so the whole sample and all notes are in view (double-clicking the ruler does the same)", [this] { grid.zoomFit(); });
        timbreBtn.setButtonText ("Keep timbre");
        timbreBtn.setTooltip ("A moved note keeps the colour of its sound (the formants of a voice, the body of an instrument) instead of sounding smaller or bigger");
        timbreBtn.setToggleState (true, juce::dontSendNotification); timbreBtn.setWantsKeyboardFocus (false);
        timbreBtn.onClick = [this] { cacheValid = false; stopPreview(); };
        addAndMakeVisible (timbreBtn);
        setup (origBtn, "Hear original", "Play the sample as it is now, without your changes, from the marker. Press again to stop.", [this] { if (previewing) stopPreview(); else startPreview (false); });
        setup (prevBtn, "Preview", "Play the sample with your changes from the marker (click the ruler or an empty place to move the marker; Space also starts and stops). It is calculated first: a few seconds for a long sample.", [this] { if (previewing) stopPreview(); else startPreview (true); });
        setup (applyBtn, "Apply and save", "Replace the sample with the edited one and save it as a WAV file in the project's sample folder (Undo in the sample editor brings the old one back)", [this] { apply(); });
        setup (closeBtn, "Close", "Close without changing the sample", [this] { stopPreview(); if (onClose) onClose(); });
        auto sliderSetup = [this] (juce::Slider& sl, double hi, const char* tip)
        {
            sl.setSliderStyle (juce::Slider::LinearHorizontal);
            sl.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 20);
            sl.setRange (0.0, hi, 1.0); sl.setValue (hi > 100.0 ? 100.0 : 0.0, juce::dontSendNotification); sl.setTextValueSuffix (" %");
            sl.setTooltip (tip); sl.setWantsKeyboardFocus (false);
            addAndMakeVisible (sl);
        };
        sliderSetup (volSl, 200.0, "Level of the selected note (0 removes it)");
        volSl.onValueChange = [this] { if (grid.sel >= 0 && ! updating) { grid.notes[(size_t) grid.sel].gain = (float) (volSl.getValue() / 100.0); changed(); } };
        sliderSetup (driftSl, 100.0, "How much of the vibrato / drift of the selected note is taken out: 0 keeps it, 100 makes the pitch line flat");
        driftSl.onValueChange = [this] { if (grid.sel >= 0 && ! updating) { grid.notes[(size_t) grid.sel].straight = (float) (driftSl.getValue() / 100.0); changed(); } };
        volLabel.setText ("Note level", juce::dontSendNotification);
        driftLabel.setText ("Straighten", juce::dontSendNotification);
        status.setText ("Drag a note up or down to change its pitch (it snaps to the scale; hold Alt to move freely). Mouse wheel: zoom in time (Ctrl: zoom the pitch, Shift: move along, Alt: fine tune the note); drag with the right mouse button to move the view; right-click a note to hear only that note. Double-click a note: back to the original. Delete: remove it. Click the ruler to set the marker, Space to play.", juce::dontSendNotification);
        status.setJustificationType (juce::Justification::topLeft);
        setSize (1180, 620);
        startTimerHz (30);
        juce::Component::SafePointer<PitchEditPanel> safe (this);
        juce::Timer::callAfterDelay (120, [safe] { if (safe != nullptr) safe->find(); });
    }
    ~PitchEditPanel() override { stopTimer(); stopPreview(); }

    void paint (juce::Graphics& g) override { g.fillAll (Config::get().theme().card); }

    void testShow (std::vector<PedNote> n, double secs, const juce::String& msg, double play = -1.0)   // (dev screenshots)
    {
        int r, sc; ped::detectKey (n, r, sc);
        rootBox.setSelectedId (r + 1, juce::dontSendNotification); scaleBox.setSelectedId (sc + 1, juce::dontSendNotification);
        grid.setScale (r, sc);
        grid.setNotes (std::move (n), secs);
        if (! grid.notes.empty()) grid.sel = (int) grid.notes.size() - 1;
        grid.startPos = secs * 0.3; grid.playPos = play >= 0.0 ? play : secs * 0.45;
        status.setText (msg, juce::dontSendNotification);
        resized(); updateInfo();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14, 12);
        auto top = r.removeFromTop (28);
        findBtn.setBounds (top.removeFromLeft (100)); top.removeFromLeft (8);
        modeBox.setBounds (top.removeFromLeft (190)); top.removeFromLeft (14);
        sensLabel.setBounds (top.removeFromLeft (74));
        sens.setBounds (top.removeFromLeft (120)); top.removeFromLeft (24);
        rootBox.setBounds (top.removeFromLeft (64)); top.removeFromLeft (6);
        scaleBox.setBounds (top.removeFromLeft (170)); top.removeFromLeft (24);
        snapBtn.setBounds (top.removeFromLeft (80)); top.removeFromLeft (6);
        snapSelBtn.setBounds (top.removeFromLeft (84)); top.removeFromLeft (6);
        flatBtn.setBounds (top.removeFromLeft (110)); top.removeFromLeft (6);
        resetBtn.setBounds (top.removeFromLeft (64));
        r.removeFromTop (8);
        (void) top;
        auto bottom = r.removeFromBottom (30);
        closeBtn.setBounds (bottom.removeFromRight (80)); bottom.removeFromRight (8);
        applyBtn.setBounds (bottom.removeFromRight (130)); bottom.removeFromRight (8);
        prevBtn.setBounds (bottom.removeFromRight (90)); bottom.removeFromRight (8);
        origBtn.setBounds (bottom.removeFromRight (110));
        fitBtn.setBounds (bottom.removeFromLeft (90)); bottom.removeFromLeft (12);
        timbreBtn.setBounds (bottom.removeFromLeft (130));
        auto mid = r.removeFromBottom (58);
        r.removeFromBottom (6);
        auto l1 = mid.removeFromTop (26);
        info.setBounds (l1.removeFromLeft (260));
        volLabel.setBounds (l1.removeFromLeft (72));
        volSl.setBounds (l1.removeFromLeft (230)); l1.removeFromLeft (20);
        driftLabel.setBounds (l1.removeFromLeft (70));
        driftSl.setBounds (l1.removeFromLeft (230));
        status.setBounds (mid);
        grid.setBounds (r);
    }

private:
    void find()
    {
        stopPreview();
        juce::AudioBuffer<float> reg;
        double rate;
        if (! region (reg, rate)) { status.setText ("This instrument has no sample.", juce::dontSendNotification); return; }
        if (reg.getNumSamples() > (int) (rate * 90.0)) { status.setText ("The sample is longer than 90 seconds: select the part to edit in the sample editor first.", juce::dontSendNotification); return; }
        status.setText ("Looking for notes...", juce::dontSendNotification);
        grid.notes.clear(); grid.emptyText = "Looking for notes..."; grid.repaint();
        const float sv = (float) sens.getValue(); const int mode = modeBox.getSelectedId() == 2 ? 1 : 0;
        juce::Component::SafePointer<PitchEditPanel> safe (this);
        juce::Timer::callAfterDelay (30, [safe, reg, rate, sv, mode]
        {
            if (safe == nullptr) return;
            juce::String msg;
            auto notes = ped::detect (reg, rate, sv, mode, msg);
            int r = 0, sc = 0;
            if (! notes.empty()) ped::detectKey (notes, r, sc);
            safe->rootBox.setSelectedId (r + 1, juce::dontSendNotification); safe->scaleBox.setSelectedId (sc + 1, juce::dontSendNotification);
            safe->grid.setScale (r, sc);
            safe->grid.emptyText = "No notes were found. " + msg;
            safe->grid.setNotes (std::move (notes), (double) reg.getNumSamples() / rate);
            safe->regBuf = reg; safe->regRate = rate; safe->cacheValid = false;
            safe->status.setText (msg + (safe->grid.notes.empty() ? juce::String() : juce::String ("  Key: ") + ped::noteName (r) + " " + juce::String (ped::scales()[(size_t) sc].name).toLowerCase() + "."), juce::dontSendNotification);
            safe->updateInfo();
        });
    }

    void changed() { cacheValid = false; stopPreview(); updateInfo(); grid.fit(); grid.repaint(); }

    void updateInfo()
    {
        updating = true;
        if (grid.sel >= 0 && grid.sel < (int) grid.notes.size())
        {
            const auto& n = grid.notes[(size_t) grid.sel];
            info.setText (ped::noteLabel (n.src) + (std::abs (n.dst - n.src) > 1.0e-4 ? "  ->  " + ped::noteLabel (n.dst) : juce::String()), juce::dontSendNotification);
            volSl.setValue ((double) n.gain * 100.0, juce::dontSendNotification);
            driftSl.setValue ((double) n.straight * 100.0, juce::dontSendNotification);
        }
        else
        {
            int ed = 0; for (auto& n : grid.notes) if (n.edited()) ++ed;
            info.setText (juce::String ((int) grid.notes.size()) + (grid.notes.size() == 1 ? " note" : " notes") + (ed > 0 ? ", " + juce::String (ed) + " changed" : juce::String()), juce::dontSendNotification);
        }
        updating = false;
    }

    bool region (juce::AudioBuffer<float>& reg, double& rate) const
    {
        const juce::ScopedLock sl (song.lock);
        if (instrument >= (int) song.instruments.size()) return false;
        const auto& in = song.instruments[(size_t) instrument];
        if (in.type != Instrument::Sampler || in.sample.getNumSamples() == 0) return false;
        const int len = in.sample.getNumSamples(), nc = in.sample.getNumChannels();
        const int a = selB > selA ? juce::jlimit (0, len - 1, selA) : 0;
        const int e = selB > selA ? juce::jlimit (a + 1, len, selB) : len;
        reg.setSize (nc, e - a);
        for (int c = 0; c < nc; ++c) reg.copyFrom (c, 0, in.sample, c, a, e - a);
        rate = in.sampleRate > 0 ? in.sampleRate : 44100.0;
        regionA = a; regionE = e;
        return true;
    }

    // the whole sample with the range replaced by the edited range
    bool build (juce::AudioBuffer<float>& result) const
    {
        juce::AudioBuffer<float> reg; double rate;
        if (! region (reg, rate)) return false;
        const auto done = ped::render (reg, rate, grid.notes, timbreBtn.getToggleState());
        const juce::ScopedLock sl (song.lock);
        const auto& in = song.instruments[(size_t) instrument];
        result = in.sample;
        for (int c = 0; c < result.getNumChannels(); ++c) result.copyFrom (c, regionA, done, c, 0, done.getNumSamples());
        return true;
    }

    // plays the range (with or without the changes) from the marker
    void startPreview (bool edited, int solo = -1)
    {
        stopPreview();
        if (regBuf.getNumSamples() == 0) return;
        lastEdited = edited;
        juce::AudioBuffer<float> soloBuf;
        if (solo >= 0 && solo < (int) grid.notes.size()) soloBuf = ped::render (regBuf, regRate, grid.notes, timbreBtn.getToggleState(), solo);
        if (solo < 0 && edited && ! cacheValid)
        {
            status.setText ("Calculating...", juce::dontSendNotification);
            cache = ped::render (regBuf, regRate, grid.notes, timbreBtn.getToggleState());
            cacheValid = true;
            status.setText ("", juce::dontSendNotification);
        }
        const auto& src = soloBuf.getNumSamples() > 0 ? soloBuf : edited ? cache : regBuf;
        const double fromSec = soloBuf.getNumSamples() > 0 ? juce::jmax (0.0, grid.notes[(size_t) solo].t0 - 0.05) : grid.startPos;
        const int from = juce::jlimit (0, juce::jmax (0, src.getNumSamples() - 64), (int) std::lround (fromSec * regRate));
        juce::AudioBuffer<float> part (src.getNumChannels(), src.getNumSamples() - from);
        for (int c = 0; c < part.getNumChannels(); ++c) part.copyFrom (c, 0, src, c, from, part.getNumSamples());
        int note; double secs;
        {
            const juce::ScopedLock sl (song.lock);
            auto& in = song.instruments[(size_t) instrument];
            backup = in.sample; backLoopA = in.loopStart; backLoopB = in.loopEnd;
            note = in.rootNote;
            in.sample = std::move (part);
            in.loopStart = in.loopEnd = 0;
            secs = in.sample.getNumSamples() / juce::jmax (1.0, in.sampleRate) + in.release + 0.15;
        }
        previewing = true; previewNoteNum = note; previewTrack = juce::jmax (0, song.numTracks - 1);
        previewFrom = (double) from / regRate;
        previewStartMs = juce::Time::getMillisecondCounterHiRes();
        previewEnd = previewStartMs + secs * 1000.0;
        engine.previewNote (previewTrack, instrument, note);
        (edited ? prevBtn : origBtn).setButtonText ("Stop");
    }

    void stopPreview()
    {
        grid.playPos = -1.0; grid.repaint();
        if (! previewing) return;
        previewing = false;
        engine.previewOff (previewTrack, previewNoteNum);
        {
            const juce::ScopedLock sl (song.lock);
            if (instrument < (int) song.instruments.size())
            {
                auto& in = song.instruments[(size_t) instrument];
                in.sample = std::move (backup);
                in.loopStart = backLoopA; in.loopEnd = backLoopB;
            }
        }
        backup = {};
        prevBtn.setButtonText ("Preview"); origBtn.setButtonText ("Hear original");
    }

    void timerCallback() override
    {
        if (! isShowing()) { stopPreview(); return; }
        if (! previewing) return;
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (now > previewEnd) { stopPreview(); return; }
        grid.playPos = previewFrom + (now - previewStartMs) / 1000.0;
        grid.followPlay();
        grid.repaint();
    }

    juce::File targetFile (const Instrument& in) const
    {
        auto dir = folder ? folder() : juce::File();
        if (dir == juce::File()) return {};   // (no folder: the sound of an audio clip, which lives in the song itself)
        dir.createDirectory();
        auto clean = [] (juce::String s) { return juce::File::createLegalFileName (s.trim()); };
        const auto base = juce::String::formatted ("%02d ", instrument) + clean (in.name.isEmpty() ? juce::String ("sample") : in.name) + " - pitch edit";
        auto f = dir.getChildFile (base + ".wav");
        for (int n = 2; f.exists() && n < 1000; ++n) f = dir.getChildFile (base + " " + juce::String (n) + ".wav");
        return f;
    }

    void apply()
    {
        stopPreview();
        bool any = false; for (auto& n : grid.notes) if (n.edited()) any = true;
        if (! any) { status.setText ("Nothing to apply: no note was changed.", juce::dontSendNotification); return; }
        juce::AudioBuffer<float> res;
        if (! build (res)) return;
        if (onBeforeApply) onBeforeApply();
        juce::File file; double rate;
        {
            const juce::ScopedLock sl (song.lock);
            file = targetFile (song.instruments[(size_t) instrument]);
            rate = song.instruments[(size_t) instrument].sampleRate;
        }
        bool saved = false;
        if (file != juce::File() && file.getParentDirectory().isDirectory() && ! file.exists())
            if (auto fos = std::unique_ptr<juce::FileOutputStream> (file.createOutputStream()))
            {
                juce::WavAudioFormat wav;
                if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (fos.get(), rate > 0 ? rate : 44100.0, (unsigned) res.getNumChannels(), 24, {}, 0)))
                {
                    fos.release();
                    saved = w->writeFromAudioSampleBuffer (res, 0, res.getNumSamples());
                }
            }
        {
            const juce::ScopedLock sl (song.lock);
            auto& in = song.instruments[(size_t) instrument];
            in.sample = std::move (res);
            if (saved) in.source = file.getFullPathName();
            in.sampleEdited = ! saved;
        }
        if (onApplied) onApplied();
        if (! saved && folder != nullptr)
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Pitch editor",
                                                    "The edit was applied, but the WAV file could not be written to " + file.getParentDirectory().getFullPathName() + ", so the change is only kept inside the song.");
        if (onClose) onClose();
    }

    Song& song;
    Engine& engine;
    int instrument, selA, selB;
    mutable int regionA = 0, regionE = 0;
    std::function<juce::File()> folder;
    PitchGrid grid;
    juce::ComboBox modeBox, rootBox, scaleBox;
    juce::Slider sens, volSl, driftSl;
    juce::Label sensLabel, info, status, volLabel, driftLabel;
    juce::ToggleButton timbreBtn;
    juce::TextButton fitBtn, findBtn, snapBtn, snapSelBtn, flatBtn, resetBtn, origBtn, prevBtn, applyBtn, closeBtn;
    bool previewing = false, updating = false, lastEdited = true, cacheValid = false;
    int previewNoteNum = 60, previewTrack = 0, backLoopA = 0, backLoopB = 0;
    double previewEnd = 0.0, previewStartMs = 0.0, previewFrom = 0.0, regRate = 44100.0;
    juce::AudioBuffer<float> backup, regBuf, cache;
};

//==============================================================================
// Self-test (part of --test-features): two notes at once, one is moved, the other must stay.
inline void pitchEditTest (juce::String& log)
{
    const double sr = 44100.0;
    const int n = (int) (3.2 * sr);
    juce::AudioBuffer<float> b (2, n);
    b.clear();
    auto note = [&] (double hz, double t0, double t1, float amp, double vib = 0.0)
    {
        double ph = 0.0;
        for (int i = (int) (t0 * sr); i < (int) (t1 * sr) && i < n; ++i)
        {
            const double f = hz * std::pow (2.0, vib * std::sin (juce::MathConstants<double>::twoPi * 5.0 * (double) i / sr) / 12.0);   // vib: semitones
            ph += juce::MathConstants<double>::twoPi * f / sr;
            float s = 0.0f;
            for (int h = 1; h <= 6; ++h) s += (float) std::sin (ph * h) / (float) h;
            const double env = juce::jmin (1.0, (double) (i - (int) (t0 * sr)) / (0.02 * sr));
            b.addSample (0, i, amp * s * (float) env); b.addSample (1, i, amp * s * (float) env);
        }
    };
    note (220.0, 0.2, 3.0, 0.14f);      // A3
    note (329.6276, 0.2, 3.0, 0.14f);   // E4
    juce::String msg;
    const auto found = ped::detect (b, sr, 0.5f, 0, msg);
    int ia = -1, ie = -1;
    for (int i = 0; i < (int) found.size(); ++i)
    {
        if (std::abs (found[(size_t) i].src - 57.0) < 0.4) ia = i;
        if (std::abs (found[(size_t) i].src - 64.0) < 0.4) ie = i;
    }
    log << "pitch editor: found " << (int) found.size() << " notes; A3 " << (ia >= 0 ? "ok (" + juce::String (found[(size_t) ia].src, 2) + ")" : juce::String ("FAIL")) << ", E4 " << (ie >= 0 ? "ok (" + juce::String (found[(size_t) ie].src, 2) + ")" : juce::String ("FAIL"))
        << ", pitch line " << (ia >= 0 && ! found[(size_t) ia].curve.empty() && ! found[(size_t) ia].env.empty() ? "ok" : "FAIL") << "\n";
    auto notes = found;
    if (ia < 0 || ie < 0) { notes.clear(); PedNote a; a.t0 = 0.2; a.t1 = 3.0; a.src = a.dst = 57.0; PedNote e = a; e.src = e.dst = 64.0; notes = { a, e }; ia = 0; ie = 1; }
    notes[(size_t) ia].dst = notes[(size_t) ia].src + 2.0;   // A3 -> B3
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    const auto out = ped::render (b, sr, notes);
    const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
    auto spec = [&] (const juce::AudioBuffer<float>& buf, double hz, double& peakHz)
    {
        const int M = 32768, st = (int) (1.0 * sr);
        std::vector<std::complex<float>> a ((size_t) M);
        for (int i = 0; i < M; ++i) a[(size_t) i] = { buf.getSample (0, st + i) * (0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) M)), 0.0f };
        a2nFft (a);
        const int lo = (int) std::floor (hz * 0.96 * M / sr), hi = (int) std::ceil (hz * 1.04 * M / sr);
        int p = lo; for (int k = lo; k <= hi; ++k) if (std::abs (a[(size_t) k]) > std::abs (a[(size_t) p])) p = k;
        const double la = std::log (std::abs (a[(size_t) p - 1]) + 1e-12), lb = std::log (std::abs (a[(size_t) p]) + 1e-12), lc = std::log (std::abs (a[(size_t) p + 1]) + 1e-12);
        const double d = 0.5 * (la - lc) / (la - 2.0 * lb + lc);
        peakHz = ((double) p + d) * sr / M;
        return (double) std::abs (a[(size_t) p]);
    };
    double hz = 0.0, hz2 = 0.0, hzE0 = 0.0, hzE1 = 0.0;
    const double aOld0 = spec (b, 220.0, hz), aOld1 = spec (out, 220.0, hz2);
    const double aNew = spec (out, 246.9417, hz), eIn = spec (b, 329.6276, hzE0), eOut = spec (out, 329.6276, hzE1);
    const double expect = ped::hzOf (notes[(size_t) ia].dst);
    const double centsErr = 1200.0 * std::log2 (hz / expect);
    log << "pitch editor: A3 moved to B3 (2 notes at once, 3 s, " << juce::String (ms, 0) << " ms): old pitch left " << juce::String (20.0 * std::log10 (aOld1 / aOld0 + 1e-9), 1) << " dB " << (aOld1 < 0.2 * aOld0 ? "ok" : "FAIL")
        << ", B3 at " << juce::String (hz, 2) << " Hz (" << juce::String (centsErr, 1) << " cents off) " << (std::abs (centsErr) < 20.0 ? "ok" : "FAIL")
        << ", B3 level " << juce::String (20.0 * std::log10 (aNew / aOld0), 1) << " dB " << (aNew > 0.5 * aOld0 ? "ok" : "FAIL")
        << ", E4 kept " << juce::String (20.0 * std::log10 (eOut / eIn), 1) << " dB " << (std::abs (20.0 * std::log10 (eOut / eIn)) < 1.5 && std::abs (1200.0 * std::log2 (hzE1 / hzE0)) < 5.0 ? "ok" : "FAIL") << "\n";
    std::vector<PedNote> none = found;
    const auto same = ped::render (b, sr, none);
    float diff = 0.0f; for (int i = 0; i < n; ++i) diff = juce::jmax (diff, std::abs (same.getSample (0, i) - b.getSample (0, i)));
    log << "pitch editor: no change = identical audio " << (diff == 0.0f ? "ok" : "FAIL") << "\n";
    auto rem = notes; rem[(size_t) ie].gain = 0.0f; rem[(size_t) ia].dst = rem[(size_t) ia].src;
    const auto gone = ped::render (b, sr, rem);
    double hh; const double e2 = spec (gone, 329.6276, hh), a2 = spec (gone, 220.0, hh);
    log << "pitch editor: removing E4 leaves it " << juce::String (20.0 * std::log10 (e2 / eIn + 1e-9), 1) << " dB, A3 " << juce::String (20.0 * std::log10 (a2 / aOld0), 1) << " dB " << (e2 < 0.1 * eIn && std::abs (20.0 * std::log10 (a2 / aOld0)) < 1.5 ? "ok" : "FAIL") << "\n";

    {
        const auto only = ped::render (b, sr, found, true, ie);
        double h2; const double eS = spec (only, 329.6276, h2), aS = spec (only, 220.0, h2);
        log << "pitch editor: solo E4 keeps it " << juce::String (20.0 * std::log10 (eS / eIn), 1) << " dB, A3 left " << juce::String (20.0 * std::log10 (aS / aOld0 + 1e-9), 1) << " dB " << (std::abs (20.0 * std::log10 (eS / eIn)) < 1.5 && aS < 0.1 * aOld0 ? "ok" : "FAIL") << juce::newLine;
    }

    // vibrato: a single note with a 5 Hz vibrato of +-0.5 semitone; straightened, the pitch must hold still (measured over short windows)
    {
        juce::AudioBuffer<float> v (1, (int) (3.0 * sr)); v.clear();
        double ph = 0.0;
        for (int i = (int) (0.2 * sr); i < (int) (2.8 * sr); ++i)
        {
            ph += juce::MathConstants<double>::twoPi * 261.6256 * std::pow (2.0, 0.5 * std::sin (juce::MathConstants<double>::twoPi * 5.0 * (double) i / sr) / 12.0) / sr;
            float s = 0.0f; for (int h = 1; h <= 6; ++h) s += (float) std::sin (ph * h) / (float) h;
            v.setSample (0, i, 0.2f * s);
        }
        juce::String m2;
        auto vn = ped::detect (v, sr, 0.5f, 1, m2);
        if (vn.empty()) { PedNote p; p.t0 = 0.2; p.t1 = 2.8; p.src = p.dst = 60.0; vn.push_back (p); ped::analyse (v, sr, vn); }
        auto& note0 = vn[0];
        const auto dev = [&] (const juce::AudioBuffer<float>& buf)   // the spread of the pitch over 40 ms windows
        {
            std::vector<double> ps;
            for (double t = 0.5; t < 2.4; t += 0.04)
            {
                const int M = 8192, st = (int) (t * sr);
                std::vector<std::complex<float>> a ((size_t) M, std::complex<float> (0.0f, 0.0f));
                for (int i = 0; i < 2048; ++i) a[(size_t) i] = { buf.getSample (0, st + i) * (0.5f - 0.5f * std::cos (6.2831853f * (float) i / 2048.0f)), 0.0f };
                a2nFft (a);
                const int lo = (int) std::floor (200.0 * M / sr), hi = (int) std::ceil (340.0 * M / sr);
                int p = lo; for (int k = lo; k <= hi; ++k) if (std::abs (a[(size_t) k]) > std::abs (a[(size_t) p])) p = k;
                ps.push_back (ped::midiOf ((double) p * sr / M));
            }
            double mn = 1e9, mx = -1e9; for (double x : ps) { mn = juce::jmin (mn, x); mx = juce::jmax (mx, x); }
            return mx - mn;
        };
        const double before = dev (v);
        note0.straight = 1.0f;
        const auto flat = ped::render (v, sr, vn);
        const double after = dev (flat);
        log << "pitch editor: vibrato of the note " << juce::String (before, 2) << " semitones, straightened " << juce::String (after, 2) << " " << (after < 0.5 * before ? "ok" : "FAIL") << "\n";
    }
}
} // namespace tk
