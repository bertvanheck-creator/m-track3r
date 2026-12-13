#pragma once
#include "Look.h"
#include "InstrumentUi.h"
#include "Engine.h"
#include "FxUi.h"
#include <algorithm>
#include <functional>

namespace tk
{
//==============================================================================
// Every hosted plug-in of the song in one list (like the plug-in list of MadTracker): the VSTi of the instruments and the VST effects of the
// tracks, the master and the FX racks, with the preset it runs, its channels and where it sits. Shown instead of the instrument list
// (button "VST" in the instrument card).
struct PluginRow
{
    juce::String name;          // the plug-in
    juce::String type;          // "Instrument (VST2)" / "Effect (VST3)"
    juce::String preset;        // the program the plug-in runs now; "not installed here" / "loading..." when it is not loaded
    juce::String io;            // "0/2" = inputs / outputs
    juce::String where;         // instrument: "05 Lead" - effect: "Fx 2" (and "bypassed")
    juce::String tracks;        // instrument: the tracks that play it - effect: the track / Master / FX rack it sits on
    bool instrument = false, loaded = false, bypass = false;
    int inst = -1;              // instrument rows: its number
    int track = -2;             // effect rows: the track (-1 = master, a rack address for an FX rack)
    int slot = -1;              // effect rows: the effect slot
    int firstTrack = -1;        // the first normal track this plug-in is on (to jump to it), -1 = none
};

// "10 d1" / "Track 10": the track as the track list shows it
inline juce::String trackLabel (const Song& s, int t)
{
    if (t < 0 || t >= kMaxTracks) return trackName (juce::jmax (0, t));
    const auto& nm = s.tracks[t].name;
    return nm.isNotEmpty() && nm != trackName (t) ? idxText (t) + " " + nm : trackName (t);   // (a track that still has its standard name: just "Track 01")
}

// The program name a plug-in runs ("-" when it has none)
inline juce::String pluginPresetText (juce::AudioPluginInstance* p)
{
    if (p == nullptr) return {};
    auto n = p->getProgramName (p->getCurrentProgram()).trim();
    return n.isEmpty() ? juce::String ("-") : n;
}

// Reads the song (and the loaded plug-in instances of the engine, when there is one) into rows: first the instruments, then the effects of the
// master and the tracks, then the FX racks. `loading` = plug-ins are still being loaded (a missing one is then "loading..." and not an error).
inline std::vector<PluginRow> collectPluginRows (Song& song, const Engine* engine, bool loading)
{
    std::vector<PluginRow> rows;
    std::vector<std::vector<int>> use;
    computeInstrumentUse (song, use);

    auto fill = [&] (PluginRow& r, const PluginRef& ref, juce::AudioPluginInstance* p)
    {
        r.name = ref.name.isNotEmpty() ? ref.name : "(plug-in)";
        r.type = juce::String (r.instrument ? "Instrument" : "Effect") + " (" + pluginFormatName (ref) + ")";
        r.loaded = p != nullptr;
        if (p != nullptr)
        {
            r.preset = pluginPresetText (p);
            r.io = juce::String (p->getTotalNumInputChannels()) + "/" + juce::String (p->getTotalNumOutputChannels());
        }
        else
        {
            r.preset = loading ? "loading..." : "not installed here";
            r.io = "-";
        }
    };

    for (int i = 0; i < (int) song.instruments.size(); ++i)
    {
        const auto& in = song.instruments[(size_t) i];
        if (in.type != Instrument::Plugin) continue;
        PluginRow r;
        r.instrument = true; r.inst = i;
        fill (r, in.plugin, engine != nullptr ? engine->getInstrumentPlugin (i) : nullptr);
        r.where = idxText (i) + " " + in.name;
        juce::StringArray names;
        if (i < (int) use.size())
            for (int t : use[(size_t) i])
            {
                if (r.firstTrack < 0) r.firstTrack = t;
                names.add (trackLabel (song, t));
            }
        r.tracks = names.isEmpty() ? juce::String ("not used") : names.joinIntoString (", ");
        rows.push_back (std::move (r));
    }

    auto addFx = [&] (int track, int slot)
    {
        const auto& fx = slotRef (song, track, slot);
        if (fx.type != kPluginFx) return;
        PluginRow r;
        r.track = track; r.slot = slot; r.bypass = fx.bypass;
        fill (r, fx.plugin, engine != nullptr ? engine->getFxPlugin (track, slot) : nullptr);
        r.where = "Fx " + juce::String (slot + 1) + (fx.bypass ? " (bypassed)" : "");
        r.tracks = isRackAddr (track) ? "FX rack " + fxOwnerName (song, track) : track < 0 ? juce::String ("Master") : trackLabel (song, track);
        if (track >= 0) r.firstTrack = track;
        rows.push_back (std::move (r));
    };
    for (int t = -1; t < song.numTracks; ++t)
        for (int s = 0; s < kNumFxSlots; ++s) addFx (t, s);
    for (int k = 0; k < kMaxRacks; ++k)
        for (int s = 0; s < kNumFxSlots; ++s) addFx (rackAddr (k), s);
    return rows;
}

//==============================================================================
class PluginOverview : public juce::Component, private juce::TableListBoxModel, private juce::Timer
{
public:
    enum Col { cName = 1, cType, cPreset, cIO, cWhere, cTracks };

    std::function<std::vector<PluginRow>()> fetch;                  // reads the rows (the main window knows the engine)
    std::function<void (const PluginRow&)> onOpen, onSelect, onGoTo;   // show the window / select the instrument / jump to the track

    PluginOverview()
    {
        table.setModel (this);
        table.setRowHeight (20);
        table.setHeaderHeight (20);   // (the instrument card is small: six rows fit)
        auto& h = table.getHeader();
        h.addColumn ("Plug-in", cName, 150, 60, 400, juce::TableHeaderComponent::defaultFlags);
        h.addColumn ("Type", cType, 110, 50, 200, juce::TableHeaderComponent::defaultFlags);
        h.addColumn ("Preset", cPreset, 150, 50, 400, juce::TableHeaderComponent::defaultFlags);
        h.addColumn ("I/O", cIO, 42, 30, 80, juce::TableHeaderComponent::defaultFlags);
        h.addColumn ("Instrument / slot", cWhere, 120, 50, 300, juce::TableHeaderComponent::defaultFlags);
        h.addColumn ("Track", cTracks, 160, 50, 500, juce::TableHeaderComponent::defaultFlags);
        h.setStretchToFitActive (true);
        applyColours();
        table.setMultipleSelectionEnabled (false);
        addAndMakeVisible (table);
        startTimer (2500);
    }
    ~PluginOverview() override { stopTimer(); }

    void applyColours()
    {
        const auto th = Config::get().theme();
        auto& h = table.getHeader();
        h.setColour (juce::TableHeaderComponent::backgroundColourId, th.raised);
        h.setColour (juce::TableHeaderComponent::textColourId, th.text);
        h.setColour (juce::TableHeaderComponent::outlineColourId, th.border);
        h.setColour (juce::TableHeaderComponent::highlightColourId, th.accent.withAlpha (0.35f));
        table.setColour (juce::ListBox::backgroundColourId, th.card.withAlpha (0.0f));
        table.setColour (juce::ListBox::outlineColourId, th.border);
        table.setOutlineThickness (1);
    }

    // Reads the plug-ins again (keeps the selected one selected)
    void refresh()
    {
        if (! fetch) return;
        applyColours();   // (the theme can have changed since)
        const auto keep = selectedKey();
        rows = fetch();
        applySort();
        refreshing = true;
        table.updateContent();
        int idx = -1;
        for (int i = 0; i < (int) rows.size(); ++i) if (keyOf (rows[(size_t) i]) == keep) idx = i;
        if (idx >= 0) table.selectRow (idx, true, true); else table.deselectAllRows();
        refreshing = false;
        table.repaint();
        repaint();
    }

    const std::vector<PluginRow>& getRows() const { return rows; }

    // "4 plug-ins: 1 instrument, 3 effects - 2 not installed here"
    juce::String summary() const
    {
        int ins = 0, fxn = 0, miss = 0;
        for (auto& r : rows) { (r.instrument ? ins : fxn)++; if (! r.loaded) ++miss; }
        if (rows.empty()) return "No plug-ins in this song";
        return juce::String ((int) rows.size()) + (rows.size() == 1 ? " plug-in: " : " plug-ins: ")
             + juce::String (ins) + (ins == 1 ? " instrument, " : " instruments, ") + juce::String (fxn) + (fxn == 1 ? " effect" : " effects")
             + (miss > 0 ? "  -  " + juce::String (miss) + " not loaded" : juce::String());
    }

    void resized() override { table.setBounds (getLocalBounds()); }

    void paintOverChildren (juce::Graphics& g) override
    {
        if (! rows.empty()) return;
        const auto th = Config::get().theme();
        g.setColour (th.textDim);
        g.setFont (uiFont (12.5f * topFontScale (*this)));
        g.drawFittedText ("No plug-ins in this song yet.\nAdd a VSTi with \"Plug-in...\" in the instrument list, or an effect from the Fx slot menu of a track.",
                          table.getBounds().withTrimmedTop (table.getHeader().getHeight()).reduced (12, 6), juce::Justification::centred, 3);
    }

private:
    static juce::String keyOf (const PluginRow& r) { return juce::String (r.inst) + "|" + juce::String (r.track) + "|" + juce::String (r.slot); }
    juce::String selectedKey() const
    {
        const int s = table.getSelectedRow();
        return s >= 0 && s < (int) rows.size() ? keyOf (rows[(size_t) s]) : juce::String();
    }

    static juce::String textOf (const PluginRow& r, int col)
    {
        switch (col)
        {
            case cName:   return r.name;
            case cType:   return r.type;
            case cPreset: return r.preset;
            case cIO:     return r.io;
            case cWhere:  return r.where;
            case cTracks: return r.tracks;
            default:      return {};
        }
    }

    void applySort()
    {
        const int col = table.getHeader().getSortColumnId();
        if (col <= 0) return;
        const bool fwd = table.getHeader().isSortedForwards();
        std::stable_sort (rows.begin(), rows.end(), [col, fwd] (const PluginRow& a, const PluginRow& b)
        {
            const int c = textOf (a, col).compareNatural (textOf (b, col), false);
            return fwd ? c < 0 : c > 0;
        });
    }

    void timerCallback() override
    {
        if (isShowing()) refresh();   // the preset can change in the plug-in's own window
    }

    //---- TableListBoxModel
    int getNumRows() override { return (int) rows.size(); }

    void paintRowBackground (juce::Graphics& g, int row, int, int, bool selected) override
    {
        const auto th = Config::get().theme();
        if (selected) g.fillAll (th.accent.withAlpha (0.35f));
        else if (row % 2 == 1) g.fillAll (th.raised.withAlpha (0.45f));
    }

    void paintCell (juce::Graphics& g, int row, int col, int w, int h, bool) override
    {
        if (row < 0 || row >= (int) rows.size()) return;
        const auto th = Config::get().theme();
        const auto& r = rows[(size_t) row];
        auto c = th.text;
        int x0 = 6;
        switch (col)
        {
            case cName:
                if (! r.loaded) c = th.danger;
                {   // the instrument icon / a plug icon in the colour of the kind
                    const auto ic = ! r.loaded ? th.danger : r.instrument ? th.accent2 : th.accent;
                    drawInstrumentIcon (g, (int) Instrument::Plugin, juce::Rectangle<float> (6.0f, (float) h * 0.5f - 5.0f, 13.0f, 10.0f), ic);
                    x0 = 24;
                }
                break;
            case cType:   c = r.instrument ? th.accent2 : th.accent; break;
            case cPreset: c = r.loaded ? th.text : (r.preset == "loading..." ? th.textDim : th.danger); break;
            case cIO:     c = th.textDim; break;
            case cWhere:  c = r.bypass ? th.textDim : th.text; break;
            case cTracks: c = r.tracks == "not used" ? th.textDim : th.text; break;
            default: break;
        }
        g.setColour (c);
        g.setFont (uiFont (12.5f * topFontScale (*this)));
        g.drawText (textOf (r, col), x0, 0, w - x0 - 3, h, juce::Justification::centredLeft, true);
    }

    void selectedRowsChanged (int row) override
    {
        if (refreshing || row < 0 || row >= (int) rows.size()) return;
        if (onSelect) onSelect (rows[(size_t) row]);
    }
    void cellDoubleClicked (int row, int, const juce::MouseEvent&) override { if (row >= 0 && row < (int) rows.size() && onOpen) onOpen (rows[(size_t) row]); }
    void returnKeyPressed (int row) override { if (row >= 0 && row < (int) rows.size() && onOpen) onOpen (rows[(size_t) row]); }
    void sortOrderChanged (int, bool) override { refresh(); }

    void cellClicked (int row, int, const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu() || row < 0 || row >= (int) rows.size()) return;
        table.selectRow (row);
        const auto r = rows[(size_t) row];
        juce::PopupMenu m;
        m.addItem (1, "Show plug-in window", r.loaded);
        if (r.instrument) m.addItem (2, "Select instrument " + idxText (r.inst));
        m.addItem (3, "Go to track", r.firstTrack >= 0);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this, r] (int id)
        {
            if (id == 1 && onOpen) onOpen (r);
            else if (id == 2 && onSelect) onSelect (r);
            else if (id == 3 && onGoTo) onGoTo (r);
        });
    }

    juce::TableListBox table;
    std::vector<PluginRow> rows;
    bool refreshing = false;
};
} // namespace tk
