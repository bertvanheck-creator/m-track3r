#pragma once
// Measurements of the synth filters (0.3.263, dev: --filter-report FILE): what the filter of the classic voice (engines 0-3, 5-7) and the analog engine
// (engine 4) do to sine waves of several pitches, how far the resonance rises, whether it sings by itself, how a loud input is bent, how much a fast
// filter envelope steps. A report to compare two versions with; the pass / fail checks live in runFilterTests.
#include "AnalogTest.h"

namespace tk
{
inline float flMidRms (const std::vector<float>& x, double a = 0.35, double b = 0.85) { return ftRms (x, a, b); }

// one sine voice through the filter set up by `setup`, held for 1 s; engine 0 or 4
inline std::vector<float> flProbe (int engine, int note, const std::function<void (Instrument&)>& setup, float level = 0.25f)
{
    Instrument in; in.type = Instrument::Synth; in.engine = engine; in.wave = Instrument::Sine;
    in.attack = 0.001f; in.decay = 0.1f; in.sustain = 1.0f; in.release = 0.02f; in.gain = level;
    in.mix2 = 0.0f; in.subLevel = 0.0f; in.noiseLevel = 0.0f; in.uniVoices = 1; in.fltEnv = 0.0f; in.fltKey = 0.0f; in.fltVel = 0.0f;
    if (engine == 4) { in.vaDrift = 0.0f; in.vaTol = 0.0f; in.vaChorus = 0.0f; in.lvl1 = 1.0f; in.vaFilt = 6; }
    in.filtType = Instrument::FilterOff;
    if (setup) setup (in);
    return vaRenderInst (in, note, 1.0, 1.0);
}

inline double flDb (double r) { return 20.0 * std::log10 (juce::jmax (1.0e-9, r)); }

// harmonics k*f0 (k = 2..8) of a steady part, relative to the fundamental (DFT at the exact frequencies)
inline double flThdDb (const std::vector<float>& x, double f0, double a = 0.4, double b = 0.9)
{
    const int i0 = (int) (a * 44100.0), i1 = juce::jmin ((int) x.size(), (int) (b * 44100.0));
    auto amp = [&] (double f)
    {
        double re = 0.0, im = 0.0;
        for (int i = i0; i < i1; ++i) { const double w = 6.283185307179586 * f * i / 44100.0; re += x[(size_t) i] * std::cos (w); im += x[(size_t) i] * std::sin (w); }
        return std::sqrt (re * re + im * im);
    };
    const double h1 = amp (f0);
    double hs = 0.0;
    for (int k = 2; k <= 8 && k * f0 < 20000.0; ++k) { const double h = amp (k * f0); hs += h * h; }
    return flDb (std::sqrt (hs) / juce::jmax (1.0e-12, h1));
}

inline juce::String runFilterReport()
{
    juce::String log;
    const int notes[] = { 47, 59, 71, 77, 83, 89, 95, 107, 119 };   // 123, 247, 494, 698, 988, 1397, 1976, 3951, 7902 Hz
    const float cut = 987.77f;                                       // (note 83)
    struct Kind { const char* name; int eng; std::function<void (Instrument&)> set; };
    auto cl = [] (Instrument::FilterType t, int slope) { return [t, slope] (Instrument& i) { i.filtType = t; i.fltSlope = slope; }; };
    auto va = [] (int t) { return [t] (Instrument& i) { i.vaFilt = t; }; };
    const Kind kinds[] = {
        { "classic LP12", 0, cl (Instrument::LowPass, 0) }, { "classic LP24", 0, cl (Instrument::LowPass, 1) },
        { "classic HP12", 0, cl (Instrument::HighPass, 0) }, { "classic HP24", 0, cl (Instrument::HighPass, 1) },
        { "classic BP12", 0, cl (Instrument::BandPass, 0) }, { "classic BP24", 0, cl (Instrument::BandPass, 1) },
        { "classic Notch12", 0, cl (Instrument::Notch, 0) }, { "classic Peak12", 0, cl (Instrument::Peak, 0) },
        { "analog LP24", 4, va (0) }, { "analog LP18", 4, va (1) }, { "analog LP12", 4, va (2) },
        { "analog HP12", 4, va (3) }, { "analog BP12", 4, va (4) }, { "analog Notch", 4, va (5) } };
    const float resos[] = { 0.0f, 0.5f, 0.9f };
    // the reference: no filter
    std::map<int, double> ref[2];
    for (int e = 0; e < 2; ++e) for (int n : notes) ref[e][n] = flMidRms (flProbe (e == 0 ? 0 : 4, n, {}));
    log << "frequency response (dB against no filter), cutoff 988 Hz, sine probes at 123 247 494 698 988 1397 1976 3951 7902 Hz\n";
    for (const auto& k : kinds)
        for (float rs : resos)
        {
            log << juce::String (k.name).paddedRight (' ', 16) << " res " << juce::String (rs, 1) << ":";
            for (int n : notes)
            {
                const auto x = flProbe (k.eng, n, [&] (Instrument& i) { k.set (i); i.cutoff = cut; i.reso = rs; });
                log << " " << juce::String (flDb (flMidRms (x) / ref[k.eng == 0 ? 0 : 1][n]), 1).paddedLeft (' ', 6);
            }
            log << "\n";
        }
    // resonance against a quiet low note: a 123 Hz sine far below the cutoff; the strongest tone near the cutoff (900..1100 Hz) against the 123 Hz
    // (a filter that sings by itself makes its own tone there)
    log << "\nresonance singing (LP 24 at 988 Hz, a 123 Hz sine in), tone near the cutoff against the sine, reso 0.9 / 0.95 / 1.0:";
    for (int e = 0; e < 2; ++e)
    {
        log << (e == 0 ? "\n  classic" : "\n  analog ");
        for (float rs : { 0.9f, 0.95f, 1.0f })
        {
            const auto x = flProbe (e == 0 ? 0 : 4, 47, [e, rs] (Instrument& i) { i.cutoff = 987.77f; i.reso = rs; if (e == 0) { i.filtType = Instrument::LowPass; i.fltSlope = 1; } else i.vaFilt = 0; });
            const int i0 = (int) (0.4 * 44100.0), i1 = (int) (0.9 * 44100.0);
            auto amp = [&] (double f) { double re = 0.0, im = 0.0; for (int i = i0; i < i1; ++i) { const double w = 6.283185307179586 * f * i / 44100.0; re += x[(size_t) i] * std::cos (w); im += x[(size_t) i] * std::sin (w); } return std::sqrt (re * re + im * im); };
            double best = 0.0; for (double f = 700.0; f <= 1300.0; f += 4.0) best = juce::jmax (best, amp (f));
            log << " " << juce::String (flDb (best / juce::jmax (1.0e-12, amp (440.0 * std::pow (2.0, (47 - 69) / 12.0)))), 1) << " dB";
        }
    }
    // a driven filter: harmonics it adds (LP 24, cutoff far above the probe, so the filter itself does not take them away); filter drive 0 / 0.5 / 1
    log << "\ndistortion of a 123 Hz sine through LP 24 (cutoff 15 kHz, reso 0 / 0.7), harmonics against the fundamental, filter drive 0 / 0.5 / 1:\n";
    for (int e = 0; e < 2; ++e)
        for (float rs : { 0.0f, 0.7f })
        {
            log << (e == 0 ? "  classic" : "  analog ") << " res " << juce::String (rs, 1) << ":";
            for (float dr : { 0.0f, 0.5f, 1.0f })
            {
                const auto x = flProbe (e == 0 ? 0 : 4, 47, [e, rs, dr] (Instrument& i) { i.cutoff = 15000.0f; i.reso = rs; i.fltDrive = dr; if (e == 0) { i.filtType = Instrument::LowPass; i.fltSlope = 1; } else i.vaFilt = 0; });
                log << " " << juce::String (flThdDb (x, 440.0 * std::pow (2.0, (47 - 69) / 12.0)), 1) << " dB";
            }
            log << "\n";
        }
    // a fast filter envelope on a saw: energy above 12 kHz while the cutoff stays far below it (steps of the cutoff show up there)
    log << "fast filter sweep (saw 110 Hz, cutoff 150 Hz, env +1 decaying in 30 ms, reso 0.6), energy above 12 kHz while closed:";
    for (int e = 0; e < 2; ++e)
    {
        Instrument in; in.type = Instrument::Synth; in.engine = e == 0 ? 0 : 4; in.wave = Instrument::Saw; in.attack = 0.001f; in.sustain = 1.0f; in.release = 0.02f; in.gain = 0.25f;
        if (e == 1) { in.vaDrift = 0.0f; in.vaTol = 0.0f; in.vaChorus = 0.0f; in.lvl1 = 1.0f; in.vaFilt = 0; } else { in.filtType = Instrument::LowPass; in.fltSlope = 1; }
        in.cutoff = 150.0f; in.reso = 0.6f; in.fltEnv = 1.0f; in.fltDecay = 0.03f; in.fltSus = 0.0f; in.fltKey = 0.0f;
        const auto x = vaRenderInst (in, 45, 1.0, 1.0);
        // a 4th-order high-pass at 12 kHz (two biquads), then the level from 0.0 to 0.25 s (the sweep) and the total level
        juce::IIRFilter h1, h2;
        h1.setCoefficients (juce::IIRCoefficients::makeHighPass (44100.0, 12000.0, 0.54));
        h2.setCoefficients (juce::IIRCoefficients::makeHighPass (44100.0, 12000.0, 1.31));
        std::vector<float> y (x);
        h1.processSamples (y.data(), (int) y.size()); h2.processSamples (y.data(), (int) y.size());
        log << (e == 0 ? " classic " : ", analog ") << juce::String (flDb (ftRms (y, 0.0, 0.25) / juce::jmax (1.0e-9f, ftRms (x, 0.0, 0.25))), 1) << " dB";
    }
    log << "\n";
    return log;
}
// the checks (part of --test-analog): the analog filters of 0.3.263 keep doing what they were made for
inline juce::String runFilterTests()
{
    juce::String log;
    const int nCut = 83, nHi = 107;   // 988 Hz (the cutoff), 3951 Hz (two octaves up)
    const float cut = 987.77f;
    auto rel = [] (int eng, int note, const std::function<void (Instrument&)>& set)
    {
        const double r = flMidRms (flProbe (eng, note, {}));
        return flDb (flMidRms (flProbe (eng, note, set)) / juce::jmax (1.0e-12, r));
    };
    auto toneNear = [] (const std::vector<float>& x, double lo, double hi, double f0)
    {
        const int i0 = (int) (0.4 * 44100.0), i1 = (int) (0.9 * 44100.0);
        auto amp = [&] (double f) { double re = 0.0, im = 0.0; for (int i = i0; i < i1; ++i) { const double w = 6.283185307179586 * f * i / 44100.0; re += x[(size_t) i] * std::cos (w); im += x[(size_t) i] * std::sin (w); } return std::sqrt (re * re + im * im); };
        double best = 0.0; for (double f = lo; f <= hi; f += 4.0) best = juce::jmax (best, amp (f));
        return flDb (best / juce::jmax (1.0e-12, amp (f0)));
    };
    juce::StringArray bad;
    // the slopes and the cutoff: -12 dB at the cutoff of a 24 dB filter, steep above it
    for (int e : { 0, 4 })
    {
        const auto lp24 = [e, cut] (Instrument& i) { i.cutoff = cut; i.reso = 0.0f; if (e == 0) { i.filtType = Instrument::LowPass; i.fltSlope = 1; } else i.vaFilt = 0; };
        const double atCut = rel (e, nCut, lp24), above = rel (e, nHi, lp24);
        if (std::abs (atCut + 12.0) > 1.5 || above > -40.0) bad.add ((e == 0 ? "classic" : "analog") + juce::String (" LP24 at the cutoff ") + juce::String (atCut, 1) + " dB, two octaves up " + juce::String (above, 1) + " dB");
    }
    // the band-pass of the analog engine keeps its peak at a high resonance, the notch notches (both failed before 0.3.263)
    {
        const double bp = rel (4, nCut, [cut] (Instrument& i) { i.cutoff = cut; i.reso = 0.9f; i.vaFilt = 4; });
        const double notch = rel (4, nCut, [cut] (Instrument& i) { i.cutoff = cut; i.reso = 0.5f; i.vaFilt = 5; });
        const double cnotch = rel (0, nCut, [cut] (Instrument& i) { i.cutoff = cut; i.reso = 0.5f; i.filtType = Instrument::Notch; });
        if (bp < -3.0) bad.add ("analog band-pass at reso 0.9 " + juce::String (bp, 1) + " dB at its centre");
        if (notch > -15.0 || cnotch > -30.0) bad.add ("notch at reso 0.5: analog " + juce::String (notch, 1) + " dB, classic " + juce::String (cnotch, 1) + " dB");
    }
    // the resonance: the analog ladder sings by itself at the top of the knob; the classic one stays just below that
    {
        const double f0 = 440.0 * std::pow (2.0, (47 - 69) / 12.0);
        const double sing = toneNear (flProbe (4, 47, [cut] (Instrument& i) { i.cutoff = cut; i.reso = 1.0f; i.vaFilt = 0; }), 700.0, 1300.0, f0);
        const double calm = toneNear (flProbe (0, 47, [cut] (Instrument& i) { i.cutoff = cut; i.reso = 0.9f; i.filtType = Instrument::LowPass; i.fltSlope = 1; }), 700.0, 1300.0, f0);
        if (sing < -25.0 || calm > -40.0) bad.add ("self-oscillation: analog at reso 1.0 " + juce::String (sing, 1) + " dB (want > -25), classic at 0.9 " + juce::String (calm, 1) + " dB (want < -40)");
    }
    // the filter drive bends the signal (harmonics rise by 20 dB or more) and never blows up
    for (int e : { 0, 4 })
    {
        const double f0 = 440.0 * std::pow (2.0, (47 - 69) / 12.0);
        auto at = [e] (float dr) { return flProbe (e, 47, [e, dr] (Instrument& i) { i.cutoff = 15000.0f; i.reso = 0.7f; i.fltDrive = dr; if (e == 0) { i.filtType = Instrument::LowPass; i.fltSlope = 1; } else i.vaFilt = 0; }); };
        const auto clean = at (0.0f), hot = at (1.0f);
        const double d0 = flThdDb (clean, f0), d1 = flThdDb (hot, f0);
        if (d1 < d0 + 20.0 || ! vaFiniteBounded (hot, 2.0f)) bad.add ((e == 0 ? "classic" : "analog") + juce::String (" drive: harmonics ") + juce::String (d0, 1) + " -> " + juce::String (d1, 1) + " dB");
    }
    // every type, resonance and drive at a low and a very high cutoff, swept fast by the envelope: finite and bounded
    {
        int n = 0;
        for (int e : { 0, 4 })
            for (int t = 0; t < (e == 0 ? 12 : 7); ++t)
                for (float rs : { 0.0f, 0.95f, 1.0f })
                {
                    Instrument in; in.type = Instrument::Synth; in.engine = e; in.wave = Instrument::Saw; in.attack = 0.001f; in.sustain = 1.0f; in.release = 0.02f; in.gain = 0.5f;
                    if (e == 4) { in.vaFilt = t; in.vaFilt2 = t % 4; } else { in.filtType = (Instrument::FilterType) (1 + t % 6); in.fltSlope = t / 6; }
                    in.cutoff = 30.0f; in.reso = rs; in.fltEnv = 1.0f; in.fltDecay = 0.05f; in.fltSus = 0.0f; in.fltDrive = t % 2 ? 1.0f : 0.0f;
                    const auto x = vaRenderInst (in, 30 + 9 * t, 0.6, 0.8);
                    if (! vaFiniteBounded (x, 2.0f)) bad.add ("blew up: engine " + juce::String (e) + " type " + juce::String (t) + " reso " + juce::String (rs, 2));
                    ++n;
                }
        log << "analog filters: slopes, analog band-pass and notch, self-oscillation, drive, " << n << " fast sweeps of every type stay finite";
    }
    log << (bad.isEmpty() ? juce::String() : "  FAIL: " + bad.joinIntoString (" | ")) << "\n";
    return log;
}
}
