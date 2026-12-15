#pragma once
#include "Song.h"
#include "UndoOrder.h"

// Undo and redo for the mixer (0.3.148): faders, pan, mute / solo, DC, the channel a track plays through, the EQ of a track, the sends, every built-in effect slot (which effect, bypass and
// all its dials, on the tracks, the master and the FX racks) and the master fader. It does not hook into every control: it watches the mixer values of the
// song (10 times a second) and keeps the state from before a change. A drag with the mouse button down is ONE step; a change made while no button is
// down (a menu, a typed value) is one step as well. Since 0.3.264 also: plug-in effects that are put in, taken out or bypassed (with the sound they had; what is
// turned inside the plug-in's own window is not seen), side chains, impulse responses, and the tempo, the rows per beat, the ticks, the time signature and the HQ switch of the song.
namespace tk
{
class MixUndo
{
public:
    struct FxLite
    {
        int type = 0, side = -1; bool bypass = false; float p[kMaxFxParams] {};
        ImpulseRef impulse;
        PluginRef plugin;                                  // a hosted plug-in: which one (its state is in `state`)
        std::shared_ptr<const juce::MemoryBlock> state;    // its sound when it was taken out (see keepPlugin)
        bool samePlugin (const EffectSlot& e) const { return type == kPluginFx && e.type == kPluginFx && plugin.desc == e.plugin.desc; }
    };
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
        float bpm = 125.0f; int lpb = 4, ticks = 6, sigNum = 4, sigDen = 4; bool hq = false; int trackerFx = 0;
        std::vector<TrackMix> tracks; FxLite masterFx[kNumFxSlots]; RackMix racks[kMaxRacks];
        juce::uint64 sig = 0;
    };

    std::function<void()> onApplied;     // the mixer should show the restored values
    std::function<void (int addr, int slot)> onKeepState;      // a plug-in is about to go: copy its live state into the song
    std::function<void (int addr, int slot)> onPluginSlot;     // the slot holds another plug-in now (or none): load it

    // Call before a plug-in is taken out of a slot: undo brings it back with the sound it has now
    void keepPlugin (Song& s, int addr, int slot)
    {
        if (onKeepState) onKeepState (addr, slot);
        const auto& e = slotRef (s, addr, slot);
        if (! have || e.type != kPluginFx) return;
        if (auto* f = liteAt (base, addr, slot)) if (f->samePlugin (e)) f->state = std::make_shared<const juce::MemoryBlock> (e.plugin.state);
    }

    void reset (Song& s) { undoStack.clear(); redoStack.clear(); base = capture (s); have = true; }
    void rebase (Song& s) { base = capture (s); have = true; }   // the tracks were put in another order: that is a step of its own, not one of the mixer
    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }
    int undoDepth() const { return (int) undoStack.size(); }

    int testMouse = -1;            // (the tests: 0 = no button is down, 1 = one is, whatever the real mouse of this computer does at that moment)
    juce::uint32 quietUntil = 0;   // a knob of a MIDI controller moves something until then: one step for the whole movement (0.3.266)
    // Called regularly (10 Hz: regular = true), and before another step is made or taken back.
    void poll (Song& s, bool regular = false)
    {
        if (! have) { reset (s); return; }
        if (regular && juce::Time::getMillisecondCounter() < quietUntil) return;
        State cur;
        {
            // The regular look skips a turn when the engine is busy. Before another step it has to wait: a change that is missed there would end up after that step.
            if (regular) { if (! s.lock.tryEnter()) return; } else s.lock.enter();
            cur = capture (s);
            s.lock.exit();
        }
        if (cur.sig == base.sig) return;
        if (cur.numTracks != base.numTracks) { undoStack.clear(); redoStack.clear(); base = cur; return; }   // tracks were added or removed: start over
        if (regular && (testMouse >= 0 ? testMouse > 0 : juce::ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown())) return;   // a drag is one step: wait for the button to go up (not before another step: what was moved until now would be lost)
        undoStack.push_back (base); undoorder::note (this);
        if (undoStack.size() > 200) undoStack.erase (undoStack.begin());
        redoStack.clear();
        base = cur;
    }

    bool undo (Song& s) { if (! undoStack.empty()) undoorder::undone (this); return step (s, undoStack, redoStack); }
    bool redo (Song& s) { if (! redoStack.empty()) undoorder::redone (this); return step (s, redoStack, undoStack); }

    static State capture (const Song& s)
    {
        State st;
        st.numTracks = s.numTracks; st.master = s.masterVol;
        st.bpm = s.bpm; st.lpb = s.lpb; st.ticks = s.ticks; st.sigNum = s.sigNum; st.sigDen = s.sigDen; st.hq = s.hqSound; st.trackerFx = s.trackerFx;
        auto lite = [] (const EffectSlot& e, FxLite& o)
        {
            o.type = e.type; o.bypass = e.bypass; o.side = e.side;
            if (e.type == kPluginFx) { o.plugin.desc = e.plugin.desc; o.plugin.name = e.plugin.name; o.plugin.remote = e.plugin.remote; return; }
            o.impulse = e.impulse;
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
        auto mixFx = [&] (const FxLite& f) { mix (&f.type, sizeof (int)); mix (&f.bypass, sizeof (bool)); mix (f.p, sizeof (float) * kMaxFxParams); mix (&f.side, sizeof (int));
            const juce::int64 ids[2] { f.impulse != nullptr ? f.impulse->id : 0, f.type == kPluginFx ? f.plugin.desc.hashCode64() : 0 }; mix (ids, sizeof (ids)); };
        mix (&st.numTracks, sizeof (int)); mix (&st.master, sizeof (float)); mix (&st.bpm, 4); mix (&st.lpb, 4); mix (&st.ticks, 4); mix (&st.sigNum, 4); mix (&st.sigDen, 4); mix (&st.hq, 1);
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

    // Puts the values of a state back into the song (the tracks that exist in both). Returns the slots that hold another plug-in now (or none any more).
    static std::vector<std::pair<int, int>> apply (Song& s, const State& st)
    {
        std::vector<std::pair<int, int>> changed;
        const juce::ScopedLock sl (s.lock);
        auto put = [&changed] (EffectSlot& e, const FxLite& f, int addr, int slot)
        {
            if (f.type == kPluginFx || e.type == kPluginFx)
            {
                if (! f.samePlugin (e))
                {
                    changed.push_back ({ addr, slot });
                    resetSlot (e, f.type);
                    if (f.type == kPluginFx) { e.plugin = f.plugin; if (f.state != nullptr) e.plugin.state = *f.state; }
                }
            }
            else if (e.type != f.type) resetSlot (e, f.type);
            e.bypass = f.bypass; e.side = f.side;
            if (f.type == kPluginFx) return;
            e.impulse = f.impulse;
            if (f.type != 0) for (int k = 0; k < kMaxFxParams; ++k) e.p[k] = f.p[k];
        };
        s.masterVol = st.master;
        s.bpm = st.bpm; s.lpb = st.lpb; s.ticks = st.ticks; s.sigNum = st.sigNum; s.sigDen = st.sigDen; s.hqSound = st.hq; s.trackerFx = st.trackerFx;
        for (size_t t = 0; t < st.tracks.size() && (int) t < s.numTracks && (int) t < kMaxTracks; ++t)
        {
            auto& tr = s.tracks[t]; const auto& m = st.tracks[t];
            tr.mixOut = m.mixOut; tr.vol = m.vol; tr.pan = m.pan; tr.mute = m.mute; tr.solo = m.solo; tr.dcRemove = m.dc; tr.eqOn = m.eqOn; tr.eqQ = m.eqQ; tr.eqPos = m.eqPos;
            for (int k = 0; k < 3; ++k) { tr.eqGain[k] = m.eqGain[k]; tr.eqFreq[k] = m.eqFreq[k]; }
            for (int k = 0; k < kMaxRacks; ++k) tr.send[k] = m.send[k];
            for (int k = 0; k < kNumFxSlots; ++k) put (tr.fx[k], m.fx[k], (int) t, k);
        }
        for (int k = 0; k < kNumFxSlots; ++k) put (s.masterFx[k], st.masterFx[k], -1, k);
        for (int r = 0; r < kMaxRacks; ++r)
        {
            s.racks[r].group = st.racks[r].group; s.racks[r].mute = st.racks[r].mute; s.racks[r].level = st.racks[r].level;
            for (int k = 0; k < kNumFxSlots; ++k) put (s.racks[r].fx[k], st.racks[r].fx[k], rackAddr (r), k);
        }
        return changed;
    }

private:
    bool step (Song& s, std::vector<State>& from, std::vector<State>& to)
    {
        if (from.empty()) return false;
        State cur = capture (s);
        if (cur.numTracks != from.back().numTracks) { from.clear(); return false; }
        State target = std::move (from.back()); from.pop_back();
        auto keep = [&] (int addr)   // the plug-ins that go: with the sound they have now
        {
            for (int k = 0; k < kNumFxSlots; ++k)
            {
                auto* now = liteAt (cur, addr, k); auto* then = liteAt (target, addr, k);
                if (now == nullptr || then == nullptr || now->type != kPluginFx || then->samePlugin (slotRef (s, addr, k))) continue;
                if (onKeepState) onKeepState (addr, k);
                now->state = std::make_shared<const juce::MemoryBlock> (slotRef (s, addr, k).plugin.state);
            }
        };
        for (int t = -1; t < cur.numTracks; ++t) keep (t);
        for (int r = 0; r < kMaxRacks; ++r) keep (rackAddr (r));
        to.push_back (cur);
        const auto changed = apply (s, target);
        base = capture (s);
        if (onPluginSlot) for (auto& c : changed) onPluginSlot (c.first, c.second);
        if (onApplied) onApplied();
        return true;
    }

    static FxLite* liteAt (State& st, int addr, int slot)
    {
        if (slot < 0 || slot >= kNumFxSlots) return nullptr;
        if (addr == -1) return &st.masterFx[slot];
        for (int r = 0; r < kMaxRacks; ++r) if (addr == rackAddr (r)) return &st.racks[r].fx[slot];
        return addr >= 0 && addr < (int) st.tracks.size() ? &st.tracks[(size_t) addr].fx[slot] : nullptr;
    }

    std::vector<State> undoStack, redoStack;
    State base; bool have = false;
};
} // namespace tk
