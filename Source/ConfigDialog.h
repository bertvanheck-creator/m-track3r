#pragma once
#include "Config.h"
#include "Shortcuts.h"
#include "ColourPick.h"
#include "KeyPressure.h"
#include <functional>

namespace tk
{
// A vertical stack of toggles bound to Config bools, plus optional extra components laid out below.
class OptionsPage : public juce::Component
{
public:
    explicit OptionsPage (std::function<void()> changed) : onChanged (std::move (changed)) {}

    juce::ToggleButton& addToggle (const juce::String& text, bool& ref)
    {
        auto t = std::make_unique<juce::ToggleButton> (text);
        t->setToggleState (ref, juce::dontSendNotification);
        t->onClick = [this, tp = t.get(), &ref] { ref = tp->getToggleState(); onChanged(); };
        addAndMakeVisible (*t);
        toggles.push_back (std::move (t));
        return *toggles.back();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12, 10);
        for (auto& t : toggles) t->setBounds (r.removeFromTop (24));
        layoutExtras (r.withTrimmedTop (8));
    }

protected:
    virtual void layoutExtras (juce::Rectangle<int>) {}
    std::function<void()> onChanged;
    std::vector<std::unique_ptr<juce::ToggleButton>> toggles;
};

class GeneralPage : public OptionsPage
{
public:
    explicit GeneralPage (std::function<void()> changed) : OptionsPage (std::move (changed))
    {
        auto& c = Config::get();
        addToggle ("Keyjazz (play notes while not editing)", c.keyjazz);
        addToggle ("Play after loading a module", c.playAfterLoad);
        addToggle ("Confirm overwriting", c.confirmOverwrite);
        addToggle ("Autosave every 2 minutes (and offer to restore after a crash)", c.autosave);
        addToggle ("Preview samples when selecting them in the sample browser", c.previewSamples);
        addToggle ("Detect the BPM of a loop when loading a sample and sync it to the song tempo (stretching it without changing the pitch)", c.autoSyncBpm);
        addToggle ("Sample browser: open in the indexed library (filter by kind, key, BPM). It follows the view you used last; switching views in the browser changes it", c.indexedBrowser);
        setupPath (samplesEd, samplesBrowse, samplesLbl, "Samples:", c.samplePath);
        setupPath (songsEd, songsBrowse, songsLbl, "Modules:", c.songPath);
        setupPath (vst2Ed, vst2Browse, vst2Lbl, "VST / VST2 folders:", c.vst2Paths, true);
        setupPath (vst3Ed, vst3Browse, vst3Lbl, "VST3 folders:", c.vst3Paths, true);
        setupPath (clapEd, clapBrowse, clapLbl, "CLAP folders:", c.clapPaths, true);
        hint.setText ("Plug-in folders: several folders are separated by ;  - Browse adds one. Use Instrument > Scan for new plug-ins afterwards.", juce::dontSendNotification);
        hint.setFont (juce::FontOptions (12.0f));
        hint.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (hint);
    }

protected:
    void layoutExtras (juce::Rectangle<int> r) override
    {
        for (auto row : { std::make_tuple (&samplesLbl, &samplesEd, &samplesBrowse), std::make_tuple (&songsLbl, &songsEd, &songsBrowse),
                          std::make_tuple (&vst2Lbl, &vst2Ed, &vst2Browse), std::make_tuple (&vst3Lbl, &vst3Ed, &vst3Browse),
                          std::make_tuple (&clapLbl, &clapEd, &clapBrowse) })
        {
            auto line = r.removeFromTop (26);
            std::get<0> (row)->setBounds (line.removeFromLeft (100));
            std::get<2> (row)->setBounds (line.removeFromRight (80));
            std::get<1> (row)->setBounds (line.reduced (4, 0));
            r.removeFromTop (6);
        }
        hint.setBounds (r.removeFromTop (48));
    }

private:
    void setupPath (juce::TextEditor& ed, juce::TextButton& br, juce::Label& lbl, const juce::String& label, juce::String& ref, bool append = false)
    {
        lbl.setText (label, juce::dontSendNotification);
        ed.setText (ref, false);
        ed.onTextChange = [this, &ed, &ref] { ref = ed.getText(); onChanged(); };
        br.setButtonText ("Browse...");
        br.onClick = [this, &ed, &ref, append]
        {
            chooser = std::make_unique<juce::FileChooser> ("Select folder", append ? juce::File() : juce::File (ref));
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                  [this, &ed, &ref, append] (const juce::FileChooser& fc)
            {
                if (fc.getResult() == juce::File()) return;
                const auto dir = fc.getResult().getFullPathName();
                if (append) ref = ref.trim().isEmpty() ? dir : (ref.trim().endsWithChar (';') ? ref.trim() + dir : ref.trim() + ";" + dir);
                else ref = dir;
                ed.setText (ref, false); onChanged();
            });
        };
        addAndMakeVisible (lbl);
        addAndMakeVisible (ed);
        addAndMakeVisible (br);
    }

    juce::Label samplesLbl, songsLbl, vst2Lbl, vst3Lbl, clapLbl, hint;
    juce::TextEditor samplesEd, songsEd, vst2Ed, vst3Ed, clapEd;
    juce::TextButton samplesBrowse, songsBrowse, vst2Browse, vst3Browse, clapBrowse;
    std::unique_ptr<juce::FileChooser> chooser;
};

class AudioPage : public OptionsPage
{
public:
    AudioPage (juce::AudioDeviceManager& dm, std::function<void()> changed) : OptionsPage (std::move (changed)),
        selector (dm, 0, 0, 2, 2, false, false, true, false)
    {
        addAndMakeVisible (selector);
        addToggle ("Soft clipping instead of hard clipping (songs without the new sound)", Config::get().softClip);
        addToggle ("Remove DC offset from the output (5 Hz filter, also used when exporting)", Config::get().dcFilter);
        outLbl.setText ("Output of songs with HQ on:", juce::dontSendNotification);
        outBox.addItemList ({ "Limiter at -0.3 dB true peak (leaves everything below it alone)", "Soft clipping (colours loud sound)", "Hard clipping (nothing but the edge)" }, 1);
        outBox.setSelectedId (Config::get().outMode + 1, juce::dontSendNotification);
        outBox.setTooltip ("What keeps a loud mix inside full scale, while playing and when exporting. HQ is the switch beside the song title.");
        outBox.onChange = [this] { Config::get().outMode = juce::jmax (0, outBox.getSelectedId() - 1); onChanged(); };
        addAndMakeVisible (outLbl); addAndMakeVisible (outBox);
        metroLbl.setText ("Metronome volume:", juce::dontSendNotification);
        metroLbl.setTooltip ("The click of the Click switch in the top bar. It only goes to the speakers and is never part of an export, bounce or freeze.");
        metroVol.setSliderStyle (juce::Slider::LinearHorizontal);
        metroVol.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 22);
        metroVol.setRange (0.0, 1.0, 0.01);
        metroVol.setValue (Config::get().metroVol, juce::dontSendNotification);
        metroVol.onValueChange = [this] { Config::get().metroVol = (float) metroVol.getValue(); onChanged(); };
        addAndMakeVisible (metroLbl);
        addAndMakeVisible (metroVol);
    }

protected:
    void layoutExtras (juce::Rectangle<int> r) override
    {
        auto line = r.removeFromTop (26);
        metroLbl.setBounds (line.removeFromLeft (140));
        metroVol.setBounds (line.removeFromLeft (320));
        r.removeFromTop (4);
        line = r.removeFromTop (26);
        outLbl.setBounds (line.removeFromLeft (190));
        outBox.setBounds (line.removeFromLeft (430));
        selector.setBounds (r.withTrimmedTop (6));
    }

private:
    juce::AudioDeviceSelectorComponent selector;
    juce::Label metroLbl, outLbl;
    juce::Slider metroVol;
    juce::ComboBox outBox;
};

class MidiPage : public OptionsPage
{
public:
    MidiPage (juce::AudioDeviceManager& dm, std::function<void()> changed) : OptionsPage (std::move (changed)), manager (dm)
    {
        addToggle ("Record velocity into the volume column", Config::get().recordVelocity);
        header.setText ("MIDI inputs:", juce::dontSendNotification);
        addAndMakeVisible (header);
        for (auto& d : juce::MidiInput::getAvailableDevices())
        {
            auto t = std::make_unique<juce::ToggleButton> (d.name);
            t->setToggleState (manager.isMidiInputDeviceEnabled (d.identifier), juce::dontSendNotification);
            t->onClick = [this, tp = t.get(), d]
            {
                manager.setMidiInputDeviceEnabled (d.identifier, tp->getToggleState());
                auto& list = Config::get().midiInputs;
                list.removeString (d.identifier);
                if (tp->getToggleState()) list.add (d.identifier);
                onChanged();
            };
            addAndMakeVisible (*t);
            devices.push_back (std::move (t));
        }
        if (devices.empty())
        {
            header.setText ("MIDI inputs: none found", juce::dontSendNotification);
        }

        // MPE controllers (Seaboard, LinnStrument, Osmose, Sensel Morph ...): every note on its own channel with its own bend, pressure and slide
        auto& c = Config::get();
        auto setupCombo = [this] (juce::Label& l, const juce::String& text, juce::ComboBox& cb, const juce::StringArray& items, int& ref, int base)
        {
            l.setText (text, juce::dontSendNotification); addAndMakeVisible (l);
            cb.addItemList (items, 1); cb.setSelectedId (ref - base + 1, juce::dontSendNotification);
            cb.onChange = [this, &cb, &ref, base] { ref = cb.getSelectedId() - 1 + base; onChanged(); };
            addAndMakeVisible (cb);
        };
        auto setupSlider = [this] (juce::Label& l, const juce::String& text, juce::Slider& sl, int& ref)
        {
            l.setText (text, juce::dontSendNotification); addAndMakeVisible (l);
            sl.setSliderStyle (juce::Slider::LinearHorizontal); sl.setTextBoxStyle (juce::Slider::TextBoxRight, false, 50, 22);
            sl.setRange (1, 96, 1); sl.setValue (ref, juce::dontSendNotification);
            sl.onValueChange = [this, &sl, &ref] { ref = (int) sl.getValue(); onChanged(); };
            addAndMakeVisible (sl);
        };
        setupCombo (mpeModeLbl, "MPE controller:", mpeModeBox, { "Off (plain MIDI)", "Auto (follow the controller)", "Lower zone (notes on channels 2-16)", "Upper zone (notes on channels 1-15)" }, c.mpeMode, 0);
        setupSlider (mpeBendLbl, "Bend range per note (semitones):", mpeBendSl, c.mpeBend);
        setupSlider (mpeMasterLbl, "Master bend / pitch wheel (semitones):", mpeMasterSl, c.mpeMaster);
        setupCombo (mpePressLbl, "Pressure controls:", mpePressBox, { "Nothing", "Volume", "Filter" }, c.mpePressure, 0);
        setupCombo (mpeSlideLbl, "Slide (CC 74) controls:", mpeSlideBox, { "Nothing", "Filter", "Volume" }, c.mpeSlide, 0);
        mpeHint.setText ("Every note an MPE controller plays follows its own pitch bend, pressure and slide while the key is down. Synth instruments use all three; sample instruments only bend and volume; "
                         "plug-in instruments get the MPE messages themselves (the zone is announced first). With Auto, a controller that announces its zone is followed and other keyboards play as before. "
                         "A pitch wheel on an ordinary keyboard bends the playing notes by the master range.", juce::dontSendNotification);
        mpeHint.setFont (juce::FontOptions (12.0f)); mpeHint.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (mpeHint);
    }
    void visibilityChanged() override { if (isVisible()) mpePressBox.setSelectedId (Config::get().mpePressure + 1, juce::dontSendNotification); }   // (the Key pressure page has the same box)

protected:
    void layoutExtras (juce::Rectangle<int> r) override
    {
        auto row = [&r] (juce::Label& l, juce::Component& c)
        {
            auto line = r.removeFromTop (26);
            l.setBounds (line.removeFromLeft (250)); c.setBounds (line.removeFromLeft (330)); r.removeFromTop (4);
        };
        r.removeFromTop (8);
        header.setBounds (r.removeFromTop (22));
        for (auto& d : devices) d->setBounds (r.removeFromTop (24));
        r.removeFromTop (12);
        row (mpeModeLbl, mpeModeBox); row (mpeBendLbl, mpeBendSl); row (mpeMasterLbl, mpeMasterSl); row (mpePressLbl, mpePressBox); row (mpeSlideLbl, mpeSlideBox);
        mpeHint.setBounds (r.removeFromTop (84));
    }

private:
    juce::AudioDeviceManager& manager;
    juce::Label header;
    std::vector<std::unique_ptr<juce::ToggleButton>> devices;
    juce::Label mpeModeLbl, mpeBendLbl, mpeMasterLbl, mpePressLbl, mpeSlideLbl, mpeHint;
    juce::ComboBox mpeModeBox, mpePressBox, mpeSlideBox;
    juce::Slider mpeBendSl, mpeMasterSl;
};

// Key pressure of a Hall-effect computer keyboard (0.3.269). The picture at the bottom shows the note key that is held now: how deep it is and what comes out.
class KeyPressurePage : public OptionsPage, private juce::Timer
{
public:
    KeyPressurePage (KeyPressureReader& r, std::function<void()> changed) : OptionsPage (std::move (changed)), reader (r)
    {
        auto& c = Config::get();
        addToggle ("Velocity from how fast a note key goes down (a note then starts some 5 ms later)", c.keyStrike);
        auto combo = [this] (juce::Label& l, const juce::String& text, juce::ComboBox& cb, const juce::StringArray& items, int& ref)
        {
            l.setText (text, juce::dontSendNotification); addAndMakeVisible (l);
            cb.addItemList (items, 1); cb.setSelectedId (ref + 1, juce::dontSendNotification);
            cb.onChange = [this, &cb, &ref] { ref = juce::jmax (0, cb.getSelectedId() - 1); onChanged(); refresh(); };
            addAndMakeVisible (cb);
        };
        auto slider = [this] (juce::Label& l, const juce::String& text, juce::Slider& sl, float& ref, double lo, double hi, double step, const juce::String& suffix, double middle)
        {
            l.setText (text, juce::dontSendNotification); addAndMakeVisible (l);
            sl.setSliderStyle (juce::Slider::LinearHorizontal); sl.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 22);
            sl.setRange (lo, hi, step); sl.setTextValueSuffix (suffix); sl.setValue (ref, juce::dontSendNotification); sl.setDoubleClickReturnValue (true, middle);
            sl.onValueChange = [this, &sl, &ref] { ref = (float) sl.getValue(); onChanged(); };
            addAndMakeVisible (sl);
        };
        combo (modeLbl, "Key pressure:", modeBox, { "Off", "After the strike (playing leaves the sound alone)", "Depth of the key (pushed home = full)" }, c.keyPress);
        slider (startLbl, "Begins at:", startSl, c.keyPressStart, 0.8, 3.0, 0.1, " mm", 1.5);
        slider (curveLbl, "Curve (1 = straight, higher = later):", curveSl, c.keyPressCurve, 0.4, 2.5, 0.05, {}, 1.0);
        combo (toLbl, "Pressure controls (also for MPE):", toBox, { "Nothing", "Volume", "Filter" }, c.mpePressure);
        combo (outLbl, "Plug-ins and hardware get:", outBox, { "Nothing", "Channel aftertouch (the deepest key counts)", "Polyphonic aftertouch (each note its own)" }, c.keyPressOut);
        hint.setText ("For a Keychron K10 HE (ISO) on its USB cable, on Windows. The note keys of the computer keyboard then have pressure, per note. After the strike: play as always, then let the key up a "
                      "little and push it down again, or strike it halfway and push on. While recording, the pressure goes into the pattern. Switch Rapid Trigger off for the note keys in the Keychron "
                      "software: with it on, a key that comes up a little ends its note. Velocity is kept in recorded notes when \"Record velocity into the volume column\" is on (MIDI page). The keyboard is only read; nothing in it is changed.", juce::dontSendNotification);
        hint.setFont (juce::FontOptions (12.0f)); hint.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (hint);
        refresh();
    }
    ~KeyPressurePage() override { stopTimer(); reader.follow (1, {}); }

    void visibilityChanged() override
    {
        if (isVisible()) { toBox.setSelectedId (Config::get().mpePressure + 1, juce::dontSendNotification); startTimerHz (30); }   // (the MIDI page has the same box)
        else { stopTimer(); reader.follow (1, {}); }
    }
    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        auto r = meter.toFloat();
        g.setColour (th.field); g.fillRoundedRectangle (r, 5.0f);
        auto top = meter.reduced (12, 8);
        g.setFont (13.0f); g.setColour (reader.connected() ? th.accent2 : th.textDim);
        auto head = top.removeFromTop (18);
        g.drawText (stateText(), head, juce::Justification::centredLeft, true);
        g.setColour (th.text);
        g.drawText (key.isEmpty() ? juce::String ("Hold a note key") : key + "   " + juce::String ((float) deep / kKeyUnits, 1) + " mm   pressure " + juce::String (juce::roundToInt (out * 100.0f)) + " %", head, juce::Justification::centredRight, true);
        top.removeFromTop (8);
        auto bar = top.removeFromTop (14).toFloat();
        auto xOf = [&] (float mm) { return bar.getX() + bar.getWidth() * juce::jlimit (0.0f, 1.0f, mm / 4.1f); };
        g.setColour (th.window); g.fillRoundedRectangle (bar, 3.0f);
        g.setColour (th.textDim); g.fillRoundedRectangle (bar.withRight (xOf ((float) deep / kKeyUnits)), 3.0f);          // how deep
        top.removeFromTop (5);
        auto bar2 = top.removeFromTop (14).toFloat();
        g.setColour (th.window); g.fillRoundedRectangle (bar2, 3.0f);
        g.setColour (th.accent); g.fillRoundedRectangle (bar2.withWidth (bar2.getWidth() * out), 3.0f);                   // what comes out
        g.setColour (th.text); const float x = xOf (Config::get().keyPressStart); g.fillRect (x - 0.75f, bar.getY() - 3.0f, 1.5f, bar.getHeight() + 6.0f);   // where it begins
        g.setFont (11.0f); g.setColour (th.textDim);
        g.drawText ("Depth of the key (the mark: where pressure begins), and the pressure that comes out", top.removeFromTop (18), juce::Justification::centredLeft, true);
    }
    void testShow (const juce::String& k, int travel, float p) { stopTimer(); key = k; deep = travel; out = p; repaint(); }   // dev: for the pictures of the manual

protected:
    void layoutExtras (juce::Rectangle<int> r) override
    {
        auto row = [&r] (juce::Label& l, juce::Component& c)
        {
            auto line = r.removeFromTop (26);
            l.setBounds (line.removeFromLeft (250)); c.setBounds (line.removeFromLeft (330)); r.removeFromTop (4);
        };
        r.removeFromTop (4);
        row (modeLbl, modeBox); row (startLbl, startSl); row (curveLbl, curveSl); row (toLbl, toBox); row (outLbl, outBox);
        r.removeFromTop (10);
        meter = r.removeFromTop (96);
        r.removeFromTop (10);
        hint.setBounds (r.removeFromTop (100));
    }

private:
    juce::String stateText() const
    {
        const auto& c = Config::get();
       #if ! JUCE_WINDOWS
        return "Only on Windows for now";
       #endif
        if (c.keyPress == 0 && ! c.keyStrike) return "Off: the keyboard is not asked anything";
        return reader.connected() ? juce::String (KeyPressureReader::model) + " found" : juce::String ("No ") + KeyPressureReader::model + " on a USB cable";
    }
    void refresh()
    {
        const bool on = Config::get().keyPress != 0;
        for (juce::Component* c : std::initializer_list<juce::Component*> { &startLbl, &startSl, &curveLbl, &curveSl, &outLbl, &outBox }) { c->setEnabled (on); c->setAlpha (on ? 1.0f : 0.5f); }
        repaint();
    }
    void timerCallback() override
    {
        const auto& c = Config::get();
        std::vector<KeySpot> spots; std::vector<KeyTouch> now;
        if (reader.running() && juce::Process::isForegroundProcess())
        {
            juce::String chars, vks; noteKeys (chars, vks, c.keyLayout);
            for (int i = 0; i < vks.length() && now.size() < 6; ++i)
            {
                const int code = (int) vks[i];
                if (! juce::KeyPress::isKeyCurrentlyDown (code)) continue;
                KeyTouch t; t.code = code; t.spot = keySpotOfCode (code);
                for (auto& o : touches) if (o.code == code) t = o;
                if (t.spot.ok()) { spots.push_back (t.spot); now.push_back (t); }
            }
        }
        reader.follow (1, spots);
        touches = std::move (now);
        key = {}; deep = 0; out = 0.0f;
        for (auto& t : touches)
        {
            const int d = reader.travel (t.spot);
            t.feed (d, juce::Time::getMillisecondCounterHiRes(), juce::jmax (1, c.keyPress), c.keyPressStart, c.keyPressCurve);
            if (d >= deep) { deep = d; out = c.keyPress != 0 ? t.value : 0.0f; key = juce::String::charToString (juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) t.code)); }
        }
        repaint (meter);
    }

    KeyPressureReader& reader;
    juce::Label modeLbl, startLbl, curveLbl, toLbl, outLbl, hint;
    juce::ComboBox modeBox, toBox, outBox;
    juce::Slider startSl, curveSl;
    juce::Rectangle<int> meter;
    std::vector<KeyTouch> touches;
    juce::String key; int deep = 0; float out = 0.0f;
};

class DisplayPage : public OptionsPage
{
public:
    explicit DisplayPage (std::function<void()> changed) : OptionsPage (std::move (changed))
    {
        auto& c = Config::get();
        addToggle ("Show zeroes", c.showZeroes);
        addToggle ("Track numbering", c.trackNumbering);
        addToggle ("Show automation envelopes in the patterns", c.showAutomation);
        addToggle ("Keep the active row in the middle (MadTracker style)", c.centerRow);
        addToggle ("Hexadecimal", c.hex);
        addToggle ("Fading effect (dim rows off the beat)", c.fading);

        schemeLbl.setText ("Color scheme:", juce::dontSendNotification);
        scheme.addItemList (themeNames(), 1);
        scheme.setText (themeNames().contains (c.scheme) ? c.scheme : "Aurora", juce::dontSendNotification);
        scheme.onChange = [this] { Config::get().scheme = scheme.getText(); onChanged(); };
        kbLbl.setText ("Keyboard:", juce::dontSendNotification);
        kb.addItemList ({ "QWERTY", "AZERTY", "QWERTZ" }, 1);
        kb.setSelectedItemIndex (c.keyLayout, juce::dontSendNotification);
        kb.onChange = [this] { Config::get().keyLayout = kb.getSelectedItemIndex(); onChanged(); };
        fpsLbl.setText ("Refresh rate (fps):", juce::dontSendNotification);
        fps.setRange (0, 480, 1);
        fps.textFromValueFunction = [] (double v) { return v < 1.0 ? juce::String ("Auto") : juce::String ((int) v); };
        fps.setValue (c.fps, juce::dontSendNotification);
        fps.setTextBoxStyle (juce::Slider::TextBoxRight, false, 44, 20);
        fps.onValueChange = [this] { Config::get().fps = (int) fps.getValue(); onChanged(); };
        scaleLbl.setText ("UI scale (layout + text):", juce::dontSendNotification);
        scale.setRange (70, 200, 5);
        scale.setValue (c.uiScale * 100.0, juce::dontSendNotification);
        scale.setTextValueSuffix (" %");
        scale.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 20);
        scale.setDoubleClickReturnValue (true, 100.0);
        // applied when the slider is released (rescaling while dragging would move the slider under the mouse)
        auto applyScale = [this]
        {
            Config::get().uiScale = (float) (scale.getValue() / 100.0);
            juce::Desktop::getInstance().setGlobalScaleFactor (Config::get().uiScale);
            onChanged();
        };
        scale.onDragEnd = applyScale;
        scale.onValueChange = [this, applyScale] { if (! scale.isMouseButtonDown()) applyScale(); };
        topLbl.setText ("Top bar + panels size:", juce::dontSendNotification);
        top.setRange (70, 160, 5);
        top.setValue (c.topScale * 100.0, juce::dontSendNotification);
        top.setTextValueSuffix (" %");
        top.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 20);
        top.setDoubleClickReturnValue (true, 100.0);
        top.onValueChange = [this] { Config::get().topScale = (float) (top.getValue() / 100.0); onChanged(); };
        auto setupS = [this] (juce::Label& l, juce::Slider& sl, const char* text, double lo, double hi, float Config::* field)
        {
            l.setText (text, juce::dontSendNotification);
            sl.setRange (lo, hi, 5);
            sl.setValue (Config::get().*field * 100.0, juce::dontSendNotification);
            sl.setTextValueSuffix (" %");
            sl.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 20);
            sl.setDoubleClickReturnValue (true, 100.0);
            sl.onValueChange = [this, &sl, field] { Config::get().*field = (float) (sl.getValue() / 100.0); onChanged(); };
            addAndMakeVisible (l); addAndMakeVisible (sl);
        };
        setupS (tfLbl, tf, "Top bar font size:", 70, 200, &Config::topFont);
        setupS (rhLbl, rh, "Track row height:", 70, 250, &Config::rowScale);
        setupS (pfLbl, pf, "Track font size:", 70, 250, &Config::patFont);
        rowLbl.setText ("Active row color:", juce::dontSendNotification);
        beatLbl.setText ("LPB marked line color:", juce::dontSendNotification);
        auto setup = [this] (ColourSwatch& btn, juce::TextButton& reset, juce::uint32 Config::* field, bool isBand)
        {
            btn.colour = [isBand] { const auto t = Config::get().theme(); return isBand ? t.band : t.patBeat; };
            btn.onClick = [this, &btn, field, isBand]
            {
                struct Picker : juce::Component, juce::ChangeListener
                {
                    juce::ColourSelector sel { juce::ColourSelector::showColourspace | juce::ColourSelector::showSliders | juce::ColourSelector::showColourAtTop };
                    std::function<void (juce::Colour)> done;
                    Picker (juce::Colour c) { sel.setCurrentColour (c, juce::dontSendNotification); sel.addChangeListener (this); addAndMakeVisible (sel); setSize (260, 300); }
                    ~Picker() override { sel.removeChangeListener (this); }
                    void resized() override { sel.setBounds (getLocalBounds()); }
                    void changeListenerCallback (juce::ChangeBroadcaster*) override { if (done) done (sel.getCurrentColour().withAlpha (1.0f)); }
                };
                const auto th = Config::get().theme();
                auto* pk = new Picker (isBand ? th.band : th.patBeat);
                pk->done = [this, field] (juce::Colour c) { Config::get().*field = c.getARGB(); updateSwatch(); onChanged(); };
                juce::CallOutBox::launchAsynchronously (std::unique_ptr<juce::Component> (pk), btn.getScreenBounds(), nullptr);
            };
            reset.setButtonText ("Default");
            reset.onClick = [this, field] { Config::get().*field = 0; updateSwatch(); onChanged(); };
        };
        setup (rowBtn, rowReset, &Config::rowColour, true);
        setup (beatBtn, beatReset, &Config::beatColour, false);
        patBgLbl.setText ("Pattern background:", juce::dontSendNotification);
        patBg.addItemList ({ "The scheme's own", "Dark", "Light" }, 1);
        patBg.setSelectedItemIndex (c.patternBg, juce::dontSendNotification);
        patBg.onChange = [this] { Config::get().patternBg = patBg.getSelectedItemIndex(); updateSwatch(); onChanged(); };
        chordLbl.setText ("Piano roll chord color:", juce::dontSendNotification);
        chordBtn.colour = [] { return Config::get().chordTint(); };
        chordBtn.onClick = [this] { launchColourPicker (chordBtn, Config::get().chordTint(), [this] (juce::Colour col) { Config::get().setOwnColour ("chordTint", col); chordBtn.repaint(); onChanged(); }); };
        chordReset.setButtonText ("Default");
        chordReset.onClick = [this] { Config::get().chordColour = 0; Config::get().clearOwnColour ("chordTint"); chordBtn.repaint(); onChanged(); };
        for (juce::Component* k : std::initializer_list<juce::Component*> { &patBgLbl, &patBg, &chordLbl, &chordBtn, &chordReset }) addAndMakeVisible (k);
        for (juce::Component* k : std::initializer_list<juce::Component*> { &schemeLbl, &scheme, &kbLbl, &kb, &fpsLbl, &fps, &scaleLbl, &scale, &topLbl, &top, &rowLbl, &rowBtn, &rowReset, &beatLbl, &beatBtn, &beatReset })
            addAndMakeVisible (k);
        updateSwatch();
    }

protected:
    void layoutExtras (juce::Rectangle<int> r) override
    {
        auto a = r.removeFromTop (26);
        schemeLbl.setBounds (a.removeFromLeft (120));
        scheme.setBounds (a.removeFromLeft (180));
        a.removeFromLeft (24);
        kbLbl.setBounds (a.removeFromLeft (80));
        kb.setBounds (a.removeFromLeft (120));
        r.removeFromTop (8);
        auto b = r.removeFromTop (26);
        fpsLbl.setBounds (b.removeFromLeft (140));
        fps.setBounds (b.removeFromLeft (260));
        r.removeFromTop (8);
        auto d = r.removeFromTop (26);
        scaleLbl.setBounds (d.removeFromLeft (140));
        scale.setBounds (d.removeFromLeft (260));
        r.removeFromTop (8);
        auto tp = r.removeFromTop (26);
        topLbl.setBounds (tp.removeFromLeft (140));
        top.setBounds (tp.removeFromLeft (260));
        r.removeFromTop (8);
        for (auto row : { std::make_pair (&tfLbl, &tf), std::make_pair (&rhLbl, &rh), std::make_pair (&pfLbl, &pf) })
        {
            auto q = r.removeFromTop (26);
            row.first->setBounds (q.removeFromLeft (140));
            row.second->setBounds (q.removeFromLeft (260));
            r.removeFromTop (8);
        }
        auto e = r.removeFromTop (26);
        rowLbl.setBounds (e.removeFromLeft (140));
        rowBtn.setBounds (e.removeFromLeft (150));
        e.removeFromLeft (8);
        rowReset.setBounds (e.removeFromLeft (80));
        r.removeFromTop (8);
        auto f = r.removeFromTop (26);
        beatLbl.setBounds (f.removeFromLeft (140));
        beatBtn.setBounds (f.removeFromLeft (150));
        f.removeFromLeft (8);
        beatReset.setBounds (f.removeFromLeft (80));
        r.removeFromTop (8);
        auto h = r.removeFromTop (26);
        chordLbl.setBounds (h.removeFromLeft (140));
        chordBtn.setBounds (h.removeFromLeft (150));
        h.removeFromLeft (8);
        chordReset.setBounds (h.removeFromLeft (80));
        r.removeFromTop (8);
        auto i = r.removeFromTop (26);
        patBgLbl.setBounds (i.removeFromLeft (140));
        patBg.setBounds (i.removeFromLeft (180));
    }

private:
    void updateSwatch()
    {
        rowBtn.repaint(); beatBtn.repaint(); chordBtn.repaint();
    }
    juce::Label kbLbl;
    juce::ComboBox kb;
    juce::Label schemeLbl, fpsLbl, scaleLbl, rowLbl, beatLbl, topLbl, tfLbl, rhLbl, pfLbl;
    juce::TextButton rowReset, beatReset, chordReset;
    ColourSwatch rowBtn, beatBtn;
    juce::Label patBgLbl, chordLbl;
    juce::ComboBox patBg;
    ColourSwatch chordBtn;
    juce::ComboBox scheme;
    juce::Slider fps, scale, top, tf, rh, pf;
};

// Every rebindable command with its key. Double-click (or Set key) then press the new combination.
class ShortcutsPage : public juce::Component, private juce::ListBoxModel
{
public:
    explicit ShortcutsPage (std::function<void()> changed) : onChanged (std::move (changed))
    {
        setWantsKeyboardFocus (true);
        filter.setTextToShowWhenEmpty ("Filter commands...", Config::get().theme().textDim);
        filter.onTextChange = [this] { rebuild(); };
        list.setModel (this);
        list.setRowHeight (26);
        info.setJustificationType (juce::Justification::centredLeft);
        setBtn.setButtonText ("Set key");
        clearBtn.setButtonText ("Clear");
        resetBtn.setButtonText ("Default");
        resetAllBtn.setButtonText ("Reset all");
        setBtn.onClick = [this] { startCapture(); };
        clearBtn.onClick = [this] { if (auto* e = current()) { Shortcuts::get().clear (e->id); changedKeys ("Cleared " + e->label); } };
        resetBtn.onClick = [this] { if (auto* e = current()) { Shortcuts::get().reset (e->id); changedKeys ("Restored the default for " + e->label); } };
        resetAllBtn.onClick = [this] { Shortcuts::get().resetAll(); changedKeys ("All shortcuts restored to their defaults"); };
        for (juce::Component* c : std::initializer_list<juce::Component*> { &filter, &list, &info, &setBtn, &clearBtn, &resetBtn, &resetAllBtn })
            addAndMakeVisible (c);
        rebuild();
        info.setText ("Select a command, then Set key (or double-click it) and press the new key combination.", juce::dontSendNotification);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 8);
        auto top = r.removeFromTop (26);
        resetAllBtn.setBounds (top.removeFromRight (90));
        filter.setBounds (top.reduced (0, 0).withTrimmedRight (6));
        r.removeFromTop (6);
        auto bottom = r.removeFromBottom (28);
        resetBtn.setBounds (bottom.removeFromRight (80).reduced (2, 0));
        clearBtn.setBounds (bottom.removeFromRight (70).reduced (2, 0));
        setBtn.setBounds (bottom.removeFromRight (80).reduced (2, 0));
        info.setBounds (r.removeFromBottom (22));
        list.setBounds (r);
        info.setBounds (info.getBounds());
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (captureId.isEmpty()) return false;
        if (key == juce::KeyPress (juce::KeyPress::escapeKey))
        {
            captureId = {};
            info.setText ("Cancelled", juce::dontSendNotification);
            list.repaint();
            return true;
        }
        const auto id = captureId;
        captureId = {};
        const auto stolen = Shortcuts::get().assign (id, key);
        const auto* e = Shortcuts::get().byId (id);
        changedKeys ((e ? e->label : id) + " = " + Shortcuts::describe (key) + (stolen.isNotEmpty() ? "   (taken away from " + stolen + ")" : juce::String()));
        return true;
    }

    void focusLost (FocusChangeType) override
    {
        if (captureId.isNotEmpty() && ! hasKeyboardFocus (true)) { captureId = {}; list.repaint(); }
    }

private:
    const ShortcutEntry* current() const
    {
        const int row = list.getSelectedRow();
        return row >= 0 && row < (int) shown.size() ? shown[(size_t) row] : nullptr;
    }

    void rebuild()
    {
        const auto q = filter.getText().trim().toLowerCase();
        shown.clear();
        for (auto& e : Shortcuts::get().entries())
            if (q.isEmpty() || (e.group + " " + e.label + " " + Shortcuts::describe (e.key)).toLowerCase().contains (q))
                shown.push_back (&e);
        list.updateContent();
        list.repaint();
    }

    void changedKeys (const juce::String& message)
    {
        info.setText (message, juce::dontSendNotification);
        list.repaint();
        if (onChanged) onChanged();
    }

    void startCapture()
    {
        if (auto* e = current())
        {
            captureId = e->id;
            info.setText ("Press the new key combination for \"" + e->label + "\"   (Esc cancels)", juce::dontSendNotification);
            grabKeyboardFocus();
            list.repaint();
        }
    }

    int getNumRows() override { return (int) shown.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (row < 0 || row >= (int) shown.size()) return;
        const auto& th = Config::get().theme();
        const auto& e = *shown[(size_t) row];
        if (selected) g.fillAll (th.accent.withAlpha (0.25f));
        else if (row % 2) g.fillAll (th.panel.withAlpha (0.5f));
        g.setFont (13.0f);
        g.setColour (th.textDim);
        g.drawText (e.group, 8, 0, 140, h, juce::Justification::centredLeft, true);
        g.setColour (th.text);
        g.drawText (e.label, 150, 0, w - 150 - 170, h, juce::Justification::centredLeft, true);
        auto box = juce::Rectangle<int> (w - 160, 3, 150, h - 6);
        const bool capturing = captureId == e.id;
        g.setColour (capturing ? th.accent : th.field);
        tk::sqFill (g, box.toFloat(), 4.0f);
        g.setColour (capturing ? th.accentText : e.key.isValid() ? th.accent2 : th.textDim);
        g.drawText (capturing ? juce::String ("press a key...") : e.key.isValid() ? Shortcuts::describe (e.key) : juce::String ("-"),
                    box, juce::Justification::centred, true);
    }

    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { list.selectRow (row); startCapture(); }
    void selectedRowsChanged (int) override { if (captureId.isNotEmpty() && (current() == nullptr || current()->id != captureId)) captureId = {}; list.repaint(); }

    std::function<void()> onChanged;
    juce::TextEditor filter;
    juce::ListBox list;
    juce::Label info;
    juce::TextButton setBtn, clearBtn, resetBtn, resetAllBtn;
    std::vector<const ShortcutEntry*> shown;
    juce::String captureId;
};

class ConfigDialog : public juce::TabbedComponent
{
public:
    ConfigDialog (juce::AudioDeviceManager& dm, KeyPressureReader& keys, std::function<void()> changed) : juce::TabbedComponent (juce::TabbedButtonBar::TabsAtTop)
    {
        const auto bg = juce::Colours::transparentBlack;
        addTab ("General", bg, new GeneralPage (changed), true);
        addTab ("Audio", bg, new AudioPage (dm, changed), true);
        addTab ("MIDI", bg, new MidiPage (dm, changed), true);
        addTab ("Key pressure", bg, new KeyPressurePage (keys, changed), true);
        addTab ("Display", bg, new DisplayPage (changed), true);
        addTab ("Shortcuts", bg, new ShortcutsPage (changed), true);
        setSize (640, 620);
    }
};
} // namespace tk
