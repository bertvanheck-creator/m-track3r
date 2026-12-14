#pragma once
// Developer benchmark (--bench-engine FILE): renders the demo songs and a heavy synthetic song offline and reports how many times
// faster than real time the engine is, plus a checksum of the output (to prove an optimisation did not change the sound), and the
// cost of the two background polls that take the song lock (history, co-op).
#include "Engine.h"
#include "History.h"
#include "Coop.h"

namespace tk
{
struct BenchResult { double ms = 0.0, secs = 0.0, sumAbs = 0.0; juce::uint64 hash = 1469598103934665603ull; };

inline BenchResult benchRender (Song& s, double secs)
{
    auto eh = std::make_unique<Engine> (s);
    Engine& e = *eh;
    e.prepareToPlay (512, 44100.0);
    e.play (0, 0);
    juce::AudioBuffer<float> buf (2, 512);
    BenchResult r; r.secs = secs;
    const double t0 = juce::Time::getMillisecondCounterHiRes();
    for (double t = 0; t < secs; t += 512.0 / 44100.0)
    {
        buf.clear();
        juce::AudioSourceChannelInfo info (&buf, 0, 512);
        e.getNextAudioBlock (info);
        for (int c = 0; c < 2; ++c)
        {
            const float* d = buf.getReadPointer (c);
            for (int i = 0; i < 512; ++i)
            {
                juce::uint32 bits; std::memcpy (&bits, d + i, 4);
                r.hash = (r.hash ^ bits) * 1099511628211ull;
                r.sumAbs += std::abs ((double) d[i]);
            }
        }
    }
    r.ms = juce::Time::getMillisecondCounterHiRes() - t0;
    return r;
}

// 64 tracks: 12 play a 7-voice unison saw chord through a filter and drive (4 of them with delay + reverb), 52 stay silent.
inline void benchStressSong (Song& s)
{
    s.initEmpty();
    s.bpm = 120.0f; s.lpb = 4; s.ticks = 6;
    s.numTracks = 64;
    s.instruments.clear();
    Instrument in;
    in.type = Instrument::Synth; in.wave = Instrument::Saw; in.uniVoices = 7; in.uniDetune = 25.0f; in.uniSpread = 0.8f;
    in.filtType = Instrument::LowPass; in.cutoff = 2500.0f; in.reso = 0.3f; in.fltEnv = 0.5f; in.fltDecay = 0.4f;
    in.drive = 0.4f; in.mix2 = 0.5f; in.subLevel = 0.3f; in.lfoDepth = 0.3f; in.lfoRate = 5.0f; in.lfoTarget = Instrument::LfoFilter;
    in.attack = 0.01f; in.decay = 0.3f; in.sustain = 0.7f; in.release = 0.3f; in.gain = 0.15f;
    s.instruments.push_back (in);
    s.patterns.clear(); s.patterns.emplace_back (64);
    s.order.assign (8, 0);
    for (int t = 0; t < 12; ++t)
    {
        s.tracks[t].inst = 0; s.tracks[t].vol = 0.5f;
        for (int r = t % 4; r < 64; r += 8) { auto& c = s.patterns[0].at (r, t); c.note = 36 + (t * 5 + r) % 36; c.inst = 0; }
        if (t < 4)
        {
            s.tracks[t].fx[0].type = 2; for (int k = 0; k < effectDef (2).numParams; ++k) s.tracks[t].fx[0].p[k] = effectDef (2).params[k].def;
            s.tracks[t].fx[1].type = 3; for (int k = 0; k < effectDef (3).numParams; ++k) s.tracks[t].fx[1].p[k] = effectDef (3).params[k].def;
        }
    }
}

inline juce::String runEngineBench()
{
    juce::String log;
    auto line = [&log] (const juce::String& name, const BenchResult& r)
    {
        log << name << ": " << juce::String (r.ms, 1) << " ms for " << juce::String (r.secs, 0) << " s of audio = " << juce::String (r.secs * 1000.0 / juce::jmax (0.001, r.ms), 1)
            << "x real time; checksum " << juce::String::toHexString ((juce::int64) r.hash) << ", sum " << juce::String (r.sumAbs, 4) << "\n";
    };
    for (int pass = 0; pass < 3; ++pass)   // the second pass is the one to read (warm caches)
    {
        log << "pass " << pass + 1 << (pass == 2 ? " (HQ sound)" : "") << "\n";
        for (int which = 0; which < 4; ++which)
        {
            auto sh = std::make_unique<Song>();
            Song& s = *sh;
            switch (which) { case 0: s.initDemo(); break; case 1: s.initFunkDemo(); break; case 2: s.initHalfPastTwoDemo(); break; default: benchStressSong (s); break; }
            static const char* names[] = { "demo", "funk demo", "half past two", "stress (12 unison synth tracks + 52 silent)" };
            if (pass == 2) s.hqSound = true;   // (0.3.264: the same songs with the new sound, to see what it costs)
            line (names[which], benchRender (s, 30.0));
        }
    }
    {
        auto sh = std::make_unique<Song>();
        Song& s = *sh;
        s.initHalfPastTwoDemo();
        while (s.patterns.size() < 100) s.patterns.push_back (s.patterns[s.patterns.size() % 4]);   // a big song: 100 patterns
        SongHistory h; h.reset (s);
        double t0 = juce::Time::getMillisecondCounterHiRes();
        for (int i = 0; i < 100; ++i) h.poll (s);
        log << "history poll, 100 patterns: " << juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 100.0, 3) << " ms each (runs 10x a second under the song lock)\n";
        CoopSession co (s);
        juce::uint64 x = co.songFingerprint();
        t0 = juce::Time::getMillisecondCounterHiRes();
        for (int i = 0; i < 20; ++i) x ^= co.songFingerprint();
        log << "co-op change scan, 100 patterns: " << juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 20.0, 3) << " ms each (runs 4x a second in a session)" << (x == 0 ? "" : " ") << "\n";
    }
    return log;
}
}
