#pragma once
#include "Morph.h"

namespace tk
{
// Decks (0.3.267): two arrangements in one song (Song::order = deck A, Song::orderB = deck B) and a crossfader between them. Somewhere between the two ends the bar that plays is
// a pattern made of both with the pattern morph: every cell has a fixed random threshold, so it turns from A into B at one place of the fader and stays B beyond it. The same
// place gives the same pattern, and going back and forth never shakes cells that did not have to change.
//
// The mixes are made ahead of time on the message thread (Engine::prepareDecks, under the song lock); the audio thread only picks one that is ready, at a bar line.
struct DeckMix
{
    Pattern pat { 1 };
    struct Clip { int row = 0, pat = 0; AudioClip clip; };   // the audio clips of both: where they start in the mix, and the pattern they come from
    std::vector<Clip> clips;
    // what it was made of: the two patterns, the place of the fader (0 = A .. 1 = B), and the deck whose tempo it keeps (the one the transition leaves)
    int a = -1, b = -1, home = 0;
    float x = -1.0f;
    bool is (int pa, int pb) const { return a == pa && b == pb; }
    bool is (int pa, int pb, float at, int h) const { return is (pa, pb) && std::abs (x - at) < 1.0e-5f && home == h; }
};

namespace decks
{
// The rows of a mix of two patterns, and the row of one of them that plays at a row of the mix
inline int rowsOf (int ra, int rb, float x, bool inTime)
{
    return juce::jlimit (1, 512, inTime ? juce::jmax (ra, rb) : juce::roundToInt (ra + (rb - ra) * x));
}
inline int sourceRow (int r, int rows, int srcRows, bool inTime)
{
    return inTime ? r % juce::jmax (1, srcRows) : juce::jmin (srcRows - 1, r * srcRows / juce::jmax (1, rows));
}

// A pattern without the tracks whose clip is switched off in it (they are silent, so they bring nothing into a mix)
inline Pattern heard (const Song& s, const Pattern& p)
{
    Pattern c = p;
    for (int t = 0; t < kMaxTracks; ++t)
        if (p.off[(size_t) (t < s.numTracks ? s.leaderOf (t) : t)])
            for (int r = 0; r < c.numRows; ++r) c.at (r, t) = Cell {};
    c.off.reset();
    return c;
}

// home: the deck the transition comes from (0 = A). The song keeps its tempo - the tempo lane and the speed / tempo commands (Fxx) - until the other deck is all there is.
inline void make (DeckMix& m, const Song& s, int ia, int ib, float x, int home)
{
    const auto& src0 = s.patterns[(size_t) ia]; const auto& src1 = s.patterns[(size_t) ib];
    const unsigned seed = (unsigned) s.deckSeed;
    const Pattern ha = src0.off.any() ? heard (s, src0) : Pattern (1), hb = src1.off.any() ? heard (s, src1) : Pattern (1);
    const Pattern& a = src0.off.any() ? ha : src0; const Pattern& b = src1.off.any() ? hb : src1;
    const int rows = rowsOf (a.numRows, b.numRows, x, s.deckInTime);
    const bool inTime = s.deckInTime && a.numRows != b.numRows;
    if (inTime)
    {
        m.pat = Pattern (rows);
        for (int r = 0; r < rows; ++r)
            for (int t = 0; t < kMaxTracks; ++t)
                m.pat.at (r, t) = morphThreshold (seed, r, t) < x ? b.at (r % b.numRows, t) : a.at (r % a.numRows, t);
        m.pat.name = juce::String (juce::roundToInt (x * 100.0f)) + "% " + a.name + " > " + b.name;
    }
    else m.pat = morphPatterns (a, b, x, seed);
    auto& out = m.pat;

    // the speed and tempo commands of the deck it comes from stay, the ones of the other wait
    const Pattern& keep = home == 0 ? a : b;
    for (int r = 0; r < rows; ++r)
    {
        for (int t = 0; t < s.numTracks; ++t)
            if (auto& c = out.at (r, t); c.fx == 'F' && (morphThreshold (seed, r, t) < x ? 1 : 0) != home) { c.fx = 0; c.fxVal = 0; }
        const int kr = sourceRow (r, rows, keep.numRows, inTime);
        if (! inTime && r > 0 && kr == sourceRow (r - 1, rows, keep.numRows, false)) continue;   // (stretched: once)
        for (int t = 0; t < s.numTracks; ++t)
        {
            const auto& k = keep.at (kr, t);
            if (k.fx != 'F' || out.at (r, t).fx == 'F') continue;
            int to = t;
            for (int u = 0; u < s.numTracks && out.at (r, to).fx != 0; ++u) if (out.at (r, u).fx == 0) to = u;
            out.at (r, to).fx = 'F'; out.at (r, to).fxVal = k.fxVal;
        }
    }

    // Automation: the lanes of the deck that has the upper hand (as in morphPatterns), on the rows of the mix; the tempo lane is the one of `home`
    out.lanes.clear();
    const auto lanesOf = [&] (const Pattern& p, bool tempo)
    {
        for (const auto& l : p.lanes)
        {
            if ((l.track == -1 && l.param == kTempoParam) != tempo) continue;
            AutoLane n = l;
            if (inTime)
            {
                n.points.clear();
                for (int at = 0; at < rows; at += p.numRows)
                    for (auto pt : l.points) { pt.row += (float) at; if (pt.row <= (float) rows) n.points.push_back (pt); }
            }
            else if (rows != p.numRows) for (auto& pt : n.points) pt.row *= (float) rows / (float) p.numRows;
            out.lanes.push_back (std::move (n));
        }
    };
    const Pattern& lead = x < 0.5f ? a : b;
    lanesOf (lead, false);
    lanesOf (keep, true);
    out.chords = lead.chords;
    if (rows != lead.numRows)
    {
        std::vector<ChordMark> all;
        if (inTime) { for (int at = 0; at < rows; at += lead.numRows) for (auto c : lead.chords) { c.row += at; if (c.row < rows) all.push_back (c); } }
        else for (auto c : lead.chords) { c.row = c.row * rows / lead.numRows; all.push_back (c); }
        out.chords = std::move (all);
    }

    // The audio clips turn over like the cells they start in
    m.clips.clear();
    for (int d = 0; d < 2; ++d)
    {
        const Pattern& p = d == 0 ? src0 : src1;
        for (const auto& k : p.clips)
        {
            if (k.track < 0 || k.track >= s.numTracks || k.row < 0 || k.row >= p.numRows || p.off[(size_t) s.leaderOf (k.track)]) continue;
            for (int at = 0; at < (inTime ? rows : 1); at += p.numRows)
            {
                const int r = inTime ? k.row + at : (k.row * rows + p.numRows - 1) / p.numRows;
                if (r < rows && (morphThreshold (seed, r, k.track) < x ? 1 : 0) == d) m.clips.push_back ({ r, d == 0 ? ia : ib, k });
            }
        }
    }
    m.a = ia; m.b = ib; m.x = x; m.home = home;
}
} // namespace decks
}
