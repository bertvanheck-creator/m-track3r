#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <cmath>

namespace tk
{
// What hosted plug-ins are told about the song's timeline (tempo, bar/beat position, playing), so tempo-synced
// delays, LFOs, arpeggiators, sequencers... follow the tracker. Written by the engine, read by VST2 and VST3 plug-ins.
struct HostTransport
{
    std::atomic<double> bpm { 120.0 };
    std::atomic<double> ppq { 0.0 };            // quarter notes since the song started playing
    std::atomic<juce::int64> samples { 0 };     // samples since the song started playing
    std::atomic<bool> playing { false };
    std::atomic<bool> looping { false };
    std::atomic<int> sigNum { 4 }, sigDen { 4 };
};
inline HostTransport hostTransport;
inline std::atomic<int> hostTimeQueries { 0 }; // how often plug-ins asked (dev diagnostics)

class TransportPlayHead : public juce::AudioPlayHead
{
public:
    juce::Optional<PositionInfo> getPosition() const override
    {
        hostTimeQueries.fetch_add (1);
        PositionInfo info;
        const double ppq = hostTransport.ppq.load();
        const int num = hostTransport.sigNum.load(), den = hostTransport.sigDen.load();
        const double beatsPerBar = num * 4.0 / (double) juce::jmax (1, den);
        info.setBpm (hostTransport.bpm.load());
        info.setTimeSignature (TimeSignature { num, den });
        info.setPpqPosition (ppq);
        info.setPpqPositionOfLastBarStart (std::floor (ppq / beatsPerBar) * beatsPerBar);
        info.setTimeInSamples (hostTransport.samples.load());
        info.setIsPlaying (hostTransport.playing.load());
        info.setIsRecording (false);
        info.setIsLooping (hostTransport.looping.load());
        return info;
    }
};
inline TransportPlayHead transportPlayHead;
} // namespace tk
