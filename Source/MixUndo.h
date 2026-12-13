#pragma once
#include "Song.h"

// Undo and redo for the mixer (0.3.148): faders, pan, mute / solo, DC, the channel a track plays through, the EQ of a track, the sends, every built-in effect slot (which effect, bypass and
// all its dials, on the tracks, the master and the FX racks) and the master fader. It does not hook into every control: it watches the mixer values of the
// song (10 times a second) and keeps the state from before a change. A drag with the mouse button down is ONE step; a change made while no button is
// down (a menu, a typed value) is one step as well. Plug-in effect slots are left out (their sound lives in the plug-in, not in the song values).
namespace tk
{
class MixUndo
{
public:
    struct FxLite { int type = 0; bool bypass = false; float p[kMaxFxParams] {}; };
    struct TrackMix
    {
        float vol = 0.8f, pan = 0.0f; bool mute = false, solo = false, dc = false, eqOn = false;
        float eqGain[3] {}, eqFreq[3] {}, eqQ = 0.9f, send[kMaxRacks] {};
        int eqPos = -1;
        int mixOut = -1;      // the mixer channel the track plays through (-1 = its own)
        FxLite fx[kNumFxSlots];
    };
    struct RackMix { bool group = false, mute = false; float level = 1.0f; FxLite fx[kNumFxSlots]; };
    struct State
    {
        int numTracks = 0; float master = 0.8f;
        std::vector<TrackMix> tracks; FxLite masterFx[kNumFxSlots]; RackMix racks[kMaxRacks];
        juce::uint64 sig = 0;
    };

    std::function<void()> onApplied;     // the mixer should show the restored values

    void reset (Song& s) { undoStack.clear(); redoStack.clear(); base = capture (s); have = true; }
    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }
    int undoDepth() const { return (int) undoStack.size(); }

    // Called regularly (10 Hz).
    void poll (Song& s)
    {
        if (! have) { reset (s); return; }
        State cur;
        {
            const juce::ScopedTryLock tl (s.lock);
            if (! tl.isLocked()) return;
            cur = capture (s);
        }
        if (cur.sig == base.sig) return;
        if (cur.numTracks != base.numTracks) { undoStack.clear(); redoStack.clear(); base = cur; return; }   // tracks were added or removed: start over
        if (juce::ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown()) return;                 // a drag is one step: wait for the button to go up
        undoStack.push_back (base);
        if (undoStack.size() > 200) undoStack.erase (undoStack.begin());
        redoStack.clear();
        base = cur;
    }

    bool undo (Song& s) { return step (s, undoStack, redoStack); }
    bool redo (Song& s) { return step (s, redoStack, undoStack); }

    static State capture (const Song& s)
    {
        State st;
        st.numTracks = s.numTracks; st.master = s.masterVol;
        auto lite = [] (const EffectSlot& e, FxLite& o)
        {
            if (e.type == kPluginFx) { o.type = 0; return; }       // plug-in slots are not part of the mixer undo
            o.type = e.type; o.bypass = e.bypass;
            for (int k = 0; k < kMaxFxParams; ++k) o.p[k] = e.p[k];
        };
        for (int t = 0; t < s.numTracks && t < kMaxTracks; ++t)
        {
            const auto& tr = s.tracks[t]; TrackMix m;
            m.mixOut = tr.mixOut; m.vol = tr.vol; m.pan = tr.pan; m.mute = tr.mute; m.solo = tr.solo; m.dc = tr.dcRemove; m.eqOn = tr.eqOn; m.eqQ = tr.eqQ; m.eqPos = tr.eqPos;
            for (int k = 0; k < 3; ++k) { m.eqGain[k] = tr.eqGain[k]; m.eqFreq[k] = tr.eqFreq[k]; }
            for (int k = 0; k < kMaxRacks; ++k) m.send[k] = tr.send[k];
            for (int k = 0; k < kNumFxSlots; ++k) lite (tr.fx[k], m.fx[k]);
            st.tracks.push_back (m);
        }
        for (int k = 0; k < kNumFxSlots; ++k) lite (s.masterFx[k], st.masterFx[k]);
        for (int r = 0; r < kMaxRacks; ++r)
        {
            st.racks[r].group = s.racks[r].group; st.racks[r].mute = s.racks[r].mute; st.racks[r].level = s.racks[r].level;
            for (int k = 0; k < kNumFxSlots; ++k) lite (s.racks[r].fx[k], st.racks[r].fx[k]);
        }
        // a hash of every number (FNV-1a over the bytes of the fields)
        juce::uint64 h = 1469598103934665603ull;
        auto mix = [&h] (const void* p, size_t n) { auto* b = (const unsigned char*) p; for (size_t i = 0; i < n; ++i) { h ^= b[i]; h *= 1099511628211ull; } };
        auto mixFx = [&] (const FxLite& f) { mix (&f.type, sizeof (int)); mix (&f.bypass, sizeof (bool)); mix (f.p, sizeof (float) * kMaxFxParams); };
        mix (&st.numTracks, sizeof (int)); mix (&st.master, sizeof (float));
        for (auto& m : st.tracks)
        {
            mix (&m.mixOut, sizeof (int)); mix (&m.vol, 4); mix (&m.pan, 4); mix (&m.mute, 1); mix (&m.solo, 1); mix (&m.dc, 1); mix (&m.eqOn, 1); mix (&m.eqQ, 4); mix (&m.eqPos, sizeof (int));
            mix (m.eqGain, sizeof (m.eqGain)); mix (m.eqFreq, sizeof (m.eqFreq)); mix (m.send, sizeof (m.send));
            for (auto& f : m.fx) mixFx (f);
        }
        for (auto& f : st.masterFx) mixFx (f);
        for (auto& r : st.racks) { mix (&r.group, 1); mix (&r.mute, 1); mix (&r.level, 4); for (auto& f : r.fx) mixFx (f); }
        st.sig = h;
        return st;
    }

    // Puts the values of a state back into the song (the tracks that exist in both). Plug-in slots stay as they are.
    static void apply (Song& s, const State& st)
    {
        const juce::ScopedLock sl (s.lock);
        auto put = [] (EffectSlot& e, const FxLite& f)
        {
            if (e.type == kPluginFx) return;
            if (e.type != f.type) resetSlot (e, f.type);
            e.bypass = f.bypass;
            if (f.type != 0) for (int k = 0; k < kMaxFxParams; ++k) e.p[k] = f.p[k];
        };
        s.masterVol = st.master;
        for (size_t t = 0; t < st.tracks.size() && (int) t < s.numTracks && (int) t < kMaxTracks; ++t)
        {
            auto& tr = s.tracks[t]; const auto& m = st.tracks[t];
            tr.mixOut = m.mixOut; tr.vol = m.vol; tr.pan = m.pan; tr.mute = m.mute; tr.solo = m.solo; tr.dcRemove = m.dc; tr.eqOn = m.eqOn; tr.eqQ = m.eqQ; tr.eqPos = m.eqPos;
            for (int k = 0; k < 3; ++k) { tr.eqGain[k] = m.eqGain[k]; tr.eqFreq[k] = m.eqFreq[k]; }
            for (int k = 0; k < kMaxRacks; ++k) tr.send[k] = m.send[k];
            for (int k = 0; k < kNumFxSlots; ++k) put (tr.fx[k], m.fx[k]);
        }
        for (int k = 0; k < kNumFxSlots; ++k) put (s.masterFx[k], st.masterFx[k]);
        for (int r = 0; r < kMaxRacks; ++r)
        {
            s.racks[r].group = st.racks[r].group; s.racks[r].mute = st.racks[r].mute; s.racks[r].level = st.racks[r].level;
            for (int k = 0; k < kNumFxSlots; ++k) put (s.racks[r].fx[k], st.racks[r].fx[k]);
        }
    }

private:
    bool step (Song& s, std::vector<State>& from, std::vector<State>& to)
    {
        if (from.empty()) return false;
        State cur = capture (s);
        if (cur.numTracks != from.back().numTracks) { from.clear(); return false; }
        to.push_back (cur);
        State target = std::move (from.back()); from.pop_back();
        apply (s, target);
        base = capture (s);
        if (onApplied) onApplied();
        return true;
    }

    std::vector<State> undoStack, redoStack;
    State base; bool have = false;
};
} // namespace tk
