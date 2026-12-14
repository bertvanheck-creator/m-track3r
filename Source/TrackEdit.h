#pragma once
#include "Song.h"

// 0.3.266: tracks that are moved, put in between, duplicated or taken out, as one operation with an exact way back.
//
// Everything in a song that names a track by its number goes with it: the notes, the automation, the audio clips, the deactivated blocks, the clips of the session view,
// the mixer strip with its effects, the channel another track plays through, side chains, modulation routes, the Track box of the instruments and the sources of the Visual synth.
// An operation is a list: new track i is old track from[i] (kNewTrack: an empty one, kNewColumn: an empty note column of the track before it). An old track that is named twice is copied;
// what pointed at it keeps pointing at the first of the two.
namespace tk
{
constexpr int kNewTrack = -1, kNewColumn = -2;

struct TrackRemap
{
    static constexpr int kLost = -1000000;
    std::vector<int> from; int oldN = 0, newN = 0;
    std::array<int, kMaxTracks> to;
    TrackRemap (std::vector<int> f, int n) : from (std::move (f)), oldN (n), newN ((int) from.size())
    {
        to.fill (kLost);
        for (int i = newN; --i >= 0;) if (from[(size_t) i] >= 0) to[(size_t) from[(size_t) i]] = i;        // (the first one that names it)
        for (int x = oldN; x < kMaxTracks; ++x) to[(size_t) x] = x >= newN ? x : kLost;                     // (tracks past the last one keep what they hold: "Remove last track" only hides)
    }
    int place (int x) const { return x < 0 || x >= kMaxTracks ? x : to[(size_t) x]; }   // (the master and the racks have negative numbers: they stay)
    int source (int i) const { return i < newN ? from[(size_t) i] : i >= oldN ? i : -1; }
    bool ok() const
    {
        if (newN < 1 || newN > kMaxTracks || from[0] == kNewColumn) return false;
        for (int f : from) if (f < kNewColumn || f >= oldN) return false;
        return true;
    }
    bool same() const { if (newN != oldN) return false; for (int i = 0; i < newN; ++i) if (from[(size_t) i] != i) return false; return true; }
};

struct TrackStep   // what an operation did, with what it took out of the song
{
    struct Lane
    {
        int at = 0; Track track;
        std::vector<std::pair<int, std::vector<Cell>>> cells;                     // pattern, its column
        struct Auto { int pat; size_t idx; AutoLane lane; }; std::vector<Auto> autos;
        struct Clip { int pat; size_t idx; AudioClip clip; }; std::vector<Clip> clips;
        std::vector<int> off; std::vector<std::pair<int, int>> scenes;
    };
    std::vector<int> from; int oldN = 0, newN = 0;
    std::vector<Lane> lost;
    std::vector<int> sides, mixOuts, outTracks; std::vector<ModRoute> mods; std::vector<VisRoute> vis; std::vector<MidiBind> midi;   // who pointed where, before
    juce::String what;
    bool count = false;   // only the number of tracks changed (the Tracks box, Add track, Remove last track): what was in the hidden ones stays there
};

namespace trackedit
{
inline bool sameRoute (const ModRoute& a, const ModRoute& b)
{ return a.srcKind == b.srcKind && a.src == b.src && a.dstTrack == b.dstTrack && a.param == b.param && a.amount == b.amount && a.release == b.release && a.enabled == b.enabled && a.attack == b.attack && a.mode == b.mode && a.threshold == b.threshold; }
inline bool modLost (const ModRoute& m, const TrackRemap& r) { return (m.srcKind == 0 && r.place (m.src) == TrackRemap::kLost) || r.place (m.dstTrack) == TrackRemap::kLost; }
inline bool visLost (const VisRoute& v, const TrackRemap& r) { return v.src >= kVisSrcTrack && v.src < kVisSrcTrack + kMaxTracks && r.place (v.src - kVisSrcTrack) == TrackRemap::kLost; }

inline bool midiLost (const MidiBind& b, const TrackRemap& r) { return b.track >= 0 && r.place (b.track) == TrackRemap::kLost; }

// Does it (call without the lock: the work is prepared before it is taken, so the sound does not wait). also: run under the same lock (the engine follows).
inline TrackStep run (Song& s, const std::vector<int>& from, const std::function<void (const TrackRemap&)>& also = {})
{
    const TrackRemap r (from, s.numTracks);
    TrackStep st; st.from = from; st.oldN = r.oldN; st.newN = r.newN;
    // what goes: kept for the way back
    for (int t = 0; t < juce::jmax (r.oldN, r.newN); ++t)
    {
        if (r.to[(size_t) t] != TrackRemap::kLost) continue;
        TrackStep::Lane l; l.at = t; l.track = s.tracks[t];
        for (int p = 0; p < (int) s.patterns.size(); ++p)
        {
            const auto& pt = s.patterns[(size_t) p];
            bool any = false; for (int row = 0; row < pt.numRows && ! any; ++row) any = ! pt.at (row, t).isEmpty();
            if (any) { std::vector<Cell> c ((size_t) pt.numRows); for (int row = 0; row < pt.numRows; ++row) c[(size_t) row] = pt.at (row, t); l.cells.push_back ({ p, std::move (c) }); }
            for (size_t i = 0; i < pt.lanes.size(); ++i) if (pt.lanes[i].track == t) l.autos.push_back ({ p, i, pt.lanes[i] });
            for (size_t i = 0; i < pt.clips.size(); ++i) if (pt.clips[i].track == t) l.clips.push_back ({ p, i, pt.clips[i] });
            if (pt.off[(size_t) t]) l.off.push_back (p);
        }
        for (int i = 0; i < (int) s.scenes.size(); ++i) if (s.scenes[(size_t) i].clip[(size_t) t] >= 0) l.scenes.push_back ({ i, s.scenes[(size_t) i].clip[(size_t) t] });
        st.lost.push_back (std::move (l));
    }
    s.eachSlot ([&st] (EffectSlot& f) { st.sides.push_back (f.side); });
    for (auto& t : s.tracks) st.mixOuts.push_back (t.mixOut);
    for (auto& i : s.instruments) st.outTracks.push_back (i.outTrack);
    st.mods = s.mods; st.vis = s.visualRig.routes; st.midi = s.midiMap;

    // the new song data
    const int hi = juce::jmax (r.oldN, r.newN);
    std::vector<std::vector<Cell>> cells (s.patterns.size()); std::vector<std::vector<AutoLane>> autos (s.patterns.size()); std::vector<std::vector<AudioClip>> clips (s.patterns.size());
    std::vector<std::bitset<kMaxTracks>> off (s.patterns.size());
    auto copiesOf = [&r] (int t, auto&& fn) { for (int i = 0; i < r.newN; ++i) if (r.from[(size_t) i] == t && i != r.to[(size_t) t]) fn (i); };
    for (size_t p = 0; p < s.patterns.size(); ++p)
    {
        const auto& pt = s.patterns[p];
        off[p] = pt.off;
        bool moves = false;   // (a pattern with nothing in the tracks that move keeps its cells)
        for (int i = 0; i < hi && ! moves; ++i)
            if (const int f = r.source (i); f != i)
                for (int row = 0; row < pt.numRows && ! moves; ++row) moves = ! pt.at (row, i).isEmpty() || (f >= 0 && ! pt.at (row, f).isEmpty());
        if (moves) cells[p] = pt.cells;
        for (int i = 0; i < hi; ++i)
        {
            const int f = r.source (i);
            off[p][(size_t) i] = f >= 0 && pt.off[(size_t) f];
            if (f == i || ! moves) continue;
            for (int row = 0; row < pt.numRows; ++row) cells[p][(size_t) row * kMaxTracks + (size_t) i] = f >= 0 ? pt.at (row, f) : Cell {};
        }
        for (const auto& l : pt.lanes)
        {
            const int to = r.place (l.track);
            if (to == TrackRemap::kLost) continue;
            autos[p].push_back (l); autos[p].back().track = to;
            if (l.track >= 0) copiesOf (l.track, [&] (int i) { autos[p].push_back (l); autos[p].back().track = i; });
        }
        for (const auto& k : pt.clips)
        {
            const int to = r.place (k.track);
            if (to == TrackRemap::kLost) continue;
            clips[p].push_back (k); clips[p].back().track = to;
            copiesOf (k.track, [&] (int i) { clips[p].push_back (k); clips[p].back().track = i; });
        }
    }
    std::vector<Track> tracks ((size_t) hi);
    for (int i = 0; i < hi; ++i)
    {
        const int f = r.source (i);
        auto& t = tracks[(size_t) i];
        if (f >= 0)
        {
            t = s.tracks[f];
            const bool plain = t.name == trackName (f), copy = i < r.newN && r.to[(size_t) f] != i;
            if (plain) t.name = trackName (i); else if (copy) t.name = (t.name + " copy").substring (0, 60);
            if (copy) { t.freezeInst = -1; t.freezeHash = 0; }
        }
        else { t.name = trackName (i); t.joined = f == kNewColumn; }
    }
    if (r.newN > 0) tracks[0].joined = false;
    std::vector<Scene> scenes = s.scenes;
    for (size_t k = 0; k < scenes.size(); ++k) for (int i = 0; i < hi; ++i) { const int f = r.source (i); scenes[k].clip[(size_t) i] = f >= 0 ? s.scenes[k].clip[(size_t) f] : -1; }
    std::vector<ModRoute> mods;
    for (const auto& m : s.mods)
    {
        if (modLost (m, r)) continue;
        auto n = m; if (n.srcKind == 0) n.src = r.place (n.src);
        n.dstTrack = r.place (n.dstTrack); mods.push_back (n);
        if (m.dstTrack >= 0) copiesOf (m.dstTrack, [&] (int i) { auto c = n; c.dstTrack = i; mods.push_back (c); });
    }
    std::vector<VisRoute> vis;
    for (const auto& v : s.visualRig.routes)
    {
        if (visLost (v, r)) continue;
        auto n = v; if (n.src >= kVisSrcTrack && n.src < kVisSrcTrack + kMaxTracks) n.src = kVisSrcTrack + r.place (n.src - kVisSrcTrack);
        vis.push_back (n);
    }

    std::vector<MidiBind> midi;
    for (auto b : s.midiMap) if (! midiLost (b, r)) { b.track = r.place (b.track); midi.push_back (b); }

    const juce::ScopedLock sl (s.lock);
    s.midiMap.swap (midi);
    for (size_t p = 0; p < s.patterns.size(); ++p)
    {
        auto& pt = s.patterns[p];
        if (! cells[p].empty()) pt.cells.swap (cells[p]);
        pt.lanes.swap (autos[p]); pt.clips.swap (clips[p]); pt.off = off[p];
    }
    for (int i = 0; i < hi; ++i) std::swap (s.tracks[i], tracks[(size_t) i]);
    s.scenes.swap (scenes); s.mods.swap (mods); s.visualRig.routes.swap (vis);
    const auto there = [&r] (int x) { const int t = r.place (x); return t == TrackRemap::kLost ? -1 : t; };
    s.eachSlot ([&] (EffectSlot& f) { if (f.side >= 0) f.side = there (f.side); });
    for (auto& t : s.tracks) if (t.mixOut >= 0) t.mixOut = there (t.mixOut);
    for (auto& i : s.instruments)
    {
        if (i.outTrack >= 0) { const int t = r.place (i.outTrack); i.outTrack = t == TrackRemap::kLost ? kOutAuto : t; }
        for (auto& m : i.freezeMap) if (m.col >= 0) { const int t = r.place (m.col); m.col = t == TrackRemap::kLost ? -1000 - m.col : t; }   // (a frozen track that went: kept for the way back)
    }
    s.numTracks = r.newN;
    if (also) also (r);
    return st;
}

// Takes an operation back (and returns the step that brings it again). The tracks that went come back with everything they had; what was done to the other tracks meanwhile stays.
inline TrackStep reverse (Song& s, const TrackStep& st, const std::function<void (const TrackRemap&)>& also = {})
{
    const TrackRemap fwd (st.from, st.oldN);
    std::vector<int> back ((size_t) st.oldN);
    for (int i = 0; i < st.oldN; ++i) back[(size_t) i] = fwd.to[(size_t) i] == TrackRemap::kLost ? kNewTrack : fwd.to[(size_t) i];
    auto again = run (s, back, [&] (const TrackRemap& r)   // (under the lock of the operation)
    {
        if (also) also (r);
        auto np = (int) s.patterns.size();
        for (const auto& l : st.lost)
        {
            s.tracks[l.at] = l.track;
            if (l.track.freezeInst >= 0 && l.track.freezeInst < (int) s.instruments.size())
                for (auto& m : s.instruments[(size_t) l.track.freezeInst].freezeMap) if (m.col <= -1000) m.col = -1000 - m.col;
            for (const auto& c : l.cells) if (c.first < np) { auto& p = s.patterns[(size_t) c.first]; for (int row = 0; row < juce::jmin (p.numRows, (int) c.second.size()); ++row) p.at (row, l.at) = c.second[(size_t) row]; }
            for (int p : l.off) if (p < np) s.patterns[(size_t) p].off.set ((size_t) l.at);
            for (const auto& c : l.scenes) if (c.first < (int) s.scenes.size()) s.scenes[(size_t) c.first].clip[(size_t) l.at] = c.second;
        }
        // (automation and clips in the order they had: by their place in the list, over all the tracks that went)
        std::vector<const TrackStep::Lane::Auto*> as; std::vector<const TrackStep::Lane::Clip*> cs;
        for (const auto& l : st.lost) { for (const auto& a : l.autos) as.push_back (&a); for (const auto& c : l.clips) cs.push_back (&c); }
        const auto order = [] (auto* a, auto* b) { return a->pat != b->pat ? a->pat < b->pat : a->idx < b->idx; };
        std::sort (as.begin(), as.end(), order); std::sort (cs.begin(), cs.end(), order);
        for (auto* a : as) if (a->pat < np) { auto& v = s.patterns[(size_t) a->pat].lanes; v.insert (v.begin() + (long long) juce::jmin (a->idx, v.size()), a->lane); }
        for (auto* c : cs) if (c->pat < np) { auto& v = s.patterns[(size_t) c->pat].clips; v.insert (v.begin() + (long long) juce::jmin (c->idx, v.size()), c->clip); }
        // who pointed at them points at them again
        const auto went = [&fwd] (int x) { return x >= 0 && fwd.place (x) == TrackRemap::kLost; };
        { size_t k = 0; s.eachSlot ([&] (EffectSlot& f) { if (k < st.sides.size() && f.side == -1 && went (st.sides[k])) f.side = st.sides[k]; ++k; }); }
        for (size_t t = 0; t < st.mixOuts.size(); ++t) if (s.tracks[t].mixOut == -1 && went (st.mixOuts[t])) s.tracks[t].mixOut = st.mixOuts[t];
        for (size_t i = 0; i < st.outTracks.size() && i < s.instruments.size(); ++i) if (s.instruments[i].outTrack == kOutAuto && went (st.outTracks[i])) s.instruments[i].outTrack = st.outTracks[i];
        {   // the routes: the list as it was when the rest of it did not change meanwhile, else the ones that went are put at the end
            std::vector<ModRoute> stayed, gone; for (auto& m : st.mods) (modLost (m, fwd) ? gone : stayed).push_back (m);
            bool same = stayed.size() == s.mods.size(); for (size_t i = 0; same && i < stayed.size(); ++i) same = sameRoute (stayed[i], s.mods[i]);
            if (same) s.mods = st.mods; else s.mods.insert (s.mods.end(), gone.begin(), gone.end());
            std::vector<VisRoute> vs, vg; for (auto& v : st.vis) (visLost (v, fwd) ? vg : vs).push_back (v);
            if (vs.size() == s.visualRig.routes.size()) { for (size_t i = 0, j = 0; i < st.vis.size(); ++i) if (visLost (st.vis[i], fwd)) s.visualRig.routes.insert (s.visualRig.routes.begin() + (long long) i, st.vis[i]); else ++j; }
            else s.visualRig.routes.insert (s.visualRig.routes.end(), vg.begin(), vg.end());
            for (size_t i = 0; i < st.midi.size(); ++i)   // (the learned MIDI controls: unless the control or the setting got another one meanwhile)
                if (const auto& b = st.midi[i]; midiLost (b, fwd))
                    if (std::none_of (s.midiMap.begin(), s.midiMap.end(), [&b] (const MidiBind& o) { return (o.chan == b.chan && o.num == b.num && o.note == b.note) || (o.track == b.track && o.param == b.param); }))
                        s.midiMap.insert (s.midiMap.begin() + (long long) juce::jmin (i, s.midiMap.size()), b);
        }
    });
    again.what = st.what;
    return again;
}

// ---- the operations, on whole tracks (a track with all its note columns). t: any lane of the track.
inline std::vector<int> all (const Song& s) { std::vector<int> v ((size_t) s.numTracks); for (int i = 0; i < s.numTracks; ++i) v[(size_t) i] = i; return v; }
inline std::vector<int> insertAt (const Song& s, int lane) { auto v = all (s); v.insert (v.begin() + juce::jlimit (0, s.numTracks, lane), kNewTrack); return v; }   // (lane: the first lane of a track, or the end)
inline std::vector<int> duplicate (const Song& s, int t)
{
    t = s.leaderOf (t); const int n = s.columnsOf (t); auto v = all (s); std::vector<int> c; for (int i = 0; i < n; ++i) c.push_back (t + i);
    v.insert (v.begin() + t + n, c.begin(), c.end()); return v;
}
inline std::vector<int> remove (const Song& s, int t) { t = s.leaderOf (t); const int n = s.columnsOf (t); auto v = all (s); v.erase (v.begin() + t, v.begin() + t + n); return v; }
inline std::vector<int> moveTo (const Song& s, int t, int before)   // before: the first lane of the track it comes in front of (numTracks: the end)
{
    t = s.leaderOf (t); const int n = s.columnsOf (t);
    before = before >= s.numTracks ? s.numTracks : s.leaderOf (juce::jmax (0, before));
    auto v = all (s);
    if (before >= t && before <= t + n) return v;
    std::vector<int> c (v.begin() + t, v.begin() + t + n);
    if (before > t) { v.insert (v.begin() + before, c.begin(), c.end()); v.erase (v.begin() + t, v.begin() + t + n); }
    else { v.erase (v.begin() + t, v.begin() + t + n); v.insert (v.begin() + before, c.begin(), c.end()); }
    return v;
}
inline std::vector<int> moveBy (const Song& s, int t, int d)   // d: -1 one track to the left, 1 to the right
{
    t = s.leaderOf (t); const int next = t + s.columnsOf (t);
    if (d < 0) return t == 0 ? all (s) : moveTo (s, t, s.leaderOf (t - 1));
    return next >= s.numTracks ? all (s) : moveTo (s, t, next + s.columnsOf (next));
}
}
}
