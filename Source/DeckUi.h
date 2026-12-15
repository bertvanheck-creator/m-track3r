#pragma once
#include "Engine.h"
#include "Look.h"

namespace tk
{
// The crossfader between the two decks of a song (0.3.267): the fader, a button to each side, how long a transition takes, and the settings of the decks. Used by the Song map and
// the live performance grid.
class DeckStrip : public juce::Component, private juce::Timer
{
public:
    std::function<void()> onChanged;    // the decks were changed (swapped, removed, another setting)

    DeckStrip (Song& s, Engine& e) : song (s), engine (e)
    {
        fader.setSliderStyle (juce::Slider::LinearHorizontal);
        fader.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        fader.setRange (0.0, 1.0, 0.001);
        fader.setWantsKeyboardFocus (false);
        fader.setTitle ("Crossfader between deck A and deck B");
        fader.setTooltip ("The crossfader: deck A on the left, deck B on the right. What you set here is heard from the next bar line; in between, every cell comes from one of the two decks");
        fader.onValueChange = [this] { engine.deckFade ((float) fader.getValue(), 0); };
        for (int d = 0; d < 2; ++d)
        {
            auto& b = to[d];
            b.setButtonText (d == 0 ? "To A" : "To B");
            b.setTooltip (juce::String ("Go over to deck ") + (d == 0 ? "A" : "B") + " from the next bar line, in the number of bars beside it (Shift-click: all at once)");
            b.onClick = [this, d] { go (d, juce::ModifierKeys::currentModifiers.isShiftDown()); };
            b.setWantsKeyboardFocus (false);
            addAndMakeVisible (b);
        }
        for (int n : { 0, 1, 2, 4, 8, 16, 32 }) bars.addItem (n == 0 ? "Cut" : juce::String (n) + (n == 1 ? " bar" : " bars"), n + 1);
        bars.setTooltip ("How many bars a transition takes. Cut: all at once at the next bar line");
        bars.setTitle ("Length of a transition");
        bars.onChange = [this] { if (const int n = bars.getSelectedId() - 1; n >= 0) { const juce::ScopedLock sl (song.lock); song.xfadeBars = n; } };
        bars.setWantsKeyboardFocus (false);
        more.setTooltip ("Swap the decks, what happens with patterns of different lengths, another mix, remove deck B");
        more.onClick = [this] { menu(); };
        more.setWantsKeyboardFocus (false);
        addAndMakeVisible (fader); addAndMakeVisible (bars); addAndMakeVisible (more);
        setWantsKeyboardFocus (false);
        timerCallback();
        startTimerHz (20);
    }

    void go (int deck, bool cut) { engine.deckFade ((float) deck, cut ? 0 : song.xfadeBars); }

    // The deck that is heard now, for the labels: "playing", "coming in" ...
    juce::String stateOf (int deck) const
    {
        const float now = engine.getDeckNow(), share = deck == 0 ? 1.0f - now : now;
        if (! engine.isPlaying() || engine.isLive()) return {};
        return share >= 1.0f ? "playing" : share <= 0.0f ? "silent" : juce::String (juce::roundToInt (share * 100.0f)) + " %";
    }

    void resized() override
    {
        auto r = getLocalBounds();
        more.setBounds (r.removeFromRight (78).reduced (0, 4)); r.removeFromRight (6);
        bars.setBounds (r.removeFromRight (84).reduced (0, 4)); r.removeFromRight (10);
        to[0].setBounds (r.removeFromLeft (56).reduced (0, 4)); r.removeFromLeft (6);
        to[1].setBounds (r.removeFromRight (56).reduced (0, 4)); r.removeFromRight (6);
        fader.setBounds (r.withTrimmedBottom (8));
        gauge = r.removeFromBottom (8).reduced (8, 2);
    }

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        const auto a = gauge.toFloat();
        g.setColour (th.patBg); sqFill (g, a, 2.0f);
        const float x = a.getX() + a.getWidth() * engine.getDeckNow();   // what plays (the fader shows where it goes)
        const bool on = engine.isPlaying() && ! engine.isLive();
        g.setColour (on ? th.accent2 : th.textDim.withAlpha (0.6f));
        sqFill (g, juce::Rectangle<float> (juce::jlimit (a.getX(), a.getRight() - 12.0f, x - 6.0f), a.getY(), 12.0f, a.getHeight()), 2.0f);
    }

private:
    void timerCallback() override
    {
        if (! fader.isMouseButtonDown()) fader.setValue (engine.getDeckTarget(), juce::dontSendNotification);
        if (bars.getSelectedId() != song.xfadeBars + 1 && ! bars.isPopupActive())
        {
            if (bars.indexOfItemId (song.xfadeBars + 1) < 0) bars.addItem (juce::String (song.xfadeBars) + " bars", song.xfadeBars + 1);
            bars.setSelectedId (song.xfadeBars + 1, juce::dontSendNotification);
        }
        const float n = engine.getDeckNow();
        const int k = (n > 0.0f && n < 1.0f ? 1 : 0) + (engine.isPlaying() ? 2 : 0) + juce::roundToInt (n * 1000.0f) * 4;
        if (k != shown) { shown = k; repaint(); }
    }

    void menu()
    {
        const bool mid = engine.isPlaying() && engine.getDeckNow() > 0.0f && engine.getDeckNow() < 1.0f;
        juce::PopupMenu m;
        m.addItem (1, "Swap the decks (deck B becomes the order list you edit)", ! mid);
        m.addSeparator();
        m.addSectionHeader ("Patterns of different lengths");
        m.addItem (2, "Stretch both to the length in between", true, ! song.deckInTime);
        m.addItem (3, "Keep the beat: the shorter one repeats", true, song.deckInTime);
        m.addSeparator();
        m.addItem (4, "Another mix (other cells change first)");
        m.addSeparator();
        m.addItem (5, "Remove deck B");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (more), [this, sp = juce::Component::SafePointer<DeckStrip> (this)] (int r)
        {
            if (sp == nullptr || r == 0) return;
            if (r == 1) engine.swapDecks();
            else
            {
                const juce::ScopedLock sl (song.lock);
                if (r == 2 || r == 3) song.deckInTime = r == 3;
                if (r == 4) song.deckSeed = 1 + juce::Random::getSystemRandom().nextInt (9999);
                if (r == 5) { song.orderB.clear(); engine.deckFade (0.0f, 0); }
            }
            if (onChanged) onChanged();
        });
    }

    Song& song;
    Engine& engine;
    juce::Slider fader;
    juce::TextButton to[2], more { "Decks..." };
    juce::ComboBox bars;
    juce::Rectangle<int> gauge;
    int shown = -1;
};
}
