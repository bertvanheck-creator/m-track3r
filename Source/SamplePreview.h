#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Look.h"

namespace tk
{
// Side panel of the sample browser: plays the selected audio file straight away (through a second callback on the device manager,
// so it never touches the song engine).
class SamplePreview : public juce::FilePreviewComponent
{
public:
    explicit SamplePreview (juce::AudioDeviceManager& dm) : devices (dm)
    {
        formats.registerBasicFormats();
        player.setSource (&transport);
        devices.addAudioCallback (&player);
        setSize (160, 120);
    }

    ~SamplePreview() override
    {
        transport.stop();
        devices.removeAudioCallback (&player);
        player.setSource (nullptr);
        transport.setSource (nullptr);
    }

    void selectedFileChanged (const juce::File& f) override
    {
        transport.stop();
        transport.setSource (nullptr);
        source.reset();
        info.clear();
        if (f.existsAsFile())
            if (auto* r = formats.createReaderFor (f))
            {
                const double secs = r->sampleRate > 0 ? (double) r->lengthInSamples / r->sampleRate : 0.0;
                info = f.getFileName() + "\n" + juce::String (secs, 2) + " s, " + juce::String ((int) r->sampleRate) + " Hz\n"
                       + (r->numChannels > 1 ? "stereo" : "mono");
                source = std::make_unique<juce::AudioFormatReaderSource> (r, true);
                transport.setSource (source.get(), 0, nullptr, r->sampleRate);
                transport.setGain (0.8f);
                transport.setPosition (0.0);
                transport.start();
            }
        repaint();
    }

    void mouseDown (const juce::MouseEvent&) override // click the panel to play the sample again
    {
        if (source != nullptr) { transport.setPosition (0.0); transport.start(); }
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().reduced (6);
        g.setColour (findColour (juce::Label::textColourId));
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText ("Preview", r.removeFromTop (18), juce::Justification::centredLeft);
        g.setFont (juce::FontOptions (12.0f));
        g.drawFittedText (info.isEmpty() ? "Select an audio file\nto hear it.\nClick here to replay." : info + "\n\nClick here to replay.", r, juce::Justification::topLeft, 6);
    }

private:
    juce::AudioDeviceManager& devices;
    juce::AudioFormatManager formats;
    juce::AudioSourcePlayer player;
    juce::AudioTransportSource transport;
    std::unique_ptr<juce::AudioFormatReaderSource> source;
    juce::String info;
};
}
