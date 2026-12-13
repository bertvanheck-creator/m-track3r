#pragma once
#include "Song.h"
#include "FxCmd.h"

// Fix the rhythm of a melody (0.3.147; it replaces the old "Quantize" commands).
//
// Quantising puts every note on a grid you choose, and a sloppy take comes out sloppy in another way. This looks at the notes first:
//   1. It finds the grid the melody was meant to be on: the coarsest subdivision of the beat (quarter, 8th, triplet, 16th ...) that most
//      of the notes are already close to. Every track of the selection is judged together, so the whole passage gets one grid.
//   2. It finds a shift: a take that is played a little late (or early) all through lands on the grid as a whole, instead of every note
//      being pulled to the nearest step on its own.
//   3. Every note start goes to its grid step (in time order, a note never lands on or before the one in front of it).
//   4. Every note length is rounded to the grid (half steps allowed) as well, so the same kind of note gets the same length: a note that was
//      held about a beat is exactly a beat. A note that ran into the next one (no "===") stays joined to it; a note that had a stop keeps a stop, on the grid.
// Only the note cells and their "===" move. Volume, instrument and effect commands travel with their note; a delay (EDx) is part of the
// time of a note and is gone afterwards. Nothing else in the pattern is touched.
namespace tk
{
namespace rf
{
struct Result
{
    int notes = 0;          // notes looked at
    int grid = 0;           // rows of the grid that was used (0 = nothing to do)
    int shift = 0;          // the steady timing error that was corrected, in rows (positive = the take was late)
    int moved = 0;          // notes whose start changed
    int resized = 0;        // notes whose end (note-off) changed
    int dropped = 0;        // notes that did not fit (left where they were)
    bool changed() const { return moved + resized > 0; }
};

// The beat subdivisions that can be asked for: n steps per beat (1 quarter, 2 eighths, 3 triplets, 4 sixteenths, 6 sixteenth triplets, 8 thirty-seconds)
inline juce::StringArray subdivisionNames() { return { "Automatic", "Quarter notes (1 per beat)", "Eighth notes (2 per beat)", "Triplets (3 per beat)", "Sixteenth notes (4 per beat)", "Sixteenth triplets (6 per beat)" }; }
inline int subdivisionOf (int id) { static const int n[] = { 0, 1, 2, 3, 4, 6 }; return n[juce::jlimit (0, 5, id)]; }

inline juce::String gridName (int rows, int lpb)
{
    lpb = juce::jmax (1, lpb);
    if (rows >= 1 && lpb % rows == 0)
    {
        switch (lpb / rows)
        {
            case 1: return "quarter notes (the beat)";
            case 2: return "eighth notes";
            case 3: return "triplets";
            case 4: return "sixteenth notes";
            case 6: return "sixteenth triplets";
            case 8: return "thirty-second notes";
            default: break;
        }
    }
    return juce::String (rows) + (rows == 1 ? " row" : " rows");
}

struct Note { int track, row; double pos; Cell cell; bool hasOff; int offRow; Cell offCell; int endRow; };

// The start of a note in rows: its row plus the delay (EDx) as a part of the row.
inline double exactPos (const Cell& c, int row, int ticks)
{
    int d = 0;
    if (fxc::delayOf (c, d) && ticks > 0) return (double) row + (double) juce::jmin (d, ticks - 1) / (double) ticks;
    return (double) row;
}

inline std::vector<Note> collect (const Pattern& p, int r0, int r1, int t0, int t1, int ticks)
{
    std::vector<Note> v;
    const int n = p.numRows;
    r0 = juce::jmax (0, r0); r1 = juce::jmin (n - 1, r1);
    for (int t = t0; t <= t1 && t < kMaxTracks; ++t)
        for (int r = r0; r <= r1; ++r)
        {
            const Cell& c = p.at (r, t);
            if (c.note < 0) continue;
            Note nt {};
            nt.track = t; nt.row = r; nt.pos = exactPos (c, r, ticks); nt.cell = c; nt.hasOff = false; nt.offRow = -1;
            int e = r + 1;
            while (e < n && p.at (e, t).note == kNone) ++e;
            if (e < n && p.at (e, t).note == kNoteOff) { nt.hasOff = true; nt.offRow = e; nt.offCell = p.at (e, t); }
            nt.endRow = e;                    // the row where the next note or the stop is (the end of the pattern when there is none)
            v.push_back (nt);
        }
    return v;
}

// How far a start is from the grid { k * g } after it has been moved back by `shift` rows (a take that was played that much late)
inline double distanceTo (double pos, int g, int shift)
{
    const double x = pos - (double) shift;
    return std::abs (x - std::floor (x / (double) g + 0.5) * (double) g);
}

// Which grid (rows) and which shift. want = 0 automatic, otherwise the number of steps per beat that was asked for.
inline bool choose (const std::vector<Note>& notes, int lpb, int want, int& gridOut, int& shiftOut)
{
    lpb = juce::jmax (1, lpb);
    std::vector<int> cand;
    if (want > 0) { if (lpb % want != 0) return false; cand.push_back (lpb / want); }
    else
    {
        for (int n : { 1, 2, 3, 4, 6, 8 }) if (lpb % n == 0) { const int g = lpb / n; if (std::find (cand.begin(), cand.end(), g) == cand.end()) cand.push_back (g); }
        if (std::find (cand.begin(), cand.end(), 1) == cand.end()) cand.push_back (1);
        std::sort (cand.begin(), cand.end(), [] (int a, int b) { return a > b; });   // the coarsest first
    }
    for (int g : cand)
    {
        // the shift: 0 unless another one is clearly better (a take that is late all through)
        // (only a small one: up to a quarter of a step, at least one row, early or late)
        double best = 1e9, at0 = 0.0; int bestO = 0;
        const int maxShift = juce::jmax (1, g / 4);
        for (int o = -maxShift; o <= maxShift; ++o)
        {
            double e = 0.0; for (auto& n : notes) e += distanceTo (n.pos, g, o);
            e /= (double) notes.size();
            if (o == 0) at0 = e;
            if (e < best) { best = e; bestO = o; }
        }
        const int o = (bestO != 0 && best < 0.6 * at0) ? bestO : 0;
        if (want > 0) { gridOut = g; shiftOut = o; return true; }
        const double tol = 0.25 * g + 0.25;
        int close = 0;
        for (auto& n : notes) if (distanceTo (n.pos, g, o) <= tol + 1e-6) ++close;
        if ((double) close >= 0.8 * (double) notes.size()) { gridOut = g; shiftOut = o; return true; }
    }
    gridOut = 1; shiftOut = 0;
    return true;
}

// Fixes the notes of rows r0..r1 and tracks t0..t1. want: see choose(). Returns what was done (changed() false = nothing to do; p is then unchanged).
inline Result fix (Pattern& p, int lpb, int ticks, int r0, int r1, int t0, int t1, int want)
{
    Result res;
    const int n = p.numRows;
    auto notes = collect (p, r0, r1, t0, t1, ticks);
    res.notes = (int) notes.size();
    if (notes.size() < 2) return res;
    int g = 1, o = 0;
    if (! choose (notes, lpb, want, g, o)) return res;
    res.grid = g; res.shift = o;
    r0 = juce::jmax (0, r0); r1 = juce::jmin (n - 1, r1);

    struct Plan { int slot = -1, endSlot = -1; bool off = false; };
    std::vector<Plan> plan (notes.size());
    // per track, in time order (collect() walks track by track, row by row)
    for (size_t i = 0; i < notes.size();)
    {
        size_t j = i; while (j < notes.size() && notes[j].track == notes[i].track) ++j;
        int prevSlot = -1;
        for (size_t k = i; k < j; ++k)
        {
            auto& nt = notes[k];
            int slot = (int) std::floor ((nt.pos - o) / (double) g + 0.5) * g;
            if (k + 1 < j && prevSlot < slot - g)                           // the next note wants this step as well: this one takes the step before
            {
                const int nextWants = (int) std::floor ((notes[k + 1].pos - o) / (double) g + 0.5) * g;
                if (nextWants == slot) slot -= g;
            }
            if (prevSlot >= 0 && slot <= prevSlot) slot = prevSlot + g;      // never on or before the note in front of it
            if (slot < r0 || slot > r1) slot = nt.row;
            if (prevSlot >= 0 && slot <= prevSlot) { plan[k].slot = -1; ++res.dropped; continue; }
            plan[k].slot = slot; prevSlot = slot;
        }
        // lengths: the end goes to the grid (half steps allowed); at least a half step; never past the next note
        for (size_t k = i; k < j; ++k)
        {
            if (plan[k].slot < 0) continue;
            auto& nt = notes[k];
            size_t nx = k + 1; while (nx < j && plan[nx].slot < 0) ++nx;
            const int nextSlot = nx < j ? plan[nx].slot : n;
            if (! nt.hasOff) { plan[k].off = false; continue; }          // it runs into the next note (or the end): it stays like that
            const int ge = g >= 2 ? g / 2 : 1;                           // ends may sit on the half steps: a short note stays short
            int es = (int) std::floor (((double) nt.offRow - o) / (double) ge + 0.5) * ge;
            es = juce::jmax (es, plan[k].slot + ge);
            if (es >= nextSlot || es >= n) { plan[k].off = false; plan[k].endSlot = nextSlot; }   // the next note cuts it: no stop needed
            else { plan[k].off = true; plan[k].endSlot = es; }
        }
        i = j;
    }
    // what changes?
    for (size_t k = 0; k < notes.size(); ++k)
    {
        if (plan[k].slot < 0) continue;
        auto& nt = notes[k];
        if (plan[k].slot != nt.row || nt.pos != (double) nt.row) ++res.moved;
        const bool hadOff = nt.hasOff;
        if (hadOff != plan[k].off || (hadOff && plan[k].off && plan[k].endSlot != nt.offRow)) ++res.resized;
    }
    if (! res.changed()) return res;
    // lift every note that takes part (and its stop), then put them down on the grid
    for (size_t k = 0; k < notes.size(); ++k)
    {
        if (plan[k].slot < 0) continue;
        auto& nt = notes[k];
        p.at (nt.row, nt.track) = Cell {};
        if (nt.hasOff) p.at (nt.offRow, nt.track) = Cell {};
    }
    for (size_t k = 0; k < notes.size(); ++k)
    {
        auto& nt = notes[k];
        if (plan[k].slot < 0)
        {   // did not fit: it stays where it was
            p.at (nt.row, nt.track) = nt.cell;
            if (nt.hasOff && p.at (nt.offRow, nt.track).isEmpty()) p.at (nt.offRow, nt.track) = nt.offCell;
            continue;
        }
        int at = plan[k].slot;
        if (! p.at (at, nt.track).isEmpty()) at = nt.row;
        Cell c = nt.cell; int d = 0;
        if (fxc::delayOf (c, d)) { c.fx = 0; c.fxVal = 0; }
        p.at (at, nt.track) = c;
        if (plan[k].off && plan[k].endSlot > at && plan[k].endSlot < n && p.at (plan[k].endSlot, nt.track).isEmpty())
        {
            Cell off = nt.hasOff ? nt.offCell : Cell {};
            off.note = kNoteOff;
            p.at (plan[k].endSlot, nt.track) = off;
        }
    }
    return res;
}

inline juce::String text (const Result& r, int lpb, const char* what)
{
    if (r.notes < 2) return "Fix rhythm: there are not enough notes " + juce::String (what);
    if (! r.changed()) return "Fix rhythm: " + juce::String (what) + " already follows " + gridName (r.grid, lpb) + " (" + juce::String (r.notes) + " notes)";
    juce::String t = "Fix rhythm: " + juce::String (what) + " now follows " + gridName (r.grid, lpb) + ": " + juce::String (r.moved) + (r.moved == 1 ? " note moved" : " notes moved")
                   + ", " + juce::String (r.resized) + (r.resized == 1 ? " length tidied" : " lengths tidied");
    if (r.shift != 0) t << ", a steady timing error of " << juce::String (std::abs (r.shift)) << (std::abs (r.shift) == 1 ? " row" : " rows") << (r.shift > 0 ? " (late)" : " (early)") << " corrected";
    if (r.dropped > 0) t << ", " << juce::String (r.dropped) << " left alone (no room)";
    return t;
}
} // namespace rf
} // namespace tk
