#pragma once
#include "Look.h"
#include "Song.h"
#include <functional>

namespace tk
{
//==============================================================================
// The "Track" bar above the window of an instrument or an effect (0.3.131 for plug-in instruments, 0.3.132 for samples, built-in synths and effects; like the bar of
// MadTracker's plug-in window).
//  - instruments: where the audio goes. "Auto" = the track that plays it (the way it always was), "Master" = straight to the master bus, "Track NN" = the lane of
//    that track (its fader, pan, effects, EQ and sends).
//  - effects (spec.effect): where the effect sits. "Master" = the master bus's chain, "Track NN" = the chain of that track; another choice moves the effect there.
// The window knows nothing of the song: these callbacks (message thread) are the whole link. A choice is kOutMaster for the master bus, kOutAuto for Auto, else the track.
struct PluginTrackBarSpec
{
    std::function<std::vector<std::pair<int, juce::String>>()> tracks;   // the lanes to offer: (track number, label), in order
    std::function<int()> get;                                            // Instrument::outTrack of the instrument (an effect: its chain, kOutMaster for the master bus)
    std::function<void (int)> set;
    bool effect = false;                                                 // an effect window: no "Auto", other wording
    std::function<int()> sideGet;                                        // (0.3.264) a plug-in effect with a side-chain input: the track it listens to (-1: none)
    std::function<void (int)> sideSet;
    std::function<bool()> outsGet;                                       // a plug-in instrument with several outputs: the extra ones go to the tracks after its own
    std::function<void (bool)> outsSet;
    bool isSet() const { return get != nullptr && set != nullptr && tracks != nullptr; }
};

// The lanes a Track bar offers: every track that has a lane of its own (the extra note columns of a track play into its lane), named like the strips of the mixer.
inline std::vector<std::pair<int, juce::String>> trackBarTracks (Song& song)
{
    std::vector<std::pair<int, juce::String>> r;
    const juce::ScopedLock sl (song.lock);
    for (int t = 0; t < song.numTracks; ++t)
    {
        if (song.tracks[t].joined) continue;
        const auto& nm = song.tracks[t].name;
        r.emplace_back (t, trackName (t) + (nm.isNotEmpty() && nm != trackName (t) ? "  -  " + nm : juce::String()));
    }
    return r;
}

class PluginTrackBar : public juce::Component
{
public:
    static constexpr int kHeight = 32;
    static constexpr int idAuto = 1, idMaster = 2, idTrack = 10;   // combo item ids: idTrack + track number

    explicit PluginTrackBar (PluginTrackBarSpec s) : spec (std::move (s))
    {
        label.setText (spec.effect ? "In track" : "Plays in track", juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centredRight);
        label.setColour (juce::Label::textColourId, Config::get().theme().textDim);
        label.setFont (juce::FontOptions (13.0f));
        hint.setText (spec.effect ? "the chain the effect sits in: another track moves it to the first free slot there (Master: after every track)"
                                  : "the track whose fader, pan, effects, EQ and mute shape the sound (Master: none of them)", juce::dontSendNotification);
        {
            const auto th = Config::get().theme();
            const auto dim = readableOn (th.textDim, th.text, { th.raised }, 4.6);   // (the bar is lighter than the cards)
            label.setColour (juce::Label::textColourId, dim); hint.setColour (juce::Label::textColourId, dim);
        }
        hint.setFont (juce::FontOptions (12.0f)); hint.setMinimumHorizontalScale (1.0f);   // (two lines rather than squeezed letters)
        box.setTooltip (spec.effect ? "The effect chain this effect is in. Pick another track (or Master) to move the effect to the first free slot of that chain; its settings and automation go with it."
                                    : "Auto: the track that plays the notes (as before). Master: straight to the master bus, past every track. Track NN: the lane of that track.");
        box.onPopup = [this] { rebuild(); };
        box.onChange = [this]
        {
            const int id = box.getSelectedId();
            if (id == 0 || spec.set == nullptr) return;
            spec.set (id == idAuto ? kOutAuto : id == idMaster ? kOutMaster : id - idTrack);
            if (spec.effect) rebuild();   // (the effect has moved: the box shows where it is now, and the chain it was in may have been full)
        };
        addAndMakeVisible (label); addAndMakeVisible (box); addAndMakeVisible (hint);
        box.setTitle (spec.effect ? "Track the effect is in" : "Track the instrument plays in");
        if (spec.sideGet != nullptr && spec.sideSet != nullptr)
        {
            side = std::make_unique<TrackBox>();
            side->setTitle ("Side chain");
            side->setTooltip ("The side-chain input of this plug-in: it listens to this track (before the effects and the fader of that track).");
            side->onPopup = [this] { rebuild(); };
            side->onChange = [this] { if (const int id = side->getSelectedId(); id > 0) spec.sideSet (id == idAuto ? -1 : id - idTrack); };
            addAndMakeVisible (*side);
        }
        if (spec.outsGet != nullptr && spec.outsSet != nullptr)
        {
            outs = std::make_unique<juce::ToggleButton> ("Extra outputs to the next tracks");
            outs->setTooltip ("This plug-in has several outputs. On: output 2 plays in the track after this one, output 3 in the one after that, and so on, so each gets its own mixer channel. Off: only the main output.");
            outs->onClick = [this] { spec.outsSet (outs->getToggleState()); };
            outs->setWantsKeyboardFocus (false);
            addAndMakeVisible (*outs);
        }
        rebuild();
    }

    // The items (the song may have more or fewer tracks than when the window opened) and the selection from the instrument.
    void rebuild()
    {
        const int cur = spec.get != nullptr ? spec.get() : kOutAuto;
        box.clear (juce::dontSendNotification);
        if (! spec.effect) box.addItem ("Auto (the track that plays it)", idAuto);
        box.addItem ("Master", idMaster);
        bool listed = cur < 0;
        if (spec.tracks != nullptr)
            for (const auto& t : spec.tracks()) { box.addItem (t.second, idTrack + t.first); listed |= t.first == cur; }
        if (! listed) box.addItem (trackName (cur) + " (no longer there)", idTrack + cur);
        box.setSelectedId (cur == kOutAuto ? idAuto : cur == kOutMaster ? idMaster : idTrack + cur, juce::dontSendNotification);
        if (side != nullptr)
        {
            const int s = spec.sideGet();
            side->clear (juce::dontSendNotification);
            side->addItem ("No side chain", idAuto);
            if (spec.tracks != nullptr) for (const auto& t : spec.tracks()) side->addItem ("Side chain: " + t.second, idTrack + t.first);
            side->setSelectedId (s < 0 ? idAuto : idTrack + s, juce::dontSendNotification);
        }
        if (outs != nullptr) outs->setToggleState (spec.outsGet(), juce::dontSendNotification);
    }

    void setKeyboardFocusable (bool b) { box.setWantsKeyboardFocus (b); }
    int getSelectedChoice() const { const int id = box.getSelectedId(); return id == idAuto ? kOutAuto : id == idMaster ? kOutMaster : id - idTrack; }
    int getNumChoices() const { return box.getNumItems(); }
    bool choose (int outTrack)   // (the self-test: the same as picking the item)
    {
        const int id = outTrack == kOutAuto ? idAuto : outTrack == kOutMaster ? idMaster : idTrack + outTrack;
        if (box.indexOfItemId (id) < 0) return false;
        box.setSelectedId (id, juce::sendNotificationSync);
        return true;
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = Config::get().theme();
        g.fillAll (t.raised);
        g.setColour (t.border);
        g.fillRect (0, getHeight() - 1, getWidth(), 1);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 4);
        const bool narrow = r.getWidth() < 460;   // a small window: just "Track" and the box
        label.setText (narrow ? "Track" : spec.effect ? "In track" : "Plays in track", juce::dontSendNotification);
        label.setBounds (r.removeFromLeft (narrow ? 46 : 104));
        r.removeFromLeft (6);
        box.setBounds (r.removeFromLeft (juce::jmin (250, r.getWidth())));
        r.removeFromLeft (10);
        if (side != nullptr) { side->setBounds (r.removeFromLeft (juce::jmin (230, r.getWidth()))); r.removeFromLeft (10); }
        if (outs != nullptr) { outs->setBounds (r.removeFromLeft (juce::jmin (230, r.getWidth()))); r.removeFromLeft (10); }
        hint.setVisible (! narrow && r.getWidth() > 120);
        hint.setBounds (r.withY (0).withHeight (getHeight()));
    }

private:
    struct TrackBox : public juce::ComboBox
    {
        std::function<void()> onPopup;
        void showPopup() override { if (onPopup) onPopup(); juce::ComboBox::showPopup(); }
    };

    PluginTrackBarSpec spec;
    juce::Label label, hint;
    TrackBox box;
    std::unique_ptr<TrackBox> side;
    std::unique_ptr<juce::ToggleButton> outs;
};
} // namespace tk
