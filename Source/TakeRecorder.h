#pragma once
// What the recording window records (0.3.266): the sound that comes in becomes a take, every recording one more, and the takes stay next to each other until one is
// chosen. With the song: a count-in, the place of the song in the take (so it can be lined up), and a pattern that repeats gives a take for every round.
// No window and no sound card in here, so the self-test can run it on an engine of its own.
#include "HqDsp.h"
#include <atomic>
#include <functional>
#include <vector>

namespace tk
{
struct RecTake
{
    std::vector<float> ch[2]; int chans = 1;
    double rate = 44100.0;
    double lead = 0.0;      // the seconds before the song was heard
    double length = 0.0;    // how long it should play from there (0: to its end)
    juce::String name;
    int row = -1;           // the row of the song it was recorded from (-1: without the song)
    double seconds() const { return (double) ch[0].size() / juce::jmax (1.0, rate); }
    double heard() const { const double left = juce::jmax (0.0, seconds() - lead); return length > 0.0 ? juce::jmin (length, left) : left; }
};

class TakeRecorder
{
public:
    struct WithSong
    {
        std::function<void (int, bool)> play;             // start the song at the place of the recording: bars to count first, and whether its pattern repeats
        std::function<void()> stop;
        std::function<juce::int64()> played;              // samples the song has played since then (0: not yet, also while it counts)
        std::function<int()> late;                        // samples the song comes later out of the engine (plug-in latency)
        std::function<std::vector<juce::int64>()> rounds; // where (samples played) every next round began
        std::function<int (bool)> row;                    // the row it starts on (a pattern that repeats starts on its first row)
        int firstNumber = 1;                              // the number of the first take
    };
    WithSong song;
    std::vector<RecTake> takes;        // (changed by the message thread only, under takeLock; the audio thread reads the one it plays)
    int chosen = -1;
    static constexpr int kMaxTakes = 64;

    bool isRecording() const { return recording.load(); }
    bool waiting() const { return recording.load() && withSong && songAt.load() < 0; }   // counting in
    double seconds() const
    {
        if (! withSong) return (double) cur[0].size() / rate;
        return songAt.load() < 0 ? 0.0 : juce::jmax (0.0, (double) ((juce::int64) cur[0].size() - songAt.load()) / rate);
    }

    void start (double deviceRate, int chans, bool playSong, int countBars, bool repeat)
    {
        hear (-1);
        { const juce::ScopedLock sl (fifoLock); for (auto& f : fifo) { f.clear(); f.reserve ((size_t) (deviceRate * 2.0)); } }   // no allocation on the audio thread for the first seconds
        cur[0].clear(); cur[1].clear();
        rate = deviceRate; recChans = juce::jlimit (1, 2, chans);
        captured = 0; missed = 0; songAt = -1; withSong = song.play && playSong; loop = withSong && repeat;
        fromRow = withSong && song.row ? song.row (loop) : withSong ? 0 : -1;
        if (withSong) song.play (countBars, loop);
        recording = true;
    }
    // deviceLatency: the samples between what the sound card plays and what it hears back. Returns how many takes were added.
    int stop (int deviceLatency)
    {
        if (! recording.load()) return 0;
        drain();
        recording = false;
        const double total = (double) cur[0].size();
        std::vector<RecTake> got;
        if (withSong)
        {
            const int lat = deviceLatency + (song.late ? song.late() : 0);
            std::vector<juce::int64> at;
            if (loop && song.rounds) at = song.rounds();
            song.stop();
            if (const auto from = songAt.load(); from >= 0)
            {
                const double base = (double) (from + lat);
                at.insert (at.begin(), 0);
                for (size_t k = 0; k < at.size(); ++k)
                {
                    const bool last = k + 1 >= at.size();
                    const double s = base + (double) at[k], e = last ? total : base + (double) at[k + 1], round = k > 0 ? (double) (at[k] - at[k - 1]) : 0.0;
                    if (s >= total - 2.0 || (last && k > 0 && e - s < juce::jmax (rate, round * 0.25))) continue;   // (the last round had only just begun)
                    const double a = k == 0 ? 0.0 : juce::jmax (0.0, std::floor (s - rate)), b = last ? total : juce::jmin (total, std::ceil (e + rate));   // a second around it, to trim with
                    RecTake t = cut ((size_t) a, (size_t) b);
                    t.lead = juce::jmax (0.0, (s - a) / rate);
                    t.length = ! last ? (e - s) / rate : k > 0 ? juce::jmin (round, e - s) / rate : 0.0;
                    got.push_back (std::move (t));
                }
            }
        }
        else if (total > 1.0) got.push_back (cut (0, cur[0].size()));
        cur[0].clear(); cur[1].clear();
        const juce::ScopedLock sl (takeLock);
        int n = 0;
        for (auto& t : got)
            if ((int) takes.size() < kMaxTakes) { t.name = "Take " + juce::String (nextNumber()); takes.push_back (std::move (t)); ++n; }
        if (n > 0) chosen = (int) takes.size() - 1;
        return n;
    }
    void drain()
    {
        std::vector<float> a, b;
        { const juce::ScopedLock sl (fifoLock); a.swap (fifo[0]); b.swap (fifo[1]); }
        if (! recording.load()) return;
        cur[0].insert (cur[0].end(), a.begin(), a.end());
        if (recChans == 2) cur[1].insert (cur[1].end(), b.begin(), b.end());
    }
    bool full() const { return (double) cur[0].size() > rate * 600.0; }   // ten minutes is the limit
    void remove (int i)
    {
        hear (-1);
        const juce::ScopedLock sl (takeLock);
        if (i < 0 || i >= (int) takes.size()) return;
        takes.erase (takes.begin() + i);
        if (chosen > i || chosen >= (int) takes.size()) --chosen;
        if (chosen < 0 && ! takes.empty()) chosen = 0;
    }
    // Listen to a take (-1: silence)
    void hear (int i)
    {
        const juce::ScopedLock sl (takeLock);
        const bool on = i >= 0 && i < (int) takes.size();
        heardAt = on ? takes[(size_t) i].lead * takes[(size_t) i].rate : 0.0;
        heardTake = on ? i : -1;
    }
    int hearing() const { return heardTake.load(); }
    double hearingAt() const { return heardAt.load(); }   // frames of the take

    std::atomic<bool> monitor { false };       // what comes in is heard
    std::atomic<float> monitorGain { 0.7f };
    std::atomic<float> peak[2] { { 0.0f }, { 0.0f } };

    // The audio thread, right after the engine made its block. out is only added to.
    void process (const float* const* in, int nIn, float* const* out, int nOut, int n, double deviceRate, int openChans)
    {
        for (int c = 0; c < 2; ++c)
        {
            const float* src = c < nIn ? in[c] : nullptr;
            float pk = 0.0f;
            if (src != nullptr) for (int i = 0; i < n; ++i) pk = juce::jmax (pk, std::abs (src[i]));
            if (pk > peak[c].load()) peak[c].store (pk);
        }
        const float want = monitor.load() && nIn > 0 ? juce::jlimit (0.0f, 2.0f, monitorGain.load()) : 0.0f;
        if (want > 0.0f || monNow > 0.0f)
            for (int c = 0; c < juce::jmin (2, nOut); ++c)
            {
                const float* src = openChans >= 2 && c < nIn ? in[c] : nIn > 0 ? in[0] : nullptr;
                if (out[c] == nullptr || src == nullptr) continue;
                for (int i = 0; i < n; ++i) out[c][i] += juce::jlimit (-1.0f, 1.0f, src[i] * (monNow + (want - monNow) * (float) (i + 1) / (float) n));   // (faded, so switching it does not click)
            }
        monNow = want;
        hearBlock (out, nOut, n, deviceRate);
        if (! recording.load()) return;
        captured += n;
        if (withSong && songAt.load() < 0)   // (the engine ran before this: what it has played includes this block)
            if (const auto p = song.played(); p > 0) songAt = juce::jmax ((juce::int64) 0, captured - p);
        const juce::ScopedTryLock sl (fifoLock);                         // never wait on the audio thread: a missed block becomes silence of the same length
        if (! sl.isLocked()) { missed += n; return; }
        if (missed > 0) { for (int c = 0; c < recChans; ++c) fifo[c].insert (fifo[c].end(), (size_t) missed, 0.0f); missed = 0; }
        for (int c = 0; c < recChans; ++c)
        {
            const float* src = c < nIn ? in[c] : (nIn > 0 ? in[0] : nullptr);
            if (src != nullptr) fifo[c].insert (fifo[c].end(), src, src + n);
            else fifo[c].insert (fifo[c].end(), (size_t) n, 0.0f);
        }
    }

private:
    void hearBlock (float* const* out, int nOut, int n, double deviceRate)
    {
        if (heardTake.load() < 0) return;
        const juce::ScopedTryLock tl (takeLock);
        const int h = tl.isLocked() ? heardTake.load() : -1;
        if (h < 0 || h >= (int) takes.size()) return;
        const auto& t = takes[(size_t) h];
        const int len = (int) t.ch[0].size();
        const double step = t.rate / juce::jmax (1.0, deviceRate), end = (t.lead + t.heard()) * t.rate;
        double at = heardAt.load();
        hq::SincRead rd;
        for (int i = 0; i < n && at < end; ++i, at += step)
        {
            rd.set (at, step);
            for (int c = 0; c < juce::jmin (2, nOut); ++c)
                if (out[c] != nullptr) out[c][i] += juce::jlimit (-1.0f, 1.0f, rd.at (t.ch[t.chans > 1 ? c : 0].data(), len));
        }
        heardAt = at;
        if (at >= end) heardTake = -1;
    }
    int nextNumber() const
    {
        int n = song.firstNumber;
        for (const auto& t : takes) n = juce::jmax (n, t.name.substring (5).getIntValue() + 1);
        return n;
    }
    RecTake cut (size_t a, size_t b) const
    {
        RecTake t; t.chans = recChans; t.rate = rate; t.row = fromRow;
        for (int c = 0; c < recChans; ++c)
        {
            const size_t n = cur[c].size(), x = juce::jmin (a, n), y = juce::jmax (x, juce::jmin (b, n));
            t.ch[c].assign (cur[c].begin() + (long long) x, cur[c].begin() + (long long) y);
            t.ch[c].resize (b - a, 0.0f);
        }
        return t;
    }

    std::atomic<bool> recording { false };
    std::atomic<juce::int64> songAt { -1 };               // the sample of the recording where the song began
    juce::int64 captured = 0; int missed = 0;             // (the audio thread)
    bool withSong = false, loop = false;
    double rate = 44100.0; int recChans = 1, fromRow = -1;
    float monNow = 0.0f;
    juce::CriticalSection fifoLock, takeLock;
    std::vector<float> fifo[2], cur[2];
    std::atomic<int> heardTake { -1 };
    std::atomic<double> heardAt { 0.0 };
};
} // namespace tk
