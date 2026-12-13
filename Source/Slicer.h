#pragma once
#include "Song.h"
#include "FxCmd.h"
#include "Look.h"

namespace tk
{
// Onset detection: energy envelope in small hops, a hit is where the level jumps well above the level of the few hops before it.
// sens 0..1 (higher finds more, softer hits). Returns slice start frames, always beginning with 0.
inline std::vector<int> detectSlices (const juce::AudioBuffer<float>& b, double sr, float sens, int maxSlices, double minGapSec = 0.06)
{
    std::vector<int> out { 0 };
    const int len = b.getNumSamples(), nc = b.getNumChannels();
    const int hop = 128;
    if (len < hop * 8 || nc == 0) return out;
    const int nh = len / hop - 1;
    std::vector<float> e ((size_t) nh);
    for (int i = 0; i < nh; ++i)
    {
        double s = 0.0;
        for (int k = 0; k < hop * 2; ++k)
        {
            float x = 0.0f;
            for (int c = 0; c < nc; ++c) x += b.getSample (c, i * hop + k);
            x /= (float) nc;
            s += (double) x * x;
        }
        e[(size_t) i] = (float) std::sqrt (s / (hop * 2));
    }
    std::vector<float> on ((size_t) nh, 0.0f);
    for (int i = 6; i < nh; ++i)
    {
        float avg = 0.0f;
        for (int k = 1; k <= 6; ++k) avg += e[(size_t) (i - k)];
        avg /= 6.0f;
        on[(size_t) i] = juce::jmax (0.0f, 20.0f * std::log10 ((e[(size_t) i] + 1.0e-4f) / (avg + 1.0e-4f)));
    }
    const float thr = 16.0f - 12.0f * juce::jlimit (0.0f, 1.0f, sens); // dB rise needed
    const int minGap = juce::jmax (1, (int) (minGapSec * sr / hop));   // (0.3.217: the shortest slice is a setting of the Slices screen)
    struct Hit { int hop; float strength; };
    std::vector<Hit> hits;
    for (int i = 6; i < nh; ++i)
    {
        if (on[(size_t) i] < thr) continue;
        bool peak = true;
        for (int k = -3; k <= 3 && peak; ++k)
        {
            const int j = i + k;
            if (k != 0 && j >= 0 && j < nh && on[(size_t) j] > on[(size_t) i]) peak = false;
        }
        if (! peak) continue;
        if (! hits.empty() && i - hits.back().hop < minGap)
        {
            if (on[(size_t) i] > hits.back().strength) hits.back() = { i, on[(size_t) i] };
            continue;
        }
        hits.push_back ({ i, on[(size_t) i] });
    }
    if ((int) hits.size() > maxSlices - 1) // keep the strongest ones
    {
        std::sort (hits.begin(), hits.end(), [] (const Hit& a, const Hit& c) { return a.strength > c.strength; });
        hits.resize ((size_t) maxSlices - 1);
        std::sort (hits.begin(), hits.end(), [] (const Hit& a, const Hit& c) { return a.hop < c.hop; });
    }
    for (auto& h : hits)
    {
        // start at the quietest point just before the attack, so the slice does not begin with a click
        int best = h.hop * hop, bestV = 1 << 30;
        for (int p = juce::jmax (0, h.hop * hop - hop * 3); p <= h.hop * hop + hop; ++p)
        {
            float a = 0.0f;
            for (int c = 0; c < nc; ++c) a += std::abs (b.getSample (c, p));
            const int v = (int) (a * 100000.0f);
            if (v < bestV) { bestV = v; best = p; }
        }
        const int gapF = (int) (juce::jmin (0.02, minGapSec) * sr);
        if (best > gapF && best > out.back() + gapF) out.push_back (best);
    }
    return out;
}

// Vocal slicing: cuts a voice at its sounds instead of at its hits. Every 5 ms frame is told apart as silence, voiced (a vowel or other
// sonorant: periodic, mostly low frequencies) or unvoiced (a consonant: noise, bursts, hiss, much high-frequency content), and for the voiced
// ones the pitch is followed (YIN on a 11 kHz copy). The frames are smoothed into runs and too-short runs are absorbed. Every place where one
// sound changes into another becomes a candidate cut with a strength:
//   a sound that starts out of silence (the surest), a consonant that starts after a vowel, a vowel after a very long consonant (200 ms), a dip in the level
//   inside a voiced run (the nasal / liquid / voiced stop between two vowels; the deeper, the stronger; a shallow one only counts when one
//   of its edges is steep, so vibrato and swells do not cut), a sudden rise of the level (an attack, also out of an echo that never gets
//   quiet), a clear jump in brightness (one vowel into another) and a note that moves to another note inside a voiced run (a legato melody:
//   two pitch plateaus that are each steady and a semitone or more apart, whatever the vibrato).
// A short consonant before a vowel belongs to that vowel (no cut between them), and a short consonant at the end of a word (before silence)
// belongs to the word before it. The candidates are then thinned out strongest first: no two cuts closer than a syllable (about 90 ms at the
// default sensitivity), unless one of them is a sound out of silence. Cuts are placed at a quiet zero crossing a little before the new sound,
// so no slice begins with a click or loses its attack.
// sens 0..1: higher = finer (shorter sounds, shallower dips, smaller note steps and quieter sounds count). Returns slice start frames, beginning
// with 0. kindsOut (optional) gets why each cut was made: 0 start, 1 sound out of silence, 2 consonant, 3 vowel after a long consonant, 4 level dip,
// 5 brightness jump, 6 note change, 7 attack.
// The part of the vocal slicer that does not depend on the sensitivity (the slow part: the pitch of every frame), kept so that the sensitivity
// slider of the slicer window can move without analysing the take again.
struct VocalFrames
{
    std::vector<float> m, db, hf, per, semi;   // mono signal, level (dB), brightness, periodicity, pitch (semitones re A4; 1e4 = none) per 5 ms frame
    int len = 0, hop = 0, win = 0, nf = 0;
    float floorDb = 0.0f, peakDb = 0.0f;
    double sr = 0.0;
    bool ok = false;
};

inline VocalFrames analyseVocalFrames (const juce::AudioBuffer<float>& b, double sr)
{
    VocalFrames vf;
    const int len = b.getNumSamples(), nc = b.getNumChannels();
    const int hop = juce::jmax (16, (int) (sr * 0.005)), win = hop * 4;
    if (nc == 0 || len < win * 6) return vf;
    std::vector<float>& m = vf.m;
    m.resize ((size_t) len);
    for (int i = 0; i < len; ++i)
    {
        float x = 0.0f;
        for (int c = 0; c < nc; ++c) x += b.getSample (c, i);
        m[(size_t) i] = x / (float) nc;
    }
    const int dec = juce::jmax (1, (int) std::lround (sr / 11025.0));      // 11 kHz copy for the pitch (periodicity) measure
    const double sr2 = sr / dec;
    std::vector<float> d ((size_t) (len / dec));
    for (size_t i = 0; i < d.size(); ++i)
    {
        float a = 0.0f;
        for (int k = 0; k < dec; ++k) a += m[i * (size_t) dec + (size_t) k];
        d[i] = a / (float) dec;
    }
    const int pw = (int) (0.03 * sr2), lagMin = juce::jmax (2, (int) (sr2 / 400.0)), lagMax = juce::jmin (pw / 2, (int) (sr2 / 70.0));
    const int lagLo = juce::jmax (2, (int) (sr2 / 700.0));                 // the pitch search goes a bit higher than the voiced / unvoiced measure
    const int nf = (len - win) / hop;
    vf.db.assign ((size_t) nf, 0.0f); vf.hf.assign ((size_t) nf, 0.0f); vf.per.assign ((size_t) nf, 0.0f); vf.semi.assign ((size_t) nf, 1.0e4f);
    auto& db = vf.db; auto& hf = vf.hf; auto& per = vf.per; auto& semi = vf.semi;
    for (int f = 0; f < nf; ++f)
    {
        double s = 0.0, sd = 0.0;
        const int s0 = f * hop;
        for (int k = 0; k < win; ++k)
        {
            const double x = m[(size_t) (s0 + k)], dx = x - (double) m[(size_t) (s0 + k - (k > 0 || s0 > 0 ? 1 : 0))];
            s += x * x; sd += dx * dx;
        }
        const double r = std::sqrt (s / win);
        db[(size_t) f] = (float) (20.0 * std::log10 (r + 1.0e-5));
        hf[(size_t) f] = (float) (std::sqrt (sd / win) / (r + 1.0e-9) * (sr / 44100.0));   // ~0.05 for a hum, ~1.4 for white noise
    }
    std::vector<float> sorted (db.begin(), db.end());
    std::sort (sorted.begin(), sorted.end());
    vf.floorDb = sorted[(size_t) (nf * 0.05)]; vf.peakDb = sorted[(size_t) juce::jmin (nf - 1, (int) (nf * 0.95))];
    const float silMin = juce::jmax (vf.floorDb + 8.0f, vf.peakDb - 52.0f);   // below this a frame is silence at any sensitivity
    {
        std::vector<double> cv ((size_t) lagMax + 2), dd ((size_t) lagMax + 2), dn ((size_t) lagMax + 2);
        for (int f = 0; f < nf; ++f)
        {
            if (db[(size_t) f] < silMin) continue;
            int ps = (f * hop + win / 2) / dec - pw / 2;
            ps = juce::jmin (ps, (int) d.size() - pw - lagMax - 2);
            if (ps < 0) continue;
            double e0 = 0.0;
            for (int n = 0; n < pw; ++n) e0 += (double) d[(size_t) (ps + n)] * d[(size_t) (ps + n)];
            double best = 0.0;
            for (int lag = lagLo; lag <= lagMax + 1; ++lag)
            {
                double c = 0.0, e1 = 0.0;
                for (int n = 0; n < pw; ++n) { c += (double) d[(size_t) (ps + n)] * d[(size_t) (ps + n + lag)]; e1 += (double) d[(size_t) (ps + n + lag)] * d[(size_t) (ps + n + lag)]; }
                cv[(size_t) lag] = c / std::sqrt (e0 * e1 + 1.0e-12);
                dd[(size_t) lag] = e0 + e1 - 2.0 * c;
                if (lag >= lagMin && lag <= lagMax) best = juce::jmax (best, cv[(size_t) lag]);
            }
            per[(size_t) f] = (float) best;
            if (best < 0.6) continue;
            // pitch: YIN. The difference function normalised by its running mean, the first dip under the threshold (not the deepest: that
            // would be a sub-multiple of the period, an octave or more too high), followed down to its bottom, refined by a parabola
            double run = 0.0;
            for (int lag = lagLo; lag <= lagMax + 1; ++lag) { run += dd[(size_t) lag]; dn[(size_t) lag] = dd[(size_t) lag] * (lag - lagLo + 1) / (run + 1.0e-12); }
            int pick = -1;
            for (int lag = lagLo + 1; lag <= lagMax; ++lag)
                if (dn[(size_t) lag] < 0.16) { pick = lag; while (pick < lagMax && dn[(size_t) pick + 1] < dn[(size_t) pick]) ++pick; break; }
            if (pick < 0)
            {
                double bv = 1.0e9;
                for (int lag = lagLo + 1; lag <= lagMax; ++lag) if (dn[(size_t) lag] < bv) { bv = dn[(size_t) lag]; pick = lag; }
                if (bv > 0.35) pick = -1;
            }
            if (pick < lagLo + 1 || pick > lagMax) continue;
            const double y0 = dd[(size_t) pick - 1], y1 = dd[(size_t) pick], y2 = dd[(size_t) pick + 1], den = y0 - 2.0 * y1 + y2;
            const double lagF = (double) pick + (den > 1.0e-12 ? juce::jlimit (-1.0, 1.0, 0.5 * (y0 - y2) / den) : 0.0);
            semi[(size_t) f] = (float) (12.0 * std::log2 (sr2 / lagF / 440.0));
        }
    }
    vf.len = len; vf.hop = hop; vf.win = win; vf.nf = nf; vf.sr = sr; vf.ok = true;
    return vf;
}

// The cuts from the analysis, for a sensitivity.
inline std::vector<int> vocalSlicesFrom (const VocalFrames& vf, float sens, int maxSlices, std::vector<int>* kindsOut = nullptr)
{
    std::vector<int> out { 0 };
    if (kindsOut != nullptr) kindsOut->assign (1, 0);
    if (! vf.ok) return out;
    const int len = vf.len, hop = vf.hop, win = vf.win, nf = vf.nf;
    const double sr = vf.sr;
    const auto& m = vf.m; const auto& db = vf.db; const auto& hf = vf.hf; const auto& per = vf.per; const auto& semi = vf.semi;
    sens = juce::jlimit (0.0f, 1.0f, sens);
    const float silDb = juce::jmax (vf.floorDb + 8.0f, vf.peakDb - (36.0f + 16.0f * sens));
    // classes: 0 silence, 1 voiced, 2 unvoiced
    std::vector<int> cls ((size_t) nf);
    for (int f = 0; f < nf; ++f)
        cls[(size_t) f] = db[(size_t) f] < silDb ? 0 : (hf[(size_t) f] >= 0.65f || (per[(size_t) f] <= 0.55f && hf[(size_t) f] >= 0.4f) ? 2 : 1);   // noisy = unvoiced; dull but not periodic (a nasal, two vowels in an echo) still counts as voiced
    {
        auto sm = cls;   // majority of 5 frames
        for (int f = 2; f < nf - 2; ++f)
        {
            int cnt[3] = { 0, 0, 0 };
            for (int k = -2; k <= 2; ++k) ++cnt[cls[(size_t) (f + k)]];
            int bestC = cls[(size_t) f];
            for (int c = 0; c < 3; ++c) if (cnt[c] > cnt[bestC]) bestC = c;
            sm[(size_t) f] = bestC;
        }
        cls = sm;
    }
    struct Run { int a, b, c; };   // frames [a, b), class c
    std::vector<Run> runs;
    for (int f = 0; f < nf; ++f)
    {
        if (! runs.empty() && runs.back().c == cls[(size_t) f]) runs.back().b = f + 1;
        else runs.push_back ({ f, f + 1, cls[(size_t) f] });
    }
    const int minV = juce::jmax (3, (int) std::lround ((60.0 - 30.0 * sens) / 5.0)), minU = juce::jmax (2, (int) std::lround ((24.0 - 10.0 * sens) / 5.0)), minS = 4;
    for (int pass = 0; pass < 100; ++pass)   // absorb runs that are too short into their longer neighbour
    {
        int victim = -1;
        for (int i = 0; i < (int) runs.size() && victim < 0; ++i)
        {
            const int n = runs[(size_t) i].b - runs[(size_t) i].a, need = runs[(size_t) i].c == 1 ? minV : runs[(size_t) i].c == 2 ? minU : minS;
            if (n < need && runs.size() > 1) victim = i;
        }
        if (victim < 0) break;
        int into = victim == 0 ? 1 : victim == (int) runs.size() - 1 ? victim - 1
                 : (runs[(size_t) victim - 1].b - runs[(size_t) victim - 1].a >= runs[(size_t) victim + 1].b - runs[(size_t) victim + 1].a ? victim - 1 : victim + 1);
        auto& t = runs[(size_t) into];
        t.a = juce::jmin (t.a, runs[(size_t) victim].a); t.b = juce::jmax (t.b, runs[(size_t) victim].b);
        runs.erase (runs.begin() + victim);
        for (int i = 1; i < (int) runs.size(); ++i) if (runs[(size_t) i].c == runs[(size_t) i - 1].c) { runs[(size_t) i - 1].b = runs[(size_t) i].b; runs.erase (runs.begin() + i); --i; }
    }
    std::vector<float> dbs ((size_t) nf), hfs ((size_t) nf);   // smoothed over 3 frames
    for (int f = 0; f < nf; ++f)
    {
        float a = 0.0f, h = 0.0f; int n = 0;
        for (int k = -1; k <= 1; ++k) if (f + k >= 0 && f + k < nf) { a += db[(size_t) (f + k)]; h += hf[(size_t) (f + k)]; ++n; }
        dbs[(size_t) f] = a / (float) n; hfs[(size_t) f] = h / (float) n;
    }
    struct Cut { int frame; int kind; float strength; };   // kind as kindsOut
    std::vector<Cut> cuts;
    const float dip = 7.0f - 4.0f * sens, jump = 0.22f - 0.10f * sens, stepMin = 1.25f - 0.6f * sens;
    const int codaMax = 26;   // frames: a hiss / burst up to this long, between a vowel and silence, belongs to the word before it
    for (int i = 0; i < (int) runs.size(); ++i)
    {
        const auto& r = runs[(size_t) i];
        if (r.c == 0) continue;
        if (i > 0)
        {
            const int prevC = runs[(size_t) i - 1].c, prevLen = runs[(size_t) i - 1].b - runs[(size_t) i - 1].a;
            const bool beforeSilence = i + 1 >= (int) runs.size() || runs[(size_t) i + 1].c == 0;
            if (prevC == 0) cuts.push_back ({ r.a, 1, 10.0f });
            else if (r.c == 2) { if (! (beforeSilence && r.b - r.a < codaMax)) cuts.push_back ({ r.a, 2, 6.0f }); }
            else if (prevC == 2 && prevLen >= 40) cuts.push_back ({ r.a, 3, 5.0f });   // a vowel after a short consonant stays with it
        }
        if (r.c != 1) continue;
        // dips in the level inside a vowel run: a minimum that the level climbs out of on both sides; its depth is the smaller climb
        for (int f = r.a + 3; f < r.b - 3; ++f)
        {
            const float v = dbs[(size_t) f];
            bool lowest = true;
            for (int k = -4; k <= 4 && lowest; ++k) { const int j = f + k; if (j >= r.a && j < r.b && k != 0 && (dbs[(size_t) j] < v || (dbs[(size_t) j] == v && k < 0))) lowest = false; }
            if (! lowest) continue;
            float lm = v, rm = v;
            for (int j = f - 1; j >= r.a && dbs[(size_t) j] >= v; --j) lm = juce::jmax (lm, dbs[(size_t) j]);
            for (int j = f + 1; j < r.b && dbs[(size_t) j] >= v; ++j) rm = juce::jmax (rm, dbs[(size_t) j]);
            const float prom = juce::jmin (lm, rm) - v;
            if (prom < dip) continue;
            bool real = prom >= 9.5f - 4.0f * sens;   // deep: a consonant between two vowels. Shallower: only if one of its edges is steep (vibrato and swells are smooth)
            if (! real)
                for (int j = juce::jmax (r.a + 2, f - 8); j <= juce::jmin (r.b - 3, f + 8) && ! real; ++j)
                    real = std::abs (dbs[(size_t) j + 2] - dbs[(size_t) j - 2]) >= 7.0f - 3.5f * sens;
            if (! real) continue;
            int at = f;   // the cut goes where the level starts to fall into the dip (the consonant belongs to the vowel after it), not at its bottom
            while (at > r.a + 1 && f - at < 8 && dbs[(size_t) at] < v + 0.5f * (lm - v)) --at;
            cuts.push_back ({ at, 4, 3.0f + juce::jmin (4.0f, (prom - dip) / 3.0f) });
        }
        for (int f = r.a + 6; f < r.b - 6; ++f)   // a jump in brightness: one vowel into another
        {
            float l = 0.0f, rr = 0.0f;
            for (int k = 1; k <= 5; ++k) { l += hfs[(size_t) (f - k)]; rr += hfs[(size_t) (f + k - 1)]; }
            const float jv = std::abs (rr - l) / 5.0f;
            if (jv < jump) continue;
            bool top = true;
            for (int k = -5; k <= 5; ++k)
            {
                if (k == 0 || f + k < r.a + 6 || f + k >= r.b - 6) continue;
                float l2 = 0.0f, r2 = 0.0f;
                for (int q = 1; q <= 5; ++q) { l2 += hfs[(size_t) (f + k - q)]; r2 += hfs[(size_t) (f + k + q - 1)]; }
                if (std::abs (r2 - l2) / 5.0f > jv) top = false;
            }
            if (top) cuts.push_back ({ f, 5, 2.0f + juce::jmin (2.0f, (jv - jump) / jump) });
        }
        // an attack: the level jumps up within 20 ms (a vowel or a burst starting, a re-articulated note), also out of an echo or a tail
        // that never gets quiet enough to count as silence
        for (int f = juce::jmax (r.a + 4, 3); f < juce::jmin (r.b, nf - 3); ++f)   // (the start of the run itself is a cut of its own)
        {
            const float rise = dbs[(size_t) f + 2] - dbs[(size_t) f - 2];
            if (rise < 11.0f - 4.0f * sens) continue;
            bool top = true;
            for (int k = -3; k <= 3 && top; ++k) { const int j = f + k; if (k != 0 && j >= 2 && j < nf - 2 && (dbs[(size_t) j + 2] - dbs[(size_t) j - 2] > rise || (dbs[(size_t) j + 2] - dbs[(size_t) j - 2] == rise && k < 0))) top = false; }
            if (! top) continue;
            const float lo = 11.0f - 4.0f * sens;
            cuts.push_back ({ f - 1, 7, rise < 20.0f ? 3.5f + 2.0f * (rise - lo) / juce::jmax (1.0f, 20.0f - lo) : 6.0f + juce::jmin (3.0f, (rise - 20.0f) / 10.0f) });
        }
        // a note that moves to another note: the pitch before and after (the middle 25 ms left out for the glide) is each steady and they
        // differ by a semitone or more. Octave slips of the tracker are folded away (the pitch is taken modulo an octave)
        {
            auto plateau = [&] (int a, int z, double& mean, double& spread)
            {
                double sx = 0.0, sy = 0.0; int n = 0;
                for (int j = a; j <= z; ++j) if (semi[(size_t) j] < 1.0e3f) { sx += std::cos (0.5235988 * semi[(size_t) j]); sy += std::sin (0.5235988 * semi[(size_t) j]); ++n; }
                if (n < 5) return false;
                mean = std::atan2 (sy, sx) / 0.5235988;
                double w1 = 0.0, w2 = 0.0;   // the two worst deviations: one stray frame is forgiven
                for (int j = a; j <= z; ++j)
                    if (semi[(size_t) j] < 1.0e3f)
                    {
                        double dv = std::fmod (semi[(size_t) j] - mean, 12.0); if (dv > 6.0) dv -= 12.0; if (dv < -6.0) dv += 12.0; dv = std::abs (dv);
                        if (dv > w1) { w2 = w1; w1 = dv; } else if (dv > w2) w2 = dv;
                    }
                spread = w2;
                return true;
            };
            std::vector<float> stepAt ((size_t) nf, 0.0f);
            for (int f = r.a + 9; f < r.b - 9; ++f)
            {
                double ml, sl, mr, sr3;
                if (! plateau (f - 9, f - 3, ml, sl) || ! plateau (f + 3, f + 9, mr, sr3)) continue;
                if (sl > 0.5 || sr3 > 0.5) continue;
                double dv = std::fmod (mr - ml, 12.0); if (dv > 6.0) dv -= 12.0; if (dv < -6.0) dv += 12.0;
                stepAt[(size_t) f] = (float) std::abs (dv);
            }
            for (int f = r.a + 9; f < r.b - 9; ++f)
            {
                const float v = stepAt[(size_t) f];
                if (v < stepMin) continue;
                bool top = true;
                for (int k = -6; k <= 6 && top; ++k) { const int j = f + k; if (j >= r.a + 9 && j < r.b - 9 && k != 0 && (stepAt[(size_t) j] > v || (stepAt[(size_t) j] == v && k < 0))) top = false; }
                if (top) cuts.push_back ({ f, 6, 4.0f + juce::jmin (2.0f, v - stepMin) });
            }
        }
    }
    // thin out: strongest first, no two cuts closer than a syllable unless one of them is a sound out of silence
    {
        const int minSp = (int) std::lround ((120.0 - 50.0 * sens) / 5.0);
        std::stable_sort (cuts.begin(), cuts.end(), [] (const Cut& x, const Cut& y) { return x.strength != y.strength ? x.strength > y.strength : x.frame < y.frame; });
        std::vector<Cut> kept;
        for (const auto& c : cuts)
        {
            const int need = c.strength >= 9.0f ? 5 : minSp;
            bool ok = true;
            for (const auto& k : kept) if (std::abs (k.frame - c.frame) < need) { ok = false; break; }
            if (ok) kept.push_back (c);
        }
        cuts = kept;
        std::sort (cuts.begin(), cuts.end(), [] (const Cut& x, const Cut& y) { return x.frame < y.frame; });
    }
    // where in the samples: first rise out of silence, else the quiet zero crossing nearest the frame centre
    auto quietest = [&] (int centre, int radius)
    {
        int best = juce::jlimit (0, len - 1, centre);
        float bv = 1.0e9f;
        for (int p = juce::jmax (1, centre - radius); p <= juce::jmin (len - 1, centre + radius); ++p)
        {
            const float v = std::abs (m[(size_t) p]) + std::abs (m[(size_t) p] - m[(size_t) p - 1]) * 0.5f + 1.0e-6f * (float) std::abs (p - centre);
            if (v < bv) { bv = v; best = p; }
        }
        return best;
    };
    const float riseAmp = std::pow (10.0f, silDb / 20.0f) * 1.5f;
    const int fine = juce::jmax (8, (int) (0.0015 * sr));
    struct Pos { int p; int kind; float strength; };
    std::vector<Pos> pos;
    for (const auto& c : cuts)
    {
        int p;
        if (c.kind == 1)
        {
            p = c.frame * hop + win / 2;
            for (int q = c.frame * hop; q < c.frame * hop + win + hop; q += fine / 2)
            {
                double s = 0.0;
                for (int k = 0; k < fine && q + k < len; ++k) s += (double) m[(size_t) (q + k)] * m[(size_t) (q + k)];
                if (std::sqrt (s / fine) > riseAmp) { p = q; break; }
            }
            p = quietest (p - (int) (0.003 * sr), (int) (0.002 * sr));
        }
        else if (c.kind == 4) p = quietest (c.frame * hop + win / 2, hop);
        else if (c.kind == 6 || c.kind == 7) p = quietest (c.frame * hop + win / 2, (int) (0.003 * sr));
        else p = quietest (c.frame * hop + win / 2 - (int) (0.002 * sr), (int) (0.002 * sr));
        if (p > (int) (0.02 * sr)) pos.push_back ({ p, c.kind, c.strength });
    }
    std::sort (pos.begin(), pos.end(), [] (const Pos& x, const Pos& y) { return x.p < y.p; });
    const int gap = (int) (0.025 * sr);
    std::vector<Pos> fin;
    for (const auto& q : pos) if (q.p > (fin.empty() ? 0 : fin.back().p) + gap && q.p < len - gap) fin.push_back (q);
    while ((int) fin.size() + 1 > maxSlices)   // too many: drop the weakest cut (of those, the one that leaves the shortest slice)
    {
        size_t k = 0; float bs = 1.0e9f; int bl = 1 << 30;
        for (size_t i = 0; i < fin.size(); ++i)
        {
            const int n = (i + 1 < fin.size() ? fin[i + 1].p : len) - fin[i].p;
            if (fin[i].strength < bs || (fin[i].strength == bs && n < bl)) { bs = fin[i].strength; bl = n; k = i; }
        }
        fin.erase (fin.begin() + (std::ptrdiff_t) k);
    }
    for (const auto& q : fin) { out.push_back (q.p); if (kindsOut != nullptr) kindsOut->push_back (q.kind); }
    return out;
}

inline std::vector<int> detectVocalSlices (const juce::AudioBuffer<float>& b, double sr, float sens, int maxSlices, std::vector<int>* kindsOut = nullptr)
{
    return vocalSlicesFrom (analyseVocalFrames (b, sr), sens, maxSlices, kindsOut);
}

inline std::vector<int> equalSlices (int len, int n)
{
    std::vector<int> out;
    for (int i = 0; i < n; ++i) out.push_back ((int) ((juce::int64) i * len / n));
    return out;
}

// ---- 0.3.217: the Slices screen of the sample editor
// Slices on a beat grid: a cut every `div`-th note (4 = quarter notes, 16 = sixteenths) at `bpm`, from the start of the sample; at most maxSlices.
inline std::vector<int> gridSlices (int len, double rate, double bpm, int div, int maxSlices)
{
    std::vector<int> out;
    if (len < 2 || rate <= 0.0 || bpm < 1.0 || div < 1) return { 0 };
    const double step = 60.0 / bpm * rate * 4.0 / (double) div;
    for (int k = 0; (int) out.size() < maxSlices; ++k)
    {
        const double p = k * step;
        if (p >= (double) len - step * 0.25) break;   // (no sliver at the very end)
        out.push_back ((int) std::lround (p));
    }
    if (out.empty()) out.push_back (0);
    return out;
}

// Drops every cut that lies closer than minFrames after the one kept before it (the first is always kept)
inline void dropShortSlices (std::vector<int>& v, int minFrames)
{
    std::vector<int> out;
    for (int p : v) if (out.empty() || p - out.back() >= minFrames) out.push_back (p);
    v.swap (out);
}

// The slice a read position falls in (-1: none)
inline int sliceAtPos (const std::vector<int>& s, double pos)
{
    if (s.empty() || pos < (double) s.front()) return -1;
    const auto it = std::upper_bound (s.begin(), s.end(), (int) std::floor (pos));
    return (int) (it - s.begin()) - 1;
}

// "Make pattern from the break": a new pattern that plays the slices in the order of the break, one note per slice on the row where it starts
// (at `bpm` with `lpb` rows a beat; the part of a row becomes a note delay EDx of `ticks` ticks). As many rows as the sample lasts (1 .. 512).
// Two slices on one row go on the next track. notesOut: how many notes it wrote.
inline Pattern slicePattern (const Instrument& in, int inst, double bpm, int lpb, int ticks, int numTracks, int* notesOut = nullptr)
{
    const double rate = in.sampleRate > 0.0 ? in.sampleRate : 44100.0;
    const double rowsPerSec = juce::jmax (1.0, bpm) / 60.0 * juce::jmax (1, lpb);
    const int rows = juce::jlimit (1, 512, (int) std::ceil (in.sample.getNumSamples() / rate * rowsPerSec - 0.05));
    const int tk = juce::jmax (1, ticks), nt = juce::jlimit (1, kMaxTracks, numTracks);
    Pattern p (rows);
    int notes = 0;
    for (size_t i = 0; i < in.slices.size(); ++i)
    {
        const double at = in.slices[i] / rate * rowsPerSec;
        int row = (int) std::floor (at + 1.0e-6);
        int dly = (int) std::lround ((at - row) * tk);
        if (dly >= tk) { ++row; dly = 0; }
        if (row >= rows) break;
        int t = 0;
        while (t < nt - 1 && p.at (row, t).note != kNone) ++t;
        auto& c = p.at (row, t);
        if (c.note != kNone) continue;
        c.note = juce::jlimit (0, 119, in.rootNote + (int) i); c.inst = inst;
        if (dly > 0) fxc::setExt (c, 0xD, dly);
        ++notes;
    }
    if (notesOut != nullptr) *notesOut = notes;
    return p;
}

// Slicer window: cuts the sample into slices that play on consecutive keys (root note = slice 1), at their original pitch.
class SliceDialog : public juce::Component
{
public:
    std::function<void()> onChanged;                         // slices changed (redraw the waveform)
    std::function<void()> onToInstruments;                   // every slice becomes its own new instrument
    std::function<void (int base, int count, int rowsPer)> onWrite; // write the slices as notes into the pattern at the cursor

    SliceDialog (Song& s, int inst) : song (s), instrument (inst)
    {
        modeBox.addItem ("Detect hits (transients)", 1);
        modeBox.addItem ("Equal divisions", 2);
        modeBox.setSelectedId (1, juce::dontSendNotification);
        modeBox.onChange = [this] { apply(); };
        addAndMakeVisible (modeBox);
        vocalBtn.setTooltip ("For a voice: cut at vowels and consonants (voiced / unvoiced sounds, dips between syllables, notes that change pitch) instead of at loud hits");
        vocalBtn.onClick = [this] { apply(); };
        addAndMakeVisible (vocalBtn);
        auto setup = [this] (juce::Slider& sl, double lo, double hi, double v, const juce::String& name)
        {
            sl.setSliderStyle (juce::Slider::LinearHorizontal);
            sl.setTextBoxStyle (juce::Slider::TextBoxRight, false, 50, 20);
            sl.setRange (lo, hi, 1); sl.setValue (v, juce::dontSendNotification);
            sl.setTooltip (name);
            sl.onValueChange = [this] { apply(); };
            addAndMakeVisible (sl);
        };
        setup (sens, 0, 100, 55, "How soft a hit may be and still start a slice");
        setup (count, 2, 64, 8, "Number of equal slices");
        setup (rowsPer, 1, 16, 4, "Rows between the slices when they are written into the pattern");
        for (auto* l : { &modeLbl, &sensLbl, &countLbl, &rowsLbl, &infoLbl }) addAndMakeVisible (l);
        modeLbl.setText ("Method:", juce::dontSendNotification);
        sensLbl.setText ("Sensitivity:", juce::dontSendNotification);
        countLbl.setText ("Slices (equal):", juce::dontSendNotification);
        rowsLbl.setText ("Rows per slice:", juce::dontSendNotification);
        infoLbl.setJustificationType (juce::Justification::topLeft);
        writeBtn.onClick = [this]
        {
            const int n = sliceCount();
            if (n > 0 && onWrite) onWrite (rootNote(), n, (int) rowsPer.getValue());
        };
        clearBtn.onClick = [this] { setSlices ({}); updateInfo(); };
        toInstBtn.setTooltip ("Copy every slice into a new sampler instrument of its own (the original stays as it is)");
        toInstBtn.onClick = [this] { if (sliceCount() > 0 && onToInstruments) onToInstruments(); };
        addAndMakeVisible (writeBtn); addAndMakeVisible (clearBtn); addAndMakeVisible (toInstBtn);
        setSize (460, 410);
        if (sliceCount() > 0) updateInfo(); else apply();   // slices that are already there (set by hand, perhaps) are kept until a setting here changes
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        auto row = [&] (juce::Label& l, juce::Component& c)
        {
            auto line = r.removeFromTop (26);
            l.setBounds (line.removeFromLeft (120)); c.setBounds (line);
            r.removeFromTop (6);
        };
        row (modeLbl, modeBox);
        vocalBtn.setBounds (r.removeFromTop (26).withTrimmedLeft (120)); r.removeFromTop (6);
        row (sensLbl, sens); row (countLbl, count); row (rowsLbl, rowsPer);
        auto b2 = r.removeFromBottom (28);
        toInstBtn.setBounds (b2.removeFromLeft (250));
        r.removeFromBottom (6);
        auto b = r.removeFromBottom (28);
        writeBtn.setBounds (b.removeFromLeft (190)); b.removeFromLeft (8); clearBtn.setBounds (b.removeFromLeft (120));
        r.removeFromBottom (6);
        infoLbl.setBounds (r);
    }

    void refreshInfo() { updateInfo(); }   // the slices were edited in the waveform

    // for the tests: switches the vocal mode on at a sensitivity (0..100) and slices as the window would
    void testVocal (double sensPercent)
    {
        modeBox.setSelectedId (1, juce::dontSendNotification);
        vocalBtn.setToggleState (true, juce::dontSendNotification);
        sens.setValue (sensPercent, juce::dontSendNotification);
        apply();
    }

private:
    int rootNote() const
    {
        const juce::ScopedLock sl (song.lock);
        return instrument < (int) song.instruments.size() ? song.instruments[(size_t) instrument].rootNote : 60;
    }
    int sliceCount() const
    {
        const juce::ScopedLock sl (song.lock);
        return instrument < (int) song.instruments.size() ? (int) song.instruments[(size_t) instrument].slices.size() : 0;
    }
    void setSlices (std::vector<int> v)
    {
        {
            const juce::ScopedLock sl (song.lock);
            if (instrument < (int) song.instruments.size()) song.instruments[(size_t) instrument].slices = std::move (v);
        }
        if (onChanged) onChanged();
    }
    void apply()
    {
        std::vector<int> v;
        juce::AudioBuffer<float> copy;   // the vocal analysis is slow: it runs on a copy, outside the song lock, and is kept while the sample stays the same
        double rate = 44100.0; bool vocal = false, analyse = false; juce::int64 key = 0;
        {
            const juce::ScopedLock sl (song.lock);
            if (instrument >= (int) song.instruments.size()) return;
            const auto& in = song.instruments[(size_t) instrument];
            if (in.type != Instrument::Sampler || in.sample.getNumSamples() == 0) { infoLbl.setText ("Select a sample instrument first.", juce::dontSendNotification); return; }
            vocalBtn.setEnabled (modeBox.getSelectedId() == 1);
            vocal = modeBox.getSelectedId() == 1 && vocalBtn.getToggleState();
            if (vocal)
            {
                rate = in.sampleRate;
                key = (juce::int64) in.sample.getNumSamples() * 31 + (juce::int64) rate;
                const int n = in.sample.getNumSamples();
                for (int i = 0; i < 256; ++i) key = key * 1099511628211LL + (juce::int64) std::lround (in.sample.getSample (0, (int) ((juce::int64) i * (n - 1) / 255)) * 1.0e6f);
                if (! vocalFrames.ok || key != vocalKey) { copy = in.sample; analyse = true; }
            }
            else
                v = modeBox.getSelectedId() == 1 ? detectSlices (in.sample, in.sampleRate, (float) sens.getValue() / 100.0f, 64)
                                                 : equalSlices (in.sample.getNumSamples(), (int) count.getValue());
        }
        if (analyse) { vocalFrames = analyseVocalFrames (copy, rate); vocalKey = key; }
        if (vocal) v = vocalSlicesFrom (vocalFrames, (float) sens.getValue() / 100.0f, 64);
        setSlices (std::move (v));
        updateInfo();
    }
    void updateInfo()
    {
        const int n = sliceCount();
        const int base = rootNote();
        infoLbl.setText (n == 0 ? juce::String ("No slices: the sample plays normally, pitched across the keyboard. Double-click in the waveform to add a slice marker by hand.")
                                : (n == 1 ? juce::String ("1 slice on the key ") + noteName (base) : juce::String (n) + " slices on the keys " + noteName (base) + " to " + noteName (base + n - 1))
                                  + ". In slice mode every key plays its slice at the original pitch (the root note is slice 1).\n\n"
                                  "In the waveform: drag a marker by its flag (the label at the top; the line itself cannot be grabbed, so you can select inside a slice freely) to move it, double-click the flag to select the whole slice, double-click elsewhere to add a marker, right-click a flag to remove it.\n\n"
                                  "\"Write to pattern\" puts the slices in order into the current track from the cursor row. \"Every slice to a new instrument\" makes one instrument per slice.",
                        juce::dontSendNotification);
    }

    Song& song;
    int instrument;
    VocalFrames vocalFrames; juce::int64 vocalKey = 0;
    juce::ComboBox modeBox;
    juce::ToggleButton vocalBtn { "Vocals: slice on vowels and consonants" };
    juce::Slider sens, count, rowsPer;
    juce::Label modeLbl, sensLbl, countLbl, rowsLbl, infoLbl;
    juce::TextButton writeBtn { "Write slices to pattern" }, clearBtn { "Clear slices" }, toInstBtn { "Every slice to a new instrument" };
};
}
