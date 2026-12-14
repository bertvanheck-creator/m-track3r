#pragma once
#include "MidiLearn.h"
#include "FxUi.h"
#include "FloatWin.h"

namespace tk
{
// The FX rack window: eight shared effect chains (built-in effects and VST plug-ins) and the tracks that feed them.
class RackPanel : public juce::Component
{
public:
    RackPanel (Song& s, PluginFxFn plug) : song (s), onPlugin (std::move (plug))
    {
        for (int r = 0; r < kMaxRacks; ++r)
        {
            tabs[r].setClickingTogglesState (false);
            tabs[r].onClick = [this, r] { select (r); };
            tabs[r].setWantsKeyboardFocus (false);
            addAndMakeVisible (tabs[r]);
        }
        nameEdit.onTextChange = [this]
        {
            { const juce::ScopedLock sl (song.lock); song.racks[(size_t) current % kMaxRacks].name = nameEdit.getText(); }
            refreshTabs();
        };
        addAndMakeVisible (nameEdit);
        modeBox.addItem ("Send  (tracks keep playing on the master)", 1);
        modeBox.addItem ("Group  (assigned tracks only play through this rack)", 2);
        modeBox.onChange = [this] { const juce::ScopedLock sl (song.lock); song.racks[(size_t) current].group = modeBox.getSelectedId() == 2; };
        addAndMakeVisible (modeBox);
        levelSl.onMenu = [this] { midilearn::menu (levelSl, "Level of " + song.racks[(size_t) current].name, rackAddr (current), 0, false); };
        levelSl.setSliderStyle (juce::Slider::LinearHorizontal);
        levelSl.setRange (0.0, 2.0, 0.01);
        levelSl.setSkewFactorFromMidPoint (0.7);
        levelSl.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 22);
        levelSl.textFromValueFunction = [] (double v) { return v <= 0.001 ? juce::String ("-inf") : juce::String (20.0 * std::log10 (v), 1) + " dB"; };
        levelSl.setDoubleClickReturnValue (true, 1.0);
        levelSl.onValueChange = [this] { const juce::ScopedLock sl (song.lock); song.racks[(size_t) current].level = (float) levelSl.getValue(); };
        addAndMakeVisible (levelSl);
        muteBtn.setButtonText ("Mute rack");
        muteBtn.onClick = [this] { const juce::ScopedLock sl (song.lock); song.racks[(size_t) current].mute = muteBtn.getToggleState(); };
        addAndMakeVisible (muteBtn);
        for (auto* l : { &nameL, &modeL, &levelL, &fxL, &trkL })
        {
            l->setColour (juce::Label::textColourId, Config::get().theme().textDim);
            l->setFont (uiFont (12.0f, true));
            addAndMakeVisible (l);
        }
        nameL.setText ("Name", juce::dontSendNotification);
        modeL.setText ("Routing", juce::dontSendNotification);
        levelL.setText ("Return level", juce::dontSendNotification);
        fxL.setText ("Effects (processed in order)", juce::dontSendNotification);
        trkL.setText ("Tracks feeding this rack", juce::dontSendNotification);
        allBtn.setButtonText ("All");
        noneBtn.setButtonText ("None");
        allBtn.onClick = [this] { setAll (1.0f); };
        noneBtn.onClick = [this] { setAll (0.0f); };
        addAndMakeVisible (allBtn);
        addAndMakeVisible (noneBtn);
        viewport.setViewedComponent (&rows, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);
        setSize (560, 720);
        select (0);
    }

    // Re-reads everything (a different song was loaded, tracks were added...)
    void refreshAll() { select (current); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14, 12);
        auto tabRow = r.removeFromTop (30);
        const int tw = tabRow.getWidth() / kMaxRacks;
        for (int i = 0; i < kMaxRacks; ++i) tabs[i].setBounds (tabRow.removeFromLeft (tw).reduced (2, 0));
        r.removeFromTop (12);
        auto line = [&] (juce::Label& l, int h = 28) { auto a = r.removeFromTop (h); l.setBounds (a.removeFromLeft (100)); r.removeFromTop (4); return a; };
        nameEdit.setBounds (line (nameL));
        modeBox.setBounds (line (modeL));
        {
            auto a = line (levelL);
            muteBtn.setBounds (a.removeFromRight (96));
            levelSl.setBounds (a);
        }
        r.removeFromTop (8);
        fxL.setBounds (r.removeFromTop (20));
        if (fxRack != nullptr) fxRack->setBounds (r.removeFromTop (kNumFxSlots * 30));
        else r.removeFromTop (kNumFxSlots * 30);
        r.removeFromTop (10);
        auto head = r.removeFromTop (24);
        noneBtn.setBounds (head.removeFromRight (60));
        head.removeFromRight (6);
        allBtn.setBounds (head.removeFromRight (60));
        trkL.setBounds (head);
        r.removeFromTop (4);
        viewport.setBounds (r);
        layoutRows();
    }

    void paint (juce::Graphics& g) override { g.fillAll (Config::get().theme().card); }

private:
    struct TrackRow : public juce::Component
    {
        juce::ToggleButton on;
        LearnSlider send;
        int lane = 0;
        void resized() override
        {
            auto r = getLocalBounds();
            on.setBounds (r.removeFromLeft (170));
            send.setBounds (r.reduced (0, 3));
        }
    };

    void select (int r)
    {
        current = juce::jlimit (0, kMaxRacks - 1, r);
        const auto& rk = song.racks[current];
        nameEdit.setText (rk.name, juce::dontSendNotification);
        modeBox.setSelectedId (rk.group ? 2 : 1, juce::dontSendNotification);
        levelSl.setValue (rk.level, juce::dontSendNotification);
        muteBtn.setToggleState (rk.mute, juce::dontSendNotification);
        fxRack.reset();
        fxRack = std::make_unique<FxRack> (song, rackAddr (current), [] (int, int) {}, onPlugin);
        addAndMakeVisible (*fxRack);
        refreshTabs();
        rebuildRows();
        resized();
    }

    void refreshTabs()
    {
        for (int r = 0; r < kMaxRacks; ++r)
        {
            bool used = false;
            for (int t = 0; t < song.numTracks && ! used; ++t) used = song.tracks[t].send[r] > 0.0f;
            tabs[r].setButtonText (song.racks[r].name);
            tabs[r].setToggleState (r == current, juce::dontSendNotification);
            tabs[r].setTooltip (used ? "Has tracks assigned" : "No tracks assigned");
            tabs[r].setAlpha (used || r == current ? 1.0f : 0.6f);
        }
    }

    void rebuildRows()
    {
        rows.removeAllChildren();
        trackRows.clear();
        for (int t = 0; t < song.numTracks; ++t)
        {
            if (song.tracks[t].joined) continue;
            auto row = std::make_unique<TrackRow>();
            row->lane = t;
            row->on.setButtonText (trackTitle (song, t));
            row->on.setToggleState (song.tracks[t].send[current] > 0.0f, juce::dontSendNotification);
            row->send.onMenu = [this, sp = &row->send, t] { midilearn::menu (*sp, "Send of " + trackTitle (song, t), t, kLearnSend - current, false); };
            row->send.setSliderStyle (juce::Slider::LinearHorizontal);
            row->send.setRange (0.0, 1.0, 0.01);
            row->send.setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 20);
            row->send.setValue (juce::jmax (0.0f, song.tracks[t].send[current]), juce::dontSendNotification);
            row->send.setEnabled (song.tracks[t].send[current] > 0.0f);
            auto* rp = row.get();
            row->on.onClick = [this, rp]
            {
                const bool assigned = rp->on.getToggleState();
                float v = assigned ? (float) (rp->send.getValue() > 0.0 ? rp->send.getValue() : 1.0) : 0.0f;
                { const juce::ScopedLock sl (song.lock); song.tracks[rp->lane].send[current] = v; }
                rp->send.setEnabled (assigned);
                if (assigned && rp->send.getValue() <= 0.0) rp->send.setValue (1.0, juce::dontSendNotification);
                refreshTabs();
            };
            row->send.onValueChange = [this, rp]
            {
                if (! rp->on.getToggleState()) return;
                const juce::ScopedLock sl (song.lock);
                song.tracks[rp->lane].send[current] = juce::jmax (0.001f, (float) rp->send.getValue());
            };
            row->addAndMakeVisible (row->on);
            row->addAndMakeVisible (row->send);
            rows.addAndMakeVisible (*row);
            trackRows.push_back (std::move (row));
        }
        layoutRows();
    }

    void layoutRows()
    {
        const int w = juce::jmax (100, viewport.getWidth() - viewport.getScrollBarThickness());
        int y = 0;
        for (auto& r : trackRows) { r->setBounds (0, y, w, 26); y += 27; }
        rows.setSize (w, juce::jmax (y, 1));
    }

    void setAll (float v)
    {
        {
            const juce::ScopedLock sl (song.lock);
            for (auto& r : trackRows) song.tracks[r->lane].send[current] = v;
        }
        rebuildRows();
        refreshTabs();
    }

    Song& song;
    PluginFxFn onPlugin;
    int current = 0;
    juce::TextButton tabs[kMaxRacks];
    juce::TextEditor nameEdit;
    juce::ComboBox modeBox;
    LearnSlider levelSl;
    juce::ToggleButton muteBtn;
    juce::Label nameL, modeL, levelL, fxL, trkL;
    juce::TextButton allBtn, noneBtn;
    std::unique_ptr<FxRack> fxRack;
    juce::Viewport viewport;
    juce::Component rows;
    std::vector<std::unique_ptr<TrackRow>> trackRows;
};

class RackWindow : public juce::DocumentWindow
{
public:
    RackWindow (Song& s, PluginFxFn plug)
        : juce::DocumentWindow ("FX rack", Config::get().theme().card, juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton)
    {
        panel = new RackPanel (s, std::move (plug));
        setContentOwned (panel, true);
        setUsingNativeTitleBar (true);
        setResizable (true, false);
        setResizeLimits (480, 600, 900, 1200);
        floatwin::makeFullScreenAble (*this, true);   // maximise button + F11 (the 900 x 1200 limit goes: full screen can be bigger)
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
    }
    void closeButtonPressed() override { setVisible (false); }
    void refreshAll() { panel->refreshAll(); }

private:
    RackPanel* panel = nullptr;
};
} // namespace tk
