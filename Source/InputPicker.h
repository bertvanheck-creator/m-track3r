#pragma once
#include "Config.h"
#include <juce_audio_devices/juce_audio_devices.h>
#include <atomic>
#include <functional>
#include <vector>

namespace tk
{
// Which audio input is listened to: the device and its channels (one channel = mono, two = stereo). Used by the recording window and by the live voice. The input is
// opened next to the normal output; when this goes away the sound card is given back the way it was.
class InputPicker : public juce::Component
{
public:
    std::function<void()> before;                                    // the input is about to change (a recording stops)
    std::function<void()> opened;                                    // it is open now
    std::function<void (const juce::String&)> failed;

    explicit InputPicker (juce::AudioDeviceManager& m) : dm (m), origSetup (m.getAudioDeviceSetup())
    {
        for (auto* l : { &devL, &chanL }) { l->setFont (uiFont (12.0f, true)); addAndMakeVisible (*l); }
        devL.setText ("Input device", juce::dontSendNotification);
        chanL.setText ("Channels", juce::dontSendNotification);
        addAndMakeVisible (devCombo); addAndMakeVisible (chanCombo);
        setWantsKeyboardFocus (false);
    }
    ~InputPicker() override
    {
        const auto cur = dm.getAudioDeviceSetup();                   // give the device back the way it was (no input open)
        if (cur.inputDeviceName != origSetup.inputDeviceName || cur.inputChannels != origSetup.inputChannels || cur.useDefaultInputChannels != origSetup.useDefaultInputChannels)
        {
            const auto e = dm.setAudioDeviceSetup (origSetup, true);
            (void) e;
        }
    }

    // Looks for the inputs and opens the one that was used last (or the standard one of the computer). Call it when the functions above are set.
    void start()
    {
        auto* type = dm.getCurrentDeviceTypeObject();
        if (type != nullptr) { type->scanForDevices(); inputs = type->getDeviceNames (true); }
        for (int i = 0; i < inputs.size(); ++i) devCombo.addItem (inputs[i], i + 1);
        if (inputs.isEmpty()) { if (failed) failed ("No audio input device was found. Connect a microphone or interface and reopen this window."); }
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
    }
    int channels() const { return chanCount.load(); }                       // 0: nothing is open
    bool ready() const { return chanCount.load() > 0 && ! opts.empty(); }
    void lock (bool on) { devCombo.setEnabled (! on); chanCombo.setEnabled (! on); }
    void plainNames()   // (the manual's pictures: the same names for everybody, not those of this computer)
    {
        devCombo.clear (juce::dontSendNotification); devCombo.addItem ("Microphone (USB audio interface)", 1); devCombo.setSelectedId (1, juce::dontSendNotification);
        chanCombo.clear (juce::dontSendNotification); chanCombo.addItem ("Mono: Input 1", 1); chanCombo.setSelectedId (1, juce::dontSendNotification);
    }
    static constexpr int kHeight = 54;
    void resized() override
    {
        auto r = getLocalBounds();
        auto row = r.removeFromTop (24);
        devL.setBounds (row.removeFromLeft (100)); devCombo.setBounds (row);
        r.removeFromTop (6);
        row = r.removeFromTop (24);
        chanL.setBounds (row.removeFromLeft (100)); chanCombo.setBounds (row);
    }

private:
    struct Opt { int first, count; };

    // A device was picked: open it, list its channels (each one as mono, neighbouring pairs as stereo) and pick a default.
    void chooseDevice()
    {
        if (before) before();
        const int i = devCombo.getSelectedId() - 1;
        if (i < 0 || i >= inputs.size()) return;
        auto setup = dm.getAudioDeviceSetup();
        setup.inputDeviceName = inputs[i];
        setup.useDefaultInputChannels = true;
        const auto err = dm.setAudioDeviceSetup (setup, true);
        if (err.isNotEmpty()) { chanCombo.clear (juce::dontSendNotification); opts.clear(); if (failed) failed ("Could not open this input: " + err); return; }
        juce::StringArray names;
        if (auto* d = dm.getCurrentAudioDevice()) names = d->getInputChannelNames();
        opts.clear(); chanCombo.clear (juce::dontSendNotification);
        auto nm = [&] (int c) { return c < names.size() ? names[c] : "Input " + juce::String (c + 1); };
        for (int c = 0; c + 1 < names.size(); c += 2) { opts.push_back ({ c, 2 }); chanCombo.addItem ("Stereo: " + nm (c) + " + " + nm (c + 1), (int) opts.size()); }
        for (int c = 0; c < names.size(); ++c) { opts.push_back ({ c, 1 }); chanCombo.addItem ("Mono: " + nm (c), (int) opts.size()); }
        if (opts.empty()) { if (failed) failed ("This device has no input channels."); return; }
        chanCombo.setSelectedId (1, juce::dontSendNotification);
        applyChannels();
    }

    void applyChannels()
    {
        if (before) before();
        const int i = chanCombo.getSelectedId() - 1;
        if (i < 0 || i >= (int) opts.size()) return;
        auto setup = dm.getAudioDeviceSetup();
        setup.useDefaultInputChannels = false;
        setup.inputChannels.clear();
        setup.inputChannels.setRange (opts[(size_t) i].first, opts[(size_t) i].count, true);
        const auto err = dm.setAudioDeviceSetup (setup, true);
        if (err.isNotEmpty()) { if (failed) failed ("Could not open these channels: " + err); return; }
        chanCount = opts[(size_t) i].count;
        if (opened) opened();
    }

    juce::AudioDeviceManager& dm;
    juce::AudioDeviceManager::AudioDeviceSetup origSetup;
    juce::StringArray inputs;
    std::vector<Opt> opts;
    juce::Label devL, chanL;
    juce::ComboBox devCombo, chanCombo;
    std::atomic<int> chanCount { 0 };   // (the audio thread reads it too)
};
} // namespace tk
