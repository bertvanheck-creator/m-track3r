#pragma once
#include "UndoOrder.h"
#include "Look.h"
#include "TrackColour.h"
#include "A11y.h"
#include "Engine.h"
#include "Chords.h"
#include "Shortcuts.h"
#include "RhythmFix.h"
#include <functional>

#if JUCE_WINDOWS
extern "C" __declspec (dllimport) short __stdcall GetAsyncKeyState (int vKey);
#endif

namespace tk
{
// A text box that appears on top of a name so it can be typed over. Enter (or clicking elsewhere) keeps the text, Escape cancels.
class InlineNameEditor : public juce::TextEditor
{
public:
    static void show (juce::Component& parent, juce::Rectangle<int> r, const juce::String& text, std::function<void (const juce::String&)> done)
    {
        auto* ed = new InlineNameEditor();
        ed->onDone = std::move (done);
        ed->setFont (uiFont (13.0f, true));
        ed->setText (text, false);
        ed->setBounds (r);
        parent.addAndMakeVisible (ed);
        ed->grabKeyboardFocus();
        ed->selectAll();
        ed->onReturnKey = [ed] { ed->finish (true); };
        ed->onEscapeKey = [ed] { ed->finish (false); };
        ed->onFocusLost = [ed] { ed->finish (true); };
    }

private:
    void finish (bool keep)
    {
        if (gone) return;
        gone = true;
        auto cb = onDone;
        const auto t = getText().trim();
        juce::Component::SafePointer<InlineNameEditor> self (this);
        juce::MessageManager::callAsync ([self, cb, t, keep] { if (self != nullptr) delete self.getComponent(); if (keep && cb) cb (t); });
    }
    std::function<void (const juce::String&)> onDone;
    bool gone = false;
};

// The little volume fader that the V button of a track header opens (in a call-out next to the button).
class TrackVolPopup : public juce::Component
{
public:
    TrackVolPopup (Song& s, int leaderTrack, std::function<void()> changed) : song (s), lead (leaderTrack), onChanged (std::move (changed))
    {
        const auto th = Config::get().theme();
        const auto nm = song.tracks[lead].name;
        title.setText (nm.isNotEmpty() ? nm : trackName (lead), juce::dontSendNotification);
        for (auto* l : { &title, &readout })
        {
            l->setJustificationType (juce::Justification::centred);
            l->setColour (juce::Label::textColourId, th.text);
            l->setMinimumHorizontalScale (0.6f);
            addAndMakeVisible (*l);
        }
        title.setFont (uiFont (12.5f, true));
        readout.setFont (monoFont (12.0f));
        fader.setSliderStyle (juce::Slider::LinearVertical);
        fader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        fader.setRange (0.0, 1.5, 0.001);
        fader.setSkewFactorFromMidPoint (0.6);          // the same travel as the fader in the mixer
        fader.setDoubleClickReturnValue (true, 0.8);     // 0 dB
        fader.setValue (song.tracks[lead].vol, juce::dontSendNotification);
        fader.setTooltip ("Volume of this track (the same fader as in the mixer). Double-click: back to 0 dB.");
        fader.onValueChange = [this]
        {
            { const juce::ScopedLock sl (song.lock); song.tracks[lead].vol = (float) fader.getValue(); }
            showValue();
            if (onChanged) onChanged();
        };
        addAndMakeVisible (fader);
        showValue();
        setSize (86, 230);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (6, 6);
        title.setBounds (r.removeFromTop (18));
        readout.setBounds (r.removeFromBottom (18));
        fader.setBounds (r.withSizeKeepingCentre (40, r.getHeight() - 6));
    }

private:
    void showValue()
    {
        const float v = (float) fader.getValue();
        const float db = 20.0f * std::log10 (juce::jmax (1.0e-5f, v) / 0.8f);   // 0 dB is the default fader position
        readout.setText (v < 0.002f ? juce::String ("-inf") : (db > 0.05f ? "+" : "") + juce::String (db, 1) + " dB", juce::dontSendNotification);
    }

    Song& song;
    int lead;
    std::function<void()> onChanged;
    juce::Label title, readout;
    juce::Slider fader;
};

// MadTracker-style pattern editor: the current row is a fixed band in the middle, the pattern scrolls
// around it. Fields per cell: 0 note | 1,2 instrument | 3,4 volume | 5 fx letter | 6,7 fx value.
class TrackerGrid : public juce::Component, public juce::TooltipClient, public juce::FileDragAndDropTarget, private juce::Timer, private juce::ScrollBar::Listener
{
public:
    void paintScope (juce::Graphics& g, const Theme& th, juce::Rectangle<float> r, int leader) { drawScope (g, th, r, leader); }
    TrackerGrid (Song& s, Engine& e) : song (s), engine (e), hScroll (false)
    {
        setWantsKeyboardFocus (true);
        setOpaque (true); // paint() fills everything: repaints never redraw what lies beneath
        addAndMakeVisible (hScroll);
        hScroll.addListener (this);
        hScroll.setAutoHide (false);
        measureFont();
        startTimerHz (60);
    }
    ~TrackerGrid() override { hScroll.removeListener (this); }

    std::function<void()> onTogglePlay, onPlaySong, onPlayPattern, onPlayCursor, onStop;
    std::function<void (const juce::File&, int, int)> onMidiDrop;   // a MIDI file was dropped on a track: (file, track, row)

    // MIDI files dragged in from Explorer: dropped on a track they become its notes, from the row under the mouse (from the top when dropped on the
    // track's header).
    static bool isMidiFile (const juce::String& f) { return f.endsWithIgnoreCase (".mid") || f.endsWithIgnoreCase (".midi"); }
    bool isInterestedInFileDrag (const juce::StringArray& files) override { for (auto& f : files) if (isMidiFile (f)) return true; return false; }
    void fileDragEnter (const juce::StringArray&, int x, int y) override { fileDragMove ({}, x, y); }
    void fileDragMove (const juce::StringArray&, int x, int y) override
    {
        int r = 0, t = 0; dropTarget (x, y, t, r);
        if (t != midiDropTrack || r != midiDropRow) { midiDropTrack = t; midiDropRow = r; repaint(); }
    }
    void fileDragExit (const juce::StringArray&) override { midiDropTrack = -1; repaint(); }
    void filesDropped (const juce::StringArray& files, int x, int y) override
    {
        int r = 0, t = 0; dropTarget (x, y, t, r);
        midiDropTrack = -1; repaint();
        for (auto& f : files) if (isMidiFile (f)) { if (onMidiDrop) onMidiDrop (juce::File (f), t, r); break; }
    }
    void dropTarget (int x, int y, int& track, int& row)
    {
        int f = 0; row = 0;
        track = juce::jlimit (0, juce::jmax (0, song.numTracks - 1), firstTrack + (int) juce::jmax (0.0f, (float) (x - rowNumW) / colW));
        if (y >= headerH) { int r = 0, t = 0; if (hitTest (x, y, r, t, f, true)) { row = r; track = t; } }
        track = song.leaderOf (track);
    }
    int midiDropTrack = -1, midiDropRow = 0;   // where a dragged MIDI file would land (-1: nothing is being dragged)
    void paintOverChildren (juce::Graphics& g) override
    {
        if (midiDropTrack < 0 || midiDropTrack >= song.numTracks) return;   // a MIDI file is being dragged over the grid: show the track it will land on
        const auto th = Config::get().theme();
        const float x = (float) rowNumW + (float) (midiDropTrack - firstTrack) * colW, w = (float) song.columnsOf (midiDropTrack) * colW;
        const juce::Rectangle<float> r (x, 0.0f, w, (float) (getHeight() - scrollH));
        g.setColour (th.accent.withAlpha (0.14f)); g.fillRect (r);
        g.setColour (th.accent); g.drawRect (r.reduced (0.5f), 1.5f);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText ("Drop: MIDI notes from row " + juce::String (midiDropRow), r.withHeight (18.0f).translated (0.0f, (float) headerH + 2.0f).reduced (4.0f, 0.0f), juce::Justification::centredLeft, true);
    }
    std::function<bool (const juce::String&)> onCommand; // shortcut commands the grid does not own (file, windows...)
    std::function<void (int)> onOrderJump;   // absolute song position (clamped by the owner)
    std::function<void (int)> onZoom;        // Ctrl + mouse wheel: +1 / -1 step of pattern size
    std::function<void (int)> onPatternStep; // change the pattern shown at this position by +/-1
    std::function<void (int)> onInstrumentChanged;
    std::function<void (int)> onPianoRoll, onEq, onAddColumn, onAddColumnLive, onRemoveColumn; // track header buttons (argument = the track's first column)
    // Automation editing in the pattern view (per track, toggled by the "A" button of the track header)
    std::function<void (int)> onPickAutomation;                      // choose the parameter of a track (argument = the track's first column)
    std::function<juce::String (int, int)> onParamLabel;            // (lane track, param) -> name
    std::function<juce::String (int, int, float)> onParamValueText; // (lane track, param, 0..1) -> text
    std::function<void()> onAutomationChanged;
    int automationParam (int leader) const { return autoSel[leader] - 1; }            // the setting chosen for this track (-1: none yet)
    int automationLaneTrack (int leader) const { return autoLaneTrack[leader]; }
    void setAutomationTarget (int leader, int laneTrack, int param)
    {
        autoEdit[leader] = true; autoLaneTrack[leader] = laneTrack; autoSel[leader] = param + 1;
        repaint();
    }
    // Does the shown pattern have an envelope for this parameter? (used for the dots next to automated parameters)
    bool hasAutomation (int laneTrack, int param)
    {
        if (auto* p = pat()) for (auto& l : p->lanes) if (l.track == laneTrack && l.param == param && ! l.points.empty()) return true;
        return false;
    }
    int automationCount (int leader)
    {
        int n = 0;
        if (auto* p = pat()) for (auto& l : p->lanes) if (! l.points.empty() && laneOwner (l) == leader) ++n;
        return n;
    }
    bool isAutomationTarget (int leader, int laneTrack, int param) const { return autoLaneTrack[leader] == laneTrack && autoSel[leader] == param + 1; }
    std::function<void (int)> onMixRoute;   // click the coloured band of a track header: choose the mixer channel the track plays through
    std::function<void (int)> onTrackMenu;  // track header: choose the instrument of a track
    std::function<void()> onViewChanged;  // cursor / octave / order slot / edit mode changed
    std::function<void()> onStructureChanged; // pattern length changed (undo)

    int orderIndex = 0, cursorRow = 0, cursorTrack = 0, field = 0, spokenAt = -1;
    int octave = 3, editStep = 1, currentInst = 0;
    bool follow = true, editMode = false;
    bool softStep = false; // step mode: slide the last row instead of jumping (experimental, off by default)
    bool smooth = true; // while playing: true = the pattern glides smoothly under a fixed bar, false = the play row steps from row to row
    bool conScroll = true; // smooth mode: true = the neighbouring patterns flow in above / below, false = only the playing pattern is shown

    void setRefresh (int fps) { startTimerHz (fps <= 0 ? 120 : juce::jlimit (10, 480, fps)); /* 0 = auto */ }

    Pattern* pat()
    {
        if (song.order.empty()) return nullptr;
        orderIndex = juce::jlimit (0, (int) song.order.size() - 1, orderIndex);
        const int pi = song.order[(size_t) orderIndex];
        return pi >= 0 && pi < (int) song.patterns.size() ? &song.patterns[(size_t) pi] : nullptr;
    }

    int firstVisibleTrack() const { return firstTrack; }
    int visibleTrackCount() const { return visibleTracks(); }

    // 0.3.264: what a screen reader says: the step under the cursor
    juce::String spokenCursor()
    {
        const auto* p = pat();
        if (p == nullptr || cursorRow < 0 || cursorRow >= p->numRows) return {};
        const auto& c = p->at (cursorRow, juce::jlimit (0, kMaxTracks - 1, cursorTrack));
        juce::String s = "row " + juce::String (cursorRow) + ", " + trackTitle (song, cursorTrack) + ": ";
        s << (c.note == kNone ? juce::String ("empty") : noteName (c.note));
        if (c.inst >= 0 && c.inst < (int) song.instruments.size()) s << ", " << song.instruments[(size_t) c.inst].name;
        if (c.vol >= 0) s << ", volume " << juce::roundToInt ((float) c.vol * 100.0f / 128.0f) << " percent";
        if (c.fx != 0) s << ", effect " << juce::String::charToString ((juce::juce_wchar) c.fx) << " " << c.fxVal;
        return s;
    }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override { return std::make_unique<a11y::ReadOut> (*this, [this] { return spokenCursor(); }); }
    void clampCursor()
    {
        cursorTrack = juce::jlimit (0, song.numTracks - 1, cursorTrack);
        if (auto* p = pat()) cursorRow = juce::jlimit (0, p->numRows - 1, cursorRow);
        selActive = false;
        ensureVisible();
    }

    void setEditMode (bool on)
    {
        editMode = on;
        notifyView();
    }

    //==========================================================================
    // Editing commands (also driven by the menus)
    void copySel (bool cut)
    {
        auto* p = pat();
        if (p == nullptr) return;
        int r0, r1, t0, t1;
        region (r0, r1, t0, t1);
        clip.rows = r1 - r0 + 1;
        clip.tracks = t1 - t0 + 1;
        clip.cells.clear();
        for (int r = r0; r <= r1; ++r)
            for (int t = t0; t <= t1; ++t)
                clip.cells.push_back (p->at (r, t));
        if (cut) clearSel();
    }

    void paste()
    {
        if (clip.cells.empty() || pat() == nullptr) return;
        mutate ([&] (Pattern& p)
        {
            size_t i = 0;
            for (int r = 0; r < clip.rows; ++r)
                for (int t = 0; t < clip.tracks; ++t, ++i)
                {
                    const int rr = cursorRow + r, tt = cursorTrack + t;
                    if (rr < p.numRows && tt < song.numTracks) p.at (rr, tt) = clip.cells[i];
                }
        });
    }

    void clearSel()
    {
        int r0, r1, t0, t1;
        region (r0, r1, t0, t1);
        mutate ([&] (Pattern& p) { for (int r = r0; r <= r1; ++r) for (int t = t0; t <= t1; ++t) p.at (r, t) = Cell {}; });
    }

    void selectAll()
    {
        if (auto* p = pat())
        {
            selActive = true;
            selR1 = 0; selT1 = 0; selR2 = p->numRows - 1; selT2 = song.numTracks - 1;
            repaint();
        }
    }

    void transpose (int semis)
    {
        int r0, r1, t0, t1;
        region (r0, r1, t0, t1);
        mutate ([&] (Pattern& p)
        {
            for (int r = r0; r <= r1; ++r)
                for (int t = t0; t <= t1; ++t)
                {
                    auto& c = p.at (r, t);
                    if (c.note >= 0) c.note = juce::jlimit (0, 119, c.note + semis);
                }
        });
    }

    std::function<void (const juce::String&)> onNotice;   // a line for the status bar

    // Fix rhythm (see RhythmFix.h): the selected notes (the whole pattern when nothing is selected) are put on the grid the melody was meant to follow,
    // and their lengths are rounded to it. perBeat = 0: find the grid by itself, otherwise 1 / 2 / 3 / 4 / 6 steps per beat. One undo step.
    // An edit of the pattern on the screen as one undo step (0.3.221: Bake of the groove pool)
    template <typename F> void editPattern (F&& f) { mutate (std::forward<F> (f)); }

    rf::Result fixRhythm (int perBeat = 0)
    {
        rf::Result res;
        auto* p = pat();
        if (p == nullptr) return res;
        int r0 = 0, r1 = p->numRows - 1, t0 = 0, t1 = song.numTracks - 1;
        if (selActive) selRect (r0, r1, t0, t1);
        const char* what = selActive ? "the selection" : "this pattern";
        if (perBeat > 0 && song.lpb % perBeat != 0)
        {
            if (onNotice) onNotice ("Fix rhythm: " + juce::String (song.lpb) + " rows per beat cannot be divided into " + juce::String (perBeat) + " steps");
            return res;
        }
        { Pattern probe = *p; res = rf::fix (probe, song.lpb, song.ticks, r0, r1, t0, t1, perBeat); }
        if (res.changed()) mutate ([&] (Pattern& pp) { rf::fix (pp, song.lpb, song.ticks, r0, r1, t0, t1, perBeat); });
        if (onNotice) onNotice (rf::text (res, song.lpb, what));
        return res;
    }

    // ---- MadTracker-style track / pattern / block clipboards, transpose and line edits
    // scope: 0 = current track, 1 = whole pattern, 2 = block (selection, or the cursor cell)
    void copyScope (int scope, bool cut)
    {
        auto* p = pat();
        if (p == nullptr) return;
        if (scope == 2) { copySel (cut); return; }
        const int t0 = scope == 0 ? cursorTrack : 0, t1 = scope == 0 ? cursorTrack : song.numTracks - 1;
        auto& dst = scope == 0 ? clipTrack : clipPattern;
        dst = grab (0, p->numRows - 1, t0, t1);
        if (cut) mutate ([&] (Pattern& pp) { for (int r = 0; r < pp.numRows; ++r) for (int t = t0; t <= t1; ++t) pp.at (r, t) = Cell {}; });
    }

    void pasteScope (int scope)
    {
        if (scope == 2) { paste(); return; }
        putClip (scope == 0 ? clipTrack : clipPattern, 0, scope == 0 ? cursorTrack : 0);
    }

    // Tiles the block clipboard over the selection (or from the cursor to the end of the pattern).
    void fillWithBlock()
    {
        auto* p = pat();
        if (p == nullptr || clip.cells.empty()) return;
        int r0, r1, t0, t1;
        if (selActive) selRect (r0, r1, t0, t1);
        else { r0 = cursorRow; r1 = p->numRows - 1; t0 = cursorTrack; t1 = juce::jmin (song.numTracks - 1, cursorTrack + clip.tracks - 1); }
        mutate ([&] (Pattern& pp)
        {
            for (int r = r0; r <= r1; ++r)
                for (int t = t0; t <= t1; ++t)
                    pp.at (r, t) = clip.cells[(size_t) (((r - r0) % clip.rows) * clip.tracks + ((t - t0) % clip.tracks))];
        });
    }


    // Transposes notes by instrument: the current one, or every instrument when allInst is set.
    void transposeScope (int scope, int semis, bool allInst)
    {
        auto* p = pat();
        if (p == nullptr) return;
        int r0 = 0, r1 = p->numRows - 1, t0 = 0, t1 = song.numTracks - 1;
        if (scope == 0) t0 = t1 = cursorTrack;
        else if (scope == 2) region (r0, r1, t0, t1);
        // "Current instrument" also has to work on a track that plays several instruments: a note without an instrument number
        // counts as the track's own instrument, and when no note in the range belongs to the selected instrument at all, every
        // note in the range is moved (otherwise the key would seem to do nothing).
        auto instOf = [this] (const Cell& c, int t) { return c.inst >= 0 ? c.inst : song.tracks[song.leaderOf (t)].inst; };
        if (scope == 2) allInst = true;   // a selected block: you chose the notes yourself, so all of them move, whatever instrument they use
        if (! allInst)
        {
            bool any = false;
            for (int r = r0; r <= r1 && ! any; ++r)
                for (int t = t0; t <= t1; ++t)
                    if (p->at (r, t).note >= 0 && instOf (p->at (r, t), t) == currentInst) { any = true; break; }
            if (! any) allInst = true;
        }
        mutate ([&] (Pattern& pp)
        {
            for (int r = r0; r <= r1; ++r)
                for (int t = t0; t <= t1; ++t)
                {
                    auto& c = pp.at (r, t);
                    if (c.note >= 0 && (allInst || instOf (c, t) == currentInst)) c.note = juce::jlimit (0, 119, c.note + semis);
                }
        });
    }

    // what: 0 = whole cell, 1 = volume + effect columns, 2 = effect only
    void deleteCellParts (int what)
    {
        mutate ([&] (Pattern& pp)
        {
            auto& c = pp.at (cursorRow, cursorTrack);
            if (what == 0) c = Cell {};
            if (what == 1) c.vol = kNone;
            if (what >= 1) { c.fx = 0; c.fxVal = 0; }
        });
        advance();
    }

    // Ctrl+Up: copies the last value found above in the current column.
    void repeatLast()
    {
        mutate ([&] (Pattern& pp)
        {
            auto& c = pp.at (cursorRow, cursorTrack);
            for (int r = cursorRow - 1; r >= 0; --r)
            {
                const auto& s = pp.at (r, cursorTrack);
                if (field == 0 && s.note != kNone) { c.note = s.note; if (c.inst < 0) c.inst = s.inst; return; }
                if (field >= 1 && field <= 2 && s.inst != kNone) { c.inst = s.inst; return; }
                if (field >= 3 && field <= 4 && s.vol != kNone) { c.vol = s.vol; return; }
                if (field >= 5 && s.fx != 0) { c.fx = s.fx; c.fxVal = s.fxVal; return; }
            }
        });
        advance();
    }

    void insertLine()
    {
        mutate ([&] (Pattern& pp)
        {
            for (int t = 0; t < song.numTracks; ++t)
            {
                for (int r = pp.numRows - 1; r > cursorRow; --r) pp.at (r, t) = pp.at (r - 1, t);
                pp.at (cursorRow, t) = Cell {};
            }
        });
    }

    void deleteLineAbove()
    {
        mutate ([&] (Pattern& pp)
        {
            for (int t = 0; t < song.numTracks; ++t)
            {
                for (int r = cursorRow - 1; r < pp.numRows - 1; ++r) pp.at (r, t) = pp.at (r + 1, t);
                pp.at (pp.numRows - 1, t) = Cell {};
            }
        });
        cursorRow--;
        notifyView();
    }

    void clearPattern()
    {
        mutate ([&] (Pattern& p) { std::fill (p.cells.begin(), p.cells.end(), Cell {}); });
    }

    // Edits the shown pattern as one undoable step (used by the piano roll).
    void edit (const std::function<void (Pattern&)>& f) { mutate (f); }
    // The same for any pattern (a piano roll that is bound to one clip): the grid's undo covers it (Snap remembers the pattern number).
    void editAt (int patIndex, const std::function<void (Pattern&)>& f)
    {
        if (patIndex < 0 || patIndex >= (int) song.patterns.size()) return;
        auto& p = song.patterns[(size_t) patIndex];
        undoorder::note (this);
        undoStack.push_back ({ patIndex, p.numRows, p.cells, mpeLanesOf (p) });
        if (undoStack.size() > 64) undoStack.erase (undoStack.begin());
        redoStack.clear();
        {
            const juce::ScopedLock sl (song.lock);
            bool hasMpe = false;
            for (auto& l : p.lanes) hasMpe |= isMpeLane (l.param);
            f (p);
            if (hasMpe) pruneMpeLanes (song, p);
        }
        repaint();
    }
    bool canUndoEdit() const { return ! undoStack.empty(); }
    bool canRedoEdit() const { return ! redoStack.empty(); }
    // The selected block (rows / tracks, inclusive), or false when there is no selection.
    bool getSelection (int& r0, int& r1, int& t0, int& t1) const { if (! selActive) return false; selRect (r0, r1, t0, t1); return true; }

    void undo() { if (! undoorder::mine (this, false)) return; if (! undoStack.empty()) undoorder::undone (this); swapHistory (undoStack, redoStack); }
    void redo() { if (! undoorder::mine (this, true)) return; if (! redoStack.empty()) undoorder::redone (this); swapHistory (redoStack, undoStack); }

    // The track a note held on the MIDI keyboard sounds on (-1: not held).
    int heldMidiTrack (int note) const { for (auto& h : heldMidi) if (h.note == note) return h.track; return -1; }

    // Recording MPE expression: while the song plays in record mode, the pitch bend (semitones), pressure (0..1) and slide movement (-1..1)
    // of a held MIDI note are written as automation points on that note's track, at the position the song is playing. Releasing the note
    // sets them back to neutral (see recordRelease), so the next note starts clean.
    void recordExpression (int note, float bendSemis, float pressure, float slide)
    {
        for (auto& h : heldMidi)
        {
            if (h.note != note) continue;
            auto* p = pat();
            if (! h.fill || ! h.live || p == nullptr || h.ord != orderIndex) return;
            if (! (engine.isPlaying() && ! engine.isLive() && follow && lastPlayFocus >= 0 && lastPlayOrder == orderIndex)) return;
            const float row = (float) juce::jlimit (0.0, (double) p->numRows - 0.01, (double) lastPlayFocus + juce::jlimit (0.0, 0.99, lastPlayFrac));
            const float pos = juce::jmax (row, (float) h.row);
            const int lead = song.leaderOf (h.track);
            const juce::ScopedLock sl (song.lock);
            const int col = juce::jlimit (0, kMpeLaneCols - 1, h.track - lead);
            putLanePoint (*p, lead, mpeLaneParam (col, 0), pos, juce::jlimit (0.0f, 1.0f, bendSemis / (2.0f * kMpeLaneBendRange) + 0.5f), 0.5f);
            putLanePoint (*p, lead, mpeLaneParam (col, 1), pos, juce::jlimit (0.0f, 1.0f, pressure), 0.0f);
            putLanePoint (*p, lead, mpeLaneParam (col, 2), pos, juce::jlimit (0.0f, 1.0f, slide * 0.5f + 0.5f), 0.5f);
            return;
        }
    }

    // The pressure of a held computer key (0.3.269, a Hall-effect keyboard) into the pattern, like recordExpression: the pressure lane of the note's column. A note that is never pushed leaves no lane.
    bool recordKeyPressure (int code, int note, float pressure)
    {
        for (auto& h : heldKeys)
        {
            if (h.code != code || h.note != note) continue;
            auto* p = pat();
            if (! h.fill || ! h.live || p == nullptr || h.ord != orderIndex || (! h.pushed && pressure < 0.01f)) return false;
            if (! (engine.isPlaying() && ! engine.isLive() && follow && lastPlayFocus >= 0 && lastPlayOrder == orderIndex)) return false;
            h.pushed = true;
            const float row = (float) juce::jlimit (0.0, (double) p->numRows - 0.01, (double) lastPlayFocus + juce::jlimit (0.0, 0.99, lastPlayFrac));
            const int lead = song.leaderOf (h.track);
            const juce::ScopedLock sl (song.lock);
            putLanePoint (*p, lead, mpeLaneParam (juce::jlimit (0, kMpeLaneCols - 1, h.track - lead), 1), juce::jmax (row, (float) h.row), juce::jlimit (0.0f, 1.0f, pressure), 0.0f);
            return true;
        }
        return false;
    }
    const auto& heldKeyNotes() const { return heldKeys; }
    std::function<int (int)> onKeyStrike;   // a note key went down: how hard, 1 .. 127 (-1: not known, the note plays at full as always)

    // 0.3.266: the sustain pedal holds a note whose key came up. Entered step by step, it counts no longer as a note of the chord.
    void midiPedalHolds (int note) { for (auto& h : heldMidi) if (h.note == note) { h.pedal = true; if (! h.live) h.fill = false; } }
    // Where a movement that is recorded now goes (record mode on, the song plays and the pattern follows it)
    bool recordPlace (int& patIndex, float& row)
    {
        auto* p = pat();
        if (p == nullptr || ! editMode || ! (engine.isPlaying() && ! engine.isLive() && follow && lastPlayFocus >= 0 && lastPlayOrder == orderIndex)) return false;
        patIndex = song.order[(size_t) orderIndex];
        row = (float) juce::jlimit (0.0, (double) p->numRows - 0.01, (double) lastPlayFocus + juce::jlimit (0.0, 0.99, lastPlayFrac));
        return true;
    }

    void testFrame() { createComponentSnapshot (getLocalBounds()); }
    void releaseMidi() { const auto h = heldMidi; for (auto& n : h) midiNote (n.note, 0, false); }
    // Mirrors a note arriving from a MIDI keyboard
    void midiNote (int note, int velocity, bool on)
    {
        if (! on)
        {
            for (size_t i = 0; i < heldMidi.size(); ++i)
                if (heldMidi[i].note == note) { engine.previewOff (heldMidi[i].track, note); recordRelease (heldMidi[i]); heldMidi.erase (heldMidi.begin() + (long) i); break; }
            return;
        }
        const int origTrack = cursorTrack;
        const bool recPlaying = editMode && field == 0 && engine.isPlaying() && ! engine.isLive() && follow && lastPlayFocus >= 0 && lastPlayOrder == orderIndex;
        const int track = chordColumn (recPlaying);   // polyphonic recording: a chord goes into the note columns side by side
        if (recPlaying) cursorRow = lastPlayFocus;
        heldMidi.push_back ({ 0, track, note, editMode && field == 0 });
        heldMidi.back().row = cursorRow; heldMidi.back().ord = orderIndex; heldMidi.back().live = recPlaying;
        cursorTrack = track;
        enterNote (note, velocity);
        cursorTrack = origTrack;
    }

    //==========================================================================
    void paint (juce::Graphics& g) override
    {
        const double paintStart = juce::Time::getMillisecondCounterHiRes();
        ++dbgPaintCount; if (dbgLastPaint > 0) dbgMaxGap = juce::jmax (dbgMaxGap, paintStart - dbgLastPaint); dbgLastPaint = paintStart;
        bool switchedHere = false;
        const auto th = Config::get().theme();
        const auto& cfg = Config::get();
        g.fillAll (th.patBg);
        if (hScroll.getMaximumRangeLimit() != (double) juce::jmax (song.numTracks, 1) || hScroll.getCurrentRangeStart() != (double) firstTrack || hScroll.getCurrentRangeSize() != (double) visibleTracks()) updateScroll();   // (tracks added or removed: the scroll bar follows)
        const bool live = engine.isLive();
        const bool followAny = ! live && engine.isPlaying() && follow;  // the view follows the play position (either mode)
        const bool followPlay = followAny && smooth;                    // smooth: the whole pattern glides under a fixed bar
        // ConScroll: while following playback the previous / next pattern flow in above and below the playing one. With Smooth off this
        // needs the active row in the middle (otherwise there is no room above the first row).
        const bool flow = followAny && conScroll && (smooth || cfg.centerRow);
        calm = false;
        const int numOrders = (int) song.order.size();
        const bool loopPat = engine.loopPattern.load();
        auto patOf = [&] (int ord) -> Pattern*
        {
            if (ord < 0 || ord >= numOrders) return nullptr;
            const int pi = song.order[(size_t) ord];
            return pi >= 0 && pi < (int) song.patterns.size() ? &song.patterns[(size_t) pi] : nullptr;
        };
        // The song no longer loops: past the last order / before the first there is nothing (-1), so no wrapped pattern is drawn.
        const bool loopSong = ! engine.endOnWrap;   // "Loop song" on: after the last pattern the first one follows (and the last one comes before the first)
        auto nextOrd = [&] (int ord) { return loopPat || numOrders < 1 ? ord : (ord + 1 < numOrders ? ord + 1 : (loopSong ? 0 : -1)); };
        auto prevOrd = [&] (int ord) { return loopPat || numOrders < 1 ? ord : (ord > 0 ? ord - 1 : (loopSong ? numOrders - 1 : -1)); };

        // While following playback the position comes from the audio engine (order + row + exact fraction, extrapolated to now). Running past
        // the end of a pattern simply continues in the next one, so the switch happens here, a moment before the engine reports it.
        int playingRow = engine.getRow();
        double glideFrac = 0.0, stepEase = 0.0;   // stepEase: step mode, 1 right after the row changed, eases to 0 (see below)
        // Smooth on: the pattern glides under a fixed bar. Smooth off: the same extrapolated position is used but only its whole row, so the
        // notes jump up exactly when the song reaches the next row (in sync with the BPM) instead of when the engine's slower row counter updates.
        if (followAny)
        {
            Engine::PlayPos pp;
            int ord = engine.getOrderPos();
            if (engine.readPlayPos (pp) && patOf (pp.order) != nullptr)
            {
                // the last row of the song: stay on it (never run on into the first pattern again)
                // Time of this frame: the display refresh (v-sync) that asked for it, not the moment the paint happens to run, so a slow or
                // late paint does not make the glide step unevenly (uneven steps look like blur / judder).
                // Step mode: a frame painted now is shown at the next display refresh, so the row is chosen for that moment - the notes then
                // jump on the display frame closest to the true row time instead of up to a whole frame late.
                const double nowMs = paintStart + (followPlay ? 0.0 : vblankInterval);
                calm = ! followPlay && pp.rowMs < 60.0; // steps at a high row rate: only the text changes, the row styling stays uniform
                if (dbgRecord && ! followPlay && (pp.order * 1000 + pp.row + (int) (pp.frac + (nowMs - pp.ms) / juce::jmax (1.0, pp.rowMs))) != dbgLastRow)
                {
                    dbgLastRow = pp.order * 1000 + pp.row + (int) (pp.frac + (nowMs - pp.ms) / juce::jmax (1.0, pp.rowMs));
                    dbgStep.push_back (paintStart); dbgStepMs = pp.rowMs;
                }
                if (dbgRecord && followPlay && dbgA.size() < 2000)
                {
                    dbgA.push_back (pp.order * 1000.0 + pp.row + pp.frac + (paintStart - pp.ms) / juce::jmax (1.0, pp.rowMs));
                    dbgB.push_back (pp.order * 1000.0 + pp.row + pp.frac + (nowMs - pp.ms) / juce::jmax (1.0, pp.rowMs));
                }
                const double pos = juce::jlimit (0.0, pp.ending ? 0.999 : 2.0, pp.frac + (nowMs - pp.ms) / juce::jmax (1.0, pp.rowMs));
                const int whole = (int) pos;
                if (g.getClipBounds().getBottom() > headerH) stepKey = (long long) pp.order * 100000 + pp.row + whole;   // (a paint of the headers alone shows no row)
                ord = pp.order; playingRow = pp.row + whole; glideFrac = followPlay ? pos - whole : 0.0;
                // Step mode, easier on the eyes: the rows still change exactly on the beat, but the pattern slides up the last row in a few
                // frames (at most 90 ms, half a row at most) instead of jumping, so the eye can follow it. Not at very fast row rates.
                if (softStep && ! followPlay && pp.rowMs >= 70.0)
                {
                    const double into = (pos - whole) * pp.rowMs, easeMs = juce::jmin (90.0, 0.55 * pp.rowMs);
                    if (into < easeMs) { const double x = into / easeMs; stepEase = 1.0 - x * x * (3.0 - 2.0 * x); }
                }
                for (int guard = 0; guard < 4; ++guard)
                {
                    auto* po = patOf (ord);
                    if (po == nullptr || playingRow < po->numRows) break;
                    const int n = nextOrd (ord);
                    if (n < 0) { playingRow = po->numRows - 1; break; }
                    playingRow -= po->numRows; ord = n;
                }
            }
            if (orderIndex != ord) { orderIndex = ord; orderSyncPending = true; switchedHere = true; }
        }
        auto* p = pat();
        if (p == nullptr) return;

        g.setFont (font);
        // Active row locked to the middle: after a plain click the clicked step is the edit position, but the pattern stays where it was
        // (viewFocus) until the cursor moves some other way.
        if (viewFocus >= 0 && (cursorRow != viewFocusCursor || ! Config::get().centerRow)) viewFocus = -1;
        const int focus = followAny ? juce::jlimit (0, p->numRows - 1, playingRow) : (viewFocus >= 0 ? juce::jlimit (0, p->numRows - 1, viewFocus) : cursorRow);
        if (followAny) { lastPlayFocus = focus; lastPlayOrder = orderIndex; lastPlayFrac = glideFrac; }
        const int playRow = ! live && engine.isPlaying() && (followAny || engine.getOrderPos() == orderIndex) ? (followAny ? playingRow : engine.getRow()) : -1;

        const int vis = visibleTracks();
        const int lastT = juce::jmin (song.numTracks, firstTrack + vis + 1);
        const int areaTop = headerH, areaH = getHeight() - headerH - scrollH;
        int bandTop = syncScroll (focus, followAny, areaTop, areaH, p->numRows);
        if (followPlay) bandTop = areaTop + juce::jmax (0, ((areaH - rowH) / 2) / rowH) * rowH; // while playing the bar never moves
        paintFocus = focus; paintBandTop = bandTop;

        // Virtual rows: row `vr` counted from the first row of the shown pattern. Before / after it come the previous / next patterns of the
        // song (the same one again when looping), so the pattern flows on continuously while it plays.
        struct VR { Pattern* p = nullptr; int ord = 0, r = 0, base = 0; };
        auto resolve = [&] (int vr) -> VR
        {
            if (vr >= 0 && vr < p->numRows) return { p, orderIndex, vr, 0 };
            if (! flow) return {};
            int ord = orderIndex, base = 0;
            Pattern* pp = p;
            for (int guard = 0; guard < 16; ++guard)
            {
                if (vr >= base + pp->numRows) { base += pp->numRows; ord = nextOrd (ord); pp = patOf (ord); }
                else if (vr < base) { ord = prevOrd (ord); pp = patOf (ord); if (pp != nullptr) base -= pp->numRows; }
                else return { pp, ord, vr - base, base };
                if (pp == nullptr) return {};
            }
            return {};
        };

        // Everything below the header (rows, chord marks, automation) glides up by a fraction of a row between two row changes: the whole
        // pattern area is drawn in a translated, clipped coordinate system, so all parts move together.
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        const int shift = followPlay ? (int) (juce::jlimit (0.0, 0.999, glideFrac) * rowH) : -(int) std::lround (stepEase * rowH);
        paintShift = shift;
        const float part = testScale > 0.0f && followPlay ? (float) (juce::jlimit (0.0, 0.999, glideFrac) * rowH) - (float) shift : 0.0f;   // (the films, painted larger: between two pixels)
        const int above = bandTop - areaTop;
        const int below = areaTop + areaH - (bandTop + bandH) + shift;
        double t1;
        {
        juce::Graphics::ScopedSaveState glide (g);
        g.reduceClipRegion (0, areaTop, getWidth(), areaH);
        g.setOrigin (0, -shift);
        if (part > 0.0f) g.addTransform (juce::AffineTransform::translation (0.0f, -part));
        // following playback: no row carries a highlight; the fixed band drawn below marks the play position instead
        const int rowPlay = followPlay ? -1 : playRow;
        auto drawV = [&] (int vr, int y, bool band)
        {
            const auto v = resolve (vr);
            if (v.p != nullptr) drawRow (g, th, *v.p, v.r, y, rowH, band, rowPlay, lastT, v.ord);
        };
        for (int i = 1; i * rowH <= above + 2 * rowH; ++i) drawV (focus - i, bandTop - i * rowH, false);
        // (step mode while the pattern slides: the active row is drawn on its fixed place afterwards, nothing is drawn for it here)
        if (shift >= 0) drawV (focus, bandTop, ! followPlay);
        for (int i = 1; (i - 1) * rowH < below; ++i) drawV (focus + i, bandTop + bandH + (i - 1) * rowH, false);

        // segments of the song that are on screen (the shown pattern and, while playing, its neighbours)
        std::vector<VR> segs;
        if (flow)
        {
            int v = focus - above / rowH - 2;
            const int vEnd = focus + below / rowH + 2;
            for (int guard = 0; guard < 16 && v <= vEnd; ++guard)
            {
                const auto sg = resolve (v);
                if (sg.p == nullptr) break;
                segs.push_back (sg);
                v = sg.base + sg.p->numRows;
            }
        }
        else segs.push_back ({ p, orderIndex, 0, 0 });

        if (flow)
        {
            // pattern borders
            // a thick solid line in a colour that stands out from the pattern background in every theme, a soft glow around it, and a tag
            // with the number of the pattern that starts there
            const auto edge = contrastOn (th.accent2, th.patBg).withAlpha (1.0f);
            g.setFont (uiFont (10.0f, true));
            for (auto& sg : segs)
            {
                const int y = bandTop + (sg.base - focus) * rowH + (! followPlay && sg.base > focus ? bandH - rowH : 0);   // (step mode: the active row may be taller)
                g.setGradientFill (juce::ColourGradient (edge.withAlpha (0.0f), 0.0f, (float) y - 10, edge.withAlpha (0.28f), 0.0f, (float) y, false));
                g.fillRect (0, y - 10, getWidth(), 10);
                g.setGradientFill (juce::ColourGradient (edge.withAlpha (0.28f), 0.0f, (float) y, edge.withAlpha (0.0f), 0.0f, (float) y + 10, false));
                g.fillRect (0, y, getWidth(), 10);
                g.setColour (edge);
                g.fillRect (0, y - 2, getWidth(), 4);
                if (sg.ord >= 0 && sg.ord < (int) song.order.size())
                {
                    const auto tag = juce::Rectangle<int> (getWidth() - 86, y + 3, 80, 14);
                    g.setColour (edge);
                    tk::sqFill (g, tag.toFloat(), 3.0f);
                    g.setColour (contrastOn (th.patBg, edge));
                    g.drawText ("PATTERN " + juce::String::formatted ("%02d", song.order[(size_t) sg.ord]), tag, juce::Justification::centred, false);
                }
            }
            g.setFont (font); // the cursor band below draws its text with the grid font

        }
        if (followPlay)   // (also with ConScroll off: the bar is what marks the play position in smooth mode)
        {
            // The play position is the same fixed band as the cursor row when stopped. The rows slide through it: inside the glide
            // coordinates the bar sits `shift` lower, and shows the text of the row that is leaving and the one that is arriving.
            juce::Graphics::ScopedSaveState bar (g);
            if (part > 0.0f) { juce::Path clip; clip.addRectangle (0.0f, (float) (bandTop + shift) + part, (float) getWidth(), (float) bandH); g.reduceClipRegion (clip); }
            else g.reduceClipRegion (0, bandTop + shift, getWidth(), bandH);
            g.fillAll (th.patBg); // solid base, then the band shape exactly as it looks when stopped, then the rows' text on top of it
            paintBand (g, th, 4.0f, (float) (bandTop + shift) + part, (float) getWidth() - 8, (float) bandH);
            for (int k = 0; k < 2; ++k)
            {
                const auto v = resolve (focus + k);
                if (v.p != nullptr) drawRowRaw (g, th, *v.p, v.r, bandTop + k * bandH, bandH, false, -1, lastT, true, v.ord != orderIndex);
            }
        }
        if (shift < 0 && ! followPlay)   // the active row never moves: it is drawn on its own place over the sliding rows
        {
            juce::Graphics::ScopedSaveState fixedRow (g);
            g.reduceClipRegion (0, bandTop + shift, getWidth(), bandH);
            g.fillAll (th.patBg);
            const auto v = resolve (focus);
            if (v.p != nullptr) drawRow (g, th, *v.p, v.r, bandTop + shift, rowH, true, rowPlay, lastT, v.ord);
        }
        t1 = juce::Time::getMillisecondCounterHiRes();

        // chord track marks, drawn as small pills over the row numbers
        g.setFont (uiFont (10.0f, true));
        for (auto& sg : segs)
            for (auto& m : sg.p->chords)
            {
                const int y = bandTop + (m.row + sg.base - focus) * rowH;
                if (y + rowH < areaTop + shift || y > areaTop + areaH + shift) continue;
                const auto pill = juce::Rectangle<float> (1.5f, (float) y + 2.0f, (float) rowNumW - 3.0f, (float) rowH - 4.0f);
                g.setColour (th.accent2.withAlpha (0.92f));
                tk::sqFill (g, pill, 4.0f);
                g.setColour (th.card);
                g.drawText (chordName (m), pill.toNearestInt(), juce::Justification::centred, false);
            }
        if (cfg.showAutomation)
            for (auto& sg : segs)
            {
                paintFocus = focus - sg.base; // rowTopOf() then maps this pattern's rows to where they are on screen
                drawAutomation (g, th, *sg.p, areaTop, areaH + shift, sg.base == 0);
            }
        paintFocus = focus;
        }
        const double t2 = juce::Time::getMillisecondCounterHiRes();
        drawHeader (g, th, cfg, lastT);
        drawStretchOverlay (g, th);
        drawMoveOverlay (g, th);
        const double t3 = juce::Time::getMillisecondCounterHiRes();
        profRows = t1 - t0; profAuto = t2 - t1; profHead = t3 - t2;
        if (dbgRecord && dbgCost.size() < 4000) dbgCost.push_back ({ t3 - paintStart, profRows, profAuto, profHead });
        paintCostAvg += 0.1 * ((t3 - paintStart) - paintCostAvg);
        if (switchedHere) dbgPaintMs = juce::Time::getMillisecondCounterHiRes() - paintStart;
    }
    bool calm = false;           // step mode with fast rows (< 60 ms): no fading of the in-between rows
    double paintCostAvg = 2.0;   // smoothed cost of one paint (ms)

    void resized() override
    {
        hScroll.setBounds (0, getHeight() - scrollH, getWidth(), scrollH);
        updateColW();
        updateScroll();
    }

    // Right-click in the pattern: a small menu for the selection (or, without one, for the clicked track). The selection stays as it is.
    std::function<void()> onMixChanged;   // a track was muted / soloed or got an effect here: the owner refreshes the mixer

    void showCellMenu (int row, int track)
    {
        int r0, r1, t0, t1;
        const bool inSel = selActive && (selRect (r0, r1, t0, t1), row >= r0 && row <= r1 && track >= t0 && track <= t1);
        if (! inSel)   // outside a selection: the menu is about the clicked cell's track
        {
            selActive = false;
            if (! Config::get().centerRow) cursorRow = row;
            cursorTrack = track; field = 0;
            r0 = r1 = row; t0 = t1 = track;
            notifyView();
        }
        // the tracks the menu acts on (every track that has a column in the range)
        std::vector<int> leads;
        for (int t = t0; t <= t1; ++t) { const int l = song.leaderOf (t); if (leads.empty() || leads.back() != l) leads.push_back (l); }
        bool allOn = true, allSolo = true;
        for (int l : leads) { allOn = allOn && ! song.tracks[l].mute; allSolo = allSolo && song.tracks[l].solo; }

        juce::PopupMenu m, fx;
        m.addItem (1, "On", true, allOn);
        m.addItem (2, "Solo", true, allSolo);
        m.addSeparator();
        m.addItem (3, "Cut", inSel);
        m.addItem (4, "Copy", inSel);
        m.addItem (5, "Paste", ! clip.cells.empty());
        m.addSeparator();
        for (int k = 1; k < kNumEffects; ++k) fx.addItem (100 + k, effectDef (k).name);
        fx.addSeparator();
        fx.addItem (99, "Remove all effects of the track");
        m.addSubMenu ("Track effect", fx);

        juce::Component::SafePointer<TrackerGrid> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options(), [safe, leads, allOn, allSolo, inSel, r0, t0] (int id)
        {
            if (safe == nullptr || id == 0) return;
            auto& g = *safe;
            if (id == 1 || id == 2)
            {
                const juce::ScopedLock sl (g.song.lock);
                for (int l : leads) { if (id == 1) g.song.tracks[l].mute = allOn; else g.song.tracks[l].solo = ! allSolo; }
            }
            else if (id == 3) g.copySel (true);
            else if (id == 4) g.copySel (false);
            else if (id == 5)
            {
                if (inSel) { g.cursorRow = r0; g.cursorTrack = t0; }   // paste at the top-left corner of the selection
                g.paste();
            }
            else if (id == 99 || id > 100)
            {
                const juce::ScopedLock sl (g.song.lock);
                for (int l : leads)
                {
                    auto& tr = g.song.tracks[l];
                    if (id == 99) { for (auto& s : tr.fx) resetSlot (s, 0); continue; }
                    for (auto& s : tr.fx) if (s.type == 0) { resetSlot (s, id - 100); break; }   // the first free slot
                }
            }
            if ((id == 1 || id == 2 || id >= 99) && g.onMixChanged) g.onMixChanged();
            g.repaint();
        });
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        if (e.mods.isAltDown() && ! e.mods.isCtrlDown() && ! e.mods.isPopupMenu())
        {
            int r, t, f, r0, r1, t0, t1;
            region (r0, r1, t0, t1);
            if (hitTest (e.x, e.y, r, t, f) && r >= r0 && r <= r1 && t >= t0 && t <= t1)
            {
                moving = true; moveStartR = r; moveStartT = t; moveStartF = f; moveDR = moveDT = 0;
                repaint();
                return;
            }
        }
        if (e.mods.isCtrlDown() && ! e.mods.isPopupMenu() && selActive)
        {
            const int hit = stretchHandleAt (e.position);
            if (hit >= 0)
            {
                int r0, r1, t0, t1; selRect (r0, r1, t0, t1);
                stretching = true; stretchEdge = hit; stretchRow = hit == 1 ? r1 : r0;
                repaint();
                return;
            }
        }
        if (e.y < headerH && e.x >= rowNumW)
        {
            const int ht = firstTrack + (int) ((e.x - rowNumW) / colW);
            if (ht >= 0 && ht < song.numTracks)
            {
                const int leader = song.leaderOf (ht);
                const auto h = groupRect (leader);
                const auto btn = headerButtons (h);
                if (e.getNumberOfClicks() >= 2 && ! e.mods.isPopupMenu() && e.y >= 22 && e.y < 42)   // double-click the name: type a new one
                {
                    InlineNameEditor::show (*this, h.toNearestInt().withTrimmedTop (18).withHeight (20).reduced (3, 0), song.tracks[leader].name,
                                            [safe = juce::Component::SafePointer<TrackerGrid> (this), leader] (const juce::String& nm)
                    {
                        if (safe == nullptr || leader >= kMaxTracks) return;
                        { const juce::ScopedLock sl (safe->song.lock); safe->song.tracks[leader].name = nm; }
                        if (safe->onMixChanged) safe->onMixChanged();
                        safe->repaint();
                    });
                    return;
                }
                if (e.y < 22 && onMixRoute)   // the coloured band: which mixer channel does this track play through?
                {
                    cursorTrack = ht; notifyView();
                    onMixRoute (leader);
                    return;
                }
                if (btn.cols && ! e.mods.isPopupMenu())
                {
                    if (btn.plus.contains (e.position)) { if (onAddColumn) onAddColumn (leader); return; }
                    if (btn.minus.contains (e.position)) { if (onRemoveColumn) onRemoveColumn (leader); return; }
                }
                if (btn.volShown && ! e.mods.isPopupMenu() && btn.vol.contains (e.position))
                {
                    cursorTrack = ht; notifyView();
                    auto pop = std::make_unique<TrackVolPopup> (song, leader, [safe = juce::Component::SafePointer<TrackerGrid> (this)] { if (safe != nullptr && safe->onMixChanged) safe->onMixChanged(); });
                    juce::CallOutBox::launchAsynchronously (std::move (pop), localAreaToGlobal (btn.vol.toNearestInt()), nullptr);
                    return;
                }
                if (btn.eqShown && ! e.mods.isPopupMenu() && btn.eq.contains (e.position))
                {
                    cursorTrack = ht; notifyView();
                    if (onEq) onEq (leader);
                    return;
                }
                if (btn.shown && ! e.mods.isPopupMenu())
                {
                    const auto p = e.position;
                    if (btn.autom.contains (p))
                    {
                        autoEdit[leader] = ! autoEdit[leader];
                        if (autoEdit[leader] && autoSel[leader] == 0 && onPickAutomation) onPickAutomation (leader);
                        repaint();
                        return;
                    }
                    if (btn.roll.contains (p)) { cursorTrack = ht; notifyView(); if (onPianoRoll) onPianoRoll (leader); return; }
                }
                cursorTrack = ht; field = 0; selActive = false;
                notifyView();
                if (autoEdit[leader] && ! e.mods.isPopupMenu() && e.y > 42) { if (onPickAutomation) onPickAutomation (leader); return; }
                if ((e.mods.isPopupMenu() || e.y > 42) && onTrackMenu) onTrackMenu (leader);   // the instrument line and below
            }
            return;
        }
        if (e.x >= rowNumW && e.y >= headerH && e.y < getHeight() - scrollH)
        {
            const int ct = juce::jlimit (0, song.numTracks - 1, firstTrack + (int) ((float) (e.x - rowNumW) / colW));
            const int lead = song.leaderOf (ct);
            if (autoEdit[lead] && autoSel[lead] > 0) { automationMouseDown (e, lead); return; }
        }
        int r, t, f;
        if (! hitTest (e.x, e.y, r, t, f)) return;
        if (e.mods.isPopupMenu()) { pendingClickRow = -1; showCellMenu (r, t); return; }   // right-click: the menu; the selection is left alone
        const int clickedRow = r;
        // With the active row locked to the middle, pressing only picks the column / field (a drag then selects without moving the pattern);
        // releasing without a drag moves the active row to the clicked step so it can be edited (see mouseUp).
        pendingClickRow = -1;
        if (Config::get().centerRow) { r = cursorRow; pendingClickRow = clickedRow; }
        cursorRow = r; cursorTrack = t; field = f;
        selActive = false;
        selR1 = clickedRow; selT1 = t;    // a selection always starts at the clicked step, wherever the view scrolls to afterwards
        selDragging = false;
        notifyView();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (moving)
        {
            int r, t, f, r0, r1, t0, t1;
            if (auto* pp = pat(); pp != nullptr && hitTest (e.x, e.y, r, t, f, true))
            {
                region (r0, r1, t0, t1);
                moveDR = juce::jlimit (-r0, pp->numRows - 1 - r1, r - moveStartR);
                moveDT = juce::jlimit (-t0, song.numTracks - 1 - t1, t - moveStartT);
                repaint();
            }
            return;
        }
        if (stretching)
        {
            int r, t, f, r0, r1, t0, t1;
            if (hitTest (e.x, e.y, r, t, f, true))
            {
                selRect (r0, r1, t0, t1);
                stretchRow = stretchEdge == 1 ? juce::jmax (r, r0) : juce::jmin (r, r1);
                repaint();
            }
            return;
        }
        if (autoDrag.leader >= 0) { automationMouseDrag (e); return; }
        int r, t, f;
        lastDragPos = e.getPosition();
        if (! hitTest (e.x, e.y, r, t, f, true)) return;
        if (r != selR1 || t != selT1 || selActive)
        {
            selActive = true; selDragging = true;
            // above / below the pattern the auto-scroll (dragTick) takes over, so the selection scrolls along at a steady speed
            const bool outside = e.y < headerH || e.y >= getHeight() - scrollH;
            if (! outside)
            {
                selR2 = r;
                if (! Config::get().centerRow) cursorRow = r;
            }
            selT2 = t;
            cursorTrack = t;
            ensureVisible();
            repaint();
        }
    }

    // While a selection is being dragged: pull the view along when the mouse is above / below the pattern, and keep the end of the selection
    // under the mouse when the view moves some other way (mouse wheel).
    void dragTick()
    {
        auto* p = pat();
        if (! selDragging || ! selActive || p == nullptr) return;
        const int areaTop = headerH, areaBot = getHeight() - scrollH;
        const int y = lastDragPos.y;
        int step = 0;
        if (y < areaTop) step = -(1 + (areaTop - y) / juce::jmax (1, rowH));
        else if (y >= areaBot) step = 1 + (y - areaBot) / juce::jmax (1, rowH);
        if (step != 0 && ! (engine.isPlaying() && follow))
        {
            if (Config::get().centerRow)
            {
                cursorRow = juce::jlimit (0, p->numRows - 1, cursorRow + step);
                const int half = juce::jmax (1, (areaBot - areaTop) / juce::jmax (1, rowH) / 2);
                selR2 = juce::jlimit (0, p->numRows - 1, cursorRow + (step > 0 ? half : -half));
            }
            else
            {
                selR2 = juce::jlimit (0, p->numRows - 1, selR2 + step);
                cursorRow = selR2;
            }
        }
        else
        {
            int r, t, f;
            if (hitTest (lastDragPos.x, juce::jlimit (areaTop, areaBot - 1, y), r, t, f, true)) selR2 = r;
        }
        if (lastDragPos.x < rowNumW) selT2 = juce::jmax (0, selT2 - 1);
        else if (lastDragPos.x >= getWidth()) selT2 = juce::jmin (song.numTracks - 1, selT2 + 1);
        cursorTrack = selT2;
        ensureVisible();
        repaint();
    }
    bool selDragging = false;
    int pendingClickRow = -1;
    int viewFocus = -1, viewFocusCursor = -1;   // see paint(): where the pattern stays after clicking a step
    juce::Point<int> lastDragPos;
    double lastDragTickMs = 0.0;

    void mouseUp (const juce::MouseEvent&) override
    {
        selDragging = false;
        if (pendingClickRow >= 0)
        {
            if (! selActive && ! engine.isLive() && ! (engine.isPlaying() && follow))
            {
                // the cursor goes to the clicked step (edit position, drawn there) without moving the pattern / the active bar; the bar follows
                // the cursor when something is typed or the cursor is moved (see paint, keyPressed, mutate)
                viewFocus = viewFocus >= 0 ? viewFocus : cursorRow;
                cursorRow = pendingClickRow; viewFocusCursor = cursorRow;
                selActive = false; selR1 = selR2 = cursorRow; selT1 = selT2 = cursorTrack;
                notifyView();
            }
            pendingClickRow = -1;
        }
        autoDrag.leader = -1; autoDrag.curveSeg = -1;
        if (stretching) { stretching = false; applyStretch(); repaint(); }
        if (moving)
        {
            moving = false;
            if (moveDR == 0 && moveDT == 0) // Alt + plain click: jump the active bar to that step so it can be edited
            {
                if (! Config::get().centerRow) cursorRow = moveStartR;
                cursorTrack = moveStartT; field = moveStartF;
                selActive = false; selR1 = moveStartR; selT1 = moveStartT;
                notifyView();
            }
            else applyMove();
            repaint();
        }
    }

    void modifierKeysChanged (const juce::ModifierKeys&) override { repaint(); } // shows / hides the stretch handles with Ctrl

    // ---- Ctrl + drag a corner handle of the selection to stretch (or squeeze) its rows ----
    static constexpr float kHandle = 9.0f;
    // Handles at the top-right and bottom-right corners of the selection, drawn just inside it. Returns false when they are not on screen.
    bool stretchHandles (juce::Rectangle<float>& top, juce::Rectangle<float>& bot) const
    {
        if (! selActive) return false;
        int r0, r1, t0, t1; selRect (r0, r1, t0, t1);
        if (t1 < firstTrack) return false;
        const float xr = (float) rowNumW + (float) (t1 + 1 - firstTrack) * colW - 1.0f;
        if (xr > (float) getWidth() + 1.0f) return false;
        const float yTop = (float) (rowTopOf (r0) - paintShift), yBot = (float) (rowTopOf (r1) + rowHtOf (r1) - paintShift);
        top = { xr - kHandle - 1.0f, yTop + 1.0f, kHandle, kHandle };
        bot = { xr - kHandle - 1.0f, yBot - kHandle - 1.0f, kHandle, kHandle };
        return true;
    }
    int stretchHandleAt (juce::Point<float> p) const // 0 = top handle, 1 = bottom handle, -1 = none
    {
        juce::Rectangle<float> t, b;
        if (! stretchHandles (t, b)) return -1;
        if (b.expanded (4.0f).contains (p)) return 1;
        if (t.expanded (4.0f).contains (p)) return 0;
        return -1;
    }

    void applyStretch()
    {
        int r0, r1, t0, t1; selRect (r0, r1, t0, t1);
        const int n0 = stretchEdge == 1 ? r0 : stretchRow, n1 = stretchEdge == 1 ? stretchRow : r1;
        const int L = r1 - r0 + 1, L2 = n1 - n0 + 1;
        if (L < 2 || L2 < 2 || L2 == L) return;
        mutate ([&] (Pattern& p)
        {
            const int cols = t1 - t0 + 1;
            std::vector<Cell> src ((size_t) (L * cols));
            for (int i = 0; i < L; ++i) for (int c = 0; c < cols; ++c) src[(size_t) (i * cols + c)] = p.at (r0 + i, t0 + c);
            for (int r = juce::jmin (r0, n0); r <= juce::jmin (juce::jmax (r1, n1), p.numRows - 1); ++r)
                for (int t = t0; t <= t1; ++t) p.at (r, t) = Cell {};
            for (int i = 0; i < L; ++i)
            {
                const int j = n0 + (int) std::lround ((double) i * (L2 - 1) / (L - 1));
                if (j < 0 || j >= p.numRows) continue;
                for (int c = 0; c < cols; ++c)
                {
                    const auto& cell = src[(size_t) (i * cols + c)];
                    if (! cell.isEmpty()) p.at (j, t0 + c) = cell;
                }
            }
        });
        selR1 = n0; selR2 = n1;
    }

    void drawStretchOverlay (juce::Graphics& g, const Theme& th)
    {
        const bool ctrl = juce::ModifierKeys::currentModifiers.isCtrlDown();
        juce::Rectangle<float> top, bot;
        if (! (ctrl || stretching || devHandles) || ! stretchHandles (top, bot)) return;
        const int hot = stretching ? stretchEdge : -1;
        g.saveState();
        g.reduceClipRegion (0, headerH, getWidth(), getHeight() - headerH - scrollH);
        int r0, r1, t0, t1; selRect (r0, r1, t0, t1);
        if (stretching)
        {
            const int n0 = stretchEdge == 1 ? r0 : stretchRow, n1 = stretchEdge == 1 ? stretchRow : r1;
            const float x0 = (float) rowNumW + (float) (t0 - firstTrack) * colW, x1 = (float) rowNumW + (float) (t1 + 1 - firstTrack) * colW - 1.0f;
            const float y0 = (float) (rowTopOf (n0) - paintShift), y1 = (float) (rowTopOf (n1) + rowHtOf (n1) - paintShift);
            const auto box = juce::Rectangle<float> (x0, y0, x1 - x0, y1 - y0);
            g.setColour (th.accent2.withAlpha (0.14f)); g.fillRect (box);
            g.setColour (th.accent2); g.drawRect (box, 1.5f);
            const int L = r1 - r0 + 1, L2 = n1 - n0 + 1;
            g.setFont (uiFont (11.0f, true));
            const auto txt = juce::String (L) + " > " + juce::String (L2) + " rows   x" + juce::String ((double) L2 / juce::jmax (1, L), 2);
            const auto tb = juce::Rectangle<float> (juce::jmin (x1 - 120.0f, (float) getWidth() - 124.0f), juce::jlimit (headerH + 2.0f, (float) getHeight() - 40.0f, y1 + 4.0f), 120.0f, 17.0f);
            g.setColour (th.card.withAlpha (0.92f)); tk::sqFill (g, tb, 5.0f);
            g.setColour (th.accent2); g.drawText (txt, tb.toNearestInt(), juce::Justification::centred);
        }
        for (int i = 0; i < 2; ++i)
        {
            const auto r = i == 0 ? top : bot;
            g.setColour (th.accent2.withAlpha (hot == i ? 1.0f : 0.92f)); tk::sqFill (g, r, 2.0f);
            g.setColour (th.card); tk::sqDraw (g, r.reduced (0.5f), 2.0f, 1.2f);
            g.setColour (th.card); g.drawLine (r.getX() + 2.5f, r.getCentreY(), r.getRight() - 2.5f, r.getCentreY(), 1.2f);
        }
        g.restoreState();
    }
    // ---- Alt + drag the box around the selection (or the cursor cell) to move those steps to another row / track ----
    bool moving = false;
    int moveStartR = 0, moveStartT = 0, moveStartF = 0, moveDR = 0, moveDT = 0;

    juce::Rectangle<float> blockRect (int r0, int r1, int t0, int t1, int dr, int dt) const
    {
        const float x0 = (float) rowNumW + (float) (t0 + dt - firstTrack) * colW, x1 = (float) rowNumW + (float) (t1 + dt + 1 - firstTrack) * colW - 1.0f;
        const float y0 = (float) (rowTopOf (r0 + dr) - paintShift), y1 = (float) (rowTopOf (r1 + dr) + rowHtOf (r1 + dr) - paintShift);
        return { x0, y0, x1 - x0, y1 - y0 };
    }

    void applyMove()
    {
        const int dr = moveDR, dt = moveDT;
        moveDR = moveDT = 0;
        if (dr == 0 && dt == 0) return;
        int r0, r1, t0, t1; region (r0, r1, t0, t1);
        mutate ([&] (Pattern& p)
        {
            const int rows = r1 - r0 + 1, cols = t1 - t0 + 1;
            std::vector<Cell> src ((size_t) (rows * cols));
            for (int i = 0; i < rows; ++i) for (int c = 0; c < cols; ++c) { auto& cell = p.at (r0 + i, t0 + c); src[(size_t) (i * cols + c)] = cell; cell = Cell {}; }
            for (int i = 0; i < rows; ++i) for (int c = 0; c < cols; ++c) p.at (r0 + dr + i, t0 + dt + c) = src[(size_t) (i * cols + c)];
        });
        selActive = r1 > r0 || t1 > t0 || selActive;
        if (selActive) { selR1 = r0 + dr; selR2 = r1 + dr; selT1 = t0 + dt; selT2 = t1 + dt; }
        cursorRow = juce::jlimit (0, pat()->numRows - 1, cursorRow + dr);
        cursorTrack = juce::jlimit (0, song.numTracks - 1, cursorTrack + dt);
        notifyView();
    }

    void drawMoveOverlay (juce::Graphics& g, const Theme& th)
    {
        if (! moving && ! juce::ModifierKeys::currentModifiers.isAltDown()) return;
        if (juce::ModifierKeys::currentModifiers.isCtrlDown() || stretching) return;
        int r0, r1, t0, t1; region (r0, r1, t0, t1);
        g.saveState();
        g.reduceClipRegion (0, headerH, getWidth(), getHeight() - headerH - scrollH);
        const auto src = blockRect (r0, r1, t0, t1, 0, 0);
        g.setColour (th.accent.withAlpha (moving ? 0.5f : 0.9f)); tk::sqDraw (g, src.reduced (0.5f), 2.0f, moving ? 1.0f : 1.6f);
        if (! moving) { g.setColour (th.accent.withAlpha (0.10f)); tk::sqFill (g, src, 2.0f); }
        else
        {
            const auto dst = blockRect (r0, r1, t0, t1, moveDR, moveDT);
            g.setColour (th.accent2.withAlpha (0.20f)); tk::sqFill (g, dst, 2.0f);
            g.setColour (th.accent2); tk::sqDraw (g, dst.reduced (0.5f), 2.0f, 1.6f);
            g.setFont (uiFont (11.0f, true));
            const auto txt = (moveDR >= 0 ? "+" : "") + juce::String (moveDR) + " rows   " + (moveDT >= 0 ? "+" : "") + juce::String (moveDT) + " tracks";
            const auto tb = juce::Rectangle<float> (juce::jlimit (2.0f, (float) getWidth() - 152.0f, dst.getX()), juce::jlimit (headerH + 2.0f, (float) getHeight() - 40.0f, dst.getBottom() + 4.0f), 150.0f, 17.0f);
            g.setColour (th.card.withAlpha (0.92f)); tk::sqFill (g, tb, 5.0f);
            g.setColour (th.accent2); g.drawText (txt, tb.toNearestInt(), juce::Justification::centred);
        }
        g.restoreState();
    }

    bool stretching = false, devHandles = false;
    int stretchEdge = 1, stretchRow = 0;
    // dev: select a block and stretch its bottom edge to row n1 (returns nothing; inspect the pattern afterwards)
    void devSelect (int r0, int r1, int t0, int t1) { selActive = true; selR1 = r0; selR2 = r1; selT1 = t0; selT2 = t1; }
    void devMove (int dr, int dt) { moveDR = dr; moveDT = dt; applyMove(); }
    void devStretch (int n1) { stretchEdge = 1; stretchRow = n1; applyStretch(); }
    // dev (test): a plain click on a step through the real mouse handlers (the step is looked up on screen first, so the grid must have been painted).
    // Returns false when the step is not visible. devBarRow: the row the active bar is on, as of the last paint.
    bool devClickStep (int row, int track, int fld)
    {
        const int x = (int) ((float) rowNumW + (float) (track - firstTrack) * colW + 8.0f + (float) fieldChar[fld] * charW);
        for (int y = headerH; y < getHeight() - scrollH; ++y)
        {
            int r = -1, t = -1, f = -1;
            if (! hitTest (x, y, r, t, f) || r != row || t != track) continue;
            const auto pt = juce::Point<float> ((float) x, (float) y);
            auto mk = [&] { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), pt, juce::ModifierKeys(), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, this, this,
                                                      juce::Time::getCurrentTime(), pt, juce::Time::getCurrentTime(), 1, false); };
            mouseDown (mk());
            mouseUp (mk());
            return true;
        }
        return false;
    }
    int devBarRow() const { return paintFocus; }

    void mouseMove (const juce::MouseEvent& e) override
    {
        hoverX = e.x; hoverY = e.y;
        {
            auto cur = juce::MouseCursor::NormalCursor;
            if (e.mods.isCtrlDown() && selActive && stretchHandleAt (e.position) >= 0) cur = juce::MouseCursor::UpDownResizeCursor;
            else if (e.mods.isAltDown() && ! e.mods.isCtrlDown())
            {
                int r, t, f, r0, r1, t0, t1; region (r0, r1, t0, t1);
                if (hitTest (e.x, e.y, r, t, f) && r >= r0 && r <= r1 && t >= t0 && t <= t1) cur = juce::MouseCursor::DraggingHandCursor;
            }
            setMouseCursor (cur);
        }
        const int ct = juce::jlimit (0, juce::jmax (0, song.numTracks - 1), firstTrack + (int) ((float) juce::jmax (0, e.x - rowNumW) / colW));
        if (autoEdit[song.leaderOf (ct)]) repaint();
    }

    void mouseExit (const juce::MouseEvent&) override { hoverX = hoverY = -1; repaint(); }

    // What an effect command does, as a tooltip over the effect field of a cell (0.3.116: FastTracker commands, see FxCmd.h)
    juce::String getTooltip() override
    {
        int r = 0, t = 0, f = 0;
        if (hoverX < 0 || ! hitTest (hoverX, hoverY, r, t, f) || f < 5) return {};
        auto* p = pat();
        if (p == nullptr || r < 0 || r >= p->numRows || t < 0 || t >= kMaxTracks) return {};
        const auto& c = p->at (r, t);
        return fxc::describe (c.fx, c.fxVal);
    }

    // Rows to move for a wheel movement: scrollStep rows per notch (a notch is about 0.47 in JUCE's units); small touchpad movements add up.
    int scrollStep = 4;
    float wheelAcc = 0.0f;
    int wheelRows (float deltaY)
    {
        wheelAcc += deltaY * (float) scrollStep * 2.1f;
        const int d = (int) wheelAcc;
        wheelAcc -= (float) d;
        return d;
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (e.mods.isCtrlDown() && onZoom && w.deltaY != 0.0f) { onZoom (w.deltaY > 0 ? 1 : -1); return; }
        auto* p = pat();
        if (p == nullptr) return;
        if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
        {
            firstTrack = juce::jlimit (0, juce::jmax (0, song.numTracks - 1), firstTrack - (int) std::round ((w.deltaX != 0 ? w.deltaX : w.deltaY) * 4));
            updateScroll();
        }
        else if (Config::get().centerRow) // the view is locked to the active row: the wheel moves the cursor instead
        {
            const int d = wheelRows (w.deltaY);
            if (d != 0 && viewFocus >= 0 && ! (engine.isPlaying() && follow)) // a clicked step is the edit position: the wheel only scrolls the view
            {
                viewFocus = juce::jlimit (0, p->numRows - 1, viewFocus - d);
                repaint();
            }
            else if (d != 0 && ! (engine.isPlaying() && follow))
            {
                cursorRow = juce::jlimit (0, p->numRows - 1, cursorRow - d);
                notifyView();
                repaint();
            }
        }
        else
        {
            scrollTop = juce::jlimit (0, p->numRows - 1, scrollTop - wheelRows (w.deltaY));
            repaint();
        }
    }

    // Writes slice notes (baseNote, baseNote + 1, ...) of an instrument into the cursor track, rowsPer rows apart
    void writeSliceNotes (int inst, int baseNote, int count, int rowsPer)
    {
        mutate ([&] (Pattern& p)
        {
            const int t = song.leaderOf (juce::jlimit (0, song.numTracks - 1, cursorTrack));
            for (int i = 0; i < count; ++i)
            {
                const int r = cursorRow + i * rowsPer;
                if (r >= p.numRows) break;
                auto& c = p.at (r, t);
                c.note = juce::jlimit (0, 119, baseNote + i); c.inst = inst; c.prob = 100; c.cond = 0;
            }
        });
        song.tracks[song.leaderOf (juce::jlimit (0, song.numTracks - 1, cursorTrack))].inst = inst;
    }

    // Sets the trigger chance (0..100) and / or condition of the notes in the selection (-1 = leave unchanged)
    void setTrigger (int prob, int cond)
    {
        mutate ([&] (Pattern& p)
        {
            int r0, r1, t0, t1;
            region (r0, r1, t0, t1);
            for (int r = r0; r <= r1; ++r)
                for (int t = t0; t <= t1; ++t)
                {
                    auto& c = p.at (r, t);
                    if (prob >= 0) c.prob = juce::jlimit (0, 100, prob);
                    if (cond >= 0) c.cond = juce::jlimit (0, kNumConds - 1, cond);
                }
        });
    }

    // Runs a pattern-editor command by id (see Shortcuts.h). Returns false when it is not one of ours or does not apply.
    bool runCommand (const juce::String& id)
    {
        if (pat() == nullptr) return false;
        auto done = [] { return true; };
        if (id == "edit.undo") { undo(); return done(); }
        if (id == "edit.redo") { redo(); return done(); }
        if (id == "edit.cut") { copySel (true); return done(); }
        if (id == "edit.copy") { copySel (false); return done(); }
        if (id == "edit.paste") { paste(); return done(); }
        if (id == "edit.selectall") { selectAll(); return done(); }
        if (id == "edit.clear") { if (editMode) { if (selActive) clearSel(); else clearField(); } return done(); }
        if (id == "edit.clearcell") { if (editMode) deleteCellParts (0); return done(); }
        if (id == "edit.clearvolfx") { if (editMode) deleteCellParts (1); return done(); }
        if (id == "edit.clearfx") { if (editMode) deleteCellParts (2); return done(); }
        if (id == "edit.repeatlast") { if (editMode) repeatLast(); return done(); }
        if (id == "edit.insertnote") { if (editMode) insertRow(); return done(); }
        if (id == "edit.insertline") { if (editMode) insertLine(); return done(); }
        if (id == "edit.deletenote") { if (editMode && cursorRow > 0) deleteRowAbove(); return done(); }
        if (id == "edit.deleteline") { if (editMode && cursorRow > 0) deleteLineAbove(); return done(); }
        if (id == "edit.toggle") { setEditMode (! editMode); return done(); }
        if (id.startsWith ("edit.keyoff"))
        {
            if (! (editMode && field == 0)) return false; // outside the note field these keys type normally
            mutate ([&] (Pattern& pp) { pp.at (cursorRow, cursorTrack).note = kNoteOff; });
            advance();
            return done();
        }
        if (id == "nav.up") { moveCursor (-1, 0, false); return done(); }
        if (id == "nav.down") { moveCursor (1, 0, false); return done(); }
        if (id == "nav.left") { moveField (-1); return done(); }
        if (id == "nav.right") { moveField (1); return done(); }
        if (id == "nav.pageup") { moveCursor (-juce::jmax (1, song.lpb), 0, false); return done(); }
        if (id == "nav.pagedown") { moveCursor (juce::jmax (1, song.lpb), 0, false); return done(); }
        if (id == "nav.home") { moveCursor (-100000, 0, false); return done(); }
        if (id == "nav.end") { moveCursor (100000, 0, false); return done(); }
        if (id == "nav.nexttrack") { tabField (1); return done(); }
        if (id == "nav.prevtrack") { tabField (-1); return done(); }
        if (id == "nav.nextpos") { if (onOrderJump) onOrderJump (orderIndex + 1); return done(); }
        if (id == "nav.prevpos") { if (onOrderJump) onOrderJump (orderIndex - 1); return done(); }
        if (id == "nav.firstpos") { if (onOrderJump) onOrderJump (0); return done(); }
        if (id == "nav.lastpos") { if (onOrderJump) onOrderJump (100000); return done(); }
        if (id == "nav.nextpattern" || id == "nav.nextpattern2") { if (onPatternStep) onPatternStep (1); return done(); }
        if (id == "nav.prevpattern" || id == "nav.prevpattern2") { if (onPatternStep) onPatternStep (-1); return done(); }
        if (id == "sel.up") { moveCursor (-1, 0, true); return done(); }
        if (id == "sel.down") { moveCursor (1, 0, true); return done(); }
        if (id == "sel.left") { moveCursor (0, -1, true); return done(); }
        if (id == "sel.right") { moveCursor (0, 1, true); return done(); }
        if (id.startsWith ("track.goto."))
        {
            const int t = id.fromLastOccurrenceOf (".", false, false).getIntValue();
            if (t >= song.numTracks) return false;
            cursorTrack = t; field = 0; selActive = false; notifyView();
            return done();
        }
        if (id.startsWith ("octave.set.")) { octave = id.getTrailingIntValue() - 1; notifyView(); return done(); }
        if (id == "octave.up") { octave = juce::jmin (8, octave + 1); notifyView(); return done(); }
        if (id == "octave.down") { octave = juce::jmax (0, octave - 1); notifyView(); return done(); }
        if (id == "inst.next" || id == "inst.next2") { changeInst (1); return done(); }
        if (id == "inst.prev" || id == "inst.prev2") { changeInst (-1); return done(); }
        if (id == "step.up") { editStep = juce::jmin (64, editStep + 1); notifyView(); return done(); }
        if (id == "step.down") { editStep = juce::jmax (0, editStep - 1); notifyView(); return done(); }
        if (id == "scope.fill") { fillWithBlock(); return done(); }
        if (id.startsWith ("scope."))
        {
            const auto parts = juce::StringArray::fromTokens (id, ".", "");
            if (parts.size() != 3) return false;
            const int scope = parts[1] == "track" ? 0 : parts[1] == "pattern" ? 1 : 2; // track / pattern / block
            const auto& act = parts[2];
            if (act == "instdown") transposeScope (scope, -1, false);
            else if (act == "instup") transposeScope (scope, 1, false);
            else if (act == "alldown") transposeScope (scope, -1, true);
            else if (act == "allup") transposeScope (scope, 1, true);
            else if (act == "cut") copyScope (scope, true);
            else if (act == "copy") copyScope (scope, false);
            else if (act == "paste") pasteScope (scope);
            else return false;
            return done();
        }
        return false;
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        auto* p = pat();
        if (p == nullptr) return false;
        viewFocus = -1;   // a key press brings the active bar to the cursor (after a click the bar stays where it was until then)
        const auto mods = key.getModifiers();
        const bool ctrl = mods.isCtrlDown() || mods.isCommandDown();
        const bool alt = mods.isAltDown();
        const auto ch = juce::CharacterFunctions::toLowerCase (key.getTextCharacter());

        if (auto* e = Shortcuts::get().find (key))
            if (runCommand (e->id) || (onCommand && onCommand (e->id)))
                return true;
        if (ctrl || alt) return false;

        if (editMode && field >= 1)
        {
            if (field == 5)
            {
                int dig = digitKeyValue (key, Config::get().keyLayout);   // (AZERTY: the top-row keys give digits without Shift)
                const bool isDigitKey = (ch >= '0' && ch <= '9') || (dig >= 0 && dig <= 9);
                if (juce::CharacterFunctions::isLetter (ch) || isDigitKey)   // the commands are 0-9 and A-Z (FxCmd.h)
                {
                    const char cmd = isDigitKey ? (char) ('0' + (ch >= '0' && ch <= '9' ? ch - '0' : dig)) : (char) juce::CharacterFunctions::toUpperCase (ch);
                    mutate ([&] (Pattern& pp) { pp.at (cursorRow, cursorTrack).fx = cmd; });
                    field = 6;
                    repaint();
                    return true;
                }
                return noteOffset (ch) >= 0;   // (a value field keeps the note keys it has no use for: they play nothing, also not through the main window)
            }
            int digit = digitKeyValue (key, Config::get().keyLayout);      // AZERTY: the top-row keys give digits without Shift
            if (digit < 0) digit = juce::CharacterFunctions::getHexDigitValue (ch);
            if (digit >= 0) { enterDigit (digit); return true; }
            return noteOffset (ch) >= 0;       // (the same)
        }

        if (ch == '<') return true;

        const int off = noteOffset (ch);
        if (off >= 0)
        {
            const int code = key.getKeyCode();
            const int note = juce::jlimit (0, 119, (octave + 1) * 12 + off);
            for (auto& h : heldKeys)
                if (h.code == code) return true;      // key auto-repeat: the note is already sounding
            keyNote (code, note, -1);
            return true;
        }
        return false;
    }

    // A computer key's note: sounds, and is recorded in edit mode on the note column. Polyphonic (0.3.182): while other recorded keys are held,
    // it goes to the next free note column of the track (see chordColumn), so a chord played on the keys is recorded as a chord.
    void keyNote (int code, int note, int forceInst)
    {
        const int strike = onKeyStrike ? onKeyStrike (code) : -1;
        const bool rec = editMode && field == 0;
        const bool recPlaying = rec && engine.isPlaying() && ! engine.isLive() && follow && lastPlayFocus >= 0 && lastPlayOrder == orderIndex;
        if (recPlaying) { cursorRow = lastPlayFocus; fillRow = lastPlayFocus; }
        const int origTrack = cursorTrack;
        const int track = chordColumn (recPlaying);
        heldKeys.push_back ({ code, track, note, rec });
        heldKeys.back().row = cursorRow; heldKeys.back().ord = orderIndex; heldKeys.back().live = recPlaying;
        fillMs = juce::Time::getMillisecondCounterHiRes();
        cursorTrack = track;
        enterNote (note, strike, forceInst);
        cursorTrack = origTrack;   // (the cursor stays in its column; the chord's other notes are in the columns beside it)
    }

    // Polyphonic recording (MIDI keyboard, and since 0.3.182 the computer keys too): while another recorded note of the cursor's track is still
    // held (a key or a MIDI note), a new note goes to the next free note column of that track, counted from the cursor's column (up to 8; a
    // column that does not exist yet is added). In step entry the chord lands on the row of the notes still held. Returns the column to write in.
    int chordColumn (bool recPlaying)
    {
        if (! (editMode && field == 0)) return cursorTrack;
        const int lead = song.leaderOf (cursorTrack);
        const HeldNote* first = nullptr;
        for (auto* v : { &heldKeys, &heldMidi })
            for (auto& h : *v) if (first == nullptr && h.fill && song.leaderOf (h.track) == lead) first = &h;
        if (first == nullptr) return cursorTrack;
        const int chordRow = first->row;
        auto used = [&] (int t) { for (auto* v : { &heldKeys, &heldMidi }) for (auto& h : *v) if (h.fill && h.track == t) return true; return false; };
        const int cols = song.columnsOf (lead), c0 = cursorTrack - lead;
        int k = -1;
        for (int i = 0; i < cols && k < 0; ++i) { const int c = (c0 + i) % cols; if (! used (lead + c)) k = c; }   // a free column: right of the cursor first
        if (k < 0 && cols >= 8)   // 8 notes sound: the oldest one that only the sustain pedal holds makes room
            for (size_t i = 0; i < heldMidi.size(); ++i)
                if (const auto h = heldMidi[i]; h.pedal && h.fill && song.leaderOf (h.track) == lead)
                { engine.previewOff (h.track, h.note); recordRelease (h); heldMidi.erase (heldMidi.begin() + (long long) i); k = h.track - lead; break; }
        if (k < 0 && cols < 8 && onAddColumnLive) { onAddColumnLive (lead); if (song.columnsOf (lead) > cols) k = cols; }   // all taken: one more column
        if (! recPlaying) cursorRow = chordRow;    // step entry: a chord lands on one row (enterNote moves on afterwards)
        return k >= 0 ? lead + k : cursorTrack;    // (8 notes held: the ninth replaces the cursor's note, as before)
    }

    void clearUndo() { undoStack.clear(); redoStack.clear(); }
    // The tracks were put in another order (0.3.266): the cursor, the held notes and the chosen automation go with their tracks
    void tracksMoved (const TrackRemap& r)
    {
        for (auto* v : { &heldKeys, &heldMidi })
            for (size_t i = v->size(); i-- > 0;) { const int t = r.place ((*v)[i].track); if (t == TrackRemap::kLost) v->erase (v->begin() + (long long) i); else (*v)[i].track = t; }
        std::array<bool, kMaxTracks> ed; std::array<int, kMaxTracks> lt, se;
        for (int t = 0; t < kMaxTracks; ++t) { ed[(size_t) t] = autoEdit[t]; lt[(size_t) t] = autoLaneTrack[t]; se[(size_t) t] = autoSel[t]; }
        for (int t = 0; t < kMaxTracks; ++t)
        {
            const int s = r.source (t); const bool have = s >= 0 && r.place (s) == t;
            autoEdit[t] = have && ed[(size_t) s]; autoSel[t] = have ? se[(size_t) s] : 0;
            const int l = have ? r.place (lt[(size_t) s]) : 0; autoLaneTrack[t] = l == TrackRemap::kLost ? 0 : l;
        }
        const int c = r.place (cursorTrack); cursorTrack = juce::jlimit (0, juce::jmax (0, song.numTracks - 1), c == TrackRemap::kLost ? cursorTrack : c);
        selActive = false; selDragging = false;
        clampCursor(); repaint();
    }

    // Note columns were added (delta > 0) or removed at `at`: the held notes stay on their columns
    void shiftHeld (int at, int delta)
    {
        for (auto* v : { &heldKeys, &heldMidi })
            for (auto& h : *v) if (h.track >= at) h.track = juce::jmax (at, h.track + delta);
    }

    // A note key typed while a plug-in window had the focus (see PluginHost::onBridgeKey). forceInst >= 0: the plug-in instrument that window
    // belongs to; when the cursor track plays another instrument the note is only auditioned on that plug-in and the pattern is left alone.
    void bridgeKey (int code, juce::juce_wchar ch, int forceInst)
    {
        const int off = noteOffset (ch);
        if (off < 0) return;
        for (auto& h : heldKeys) if (h.code == code) return;
        const int note = juce::jlimit (0, 119, (octave + 1) * 12 + off);
        const int trackInst = song.tracks[song.leaderOf (cursorTrack)].inst;
        if (forceInst >= 0 && trackInst != forceInst)
        {
            const float vol = strikeVol (code);
            heldKeys.push_back ({ code, cursorTrack, note, false });
            engine.previewNote (cursorTrack, forceInst, note, vol);
            return;
        }
        keyNote (code, note, forceInst);
    }

    // The computer keyboard plays the selected instrument everywhere (0.3.181): a note key that no editor used (another view, a button, a tool
    // window, an effect plug-in) is played here with the instrument selected in the list, on the cursor track, at the octave of the toolbar. It
    // only sounds: nothing is written. Keyjazz off: only while editing, as in the pattern. The timer lets the note go with the key, as for the grid's own keys.
    static bool isNoteKey (juce::juce_wchar ch) { return noteOffset (juce::CharacterFunctions::toLowerCase (ch)) >= 0; }
    void filmKeyUp (int code)   // dev (LessonFilm.inc): a key that was played with keyNote() is let go
    { for (size_t i = heldKeys.size(); i-- > 0;) if (heldKeys[i].code == code) { engine.previewOff (heldKeys[i].track, heldKeys[i].note); recordRelease (heldKeys[i]); heldKeys.erase (heldKeys.begin() + (long) i); } }
    juce::Rectangle<int> filmTrack (int t) const { return { rowNumW + (int) ((float) (t - firstTrack) * colW), headerH, (int) colW, getHeight() - headerH - scrollH }; }
    void testReleaseKeys() { for (auto& h : heldKeys) engine.previewOff (h.track, h.note); heldKeys.clear(); }   // (tests: the keys are never really down)
    bool auditionKey (int code, juce::juce_wchar ch)
    {
        const int off = noteOffset (juce::CharacterFunctions::toLowerCase (ch));
        if (off < 0 || currentInst < 0 || currentInst >= (int) song.instruments.size()) return false;
        for (auto& h : heldKeys) if (h.code == code) return true;   // (auto-repeat: the note is already sounding)
        if (! Config::get().keyjazz && ! editMode) return false;
        const int note = juce::jlimit (0, 119, (octave + 1) * 12 + off);
        const int track = juce::jlimit (0, juce::jmax (0, song.numTracks - 1), cursorTrack);
        const float vol = strikeVol (code);
        heldKeys.push_back ({ code, track, note, false });
        engine.previewNote (track, currentInst, note, vol);
        return true;
    }
    float strikeVol (int code) const { const int v = onKeyStrike ? onKeyStrike (code) : -1; return v > 0 ? juce::jlimit (0.05f, 1.0f, (float) v / 127.0f) : 1.0f; }

    //Called once per display refresh (v-sync) while playing: tracks when the playing row changes so the rows can glide in between
    void vblank()
    {
        ++dbgVblankCount;
        frameTime = juce::Time::getMillisecondCounterHiRes();
        if (lastVblankTime > 0.0 && frameTime - lastVblankTime < 40.0) vblankInterval += 0.05 * ((frameTime - lastVblankTime) - vblankInterval);
        lastVblankTime = frameTime;
        if (! engine.isPlaying() || engine.isLive()) return;
        if (orderSyncPending)
        {
            orderSyncPending = false;
            const double t = juce::Time::getMillisecondCounterHiRes();
            notifyView();
            dbgNotifyMs = juce::Time::getMillisecondCounterHiRes() - t;
        }
        // While another window of ours has the focus (a plug-in editor being used or dragged), full-rate repaints would compete with that
        // window for the message thread. But a paint is cheap (about 2 ms), so the pattern keeps the full display rate unless paints get
        // expensive (a big window or a slow machine): then it drops to every 2nd / 3rd frame.
        if (auto* pe = getPeer(); pe != nullptr && ! pe->isFocused() && paintCostAvg > 4.0 && smooth) // (steps only repaint on a new row anyway: never skip one, or the rows judder)
        {
            const unsigned every = paintCostAvg > 8.0 ? 3 : 2;
            if ((++idleFrames % every) != 0) return;
        }
        // Smooth off (steps): the picture only changes when the song reaches the next row, so only repaint then (like MadTracker 2). The
        // row is judged for the next display refresh, the same way paint() picks it.
        if (follow && ! smooth)
        {
            Engine::PlayPos pp;
            if (engine.readPlayPos (pp))
            {
                const double nowMs = frameTime + vblankInterval;
                const int whole = (int) juce::jlimit (0.0, pp.ending ? 0.999 : 2.0, pp.frac + (nowMs - pp.ms) / juce::jmax (1.0, pp.rowMs));
                const long long key = (long long) pp.order * 100000 + pp.row + whole;
                const double into = (pp.frac + (nowMs - pp.ms) / juce::jmax (1.0, pp.rowMs) - (double) whole) * pp.rowMs;
                const bool easing = softStep && pp.rowMs >= 70.0 && into < juce::jmin (90.0, 0.55 * pp.rowMs) + vblankInterval;   // (the slide into the new row needs a repaint every frame)
                if (key == stepKey && ! easing && frameTime - lastStepPaint < 250.0)
                {
                    repaint (0, 0, getWidth(), headerH);   // the level meters in the track headers keep moving at the full display rate, as in smooth mode
                    return;
                }
                lastStepPaint = frameTime;
            }
        }
        repaint(); // every display refresh
    }
    unsigned idleFrames = 0;
    long long stepKey = -1;      // step mode: the row (order * 100000 + row) the last paint showed
    double lastStepPaint = 0.0;

    // Record mode: holding a note key keeps filling rows. While playing, the note is written into every row the play bar reaches;
    // when stopped, the cursor runs down the pattern at the song's row speed (it stops at the end of the pattern).
    void autoFill (bool playing)
    {
        if (! editMode || field != 0) return;
        std::vector<HeldNote*> down;   // the recorded keys still held: one note, or a chord (one per note column)
        for (auto& k : heldKeys) if (k.fill && (testKeysDown || juce::KeyPress::isKeyCurrentlyDown (k.code))) down.push_back (&k);
        auto* p = pat();
        if (down.empty() || p == nullptr) return;
        if (playing && follow)
        {
            if (lastPlayFocus < 0 || lastPlayOrder != orderIndex || lastPlayFocus == fillRow) return;
            fillRow = lastPlayFocus;
            cursorRow = fillRow; // the note was written once when the key went down; holding it does not repeat it (the release writes a note-off)
            repaint();
            return;
        }
        if (playing || editStep <= 0) return;
        const double now = juce::Time::getMillisecondCounterHiRes();
        const double rowMs = 187.5; // fixed typing speed (5.33 rows/s), independent of the song BPM and lines per beat
        if (now - fillMs < rowMs) return;
        fillMs = now;
        if (cursorRow + editStep >= p->numRows) return;
        // stopped: holding the key repeats the note down the pattern, one step (the "add" value) at a time; a held chord repeats as a chord
        // (0.3.182: every held note in its own column, and the cursor stays in its column)
        const int row = cursorRow, keepTrack = cursorTrack;
        for (auto* h : down)
        {
            cursorRow = row; cursorTrack = h->track;
            enterNote (h->note, -1);   // (moves the cursor on: the last one leaves it one step further)
            h->row = row;              // (a key pressed now joins the chord on this row)
        }
        cursorTrack = keepTrack;
    }
    bool testKeysDown = false;   // (tests: the held keys count as down)
    void testFillStep() { testKeysDown = true; fillMs = 0.0; autoFill (false); testKeysDown = false; }   // (tests: one step of holding the keys, stopped)

    void timerCallback() override
    {
        if (selDragging)
        {
            const double nowT = juce::Time::getMillisecondCounterHiRes();
            if (nowT - lastDragTickMs >= 45.0) { lastDragTickMs = nowT; dragTick(); }
        }
        pollRightModifiers();
        if (const int at = orderIndex * 100000 + cursorRow * 100 + cursorTrack; at != spokenAt)   // (nothing happens here unless a screen reader is listening)
        {
            spokenAt = at;
            if (hasKeyboardFocus (true) && ! engine.isPlaying()) if (auto* h = getAccessibilityHandler()) h->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
        }
        // Playback ended (stop button or the end of the song): the cursor and the shown pattern stay where the play bar was
        const bool playingNow = engine.isPlaying() && ! engine.isLive();
        if (wasPlaying && ! playingNow && follow && lastPlayFocus >= 0)
        {
            orderIndex = lastPlayOrder; cursorRow = lastPlayFocus;
            lastPlayFocus = -1;
            notifyView();
        }
        wasPlaying = playingNow;
        autoFill (playingNow);
        for (size_t i = heldKeys.size(); i-- > 0;)
            if (! juce::KeyPress::isKeyCurrentlyDown (heldKeys[i].code))
            {
                engine.previewOff (heldKeys[i].track, heldKeys[i].note);
                recordRelease (heldKeys[i]);
                heldKeys.erase (heldKeys.begin() + (long) i);
            }
        if (engine.isPlaying() && ! engine.isLive() && follow && ! isShowing() && orderIndex != engine.getOrderPos())
        {
            orderIndex = engine.getOrderPos();
            notifyView();
        }
        // Only repaint when something can have changed: playback, level meters, or a slow safety refresh while idle
        float levels = 0.0f;
        for (int t = 0; t < song.numTracks; ++t) levels += engine.getTrackLevel (t);
        const bool active = engine.isPlaying() || levels > 0.0f || lastLevels > 0.0f;
        const auto now = juce::Time::getMillisecondCounter();
        lastLevels = levels;
        if (engine.isPlaying() && ! engine.isLive()) return; // v-sync callback repaints while playing
        if (active || now - lastIdlePaint > 400) { lastIdlePaint = now; repaint(); }
    }

public:
    double profRows = 0, profAuto = 0, profHead = 0; // last paint timings (ms), for --bench-paint
private:
public:
    double dbgNotifyMs = 0, dbgPaintMs = 0, dbgMaxGap = 0, dbgLastPaint = 0;
    int dbgPaintCount = 0, dbgVblankCount = 0;
    double lastVblankTime = 0.0, vblankInterval = 16.7;   // measured display refresh interval (ms)
    double frameTime = 0.0;                 // time of the latest display refresh (set in vblank())
    struct DbgCost { double all, rows, autom, head; };
    std::vector<DbgCost> dbgCost;   // --test-fps: the cost of every paint
    bool dbgRecord = false;
    int dbgLastRow = -1;
    double dbgStepMs = 0;
    std::vector<double> dbgStep;            // step mode: paint time of every row change, for --test-fps
    std::vector<double> dbgA, dbgB;         // glide position per paint, from paint time (A) and from the v-sync time (B), for --test-fps
private:
    bool orderSyncPending = false, wasPlaying = false;
    int lastPlayFocus = -1, lastPlayOrder = 0;
    double lastPlayFrac = 0.0;   // how far into that row the song was when the grid last painted
    float lastLevels = 0.0f;
    juce::uint32 lastIdlePaint = 0;
    juce::VBlankAttachment vblankAttachment { this, [this] { vblank(); } };
    struct Snap { int pat; int rows; std::vector<Cell> cells; std::vector<AutoLane> mpe; };   // mpe: the recorded MPE envelopes (undo covers them with the notes)
    static std::vector<AutoLane> mpeLanesOf (const Pattern& p) { std::vector<AutoLane> v; for (auto& l : p.lanes) if (isMpeLane (l.param)) v.push_back (l); return v; }
    struct Clip { int rows = 0, tracks = 0; std::vector<Cell> cells; };
    Clip clipTrack, clipPattern;
    bool rmDown[3] = { false, false, false }, rmUsed[3] = { false, false, false };

    Clip grab (int r0, int r1, int t0, int t1)
    {
        Clip c;
        auto* p = pat();
        if (p == nullptr) return c;
        c.rows = r1 - r0 + 1;
        c.tracks = t1 - t0 + 1;
        for (int r = r0; r <= r1; ++r)
            for (int t = t0; t <= t1; ++t)
                c.cells.push_back (p->at (r, t));
        return c;
    }

    void putClip (const Clip& c, int row, int track)
    {
        if (c.cells.empty() || pat() == nullptr) return;
        mutate ([&] (Pattern& p)
        {
            size_t i = 0;
            for (int r = 0; r < c.rows; ++r)
                for (int t = 0; t < c.tracks; ++t, ++i)
                {
                    const int rr = row + r, tt = track + t;
                    if (rr < p.numRows && tt < song.numTracks) p.at (rr, tt) = c.cells[i];
                }
        });
    }

    // MadTracker plays with the right-hand modifiers: Right-Ctrl = play song, Right-Alt = play pattern,
    // Right-Shift = record pattern. They fire on release, and only if no other key was used with them.
    void pollRightModifiers()
    {
#if JUCE_WINDOWS
        static const int vk[3] = { 0xA3, 0xA5, 0xA1 };
        const bool active = juce::Process::isForegroundProcess();
        for (int i = 0; i < 3; ++i)
        {
            const bool d = active && (GetAsyncKeyState (vk[i]) & 0x8000) != 0;
            if (d && ! rmDown[i]) { rmDown[i] = true; rmUsed[i] = false; }
            if (d && ! rmUsed[i])
                for (int k = 1; k < 255; ++k)
                {
                    if (k == 0x10 || k == 0x11 || k == 0x12 || (k >= 0xA0 && k <= 0xA5)) continue;
                    if ((GetAsyncKeyState (k) & 0x8000) != 0) { rmUsed[i] = true; break; }
                }
            if (! d && rmDown[i])
            {
                rmDown[i] = false;
                if (active && ! rmUsed[i])
                {
                    if (i == 0 && onPlaySong) onPlaySong();
                    if (i == 1 && onPlayPattern) onPlayPattern();
                    if (i == 2) { setEditMode (true); if (onPlayPattern) onPlayPattern(); }
                }
            }
        }
#endif
    }

    static constexpr int headerH = 92, rowNumW = 42, scrollH = 16;   // header: name, instrument, button row
    int rowH = 12, bandH = 12;   // pattern row height (Config::rowScale)
    static constexpr int fieldChar[8] = { 0, 4, 5, 7, 8, 10, 11, 12 };
    static constexpr int fieldLen[8] = { 3, 1, 1, 1, 1, 1, 1, 1 };

    Song& song;
    Engine& engine;
    juce::ScrollBar hScroll;
    juce::Font font { monoFont (11.0f) };
    float charW = 8.0f, colW = 120.0f, baseColW = 120.0f, cellPad = 0.0f;
    int firstTrack = 0;
    int lastEnsuredTrack = -1;
    bool selActive = false;
    int selR1 = 0, selT1 = 0, selR2 = 0, selT2 = 0;
    struct HeldNote { int code, track, note; bool fill = false; int row = -1, ord = -1; bool live = false, pedal = false, pushed = false; }; // row / ord: where the note was recorded
    int fillRow = -1;
    double fillMs = 0.0;
    std::vector<HeldNote> heldKeys, heldMidi; // live notes currently sounding (polyphonic keyjazz)


    // Recording while the song plays: releasing a key writes a note-off ("===") at the row where it was released, so the note is held for as long as the key was.
    void recordRelease (const HeldNote& h)
    {
        auto* p = pat();
        if (! h.fill || ! h.live || h.row < 0 || p == nullptr || h.ord != orderIndex) return; // only while the song plays
        int row;
        if (h.live)
        {
            if (! (engine.isPlaying() && ! engine.isLive() && follow && lastPlayFocus >= 0 && lastPlayOrder == orderIndex)) return;
            row = lastPlayFocus;
        }
        else row = cursorRow;
        if (row <= h.row) row = h.row + 1;                // released within the same step: the note-off goes on the next one
        if (row < p->numRows)                             // expression back to neutral where the note ends (only lanes that were recorded)
        {
            const juce::ScopedLock sl (song.lock);
            const int lead = song.leaderOf (h.track);
            for (auto& l : p->lanes)
                if (l.track == lead && isMpeLane (l.param) && mpeLaneColumn (l.param) == h.track - lead && ! l.points.empty())
                    putLanePoint (*p, lead, l.param, (float) row, mpeLaneKind (l.param) == 1 ? 0.0f : 0.5f, mpeLaneKind (l.param) == 1 ? 0.0f : 0.5f);
        }
        if (row >= p->numRows || p->at (row, h.track).note != kNone) return;
        const int trk = h.track;
        mutate ([&] (Pattern& pp) { pp.at (row, trk).note = kNoteOff; });
        if (! h.live) cursorRow = juce::jmin (p->numRows - 1, row + juce::jmax (0, editStep));
        repaint();
    }

    std::vector<Snap> undoStack, redoStack;
    Clip clip;

public:
    // Row height and cell font size from the display settings (called when they change).
    void setMetrics (float rowScale, float fontScale)
    {
        const int h = juce::jmax (8, (int) std::lround (12.0f * rowScale));
        const float fs = 11.0f * fontScale;
        if (h == rowH && std::abs (fs - fontSize) < 0.01f) return;
        rowH = bandH = h; fontSize = fs;
        font = monoFont (fontSize);
        measureFont();
        repaint();
    }
private:
    float fontSize = 11.0f;
    void measureFont()
    {
        rowCache.clear();
        juce::GlyphArrangement ga;
        ga.addLineOfText (font, "0000000000", 0, 0);
        charW = ga.getBoundingBox (0, -1, true).getWidth() / 10.0f;
        baseColW = 13 * charW + 16;
        colW = baseColW;
        updateColW();
    }

    // Twelve tracks fill the width (wider cells for editing); a narrow window falls back to the natural width and scrolls.
    void updateColW()
    {
        const float avail = (float) (getWidth() - rowNumW);
        colW = juce::jmax (baseColW, avail > 0.0f ? avail / 12.0f : baseColW);
        cellPad = (colW - baseColW) * 0.5f;
    }

    // The view only scrolls when the cursor leaves it (or the wheel is used); selecting a row never recentres it.
    // While the song plays with "Follow" on, the playing row stays mid-view instead.
    int scrollTop = 0, lastCursorSeen = -1;
    bool lastFollowSeen = false;
    int syncScroll (int focus, bool followPlay, int areaTop, int areaH, int numRows)
    {
        const int vis = juce::jmax (1, areaH / rowH);
        if (Config::get().centerRow) // MadTracker style: the active row stays in the middle, the pattern scrolls beneath it
        {
            scrollTop = focus;
            lastCursorSeen = cursorRow; lastFollowSeen = followPlay;
            return areaTop + juce::jmax (0, ((areaH - bandH) / 2) / rowH) * rowH;
        }
        if (followPlay)
        {
            const int half = juce::jmax (0, ((areaH - rowH) / 2) / rowH);
            scrollTop = focus - juce::jmin (half, focus);
        }
        else if (cursorRow != lastCursorSeen || lastFollowSeen)
        {
            if (focus < scrollTop) scrollTop = focus;
            else if (focus > scrollTop + vis - 1) scrollTop = focus - vis + 1;
        }
        lastCursorSeen = cursorRow;
        lastFollowSeen = followPlay;
        scrollTop = juce::jlimit (0, juce::jmax (0, numRows - 1), scrollTop);
        return areaTop + (focus - scrollTop) * rowH;
    }
    int visibleTracks() const { return juce::jmax (1, (int) ((getWidth() - rowNumW) / colW + 0.001f)); }

    void updateScroll()
    {
        hScroll.setRangeLimits (0.0, (double) juce::jmax (song.numTracks, 1));
        hScroll.setCurrentRange ((double) firstTrack, (double) visibleTracks(), juce::dontSendNotification);
    }

    void scrollBarMoved (juce::ScrollBar*, double start) override
    {
        firstTrack = juce::jlimit (0, juce::jmax (0, song.numTracks - 1), (int) std::round (start));
        repaint();
    }

    void ensureVisible()
    {
        const int vis = visibleTracks();
        if (cursorTrack != lastEnsuredTrack)   // only when the cursor moved to another track: a pattern change or playback must not pull a scrolled view back
        {
            if (cursorTrack < firstTrack) firstTrack = cursorTrack;
            if (cursorTrack >= firstTrack + vis) firstTrack = cursorTrack - vis + 1;
            lastEnsuredTrack = cursorTrack;
        }
        firstTrack = juce::jlimit (0, juce::jmax (0, song.numTracks - 1), firstTrack);
        updateScroll();
    }

    void notifyView()
    {
        ensureVisible();
        if (onViewChanged) onViewChanged();
        repaint();
    }

    static juce::String dots (int n) { return juce::String::repeatedString (juce::String::charToString ((juce::juce_wchar) 0xb7), n); }

    static juce::String num (int v, int digits, bool hex)
    {
        return (hex ? juce::String::toHexString (v).toUpperCase() : juce::String (v)).paddedLeft ('0', digits);
    }

    juce::String valText (int v, bool pad, bool forceHex = false) const   // forceHex: the volume column is always hexadecimal
    {
        const auto& cfg = Config::get();
        const bool hex = cfg.hex || forceHex;
        const auto s = num (v, 2, hex);
        if (pad || cfg.showZeroes) return s;
        return hex ? juce::String::toHexString (v).toUpperCase() : juce::String (v);
    }

    // Header block of a track (spans all of its note columns), clipped to the visible area.
    juce::Rectangle<float> groupRect (int leader) const
    {
        const int cols = song.columnsOf (leader);
        float x0 = rowNumW + (leader - firstTrack) * colW, x1 = x0 + cols * colW;
        x0 = juce::jmax ((float) rowNumW, x0);
        x1 = juce::jmin ((float) getWidth(), x1);
        return { x0 + 2, 4.0f, juce::jmax (0.0f, x1 - x0 - 5), (float) headerH - 9 };
    }

    struct HeaderButtons { juce::Rectangle<float> autom, roll, minus, plus, eq, vol; bool shown, cols, eqShown, volShown; };
    static HeaderButtons headerButtons (const juce::Rectangle<float>& h)
    {
        // Three rows: the track name, the instrument, and at the bottom the buttons from left to right: V (volume), EQ, A (automation),
        // piano roll, - and + (note columns). Narrow tracks get slightly smaller buttons; very narrow ones drop A and the piano roll, then V.
        const bool tight = h.getWidth() < 118.0f;
        const float sz = tight ? 14.0f : 16.0f, gap = tight ? 1.0f : 3.0f, y = h.getBottom() - sz - 6.0f;
        HeaderButtons b;
        b.shown = h.getWidth() >= 96.0f;      // A + piano roll
        b.cols = h.getWidth() >= 56.0f;       // - / +
        b.eqShown = h.getWidth() >= 56.0f;
        b.volShown = h.getWidth() >= 72.0f;
        float x = h.getX() + 5.0f;
        auto next = [&] (bool show) { juce::Rectangle<float> r; if (show) { r = { x, y, sz, sz }; x += sz + gap; } return r; };
        b.vol = next (b.volShown);
        b.eq = next (b.eqShown);
        b.autom = next (b.shown);
        b.roll = next (b.shown);
        b.minus = next (b.cols);
        b.plus = next (b.cols);
        return b;
    }

    void drawHeaderStatic (juce::Graphics& g, const Theme& th, const Config& cfg, int lastT)
    {
        g.setColour (th.card);
        g.fillRect (0, 0, getWidth(), headerH);
        g.setColour (th.border);
        g.fillRect (0, headerH - 1, getWidth(), 1);
        g.setFont (uiFont (12.5f, true));
        const int curLeader = song.leaderOf (cursorTrack);
        for (int t = firstTrack; t < lastT; ++t)
        {
            const int leader = song.leaderOf (t);
            if (t != leader && t != firstTrack) continue; // drawn once, with its first visible column
            const auto h = groupRect (leader);
            if (h.getWidth() <= 4.0f) continue;
            const bool cur = leader == curLeader;
            if (th.retro) { g.setColour (cur ? th.accent.withAlpha (0.22f) : th.panel); tk::sqFill (g, h, 6.0f); }
            else
            {
                if (cur) softGlow (g, h, 6.0f, th.accent, 0.55f, 5);
                else softShadow (g, h, 6.0f, th.dark ? 0.5f : 0.07f, 3, 1.0f);
                g.setGradientFill (vGradient (h, cur ? th.accent.withAlpha (0.34f) : th.panel.brighter (th.dark ? 0.08f : 0.02f), cur ? th.accent.withAlpha (0.12f) : th.panel.darker (th.dark ? 0.12f : 0.03f)));
                tk::sqFill (g, h, 6.0f);
                g.setColour (juce::Colours::white.withAlpha (th.dark ? 0.07f : 0.6f));
                g.drawLine (h.getX() + 5, h.getY() + 0.5f, h.getRight() - 5, h.getY() + 0.5f, 1.0f);
            }
            if (cur)
            {
                g.setColour (th.accent.withAlpha (0.8f));
                tk::sqDraw (g, h.reduced (0.5f), 6.0f, 1.0f);
            }
            const auto& tr = song.tracks[leader];
            const auto btn = headerButtons (h);
            {   // the coloured band with the mixer number: the colour of the mixer channel the track plays through
                const int own = mixerNumberOf (song, leader), route = mixerNumberOfRoute (song, leader);
                const auto band = juce::Rectangle<float> (h.getX() + 2.0f, h.getY() + 2.0f, h.getWidth() - 4.0f, 17.0f);
                g.setColour (trackHue (route - 1).withAlpha (tr.mute ? 0.45f : 0.9f));
                tk::sqFill (g, band, 5.0f);
                g.setColour (juce::Colours::black.withAlpha (0.78f));
                g.setFont (uiFont (13.5f, true));
                g.drawText (route != own ? juce::String (own) + juce::String (juce::CharPointer_UTF8 (" \xe2\x86\x92 ")) + juce::String (route) : juce::String (own), band.toNearestInt(), juce::Justification::centred);
                g.setFont (uiFont (12.5f, true));
            }
            g.setColour (tr.mute ? th.textDim.withAlpha (0.6f) : th.text);
            const bool custom = tr.name != trackName (leader) && tr.name.isNotEmpty();
            const auto name = cfg.trackNumbering ? (custom ? num (leader + 1, 2, cfg.hex) + " " + tr.name : trackName (leader))
                                                 : (custom ? tr.name : trackName (leader));
            auto nameR = h.reduced (6, 0).withHeight (17.0f).translated (0, 19.0f);
            g.drawText (name, nameR, juce::Justification::centredLeft, true);
            {
                const int ai = tr.inst;
                const bool has = ai >= 0 && ai < (int) song.instruments.size();
                g.setFont (uiFont (11.0f));
                g.setColour (has ? (cur ? th.accent2 : th.accent2.withAlpha (0.85f)) : th.textDim.withAlpha (0.7f));
                auto tag = has ? juce::String (juce::CharPointer_UTF8 ("\xc2\xbb ")) + num (ai, 2, cfg.hex) + " " + song.instruments[(size_t) ai].name
                               : juce::String (juce::CharPointer_UTF8 ("\xc2\xbb ")) + "none";
                if (has && song.instruments[(size_t) ai].type == Instrument::Plugin && song.instruments[(size_t) ai].plugin.remote) tag << "  (not installed)";
                if (tr.freezeInst >= 0) tag = "[frozen] " + tag;
                if (song.columnsOf (leader) > 1) tag << "   (" << song.columnsOf (leader) << " columns)";
                if (autoEdit[leader])
                {
                    g.setColour (th.accent2);
                    tag = juce::String ("~ ") + (autoSel[leader] > 0 && onParamLabel ? onParamLabel (autoLaneTrack[leader], autoSel[leader] - 1) : juce::String ("click to choose a parameter"));
                }
                g.drawText (tag, h.reduced (8, 0).withTrimmedTop (38.0f).withHeight (16.0f), juce::Justification::centredLeft, true);
                g.setFont (uiFont (12.5f, true));
            }
            if (btn.shown)
            {
                auto box = [&] (const juce::Rectangle<float>& r) { g.setColour (th.raised); tk::sqFill (g, r, 4.0f); g.setColour (th.textDim); tk::sqDraw (g, r.reduced (0.5f), 4.0f, 1.0f); };
                box (btn.roll); box (btn.autom);
                if (autoEdit[leader]) { g.setColour (th.accent); tk::sqFill (g, btn.autom, 4.0f); }
                g.setColour (autoEdit[leader] ? th.accentText : th.text);
                g.setFont (uiFont (11.0f, true));
                g.drawText ("A", btn.autom, juce::Justification::centred);
                if (automationCount (leader) > 0)   // a dot: this track has automation in the shown pattern
                {
                    const auto dot = juce::Rectangle<float> (btn.autom.getRight() - 6.0f, btn.autom.getY() - 2.0f, 7.0f, 7.0f);
                    g.setColour (th.card); g.fillEllipse (dot.expanded (1.0f));
                    g.setColour (th.accent2); g.fillEllipse (dot);
                }
                g.setFont (uiFont (12.5f, true));
                g.setColour (th.text);
                g.setColour (th.text);
                // piano keys glyph
                const auto k = btn.roll.reduced (3.5f, 4.0f);
                g.drawRect (k, 1.0f);
                for (int i = 1; i < 4; ++i) g.drawLine (k.getX() + k.getWidth() * i / 4.0f, k.getY(), k.getX() + k.getWidth() * i / 4.0f, k.getBottom(), 1.0f);
                g.fillRect (k.getX() + k.getWidth() * 0.18f, k.getY(), k.getWidth() * 0.14f, k.getHeight() * 0.6f);
                g.fillRect (k.getX() + k.getWidth() * 0.43f, k.getY(), k.getWidth() * 0.14f, k.getHeight() * 0.6f);
                g.fillRect (k.getX() + k.getWidth() * 0.68f, k.getY(), k.getWidth() * 0.14f, k.getHeight() * 0.6f);
                g.setFont (uiFont (12.5f, true));
            }
            if (btn.volShown)   // "V": opens a small volume fader for the track
            {
                g.setColour (th.raised); tk::sqFill (g, btn.vol, 4.0f);
                g.setColour (th.textDim); tk::sqDraw (g, btn.vol.reduced (0.5f), 4.0f, 1.0f);
                g.setColour (th.text);
                g.setFont (uiFont (10.0f, true));
                g.drawText ("V", btn.vol, juce::Justification::centred);
                g.setFont (uiFont (12.5f, true));
            }
            if (btn.eqShown)
            {
                const bool on = tr.eqOn;
                g.setColour (on ? th.accent : th.raised); tk::sqFill (g, btn.eq, 4.0f);
                g.setColour (on ? th.accent : th.textDim); tk::sqDraw (g, btn.eq.reduced (0.5f), 4.0f, 1.0f);
                g.setColour (on ? th.accentText : th.text);
                g.setFont (uiFont (10.0f, true));
                g.drawText ("EQ", btn.eq, juce::Justification::centred);
                g.setFont (uiFont (12.5f, true));
            }
            if (btn.cols)
            {
                g.setColour (th.raised); tk::sqFill (g, btn.minus, 4.0f); tk::sqFill (g, btn.plus, 4.0f);
                g.setColour (th.textDim); tk::sqDraw (g, btn.minus.reduced (0.5f), 4.0f, 1.0f); tk::sqDraw (g, btn.plus.reduced (0.5f), 4.0f, 1.0f);
                g.setColour (th.text);
                g.setFont (uiFont (13.0f, true));
                g.drawText ("-", btn.minus, juce::Justification::centred);
                g.drawText ("+", btn.plus, juce::Justification::centred);
                g.setFont (uiFont (12.5f, true));
            }
        }
    }

    void drawMeters (juce::Graphics& g, const Theme& th, int lastT)
    {
        for (int t = firstTrack; t < lastT; ++t)
        {
            const int leader = song.leaderOf (t);
            if (t != leader && t != firstTrack) continue;
            const auto h = groupRect (leader);
            if (h.getWidth() <= 4.0f) continue;
            const float lvl = juce::jmin (1.0f, engine.getTrackLevel (leader));
            if (lvl > 0.0f)
            {
                g.setColour (lvl > 0.92f ? th.danger : th.accent2);
                tk::sqFill (g, h.getX() + 6, h.getBottom() - 3.5f, (h.getWidth() - 12) * lvl, 2.0f, 1.0f);
            }
        }
    }

    juce::Image headerImg;
    juce::uint64 headerKey = 0;
    void drawHeader (juce::Graphics& g, const Theme& th, const Config& cfg, int lastT)
    {
        juce::uint64 k = 1469598103934665603ull;
        for (auto c : { th.card, th.border, th.accent, th.accent2, th.panel, th.text, th.textDim, th.raised, th.accentText })
            mix (k, (juce::uint64) c.getARGB());
        mix (k, (juce::uint64) ((th.dark ? 1 : 0) | (th.retro ? 2 : 0) | (cfg.hex ? 4 : 0) | (cfg.trackNumbering ? 8 : 0)));
        mix (k, (juce::uint64) getWidth()); mix (k, (juce::uint64) firstTrack); mix (k, (juce::uint64) lastT);
        mix (k, (juce::uint64) (colW * 16.0f)); mix (k, (juce::uint64) song.numTracks); mix (k, (juce::uint64) song.leaderOf (cursorTrack));
        for (int t = firstTrack; t < lastT; ++t)
        {
            const int leader = song.leaderOf (t);
            const auto& tr = song.tracks[leader];
            mix (k, (juce::uint64) (mixerNumberOf (song, leader) * 64 + mixerNumberOfRoute (song, leader))); mix (k, (juce::uint64) tr.name.hashCode64()); mix (k, (juce::uint64) ((tr.mute ? 1 : 0) | (tr.eqOn ? 2 : 0))); mix (k, (juce::uint64) (tr.inst + 2));
            mix (k, (juce::uint64) song.columnsOf (leader)); mix (k, (juce::uint64) automationCount (leader));
            mix (k, (juce::uint64) ((autoEdit[leader] ? 1 : 0) | (autoSel[leader] << 1) | (autoLaneTrack[leader] << 12)));
            if (autoEdit[leader] && autoSel[leader] > 0 && onParamLabel) mix (k, (juce::uint64) onParamLabel (autoLaneTrack[leader], autoSel[leader] - 1).hashCode64());
            if (tr.inst >= 0 && tr.inst < (int) song.instruments.size()) mix (k, (juce::uint64) song.instruments[(size_t) tr.inst].name.hashCode64());
            mix (k, (juce::uint64) (tr.freezeInst + 2));
            if (tr.inst >= 0 && tr.inst < (int) song.instruments.size()) mix (k, song.instruments[(size_t) tr.inst].plugin.remote ? 7u : 3u);
        }
        const float sc = imageScale();
        if (! headerImg.isValid() || headerKey != k || headerImg.getWidth() != (int) std::lround (getWidth() * sc) || headerImg.getHeight() != (int) std::lround (headerH * sc))
        {
            headerKey = k;
            headerImg = juce::Image (juce::Image::ARGB, (int) std::lround (getWidth() * sc), (int) std::lround (headerH * sc), true);
            juce::Graphics ig (headerImg);
            ig.addTransform (juce::AffineTransform::scale (sc));
            drawHeaderStatic (ig, th, cfg, lastT);
        }
        g.setOpacity (1.0f); // drawImage is scaled by the current colour's alpha
        g.drawImage (headerImg, 0, 0, getWidth(), headerH, 0, 0, headerImg.getWidth(), headerImg.getHeight());
        drawMeters (g, th, lastT);
    }

    // Transparent oscilloscope of the track's output behind its header
    void drawScope (juce::Graphics& g, const Theme& th, juce::Rectangle<float> h, int leader)
    {
        constexpr int span = 1024, len = Engine::kScopeLen;
        float buf[len];
        engine.copyScope (leader, buf, len);
        float peak = 0.0f;
        for (int i = len - span; i < len; ++i) peak = juce::jmax (peak, std::abs (buf[i]));
        if (peak < 0.002f) return;
        // trigger on a rising zero crossing so the picture holds still
        int start = len - span - 1;
        for (int i = len - span - 1; i > 0 && i > len - 2 * span; --i)
            if (buf[i - 1] < 0.0f && buf[i] >= 0.0f) { start = i; break; }
        start = juce::jmin (start, len - span);
        const auto r = h.reduced (3.0f, 3.0f);
        const float cy = r.getCentreY(), amp = r.getHeight() * 0.5f * juce::jlimit (0.25f, 1.0f, peak * 3.0f);
        const float sc = 1.0f / juce::jmax (0.02f, peak);
        juce::Path p;
        for (int i = 0; i < span; ++i)
        {
            const float x = r.getX() + r.getWidth() * (float) i / (float) (span - 1);
            const float y = cy - juce::jlimit (-1.0f, 1.0f, buf[start + i] * sc) * amp;
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (h.toNearestInt());
        g.setColour (th.accent2.withAlpha (0.25f));
        g.strokePath (p, juce::PathStrokeType (3.0f));
        g.setColour (th.accent2.withAlpha (0.7f));
        g.strokePath (p, juce::PathStrokeType (1.2f));
    }

    // ---- automation in the pattern view -----------------------------------------------------------------------
    bool autoEdit[kMaxTracks] {};      // per track (first column): automation editing is on
    int autoLaneTrack[kMaxTracks] {};  // lane track of the chosen parameter (a track, or kInstrumentTrack)
    int autoSel[kMaxTracks] {};        // chosen parameter + 1 (0 = none yet)
    struct AutoDrag { int leader = -1, laneTrack = 0, param = 0, index = -1, curveSeg = -1; float curveT = 0.5f; } autoDrag;
    int paintFocus = 0, paintBandTop = 0, paintShift = 0, hoverX = -1, hoverY = -1;

    // The track column that shows a lane: its own track, or the first track using the instrument of an instrument lane.
    int laneOwner (const AutoLane& l) const
    {
        if (l.track >= 0) return l.track < song.numTracks ? song.leaderOf (l.track) : -1;
        if (l.track == kInstrumentTrack)
        {
            const int unit = (l.param - kPluginParamBase) / kPluginParamStride;
            for (int t = 0; t < song.numTracks; ++t)
                if (! song.tracks[t].joined && song.tracks[t].inst == unit) return t;
        }
        return -1;
    }

    int rowTopOf (int r) const { return r < paintFocus ? paintBandTop - (paintFocus - r) * rowH : (r == paintFocus ? paintBandTop : paintBandTop + bandH + (r - paintFocus - 1) * rowH); }
    int rowHtOf (int r) const { return r == paintFocus ? bandH : rowH; }
    float yOfPos (float pos, int numRows) const
    {
        const int r = juce::jlimit (0, numRows - 1, (int) std::floor (pos));
        return (float) rowTopOf (r) + (float) rowHtOf (r) * (0.5f + (pos - (float) r));
    }
    float posOfY (int y, int numRows) const
    {
        const int bandBot = paintBandTop + bandH;
        int r;
        if (y >= paintBandTop && y < bandBot) r = paintFocus;
        else if (y < paintBandTop) r = paintFocus - (paintBandTop - y + rowH - 1) / rowH;
        else r = paintFocus + (y - bandBot) / rowH + 1;
        r = juce::jlimit (0, numRows - 1, r);
        return juce::jlimit (0.0f, (float) numRows, (float) r + (float) (y - rowTopOf (r)) / (float) rowHtOf (r) - 0.5f);
    }
    float columnX (int leader) const { return (float) rowNumW + (float) (leader - firstTrack) * colW; }
    float columnW (int leader) const { return (float) song.columnsOf (leader) * colW; }
    float xOfValue (int leader, float v) const { return columnX (leader) + 5.0f + juce::jlimit (0.0f, 1.0f, v) * (columnW (leader) - 12.0f); }
    float valueOfX (int leader, int x) const { return juce::jlimit (0.0f, 1.0f, ((float) x - columnX (leader) - 5.0f) / (columnW (leader) - 12.0f)); }

    AutoLane* findAutoLane (Pattern& p, int laneTrack, int param)
    {
        for (auto& l : p.lanes) if (l.track == laneTrack && l.param == param) return &l;
        return nullptr;
    }

    void automationMouseDown (const juce::MouseEvent& e, int leader)
    {
        auto* p = pat();
        if (p == nullptr) return;
        cursorTrack = juce::jlimit (0, song.numTracks - 1, firstTrack + (int) ((float) (e.x - rowNumW) / colW));
        if (onViewChanged) onViewChanged();
        const int laneTrack = autoLaneTrack[leader], param = autoSel[leader] - 1;
        auto* lane = findAutoLane (*p, laneTrack, param);
        int hit = -1;
        if (lane != nullptr)
            for (size_t i = 0; i < lane->points.size(); ++i)
                if (std::abs (xOfValue (leader, lane->points[i].value) - (float) e.x) <= 8.0f && std::abs (yOfPos (lane->points[i].row, p->numRows) - (float) e.y) <= 8.0f) { hit = (int) i; break; }

        // Ctrl + drag on the line bends the segment (double-click straightens it again)
        if (e.mods.isCtrlDown() && ! e.mods.isPopupMenu() && hit < 0)
        {
            if (lane != nullptr && lane->points.size() >= 2)
            {
                const float pos = posOfY (e.y, p->numRows);
                for (size_t i = 0; i + 1 < lane->points.size(); ++i)
                {
                    const auto& a = lane->points[i];
                    const auto& b = lane->points[i + 1];
                    if (pos < a.row || pos > b.row || b.row <= a.row) continue;
                    const float t = (pos - a.row) / (b.row - a.row);
                    const float vAt = a.value + (b.value - a.value) * autoCurveShape (t, a.curve);
                    if (std::abs (xOfValue (leader, vAt) - (float) e.x) > 18.0f) break;
                    if (e.getNumberOfClicks() >= 2)
                    {
                        { const juce::ScopedLock sl (song.lock); lane->points[i].curve = 0.0f; }
                        if (onAutomationChanged) onAutomationChanged();
                        repaint();
                        return;
                    }
                    autoDrag = { leader, laneTrack, param, -1, (int) i, t };
                    return;
                }
            }
            return;
        }
        if (e.mods.isPopupMenu() || e.getNumberOfClicks() >= 2)
        {
            if (hit >= 0)
            {
                {
                    const juce::ScopedLock sl (song.lock);
                    lane->points.erase (lane->points.begin() + hit);
                    if (lane->points.empty())
                        p->lanes.erase (std::remove_if (p->lanes.begin(), p->lanes.end(), [&] (const AutoLane& l) { return l.track == laneTrack && l.param == param; }), p->lanes.end());
                }
                if (onAutomationChanged) onAutomationChanged();
                repaint();
            }
            return;
        }
        if (hit < 0)
        {
            float row = posOfY (e.y, p->numRows);
            if (! e.mods.isShiftDown()) row = std::round (row * 4.0f) / 4.0f;
            const float val = valueOfX (leader, e.x);
            const juce::ScopedLock sl (song.lock);
            if (lane == nullptr) { p->lanes.push_back ({ laneTrack, param, {} }); lane = &p->lanes.back(); }
            auto it = std::find_if (lane->points.begin(), lane->points.end(), [row] (const AutoPoint& q) { return q.row > row; });
            hit = (int) (it - lane->points.begin());
            lane->points.insert (it, { row, val });
        }
        autoDrag = { leader, laneTrack, param, hit };
        if (onAutomationChanged) onAutomationChanged();
        repaint();
    }

    void automationMouseDrag (const juce::MouseEvent& e)
    {
        auto* p = pat();
        if (p == nullptr) return;
        auto* lane = findAutoLane (*p, autoDrag.laneTrack, autoDrag.param);
        if (lane != nullptr && autoDrag.curveSeg >= 0)
        {
            if (autoDrag.curveSeg + 1 < (int) lane->points.size())
            {
                auto& a = lane->points[(size_t) autoDrag.curveSeg];
                const auto& b = lane->points[(size_t) autoDrag.curveSeg + 1];
                if (std::abs (b.value - a.value) > 0.001f)
                {
                    const float frac = (valueOfX (autoDrag.leader, e.x) - a.value) / (b.value - a.value);
                    const juce::ScopedLock sl (song.lock);
                    a.curve = autoCurveFromDrag (autoDrag.curveT, frac);
                }
            }
            hoverX = e.x; hoverY = e.y;
            if (onAutomationChanged) onAutomationChanged();
            repaint();
            return;
        }
        if (lane == nullptr || autoDrag.index < 0 || autoDrag.index >= (int) lane->points.size()) return;
        float row = posOfY (e.y, p->numRows);
        if (! e.mods.isShiftDown()) row = std::round (row * 4.0f) / 4.0f;
        const float lo = autoDrag.index > 0 ? lane->points[(size_t) autoDrag.index - 1].row : 0.0f;
        const float hi = autoDrag.index + 1 < (int) lane->points.size() ? lane->points[(size_t) autoDrag.index + 1].row : (float) p->numRows;
        {
            const juce::ScopedLock sl (song.lock);
            lane->points[(size_t) autoDrag.index].row = juce::jlimit (lo, hi, row);
            lane->points[(size_t) autoDrag.index].value = valueOfX (autoDrag.leader, e.x);
        }
        hoverX = e.x; hoverY = e.y;
        if (onAutomationChanged) onAutomationChanged();
        repaint();
    }

    // Envelopes of the pattern drawn over the track columns: time runs down with the rows, the value runs left to right
    // inside the track's columns. The parameter being edited (track toggle "A") is drawn solid, everything else ghosted.
    void drawAutomation (juce::Graphics& g, const Theme& th, Pattern& p, int areaTop, int areaH, bool tints = true)
    {
        const float yTop = (float) rowTopOf (0), yBot = (float) (rowTopOf (p.numRows - 1) + rowHtOf (p.numRows - 1));
        const int vis = visibleTracks();

        // editing columns get a tint and a value scale
        for (int t = firstTrack; t < juce::jmin (song.numTracks, firstTrack + vis + 1); ++t)
        {
            if (! tints || song.tracks[t].joined || ! autoEdit[t]) continue;
            const float cx = columnX (t), cw = columnW (t);
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (juce::Rectangle<int> (rowNumW, areaTop, getWidth() - rowNumW, areaH));
            g.setColour (th.accent.withAlpha (0.07f));
            g.fillRect (cx, (float) areaTop, cw - 1.0f, (float) areaH);
            g.setColour (th.accent.withAlpha (0.14f));
            for (int q = 0; q <= 4; ++q)
                g.fillRect (xOfValue (t, q / 4.0f), (float) areaTop, 1.0f, (float) areaH);
            if (autoSel[t] > 0 && findAutoLane (p, autoLaneTrack[t], autoSel[t] - 1) == nullptr)
            {
                g.setColour (th.accent2);
                g.setFont (uiFont (12.0f, true));
                g.drawText ("Click to draw the envelope", juce::Rectangle<float> (cx, (float) areaTop + 8.0f, cw, 16.0f), juce::Justification::centred);
            }
        }

        for (const auto& lane : p.lanes)
        {
            if (lane.points.empty()) continue;
            const int leader = laneOwner (lane);
            if (leader < 0 || columnX (leader) + columnW (leader) < (float) rowNumW || columnX (leader) > (float) getWidth()) continue;
            const bool editing = autoEdit[leader];
            const bool selected = editing && lane.track == autoLaneTrack[leader] && lane.param + 1 == autoSel[leader];
            const float lineA = selected ? 0.95f : (editing ? 0.55f : 0.28f);
            const float fillA = selected ? 0.18f : (editing ? 0.07f : 0.035f);
            const float cx = columnX (leader), cw = columnW (leader);

            const auto col = juce::Colour::fromHSV (std::fmod ((float) lane.param * 0.137f, 1.0f), 0.55f, 0.95f, 1.0f);
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (juce::Rectangle<int> ((int) juce::jmax (cx, (float) rowNumW), areaTop,
                                                      (int) (juce::jmin (cx + cw, (float) getWidth()) - juce::jmax (cx, (float) rowNumW)), areaH));
            juce::Path line;
            line.startNewSubPath (xOfValue (leader, lane.points.front().value), yTop);
            for (size_t i = 0; i < lane.points.size(); ++i)
            {
                const auto& pt = lane.points[i];
                if (i > 0 && lane.points[i - 1].curve != 0.0f)
                {
                    const auto& a = lane.points[i - 1];
                    for (int sub = 1; sub < 128; ++sub)
                    {
                        const float t = (float) sub / 128.0f;
                        line.lineTo (xOfValue (leader, a.value + (pt.value - a.value) * autoCurveShape (t, a.curve)), yOfPos (a.row + (pt.row - a.row) * t, p.numRows));
                    }
                }
                line.lineTo (xOfValue (leader, pt.value), yOfPos (pt.row, p.numRows));
            }
            line.lineTo (xOfValue (leader, lane.points.back().value), yBot);

            juce::Path fill (line);
            fill.lineTo (cx + 5.0f, yBot);
            fill.lineTo (cx + 5.0f, yTop);
            fill.closeSubPath();
            g.setColour (col.withAlpha (fillA));
            g.fillPath (fill);
            g.setColour (col.withAlpha (lineA));
            g.strokePath (line, juce::PathStrokeType (selected ? 2.0f : 1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            if (selected)
                for (size_t i = 0; i < lane.points.size(); ++i)
                {
                    const float px = xOfValue (leader, lane.points[i].value), py = yOfPos (lane.points[i].row, p.numRows);
                    const bool act = autoDrag.leader == leader && autoDrag.index == (int) i;
                    g.setColour (th.patBg);
                    g.fillEllipse (px - 5.0f, py - 5.0f, 10.0f, 10.0f);
                    g.setColour (act ? juce::Colours::white : col);
                    g.drawEllipse (px - 5.0f, py - 5.0f, 10.0f, 10.0f, 2.0f);
                }
        }

        // value read-out under the mouse while editing
        if (hoverX >= rowNumW && hoverY >= headerH)
        {
            const int ct = juce::jlimit (0, song.numTracks - 1, firstTrack + (int) ((float) (hoverX - rowNumW) / colW));
            const int leader = song.leaderOf (ct);
            if (autoEdit[leader] && autoSel[leader] > 0 && onParamValueText)
            {
                const float pos = posOfY (hoverY, p.numRows);
                const auto txt = onParamValueText (autoLaneTrack[leader], autoSel[leader] - 1, valueOfX (leader, hoverX)) + "   row " + juce::String (pos, 2);
                g.setFont (uiFont (12.0f, true));
                const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), txt) + 14.0f;
                const float bx = juce::jmin ((float) hoverX + 14.0f, (float) getWidth() - w - 4.0f), by = juce::jmax ((float) areaTop, (float) hoverY - 24.0f);
                g.setColour (th.card.withAlpha (0.92f));
                tk::sqFill (g, bx, by, w, 20.0f, 5.0f);
                g.setColour (th.text);
                g.drawText (txt, juce::Rectangle<float> (bx + 7.0f, by, w - 10.0f, 20.0f), juce::Justification::centredLeft);
            }
        }
    }

    // Rows other than the cursor band are rendered once into an image and re-blitted while their content is unchanged:
    // text drawing dominated the paint cost, and when the song plays the same rows just scroll.
    struct RowCache { juce::Image img; juce::uint64 key = 0; };
    std::map<int, RowCache> rowCache; // key: pattern index * 100000 + row

    // The pixel scale of the cached row and header images (0.3.219): the scale of the screen the window is on, not of the primary screen.
    // With the primary screen at 125 % and the window on a 100 % screen the rows were made at 125 % and shrunk: a line under every row.
    float testScale = 0.0f;
public:
    void testImageScale (float s) { testScale = s; rowCache.clear(); headerImg = {}; }   // dev: the films paint the window larger than the screen does
private:
    float imageScale() const { return testScale > 0.0f ? testScale : juce::jmax (1.0f, juce::Component::getApproximateScaleFactorForComponent (this)); }
public:
    // test hook (0.3.219): the cached image of one row of a pattern at a forced pixel scale
    juce::Image testRowImage (const Theme& th, int pat, int r, int h, float scale)
    {
        if (pat < 0 || pat >= (int) song.patterns.size()) return {};
        testScale = scale; rowCache.clear();
        const int lastT = juce::jmin (song.numTracks, firstTrack + 4);
        auto img = rowImage (th, song.patterns[(size_t) pat], 0, r, h, -1, lastT).img;
        testScale = 0.0f; rowCache.clear();
        return img;
    }
private:

    static void mix (juce::uint64& h, juce::uint64 v) { h = (h ^ v) * 1099511628211ull; h ^= h >> 29; }

    void drawRow (juce::Graphics& g, const Theme& th, Pattern& p, int r, int y, int h, bool band, int playRow, int lastT, int ord = -1)
    {
        if (r < 0 || r >= p.numRows) return;
        if (ord < 0) ord = orderIndex;
        if (band) { drawRowRaw (g, th, p, r, y, h, band, playRow, lastT, false, ord != orderIndex); return; }
        auto& rc = rowImage (th, p, ord, r, h, playRow, lastT);
        g.setOpacity (1.0f); // drawImage is scaled by the current colour's alpha
        g.drawImage (rc.img, 0, y, getWidth(), h, 0, 0, rc.img.getWidth(), rc.img.getHeight());
    }

    // The cached image of a row (rendered when missing / out of date). Also used to prepare the first rows of the NEXT pattern ahead of time.
    RowCache& rowImage (const Theme& th, Pattern& p, int ord, int r, int h, int playRow, int lastT)
    {
        const auto& cfg = Config::get();
        juce::uint64 k = 1469598103934665603ull;
        mix (k, (juce::uint64) th.patBg.getARGB()); mix (k, (juce::uint64) th.patText.getARGB()); mix (k, (juce::uint64) th.accent.getARGB());
        mix (k, (juce::uint64) th.accent2.getARGB()); mix (k, (juce::uint64) th.patBeat.getARGB()); mix (k, (juce::uint64) th.cInst.getARGB());
        mix (k, (juce::uint64) th.cVol.getARGB()); mix (k, (juce::uint64) th.cFx.getARGB()); mix (k, (juce::uint64) th.rowNum.getARGB());
        mix (k, (juce::uint64) th.selection.getARGB()); mix (k, (juce::uint64) th.grid.getARGB()); mix (k, (juce::uint64) th.patDim.getARGB());
        mix (k, (juce::uint64) (cfg.hex ? 1 : 0) | (cfg.fading ? 2 : 0) | (th.dark ? 4 : 0) | (r == playRow ? 8 : 0) | (calm ? 16 : 0));
        mix (k, (juce::uint64) song.lpb + 64u * (juce::uint64) song.rowsPerBar()); mix (k, (juce::uint64) rowNumW); mix (k, (juce::uint64) getWidth()); mix (k, (juce::uint64) h);
        mix (k, (juce::uint64) firstTrack); mix (k, (juce::uint64) lastT);
        mix (k, (juce::uint64) (colW * 16.0f)); mix (k, (juce::uint64) (cellPad * 16.0f)); mix (k, (juce::uint64) (charW * 16.0f));
        for (int i = 0; i < 6; ++i) mix (k, (juce::uint64) fieldChar[i]);
        if (selActive && ord == orderIndex) // a selection only exists in the pattern being edited
        {
            int s0, s1, st0, st1; selRect (s0, s1, st0, st1);
            mix (k, r >= s0 && r <= s1 ? (juce::uint64) (st0 * 64 + st1 + 1) : 0ull);
        }
        if (viewFocus >= 0 && ord == orderIndex && r == cursorRow && ! (engine.isPlaying() && follow))   // the cursor on a clicked step (not on the active bar) is part of the image
        {
            mix (k, (juce::uint64) (cursorTrack * 16 + field + 1));
            mix (k, (juce::uint64) th.cursor.getARGB()); mix (k, (juce::uint64) th.cursorText.getARGB());
        }
        for (int t = firstTrack; t < lastT; ++t)
        {
            const auto& c = p.at (r, t);
            mix (k, (juce::uint64) (c.note + 3) | ((juce::uint64) (c.inst + 2) << 12) | ((juce::uint64) (c.vol + 2) << 24)
                       | ((juce::uint64) c.fx << 36) | ((juce::uint64) c.fxVal << 48));
            mix (k, (juce::uint64) (c.prob * 32 + c.cond));
        }
        if (! p.clips.empty()) { mix (k, (juce::uint64) (song.bpm * 100.0f)); for (const auto& a : p.clips) if (a.row <= r) mix (k, clipHash (a)); }
        const float sc = imageScale();
        const int rcKey = ord * 100000 + r;
        auto& rc = rowCache[rcKey];
        if (! rc.img.isValid() || rc.key != k || rc.img.getHeight() != (int) std::lround (h * sc) || rc.img.getWidth() != (int) std::lround (getWidth() * sc))
        {
            if (rowCache.size() > 400) { rowCache.clear(); return rowImage (th, p, ord, r, h, playRow, lastT); }
            rc.img = juce::Image (juce::Image::ARGB, (int) std::lround (getWidth() * sc), (int) std::lround (h * sc), true);
            rc.key = k;
            juce::Graphics ig (rc.img);
            ig.fillAll (th.patBg);   // (0.3.219) in pixels, before the scale: with a display scale like 125 % the row is 17.5 pixels high and the last pixel row
                                     // was only half painted over uncleared memory: a line under every row
            ig.addTransform (juce::AffineTransform::scale (sc));
            ig.setFont (font);
            ig.setColour (th.patBg);
            ig.fillRect (0, 0, getWidth(), h);
            drawRowRaw (ig, th, p, r, 0, h, false, playRow, lastT, false, ord != orderIndex);
        }
        return rc;
    }

    // The bar of the active row. The classic (retro) theme shades it: a vertical gradient with a darker lower edge and a light upper edge, so it reads as a raised strip
    static void paintBand (juce::Graphics& g, const Theme& th, float x, float y, float w, float h)
    {
        if (th.retro)
        {
            g.setGradientFill (juce::ColourGradient (th.band.brighter (0.12f), 0.0f, y, th.band.darker (0.16f), 0.0f, y + h, false));
            g.fillRect (x, y, w, h);
            g.setColour (juce::Colours::white.withAlpha (0.7f)); g.fillRect (x, y, w, 1.0f);
            g.setColour (th.band.darker (0.45f)); g.fillRect (x, y + h - 1.0f, w, 1.0f);
            g.setColour (th.bandBar); g.fillRect (x, y, 3.0f, h);
            return;
        }
        g.setColour (th.band);
        tk::sqFill (g, x, y, w, h, 7.0f);
        g.setColour (th.bandBar);
        tk::sqFill (g, x, y + 3, 3.0f, h - 6, 1.5f);
    }

    // barText: only the text of the row (no background), in full brightness - used on top of the fixed play bar while the pattern glides
    void drawRowRaw (juce::Graphics& g, const Theme& thIn, Pattern& p, int r, int y, int h, bool band, int playRow, int lastT, bool barText = false, bool otherPattern = false)
    {
        if (r < 0 || r >= p.numRows) return;
        const auto& cfg = Config::get();
        const bool bar = song.isBarRow (r), beat = song.isBeatRow (r);
        // on a marked (LPB) row the text switches to a dark / light variant when the row colour gets too close to the font colour
        Theme thCopy;
        const Theme* thp = &thIn;
        if (beat && ! band && ! barText && r != playRow)
        {
            thCopy = thIn;
            for (auto* c : { &thCopy.patText, &thCopy.patDim, &thCopy.cInst, &thCopy.cVol, &thCopy.cFx, &thCopy.rowNum, &thCopy.rowNumDim })
                *c = contrastOn (*c, thIn.patBeat);
            thp = &thCopy;
        }
        const Theme& th = *thp;
        const bool onBand = band || barText;   // text on the bar of the active row: always the band's lettering, never the normal row colours

        if (barText) {}
        else if (band)
        {
            paintBand (g, th, 4.0f, (float) y, (float) getWidth() - 8, (float) h);
        }
        else
        {
            if (r == playRow)
            {
                g.setColour (th.accent2.withAlpha (th.dark ? 0.16f : 0.22f));
                g.fillRect (0, y, getWidth(), h);
                g.setColour (th.accent2);
                g.fillRect (0, y, 2, h);
            }
            else if (beat) { g.setColour (th.patBeat); g.fillRect (0, y, getWidth(), h); if (bar) { g.setColour (th.accent.withAlpha (0.07f)); g.fillRect (0, y, getWidth(), h); } }
        }

        // row number
        const bool bright = barText || ! cfg.fading || beat || calm;
        { const auto rn = num (r, 2, cfg.hex);
          drawStr (g, rn, (float) (rowNumW - 6) - charW * (float) rn.length(), y, h,
                   onBand ? th.bandText : (bar ? th.rowNum : bright ? th.rowNum.withAlpha (0.85f) : th.rowNumDim)); }

        int s0, s1, st0, st1;
        const bool haveSel = selActive && ! otherPattern;
        if (haveSel) selRect (s0, s1, st0, st1);

        for (int t = firstTrack; t < lastT; ++t)
        {
            const float x0 = rowNumW + (t - firstTrack) * colW;
            const auto& c = p.at (r, t);
            const bool sel = haveSel && r >= s0 && r <= s1 && t >= st0 && t <= st1;
            if (sel)
            {
                g.setColour (th.selection.withAlpha (onBand ? 0.45f : 0.3f));
                g.fillRect (x0, (float) y, colW - 1, (float) h);
            }
            const float tx = x0 + 6 + cellPad;
            // an audio clip of the track (0.3.264): how loud its sound is here, behind the notes, and its name where it starts
            const AudioClip* here = nullptr;
            for (const auto& a : p.clips) if (a.src != nullptr && a.row <= r && a.row < p.numRows && a.track == t && (here == nullptr || a.row > here->row)) here = &a;
            if (here != nullptr)
            {
                const double spr = song.secondsPerRow (*here), at = (r - here->row) * spr, a0 = here->from + at;
                if (at >= juce::jmin (here->length, here->src->seconds() - here->from)) here = nullptr;
                else
                {
                    const auto tint = onBand ? th.bandText : th.accent2;
                    g.setColour (tint.withAlpha (here->mute ? 0.15f : 0.7f)); g.fillRect (x0 + 1.0f, (float) y, 3.0f, (float) h);
                    g.setColour (tint.withAlpha (here->mute ? 0.06f : 0.26f));
                    const int steps = juce::jmax (1, h / 2);
                    for (int q = 0; q < steps; ++q)
                    {
                        const auto b0 = (size_t) ((a0 + spr * q / steps) * here->src->rate / 256.0), b1 = juce::jmax (b0 + 1, (size_t) ((a0 + spr * (q + 1) / steps) * here->src->rate / 256.0));
                        float pk = 0.0f;
                        for (size_t b = b0; b < b1 && b < here->src->peaks.size(); ++b) pk = juce::jmax (pk, here->src->peaks[b]);
                        const float w = juce::jmin (1.0f, pk * here->gain) * (colW - 8.0f);
                        g.fillRect (x0 + 4.0f + (colW - 8.0f - w) * 0.5f, (float) y + (float) (h * q) / (float) steps, w, (float) h / (float) steps);
                    }
                }
            }
            if (here != nullptr && here->row == r && c.isEmpty() && ! (r == cursorRow && t == cursorTrack && ! otherPattern))   // (nothing in the cell: the name of the sound instead of the dots)
            {
                g.setFont (uiFont (juce::jmin (12.0f, (float) h * 0.75f), true));
                g.setColour (onBand ? th.bandText : th.accent2);
                g.drawText (here->src->name, juce::Rectangle<float> (tx, (float) y, colW - 10.0f - cellPad, (float) h), juce::Justification::centredLeft, true);
                g.setFont (font);
                g.setColour (th.grid.withAlpha (band ? 0.0f : 1.0f));
                g.fillRect (x0 + colW - 1, (float) y, 1.0f, (float) h);
                continue;
            }
            const juce::Colour main = onBand ? th.bandText : (bright ? th.patText : th.patText.withAlpha (0.62f));
            const juce::Colour dim = onBand ? th.bandText.withAlpha (0.35f) : th.patDim;

            // note
            if (c.note == kNoteOff)
            {
                g.setColour (onBand ? th.bandText.withAlpha (0.8f) : th.patText.withAlpha (0.85f));
                g.fillRect (tx + 1, (float) y + h / 2 - 1, charW * 2.4f, 3.0f);
            }
            else if (c.note >= 0)
                drawStr (g, noteName (c.note, song.tuning), tx, y, h, main);
            else
                drawStr (g, dots (3), tx, y, h, dim);
            if (c.note >= 0 && (c.prob < 100 || c.cond != 0)) // conditional trigger marker: bar = chance, dot = condition
            {
                const float by = (float) y + h - 3.0f;
                g.setColour (th.accent2.withAlpha (0.25f));
                g.fillRect (tx, by, charW * 3.0f, 2.0f);
                g.setColour (c.prob < 100 ? th.accent2 : th.accent);
                g.fillRect (tx, by, charW * 3.0f * (float) c.prob / 100.0f, 2.0f);
                if (c.cond != 0) { g.setColour (th.accent); g.fillRect (tx + charW * 3.0f + 2.0f, by - 1.0f, 4.0f, 4.0f); }
            }
            // inst, vol
            if (c.inst >= 0) drawStr (g, valText (c.inst, false), tx + fieldChar[1] * charW, y, h, onBand ? th.bandText : (bright ? th.cInst : th.cInst.withAlpha (0.6f)));
            else drawStr (g, dots (2), tx + fieldChar[1] * charW, y, h, dim);
            if (c.vol >= 0) drawStr (g, valText (c.vol, false, true), tx + fieldChar[3] * charW, y, h, onBand ? th.bandText : (bright ? th.cVol : th.cVol.withAlpha (0.6f)));
            else drawStr (g, dots (2), tx + fieldChar[3] * charW, y, h, dim);
            // fx
            if (c.fx != 0)
                drawStr (g, juce::String::charToString ((juce::juce_wchar) c.fx) + num (c.fxVal, 2, true), tx + fieldChar[5] * charW, y, h, onBand ? th.bandText : th.cFx);
            else
                drawStr (g, dots (3), tx + fieldChar[5] * charW, y, h, dim);

            // cursor
            // (after a click the cursor sits on the clicked step while the active bar stays where it was: viewFocus >= 0, see mouseUp)
            if (r == cursorRow && t == cursorTrack && ! otherPattern && ! barText && (band || viewFocus >= 0) && ! (engine.isPlaying() && follow))
            {
                const float cx = tx + fieldChar[field] * charW;
                g.setColour (th.cursor);
                tk::sqFill (g, cx - 2, (float) y + 1, fieldLen[field] * charW + 4, (float) h - 2, 3.0f);
                juce::String s;
                switch (field)
                {
                    case 0: s = c.note == kNoteOff ? "OFF" : c.note >= 0 ? noteName (c.note, song.tuning) : dots (3); break;
                    case 1: s = c.inst >= 0 ? num (c.inst, 2, cfg.hex).substring (0, 1) : dots (1); break;
                    case 2: s = c.inst >= 0 ? num (c.inst, 2, cfg.hex).substring (1) : dots (1); break;
                    case 3: s = c.vol >= 0 ? num (c.vol, 2, true).substring (0, 1) : dots (1); break;
                    case 4: s = c.vol >= 0 ? num (c.vol, 2, true).substring (1) : dots (1); break;
                    case 5: s = c.fx ? juce::String::charToString ((juce::juce_wchar) c.fx) : dots (1); break;
                    case 6: s = c.fx ? num (c.fxVal, 2, true).substring (0, 1) : dots (1); break;
                    default: s = c.fx ? num (c.fxVal, 2, true).substring (1) : dots (1); break;
                }
                drawStr (g, s, cx, y, h, th.cursorText);
            }

            // track separator
            g.setColour (th.grid.withAlpha (band ? 0.0f : 1.0f));
            g.fillRect (x0 + colW - 1, (float) y, 1.0f, (float) h);
        }
    }

    void drawStr (juce::Graphics& g, const juce::String& s, float x, int y, int h, juce::Colour c)
    {
        g.setColour (c);
        const int base = y + (int) ((h + font.getAscent() - font.getDescent()) * 0.5f);
        if (s.isNotEmpty() && s[0] == '.') // empty cells: tiny squares are far cheaper than glyph runs
        {
            const float by = (float) base - 2.5f;
            for (int i = 0; i < s.length(); ++i)
                g.fillRect (x + charW * ((float) i + 0.5f) - 0.5f, by, 1.5f, 1.5f);
            return;
        }
        g.drawSingleLineText (s, (int) std::round (x), base);
    }

    bool hitTest (int x, int y, int& row, int& track, int& fld, bool clamp = false)
    {
        auto* p = pat();
        if (p == nullptr) return false;
        const int areaTop = headerH, areaH = getHeight() - headerH - scrollH;
        if (! clamp && (y < headerH || y >= getHeight() - scrollH || x < rowNumW)) return false;
        y += paintShift; // the pattern may be gliding while it plays
        const int focus = paintFocus, bandTop = paintBandTop, bandBot = bandTop + bandH;
        int r;
        if (y >= bandTop && y < bandBot) r = focus;
        else if (y < bandTop) r = focus - (bandTop - y + rowH - 1) / rowH;
        else r = focus + (y - bandBot) / rowH + 1;
        row = juce::jlimit (0, p->numRows - 1, r);
        const float fx = (float) (x - rowNumW);
        track = juce::jlimit (0, song.numTracks - 1, firstTrack + (int) juce::jmax (0.0f, fx / colW));
        const int ch = (int) ((fx - (track - firstTrack) * colW - 6 - cellPad) / charW);
        int best = 0;
        for (int f = 0; f < 8; ++f)
            if (ch >= fieldChar[f]) best = f;
        fld = best;
        return true;
    }

    void selRect (int& r0, int& r1, int& t0, int& t1) const
    {
        r0 = juce::jmin (selR1, selR2); r1 = juce::jmax (selR1, selR2);
        t0 = juce::jmin (selT1, selT2); t1 = juce::jmax (selT1, selT2);
    }

    void region (int& r0, int& r1, int& t0, int& t1) const
    {
        if (selActive) selRect (r0, r1, t0, t1);
        else { r0 = r1 = cursorRow; t0 = t1 = cursorTrack; }
    }

    static int noteOffset (juce::juce_wchar ch)
    {
        juce::String chars, vks;
        noteKeys (chars, vks, Config::get().keyLayout);
        const int a = chars.substring (0, 17).indexOfChar (ch);
        if (a >= 0) return a;
        const int b = chars.substring (17).indexOfChar (ch);
        return b >= 0 ? 12 + b : -1;
    }

    void pushUndo (std::vector<Snap>& stack)
    {
        auto* p = pat();
        if (p == nullptr) return;
        stack.push_back ({ song.order[(size_t) orderIndex], p->numRows, p->cells, mpeLanesOf (*p) });
        if (stack.size() > 64) stack.erase (stack.begin());
    }

    template <typename F> void mutate (F&& f)
    {
        auto* p = pat();
        if (p == nullptr) return;
        pushUndo (undoStack); undoorder::note (this);
        redoStack.clear();
        viewFocus = -1;   // an edit brings the active bar to the cursor (after a click it stayed where it was)
        {
            const juce::ScopedLock sl (song.lock);
            bool hasMpe = false;
            for (auto& l : p->lanes) hasMpe |= isMpeLane (l.param);
            f (*p);
            if (hasMpe) pruneMpeLanes (song, *p);
        }
        repaint();
    }

    void swapHistory (std::vector<Snap>& from, std::vector<Snap>& to)
    {
        if (from.empty()) return;
        auto s = std::move (from.back());
        from.pop_back();
        if (s.pat < 0 || s.pat >= (int) song.patterns.size()) return;
        auto& target = song.patterns[(size_t) s.pat];
        to.push_back ({ s.pat, target.numRows, target.cells, mpeLanesOf (target) });
        {
            const juce::ScopedLock sl (song.lock);
            target.numRows = s.rows;
            target.cells = std::move (s.cells);
            for (size_t i = target.lanes.size(); i-- > 0;) if (isMpeLane (target.lanes[i].param)) target.lanes.erase (target.lanes.begin() + (long) i);
            for (auto& l : s.mpe) target.lanes.push_back (std::move (l));
        }
        cursorRow = juce::jmin (cursorRow, target.numRows - 1);
        if (onStructureChanged) onStructureChanged();
        repaint();
    }

    void changeInst (int d)
    {
        currentInst = juce::jlimit (0, juce::jmax (0, (int) song.instruments.size() - 1), currentInst + d);
        if (onInstrumentChanged) onInstrumentChanged (currentInst);
        notifyView();
    }

    // Tab / Shift+Tab: jump to the next / previous part of the track (note, instrument, volume, effect); past the last one on to the next track
    void tabField (int d)
    {
        static const int starts[4] = { 0, 1, 3, 5 };
        int g = 0;
        for (int i = 0; i < 4; ++i) if (field >= starts[i]) g = i;
        g += d;
        if (g > 3) { g = 0; cursorTrack = (cursorTrack + 1) % song.numTracks; }
        if (g < 0) { g = 3; cursorTrack = (cursorTrack + song.numTracks - 1) % song.numTracks; }
        field = starts[g];
        selActive = false;
        notifyView();
    }

    void moveField (int d)
    {
        field += d;
        if (field > 7) { field = 0; cursorTrack = (cursorTrack + 1) % song.numTracks; }
        if (field < 0) { field = 7; cursorTrack = (cursorTrack + song.numTracks - 1) % song.numTracks; }
        selActive = false;
        notifyView();
    }

    void moveCursor (int dRow, int dTrack, bool extend)
    {
        auto* p = pat();
        if (p == nullptr) return;
        if (extend && ! selActive) { selActive = true; selR1 = cursorRow; selT1 = cursorTrack; }
        if (! extend) selActive = false;
        cursorRow = dRow <= -100000 ? 0 : dRow >= 100000 ? p->numRows - 1
                  : (dRow == 0 ? cursorRow : (cursorRow + dRow + p->numRows) % p->numRows);
        if (std::abs (dRow) >= 16 && std::abs (dRow) < 100000)
            cursorRow = juce::jlimit (0, p->numRows - 1, cursorRow);
        if (dTrack != 0) cursorTrack = (cursorTrack + dTrack + song.numTracks) % song.numTracks;
        if (extend) { selR2 = cursorRow; selT2 = cursorTrack; }
        notifyView();
    }

    void advance()
    {
        if (auto* p = pat()) cursorRow = (cursorRow + editStep) % p->numRows;
        notifyView();
    }

    // Notes are entered with the instrument that is selected in the instrument list (useInst >= 0 overrides it). Selecting an instrument
    // never changes a track's own instrument; only a track that has none yet takes the instrument of the first note typed into it.
    void enterNote (int note, int velocity, int useInst = -1)
    {
        const int leader = song.leaderOf (cursorTrack);
        const int trackInst = song.tracks[leader].inst;
        const bool trackHasInst = trackInst >= 0 && trackInst < (int) song.instruments.size();
        const int baseInst = useInst >= 0 ? useInst : currentInst;
        int inst = baseInst;
        if (editMode && field == 0 && ! trackHasInst && baseInst >= 0 && baseInst < (int) song.instruments.size())
        {
            const juce::ScopedLock sl (song.lock);
            song.tracks[leader].inst = baseInst;
        }
        if (editMode && field == 0)
        {
            const bool recVel = Config::get().recordVelocity && velocity >= 0;
            mutate ([&] (Pattern& p)
            {
                auto& c = p.at (cursorRow, cursorTrack);
                c.note = note;
                c.inst = baseInst;   // a new note replaces the old one completely: it plays with the selected instrument
                // only the cell that is written is replaced; rows the cursor jumps over ("Add" above 1) keep what they hold
                if (recVel) c.vol = juce::jlimit (1, 128, velocity * 128 / 127);
                inst = c.inst;
            });
        }
        if (Config::get().keyjazz || editMode)
        {
            const float vol = velocity > 0 ? juce::jlimit (0.05f, 1.0f, velocity / 127.0f) : 1.0f;
            engine.previewNote (cursorTrack, inst, note, vol);
        }
        if (editMode && field == 0) advance();
    }

    void clearField()
    {
        mutate ([&] (Pattern& p)
        {
            auto& c = p.at (cursorRow, cursorTrack);
            if (field == 0) c = Cell {};
            else if (field <= 2) c.inst = kNone;
            else if (field <= 4) c.vol = kNone;
            else { c.fx = 0; c.fxVal = 0; }
        });
        advance();
    }

    void insertRow()
    {
        mutate ([&] (Pattern& p)
        {
            for (int r = p.numRows - 1; r > cursorRow; --r) p.at (r, cursorTrack) = p.at (r - 1, cursorTrack);
            p.at (cursorRow, cursorTrack) = Cell {};
        });
    }

    void deleteRowAbove()
    {
        mutate ([&] (Pattern& p)
        {
            for (int r = cursorRow - 1; r < p.numRows - 1; ++r) p.at (r, cursorTrack) = p.at (r + 1, cursorTrack);
            p.at (p.numRows - 1, cursorTrack) = Cell {};
        });
        cursorRow--;
        notifyView();
    }

    void enterDigit (int digit)
    {
        const bool hex = Config::get().hex;
        const int base = (field >= 3) ? 16 : (hex ? 16 : 10);   // volume and effect value are always hexadecimal (volume 00..80)
        if (digit >= base) return;
        bool down = false;
        int nextField = field;
        mutate ([&] (Pattern& p)
        {
            auto& c = p.at (cursorRow, cursorTrack);
            auto put = [&] (int& v, bool hi, int maxV)
            {
                const int cur = juce::jmax (0, v);
                v = juce::jmin (maxV, hi ? digit * base + cur % base : (cur / base) * base + digit);
            };
            switch (field)
            {
                case 1: put (c.inst, true, 255); nextField = 2; break;
                case 2: put (c.inst, false, 255); nextField = 1; down = true; currentInst = c.inst; break;
                case 3: put (c.vol, true, 128); nextField = 4; break;
                case 4: put (c.vol, false, 128); nextField = 3; down = true; break;
                case 6: put (c.fxVal, true, 255); nextField = 7; break;
                case 7: put (c.fxVal, false, 255); nextField = 5; down = true; break;
                default: break;
            }
        });
        const int was = field;
        field = nextField;
        if (was == 2 && onInstrumentChanged) onInstrumentChanged (currentInst);
        if (down) advance(); else notifyView();
    }
};
} // namespace tk
