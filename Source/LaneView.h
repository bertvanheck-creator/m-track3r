#pragma once
#include "TrackerGrid.h"
#include "ClipUi.h"
#include "SamplePreview.h"
#include "Tempo.h"

namespace tk
{
// Lane view: the whole song from left to right, one horizontal lane per track (as in an arranger). Every slot of the order list is
// a clip that shows the notes of its pattern as small bars (higher note = higher up). On the left of each lane: the track name,
// mute / solo, a volume bar and a level meter. It reads the same song as the pattern editor: nothing is stored twice.
//
//  - click a clip:        the pattern editor's cursor goes to that slot, row and track (while the song plays: only selects it, the music goes on)
//  - Shift / Ctrl + click, or a drag from an empty place: several blocks at once (move, copy, delete, nudge, ... them together)
//  - double-click a clip: the same, and the piano roll of that track opens on that slot, so the notes can be edited
//  - mouse wheel:         scroll up / down; Shift + wheel scrolls sideways; Ctrl + wheel zooms the time axis; Alt + wheel the lane height
class LaneView : public juce::Component, public juce::FileDragAndDropTarget, public juce::DragAndDropTarget, private juce::Timer, private juce::ScrollBar::Listener
{
public:
    LaneView (Song& s, Engine& e, TrackerGrid& g) : song (s), engine (e), grid (g)
    {
        setOpaque (true);
        setWantsKeyboardFocus (true);
        for (auto* b : { &hBar, &vBar }) { b->addListener (this); b->setAutoHide (false); addAndMakeVisible (*b); }
        autoBtn.setClickingTogglesState (true);
        autoBtn.setWantsKeyboardFocus (false);
        autoBtn.setTooltip ("Show the automation curves on the lanes and edit them here: click to add a point, drag to move it, right-click or double-click a point to remove it. The name under a track name chooses which setting the lane shows.");
        autoBtn.onClick = [this] { autoMode = autoBtn.getToggleState(); autoDrag = false; if (autoMode && laneH < 44) laneH = 44; repaint(); };
        addAndMakeVisible (autoBtn);
        fitBtn.setWantsKeyboardFocus (false);
        fitBtn.setTooltip ("Fit: the whole song and all the lanes in the window");
        fitBtn.onClick = [this] { fitAll(); };
        addAndMakeVisible (fitBtn);
        startTimerHz (30);
    }

    std::function<void (int order, int row, int track, int open)> onJump;   // a block was clicked; open: 0 = only go there, 1 = open the pattern editor, 2 = open the piano roll
    std::function<void (int order)> onPlayFrom;                          // the ruler was clicked while the song plays: go on from that slot
    std::function<void (int inst)> onEditInstrument;                     // open the sample editor / the synth / the plug-in window of an instrument
    std::function<void (std::function<void (const juce::File&)>)> onPickSound;   // choose a sound file (the sample browser or the library)
    std::function<void()> onEditClip;                                    // open the sound of the selected audio clip in the sample editor
    std::function<void (const juce::File&, int, int, int)> onMidiDrop;   // a MIDI file was dropped on a lane: (file, track, order slot, row)

    std::function<void (int track, int order, int row)> onRecordClip;     // "Record onto this track": the recording window, the take becomes a clip
    static bool isSoundFile (const juce::String& f) { for (auto* x : { ".wav", ".aif", ".aiff", ".flac", ".ogg", ".mp3" }) if (f.endsWithIgnoreCase (x)) return true; return false; }

    bool isInterestedInFileDrag (const juce::StringArray& files) override { for (auto& f : files) if (f.endsWithIgnoreCase (".mid") || f.endsWithIgnoreCase (".midi") || isSoundFile (f)) return true; return false; }
    struct DropAt { int slot = -1, lane = 0, row = 0; };
    DropAt dropPlace (int x, int y) const   // where a file dropped at x, y begins: on the beat of a track (slot -1: nowhere)
    {
        const auto area = lanesArea();
        DropAt d;
        const int li = (y - area.getY() + scrollY) / juce::jmax (1, laneH);
        if (y < area.getY() || li < 0 || li >= (int) leaders.size()) return d;
        d.lane = li;
        if (x < headW) { d.slot = slotX.empty() ? -1 : 0; return d; }   // dropped on the lane's header: the start of the song
        const double r = ((double) (x - headW) + scrollX) / pxPerRow;
        for (size_t si = 0; si < slotX.size(); ++si)
            if (r >= slotX[si] && r < slotX[si] + slotRows[si]) { d.slot = (int) si; d.row = juce::jlimit (0, slotRows[si] - 1, (int) (r - slotX[si])); break; }
        const int lpb = juce::jmax (1, song.lpb);
        d.row -= (d.row % song.rowsPerBar()) % lpb;   // on the beat
        return d;
    }
    void fileDragEnter (const juce::StringArray&, int x, int y) override { rebuild(); fileAt = dropPlace (x, y); repaint(); }
    void fileDragMove (const juce::StringArray&, int x, int y) override { const auto d = dropPlace (x, y); if (d.slot != fileAt.slot || d.lane != fileAt.lane || d.row != fileAt.row) { fileAt = d; repaint(); } }
    void fileDragExit (const juce::StringArray&) override { fileAt = {}; repaint(); }
    // a sound dragged out of the sample library or the sample browser
    bool isInterestedInDragSource (const SourceDetails& d) override { return isSoundFile (sampledrag::pathOf (d.description)); }
    bool shouldDrawDragImageWhenOver() override { return false; }
    void itemDragEnter (const SourceDetails& d) override { fileDragEnter ({}, d.localPosition.x, d.localPosition.y); }
    void itemDragMove (const SourceDetails& d) override { fileDragMove ({}, d.localPosition.x, d.localPosition.y); }
    void itemDragExit (const SourceDetails&) override { fileDragExit ({}); }
    void itemDropped (const SourceDetails& d) override
    {
        if (dropPlace (d.localPosition.x, d.localPosition.y).slot >= 0) sampledrag::dropped() = true;
        filesDropped ({ sampledrag::pathOf (d.description) }, d.localPosition.x, d.localPosition.y);
    }
    void filesDropped (const juce::StringArray& files, int x, int y) override
    {
        fileAt = {}; repaint();
        rebuild (true);
        const auto at = dropPlace (x, y);
        if (at.slot < 0) return;
        const int li = at.lane, slot = at.slot, row = at.row;
        for (auto& f : files) if (isSoundFile (f)) { addSoundFile (juce::File (f), li, slot, row); return; }
        for (auto& f : files) if (f.endsWithIgnoreCase (".mid") || f.endsWithIgnoreCase (".midi")) { if (onMidiDrop) onMidiDrop (juce::File (f), leaders[(size_t) li], slot, row); break; }
    }
    std::function<void (int track)> onTrackMenu;                                    // right-click on the head of a track
    std::function<void (int track, int before)> onMoveTrack;                        // the head of a track was dragged: it goes in front of the track that starts at lane `before` (numTracks: the end)
    void noteStep (int pattern) { pushUndo ({ pattern }); }   // (the automation of a pattern is about to be recorded: one step)
    void clearUndo() { undoStack.clear(); redoStack.clear(); sel.clear(); selSlot = selLane = -1; audPat = audIdx = -1; }
    void tracksMoved() { sel.clear(); selSlot = selLane = -1; audPat = audIdx = -1; rebuild (true); repaint(); }
    std::function<void (int)> onMixRoute;                                           // click the coloured number: choose the mixer channel of a track
    std::function<void()> onMixChanged;                                             // mute / solo / volume changed here
    std::function<void()> onAutoChanged;                                            // an automation point was added, moved or removed here
    std::function<void (int)> onPickAutomation;                                     // choose which setting the lane of this track shows
    std::function<juce::String (int, int)> onParamLabel;                            // (lane track, param) -> its name

    void refresh() { rebuild (true); repaint(); }
    void visibilityChanged() override { if (isVisible()) refresh(); }

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        g.fillAll (th.patBg);
        rebuild();
        const auto area = lanesArea();
        const int nl = (int) leaders.size();

        // ---- the clips
        {
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (area);
            for (int li = 0; li < nl; ++li)
            {
                const int y = area.getY() + li * laneH - scrollY;
                if (y + laneH < area.getY() || y > area.getBottom()) continue;
                const int lead = leaders[(size_t) li];
                const bool muted = song.tracks[lead].mute;
                g.setColour (li % 2 == 0 ? th.patBg : th.patBeat.interpolatedWith (th.patBg, 0.5f));
                g.fillRect (area.getX(), y, area.getWidth(), laneH);
                const int cols = song.columnsOf (lead);
                for (size_t si = 0; si < slotX.size(); ++si)
                {
                    const int x0 = area.getX() + (int) std::lround (slotX[si] * pxPerRow) - scrollX;
                    const int w = (int) std::lround (slotRows[si] * pxPerRow);
                    if (x0 + w < area.getX() || x0 > area.getRight()) continue;
                    const int pi = song.order[si];
                    if (pi < 0 || pi >= (int) song.patterns.size()) continue;
                    const auto& p = song.patterns[(size_t) pi];
                    const auto clip = juce::Rectangle<float> ((float) x0 + 1.0f, (float) y + 2.0f, (float) w - 2.0f, (float) laneH - 4.0f);
                    const auto col = clipColour (p, pi, th);
                    const bool dim = muted || p.off[(size_t) lead];   // a muted track or a deactivated clip
                    g.setColour (col.withAlpha (dim ? 0.10f : 0.22f));
                    g.fillRoundedRectangle (clip, 3.0f);
                    g.setColour (col.withAlpha (dim ? 0.25f : 0.7f));
                    g.fillRect (clip.getX(), clip.getY(), clip.getWidth(), 3.0f);
                    {   // bar and beat lines (from the start of the clip)
                        const int lpb = juce::jmax (1, song.lpb);
                        const bool beats = pxPerRow * (float) lpb >= 14.0f;
                        g.setColour (th.text.withAlpha (0.10f));
                        for (int r = 1; r < p.numRows; ++r)
                        {
                            const bool bar = song.isBarRow (r);
                            if (! bar && ! (beats && song.isBeatRow (r))) continue;
                            if (! bar) g.setColour (th.text.withAlpha (0.05f)); else g.setColour (th.text.withAlpha (0.13f));
                            g.fillRect (clip.getX() + (float) r * pxPerRow, clip.getY() + 3.0f, 1.0f, clip.getHeight() - 3.0f);
                        }
                    }
                    if (p.off[(size_t) lead])   // deactivated: crossed out
                    {
                        juce::Graphics::ScopedSaveState hs (g);
                        g.reduceClipRegion (clip.toNearestInt());
                        g.setColour (th.textDim.withAlpha (0.35f));
                        for (float hx = clip.getX() - clip.getHeight(); hx < clip.getRight(); hx += 10.0f) g.drawLine (hx, clip.getBottom(), hx + clip.getHeight(), clip.getY(), 1.0f);
                    }
                    // the notes: one bar from each note to the next note / note-off of its column
                    const float ny0 = clip.getY() + 6.0f, nh = clip.getHeight() - 10.0f;
                    g.setColour ((th.dark ? juce::Colours::white : th.text).withAlpha ((dim ? 0.3f : 0.9f) * (autoMode ? 0.35f : 1.0f)));   // (dimmed under the automation curves)
                    for (int c = 0; c < cols; ++c)
                    {
                        const int t = lead + c;
                        if (t >= song.numTracks) break;
                        for (int r = 0; r < p.numRows; ++r)
                        {
                            const auto& cell = p.at (r, t);
                            if (cell.note < 0) continue;
                            int end = r + 1;
                            while (end < p.numRows && p.at (end, t).note == kNone) ++end;
                            const float nx = clip.getX() + (float) r * pxPerRow, nw = juce::jmax (2.0f, (float) (end - r) * pxPerRow - 1.0f);
                            const float fy = 1.0f - (float) (cell.note - loNote[(size_t) li]) / (float) juce::jmax (1, hiNote[(size_t) li] - loNote[(size_t) li]);
                            g.fillRect (nx, ny0 + fy * (nh - 2.0f), juce::jmin (nw, clip.getRight() - nx), 2.0f);
                        }
                    }
                }
                if (autoMode) drawAutomation (g, th, li, y, area);
                g.setColour (th.grid.withAlpha (0.6f));
                g.fillRect (area.getX(), y + laneH - 1, area.getWidth(), 1);
            }
            for (int li = 0; li < nl; ++li)   // the audio clips, over the slots (a sound may run on into the next ones)
                if (const int y = area.getY() + li * laneH - scrollY; y + laneH >= area.getY() && y <= area.getBottom()) drawAudio (g, th, li, area);
            drawAudioDrag (g, th);
            // slot borders and beat lines
            for (size_t si = 0; si < slotX.size(); ++si)
            {
                const int x0 = area.getX() + (int) std::lround (slotX[si] * pxPerRow) - scrollX;
                if (x0 < area.getX() - 2 || x0 > area.getRight()) continue;
                g.setColour (th.border);
                g.fillRect (x0, area.getY(), 1, area.getHeight());
            }
            if (loopA >= 0 && loopB >= loopA && loopB < (int) slotX.size())   // what is outside the loop brace is dimmed
            {
                const int lx0 = area.getX() + (int) std::lround (slotX[(size_t) loopA] * pxPerRow) - scrollX;
                const int lx1 = area.getX() + (int) std::lround ((slotX[(size_t) loopB] + slotRows[(size_t) loopB]) * pxPerRow) - scrollX;
                g.setColour (th.patBg.withAlpha (0.55f));
                if (lx0 > area.getX()) g.fillRect (area.getX(), area.getY(), lx0 - area.getX(), area.getHeight());
                if (lx1 < area.getRight()) g.fillRect (lx1, area.getY(), area.getRight() - lx1, area.getHeight());
            }
            // play position (or, when stopped, where the pattern editor's cursor is)
            const float px = (float) area.getX() + (float) playRowAbs() * pxPerRow - (float) scrollX;
            g.setColour (engine.isPlaying() ? th.accent2 : th.accent.withAlpha (0.8f));
            g.fillRect (px, (float) area.getY(), 2.0f, (float) area.getHeight());
        }

        // ---- ruler: section bands on top, then slot number and pattern name
        {
            juce::Graphics::ScopedSaveState ss (g);
            g.setColour (th.card);
            g.fillRect (0, 0, getWidth(), rulerH);
            g.reduceClipRegion (area.getX(), 0, area.getWidth(), rulerH);
            g.setFont (uiFont (11.5f, true));
            for (size_t si = 0; si < slotX.size(); ++si)
            {
                const int x0 = area.getX() + (int) std::lround (slotX[si] * pxPerRow) - scrollX;
                const int w = (int) std::lround (slotRows[si] * pxPerRow);
                if (x0 + w < area.getX() || x0 > area.getRight()) continue;
                const int pi = song.order[si];
                const bool cur = (int) si == grid.orderIndex;
                if (cur) { g.setColour (th.accent.withAlpha (0.25f)); g.fillRect (x0, bandH, w, rulerH - bandH - 1); }
                g.setColour (th.border); g.fillRect (x0, bandH, 1, rulerH - bandH);
                g.setColour (cur ? th.text : th.textDim);
                const auto nm = pi >= 0 && pi < (int) song.patterns.size() ? song.patterns[(size_t) pi].name : juce::String();
                g.drawText (juce::String ((int) si).paddedLeft ('0', 2) + (nm.isNotEmpty() ? "  " + nm : "  pattern " + juce::String (pi).paddedLeft ('0', 2)),
                            x0 + 6, bandH, w - 8, rulerH - bandH - 1, juce::Justification::centredLeft, true);
            }
            if (loopA >= 0 && loopB >= loopA && loopB < (int) slotX.size())   // the loop brace
            {
                const int lx0 = area.getX() + (int) std::lround (slotX[(size_t) loopA] * pxPerRow) - scrollX;
                const int lx1 = area.getX() + (int) std::lround ((slotX[(size_t) loopB] + slotRows[(size_t) loopB]) * pxPerRow) - scrollX;
                g.setColour (th.accent2.withAlpha (0.9f)); g.fillRect (lx0, rulerH - 5, lx1 - lx0, 4);
                g.fillRect (lx0, rulerH - 12, 3, 11); g.fillRect (lx1 - 3, rulerH - 12, 3, 11);
            }
            // a section is a run of slots whose patterns carry the same section name
            g.setFont (uiFont (11.0f, true));
            for (auto& run : sectionRuns())
            {
                const int x0 = area.getX() + (int) std::lround (slotX[(size_t) run.first] * pxPerRow) - scrollX;
                const int x1 = area.getX() + (int) std::lround ((slotX[(size_t) run.last] + slotRows[(size_t) run.last]) * pxPerRow) - scrollX;
                if (x1 < area.getX() || x0 > area.getRight()) continue;
                const auto c = sectionColour (run.colour, run.name, th);
                g.setColour (c.withAlpha (0.85f)); g.fillRoundedRectangle ((float) x0 + 1.0f, 2.0f, (float) (x1 - x0) - 2.0f, (float) bandH - 3.0f, 3.0f);
                g.setColour (c.getPerceivedBrightness() > 0.6f ? juce::Colours::black : juce::Colours::white);
                g.drawText (run.name, x0 + 6, 2, x1 - x0 - 10, bandH - 3, juce::Justification::centredLeft, true);
            }
        }

        // ---- selection and what is being dragged
        {
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (area.getX(), 0, area.getWidth(), area.getBottom());
            auto slotRect = [&] (int si, int li)   // li < 0: the whole column
            {
                const int x0 = area.getX() + (int) std::lround (slotX[(size_t) si] * pxPerRow) - scrollX, w = (int) std::lround (slotRows[(size_t) si] * pxPerRow);
                return li < 0 ? juce::Rectangle<float> ((float) x0, 1.0f, (float) w, (float) area.getBottom() - 2.0f)
                              : juce::Rectangle<float> ((float) x0 + 1.0f, (float) (area.getY() + li * laneH - scrollY) + 2.0f, (float) w - 2.0f, (float) laneH - 4.0f);
            };
            if (many())
                for (auto& b : sel)
                {
                    if (b.first >= (int) slotX.size() || b.second >= (int) leaders.size()) continue;
                    const auto r = slotRect (b.first, b.second);
                    g.setColour (th.accent.withAlpha (0.16f)); g.fillRoundedRectangle (r, 3.0f);
                    g.setColour (th.accent); g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 2.0f);
                }
            else if (hasSelection() && selLane < (int) leaders.size())
            {
                g.setColour (th.accent);
                g.drawRoundedRectangle (slotRect (selSlot, selLane).reduced (0.5f), 3.0f, 2.0f);
            }
            if (dragging && dragKind == 1 && dropSlot < (int) slotX.size() && dropLane < (int) leaders.size())
                for (auto& b : blocks())
                {
                    const int s = b.first + dropSlot - dragFromSlot, l = b.second + dropLane - dragFromLane;
                    if (s < 0 || s >= (int) slotX.size() || l < 0 || l >= (int) leaders.size()) continue;
                    const auto r = slotRect (s, l);
                    g.setColour (th.accent2.withAlpha (0.25f)); g.fillRoundedRectangle (r, 3.0f);
                    g.setColour (th.accent2); g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 2.0f);
                    g.setFont (uiFont (11.0f, true));
                    if (s == dropSlot && l == dropLane) g.drawText (dragCopy ? "copy here" : "move here", r.reduced (6.0f, 2.0f), juce::Justification::centredLeft, true);
                }
            if (fileAt.slot >= 0 && fileAt.slot < (int) slotX.size() && fileAt.lane < (int) leaders.size())   // a sound on its way in: the row it will start on
            {
                const auto r = slotRect (fileAt.slot, fileAt.lane);
                const float fx = absX ((double) slotX[(size_t) fileAt.slot] + fileAt.row);
                g.setColour (th.accent2.withAlpha (0.18f)); g.fillRect (fx, r.getY(), juce::jmax (24.0f, r.getRight() - fx), r.getHeight());
                g.setColour (th.accent2); g.fillRect (fx - 1.0f, r.getY(), 3.0f, r.getHeight());
            }
            if (dragging && dragKind == 10)   // the box that picks blocks
            {
                const auto r = juce::Rectangle<int> (dragStart, bandTo).toFloat();
                g.setColour (th.accent.withAlpha (0.12f)); g.fillRect (r);
                g.setColour (th.accent); g.drawRect (r, 1.0f);
            }
            if (! many() && hasSelection() && selLane >= 0 && selLane < (int) leaders.size() && ! autoMode)   // the handle on the right edge: pull it to repeat the block
            {
                const auto r = slotRect (selSlot, selLane);
                g.setColour (th.accent); g.fillRoundedRectangle (r.getRight() - 6.0f, r.getCentreY() - 9.0f, 5.0f, 18.0f, 2.0f);
            }
            if (dragging && dragKind == 3 && dropSlot > dragFromSlot && dragFromLane < (int) leaders.size())
            {
                g.setFont (uiFont (11.0f, true));
                for (int s = dragFromSlot + 1; s <= dropSlot && s < (int) slotX.size(); ++s)
                {
                    const auto r = slotRect (s, dragFromLane);
                    g.setColour (th.accent2.withAlpha (0.25f)); g.fillRoundedRectangle (r, 3.0f);
                    g.setColour (th.accent2); g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 2.0f);
                    g.drawText ("repeat", r.reduced (6.0f, 2.0f), juce::Justification::centredLeft, true);
                }
            }
            if (dragging && dragKind == 2)
            {
                const int gx = area.getX() + (int) std::lround ((dropSlot < (int) slotX.size() ? slotX[(size_t) dropSlot] : totalRows) * pxPerRow) - scrollX;
                g.setColour (th.accent2);
                g.fillRect ((float) gx - 2.0f, 0.0f, 4.0f, (float) area.getBottom());
            }
            if (dragging && dragKind == 4 && dragFromSlot < (int) slotX.size())   // resizing a slot: where its new end will be
            {
                const int gx = area.getX() + (int) std::lround ((slotX[(size_t) dragFromSlot] + dragRows) * pxPerRow) - scrollX;
                g.setColour (th.accent2);
                g.fillRect ((float) gx - 1.5f, 0.0f, 3.0f, (float) area.getBottom());
                g.setFont (uiFont (11.0f, true));
                const auto label = juce::String (dragRows) + (dragRows == 1 ? " row" : " rows");
                g.setColour (th.accent2); g.fillRoundedRectangle ((float) gx + 4.0f, (float) rulerH + 3.0f, 64.0f, 17.0f, 3.0f);
                g.setColour (juce::Colours::black); g.drawText (label, gx + 4, rulerH + 3, 64, 17, juce::Justification::centred);
            }
        }

        // ---- track panel on the left
        {
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (0, rulerH, headW, area.getHeight());
            g.setColour (th.card);
            g.fillRect (0, rulerH, headW, area.getHeight());
            for (int li = 0; li < nl; ++li)
            {
                const int y = area.getY() + li * laneH - scrollY;
                if (y + laneH < area.getY() || y > area.getBottom()) continue;
                const int lead = leaders[(size_t) li];
                const auto& tr = song.tracks[lead];
                const bool cur = song.leaderOf (grid.cursorTrack) == lead;
                if (cur) { g.setColour (th.accent.withAlpha (0.16f)); g.fillRect (0, y, headW, laneH - 1); }
                g.setColour (th.text);
                g.setFont (uiFont (12.5f, true));
                drawMixBand (g, badgeRect (y, lead).toFloat(), song, lead, uiFont (11.5f, true));
                g.setColour (th.text); g.setFont (uiFont (12.5f, true));
                const int nx = badgeRect (y, lead).getRight() + 5;
                g.drawText (tr.name.isNotEmpty() ? tr.name : trackName (lead), nx, y + 3, headW - 54 - nx, 16, juce::Justification::centredLeft, true);
                const int ai = tr.inst;
                g.setColour (th.accent2.withAlpha (0.85f));
                g.setFont (uiFont (11.0f));
                if (autoMode && laneH >= 44)   // which setting the curve is of; click it to choose another
                {
                    int lt, prm; autoTarget (lead, lt, prm);
                    const auto pc = th.cFx.interpolatedWith (th.accent2, 0.5f);
                    const auto pr = juce::Rectangle<float> (6.0f, (float) y + 19.0f, (float) headW - 14.0f, 15.0f);   // a drop-down: click it to choose what this track's curve is of
                    g.setColour (th.field); g.fillRoundedRectangle (pr, 3.0f);
                    g.setColour (pc); g.drawRoundedRectangle (pr.reduced (0.5f), 3.0f, 1.0f);
                    g.drawText (juce::String ("~ ") + (onParamLabel ? onParamLabel (lt, prm) : juce::String (prm == 0 ? "Volume" : "parameter")), pr.reduced (5.0f, 0.0f).withTrimmedRight (12.0f), juce::Justification::centredLeft, true);
                    juce::Path ar; ar.addTriangle (pr.getRight() - 12.0f, pr.getCentreY() - 2.0f, pr.getRight() - 4.0f, pr.getCentreY() - 2.0f, pr.getRight() - 8.0f, pr.getCentreY() + 3.0f);
                    g.fillPath (ar);
                }
                else if (laneH >= 44) g.drawText (ai >= 0 && ai < (int) song.instruments.size() ? song.instruments[(size_t) ai].name : juce::String ("no instrument"), 8, y + 19, headW - 16, 14, juce::Justification::centredLeft, true);
                auto btn = [&] (juce::Rectangle<int> r, const char* txt, bool on, juce::Colour onCol)
                {
                    g.setColour (on ? onCol : th.raised); g.fillRoundedRectangle (r.toFloat(), 3.0f);
                    g.setColour (on ? onCol : th.border); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 3.0f, 1.0f);
                    g.setColour (on ? juce::Colours::white : th.text); g.setFont (uiFont (10.5f, true));
                    g.drawText (txt, r, juce::Justification::centred);
                };
                btn (muteRect (y), "M", tr.mute, th.danger);
                btn (soloRect (y), "S", tr.solo, th.accent);
                // volume bar (drag) with the level meter under it
                const auto vr = volRect (y).toFloat();
                g.setColour (th.field); g.fillRoundedRectangle (vr, 3.0f);
                g.setColour (th.accent.withAlpha (tr.mute ? 0.35f : 0.85f));
                g.fillRoundedRectangle (vr.withWidth (vr.getWidth() * juce::jlimit (0.0f, 1.0f, tr.vol / 1.5f)), 3.0f);
                g.setColour (th.border); g.drawRoundedRectangle (vr.reduced (0.5f), 3.0f, 1.0f);
                const float lvl = juce::jmin (1.0f, engine.getTrackLevel (lead));
                if (lvl > 0.0f) { g.setColour (lvl > 0.92f ? th.danger : th.accent2); g.fillRect (vr.getX(), vr.getBottom() + 2.0f, vr.getWidth() * lvl, 2.0f); }
                g.setColour (th.grid.withAlpha (0.6f));
                g.fillRect (0, y + laneH - 1, headW, 1);
            }
            g.setColour (th.border);
            g.fillRect (headW - 1, rulerH, 1, area.getHeight());
            if (dragging && dragKind == 11 && dragFromLane < (int) leaders.size())   // a track is being moved: the track itself, and the line where it goes
            {
                g.setColour (th.accent.withAlpha (0.18f)); g.fillRect (0, rulerH + dragFromLane * laneH - scrollY, headW, laneH - 1);
                g.setColour (th.accent); g.fillRect (0, rulerH + dropLane * laneH - scrollY - 2, headW, 3);
            }
        }
        g.setColour (th.card); g.fillRect (0, 0, headW, rulerH);
        g.setColour (th.textDim); g.setFont (uiFont (11.0f, true));
        g.drawText ("TRACKS", 8, 0, 60, rulerH, juce::Justification::centredLeft);
        g.setColour (th.border); g.fillRect (0, rulerH - 1, getWidth(), 1);
    }

    void resized() override
    {
        autoBtn.setBounds (headW - 100, rulerH - 28, 94, 22);
        fitBtn.setBounds (8, rulerH - 28, 44, 22);
        hBar.setBounds (headW, getHeight() - barT, juce::jmax (0, getWidth() - headW - barT), barT);
        vBar.setBounds (getWidth() - barT, rulerH, barT, juce::jmax (0, getHeight() - rulerH - barT));
        updateBars();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        rebuild (true);
        volDrag = -1;
        const auto area = lanesArea();
        const int li = (e.y - area.getY() + scrollY) / juce::jmax (1, laneH);
        grabKeyboardFocus();
        dragKind = 0; dragging = false; dragStart = e.getPosition();
        if (e.y < bandH && e.x >= headW)   // the section band: a part of the song (Verse, Chorus ...)
        {
            const int si = slotAt (e.x);
            if (si < 0) return;
            selSlot = si; selLane = -1; sel.clear();
            jumpTo (e.x, song.leaderOf (grid.cursorTrack), false);
            const auto runs = sectionRuns();
            for (auto& r : runs) if (si >= r.first && si <= r.last) { showSectionMenu (r); return; }
            if (e.mods.isPopupMenu() || e.getNumberOfClicks() >= 2) showSlotSectionMenu (si);
            repaint();
            return;
        }
        if (e.y < rulerH && e.x >= headW)   // the ruler: a slot of the song (all tracks at once)
        {
            const int edge = e.mods.isPopupMenu() ? -1 : slotEdgeAt (e.x);
            if (edge >= 0)   // the right edge of a slot: drag it to change the length of the slot
            {
                selSlot = edge; selLane = -1; sel.clear();
                dragKind = 4; dragFromSlot = edge; dragRows = slotRows[(size_t) edge];
                repaint();
                return;
            }
            const int si = slotAt (e.x);
            if (si < 0) return;
            selSlot = si; selLane = -1; sel.clear();
            jumpTo (e.x, song.leaderOf (grid.cursorTrack), false);
            if (e.mods.isPopupMenu())
            {
                const double at = ((double) (e.x - headW) + scrollX) / pxPerRow - slotX[(size_t) si];
                showSlotMenu (si, (int) std::lround (at));   // (the row boundary nearest to the click: where "Split" cuts)
                return;
            }
            dragKind = 2; dragFromSlot = si; dropSlot = si;
            repaint();
            return;
        }
        if (e.y < rulerH || li < 0 || li >= (int) leaders.size()) return;
        const int lead = leaders[(size_t) li], y = area.getY() + li * laneH - scrollY;
        if (e.x < headW)
        {
            if (e.mods.isPopupMenu() && ! autoMode && onTrackMenu) { grid.cursorTrack = lead; if (onJump) onJump (grid.orderIndex, grid.cursorRow, lead, 0); repaint(); onTrackMenu (lead); return; }
            if (badgeRect (y, lead).contains (e.getPosition()) && onMixRoute) { grid.cursorTrack = lead; onMixRoute (lead); repaint(); return; }
            if (muteRect (y).contains (e.getPosition()))      { const juce::ScopedLock sl (song.lock); song.tracks[lead].mute = ! song.tracks[lead].mute; }
            else if (soloRect (y).contains (e.getPosition())) { const juce::ScopedLock sl (song.lock); song.tracks[lead].solo = ! song.tracks[lead].solo; }
            else if (volRect (y).expanded (0, 4).contains (e.getPosition())) { volDrag = lead; volDragY = y; setVol (e.x); return; }
            else if (e.getNumberOfClicks() >= 2 && e.y < y + 19 && e.x < headW - 54)   // double-click the name: type a new one
            {
                InlineNameEditor::show (*this, { 4, y + 1, headW - 60, 20 }, song.tracks[lead].name, [safe = juce::Component::SafePointer<LaneView> (this), lead] (const juce::String& nm)
                {
                    if (safe == nullptr) return;
                    { const juce::ScopedLock sl (safe->song.lock); safe->song.tracks[lead].name = nm; }
                    if (safe->onMixChanged) safe->onMixChanged();
                    safe->repaint();
                });
                return;
            }
            else if (e.getNumberOfClicks() >= 2 && ! autoMode && laneH >= 44 && e.y >= y + 19 && e.y < y + 35 && onEditInstrument && song.tracks[lead].inst >= 0)   // double-click the instrument: its editor
            { grid.cursorTrack = lead; onEditInstrument (song.tracks[lead].inst); repaint(); return; }
            else if (autoMode && (e.mods.isPopupMenu() || (e.y >= y + 19 && e.y < y + 35))) { grid.cursorTrack = lead; if (onPickAutomation) onPickAutomation (lead); repaint(); return; }
            else { grid.cursorTrack = lead; if (onJump) onJump (grid.orderIndex, grid.cursorRow, lead, 0); dragKind = 11; dragFromLane = li; dropLane = li; repaint(); return; }
            if (onMixChanged) onMixChanged();
            repaint();
            return;
        }
        // a block: select it, move the pattern editor there, and get ready to drag it
        const int si = slotAt (e.x);
        if (si < 0) return;
        if (autoMode) { sel.clear(); selSlot = si; selLane = li; jumpTo (e.x, lead, false); autoMouseDown (e, si, li); return; }   // automation mode: the mouse works on the curve
        const auto onClip = audioAt (e.getPosition());
        const Blk here (onClip.idx >= 0 ? onClip.slot : si, li);   // (a sound that runs on into the next slots belongs to the block it starts in)
        wasIn = inSel (here);
        bandTo = e.getPosition(); bandBase.clear();
        if (e.mods.isPopupMenu())
        {
            if (many() && wasIn) { showManyMenu (here); return; }
            sel.clear();
        }
        else if (e.mods.isShiftDown())   // Shift: a click picks everything between the selected block and this one, a drag draws a box
        {
            audPat = audIdx = -1;
            dragKind = 10; dragFromSlot = here.first; dragFromLane = here.second;
            return;
        }
        else if (many() && wasIn)        // a block of the selection: they all move together (a click without a drag picks this one alone, see mouseUp)
        {
            audPat = audIdx = -1;
            dragKind = 1; dragFromSlot = dropSlot = here.first; dragFromLane = dropLane = li;
            return;
        }
        else if (e.mods.isCtrlDown())    // Ctrl: one more block (a drag copies it)
        {
            bandBase = blocks();
            if (onClip.idx < 0)
            {
                pick (si, li); jumpTo (e.x, lead, false);
                dragKind = 1; dragFromSlot = dropSlot = si; dragFromLane = dropLane = li;
                repaint();
                return;
            }
            sel.clear();                 // (on an audio clip: mouseUp adds its block when it was not dragged)
        }
        else sel.clear();
        selSlot = si; selLane = li;
        if (audioDown (e, li, lead)) return;
        const bool empty = blockEmpty (si, li);
        jumpTo (e.x, lead, e.getNumberOfClicks() >= 2 && ! e.mods.isPopupMenu());
        if (e.mods.isPopupMenu()) { showClipMenu (si, li); return; }
        if (empty) { dragKind = 10; dragFromSlot = si; dragFromLane = li; repaint(); return; }   // nothing in it to move: a drag draws a box that picks blocks
        if (onBlockEdge (e.x, si)) { dragKind = 3; dragFromSlot = si; dragFromLane = li; dropSlot = si; dropLane = li; repaint(); return; }   // the right edge: pull to repeat
        dragKind = 1; dragFromSlot = si; dragFromLane = li; dropSlot = si; dropLane = li;
        repaint();
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int si = slotAt (e.x);
        const auto area = lanesArea();
        const int li = (e.y - area.getY() + scrollY) / juce::jmax (1, laneH);
        const bool edge = ! autoMode && e.x >= headW && e.y >= rulerH && si >= 0 && li >= 0 && li < (int) leaders.size() && ! many() && onBlockEdge (e.x, si) && ! blockEmpty (si, li);
        const bool rulerEdge = e.x >= headW && e.y >= bandH && e.y < rulerH && slotEdgeAt (e.x) >= 0;   // the right edge of a slot on the ruler: drag to resize
        const auto ah = ! autoMode && e.y >= rulerH ? audioAt (e.getPosition()) : AudioHit {};
        if (ah.idx >= 0) { setMouseCursor (ah.zone == 0 ? juce::MouseCursor::NormalCursor : ah.zone >= 3 ? juce::MouseCursor::CrosshairCursor : juce::MouseCursor::LeftRightResizeCursor); return; }
        setMouseCursor (edge || rulerEdge ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (volDrag >= 0) { setVol (e.x); return; }
        if (autoDrag) { autoMouseDrag (e); return; }
        if (dragKind == 0) return;
        if (! dragging && e.getPosition().getDistanceFrom (dragStart) < (dragKind >= 5 ? 3 : 6)) return;
        dragging = true;
        dragCopy = e.mods.isCtrlDown();
        const auto area = lanesArea();
        if (dragKind == 10)
        {
            bandTo = { juce::jlimit (area.getX(), area.getRight(), e.x), juce::jlimit (area.getY(), area.getBottom(), e.y) };
            const int sx = scrollX, sy = scrollY;
            if (e.x > area.getRight() - 24) scrollX += 16; else if (e.x < area.getX() + 24) scrollX -= 16;
            if (e.y > area.getBottom() - 16) scrollY += 12; else if (e.y < area.getY() + 16) scrollY -= 12;
            updateBars();
            dragStart += juce::Point<int> (sx - scrollX, sy - scrollY);   // (the corner where the box began moves along with the song)
            pickBand();
            repaint();
            return;
        }
        if (dragKind == 11)   // the head of a track: between which tracks it goes
        {
            if (e.y > area.getBottom() - 16) scrollY += 12; else if (e.y < area.getY() + 16) scrollY -= 12;
            updateBars();
            dropLane = juce::jlimit (0, (int) leaders.size(), (int) std::lround ((double) (e.y - area.getY() + scrollY) / juce::jmax (1, laneH)));
            repaint(); return;
        }
        if (dragKind >= 5) { audioDrag (e); repaint(); return; }
        if (dragKind == 2) dropSlot = slotGapAt (e.x);   // between which slots the dragged slot lands
        else if (dragKind == 4 && dragFromSlot < (int) slotX.size())   // the new length of the slot: whole beats (Alt: single rows)
        {
            const double r = ((double) (e.x - headW) + scrollX) / pxPerRow - slotX[(size_t) dragFromSlot];
            const int step = e.mods.isAltDown() ? 1 : juce::jmax (1, song.lpb);
            dragRows = juce::jlimit (1, kMaxSlotRows, (int) std::lround (r / step) * step);
        }
        else if (dragKind == 3)                        // repeating a block: how far to the right it reaches
        {
            const int si = slotAt (e.x);
            dropSlot = juce::jmax (dragFromSlot, si >= 0 ? si : (e.x > area.getX() ? (int) slotX.size() - 1 : dragFromSlot));
        }
        else
        {
            const int si = slotAt (e.x);
            if (si >= 0) dropSlot = si;
            dropLane = juce::jlimit (0, juce::jmax (0, (int) leaders.size() - 1), (e.y - area.getY() + scrollY) / juce::jmax (1, laneH));
            if (many())   // the whole selection stays inside the song
            {
                int s0 = 1 << 20, s1 = 0, l0 = 1 << 20, l1 = 0;
                for (auto& b : sel) { s0 = juce::jmin (s0, b.first); s1 = juce::jmax (s1, b.first); l0 = juce::jmin (l0, b.second); l1 = juce::jmax (l1, b.second); }
                dropSlot = dragFromSlot + juce::jlimit (-s0, juce::jmax (-s0, (int) slotX.size() - 1 - s1), dropSlot - dragFromSlot);
                dropLane = dragFromLane + juce::jlimit (-l0, juce::jmax (-l0, (int) leaders.size() - 1 - l1), dropLane - dragFromLane);
            }
        }
        // dragging near an edge scrolls the view
        if (e.x > area.getRight() - 24) scrollX += 16; else if (e.x < area.getX() + 24) scrollX -= 16;
        if (dragKind == 1) { if (e.y > area.getBottom() - 16) scrollY += 12; else if (e.y < area.getY() + 16) scrollY -= 12; }
        updateBars();
        repaint();
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        volDrag = -1;
        autoDrag = false;
        const bool did = dragging;
        const int kind = dragKind;
        dragging = false; dragKind = 0;
        if (! did)
        {
            const int onLane = juce::jlimit (0, juce::jmax (0, (int) leaders.size() - 1), dragFromLane);
            if (kind == 2 && engine.isPlaying()) { if (onPlayFrom && ! e.mods.isPopupMenu()) onPlayFrom (dragFromSlot); }   // the ruler: the song goes on from there
            else if (kind == 10 && e.mods.isShiftDown()) pickTo (dragFromSlot, dragFromLane);
            else if (kind == 1 && e.mods.isCtrlDown()) toggleIn (wasIn ? (bandBase.empty() ? blocks() : bandBase) : bandBase, { dragFromSlot, dragFromLane });
            else if (kind >= 5 && kind <= 9 && e.mods.isCtrlDown()) { toggleIn (bandBase, { audSlot, dragFromLane }); audPat = audIdx = -1; }
            else if (kind == 1 && many() && ! leaders.empty()) { pick (dragFromSlot, dragFromLane); jumpTo (e.x, leaders[(size_t) onLane], false); }
            repaint();
            return;
        }
        if (kind == 10) { repaint(); return; }
        if (kind == 11)
        {
            if (onMoveTrack && dragFromLane < (int) leaders.size() && dropLane != dragFromLane && dropLane != dragFromLane + 1)
                onMoveTrack (leaders[(size_t) dragFromLane], dropLane < (int) leaders.size() ? leaders[(size_t) dropLane] : song.numTracks);
            repaint(); return;
        }
        if (kind >= 5) audioDrop (kind, e.mods.isCtrlDown());
        else if (kind == 3) repeatClip (dragFromSlot, dragFromLane, dropSlot);
        else if (kind == 2) moveSlot (dragFromSlot, dropSlot, e.mods.isCtrlDown());
        else if (kind == 4) resizeSlot (dragFromSlot, dragRows);
        else if (kind == 1 && (dropSlot != dragFromSlot || dropLane != dragFromLane)) moveBlocks (blocks(), dropSlot - dragFromSlot, dropLane - dragFromLane, e.mods.isCtrlDown());
        repaint();
    }

    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) { clear(); return true; }
        if (k == juce::KeyPress ('d', juce::ModifierKeys::ctrlModifier, 0) && hasSelection())   // Ctrl + D: the block goes into the next slot too (a ruler selection: the slot is copied)
        {
            if (selLane < 0) addSlot (selSlot, 1);
            else if (many()) repeatMany();
            else if (selSlot + 1 < (int) song.order.size()) repeatClip (selSlot, selLane, selSlot + 1);
            return true;
        }
        if (k == juce::KeyPress ('a', juce::ModifierKeys::ctrlModifier, 0) && ! autoMode) { pickAll(); return true; }
        if (k == juce::KeyPress::escapeKey && many()) { sel.clear(); repaint(); return true; }
        if (k.getTextCharacter() == '0' && hasSelection() && selLane >= 0) { toggleBlocksOff(); return true; }
        if (k.getModifiers().isAltDown() && (k.getKeyCode() == juce::KeyPress::leftKey || k.getKeyCode() == juce::KeyPress::rightKey) && hasSelection() && selLane >= 0)
        {
            const int step = k.getModifiers().isShiftDown() ? juce::jmax (1, song.lpb) : 1;   // Alt + arrows: nudge the selected block (Shift: a beat)
            nudgeBlocks (k.getKeyCode() == juce::KeyPress::leftKey ? -step : step);
            return true;
        }
        return false;
    }

    //==========================================================================
    // Editing. A block is the notes of one track in one slot. Slots that use the same pattern are linked: change one and they all
    // change ("Make this slot unique" gives a slot its own copy of the pattern first).
    std::function<void()> onEdited;   // patterns or the order changed: the owner refreshes its lists

    struct Clip { int rows = 0, cols = 0; std::vector<Cell> cells; std::vector<AudioClip> audio; };   // the notes and the audio clips of one track in one pattern
    bool hasSelection() const { return selSlot >= 0 && selSlot < (int) slotX.size(); }
    int numSelected() const { return (int) blocks().size(); }

    void copy()
    {
        if (audHeld()) { audClip = heldClip(); return; }
        const auto v = blocks();
        if (v.empty()) return;
        int s0 = v[0].first, l0 = v[0].second;
        for (auto& b : v) { s0 = juce::jmin (s0, b.first); l0 = juce::jmin (l0, b.second); }
        held.clear(); audClip = {};
        for (auto& b : v) held.push_back ({ b.first - s0, b.second - l0, readClip (b.first, b.second) });
    }
    void cut()
    {
        if (audHeld()) { audClip = heldClip(); deleteAudio(); return; }
        if (! blocks().empty()) { copy(); clear(); }
    }
    int pasteRow() const { return engine.isPlaying() ? juce::jmax (0, selRow) : selSlot == grid.orderIndex ? grid.cursorRow : 0; }   // (while the song plays the cursor of the pattern editor runs along: the row that was clicked)
    void paste()   // the copied blocks, the first one into the selected block (one copied block and several selected: into each of them)
    {
        if (! hasSelection() || selLane < 0) return;
        if (audClip.src != nullptr) { placeAudio (audClip, selLane, selSlot, pasteRow()); return; }   // (an audio clip: at the cursor)
        if (held.empty()) return;
        const auto into = blocks();
        int s0 = into[0].first, l0 = into[0].second;
        for (auto& b : into) { s0 = juce::jmin (s0, b.first); l0 = juce::jmin (l0, b.second); }
        std::vector<std::pair<Blk, const Clip*>> put;
        if (held.size() == 1) for (auto& b : into) put.push_back ({ b, &held[0].c });
        else for (auto& h : held) put.push_back ({ Blk (s0 + h.ds, l0 + h.dl), &h.c });
        writeBlocks ({}, put);
    }
    void clear()   // Delete: the notes of the selected block, or (ruler selection) the whole slot
    {
        if (! hasSelection()) return;
        if (audHeld()) { deleteAudio(); return; }
        if (selLane < 0) { removeSlot (selSlot); return; }
        writeBlocks (blocks(), {});
    }

    //==========================================================================
    // Several blocks at once (0.3.266). `sel` holds them when there are two or more; selSlot / selLane is then the one that was clicked last.
    using Blk = std::pair<int, int>;   // slot, lane
    bool many() const { return sel.size() > 1; }
    std::vector<Blk> blocks() const { if (many()) return sel; if (hasSelection() && selLane >= 0) return { { selSlot, selLane } }; return {}; }
    bool inSel (Blk b) const { const auto v = blocks(); return std::find (v.begin(), v.end(), b) != v.end(); }
    void pick (int slot, int lane) { sel.clear(); selSlot = slot; selLane = lane; audPat = audIdx = -1; }
    void setSel (std::vector<Blk> v)
    {
        std::sort (v.begin(), v.end()); v.erase (std::unique (v.begin(), v.end()), v.end());
        audPat = audIdx = -1;
        if (v.empty()) { sel.clear(); selSlot = selLane = -1; return; }
        if (std::find (v.begin(), v.end(), Blk (selSlot, selLane)) == v.end()) { selSlot = v[0].first; selLane = v[0].second; }
        sel = std::move (v);
        if (sel.size() < 2) sel.clear();
        selOrder = song.order;
    }
    void pickAll() { std::vector<Blk> v; for (int s = 0; s < (int) slotX.size(); ++s) for (int l = 0; l < (int) leaders.size(); ++l) v.push_back ({ s, l }); setSel (std::move (v)); repaint(); }
    void pickTo (int slot, int lane)   // everything between the block that was clicked last and this one
    {
        const Blk from = hasSelection() && selLane >= 0 ? Blk (selSlot, selLane) : Blk (slot, lane);
        std::vector<Blk> v;
        for (int s = juce::jmin (from.first, slot); s <= juce::jmax (from.first, slot); ++s)
            for (int l = juce::jmin (from.second, lane); l <= juce::jmax (from.second, lane); ++l) v.push_back ({ s, l });
        selSlot = from.first; selLane = from.second;
        setSel (std::move (v));
        repaint();
    }
    void toggleIn (std::vector<Blk> v, Blk b)   // Ctrl + click: one more, or one less
    {
        const auto it = std::find (v.begin(), v.end(), b);
        if (it != v.end()) { if (v.size() > 1) v.erase (it); }
        else { v.push_back (b); selSlot = b.first; selLane = b.second; }
        setSel (std::move (v));
        repaint();
    }
    void pickBand()   // what the box touches
    {
        const auto area = lanesArea();
        const auto box = juce::Rectangle<int> (dragStart, bandTo);
        std::vector<Blk> v;
        for (int s = 0; s < (int) slotX.size(); ++s)
        {
            const int x0 = area.getX() + (int) std::lround (slotX[(size_t) s] * pxPerRow) - scrollX, x1 = x0 + (int) std::lround (slotRows[(size_t) s] * pxPerRow);
            if (x1 <= box.getX() || x0 >= juce::jmax (box.getRight(), box.getX() + 1)) continue;
            for (int l = 0; l < (int) leaders.size(); ++l)
                if (const int y0 = area.getY() + l * laneH - scrollY; y0 + laneH > box.getY() && y0 < juce::jmax (box.getBottom(), box.getY() + 1)) v.push_back ({ s, l });
        }
        if (! v.empty()) setSel (std::move (v));
    }
    bool blockEmpty (int slot, int lane) const
    {
        const int pi = slot >= 0 && slot < (int) song.order.size() ? song.order[(size_t) slot] : -1;
        if (pi < 0 || pi >= (int) song.patterns.size() || lane < 0 || lane >= (int) leaders.size()) return true;
        const auto& p = song.patterns[(size_t) pi];
        const int lead = leaders[(size_t) lane], cols = song.columnsOf (lead);
        for (int r = 0; r < p.numRows; ++r)
            for (int k = 0; k < cols; ++k) if (const auto& c = p.at (r, lead + k); c.note != kNone || c.inst >= 0 || c.vol >= 0 || c.fx != 0) return false;
        for (const auto& k : p.clips) if (song.leaderOf (k.track) == lead) return false;
        return true;
    }

    // Empties the blocks of `wipe`, then writes `put` (what falls outside the song is left out); one undo step. The written blocks are selected.
    void writeBlocks (const std::vector<Blk>& wipe, const std::vector<std::pair<Blk, const Clip*>>& put)
    {
        std::vector<int> pats;
        const auto inside = [this] (Blk b) { return b.first >= 0 && b.first < (int) song.order.size() && b.second >= 0 && b.second < (int) leaders.size(); };
        const auto add = [&] (Blk b) { const int pi = song.order[(size_t) b.first]; if (std::find (pats.begin(), pats.end(), pi) == pats.end()) pats.push_back (pi); };
        for (auto& b : wipe) if (inside (b)) add (b);
        std::vector<Blk> now;
        for (auto& p : put) if (inside (p.first)) { add (p.first); now.push_back (p.first); }
        if (pats.empty()) return;
        pushUndo (pats);
        for (auto& b : wipe) if (inside (b)) writeClip (b.first, b.second, Clip {});
        for (auto& p : put) if (inside (p.first)) writeClip (p.first.first, p.first.second, *p.second);
        if (! now.empty()) setSel (std::move (now));
        edited();
    }
    void moveBlocks (const std::vector<Blk>& from, int dSlot, int dLane, bool copyIt)
    {
        if (from.empty() || (dSlot == 0 && dLane == 0)) return;
        std::vector<Clip> what; std::vector<std::pair<Blk, const Clip*>> put;
        bool differs = dLane != 0;
        for (auto& b : from)
        {
            what.push_back (readClip (b.first, b.second));
            if (const int s = b.first + dSlot; s >= 0 && s < (int) song.order.size() && song.order[(size_t) s] != song.order[(size_t) b.first]) differs = true;
        }
        if (! differs) return;   // linked slots: it is already there
        for (size_t i = 0; i < from.size(); ++i) put.push_back ({ Blk (from[i].first + dSlot, from[i].second + dLane), &what[i] });
        writeBlocks (copyIt ? std::vector<Blk> {} : from, put);
    }
    void repeatMany()   // Ctrl + D: the selection once more, right after itself
    {
        if (! many()) return;
        int s0 = 1 << 20, s1 = 0;
        for (auto& b : sel) { s0 = juce::jmin (s0, b.first); s1 = juce::jmax (s1, b.first); }
        if (s1 + 1 < (int) song.order.size()) moveBlocks (blocks(), s1 - s0 + 1, 0, true);
    }
    // every pattern + track once (linked slots share them)
    std::vector<Blk> uniqueBlocks() const
    {
        std::vector<Blk> v; std::vector<std::pair<int, int>> seen;
        for (auto& b : blocks())
        {
            const std::pair<int, int> key (song.order[(size_t) b.first], b.second);
            if (std::find (seen.begin(), seen.end(), key) == seen.end()) { seen.push_back (key); v.push_back (b); }
        }
        return v;
    }
    std::vector<int> patternsOfBlocks() const { std::vector<int> v; for (auto& b : blocks()) if (const int pi = song.order[(size_t) b.first]; std::find (v.begin(), v.end(), pi) == v.end()) v.push_back (pi); return v; }
    void nudgeBlocks (int rows)
    {
        if (! many()) { if (hasSelection() && selLane >= 0) nudgeClip (selSlot, selLane, rows); return; }
        pushUndo (patternsOfBlocks());
        for (auto& b : uniqueBlocks()) writeClip (b.first, b.second, nudged (readClip (b.first, b.second), rows));
        edited();
    }
    void toggleBlocksOff()   // all of them silent, or (when they all are) all on again
    {
        if (! many()) { if (hasSelection() && selLane >= 0) toggleClipOff (selSlot, selLane); return; }
        const auto v = uniqueBlocks();
        bool allOff = true;
        for (auto& b : v) allOff = allOff && song.patterns[(size_t) song.order[(size_t) b.first]].off[(size_t) leaders[(size_t) b.second]];
        pushUndo (patternsOfBlocks());
        { const juce::ScopedLock sl (song.lock); for (auto& b : v) song.patterns[(size_t) song.order[(size_t) b.first]].off.set ((size_t) leaders[(size_t) b.second], ! allOff); }
        edited();
    }

    void setAutomationMode (bool on) { autoMode = on; autoDrag = false; if (on && laneH < 44) laneH = 44; autoBtn.setToggleState (on, juce::dontSendNotification); repaint(); }
    bool automationMode() const { return autoMode; }
    // (built-in check / screenshots) adds a point the way a click does, without the mouse
    void testAddAutoPoint (int slot, int lane, float row, float value)
    {
        rebuild (true);
        const int pi = song.order[(size_t) slot];
        int lt, prm; autoTarget (leaders[(size_t) lane], lt, prm);
        pushUndo ({ pi });
        {
            const juce::ScopedLock sl (song.lock);
            auto* l = findAuto (song.patterns[(size_t) pi], lt, prm, true);
            size_t k = 0;
            while (k < l->points.size() && l->points[k].row < row) ++k;
            l->points.insert (l->points.begin() + (int) k, AutoPoint { row, value, 0.0f });
        }
        if (onAutoChanged) onAutoChanged();
        repaint();
    }
    int testAutoPoints (int slot, int lane)
    {
        rebuild (true);
        int lt, prm; autoTarget (leaders[(size_t) lane], lt, prm);
        auto* l = findAuto (song.patterns[(size_t) song.order[(size_t) slot]], lt, prm, false);
        return l != nullptr ? (int) l->points.size() : 0;
    }

    // (used by the built-in check of the lane view)
    void testSelect (int slot, int lane) { rebuild (true); pick (slot, lane); }
    void testSelectMany (std::vector<Blk> v) { rebuild (true); setSel (std::move (v)); }
    juce::Point<int> testPlace (int slot, int lane, double row) { rebuild (true); return { (int) absX (slotX[(size_t) slot] + row), rulerH + lane * laneH - scrollY + laneH / 2 }; }   // where a row of a block is on the screen
    int testRulerY() const { return bandH + 4; }
    void testToggleOff (int slot, int lane) { rebuild (true); toggleClipOff (slot, lane); }
    void testSetColour (int slot, int colour) { rebuild (true); setClipColour (slot, colour); }
    void testSetLoop (int a, int b) { rebuild (true); setLoop (a, b); }
    void testFit() { fitAll(); }
    void testZoom (float px, int slot) { rebuild (true); pxPerRow = px; scrollX = juce::jmax (0, (int) ((float) slotX[(size_t) slot] * px) - 12); repaint(); }
    void filmLaneHeight (int h) { laneH = h; repaint(); }   // dev: what Alt + the mouse wheel does
    juce::Rectangle<int> filmBlock (int slot, int lane)   // dev (LessonFilm.inc): where the block of a track in a slot stands
    { rebuild (true); if (slot >= (int) slotX.size()) return {}; return { headW + (int) std::lround (slotX[(size_t) slot] * pxPerRow) - scrollX, rulerH + lane * laneH - scrollY, (int) std::lround (slotRows[(size_t) slot] * pxPerRow), laneH }; }
    float testPxPerRow() const { return pxPerRow; }
    void testClearUndo() { undoStack.clear(); redoStack.clear(); }
    int testUndoDepth() const { return (int) undoStack.size(); }
    void testMoveBlock (int fs, int fl, int ts, int tl, bool copyIt) { rebuild (true); moveClip (fs, fl, ts, tl, copyIt); }
    void testMoveSlot (int from, int gap, bool copyIt) { rebuild (true); moveSlot (from, gap, copyIt); }
    void testAddSlot (int si, int what) { rebuild (true); addSlot (si, what); }
    void testRemoveSlot (int si) { rebuild (true); removeSlot (si); }
    void testSetSection (int a, int b, const juce::String& name) { rebuild (true); setSection (a, b, name, -1); }
    int testSectionRuns() { rebuild (true); return (int) sectionRuns().size(); }
    void testMoveRun (int a, int b, int dir) { rebuild (true); moveRun (a, b, dir); }
    void testDuplicateRun (int a, int b) { rebuild (true); duplicateRun (a, b, false); }
    void testDeleteRun (int a, int b) { rebuild (true); deleteRun (a, b); }
    void testRepeat (int fromSlot, int lane, int toSlot) { rebuild (true); repeatClip (fromSlot, lane, toSlot); }
    void testResizeSlot (int si, int rows) { rebuild (true); resizeSlot (si, rows); }
    void testSplitSlot (int si, int row) { rebuild (true); splitSlot (si, row); }
    void testJoinSlot (int si) { rebuild (true); joinSlots (si); }
    void testNudge (int si, int lane, int rows) { rebuild (true); nudgeClip (si, lane, rows); }
    static float testAutoValue (const std::vector<AutoPoint>& pts, float row) { return autoValueAt (pts, row); }
    int testSlotRows (int si) { rebuild (true); return si >= 0 && si < (int) slotRows.size() ? slotRows[(size_t) si] : -1; }
    // does the ruler find the right edge of slot si when the mouse is dx pixels from it?
    bool testEdgeHit (int si, int dx) { rebuild (true); return si < (int) slotX.size() && slotEdgeAt (headW + (int) std::lround ((slotX[(size_t) si] + slotRows[(size_t) si]) * pxPerRow) - scrollX + dx) == si; }

    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }
    void undo() { if (! undoorder::mine (this, false)) return; if (! undoStack.empty()) undoorder::undone (this); stepUndo (undoStack, redoStack); }
    void redo() { if (! undoorder::mine (this, true)) return; if (! redoStack.empty()) undoorder::redone (this); stepUndo (redoStack, undoStack); }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const auto area = lanesArea();
        const int li = (e.y - area.getY() + scrollY) / juce::jmax (1, laneH);
        if (autoMode && e.x >= headW) return;   // (a double-click on a point removed it in mouseDown)
        if (e.x >= headW && e.y >= rulerH && li >= 0 && li < (int) leaders.size())
        {
            if (e.mods.isPopupMenu() || e.mods.isShiftDown() || e.mods.isCtrlDown()) return;
            if (const auto h = audioAt (e.getPosition()); h.idx >= 0 && onEditClip && audHeld() && h.zone < 3) { dragKind = 0; onEditClip(); }   // a sound: the sample editor
        }
        else if (e.x < headW && li >= 0 && li < (int) leaders.size() && volRect (area.getY() + li * laneH - scrollY).expanded (0, 4).contains (e.getPosition()))
        {
            { const juce::ScopedLock sl (song.lock); song.tracks[leaders[(size_t) li]].vol = 0.8f; }   // back to 0 dB
            if (onMixChanged) onMixChanged();
            repaint();
        }
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const float d = w.deltaY != 0.0f ? w.deltaY : w.deltaX;
        if (e.mods.isCtrlDown())        // zoom the time axis around the mouse
        {
            const double rowAtMouse = ((double) (e.x - headW) + scrollX) / pxPerRow;
            pxPerRow = juce::jlimit (0.5f, 24.0f, pxPerRow * (d > 0 ? 1.2f : 1.0f / 1.2f));
            scrollX = (int) std::lround (rowAtMouse * pxPerRow) - (e.x - headW);
        }
        else if (e.mods.isAltDown()) laneH = juce::jlimit (autoMode ? 44 : 26, 200, laneH + (d > 0 ? 8 : -8));
        else if (e.mods.isShiftDown() || w.deltaX != 0.0f) scrollX -= (int) (d * 240.0f);
        else scrollY -= (int) (d * 180.0f);
        updateBars();
        repaint();
    }

private:
    static constexpr int headW = 190, rulerH = 38, bandH = 16, barT = 14;   // the ruler: a band of sections (bandH) above the slot names

    juce::Rectangle<int> lanesArea() const { return { headW, rulerH, juce::jmax (0, getWidth() - headW - barT), juce::jmax (0, getHeight() - rulerH - barT) }; }
    juce::Rectangle<int> badgeRect (int y, int lead) const { return { 6, y + 4, mixerNumberOfRoute (song, lead) != mixerNumberOf (song, lead) ? 44 : 24, 15 }; }
    juce::Rectangle<int> muteRect (int y) const { return { headW - 50, y + 4, 20, 16 }; }
    juce::Rectangle<int> soloRect (int y) const { return { headW - 27, y + 4, 20, 16 }; }
    juce::Rectangle<int> volRect (int y) const { return { 8, y + juce::jmin (laneH - 14, 38), headW - 18, 7 }; }

    //==========================================================================
    // editing helpers
    struct HeldBlock { int ds = 0, dl = 0; Clip c; };   // a copied block: where it stands in the copied selection, and what is in it
    struct UndoStep { std::vector<int> order; std::vector<std::pair<int, Pattern>> pats; int numPatterns = 0, orderIndex = 0, serial = 0; };

    int slotAt (int x) const
    {
        const double row = ((double) (x - headW) + scrollX) / pxPerRow;
        for (size_t si = 0; si < slotX.size(); ++si) if (row >= slotX[si] && row < slotX[si] + slotRows[si]) return (int) si;
        return -1;
    }
    int slotGapAt (int x) const   // 0 .. number of slots: the gap between two slots nearest to x
    {
        const double row = ((double) (x - headW) + scrollX) / pxPerRow;
        for (size_t si = 0; si < slotX.size(); ++si) if (row < slotX[si] + slotRows[si] * 0.5) return (int) si;
        return (int) slotX.size();
    }

    Clip readClip (int slot, int lane) const
    {
        Clip c;
        const int pi = song.order[(size_t) slot], lead = leaders[(size_t) lane];
        if (pi < 0 || pi >= (int) song.patterns.size()) return c;
        const auto& p = song.patterns[(size_t) pi];
        c.rows = p.numRows; c.cols = song.columnsOf (lead);
        for (int r = 0; r < c.rows; ++r)
            for (int k = 0; k < c.cols; ++k) c.cells.push_back (p.at (r, lead + k));
        for (const auto& k : p.clips) if (song.leaderOf (k.track) == lead) c.audio.push_back (k);
        return c;
    }

    // Replaces the notes of a track in a slot's pattern (an empty clip clears them). A longer clip is cut off at the end of the
    // pattern; note columns the target track does not have are dropped.
    void writeClip (int slot, int lane, const Clip& c)
    {
        const juce::ScopedLock sl (song.lock);
        const int pi = song.order[(size_t) slot], lead = leaders[(size_t) lane];
        if (pi < 0 || pi >= (int) song.patterns.size()) return;
        auto& p = song.patterns[(size_t) pi];
        const int cols = song.columnsOf (lead);
        for (int r = 0; r < p.numRows; ++r)
            for (int k = 0; k < cols; ++k)
                p.at (r, lead + k) = (r < c.rows && k < c.cols) ? c.cells[(size_t) (r * c.cols + k)] : Cell {};
        p.clips.erase (std::remove_if (p.clips.begin(), p.clips.end(), [&] (const AudioClip& k) { return song.leaderOf (k.track) == lead; }), p.clips.end());
        for (auto k : c.audio) if (k.row < p.numRows) { k.track = lead; p.clips.push_back (std::move (k)); }
    }

    void pushUndo (std::vector<int> patternIndices)
    {
        UndoStep u;
        u.serial = ++undoSerial;
        u.order = song.order; u.numPatterns = (int) song.patterns.size(); u.orderIndex = grid.orderIndex;
        for (int pi : patternIndices) if (pi >= 0 && pi < (int) song.patterns.size()) u.pats.push_back ({ pi, song.patterns[(size_t) pi] });
        undoStack.push_back (std::move (u)); undoorder::note (this);
        if (undoStack.size() > 30) undoStack.erase (undoStack.begin());
        redoStack.clear();
    }

    void stepUndo (std::vector<UndoStep>& from, std::vector<UndoStep>& to)
    {
        if (from.empty()) return;
        auto u = std::move (from.back()); from.pop_back();
        UndoStep now;   // what it is now, so the step can be redone
        now.order = song.order; now.numPatterns = (int) song.patterns.size(); now.orderIndex = grid.orderIndex;
        for (auto& pr : u.pats) if (pr.first < (int) song.patterns.size()) now.pats.push_back ({ pr.first, song.patterns[(size_t) pr.first] });
        // patterns that the step added (past its own count) may be dropped below: keep them, so that a redo brings them back
        for (int i = juce::jmax (0, u.numPatterns); i < (int) song.patterns.size(); ++i)
        {
            bool have = false;
            for (auto& pr : now.pats) have = have || pr.first == i;
            if (! have) now.pats.push_back ({ i, song.patterns[(size_t) i] });
        }
        {
            const juce::ScopedLock sl (song.lock);
            for (auto& pr : u.pats)
            {
                if (pr.first < 0 || pr.first >= 256) continue;
                if (pr.first >= (int) song.patterns.size()) song.patterns.resize ((size_t) pr.first + 1);   // (redo of a step that added patterns)
                song.patterns[(size_t) pr.first] = pr.second;
            }
            song.order = u.order;
            // patterns that the undone step added are only dropped when no slot uses them any more (they are at the end of the list)
            while ((int) song.patterns.size() > u.numPatterns && std::find (song.order.begin(), song.order.end(), (int) song.patterns.size() - 1) == song.order.end()
                   && std::find (song.orderB.begin(), song.orderB.end(), (int) song.patterns.size() - 1) == song.orderB.end())
                song.patterns.pop_back();
            grid.orderIndex = juce::jlimit (0, juce::jmax (0, (int) song.order.size() - 1), u.orderIndex);
        }
        to.push_back (std::move (now));
        selSlot = selLane = -1; audPat = audIdx = -1; sel.clear();
        edited();
    }

    void edited()
    {
        rebuild (true);
        if (many() && song.order != selOrder) sel.clear();   // (slots came, went or moved: the selection would be of other blocks)
        engine.clipsEdited();   // (while the song plays: a sound that was moved or wiped stops, a new one under the play line starts)
        if (onEdited) onEdited();
        repaint();
    }

    // ---- Live-style clip handling (0.3.82)
    void toggleClipOff (int slot, int lane)   // deactivate / activate the clip: the notes stay, the track is silent in this pattern
    {
        const int pi = song.order[(size_t) slot], lead = leaders[(size_t) lane];
        if (pi < 0 || pi >= (int) song.patterns.size()) return;
        pushUndo ({ pi });
        { const juce::ScopedLock sl (song.lock); song.patterns[(size_t) pi].off.flip ((size_t) lead); }
        edited();
    }
    void setClipColour (int slot, int colour)   // colour -1 = automatic
    {
        const int pi = song.order[(size_t) slot];
        if (pi < 0 || pi >= (int) song.patterns.size()) return;
        pushUndo ({ pi });
        { const juce::ScopedLock sl (song.lock); song.patterns[(size_t) pi].colour = colour; }
        edited();
    }
    // The loop brace (slots a..b of the order list repeat while the song plays); a = -1 clears it
    void setLoop (int a, int b)
    {
        loopA = a; loopB = a < 0 ? -1 : juce::jmax (a, b);
        engine.loopFrom = loopA; engine.loopTo = loopB;
        repaint();
    }
    void fitAll()
    {
        rebuild (true);
        const auto area = lanesArea();
        if (totalRows > 0 && area.getWidth() > 0) pxPerRow = juce::jlimit (0.5f, 24.0f, (float) area.getWidth() / (float) totalRows);
        if (! leaders.empty() && area.getHeight() > 0) laneH = juce::jlimit (autoMode ? 44 : 26, 200, area.getHeight() / (int) leaders.size());
        scrollX = scrollY = 0;
        updateBars(); repaint();
    }

    void moveClip (int fromSlot, int fromLane, int toSlot, int toLane, bool copyIt)
    {
        pick (fromSlot, fromLane);
        moveBlocks ({ { fromSlot, fromLane } }, toSlot - fromSlot, toLane - fromLane, copyIt);
    }

    void moveSlot (int from, int gap, bool copyIt)
    {
        const int n = (int) song.order.size();
        if (from < 0 || from >= n) return;
        if (! copyIt && (gap == from || gap == from + 1)) return;   // dropped where it was
        pushUndo ({});
        {
            const juce::ScopedLock sl (song.lock);
            const int pi = song.order[(size_t) from];
            int to = juce::jlimit (0, n, gap);
            if (! copyIt) { song.order.erase (song.order.begin() + from); if (to > from) --to; }
            song.order.insert (song.order.begin() + to, pi);
            grid.orderIndex = to; selSlot = to; selLane = -1;
        }
        edited();
    }

    void removeSlot (int si)
    {
        if (song.order.size() <= 1 || si < 0 || si >= (int) song.order.size()) return;
        pushUndo ({});
        {
            const juce::ScopedLock sl (song.lock);
            song.order.erase (song.order.begin() + si);
            grid.orderIndex = juce::jmin (grid.orderIndex, (int) song.order.size() - 1);
        }
        selSlot = -1;
        edited();
    }

    // what: 0 = the same pattern again (linked), 1 = a copy of the pattern, 2 = a new empty pattern, 3 = give this slot its own copy
    void addSlot (int si, int what)
    {
        if (si < 0 || si >= (int) song.order.size()) return;
        pushUndo ({});
        {
            const juce::ScopedLock sl (song.lock);
            const int pi = song.order[(size_t) si];
            int np = pi;
            if (what == 1 || what == 3) { Pattern copy = song.patterns[(size_t) pi]; song.patterns.push_back (std::move (copy)); np = (int) song.patterns.size() - 1; }
            else if (what == 2) { song.patterns.emplace_back (song.patterns[(size_t) pi].numRows); np = (int) song.patterns.size() - 1; }
            if (what == 3) song.order[(size_t) si] = np;
            else { song.order.insert (song.order.begin() + si + 1, np); grid.orderIndex = si + 1; selSlot = si + 1; }
        }
        edited();
    }

    //==========================================================================
    // Slot length, split, join and nudge.
    //  - drag the right edge of a slot on the ruler: the pattern gets longer or shorter (every slot that shows it follows)
    //  - "Split the slot at row N": one pattern becomes two (slots that show the pattern all split, so linked slots stay linked)
    //  - "Join with the next slot": two slots become one new pattern
    //  - nudge: the notes of one block move a row or a beat earlier or later and wrap around the pattern
    static constexpr int kMaxSlotRows = 512;

    int slotEdgeAt (int x) const   // the slot whose right edge is within 5 px of x (or -1)
    {
        for (size_t si = 0; si < slotX.size(); ++si)
        {
            const int x1 = headW + (int) std::lround ((slotX[si] + slotRows[si]) * pxPerRow) - scrollX;
            if (std::abs (x - x1) <= 5) return (int) si;
        }
        return -1;
    }

    // The value of an automation curve at a row (same rule as the engine: straight or bent towards the next point, flat before and after)
    static float autoValueAt (const std::vector<AutoPoint>& pts, float row)
    {
        if (pts.empty()) return 0.0f;
        if (row <= pts.front().row) return pts.front().value;
        for (size_t i = 1; i < pts.size(); ++i)
            if (row < pts[i].row)
            {
                const auto& a = pts[i - 1]; const auto& b = pts[i];
                const float t = (row - a.row) / juce::jmax (0.0001f, b.row - a.row);
                return a.value + (b.value - a.value) * autoCurveShape (juce::jlimit (0.0f, 1.0f, t), a.curve);
            }
        return pts.back().value;
    }

    // A pattern with another number of rows. Cutting it shorter also drops the chord marks and automation points past the new end.
    static void setPatternRows (Pattern& p, int rows)
    {
        const int old = p.numRows;
        p.resize (rows);
        if (rows >= old) return;
        p.chords.erase (std::remove_if (p.chords.begin(), p.chords.end(), [rows] (const ChordMark& c) { return c.row >= rows; }), p.chords.end());
        p.clips.erase (std::remove_if (p.clips.begin(), p.clips.end(), [rows] (const AudioClip& k) { return k.row >= rows; }), p.clips.end());
        for (auto& l : p.lanes)
            l.points.erase (std::remove_if (l.points.begin(), l.points.end(), [rows] (const AutoPoint& a) { return a.row >= (float) rows; }), l.points.end());
    }

    void resizeSlot (int si, int rows)
    {
        if (si < 0 || si >= (int) song.order.size()) return;
        const int pi = song.order[(size_t) si];
        rows = juce::jlimit (1, kMaxSlotRows, rows);
        if (pi < 0 || pi >= (int) song.patterns.size() || song.patterns[(size_t) pi].numRows == rows) return;
        pushUndo ({ pi });
        { const juce::ScopedLock sl (song.lock); setPatternRows (song.patterns[(size_t) pi], rows); }
        selSlot = si; selLane = -1;
        edited();
    }

    void splitSlot (int si, int row)
    {
        if (si < 0 || si >= (int) song.order.size()) return;
        const int pi = song.order[(size_t) si];
        if (pi < 0 || pi >= (int) song.patterns.size()) return;
        const int R = song.patterns[(size_t) pi].numRows;
        if (row <= 0 || row >= R) return;
        pushUndo ({ pi });
        {
            const juce::ScopedLock sl (song.lock);
            const Pattern src = song.patterns[(size_t) pi];
            Pattern tail (R - row);
            tail.name = src.name; tail.section = src.section; tail.sectionColour = src.sectionColour;
            for (int r = row; r < R; ++r)
                for (int t = 0; t < kMaxTracks; ++t) tail.at (r - row, t) = src.at (r, t);
            for (auto k : src.clips) if (k.row >= row) { k.row -= row; tail.clips.push_back (std::move (k)); }   // (a sound that is playing at the split plays on)
            // chord marks: the chord that is sounding at the split carries on at the start of the tail
            const ChordMark* last = nullptr;
            for (auto& c : src.chords) if (c.row < row) last = &c;
            for (auto& c : src.chords) if (c.row >= row) { auto m = c; m.row -= row; tail.chords.push_back (m); }
            if (last != nullptr && (tail.chords.empty() || tail.chords.front().row > 0)) { auto m = *last; m.row = 0; tail.chords.insert (tail.chords.begin(), m); }
            // automation: every curve is cut at the split and keeps its value there on both sides
            std::vector<AutoLane> headLanes;
            for (auto& l : src.lanes)
            {
                AutoLane hl { l.track, l.param, {} }, tl { l.track, l.param, {} };
                const float vAt = autoValueAt (l.points, (float) row);
                bool crossed = false;
                for (auto& a : l.points)
                {
                    if (a.row < (float) row) hl.points.push_back (a);
                    else { crossed = true; auto b = a; b.row -= (float) row; tl.points.push_back (b); }
                }
                if (crossed)
                {
                    if (hl.points.empty() || hl.points.back().row < (float) row - 0.01f) hl.points.push_back ({ (float) row - 0.01f, vAt, 0.0f });
                    if (tl.points.empty() || tl.points.front().row > 0.0f) tl.points.insert (tl.points.begin(), AutoPoint { 0.0f, vAt, 0.0f });
                }
                if (! hl.points.empty()) headLanes.push_back (std::move (hl));
                if (! tl.points.empty()) tail.lanes.push_back (std::move (tl));
            }
            song.patterns.push_back (std::move (tail));
            const int np = (int) song.patterns.size() - 1;
            auto& head = song.patterns[(size_t) pi];
            head.cells.resize ((size_t) row * kMaxTracks); head.numRows = row;
            head.chords.erase (std::remove_if (head.chords.begin(), head.chords.end(), [row] (const ChordMark& c) { return c.row >= row; }), head.chords.end());
            head.lanes = std::move (headLanes);
            head.clips.erase (std::remove_if (head.clips.begin(), head.clips.end(), [row] (const AudioClip& k) { return k.row >= row; }), head.clips.end());
            int idx = grid.orderIndex, shift = 0;
            for (int i = 0; i < (int) song.order.size(); ++i)
                if (song.order[(size_t) i] == pi)
                {
                    if (i < grid.orderIndex) ++shift;
                    else if (i == grid.orderIndex && grid.cursorRow >= row) { ++shift; grid.cursorRow -= row; }
                }
            idx += shift;
            for (int i = (int) song.order.size() - 1; i >= 0; --i)
                if (song.order[(size_t) i] == pi) song.order.insert (song.order.begin() + i + 1, np);
            grid.orderIndex = juce::jlimit (0, (int) song.order.size() - 1, idx);
        }
        selSlot = si; selLane = -1;
        edited();
    }

    bool canJoin (int si) const
    {
        if (si < 0 || si + 1 >= (int) song.order.size()) return false;
        const int a = song.order[(size_t) si], b = song.order[(size_t) si + 1];
        if (a < 0 || b < 0 || a >= (int) song.patterns.size() || b >= (int) song.patterns.size()) return false;
        return song.patterns[(size_t) a].numRows + song.patterns[(size_t) b].numRows <= kMaxSlotRows;
    }

    // The two slots become one slot with a new pattern (a followed by b); other slots that show a or b are left alone.
    // (an automation curve that only one of the two has keeps its first or last value across the other half)
    void joinSlots (int si)
    {
        if (! canJoin (si)) return;
        pushUndo ({});
        {
            const juce::ScopedLock sl (song.lock);
            const int pa = song.order[(size_t) si], pb = song.order[(size_t) si + 1];
            Pattern joined = song.patterns[(size_t) pa];
            const Pattern& b = song.patterns[(size_t) pb];
            const int Ra = joined.numRows;
            joined.resize (Ra + b.numRows);
            for (int r = 0; r < b.numRows; ++r)
                for (int t = 0; t < kMaxTracks; ++t) joined.at (Ra + r, t) = b.at (r, t);
            for (auto m : b.chords) { m.row += Ra; joined.chords.push_back (m); }
            joined.clips.erase (std::remove_if (joined.clips.begin(), joined.clips.end(), [Ra] (const AudioClip& k) { return k.row >= Ra; }), joined.clips.end());
            for (auto k : b.clips) { k.row += Ra; joined.clips.push_back (std::move (k)); }
            for (auto& bl : b.lanes)
            {
                AutoLane* dst = nullptr;
                for (auto& l : joined.lanes) if (l.track == bl.track && l.param == bl.param) { dst = &l; break; }
                if (dst == nullptr) { joined.lanes.push_back ({ bl.track, bl.param, {} }); dst = &joined.lanes.back(); }
                for (auto a : bl.points) { a.row += (float) Ra; dst->points.push_back (a); }
            }
            if (joined.name.isEmpty()) joined.name = b.name;
            if (joined.section.isEmpty()) { joined.section = b.section; joined.sectionColour = b.sectionColour; }
            song.patterns.push_back (std::move (joined));
            song.order[(size_t) si] = (int) song.patterns.size() - 1;
            song.order.erase (song.order.begin() + si + 1);
            if (grid.orderIndex == si + 1) { grid.orderIndex = si; grid.cursorRow += Ra; }
            else if (grid.orderIndex > si + 1) --grid.orderIndex;
            grid.orderIndex = juce::jlimit (0, (int) song.order.size() - 1, grid.orderIndex);
        }
        selSlot = si; selLane = -1;
        edited();
    }

    // The notes of a block move by rows (negative: earlier) and wrap around the pattern, so a loop stays a loop.
    void nudgeClip (int si, int li, int rows)
    {
        if (si < 0 || si >= (int) song.order.size() || li < 0 || li >= (int) leaders.size()) return;
        const int pi = song.order[(size_t) si];
        if (pi < 0 || pi >= (int) song.patterns.size()) return;
        if (rows % juce::jmax (1, song.patterns[(size_t) pi].numRows) == 0) return;
        pushUndo ({ pi });
        writeClip (si, li, nudged (readClip (si, li), rows));
        selSlot = si; selLane = li;
        edited();
    }
    static Clip nudged (const Clip& c, int rows)
    {
        const int R = juce::jmax (1, c.rows);
        rows = ((rows % R) + R) % R;
        Clip n = c;
        for (int r = 0; r < c.rows; ++r)
            for (int k = 0; k < c.cols; ++k) n.cells[(size_t) (((r + rows) % R) * c.cols + k)] = c.cells[(size_t) (r * c.cols + k)];
        for (auto& k : n.audio) k.row = (k.row + rows) % R;
        return n;
    }

    //==========================================================================
    // Repeating a block: the handle on the right edge of the selected block is pulled over the next slots, which get a copy of the notes.
    bool onBlockEdge (int x, int si) const
    {
        if (si < 0 || si >= (int) slotX.size()) return false;
        const int x1 = headW + (int) std::lround ((slotX[(size_t) si] + slotRows[(size_t) si]) * pxPerRow) - scrollX;
        return x <= x1 && x >= x1 - 8;
    }

    void repeatClip (int fromSlot, int lane, int toSlot)
    {
        toSlot = juce::jmin (toSlot, (int) song.order.size() - 1);
        if (fromSlot < 0 || lane < 0 || lane >= (int) leaders.size() || toSlot <= fromSlot) return;
        const int srcPat = song.order[(size_t) fromSlot];
        std::vector<int> pats;
        for (int s = fromSlot + 1; s <= toSlot; ++s) { const int pi = song.order[(size_t) s]; if (pi != srcPat && std::find (pats.begin(), pats.end(), pi) == pats.end()) pats.push_back (pi); }
        if (pats.empty()) return;   // all of them show the same pattern already
        pushUndo (pats);
        const auto c = readClip (fromSlot, lane);
        for (int s = fromSlot + 1; s <= toSlot; ++s) if (song.order[(size_t) s] != srcPat) writeClip (s, lane, c);
        selSlot = fromSlot; selLane = lane;
        edited();
    }

    //==========================================================================
    // Sections: patterns carry a section name (and colour). Slots in a row whose patterns have the same name form one band above the ruler.
    struct SectionRun { int first = 0, last = 0, colour = -1; juce::String name; };

    std::vector<SectionRun> sectionRuns() const
    {
        std::vector<SectionRun> v;
        for (int si = 0; si < (int) song.order.size(); ++si)
        {
            const int pi = song.order[(size_t) si];
            if (pi < 0 || pi >= (int) song.patterns.size() || song.patterns[(size_t) pi].section.isEmpty()) continue;
            const auto& p = song.patterns[(size_t) pi];
            if (! v.empty() && v.back().last == si - 1 && v.back().name == p.section) v.back().last = si;
            else v.push_back ({ si, si, p.sectionColour, p.section });
        }
        return v;
    }

    static juce::Colour sectionColour (int idx, const juce::String& name, const Theme& th)
    {
        static const juce::uint32 pal[8] = { 0xff5b8def, 0xff3ddc84, 0xfff2b84b, 0xffe8606b, 0xffb07cf0, 0xff3cc4c4, 0xfff08c4b, 0xffe56fb3 };
        if (idx >= 0 && idx < 8) return juce::Colour (pal[idx]);
        return juce::Colour::fromHSV ((float) (std::abs ((int) name.hashCode()) % 360) / 360.0f, 0.5f, th.dark ? 0.75f : 0.8f, 1.0f);
    }

    std::vector<int> patternsOf (int first, int last) const
    {
        std::vector<int> v;
        for (int s = first; s <= last && s < (int) song.order.size(); ++s) if (std::find (v.begin(), v.end(), song.order[(size_t) s]) == v.end()) v.push_back (song.order[(size_t) s]);
        return v;
    }

    void setSection (int first, int last, const juce::String& name, int colour)
    {
        pushUndo (patternsOf (first, last));
        {
            const juce::ScopedLock sl (song.lock);
            for (int pi : patternsOf (first, last)) if (pi >= 0 && pi < (int) song.patterns.size()) { song.patterns[(size_t) pi].section = name; song.patterns[(size_t) pi].sectionColour = colour; }
        }
        edited();
    }

    void askText (const juce::String& title, const juce::String& initial, std::function<void (const juce::String&)> done)
    {
        auto* w = new juce::AlertWindow (title, {}, juce::MessageBoxIconType::NoIcon, this);
        w->addTextEditor ("t", initial);
        w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([w, done] (int r) { if (r == 1) done (w->getTextEditorContents ("t").trim()); }), true);
    }

    // the unit next to a run: another section, or one single slot
    void unitAround (int slot, int& a, int& b) const
    {
        a = b = slot;
        for (auto& r : sectionRuns()) if (slot >= r.first && slot <= r.last) { a = r.first; b = r.last; }
    }

    void moveRun (int first, int last, int dir)
    {
        const int n = (int) song.order.size();
        if (dir < 0 && first <= 0) return;
        if (dir > 0 && last >= n - 1) return;
        pushUndo ({});
        {
            const juce::ScopedLock sl (song.lock);
            int a, b;
            if (dir < 0) { unitAround (first - 1, a, b); std::rotate (song.order.begin() + a, song.order.begin() + first, song.order.begin() + last + 1); selSlot = a; }
            else { unitAround (last + 1, a, b); std::rotate (song.order.begin() + first, song.order.begin() + last + 1, song.order.begin() + b + 1); selSlot = first + (b - last); }
            grid.orderIndex = selSlot; selLane = -1;
        }
        edited();
    }

    void duplicateRun (int first, int last, bool newPatterns)
    {
        pushUndo ({});
        {
            const juce::ScopedLock sl (song.lock);
            std::vector<int> copy (song.order.begin() + first, song.order.begin() + last + 1);
            if (newPatterns)
                for (auto& pi : copy) { Pattern c = song.patterns[(size_t) pi]; song.patterns.push_back (std::move (c)); pi = (int) song.patterns.size() - 1; }
            song.order.insert (song.order.begin() + last + 1, copy.begin(), copy.end());
            grid.orderIndex = last + 1; selSlot = last + 1; selLane = -1;
        }
        edited();
    }

    void deleteRun (int first, int last)
    {
        if (last - first + 1 >= (int) song.order.size()) return;
        pushUndo ({});
        {
            const juce::ScopedLock sl (song.lock);
            song.order.erase (song.order.begin() + first, song.order.begin() + last + 1);
            grid.orderIndex = juce::jlimit (0, (int) song.order.size() - 1, first);
        }
        selSlot = -1;
        edited();
    }

    void showSectionMenu (const SectionRun& r)
    {
        juce::PopupMenu colours;
        const auto th = Config::get().theme();
        for (int c = 0; c < 8; ++c) colours.addColouredItem (20 + c, "Colour " + juce::String (c + 1), sectionColour (c, {}, th), true, r.colour == c);
        colours.addItem (29, "Automatic", true, r.colour < 0);
        juce::PopupMenu m;
        m.addSectionHeader (r.name + "  (slots " + juce::String (r.first) + " to " + juce::String (r.last) + ")");
        m.addItem (1, "Rename the section...");
        m.addSubMenu ("Colour", colours);
        m.addSeparator();
        m.addItem (3, "Duplicate the section (linked patterns)");
        m.addItem (4, "Duplicate as new patterns (independent copies)");
        m.addItem (5, "Move the section earlier", r.first > 0);
        m.addItem (6, "Move the section later", r.last < (int) song.order.size() - 1);
        m.addSeparator();
        m.addItem (7, "Delete the slots of this section", r.last - r.first + 1 < (int) song.order.size());
        m.addItem (8, "Remove the section marker (keep the slots)");
        juce::Component::SafePointer<LaneView> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options(), [safe, r] (int id)
        {
            if (safe == nullptr || id == 0 || r.last >= (int) safe->song.order.size()) return;
            auto& v = *safe;
            if (id == 1) v.askText ("Section name", r.name, [safe, r] (const juce::String& nm) { if (safe != nullptr && nm.isNotEmpty()) safe->setSection (r.first, r.last, nm, r.colour); });
            else if (id >= 20 && id <= 29) v.setSection (r.first, r.last, r.name, id == 29 ? -1 : id - 20);
            else if (id == 3) v.duplicateRun (r.first, r.last, false);
            else if (id == 4) v.duplicateRun (r.first, r.last, true);
            else if (id == 5) v.moveRun (r.first, r.last, -1);
            else if (id == 6) v.moveRun (r.first, r.last, 1);
            else if (id == 7) v.deleteRun (r.first, r.last);
            else if (id == 8) v.setSection (r.first, r.last, {}, -1);
        });
    }

    void showSlotSectionMenu (int si)
    {
        juce::PopupMenu m;
        m.addItem (1, "New section starting here...");
        const auto runs = sectionRuns();
        std::vector<juce::String> names;
        for (auto& r : runs) if (std::find (names.begin(), names.end(), r.name) == names.end()) names.push_back (r.name);
        if (! names.empty()) m.addSeparator();
        for (size_t i = 0; i < names.size(); ++i) m.addItem (100 + (int) i, "Add this slot to " + names[i]);
        juce::Component::SafePointer<LaneView> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options(), [safe, si, runs, names] (int id)
        {
            if (safe == nullptr || id == 0 || si >= (int) safe->song.order.size()) return;
            if (id == 1) safe->askText ("Section name", "Section", [safe, si] (const juce::String& nm) { if (safe != nullptr && nm.isNotEmpty() && si < (int) safe->song.order.size()) safe->setSection (si, si, nm, -1); });
            else if (id >= 100 && (size_t) (id - 100) < names.size())
            {
                int colour = -1;
                for (auto& r : runs) if (r.name == names[(size_t) (id - 100)]) { colour = r.colour; break; }
                safe->setSection (si, si, names[(size_t) (id - 100)], colour);
            }
        });
    }

    bool slotIsLinked (int si) const
    {
        const int pi = song.order[(size_t) si];
        return std::count (song.order.begin(), song.order.end(), pi) > 1;
    }

    void showClipMenu (int si, int li)
    {
        juce::PopupMenu m;
        m.addItem (1, "Cut");
        m.addItem (2, "Copy");
        m.addItem (3, "Paste", ! held.empty() || audClip.src != nullptr);
        m.addItem (4, "Delete what is in the block");
        m.addItem (9, "Select all the blocks   (Ctrl + A)");
        m.addSeparator();
        m.addItem (20, "Record onto this track from here...");
        m.addItem (21, "Put a sound file here...   (or drop it on the track)");
        m.addSeparator();
        m.addItem (7, "Edit the notes in the piano roll   (double-click)");
        m.addItem (5, "Open in the pattern editor");
        if (const auto used = blockInstruments (si, li); ! used.empty())   // the sound of the notes: the sample editor, the synth or the window of the plug-in
        {
            auto text = [this] (int i) { const auto& in = song.instruments[(size_t) i]; return juce::String (in.type == Instrument::Sampler ? "Edit the sample: " : in.type == Instrument::Synth ? "Edit the synth: " : "Open: ") + (in.name.isNotEmpty() ? in.name : "instrument " + juce::String (i + 1)) + "..."; };
            if (used.size() == 1) m.addItem (300 + used[0], text (used[0]));
            else { juce::PopupMenu sub; for (int i : used) sub.addItem (300 + i, text (i)); m.addSubMenu ("Edit a sound of this block", sub); }
        }
        m.addItem (8, "Repeat this block into all the following slots", si + 1 < (int) song.order.size());
        m.addItem (6, "Make this slot unique (its own copy of the pattern)", slotIsLinked (si));
        juce::PopupMenu nudge;
        nudge.addItem (10, "A row earlier   (Alt + Left)");
        nudge.addItem (11, "A row later   (Alt + Right)");
        nudge.addItem (12, "A beat earlier   (Alt + Shift + Left)");
        nudge.addItem (13, "A beat later   (Alt + Shift + Right)");
        m.addSubMenu ("Nudge the notes (they wrap around the pattern)", nudge);
        m.addSeparator();
        const int pat = song.order[(size_t) si];
        const bool isOff = pat >= 0 && pat < (int) song.patterns.size() && song.patterns[(size_t) pat].off[(size_t) leaders[(size_t) li]];
        m.addItem (14, isOff ? "Activate the clip   (0)" : "Deactivate the clip: silent, but the notes stay   (0)");
        m.addSubMenu ("Colour of the clips of this pattern", clipColourMenu (100, pat >= 0 && pat < (int) song.patterns.size() ? song.patterns[(size_t) pat].colour : -1));
        juce::Component::SafePointer<LaneView> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options(), [safe, si, li] (int r)
        {
            if (safe == nullptr || r == 0) return;
            auto& v = *safe;
            if (si >= (int) v.slotX.size() || li >= (int) v.leaders.size()) return;
            v.selSlot = si; v.selLane = li;
            const int beat = juce::jmax (1, v.song.lpb);
            const int at = v.pasteRow();
            if (r >= 300) { if (v.onEditInstrument && r - 300 < (int) v.song.instruments.size()) v.onEditInstrument (r - 300); }
            else if (r == 9) v.pickAll();
            else if (r == 20) { if (v.onRecordClip) v.onRecordClip (v.leaders[(size_t) li], si, at); }
            else if (r == 21) v.pickSoundFile (li, si, at);
            else if (r == 1) v.cut(); else if (r == 2) v.copy(); else if (r == 3) v.paste(); else if (r == 4) v.clear();
            else if (r == 5 || r == 7) { if (v.onJump) v.onJump (si, 0, v.leaders[(size_t) li], r == 7 ? 2 : 1); }
            else if (r == 6) v.addSlot (si, 3);
            else if (r == 8) v.repeatClip (si, li, (int) v.song.order.size() - 1);
            else if (r == 10) v.nudgeClip (si, li, -1);
            else if (r == 11) v.nudgeClip (si, li, 1);
            else if (r == 12) v.nudgeClip (si, li, -beat);
            else if (r == 13) v.nudgeClip (si, li, beat);
            else if (r == 14) v.toggleClipOff (si, li);
            else if (r >= 100 && r <= 112) v.setClipColour (si, r - 101);
        });
    }

    std::vector<int> blockInstruments (int si, int li) const   // what the notes of a block play
    {
        std::vector<int> v;
        const int pi = song.order[(size_t) si], lead = leaders[(size_t) li], cols = song.columnsOf (lead);
        const auto add = [&] (int i) { if (i >= 0 && i < (int) song.instruments.size() && v.size() < 16 && std::find (v.begin(), v.end(), i) == v.end()) v.push_back (i); };
        if (pi >= 0 && pi < (int) song.patterns.size())
            for (int r = 0; r < song.patterns[(size_t) pi].numRows; ++r)
                for (int k = 0; k < cols; ++k) if (const auto& c = song.patterns[(size_t) pi].at (r, lead + k); c.note >= 0 && c.inst >= 0) add (c.inst);
        if (v.empty()) add (song.tracks[lead].inst);
        return v;
    }

    void showManyMenu (Blk at)   // right-click on a selection of several blocks
    {
        const int beat = juce::jmax (1, song.lpb), n = (int) sel.size();
        bool allOff = true; int last = 0;
        for (auto& b : uniqueBlocks()) allOff = allOff && song.patterns[(size_t) song.order[(size_t) b.first]].off[(size_t) leaders[(size_t) b.second]];
        for (auto& b : sel) last = juce::jmax (last, b.first);
        juce::PopupMenu m, nudge;
        m.addSectionHeader (juce::String (n) + " blocks");
        m.addItem (1, "Cut"); m.addItem (2, "Copy"); m.addItem (3, "Paste", ! held.empty() || audClip.src != nullptr); m.addItem (4, "Delete what is in them");
        m.addSeparator();
        m.addItem (5, "Once more, right after themselves   (Ctrl + D)", last + 1 < (int) song.order.size());
        nudge.addItem (10, "A row earlier   (Alt + Left)"); nudge.addItem (11, "A row later   (Alt + Right)");
        nudge.addItem (12, "A beat earlier   (Alt + Shift + Left)"); nudge.addItem (13, "A beat later   (Alt + Shift + Right)");
        m.addSubMenu ("Nudge the notes (they wrap around the pattern)", nudge);
        m.addItem (6, allOff ? "Activate the clips   (0)" : "Deactivate the clips: silent, but the notes stay   (0)");
        m.addSeparator();
        m.addItem (7, "Select only this block"); m.addItem (9, "Select all the blocks   (Ctrl + A)");
        m.showMenuAsync (juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<LaneView> (this), at, beat] (int r)
        {
            if (safe == nullptr || r == 0) return;
            auto& v = *safe;
            if (r == 1) v.cut(); else if (r == 2) v.copy(); else if (r == 3) v.paste(); else if (r == 4) v.clear();
            else if (r == 5) v.repeatMany(); else if (r == 6) v.toggleBlocksOff();
            else if (r == 7) v.pick (at.first, at.second); else if (r == 9) v.pickAll();
            else if (r >= 10 && r <= 13) v.nudgeBlocks (r == 10 ? -1 : r == 11 ? 1 : r == 12 ? -beat : beat);
            v.repaint();
        });
    }

    // row: the row boundary under the click on the ruler (where "Split" would cut), -1 when unknown
    void showSlotMenu (int si, int row = -1)
    {
        const int rows = song.patterns[(size_t) juce::jlimit (0, (int) song.patterns.size() - 1, song.order[(size_t) si])].numRows;
        juce::PopupMenu m;
        m.addItem (1, "Duplicate the slot (same pattern, linked)");
        m.addItem (2, "Duplicate as a new pattern (independent copy)");
        m.addItem (3, "Insert a new empty pattern after it");
        m.addSeparator();
        m.addItem (4, "Make this slot unique (its own copy of the pattern)", slotIsLinked (si));
        m.addItem (5, "Remove the slot", song.order.size() > 1);
        m.addItem (6, "Section...");
        m.addSeparator();
        m.addItem (7, row > 0 && row < rows ? "Split the slot at row " + juce::String (row) : juce::String ("Split the slot (right-click where it should be cut)"), row > 0 && row < rows);
        m.addItem (8, "Join with the next slot", canJoin (si));
        m.addItem (9, "Length: " + juce::String (rows) + " rows...   (or drag the right edge on the ruler)");
        m.addSeparator();
        m.addItem (10, "Loop this slot");
        m.addItem (11, "Loop starts at this slot");
        m.addItem (12, "Loop ends at this slot");
        m.addItem (13, "Clear the loop", loopA >= 0);
        m.addItem (14, "Colour of this pattern...");
        juce::Component::SafePointer<LaneView> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options(), [safe, si, row, rows] (int r)
        {
            if (safe == nullptr || r == 0 || si >= (int) safe->slotX.size()) return;
            if (r == 1) safe->addSlot (si, 0); else if (r == 2) safe->addSlot (si, 1); else if (r == 3) safe->addSlot (si, 2);
            else if (r == 4) safe->addSlot (si, 3); else if (r == 5) safe->removeSlot (si); else if (r == 6) safe->showSlotSectionMenu (si);
            else if (r == 7) safe->splitSlot (si, row);
            else if (r == 8) safe->joinSlots (si);
            else if (r == 10) safe->setLoop (si, si);
            else if (r == 11) safe->setLoop (si, safe->loopB >= si ? safe->loopB : si);
            else if (r == 12) safe->setLoop (safe->loopA >= 0 && safe->loopA <= si ? safe->loopA : si, si);
            else if (r == 13) safe->setLoop (-1, -1);
            else if (r == 14)
            {
                juce::PopupMenu cm = clipColourMenu (100, safe->song.patterns[(size_t) juce::jlimit (0, (int) safe->song.patterns.size() - 1, safe->song.order[(size_t) si])].colour);
                cm.showMenuAsync (juce::PopupMenu::Options(), [safe, si] (int c) { if (safe != nullptr && c >= 100 && c <= 112) safe->setClipColour (si, c - 101); });
            }
            else if (r == 9)
                safe->askText ("Length of the slot in rows (1 to " + juce::String (kMaxSlotRows) + ")", juce::String (rows), [safe, si] (const juce::String& t)
                {
                    if (safe != nullptr && t.isNotEmpty() && t.containsOnly ("0123456789")) safe->resizeSlot (si, t.getIntValue());
                });
        });
    }

    //==========================================================================
#include "LaneAudio.inc"

    std::vector<HeldBlock> held;                 // the copied blocks
    std::vector<Blk> sel;                        // two or more selected blocks (else empty)
    std::vector<Blk> bandBase;                   // (the selection before a Ctrl + click)
    std::vector<int> selOrder;                   // the order list the selection belongs to
    juce::Point<int> bandTo; bool wasIn = false;
    int selRow = 0, undoSerial = 0;              // the row that was clicked last
    DropAt fileAt;                               // a file that is dragged over the lanes
    std::vector<UndoStep> undoStack, redoStack;
    int selSlot = -1, selLane = -1;              // selLane -1 with a slot = the whole slot (picked on the ruler)
    int dragKind = 0;                            // 1 = a block, 2 = a slot on the ruler, 3 = the repeat handle, 4 = the right edge of a slot on the ruler (its length)
    bool dragging = false, dragCopy = false;
    juce::Point<int> dragStart;
    int dragFromSlot = 0, dragFromLane = 0, dropSlot = 0, dropLane = 0, dragRows = 0;

    //==========================================================================
    // Automation in the lanes (the Automation button in the top-left corner). Every lane shows the curve of one setting of its track:
    // the one chosen for that track in the pattern editor's automation mode, or the volume when nothing was chosen yet.
    //  - click on empty space: a new point (and drag it straight away)       - drag a point: move it inside its slot
    //  - right-click or double-click a point: remove it                       - the name under the track name: choose the setting
    void autoTarget (int lead, int& laneTrack, int& param) const
    {
        param = grid.automationParam (lead); laneTrack = grid.automationLaneTrack (lead);
        if (param < 0) { param = 0; laneTrack = lead; }   // volume
    }

    AutoLane* findAuto (Pattern& p, int laneTrack, int param, bool create)
    {
        for (auto& l : p.lanes) if (l.track == laneTrack && l.param == param) return &l;
        if (! create) return nullptr;
        p.lanes.push_back ({ laneTrack, param, {} });
        return &p.lanes.back();
    }

    float autoY (int laneY, float v) const { return (float) laneY + 5.0f + (1.0f - juce::jlimit (0.0f, 1.0f, v)) * (float) (laneH - 10); }
    float autoX (const juce::Rectangle<int>& area, int slot, float row) const { return (float) area.getX() + ((float) slotX[(size_t) slot] + row) * pxPerRow - (float) scrollX; }

    void drawAutomation (juce::Graphics& g, const Theme& th, int li, int y, const juce::Rectangle<int>& area)
    {
        int lt, prm; autoTarget (leaders[(size_t) li], lt, prm);
        const auto col = th.cFx.interpolatedWith (th.accent2, 0.5f);
        for (size_t si = 0; si < slotX.size(); ++si)
        {
            const float x0 = autoX (area, (int) si, 0.0f), x1 = autoX (area, (int) si, (float) slotRows[si]);
            if (x1 < (float) area.getX() || x0 > (float) area.getRight()) continue;
            const int pi = song.order[si];
            if (pi < 0 || pi >= (int) song.patterns.size()) continue;
            auto* lane = findAuto (song.patterns[(size_t) pi], lt, prm, false);
            if (lane == nullptr || lane->points.empty()) continue;
            const auto& pts = lane->points;
            juce::Path path;
            path.startNewSubPath (x0, autoY (y, pts.front().value));           // flat before the first point
            for (size_t k = 0; k < pts.size(); ++k)
            {
                if (k > 0)
                    for (int s = 1; s <= 12; ++s)   // the curve between two points
                    {
                        const float t = (float) s / 12.0f;
                        const auto& a = pts[k - 1];
                        path.lineTo (autoX (area, (int) si, a.row + (pts[k].row - a.row) * t), autoY (y, a.value + (pts[k].value - a.value) * autoCurveShape (t, a.curve)));
                    }
                else path.lineTo (autoX (area, (int) si, pts[k].row), autoY (y, pts[k].value));
            }
            path.lineTo (x1, autoY (y, pts.back().value));                    // and flat after the last
            g.setColour (col);
            g.strokePath (path, juce::PathStrokeType (1.8f));
            for (size_t k = 0; k < pts.size(); ++k)
            {
                const float px = autoX (area, (int) si, pts[k].row), py = autoY (y, pts[k].value);
                const bool hot = autoDrag && autoSlot == (int) si && autoLane == li && autoPoint == (int) k;
                g.setColour (hot ? juce::Colours::white : col);
                g.fillEllipse (px - 3.5f, py - 3.5f, 7.0f, 7.0f);
                if (hot)
                {
                    g.setFont (uiFont (11.0f, true));
                    g.drawText (juce::String (juce::roundToInt (pts[k].value * 100.0f)) + " %", (int) px + 8, (int) py - 16, 60, 14, juce::Justification::centredLeft, false);
                }
            }
        }
    }

    void autoMouseDown (const juce::MouseEvent& e, int si, int li)
    {
        const auto area = lanesArea();
        const int y = area.getY() + li * laneH - scrollY, lead = leaders[(size_t) li];
        const int pi = song.order[(size_t) si];
        if (pi < 0 || pi >= (int) song.patterns.size()) return;
        int lt, prm; autoTarget (lead, lt, prm);
        auto& p = song.patterns[(size_t) pi];
        auto* lane = findAuto (p, lt, prm, false);
        int hit = -1;
        if (lane != nullptr)
            for (size_t k = 0; k < lane->points.size(); ++k)
                if (std::abs (autoX (area, si, lane->points[k].row) - (float) e.x) < 7.0f && std::abs (autoY (y, lane->points[k].value) - (float) e.y) < 7.0f) hit = (int) k;
        const bool remove = e.mods.isPopupMenu() || e.getNumberOfClicks() >= 2;
        if (hit < 0 && remove) return;
        pushUndo ({ pi });
        {
            const juce::ScopedLock sl (song.lock);
            if (hit >= 0 && remove) { lane->points.erase (lane->points.begin() + hit); autoDrag = false; }
            else
            {
                if (hit < 0)   // a new point where the mouse is
                {
                    lane = findAuto (p, lt, prm, true);
                    AutoPoint np;
                    np.row = juce::jlimit (0.0f, (float) p.numRows - 0.01f, ((float) (e.x - area.getX() + scrollX)) / pxPerRow - (float) slotX[(size_t) si]);
                    np.value = juce::jlimit (0.0f, 1.0f, 1.0f - ((float) e.y - (float) y - 5.0f) / (float) juce::jmax (1, laneH - 10));
                    hit = 0;
                    while (hit < (int) lane->points.size() && lane->points[(size_t) hit].row < np.row) ++hit;
                    lane->points.insert (lane->points.begin() + hit, np);
                }
                autoDrag = true; autoSlot = si; autoLane = li; autoPoint = hit;
            }
        }
        if (onAutoChanged) onAutoChanged();
        repaint();
    }

    void autoMouseDrag (const juce::MouseEvent& e)
    {
        const auto area = lanesArea();
        const int y = area.getY() + autoLane * laneH - scrollY;
        const int pi = song.order[(size_t) autoSlot];
        int lt, prm; autoTarget (leaders[(size_t) autoLane], lt, prm);
        {
            const juce::ScopedLock sl (song.lock);
            auto& p = song.patterns[(size_t) pi];
            auto* lane = findAuto (p, lt, prm, false);
            if (lane == nullptr || autoPoint < 0 || autoPoint >= (int) lane->points.size()) return;
            auto& pt = lane->points[(size_t) autoPoint];
            // a point stays between its neighbours and inside its slot
            const float lo = autoPoint > 0 ? lane->points[(size_t) autoPoint - 1].row + 0.01f : 0.0f;
            const float hi = autoPoint + 1 < (int) lane->points.size() ? lane->points[(size_t) autoPoint + 1].row - 0.01f : (float) p.numRows - 0.01f;
            float row = ((float) (e.x - area.getX() + scrollX)) / pxPerRow - (float) slotX[(size_t) autoSlot];
            if (! e.mods.isShiftDown()) row = std::round (row);   // snaps to rows; Shift = free
            pt.row = juce::jlimit (lo, juce::jmax (lo, hi), row);
            pt.value = juce::jlimit (0.0f, 1.0f, 1.0f - ((float) e.y - (float) y - 5.0f) / (float) juce::jmax (1, laneH - 10));
        }
        if (onAutoChanged) onAutoChanged();
        repaint();
    }

    juce::TextButton autoBtn { "Automation" };
    bool autoMode = false, autoDrag = false;
    int autoSlot = 0, autoLane = 0, autoPoint = -1;

    void setVol (int x)
    {
        const auto vr = volRect (volDragY);
        const float v = juce::jlimit (0.0f, 1.5f, 1.5f * (float) (x - vr.getX()) / (float) juce::jmax (1, vr.getWidth()));
        { const juce::ScopedLock sl (song.lock); song.tracks[volDrag].vol = v; }
        if (onMixChanged) onMixChanged();
        repaint();
    }

    // Which slot / row is at this x; then tells the owner.
    void jumpTo (int x, int lead, bool open)
    {
        const double row = ((double) (x - headW) + scrollX) / pxPerRow;
        for (size_t si = 0; si < slotX.size(); ++si)
            if (row >= slotX[si] && row < slotX[si] + slotRows[si])
            {
                selRow = juce::jlimit (0, slotRows[si] - 1, (int) (row - slotX[si]));
                if (onJump) onJump ((int) si, selRow, lead, open ? 2 : 0);
                repaint();
                return;
            }
    }

    // The play position in rows from the start of the song.
    double playRowAbs() const
    {
        int ord = grid.orderIndex; double row = grid.cursorRow;
        Engine::PlayPos pp;
        if (engine.isPlaying() && ! engine.isLive() && engine.readPlayPos (pp))
        {
            ord = pp.order;
            row = pp.row + pp.frac + (juce::Time::getMillisecondCounterHiRes() - pp.ms) / juce::jmax (1.0, pp.rowMs);
        }
        if (ord < 0 || ord >= (int) slotX.size()) return 0.0;
        return slotX[(size_t) ord] + juce::jlimit (0.0, (double) slotRows[(size_t) ord], row);
    }

    // The lanes (one per track, joined note columns belong to their track), where every slot starts, and the note range of every lane.
    // block: wait for the lock (after an edit or a refresh the picture must be the new one); otherwise the picture of the last time is kept
    // when the audio thread holds the lock for a block (paint)
    void rebuild (bool block = false)
    {
        const bool held = block ? (song.lock.enter(), true) : song.lock.tryEnter();
        struct Release { juce::CriticalSection& l; bool on; ~Release() { if (on) l.exit(); } } release { song.lock, held };
        if (! held && ! leaders.empty()) return;
        leaders.clear(); slotX.clear(); slotRows.clear();
        for (int t = 0; t < song.numTracks; ++t) if (song.leaderOf (t) == t) leaders.push_back (t);
        int x = 0;
        for (int pi : song.order)
        {
            const int rows = pi >= 0 && pi < (int) song.patterns.size() ? song.patterns[(size_t) pi].numRows : 64;
            slotX.push_back (x); slotRows.push_back (rows); x += rows;
        }
        totalRows = x;
        if (loopA >= 0 && loopB >= (int) slotX.size()) { loopA = loopB = -1; engine.loopFrom = -1; engine.loopTo = -1; }   // (the slots it was set on are gone)
        loNote.assign (leaders.size(), 127); hiNote.assign (leaders.size(), 0);
        for (size_t li = 0; li < leaders.size(); ++li)
        {
            const int lead = leaders[li], cols = song.columnsOf (lead);
            for (auto& p : song.patterns)
                for (int c = 0; c < cols && lead + c < song.numTracks; ++c)
                    for (int r = 0; r < p.numRows; ++r)
                    {
                        const int n = p.at (r, lead + c).note;
                        if (n >= 0) { loNote[li] = juce::jmin (loNote[li], n); hiNote[li] = juce::jmax (hiNote[li], n); }
                    }
            if (loNote[li] > hiNote[li]) { loNote[li] = 48; hiNote[li] = 72; }
            if (hiNote[li] - loNote[li] < 6) { const int mid = (hiNote[li] + loNote[li]) / 2; loNote[li] = mid - 3; hiNote[li] = mid + 3; }   // one-note lanes sit in the middle
        }
        updateBars();
    }

    void updateBars()
    {
        const auto area = lanesArea();
        const int totalW = (int) std::lround (totalRows * pxPerRow) + 40, totalH = (int) leaders.size() * laneH;
        scrollX = juce::jlimit (0, juce::jmax (0, totalW - area.getWidth()), scrollX);
        scrollY = juce::jlimit (0, juce::jmax (0, totalH - area.getHeight()), scrollY);
        hBar.setRangeLimits (0.0, juce::jmax (totalW, area.getWidth()), juce::dontSendNotification);
        hBar.setCurrentRange (scrollX, area.getWidth(), juce::dontSendNotification);
        vBar.setRangeLimits (0.0, juce::jmax (totalH, area.getHeight()), juce::dontSendNotification);
        vBar.setCurrentRange (scrollY, area.getHeight(), juce::dontSendNotification);
    }

    void scrollBarMoved (juce::ScrollBar* b, double start) override
    {
        if (b == &hBar) scrollX = (int) start; else scrollY = (int) start;
        repaint();
    }

    void timerCallback() override
    {
        if (! isShowing()) return;
        const bool playing = engine.isPlaying() && ! engine.isLive();
        if (playing && grid.follow)   // keep the play line in sight: page on when it leaves the right three quarters
        {
            const auto area = lanesArea();
            const int px = (int) (playRowAbs() * pxPerRow) - scrollX;
            if (px > area.getWidth() * 3 / 4 || px < 0) { scrollX = juce::jmax (0, (int) (playRowAbs() * pxPerRow) - area.getWidth() / 4); updateBars(); }
        }
        if (playing || ++idle >= 8) { idle = 0; repaint(); }
    }

    Song& song;
    Engine& engine;
    TrackerGrid& grid;
    juce::ScrollBar hBar { false }, vBar { true };
    juce::TextButton fitBtn { "Fit" };
    int loopA = -1, loopB = -1;   // the loop brace (order list positions)
    std::vector<int> leaders, slotX, slotRows, loNote, hiNote;
    int totalRows = 0, scrollX = 0, scrollY = 0, laneH = 64, idle = 0, volDrag = -1, volDragY = 0;
    float pxPerRow = 4.0f;
};
}
