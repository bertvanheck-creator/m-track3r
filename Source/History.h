#pragma once
#include "Song.h"
#include "Look.h"
#include <map>
#include <memory>

namespace tk
{
// Time-travel undo: a tree of song snapshots. Whenever the song settles after a change (patterns, order, tempo, track mix) a new
// node is added under the node you are currently on. Jumping back to an old node and editing from there starts a new branch, so no
// version is ever lost. Instruments / samples and plug-in settings are not part of a snapshot (they would be far too big).
class SongHistory
{
public:
    struct SparseCell { int row, track; Cell c; };
    struct PatSnap
    {
        int rows = 64; juce::String name, section; int sectionColour = -1; std::vector<SparseCell> cells; std::vector<AutoLane> lanes; std::vector<AudioClip> clips; juce::uint64 hash = 0;
    };
    struct TrackLite { juce::String name; float vol = 0.8f, pan = 0; bool mute = false, solo = false; int inst = -1; };
    struct Snap
    {
        std::vector<std::shared_ptr<const PatSnap>> patterns;
        std::vector<int> order, orderB;
        std::vector<TrackLite> tracks;
        float bpm = 125, master = 0.8f; int lpb = 4, ticks = 6, sigNum = 4, sigDen = 4;
    };
    struct Node { int parent = -1; juce::Time time; juce::String label; std::shared_ptr<const Snap> snap; };

    const std::vector<Node>& getNodes() const { return nodes; }
    int getCurrent() const { return current; }
    int revision() const { return rev; }

    void reset (Song& s)
    {
        nodes.clear();
        Node n; n.time = juce::Time::getCurrentTime(); n.label = "Start";
        n.snap = capture (s, nullptr);
        nodes.push_back (std::move (n));
        current = 0; rev++;
        lastHash = fingerprint (s); pendingHash = 0; stable = 0;
    }

    // Called regularly (10 Hz): adds a node once the song has stopped changing for ~0.4 s.
    void poll (Song& s)
    {
        if (nodes.empty()) { reset (s); return; }
        // Never block the message thread on the song lock: the audio thread holds it for a whole block (plug-ins render under it),
        // so just look again at the next tick if it is busy.
        juce::uint64 h;
        {
            const juce::ScopedTryLock tl (s.lock);
            if (! tl.isLocked()) return;
            h = fingerprint (s); // re-entrant: the lock is already ours
        }
        if (h == lastHash) { pendingHash = 0; stable = 0; return; }
        if (h != pendingHash) { pendingHash = h; stable = 0; return; }
        if (++stable < 4) return;
        Node n;
        n.parent = current; n.time = juce::Time::getCurrentTime();
        n.snap = capture (s, nodes[(size_t) current].snap.get());
        n.label = describe (*nodes[(size_t) current].snap, *n.snap);
        if (n.label.isEmpty()) { lastHash = h; return; }
        nodes.push_back (std::move (n));
        current = (int) nodes.size() - 1;
        lastHash = h; pendingHash = 0; stable = 0; rev++;
        trim();
    }

    // Brings the song back to a node. The caller stops playback first and refreshes the editors afterwards.
    bool restore (Song& s, int id)
    {
        if (id < 0 || id >= (int) nodes.size() || nodes[(size_t) id].snap == nullptr) return false;
        const auto& sn = *nodes[(size_t) id].snap;
        {
            const juce::ScopedLock sl (s.lock);
            s.patterns.clear();
            for (auto& p : sn.patterns)
            {
                Pattern pat (p->rows);
                pat.name = p->name; pat.lanes = p->lanes; pat.clips = p->clips; pat.section = p->section; pat.sectionColour = p->sectionColour;
                for (auto& sc : p->cells) if (sc.row < pat.numRows) pat.at (sc.row, sc.track) = sc.c;
                s.patterns.push_back (std::move (pat));
            }
            s.order = sn.order; s.orderB = sn.orderB;
            for (size_t t = 0; t < sn.tracks.size() && t < (size_t) kMaxTracks; ++t)
            {
                auto& d = s.tracks[t]; const auto& l = sn.tracks[t];
                d.name = l.name; d.vol = l.vol; d.pan = l.pan; d.mute = l.mute; d.solo = l.solo; d.inst = l.inst;
            }
            s.bpm = sn.bpm; s.masterVol = sn.master; s.lpb = sn.lpb; s.ticks = sn.ticks; s.sigNum = sn.sigNum; s.sigDen = sn.sigDen;
        }
        current = id; rev++;
        lastHash = fingerprint (s); pendingHash = 0; stable = 0;
        return true;
    }

    int childOf (int id) const // most recent child (for "redo")
    {
        for (int i = (int) nodes.size() - 1; i > id; --i) if (nodes[(size_t) i].parent == id) return i;
        return -1;
    }

private:
    static void mix (juce::uint64& h, juce::uint64 v) { h = (h ^ v) * 1099511628211ull; h ^= h >> 31; }

    static juce::uint64 hashPattern (const Pattern& p)
    {
        juce::uint64 h = 1469598103934665603ull;
        mix (h, (juce::uint64) p.numRows); mix (h, (juce::uint64) p.name.hashCode64()); mix (h, (juce::uint64) p.section.hashCode64()); mix (h, (juce::uint64) (p.sectionColour + 1));
        for (int r = 0; r < p.numRows; ++r)
            for (int t = 0; t < kMaxTracks; ++t)
            {
                const auto& c = p.at (r, t);
                if (c.isEmpty()) continue;
                mix (h, (juce::uint64) (r * 64 + t));
                mix (h, (juce::uint64) (c.note + 3) | ((juce::uint64) (c.inst + 2) << 12) | ((juce::uint64) (c.vol + 2) << 24)
                          | ((juce::uint64) c.fx << 36) | ((juce::uint64) c.fxVal << 44) | ((juce::uint64) c.prob << 52) | ((juce::uint64) c.cond << 59));
            }
        for (auto& l : p.lanes)
        {
            mix (h, (juce::uint64) (l.track + 100) * 7919 + (juce::uint64) l.param);
            for (auto& pt : l.points) { mix (h, (juce::uint64) (pt.row * 64.0f)); mix (h, (juce::uint64) (pt.value * 4096.0f)); mix (h, (juce::uint64) ((pt.curve + 2.0f) * 256.0f)); }
        }
        for (auto& k : p.clips) mix (h, clipHash (k));
        return h;
    }

    static juce::uint64 fingerprint (Song& s)
    {
        const juce::ScopedLock sl (s.lock);
        juce::uint64 h = 1469598103934665603ull;
        for (auto& p : s.patterns) mix (h, hashPattern (p));
        for (int o : s.order) mix (h, (juce::uint64) o + 1);
        if (! s.orderB.empty()) { mix (h, 77777ull); for (int o : s.orderB) mix (h, (juce::uint64) o + 1); }
        mix (h, (juce::uint64) (s.bpm * 100.0f)); mix (h, (juce::uint64) (s.masterVol * 1000.0f)); mix (h, (juce::uint64) (s.lpb * 64 + s.ticks)); if (s.sigNum != 4 || s.sigDen != 4) mix (h, (juce::uint64) (s.sigNum * 64 + s.sigDen));
        for (int t = 0; t < s.numTracks; ++t)
        {
            const auto& tr = s.tracks[t];
            mix (h, (juce::uint64) (tr.vol * 1000.0f)); mix (h, (juce::uint64) ((tr.pan + 2.0f) * 1000.0f));
            mix (h, (juce::uint64) ((tr.mute ? 1 : 0) | (tr.solo ? 2 : 0) | ((tr.inst + 2) << 2)));
            mix (h, (juce::uint64) ((tr.eqOn ? 1 : 0) + (int) ((tr.eqGain[0] + 20.0f) * 10) * 4 + (int) ((tr.eqGain[1] + 20.0f) * 10) * 4000 + (int) ((tr.eqGain[2] + 20.0f) * 10) * 4000000 + (int) tr.eqFreq[0] + (int) tr.eqFreq[1] * 3 + (int) tr.eqFreq[2] * 7 + (int) (tr.eqQ * 100)));
            mix (h, (juce::uint64) (tr.eqPos + 1));
            mix (h, (juce::uint64) tr.name.hashCode64());
        }
        return h;
    }

    std::shared_ptr<const Snap> capture (Song& s, const Snap* prev)
    {
        const juce::ScopedLock sl (s.lock);
        auto sn = std::make_shared<Snap>();
        for (size_t i = 0; i < s.patterns.size(); ++i)
        {
            const auto& p = s.patterns[i];
            const auto h = hashPattern (p);
            std::shared_ptr<const PatSnap> ps; // unchanged patterns share their snapshot with the previous node
            if (prev != nullptr)
                for (auto& q : prev->patterns) if (q->hash == h && q->rows == p.numRows) { ps = q; break; }
            if (ps == nullptr)
            {
                auto np = std::make_shared<PatSnap>();
                np->rows = p.numRows; np->name = p.name; np->clips = p.clips; np->section = p.section; np->sectionColour = p.sectionColour; np->lanes = p.lanes; np->hash = h;
                for (int r = 0; r < p.numRows; ++r)
                    for (int t = 0; t < kMaxTracks; ++t)
                        if (! p.at (r, t).isEmpty()) np->cells.push_back ({ r, t, p.at (r, t) });
                ps = np;
            }
            sn->patterns.push_back (ps);
        }
        sn->order = s.order; sn->orderB = s.orderB;
        for (int t = 0; t < kMaxTracks; ++t)
        {
            const auto& tr = s.tracks[t];
            sn->tracks.push_back ({ tr.name, tr.vol, tr.pan, tr.mute, tr.solo, tr.inst });
        }
        sn->bpm = s.bpm; sn->master = s.masterVol; sn->lpb = s.lpb; sn->ticks = s.ticks; sn->sigNum = s.sigNum; sn->sigDen = s.sigDen;
        return sn;
    }

    static int cellDiff (const PatSnap& a, const PatSnap& b)
    {
        int n = 0; size_t i = 0, j = 0;
        auto key = [] (const SparseCell& c) { return c.row * kMaxTracks + c.track; };
        auto same = [] (const Cell& x, const Cell& y) { return x.note == y.note && x.inst == y.inst && x.vol == y.vol && x.fx == y.fx && x.fxVal == y.fxVal && x.prob == y.prob && x.cond == y.cond; };
        while (i < a.cells.size() || j < b.cells.size())
        {
            if (j >= b.cells.size() || (i < a.cells.size() && key (a.cells[i]) < key (b.cells[j]))) { ++n; ++i; }
            else if (i >= a.cells.size() || key (b.cells[j]) < key (a.cells[i])) { ++n; ++j; }
            else { if (! same (a.cells[i].c, b.cells[j].c)) ++n; ++i; ++j; }
        }
        return n;
    }

    static juce::String describe (const Snap& a, const Snap& b)
    {
        juce::StringArray parts;
        const size_t np = juce::jmax (a.patterns.size(), b.patterns.size());
        for (size_t i = 0; i < np && parts.size() < 3; ++i)
        {
            if (i >= a.patterns.size()) { parts.add ("added pattern " + juce::String::formatted ("%02d", (int) i)); continue; }
            if (i >= b.patterns.size()) { parts.add ("removed pattern " + juce::String::formatted ("%02d", (int) i)); continue; }
            if (a.patterns[i]->hash == b.patterns[i]->hash) continue;
            const int d = cellDiff (*a.patterns[i], *b.patterns[i]);
            parts.add ("pattern " + juce::String::formatted ("%02d", (int) i) + (d > 0 ? ": " + juce::String (d) + (d == 1 ? " cell" : " cells") : " edited"));
        }
        if (a.order != b.order) parts.add ("order list");
        if (a.orderB != b.orderB) parts.add ("deck B");
        if (a.bpm != b.bpm || a.lpb != b.lpb || a.ticks != b.ticks) parts.add ("tempo " + juce::String (b.bpm, 1));
        if (a.master != b.master) parts.add ("master volume");
        for (size_t t = 0; t < a.tracks.size(); ++t)
            if (a.tracks[t].vol != b.tracks[t].vol || a.tracks[t].pan != b.tracks[t].pan || a.tracks[t].mute != b.tracks[t].mute || a.tracks[t].solo != b.tracks[t].solo || a.tracks[t].inst != b.tracks[t].inst)
            { parts.add ("mixer"); break; }
        return parts.joinIntoString (", ");
    }

    void trim() // keeps memory bounded: the oldest snapshots that are not on the way to the current node lose their data
    {
        const int limit = 300;
        if ((int) nodes.size() <= limit) return;
        std::vector<char> keep (nodes.size(), 0);
        for (int n = current; n >= 0; n = nodes[(size_t) n].parent) keep[(size_t) n] = 1;
        int over = (int) nodes.size() - limit;
        for (size_t i = 0; i < nodes.size() && over > 0; ++i)
            if (! keep[i] && nodes[i].snap != nullptr) { nodes[i].snap.reset(); --over; }
    }

    std::vector<Node> nodes;
    int current = -1, stable = 0, rev = 0;
    juce::uint64 lastHash = 0, pendingHash = 0;
};

// The history window: a list of versions (newest at the bottom, side branches indented); click one to travel to it.
class HistoryPanel : public juce::Component, private juce::ListBoxModel, private juce::Timer
{
public:
    std::function<void (int)> onRestore;

    explicit HistoryPanel (SongHistory& h) : history (h)
    {
        list.setModel (this);
        list.setRowHeight (22);
        addAndMakeVisible (list);
        backBtn.onClick = [this] { step (-1); };
        fwdBtn.onClick = [this] { step (1); };
        addAndMakeVisible (backBtn); addAndMakeVisible (fwdBtn);
        hint.setText ("Click a version to go back to it. Editing after going back starts a new branch (indented), nothing is lost. "
                      "Covers patterns, order list, tempo and the mixer; instruments and samples are not included.", juce::dontSendNotification);
        hint.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (hint);
        rebuild();
        startTimerHz (4);
        setSize (520, 460);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        hint.setBounds (r.removeFromBottom (50));
        auto b = r.removeFromBottom (30);
        backBtn.setBounds (b.removeFromLeft (150)); b.removeFromLeft (8); fwdBtn.setBounds (b.removeFromLeft (150));
        r.removeFromBottom (6);
        list.setBounds (r);
    }

private:
    void step (int dir)
    {
        const int cur = history.getCurrent();
        const int target = dir < 0 ? history.getNodes()[(size_t) cur].parent : history.childOf (cur);
        if (target >= 0 && onRestore) onRestore (target);
    }

    void timerCallback() override
    {
        if (seenRev != history.revision()) rebuild();
    }

    void rebuild()
    {
        seenRev = history.revision();
        const auto& nodes = history.getNodes();
        rows.clear();
        // depth-first from the root, so every branch stays together; side branches (a parent with more than one child) are indented
        std::vector<std::vector<int>> kids (nodes.size());
        for (int i = 1; i < (int) nodes.size(); ++i) if (nodes[(size_t) i].parent >= 0) kids[(size_t) nodes[(size_t) i].parent].push_back (i);
        std::vector<std::pair<int, int>> stack;
        stack.push_back ({ 0, 0 });
        while (! stack.empty())
        {
            auto [id, depth] = stack.back(); stack.pop_back();
            rows.push_back ({ id, depth });
            const auto& k = kids[(size_t) id];
            // the oldest child continues the main line, newer ones are side branches; push so the main line is visited first
            for (int i = (int) k.size() - 1; i >= 0; --i) stack.push_back ({ k[(size_t) i], depth + (i > 0 ? 1 : 0) });
        }
        list.updateContent();
        list.repaint();
        for (int i = 0; i < (int) rows.size(); ++i) if (rows[(size_t) i].first == history.getCurrent()) list.scrollToEnsureRowIsOnscreen (i);
        backBtn.setEnabled (nodes[(size_t) history.getCurrent()].parent >= 0);
        fwdBtn.setEnabled (history.childOf (history.getCurrent()) >= 0);
    }

    int getNumRows() override { return (int) rows.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (row < 0 || row >= (int) rows.size()) return;
        const auto& n = history.getNodes()[(size_t) rows[(size_t) row].first];
        const bool cur = rows[(size_t) row].first == history.getCurrent();
        const auto th = Config::get().theme();
        if (cur) { g.setColour (th.accent.withAlpha (0.28f)); tk::sqFill (g, 2.0f, 1.0f, (float) w - 4, (float) h - 2, 5.0f); }
        else if (selected) { g.setColour (th.accent.withAlpha (0.12f)); g.fillRect (0, 0, w, h); }
        const int x = 8 + rows[(size_t) row].second * 18;
        g.setColour (cur ? th.accent : n.snap != nullptr ? th.textDim : th.textDim.withAlpha (0.4f));
        g.fillEllipse ((float) x, (float) h * 0.5f - 3.0f, 6.0f, 6.0f);
        if (rows[(size_t) row].second > 0) { g.setColour (th.border); g.drawLine ((float) x - 10, (float) h * 0.5f, (float) x, (float) h * 0.5f); }
        g.setColour (n.snap != nullptr ? th.text : th.textDim.withAlpha (0.5f));
        g.setFont (uiFont (12.5f));
        g.drawText (n.time.formatted ("%H:%M:%S") + "   " + (n.label.isEmpty() ? juce::String ("edit") : n.label) + (n.snap == nullptr ? "  (discarded)" : ""),
                    x + 14, 0, w - x - 18, h, juce::Justification::centredLeft, true);
    }

    void listBoxItemClicked (int row, const juce::MouseEvent&) override
    {
        if (row >= 0 && row < (int) rows.size() && onRestore) onRestore (rows[(size_t) row].first);
    }

    SongHistory& history;
    juce::ListBox list;
    juce::TextButton backBtn { "Back one step" }, fwdBtn { "Forward one step" };
    juce::Label hint;
    std::vector<std::pair<int, int>> rows; // node id, indent
    int seenRev = -1;
};
}
