#pragma once
#include "Config.h"
#include <juce_audio_devices/juce_audio_devices.h>
#include <atomic>
#include <functional>
#include <vector>

namespace tk
{
// Audio recording window: pick the audio input device and which of its channels to record (one channel = mono, two = stereo),
// watch the level, Record / Stop, then "Use recording" hands the audio to the caller (which puts it in an instrument).
// While the window is open the input device is opened next to the normal output; closing the window restores the previous setup.
class RecordPanel : public juce::Component, private juce::AudioIODeviceCallback, private juce::Timer
{
public:
    std::function<void (juce::AudioBuffer<float>&, double rate)> onUse;   // the recording the user accepted
    std::function<void()> onClose;

    explicit RecordPanel (juce::AudioDeviceManager& m) : dm (m)
    {
        origSetup = dm.getAudioDeviceSetup();
        setSize (500, 300);
        for (auto* l : { &devL, &chanL }) { l->setFont (uiFont (12.0f, true)); addAndMakeVisible (*l); }
        devL.setText ("Input device", juce::dontSendNotification);
        chanL.setText ("Channels", juce::dontSendNotification);
        addAndMakeVisible (devCombo); addAndMakeVisible (chanCombo);
        for (auto* b : { &recBtn, &useBtn, &closeBtn }) { b->setWantsKeyboardFocus (false); addAndMakeVisible (*b); }
        info.setFont (uiFont (12.0f)); info.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (info);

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

        recBtn.onClick = [this] { recording ? stopRec() : startRec(); };
        useBtn.onClick = [this]
        {
            if (recording) stopRec();
            if (! hasTake()) return;
            juce::AudioBuffer<float> b (takeChans, (int) take[0].size());
            for (int c = 0; c < takeChans; ++c) b.copyFrom (c, 0, take[(size_t) c].data(), b.getNumSamples());
            if (onUse) onUse (b, takeRate);
        };
        closeBtn.onClick = [this] { if (onClose) onClose(); };
        dm.addAudioCallback (this);
        startTimerHz (30);
        refreshButtons();
    }

    ~RecordPanel() override
    {
        stopTimer();
        dm.removeAudioCallback (this);
        auto cur = dm.getAudioDeviceSetup();                        // give the device back the way it was (no input open)
        if (cur.inputDeviceName != origSetup.inputDeviceName || cur.inputChannels != origSetup.inputChannels || cur.useDefaultInputChannels != origSetup.useDefaultInputChannels)
        {
            const auto e = dm.setAudioDeviceSetup (origSetup, true);
            (void) e;
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        g.fillAll (th.card);
        const auto m = meterArea();
        g.setColour (th.patBg);
        tk::sqFill (g, m.toFloat(), 4.0f);
        const int n = juce::jmax (1, chanCount);
        const float rowH = (float) m.getHeight() / (float) n;
        for (int c = 0; c < n; ++c)
        {
            const float pk = c < 2 ? peak[c].load() : 0.0f;
            const float db = juce::Decibels::gainToDecibels (pk, -60.0f);
            const float f = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
            auto r = juce::Rectangle<float> ((float) m.getX() + 2, (float) m.getY() + 2 + c * rowH, (float) (m.getWidth() - 4) * f, rowH - 4.0f);
            g.setColour (pk >= 0.99f ? juce::Colours::red : db > -6.0f ? juce::Colour (0xffe6b422) : juce::Colour (0xff3ddc84));
            tk::sqFill (g, r, 3.0f);
        }
        g.setColour (th.textDim);
        g.setFont (uiFont (11.0f));
        g.drawText (n == 2 ? "L / R level" : "level", m.getX() + 6, m.getBottom() + 1, 160, 14, juce::Justification::centredLeft);
        g.setColour (th.text);
        g.setFont (uiFont (22.0f, true));
        g.drawText (timeText(), getWidth() - 190, m.getBottom() - 4, 180, 28, juce::Justification::centredRight);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14, 12);
        auto row = r.removeFromTop (24);
        devL.setBounds (row.removeFromLeft (100)); devCombo.setBounds (row);
        r.removeFromTop (6);
        row = r.removeFromTop (24);
        chanL.setBounds (row.removeFromLeft (100)); chanCombo.setBounds (row);
        r.removeFromTop (10);
        info.setBounds (r.removeFromBottom (54).reduced (0, 0));
        auto btn = r.removeFromBottom (32);
        recBtn.setBounds (btn.removeFromLeft (130)); btn.removeFromLeft (8);
        useBtn.setBounds (btn.removeFromLeft (150));
        closeBtn.setBounds (btn.removeFromRight (90));
        r.removeFromBottom (6);
        meter = r.withTrimmedBottom (0);
    }

private:
    juce::Rectangle<int> meterArea() const { return meter.withHeight (juce::jmax (24, juce::jmin (64, meter.getHeight() - 34))); }

    struct Opt { int first, count; };
    void setInfo (const juce::String& t, bool bad = false)
    {
        info.setText (t, juce::dontSendNotification);
        info.setColour (juce::Label::textColourId, bad ? juce::Colours::orangered : Config::get().theme().textDim);
    }

    // A device was picked: open it, list its channels (each one as mono, neighbouring pairs as stereo) and pick a default.
    void chooseDevice()
    {
        if (recording) stopRec();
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
        if (recording) stopRec();
        const int i = chanCombo.getSelectedId() - 1;
        if (i < 0 || i >= (int) opts.size()) return;
        auto setup = dm.getAudioDeviceSetup();
        setup.useDefaultInputChannels = false;
        setup.inputChannels.clear();
        setup.inputChannels.setRange (opts[(size_t) i].first, opts[(size_t) i].count, true);
        const auto err = dm.setAudioDeviceSetup (setup, true);
        if (err.isNotEmpty()) { setInfo ("Could not open these channels: " + err, true); return; }
        chanCount = opts[(size_t) i].count;
        setInfo (juce::String (chanCount == 2 ? "Stereo" : "Mono") + " input ready. Press Record. Nothing is played back while recording.");
        repaint();
    }

    bool hasTake() const { return takeChans > 0 && ! take[0].empty(); }
    juce::String timeText() const
    {
        const double secs = recording ? (double) cur[0].size() / juce::jmax (1.0, rate.load()) : hasTake() ? (double) take[0].size() / takeRate : 0.0;
        return juce::String::formatted ("%d:%04.1f", (int) (secs / 60.0), std::fmod (secs, 60.0));
    }

    void startRec()
    {
        if (chanCount < 1 || ! inputReady.load()) { setInfo ("Choose an input first.", true); return; }
        { const juce::ScopedLock sl (fifoLock); fifo[0].clear(); fifo[1].clear(); }
        cur[0].clear(); cur[1].clear();
        recChans = chanCount;
        { const juce::ScopedLock sl (fifoLock); for (auto& f : fifo) f.reserve ((size_t) (rate.load() * 2.0)); }   // no allocation on the audio thread for the first seconds
        recording = true;
        setInfo ("Recording...");
        refreshButtons();
    }

    void stopRec()
    {
        recording = false;
        drain();
        takeChans = recChans; takeRate = rate.load();
        take[0] = std::move (cur[0]); take[1] = std::move (cur[1]);
        cur[0].clear(); cur[1].clear();
        if (hasTake()) setInfo (juce::String::formatted ("Recorded %.1f s. Press \"Use recording\" to put it in the instrument, or record again.", (double) take[0].size() / takeRate));
        refreshButtons();
    }

    void refreshButtons()
    {
        recBtn.setButtonText (recording ? "Stop" : hasTake() ? "Record again" : "Record");
        recBtn.setColour (juce::TextButton::buttonColourId, recording ? juce::Colour (0xffc0392b) : Config::get().theme().raised);
        useBtn.setEnabled (hasTake() || recording);
        devCombo.setEnabled (! recording); chanCombo.setEnabled (! recording);
        recBtn.setEnabled (chanCount > 0 && ! opts.empty());
    }

    void drain()
    {
        std::vector<float> a, b;
        { const juce::ScopedLock sl (fifoLock); a.swap (fifo[0]); b.swap (fifo[1]); }
        if (! recording) return;
        cur[0].insert (cur[0].end(), a.begin(), a.end());
        if (recChans == 2) cur[1].insert (cur[1].end(), b.begin(), b.end());
        if ((double) cur[0].size() > rate.load() * 600.0) stopRec();      // ten minutes is the limit
    }

    void timerCallback() override
    {
        if (isShowing()) wasShown = true;
        else if (wasShown) { wasShown = false; if (recording) stopRec(); if (onClose) onClose(); return; }   // the window was closed with its X
        if (recording) drain();
        for (auto& p : peak) p.store (p.load() * 0.85f);                  // meter fall-off (the audio thread raises it again)
        repaint();
    }

    void audioDeviceAboutToStart (juce::AudioIODevice* d) override { rate = d != nullptr ? d->getCurrentSampleRate() : 44100.0; inputReady = d != nullptr && d->getActiveInputChannels().countNumberOfSetBits() > 0; }
    void audioDeviceStopped() override { inputReady = false; }
    void audioDeviceIOCallbackWithContext (const float* const* in, int nIn, float* const* out, int nOut, int n, const juce::AudioIODeviceCallbackContext&) override
    {
        for (int c = 0; c < nOut; ++c) if (out[c] != nullptr) juce::FloatVectorOperations::clear (out[c], n);   // this callback adds nothing to the output
        for (int c = 0; c < 2; ++c)
        {
            const float* src = c < nIn ? in[c] : nullptr;
            float pk = 0.0f;
            if (src != nullptr) for (int i = 0; i < n; ++i) pk = juce::jmax (pk, std::abs (src[i]));
            if (pk > peak[c].load()) peak[c].store (pk);
        }
        if (! recording.load()) return;
        const juce::ScopedTryLock sl (fifoLock);                         // never wait on the audio thread: a missed block is a rare tiny gap
        if (! sl.isLocked()) return;
        for (int c = 0; c < recChans && c < 2; ++c)
        {
            const float* src = c < nIn ? in[c] : (nIn > 0 ? in[0] : nullptr);
            if (src != nullptr) fifo[c].insert (fifo[c].end(), src, src + n);
            else fifo[c].insert (fifo[c].end(), (size_t) n, 0.0f);
        }
    }

    juce::AudioDeviceManager& dm;
    juce::AudioDeviceManager::AudioDeviceSetup origSetup;
    juce::StringArray inputs;
    std::vector<Opt> opts;
    juce::Label devL, chanL, info;
    juce::ComboBox devCombo, chanCombo;
    juce::TextButton recBtn { "Record" }, useBtn { "Use recording" }, closeBtn { "Close" };
    juce::Rectangle<int> meter;

    bool wasShown = false;
    int chanCount = 0, recChans = 1, takeChans = 0;
    std::atomic<bool> recording { false }, inputReady { false };
    std::atomic<double> rate { 44100.0 };
    std::atomic<float> peak[2] { { 0.0f }, { 0.0f } };
    double takeRate = 44100.0;
    juce::CriticalSection fifoLock;
    std::vector<float> fifo[2], cur[2], take[2];
};
} // namespace tk
