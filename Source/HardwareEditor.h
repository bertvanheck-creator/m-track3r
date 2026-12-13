#pragma once
#include "Engine.h"
#include "Look.h"
#include "HardwareMidi.h"
#include "Config.h"

namespace tk
{
// The editor of an ext.Hardware instrument: which MIDI out port and channel it plays, how notes are sent (transpose, velocity, timing,
// humanise, gate), bank / program, MIDI clock, and the controller matrix: every route sends a CC (or pitch bend / aftertouch) whose value
// is driven by an LFO, a track's level / volume / pan, a song LFO, the note itself (velocity, key, a decay envelope) or the song position.
inline juce::String hwCcName (int cc)
{
    switch (cc)
    {
        case 0: return "Bank select"; case 1: return "Mod wheel"; case 2: return "Breath"; case 4: return "Foot"; case 5: return "Portamento time";
        case 7: return "Volume"; case 8: return "Balance"; case 10: return "Pan"; case 11: return "Expression"; case 12: return "Effect 1"; case 13: return "Effect 2";
        case 64: return "Sustain"; case 65: return "Portamento"; case 66: return "Sostenuto"; case 67: return "Soft pedal";
        case 70: return "Sound variation"; case 71: return "Resonance"; case 72: return "Release"; case 73: return "Attack"; case 74: return "Cutoff / brightness";
        case 75: return "Decay"; case 76: return "Vibrato rate"; case 77: return "Vibrato depth"; case 78: return "Vibrato delay";
        case 91: return "Reverb"; case 92: return "Tremolo"; case 93: return "Chorus"; case 94: return "Detune"; case 95: return "Phaser";
        case 120: return "All sound off"; case 121: return "Reset controllers"; case 123: return "All notes off";
        default: return cc >= 16 && cc <= 19 ? "General purpose " + juce::String (cc - 15) : cc >= 80 && cc <= 83 ? "General purpose " + juce::String (cc - 75) : juce::String();
    }
}

class HardwarePanel : public juce::Component, private juce::Timer
{
public:
    std::function<void()> onChanged;
    std::function<void()> onAudioSetup;   // the audio input was changed (the main window saves the audio settings)

    HardwarePanel (Song& s, Engine& e, HardwareMidi& h, juce::AudioDeviceManager& d, int instrument) : song (s), engine (e), hub (h), dm (d), inst (instrument)
    {
        const auto in = current();
        title.setFont (juce::Font (juce::FontOptions (16.0f, juce::Font::bold)));
        title.setText ("ext.Hardware  -  " + in.name + "   (instrument " + juce::String (inst).paddedLeft ('0', 2) + ")", juce::dontSendNotification);
        addAndMakeVisible (title);

        label (portLbl, "MIDI out port"); addAndMakeVisible (portBox);
        fillPorts();
        portBox.onChange = [this]
        {
            const int id = portBox.getSelectedId();
            const juce::String name = id <= 1 ? juce::String() : portNames[id - 2];
            edit ([&] (Instrument& i) { i.hwPort = name; });
        };
        refreshBtn.onClick = [this] { hub.reconnect(); fillPorts(); };
        refreshBtn.setTooltip ("Look for MIDI devices again (after plugging one in)");
        addAndMakeVisible (refreshBtn);
        addAndMakeVisible (statusLbl);
        statusLbl.setFont (juce::Font (juce::FontOptions (12.0f)));

        label (chanLbl, "Channel");
        for (int c = 1; c <= 16; ++c) chanBox.addItem (juce::String (c), c);
        chanBox.setSelectedId (in.hwChan, juce::dontSendNotification);
        chanBox.onChange = [this] { edit ([&] (Instrument& i) { i.hwChan = chanBox.getSelectedId(); }); };
        addAndMakeVisible (chanBox);
        followBtn.setButtonText ("Channel follows the track");
        followBtn.setTooltip ("Track 1 plays on channel 1, track 2 on channel 2 ... (a multitimbral synth: one instrument, up to 16 parts). The controller matrix still uses the channel on the left.");
        followBtn.setToggleState (in.hwChanMode == 1, juce::dontSendNotification);
        followBtn.onClick = [this] { edit ([&] (Instrument& i) { i.hwChanMode = followBtn.getToggleState() ? 1 : 0; }); };
        addAndMakeVisible (followBtn);

        label (bankLbl, "Bank");
        setupSlider (bankSl, -1, 16383, 1, in.hwBank, [] (double v) { return v < 0 ? juce::String ("off") : juce::String ((int) v); },
                     [this] (Instrument& i, double v) { i.hwBank = (int) v; });
        label (progLbl, "Program");
        setupSlider (progSl, -1, 127, 1, in.hwProgram, [] (double v) { return v < 0 ? juce::String ("off") : juce::String ((int) v + 1); },
                     [this] (Instrument& i, double v) { i.hwProgram = (int) v; });
        bankSl.setTooltip ("Sent (CC 0 / CC 32) together with the program before the first note, and again when it changes");
        label (transLbl, "Transpose");
        setupSlider (transSl, -48, 48, 1, in.hwTranspose, [] (double v) { return juce::String ((int) v) + " st"; }, [this] (Instrument& i, double v) { i.hwTranspose = (int) v; });

        label (velLbl, "Velocity");
        velBox.addItem ("From the note volume", 1); velBox.addItem ("Fixed", 2);
        velBox.setSelectedId (in.hwVelMode + 1, juce::dontSendNotification);
        velBox.onChange = [this] { edit ([&] (Instrument& i) { i.hwVelMode = velBox.getSelectedId() - 1; }); updateEnabled(); };
        addAndMakeVisible (velBox);
        setupSlider (velFixSl, 1, 127, 1, in.hwVelFixed, [] (double v) { return juce::String ((int) v); }, [this] (Instrument& i, double v) { i.hwVelFixed = (int) v; });
        label (scaleLbl, "Vel. scale");
        setupSlider (scaleSl, 10, 300, 1, in.hwVelScale * 100.0f, [] (double v) { return juce::String ((int) v) + " %"; }, [this] (Instrument& i, double v) { i.hwVelScale = (float) v / 100.0f; });

        label (timeLbl, "Timing");
        setupSlider (timeSl, -200, 500, 1, in.hwTime, [] (double v) { return juce::String ((int) v) + " ms"; }, [this] (Instrument& i, double v) { i.hwTime = (float) v; });
        timeSl.setTooltip ("Moves the notes in time. Negative = earlier: the sound of the hardware comes back through an audio input a little late. "
                           "The latency of the audio device is already taken into account.");
        label (gateLbl, "Gate");
        setupSlider (gateSl, 0, 64, 1, in.hwGateRows, [] (double v) { return v < 1 ? juce::String ("until next note") : juce::String ((int) v) + (v == 1 ? " row" : " rows"); },
                     [this] (Instrument& i, double v) { i.hwGateRows = (int) v; });
        gateSl.setTooltip ("Sends a note-off after this many rows by itself (drum machines and samplers that ignore note-off). 0 = the note lasts until the next note or an off.");
        label (hvLbl, "Humanise vel.");
        setupSlider (hvSl, 0, 100, 1, in.hwHumanVel * 100.0f, [] (double v) { return juce::String ((int) v) + " %"; }, [this] (Instrument& i, double v) { i.hwHumanVel = (float) v / 100.0f; });
        label (htLbl, "Humanise time");
        setupSlider (htSl, 0, 100, 1, in.hwHumanTime, [] (double v) { return juce::String ((int) v) + " ms"; }, [this] (Instrument& i, double v) { i.hwHumanTime = (float) v; });

        clockBtn.setButtonText ("Send MIDI clock, start and stop");
        clockBtn.setTooltip ("Sync a drum machine / sequencer on this port to the song: start, stop and 24 clock ticks per beat");
        clockBtn.setToggleState (in.hwClock, juce::dontSendNotification);
        clockBtn.onClick = [this] { edit ([&] (Instrument& i) { i.hwClock = clockBtn.getToggleState(); }); };
        addAndMakeVisible (clockBtn);
        testBtn.onClick = [this]
        {
            engine.previewNote (0, inst, 60, 0.8f);
            juce::Component::SafePointer<HardwarePanel> safe (this);
            juce::Timer::callAfterDelay (350, [safe] { if (safe != nullptr) safe->engine.previewOff (0, 60); });
        };
        testBtn.setTooltip ("Plays middle C on the port for a moment");
        panicBtn.onClick = [this] { engine.previewAllOff(); engine.hwPanic(); };
        panicBtn.setTooltip ("All notes off and sustain off on the channel");
        addAndMakeVisible (testBtn); addAndMakeVisible (panicBtn);

        // audio return
        inBtn.setButtonText ("Audio return: mix an audio input into the track of this instrument");
        inBtn.setTooltip ("The sound of the hardware comes back through an input of your audio interface and plays with the track: its effects, EQ, fader and sends apply. "
                          "Live only: the export does not include it (record it with the Record window).");
        inBtn.setToggleState (in.hwIn, juce::dontSendNotification);
        inBtn.onClick = [this] { edit ([&] (Instrument& i) { i.hwIn = inBtn.getToggleState(); }); };
        addAndMakeVisible (inBtn);
        label (inDevLbl, "Input device");
        inDevBox.onChange = [this] { chooseInputDevice(); };
        addAndMakeVisible (inDevBox);
        label (inChanLbl, "Channels");
        inChanBox.onChange = [this] { applyInputChannels(); };
        addAndMakeVisible (inChanBox);
        label (inGainLbl, "Gain");
        setupSlider (inGainSl, -36, 24, 0.5, in.hwInGain, [] (double v) { return juce::String (v, 1) + " dB"; }, [this] (Instrument& i, double v) { i.hwInGain = (float) v; });
        inMonoBtn.setButtonText ("Mono (input 1 to both sides)");
        inMonoBtn.setToggleState (in.hwInMono, juce::dontSendNotification);
        inMonoBtn.onClick = [this] { edit ([&] (Instrument& i) { i.hwInMono = inMonoBtn.getToggleState(); }); };
        addAndMakeVisible (inMonoBtn);
        inInfo.setFont (juce::Font (juce::FontOptions (12.0f)));
        addAndMakeVisible (inInfo);
        fillInputDevices();

        addBtn.onClick = [this] { addRoute (HwRoute {}); };
        presetBtn.onClick = [this] { showPresets(); };
        addAndMakeVisible (addBtn); addAndMakeVisible (presetBtn);
        matrixLbl.setText ("Controller matrix", juce::dontSendNotification);
        matrixLbl.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
        addAndMakeVisible (matrixLbl);
        hint.setText ("value = middle + depth x source, kept between Min and Max. Sources move while the song plays (the bar on the right of a route shows what is being sent). "
                      "The routes send on the instrument's channel.", juce::dontSendNotification);
        hint.setFont (juce::Font (juce::FontOptions (12.0f)));
        hint.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (hint);
        vp.setViewedComponent (&rowHolder, false);
        vp.setScrollBarsShown (true, false);
        addAndMakeVisible (vp);
        rebuild();
        updateEnabled();
        setSize (960, 760);
        startTimer (70);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12, 10);
        title.setBounds (r.removeFromTop (24));
        r.removeFromTop (6);
        auto row = [&] (int h = 26) { auto b = r.removeFromTop (h); r.removeFromTop (6); return b; };
        auto place = [] (juce::Rectangle<int>& b, juce::Component& c, int w) { c.setBounds (b.removeFromLeft (w)); b.removeFromLeft (8); };
        auto r1 = row();
        place (r1, portLbl, 100); place (r1, portBox, 300); place (r1, refreshBtn, 70); statusLbl.setBounds (r1);
        auto r2 = row();
        place (r2, chanLbl, 100); place (r2, chanBox, 70); place (r2, followBtn, 220); place (r2, bankLbl, 40); place (r2, bankSl, 110); place (r2, progLbl, 60); place (r2, progSl, 110);
        auto r3 = row();
        place (r3, velLbl, 100); place (r3, velBox, 170); place (r3, velFixSl, 90); place (r3, scaleLbl, 70); place (r3, scaleSl, 110); place (r3, transLbl, 70); place (r3, transSl, 110);
        auto r4 = row();
        place (r4, timeLbl, 100); place (r4, timeSl, 130); place (r4, gateLbl, 40); place (r4, gateSl, 160); place (r4, hvLbl, 90); place (r4, hvSl, 90); place (r4, htLbl, 90); place (r4, htSl, 100);
        auto r5 = row();
        place (r5, clockBtn, 260); place (r5, testBtn, 110); place (r5, panicBtn, 110);
        auto r6 = row();
        place (r6, inBtn, 470); place (r6, inGainLbl, 40); place (r6, inGainSl, 110); place (r6, inMonoBtn, 220);
        auto r7 = row();
        place (r7, inDevLbl, 100); place (r7, inDevBox, 300); place (r7, inChanLbl, 60); place (r7, inChanBox, 220); inMeter = r7.removeFromLeft (110).reduced (0, 8); r7.removeFromLeft (8); inInfo.setBounds (r7);
        r.removeFromTop (4);
        auto m = r.removeFromTop (28);
        matrixLbl.setBounds (m.removeFromLeft (150));
        presetBtn.setBounds (m.removeFromRight (150)); m.removeFromRight (8); addBtn.setBounds (m.removeFromRight (150));
        hint.setBounds (r.removeFromBottom (34));
        vp.setBounds (r);
        layoutRows();
    }

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        g.fillAll (th.card);
        if (inMeter.isEmpty()) return;
        const float lv = juce::jlimit (0.0f, 1.0f, std::sqrt (engine.getInputLevel()));
        g.setColour (th.textDim.withAlpha (0.25f)); g.fillRoundedRectangle (inMeter.toFloat(), 3.0f);
        g.setColour (lv > 0.95f ? th.danger : th.accent); g.fillRoundedRectangle (inMeter.toFloat().withWidth ((float) inMeter.getWidth() * lv), 3.0f);
    }

private:
    static constexpr int rowH = 92;

    Instrument current() const
    {
        const juce::ScopedLock sl (song.lock);
        return inst >= 0 && inst < (int) song.instruments.size() ? song.instruments[(size_t) inst] : Instrument();
    }
    template <typename F> void edit (F&& f)
    {
        {
            const juce::ScopedLock sl (song.lock);
            if (inst >= 0 && inst < (int) song.instruments.size()) f (song.instruments[(size_t) inst]);
        }
        if (onChanged) onChanged();
    }
    void label (juce::Label& l, const char* text)
    {
        l.setText (text, juce::dontSendNotification);
        l.setFont (juce::Font (juce::FontOptions (12.5f)));
        l.setColour (juce::Label::textColourId, Config::get().theme().textDim);
        addAndMakeVisible (l);
    }
    void setupSlider (juce::Slider& s, double lo, double hi, double step, double value, std::function<juce::String (double)> text, std::function<void (Instrument&, double)> apply)
    {
        s.setSliderStyle (juce::Slider::LinearBar);
        s.setRange (lo, hi, step);
        s.setValue (value, juce::dontSendNotification);
        s.textFromValueFunction = text;
        s.updateText();
        s.onValueChange = [this, &s, apply] { const double v = s.getValue(); edit ([&] (Instrument& i) { apply (i, v); }); };
        addAndMakeVisible (s);
    }
    void updateEnabled() { velFixSl.setEnabled (velBox.getSelectedId() == 2); scaleSl.setEnabled (velBox.getSelectedId() == 1); }

    void fillPorts()
    {
        portNames = HardwareMidi::availablePorts();
        const auto cur = current().hwPort;
        if (cur.isNotEmpty() && ! portNames.contains (cur)) portNames.add (cur);
        portBox.clear (juce::dontSendNotification);
        portBox.addItem ("(no port)", 1);
        for (int i = 0; i < portNames.size(); ++i)
            portBox.addItem (portNames[i] + (HardwareMidi::availablePorts().contains (portNames[i]) ? "" : "   (not connected)"), i + 2);
        const int at = portNames.indexOf (cur);
        portBox.setSelectedId (cur.isEmpty() || at < 0 ? 1 : at + 2, juce::dontSendNotification);
    }

    void timerCallback() override
    {
        const auto in = current();
        juce::String s;
        juce::Colour c = Config::get().theme().textDim;
        if (in.hwPort.isEmpty()) s = "Choose a MIDI out port";
        else if (hub.isOpen (in.hwPort)) { s = "Connected"; c = juce::Colour (0xff3ddc84); }
        else if (HardwareMidi::availablePorts().contains (in.hwPort)) s = "Found - it opens with the first note";
        else { s = "Not found - plug it in and press Refresh"; c = Config::get().theme().danger; }
        const bool active = juce::Time::getMillisecondCounterHiRes() - hub.lastSent() < 120.0;
        statusLbl.setText ((active ? juce::String::fromUTF8 ("\xE2\x97\x8F  ") : juce::String::fromUTF8 ("\xE2\x97\x8B  ")) + s, juce::dontSendNotification);
        statusLbl.setColour (juce::Label::textColourId, c);
        {
            juce::String t;
            const int ni = engine.numInputChannels.load();
            if (inError.isNotEmpty()) t = "Could not open: " + inError;
            else if (ni < 1) t = "No input open: choose the input your hardware is connected to";
            else t = juce::String (ni) + (ni == 1 ? " input channel" : " input channels") + " open" + (inBtn.getToggleState() ? "" : " (switch the audio return on to hear it)");
            inInfo.setText (t, juce::dontSendNotification);
            inInfo.setColour (juce::Label::textColourId, inError.isNotEmpty() ? Config::get().theme().danger : Config::get().theme().textDim);
            repaint (inMeter);
        }
        for (auto& r : rows) r->repaint();
    }

    //==========================================================================  audio input
    void fillInputDevices()
    {
        inputNames.clear();
        if (auto* type = dm.getCurrentDeviceTypeObject()) inputNames = type->getDeviceNames (true);
        const auto setup = dm.getAudioDeviceSetup();
        inDevBox.clear (juce::dontSendNotification);
        inDevBox.addItem ("(no input)", 1);
        for (int i = 0; i < inputNames.size(); ++i) inDevBox.addItem (inputNames[i], i + 2);
        const int at = setup.inputChannels.isZero() ? -1 : inputNames.indexOf (setup.inputDeviceName);
        inDevBox.setSelectedId (at < 0 ? 1 : at + 2, juce::dontSendNotification);
        fillInputChannels (at >= 0);
    }
    void fillInputChannels (bool keepCurrent)
    {
        inOpts.clear(); inChanBox.clear (juce::dontSendNotification);
        juce::StringArray names;
        if (inDevBox.getSelectedId() > 1)
            if (auto* d = dm.getCurrentAudioDevice()) names = d->getInputChannelNames();
        auto nm = [&] (int c) { return c < names.size() ? names[c] : "Input " + juce::String (c + 1); };
        for (int c = 0; c + 1 < names.size(); c += 2) { inOpts.push_back ({ c, 2 }); inChanBox.addItem ("Stereo: " + nm (c) + " + " + nm (c + 1), (int) inOpts.size()); }
        for (int c = 0; c < names.size(); ++c) { inOpts.push_back ({ c, 1 }); inChanBox.addItem ("Mono: " + nm (c), (int) inOpts.size()); }
        int sel = 1;
        if (keepCurrent)
        {
            const auto setup = dm.getAudioDeviceSetup();
            const int first = setup.inputChannels.findNextSetBit (0), cnt = setup.inputChannels.countNumberOfSetBits();
            for (size_t k = 0; k < inOpts.size(); ++k) if (inOpts[k].first == first && inOpts[k].count == cnt) sel = (int) k + 1;
        }
        if (! inOpts.empty()) inChanBox.setSelectedId (sel, juce::dontSendNotification);
        inChanBox.setEnabled (! inOpts.empty());
    }
    void chooseInputDevice()
    {
        auto setup = dm.getAudioDeviceSetup();
        const int id = inDevBox.getSelectedId();
        juce::String err;
        if (id <= 1) { setup.inputChannels.clear(); setup.useDefaultInputChannels = false; err = dm.setAudioDeviceSetup (setup, true); fillInputChannels (false); }
        else
        {
            setup.inputDeviceName = inputNames[id - 2]; setup.useDefaultInputChannels = true;
            err = dm.setAudioDeviceSetup (setup, true);
            fillInputChannels (false);
            if (err.isEmpty()) applyInputChannels();
        }
        inError = err; if (onAudioSetup) onAudioSetup();
    }
    void applyInputChannels()
    {
        const int i = inChanBox.getSelectedId() - 1;
        if (i < 0 || i >= (int) inOpts.size()) return;
        auto setup = dm.getAudioDeviceSetup();
        setup.useDefaultInputChannels = false;
        setup.inputChannels.clear();
        setup.inputChannels.setRange (inOpts[(size_t) i].first, inOpts[(size_t) i].count, true);
        inError = dm.setAudioDeviceSetup (setup, true); if (onAudioSetup) onAudioSetup();
        inMonoBtn.setEnabled (inOpts[(size_t) i].count > 1);
    }

    //==========================================================================  controller routes
    struct RouteRow : public juce::Component
    {
        RouteRow (HardwarePanel& o, int index) : owner (o), idx (index)
        {
            const auto r = owner.current().hwRoutes[(size_t) idx];
            enable.setToggleState (r.enabled, juce::dontSendNotification);
            enable.onClick = [this] { edit ([&] (HwRoute& m) { m.enabled = enable.getToggleState(); }); };
            targetBox.addItem ("Controller (CC)", 1); targetBox.addItem ("Pitch bend", 2); targetBox.addItem ("Aftertouch", 3);
            targetBox.setSelectedId (r.target + 1, juce::dontSendNotification);
            targetBox.onChange = [this] { edit ([&] (HwRoute& m) { m.target = targetBox.getSelectedId() - 1; }); update(); };
            cc.setSliderStyle (juce::Slider::IncDecButtons);
            cc.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 44, 22);
            cc.setRange (0, 127, 1); cc.setValue (r.cc, juce::dontSendNotification);
            cc.textFromValueFunction = [] (double v) { return "CC " + juce::String ((int) v); };
            cc.updateText();
            cc.onValueChange = [this] { edit ([&] (HwRoute& m) { m.cc = (int) cc.getValue(); }); update(); };
            ccName.setFont (juce::Font (juce::FontOptions (12.0f)));
            ccName.setColour (juce::Label::textColourId, Config::get().theme().textDim);
            srcBtn.onClick = [this] { pickSource(); };
            for (int k = 0; k < 5; ++k) shapeBox.addItem (juce::StringArray { "Sine", "Triangle", "Ramp down", "Square", "Random" }[k], k + 1);
            shapeBox.setSelectedId (r.shape + 1, juce::dontSendNotification);
            shapeBox.onChange = [this] { edit ([&] (HwRoute& m) { m.shape = shapeBox.getSelectedId() - 1; }); };
            static const float beats[] = { 0.0f, 0.25f, 0.5f, 1.0f, 2.0f, 4.0f, 8.0f, 16.0f, 32.0f };
            static const char* beatNames[] = { "Free (Hz)", "1/4 beat", "1/2 beat", "1 beat", "2 beats", "4 beats", "8 beats", "16 beats", "32 beats" };
            int bi = 0;
            for (int k = 0; k < 9; ++k) { syncBox.addItem (beatNames[k], k + 1); if (std::abs (beats[k] - r.beats) < 0.01f) bi = k; }
            syncBox.setSelectedId (bi + 1, juce::dontSendNotification);
            syncBox.onChange = [this] { edit ([&] (HwRoute& m) { m.beats = beats[syncBox.getSelectedId() - 1]; }); update(); };
            syncBox.setTooltip ("Free: the rate below in Hz. Otherwise one cycle takes this many beats and stays locked to the tempo.");
            setup (rate, 0.02, 30.0, r.rate, [] (double v) { return juce::String (v, v < 1.0 ? 2 : 1) + " Hz"; }, [this] (HwRoute& m, double v) { m.rate = (float) v; });
            rate.setSkewFactorFromMidPoint (2.0); rate.setTooltip ("Rate of the LFO");
            setup (env, 0.05, 8.0, r.envTime, [] (double v) { return juce::String (v, 2) + " s"; }, [this] (HwRoute& m, double v) { m.envTime = (float) v; });
            env.setSkewFactorFromMidPoint (0.6); env.setTooltip ("How long the value takes to fall to a third after a note starts");
            setup (depth, -100, 100, r.depth * 100.0, [] (double v) { return juce::String ((int) v) + " %"; }, [this] (HwRoute& m, double v) { m.depth = (float) v / 100.0f; });
            depth.setTooltip ("Depth: how far the source moves the value around the middle (negative = inverted)");
            setup (centre, 0, 127, r.centre, [] (double v) { return juce::String ((int) v); }, [this] (HwRoute& m, double v) { m.centre = (float) v; });
            centre.setTooltip ("The middle value (for a fixed value: the value itself)");
            setup (lo, 0, 127, r.lo, [] (double v) { return juce::String ((int) v); }, [this] (HwRoute& m, double v) { m.lo = (float) v; });
            setup (hi, 0, 127, r.hi, [] (double v) { return juce::String ((int) v); }, [this] (HwRoute& m, double v) { m.hi = (float) v; });
            lo.setTooltip ("The value never goes below this"); hi.setTooltip ("The value never goes above this");
            setup (smooth, 0, 100, r.smooth * 100.0, [] (double v) { return v < 1 ? juce::String ("off") : juce::String ((int) v) + " %"; }, [this] (HwRoute& m, double v) { m.smooth = (float) v / 100.0f; });
            smooth.setTooltip ("Slews the value, no steps");
            retrig.setButtonText ("Restart on note");
            retrig.setToggleState (r.retrig, juce::dontSendNotification);
            retrig.onClick = [this] { edit ([&] (HwRoute& m) { m.retrig = retrig.getToggleState(); }); };
            removeBtn.onClick = [this] { auto* o = &owner; const int i = idx; juce::MessageManager::callAsync ([o, i] { o->removeRoute (i); }); };
            for (auto* l : { &depthL, &centreL, &loL, &hiL, &smoothL })
            {
                l->setFont (juce::Font (juce::FontOptions (11.5f))); l->setColour (juce::Label::textColourId, Config::get().theme().textDim);
                addAndMakeVisible (l);
            }
            depthL.setText ("Depth", juce::dontSendNotification); centreL.setText ("Middle", juce::dontSendNotification);
            loL.setText ("Min", juce::dontSendNotification); hiL.setText ("Max", juce::dontSendNotification); smoothL.setText ("Smooth", juce::dontSendNotification);
            for (auto* c : std::initializer_list<juce::Component*> { &enable, &targetBox, &cc, &ccName, &srcBtn, &shapeBox, &syncBox, &retrig, &removeBtn }) addAndMakeVisible (c);
            update();
        }

        void resized() override
        {
            auto all = getLocalBounds().reduced (2, 3);
            all.removeFromRight (12);
            auto l1 = all.removeFromTop (26);
            enable.setBounds (l1.removeFromLeft (30));
            targetBox.setBounds (l1.removeFromLeft (130)); l1.removeFromLeft (6);
            cc.setBounds (l1.removeFromLeft (116)); l1.removeFromLeft (6);
            ccName.setBounds (l1.removeFromLeft (150)); l1.removeFromLeft (6);
            removeBtn.setBounds (l1.removeFromRight (26)); l1.removeFromRight (6);
            srcBtn.setBounds (l1);
            all.removeFromTop (3);
            auto l2 = all.removeFromTop (24);
            shapeBox.setBounds (l2.removeFromLeft (100)); l2.removeFromLeft (6);
            syncBox.setBounds (l2.removeFromLeft (100)); l2.removeFromLeft (6);
            rate.setBounds (l2.removeFromLeft (150)); env.setBounds (shapeBox.getX(), shapeBox.getY(), 170, shapeBox.getHeight()); l2.removeFromLeft (10);
            retrig.setBounds (l2.removeFromLeft (130));
            all.removeFromTop (3);
            auto l3 = all.removeFromTop (24);
            const int w = (l3.getWidth() - 5 * 44 - 4 * 8) / 5;
            auto cell = [&] (juce::Label& lb, juce::Slider& sl) { lb.setBounds (l3.removeFromLeft (44)); sl.setBounds (l3.removeFromLeft (w)); l3.removeFromLeft (8); };
            cell (depthL, depth); cell (centreL, centre); cell (loL, lo); cell (hiL, hi); cell (smoothL, smooth);
        }

        void paint (juce::Graphics& g) override
        {
            const auto th = Config::get().theme();
            g.setColour (th.accent.withAlpha (0.06f)); g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 5.0f);
            const float v = juce::jlimit (0.0f, 1.0f, owner.engine.getHwValue (owner.inst, idx));
            auto bar = getLocalBounds().removeFromRight (10).reduced (2, 6).toFloat();
            g.setColour (th.textDim.withAlpha (0.25f)); g.fillRoundedRectangle (bar, 2.0f);
            g.setColour (th.accent); g.fillRoundedRectangle (bar.withTop (bar.getBottom() - bar.getHeight() * v), 2.0f);
        }

        void setup (juce::Slider& s, double lo_, double hi_, double v, std::function<juce::String (double)> text, std::function<void (HwRoute&, double)> apply)
        {
            s.setSliderStyle (juce::Slider::LinearBar);
            s.setRange (lo_, hi_, lo_ == 0.02 || lo_ == 0.05 ? 0.01 : 1.0);
            s.setValue (v, juce::dontSendNotification);
            s.textFromValueFunction = text; s.updateText();
            s.onValueChange = [this, &s, apply] { const double x = s.getValue(); edit ([&] (HwRoute& m) { apply (m, x); }); };
            addAndMakeVisible (s);
        }

        // what the route listens to: a menu with a sub menu for the tracks
        void pickSource()
        {
            const auto r = owner.current().hwRoutes[(size_t) idx];
            juce::PopupMenu m;
            auto item = [&] (juce::PopupMenu& pm, int src, int sub, const juce::String& text) { pm.addItem (1 + src * 1000 + sub, text, true, r.src == src && (src < HwSrcSongLfo || src > HwSrcTrackPan || r.srcIdx == sub)); };
            item (m, HwSrcFixed, 0, "Fixed value (sent once, and when you change it)");
            item (m, HwSrcLfo, 0, "LFO of its own (rate and shape below)");
            juce::PopupMenu lf;
            for (int i = 0; i < kNumLfos; ++i) item (lf, HwSrcSongLfo, i, "Song LFO " + juce::String (i + 1) + "  (from the modulation matrix)");
            m.addSubMenu ("Song LFO", lf, true, nullptr, r.src == HwSrcSongLfo);
            auto tracks = [&] (int src, const char* what)
            {
                juce::PopupMenu tm;
                for (int t = 0; t < owner.song.numTracks; ++t)
                    if (! owner.song.tracks[t].joined)
                        item (tm, src, t, juce::String::formatted ("%02d ", t) + (owner.song.tracks[t].name.isNotEmpty() ? owner.song.tracks[t].name : juce::String ("Track")));
                m.addSubMenu (what, tm, true, nullptr, r.src == src);
            };
            tracks (HwSrcTrackLevel, "Level of a track (what you hear: follows the sound)");
            tracks (HwSrcTrackVol, "Volume fader of a track (with automation)");
            tracks (HwSrcTrackPan, "Pan of a track");
            m.addSeparator();
            item (m, HwSrcVelocity, 0, "Velocity of the last note");
            item (m, HwSrcKey, 0, "Pitch of the last note");
            item (m, HwSrcNoteEnv, 0, "Envelope: starts at every note and falls");
            m.addSeparator();
            item (m, HwSrcSong, 0, "Song position (0 at the start, 100 % at the end)");
            item (m, HwSrcPattern, 0, "Position in the pattern");
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&srcBtn), [this, safe = juce::Component::SafePointer<RouteRow> (this)] (int id)
            {
                if (id <= 0 || safe == nullptr) return;
                const int src = (id - 1) / 1000, sub = (id - 1) % 1000;
                edit ([&] (HwRoute& m2) { m2.src = src; m2.srcIdx = sub; });
                update();
            });
        }

        void update()
        {
            const auto r = owner.current().hwRoutes[(size_t) idx];
            juce::String s;
            switch (r.src)
            {
                case HwSrcFixed: s = "Fixed value"; break;
                case HwSrcLfo: s = "LFO (own)"; break;
                case HwSrcSongLfo: s = "Song LFO " + juce::String (r.srcIdx + 1); break;
                case HwSrcTrackLevel: s = "Level of " + trackName (r.srcIdx); break;
                case HwSrcTrackVol: s = "Volume of " + trackName (r.srcIdx); break;
                case HwSrcTrackPan: s = "Pan of " + trackName (r.srcIdx); break;
                case HwSrcVelocity: s = "Velocity of the last note"; break;
                case HwSrcKey: s = "Pitch of the last note"; break;
                case HwSrcNoteEnv: s = "Note envelope"; break;
                case HwSrcSong: s = "Song position"; break;
                default: s = "Pattern position"; break;
            }
            srcBtn.setButtonText ("Source: " + s);
            const bool lfo = r.src == HwSrcLfo, fixed = r.src == HwSrcFixed;
            shapeBox.setVisible (lfo); syncBox.setVisible (lfo); rate.setVisible (lfo && r.beats <= 0.0f); retrig.setVisible (lfo);
            env.setVisible (r.src == HwSrcNoteEnv);
            depth.setEnabled (! fixed); depthL.setEnabled (! fixed); smooth.setEnabled (! fixed);
            ccName.setText (r.target != HwTargetCc ? juce::String() : hwCcName (r.cc), juce::dontSendNotification);
            cc.setEnabled (r.target == HwTargetCc);
        }
        juce::String trackName (int t) const
        {
            const auto& tr = owner.song.tracks[juce::jlimit (0, kMaxTracks - 1, t)];
            return juce::String::formatted ("%02d ", t) + (tr.name.isNotEmpty() ? tr.name : juce::String ("Track"));
        }

        template <typename F> void edit (F&& f)
        {
            {
                const juce::ScopedLock sl (owner.song.lock);
                if (owner.inst < (int) owner.song.instruments.size() && idx < (int) owner.song.instruments[(size_t) owner.inst].hwRoutes.size())
                    f (owner.song.instruments[(size_t) owner.inst].hwRoutes[(size_t) idx]);
            }
            if (owner.onChanged) owner.onChanged();
        }

        HardwarePanel& owner; int idx;
        juce::ToggleButton enable, retrig;
        juce::ComboBox targetBox, shapeBox, syncBox;
        juce::Slider cc, rate, env, depth, centre, lo, hi, smooth;
        juce::Label ccName, depthL, centreL, loL, hiL, smoothL;
        juce::TextButton srcBtn, removeBtn { "x" };
    };

    void rebuild()
    {
        rows.clear();
        const int n = (int) current().hwRoutes.size();
        for (int i = 0; i < n; ++i)
        {
            auto row = std::make_unique<RouteRow> (*this, i);
            rowHolder.addAndMakeVisible (*row);
            rows.push_back (std::move (row));
        }
        layoutRows();
    }
    void layoutRows()
    {
        const int w = vp.getMaximumVisibleWidth();
        for (int i = 0; i < (int) rows.size(); ++i) rows[(size_t) i]->setBounds (0, i * rowH, w, rowH - 4);
        rowHolder.setSize (w, juce::jmax (1, (int) rows.size() * rowH));
    }
    void addRoute (const HwRoute& r)
    {
        bool full = false;
        edit ([&] (Instrument& i) { if ((int) i.hwRoutes.size() >= kMaxHwRoutes) full = true; else i.hwRoutes.push_back (r); });
        if (full) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "ext.Hardware", "An instrument has room for " + juce::String (kMaxHwRoutes) + " controller routes."); return; }
        rebuild();
    }
    void removeRoute (int i)
    {
        edit ([&] (Instrument& in) { if (i >= 0 && i < (int) in.hwRoutes.size()) in.hwRoutes.erase (in.hwRoutes.begin() + i); });
        rebuild();
    }
    void showPresets()
    {
        juce::PopupMenu m;
        m.addItem (1, "Filter sweep: cutoff (CC 74), slow LFO");
        m.addItem (2, "Vibrato: mod wheel (CC 1), 5.5 Hz LFO");
        m.addItem (3, "Auto-pan: pan (CC 10), LFO locked to 2 beats");
        m.addItem (4, "Wobble: cutoff (CC 74), 1/2 beat triangle");
        m.addItem (5, "Resonance rise over the song (CC 71)");
        m.addItem (6, "Sidechain: expression (CC 11) ducks with the level of track 1");
        m.addItem (7, "Pitch bend wobble");
        m.addItem (8, "Brightness follows the velocity (CC 74)");
        m.addItem (9, "Cutoff plucks at every note (CC 74 envelope)");
        m.addItem (10, "Reverb send follows the volume fader of track 1 (CC 91)");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBtn), [this, safe = juce::Component::SafePointer<HardwarePanel> (this)] (int id)
        {
            if (id <= 0 || safe == nullptr) return;
            HwRoute r;
            switch (id)
            {
                case 1: r.cc = 74; r.src = HwSrcLfo; r.rate = 0.25f; r.depth = 0.7f; r.centre = 70; r.smooth = 0.2f; break;
                case 2: r.cc = 1; r.src = HwSrcLfo; r.rate = 5.5f; r.depth = 0.4f; r.centre = 40; r.lo = 0; r.hi = 90; break;
                case 3: r.cc = 10; r.src = HwSrcLfo; r.beats = 2.0f; r.depth = 0.9f; r.centre = 64; break;
                case 4: r.cc = 74; r.src = HwSrcLfo; r.beats = 0.5f; r.shape = 1; r.depth = 0.8f; r.centre = 64; break;
                case 5: r.cc = 71; r.src = HwSrcSong; r.depth = 0.8f; r.centre = 64; break;
                case 6: r.cc = 11; r.src = HwSrcTrackLevel; r.srcIdx = 0; r.depth = -1.0f; r.centre = 100; r.hi = 127; r.lo = 30; r.smooth = 0.05f; break;
                case 7: r.target = HwTargetBend; r.src = HwSrcLfo; r.beats = 1.0f; r.depth = 0.1f; r.centre = 64; break;
                case 8: r.cc = 74; r.src = HwSrcVelocity; r.depth = 0.8f; r.centre = 64; break;
                case 9: r.cc = 74; r.src = HwSrcNoteEnv; r.envTime = 0.3f; r.depth = 0.9f; r.centre = 50; r.smooth = 0.0f; break;
                case 10: r.cc = 91; r.src = HwSrcTrackVol; r.srcIdx = 0; r.depth = 1.0f; r.centre = 64; break;
                default: break;
            }
            addRoute (r);
        });
    }

    Song& song;
    Engine& engine;
    HardwareMidi& hub;
    juce::AudioDeviceManager& dm;
    int inst;
    juce::StringArray portNames, inputNames;
    struct InOpt { int first, count; };
    std::vector<InOpt> inOpts;
    juce::String inError;
    juce::Rectangle<int> inMeter;
    juce::Label inDevLbl, inChanLbl, inGainLbl, inInfo;
    juce::ComboBox inDevBox, inChanBox;
    juce::Slider inGainSl;
    juce::ToggleButton inBtn, inMonoBtn;
    juce::Label title, portLbl, chanLbl, bankLbl, progLbl, transLbl, velLbl, scaleLbl, timeLbl, gateLbl, hvLbl, htLbl, statusLbl, matrixLbl, hint;
    juce::ComboBox portBox, chanBox, velBox;
    juce::Slider bankSl, progSl, transSl, velFixSl, scaleSl, timeSl, gateSl, hvSl, htSl;
    juce::ToggleButton followBtn, clockBtn;
    juce::TextButton refreshBtn { "Refresh" }, testBtn { "Test note" }, panicBtn { "Panic" }, addBtn { "Add controller" }, presetBtn { "Preset..." };
    juce::Viewport vp;
    juce::Component rowHolder;
    std::vector<std::unique_ptr<RouteRow>> rows;
};
}
