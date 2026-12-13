#pragma once
#include "Song.h"
#include "Look.h"

namespace tk
{
struct ResampleOptions
{
    bool wholeSong = false;    // else: the current pattern only
    bool onlyTrack = false;    // else: all tracks
    float tail = 1.0f;         // seconds of ring-out kept after the end
    bool loop = false;         // exact pattern length, the ring-out wrapped onto the start, loop points set
    bool normalize = true;
    int track = -1;            // onlyTrack: this track (-1 = the track of the cursor)
    int bypassAddr = -100;     // the effects of this chain (a track, -1 = master) from slot bypassFrom on are left out
    int bypassFrom = 0;
};

// "Resample to sample": renders the pattern / song (or just the current track) through the full mixer and effects and turns the
// result into a new sampler instrument, ready to be sliced, reversed, pitched or played on the keyboard.
class ResampleDialog : public juce::Component
{
public:
    std::function<void (const ResampleOptions&)> onRender;

    ResampleDialog()
    {
        srcBox.addItem ("Current pattern", 1);
        srcBox.addItem ("Whole song", 2);
        srcBox.setSelectedId (1, juce::dontSendNotification);
        trkBox.addItem ("All tracks", 1);
        trkBox.addItem ("Current track only", 2);
        trkBox.setSelectedId (1, juce::dontSendNotification);
        tail.setSliderStyle (juce::Slider::LinearHorizontal);
        tail.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 20);
        tail.setRange (0.0, 6.0, 0.1); tail.setValue (1.0, juce::dontSendNotification); tail.setTextValueSuffix (" s");
        loopTgl.setToggleState (false, juce::dontSendNotification);
        loopTgl.onClick = [this] { tail.setEnabled (! loopTgl.getToggleState()); };
        normTgl.setToggleState (true, juce::dontSendNotification);
        for (auto* c : std::initializer_list<juce::Component*> { &srcBox, &trkBox, &tail, &loopTgl, &normTgl, &goBtn, &srcLbl, &trkLbl, &tailLbl, &info })
            addAndMakeVisible (c);
        srcLbl.setText ("Render:", juce::dontSendNotification);
        trkLbl.setText ("Tracks:", juce::dontSendNotification);
        tailLbl.setText ("Ring-out kept:", juce::dontSendNotification);
        info.setJustificationType (juce::Justification::topLeft);
        info.setText ("Plays the song offline through the whole mixer (effects, plug-ins, automation) and adds the result as a new sample "
                      "instrument. \"Make it loop\" cuts it to the exact length and wraps the ring-out onto the start, so it loops without a gap.",
                      juce::dontSendNotification);
        goBtn.onClick = [this]
        {
            ResampleOptions o;
            o.wholeSong = srcBox.getSelectedId() == 2; o.onlyTrack = trkBox.getSelectedId() == 2;
            o.loop = loopTgl.getToggleState(); o.tail = o.loop ? 0.0f : (float) tail.getValue(); o.normalize = normTgl.getToggleState();
            if (onRender) onRender (o);
        };
        setSize (460, 330);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        auto row = [&] (juce::Label& l, juce::Component& c)
        {
            auto line = r.removeFromTop (26);
            l.setBounds (line.removeFromLeft (110)); c.setBounds (line);
            r.removeFromTop (8);
        };
        row (srcLbl, srcBox); row (trkLbl, trkBox); row (tailLbl, tail);
        loopTgl.setBounds (r.removeFromTop (24)); normTgl.setBounds (r.removeFromTop (24)); r.removeFromTop (6);
        goBtn.setBounds (r.removeFromBottom (30).removeFromRight (190));
        r.removeFromBottom (6);
        info.setBounds (r);
    }

private:
    juce::ComboBox srcBox, trkBox;
    juce::Slider tail;
    juce::ToggleButton loopTgl { "Make it loop (exact length, ring-out wrapped to the start)" }, normTgl { "Normalize" };
    juce::TextButton goBtn { "Render to a new instrument" };
    juce::Label srcLbl, trkLbl, tailLbl, info;
};
}
