#pragma once
#include "TrackerGrid.h"
#include "Session.h"

namespace tk
{
// Session view (0.3.82), after Ableton Live: a grid of clips. Every column is a track, every row a scene. A clip is the notes of that track in a
// pattern (the same thing as a block of the lane view), so what you play here is what the pattern editor and the lane view show.
//
//  - the triangle of a clip launches it: it starts at the next quantise point (bar, beat ...) and loops until another clip of the track is launched
//    or the track is stopped; every track runs on its own, with its own loop length
//  - the triangle of a scene launches all its clips; a track with no clip in the scene stops
//  - the stop square under a track stops it (a click on an empty slot does the same)
//  - drag a clip to move it (Ctrl: copy); to another track the notes are copied into a new pattern
//  - right-click: create / duplicate / delete a clip, colour, deactivate, edit; right-click a scene for insert / duplicate / capture
//  - Rec records the clips you launch; "To arrangement" writes the recording as slots at the end of the song
class SessionView : public juce::Component, private juce::Timer, private juce::ScrollBar::Listener
{
public:
    SessionView (Song& s, Engine& e, TrackerGrid& g) : song (s), engine (e), grid (g)
    {
        setOpaque (true);
        setWantsKeyboardFocus (true);
        for (auto* b : { &hBar, &vBar }) { b->addListener (this); b->setAutoHide (false); addAndMakeVisible (*b); }
        for (auto* b : { &stopBtn, &stopAllBtn, &addSceneBtn, &fromArrBtn, &toArrBtn, &undoBtn, &redoBtn }) { b->setWantsKeyboardFocus (false); addAndMakeVisible (*b); }
        recBtn.setClickingTogglesState (true); recBtn.setWantsKeyboardFocus (false); addAndMakeVisible (recBtn);
        quant.addItem ("None (next row)", 1); quant.addItem ("1 beat", 2); quant.addItem ("1 bar", 3); quant.addItem ("2 bars", 4); quant.addItem ("4 bars", 5); quant.addItem ("End of the clip", 6);
        quant.setSelectedId (3, juce::dontSendNotification);
        quant.setWantsKeyboardFocus (false);
        quant.onChange = [this] { if (song.sessionQuant != quant.getSelectedId() - 1) { pushUndo ({}); song.sessionQuant = quant.getSelectedId() - 1; } };
        addAndMakeVisible (quant);
        quantLbl.setText ("Launch quantise:", juce::dontSendNotification); quantLbl.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (quantLbl);
        stopBtn.setTooltip ("Stop the transport (every clip stops at once)");
        stopAllBtn.setTooltip ("Stop all clips at the next quantise point");
        addSceneBtn.setTooltip ("Add an empty scene (a new row)");
        fromArrBtn.setTooltip ("Replace the scenes by one scene per pattern of the arrangement, with a clip wherever the pattern has notes");
        recBtn.setTooltip ("Record: the clips you launch are written down (the first launch starts it). Press Stop, then 'To arrangement'.");
        toArrBtn.setTooltip ("Write the recorded performance as new slots at the end of the song (notes and note commands; automation curves are not copied)");
        undoBtn.setTooltip ("Undo the last change to the clips or scenes (Ctrl+Z)");
        redoBtn.setTooltip ("Redo (Ctrl+Y)");
        undoBtn.onClick = [this] { if (! undoorder::mine (this, false)) { info = "The tracks were changed since: Ctrl+Z takes that back first"; repaint(); return; } undo(); };
        redoBtn.onClick = [this] { if (! undoorder::mine (this, true)) { info = "The tracks were changed since: Ctrl+Y brings that back first"; repaint(); return; } redo(); };
        stopBtn.onClick = [this] { engine.stop(); repaint(); };
        stopAllBtn.onClick = [this] { engine.stopAllClips(); };
        addSceneBtn.onClick = [this] { addScene (-1); };
        fromArrBtn.onClick = [this] { pushUndo ({}); { const juce::ScopedLock sl (song.lock); song.scenesFromArrangement(); } edited(); };
        recBtn.onClick = [this] { engine.sessRecord = recBtn.getToggleState(); };
        toArrBtn.onClick = [this] { toArrangement(); };
        refreshUndoButtons();
        startTimerHz (30);
    }

    std::function<void (int pattern, int track)> onOpenClip;      // double-click: the piano roll of that clip (its own pattern)
    std::function<void (int pattern, int track)> onOpenPattern;   // the menu: the pattern editor on that pattern
    std::function<void()> onEdited;                            // scenes, patterns or the order list changed
    std::function<void (int)> onMixRoute;                      // click the coloured band: choose the mixer channel of a track
    std::function<void()> onMixChanged;                        // mute / solo changed here

    void refresh()
    {
        if (song.scenes.empty()) { const juce::ScopedLock sl (song.lock); song.scenesFromArrangement(); }
        quant.setSelectedId (juce::jlimit (0, 5, song.sessionQuant) + 1, juce::dontSendNotification);
        updateBars(); repaint();
    }
    void visibilityChanged() override { if (isVisible()) refresh(); }

    //==========================================================================
    // Undo / redo of everything done in this view: scenes, clips, colours, names, activation, the order list (To arrangement) and the patterns they touch
    struct UndoStep { std::vector<Scene> scenes; std::vector<int> order; int quant = 2; int numPatterns = 0; std::vector<std::pair<int, Pattern>> pats; };
    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }
    void undo() { if (! undoorder::mine (this, false)) return; if (! undoStack.empty()) undoorder::undone (this); stepUndo (undoStack, redoStack); }
    void redo() { if (! undoorder::mine (this, true)) return; if (! redoStack.empty()) undoorder::redone (this); stepUndo (redoStack, undoStack); }
    // call BEFORE an edit; pats = the patterns the edit changes (patterns it appends are dropped on undo by themselves)
    void pushUndo (const std::vector<int>& pats)
    {
        undoStack.push_back (snapshot (pats, false)); undoorder::note (this);
        if (undoStack.size() > 40) undoStack.erase (undoStack.begin());
        redoStack.clear();
        refreshUndoButtons();
    }
    void clearUndo() { undoStack.clear(); redoStack.clear(); refreshUndoButtons(); }
    void tracksMoved (const TrackRemap& r) { const int t = r.place (selTrack); selTrack = t == TrackRemap::kLost ? -1 : t; if (isShowing()) refresh(); }
    void dropLastUndo() { if (! undoStack.empty()) { undoStack.pop_back(); undoorder::forget (this); } refreshUndoButtons(); }

    // (built-in checks)
    void testPush (const std::vector<int>& p) { pushUndo (p); }
    void testRename (int s, const juce::String& n) { pushUndo ({}); const juce::ScopedLock sl (song.lock); song.scenes[(size_t) s].name = n; }
    void testToggle (int s, int lead) { toggleActive (s, lead); }
    void testDelete (int s, int lead) { deleteClip (s, lead); }
    void testAddScene() { addScene (-1); }
    int testToArrangement() { return toArrangementCore(); }
    juce::String testInfo() const { return info; }

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        g.fillAll (th.patBg);
        if (song.scenes.empty()) { const juce::ScopedLock sl (song.lock); song.scenesFromArrangement(); }
        leaders.clear();
        for (int t = 0; t < song.numTracks; ++t) if (! song.tracks[t].joined) leaders.push_back (t);
        const int nl = (int) leaders.size(), ns = (int) song.scenes.size();
        const auto area = clipArea();
        const bool sess = engine.isPlaying() && engine.sessionMode.load();
        const bool blink = (juce::Time::getMillisecondCounter() / 250) % 2 == 0;

        // ---- the clips
        {
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (area);
            for (int s = 0; s < ns; ++s)
            {
                const int y = area.getY() + s * rowH - scrollY;
                if (y + rowH < area.getY() || y > area.getBottom()) continue;
                for (int li = 0; li < nl; ++li)
                {
                    const int x = area.getX() + li * colW - scrollX;
                    if (x + colW < area.getX() || x > area.getRight()) continue;
                    paintSlot (g, th, juce::Rectangle<float> ((float) x, (float) y, (float) colW, (float) rowH).reduced (1.5f), s, leaders[(size_t) li], sess, blink);
                }
            }
            if (dragging && dropScene >= 0 && dropLi >= 0 && dropLi < nl)
            {
                const auto r = juce::Rectangle<float> ((float) (area.getX() + dropLi * colW - scrollX), (float) (area.getY() + dropScene * rowH - scrollY), (float) colW, (float) rowH).reduced (1.5f);
                g.setColour (th.accent2.withAlpha (0.25f)); tk::sqFill (g, r, 5.0f);
                g.setColour (th.accent2); tk::sqDraw (g, r.reduced (0.5f), 5.0f, 2.0f);
                g.setFont (uiFont (11.0f, true));
                g.drawText (dragCopy ? "copy here" : "move here", r.reduced (6.0f, 2.0f), juce::Justification::centredRight, true);
            }
        }

        // ---- the track headers
        {
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (area.getX(), topH, area.getWidth(), headH);
            g.setColour (th.card); g.fillRect (0, topH, getWidth(), headH);
            for (int li = 0; li < nl; ++li)
            {
                const int x = area.getX() + li * colW - scrollX, lead = leaders[(size_t) li];
                if (x + colW < area.getX() || x > area.getRight()) continue;
                const auto& tr = song.tracks[lead];
                const bool cur = song.leaderOf (grid.cursorTrack) == lead;
                if (cur) { g.setColour (th.accent.withAlpha (0.16f)); g.fillRect (x, topH, colW, headH); }
                const int ai = tr.inst;
                drawMixBand (g, { (float) x + 3.0f, (float) topH + 2.0f, (float) colW - 7.0f, (float) bandH }, song, lead, uiFont (12.0f, true));
                g.setColour (th.text); g.setFont (uiFont (12.5f, true));
                g.drawText (tr.name.isNotEmpty() ? tr.name : trackName (lead), x + 6, topH + bandH + 3, colW - 10, 16, juce::Justification::centredLeft, true);
                g.setColour (th.accent2.withAlpha (0.85f)); g.setFont (uiFont (10.5f));
                g.drawText (ai >= 0 && ai < (int) song.instruments.size() ? song.instruments[(size_t) ai].name : juce::String ("no instrument"), x + 6, topH + bandH + 19, colW - 10, 14, juce::Justification::centredLeft, true);
                auto btn = [&] (juce::Rectangle<int> r, const char* txt, bool on, juce::Colour onCol)
                {
                    g.setColour (on ? onCol : th.raised); g.fillRoundedRectangle (r.toFloat(), 3.0f);
                    g.setColour (on ? onCol : th.border); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 3.0f, 1.0f);
                    g.setColour (on ? juce::Colours::white : th.text); g.setFont (uiFont (10.5f, true));
                    g.drawText (txt, r, juce::Justification::centred);
                };
                btn (muteRect (x), "M", tr.mute, th.danger);
                btn (soloRect (x), "S", tr.solo, th.accent);
                const float lvl = juce::jmin (1.0f, engine.getTrackLevel (lead));
                const auto mr = juce::Rectangle<float> ((float) x + 50.0f, (float) topH + 56.0f, (float) colW - 60.0f, 6.0f);
                g.setColour (th.field); g.fillRoundedRectangle (mr, 2.0f);
                if (lvl > 0.0f) { g.setColour (lvl > 0.92f ? th.danger : th.accent2); g.fillRoundedRectangle (mr.withWidth (mr.getWidth() * lvl), 2.0f); }
                g.setColour (th.border); g.fillRect (x + colW - 1, topH, 1, headH);
            }
        }

        // ---- the stop row under the clips
        {
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (area.getX(), stopY(), area.getWidth(), stopH);
            g.setColour (th.card); g.fillRect (0, stopY(), getWidth(), stopH);
            for (int li = 0; li < nl; ++li)
            {
                const int x = area.getX() + li * colW - scrollX, lead = leaders[(size_t) li];
                if (x + colW < area.getX() || x > area.getRight()) continue;
                const bool stopping = sess && engine.getClipQueued (lead) == -1;
                const bool playing = sess && engine.getClipPlaying (lead) >= 0;
                const auto r = juce::Rectangle<float> ((float) x + 4.0f, (float) stopY() + 4.0f, (float) colW - 8.0f, (float) stopH - 8.0f);
                g.setColour (stopping && blink ? th.danger : th.raised); tk::sqFill (g, r, 4.0f);
                g.setColour (playing ? th.text : th.textDim.withAlpha (0.6f));
                g.fillRect (r.getCentreX() - 4.0f, r.getCentreY() - 4.0f, 8.0f, 8.0f);
                g.setColour (th.border); g.fillRect (x + colW - 1, stopY(), 1, stopH);
            }
        }

        // ---- the scenes on the right
        {
            juce::Graphics::ScopedSaveState ss (g);
            const auto sa = sceneArea();
            g.setColour (th.card); g.fillRect (sa.getX(), topH, sceneW, getHeight() - topH);
            g.setColour (th.textDim); g.setFont (uiFont (11.0f, true));
            g.drawText ("SCENES", sa.getX() + 8, topH, sceneW - 10, headH, juce::Justification::centredLeft);
            g.reduceClipRegion (sa);
            for (int s = 0; s < ns; ++s)
            {
                const int y = sa.getY() + s * rowH - scrollY;
                if (y + rowH < sa.getY() || y > sa.getBottom()) continue;
                const auto r = juce::Rectangle<float> ((float) sa.getX() + 2.0f, (float) y + 1.5f, (float) sceneW - 4.0f, (float) rowH - 3.0f);
                bool all = sess, any = false;
                for (int t : leaders) { const int pi = song.scenes[(size_t) s].clip[(size_t) t]; if (pi < 0) continue; any = true; all = all && engine.getClipPlaying (t) == pi; }
                all = all && any;
                g.setColour (all ? th.accent2 : th.raised); tk::sqFill (g, r, 5.0f);
                if (s == selScene) { g.setColour (th.accent); tk::sqDraw (g, r.reduced (0.5f), 5.0f, 2.0f); }
                const auto tri = juce::Rectangle<float> (r.getX() + 6.0f, r.getCentreY() - 7.0f, 14.0f, 14.0f);
                juce::Path p; p.addTriangle (tri.getX(), tri.getY(), tri.getX(), tri.getBottom(), tri.getRight(), tri.getCentreY());
                g.setColour (all ? juce::Colours::black.withAlpha (0.8f) : th.text); g.fillPath (p);
                g.setFont (uiFont (12.0f, true));
                const auto nm = song.scenes[(size_t) s].name;
                g.drawText (juce::String (s + 1) + (nm.isNotEmpty() ? "  " + nm : juce::String()), (int) r.getX() + 26, (int) r.getY(), (int) r.getWidth() - 30, (int) r.getHeight(), juce::Justification::centredLeft, true);
            }
            g.setColour (th.accent2); g.setFont (uiFont (11.0f, true));
        }
        g.setColour (th.border); g.fillRect (sceneArea().getX() - 1, topH, 1, getHeight() - topH);
        g.fillRect (0, topH + headH - 1, getWidth(), 1);
        g.setColour (th.card); g.fillRect (0, 0, getWidth(), topH);
        g.setColour (th.border); g.fillRect (0, topH - 1, getWidth(), 1);
        if (info.isNotEmpty()) { g.setColour (th.accent2); g.setFont (uiFont (12.0f, true)); g.drawText (info, infoRect, juce::Justification::centredLeft, true); }
    }

    void resized() override
    {
        auto tb = juce::Rectangle<int> (0, 0, getWidth(), topH).reduced (6, 5);
        stopBtn.setBounds (tb.removeFromLeft (64)); tb.removeFromLeft (4);
        stopAllBtn.setBounds (tb.removeFromLeft (76)); tb.removeFromLeft (10);
        quantLbl.setBounds (tb.removeFromLeft (110)); quant.setBounds (tb.removeFromLeft (130)); tb.removeFromLeft (10);
        addSceneBtn.setBounds (tb.removeFromLeft (80)); tb.removeFromLeft (4);
        fromArrBtn.setBounds (tb.removeFromLeft (130)); tb.removeFromLeft (14);
        recBtn.setBounds (tb.removeFromLeft (54)); tb.removeFromLeft (4);
        toArrBtn.setBounds (tb.removeFromLeft (120)); tb.removeFromLeft (14);
        undoBtn.setBounds (tb.removeFromLeft (52)); tb.removeFromLeft (4);
        redoBtn.setBounds (tb.removeFromLeft (52)); tb.removeFromLeft (10);
        infoRect = tb;
        hBar.setBounds (0, getHeight() - barT, juce::jmax (0, getWidth() - sceneW - barT), barT);
        vBar.setBounds (getWidth() - barT, topH + headH, barT, juce::jmax (0, getHeight() - topH - headH - stopH - barT));
        updateBars();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        dragging = false; dragFromScene = -1;
        const auto area = clipArea(), sa = sceneArea();
        const int nl = (int) leaders.size(), ns = (int) song.scenes.size();
        const auto p = e.getPosition();
        if (e.y < topH) return;
        if (e.y < topH + headH)   // a track header
        {
            if (e.x >= area.getRight()) return;
            const int li = (e.x - area.getX() + scrollX) / colW;
            if (e.x < area.getX() || li < 0 || li >= nl) return;
            const int lead = leaders[(size_t) li], x = area.getX() + li * colW - scrollX;
            if (e.y >= topH && e.y < topH + bandH + 2 && onMixRoute) { grid.cursorTrack = lead; onMixRoute (lead); }
            else if (muteRect (x).contains (p)) { const juce::ScopedLock sl (song.lock); song.tracks[lead].mute = ! song.tracks[lead].mute; if (onMixChanged) onMixChanged(); }
            else if (soloRect (x).contains (p)) { const juce::ScopedLock sl (song.lock); song.tracks[lead].solo = ! song.tracks[lead].solo; if (onMixChanged) onMixChanged(); }
            else if (e.getNumberOfClicks() >= 2 && e.y < topH + bandH + 19)
                InlineNameEditor::show (*this, { x + 2, topH + bandH + 1, colW - 6, 20 }, song.tracks[lead].name, [safe = juce::Component::SafePointer<SessionView> (this), lead] (const juce::String& nm)
                {
                    if (safe == nullptr) return;
                    { const juce::ScopedLock sl (safe->song.lock); safe->song.tracks[lead].name = nm; }
                    if (safe->onMixChanged) safe->onMixChanged();
                    safe->repaint();
                });
            else grid.cursorTrack = lead;
            repaint();
            return;
        }
        if (e.y >= stopY() && e.y < stopY() + stopH && e.x < area.getRight())   // the stop row
        {
            const int li = (e.x - area.getX() + scrollX) / colW;
            if (e.x >= area.getX() && li >= 0 && li < nl) engine.stopClip (leaders[(size_t) li]);
            return;
        }
        if (e.x >= sa.getX() && e.y >= sa.getY() && e.y < sa.getBottom())   // a scene
        {
            const int s = (e.y - sa.getY() + scrollY) / rowH;
            if (s < 0 || s >= ns) return;
            selScene = s;
            if (e.mods.isPopupMenu()) { showSceneMenu (s); return; }
            if (e.x < sa.getX() + 26) { engine.launchScene (s); selTrack = -1; }
            else if (e.getNumberOfClicks() >= 2) renameScene (s);
            repaint();
            return;
        }
        if (! area.contains (p)) return;
        const int s = (e.y - area.getY() + scrollY) / rowH, li = (e.x - area.getX() + scrollX) / colW;
        if (s < 0 || s >= ns || li < 0 || li >= nl) return;
        const int lead = leaders[(size_t) li], pi = song.scenes[(size_t) s].clip[(size_t) lead];
        selScene = s; selTrack = lead; grid.cursorTrack = lead;
        if (e.mods.isPopupMenu()) { showClipMenu (s, lead); return; }
        const int cx = area.getX() + li * colW - scrollX;
        if (pi < 0) { engine.stopClip (lead); repaint(); return; }   // (an empty slot stops the track, as in Live)
        if (e.x - cx < 28) { engine.launchClip (lead, pi); repaint(); return; }
        if (e.getNumberOfClicks() >= 2) { if (onOpenClip) onOpenClip (pi, lead); return; }
        dragFromScene = s; dragFromTrack = lead; dragStart = p; dropScene = s; dropLi = li;
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragFromScene < 0) return;
        if (! dragging && e.getPosition().getDistanceFrom (dragStart) < 6) return;
        dragging = true; dragCopy = e.mods.isCtrlDown();
        const auto area = clipArea();
        dropScene = juce::jlimit (0, juce::jmax (0, (int) song.scenes.size() - 1), (e.y - area.getY() + scrollY) / rowH);
        dropLi = juce::jlimit (0, juce::jmax (0, (int) leaders.size() - 1), (e.x - area.getX() + scrollX) / colW);
        if (e.x > area.getRight() - 24) scrollX += 16; else if (e.x < area.getX() + 24) scrollX -= 16;
        if (e.y > area.getBottom() - 16) scrollY += 12; else if (e.y < area.getY() + 16) scrollY -= 12;
        updateBars(); repaint();
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        const bool did = dragging;
        dragging = false;
        if (did && dragFromScene >= 0 && dropLi >= 0 && dropLi < (int) leaders.size())
        {
            bool ok;
            pushUndo ({});
            { const juce::ScopedLock sl (song.lock); ok = sessionMoveClip (song, dragFromScene, dragFromTrack, dropScene, leaders[(size_t) dropLi], dragCopy); }
            if (! ok) dropLastUndo();
            if (ok) { selScene = dropScene; selTrack = leaders[(size_t) dropLi]; edited(); }
        }
        dragFromScene = -1;
        repaint();
    }

    bool keyPressed (const juce::KeyPress& k) override
    {
        const int ns = (int) song.scenes.size(), nl = (int) leaders.size();
        if (k.getModifiers().isCtrlDown() && (k.getKeyCode() == 'Z' || k.getKeyCode() == 'z')) { if (k.getModifiers().isShiftDown()) redo(); else undo(); return true; }
        if (k.getModifiers().isCtrlDown() && (k.getKeyCode() == 'Y' || k.getKeyCode() == 'y')) { redo(); return true; }
        if (ns == 0 || nl == 0) return false;
        auto li = [&] { for (int i = 0; i < nl; ++i) if (leaders[(size_t) i] == selTrack) return i; return 0; };
        const int code = k.getKeyCode();
        if (code == juce::KeyPress::upKey)    { selScene = juce::jlimit (0, ns - 1, selScene - 1); repaint(); return true; }
        if (code == juce::KeyPress::downKey)  { selScene = juce::jlimit (0, ns - 1, selScene + 1); repaint(); return true; }
        if (code == juce::KeyPress::leftKey)  { selTrack = leaders[(size_t) juce::jlimit (0, nl - 1, li() - 1)]; grid.cursorTrack = selTrack; repaint(); return true; }
        if (code == juce::KeyPress::rightKey) { selTrack = leaders[(size_t) juce::jlimit (0, nl - 1, li() + 1)]; grid.cursorTrack = selTrack; repaint(); return true; }
        if (selScene < 0 || selScene >= ns) return false;
        if (code == juce::KeyPress::returnKey)   // Return: launch the clip (Shift: the scene), and go on to the next scene
        {
            if (k.getModifiers().isShiftDown() || selTrack < 0) engine.launchScene (selScene);
            else { const int pi = song.scenes[(size_t) selScene].clip[(size_t) selTrack]; if (pi >= 0) engine.launchClip (selTrack, pi); else engine.stopClip (selTrack); }
            selScene = juce::jmin (ns - 1, selScene + 1);
            repaint();
            return true;
        }
        if (selTrack >= 0 && (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey)) { deleteClip (selScene, selTrack); return true; }
        if (selTrack >= 0 && k.getTextCharacter() == '0') { toggleActive (selScene, selTrack); return true; }
        return false;
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const float d = w.deltaY != 0.0f ? w.deltaY : w.deltaX;
        if (e.mods.isShiftDown() || w.deltaX != 0.0f) scrollX -= (int) (d * 240.0f); else scrollY -= (int) (d * 180.0f);
        updateBars(); repaint();
    }

private:
    static constexpr int topH = 36, bandH = 15, headH = 66, stopH = 26, sceneW = 140, colW = 124, rowH = 36, barT = 14;

    juce::Rectangle<int> clipArea() const { return { 0, topH + headH, juce::jmax (0, getWidth() - sceneW), juce::jmax (0, getHeight() - topH - headH - stopH - barT) }; }
    juce::Rectangle<int> sceneArea() const { return { getWidth() - sceneW, topH + headH, sceneW - barT, juce::jmax (0, getHeight() - topH - headH - stopH - barT) }; }
    int stopY() const { return getHeight() - barT - stopH; }
    juce::Rectangle<int> muteRect (int x) const { return { x + 6, topH + 50, 18, 14 }; }
    juce::Rectangle<int> soloRect (int x) const { return { x + 26, topH + 50, 18, 14 }; }

    void timerCallback() override
    {
        if (! isShowing()) return;
        const bool playing = engine.isPlaying() && engine.sessionMode.load();
        if (info.isNotEmpty() && --infoTicks <= 0) { info.clear(); repaint(); }
        toArrBtn.setEnabled (! engine.sessLog.empty() && ! playing && engine.getSessionEndRow() > 0);
        if (playing || engine.isPlaying() || wasPlaying) repaint();
        wasPlaying = playing || engine.isPlaying();
    }

    void scrollBarMoved (juce::ScrollBar* b, double v) override { if (b == &hBar) scrollX = (int) v; else scrollY = (int) v; repaint(); }
    void updateBars()
    {
        const int nl = (int) leaders.size() > 0 ? (int) leaders.size() : song.numLeaders(), ns = (int) song.scenes.size();
        const auto area = clipArea();
        const int totalW = nl * colW, totalH = ns * rowH;
        scrollX = juce::jlimit (0, juce::jmax (0, totalW - area.getWidth()), scrollX);
        scrollY = juce::jlimit (0, juce::jmax (0, totalH - area.getHeight()), scrollY);
        hBar.setRangeLimits (0.0, (double) juce::jmax (totalW, area.getWidth())); hBar.setCurrentRange ((double) scrollX, (double) area.getWidth(), juce::dontSendNotification);
        vBar.setRangeLimits (0.0, (double) juce::jmax (totalH, area.getHeight())); vBar.setCurrentRange ((double) scrollY, (double) area.getHeight(), juce::dontSendNotification);
    }

    void edited() { updateBars(); refreshUndoButtons(); repaint(); if (onEdited) onEdited(); }
    void refreshUndoButtons() { undoBtn.setEnabled (canUndo()); redoBtn.setEnabled (canRedo()); }

    UndoStep snapshot (const std::vector<int>& pats, bool alsoTail, int keepFrom = 0)
    {
        const juce::ScopedLock sl (song.lock);
        UndoStep u;
        u.scenes = song.scenes; u.order = song.order; u.quant = song.sessionQuant; u.numPatterns = (int) song.patterns.size();
        for (int i : pats) if (i >= 0 && i < (int) song.patterns.size()) u.pats.emplace_back (i, song.patterns[(size_t) i]);
        if (alsoTail) for (int i = juce::jmax (0, keepFrom); i < (int) song.patterns.size(); ++i) u.pats.emplace_back (i, song.patterns[(size_t) i]);   // patterns that are about to be dropped (a redo needs them)
        return u;
    }

    bool patternUsed (int i) const
    {
        for (int o : song.order) if (o == i) return true;
        for (int o : song.orderB) if (o == i) return true;
        for (auto& sc : song.scenes) for (int t = 0; t < kMaxTracks; ++t) if (sc.clip[(size_t) t] == i) return true;
        return false;
    }

    void stepUndo (std::vector<UndoStep>& from, std::vector<UndoStep>& to)
    {
        if (from.empty()) return;
        auto st = std::move (from.back()); from.pop_back();
        std::vector<int> idx;
        for (auto& pr : st.pats) idx.push_back (pr.first);
        to.push_back (snapshot (idx, true, st.numPatterns));
        {
            const juce::ScopedLock sl (song.lock);
            song.scenes = st.scenes; song.order = st.order; song.sessionQuant = st.quant;
            if ((int) song.patterns.size() < st.numPatterns) song.patterns.resize ((size_t) st.numPatterns);
            for (auto& pr : st.pats) if (pr.first >= 0 && pr.first < (int) song.patterns.size()) song.patterns[(size_t) pr.first] = pr.second;
            while ((int) song.patterns.size() > st.numPatterns && (int) song.patterns.size() > 1 && ! patternUsed ((int) song.patterns.size() - 1)) song.patterns.pop_back();
        }
        selScene = juce::jlimit (0, juce::jmax (0, (int) song.scenes.size() - 1), selScene);
        quant.setSelectedId (juce::jlimit (0, 5, song.sessionQuant) + 1, juce::dontSendNotification);
        edited();
    }

    void paintSlot (juce::Graphics& g, const Theme& th, juce::Rectangle<float> r, int s, int lead, bool sess, bool blink)
    {
        const int pi = song.scenes[(size_t) s].clip[(size_t) lead];
        const bool selected = s == selScene && lead == selTrack;
        if (pi < 0 || pi >= (int) song.patterns.size())
        {
            g.setColour (th.field.withAlpha (0.5f)); tk::sqFill (g, r, 5.0f);
            g.setColour (th.textDim.withAlpha (0.3f)); g.fillRect (r.getX() + 10.0f, r.getCentreY() - 3.0f, 6.0f, 6.0f);
            if (selected) { g.setColour (th.accent); tk::sqDraw (g, r.reduced (0.5f), 5.0f, 2.0f); }
            return;
        }
        const auto& pat = song.patterns[(size_t) pi];
        const bool off = pat.off[(size_t) lead];
        const bool playing = sess && engine.getClipPlaying (lead) == pi;
        const bool queued = sess && engine.getClipQueued (lead) == pi;
        const auto col = clipColour (pat, pi, th);
        const auto fill = playing ? col.brighter (0.25f) : col.withAlpha (off ? 0.18f : 0.7f);
        g.setColour (fill); tk::sqFill (g, r, 5.0f);
        const bool light = (playing ? fill : fill.overlaidWith (th.patBg)).getPerceivedBrightness() > 0.6f;
        const auto ink = off ? th.textDim : (light ? juce::Colours::black.withAlpha (0.85f) : juce::Colours::white.withAlpha (0.95f));
        // the launch button: a triangle, or (playing) a pie that fills as the loop goes round
        const auto bt = juce::Rectangle<float> (r.getX() + 7.0f, r.getCentreY() - 8.0f, 16.0f, 16.0f);
        if (playing)
        {
            const float frac = (float) engine.getClipRow (lead) / (float) juce::jmax (1, pat.numRows);
            g.setColour (ink.withAlpha (0.35f)); g.fillEllipse (bt);
            juce::Path pie; pie.addPieSegment (bt, 0.0f, juce::MathConstants<float>::twoPi * juce::jlimit (0.02f, 1.0f, frac), 0.0f);
            g.setColour (ink); g.fillPath (pie);
        }
        else
        {
            juce::Path tri; tri.addTriangle (bt.getX() + 2.0f, bt.getY(), bt.getX() + 2.0f, bt.getBottom(), bt.getRight(), bt.getCentreY());
            g.setColour (queued && ! blink ? ink.withAlpha (0.3f) : ink); g.fillPath (tri);
        }
        g.setColour (ink); g.setFont (uiFont (12.0f, true));
        const auto name = pat.name.isNotEmpty() ? pat.name : "Pattern " + juce::String (pi).paddedLeft ('0', 2);
        g.drawText (name, (int) r.getX() + 28, (int) r.getY() + 2, (int) r.getWidth() - 32, (int) r.getHeight() / 2 + 2, juce::Justification::centredLeft, true);
        g.setFont (uiFont (10.0f)); g.setColour (ink.withAlpha (0.75f));
        g.drawText (juce::String (pat.numRows) + " rows" + (off ? "  - off" : ""), (int) r.getX() + 28, (int) r.getCentreY(), (int) r.getWidth() - 32, (int) r.getHeight() / 2 - 2, juce::Justification::centredLeft, true);
        if (off)   // a deactivated clip is crossed out
        {
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (r.toNearestInt());
            g.setColour (th.textDim.withAlpha (0.45f));
            for (float x = r.getX() - r.getHeight(); x < r.getRight(); x += 9.0f) g.drawLine (x, r.getBottom(), x + r.getHeight(), r.getY(), 1.0f);
        }
        if (queued) { g.setColour (blink ? th.text : col); tk::sqDraw (g, r.reduced (1.0f), 5.0f, 2.5f); }
        else if (playing) { g.setColour (th.text.withAlpha (0.75f)); tk::sqDraw (g, r.reduced (1.0f), 5.0f, 1.5f); }
        if (selected) { g.setColour (th.accent); tk::sqDraw (g, r.reduced (0.5f), 5.0f, 2.0f); }
    }

    //==========================================================================
    // editing
    void addScene (int at)
    {
        if ((int) song.scenes.size() >= kMaxScenes) return;
        pushUndo ({});
        { const juce::ScopedLock sl (song.lock); if ((int) song.scenes.size() >= kMaxScenes) return; song.scenes.insert (song.scenes.begin() + (at < 0 ? (int) song.scenes.size() : juce::jlimit (0, (int) song.scenes.size(), at)), Scene {}); }
        edited();
    }

    void renameScene (int s)
    {
        const auto sa = sceneArea();
        InlineNameEditor::show (*this, { sa.getX() + 24, sa.getY() + s * rowH - scrollY + 4, sceneW - 32, 22 }, song.scenes[(size_t) s].name, [safe = juce::Component::SafePointer<SessionView> (this), s] (const juce::String& nm)
        {
            if (safe == nullptr || s >= (int) safe->song.scenes.size() || safe->song.scenes[(size_t) s].name == nm) return;
            safe->pushUndo ({});
            { const juce::ScopedLock sl (safe->song.lock); safe->song.scenes[(size_t) s].name = nm; }
            safe->repaint();
        });
    }

    void deleteClip (int s, int lead)
    {
        pushUndo ({});
        { const juce::ScopedLock sl (song.lock); song.scenes[(size_t) s].clip[(size_t) lead] = -1; }
        edited();
    }

    void toggleActive (int s, int lead)
    {
        const int pi = song.scenes[(size_t) s].clip[(size_t) lead];
        if (pi < 0 || pi >= (int) song.patterns.size()) return;
        pushUndo ({ pi });
        { const juce::ScopedLock sl (song.lock); song.patterns[(size_t) pi].off.flip ((size_t) lead); }
        edited();
    }

    void showClipMenu (int s, int lead)
    {
        const int pi = song.scenes[(size_t) s].clip[(size_t) lead];
        juce::PopupMenu m;
        if (pi < 0 || pi >= (int) song.patterns.size())
        {
            m.addItem (1, "Create an empty clip");
            m.addItem (2, "Stop this track");
        }
        else
        {
            const auto& pat = song.patterns[(size_t) pi];
            m.addItem (3, "Launch");
            m.addItem (4, "Edit the notes (piano roll)");
            m.addItem (10, "Open the pattern in the pattern editor");
            m.addSeparator();
            m.addItem (5, "Rename the pattern...");
            m.addSubMenu ("Colour", clipColourMenu (100, pat.colour));
            m.addItem (6, pat.off[(size_t) lead] ? "Activate the clip" : "Deactivate the clip (silent)", true, false);
            m.addSeparator();
            m.addItem (7, "Duplicate into the next scene (linked)");
            m.addItem (8, "Make unique (a copy of the pattern for this clip)");
            m.addItem (9, "Delete the clip");
        }
        m.showMenuAsync ({}, [safe = juce::Component::SafePointer<SessionView> (this), s, lead, pi] (int r)
        {
            if (safe == nullptr || r == 0) return;
            auto& v = *safe;
            auto& song = v.song;
            if (r == 1) { v.pushUndo ({}); { const juce::ScopedLock sl (song.lock); sessionCreateClip (song, s, lead); } v.edited(); }
            else if (r == 2) v.engine.stopClip (lead);
            else if (r == 3) v.engine.launchClip (lead, pi);
            else if (r == 4) { if (v.onOpenClip) v.onOpenClip (pi, lead); }
            else if (r == 10) { if (v.onOpenPattern) v.onOpenPattern (pi, lead); }
            else if (r == 5)
            {
                const auto sa = v.clipArea();
                InlineNameEditor::show (v, { sa.getX() + v.leaderIndex (lead) * colW - v.scrollX + 26, sa.getY() + s * rowH - v.scrollY + 4, colW - 30, 22 }, song.patterns[(size_t) pi].name, [safe, pi] (const juce::String& nm)
                {
                    if (safe == nullptr || pi >= (int) safe->song.patterns.size() || safe->song.patterns[(size_t) pi].name == nm) return;
                    safe->pushUndo ({ pi });
                    { const juce::ScopedLock sl (safe->song.lock); safe->song.patterns[(size_t) pi].name = nm; }
                    safe->edited();
                });
            }
            else if (r == 6) v.toggleActive (s, lead);
            else if (r == 7)
            {
                v.pushUndo ({});
                { const juce::ScopedLock sl (song.lock);
                  if (s + 1 >= (int) song.scenes.size()) { if ((int) song.scenes.size() < kMaxScenes) song.scenes.emplace_back(); }
                  if (s + 1 < (int) song.scenes.size()) song.scenes[(size_t) s + 1].clip[(size_t) lead] = pi; }
                v.edited();
            }
            else if (r == 8) { v.pushUndo ({}); { const juce::ScopedLock sl (song.lock); sessionMakeUnique (song, s, lead); } v.edited(); }
            else if (r == 9) v.deleteClip (s, lead);
            else if (r >= 100 && r <= 112)
            {
                v.pushUndo ({ pi });
                { const juce::ScopedLock sl (song.lock); song.patterns[(size_t) pi].colour = r - 101; }
                v.edited();
            }
        });
    }

    void showSceneMenu (int s)
    {
        juce::PopupMenu m;
        m.addItem (1, "Launch the scene");
        m.addItem (2, "Rename...");
        m.addSeparator();
        m.addItem (3, "Insert an empty scene below");
        m.addItem (4, "Duplicate the scene (the clips stay linked)");
        m.addItem (5, "Capture what plays now as a new scene", engine.isPlaying() && engine.sessionMode.load());
        m.addSeparator();
        m.addItem (6, "Delete the scene", song.scenes.size() > 1);
        m.showMenuAsync ({}, [safe = juce::Component::SafePointer<SessionView> (this), s] (int r)
        {
            if (safe == nullptr || r == 0 || s >= (int) safe->song.scenes.size()) return;
            auto& v = *safe; auto& song = v.song;
            if (r == 1) v.engine.launchScene (s);
            else if (r == 2) v.renameScene (s);
            else if (r == 3) v.addScene (s + 1);
            else if (r == 4)
            {
                v.pushUndo ({});
                { const juce::ScopedLock sl (song.lock); if ((int) song.scenes.size() < kMaxScenes) { Scene c = song.scenes[(size_t) s]; song.scenes.insert (song.scenes.begin() + s + 1, c); } }
                v.edited();
            }
            else if (r == 5)
            {
                v.pushUndo ({});
                { const juce::ScopedLock sl (song.lock); sessionCaptureScene (song, [&v] (int t) { return v.engine.getClipPlaying (t); }, s + 1); }
                v.edited();
            }
            else if (r == 6) { v.pushUndo ({}); { const juce::ScopedLock sl (song.lock); if (song.scenes.size() > 1) song.scenes.erase (song.scenes.begin() + s); } v.selScene = juce::jmin (v.selScene, (int) song.scenes.size() - 1); v.edited(); }
        });
    }

    int leaderIndex (int lead) const { for (size_t i = 0; i < leaders.size(); ++i) if (leaders[i] == lead) return (int) i; return 0; }

    int toArrangementCore()
    {
        const juce::ScopedLock sl (song.lock);
        const int n = sessionLogToArrangement (song, engine.sessLog, engine.getSessionEndRow());
        engine.sessLog.clear();
        return n;
    }

    void toArrangement()
    {
        if (engine.isPlaying()) engine.stop();
        pushUndo ({});
        const int n = toArrangementCore();
        if (n <= 0) dropLastUndo();
        info = n > 0 ? "Added " + juce::String (n) + (n == 1 ? " slot" : " slots") + " to the end of the song (lane view)" : juce::String ("Nothing recorded");
        infoTicks = 150;
        if (n > 0 && onEdited) onEdited();
        repaint();
    }

    Song& song;
    Engine& engine;
    TrackerGrid& grid;
    juce::TextButton stopBtn { "Stop" }, stopAllBtn { "Stop clips" }, addSceneBtn { "+ Scene" }, fromArrBtn { "From arrangement" }, recBtn { "Rec" }, toArrBtn { "To arrangement" }, undoBtn { "Undo" }, redoBtn { "Redo" };
    std::vector<UndoStep> undoStack, redoStack;
    juce::ComboBox quant;
    juce::Label quantLbl;
    juce::ScrollBar hBar { false }, vBar { true };
    std::vector<int> leaders;
    int scrollX = 0, scrollY = 0;
    int selScene = 0, selTrack = -1;
    bool dragging = false, dragCopy = false, wasPlaying = false;
    int dragFromScene = -1, dragFromTrack = 0, dropScene = 0, dropLi = 0, infoTicks = 0;
    juce::Point<int> dragStart;
    juce::String info;
    juce::Rectangle<int> infoRect;
};
}
