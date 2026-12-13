#pragma once
#include "Config.h"

namespace tk
{
// A small button that shows a colour (the app's look ignores the colours of a TextButton).
class ColourSwatch : public juce::Button
{
public:
    ColourSwatch() : juce::Button ("colour") {}
    std::function<juce::Colour()> colour;   // what to show
    std::function<void()> onRightClick;
    void mouseDown (const juce::MouseEvent& e) override { right = e.mods.isPopupMenu(); if (right) { if (onRightClick) onRightClick(); } else juce::Button::mouseDown (e); }
    void mouseUp (const juce::MouseEvent& e) override { if (! right) juce::Button::mouseUp (e); right = false; }
    void mouseDrag (const juce::MouseEvent& e) override { if (! right) juce::Button::mouseDrag (e); }
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto th = Config::get().theme();
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        const auto c = colour ? colour() : th.accent;
        g.setColour (down ? c.darker (0.2f) : over ? c.brighter (0.15f) : c);
        g.fillRoundedRectangle (r, th.retro ? 0.0f : 5.0f);
        g.setColour (th.border.interpolatedWith (th.text, 0.35f));
        g.drawRoundedRectangle (r, th.retro ? 0.0f : 5.0f, 1.0f);
    }
private:
    bool right = false;
};

// Opens a colour picker next to a component; `done` is called on every change.
inline void launchColourPicker (juce::Component& anchor, juce::Colour start, std::function<void (juce::Colour)> done)
{
    struct Picker : juce::Component, juce::ChangeListener
    {
        juce::ColourSelector sel { juce::ColourSelector::showColourspace | juce::ColourSelector::showSliders | juce::ColourSelector::showColourAtTop };
        std::function<void (juce::Colour)> done;
        explicit Picker (juce::Colour c) { sel.setCurrentColour (c, juce::dontSendNotification); sel.addChangeListener (this); addAndMakeVisible (sel); setSize (260, 300); }
        ~Picker() override { sel.removeChangeListener (this); }
        void resized() override { sel.setBounds (getLocalBounds()); }
        void changeListenerCallback (juce::ChangeBroadcaster*) override { if (done) done (sel.getCurrentColour().withAlpha (1.0f)); }
    };
    auto* pk = new Picker (start);
    pk->done = std::move (done);
    juce::CallOutBox::launchAsynchronously (std::unique_ptr<juce::Component> (pk), anchor.getScreenBounds(), nullptr);
}
} // namespace tk
