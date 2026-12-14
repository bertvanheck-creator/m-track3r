#pragma once
#include "Look.h"
#include "Song.h"

// 0.3.266: the knobs, faders and buttons of a MIDI controller move what is on the screen. A control is learned from the menu of a right-click ("MIDI learn"), then the next knob that
// is moved on the controller is the one for it. What was learned is kept in the song (Song::midiMap) and follows the tracks and the instruments when they get another place.
// A setting is named the way an automation lane names it (track, parameter), and a few things that have no lane:
namespace tk
{
constexpr int kLearnMute = -10, kLearnSolo = -11, kLearnSend = -20;      // of a track (or the mute of a rack); kLearnSend - r: its send to rack r
constexpr int kLearnTransport = -9000;                                    // as the track: parameter 0 play / stop, 1 record, 2 loop pattern, 3 metronome
inline bool learnIsSwitch (int track, int param) { return track == kLearnTransport || param == kLearnMute || param == kLearnSolo; }

namespace midilearn
{
struct Hook   // set once by the main window
{
    std::function<void (int track, int param)> arm, forget, automate;
    std::function<juce::String (int track, int param)> bound;     // the control that moves it now (empty: none)
};
inline Hook& hook() { static Hook h; return h; }

inline juce::String controlName (const MidiBind& b)
{
    return (b.note ? "Note " + juce::MidiMessage::getMidiNoteName (b.num, true, true, 4) : "CC " + juce::String (b.num)) + (b.chan != 1 ? " (channel " + juce::String (b.chan) + ")" : juce::String());
}
// two entries of a menu, ids id and id + 1
inline void add (juce::PopupMenu& m, int id, int track, int param, const juce::String& what = {})
{
    if (! hook().arm) return;
    const auto b = hook().bound ? hook().bound (track, param) : juce::String();
    const auto w = what.isEmpty() ? juce::String() : " for " + what;
    m.addItem (id, "MIDI learn" + w + (b.isEmpty() ? "..." : "... (now " + b + ")"));
    if (b.isNotEmpty()) m.addItem (id + 1, "Forget " + b);
}
inline bool chosen (int result, int id, int track, int param)
{
    if (result == id) { if (hook().arm) hook().arm (track, param); return true; }
    if (result == id + 1) { if (hook().forget) hook().forget (track, param); return true; }
    return false;
}
// the menu of a fader, a dial or a button of the mixer and the racks
inline void menu (juce::Component& at, const juce::String& name, int track, int param, bool canAutomate)
{
    juce::PopupMenu m; m.addSectionHeader (name);
    if (canAutomate) m.addItem (1, "Automate...", hook().automate != nullptr);
    add (m, 2, track, param);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&at).withMousePosition(), [track, param] (int r) { if (r == 1 && hook().automate) hook().automate (track, param); else chosen (r, 2, track, param); });
}
}

// a slider and a button with a menu on the right mouse button (which does not move or press them)
struct LearnSlider : juce::Slider
{
    std::function<void()> onMenu;
    void mouseDown (const juce::MouseEvent& e) override { quiet = e.mods.isPopupMenu() && onMenu != nullptr; if (quiet) onMenu(); else juce::Slider::mouseDown (e); }
    void mouseDrag (const juce::MouseEvent& e) override { if (! quiet) juce::Slider::mouseDrag (e); }
    void mouseUp (const juce::MouseEvent& e) override { if (! quiet) juce::Slider::mouseUp (e); quiet = false; }
private:
    bool quiet = false;
};
struct LearnButton : juce::TextButton
{
    std::function<void()> onMenu;
    void mouseDown (const juce::MouseEvent& e) override { quiet = e.mods.isPopupMenu() && onMenu != nullptr; if (quiet) onMenu(); else juce::TextButton::mouseDown (e); }
    void mouseDrag (const juce::MouseEvent& e) override { if (! quiet) juce::TextButton::mouseDrag (e); }
    void mouseUp (const juce::MouseEvent& e) override { if (! quiet) juce::TextButton::mouseUp (e); quiet = false; }
private:
    bool quiet = false;
};

// Window > MIDI controllers: what was learned, and the way to learn a control of a plug-in
class MidiMapPanel : public juce::Component, private juce::ListBoxModel, private juce::Timer
{
public:
    std::function<juce::String (int, int)> nameOf;          // what a setting is called
    std::function<juce::String()> state;                    // what is being learned now (empty: nothing)
    std::function<void (bool)> onPlugin;                    // learn the control of a plug-in that is touched next
    std::function<bool()> waitsForPlugin;
    std::function<void (int)> onTransport;                  // learn a button for play, record ...
    std::function<void()> onStop;

    explicit MidiMapPanel (Song& s) : song (s)
    {
        list.setModel (this); list.setRowHeight (30); addAndMakeVisible (list);
        plugBtn.setButtonText ("Learn a control of a plug-in"); plugBtn.setClickingTogglesState (true);
        plugBtn.setTooltip ("Then move a control in the window of a plug-in, and after that a knob on the MIDI controller");
        plugBtn.onClick = [this] { if (onPlugin) onPlugin (plugBtn.getToggleState()); timerCallback(); };
        transBtn.setButtonText ("Learn a button for...");
        transBtn.onClick = [this]
        {
            juce::PopupMenu m; int id = 1; for (auto* n : { "Play / stop", "Record mode", "Loop the pattern", "Click" }) m.addItem (id++, n);
            juce::Component::SafePointer<MidiMapPanel> safe (this);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&transBtn), [safe] (int r) { if (safe != nullptr && r > 0 && safe->onTransport) safe->onTransport (r - 1); });
        };
        clearBtn.setButtonText ("Forget all"); clearBtn.onClick = [this] { { const juce::ScopedLock sl (song.lock); song.midiMap.clear(); } timerCallback(); };
        for (auto* b : { &plugBtn, &transBtn, &clearBtn }) { b->setWantsKeyboardFocus (false); addAndMakeVisible (*b); }
        setSize (600, 430); startTimerHz (8); timerCallback();
    }
    ~MidiMapPanel() override { if (onStop) onStop(); }
    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme(); g.fillAll (th.card);
        auto r = getLocalBounds().reduced (16, 12);
        g.setColour (th.text); g.setFont (uiFont (13.0f));
        g.drawFittedText ("Right-click a fader, a dial or a button (mixer, effects, synth) and choose MIDI learn, then move a knob on the controller. Play and record: the button below. The map is kept in the song.", r.removeFromTop (38), juce::Justification::topLeft, 2, 1.0f);
        const auto s = state ? state() : juce::String();
        g.setColour (s.isEmpty() ? th.textDim : th.accent); g.setFont (uiFont (13.0f, s.isNotEmpty()));
        g.drawFittedText (s.isEmpty() ? juce::String ("The sustain pedal (CC 64) holds notes, the modulation wheel (CC 1) gives vibrato; plug-ins get both.") : s, r.removeFromTop (22), juce::Justification::centredLeft, 1);
        if (song.midiMap.empty()) { g.setColour (th.textDim); g.drawText ("Nothing learned yet", list.getBounds(), juce::Justification::centred); }
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (16, 12); r.removeFromTop (66);
        auto b = r.removeFromBottom (30); plugBtn.setBounds (b.removeFromLeft (220)); b.removeFromLeft (8); transBtn.setBounds (b.removeFromLeft (180)); clearBtn.setBounds (b.removeFromRight (110)); r.removeFromBottom (10);
        list.setBounds (r);
    }
private:
    int getNumRows() override { return (int) song.midiMap.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool) override
    {
        if (row >= (int) song.midiMap.size()) return;
        const auto th = Config::get().theme(); const auto& b = song.midiMap[(size_t) row];
        g.setColour (th.panel); sqFill (g, juce::Rectangle<float> (0.0f, 2.0f, (float) w, (float) h - 4.0f), 7.0f);
        g.setColour (th.accent); g.setFont (uiFont (13.0f, true)); g.drawText (midilearn::controlName (b), 12, 0, 150, h, juce::Justification::centredLeft);
        g.setColour (th.text); g.setFont (uiFont (13.0f)); g.drawText (nameOf ? nameOf (b.track, b.param) : juce::String(), 168, 0, w - 168 - 44, h, juce::Justification::centredLeft);
        g.setColour (th.textDim); const float cx = (float) w - 20.0f, cy = (float) h * 0.5f;
        g.drawLine (cx - 4, cy - 4, cx + 4, cy + 4, 1.6f); g.drawLine (cx - 4, cy + 4, cx + 4, cy - 4, 1.6f);
    }
    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (row < 0 || row >= (int) song.midiMap.size() || e.x < list.getWidth() - 44) return;
        { const juce::ScopedLock sl (song.lock); song.midiMap.erase (song.midiMap.begin() + row); }
        timerCallback();
    }
    juce::String getTooltipForRow (int) override { return "Click the cross to forget this control"; }
    void timerCallback() override
    {
        list.updateContent(); list.repaint(); repaint();
        if (waitsForPlugin) plugBtn.setToggleState (waitsForPlugin(), juce::dontSendNotification);
        clearBtn.setEnabled (! song.midiMap.empty());
    }
    Song& song;
    juce::ListBox list;
    juce::TextButton plugBtn, transBtn, clearBtn;
};
}
