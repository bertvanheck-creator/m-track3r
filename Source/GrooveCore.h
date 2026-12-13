#pragma once
#include "Song.h"
#include "FxCmd.h"
#include "Slicer.h"

// The groove pool (0.3.221): the feel of a part (how late or early every sixteenth comes and how loud it is) taken from a break, a pattern or a
// built-in swing, and laid over other tracks. Live: the engine starts the notes of a track that has the groove a little later and plays them a
// little softer, while they stay on the grid in the pattern. Bake: the same written into the pattern as note delays (EDx) and volumes.
namespace tk
{
namespace groove
{
// The grooves that come with the program
inline std::vector<GrooveDef> builtIns()
{
    std::vector<GrooveDef> v;
    const std::vector<float> acc { 1.0f, 0.5f, 0.75f, 0.5f, 0.9f, 0.5f, 0.75f, 0.5f, 1.0f, 0.5f, 0.75f, 0.5f, 0.9f, 0.5f, 0.75f, 0.55f };
    // swing: of every pair of sixteenths the second comes later; at 66 % the pair is split 2 : 1, a triplet
    auto swing = [] (float pct) { std::vector<float> s (16, 0.0f); for (int k = 1; k < 16; k += 2) s[(size_t) k] = juce::jlimit (0.0f, 0.5f, pct / 50.0f - 1.0f); return s; };
    v.push_back ({ "Straight (accents only)", "built in", std::vector<float> (16, 0.0f), acc });
    v.push_back ({ "Swing 54 %", "built in", swing (54.0f), acc });
    v.push_back ({ "Swing 58 %", "built in", swing (58.0f), acc });
    v.push_back ({ "Swing 62 %", "built in", swing (62.0f), acc });
    v.push_back ({ "Swing 66 % (triplet feel)", "built in", swing (66.6667f), acc });
    auto lazy = swing (60.0f);
    lazy[4] = lazy[12] = 0.12f;   // the backbeats a little behind
    v.push_back ({ "Lazy hip-hop", "built in", lazy, { 1.0f, 0.4f, 0.7f, 0.45f, 1.0f, 0.4f, 0.65f, 0.5f, 0.95f, 0.4f, 0.7f, 0.45f, 1.0f, 0.4f, 0.65f, 0.55f } });
    std::vector<float> push (16, 0.0f);
    for (int k = 2; k < 16; k += 4) push[(size_t) k] = -0.08f;   // the off-beat hats ahead of the beat
    v.push_back ({ "Pushed house hats", "built in", push, { 0.9f, 0.45f, 1.0f, 0.45f, 0.85f, 0.45f, 1.0f, 0.5f, 0.9f, 0.45f, 1.0f, 0.45f, 0.85f, 0.45f, 1.0f, 0.55f } });
    v.push_back ({ "Human drummer", "built in",
                   { 0.0f, 0.06f, -0.03f, 0.08f, 0.02f, 0.07f, -0.04f, 0.1f, 0.0f, 0.05f, -0.02f, 0.09f, 0.03f, 0.08f, -0.05f, 0.12f },
                   { 1.0f, 0.4f, 0.72f, 0.42f, 0.96f, 0.36f, 0.66f, 0.46f, 1.0f, 0.38f, 0.7f, 0.43f, 0.92f, 0.34f, 0.62f, 0.52f } });
    return v;
}

// The groove at a row: the shift in sixteenths (a row between two sixteenths, with more than 4 rows a beat, takes a share of both) and the accent
// (1 for a row between two sixteenths). False: an empty groove.
inline bool at (const GrooveDef& g, int lpb, int row, double& shift16, float& accent)
{
    const int n = g.steps();
    if (n == 0 || lpb < 1 || (int) g.accent.size() != n) return false;
    const double pos = row * 4.0 / lpb;
    const int k = (int) std::floor (pos + 1.0e-9);
    const double f = pos - k;
    auto idx = [n] (int i) { return (size_t) (((i % n) + n) % n); };
    shift16 = g.shift[idx (k)] * (1.0 - f) + g.shift[idx (k + 1)] * f;
    accent = f < 1.0e-6 ? g.accent[idx (k)] : 1.0f;
    return true;
}

// The earliest step of a groove (0 when none is early). Live, the engine can only start a note later: the whole groove is moved by this much,
// so its earliest step falls on the grid.
inline float earliest (const GrooveDef& g) { float m = 0.0f; for (float x : g.shift) m = juce::jmin (m, x); return m; }

// The live groove of one row of a track (for the engine): how much later the note starts, in sixteenths (never negative), and what its volume is
// multiplied by. False: no groove plays on this track.
inline bool liveAt (const Song& s, int leader, int row, double& late16, float& volMul)
{
    if (! s.grooveLive || s.grooveSel < 0 || s.grooveSel >= (int) s.grooves.size() || leader < 0 || leader >= kMaxTracks || ! s.tracks[leader].grooveOn) return false;
    const auto& g = s.grooves[(size_t) s.grooveSel];
    double sh = 0.0; float ac = 1.0f;
    if (! at (g, s.lpb, row, sh, ac)) return false;
    late16 = juce::jmax (0.0, (sh - earliest (g)) * s.grooveAmount * s.grooveTiming);
    volMul = juce::jlimit (0.0f, 1.0f, 1.0f - s.grooveAmount * s.grooveAccent * (1.0f - ac));
    return true;
}

// Steps without a hit get the shift 0 and the average accent; the loudest step is 1.
inline void finish (std::vector<double>& sum, std::vector<int>& cnt, std::vector<float>& loud, GrooveDef& out)
{
    const int n = (int) sum.size();
    float mean = 0.0f; int hit = 0;
    for (int i = 0; i < n; ++i) if (cnt[(size_t) i] > 0) { mean += loud[(size_t) i]; ++hit; }
    mean = hit > 0 ? mean / (float) hit : 1.0f;
    out.shift.assign ((size_t) n, 0.0f);
    out.accent.assign ((size_t) n, mean);
    float mx = 0.0f;
    for (int i = 0; i < n; ++i)
        if (cnt[(size_t) i] > 0)
        {
            out.shift[(size_t) i] = juce::jlimit (-0.5f, 0.5f, (float) (sum[(size_t) i] / cnt[(size_t) i]));
            out.accent[(size_t) i] = loud[(size_t) i];
        }
    for (float a : out.accent) mx = juce::jmax (mx, a);
    if (mx > 0.0f) for (auto& a : out.accent) a = juce::jlimit (0.05f, 1.0f, a / mx);
}

// From notes: the note starts of tracks t0..t1, rows r0..r1 of a pattern (the row and its EDx delay). Each lands on its nearest sixteenth; how far
// it is from it is the shift, its volume the accent. 16 steps, or 32 when the part is two bars or longer.
inline bool fromPattern (const Pattern& p, int lpb, int ticks, int r0, int r1, int t0, int t1, GrooveDef& out, juce::String& why)
{
    const double rp16 = lpb / 4.0;   // rows a sixteenth
    if (lpb < 4) { why = "the song needs at least 4 rows a beat"; return false; }
    r0 = juce::jlimit (0, p.numRows - 1, r0); r1 = juce::jlimit (r0, p.numRows - 1, r1);
    const int len16 = (int) std::lround ((r1 - r0 + 1) / rp16);
    const int n = len16 >= 32 ? 32 : 16;
    std::vector<double> sum ((size_t) n, 0.0); std::vector<int> cnt ((size_t) n, 0); std::vector<float> loud ((size_t) n, 0.0f);
    int notes = 0;
    for (int r = r0; r <= r1; ++r)
        for (int t = juce::jmax (0, t0); t <= t1 && t < kMaxTracks; ++t)
        {
            const auto& c = p.at (r, t);
            if (c.note < 0) continue;
            int d = 0;
            fxc::delayOf (c, d);
            const double pos = ((r - r0) + (double) d / juce::jmax (1, ticks)) / rp16;
            const int k = (int) std::lround (pos);
            const size_t i = (size_t) (((k % n) + n) % n);
            sum[i] += pos - k; ++cnt[i];
            loud[i] = juce::jmax (loud[i], c.vol >= 0 ? juce::jmin (c.vol, 128) / 128.0f : 1.0f);
            ++notes;
        }
    if (notes == 0) { why = "there are no notes there"; return false; }
    finish (sum, cnt, loud, out);
    out.source = "from a pattern";
    return true;
}

// From audio: the hits of a sampler instrument (a drum loop) at its own tempo (the BPM of the sample, else the song's). The first sixteenth is
// taken as the grid: the shift of step 1 is 0.
inline bool fromSample (const Instrument& in, double songBpm, GrooveDef& out, juce::String& why)
{
    if (in.type != Instrument::Sampler || in.sample.getNumSamples() < 1000) { why = "the instrument has no sample"; return false; }
    const double sr = in.sampleRate > 0.0 ? in.sampleRate : 44100.0;
    const double bpm = in.sampleBpm >= 20.0f ? in.sampleBpm : songBpm;
    const double len16 = 60.0 / juce::jmax (20.0, bpm) / 4.0 * sr;
    const int steps = (int) std::lround (in.sample.getNumSamples() / len16);
    if (steps < 4) { why = "the sample is shorter than a beat at " + juce::String (bpm, 1) + " BPM"; return false; }
    const int n = steps >= 32 ? 32 : 16;
    const auto hits = detectSlices (in.sample, sr, 0.5f, 256, 0.04);
    std::vector<double> sum ((size_t) n, 0.0); std::vector<int> cnt ((size_t) n, 0); std::vector<float> loud ((size_t) n, 0.0f);
    const int look = (int) (0.02 * sr);
    int used = 0;
    for (int h : hits)
    {
        float pk = 0.0f;
        for (int c = 0; c < in.sample.getNumChannels(); ++c) pk = juce::jmax (pk, in.sample.getMagnitude (c, h, juce::jmin (look, in.sample.getNumSamples() - h)));
        if (pk < 0.02f) continue;
        const double pos = h / len16;
        const int k = (int) std::lround (pos);
        const size_t i = (size_t) (((k % n) + n) % n);
        sum[i] += pos - k; ++cnt[i];
        loud[i] = juce::jmax (loud[i], pk);
        ++used;
    }
    if (used < 2) { why = "no drum hits were found in the sample"; return false; }
    if (cnt[0] > 0) { const double s0 = sum[0] / cnt[0]; for (int i = 0; i < n; ++i) if (cnt[(size_t) i] > 0) sum[(size_t) i] -= s0 * cnt[(size_t) i]; }
    finish (sum, cnt, loud, out);
    out.source = "from audio";
    return true;
}

// Bake: the groove written into the notes of a pattern, on the tracks that have it switched on (with the amounts of the song).
// The shift goes into the note delay (EDx; a note that has to come earlier moves to the row before when that cell is empty), the accent into the volume.
// A note with another effect command keeps its time (it is counted as skipped).
struct BakeResult { int moved = 0, accented = 0, skipped = 0; };
inline BakeResult bake (Pattern& p, const Song& s, const GrooveDef& g)
{
    BakeResult res;
    const int ticks = juce::jmax (1, s.ticks), maxD = juce::jmin (15, ticks - 1);
    const double rp16 = s.lpb / 4.0;
    auto empty = [] (const Cell& c) { return c.note == kNone && c.inst < 0 && c.vol < 0 && c.fx == 0; };
    for (int ld = 0; ld < s.numTracks; ++ld)
    {
        if (s.tracks[ld].joined || ! s.tracks[ld].grooveOn) continue;
        const int cols = s.columnsOf (ld);
        for (int t = ld; t < ld + cols; ++t)
            for (int r = 0; r < p.numRows; ++r)
            {
                Cell* c = &p.at (r, t);
                if (c->note < 0) continue;
                double sh = 0.0; float ac = 1.0f;
                if (! at (g, s.lpb, r, sh, ac)) continue;
                const double dt = sh * s.grooveAmount * s.grooveTiming * rp16 * ticks;   // in ticks
                int d0 = 0;
                const bool hasDelay = fxc::delayOf (*c, d0);
                if (std::abs (dt) >= 0.5)
                {
                    const double tot = d0 + dt;
                    if (c->fx != 0 && ! hasDelay) ++res.skipped;
                    else if (tot >= 0.0) { fxc::setDelay (*c, juce::jlimit (0, maxD, (int) std::lround (tot))); ++res.moved; }
                    else if (r > 0 && empty (p.at (r - 1, t)))
                    {
                        Cell m = *c;
                        fxc::setDelay (m, juce::jlimit (0, maxD, (int) std::lround (ticks + tot)));
                        p.at (r - 1, t) = m;
                        *c = Cell {};
                        c = &p.at (r - 1, t);
                        ++res.moved;
                    }
                    else ++res.skipped;
                }
                const float mul = 1.0f - s.grooveAmount * s.grooveAccent * (1.0f - ac);
                if (mul < 0.995f)
                {
                    const int base = c->vol >= 0 ? juce::jmin (c->vol, 128) : 128;
                    c->vol = juce::jlimit (1, 128, (int) std::lround (base * mul));
                    ++res.accented;
                }
            }
    }
    return res;
}
} // namespace groove
} // namespace tk
