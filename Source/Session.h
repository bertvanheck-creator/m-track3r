#pragma once
#include "Engine.h"
#include "ClipUi.h"
#include <map>

namespace tk
{
// Session view helpers (0.3.82) that work on the song only, so they can be tested without a window.

// A new empty clip in scene `scene` on track `leader`: a pattern of its own (the same number of rows as the longest clip of the scene, or 64).
inline int sessionCreateClip (Song& song, int scene, int leader)
{
    if (scene < 0 || scene >= (int) song.scenes.size() || leader < 0 || leader >= song.numTracks || song.tracks[leader].joined || song.patterns.size() >= 250) return -1;
    int rows = 0;
    for (int c : song.scenes[(size_t) scene].clip) if (c >= 0 && c < (int) song.patterns.size()) rows = juce::jmax (rows, song.patterns[(size_t) c].numRows);
    Pattern p (rows > 0 ? rows : 64);
    p.name = "Clip " + juce::String ((int) song.patterns.size());
    song.patterns.push_back (std::move (p));
    song.scenes[(size_t) scene].clip[(size_t) leader] = (int) song.patterns.size() - 1;
    return (int) song.patterns.size() - 1;
}

// Moves or copies a clip. Inside one track only the reference moves (the clip stays linked to its pattern); onto another track the notes of the
// source track are copied into a new pattern, because a clip plays the lane of the track it sits on.
inline bool sessionMoveClip (Song& song, int fromScene, int fromTrack, int toScene, int toTrack, bool copyIt)
{
    const int ns = (int) song.scenes.size();
    if (fromScene < 0 || fromScene >= ns || toScene < 0 || toScene >= ns || fromTrack < 0 || toTrack < 0 || fromTrack >= song.numTracks || toTrack >= song.numTracks) return false;
    if (song.tracks[fromTrack].joined || song.tracks[toTrack].joined || (fromScene == toScene && fromTrack == toTrack)) return false;
    const int pi = song.scenes[(size_t) fromScene].clip[(size_t) fromTrack];
    if (pi < 0 || pi >= (int) song.patterns.size()) return false;
    int target = pi;
    if (fromTrack != toTrack)
    {
        if (song.patterns.size() >= 250) return false;
        const auto& src = song.patterns[(size_t) pi];
        Pattern np (src.numRows);
        np.name = src.name; np.colour = src.colour;
        const int cols = juce::jmin (song.columnsOf (fromTrack), song.columnsOf (toTrack));
        for (int r = 0; r < src.numRows; ++r) for (int k = 0; k < cols; ++k) np.at (r, toTrack + k) = src.at (r, fromTrack + k);
        np.off[(size_t) toTrack] = src.off[(size_t) fromTrack];
        song.patterns.push_back (std::move (np));
        target = (int) song.patterns.size() - 1;
    }
    song.scenes[(size_t) toScene].clip[(size_t) toTrack] = target;
    if (! copyIt) song.scenes[(size_t) fromScene].clip[(size_t) fromTrack] = -1;
    return true;
}

// "Make unique": the clip gets a pattern of its own (a copy), so that changing it no longer changes the other clips that show the same pattern.
inline int sessionMakeUnique (Song& song, int scene, int leader)
{
    if (scene < 0 || scene >= (int) song.scenes.size() || leader < 0 || leader >= kMaxTracks || song.patterns.size() >= 250) return -1;
    const int pi = song.scenes[(size_t) scene].clip[(size_t) leader];
    if (pi < 0 || pi >= (int) song.patterns.size()) return -1;
    Pattern copy = song.patterns[(size_t) pi];
    song.patterns.push_back (std::move (copy));
    song.scenes[(size_t) scene].clip[(size_t) leader] = (int) song.patterns.size() - 1;
    return (int) song.patterns.size() - 1;
}

// A new scene from what plays now ("Capture and insert scene"): the clip of every track that is playing one.
inline void sessionCaptureScene (Song& song, const std::function<int (int)>& playingOn, int at)
{
    if ((int) song.scenes.size() >= kMaxScenes) return;
    Scene s;
    for (int t = 0; t < song.numTracks; ++t) if (! song.tracks[t].joined) { const int pi = playingOn (t); if (pi >= 0 && pi < (int) song.patterns.size()) s.clip[(size_t) t] = pi; }
    s.name = "Capture";
    song.scenes.insert (song.scenes.begin() + juce::jlimit (0, (int) song.scenes.size(), at), std::move (s));
}

// The recorded performance becomes slots at the end of the order list. The log holds every clip start / stop (row counted from the start of the
// transport); between two events nothing changes, so each stretch becomes a pattern (cut into pieces of at most `maxRows`) in which every track
// plays what its clip played: the clip repeats from the row it was launched on. A track whose clip changed or stopped gets a note-off on the
// first row (the session player lets go of what the old clip held, too). Notes and their commands are written; automation lanes are not.
// Returns the number of slots added.
inline int sessionLogToArrangement (Song& song, const std::vector<Engine::SessEvt>& log, juce::int64 endRow, int maxRows = 256)
{
    if (log.empty() || song.patterns.empty()) return 0;
    juce::int64 first = log.front().row;
    for (auto& e : log) first = juce::jmin (first, e.row);
    if (endRow <= first) return 0;
    std::vector<juce::int64> cuts { first, endRow };
    for (auto& e : log) if (e.row > first && e.row < endRow) cuts.push_back (e.row);
    std::sort (cuts.begin(), cuts.end());
    cuts.erase (std::unique (cuts.begin(), cuts.end()), cuts.end());

    struct State { int pat = -1; juce::int64 start = 0; };
    std::vector<State> st ((size_t) kMaxTracks);
    size_t ev = 0;
    int added = 0, take = 1;
    std::vector<int> changed ((size_t) kMaxTracks, 0);
    for (size_t c = 0; c + 1 < cuts.size(); ++c)
    {
        std::fill (changed.begin(), changed.end(), 0);
        while (ev < log.size() && log[ev].row <= cuts[c])   // (events happen at the start of their row)
        {
            const auto& e = log[ev++];
            if (e.leader < 0 || e.leader >= kMaxTracks) continue;
            st[(size_t) e.leader] = { e.pat, e.row };
            changed[(size_t) e.leader] = 1;
        }
        for (juce::int64 a = cuts[c]; a < cuts[c + 1]; a += maxRows)
        {
            const int len = (int) juce::jmin<juce::int64> (maxRows, cuts[c + 1] - a);
            if (song.patterns.size() >= 250 || (int) song.order.size() >= 400) return added;
            Pattern np (len);
            np.name = "Take " + juce::String (take++);
            for (int t = 0; t < song.numTracks; ++t)
            {
                const int ld = song.leaderOf (t);
                const auto& s = st[(size_t) ld];
                if (s.pat < 0 || s.pat >= (int) song.patterns.size())
                {
                    if (a == cuts[c] && changed[(size_t) ld]) np.at (0, t).note = kNoteOff;   // the clip was stopped here
                    continue;
                }
                const auto& src = song.patterns[(size_t) s.pat];
                if (src.off[(size_t) ld]) continue;
                for (int r = 0; r < len; ++r)
                    np.at (r, t) = src.at ((int) ((a + r - s.start) % src.numRows), t);
                if (a == cuts[c] && changed[(size_t) ld] && np.at (0, t).note == kNone) np.at (0, t).note = kNoteOff;   // the old clip's notes end where the new one starts
            }
            song.patterns.push_back (std::move (np));
            song.order.push_back ((int) song.patterns.size() - 1);
            ++added;
        }
    }
    return added;
}
}
