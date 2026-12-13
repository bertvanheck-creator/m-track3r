#pragma once
#include "Song.h"
#include "FxCmd.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <functional>
#include <map>
#include <set>

namespace tk
{
// What a MIDI file drop did.
struct MidiImportResult
{
    bool ok = false;
    juce::String error;
    int notes = 0;           // notes written
    int dropped = 0;         // notes that did not fit (past the end of the song, or more than 8 at once on a track)
    int tracks = 0;          // song tracks that received notes
    int skippedTracks = 0;   // MIDI tracks for which there was no song track left
    int columnsAdded = 0;    // note columns added for chords
    int rows = 0;            // rows covered, counted from the drop position
    double fileBpm = 0.0;    // the tempo written in the file (0 = none)
};

// Puts the notes of a MIDI file on the tracks of the song, starting at `track` (each MIDI track with notes takes the next song track), in order slot
// `orderSlot` from `row` on, running on into the slots after it. One beat of the file is one beat of the song (LPB rows). Chords get extra note
// columns (up to 8 per track). The notes that were in the way are replaced. Velocity becomes the volume column, a note-off ends each note.
// columnsOnly: only add the note columns the file needs (so the caller can take its undo snapshot after the columns exist).
// exact: a note that does not start on a row keeps its timing: it goes on the row before it with a delay (EDx, in ticks of the row) instead of being moved to the nearest row.
inline MidiImportResult importMidi (Song& song, const juce::MidiFile& file, int track, int orderSlot, int row, int fallbackInst,
                                    bool columnsOnly = false, const std::function<void (int)>& columnInserted = {}, bool exact = false)
{
    MidiImportResult res;
    const int tpq = file.getTimeFormat();
    if (tpq <= 0) { res.error = "This MIDI file uses time-code (SMPTE) timing, which cannot be placed on beats."; return res; }

    struct N { int start, end, note, vel, sub; };
    std::vector<std::vector<N>> groups;
    const juce::ScopedLock sl (song.lock);
    const int lpb = juce::jmax (1, song.lpb);
    auto toRow = [&] (double tick) { return (int) std::lround (tick * (double) lpb / (double) tpq); };

    std::vector<std::map<int, std::vector<N>>> perTrack;   // MIDI track -> channel -> notes
    for (int ti = 0; ti < file.getNumTracks(); ++ti)
    {
        const auto* src = file.getTrack (ti);
        if (src == nullptr) continue;
        juce::MidiMessageSequence seq (*src);
        seq.updateMatchedPairs();
        std::map<int, std::vector<N>> byCh;
        for (int i = 0; i < seq.getNumEvents(); ++i)
        {
            const auto* ev = seq.getEventPointer (i);
            const auto& m = ev->message;
            if (m.isTempoMetaEvent() && res.fileBpm <= 0.0 && m.getTempoSecondsPerQuarterNote() > 0.0) res.fileBpm = 60.0 / m.getTempoSecondsPerQuarterNote();
            if (! m.isNoteOn()) continue;
            const double t0 = m.getTimeStamp(), t1 = ev->noteOffObject != nullptr ? ev->noteOffObject->message.getTimeStamp() : t0 + tpq;
            int s = juce::jmax (0, toRow (t0)), sub = 0;
            if (exact && song.ticks >= 2)
            {
                const double rowsF = juce::jmax (0.0, t0 * (double) lpb / (double) tpq);
                s = (int) std::floor (rowsF + 1.0e-6);
                sub = (int) std::lround ((rowsF - (double) s) * (double) song.ticks);
                if (sub >= song.ticks) { ++s; sub = 0; }
                sub = juce::jmin (sub, 15);
            }
            byCh[m.getChannel()].push_back ({ s, juce::jmax (s + 1, toRow (t1)), m.getNoteNumber(), (int) m.getVelocity(), sub });
        }
        if (! byCh.empty()) perTrack.push_back (std::move (byCh));
    }
    if (perTrack.empty()) { res.error = "There are no notes in this MIDI file."; return res; }
    if (perTrack.size() == 1) for (auto& kv : perTrack[0]) groups.push_back (std::move (kv.second));   // one track (a type 0 file): one song track per channel
    else for (auto& t : perTrack) { std::vector<N> all; for (auto& kv : t) all.insert (all.end(), kv.second.begin(), kv.second.end()); groups.push_back (std::move (all)); }

    int clipRows = 0;
    for (auto& g : groups) for (auto& n : g) clipRows = juce::jmax (clipRows, n.end);

    // where the rows go: the drop slot from `row` on, then the slots after it (a pattern that was already used is not written twice)
    struct Seg { int pat, first, len; };
    std::vector<Seg> segs; std::set<int> used; int capacity = 0;
    orderSlot = juce::jlimit (0, juce::jmax (0, (int) song.order.size() - 1), orderSlot);
    for (int si = orderSlot; si < (int) song.order.size() && capacity < clipRows; ++si)
    {
        const int pi = song.order[(size_t) si];
        if (pi < 0 || pi >= (int) song.patterns.size() || used.count (pi) != 0) break;
        used.insert (pi);
        const int first = si == orderSlot ? juce::jlimit (0, song.patterns[(size_t) pi].numRows - 1, row) : 0;
        segs.push_back ({ pi, first, song.patterns[(size_t) pi].numRows - first });
        capacity += segs.back().len;
    }
    if (segs.empty()) { res.error = "There is no pattern to put the notes in."; return res; }
    auto cellAt = [&] (int gr, int col) -> Cell*
    {
        for (auto& s : segs) { if (gr < s.len) return &song.patterns[(size_t) s.pat].at (s.first + gr, col); gr -= s.len; }
        return nullptr;
    };
    res.rows = juce::jmin (capacity, clipRows);

    int cur = song.leaderOf (juce::jlimit (0, song.numTracks - 1, track));
    for (auto& g : groups)
    {
        if (cur >= song.numTracks) { ++res.skippedTracks; continue; }
        std::sort (g.begin(), g.end(), [] (const N& a, const N& b) { return a.start != b.start ? a.start < b.start : a.note < b.note; });
        // which note column each note goes in: the first one that is free again
        std::vector<int> freeAt, colOf (g.size(), -1);
        for (size_t i = 0; i < g.size(); ++i)
        {
            if (g[i].start >= capacity) continue;
            int c = -1;
            for (size_t k = 0; k < freeAt.size(); ++k) if (freeAt[k] <= g[i].start) { c = (int) k; break; }
            if (c < 0 && freeAt.size() < 8) { freeAt.push_back (0); c = (int) freeAt.size() - 1; }
            if (c >= 0) { freeAt[(size_t) c] = g[i].end; colOf[i] = c; }
        }
        const int need = (int) freeAt.size();
        while (song.columnsOf (cur) < need)
        {
            const int at = cur + song.columnsOf (cur);
            if (! song.insertColumn (cur)) break;
            ++res.columnsAdded;
            if (columnInserted) columnInserted (at);
        }
        const int cols = song.columnsOf (cur);
        if (! columnsOnly)
        {
            const int inst = song.tracks[cur].inst >= 0 ? song.tracks[cur].inst : fallbackInst;
            for (int gr = 0; gr < res.rows; ++gr)
                for (int c = 0; c < juce::jmin (cols, need); ++c) if (auto* cell = cellAt (gr, cur + c)) *cell = Cell {};
            bool any = false;
            for (size_t i = 0; i < g.size(); ++i)
            {
                const int c = colOf[i];
                auto* cell = (c >= 0 && c < cols) ? cellAt (g[i].start, cur + c) : nullptr;
                if (cell == nullptr) { ++res.dropped; continue; }
                *cell = Cell {};
                cell->note = juce::jlimit (0, 119, g[i].note);
                cell->inst = inst;
                if (g[i].sub > 0) fxc::setDelay (*cell, g[i].sub);
                if (g[i].vel < 127) cell->vol = juce::jlimit (1, 128, (int) std::lround (g[i].vel * 128.0 / 127.0));
                if (auto* off = cellAt (g[i].end, cur + c)) if (off->note == kNone) off->note = kNoteOff;
                ++res.notes; any = true;
            }
            if (any) ++res.tracks;
        }
        cur += cols;   // the next MIDI track goes on the next song track
    }
    res.ok = true;
    return res;
}
}
