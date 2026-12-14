#pragma once
#include "Config.h"
#include "TakeRecorder.h"
#include <juce_audio_devices/juce_audio_devices.h>
#include <atomic>
#include <functional>
#include <vector>

namespace tk
{
// Audio recording window: pick the audio input device and which of its channels to record (one channel = mono, two = stereo),
// watch the level, Record / Stop. Every recording is a take; the chosen one goes to the caller (which puts it in an instrument or on a track).
// While the window is open the input device is opened next to the normal output; closing the window restores the previous setup.
class RecordPanel : public juce::Component, private juce::AudioIODeviceCallback, private juce::Timer
{
public:
    std::function<void (juce::AudioBuffer<float>&, double rate)> onUse;   // the take the user accepted
    std::function<void()> onClose;
    using WithSong = TakeRecorder::WithSong;              // recording onto a track (0.3.264): the song plays along, and the take is lined up with it
    const std::vector<RecTake>& takes() const { return rec.takes; }
    int chosenTake() const { return rec.chosen; }

    explicit RecordPanel (juce::AudioDeviceManager& m, WithSong ws = {}) : dm (m), list (*this)
    {
        rec.song = std::move (ws);
        origSetup = dm.getAudioDeviceSetup();
        if (rec.song.play)
        {
            playToggle.setToggleState (true, juce::dontSendNotification); playToggle.setWantsKeyboardFocus (false);
            playToggle.setTooltip ("The song starts with the recording. Use headphones, so the microphone does not hear it. The delay of the sound card is taken out of the take.");
            playToggle.onClick = [this] { refreshButtons(); };
            countL.setText ("Count-in", juce::dontSendNotification); countL.setFont (uiFont (12.0f, true)); addAndMakeVisible (countL);
            countBox.addItem ("None", 1); countBox.addItem ("1 bar", 2); countBox.addItem ("2 bars", 3); countBox.addItem ("4 bars", 5);
            const int bars = Config::get().recCount;
            countBox.setSelectedId ((bars == 0 || bars == 2 || bars == 4 ? bars : 1) + 1, juce::dontSendNotification);
            countBox.setTooltip ("The metronome counts this long before the song begins. What you play during the count is kept as well: drag the start of the clip to the left to hear it.");
            countBox.onChange = [this] { Config::get().recCount = countBox.getSelectedId() - 1; Config::get().save(); };
            addAndMakeVisible (countBox);
            loopToggle.setWantsKeyboardFocus (false);
            loopToggle.setTooltip ("The pattern plays over and over, from its first row, until you press Stop. Every round becomes a take of its own, so you can keep playing and choose the best one afterwards.");
            for (auto* t : { &playToggle, &loopToggle }) addAndMakeVisible (*t);
            useBtn.setButtonText ("Put it on the track");
        }
        hearToggle.setWantsKeyboardFocus (false);
        hearToggle.setTooltip ("What comes in is played back to you while this window is open, with the delay of the sound card. Use headphones: with loudspeakers a microphone starts to howl. It is off every time the window opens.");
        hearToggle.onClick = [this] { rec.monitor = hearToggle.getToggleState(); if (rec.monitor.load()) setInfo ("You hear the input now. Use headphones, or the microphone will howl."); };
        hearLevel.setSliderStyle (juce::Slider::LinearHorizontal); hearLevel.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        hearLevel.setRange (0.0, 1.0); hearLevel.setValue (rec.monitorGain.load(), juce::dontSendNotification); hearLevel.setDoubleClickReturnValue (true, 0.7);
        hearLevel.setTooltip ("How loud you hear yourself. It does not change what is recorded.");
        hearLevel.onValueChange = [this] { rec.monitorGain = (float) hearLevel.getValue(); };
        addAndMakeVisible (hearToggle); addAndMakeVisible (hearLevel);

        for (auto* l : { &devL, &chanL }) { l->setFont (uiFont (12.0f, true)); addAndMakeVisible (*l); }
        devL.setText ("Input device", juce::dontSendNotification);
        chanL.setText ("Channels", juce::dontSendNotification);
        addAndMakeVisible (devCombo); addAndMakeVisible (chanCombo);
        for (auto* b : { &recBtn, &useBtn, &closeBtn }) { b->setWantsKeyboardFocus (false); addAndMakeVisible (*b); }
        info.setFont (uiFont (12.0f)); info.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (info);
        view.setViewedComponent (&list, false); view.setScrollBarsShown (true, false); view.setWantsKeyboardFocus (false); addAndMakeVisible (view);
        setSize (540, rec.song.play ? 480 : 420);

        auto* type = dm.getCurrentDeviceTypeObject();
        if (type != nullptr) { type->scanForDevices(); inputs = type->getDeviceNames (true); }
        for (int i = 0; i < inputs.size(); ++i) devCombo.addItem (inputs[i], i + 1);
        if (inputs.isEmpty()) setInfo ("No audio input device was found. Connect a microphone or interface and reopen this window.", true);
        else
        {
            int sel = inputs.indexOf (origSetup.inputDeviceName);
            if (sel < 0 && type != nullptr) sel = type->getDefaultDeviceIndex (true);
            sel = juce::jlimit (0, inputs.size() - 1, sel);
            devCombo.setSelectedId (sel + 1, juce::dontSendNotification);
            chooseDevice();
        }
        devCombo.onChange = [this] { chooseDevice(); };
        chanCombo.onChange = [this] { applyChannels(); };

        recBtn.onClick = [this] { if (rec.isRecording()) stopRec(); else startRec(); };
        useBtn.onClick = [this]
        {
            if (rec.isRecording()) stopRec();
            rec.hear (-1);
            if (rec.chosen < 0 || rec.chosen >= (int) rec.takes.size()) return;
            const auto& t = rec.takes[(size_t) rec.chosen];
            auto b = bufferOf (t);
            if (onUse) onUse (b, t.rate);
        };
        closeBtn.onClick = [this] { if (onClose) onClose(); };
        dm.addAudioCallback (this);
        startTimerHz (30);
        refreshButtons();
    }

    ~RecordPanel() override
    {
        stopTimer();
        if (rec.isRecording()) rec.stop (0);
        dm.removeAudioCallback (this);
        auto cur = dm.getAudioDeviceSetup();                        // give the device back the way it was (no input open)
        if (cur.inputDeviceName != origSetup.inputDeviceName || cur.inputChannels != origSetup.inputChannels || cur.useDefaultInputChannels != origSetup.useDefaultInputChannels)
        {
            const auto e = dm.setAudioDeviceSetup (origSetup, true);
            (void) e;
        }
    }
    static juce::AudioBuffer<float> bufferOf (const RecTake& t)
    {
        juce::AudioBuffer<float> b (t.chans, (int) t.ch[0].size());
        for (int c = 0; c < t.chans; ++c) b.copyFrom (c, 0, t.ch[c].data(), b.getNumSamples());
        return b;
    }
    void plainNames()   // (the manual's pictures: the same names for everybody, not those of this computer)
    {
        devCombo.clear (juce::dontSendNotification); devCombo.addItem ("Microphone (USB audio interface)", 1); devCombo.setSelectedId (1, juce::dontSendNotification);
        chanCombo.clear (juce::dontSendNotification); chanCombo.addItem ("Mono: Input 1", 1); chanCombo.setSelectedId (1, juce::dontSendNotification);
    }
    void testTakes (std::vector<RecTake> t)   // (the pictures of the manual)
    {
        rec.takes = std::move (t); rec.chosen = (int) rec.takes.size() - 1;
        setInfo (juce::String ((int) rec.takes.size()) + " takes were recorded. Press \"Put it on the track\" to use the chosen take (the others go along), or record again.");
        refreshButtons();
    }

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        g.fillAll (th.card);
        g.setColour (th.patBg);
        tk::sqFill (g, meter.toFloat(), 4.0f);
        const int n = juce::jmax (1, chanCount);
        const float rowH = (float) meter.getHeight() / (float) n;
        for (int c = 0; c < n; ++c)
        {
            const float pk = c < 2 ? rec.peak[c].load() : 0.0f;
            const float db = juce::Decibels::gainToDecibels (pk, -60.0f);
            const float f = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
            auto r = juce::Rectangle<float> ((float) meter.getX() + 2, (float) meter.getY() + 2 + c * rowH, (float) (meter.getWidth() - 4) * f, rowH - 4.0f);
            g.setColour (pk >= 0.99f ? juce::Colours::red : db > -6.0f ? juce::Colour (0xffe6b422) : juce::Colour (0xff3ddc84));
            tk::sqFill (g, r, 3.0f);
        }
        g.setColour (th.textDim);
        g.setFont (uiFont (11.0f));
        g.drawText (n == 2 ? "L / R level" : "level", meter.getX() + 6, meter.getBottom() + 1, 160, 14, juce::Justification::centredLeft);
        g.setColour (rec.waiting() ? juce::Colour (0xffe6b422) : th.text);
        g.setFont (uiFont (22.0f, true));
        g.drawText (timeText(), getWidth() - 254, meter.getBottom() + 1, 240, 26, juce::Justification::centredRight);
        g.setColour (th.patBg); tk::sqFill (g, view.getBounds().toFloat(), 4.0f);
        if (rec.takes.empty()) { g.setColour (th.textDim); g.setFont (uiFont (12.0f)); g.drawText ("The takes come here. Record as often as you like, then choose one.", view.getBounds(), juce::Justification::centred); }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14, 12);
        auto row = r.removeFromTop (24);
        devL.setBounds (row.removeFromLeft (100)); devCombo.setBounds (row);
        r.removeFromTop (6);
        row = r.removeFromTop (24);
        chanL.setBounds (row.removeFromLeft (100)); chanCombo.setBounds (row);
        if (rec.song.play)
        {
            r.removeFromTop (6); playToggle.setBounds (r.removeFromTop (24));
            r.removeFromTop (6); row = r.removeFromTop (24);
            countL.setBounds (row.removeFromLeft (70)); countBox.setBounds (row.removeFromLeft (100)); row.removeFromLeft (14); loopToggle.setBounds (row);
        }
        r.removeFromTop (6); row = r.removeFromTop (24);
        hearToggle.setBounds (row.removeFromLeft (220)); hearLevel.setBounds (row.removeFromLeft (160));
        r.removeFromTop (8);
        meter = r.removeFromTop (30);
        r.removeFromTop (30);
        info.setBounds (r.removeFromBottom (40));
        r.removeFromBottom (4);
        auto btn = r.removeFromBottom (32);
        recBtn.setBounds (btn.removeFromLeft (130)); btn.removeFromLeft (8);
        useBtn.setBounds (btn.removeFromLeft (150));
        closeBtn.setBounds (btn.removeFromRight (90));
        r.removeFromBottom (8);
        view.setBounds (r); list.fit();
    }

private:
    // The takes: click one to choose it, the triangle plays it, the cross throws it away
    struct List : public juce::Component, public juce::SettableTooltipClient
    {
        explicit List (RecordPanel& p) : o (p)
        {
            setWantsKeyboardFocus (false);
            setTooltip ("Click a take to choose it. The triangle plays it on its own, the cross throws it away. On a track the other takes go along: choose another one later with a right-click on the clip, also for a part of it.");
        }
        static constexpr int rowH = 26;
        void fit() { setSize (juce::jmax (10, o.view.getMaximumVisibleWidth()), juce::jmax (o.view.getMaximumVisibleHeight(), (int) o.rec.takes.size() * rowH)); }
        void paint (juce::Graphics& g) override
        {
            const auto th = Config::get().theme();
            for (int i = 0; i < (int) o.rec.takes.size(); ++i)
            {
                const auto& t = o.rec.takes[(size_t) i]; const bool on = i == o.rec.chosen;
                const auto r = juce::Rectangle<int> (0, i * rowH, getWidth(), rowH).reduced (2, 1).toFloat();
                const float cy = r.getCentreY();
                if (on) { g.setColour (th.selection.withAlpha (0.35f)); tk::sqFill (g, r, 3.0f); }
                g.setColour (on ? th.accent : th.textDim); g.drawEllipse (r.getX() + 7.0f, cy - 5.0f, 10.0f, 10.0f, 1.4f);
                if (on) g.fillEllipse (r.getX() + 9.5f, cy - 2.5f, 5.0f, 5.0f);
                g.setColour (th.text); g.setFont (uiFont (12.5f, on));
                g.drawText (t.name, juce::Rectangle<float> (r.getX() + 24.0f, r.getY(), 74.0f, r.getHeight()), juce::Justification::centredLeft, true);
                g.setColour (th.textDim); g.setFont (uiFont (12.0f));
                g.drawText (juce::String (t.heard(), 1) + " s", juce::Rectangle<float> (r.getX() + 98.0f, r.getY(), 50.0f, r.getHeight()), juce::Justification::centredLeft, true);
                const juce::Rectangle<float> w (r.getX() + 152.0f, r.getY() + 3.0f, juce::jmax (1.0f, r.getWidth() - 152.0f - 62.0f), r.getHeight() - 6.0f);
                g.setColour (on ? th.accent2 : th.accent2.withAlpha (0.45f));
                const double from = t.lead * t.rate, len = t.heard() * t.rate;
                for (int x = 0; x < (int) w.getWidth(); ++x)
                {
                    const size_t a = (size_t) (from + len * x / w.getWidth()), b = juce::jmin (t.ch[0].size(), (size_t) (from + len * (x + 1) / w.getWidth()) + 1), by = juce::jmax ((size_t) 1, (b > a ? b - a : 1) / 64);
                    float pk = 0.0f;
                    for (size_t q = a; q < b; q += by) pk = juce::jmax (pk, std::abs (t.ch[0][q]));
                    const float h = juce::jmax (0.5f, juce::jmin (1.0f, pk) * w.getHeight() * 0.5f);
                    g.fillRect (w.getX() + (float) x, w.getCentreY() - h, 1.0f, 2.0f * h);
                }
                const bool plays = o.rec.hearing() == i;
                if (plays && len > 0.0) { g.setColour (th.text); g.fillRect (w.getX() + (float) ((o.rec.hearingAt() - from) / len) * w.getWidth(), w.getY(), 1.5f, w.getHeight()); }
                g.setColour (th.text);
                const float bx = r.getRight() - 50.0f, cx = r.getRight() - 16.0f;
                if (plays) g.fillRect (bx, cy - 4.5f, 9.0f, 9.0f);
                else { juce::Path p; p.addTriangle (bx, cy - 6.0f, bx, cy + 6.0f, bx + 10.0f, cy); g.fillPath (p); }
                g.setColour (th.textDim);
                g.drawLine (cx - 4.0f, cy - 4.0f, cx + 4.0f, cy + 4.0f, 1.6f); g.drawLine (cx - 4.0f, cy + 4.0f, cx + 4.0f, cy - 4.0f, 1.6f);
            }
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            const int i = e.y / rowH;
            if (i < 0 || i >= (int) o.rec.takes.size() || o.rec.isRecording()) return;
            if (e.x > getWidth() - 32) o.rec.remove (i);
            else if (e.x > getWidth() - 62) o.rec.hear (o.rec.hearing() == i ? -1 : i);
            else o.rec.chosen = i;
            o.refreshButtons();
        }
        RecordPanel& o;
    };

    struct Opt { int first, count; };
    void setInfo (const juce::String& t, bool bad = false)
    {
        info.setText (t, juce::dontSendNotification);
        info.setColour (juce::Label::textColourId, bad ? juce::Colours::orangered : Config::get().theme().textDim);
    }

    // A device was picked: open it, list its channels (each one as mono, neighbouring pairs as stereo) and pick a default.
    void chooseDevice()
    {
        if (rec.isRecording()) stopRec();
        const int i = devCombo.getSelectedId() - 1;
        if (i < 0 || i >= inputs.size()) return;
        auto setup = dm.getAudioDeviceSetup();
        setup.inputDeviceName = inputs[i];
        setup.useDefaultInputChannels = true;
        const auto err = dm.setAudioDeviceSetup (setup, true);
        if (err.isNotEmpty()) { setInfo ("Could not open this input: " + err, true); chanCombo.clear (juce::dontSendNotification); opts.clear(); return; }
        juce::StringArray names;
        if (auto* d = dm.getCurrentAudioDevice()) names = d->getInputChannelNames();
        opts.clear(); chanCombo.clear (juce::dontSendNotification);
        auto nm = [&] (int c) { return c < names.size() ? names[c] : "Input " + juce::String (c + 1); };
        for (int c = 0; c + 1 < names.size(); c += 2) { opts.push_back ({ c, 2 }); chanCombo.addItem ("Stereo: " + nm (c) + " + " + nm (c + 1), (int) opts.size()); }
        for (int c = 0; c < names.size(); ++c) { opts.push_back ({ c, 1 }); chanCombo.addItem ("Mono: " + nm (c), (int) opts.size()); }
        if (opts.empty()) { setInfo ("This device has no input channels.", true); return; }
        chanCombo.setSelectedId (1, juce::dontSendNotification);
        applyChannels();
    }

    void applyChannels()
    {
        if (rec.isRecording()) stopRec();
        const int i = chanCombo.getSelectedId() - 1;
        if (i < 0 || i >= (int) opts.size()) return;
        auto setup = dm.getAudioDeviceSetup();
        setup.useDefaultInputChannels = false;
        setup.inputChannels.clear();
        setup.inputChannels.setRange (opts[(size_t) i].first, opts[(size_t) i].count, true);
        const auto err = dm.setAudioDeviceSetup (setup, true);
        if (err.isNotEmpty()) { setInfo ("Could not open these channels: " + err, true); return; }
        chanCount = opts[(size_t) i].count;
        setInfo (juce::String (chanCount == 2 ? "Stereo" : "Mono") + " input ready. Press Record. " + (rec.song.play && playToggle.getToggleState() ? "The song plays along: use headphones, or the microphone hears it too." : "Keep the level below the red."));
        repaint();
    }

    juce::String timeText() const
    {
        if (rec.waiting()) return "count-in...";
        const double secs = rec.isRecording() ? rec.seconds() : rec.chosen >= 0 && rec.chosen < (int) rec.takes.size() ? rec.takes[(size_t) rec.chosen].heard() : 0.0;
        return juce::String::formatted ("%d:%04.1f", (int) (secs / 60.0), std::fmod (secs, 60.0));
    }

    void startRec()
    {
        if (chanCount < 1 || ! inputReady.load()) { setInfo ("Choose an input first.", true); return; }
        const bool with = rec.song.play && playToggle.getToggleState(), loop = with && loopToggle.getToggleState();
        rec.start (rate.load(), chanCount, with, with ? juce::jmax (0, countBox.getSelectedId() - 1) : 0, loop);
        setInfo (loop ? "Recording. The pattern goes round: every round is a take. Press Stop when you have a good one." : "Recording...");
        refreshButtons();
    }

    void stopRec()
    {
        int lat = 0;
        if (auto* d = dm.getCurrentAudioDevice()) lat = d->getInputLatencyInSamples() + d->getOutputLatencyInSamples();
        const bool with = rec.song.play && playToggle.getToggleState();
        const int n = rec.stop (lat);
        if (n == 0) setInfo (with ? "Stopped before the song began: nothing was kept." : "Nothing was recorded.");
        else setInfo ((n == 1 ? juce::String::formatted ("Recorded %.1f s. ", rec.takes.back().heard()) : juce::String (n) + " takes were recorded. ")
                       + (rec.song.play ? "Press \"Put it on the track\" to use the chosen take (the others go along), or record again." : "Press \"Use recording\" to put the chosen take in the instrument, or record again."));
        refreshButtons();
        view.setViewPosition (0, juce::jmax (0, list.getHeight() - view.getHeight()));
    }

    void refreshButtons()
    {
        const bool on = rec.isRecording(), with = playToggle.getToggleState();
        recBtn.setButtonText (on ? "Stop" : rec.takes.empty() ? "Record" : "Record again");
        recBtn.setColour (juce::TextButton::buttonColourId, on ? juce::Colour (0xffc0392b) : Config::get().theme().raised);
        useBtn.setEnabled (! rec.takes.empty() || on);
        devCombo.setEnabled (! on); chanCombo.setEnabled (! on);
        playToggle.setEnabled (! on); countBox.setEnabled (! on && with); loopToggle.setEnabled (! on && with);
        recBtn.setEnabled (chanCount > 0 && ! opts.empty());
        list.fit(); list.repaint(); repaint();
    }

    void timerCallback() override
    {
        if (isShowing()) wasShown = true;
        else if (wasShown) { wasShown = false; if (rec.isRecording()) stopRec(); if (onClose) onClose(); return; }   // the window was closed with its X
        if (rec.isRecording()) { rec.drain(); if (rec.full()) stopRec(); }
        for (auto& p : rec.peak) p.store (p.load() * 0.85f);              // meter fall-off (the audio thread raises it again)
        if (const int h = rec.hearing(); h >= 0 || lastHeard >= 0) { lastHeard = h; list.repaint(); }
        repaint (0, meter.getY(), getWidth(), meter.getHeight() + 30);
    }

    void audioDeviceAboutToStart (juce::AudioIODevice* d) override { rate = d != nullptr ? d->getCurrentSampleRate() : 44100.0; inputReady = d != nullptr && d->getActiveInputChannels().countNumberOfSetBits() > 0; }
    void audioDeviceStopped() override { inputReady = false; }
    void audioDeviceIOCallbackWithContext (const float* const* in, int nIn, float* const* out, int nOut, int n, const juce::AudioIODeviceCallbackContext&) override
    {
        for (int c = 0; c < nOut; ++c) if (out[c] != nullptr) juce::FloatVectorOperations::clear (out[c], n);   // (added to what the song plays)
        rec.process (in, nIn, out, nOut, n, rate.load(), chanCount);
    }

    juce::AudioDeviceManager& dm;
    juce::AudioDeviceManager::AudioDeviceSetup origSetup;
    TakeRecorder rec;
    juce::StringArray inputs;
    std::vector<Opt> opts;
    juce::Label devL, chanL, countL, info;
    juce::ComboBox devCombo, chanCombo, countBox;
    juce::TextButton recBtn { "Record" }, useBtn { "Use recording" }, closeBtn { "Close" };
    juce::ToggleButton playToggle { "Play the song while recording, and line the take up with it" }, loopToggle { "Repeat the pattern: every round is a take" }, hearToggle { "Hear yourself (use headphones)" };
    juce::Slider hearLevel;
    juce::Rectangle<int> meter;
    juce::Viewport view;
    List list;
    bool wasShown = false;
    int chanCount = 0, lastHeard = -1;
    std::atomic<bool> inputReady { false };
    std::atomic<double> rate { 44100.0 };
};
} // namespace tk
