#pragma once
#include "Look.h"
#include "TrackerGrid.h"
#include "InstrumentUi.h"
#include "PluginOverview.h"
#include <functional>

namespace tk
{
//==============================================================================
// Order list: one row per order slot -> "slot  pattern  name"
class OrderList : public juce::Component, private juce::ListBoxModel
{
public:
    enum Cmd { InsertSlot, NewPattern, DupPattern, DeleteSlot, PatPrev, PatNext };

    OrderList (Song& s, TrackerGrid& g) : song (s), grid (g)
    {
        list.setModel (this);
        list.setRowHeight (24);
        addAndMakeVisible (list);
        const char* labels[] = { "Ins", "New", "Dup", "Del", "P-", "P+" };
        for (int i = 0; i < 6; ++i)
        {
            auto& b = buttons[i];
            b.setButtonText (labels[i]);
            b.onClick = [this, i] { if (onCommand) onCommand ((Cmd) i); };
            addAndMakeVisible (b);
        }
        buttons[0].setTooltip ("Insert order slot (same pattern)");
        buttons[1].setTooltip ("New empty pattern in this slot");
        buttons[2].setTooltip ("Duplicate pattern into a new one");
        buttons[3].setTooltip ("Delete order slot");
        buttons[4].setTooltip ("Previous pattern number");
        buttons[5].setTooltip ("Next pattern number");
    }

    std::function<void (Cmd)> onCommand;
    std::function<void (int)> onSelect;
    std::function<void()> onRenamed;     // a pattern was renamed (double-click on its entry)

    void refresh()
    {
        updating = true;
        list.updateContent();
        list.selectRow (grid.orderIndex, false, true);
        updating = false;
        list.repaint();
    }

    void resized() override
    {
        auto r = getLocalBounds();
        const bool twoCols = r.getHeight() < 6 * 24; // short panel: lay the buttons out in two columns
        auto col = r.removeFromRight (twoCols ? 72 : 36);
        list.setBounds (r.reduced (0, 0));
        for (int i = 0; i < 6; ++i)
        {
            if (twoCols)
            {
                auto cell = juce::Rectangle<int> (col.getX() + (i % 2) * 36, col.getY() + (i / 2) * 24, 36, 24);
                buttons[i].setBounds (cell.reduced (2, 1));
            }
            else
                buttons[i].setBounds (col.removeFromTop (24).reduced (2, 1));
        }
    }

private:
    int getNumRows() override { return (int) song.order.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        const auto th = Config::get().theme();
        if (row >= (int) song.order.size()) return;
        if (selected) { if (th.studio) g.setGradientFill (accentGradient ({ 2.0f, 1.0f, (float) w - 4, (float) h - 2 }, th)); else g.setColour (th.accent.withAlpha (0.9f)); tk::sqFill (g, 2.0f, 1.0f, (float) w - 4, (float) h - 2, 6.0f); }
        g.setColour (selected ? th.accentText : th.text);
        g.setFont (monoFont (13.5f * topFontScale (*this)));
        const int pi = song.order[(size_t) row];
        const auto name = pi < (int) song.patterns.size() ? song.patterns[(size_t) pi].name : juce::String();
        g.drawText (idxText (row) + "  " + idxText (pi) + "  " + (name.isEmpty() ? "Pattern " + idxText (pi) : name), 4, 0, w - 4, h, juce::Justification::centredLeft, true);
    }

    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override
    {
        if (row < 0 || row >= (int) song.order.size()) return;
        const int pi = song.order[(size_t) row];
        if (pi < 0 || pi >= (int) song.patterns.size()) return;
        auto* aw = new juce::AlertWindow ("Rename pattern " + idxText (pi), "Name of the pattern (for example Verse, Chorus, Bridge). Leave empty for the default name.", juce::MessageBoxIconType::NoIcon);
        aw->addTextEditor ("name", song.patterns[(size_t) pi].name);
        aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, pi, aw, sp = juce::Component::SafePointer<OrderList> (this)] (int r)
        {
            if (r != 1 || sp == nullptr || pi >= (int) song.patterns.size()) return;
            { const juce::ScopedLock sl (song.lock); song.patterns[(size_t) pi].name = aw->getTextEditorContents ("name").trim(); }
            list.repaint();
            if (onRenamed) onRenamed();
        }), true);
    }

    void selectedRowsChanged (int row) override
    {
        if (updating || row < 0) return;
        if (onSelect) onSelect (row);
    }

    Song& song;
    TrackerGrid& grid;
    juce::ListBox list;
    juce::TextButton buttons[6];
    bool updating = false;
};

//==============================================================================
// Overview of all tracks for the current pattern (click to jump)
class TrackMap : public juce::Component, private juce::Timer
{
public:
    TrackMap (Song& s, TrackerGrid& g) : song (s), grid (g) { startTimerHz (30); }

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        g.setColour (th.patBg);
        tk::sqFill (g, getLocalBounds().toFloat(), 8.0f);
        auto* p = grid.pat();
        if (p == nullptr) return;
        const int cols = 21;
        const float cw = (float) getWidth() / cols;
        const int rows = (song.numTracks + cols - 1) / cols;
        const float ch = (float) getHeight() / juce::jmax (1, rows);
        g.setFont (10.0f * topFontScale (*this));
        for (int t = 0; t < song.numTracks; ++t)
        {
            const float x = (t % cols) * cw, y = (t / cols) * ch;
            const bool visible = t >= grid.firstVisibleTrack() && t < grid.firstVisibleTrack() + grid.visibleTrackCount();
            if (visible) { g.setColour (th.accent.withAlpha (0.35f)); g.fillRect (x, y, cw, ch); }
            // the track number: full-strength text, flipped to dark / light when the block colour (also the highlighted visible blocks) is too close
            const auto blockBg = visible ? th.patBg.interpolatedWith (th.accent, 0.35f) : th.patBg;
            g.setColour (contrastOn (th.patText.withAlpha (1.0f), blockBg));
            g.setFont (uiFont (10.5f * topFontScale (*this), true));
            g.drawText (juce::String (mixerNumberOf (song, t)), juce::Rectangle<float> (x, y, cw, 11), juce::Justification::centred);
            // activity ticks, rows run top to bottom
            g.setColour (th.accent.withAlpha (0.85f));
            const float gh = ch - 13;
            for (int r = 0; r < p->numRows; ++r)
            {
                const auto& c = p->at (r, t);
                if (c.note == kNone && c.note != kNoteOff) continue;
                const float yy = y + 12 + gh * r / (float) p->numRows;
                g.fillRect (x + 2, yy, c.note == kNoteOff ? 2.0f : cw - 4, 1.0f);
            }
            if (! song.tracks[t].joined) grid.paintScope (g, th, juce::Rectangle<float> (x, y + 11, cw, ch - 11).reduced (1.0f), t);
            const auto& lt = song.tracks[song.leaderOf (t)];
            if (lt.mute)
            {
                g.setColour (th.panel.withAlpha (0.7f));
                g.fillRect (x, y, cw, ch);
                g.setColour (th.danger);
                g.drawText ("M", juce::Rectangle<float> (x, y + ch * 0.4f, cw, 12), juce::Justification::centred);
            }
            else if (lt.solo)
            {
                g.setColour (th.accent2.withAlpha (0.25f));
                g.fillRect (x, y, cw, ch);
                g.setColour (th.accent2);
                g.drawText ("S", juce::Rectangle<float> (x, y + ch * 0.4f, cw, 12), juce::Justification::centred);
            }
            g.setColour (th.grid.brighter (th.dark ? 0.2f : 0.0f));
            g.drawRect (x, y, cw, ch, 1.0f);
            if (t == grid.cursorTrack)
            {
                g.setColour (th.accent2);
                tk::sqDraw (g, x + 1, y + 1, cw - 2, ch - 2, 3.0f, 1.6f);
            }
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int cols = 21;
        const float cw = (float) getWidth() / cols;
        const int rows = (song.numTracks + cols - 1) / cols;
        const float ch = (float) getHeight() / juce::jmax (1, rows);
        const int t = (int) (e.y / ch) * cols + (int) (e.x / cw);
        if (t >= 0 && t < song.numTracks)
        {
            grid.cursorTrack = t;
            grid.field = 0;
            // click cycles: mute -> solo -> normal
            auto& tr = song.tracks[song.leaderOf (t)];
            if (tr.mute) { tr.mute = false; tr.solo = true; }
            else if (tr.solo) tr.solo = false;
            else tr.mute = true;
            if (grid.onViewChanged) grid.onViewChanged();
            repaint();
        }
    }

private:
    void timerCallback() override { repaint(); }
    Song& song;
    TrackerGrid& grid;
};

// A stable colour for a co-op player's name (used for the instruments they added).
inline juce::Colour ownerColour (const juce::String& name)
{
    if (name.isEmpty()) return juce::Colour (0xff8a8f98);
    juce::uint64 h = (juce::uint64) name.hashCode64() * 0x9E3779B97F4A7C15ull;
    h ^= h >> 31; h *= 0xBF58476D1CE4E5B9ull; h ^= h >> 29;
    return juce::Colour::fromHSV ((float) ((h >> 16) % 360u) / 360.0f, 0.62f, 0.9f, 1.0f);
}

// The instruments as a wrapping grid: the wider the panel, the more columns (read top to bottom, then left to right).
class InstrumentGrid : public juce::Component, public juce::TooltipClient, private juce::Timer
{
public:
    explicit InstrumentGrid (Song& s) : song (s) { setWantsKeyboardFocus (true); startTimer (900); timerCallback(); }

    std::function<void (int)> onSelect, onOpen, onContext;
    std::function<bool (int)> isLoaded;
    std::function<bool()> onClicked;   // true = handled (focus given elsewhere)
    std::function<bool (const juce::KeyPress&)> onOtherKey;   // keys the list does not use (the piano keys play the instrument)
    int selected = 0;
    static constexpr int rowH = 19, minColW = 135;

    void setAvailWidth (int w) { availW = juce::jmax (80, w); relayout(); }
    int getColumns() const { return cols; }

    // With co-op owners present the list is grouped per player: a header (colour + name) followed by that player's instruments.
    // Without owners it is the plain list. items: instrument index, or -(owner + 1) for a header.
    void relayout()
    {
        const int n = (int) song.instruments.size();
        owners.clear(); items.clear(); pos.assign ((size_t) n, 0);
        timerCallback();   // the used / not used dots are right as soon as the list is rebuilt
        bool any = false;
        for (auto& in : song.instruments) if (in.owner.isNotEmpty()) any = true;
        if (! any) for (int i = 0; i < n; ++i) { items.push_back (i); pos[(size_t) i] = i; }
        else
        {
            for (auto& in : song.instruments) if (! owners.contains (in.owner)) owners.add (in.owner);
            for (int o = 0; o < owners.size(); ++o)
            {
                items.push_back (-(o + 1));
                for (int i = 0; i < n; ++i) if (song.instruments[(size_t) i].owner == owners[o]) { pos[(size_t) i] = (int) items.size(); items.push_back (i); }
            }
        }
        const int m = (int) items.size();
        cols = juce::jmax (1, availW / minColW);
        rows = juce::jmax (1, (m + cols - 1) / cols);
        setSize (availW, rows * rowH + 4);
        repaint();
    }

    juce::Rectangle<int> slotRect (int d) const
    {
        const int w = availW / cols;
        return { (d / rows) * w, (d % rows) * rowH + 2, w, rowH };
    }
    juce::Rectangle<int> cellRect (int inst) const { return slotRect (inst >= 0 && inst < (int) pos.size() ? pos[(size_t) inst] : 0); }

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        const int n = (int) song.instruments.size();
        for (int d = 0; d < (int) items.size(); ++d)
        {
            const int i = items[(size_t) d];
            if (i < 0)    // owner header: a coloured bar with the player's name and how many instruments they added
            {
                const auto& name = owners[-i - 1];
                int count = 0; for (auto& in : song.instruments) if (in.owner == name) ++count;
                const auto c = slotRect (d).reduced (1, 1);
                const auto col = ownerColour (name);
                g.setColour (col.withAlpha (0.22f)); tk::sqFill (g, c.toFloat(), 4.0f);
                g.setColour (col); g.fillRect (c.getX(), c.getBottom() - 2, c.getWidth(), 2);
                g.setColour (th.text);
                g.setFont (uiFont (11.0f * topFontScale (*this), true));
                g.drawText ((name.isEmpty() ? juce::String ("No owner") : name) + "  (" + juce::String (count) + ")", c.getX() + 6, c.getY(), c.getWidth() - 8, c.getHeight() - 2, juce::Justification::centredLeft, true);
                continue;
            }
            if (i >= n) continue;
            const auto cell = slotRect (d).reduced (1, 0);
            const bool sel = i == selected;
            if (sel) { if (th.studio) g.setGradientFill (accentGradient (cell.toFloat(), th)); else g.setColour (th.accent.withAlpha (0.9f)); tk::sqFill (g, cell.toFloat(), 6.0f); }
            const auto& in = song.instruments[(size_t) i];
            if (! owners.isEmpty()) { g.setColour (ownerColour (in.owner)); tk::sqFill (g, (float) cell.getX(), (float) cell.getY() + 2.0f, 3.0f, (float) cell.getHeight() - 4.0f, 1.5f); }
            const bool plug = in.type == Instrument::Plugin, hwi = in.type == Instrument::Hardware;
            const bool missing = plug && isLoaded && ! isLoaded (i);
            const auto ink = missing ? th.danger : (sel ? th.accentText : th.text);
            const auto iconCol = missing ? th.danger : (sel ? th.accentText : (plug || hwi ? th.accent : in.type == Instrument::Sampler ? th.accent2 : th.textDim));
            drawInstrumentIcon (g, (int) in.type, juce::Rectangle<float> ((float) cell.getX() + 6.0f, (float) cell.getCentreY() - 5.0f, 13.0f, 10.0f), iconCol);

            const int tagW = (plug || hwi ? 34 : 0) + 14;   // (the used / not used dot sits left of the format tag)
            {
                const bool used = i < (int) usedIn.size() && ! usedIn[(size_t) i].empty();
                const auto dr = dotRect (cell, i).toFloat();
                g.setColour (used ? juce::Colour (0xff3ddc84) : (sel ? th.accentText.withAlpha (0.45f) : th.textDim.withAlpha (0.45f)));
                g.fillEllipse (dr);
                if (used && sel) { g.setColour (th.accentText.withAlpha (0.9f)); g.drawEllipse (dr.expanded (0.5f), 1.0f); }   // stays visible on the selection colour
            }
            g.setColour (ink);
            g.setFont (monoFont (11.5f * topFontScale (*this)));
            g.drawText (juce::String (i).paddedLeft ('0', 2) + "  " + in.name, cell.getX() + 24, cell.getY(), cell.getWidth() - 26 - tagW, cell.getHeight(), juce::Justification::centredLeft, true);
            if (plug)
            {
                g.setFont (uiFont (9.5f * topFontScale (*this), true));
                g.setColour (missing ? th.danger : sel ? th.accentText.withAlpha (0.85f) : th.accent2);
                g.drawText (missing ? juce::String ("N/A") : pluginFormatName (in.plugin), cell.getRight() - 34 - 2, cell.getY(), 34, cell.getHeight(), juce::Justification::centredRight, true);
            }
            else if (hwi)
            {
                g.setFont (uiFont (9.5f * topFontScale (*this), true));
                g.setColour (sel ? th.accentText.withAlpha (0.85f) : th.accent2);
                g.drawText ("MIDI", cell.getRight() - 34 - 2, cell.getY(), 34, cell.getHeight(), juce::Justification::centredRight, true);
            }
        }
    }

    //==========================================================================
    // Used / not used: a small dot at the right of every instrument. Green = at least one note in the song plays it, grey = none.
    // Hovering the dot tells which tracks. Worked out again about once a second (and only repainted when it changed).
    juce::String getTooltip() override
    {
        const auto p = getMouseXYRelative();
        const int i = indexAt (p);
        if (i < 0 || i >= (int) usedIn.size() || ! dotRect (cellRect (i).reduced (1, 0), i).expanded (5).contains (p)) return {};
        const auto& tr = usedIn[(size_t) i];
        if (tr.empty()) return "Not used: no note in the song plays this instrument";
        juce::StringArray names;
        for (size_t k = 0; k < tr.size() && k < 12; ++k)
        {
            const auto& nm = song.tracks[tr[k]].name;
            names.add (juce::String (tr[k]).paddedLeft ('0', 2) + (nm.isNotEmpty() ? " " + nm : juce::String()));
        }
        return "Used in " + juce::String ((int) tr.size()) + (tr.size() == 1 ? " track: " : " tracks: ") + names.joinIntoString (", ")
               + (tr.size() > 12 ? " and " + juce::String ((int) tr.size() - 12) + " more" : juce::String());
    }

    juce::Rectangle<int> dotRect (juce::Rectangle<int> cell, int inst) const
    {
        const bool plug = inst >= 0 && inst < (int) song.instruments.size() && (song.instruments[(size_t) inst].type == Instrument::Plugin || song.instruments[(size_t) inst].type == Instrument::Hardware);
        return { cell.getRight() - (plug ? 34 : 0) - 13, cell.getCentreY() - 3, 7, 7 };
    }

    void timerCallback() override
    {
        std::vector<std::vector<int>> now;
        if (! computeInstrumentUse (song, now)) return;
        if (now != usedIn) { usedIn = std::move (now); repaint(); }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = indexAt (e.getPosition());
        if (onClicked && onClicked()) {}           // the keyboard goes back to the pattern editor (Tab, arrows, piano keys work as there)
        else grabKeyboardFocus();
        if (i < 0) return;
        choose (i);
        if (e.mods.isPopupMenu() && onContext) onContext (i);
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override { const int i = indexAt (e.getPosition()); if (i >= 0 && onOpen) onOpen (i); }

    bool keyPressed (const juce::KeyPress& k) override
    {
        const int n = (int) song.instruments.size();
        if (n == 0) return false;
        const int m = (int) items.size();
        int d = selected >= 0 && selected < (int) pos.size() ? pos[(size_t) selected] : 0, step = 0;
        if (k == juce::KeyPress::downKey) step = 1;
        else if (k == juce::KeyPress::upKey) step = -1;
        else if (k == juce::KeyPress::rightKey) step = rows;
        else if (k == juce::KeyPress::leftKey) step = -rows;
        else if (k == juce::KeyPress::returnKey) { if (onOpen) onOpen (selected); return true; }
        else return onOtherKey && onOtherKey (k);
        const int dir = step > 0 ? 1 : -1;
        int t = d + step;
        if (t < 0 || t >= m) return true;
        while (t >= 0 && t < m && items[(size_t) t] < 0) t += dir;           // headers cannot be selected
        if (t < 0 || t >= m) return true;
        choose (items[(size_t) t]);
        return true;
    }

    // Selects an instrument and scrolls it into view
    void choose (int i)
    {
        selected = i;
        if (auto* vp = findParentComponentOfClass<juce::Viewport>())
        {
            const auto r = cellRect (i);
            const int top = vp->getViewPositionY(), h = vp->getMaximumVisibleHeight();
            if (r.getY() < top) vp->setViewPosition (vp->getViewPositionX(), r.getY() - 2);
            else if (r.getBottom() > top + h) vp->setViewPosition (vp->getViewPositionX(), r.getBottom() - h + 2);
        }
        repaint();
        if (onSelect) onSelect (i);
    }

private:
    int indexAt (juce::Point<int> p) const
    {
        const int w = availW / cols;
        const int c = p.x / juce::jmax (1, w), r = (p.y - 2) / rowH;
        if (c >= cols || r < 0 || r >= rows) return -1;
        const int d = c * rows + r;
        return d < (int) items.size() && items[(size_t) d] >= 0 ? items[(size_t) d] : -1;
    }

    Song& song;
    int availW = 200, cols = 1, rows = 1;
    std::vector<int> items, pos;
    std::vector<std::vector<int>> usedIn;   // per instrument: the tracks whose notes play it (empty = not used)
    juce::StringArray owners;
};

class InstrumentList : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    // Drag & drop of audio files from the file manager
    static bool isAudioFile (const juce::String& p) { return juce::File (p).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3"); }
    bool isInterestedInFileDrag (const juce::StringArray& files) override { for (auto& f : files) if (isAudioFile (f)) return true; return false; }
    void fileDragEnter (const juce::StringArray&, int, int) override { dropHover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dropHover = false; repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override
    {
        dropHover = false; repaint();
        for (auto& f : files) if (isAudioFile (f) && onDropFile) onDropFile (juce::File (f));
    }
    void paintOverChildren (juce::Graphics& g) override
    {
        if (! dropHover) return;
        g.setColour (juce::Colours::white.withAlpha (0.07f)); g.fillRect (getLocalBounds());
        g.setColour (juce::Colour (0xff7c6cff)); g.drawRect (getLocalBounds(), 2);
    }
    std::function<void (const juce::File&)> onDropFile;
    bool dropHover = false;

    InstrumentList (Song& s) : song (s), gridComp (s)
    {
        vp.setViewedComponent (&gridComp, false);
        vp.setScrollBarsShown (true, false);
        addAndMakeVisible (vp);
        numLabel.setText ("#", juce::dontSendNotification);
        addAndMakeVisible (numLabel);
        numEdit.setReadOnly (true);
        addAndMakeVisible (numEdit);
        nameEdit.onTextChange = [this]
        {
            { const juce::ScopedLock sl (song.lock); if (selected < (int) song.instruments.size()) song.instruments[(size_t) selected].name = nameEdit.getText(); }
            gridComp.repaint();
        };
        addAndMakeVisible (nameEdit);
        newBtn.setButtonText ("New synth");
        loadBtn.setButtonText ("Sample...");
        pluginBtn.setButtonText ("Plug-in...");
        pluginBtn.setTooltip ("New plug-in instrument");
        pluginBtn.onClick = [this] { if (onPlugin) onPlugin(); };
        addAndMakeVisible (pluginBtn);
        recordBtn.setButtonText ("Record");
        recordBtn.setTooltip ("Record audio from a microphone / line input into a new instrument");
        recordBtn.onClick = [this] { if (onRecord) onRecord(); };
        addAndMakeVisible (recordBtn);
        removeBtn.setButtonText ("Remove");
        removeBtn.setTooltip ("Remove the selected instrument (its notes lose the instrument, later instruments move up one number)");
        removeBtn.onClick = [this] { if (onRemove) onRemove (selected); };
        addAndMakeVisible (removeBtn);
        newBtn.onClick = [this] { if (onNew) onNew(); };
        loadBtn.onClick = [this] { if (onLoad) onLoad(); };
        addAndMakeVisible (newBtn);
        addAndMakeVisible (loadBtn);
        editBtn.setButtonText ("Edit...");
        editBtn.setTooltip ("Edit the synth / sample, or open the plug-in window");
        editBtn.onClick = [this] { if (onOpen) onOpen (selected); };
        pluginsBtn.setButtonText ("VST");
        pluginsBtn.setTooltip ("Show every plug-in of the song (VST and VSTi) with its preset and the track it is on. Click again to go back to the instrument list.");
        pluginsBtn.setClickingTogglesState (true);
        pluginsBtn.setWantsKeyboardFocus (false);
        pluginsBtn.onClick = [this] { setPluginList (pluginsBtn.getToggleState()); };
        addAndMakeVisible (pluginsBtn);
        overview.fetch = [this] { return fetchPlugins ? fetchPlugins() : std::vector<PluginRow>(); };
        overview.onOpen = [this] (const PluginRow& r) { if (onShowPlugin) onShowPlugin (r); };
        overview.onSelect = [this] (const PluginRow& r) { if (r.instrument && onSelect) { selected = r.inst; onSelect (r.inst); } };
        overview.onGoTo = [this] (const PluginRow& r) { if (onGoToTrack) onGoToTrack (r.firstTrack); };
        addChildComponent (overview);
        summaryLbl.setFont (uiFont (12.0f));
        summaryLbl.setMinimumHorizontalScale (1.0f);
        addChildComponent (summaryLbl);
        replaceBtn.setButtonText ("Replace...");
        replaceBtn.setTooltip ("Replace the sample or plug-in of this instrument (notes keep playing it)");
        replaceBtn.onClick = [this] { if (onReplace) onReplace (selected); };
        addAndMakeVisible (editBtn);
        addAndMakeVisible (replaceBtn);
        gridComp.onSelect = [this] (int row)
        {
            selected = row;
            numEdit.setText (juce::String (row).paddedLeft ('0', 2), false);
            if (row < (int) song.instruments.size()) nameEdit.setText (song.instruments[(size_t) row].name, false);
            if (onSelect) onSelect (row);
        };
        gridComp.onOpen = [this] (int row) { if (onOpen) onOpen (row); };
        gridComp.onClicked = [this] { if (onClicked && onClicked()) return true; gridComp.grabKeyboardFocus(); return true; };
        gridComp.onOtherKey = [this] (const juce::KeyPress& k) { return onOtherKey && onOtherKey (k); };
        gridComp.onContext = [this] (int row) { if (onContext) onContext (row); };
        gridComp.isLoaded = [this] (int row) { return isLoaded ? isLoaded (row) : true; };
    }

    std::function<void (int)> onSelect;
    std::function<void()> onNew, onLoad, onPlugin, onRecord;
    std::function<void (int)> onRemove;
    std::function<void (int)> onOpen, onContext, onReplace;
    std::function<bool (const juce::KeyPress&)> onOtherKey;
    std::function<bool()> onClicked;   // true = handled (focus given elsewhere)
    std::function<bool (int)> isLoaded; // is the plug-in of this instrument loaded?
    std::function<std::vector<PluginRow>()> fetchPlugins;   // the plug-in list of the song (the main window knows the engine)
    std::function<void (const PluginRow&)> onShowPlugin;    // double-click in the plug-in list: open the plug-in window
    std::function<void (int)> onGoToTrack;                  // "Go to track" of the plug-in list

    int getSelected() const { return selected; }
    int captionW = 120;   // width reserved at the left of the top row for the card caption (set by the main window)

    // The plug-in list (every VST / VSTi of the song, its preset and its track) instead of the instruments
    bool isPluginList() const { return pluginMode; }
    void setPluginList (bool on)
    {
        pluginMode = on;
        pluginsBtn.setToggleState (on, juce::dontSendNotification);
        for (auto* c : std::initializer_list<juce::Component*> { &vp, &numLabel, &numEdit, &nameEdit, &newBtn, &loadBtn, &pluginBtn, &recordBtn, &removeBtn, &editBtn, &replaceBtn })
            c->setVisible (! on);
        overview.setVisible (on);
        summaryLbl.setVisible (on);
        if (on) refreshPlugins();
        resized();
        repaint();
    }
    void refreshPlugins()
    {
        if (! pluginMode) return;
        overview.refresh();
        summaryLbl.setText (overview.summary(), juce::dontSendNotification);
    }
    const PluginOverview& getOverview() const { return overview; }
    void clickPluginButton() { pluginsBtn.triggerClick(); }   // (dev tests: the same as a click on the "VST" button)

    void refresh (int sel)
    {
        selected = juce::jlimit (0, juce::jmax (0, (int) song.instruments.size() - 1), sel);
        gridComp.selected = selected;
        gridComp.relayout();
        numEdit.setText (juce::String (selected).paddedLeft ('0', 2), false);
        nameEdit.setText (selected < (int) song.instruments.size() ? song.instruments[(size_t) selected].name : "", false);
        // keep the selection in view without stealing the scroll position otherwise
        if (selected < (int) song.instruments.size())
        {
            const auto r = gridComp.cellRect (selected);
            const int top = vp.getViewPositionY(), h = vp.getMaximumVisibleHeight();
            if (r.getY() < top) vp.setViewPosition (vp.getViewPositionX(), r.getY() - 2);
            else if (r.getBottom() > top + h) vp.setViewPosition (vp.getViewPositionX(), r.getBottom() - h + 2);
        }
        gridComp.repaint();
    }

    void resized() override
    {
        // Top row: next to the card's "INSTRUMENTS" caption (captionW leaves room for it): number, name, Edit..., Replace...
        // Below Replace a column of buttons (New synth / Sample / Plug-in) of the same size; the rest is the list.
        auto r = getLocalBounds();
        auto top = r.removeFromTop (24);
        top.removeFromLeft (captionW);
        pluginsBtn.setBounds (top.removeFromLeft (38).reduced (0, 1));      // toggles the plug-in list
        top.removeFromLeft (4);
        if (pluginMode)
        {
            summaryLbl.setBounds (top);
            overview.setBounds (r.reduced (0, 2));
            return;
        }
        numLabel.setBounds (top.removeFromLeft (20));
        numEdit.setBounds (top.removeFromLeft (30));
        top.removeFromLeft (6);
        replaceBtn.setBounds (top.removeFromRight (74).reduced (2, 0));
        editBtn.setBounds (top.removeFromRight (54).reduced (2, 0));
        nameEdit.setBounds (top);
        // New synth / Sample / Plug-in: a column under Replace..., the same size as that button; the list takes the space to the left
        auto col = r.removeFromRight (74);
        col.removeFromTop (2);
        for (auto* b : { &newBtn, &loadBtn, &pluginBtn, &recordBtn, &removeBtn })
        {
            b->setBounds (col.removeFromTop (24).reduced (2, 0));
            col.removeFromTop (2);
        }
        vp.setBounds (r.reduced (0, 2));
        gridComp.setAvailWidth (vp.getWidth() - vp.getScrollBarThickness());
    }

private:
    Song& song;
    InstrumentGrid gridComp;
    juce::Viewport vp;
    juce::Label numLabel;
    juce::TextEditor numEdit, nameEdit;
    juce::TextButton newBtn, loadBtn, pluginBtn, recordBtn, removeBtn, editBtn, replaceBtn, pluginsBtn;
    PluginOverview overview;
    juce::Label summaryLbl;
    bool pluginMode = false;
    int selected = 0;
};

//==============================================================================
// Song title + BPM / LPB / Ticks / Patt / Lng / Tracks spinners
class InfoPanel : public juce::Component
{
public:
    InfoPanel (Song& s, TrackerGrid& g) : song (s), grid (g)
    {
        titleEdit.setFont (uiFont (17.0f, true));
        titleEdit.onTextChange = [this] { const juce::ScopedLock sl (song.lock); song.title = titleEdit.getText(); if (onTitle) onTitle(); };
        addAndMakeVisible (titleEdit);
        titleEdit.setTitle ("Song title");
        hqBtn.setClickingTogglesState (true);
        hqBtn.setTooltip ("HQ sound for this song: samples play in stereo and stay clean at every pitch, drives and Distort do not alias, the Reverb is denser, effects that look ahead are lined up and a limiter "
                          "guards the output. Off in songs made before 0.3.264, so they sound as they did. New songs have it on.");
        hqBtn.onClick = [this] { setHq (hqBtn.getToggleState()); };
        meterBtn.setTooltip ("Time signature: how many beats a bar has. The grids, the metronome, the Session view and plug-ins follow it. A quarter note is LPB rows long.");
        meterBtn.setTitle ("Time signature");
        meterBtn.onClick = [this] { meterMenu(); };
        for (auto* b : { &hqBtn, &meterBtn }) { b->setWantsKeyboardFocus (false); addAndMakeVisible (*b); }

        setup (bpm, bpmL, "BPM", 32, 480, 1);
        setup (lpb, lpbL, "LPB", 1, 32, 1);
        setup (ticks, ticksL, "Ticks", 1, 32, 1);
        setup (patt, pattL, "Patt", 0, 255, 1);
        setup (lng, lngL, "Lng", 1, 512, 1);
        setup (tracks, tracksL, "Tracks", 1, kMaxTracks, 1);

        bpm.onValueChange = [this] { const juce::ScopedLock sl (song.lock); song.bpm = (float) bpm.getValue(); };
        lpb.onValueChange = [this] { const juce::ScopedLock sl (song.lock); song.lpb = (int) lpb.getValue(); };
        ticks.onValueChange = [this] { const juce::ScopedLock sl (song.lock); song.ticks = (int) ticks.getValue(); };
        patt.onValueChange = [this]
        {
            {
                const juce::ScopedLock sl (song.lock);
                const int v = (int) patt.getValue();
                while ((int) song.patterns.size() <= v) song.patterns.emplace_back (64);
                song.order[(size_t) grid.orderIndex] = v;
            }
            if (onStructure) onStructure();
        };
        lng.onValueChange = [this]
        {
            if (auto* p = grid.pat())
            {
                { const juce::ScopedLock sl (song.lock); p->resize ((int) lng.getValue()); }
                grid.cursorRow = juce::jmin (grid.cursorRow, p->numRows - 1);
            }
            if (onStructure) onStructure();
        };
        tracks.onValueChange = [this]
        {
            if (onTrackCount) onTrackCount ((int) tracks.getValue());
            else { const juce::ScopedLock sl (song.lock); song.numTracks = (int) tracks.getValue(); }
            grid.cursorTrack = juce::jmin (grid.cursorTrack, song.numTracks - 1);
            if (onStructure) onStructure();
        };
    }

    std::function<void()> onStructure, onTitle; std::function<void (int)> onTrackCount;

    void setHq (bool on)
    {
        { const juce::ScopedLock sl (song.lock); song.hqSound = on; }
        hqBtn.setToggleState (on, juce::dontSendNotification);
    }
    void setMeter (int num, int den)
    {
        { const juce::ScopedLock sl (song.lock); song.sigNum = juce::jlimit (1, 32, num); song.sigDen = den; }
        meterBtn.setButtonText (juce::String (song.sigNum) + "/" + juce::String (song.sigDen));
        if (onStructure) onStructure();
    }

    void refresh()
    {
        hqBtn.setToggleState (song.hqSound, juce::dontSendNotification);
        meterBtn.setButtonText (juce::String (song.sigNum) + "/" + juce::String (song.sigDen));
        titleEdit.setText (song.title, false);
        bpm.setValue (song.bpm, juce::dontSendNotification);
        lpb.setValue (song.lpb, juce::dontSendNotification);
        ticks.setValue (song.ticks, juce::dontSendNotification);
        tracks.setValue (song.numTracks, juce::dontSendNotification);
        if (! song.order.empty())
            patt.setValue (song.order[(size_t) juce::jlimit (0, (int) song.order.size() - 1, grid.orderIndex)], juce::dontSendNotification);
        if (auto* p = grid.pat()) lng.setValue (p->numRows, juce::dontSendNotification);
    }

    // While a tempo lane or a modulation route on the master moves the tempo (0.3.183), the label beside the BPM box shows the tempo as it plays
    // (the box keeps the song's own tempo, the middle of the tempo lane). `t` <= 0: not playing.
    void showLiveTempo (double t)
    {
        const bool moved = t > 0.0 && std::abs (t - (double) song.bpm) > 0.05;
        const auto text = moved ? juce::String (t, t < 100.0 ? 1 : 0) : juce::String ("BPM");
        if (bpmL.getText() == text) return;
        bpmL.setText (text, juce::dontSendNotification);
        if (moved) bpmL.setColour (juce::Label::textColourId, Config::get().theme().accent);
        else bpmL.removeColour (juce::Label::textColourId);   // (back to the look and feel's colour)
        bpmL.setTooltip (moved ? "The tempo as it plays now: a tempo lane or modulation on the master moves it. The box is the song's own tempo." : juce::String());
    }
    juce::String liveTempoText() const { return bpmL.getText(); }   // (tests)

    void resized() override
    {
        auto r = getLocalBounds();
        auto head = r.removeFromTop (28).reduced (0, 1);
        meterBtn.setBounds (head.removeFromRight (46)); head.removeFromRight (4);
        hqBtn.setBounds (head.removeFromRight (36)); head.removeFromRight (4);
        titleEdit.setBounds (head);
        r.removeFromTop (4);
        auto row1 = r.removeFromTop (24);
        auto row2 = r.removeFromTop (24);
        const int cw = juce::jmin (160, row1.getWidth() / 3);
        place (row1, bpmL, bpm, cw); place (row1, lpbL, lpb, cw); place (row1, ticksL, ticks, cw);
        place (row2, pattL, patt, cw); place (row2, lngL, lng, cw); place (row2, tracksL, tracks, cw);
    }

private:
    void setup (juce::Slider& s, juce::Label& l, const char* name, double lo, double hi, double step)
    {
        s.setSliderStyle (juce::Slider::IncDecButtons);
        s.setRange (lo, hi, step);
        s.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 46, 20);
        s.setIncDecButtonsMode (juce::Slider::incDecButtonsNotDraggable);
        l.setText (name, juce::dontSendNotification);
        l.setMinimumHorizontalScale (0.8f); l.setBorderSize ({ 1, 1, 1, 2 });
        s.setTitle (juce::String (name) == "Lng" ? "Pattern length" : juce::String (name) == "Patt" ? "Pattern number" : juce::String (name) == "LPB" ? "Lines per beat" : name);
        addAndMakeVisible (s);
        addAndMakeVisible (l);
    }
    void meterMenu()
    {
        static const int list[][2] = { { 4, 4 }, { 3, 4 }, { 2, 4 }, { 5, 4 }, { 6, 4 }, { 7, 4 }, { 6, 8 }, { 12, 8 }, { 5, 8 }, { 7, 8 }, { 9, 8 }, { 11, 8 }, { 13, 8 }, { 7, 16 }, { 15, 16 } };
        juce::PopupMenu m;
        int i = 1;
        for (const auto& s : list)
        {
            const double rows = (double) song.lpb * 4.0 * s[0] / s[1];
            m.addItem (i++, juce::String (s[0]) + "/" + juce::String (s[1]) + "   (" + juce::String (juce::roundToInt (rows)) + " rows a bar)", std::abs (rows - std::round (rows)) < 0.001, song.sigNum == s[0] && song.sigDen == s[1]);
        }
        m.addSeparator(); m.addItem (100, "Other...");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (meterBtn), [safe = juce::Component::SafePointer<InfoPanel> (this)] (int id)
        {
            if (safe == nullptr || id == 0) return;
            if (id < 100) { safe->setMeter (list[id - 1][0], list[id - 1][1]); return; }
            auto* w = new juce::AlertWindow ("Time signature", "Beats in a bar / the note a beat is (1, 2, 4, 8 or 16), for example 10/8:", juce::MessageBoxIconType::QuestionIcon, safe.getComponent());
            w->addTextEditor ("m", safe->meterBtn.getButtonText());
            w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int ok)
            {
                if (safe == nullptr || ok == 0) return;
                const auto t = w->getTextEditorContents ("m");
                const int num = t.upToFirstOccurrenceOf ("/", false, false).getIntValue(), den = t.fromFirstOccurrenceOf ("/", false, false).getIntValue();
                if (num >= 1 && num <= 32 && (den == 1 || den == 2 || den == 4 || den == 8 || den == 16)) safe->setMeter (num, den);
            }), true);
        });
    }
    static void place (juce::Rectangle<int>& row, juce::Label& l, juce::Slider& s, int w)
    {
        auto c = row.removeFromLeft (w);
        l.setBounds (c.removeFromLeft (juce::jlimit (34, 48, c.getWidth() - 84)));   // (narrow: the number and the buttons keep their room)
        s.setTextBoxStyle (juce::Slider::TextBoxLeft, false, juce::jlimit (30, 46, c.getWidth() - 46), 20);
        s.setBounds (c.reduced (0, 1));
    }

    Song& song;
    TrackerGrid& grid;
    juce::TextEditor titleEdit;
    juce::TextButton hqBtn { "HQ" }, meterBtn { "4/4" };
    juce::Slider bpm, lpb, ticks, patt, lng, tracks;
    juce::Label bpmL, lpbL, ticksL, pattL, lngL, tracksL;
};
} // namespace tk
