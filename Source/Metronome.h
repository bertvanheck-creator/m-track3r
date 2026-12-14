#pragma once
#include "Engine.h"
#include "Audition.h"
#include <atomic>
#include <cmath>

namespace tk
{
// The metronome click. It is not part of the Engine: the live audio device plays this source, which runs the engine and then adds a click
// to the device buffer on every beat the engine reports (Engine::beatEvt). Exports, bounces, freezes and the tests render through an Engine
// of their own and never see this class, so a click can not end up in a rendered file.
struct ClickVoice
{
    double age = 1.0e9;           // samples since the click started
    double freq = 1000.0;
    float gain = 0.0f;

    void start (bool accent) { age = 0.0; freq = accent ? 1760.0 : 1175.0; gain = accent ? 1.0f : 0.65f; }
    bool active (double sr) const { return age < 0.07 * sr; }

    // adds n samples of the click, scaled by vol, to l and r (r may be null)
    void add (float* l, float* r, int n, double sr, float vol)
    {
        for (int i = 0; i < n && active (sr); ++i, age += 1.0)
        {
            const double t = age / sr;
            const double env = std::exp (-t * 230.0) * juce::jmin (1.0, t / 0.0006);   // a woodblock-like tick: short attack, ~4 ms decay
            const double ph = juce::MathConstants<double>::twoPi * freq * t;
            const float s = (float) ((std::sin (ph) + 0.30 * std::sin (2.76 * ph) * std::exp (-t * 500.0)) * env) * gain * vol;
            l[i] = juce::jlimit (-1.0f, 1.0f, l[i] + s);
            if (r) r[i] = juce::jlimit (-1.0f, 1.0f, r[i] + s);
        }
    }
};

class MetronomeSource : public juce::AudioSource
{
public:
    explicit MetronomeSource (Engine& e) : eng (e) {}

    std::atomic<bool> on { false };
    std::atomic<float> volume { 0.5f };
    // (0.3.266) the preview of the clip editor: an engine of its own next to the song (never part of an export). Null: none.
    static constexpr int kExtraBlock = 512;
    void setExtra (Engine* e) { const juce::SpinLock::ScopedLockType sl (extraLock); extra = e; }
    AuditionPlayer audition;   // a generator's part looping on the live output (never part of an export): see Audition.h

    void prepareToPlay (int samplesPerBlock, double sampleRate) override { eng.prepareToPlay (samplesPerBlock, sampleRate); }
    void releaseResources() override { eng.releaseResources(); }

    void getNextAudioBlock (const juce::AudioSourceChannelInfo& info) override
    {
        eng.getNextAudioBlock (info);   // the song, exactly as an export would render it
        const double sr = juce::jmax (8000.0, eng.getSampleRate());
        const bool enabled = on.load();
        auto* buf = info.buffer;
        if (buf->getNumChannels() < 1) return;
        float* l = buf->getWritePointer (0, info.startSample);
        float* r = buf->getNumChannels() > 1 ? buf->getWritePointer (1, info.startSample) : nullptr;
        const float vol = juce::jlimit (0.0f, 1.0f, volume.load());
        int pos = 0;
        for (int k = 0; k < eng.nBeatEvt; ++k)
        {
            const int at = juce::jlimit (pos, info.numSamples, eng.beatEvt[k].at);
            if (voice.active (sr)) voice.add (l + pos, r ? r + pos : nullptr, at - pos, sr, vol);
            pos = at;
            if (enabled || eng.beatEvt[k].count) voice.start (eng.beatEvt[k].accent);
        }
        if (voice.active (sr)) voice.add (l + pos, r ? r + pos : nullptr, info.numSamples - pos, sr, vol);
        audition.add (l, r, info.numSamples);
        if (const juce::SpinLock::ScopedTryLockType tl (extraLock); tl.isLocked() && extra != nullptr)
            for (int at = 0; at < info.numSamples; at += kExtraBlock)
            {
                const int n = juce::jmin (kExtraBlock, info.numSamples - at);
                extraBuf.clear();
                extra->getNextAudioBlock ({ &extraBuf, 0, n });
                for (int i = 0; i < n; ++i)
                {
                    l[at + i] = juce::jlimit (-1.0f, 1.0f, l[at + i] + extraBuf.getSample (0, i));
                    if (r) r[at + i] = juce::jlimit (-1.0f, 1.0f, r[at + i] + extraBuf.getSample (1, i));
                }
            }
        // (a click that is still ringing when the switch is turned off just finishes)
    }

private:
    Engine& eng;
    Engine* extra = nullptr; juce::SpinLock extraLock;
    juce::AudioBuffer<float> extraBuf { 2, kExtraBlock };
    ClickVoice voice;
};
}
