#pragma once
#include "Song.h"
#include "NoteFx.h"
#include "Config.h"
#include "Look.h"
#include "TrackerGrid.h"
#include <functional>

namespace tk
{
//==============================================================================
// Bake: writes what the note effects of a track play into its patterns (every pattern of the song), then switches the effects off.
//  - the track must have one note column; the columns the chord / the notes inside one row need are added (8 at most)
//  - hits inside a row are placed with a delay command (D, in ticks, so they are rounded to the nearest tick); a hit that starts on a row
//    and is shorter than the row gets a cut command (C) as its gate
//  - the Euclid gate removes the notes it blocks, the own loop length is written out over the whole pattern
//  - a note that is still sounding at the end of a pattern is not carried into the next one
struct NoteFxBakeResult { int written = 0, dropped = 0, patterns = 0; bool refused = false; juce::String why; };

inline NoteFxBakeResult bakeNoteFx (Song& song, int lead, const std::function<bool()>& addColumn)
{
    NoteFxBakeResult res;
    const juce::ScopedLock sl (song.lock);
    lead = song.leaderOf (juce::jlimit (0, song.numTracks - 1, lead));
    const NoteFx nf = song.tracks[lead].nfx;
    if (nf.isDefault()) { res.refused = true; res.why = "No note effects are switched on for this track."; return res; }
    if (song.columnsOf (lead) > 1) { res.refused = true; res.why = "Baking needs a track with a single note column (it adds the columns the chord needs by itself). Remove the extra note columns of this track first."; return res; }

    const int stackExtra = nf.stack > 0 && nf.stack < (int) nfxStacks().size() ? (int) nfxStacks()[(size_t) nf.stack].iv.size() : 0;
    const int chordSize = 1 + (nf.on ? stackExtra : 0);
    int perRow = 1;
    if (nf.noteFxActive())
    {
        if (nf.arp > 0) perRow = nf.arpRate;
        else if (nf.repeat > 0) perRow = nf.repeat * chordSize;
        else if (nf.ratchet >= 2) perRow = nf.ratchet * chordSize;
        else perRow = chordSize;
    }
    const int need = juce::jlimit (1, 8, perRow);
    while (song.columnsOf (lead) < need && addColumn && addColumn()) {}
    const int cols = song.columnsOf (lead);
    const int ticks = juce::jmax (1, song.ticks);
    const bool euclid = nf.euclidActive();
    std::vector<NfxEvent> events;

    for (auto& p : song.patterns)
    {
        const int R = p.numRows;
        const int L = nf.loopRows > 0 && nf.loopRows < R ? nf.loopRows : R;
        std::vector<Cell> src ((size_t) R);
        for (int r = 0; r < R; ++r) src[(size_t) r] = p.at (r % L, lead);
        for (int r = 0; r < R; ++r) for (int k = 0; k < cols; ++k) p.at (r, lead + k) = Cell {};
        auto onset = [&] (int r) { return src[(size_t) r].note >= 0 && (! euclid || euclidHit (nf.euclidK, nf.euclidN, nf.euclidRot, r % L)); };
        ++res.patterns;
        for (int r = 0; r < R; ++r)
        {
            const Cell& c = src[(size_t) r];
            // (a cell that an earlier note already filled with one of its hits is not overwritten)
            if (c.note == kNoteOff) { for (int k = 0; k < cols; ++k) if (p.at (r, lead + k).isEmpty()) p.at (r, lead + k).note = kNoteOff; continue; }
            if (c.note < 0) { if (! c.isEmpty() && p.at (r, lead).isEmpty()) p.at (r, lead) = c; continue; }   // (a volume / instrument / effect command without a note)
            if (! onset (r)) continue;                           // the Euclid gate blocks this note
            if (! nf.noteFxActive()) { p.at (r, lead) = c; ++res.written; continue; }
            int until = R - r;
            for (int r2 = r + 1; r2 < R; ++r2) if (src[(size_t) r2].note == kNoteOff || onset (r2)) { until = r2 - r; break; }
            events.clear();
            nfxEvents (nf, c.note, c.vol >= 0 ? (float) c.vol / 128.0f : 1.0f, 0.0, (double) until, 40503u + (unsigned) r * 977u, events);
            std::vector<bool> used ((size_t) cols, false);
            bool firstDone = false;
            for (const auto& e : events)
            {
                const double pos = (double) r + e.at;
                int rr = (int) std::floor (pos + 1.0e-6);
                double fr = juce::jmax (0.0, pos - (double) rr);
                int d = (int) std::lround (fr * ticks);
                if (d >= ticks) { ++rr; d = 0; }
                if (rr >= R) { ++res.dropped; continue; }
                int col = -1;
                for (int k = 0; k < cols; ++k) if (p.at (rr, lead + k).isEmpty()) { col = k; break; }
                if (col < 0) { ++res.dropped; continue; }
                Cell nc;
                nc.note = e.note; nc.inst = c.inst;
                nc.vol = c.vol < 0 && e.vol >= 0.999f ? kNone : juce::jlimit (1, 128, (int) std::lround (e.vol * 128.0f));
                if (! firstDone) { nc.prob = c.prob; nc.cond = c.cond; }
                if (d > 0) fxc::setDelay (nc, d);
                else if (! firstDone && c.fx != 0) { nc.fx = c.fx; nc.fxVal = c.fxVal; }
                else if (e.len > 0.0 && e.len < 0.999) fxc::setFineCut (nc, (int) std::lround (e.len * 256.0));
                firstDone = true;
                p.at (rr, lead + col) = nc;
                if (rr == r) used[(size_t) col] = true;
                ++res.written;
            }
            if (cols > 1 && nf.arp == 0)   // a smaller chord than the one before: let go of the columns this onset does not use
                for (int k = 0; k < cols; ++k) if (! used[(size_t) k] && p.at (r, lead + k).isEmpty()) p.at (r, lead + k).note = kNoteOff;
        }
    }
    auto& t = song.tracks[lead].nfx;
    t.on = false; t.euclidN = 0; t.euclidK = 0; t.euclidRot = 0; t.loopRows = 0;
    return res;
}

// The hits of a Euclidean rhythm written as notes into the first column of a lane (every other row of that column is cleared).
inline int writeEuclid (Pattern& p, int lead, int K, int N, int rot, int note)
{
    int hits = 0;
    if (N < 1) return 0;
    for (int r = 0; r < p.numRows; ++r)
    {
        auto& c = p.at (r, lead);
        c = Cell {};
        if (euclidHit (K, N, rot, r % N)) { c.note = note; ++hits; }
    }
    return hits;
}

//==============================================================================
class NoteFxDialog : public juce::Component
{
public:
    std::function<bool (int)> addColumn;                 // adds a note column to the track (true when it worked; the owner refreshes its views)
    std::function<void()> changed;                       // patterns or columns were rewritten
    std::function<void (const juce::String&)> status;

    NoteFxDialog (Song& s, TrackerGrid& g, int lane) : song (s), grid (g), lead (s.leaderOf (juce::jlimit (0, juce::jmax (0, s.numTracks - 1), lane)))
    {
        const auto th = Config::get().theme();
        auto lbl = [&] (juce::Label& l, const juce::String& t, float size = 13.0f, bool bold = false)
        {
            l.setText (t, juce::dontSendNotification);
            l.setColour (juce::Label::textColourId, th.text);
            l.setFont (uiFont (size, bold));
            addAndMakeVisible (l);
        };
        lbl (titleL, "Note effects: track " + juce::String (lead).paddedLeft ('0', 2) + (song.tracks[lead].name.isNotEmpty() ? "  " + song.tracks[lead].name : juce::String()), 16.0f, true);
        onBtn.setButtonText ("Note effects on  (chord stack, strum, arpeggiator, repeat, ratchet)");
        onBtn.setTooltip ("The effects are applied while the song plays; the pattern is not changed until you press Bake.");
        onBtn.onClick = [this] { push(); };
        addAndMakeVisible (onBtn);

        lbl (stackL, "Chord stack");
        for (int i = 0; i < (int) nfxStacks().size(); ++i) stackBox.addItem (nfxStacks()[(size_t) i].name, i + 1);
        stackBox.setTooltip ("Every note becomes a chord");
        stackBox.onChange = [this] { push(); };
        addAndMakeVisible (stackBox);
        lbl (dirL, "Strum");
        for (auto* n : { "Up", "Down", "Alternate", "Random" }) dirBox.addItem (n, dirBox.getNumItems() + 1);
        dirBox.setTooltip ("In which order the notes of the chord start (the spread is set below)");
        dirBox.onChange = [this] { push(); };
        addAndMakeVisible (dirBox);
        lbl (arpL, "Arpeggiator");
        for (auto* n : { "Off", "Up", "Down", "Up and down", "Random" }) arpBox.addItem (n, arpBox.getNumItems() + 1);
        arpBox.setTooltip ("Plays the chord one note at a time for as long as the note is held");
        arpBox.onChange = [this] { push(); };
        addAndMakeVisible (arpBox);

        struct Def { const char* name; int NoteFx::*field; int lo, hi; const char* tip; };
        static const Def defs[kRows] = {
            { "Strum spread", &NoteFx::strum, 0, 16, "Time between two notes of the chord, in 1/32 of a row (0: all at once)" },
            { "Arp rate", &NoteFx::arpRate, 1, 16, "Arpeggio notes per row" },
            { "Arp octaves", &NoteFx::arpOct, 1, 4, "How many octaves the arpeggio climbs" },
            { "Repeat", &NoteFx::repeat, 0, 16, "Note repeat: hits per row while the note is held (0 = off)" },
            { "Ratchet", &NoteFx::ratchet, 0, 8, "The note is hit this many times inside its own row (0 or 1 = off)" },
            { "Gate %", &NoteFx::gate, 5, 100, "How much of a step an arpeggiated, repeated or ratcheted note sounds" },
            { "Velocity change %", &NoteFx::decay, -50, 30, "Every repeat / ratchet hit is this much louder (+) or softer (-) than the one before" },
            { "Euclid hits", &NoteFx::euclidK, 0, 32, "Euclidean rhythm: how many of the steps get a note" },
            { "Euclid steps", &NoteFx::euclidN, 0, 32, "Euclidean rhythm: the number of rows it spans (0 = off). Notes only sound on its hits." },
            { "Euclid shift", &NoteFx::euclidRot, 0, 31, "Moves the rhythm to the right" },
            { "Track length", &NoteFx::loopRows, 0, 64, "Polyrhythm: this track repeats its first rows (0 = as long as the pattern)" } };
        for (int i = 0; i < kRows; ++i)
        {
            auto& r = rows[(size_t) i];
            r.field = defs[i].field;
            lbl (r.l, defs[i].name);
            r.s.setSliderStyle (juce::Slider::LinearHorizontal);
            r.s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 44, 22);
            r.s.setRange (defs[i].lo, defs[i].hi, 1.0);
            r.s.setTooltip (defs[i].tip);
            r.s.onValueChange = [this] { push(); };
            addAndMakeVisible (r.s);
        }
        lbl (euclidL, "Euclidean rhythm", 13.0f, true);
        lbl (loopL, "Own pattern length (polyrhythm)", 13.0f, true);
        writeBtn.setButtonText ("Write it as notes into this pattern");
        writeBtn.setTooltip ("Writes the hits of the Euclidean rhythm as notes into this track in the pattern under the cursor (Ctrl+Z undoes it)");
        writeBtn.onClick = [this] { writeNotes(); };
        addAndMakeVisible (writeBtn);
        bakeBtn.setButtonText ("Bake into all patterns...");
        bakeBtn.setTooltip ("Writes what the effects play as notes into every pattern and switches the effects off");
        bakeBtn.onClick = [this] { askBake(); };
        addAndMakeVisible (bakeBtn);
        resetBtn.setButtonText ("Reset");
        resetBtn.onClick = [this] { { const juce::ScopedLock sl (song.lock); song.tracks[lead].nfx = NoteFx {}; } pull(); };
        addAndMakeVisible (resetBtn);
        closeBtn.setButtonText ("Close");
        closeBtn.onClick = [this] { if (auto* dw = findParentComponentOfClass<juce::DialogWindow>()) dw->setVisible (false); };
        addAndMakeVisible (closeBtn);
        lbl (infoL, "Changes are heard at once while the song plays. Plug-in and hardware instruments play their notes as written.", 11.5f);
        infoL.setJustificationType (juce::Justification::topLeft);
        pull();
        setSize (660, 500);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16);
        titleL.setBounds (r.removeFromTop (26));
        r.removeFromTop (4);
        onBtn.setBounds (r.removeFromTop (24));
        r.removeFromTop (8);
        auto bottom = r.removeFromBottom (30);
        closeBtn.setBounds (bottom.removeFromRight (90)); bottom.removeFromRight (8);
        resetBtn.setBounds (bottom.removeFromRight (90)); bottom.removeFromRight (8);
        bakeBtn.setBounds (bottom.removeFromRight (190));
        infoL.setBounds (r.removeFromBottom (36));
        const int colW = r.getWidth() / 2 - 10;
        auto left = r.removeFromLeft (colW);
        r.removeFromLeft (20);
        auto right = r;
        auto place = [] (juce::Rectangle<int>& col, juce::Label& l, juce::Component& c, int lw)
        {
            auto a = col.removeFromTop (28); col.removeFromTop (6);
            l.setBounds (a.removeFromLeft (lw)); c.setBounds (a);
        };
        place (left, stackL, stackBox, 100);
        place (left, dirL, dirBox, 100);
        place (left, arpL, arpBox, 100);
        for (int i = 0; i < 7; ++i) place (left, rows[(size_t) i].l, rows[(size_t) i].s, 120);
        euclidL.setBounds (right.removeFromTop (24)); right.removeFromTop (4);
        for (int i = 7; i < 10; ++i) place (right, rows[(size_t) i].l, rows[(size_t) i].s, 100);
        euclidRect = right.removeFromTop (26).reduced (2, 2);
        right.removeFromTop (6);
        writeBtn.setBounds (right.removeFromTop (28));
        right.removeFromTop (18);
        loopL.setBounds (right.removeFromTop (24)); right.removeFromTop (4);
        place (right, rows[10].l, rows[10].s, 100);
    }

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        g.fillAll (th.card);
        const auto& n = song.tracks[lead].nfx;
        if (n.euclidN > 1 && ! euclidRect.isEmpty())   // the rhythm as a row of squares
        {
            const auto pat = euclidPattern (n.euclidK, n.euclidN, n.euclidRot);
            const float w = (float) euclidRect.getWidth() / (float) pat.size(), h = (float) euclidRect.getHeight();
            for (size_t i = 0; i < pat.size(); ++i)
            {
                const auto b = juce::Rectangle<float> ((float) euclidRect.getX() + (float) i * w + 1.0f, (float) euclidRect.getY(), w - 2.0f, h);
                g.setColour (pat[i] ? th.accent : th.field); g.fillRoundedRectangle (b, 2.0f);
                g.setColour (th.border); g.drawRoundedRectangle (b.reduced (0.5f), 2.0f, 1.0f);
            }
        }
    }

private:
    static constexpr int kRows = 11;
    struct Row { juce::Label l; juce::Slider s; int NoteFx::*field = nullptr; };

    // song -> controls
    void pull()
    {
        const auto n = song.tracks[lead].nfx;
        loading = true;
        onBtn.setToggleState (n.on, juce::dontSendNotification);
        stackBox.setSelectedId (n.stack + 1, juce::dontSendNotification);
        dirBox.setSelectedId (n.strumDir + 1, juce::dontSendNotification);
        arpBox.setSelectedId (n.arp + 1, juce::dontSendNotification);
        for (auto& r : rows) r.s.setValue (n.*(r.field), juce::dontSendNotification);
        loading = false;
        repaint();
    }

    // controls -> song (what the engine reads next row)
    void push()
    {
        if (loading) return;
        {
            const juce::ScopedLock sl (song.lock);
            auto& n = song.tracks[lead].nfx;
            n.on = onBtn.getToggleState();
            n.stack = juce::jmax (0, stackBox.getSelectedId() - 1);
            n.strumDir = juce::jmax (0, dirBox.getSelectedId() - 1);
            n.arp = juce::jmax (0, arpBox.getSelectedId() - 1);
            for (auto& r : rows) n.*(r.field) = (int) r.s.getValue();
        }
        repaint();
    }

    void writeNotes()
    {
        const auto& n = song.tracks[lead].nfx;
        if (n.euclidN < 2) { if (status) status ("Set the Euclid steps first (the number of rows the rhythm spans)"); return; }
        const int K = n.euclidK, N = n.euclidN, rot = n.euclidRot;
        const int lane = lead;
        int note = 60;
        if (auto* p = grid.pat())
            for (int r = 0; r < p->numRows; ++r) if (p->at (r, lane).note >= 0) { note = p->at (r, lane).note; break; }
        int hits = 0;
        grid.edit ([&] (Pattern& p) { hits = writeEuclid (p, lane, K, N, rot, note); });
        if (status) status ("Wrote " + juce::String (hits) + " hits of the Euclidean rhythm " + juce::String (K) + " in " + juce::String (N) + " into track " + juce::String (lane));
        if (changed) changed();
    }

    void askBake()
    {
        juce::Component::SafePointer<NoteFxDialog> safe (this);
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Bake the note effects",
            "The notes the effects play are written into every pattern of the song, and the effects are switched off. "
            "Ctrl+Z does not undo this (the History window does). Hits inside a row are rounded to the nearest tick.",
            "Bake", "Cancel", this, juce::ModalCallbackFunction::create ([safe] (int ok) { if (ok == 1 && safe != nullptr) safe->doBake(); }));
    }

    void doBake()
    {
        const int l = lead;
        const auto res = bakeNoteFx (song, l, [this, l] { return addColumn ? addColumn (l) : false; });
        pull();
        if (status)
            status (res.refused ? res.why
                                : "Baked " + juce::String (res.written) + " notes into " + juce::String (res.patterns) + " patterns" + (res.dropped > 0 ? " (" + juce::String (res.dropped) + " did not fit and were left out)" : juce::String()));
        if (changed) changed();
    }

    Song& song;
    TrackerGrid& grid;
    const int lead;
    bool loading = false;
    juce::Rectangle<int> euclidRect;
    juce::Label titleL, stackL, dirL, arpL, euclidL, loopL, infoL;
    juce::ToggleButton onBtn;
    juce::ComboBox stackBox, dirBox, arpBox;
    Row rows[kRows];
    juce::TextButton writeBtn, bakeBtn, resetBtn, closeBtn;
};
}
