#pragma once
// Audition: hear what a generator would write without writing it. The part is generated into a small song of its own, rendered offline (through an
// Engine of its own, like an export) into a stereo buffer that folds the tail onto the start, and the live output loops that buffer.
#include "Engine.h"
#include <memory>

namespace tk
{
// Renders `song` once from its first order slot (the song ends after the last row) into a buffer that loops without a gap.
inline std::shared_ptr<juce::AudioBuffer<float>> renderLoop (Song& song, double sr, double maxSeconds = 24.0)
{
    auto off = std::make_unique<Engine> (song);   // (big: keep it off the stack)
    off->prepareToPlay (512, sr);
    off->endOnWrap = true;
    off->play (0, 0);
    std::vector<float> L, R;
    juce::AudioBuffer<float> blk (2, 512);
    const juce::int64 maxS = (juce::int64) (sr * maxSeconds);
    juce::int64 samples = 0, tail = 0;
    while (samples < maxS)
    {
        blk.clear();
        juce::AudioSourceChannelInfo info (&blk, 0, 512);
        off->getNextAudioBlock (info);
        L.insert (L.end(), blk.getReadPointer (0), blk.getReadPointer (0) + 512);
        R.insert (R.end(), blk.getReadPointer (1), blk.getReadPointer (1) + 512);
        samples += 512;
        if (! off->isPlaying() && (tail += 512) >= (juce::int64) (sr * 2.5)) break;
    }
    const juce::int64 len = juce::jmax<juce::int64> (1, juce::jmin<juce::int64> ((juce::int64) L.size(), off->getPlayedSamples()));
    for (juce::int64 i = 0; i + len < (juce::int64) L.size() && i < len; ++i) { L[(size_t) i] += L[(size_t) (len + i)]; R[(size_t) i] += R[(size_t) (len + i)]; }   // the ring-out wraps onto the start
    auto out = std::make_shared<juce::AudioBuffer<float>> (2, (int) len);
    out->copyFrom (0, 0, L.data(), (int) len);
    out->copyFrom (1, 0, R.data(), (int) len);
    return out;
}

// The loop player of the live output. The audio thread only try-locks, so a swap never blocks it.
class AuditionPlayer
{
public:
    void start (std::shared_ptr<const juce::AudioBuffer<float>> b)
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        buf = std::move (b);
        pos = 0;
    }
    void stop()
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        buf.reset();
    }
    bool active() const { const juce::SpinLock::ScopedLockType sl (lock); return buf != nullptr; }
    // adds n samples to l / r (r may be null)
    void add (float* l, float* r, int n, float gain = 0.9f)
    {
        const juce::SpinLock::ScopedTryLockType tl (lock);
        if (! tl.isLocked() || buf == nullptr || buf->getNumSamples() < 1) return;
        const int len = buf->getNumSamples();
        const float* sl = buf->getReadPointer (0);
        const float* sr = buf->getNumChannels() > 1 ? buf->getReadPointer (1) : sl;
        for (int i = 0; i < n; ++i)
        {
            if (pos >= len) pos = 0;
            l[i] = juce::jlimit (-1.0f, 1.0f, l[i] + sl[pos] * gain);
            if (r) r[i] = juce::jlimit (-1.0f, 1.0f, r[i] + sr[pos] * gain);
            ++pos;
        }
    }
private:
    mutable juce::SpinLock lock;
    std::shared_ptr<const juce::AudioBuffer<float>> buf;
    int pos = 0;
};
}
