#pragma once
#include "TrackerGrid.h"
#include <optional>
#include "Scales.h"
#include "ColourPick.h"
#include "FloatWin.h"

namespace tk
{
// Piano roll of one track (all of its note columns) for the pattern shown in the pattern editor.
// A note is a cell with a note; it lasts until the next note / note-off in the same column.
class PianoRoll : public juce::Component, private juce::Timer
{
public:
    std::function<bool()> onNeedColumn; // asks the owner for one more note column on this track; true when it was added

    // fixedPattern >= 0: the roll belongs to that pattern (a clip of the session view) instead of following the pattern editor
    void setLeader (int t) { leader = t; repaint(); }   // (0.3.266: its track has another place now)
    PianoRoll (Song& s, Engine& e, TrackerGrid& g, int leaderLane, int fixedPattern = -1) : song (s), engine (e), grid (g), leader (leaderLane), fixedPat (fixedPattern)
    {
        autoBtn.setClickingTogglesState (true);
        autoBtn.setWantsKeyboardFocus (false);
        autoBtn.setTooltip ("Automation: show the envelope of one setting of this track under the notes and edit it here (click: new point, drag: move it, right-click or double-click a point: remove it)");
        autoBtn.onClick = [this] { autoOn = autoBtn.getToggleState(); paramBtn.setVisible (autoOn); resized(); repaint(); };
        paramBtn.setWantsKeyboardFocus (false);
        paramBtn.setTooltip ("Which setting the envelope is of (the same choice as in the pattern editor and the lane view)");
        paramBtn.onClick = [this] { if (onPickAutomation) onPickAutomation (leader); };
        addAndMakeVisible (autoBtn); addChildComponent (paramBtn);
        setWantsKeyboardFocus (true);
        velLabel.setText ("Velocity", juce::dontSendNotification);
        velSlider.setRange (1, 128, 1);
        velSlider.setValue (128, juce::dontSendNotification);
        velSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 40, 20);
        velSlider.setWantsKeyboardFocus (false);
        velSlider.onValueChange = [this] { if (! updatingVel) setSelectedVelocity ((int) velSlider.getValue()); };
        laneLabel.setText ("Draw in", juce::dontSendNotification);
        laneBox.setWantsKeyboardFocus (false);
        laneBox.onChange = [this] { drawLane = laneBox.getSelectedId() - 2; };
        // Key and scale of the song: rows of notes that belong to the scale are lit, the others dark, and a note outside it gets a red edge
        scaleLabel.setText ("Scale", juce::dontSendNotification);
        static const char* keyNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        for (int k = 0; k < 12; ++k) keyBox.addItem (keyNames[k], k + 1);
        scaleBox.addItem ("No scale", 1);
        { int id = 2; for (auto& sc : melodyScales()) scaleBox.addItem (sc.name, id++); }
        for (auto* b : { &keyBox, &scaleBox })
        {
            b->setWantsKeyboardFocus (false);
            b->onChange = [this]
            {
                { const juce::ScopedLock sl (song.lock); song.scaleRoot = juce::jlimit (0, 11, keyBox.getSelectedId() - 1); song.scaleType = scaleBox.getSelectedId() - 2; }
                repaint();
            };
        }
        keyBox.setTooltip ("The key (root note) of the scale");
        scaleBox.setTooltip ("Shows which notes belong to the scale: their rows are lit and marked on the keyboard, the other rows are dark, and a note outside the scale gets a red edge. Saved with the song.");
        syncScaleBoxes();
        tintBtn.colour = [] { return Config::get().chordTint(); };
        tintBtn.setWantsKeyboardFocus (false);
        tintBtn.setTooltip ("Color of the rows that belong to the scale and to the chords of the chord track. Click to choose, right-click for the scheme's own color.");
        tintBtn.onRightClick = [this] { Config::get().chordColour = 0; Config::get().clearOwnColour ("chordTint"); Config::get().save(); repaint(); };
        tintBtn.onClick = [this]
        {
            juce::Component::SafePointer<juce::Component> sp (this);
            launchColourPicker (tintBtn, Config::get().chordTint(), [sp] (juce::Colour c)
            {
                Config::get().setOwnColour ("chordTint", c);
                Config::get().save();
                if (sp != nullptr) sp->repaint();
            });
        };
        for (juce::Component* c : std::initializer_list<juce::Component*> { &velLabel, &velSlider, &laneLabel, &laneBox, &scaleLabel, &keyBox, &scaleBox, &tintBtn, &info })
            addAndMakeVisible (c);
        info.setJustificationType (juce::Justification::centredRight);
        info.setColour (juce::Label::textColourId, Config::get().theme().textDim);
        info.setTooltip ("Drag on an empty place: draw a note. Drag a note: move it (all selected notes move together); its right edge: make it longer or shorter.\n"
                         "Shift or Ctrl + drag on an empty place: select the notes in the box. Shift or Ctrl + click a note: add it to the selection or take it out. Ctrl+A: all notes, Esc: none.\n"
                         "Arrows: move the selected notes a semitone (Shift + Up / Down: an octave) or a row. Del or right-click: delete. Velocity: sets it for the selected notes.\n"
                         "Wheel: scroll up / down, Shift+wheel: left / right, Ctrl+wheel: zoom, Alt+wheel: note height.");
        rebuildLaneBox();
        startTimerHz (30);
    }

    std::function<void()> onGone; // the track this roll belongs to no longer exists
    std::function<void (int)> onPickAutomation;            // choose the setting of the envelope (the owner shows its menu)
    std::function<juce::String (int, int)> onParamLabel;   // (lane track, param) -> its name
    std::function<void()> onAutoChanged;                   // an envelope point was added, moved or removed here
    int getLeader() const { return leader; }
    int getFixedPattern() const { return fixedPat; }
    void setAutomationShown (bool on) { autoOn = on; autoBtn.setToggleState (on, juce::dontSendNotification); paramBtn.setVisible (on); resized(); repaint(); }
    bool automationShown() const { return autoOn; }
    // (checks) an envelope point the way a click puts it
    void testAddPoint (float row, float value)
    {
        int lt, prm; autoTarget (lt, prm);
        if (auto* p = pat()) { pushAutoUndo (*p); addPoint (*p, lt, prm, row, value); }
    }
    int testPoints() { int lt, prm; autoTarget (lt, prm); if (auto* p = pat()) if (auto* l = findAuto (*p, lt, prm, false)) return (int) l->points.size(); return 0; }
    bool testUndo() { return undoOne(); }

    void resized() override
    {
        auto r = getLocalBounds().removeFromBottom (bottomH).reduced (8, 4);
        velLabel.setBounds (r.removeFromLeft (60));
        velSlider.setBounds (r.removeFromLeft (190));
        r.removeFromLeft (14);
        laneLabel.setBounds (r.removeFromLeft (58));
        laneBox.setBounds (r.removeFromLeft (120));
        r.removeFromLeft (14);
        scaleLabel.setBounds (r.removeFromLeft (42));
        keyBox.setBounds (r.removeFromLeft (58));
        r.removeFromLeft (4);
        scaleBox.setBounds (r.removeFromLeft (juce::jmin (210, juce::jmax (90, r.getWidth() - 150))));
        r.removeFromLeft (6);
        tintBtn.setBounds (r.removeFromLeft (26).withSizeKeepingCentre (24, 20));
        r.removeFromLeft (8);
        autoBtn.setBounds (r.removeFromLeft (90));
        r.removeFromLeft (6);
        if (autoOn) paramBtn.setBounds (r.removeFromLeft (juce::jmin (210, juce::jmax (90, r.getWidth() / 2))));
        info.setBounds (r);
    }

    //==========================================================================
    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        auto* p = pat();
        g.fillAll (th.rollBg);
        if (p == nullptr) return;
        fitOnce (*p);
        const auto area = noteArea();
        const int rows = p->numRows;
        const int visTop = topNote, visBottom = juce::jmax (0, topNote - (int) (area.getHeight() / noteH));
        const auto tint = Config::get().chordTint();
        const bool patDark = th.rollBg.getPerceivedBrightness() < 0.5f;

        // pitch rows
        for (int pitch = visTop; pitch >= visBottom && pitch >= 0; --pitch)
        {
            const float y = yOfPitch (pitch);
            const int pc = pitch % 12;
            const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
            if (scaleOn())   // in the scale: lit (the root note a little more); outside it: dark
                g.setColour (isRoot (pitch) ? th.rollBg.interpolatedWith (th.rollRoot, 0.22f) : inScale (pitch) ? th.rollBg.interpolatedWith (tint, 0.16f)
                                            : th.rollBlack.darker (patDark ? 0.25f : 0.06f));
            else
            g.setColour (black ? th.rollBlack : th.rollBg);
            g.fillRect (juce::Rectangle<float> (area.getX(), y, area.getWidth(), noteH));
            g.setColour (pc == 0 ? th.rollGrid.brighter (0.4f) : th.rollGrid);
            g.fillRect (juce::Rectangle<float> (area.getX(), y + noteH - 1.0f, area.getWidth(), 1.0f));
        }

        // the chords of the chord track: the rows of each chord's notes are tinted for as long as the chord lasts
        for (size_t ci = 0; ci < p->chords.size(); ++ci)
        {
            const auto& m = p->chords[ci];
            const float x0 = juce::jmax (area.getX(), xOfRow ((float) m.row));
            const float x1 = juce::jmin (area.getRight(), xOfRow ((float) (ci + 1 < p->chords.size() ? p->chords[ci + 1].row : rows)));
            if (x1 <= x0) continue;
            const int mask = chordMask (m);
            g.setColour (tint.withAlpha (patDark ? 0.26f : 0.20f));
            for (int pitch = visTop; pitch >= visBottom && pitch >= 0; --pitch)
                if ((mask >> (pitch % 12)) & 1) g.fillRect (juce::Rectangle<float> (x0, yOfPitch (pitch), x1 - x0, noteH - 1.0f));
        }

        // time grid
        g.setFont (monoFont (10.5f));
        for (int r = juce::jmax (0, firstRow); r <= rows; ++r)
        {
            const float x = xOfRow ((float) r);
            if (x > area.getRight()) break;
            if (x < area.getX()) continue;
            const bool bar = song.isBarRow (r), beat = song.isBeatRow (r);
            g.setColour (bar ? th.rollGrid.brighter (0.7f) : beat ? th.rollGrid.brighter (0.35f) : th.rollGrid.withAlpha (0.6f));
            if (bar || beat || rowW >= 14.0f) g.fillRect (x, area.getY(), 1.0f, area.getHeight());
            if (beat && r < rows)
            {
                g.setColour (th.textDim);
                g.drawText (juce::String (r), (int) x + 3, 2, 40, (int) rulerH - 4, juce::Justification::centredLeft, false);
            }
        }
        g.setColour (th.border);
        g.fillRect (0.0f, rulerH - 1.0f, (float) getWidth(), 1.0f);

        // notes
        g.saveState();
        g.reduceClipRegion (area.toNearestInt());
        const auto notes = collect();
        const bool groupDrag = drag.active && drag.mode == Drag::Move;   // the selected notes move together (0.3.184)
        for (auto& n : notes)
        {
            Note shown = n;
            const bool dragging = drag.active && drag.orig.lane == n.lane && drag.orig.row == n.row && drag.mode == Drag::Resize;
            if (dragging) shown = { n.lane, drag.row, drag.len, drag.pitch, n.cell };
            else if (groupDrag && isSel (n)) { shown.row += drag.row - drag.orig.row; shown.pitch = juce::jlimit (0, 119, n.pitch + drag.pitch - drag.orig.pitch); }
            drawNote (g, th, shown, isSel (n));
            if (scaleOn() && ! inScale (shown.pitch))   // a note outside the scale
            {
                g.setColour (th.danger);
                tk::sqDraw (g, noteRect (shown).reduced (0.5f), 3.0f, 2.0f);
            }
        }
        if (drag.active && drag.mode == Drag::Draw)
            drawNote (g, th, { drag.orig.lane, drag.row, drag.len, drag.pitch, drag.orig.cell }, true);
        if (boxOn)   // the selection box being dragged
        {
            const auto b = juce::Rectangle<float> (boxFrom, boxTo);
            g.setColour (th.accent.withAlpha (0.14f)); g.fillRect (b);
            g.setColour (th.accent.withAlpha (0.85f)); g.drawRect (b, 1.0f);
        }

        // play position
        if (const int pr = playingRow(); pr >= 0)
        {
            const float x = xOfRow ((float) pr);
            g.setColour (th.accent2);
            g.fillRect (x, area.getY(), 2.0f, area.getHeight());
        }
        g.restoreState();

        drawKeys (g, th);
        if (autoOn) drawAutomation (g, th, *p);
        g.setColour (th.card);
        g.fillRect (0.0f, (float) getHeight() - bottomH, (float) getWidth(), bottomH);
        g.setColour (th.border);
        g.fillRect (0.0f, (float) getHeight() - bottomH, (float) getWidth(), 1.0f);
    }

    //==========================================================================
    void mouseDown (const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        auto* p = pat();
        if (p == nullptr) return;
        if (e.x < keyW && e.y >= rulerH && e.y < getHeight() - lowerH())
        {
            keyPitch = pitchAtY ((float) e.y);
            if (keyPitch >= 0 && keyPitch < 120) engine.previewNote (leader, instrumentForTrack(), keyPitch, 1.0f);
            else keyPitch = -1;
            return;
        }
        if (autoOn && autoArea().contains (e.position)) { autoMouseDown (e, *p); return; }
        if (! noteArea().contains (e.position)) return;

        const int row = rowAtX ((float) e.x), pitch = pitchAtY ((float) e.y);
        const auto notes = collect();
        const Note* hit = nullptr;
        for (auto& n : notes)
            if (noteRect (n).contains (e.position)) hit = &n;

        if (e.mods.isPopupMenu())
        {
            if (hit != nullptr) { const auto n = *hit; doEdit ([&] (Pattern& pp) { removeNote (pp, n); }); unselect (n.lane, n.row); }
            return;
        }
        // Several notes (0.3.184): Shift or Ctrl + click a note adds it to the selection (or takes it out), Shift or Ctrl + drag on an empty place
        // draws a box that selects the notes in it. The arrow keys, Delete, the velocity and dragging then work on all selected notes.
        const bool addMod = e.mods.isShiftDown() || e.mods.isCtrlDown() || e.mods.isCommandDown();
        if (hit != nullptr && addMod) { toggleSel (*hit); syncVelocity (hit->cell); repaint(); return; }
        if (hit == nullptr && addMod) { boxOn = true; boxFrom = boxTo = e.position; repaint(); return; }
        if (hit != nullptr)
        {
            groupClick = isSel (*hit) && selSet.size() > 1;   // a note of a selection: the group stays selected (to drag it); a click without a drag selects it alone
            if (! isSel (*hit)) selectOnly (*hit);
            selLane = hit->lane; selRow = hit->row;
            const auto r = noteRect (*hit);
            drag = {};
            drag.active = true;
            drag.mode = e.x > r.getRight() - 7.0f ? Drag::Resize : Drag::Move;
            drag.orig = *hit;
            drag.grabRow = row - hit->row;
            drag.row = hit->row; drag.len = hit->len; drag.pitch = hit->pitch;
            syncVelocity (hit->cell);
            audition (hit->pitch);
        }
        else
        {
            if (row < 0 || row >= p->numRows || pitch < 0 || pitch > 119) return;
            int lane = freeLane (*p, row);
            // a chord / overlapping note: open another note column on the track automatically ("Free column" mode)
            if (lane < 0 && drawLane < 0 && onNeedColumn && onNeedColumn())
                if (auto* np = pat()) { p = np; lane = freeLane (*p, row); }
            if (lane < 0) { say ("All columns are busy at this row - add a note column (+ in the track header)"); return; }
            drag = {};
            drag.active = true;
            drag.mode = Drag::Draw;
            Cell c;
            c.note = pitch;
            c.inst = instrumentForTrack();
            drag.orig = { lane, row, 1, pitch, c };
            drag.row = row; drag.len = 1; drag.pitch = pitch;
            selectOnly (drag.orig);
            syncVelocity (c);
            audition (pitch);
        }
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (autoDrag) { autoMouseDrag (e); return; }
        if (keyPitch >= 0) return;
        if (boxOn) { boxTo = e.position.withX (juce::jmax (keyW, e.position.x)); repaint(); return; }
        auto* p = pat();
        if (! drag.active || p == nullptr) return;
        const int row = rowAtX ((float) e.x), pitch = juce::jlimit (0, 119, pitchAtY ((float) e.y));
        if (drag.mode == Drag::Move)
        {
            drag.row = juce::jlimit (0, juce::jmax (0, p->numRows - drag.len), row - drag.grabRow);
            if (pitch != drag.pitch) { drag.pitch = pitch; audition (pitch); }
        }
        else
        {
            drag.len = juce::jlimit (1, p->numRows - drag.row, row - drag.row + 1);
            if (drag.mode == Drag::Draw && pitch != drag.pitch) { drag.pitch = pitch; audition (pitch); }
        }
        repaint();
    }

    void mouseDoubleClick (const juce::MouseEvent&) override {}   // (a double-click on an envelope point removes it in mouseDown)

    void mouseUp (const juce::MouseEvent&) override
    {
        if (autoDrag) { autoDrag = false; return; }
        stopAudition();
        if (keyPitch >= 0) { engine.previewOff (leader, keyPitch); keyPitch = -1; return; }
        if (boxOn)
        {
            boxOn = false;
            selectInBox (juce::Rectangle<float> (boxFrom, boxTo));
            repaint();
            return;
        }
        if (! drag.active) return;
        const auto d = drag;
        drag = {};
        if (pat() == nullptr) return;
        const bool changed = d.mode == Drag::Draw || d.row != d.orig.row || d.len != d.orig.len || d.pitch != d.orig.pitch;
        if (d.mode == Drag::Move)   // the selected notes move together (one note: just that one)
        {
            if (changed) moveSelected (d.row - d.orig.row, d.pitch - d.orig.pitch, false);
            else if (groupClick) selectOnly (d.orig);
            groupClick = false;
            repaint();
            return;
        }
        if (changed)
        {
            bool ok = true;
            doEdit ([&] (Pattern& p)
            {
                if (d.mode != Drag::Draw) removeNote (p, d.orig);
                if (p.at (d.row, d.orig.lane).note >= 0) // landed on another note: put the original back
                {
                    if (d.mode != Drag::Draw) placeNote (p, d.orig.lane, d.orig.row, d.orig.len, d.orig.pitch, d.orig.cell);
                    ok = false;
                    return;
                }
                placeNote (p, d.orig.lane, d.row, d.len, d.pitch, d.orig.cell);
            });
            Note now = d.orig; now.row = ok ? d.row : d.orig.row;
            selectOnly (now);
        }
        repaint();
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        auto* p = pat();
        if (p == nullptr) return;
        const float dy = w.deltaY != 0.0f ? w.deltaY : w.deltaX;
        if (e.mods.isCtrlDown())
        {
            const float rowAtMouse = (e.position.x - keyW) / rowW + (float) firstRow;
            rowW = juce::jlimit (4.0f, 90.0f, rowW * (1.0f + dy * 0.25f));
            firstRow = juce::jlimit (0, juce::jmax (0, p->numRows - 1), (int) std::round (rowAtMouse - (e.position.x - keyW) / rowW));
        }
        else if (e.mods.isAltDown())
            noteH = juce::jlimit (8.0f, 40.0f, noteH * (1.0f + dy * 0.25f));
        else if (e.mods.isShiftDown() || w.deltaX != 0.0f)
            firstRow = juce::jlimit (0, juce::jmax (0, p->numRows - 1), firstRow - (int) std::round (dy * 10.0f));
        else
            topNote = juce::jlimit (12, 119, topNote + (int) std::round (dy * 6.0f));
        repaint();
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        const int code = key.getKeyCode();
        const bool shift = key.getModifiers().isShiftDown();
        if (key.getModifiers().isCtrlDown() && (code == 'Z' || code == 'z' || code == 'Y' || code == 'y'))   // Ctrl+Z / Ctrl+Y: the envelope edits made here first, then the notes (the pattern editor's history)
        {
            const bool redo = code == 'Y' || code == 'y' || shift;
            if (redo) { if (! redoOne()) grid.redo(); }
            else if (! undoOne()) grid.undo();
            repaint();
            return true;
        }
        if (code == juce::KeyPress::spaceKey)
        {
            if (engine.isPlaying()) { if (grid.onStop) grid.onStop(); }
            else if (grid.onPlayPattern) grid.onPlayPattern();
            return true;
        }
        const auto mods = key.getModifiers();
        if ((mods.isCtrlDown() || mods.isCommandDown()) && (code == 'A' || code == 'a')) { selectAll(); repaint(); return true; }   // Ctrl+A: every note of the roll
        if (code == juce::KeyPress::escapeKey && ! selSet.empty()) { clearSel(); repaint(); return true; }
        const auto sel = selectedNotes();
        if (sel.empty()) return false;
        if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey)
        {
            doEdit ([&] (Pattern& p) { for (auto& n : sel) removeNote (p, n); });
            clearSel();
            repaint();
            return true;
        }
        // The arrows move all selected notes: up / down a semitone (Shift: an octave), left / right a row
        int dRow = 0, dPitch = 0;
        if (code == juce::KeyPress::leftKey) dRow = -1;
        else if (code == juce::KeyPress::rightKey) dRow = 1;
        else if (code == juce::KeyPress::upKey) dPitch = shift ? 12 : 1;
        else if (code == juce::KeyPress::downKey) dPitch = shift ? -12 : -1;
        else return false;
        moveSelected (dRow, dPitch, true);
        repaint();
        return true;
    }

    // (checks) the selection, the way the mouse and the keys make it
    int testSelectedCount() { return (int) selectedNotes().size(); }
    void testView (int top, int first, float rowWidth) { fitted = true; topNote = top; firstRow = first; rowW = rowWidth; }
    juce::Point<float> testCellPos (int row, int pitch) const { return { xOfRow ((float) row) + rowW * 0.5f, yOfPitch (pitch) + noteH * 0.5f }; }
    void testSetVelocity (int v) { velSlider.setValue (v, juce::sendNotificationSync); }
    juce::String testInfo() const { return info.getText(); }
    void testShowBox (float fromX, float toX)   // (the manual's picture) a selection box over that part of the width, the notes in it selected
    {
        const auto a = noteArea();
        const juce::Rectangle<float> b (a.getX() + a.getWidth() * fromX, a.getY() + 8.0f, a.getWidth() * (toX - fromX), a.getHeight() - 16.0f);
        selectInBox (b);
        boxOn = true; boxFrom = b.getTopLeft(); boxTo = b.getBottomRight();
    }

private:
    struct Note { int lane = 0, row = 0, len = 1, pitch = 60; Cell cell; };
    struct Drag
    {
        enum Mode { Move, Resize, Draw };
        bool active = false;
        Mode mode = Move;
        Note orig;
        int grabRow = 0, row = 0, len = 1, pitch = 60;
    };

    static constexpr float keyW = 64.0f, rulerH = 22.0f, bottomH = 32.0f, autoH = 120.0f;
    float lowerH() const { return bottomH + (autoOn ? autoH : 0.0f); }   // the controls, and under the notes the envelope strip when it is shown

    juce::Rectangle<float> noteArea() const { return { keyW, rulerH, (float) getWidth() - keyW, (float) getHeight() - rulerH - lowerH() }; }
    juce::Rectangle<float> autoArea() const { return { keyW, (float) getHeight() - bottomH - autoH, (float) getWidth() - keyW, autoH }; }
    float xOfRow (float row) const { return keyW + (row - (float) firstRow) * rowW; }
    int rowAtX (float x) const { return (int) std::floor ((x - keyW) / rowW + (float) firstRow); }
    float yOfPitch (int pitch) const { return rulerH + (float) (topNote - pitch) * noteH; }
    int pitchAtY (float y) const { return topNote - (int) std::floor ((y - rulerH) / noteH); }
    juce::Rectangle<float> noteRect (const Note& n) const { return { xOfRow ((float) n.row) + 1.0f, yOfPitch (n.pitch) + 1.0f, juce::jmax (4.0f, (float) n.len * rowW - 2.0f), noteH - 2.0f }; }

    Pattern* pat()   // the pattern of this roll: its own clip, or the one the pattern editor is on
    {
        if (fixedPat >= 0) return fixedPat < (int) song.patterns.size() ? &song.patterns[(size_t) fixedPat] : nullptr;
        return grid.pat();
    }
    int patIndex()
    {
        if (fixedPat >= 0) return fixedPat;
        return grid.orderIndex >= 0 && grid.orderIndex < (int) song.order.size() ? song.order[(size_t) grid.orderIndex] : 0;
    }
    void doEdit (const std::function<void (Pattern&)>& f)
    {
        if (fixedPat >= 0) grid.editAt (fixedPat, f); else grid.edit (f);
    }
    // Which row of the roll is sounding (-1: none): the song when this pattern is the one playing, or the clip of the session view
    int playingRow()
    {
        if (! engine.isPlaying()) return -1;
        const int pi = patIndex();
        if (engine.sessionMode.load()) return engine.getClipPlaying (leader) == pi ? engine.getClipRow (leader) : -1;
        if (engine.liveMode.load()) return -1;
        if (fixedPat >= 0) { const int o = engine.getOrderPos(); return o >= 0 && o < (int) song.order.size() && song.order[(size_t) o] == fixedPat ? engine.getRow() : -1; }
        return engine.getOrderPos() == grid.orderIndex ? engine.getRow() : -1;
    }

    //==========================================================================
    // The envelope strip under the notes: one setting of this track (the one chosen in the pattern editor / lane view; the volume until one is chosen)
    void autoTarget (int& laneTrack, int& param) const
    {
        param = grid.automationParam (leader); laneTrack = grid.automationLaneTrack (leader);
        if (param < 0) { param = 0; laneTrack = leader; }
    }
    static AutoLane* findAuto (Pattern& p, int laneTrack, int param, bool create)
    {
        for (auto& l : p.lanes) if (l.track == laneTrack && l.param == param) return &l;
        if (! create) return nullptr;
        p.lanes.push_back ({ laneTrack, param, {} });
        return &p.lanes.back();
    }
    float autoY (float v) const { const auto a = autoArea(); return a.getBottom() - 6.0f - juce::jlimit (0.0f, 1.0f, v) * (a.getHeight() - 12.0f); }
    float autoValueAtY (float y) const { const auto a = autoArea(); return juce::jlimit (0.0f, 1.0f, (a.getBottom() - 6.0f - y) / juce::jmax (1.0f, a.getHeight() - 12.0f)); }

    void drawAutomation (juce::Graphics& g, const Theme& th, Pattern& p)
    {
        const auto a = autoArea();
        int lt, prm; autoTarget (lt, prm);
        paramBtn.setButtonText ("~ " + (onParamLabel ? onParamLabel (lt, prm) : juce::String (prm == 0 ? "Volume" : "parameter")));
        g.setColour (th.card); g.fillRect (0.0f, a.getY(), (float) getWidth(), a.getHeight());
        g.setColour (th.rollBg.interpolatedWith (th.card, 0.5f)); g.fillRect (a);
        { juce::Graphics::ScopedSaveState ss (g);
          g.reduceClipRegion (a.toNearestInt());
          for (int r = juce::jmax (0, firstRow); r <= p.numRows; ++r)
          {
              const float x = xOfRow ((float) r);
              if (x > a.getRight()) break;
              if (x < a.getX()) continue;
              const bool bar = song.isBarRow (r), beat = song.isBeatRow (r);
              if (! (bar || beat)) continue;
              g.setColour (bar ? th.rollGrid.brighter (0.7f) : th.rollGrid.brighter (0.35f));
              g.fillRect (x, a.getY(), 1.0f, a.getHeight());
          }
          g.setColour (th.rollGrid); g.fillRect (a.getX(), autoY (0.5f), a.getWidth(), 1.0f);
          const auto* lane = findAuto (p, lt, prm, false);
          if (lane != nullptr && ! lane->points.empty())
          {
              const auto& pts = lane->points;
              juce::Path path;
              path.startNewSubPath (xOfRow (0.0f), autoY (pts.front().value));
              path.lineTo (xOfRow (pts.front().row), autoY (pts.front().value));
              for (size_t i = 0; i + 1 < pts.size(); ++i)
                  for (int k = 1; k <= 16; ++k)
                  {
                      const float t = (float) k / 16.0f, row = pts[i].row + (pts[i + 1].row - pts[i].row) * t;
                      path.lineTo (xOfRow (row), autoY (pts[i].value + (pts[i + 1].value - pts[i].value) * autoCurveShape (t, pts[i].curve)));
                  }
              path.lineTo (xOfRow ((float) p.numRows), autoY (pts.back().value));
              g.setColour (th.accent2.withAlpha (0.2f));
              juce::Path fill (path); fill.lineTo (xOfRow ((float) p.numRows), a.getBottom()); fill.lineTo (xOfRow (0.0f), a.getBottom()); fill.closeSubPath();
              g.fillPath (fill);
              g.setColour (th.accent2); g.strokePath (path, juce::PathStrokeType (1.8f));
              for (size_t i = 0; i < pts.size(); ++i)
              {
                  const float px = xOfRow (pts[i].row), py = autoY (pts[i].value);
                  g.setColour ((int) i == autoPoint && autoDrag ? juce::Colours::white : th.accent2); g.fillEllipse (px - 4.0f, py - 4.0f, 8.0f, 8.0f);
                  g.setColour (th.card); g.drawEllipse (px - 4.0f, py - 4.0f, 8.0f, 8.0f, 1.0f);
              }
          }
        }
        g.setColour (th.card); g.fillRect (0.0f, a.getY(), keyW, a.getHeight());
        g.setColour (th.textDim); g.setFont (uiFont (10.5f, true));
        g.drawText ("ENVELOPE", 6, (int) a.getY() + 4, (int) keyW - 8, 14, juce::Justification::centredLeft);
        g.setFont (uiFont (9.5f));
        g.drawText ("click: add", 6, (int) a.getY() + 20, (int) keyW - 8, 12, juce::Justification::centredLeft);
        g.drawText ("drag: move", 6, (int) a.getY() + 32, (int) keyW - 8, 12, juce::Justification::centredLeft);
        g.setColour (th.border); g.fillRect (0.0f, a.getY(), (float) getWidth(), 1.0f);
    }

    struct AutoSnap { int pat; std::vector<AutoLane> lanes; };
    std::vector<AutoSnap> autoUndoStack, autoRedoStack;
    void pushAutoUndo (Pattern& p)
    {
        autoUndoStack.push_back ({ patIndex(), p.lanes });
        if (autoUndoStack.size() > 40) autoUndoStack.erase (autoUndoStack.begin());
        autoRedoStack.clear();
    }
    bool swapAuto (std::vector<AutoSnap>& from, std::vector<AutoSnap>& to)
    {
        if (from.empty()) return false;
        auto sn = std::move (from.back()); from.pop_back();
        if (sn.pat < 0 || sn.pat >= (int) song.patterns.size()) return true;
        auto& p = song.patterns[(size_t) sn.pat];
        to.push_back ({ sn.pat, p.lanes });
        { const juce::ScopedLock sl (song.lock); p.lanes = std::move (sn.lanes); }
        if (onAutoChanged) onAutoChanged();
        return true;
    }
    bool undoOne() { return swapAuto (autoUndoStack, autoRedoStack); }
    bool redoOne() { return swapAuto (autoRedoStack, autoUndoStack); }

    int addPoint (Pattern& p, int lt, int prm, float row, float value)
    {
        const juce::ScopedLock sl (song.lock);
        auto* lane = findAuto (p, lt, prm, true);
        AutoPoint np;
        np.row = juce::jlimit (0.0f, (float) p.numRows - 0.01f, row);
        np.value = juce::jlimit (0.0f, 1.0f, value);
        int at = 0;
        while (at < (int) lane->points.size() && lane->points[(size_t) at].row < np.row) ++at;
        lane->points.insert (lane->points.begin() + at, np);
        if (onAutoChanged) onAutoChanged();
        return at;
    }

    void autoMouseDown (const juce::MouseEvent& e, Pattern& p)
    {
        int lt, prm; autoTarget (lt, prm);
        auto* lane = findAuto (p, lt, prm, false);
        int hit = -1;
        if (lane != nullptr)
            for (size_t k = 0; k < lane->points.size(); ++k)
                if (std::abs (xOfRow (lane->points[k].row) - (float) e.x) < 7.0f && std::abs (autoY (lane->points[k].value) - (float) e.y) < 7.0f) hit = (int) k;
        const bool remove = e.mods.isPopupMenu() || e.getNumberOfClicks() >= 2;
        if (hit < 0 && remove) return;
        pushAutoUndo (p);
        if (hit >= 0 && remove)
        {
            { const juce::ScopedLock sl (song.lock); lane->points.erase (lane->points.begin() + hit); }
            autoDrag = false;
            if (onAutoChanged) onAutoChanged();
        }
        else
        {
            if (hit < 0) hit = addPoint (p, lt, prm, (float) std::floor ((e.position.x - keyW) / rowW + (float) firstRow + 0.5f), autoValueAtY (e.position.y));
            autoDrag = true; autoPoint = hit;
        }
        repaint();
    }

    void autoMouseDrag (const juce::MouseEvent& e)
    {
        auto* p = pat();
        if (p == nullptr) return;
        int lt, prm; autoTarget (lt, prm);
        {
            const juce::ScopedLock sl (song.lock);
            auto* lane = findAuto (*p, lt, prm, false);
            if (lane == nullptr || autoPoint < 0 || autoPoint >= (int) lane->points.size()) return;
            auto& pt = lane->points[(size_t) autoPoint];
            const float lo = autoPoint > 0 ? lane->points[(size_t) autoPoint - 1].row + 0.01f : 0.0f;
            const float hi = autoPoint + 1 < (int) lane->points.size() ? lane->points[(size_t) autoPoint + 1].row - 0.01f : (float) p->numRows - 0.01f;
            float row = (e.position.x - keyW) / rowW + (float) firstRow;
            if (! e.mods.isShiftDown()) row = std::round (row);   // snaps to rows; Shift = free
            pt.row = juce::jlimit (lo, juce::jmax (lo, hi), row);
            pt.value = autoValueAtY (e.position.y);
        }
        if (onAutoChanged) onAutoChanged();
        repaint();
    }

    int columnCount() const { return song.columnsOf (juce::jlimit (0, juce::jmax (0, song.numTracks - 1), leader)); }
    int instrumentForTrack() const
    {
        const int ti = song.tracks[leader].inst;
        return ti >= 0 && ti < (int) song.instruments.size() ? ti : grid.currentInst;
    }

    std::vector<Note> collect()
    {
        std::vector<Note> out;
        auto* p = pat();
        if (p == nullptr) return out;
        const int cols = columnCount();
        for (int c = 0; c < cols; ++c)
        {
            const int lane = leader + c;
            if (lane >= song.numTracks) break;
            for (int r = 0; r < p->numRows; ++r)
            {
                const auto& cell = p->at (r, lane);
                if (cell.note < 0) continue;
                int e = r + 1;
                while (e < p->numRows && p->at (e, lane).note == kNone) ++e;
                out.push_back ({ lane, r, e - r, cell.note, cell });
            }
        }
        return out;
    }

    std::optional<Note> selected()
    {
        for (auto& n : collect())
            if (n.lane == selLane && n.row == selRow) return n;
        return std::nullopt;
    }

    //==========================================================================
    // The selection (0.3.184): the notes it holds, by the cell they start in (column, row). selLane / selRow is the one clicked last (its
    // velocity is shown). It belongs to one pattern: when the roll shows another one, it is emptied.
    bool isSel (const Note& n) const { for (auto& s : selSet) if (s.first == n.lane && s.second == n.row) return true; return false; }
    void selectOnly (const Note& n) { selSet = { { n.lane, n.row } }; selLane = n.lane; selRow = n.row; selPat = patIndex(); }
    void clearSel() { selSet.clear(); selLane = selRow = -1; }
    void unselect (int lane, int row)
    {
        selSet.erase (std::remove (selSet.begin(), selSet.end(), std::make_pair (lane, row)), selSet.end());
        if (selLane == lane && selRow == row) { selLane = selSet.empty() ? -1 : selSet.back().first; selRow = selSet.empty() ? -1 : selSet.back().second; }
    }
    void toggleSel (const Note& n)
    {
        if (selPat != patIndex()) clearSel();
        if (isSel (n)) { unselect (n.lane, n.row); return; }
        selSet.push_back ({ n.lane, n.row }); selLane = n.lane; selRow = n.row; selPat = patIndex();
    }
    void selectAll()
    {
        clearSel();
        for (auto& n : collect()) selSet.push_back ({ n.lane, n.row });
        if (! selSet.empty()) { selLane = selSet.front().first; selRow = selSet.front().second; }
        selPat = patIndex();
    }
    void selectInBox (juce::Rectangle<float> box)   // the notes the box touches
    {
        clearSel();
        for (auto& n : collect()) if (noteRect (n).intersects (box)) selSet.push_back ({ n.lane, n.row });
        if (! selSet.empty()) { selLane = selSet.front().first; selRow = selSet.front().second; if (auto s = selected()) syncVelocity (s->cell); }
        selPat = patIndex();
    }
    std::vector<Note> selectedNotes()
    {
        std::vector<Note> v;
        if (selSet.empty() || selPat != patIndex()) return v;
        for (auto& n : collect()) if (isSel (n)) v.push_back (n);
        return v;
    }

    // Moves every selected note by rows / semitones together, so a chord or a phrase keeps its shape. Refused as a whole (nothing moves) when a
    // note would leave the pattern or the keyboard, or start on a note that is not selected. One undo step. `hear`: the moved notes sound briefly.
    bool moveSelected (int dRow, int dPitch, bool hear)
    {
        auto* p = pat();
        const auto sel = selectedNotes();
        if (p == nullptr || sel.empty() || (dRow == 0 && dPitch == 0)) return false;
        for (auto& n : sel)
        {
            if (n.pitch + dPitch < 0 || n.pitch + dPitch > 119) { say ("Not moved: a note would go off the keyboard"); return false; }
            if (n.row + dRow < 0 || n.row + dRow >= p->numRows) { say ("Not moved: a note would leave the pattern"); return false; }
            const int t = p->at (n.row + dRow, n.lane).note;
            bool own = false; for (auto& s : sel) own |= s.lane == n.lane && s.row == n.row + dRow;
            if (t >= 0 && ! own) { say ("Not moved: a note would land on another note"); return false; }
        }
        doEdit ([&] (Pattern& pp)
        {
            for (auto& n : sel) removeNote (pp, n);
            for (auto& n : sel) placeNote (pp, n.lane, n.row + dRow, n.len, n.pitch + dPitch, n.cell);
        });
        for (auto& s : selSet) s.second += dRow;
        selRow += dRow;
        if (hear)
        {
            std::vector<int> pitches;
            for (auto& n : sel) if (pitches.size() < 8) pitches.push_back (n.pitch + dPitch);
            auditionChord (pitches);
            juce::Component::SafePointer<PianoRoll> sp (this);
            juce::Timer::callAfterDelay (250, [sp] { if (sp != nullptr) sp->stopAudition(); });
        }
        return true;
    }

    // A message in the info line for a few seconds (the timer writes the help there otherwise)
    void say (const juce::String& text) { sayText = text; sayUntil = juce::Time::getMillisecondCounter() + 3000; info.setText (text, juce::dontSendNotification); }

    // First note column that is free at this row (not inside a note); honours the "Draw in" choice.
    int freeLane (Pattern& p, int row)
    {
        const int cols = columnCount();
        for (int c = 0; c < cols; ++c)
        {
            const int lane = leader + c;
            if (drawLane >= 0 && c != drawLane) continue;
            bool busy = p.at (row, lane).note != kNone;
            for (int r = row - 1; r >= 0 && ! busy; --r)
            {
                const int nn = p.at (r, lane).note;
                if (nn == kNone) continue;
                busy = nn >= 0; // inside a note that has not been ended yet
                break;
            }
            if (! busy) return lane;
        }
        return -1;
    }

    static void removeNote (Pattern& p, const Note& n)
    {
        p.at (n.row, n.lane) = Cell {};
        const int e = n.row + n.len;
        if (e < p.numRows && p.at (e, n.lane).note == kNoteOff) p.at (e, n.lane) = Cell {};
    }

    static void placeNote (Pattern& p, int lane, int row, int len, int pitch, Cell cell)
    {
        int maxLen = 1;
        while (row + maxLen < p.numRows && p.at (row + maxLen, lane).note == kNone) ++maxLen;
        len = juce::jlimit (1, maxLen, len);
        cell.note = pitch;
        p.at (row, lane) = cell;
        const int e = row + len;
        if (e < p.numRows && p.at (e, lane).note == kNone) { Cell off; off.note = kNoteOff; p.at (e, lane) = off; }
    }

    void setSelectedVelocity (int v)   // every selected note
    {
        const auto sel = selectedNotes();
        if (sel.empty()) return;
        doEdit ([&] (Pattern& p) { for (auto& n : sel) p.at (n.row, n.lane).vol = v; });
        repaint();
    }

    void syncVelocity (const Cell& c)
    {
        updatingVel = true;
        velSlider.setValue (c.vol >= 0 ? c.vol : 128, juce::dontSendNotification);
        updatingVel = false;
    }

    void audition (int pitch)
    {
        stopAudition();
        previewPitch = pitch;
        engine.previewNote (leader, instrumentForTrack(), pitch, 1.0f);
    }

    void stopAudition()
    {
        if (previewPitch >= 0) { engine.previewOff (leader, previewPitch); previewPitch = -1; }
        for (int q : previewMore) engine.previewOff (leader, q);
        previewMore.clear();
    }

    void auditionChord (const std::vector<int>& pitches)   // the notes of a moved selection together
    {
        stopAudition();
        if (pitches.empty()) return;
        audition (pitches.front());
        for (size_t i = 1; i < pitches.size(); ++i) { engine.previewNote (leader, instrumentForTrack(), pitches[i], 1.0f); previewMore.push_back (pitches[i]); }
    }

    void drawNote (juce::Graphics& g, const Theme& th, const Note& n, bool sel)
    {
        const auto r = noteRect (n);
        const int c = n.lane - leader;
        auto col = th.rollNote.withRotatedHue (0.11f * (float) c);
        const float a = n.cell.vol >= 0 ? 0.45f + 0.55f * (float) n.cell.vol / 128.0f : 1.0f;
        g.setColour (col.withAlpha (a));
        tk::sqFill (g, r, 3.0f);
        g.setColour (sel ? juce::Colours::white : col.brighter (0.5f));
        tk::sqDraw (g, r.reduced (0.5f), 3.0f, sel ? 1.8f : 1.0f);
        if (r.getWidth() > 34.0f)
        {
            g.setColour (th.accentText);
            g.setFont (monoFont (10.5f, true));
            g.drawText (noteName (n.pitch, song.tuning), r.reduced (4.0f, 0.0f), juce::Justification::centredLeft, false);
        }
    }

    void drawKeys (juce::Graphics& g, const Theme& th)
    {
        g.saveState();
        g.reduceClipRegion (0, (int) rulerH, (int) keyW, getHeight() - (int) rulerH - (int) lowerH());
        const int visTop = topNote, visBottom = juce::jmax (0, topNote - (int) ((getHeight() - rulerH - lowerH()) / noteH));
        for (int pitch = visTop; pitch >= visBottom && pitch >= 0; --pitch)
        {
            const int pc = pitch % 12;
            const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
            const float y = yOfPitch (pitch);
            const bool down = pitch == previewPitch || pitch == keyPitch;
            g.setColour (down ? th.accent2 : black ? th.window : th.text.withAlpha (th.dark ? 0.9f : 0.15f));
            g.fillRect (0.0f, y, black ? keyW * 0.62f : keyW, noteH);
            g.setColour (th.border);
            g.fillRect (0.0f, y + noteH - 1.0f, keyW, 1.0f);
            if (scaleOn() && inScale (pitch))   // a dot on every key of the scale, the root in the second colour
            {
                g.setColour (isRoot (pitch) ? th.accent2 : th.accent);
                g.fillEllipse (4.0f, y + noteH * 0.5f - 3.0f, 6.0f, 6.0f);
            }
            if (song.tuning.standard() ? pc == 0 : song.tuning.stepOf (pitch) == 0)
            {
                g.setColour (th.dark ? juce::Colours::black : th.text);
                g.setFont (monoFont (10.5f, true));
                g.drawText (noteName (pitch, song.tuning), (int) (keyW - 34.0f), (int) y, 30, (int) noteH, juce::Justification::centredRight, false);
            }
        }
        g.restoreState();
        g.setColour (th.card);
        g.fillRect (0.0f, 0.0f, (float) getWidth(), rulerH - 1.0f);
        g.setColour (th.textDim);
        g.setFont (uiFont (11.5f, true));
        g.drawText (" Track " + juce::String (leader + 1), 0, 0, (int) keyW, (int) rulerH, juce::Justification::centredLeft, false);
        // time ruler numbers are drawn with the grid
    }

    void fitOnce (const Pattern& p)
    {
        if (fitted) return;
        fitted = true;
        rowW = juce::jlimit (8.0f, 48.0f, ((float) getWidth() - keyW - 8.0f) / (float) juce::jmax (1, p.numRows));
        int lo = 119, hi = 0;
        for (auto& n : collect()) { lo = juce::jmin (lo, n.pitch); hi = juce::jmax (hi, n.pitch); }
        const int visible = (int) ((getHeight() - rulerH - lowerH()) / noteH);
        topNote = hi >= lo ? juce::jlimit (visible, 119, (hi + lo) / 2 + visible / 2) : juce::jlimit (visible, 119, 72 + visible / 2);
    }

    void rebuildLaneBox()
    {
        const int cols = columnCount();
        if (cols == laneBoxCols) return;
        laneBoxCols = cols;
        laneBox.clear (juce::dontSendNotification);
        laneBox.addItem ("Free column", 1);
        for (int c = 0; c < cols; ++c) laneBox.addItem ("Column " + juce::String (c + 1), c + 2);
        laneBox.setSelectedId (1, juce::dontSendNotification);
        drawLane = -1;
    }

    void timerCallback() override
    {
        if (leader >= song.numTracks || song.tracks[leader].joined)
        {
            stopTimer();
            if (onGone) onGone();
            return;
        }
        rebuildLaneBox();
        syncScaleBoxes();
        if (auto* w = findParentComponentOfClass<juce::DocumentWindow>())
        {
            const auto& tr = song.tracks[leader];
            const int ti = tr.inst;
            const auto title = "Piano roll - " + (tr.name.isNotEmpty() ? tr.name : trackName (leader))
                               + (ti >= 0 && ti < (int) song.instruments.size() ? "  (" + song.instruments[(size_t) ti].name + ")" : juce::String())
                               + (fixedPat >= 0 && fixedPat < (int) song.patterns.size() ? "  -  clip " + (song.patterns[(size_t) fixedPat].name.isNotEmpty() ? song.patterns[(size_t) fixedPat].name : "pattern " + juce::String (fixedPat)) : juce::String());
            if (w->getName() != title) w->setName (title);
        }
        if (! selSet.empty() && selPat != patIndex()) clearSel();   // the roll shows another pattern now
        if (auto* p = pat(); p != nullptr && juce::Time::getMillisecondCounter() > sayUntil)
        {
            const int ns = (int) selectedNotes().size();
            info.setText ("Pattern " + juce::String (patIndex()) + (ns > 1 ? "   |   " + juce::String (ns) + " notes selected" : juce::String())
                              + "   |   Shift+drag: select, Shift+Up/Down: octave   (" + juce::String (p->numRows) + " rows)", juce::dontSendNotification);
        }
        repaint();
    }

    Song& song;
    Engine& engine;
    TrackerGrid& grid;
    int leader;
    int fixedPat = -1;                  // >= 0: this roll edits that pattern (a session clip)
    bool autoOn = false, autoDrag = false;
    int autoPoint = -1;
    int firstRow = 0, topNote = 84, drawLane = -1, laneBoxCols = -1, selLane = -1, selRow = -1, previewPitch = -1, keyPitch = -1;
    float rowW = 24.0f, noteH = 16.0f;
    bool fitted = false, updatingVel = false;
    std::vector<std::pair<int, int>> selSet;   // the selected notes: (column, row) of the cell each starts in
    int selPat = -1;                           // the pattern the selection is in
    bool boxOn = false, groupClick = false;    // a selection box is being dragged / a note of a selection was pressed
    juce::Point<float> boxFrom, boxTo;
    std::vector<int> previewMore;              // the other notes of a moved chord that sound for a moment
    juce::String sayText;
    juce::uint32 sayUntil = 0;
    Drag drag;
    juce::TextButton autoBtn { "Automation" }, paramBtn;
    juce::Label velLabel, laneLabel, info;
    juce::Slider velSlider;
    juce::ComboBox laneBox, keyBox, scaleBox;
    juce::Label scaleLabel;
    ColourSwatch tintBtn;
    juce::TooltipWindow tips { this, 600 };   // (the main window's tooltips do not reach this window)

    bool scaleOn() const { return song.scaleType >= 0 && song.scaleType < (int) melodyScales().size(); }
    bool inScale (int pitch) const
    {
        const int pc = ((pitch - song.scaleRoot) % 12 + 12) % 12;
        for (int n : melodyScales()[(size_t) song.scaleType].notes) if (n == pc) return true;
        return false;
    }
    bool isRoot (int pitch) const { return ((pitch - song.scaleRoot) % 12 + 12) % 12 == 0; }
    void syncScaleBoxes()   // (also when another piano roll or a loaded song changed them)
    {
        const int k = juce::jlimit (0, 11, song.scaleRoot) + 1, s = (scaleOn() ? song.scaleType : -1) + 2;
        if (keyBox.getSelectedId() != k) keyBox.setSelectedId (k, juce::dontSendNotification);
        if (scaleBox.getSelectedId() != s) scaleBox.setSelectedId (s, juce::dontSendNotification);
    }
};

//==============================================================================
// Separate window so the roll can live on a second screen.
class PianoRollWindow : public juce::DocumentWindow
{
public:
    PianoRollWindow (Song& s, Engine& e, TrackerGrid& g, int leader, int fixedPattern, std::function<void (PianoRollWindow*)> onClose)
        : juce::DocumentWindow ("Piano roll", Config::get().theme().card, juce::DocumentWindow::allButtons), closeFn (std::move (onClose))
    {
        setUsingNativeTitleBar (true);
        roll = new PianoRoll (s, e, g, leader, fixedPattern);
        roll->onGone = [this] { if (closeFn) closeFn (this); };
        setContentOwned (roll, false);
        setResizable (true, true);
        setResizeLimits (520, 320, 4000, 3000);
        floatwin::makeFullScreenAble (*this, true);   // maximise button + F11
        centreWithSize (1000, 560);
        setVisible (true);
    }

    int getLeader() const { return roll->getLeader(); }
    void setLeader (int t) { roll->setLeader (t); }
    int getFixedPattern() const { return roll->getFixedPattern(); }
    PianoRoll* getRoll() { return roll; }
    void closeButtonPressed() override { if (closeFn) closeFn (this); }

private:
    PianoRoll* roll = nullptr;
    std::function<void (PianoRollWindow*)> closeFn;
};
} // namespace tk
