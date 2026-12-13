#pragma once
#include "Engine.h"
#include "Look.h"

namespace tk
{
// Modulation matrix. Every route takes a source (the level of a track, or one of four tempo-synced LFOs) and moves a mixer or effect
// parameter of another track (or the master) by amount x source, in the parameter's normalised range. A route from a kick track to
// the volume of a bass track with a negative amount is a sidechain duck.
class ModMatrixPanel : public juce::Component
{
public:
    std::function<void()> onChanged;

    explicit ModMatrixPanel (Song& s) : song (s)
    {
        static const char* shapes[] = { "Sine", "Triangle", "Ramp down", "Square", "Random" };
        static const float beats[] = { 0.25f, 0.5f, 1.0f, 2.0f, 4.0f, 8.0f, 16.0f, 32.0f };
        for (int i = 0; i < kNumLfos; ++i)
        {
            lfoLbl[i].setText ("LFO " + juce::String (i + 1), juce::dontSendNotification);
            addAndMakeVisible (lfoLbl[i]);
            for (int k = 0; k < 5; ++k) lfoShape[i].addItem (shapes[k], k + 1);
            for (int k = 0; k < 8; ++k) lfoBeats[i].addItem (juce::String (beats[k]) + (beats[k] == 1.0f ? " beat" : " beats"), k + 1);
            lfoShape[i].setSelectedId (song.lfos[i].shape + 1, juce::dontSendNotification);
            int bi = 4;
            for (int k = 0; k < 8; ++k) if (std::abs (beats[k] - song.lfos[i].beats) < 0.01f) bi = k;
            lfoBeats[i].setSelectedId (bi + 1, juce::dontSendNotification);
            lfoShape[i].onChange = [this, i] { { const juce::ScopedLock sl (song.lock); song.lfos[i].shape = lfoShape[i].getSelectedId() - 1; } changed(); };
            lfoBeats[i].onChange = [this, i] { { const juce::ScopedLock sl (song.lock); song.lfos[i].beats = beats[lfoBeats[i].getSelectedId() - 1]; } changed(); };
            addAndMakeVisible (lfoShape[i]); addAndMakeVisible (lfoBeats[i]);
        }
        addBtn.onClick = [this]
        {
            { const juce::ScopedLock sl (song.lock); ModRoute r; r.src = 0; r.dstTrack = juce::jmin (1, song.numTracks - 1); song.mods.push_back (r); }
            rebuild(); changed();
        };
        duckBtn.onClick = [this]
        {
            { const juce::ScopedLock sl (song.lock); ModRoute r; r.src = 0; r.dstTrack = juce::jmin (1, song.numTracks - 1); r.amount = -0.8f; r.attack = 0.002f; r.release = 0.11f; r.mode = 1; song.mods.push_back (r); }
            rebuild(); changed();
        };
        addAndMakeVisible (addBtn); addAndMakeVisible (duckBtn);
        hint.setText ("Source level -> parameter. Negative amounts reduce the parameter (sidechain ducking), positive amounts raise it. "
                      "Pump fires a fixed envelope on every hit of the source (Attack / Release are the fade-down and recovery times); Follow tracks the source level. "
                      "Use the presets for a quick tight or smooth pump.", juce::dontSendNotification);
        hint.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (hint);
        vp.setViewedComponent (&rowHolder, false);
        vp.setScrollBarsShown (true, false);
        addAndMakeVisible (vp);
        rebuild();
        setSize (860, 520);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        auto lf = r.removeFromTop (30);
        const int w = lf.getWidth() / kNumLfos;
        for (int i = 0; i < kNumLfos; ++i)
        {
            auto c = lf.removeFromLeft (w).reduced (3, 0);
            lfoLbl[i].setBounds (c.removeFromLeft (44));
            lfoShape[i].setBounds (c.removeFromLeft (c.getWidth() / 2 - 2)); c.removeFromLeft (4);
            lfoBeats[i].setBounds (c);
        }
        r.removeFromTop (6);
        hint.setBounds (r.removeFromBottom (48));
        auto b = r.removeFromBottom (30);
        addBtn.setBounds (b.removeFromLeft (130)); b.removeFromLeft (8); duckBtn.setBounds (b.removeFromLeft (230));
        r.removeFromBottom (6);
        vp.setBounds (r);
        layoutRows();
    }

    void rebuild()
    {
        rows.clear();
        for (int i = 0; i < (int) song.mods.size(); ++i)
        {
            auto row = std::make_unique<RouteRow> (*this, i);
            rowHolder.addAndMakeVisible (*row);
            rows.push_back (std::move (row));
        }
        layoutRows();
    }

    void changed() { if (onChanged) onChanged(); }

private:
    static constexpr int rowH = 62;

    struct RouteRow : public juce::Component
    {
        RouteRow (ModMatrixPanel& o, int index) : owner (o), idx (index)
        {
            auto& song = owner.song;
            const auto r = song.mods[(size_t) idx];
            enable.setToggleState (r.enabled, juce::dontSendNotification);
            enable.onClick = [this] { edit ([&] (ModRoute& m) { m.enabled = enable.getToggleState(); }); };
            for (int t = 0; t < song.numTracks; ++t)
                if (! song.tracks[t].joined) srcBox.addItem (trackLabel (t) + "  (level)", t + 1);
            for (int i = 0; i < kNumLfos; ++i) srcBox.addItem ("LFO " + juce::String (i + 1), 101 + i);
            srcBox.setSelectedId (r.srcKind == 0 ? r.src + 1 : 100 + r.srcKind, juce::dontSendNotification);
            srcBox.onChange = [this]
            {
                const int id = srcBox.getSelectedId();
                edit ([&] (ModRoute& m) { if (id > 100) { m.srcKind = id - 100; } else { m.srcKind = 0; m.src = id - 1; } });
                updateEnabled();
            };
            dstBox.addItem ("Master", 1);
            for (int t = 0; t < song.numTracks; ++t) if (! song.tracks[t].joined) dstBox.addItem (trackLabel (t), t + 2);
            dstBox.setSelectedId (r.dstTrack + 2, juce::dontSendNotification);
            dstBox.onChange = [this]
            {
                edit ([&] (ModRoute& m) { m.dstTrack = dstBox.getSelectedId() - 2; m.param = 0; });
                fillParams (0);
            };
            fillParams (r.param);
            paramBox.onChange = [this] { edit ([&] (ModRoute& m) { m.param = paramBox.getSelectedId() - 1; }); };
            amount.setSliderStyle (juce::Slider::LinearHorizontal);
            amount.setTextBoxStyle (juce::Slider::TextBoxRight, false, 46, 20);
            amount.setRange (-100, 100, 1); amount.setValue (r.amount * 100.0f, juce::dontSendNotification);
            amount.setTextValueSuffix (" %");
            amount.onValueChange = [this] { edit ([&] (ModRoute& m) { m.amount = (float) amount.getValue() / 100.0f; }); };
            relBox.setSliderStyle (juce::Slider::LinearHorizontal);
            relBox.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 20);
            relBox.setRange (3, 1000, 1); relBox.setSkewFactorFromMidPoint (80.0); relBox.setValue (r.release * 1000.0f, juce::dontSendNotification);
            relBox.setTextValueSuffix (" ms");
            relBox.onValueChange = [this] { edit ([&] (ModRoute& m) { m.release = (float) relBox.getValue() / 1000.0f; }); };
            atkBox.setSliderStyle (juce::Slider::LinearHorizontal);
            atkBox.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 20);
            atkBox.setRange (0.1, 200, 0.1); atkBox.setSkewFactorFromMidPoint (10.0); atkBox.setValue (r.attack * 1000.0f, juce::dontSendNotification);
            atkBox.setTextValueSuffix (" ms");
            atkBox.onValueChange = [this] { edit ([&] (ModRoute& m) { m.attack = (float) atkBox.getValue() / 1000.0f; }); };
            thrBox.setSliderStyle (juce::Slider::LinearHorizontal);
            thrBox.setTextBoxStyle (juce::Slider::TextBoxRight, false, 46, 20);
            thrBox.setRange (1, 90, 1); thrBox.setValue (r.threshold * 100.0f, juce::dontSendNotification);
            thrBox.setTextValueSuffix (" %");
            thrBox.onValueChange = [this] { edit ([&] (ModRoute& m) { m.threshold = (float) thrBox.getValue() / 100.0f; }); };
            modeBox.addItem ("Pump (per hit)", 1); modeBox.addItem ("Follow level", 2);
            modeBox.setSelectedId (r.mode == 1 ? 1 : 2, juce::dontSendNotification);
            modeBox.onChange = [this] { edit ([&] (ModRoute& m) { m.mode = modeBox.getSelectedId() == 1 ? 1 : 0; }); updateEnabled(); };
            presetBox.addItem ("Preset...", 1);
            presetBox.addItem ("Tight  (1 / 60 ms)", 2); presetBox.addItem ("Snappy  (2 / 110 ms)", 3);
            presetBox.addItem ("Punchy  (3 / 180 ms)", 4); presetBox.addItem ("Smooth  (10 / 350 ms)", 5);
            presetBox.setSelectedId (1, juce::dontSendNotification);
            presetBox.onChange = [this]
            {
                static const float a[] = { 0.001f, 0.002f, 0.003f, 0.010f }, rl[] = { 0.06f, 0.11f, 0.18f, 0.35f };
                const int k = presetBox.getSelectedId() - 2;
                if (k < 0) return;
                atkBox.setValue (a[k] * 1000.0f, juce::sendNotification);
                relBox.setValue (rl[k] * 1000.0f, juce::sendNotification);
                presetBox.setSelectedId (1, juce::dontSendNotification);
            };
            for (auto* l : { &atkLbl, &relLbl, &thrLbl })
            {
                l->setFont (juce::Font (juce::FontOptions (12.0f))); l->setColour (juce::Label::textColourId, juce::Colours::grey);
                addAndMakeVisible (l);
            }
            atkLbl.setText ("Attack", juce::dontSendNotification); relLbl.setText ("Release", juce::dontSendNotification);
            thrLbl.setText ("Trigger", juce::dontSendNotification);
            updateEnabled();
            removeBtn.onClick = [this] { auto* o = &owner; const int i = idx; juce::MessageManager::callAsync ([o, i] { o->removeRoute (i); }); };
            for (auto* c : std::initializer_list<juce::Component*> { &enable, &srcBox, &dstBox, &paramBox, &amount, &relBox, &atkBox, &thrBox, &modeBox, &presetBox, &removeBtn }) addAndMakeVisible (c);
        }

        void resized() override
        {
            auto all = getLocalBounds().reduced (2, 3);
            auto r = all.removeFromTop (26);
            enable.setBounds (r.removeFromLeft (46));
            srcBox.setBounds (r.removeFromLeft (170)); r.removeFromLeft (4);
            dstBox.setBounds (r.removeFromLeft (130)); r.removeFromLeft (4);
            paramBox.setBounds (r.removeFromLeft (190)); r.removeFromLeft (6);
            removeBtn.setBounds (r.removeFromRight (26)); r.removeFromRight (4);
            amount.setBounds (r);
            // second line: detector
            auto b = all.removeFromBottom (26);
            b.removeFromLeft (46);
            modeBox.setBounds (b.removeFromLeft (120)); b.removeFromLeft (6);
            presetBox.setBounds (b.removeFromLeft (140)); b.removeFromLeft (10);
            const int w = juce::jmax (40, (b.getWidth() - 138 - 12 - 3 * 52) / 3);
            atkLbl.setBounds (b.removeFromLeft (44)); atkBox.setBounds (b.removeFromLeft (w + 52)); b.removeFromLeft (6);
            relLbl.setBounds (b.removeFromLeft (50)); relBox.setBounds (b.removeFromLeft (w + 52)); b.removeFromLeft (6);
            thrLbl.setBounds (b.removeFromLeft (44)); thrBox.setBounds (b);
        }
        void updateEnabled()
        {
            const bool lvl = srcBox.getSelectedId() <= 100;
            atkBox.setEnabled (lvl); relBox.setEnabled (lvl); modeBox.setEnabled (lvl); presetBox.setEnabled (lvl);
            thrBox.setEnabled (lvl && modeBox.getSelectedId() == 1);
        }

        std::function<void()> dummy;
        ModMatrixPanel& owner; int idx;
        juce::ToggleButton enable;
        juce::ComboBox srcBox, dstBox, paramBox;
        juce::Slider amount, relBox, atkBox, thrBox;
        juce::ComboBox modeBox, presetBox;
        juce::Label atkLbl, relLbl, thrLbl;
        juce::TextButton removeBtn { "x" };

        juce::String trackLabel (int t) const
        {
            const auto& tr = owner.song.tracks[t];
            return juce::String::formatted ("%02d ", t) + (tr.name.isNotEmpty() ? tr.name : juce::String ("Track"));
        }
        void fillParams (int selectParam)
        {
            paramBox.clear (juce::dontSendNotification);
            const int track = dstBox.getSelectedId() - 2;
            for (int p = 0; p < 2 + kNumFxSlots * kMaxFxParams; ++p)
            {
                ParamDef d; juce::String label;
                if (describeParam (owner.song, track, p, d, label)) paramBox.addItem (label, p + 1);
            }
            if (paramBox.indexOfItemId (selectParam + 1) < 0) selectParam = 0;
            paramBox.setSelectedId (selectParam + 1, juce::dontSendNotification);
        }
        template <typename F> void edit (F&& f)
        {
            {
                const juce::ScopedLock sl (owner.song.lock);
                if (idx < (int) owner.song.mods.size()) f (owner.song.mods[(size_t) idx]);
            }
            owner.changed();
        }
    };

    void removeRoute (int i)
    {
        {
            const juce::ScopedLock sl (song.lock);
            if (i >= 0 && i < (int) song.mods.size()) song.mods.erase (song.mods.begin() + i);
        }
        rebuild(); changed();
    }

    void layoutRows()
    {
        const int w = vp.getMaximumVisibleWidth();
        for (int i = 0; i < (int) rows.size(); ++i) rows[(size_t) i]->setBounds (0, i * rowH, w, rowH);
        rowHolder.setSize (w, juce::jmax (1, (int) rows.size() * rowH));
    }

    Song& song;
    juce::Label lfoLbl[kNumLfos];
    juce::ComboBox lfoShape[kNumLfos], lfoBeats[kNumLfos];
    juce::TextButton addBtn { "Add route" }, duckBtn { "Add sidechain duck (kick -> bass)" };
    juce::Label hint;
    juce::Viewport vp;
    juce::Component rowHolder;
    std::vector<std::unique_ptr<RouteRow>> rows;
};
}
