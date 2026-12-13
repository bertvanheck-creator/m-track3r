#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace tk
{
// Note effects of one track. They are applied by the Engine while the song plays (the pattern itself is not touched), until "Bake into the
// pattern" writes the result into the cells. Everything here is plain arithmetic, so the same functions serve the Engine, the dialog and the tests.
//   chord stack   one note becomes a chord (octave, power chord, major, minor, 7ths ...)
//   strum         the notes of that chord start one after the other (up, down, alternating, random)
//   arpeggiator   the chord is played one note at a time, over as many octaves as wanted, for as long as the note is held
//   note repeat   the note (or chord) is hit again and again at a rate per row while it is held
//   ratchet       the note is hit 2..8 times inside its own row
//   Euclid gate   notes only sound on the rows of a Euclidean rhythm (K hits spread over N rows, rotated)
//   loop length   polyrhythm: this track repeats its first rows (3 against 4 ...)
struct NoteFx
{
    bool on = false;     // master switch of chord stack / strum / arpeggiator / repeat / ratchet
    int stack = 0;       // index into nfxStacks() (0 = off)
    int strum = 0;       // spread between two notes of the chord in 1/32 row (0 = all at once)
    int strumDir = 0;    // 0 up, 1 down, 2 alternate, 3 random
    int arp = 0;         // 0 off, 1 up, 2 down, 3 up and down, 4 random
    int arpRate = 4;     // arpeggio notes per row
    int arpOct = 1;      // octaves the arpeggio climbs
    int gate = 80;       // % of a step that an arpeggiated / repeated / ratcheted note sounds
    int repeat = 0;      // note repeat: hits per row (0 = off)
    int ratchet = 0;     // 2..8 hits inside the row of every note (0 = off)
    int decay = 0;       // velocity change per repeat / ratchet hit in % (negative = fades out)
    int euclidK = 0, euclidN = 0, euclidRot = 0;   // Euclid gate: K hits in N rows (N 0 or 1 = off), shifted by Rot
    int loopRows = 0;    // 0 = the whole pattern; else the track repeats its first loopRows rows (every pattern starts it again)

    bool noteFxActive() const { return on && (stack > 0 || strum > 0 || arp > 0 || repeat > 0 || ratchet >= 2); }
    bool euclidActive() const { return euclidN > 1; }
    bool isDefault() const { return ! on && euclidN <= 1 && loopRows <= 0; }
};

struct NfxStack { const char* name; std::vector<int> iv; };
inline const std::vector<NfxStack>& nfxStacks()
{
    static const std::vector<NfxStack> v = {
        { "Off", {} }, { "Octave up", { 12 } }, { "Octave down + up", { -12, 12 } }, { "Fifth", { 7 } }, { "Power chord", { 7, 12 } },
        { "Major", { 4, 7 } }, { "Minor", { 3, 7 } }, { "Sus 2", { 2, 7 } }, { "Sus 4", { 5, 7 } }, { "Major 7", { 4, 7, 11 } },
        { "Minor 7", { 3, 7, 10 } }, { "Dominant 7", { 4, 7, 10 } }, { "Major 9", { 4, 7, 11, 14 } }, { "Minor 9", { 3, 7, 10, 14 } },
        { "Add 9", { 4, 7, 14 } }, { "Major 6", { 4, 7, 9 } }, { "Diminished", { 3, 6 } }, { "Augmented", { 4, 8 } } };
    return v;
}

struct NfxEvent { double at = 0.0; double len = 0.0; int note = 0; float vol = 1.0f; };   // at / len in rows after the note started (len 0: until released)

inline unsigned nfxHash (unsigned a, unsigned b)
{
    unsigned x = a * 2654435761u ^ (b + 0x9e3779b9u + (a << 6) + (a >> 2));
    x ^= x >> 15; x *= 2246822519u; x ^= x >> 13; x *= 3266489917u; x ^= x >> 16;
    return x;
}

// The notes of one chord stack, lowest first (the root is always in it; notes outside 0..127 are left out)
inline std::vector<int> nfxChord (const NoteFx& f, int note)
{
    std::vector<int> v { note };
    if (f.on && f.stack > 0 && f.stack < (int) nfxStacks().size())
        for (int iv : nfxStacks()[(size_t) f.stack].iv) if (note + iv >= 0 && note + iv <= 127) v.push_back (note + iv);
    std::sort (v.begin(), v.end());
    return v;
}

// the note of arpeggio step k: the chord (lowest first) over arpOct octaves, walked up / down / up and down / at random
inline int nfxArpNote (const NoteFx& f, const std::vector<int>& chord, int k, unsigned seed)
{
    const int n = (int) chord.size(), oct = std::max (1, std::min (4, f.arpOct)), total = std::max (1, n * oct);
    int i = 0;
    switch (f.arp)
    {
        case 2:  i = total - 1 - (k % total); break;
        case 3:  { const int per = std::max (1, 2 * (total - 1)); const int m = k % per; i = m < total ? m : per - m; break; }
        case 4:  i = (int) (nfxHash (seed, (unsigned) k) % (unsigned) total); break;
        default: i = k % total; break;
    }
    return std::min (127, chord[(size_t) (i % n)] + 12 * (i / n));
}

// Every event of one note whose start lies in [from, to) rows after the note began. Call it row after row with consecutive windows
// (from = 0, 1, 2 ...): each event comes out exactly once. vol is 0..1.
inline void nfxEvents (const NoteFx& f, int note, float vol, double from, double to, unsigned seed, std::vector<NfxEvent>& out)
{
    if (! f.noteFxActive())   // (not switched on: the note alone)
    {
        if (from <= 1.0e-9 && to > 1.0e-9) out.push_back ({ 0.0, 0.0, note, vol });
        return;
    }
    const auto chord = nfxChord (f, note);
    const int n = (int) chord.size();
    const double sp = f.strum > 0 ? (double) f.strum / 32.0 : 0.0;
    const double gate = (double) std::max (5, std::min (100, f.gate)) / 100.0;
    const bool arp = f.arp > 0;
    double step = 0.0;
    int maxK = 1;
    if (arp)               { step = 1.0 / (double) std::max (1, std::min (32, f.arpRate)); maxK = 1 << 30; }
    else if (f.repeat > 0) { step = 1.0 / (double) std::max (1, std::min (32, f.repeat)); maxK = 1 << 30; }
    else if (f.ratchet >= 2) { const int r = std::min (8, f.ratchet); step = 1.0 / (double) r; maxK = r; }
    const double span = arp ? 0.0 : sp * (double) (n - 1);
    int kLo = 0, kHi = maxK;
    if (step > 0.0)
    {
        kLo = std::max (0, (int) std::floor ((from - span) / step) - 1);
        kHi = (int) std::min ((double) maxK, std::ceil (to / step) + 1.0);
    }
    const double eps = 1.0e-9;
    for (int k = kLo; k < kHi; ++k)
    {
        const double t0 = step > 0.0 ? (double) k * step : 0.0;
        const float v = std::max (0.02f, std::min (1.0f, vol * (float) std::pow (1.0 + (double) f.decay / 100.0, (double) k)));
        const double len = step > 0.0 ? step * gate : 0.0;
        if (arp)
        {
            if (t0 >= from - eps && t0 < to - eps) out.push_back ({ t0, len, nfxArpNote (f, chord, k, seed), v });
            continue;
        }
        std::vector<int> order ((size_t) n);
        for (int j = 0; j < n; ++j) order[(size_t) j] = j;
        const int dir = f.strumDir;
        if (dir == 1 || (dir == 2 && (k % 2) == 1)) std::reverse (order.begin(), order.end());
        else if (dir == 3) std::sort (order.begin(), order.end(), [&] (int a, int b) { return nfxHash (seed + (unsigned) k * 7919u, (unsigned) a) < nfxHash (seed + (unsigned) k * 7919u, (unsigned) b); });
        for (int j = 0; j < n; ++j)
        {
            const double at = t0 + (double) j * sp;
            if (at >= from - eps && at < to - eps) out.push_back ({ at, len, chord[(size_t) order[(size_t) j]], v });
        }
    }
}

// How long (rows) a note can still produce events: a huge number when it goes on for as long as the note is held
inline double nfxSpan (const NoteFx& f)
{
    if (f.arp > 0 || f.repeat > 0) return 1.0e9;
    const double sp = f.strum > 0 ? (double) f.strum / 32.0 : 0.0;
    const int extra = f.stack > 0 && f.stack < (int) nfxStacks().size() ? (int) nfxStacks()[(size_t) f.stack].iv.size() : 0;
    return (f.ratchet >= 2 ? 1.0 : 0.0) + sp * (double) extra;
}

// Euclidean rhythm: does step pos (of N, shifted by rot) get a hit when K hits are spread as evenly as possible?
inline bool euclidHit (int K, int N, int rot, int pos)
{
    if (N <= 1) return true;
    K = std::max (0, std::min (N, K));
    const int i = (((pos - rot) % N) + N) % N;
    return (i * K) % N < K;
}
inline std::vector<bool> euclidPattern (int K, int N, int rot)
{
    std::vector<bool> v;
    for (int i = 0; i < std::max (0, N); ++i) v.push_back (euclidHit (K, N, rot, i));
    return v;
}
}
