#pragma once
#include "FeatureTest.h"
#include "AnalogParams.h"
#include "AnalogPresets.h"
#include "AnalogImport.h"
#include "SynthPresets.h"
#include "Microtonal.h"
#include "SampleView.h"
#include "VowelModel.h"
#include <complex>
#include <set>

// Self-test of the analog engine (engine 4, 0.3.72): the DSP blocks on their own (aliasing, filter slopes / resonance / self-oscillation / stability,
// hard sync), the voice in the engine (envelopes, pitch, drift, tolerance, chorus, voice effects, retrigger, save / load), and every preset.
// Run it alone with --test-analog FILE (it is also part of --test-features).
namespace tk
{
static void vaFft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = -6.283185307179586 / (double) len;
        const std::complex<double> wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w (1.0, 0.0);
            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v; a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

// power spectrum (Hann window) of N samples from i0
static std::vector<double> vaPower (const std::vector<float>& x, size_t i0, size_t N)
{
    std::vector<std::complex<double>> a (N);
    for (size_t i = 0; i < N; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (6.283185307179586 * (double) i / (double) N);
        a[i] = i0 + i < x.size() ? (double) x[i0 + i] * w : 0.0;
    }
    vaFft (a);
    std::vector<double> p (N / 2);
    for (size_t i = 0; i < N / 2; ++i) p[i] = std::norm (a[i]);
    return p;
}

// Welch average over 4096-sample segments: mean power of the band around f
static double vaBand (const std::vector<float>& x, double sr, double f, size_t from = 4096)
{
    const size_t N = 4096;
    double acc = 0.0; int cnt = 0;
    const size_t b0 = (size_t) juce::jmax (1.0, std::floor (f / 1.08 / sr * (double) N)), b1 = (size_t) juce::jmin ((double) N / 2 - 1, std::ceil (f * 1.08 / sr * (double) N));
    for (size_t i0 = from; i0 + N <= x.size(); i0 += N / 2)
    {
        const auto p = vaPower (x, i0, N);
        double s = 0.0; for (size_t b = b0; b <= b1; ++b) s += p[b];
        acc += s / (double) (b1 - b0 + 1); ++cnt;
    }
    return cnt ? acc / cnt : 0.0;
}

static double vaDb (double ratio) { return 10.0 * std::log10 (juce::jmax (1.0e-30, ratio)); }

// aliasing: energy that is not at a multiple of f0 (further than 5 bins from every harmonic), against the energy at the harmonics, in dB
static double vaAliasDb (const std::vector<float>& x, double f0, double sr, size_t i0, size_t N = 16384)
{
    const auto p = vaPower (x, i0, N);
    const double bin = sr / (double) N;
    double harm = 0.0, other = 0.0;
    for (size_t b = 3; b < N / 2 - 3; ++b)
    {
        const double f = (double) b * bin;
        if (f > 20000.0) break;
        const double k = std::round (f / f0), dist = std::abs (f - k * f0) / bin;
        if (k >= 1.0 && dist <= 5.0) harm += p[b]; else other += p[b];
    }
    return vaDb (other / juce::jmax (1.0e-30, harm));
}

// one note of an analog instrument through the real engine; holdRows rows later a note-off. (the song: 240 bpm, 4 lines per beat -> a row is 62.5 ms)
static std::vector<float> vaRender (std::function<void (Instrument&)> setup, int note, double secs, int offRow = -1, std::vector<float>* right = nullptr)
{
    auto sp = std::make_unique<Song>(); Song& s = *sp;
    ftBase (s, 64, 4);
    Instrument in; in.type = Instrument::Synth; in.engine = 4; in.attack = 0.001f; in.sustain = 1.0f; in.release = 0.05f; in.gain = 0.6f; in.vaFilt = 6;
    setup (in);
    s.instruments.push_back (in);
    s.tracks[1].inst = 1;
    s.patterns[0].at (0, 1) = { note, 1, kNone, 0, 0 };
    if (offRow >= 0) s.patterns[0].at (offRow, 1) = { kNoteOff, 1, kNone, 0, 0 };
    return ftRender (s, secs, {}, -1, right);
}

static double vaNoteHz (int note) { return 440.0 * std::pow (2.0, (note - 69) / 12.0); }

static bool vaFiniteBounded (const std::vector<float>& a, float lim = 4.0f) { for (float x : a) if (! std::isfinite (x) || std::abs (x) > lim) return false; return true; }

// level in dB of the harmonic k of f0 (the largest bin within +-3 of it)
static double vaHarm (const std::vector<float>& x, double f0, double sr, size_t i0, int k, size_t N = 16384)
{
    const auto p = vaPower (x, i0, N);
    const double bin = sr / (double) N; const long c = std::lround (f0 * k / bin);
    double m = 0.0;
    for (long b = c - 3; b <= c + 3; ++b) if (b >= 0 && b < (long) p.size()) m = juce::jmax (m, p[(size_t) b]);
    return vaDb (m);
}

// 0.3.156: oversampling of the synth voices
static void vaOversampleTest (juce::String& log)
{
    juce::StringArray bad; juce::String line;
    const double sr = 44100.0;
    auto fm = [] (Instrument& i) { i.engine = 0; i.wave = Instrument::Sine; i.filtType = Instrument::FilterOff; i.fmAmount = 0.9f; };
    auto ring = [] (Instrument& i) { i.wave = Instrument::Saw; i.wave2 = Instrument::Saw; i.osc2Mode = 1; i.mix2 = 1.0f; i.semi2 = 12.0f; };
    for (int kind = 0; kind < 2; ++kind)
    {
        const int note = 96; const double f0 = vaNoteHz (note);
        double a[3];
        for (int o = 0; o < 3; ++o)
        {
            const auto x = vaRender ([&] (Instrument& i) { if (kind == 0) fm (i); else ring (i); i.overs = o; }, note, 1.0);
            a[o] = vaAliasDb (x, f0, sr, 22050);
            if (! vaFiniteBounded (x)) bad.add ("not finite");
        }
        line << (kind == 0 ? "FM" : "ring") << " off " << juce::String (a[0], 1) << " / 2x " << juce::String (a[1], 1) << " / 4x " << juce::String (a[2], 1) << " dB  ";
        if (! (a[1] < a[0] - 8.0 && a[2] < a[0] - 12.0)) bad.add (juce::String (kind == 0 ? "FM" : "ring") + ": oversampling does not lower the aliasing enough");
    }
    // every engine: the same loudness, the same timing (release, note cut), and silence afterwards
    juce::String lv;
    for (int eng : { 0, 1, 2, 3, 4, 5, 7 })   // (7: the vowel engine)
        for (int noise = 0; noise < 2; ++noise)
        {
            if (noise == 1 && eng != 0 && eng != 4) continue;
            auto setup = [eng, noise] (Instrument& i)
            {
                i.engine = eng; i.release = 0.2f; i.filtType = Instrument::FilterOff; i.wave = Instrument::Saw;
                if (noise != 0) { i.noiseLevel = 1.0f; i.lvl1 = 0.0f; if (eng == 0) i.wave = Instrument::Noise; i.filtType = Instrument::LowPass; i.cutoff = 3000.0f; i.vaFilt = 2; }
                if (eng == 5) for (int k : { 0, 2, 3 }) { auto c = std::make_shared<Instrument> (i); c->engine = Instrument::layerEngine (k); c->engStash = {}; c->lySnd = {}; i.lySnd[(size_t) k] = c; i.lyMode[k] = 1; }
            };
            std::vector<float> x[3];
            for (int o = 0; o < 3; ++o) x[o] = vaRender ([&] (Instrument& i) { setup (i); i.overs = o; }, 57, 1.5, 16);
            const float r0 = ftRms (x[0], 0.2, 1.0);
            const double offSec = 16 * 60.0 / (125.0 * 4.0);
            for (int o = 1; o < 3; ++o)
            {
                const juce::String nm = "engine " + juce::String (eng) + (noise ? " noise " : " ") + juce::String (1 << o) + "x";
                if (! vaFiniteBounded (x[o])) bad.add (nm + ": not finite");
                const double db = 20.0 * std::log10 ((ftRms (x[o], 0.2, 1.0) + 1.0e-9) / (r0 + 1.0e-9));
                lv << juce::String (db, 1) << " ";
                if (r0 < 0.005f || std::abs (db) > (noise ? 2.5 : 1.0)) bad.add (nm + ": another loudness (" + juce::String (db, 2) + " dB, level " + juce::String (r0, 4) + ")");
                for (double t : { offSec - 0.1, offSec + 0.05, offSec + 0.12 })
                {
                    const float a = ftRms (x[0], t, t + 0.05), b = ftRms (x[o], t, t + 0.05);
                    if (noise == 0 && std::abs (a - b) > 0.2f * r0) bad.add (nm + ": another envelope at " + juce::String (t, 2) + " s (" + juce::String (a, 4) + " / " + juce::String (b, 4) + ")");
                }
                if (ftRms (x[o], 1.3, 1.45) > 1.0e-4f && ftRms (x[0], 1.3, 1.45) <= 1.0e-4f) bad.add (nm + ": the note does not end");
            }
        }
    {   // saved with the song
        auto a = std::make_unique<Song>(); ftBase (*a, 64, 4);
        Instrument in; in.type = Instrument::Synth; in.overs = 2; a->instruments.push_back (in);
        auto b = std::make_unique<Song>();
        if (! b->fromVar (a->toVar()) || b->instruments.back().overs != 2) bad.add ("the setting is not saved with the song");
    }
    log << "oversampling: " << line << "| level differences in dB: " << lv << (bad.isEmpty() ? " - ok" : " - " + bad.joinIntoString ("; ") + "  FAIL") << "\n";
}

// 0.3.247: the vowel engine. The formants of a vowel must stand where the chart says (F1 low for "ee" and "oo", high for "ah"; F2 high for "ee", low for
// "oo"), the level must not jump with the vowel or the resonance, every source must sound, and the song must keep every setting.
static void vaVowelTest (juce::String& log)
{
    juce::StringArray bad; juce::String line;
    const double sr = 44100.0, f0 = vaNoteHz (45);
    struct V { const char* nm; float x, y, r, f1, f2; };
    const V vs[] = { { "ee", 0.0f, 0.0f, 0.0f, 280.0f, 2250.0f }, { "ah", 0.5f, 1.0f, 0.0f, 780.0f, 1300.0f }, { "oo", 1.0f, 0.0f, 1.0f, 300.0f, 800.0f } };
    auto peakIn = [&] (const std::vector<float>& x, double lo, double hi)   // the harmonic with the most energy between lo and hi (Hz)
    {
        double best = -1.0e9, at = 0.0;
        for (int k = 1; k * f0 <= hi; ++k) if (k * f0 >= lo) { const double d = vaHarm (x, f0, sr, 22050, k); if (d > best) { best = d; at = k * f0; } }
        return std::make_pair (at, best);
    };
    auto band = [&] (const std::vector<float>& x, double lo, double hi) { double e = 0.0; for (int k = 1; k * f0 <= hi; ++k) if (k * f0 >= lo) e += std::pow (10.0, vaHarm (x, f0, sr, 22050, k) / 10.0); return vaDb (e); };
    float lvl[3] {}; double hiBand[3] {};
    for (int i = 0; i < 3; ++i)
    {
        const auto& v = vs[i];
        const auto x = vaRender ([&] (Instrument& in) { in.engine = 7; in.filtType = Instrument::FilterOff; in.vwX = v.x; in.vwY = v.y; in.vwRound = v.r; in.vwBreath = 0.0f; }, 45, 1.0);
        if (! vaFiniteBounded (x)) { bad.add (juce::String (v.nm) + ": not finite"); continue; }
        lvl[i] = ftRms (x, 0.3, 0.9);
        const auto p1 = peakIn (x, 150.0, 1100.0);
        const auto p2 = peakIn (x, v.f2 * 0.7, v.f2 * 1.4);
        hiBand[i] = band (x, 1800.0, 3200.0) - band (x, 100.0, 1200.0);
        line << v.nm << " F1 " << juce::String (p1.first, 0) << " F2 " << juce::String (p2.first, 0) << " rms " << juce::String (lvl[i], 3) << "  ";
        if (std::abs (p1.first - v.f1) > 0.3 * v.f1 + f0 * 0.6) bad.add (juce::String (v.nm) + ": F1 at " + juce::String (p1.first, 0) + " Hz, not near " + juce::String (v.f1, 0));
        if (std::abs (p2.first - v.f2) > 0.18 * v.f2 + f0 * 0.6) bad.add (juce::String (v.nm) + ": F2 at " + juce::String (p2.first, 0) + " Hz, not near " + juce::String (v.f2, 0));
    }
    if (! (hiBand[0] > hiBand[2] + 15.0)) bad.add ("\"ee\" is not much brighter than \"oo\" (" + juce::String (hiBand[0], 1) + " / " + juce::String (hiBand[2], 1) + " dB)");
    for (int i = 0; i < 3; ++i)
        if (lvl[i] < 0.04f || lvl[i] > 0.7f || std::abs (20.0 * std::log10 ((lvl[i] + 1.0e-9) / (lvl[1] + 1.0e-9))) > 8.0) bad.add (juce::String (vs[i].nm) + ": level " + juce::String (lvl[i], 3));
    // the resonance: narrow or wide formants, about the same level
    for (float re : { 0.0f, 1.0f })
    {
        const auto x = vaRender ([&] (Instrument& in) { in.engine = 7; in.filtType = Instrument::FilterOff; in.vwReso = re; }, 45, 1.0);
        const float r = ftRms (x, 0.3, 0.9);
        line << "reso " << juce::String (re, 0) << " rms " << juce::String (r, 3) << "  ";
        if (! vaFiniteBounded (x) || std::abs (20.0 * std::log10 ((r + 1.0e-9) / (lvl[1] + 1.0e-9))) > 7.0) bad.add ("resonance " + juce::String (re, 1) + ": level " + juce::String (r, 3));
    }
    // every source, every motion, a high note, a formant shift: it sounds and stays finite
    for (int src = 0; src < 4; ++src)
        for (int mo = 0; mo < 4; ++mo)
        {
            const auto x = vaRender ([&] (Instrument& in) { in.engine = 7; in.filtType = Instrument::FilterOff; in.vwSource = src; in.vwMotion = mo; in.vwRate = 4.0f; in.vwMorph = 0.2f;
                                                            in.vwVib = 0.5f; in.vwShift = src == 2 ? 12.0f : src == 3 ? -12.0f : 0.0f; in.vwReso = (float) mo / 3.0f; }, src == 1 ? 93 : 50, 0.8);
            const float r = ftRms (x, 0.2, 0.75);
            if (! vaFiniteBounded (x) || r < 0.01f) bad.add ("source " + juce::String (src) + " motion " + juce::String (mo) + ": " + (vaFiniteBounded (x) ? "silent (" + juce::String (r, 4) + ")" : juce::String ("not finite")));
        }
    {   // the motion moves the sound: a cycle from "ee" to "oo" is not the same at every moment
        const auto x = vaRender ([&] (Instrument& in) { in.engine = 7; in.filtType = Instrument::FilterOff; in.vwX = 0.0f; in.vwY = 0.0f; in.vwRound = 0.0f; in.vwBreath = 0.0f;
                                                        in.vwMotion = 1; in.vwRate = 2.0f; }, 45, 1.2);
        // (the sweep reaches "oo" after half a second: the highs of the second half are far below those of a held "ee")
        const auto ee = vaRender ([&] (Instrument& in) { in.engine = 7; in.filtType = Instrument::FilterOff; in.vwX = 0.0f; in.vwY = 0.0f; in.vwRound = 0.0f; in.vwBreath = 0.0f; }, 45, 1.2);
        const double dHi = (band (ee, 1800.0, 3200.0) - band (ee, 100.0, 1200.0)) - (band (x, 1800.0, 3200.0) - band (x, 100.0, 1200.0));
        line << "sweep ee->oo highs -" << juce::String (dHi, 1) << " dB  ";
        if (dHi < 12.0) bad.add ("the sweep to \"oo\" does not take the highs away (" + juce::String (dHi, 1) + " dB)");
    }
    {   // 0.3.254: the parts of the mouth: each changes the sound, none lets it run away or disappear; everything at once and the extremes too
        struct M { const char* nm; float Instrument::* f; float v; };
        const M ms[] = { { "lips -", &Instrument::vwLip, -1.0f }, { "lips +", &Instrument::vwLip, 1.0f }, { "jaw -", &Instrument::vwJaw, -1.0f }, { "jaw +", &Instrument::vwJaw, 1.0f }, { "tip", &Instrument::vwTip, 1.0f },
                         { "teeth", &Instrument::vwTeeth, 1.0f }, { "palate -", &Instrument::vwPalate, -1.0f }, { "palate +", &Instrument::vwPalate, 1.0f }, { "nose", &Instrument::vwNasal, 1.0f },
                         { "throat -", &Instrument::vwThroat, -1.0f }, { "throat +", &Instrument::vwThroat, 1.0f } };
        auto base = [] (Instrument& in) { in.engine = 7; in.filtType = Instrument::FilterOff; in.vwX = 0.5f; in.vwY = 0.5f; in.vwRound = 0.0f; in.vwXB = 0.5f; in.vwYB = 0.5f; in.vwBreath = 0.1f; };
        const auto ref = vaRender (base, 45, 1.0);
        const float r0 = ftRms (ref, 0.3, 0.9);
        line << "mouth (dB, change):";
        for (const auto& m : ms)
        {
            const auto x = vaRender ([&] (Instrument& in) { base (in); in.*(m.f) = m.v; }, 45, 1.0);
            const float r = ftRms (x, 0.3, 0.9);
            const double db = 20.0 * std::log10 ((r + 1.0e-9) / (r0 + 1.0e-9));
            double diff = 0.0; for (int k = 1; k * f0 < 5000.0; ++k) diff = juce::jmax (diff, std::abs (juce::jmax (-90.0, (double) vaHarm (x, f0, sr, 22050, k)) - juce::jmax (-90.0, (double) vaHarm (ref, f0, sr, 22050, k))));
            line << " " << m.nm << " " << juce::String (db, 1) << "/" << juce::String (diff, 0);
            if (! vaFiniteBounded (x) || db < -9.0 || db > 7.0) bad.add (juce::String ("mouth ") + m.nm + ": level " + juce::String (db, 1) + " dB");
            if (m.f == &Instrument::vwTeeth) { double hf = 0.0, hr = 0.0; for (size_t k = 22050; k + 1 < x.size() && k < 40000; ++k) { const double a = x[k + 1] - x[k], b = ref[k + 1] - ref[k]; hf += a * a; hr += b * b; } if (! (hf > 1.5 * hr)) bad.add ("the teeth do not hiss (" + juce::String (hf / juce::jmax (1.0e-12, hr), 2) + ")"); }
            else if (diff < 4.0) bad.add (juce::String ("mouth ") + m.nm + " hardly changes the sound (" + juce::String (diff, 1) + " dB)");
        }
        for (int c = 0; c < 48; ++c)   // the corners of the mouth, on eight vowels and three notes (softest: closed lips, a clenched jaw and 12 semitones down on a high note)
        {
            const float s1 = (c & 1) ? 1.0f : -1.0f, s2 = (c & 2) ? 1.0f : -1.0f, s3 = (c & 4) ? 1.0f : -1.0f, s4 = (c & 8) ? 1.0f : -1.0f;
            const auto x = vaRender ([&] (Instrument& in) { base (in); in.vwX = (c & 1) ? 1.0f : 0.0f; in.vwY = (c & 2) ? 1.0f : 0.0f; in.vwRound = (c & 4) ? 1.0f : 0.0f; in.vwXB = in.vwX; in.vwYB = in.vwY; in.vwReso = (c & 8) ? 1.0f : 0.3f; in.vwShift = 12.0f * s3;
                                                            in.vwLip = s1; in.vwJaw = s2; in.vwPalate = s3; in.vwThroat = s4; in.vwTip = (c & 2) ? 1.0f : 0.4f; in.vwNasal = (c & 1) ? 1.0f : 0.5f; in.vwTeeth = 1.0f; }, c < 16 ? 33 : c < 32 ? 57 : 84, 0.4);
            const float r = ftRms (x, 0.1, 0.35);
            if (! vaFiniteBounded (x) || r < 0.003f || r > 1.2f) bad.add ("mouth corner " + juce::String (c) + ": " + juce::String (r, 4));
        }
        line << "  ";
        auto a = std::make_unique<Song>(); ftBase (*a, 64, 4);
        Instrument in; in.type = Instrument::Synth; in.engine = 7; in.vwLip = -0.5f; in.vwJaw = 0.25f; in.vwTip = 0.75f; in.vwTeeth = 0.5f; in.vwPalate = -0.25f; in.vwNasal = 1.0f; in.vwThroat = -1.0f;
        a->instruments.push_back (in);
        auto b = std::make_unique<Song>();
        const bool ok = b->fromVar (a->toVar());
        const auto& o = b->instruments.back();
        if (! ok || o.vwLip != -0.5f || o.vwJaw != 0.25f || o.vwTip != 0.75f || o.vwTeeth != 0.5f || o.vwPalate != -0.25f || o.vwNasal != 1.0f || o.vwThroat != -1.0f) bad.add ("the mouth is not saved with the song");
    }
    {   // saved with the song, and the model is remembered when another one is chosen
        auto a = std::make_unique<Song>(); ftBase (*a, 64, 4);
        Instrument in; in.type = Instrument::Synth; in.engine = 7; in.vwX = 0.25f; in.vwYB = 0.75f; in.vwMotion = 2; in.vwSource = 3; in.vwShift = -5.0f; in.vwVibRate = 7.0f;
        a->instruments.push_back (in);
        auto b = std::make_unique<Song>();
        const bool ok = b->fromVar (a->toVar());
        const auto& o = b->instruments.back();
        if (! ok || o.engine != 7 || o.vwX != 0.25f || o.vwYB != 0.75f || o.vwMotion != 2 || o.vwSource != 3 || o.vwShift != -5.0f || o.vwVibRate != 7.0f) bad.add ("the vowel settings are not saved with the song");
        Instrument s = in;
        layers::switchModel (s, 1);
        layers::switchModel (s, 7);
        if (s.engine != 7 || s.vwX != 0.25f || s.vwMotion != 2) bad.add ("the vowel sound is not remembered when another model was chosen");
        if (juce::String (layers::modelName (7)) != "Vowel" || layers::modelEngine (layers::kModels - 1) != 7) bad.add ("the model list");
    }
    {   // the chart: the corners are the cardinal vowels, a place goes there and back
        const auto f = vowel::at (0.0f, 0.0f, 0.0f);
        if (std::abs (f.f[0] - 280.0f) > 1.0f || std::abs (f.f[1] - 2250.0f) > 1.0f) bad.add ("the chart corner \"i\"");
        const auto p = vowel::chartToBox (0.3f, 0.6f), q = vowel::boxToChart (p.x, p.y);
        if (std::abs (q.x - 0.3f) > 1.0e-4f || std::abs (q.y - 0.6f) > 1.0e-4f) bad.add ("the chart place does not come back");
    }
    log << "vowel engine: " << line << (bad.isEmpty() ? "- ok" : "- " + bad.joinIntoString ("; ") + "  FAIL") << "\n";
}

inline juce::String runAnalogDspTests()
{
    juce::String log;
    vaVowelTest (log);
    const double sr = 44100.0;

    // ---- band-limited oscillators: aliasing of a saw / pulse / triangle played high, through the engine, against the classic engine
    {
        juce::String line; bool ok = true;
        for (int w : { (int) Instrument::Saw, (int) Instrument::Square, (int) Instrument::Triangle })
            for (int note : { 76, 88, 100 })
            {
                const double f0 = vaNoteHz (note);
                const auto va = vaRender ([w] (Instrument& i) { i.wave = (Instrument::Wave) w; }, note, 1.0);
                const auto classic = vaRender ([w] (Instrument& i) { i.engine = 0; i.wave = (Instrument::Wave) w; i.filtType = Instrument::FilterOff; }, note, 1.0);
                const double a = vaAliasDb (va, f0, sr, 22050), c = vaAliasDb (classic, f0, sr, 22050);
                line << (w == 2 ? "saw " : w == 3 ? "pulse " : "tri ") << note << ": " << juce::String (a, 1) << " dB (classic " << juce::String (c, 1) << ")  ";
                ok = ok && a < (w == 1 ? -50.0 : -40.0) && a < c - 8.0;
            }
        log << "analog oscillators, energy outside the harmonics (want < -40 dB, triangle < -50, and 8 dB better than the classic engine): " << line << (ok ? "" : "  FAIL") << "\n";
    }

    // ---- hard sync: the synced slave only has harmonics of the master, so the energy between them is aliasing
    {
        juce::String line; bool ok = true;
        for (int note : { 64, 76 })
        {
            const double f0 = vaNoteHz (note);
            const auto syn = vaRender ([] (Instrument& i) { i.lvl1 = 0.0f; i.mix2 = 1.0f; i.osc2Mode = 2; i.semi2 = 9.0f; i.wave2 = Instrument::Saw; }, note, 1.0);
            const double a = vaAliasDb (syn, f0, sr, 22050);
            const bool strong = ftRms (syn, 0.3, 0.9) > 0.05f;
            line << "note " << note << " " << juce::String (a, 1) << " dB (level " << juce::String (ftRms (syn, 0.3, 0.9), 3) << ")  ";
            ok = ok && a < -40.0 && strong;
        }
        log << "analog hard sync, energy outside the master's harmonics (want < -40 dB): " << line << (ok ? "" : "  FAIL") << "\n";
    }

    // ---- ladder filter on white noise: slope, resonance peak, self-oscillation, stability
    {
        std::vector<float> noise (1 << 17); uint32_t rng = 12345;
        for (auto& x : noise) x = 0.1f * va::rnd11 (rng);
        auto run = [&] (float fc, float reso, int poles)
        {
            va::LadderK k; k.set (fc, (float) sr, reso, poles); va::LadderS st;
            std::vector<float> y (noise.size());
            for (size_t i = 0; i < noise.size(); ++i) y[i] = st.process (k, noise[i]);
            return y;
        };
        const double fc = 1000.0;
        const auto y4 = run ((float) fc, 0.0f, 4), y3 = run ((float) fc, 0.0f, 3);
        const double s4 = vaDb (vaBand (y4, sr, 4000) / vaBand (y4, sr, 8000)), s3 = vaDb (vaBand (y3, sr, 4000) / vaBand (y3, sr, 8000));
        const double pass = vaDb (vaBand (y4, sr, 200) / vaBand (noise, sr, 200));
        const auto yr = run ((float) fc, 0.9f, 4);
        const double peak = vaDb (vaBand (yr, sr, fc) / vaBand (y4, sr, fc));
        log << "analog ladder: slope " << juce::String (s4, 1) << " dB/octave 4 pole (want 22..28), " << juce::String (s3, 1) << " dB/octave 3 pole (want 16..22), pass band " << juce::String (pass, 2)
            << " dB (want within 1), resonance 0.9 lifts the cutoff by " << juce::String (peak, 1) << " dB (want 15..45)"
            << ((s4 > 22 && s4 < 28 && s3 > 16 && s3 < 22 && std::abs (pass) < 1.0 && peak > 15 && peak < 45) ? "" : "  FAIL") << "\n";

        // self-oscillation: an impulse keeps ringing at the cutoff
        bool selfOk = true; juce::String selfLine;
        for (float f : { 200.0f, 1000.0f, 5000.0f })
        {
            va::LadderK k; k.set (f, (float) sr, 1.0f, 4); va::LadderS st;
            std::vector<float> y (44100);
            for (size_t i = 0; i < y.size(); ++i) y[i] = st.process (k, i == 0 ? 0.01f : 0.0f);
            int zc = 0; float lastv = 0.0f, mx = 0.0f; const size_t a = 22050;
            for (size_t i = a; i < y.size(); ++i) { if (lastv < 0.0f && y[i] >= 0.0f) ++zc; lastv = y[i]; mx = juce::jmax (mx, std::abs (y[i])); }
            const double hz = zc / ((double) (y.size() - a) / sr);
            selfLine << (int) f << " Hz: rings at " << juce::String (hz, 0) << " Hz, level " << juce::String (mx, 2) << ";  ";
            selfOk = selfOk && std::abs (hz - f) < 0.04 * f + 5.0 && mx > 0.05f && mx < 2.0f;
        }
        log << "analog ladder self-oscillation (rings at the cutoff, 0.05 < level < 2): " << selfLine << (selfOk ? "" : "  FAIL") << "\n";

        // stability: loud noise, the cutoff thrown around, every resonance
        bool stable = true; float worst = 0.0f;
        for (float reso : { 0.0f, 0.5f, 0.95f, 1.0f })
            for (int poles : { 3, 4 })
            {
                va::LadderK k; va::LadderS st; uint32_t r = 777; float lastFc = 1000.0f;
                for (size_t i = 0; i < 200000; ++i)
                {
                    if ((i & 3) == 0)
                    {
                        if ((i & 255) == 0) lastFc = 20.0f * std::pow (1000.0f, 0.5f + 0.5f * va::rnd11 (r));   // 20 Hz .. 20 kHz, a new one every 256 samples
                        k.set (lastFc, (float) sr, reso, poles);
                    }
                    const float y = st.process (k, 2.0f * va::rnd11 (r));
                    worst = juce::jmax (worst, std::abs (y));
                    if (! std::isfinite (y) || std::abs (y) > 8.0f) stable = false;
                }
            }
        log << "analog ladder stability: noise at +-2, cutoff 20 Hz..20 kHz jumping every 256 samples, 8 settings, largest output " << juce::String (worst, 2) << " (want finite and < 8)" << (stable ? "" : "  FAIL") << "\n";
    }

    // ---- state-variable filter: slopes, band-pass peak, notch, stability
    {
        std::vector<float> noise (1 << 17); uint32_t rng = 99;
        for (auto& x : noise) x = 0.1f * va::rnd11 (rng);
        auto run = [&] (float fc, float reso, int mode)
        {
            va::SvfK k; k.set (fc, (float) sr, reso); va::SvfS st;
            std::vector<float> y (noise.size());
            for (size_t i = 0; i < noise.size(); ++i) { float lp, bp, hp; st.run (k, noise[i], lp, bp, hp); y[i] = mode == 0 ? lp : mode == 1 ? hp : mode == 2 ? bp : lp + hp; }
            return y;
        };
        const auto lp = run (1000.0f, 0.0f, 0), hp = run (1000.0f, 0.0f, 1), bp = run (1000.0f, 0.5f, 2), nt = run (1000.0f, 0.0f, 3);
        const double lpS = vaDb (vaBand (lp, sr, 4000) / vaBand (lp, sr, 8000)), hpS = vaDb (vaBand (hp, sr, 250) / vaBand (hp, sr, 125));
        const double bpPeak = vaDb (vaBand (bp, sr, 1000) / vaBand (bp, sr, 100)), bpFar = vaDb (vaBand (bp, sr, 1000) / vaBand (bp, sr, 8000));
        const double nDepth = vaDb (vaBand (nt, sr, 1000) / vaBand (nt, sr, 300));
        bool stable = true;
        for (float reso : { 0.0f, 0.7f, 1.0f })
        {
            va::SvfK k; va::SvfS st; uint32_t r = 31; float fcn = 1000.0f;
            for (size_t i = 0; i < 200000; ++i)
            {
                if ((i & 3) == 0) { if ((i & 255) == 0) fcn = 20.0f * std::pow (1000.0f, 0.5f + 0.5f * va::rnd11 (r)); k.set (fcn, (float) sr, reso); }
                float a, b, c; st.run (k, 2.0f * va::rnd11 (r), a, b, c);
                if (! std::isfinite (a) || ! std::isfinite (b) || ! std::isfinite (c) || std::abs (a) > 40.0f || std::abs (b) > 40.0f || std::abs (c) > 40.0f) stable = false;
            }
        }
        log << "analog SVF: low-pass " << juce::String (lpS, 1) << " dB/octave (want 10..14), high-pass " << juce::String (hpS, 1) << " dB/octave (want 10..14), band-pass peak " << juce::String (bpPeak, 1)
            << " dB over 100 Hz / " << juce::String (bpFar, 1) << " dB over 8 kHz (want > 10), notch " << juce::String (nDepth, 1) << " dB (want < -15), stable " << (stable ? "yes" : "NO")
            << ((lpS > 10 && lpS < 14 && hpS > 10 && hpS < 14 && bpPeak > 10 && bpFar > 10 && nDepth < -15 && stable) ? "" : "  FAIL") << "\n";
    }
    vaOversampleTest (log);
    return log;
}


static double vaFreq (const std::vector<float>& x, size_t i0, size_t i1, double sr = 44100.0)
{
    double first = -1.0, last = -1.0; int n = 0;
    for (size_t i = i0 + 1; i < i1 && i < x.size(); ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f)
        {
            const double t = (double) i - 1.0 + (double) (-x[i - 1]) / (double) (x[i] - x[i - 1]);
            if (first < 0.0) first = t; last = t; ++n;
        }
    return n > 1 ? (double) (n - 1) * sr / (last - first) : 0.0;
}

// a whole song in blocks of a given size (the engine must not care how the audio device cuts the stream)
static std::vector<float> vaRenderBlocks (Song& s, double secs, int block)
{
    auto eh = std::make_unique<Engine> (s);
    Engine& e = *eh;
    e.prepareToPlay (block, 44100.0);
    e.play (0, 0);
    std::vector<float> out;
    juce::AudioBuffer<float> buf (2, block);
    const int total = (int) (secs * 44100.0);
    for (int done = 0; done < total; done += block)
    {
        buf.clear();
        juce::AudioSourceChannelInfo info (&buf, 0, block);
        e.getNextAudioBlock (info);
        for (int i = 0; i < block; ++i) { out.push_back (buf.getSample (0, i)); out.push_back (buf.getSample (1, i)); }
    }
    return out;
}

static Instrument vaInst (std::function<void (Instrument&)> setup)
{
    Instrument in; in.type = Instrument::Synth; in.engine = 4; in.attack = 0.001f; in.sustain = 1.0f; in.release = 0.05f; in.gain = 0.6f; in.vaFilt = 6;
    setup (in);
    return in;
}

inline juce::String runAnalogVoiceTests()
{
    juce::String log;
    const double sr = 44100.0;

    // ---- envelopes: attack reaches the top at the attack time, decay settles on the sustain level, release is -60 dB after the release time
    {
        const auto a = vaRender ([] (Instrument& i) { i.wave = Instrument::Sine; i.attack = 0.3f; }, 69, 1.0);
        const double ew = 4.0 / 440.0;   // windows of 4 periods of the 440 Hz sine
        float top = 0.0f; for (double t = 0.6; t < 0.9; t += ew) top = juce::jmax (top, ftRms (a, t, t + ew));
        double t90 = -1.0; for (double t = 0.0; t < 0.9; t += 0.002) if (ftRms (a, t, t + ew) >= 0.9f * top) { t90 = t + 0.5 * ew; break; }
        const auto d = vaRender ([] (Instrument& i) { i.wave = Instrument::Sine; i.decay = 0.4f; i.sustain = 0.3f; }, 69, 1.5);
        const auto flat = vaRender ([] (Instrument& i) { i.wave = Instrument::Sine; }, 69, 1.5);
        const float dTop = ftRms (flat, 1.2, 1.3), dEnd = ftRms (d, 1.2, 1.3), dMid = ftRms (d, 0.123, 0.123 + ew);
        const double dEndRatio = dEnd / dTop, dMidRatio = dMid / dTop;   // after 0.4 s (decay time) the level is within 1 % of the way to the sustain
        const auto r = vaRender ([] (Instrument& i) { i.wave = Instrument::Sine; i.release = 0.4f; }, 69, 1.6, 8);   // note-off at 0.5 s
        const float rTop = ftRms (r, 0.3, 0.45), r200 = ftRms (r, 0.69, 0.69 + ew), r400 = ftRms (r, 0.89, 0.89 + ew), rLate = ftRms (r, 1.2, 1.4);
        const double r200dB = 20.0 * std::log10 (juce::jmax (1.0e-9f, r200 / rTop)), r400dB = 20.0 * std::log10 (juce::jmax (1.0e-9f, r400 / rTop));
        juce::String curve; for (double t : { 0.05, 0.1, 0.15, 0.2, 0.25, 0.3, 0.35 }) curve << juce::String (ftRms (a, t, t + ew) / juce::jmax (1.0e-9f, top), 2) << " ";
        const bool ok = t90 > 0.75 * 0.3 && t90 < 0.88 * 0.3 && std::abs (dEndRatio - 0.3) < 0.03 && dMidRatio > 0.40 && dMidRatio < 0.55 && r200dB > -42.0 && r200dB < -20.0 && r400dB < -50.0 && rLate < 1.0e-4f;
        log << "analog envelopes: attack 0.3 s reaches 90 % at " << juce::String (t90, 3) << " s (want 0.225..0.264, ideal 0.241), (level at 0.05 .. 0.35 s: " << curve << "), decay 0.4 s to sustain 0.3: ratio at 1.25 s " << juce::String (dEndRatio, 3) << " (want 0.30 +-0.03), at 0.125 s "
            << juce::String (dMidRatio, 2) << " (want 0.40..0.55, ideal 0.47); release 0.4 s: " << juce::String (r200dB, 1) << " dB after 0.2 s (want -42..-20), " << juce::String (r400dB, 1) << " dB after 0.4 s (want < -50), silent after " << (rLate < 1.0e-4f ? "yes" : "NO")
            << (ok ? "" : "  FAIL") << "\n";
    }

    // ---- pitch: the note, the octave / semitone / fine tune, osc 2 interval
    {
        juce::String line; bool ok = true;
        struct T { const char* name; std::function<void (Instrument&)> set; int note; double want; };
        const T tests[] = {
            { "A3", [] (Instrument& i) { i.wave = Instrument::Sine; }, 57, 220.0 },
            { "A4 +1 octave", [] (Instrument& i) { i.wave = Instrument::Sine; i.octave = 1; }, 57, 440.0 },
            { "A3 +7 semi", [] (Instrument& i) { i.wave = Instrument::Sine; i.semi1 = 7; }, 57, 220.0 * std::pow (2.0, 7.0 / 12.0) },
            { "A3 +50 cent", [] (Instrument& i) { i.wave = Instrument::Sine; i.fine1 = 50.0f; }, 57, 220.0 * std::pow (2.0, 50.0 / 1200.0) },
            { "osc2 +12", [] (Instrument& i) { i.lvl1 = 0.0f; i.mix2 = 1.0f; i.wave2 = Instrument::Sine; i.semi2 = 12.0f; }, 57, 440.0 },
            { "pitch glide-free", [] (Instrument& i) { i.wave = Instrument::Sine; i.pitchEnv = 0.0f; }, 69, 440.0 },
        };
        for (const auto& t : tests)
        {
            const auto x = vaRender (t.set, t.note, 1.0);
            const double f = vaFreq (x, 22050, 40000);
            line << t.name << " " << juce::String (f, 2) << " Hz (want " << juce::String (t.want, 2) << ")  ";
            ok = ok && std::abs (1200.0 * std::log2 (f / t.want)) < 1.0;
        }
        log << "analog pitch (within 1 cent): " << line << (ok ? "" : "  FAIL") << "\n";
    }

    // ---- drift and part tolerance: none by default, audible when on, different from note to note, repeatable
    {
        auto windows = [&] (const std::vector<float>& x) { std::vector<double> c; for (size_t i0 = 22050; i0 + 11025 <= 44100 * 4; i0 += 11025) c.push_back (1200.0 * std::log2 (vaFreq (x, i0, i0 + 11025) / 220.0)); return c; };
        auto spread = [] (const std::vector<double>& c) { double lo = 1e9, hi = -1e9; for (double v : c) { lo = juce::jmin (lo, v); hi = juce::jmax (hi, v); } return hi - lo; };
        const auto still = vaRender ([] (Instrument& i) { i.wave = Instrument::Sine; }, 57, 4.0);
        const auto drift = vaRender ([] (Instrument& i) { i.wave = Instrument::Sine; i.vaDrift = 1.0f; }, 57, 4.0);
        const auto drift2 = vaRender ([] (Instrument& i) { i.wave = Instrument::Sine; i.vaDrift = 1.0f; }, 57, 4.0);
        const double sStill = spread (windows (still)), sDrift = spread (windows (drift));
        // tolerance: six notes one after the other, each a different voice
        auto sixNotes = [&] (float tol)
        {
            auto sp = std::make_unique<Song>(); Song& s = *sp;
            ftBase (s, 64, 4);
            s.instruments.push_back (vaInst ([tol] (Instrument& i) { i.wave = Instrument::Sine; i.vaTol = tol; }));
            s.tracks[1].inst = 1;
            for (int n = 0; n < 6; ++n) { s.patterns[0].at (n * 8, 1) = { 57, 1, kNone, 0, 0 }; }
            const auto x = ftRender (s, 3.0);
            std::vector<double> f; for (int n = 0; n < 6; ++n) f.push_back (1200.0 * std::log2 (vaFreq (x, (size_t) ((n * 0.5 + 0.2) * sr), (size_t) ((n * 0.5 + 0.45) * sr)) / 220.0));
            return f;
        };
        const double tolOff = spread (sixNotes (0.0f)), tolOn = spread (sixNotes (1.0f));
        const bool ok = sStill < 0.2 && sDrift > 1.0 && sDrift < 40.0 && drift == drift2 && tolOff < 0.3 && tolOn > 1.0 && tolOn < 30.0;
        log << "analog drift / tolerance: pitch wander over 4 s " << juce::String (sStill, 2) << " cents off (want < 0.2), " << juce::String (sDrift, 1) << " cents with Drift 1 (want 1..40), repeatable " << (drift == drift2 ? "yes" : "NO")
            << "; six notes differ by " << juce::String (tolOff, 2) << " cents off (want < 0.3), " << juce::String (tolOn, 1) << " cents with Tolerance 1 (want 1..30)" << (ok ? "" : "  FAIL") << "\n";
    }

    // ---- the filter in the engine: cutoff, envelope, key tracking, resonance, the second filter
    {
        auto bright = [] (const std::vector<float>& x, double a, double b)
        {
            const size_t i0 = (size_t) (a * 44100.0), i1 = juce::jmin (x.size(), (size_t) (b * 44100.0));
            double hi = 0.0, all = 1.0e-12; float p = 0.0f;
            for (size_t i = i0; i < i1; ++i) { const float d = x[i] - p; p = x[i]; hi += (double) d * d; all += (double) x[i] * x[i]; }
            return hi / all;
        };
        auto lp = [] (float cut, float res = 0.2f) { return [cut, res] (Instrument& i) { i.vaFilt = 0; i.cutoff = cut; i.reso = res; }; };
        const auto closed = vaRender (lp (300.0f), 48, 1.0), open = vaRender (lp (12000.0f), 48, 1.0);
        const auto env = vaRender ([] (Instrument& i) { i.vaFilt = 0; i.cutoff = 300.0f; i.fltEnv = 1.0f; i.fltDecay = 0.25f; i.fltSus = 0.0f; }, 48, 1.5);
        const auto neg = vaRender ([] (Instrument& i) { i.vaFilt = 0; i.cutoff = 8000.0f; i.fltEnv = -0.7f; i.fltDecay = 0.25f; i.fltSus = 0.0f; }, 48, 1.5);
        const auto slowAtk = vaRender ([] (Instrument& i) { i.vaFilt = 0; i.cutoff = 300.0f; i.fltEnv = 1.0f; i.fltAtk = 0.4f; i.fltDecay = 0.3f; i.fltSus = 1.0f; }, 48, 1.5);
        const auto keyLo = vaRender ([] (Instrument& i) { i.vaFilt = 0; i.cutoff = 400.0f; i.fltKey = 1.0f; }, 36, 1.0), keyHi = vaRender ([] (Instrument& i) { i.vaFilt = 0; i.cutoff = 400.0f; i.fltKey = 1.0f; }, 72, 1.0);
        const auto hp = vaRender ([] (Instrument& i) { i.vaFilt = 3; i.cutoff = 3000.0f; }, 48, 1.0);
        const auto lp6 = vaRender (lp (6000.0f), 48, 1.0);
        const auto serial = vaRender ([] (Instrument& i) { i.vaFilt = 0; i.cutoff = 6000.0f; i.vaFilt2 = 1; i.vaFilt2Off = -3.0f; }, 48, 1.0);
        const bool ok = bright (closed, 0.3, 0.9) < 0.2 * bright (open, 0.3, 0.9) && bright (env, 0.02, 0.07) > 2.0 * bright (env, 1.0, 1.4)
                     && bright (neg, 0.02, 0.07) < 0.5 * bright (neg, 1.0, 1.4) && bright (slowAtk, 0.02, 0.07) < 0.5 * bright (slowAtk, 0.5, 0.9)
                     && bright (hp, 0.3, 0.9) > 3.0 * bright (open, 0.3, 0.9) && bright (serial, 0.3, 0.9) < 0.5 * bright (lp6, 0.3, 0.9)
                     && ftRms (keyLo, 0.3, 0.9) > 0.01f;
        log << "analog filter in the engine: brightness 300 Hz / 12 kHz " << juce::String (bright (closed, 0.3, 0.9), 4) << " / " << juce::String (bright (open, 0.3, 0.9), 4) << ", envelope open / settled "
            << juce::String (bright (env, 0.02, 0.07), 4) << " / " << juce::String (bright (env, 1.0, 1.4), 4) << ", negative envelope " << juce::String (bright (neg, 0.02, 0.07), 4) << " / " << juce::String (bright (neg, 1.0, 1.4), 4)
            << ", slow filter attack " << juce::String (bright (slowAtk, 0.02, 0.07), 4) << " / " << juce::String (bright (slowAtk, 0.5, 0.9), 4)
            << ", key tracking low / high note " << juce::String (bright (keyLo, 0.3, 0.9), 4) << " / " << juce::String (bright (keyHi, 0.3, 0.9), 4) << ", high-pass " << juce::String (bright (hp, 0.3, 0.9), 4)
            << (ok ? "" : "  FAIL") << "\n";
    }

    // ---- stereo: the chorus and the unison spread make a mono voice wide; chorus off with no spread stays centred
    {
        std::vector<float> r0, r1, r2;
        const auto l0 = vaRender ([] (Instrument&) {}, 48, 1.0, -1, &r0);
        const auto l1 = vaRender ([] (Instrument& i) { i.vaChorus = 1.0f; }, 48, 1.0, -1, &r1);
        const auto l2 = vaRender ([] (Instrument& i) { i.uniVoices = 6; i.uniDetune = 15.0f; i.uniSpread = 1.0f; }, 48, 1.0, -1, &r2);
        auto side = [] (const std::vector<float>& l, const std::vector<float>& r) { double s = 0.0, m = 1.0e-12; for (size_t i = 22050; i < l.size(); ++i) { const double a = 0.5 * (l[i] - r[i]), b = 0.5 * (l[i] + r[i]); s += a * a; m += b * b; } return std::sqrt (s / m); };
        (void) l0;
        // (ftRender gives the mono mix as the first vector, so the left channel is rebuilt as 2 * mono - right)
        std::vector<float> L0 (r0.size()), L1 (r1.size()), L2 (r2.size());
        for (size_t i = 0; i < r0.size(); ++i) L0[i] = 2.0f * l0[i] - r0[i];
        for (size_t i = 0; i < r1.size(); ++i) L1[i] = 2.0f * l1[i] - r1[i];
        for (size_t i = 0; i < r2.size(); ++i) L2[i] = 2.0f * l2[i] - r2[i];
        const double s0 = side (L0, r0), s1 = side (L1, r1), s2 = side (L2, r2);
        const bool ok = s0 < 0.001 && s1 > 0.1 && s2 > 0.1 && vaFiniteBounded (l1);
        log << "analog stereo: side / mid level plain " << juce::String (s0, 4) << " (want < 0.001), chorus 1 " << juce::String (s1, 3) << " (want > 0.1), 6 unison voices spread 1 " << juce::String (s2, 3) << " (want > 0.1)" << (ok ? "" : "  FAIL") << "\n";
    }

    // ---- LFO targets and shapes: amplitude, pitch and filter moves; every shape and every target finite
    {
        auto modDepth = [] (const std::vector<float>& x) { float lo = 1e9f, hi = 0.0f; const double w = 10.0 / 440.0; for (double t = 0.3; t < 1.2; t += w) { const float r = ftRms (x, t, t + w); lo = juce::jmin (lo, r); hi = juce::jmax (hi, r); } return hi > 0.0f ? (hi - lo) / hi : 0.0f; };
        const auto tremolo = vaRender ([] (Instrument& i) { i.lfoDepth = 1.0f; i.lfoTarget = Instrument::LfoAmp; i.lfoRate = 5.0f; }, 69, 1.4);
        const auto plain = vaRender ([] (Instrument&) {}, 69, 1.4);
        const auto vib = vaRender ([] (Instrument& i) { i.wave = Instrument::Sine; i.lfoDepth = 0.1f; i.lfoTarget = Instrument::LfoPitch; i.lfoRate = 4.0f; }, 57, 1.5);
        double flo = 1e9, fhi = 0.0;
        for (double t = 0.3; t < 1.2; t += 0.06) { const double f = vaFreq (vib, (size_t) (t * sr), (size_t) ((t + 0.06) * sr)); flo = juce::jmin (flo, f); fhi = juce::jmax (fhi, f); }
        bool finite = true; int count = 0;
        for (int shape = 0; shape < 7; ++shape)
            for (int target = 0; target < 8; ++target)
            {
                const auto x = vaRender ([shape, target] (Instrument& i) { i.lfoShape = shape; i.lfoTarget = (Instrument::LfoTarget) target; i.lfoDepth = 0.8f; i.lfoRate = 7.0f; i.vaFilt = 0; i.cutoff = 2000.0f; i.mix2 = 0.5f; i.fmAmount = 0.1f; }, 48, 0.4);
                finite = finite && vaFiniteBounded (x, 6.0f) && ftRms (x, 0.1, 0.35) > 0.002f; ++count;
            }
        for (int shape = 0; shape < 7; ++shape)
            for (int target = 0; target < 10; ++target)
            {
                const auto x = vaRender ([shape, target] (Instrument& i) { i.lfo2Shape = shape; i.lfo2Target = target; i.lfo2Depth = 0.8f; i.lfo2Rate = 7.0f; i.vaFilt = 0; i.cutoff = 2000.0f; i.mix2 = 0.5f; i.fmAmount = 0.1f; }, 48, 0.4);
                finite = finite && vaFiniteBounded (x, 6.0f) && ftRms (x, 0.1, 0.35) > 0.002f; ++count;
            }
        const bool ok = modDepth (tremolo) > 0.5f && modDepth (plain) < 0.02f && fhi / flo > 1.002 && finite;
        log << "analog LFO: tremolo depth " << juce::String (modDepth (tremolo), 2) << " (want > 0.5; plain " << juce::String (modDepth (plain), 3) << "), vibrato moves the pitch by " << juce::String (1200.0 * std::log2 (fhi / flo), 1)
            << " cents (want > 3), all " << count << " shape x target pairs finite and audible " << (finite ? "yes" : "NO") << (ok ? "" : "  FAIL") << "\n";
    }

    // ---- voice effects on an analog instrument: cut, retrigger, pan, delay; and the same song cut into other block sizes (against a classic instrument)
    {
        auto build = [] (bool analog, bool withPan = true)
        {
            auto sp = std::make_unique<Song>(); Song& s = *sp;
            ftBase (s, 64, 2);
            if (analog) s.instruments.push_back (vaInst ([] (Instrument& i) { i.attack = 0.002f; i.decay = 0.02f; i.sustain = 0.0f; i.release = 0.03f; i.vaFilt = 0; i.cutoff = 3000.0f; i.vaChorus = 0.5f; i.uniVoices = 3; i.vaDrift = 0.5f; i.vaTol = 0.5f; i.lfoDepth = 0.2f; }));
            else { Instrument in; in.type = Instrument::Synth; in.attack = 0.002f; in.decay = 0.02f; in.sustain = 0.0f; in.release = 0.03f; in.gain = 0.6f; in.filtType = Instrument::LowPass; in.cutoff = 3000.0f; in.uniVoices = 3; in.drift = 0.5f; in.lfoDepth = 0.2f; s.instruments.push_back (in); }
            for (int t = 1; t <= 4; ++t) s.tracks[t].inst = 1;
            s.patterns[0].at (0, 1) = { 48, 1, kNone, 'Q', 64 };              // cut after a quarter of a row
            s.patterns[0].at (8, 2) = { 52, 1, kNone, 'E', 0x92 };            // retrigger every 2 ticks (E92) ...
            s.patterns[0].at (16, 2) = { kNoteOff, 1, kNone, 0, 0 };          // ... until here
            s.patterns[0].at (24, 4) = { 60, 1, kNone, withPan ? '8' : (char) 0, withPan ? 255 : 0 };   // hard right
            s.patterns[0].at (40, 1) = { 60, 1, kNone, 'E', 0xD3 };           // delayed 3 ticks (ED3)
            s.patterns[0].at (48, 3) = { 64, 1, kNone, '1', 8 };              // slide up
            return sp;
        };
        auto spA = build (true); Song& s = *spA;
        const auto a = vaRenderBlocks (s, 4.0, 512), b = vaRenderBlocks (s, 4.0, 77), c = vaRenderBlocks (s, 4.0, 4096);
        size_t nd = 0, nd2 = 0, first = 0; bool seen = false;
        for (size_t i = 0; i < a.size() && i < b.size(); ++i) if (a[i] != b[i]) { if (! seen) { seen = true; first = i / 2; } if (i / 2 < 66150) ++nd; }   // (from row 24 on, block 77 differs for the classic engine too: see the notes)
        for (size_t i = 0; i < a.size() && i < c.size(); ++i) if (a[i] != c[i]) ++nd2;
        auto spC = build (false);
        const auto ca = vaRenderBlocks (*spC, 4.0, 512), cb = vaRenderBlocks (*spC, 4.0, 77);
        size_t ndc = 0; double mdc = 0.0, mda = 0.0; for (size_t i = 0; i < ca.size() && i < cb.size(); ++i) if (ca[i] != cb[i]) { ++ndc; mdc = juce::jmax (mdc, (double) std::abs (ca[i] - cb[i])); }
        for (size_t i = 0; i < a.size() && i < b.size(); ++i) mda = juce::jmax (mda, (double) std::abs (a[i] - b[i]));
        auto spN = build (false, false);
        const auto na = vaRenderBlocks (*spN, 4.0, 512), nb = vaRenderBlocks (*spN, 4.0, 77);
        size_t ndn = 0; for (size_t i = 0; i < na.size() && i < nb.size(); ++i) if (na[i] != nb[i]) ++ndn;
        std::vector<float> mono (a.size() / 2); for (size_t i = 0; i < mono.size(); ++i) mono[i] = 0.5f * (a[2 * i] + a[2 * i + 1]);
        const float cutEarly = ftRms (mono, 0.0, 0.03), cutLate = ftRms (mono, 0.06, 0.4);
        int attacks = 0; float prev = 0.0f;   // retrigger: attacks (a jump of the short-time rms) between 0.5 s and 1.0 s
        for (double t = 0.5; t < 1.0; t += 0.004) { const float r = ftRms (mono, t, t + 0.004); if (r > 3.0f * prev && r > 0.01f) ++attacks; prev = r; }
        double sl = 0.0, sr2 = 0.0; for (size_t i = (size_t) (1.5 * 44100); i < (size_t) (1.55 * 44100); ++i) { sl += (double) a[2 * i] * a[2 * i]; sr2 += (double) a[2 * i + 1] * a[2 * i + 1]; }
        const float afterOff = ftRms (mono, 1.1, 1.45), afterOffClassic = [&] { std::vector<float> m (ca.size() / 2); for (size_t i = 0; i < m.size(); ++i) m[i] = 0.5f * (ca[2 * i] + ca[2 * i + 1]); return ftRms (m, 1.1, 1.45); }();
        const float delayed = ftRms (mono, 2.5, 2.5 + 3.0 * 0.0104 - 0.002), delayedAfter = ftRms (mono, 2.5 + 3.0 * 0.0104 + 0.002, 2.5 + 3.0 * 0.0104 + 0.02);
        const bool blockOk = nd2 == 0 && nd == 0;   // the first 1.5 s (cut, retrigger, delay, chorus, drift, tolerance, LFO) must not depend on the block size
        const bool ok = blockOk && cutEarly > 0.001f && cutLate < 0.0005f && attacks >= 3 && sr2 > 10.0 * sl && vaFiniteBounded (mono, 4.0f) && delayed < 0.0005f && delayedAfter > 0.005f && afterOff < 0.0005f && afterOffClassic < 0.0005f;
        log << "retrigger stops at the note-off: analog " << juce::String (afterOff, 5) << ", classic " << juce::String (afterOffClassic, 5) << " (want < 0.0005); ";
        log << "analog voice effects: cut ends the note (early " << juce::String (cutEarly, 4) << " / later " << juce::String (cutLate, 5) << "), retrigger gives " << attacks << " attacks (want >= 3), pan right: right / left energy "
            << juce::String (sr2 / juce::jmax (1.0e-12, sl), 1) << " (want > 10), note delay silent before " << juce::String (delayed, 5) << " and sounding after " << juce::String (delayedAfter, 4)
            << "; the song cut into blocks of 512 / 77 / 4096 samples: " << nd << " / " << nd2 << " samples differ in the first 1.5 s / all (want 0 / 0; first difference of the whole song at " << (long) first << "), classic 512 vs 77: " << ndc << " (largest difference " << juce::String (mdc, 6) << ", analog " << juce::String (mda, 6) << "), classic without the pan command: " << ndn << ")" << (blockOk ? "" : "  (want 0)") << (ok ? "" : "  FAIL") << "\n";
    }
    return log;
}


// ---------------------------------------------------------------- the presets
// (kVaTargetRms and kVaPeakCap: AnalogImport.h)

static int vaTestNote (int preset)
{
    if (preset < kVaNumFactory) return vaPresetCategory (preset) == 0 ? 36 : 60;
    // an imported preset (the AN1x patches often play two or three octaves above or below the key): the note where the louder oscillator sounds at C4, or at C2 for a bass
    return vaImportTestNote (vaPresetInstrument (preset), vaPresetName (preset));
}

// one preset note through the engine: held for `hold` seconds, then released; the mono mix
static std::vector<float> vaRenderInst (const Instrument& in, int note, double hold, double total, std::vector<float>* right = nullptr)
{
    auto sp = std::make_unique<Song>(); Song& s = *sp;
    ftBase (s, juce::jmax (256, (int) std::ceil (total / 0.0625) + 8), 2);   // (the pattern is longer than the render: no second note)
    s.instruments.push_back (in);
    s.tracks[1].inst = 1;
    s.patterns[0].at (0, 1) = { note, 1, kNone, 0, 0 };
    s.patterns[0].at ((int) std::lround (hold / 0.0625), 1) = { kNoteOff, 1, kNone, 0, 0 };
    return ftRender (s, total, {}, -1, right);
}

static float vaLoudest (const std::vector<float>& x, double w = 0.1)
{
    float m = 0.0f;
    for (double t = 0.0; t + w < (double) x.size() / 44100.0; t += 0.025) m = juce::jmax (m, ftRms (x, t, t + w));
    return m;
}

static float vaPeak (const std::vector<float>& x) { float m = 0.0f; for (float v : x) m = juce::jmax (m, std::abs (v)); return m; }

// the gains that make every preset (and the init sound) reach the target loudness: written by --va-gain-gen into AnalogGains.inc
inline juce::String runVaGainGen()
{
    juce::String out, report;
    const int first = 0, last = kVaNumFactory;   // the run also measures the init sound (index kVaNumFactory)
    for (int i = first; i <= last; ++i)
    {
        const bool isPreset = i < kVaNumFactory;
        Instrument in = isPreset ? vaPresetInstrument (i) : vaInit();
        in.gain = 0.25f;   // measured well below the master limiter, then scaled (the voice gain is linear)
        const double hold = juce::jmax (1.5, (double) in.attack * 1.6 + 0.8);
        const auto x = vaRenderInst (in, isPreset ? vaTestNote (i) : 60, hold, hold + 1.0);
        const float r = vaLoudest (x), pk = vaPeak (x);
        const float g = r <= 1.0e-6f ? 1000.0f : juce::jmin (0.25f * kVaTargetRms / r, pk > 1.0e-6f ? 0.25f * kVaPeakCap / pk : 1.5f);   // the loudness, but never above the peak cap (a silent preset is reported: it "needs gain 1000")
        if (g > 1.5f || g < 0.02f) report << (isPreset ? vaPresetName (i) : "Init") << " needs gain " << juce::String (g, 3) << "\n";
        out << juce::String (juce::jlimit (0.02f, 1.5f, g), 4) << (i < last ? ", " : "\n");
        if ((i - first) % 10 == 9 && i < last) out << "\n";
    }
    return out + "\n// " + report.replace ("\n", "; ");
}


// one AN1x voice as a 1953-byte bulk dump message: the name, a plain voice (a pulse wave through a low-pass filter), then `edit` may change raw bytes of the first scene and of the common block
static std::vector<uint8_t> vaMakeAn1xVoice (const juce::String& name, const std::function<void (uint8_t* scene, uint8_t* common)>& edit, bool badChecksum = false)
{
    using namespace an1x;
    std::vector<uint8_t> m ((size_t) kMessageSize, 0);
    m[0] = 0xF0; m[1] = 0x43; m[2] = 0x00; m[3] = 0x5C; m[4] = 0x0F; m[5] = 0x2B; m[6] = 0x11; m[7] = 0; m[8] = 0;
    uint8_t* body = m.data() + 9;
    for (int i = 0; i < 10; ++i) body[i] = (uint8_t) (i < name.length() ? (int) name[i] : 0x20);
    body[11] = 1;   // scene 1
    uint8_t* sc = body + kCommonSize;
    sc[S_VCO1Wave] = 1; sc[S_VCO1Pitch] = 64; sc[S_VCO1Edge] = 100; sc[S_VCO1PW] = 64; sc[S_VCO2Pitch] = 64; sc[S_VCO2Edge] = 100;
    sc[S_MixVCO1] = 100; sc[S_FType] = 0; sc[S_FCut] = 90; sc[S_FRes] = 25 + 20; sc[S_FEGDepth] = 1; sc[S_FEGDepth + 1] = 40;   // a two-byte value: 128 + 40 = depth +40
    sc[S_FEGD] = 70; sc[S_FEGS] = 60; sc[S_FKey] = 32 + 20; sc[S_FVel] = 64; sc[S_AEGD] = 90; sc[S_AEGS] = 100; sc[S_AEGR] = 40; sc[S_Volume] = 100; sc[S_AVel] = 64;
    sc[S_LFO1Speed] = 0; sc[S_LFO1Speed + 1] = 40; sc[S_VCO1PitchMod] = 1; sc[S_VCO1PitchMod + 1] = 0; sc[S_VCO2PitchMod] = 1; sc[S_VCO2PitchMod + 1] = 0;
    sc[S_PEGDecay] = 64; sc[S_PEGDepth] = 64; sc[S_PEGSwitch] = 1; sc[S_AMod] = 64; sc[S_FMod] = 64; sc[S_VariFxDW] = 1;
    if (edit) edit (sc, body);
    std::memcpy (body + kCommonSize + kSceneSize, sc, (size_t) kSceneSize);   // (the second scene copies the first one)
    int sum = 0; for (size_t k = 4; k < m.size() - 2; ++k) sum += m[k];
    m[m.size() - 2] = (uint8_t) ((-sum) & 0x7F);
    if (badChecksum) m[m.size() - 2] = (uint8_t) ((m[m.size() - 2] + 1) & 0x7F);
    m[m.size() - 1] = 0xF7;
    return m;
}

inline juce::String runAnalogPresetTests()
{
    juce::String log;
    const int N = kVaNumFactory;   // the checks below are for the 200 factory presets; the imported (AN1x) ones have their own block further down
    // the user's own presets (a file of the person who runs the test) must not take part: the test works on a private list and a private file
    vaUserFileOverride() = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tk_va_user_presets_test.json");
    vaUserFileOverride().deleteFile();
    vaUserClear(); vaUserLoadedFlag() = true;

    // ---- the table: 200 presets in sixteen banks (ten crazy ones among them), unique short names, every key known and every value in its range
    {
        juce::StringArray bad; std::set<juce::String> names; int perCat[16] {};
        for (int i = 0; i < N; ++i)
        {
            juce::String why;
            Instrument tmp;
            if (! vaApplyParams (tmp, vaPresetDef (i).params, &why, true)) bad.add (juce::String (vaPresetName (i)) + ": " + why);
            if (! names.insert (vaPresetName (i)).second) bad.add (juce::String ("duplicate name ") + vaPresetName (i));
            if (juce::String (vaPresetName (i)).length() > 24) bad.add (juce::String (vaPresetName (i)) + ": name too long");
            ++perCat[vaPresetCategory (i)];
        }
        if (N != 200 || kVaNumFactoryCategories != 16) bad.add ("want 200 presets in 16 banks");
        for (int c = 0; c < kVaNumFactoryCategories; ++c) if (perCat[c] < 6) bad.add (juce::String (vaCategoryName (c)) + " has " + juce::String (perCat[c]) + " presets");
        if (juce::String (vaCategoryName (15)) != "Crazy" || perCat[15] < 10) bad.add ("want 10 or more presets in the Crazy bank");
        // every key of the table can be set and read back
        for (const auto& k : vaKeys()) { Instrument t; k.set (t, juce::jlimit (k.lo, k.hi, 0.5f * (k.lo + k.hi))); if (std::abs (k.get (t) - juce::jlimit (k.lo, k.hi, k.isInt ? std::round (0.5f * (k.lo + k.hi)) : 0.5f * (k.lo + k.hi))) > 1.0e-4f) bad.add (juce::String ("key ") + k.key + " does not read back"); }
        log << "analog presets: " << N << " factory presets in " << kVaNumFactoryCategories << " banks (want 200 in 16, 10 or more crazy), " << (int) vaKeys().size() << " controls, names unique, every key and range valid: " << (bad.isEmpty() ? "yes" : bad.joinIntoString (" | ")) << (bad.isEmpty() ? "" : "  FAIL") << "\n";
    }

    // ---- loudness, peak, finite, silence after the release, repeatable, one pass over every preset
    {
        juce::StringArray bad; float lo = 99.0f, hi = -99.0f, worstPeak = 0.0f; int worstP = 0, loP = 0, hiP = 0, nCapped = 0; double slowest = 0.0; int slowI = 0;
        for (int i = 0; i < N; ++i)
        {
            const Instrument in = vaPresetInstrument (i);
            const double hold = juce::jmax (1.5, (double) in.attack * 1.6 + 0.8), total = hold + 1.5 * in.release + 1.2;
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            const auto x = vaRenderInst (in, vaTestNote (i), hold, total);
            const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
            if (ms / total > slowest) { slowest = ms / total; slowI = i; }
            const float r = vaLoudest (x), pk = vaPeak (x), tail = ftRms (x, total - 0.35, total - 0.05);
            const float db = 20.0f * std::log10 (juce::jmax (1.0e-9f, r / kVaTargetRms));
            if (db < lo) { lo = db; loP = i; }
            if (db > hi) { hi = db; hiP = i; }
            if (pk > worstPeak) { worstPeak = pk; worstP = i; }
            const bool capped = pk > 0.55f || in.gain >= 1.49f;   // a very short sound: held back by the peak cap or the gain limit, so it may be quieter than the target
            if (capped) ++nCapped;
            if (db > 1.0f || (db < -1.0f && ! capped) || db < -9.0f) bad.add (juce::String (vaPresetName (i)) + " loudness " + juce::String (db, 1) + " dB");
            if (pk > 0.9f) bad.add (juce::String (vaPresetName (i)) + " peak " + juce::String (pk, 2));
            if (! vaFiniteBounded (x, 2.0f)) bad.add (juce::String (vaPresetName (i)) + " not finite / too large");
            if (tail > 0.0015f) bad.add (juce::String (vaPresetName (i)) + " still sounds after the release (" + juce::String (tail, 4) + ")");
            if (i % 9 == 0 && vaRenderInst (in, vaTestNote (i), hold, total) != x) bad.add (juce::String (vaPresetName (i)) + " not repeatable");
        }
        log << "analog presets, loudness of the loudest tenth of a second against -20 dBFS: " << juce::String (lo, 2) << " dB (" << vaPresetName (loP) << ") .. " << juce::String (hi, 2) << " dB (" << vaPresetName (hiP) << ") (want within 1 dB; " << nCapped << " very short sounds are held back by the peak cap and may be quieter, down to -9 dB), highest peak "
            << juce::String (worstPeak, 2) << " (" << vaPresetName (worstP) << ", want < 0.9), silent after the release, finite, repeatable; slowest preset renders at " << juce::String (1.0 / juce::jmax (1.0e-6, slowest / 1000.0), 0) << "x real time ("
            << vaPresetName (slowI) << ", one voice)" << (bad.isEmpty() ? "" : "  FAIL: " + bad.joinIntoString (" | ")) << "\n";
    }

    // ---- no two presets sound alike: a spectrum in 20 bands plus the shape of the level over time, compared in pairs on the same note
    {
        std::vector<std::vector<float>> feat;
        for (int i = 0; i < N; ++i)
        {
            const Instrument in = vaPresetInstrument (i);
            const auto x = vaRenderInst (in, 48, 1.4, 2.0);
            std::vector<float> f;
            double total = 1.0e-12;
            std::vector<double> bands (20, 1.0e-12);
            size_t loud = 0; float lm = 0.0f;   // the spectrum is taken where the note is loudest (a pluck is gone after a quarter of a second)
            for (size_t k = 0; k + 4410 < x.size(); k += 2205) { const float r = ftRms (x, (double) k / 44100.0, (double) (k + 4410) / 44100.0); if (r > lm) { lm = r; loud = k; } }
            const auto pw = vaPower (x, (size_t) juce::jmin ((long) loud, (long) x.size() - 16384 - 1), 16384);
            for (size_t b = 1; b < pw.size(); ++b)
            {
                const double hz = (double) b * 44100.0 / 16384.0;
                if (hz < 60.0 || hz > 16000.0) continue;
                const int band = juce::jlimit (0, 19, (int) (std::log2 (hz / 60.0) / std::log2 (16000.0 / 60.0) * 20.0));
                bands[(size_t) band] += pw[b]; total += pw[b];
            }
            for (double b : bands) f.push_back ((float) (10.0 * std::log10 (b / total)));
            const float peak = vaLoudest (x, 0.05);
            for (double t : { 0.02, 0.06, 0.12, 0.25, 0.5, 0.9, 1.3, 1.6 }) f.push_back (20.0f * std::log10 (juce::jmax (1.0e-4f, ftRms (x, t, t + 0.04) / juce::jmax (1.0e-6f, peak))) * 0.5f);
            feat.push_back (f);
        }
        juce::String closeList;
        double minD = 1.0e9, sumD = 0.0; int mi = 0, mj = 0, cnt = 0; std::vector<double> nearest (N, 1.0e9);
        for (int i = 0; i < N; ++i)
            for (int j = i + 1; j < N; ++j)
            {
                double d = 0.0; for (size_t k = 0; k < feat[(size_t) i].size(); ++k) { const double e = feat[(size_t) i][k] - feat[(size_t) j][k]; d += e * e; }
                d = std::sqrt (d / (double) feat[(size_t) i].size());
                sumD += d; ++cnt;
                nearest[(size_t) i] = juce::jmin (nearest[(size_t) i], d); nearest[(size_t) j] = juce::jmin (nearest[(size_t) j], d);
                if (d < minD) { minD = d; mi = i; mj = j; }
                if (d < 1.5) closeList << vaPresetName (i) << " / " << vaPresetName (j) << " " << juce::String (d, 2) << "; ";
            }
        int close = 0; for (double n : nearest) if (n < 1.5) ++close;
        log << "analog presets, distinctness (spectrum + level over time, rms difference in dB): closest pair " << vaPresetName (mi) << " / " << vaPresetName (mj) << " " << juce::String (minD, 2) << " dB (want > 0.8), average pair "
            << juce::String (sumD / juce::jmax (1, cnt), 1) << " dB, presets with a neighbour closer than 1.5 dB: " << close << (closeList.isEmpty() ? "" : " (" + closeList + ")") << (minD > 0.8 ? "" : "  FAIL") << "\n";
    }

    // ---- importing an AN1x bank at run time: the voices of a bulk dump become user presets in a bank of their own, can be saved, loaded and deleted
    {
        juce::StringArray bad;
        std::vector<uint8_t> dump;
        auto add = [&] (const std::vector<uint8_t>& m) { dump.insert (dump.end(), m.begin(), m.end()); };
        add (vaMakeAn1xVoice ("Test Lead", {}));
        add (vaMakeAn1xVoice ("Init Voice", {}));                                                                                                    // not a preset
        add (vaMakeAn1xVoice ("Quiet", [] (uint8_t* sc, uint8_t*) { sc[an1x::S_MixVCO1] = 0; }));                                                    // nothing mixed in
        add (vaMakeAn1xVoice ("Test Lead 2", {}));                                                                                                   // the same sound again
        add (vaMakeAn1xVoice ("Broken", {}, true));                                                                                                  // wrong checksum
        add (vaMakeAn1xVoice ("Test Saw", [] (uint8_t* sc, uint8_t*) { sc[an1x::S_VCO1Wave] = 0; sc[an1x::S_FCut] = 60; sc[an1x::S_VCO2Pitch] = 64 + 7; sc[an1x::S_MixVCO2] = 80; }));
        const std::vector<uint8_t> junkF0 { 0xF0, 0x43, 0x00, 0x5C, 0x01, 0x02 };   // a message that never ends
        dump.insert (dump.end(), junkF0.begin(), junkF0.end());

        VaImportReport rep;
        const auto items = vaImportBank (dump.data(), dump.size(), rep);
        if (rep.voices != 5 || rep.added != 2 || rep.unnamed != 1 || rep.silent != 1 || rep.duplicates != 1 || rep.badChecksum != 1) bad.add ("report: " + rep.text() + " (voices " + juce::String (rep.voices) + ")");
        const int before = vaNumPresets();
        const int cat = vaImportCommit (items, "USER test bank");
        if (cat != kVaFirstUserCategory || vaNumPresets() != before + 2 || vaNumCategories() != kVaFirstUserCategory + 1 || juce::String (vaCategoryName (cat)) != "USER test bank") bad.add ("commit: category / counts");
        float worstDb = 0.0f;
        for (int k = 0; k < 2 && (int) items.size() == 2; ++k)
        {
            const int idx = kVaNumPresets + k;
            juce::String why; Instrument chk;
            if (! vaApplyParams (chk, vaPresetDef (idx).params, &why, true)) bad.add (juce::String (vaPresetName (idx)) + ": " + why);
            if (vaFindPreset (items[(size_t) k].name) != idx || vaPresetCategory (idx) != cat) bad.add (juce::String (vaPresetName (idx)) + ": not found / wrong bank");
            const Instrument in = vaPresetInstrument (idx);
            const auto x = vaRenderInst (in, vaTestNote (idx), 1.5, 3.2);
            const float db = 20.0f * std::log10 (juce::jmax (1.0e-9f, vaLoudest (x) / kVaTargetRms));
            if (std::abs (db) > worstDb) worstDb = std::abs (db);
            if (std::abs (db) > 1.0f && in.gain < 1.49f) bad.add (juce::String (vaPresetName (idx)) + " loudness " + juce::String (db, 1) + " dB");
            if (! vaFiniteBounded (x, 2.0f) || vaPeak (x) > 0.9f) bad.add (juce::String (vaPresetName (idx)) + ": not finite / too loud");
        }
        // saved, cleared, loaded: the same presets in the same bank
        const bool saved = vaUserSave();
        const auto copy = vaUser().presets; const auto banksCopy = vaUser().banks;
        vaUserClear();
        const int loaded = vaUserLoad();
        bool same = saved && loaded == 2 && vaUser().banks == banksCopy && vaUser().presets.size() == copy.size();
        for (size_t k = 0; same && k < copy.size(); ++k) same = copy[k].name == vaUser().presets[k].name && copy[k].params == vaUser().presets[k].params && std::abs (copy[k].gain - vaUser().presets[k].gain) < 1.0e-4f && copy[k].bank == vaUser().presets[k].bank;
        if (! same) bad.add ("save / load of the user presets");
        // a second bank, then delete one preset, then the first bank
        VaImportReport rep2;
        const auto items2 = vaImportBank (dump.data(), dump.size(), rep2);   // the names are taken now: they get a number, the sounds are the same
        const int cat2 = vaImportCommit (items2, "USER test bank");          // the name is taken too
        if (cat2 != kVaFirstUserCategory + 1 || juce::String (vaCategoryName (cat2)) == juce::String (vaCategoryName (cat))) bad.add ("second bank name not unique");
        std::set<juce::String> names; for (int i = 0; i < vaNumPresets(); ++i) if (! names.insert (juce::String (vaPresetName (i)).toLowerCase()).second) bad.add ("duplicate name " + juce::String (vaPresetName (i)));
        if (vaUserPresetsInBank (cat) != 2 || vaUserPresetsInBank (cat2) != 2) bad.add ("bank sizes");
        const bool removedOne = vaUserRemovePreset (kVaNumPresets);   // the first preset of the first bank
        if (! removedOne || vaUserPresetsInBank (cat) != 1 || vaNumPresets() != kVaNumPresets + 3) bad.add ("delete a preset");
        vaUserRemovePreset (kVaNumPresets);                          // the last one of the first bank: the bank is gone and the second one moves up
        if (vaNumCategories() != kVaFirstUserCategory + 1 || vaUserPresetsInBank (kVaFirstUserCategory) != 2 || juce::String (vaPresetName (kVaNumPresets)) != items2[0].name) bad.add ("an empty bank goes away");
        const int gone = vaUserRemoveBank (kVaFirstUserCategory);
        if (gone != 2 || vaNumPresets() != kVaNumPresets || vaNumCategories() != kVaFirstUserCategory || vaUserRemovePreset (5) || vaUserRemovePreset (kVaNumPresets)) bad.add ("delete a bank");
        if (vaUserRemovePreset (3) || vaUserRemoveBank (2) != 0) bad.add ("a built-in preset was deleted");
        // nothing, garbage and damaged files
        VaImportReport rg;
        std::vector<uint8_t> noise (6000); uint32_t rng = 7u; for (auto& b : noise) b = (uint8_t) (va::xorshift (rng) & 0xFF);
        const bool junkOk = vaImportBank (noise.data(), noise.size(), rg).empty() && vaImportBank (nullptr, 0, rg).empty() && vaImportBank (junkF0.data(), junkF0.size(), rg).empty();
        if (! junkOk) bad.add ("garbage gave presets");
        vaUserFileOverride().replaceWithText ("{ this is not json");
        const bool damagedOk = vaUserLoad() == 0 && vaNumPresets() == kVaNumPresets;
        vaUserFileOverride().replaceWithText ("{\"banks\":[{\"name\":\"X\",\"presets\":[{\"name\":\"Bad key\",\"params\":\"nokey=1\",\"gain\":0.5},{\"name\":\"Good\",\"params\":\"wave=2 cut=900\",\"gain\":9},{\"name\":\"\",\"params\":\"wave=1\"}]}]}");
        const bool partOk = vaUserLoad() == 1 && vaNumPresets() == kVaNumPresets + 1 && std::abs (vaUser().presets[0].gain - 1.5f) < 1.0e-6f;
        if (! damagedOk || ! partOk) bad.add ("damaged user file");
        vaUserClear(); vaUserFileOverride().deleteFile();

        // a real bank file (the collection that the built-in WCOG banks of 0.3.75 to 0.3.76 came from; only on the machine that has it): its voices go through the importer, and every preset gets the checks of a factory one
        juce::String real = "the real bank file is not on this machine (not tried)";
        const juce::File af (R"(Z:\UserProfile\Downloads\an1x\WCOG_an1x_banks\wc_olo_garb_an1x_A-F.syx)");
        if (af.existsAsFile())
        {
            juce::MemoryBlock mb; af.loadFileAsData (mb);
            VaImportReport rp;
            const auto its = vaImportBank (mb.getData(), mb.getSize(), rp);
            vaImportCommit (its, "USER real bank");
            std::set<juce::String> names; for (int i = 0; i < kVaNumFactory; ++i) names.insert (vaPresetName (i));
            float lo = 99.0f, hi = -99.0f, worstPeak = 0.0f; int loP = kVaNumPresets, hiP = kVaNumPresets, worstP = kVaNumPresets, nCapped = 0;
            for (int i = kVaNumPresets; i < vaNumPresets(); ++i)
            {
                const juce::String nm (vaPresetName (i));
                juce::String why; Instrument tmp;
                if (! vaApplyParams (tmp, vaPresetDef (i).params, &why, true)) bad.add (nm + ": " + why);
                if (! names.insert (nm).second) bad.add ("duplicate name " + nm);
                if (nm.isEmpty() || nm.length() > 24) bad.add (nm + ": name empty or too long");
                const Instrument in = vaPresetInstrument (i);
                const double hold = juce::jmax (1.5, (double) in.attack * 1.6 + 0.8), total = hold + 1.5 * in.release + 1.2;
                const auto x = vaRenderInst (in, vaTestNote (i), hold, total);
                const float r = vaLoudest (x), pk = vaPeak (x), tail = ftRms (x, total - 0.35, total - 0.05);
                const float db = 20.0f * std::log10 (juce::jmax (1.0e-9f, r / kVaTargetRms));
                if (db < lo) { lo = db; loP = i; }
                if (db > hi) { hi = db; hiP = i; }
                if (pk > worstPeak) { worstPeak = pk; worstP = i; }
                const bool capped = pk > 0.55f || in.gain >= 1.49f || in.gain <= 0.0205f;
                if (capped) ++nCapped;
                if (db > 1.0f || (db < -1.0f && ! capped) || db < -9.0f)
                {
                    // (what goes wrong: the same render again, and the gain the importer finds for this sound now)
                    const auto x2 = vaRenderInst (in, vaTestNote (i), hold, total);
                    bad.add (nm + " loudness " + juce::String (db, 1) + " dB (again " + juce::String (20.0f * std::log10 (juce::jmax (1.0e-9f, vaLoudest (x2) / kVaTargetRms)), 1)
                             + " dB; gain " + juce::String (in.gain, 3) + ", importer now " + juce::String (vaImportRawGain (in, nm), 3) + "; filter " + juce::String (in.vaFilt) + " reso " + juce::String (in.reso, 2)
                             + " cut " + juce::String (in.cutoff, 0) + " tol " + juce::String (in.vaTol, 2) + " drive " + juce::String (in.fltDrive, 2) + ")");
                }
                if (pk > 0.9f) bad.add (nm + " peak " + juce::String (pk, 2));
                if (! vaFiniteBounded (x, 2.0f)) bad.add (nm + " not finite / too large");
                if (tail > 0.0015f) bad.add (nm + " still sounds after the release (" + juce::String (tail, 4) + ")");
            }
            if (its.size() < 120) bad.add ("the real bank gave only " + juce::String ((int) its.size()) + " presets (" + rp.text() + ")");
            real = juce::String ((int) its.size()) + " presets of a real bank file (" + rp.text() + "): loudness " + juce::String (lo, 2) + " dB (" + vaPresetName (loP) + ") .. " + juce::String (hi, 2) + " dB (" + vaPresetName (hiP)
                 + ") against -20 dBFS (want within 1 dB; " + juce::String (nCapped) + " held back by the peak cap or gain limit may be quieter, down to -9 dB), highest peak " + juce::String (worstPeak, 2) + " (" + vaPresetName (worstP) + ", want < 0.9), names unique, every key and range valid, silent after the release, finite";
            vaUserClear();
        }
        log << "analog user presets: import of an AN1x bank (5 voices read: 2 presets, 1 unnamed, 1 silent, 1 identical; 1 more with a wrong checksum), loudness of the imported presets within " << juce::String (worstDb, 2) << " dB of the target, new bank, save / load, delete a preset and a bank, built-in presets cannot be deleted, garbage and damaged files; " << real
            << (bad.isEmpty() ? "" : "  FAIL: " + bad.joinIntoString (" | ")) << "\n";
    }

    // ---- the synth page: pick a preset from the page, undo it, step with next / previous, the layout of the page
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        s.initEmpty();
        const bool defaultIsAnalog = ! s.instruments.empty() && s.instruments[0].engine == 4 && s.instruments[0].type == Instrument::Synth && s.instruments[0].name == "Synth";
        s.instruments.push_back (Instrument {});   // a classic instrument the user turns into an analog one
        s.instruments.back().name = "Mine";
        auto pnl = std::make_unique<SynthPanel> (s);
        SynthPanel& p = *pnl;
        p.setBounds (0, 0, 1300, 900);
        p.setInstrument (1);
        auto same = [&] (int k) { const Instrument ref = vaPresetInstrument (k); const auto& in = s.instruments[1]; for (const auto& key : vaKeys()) if (std::abs (key.get (in) - key.get (ref)) > 1.0e-6f) return false; return in.engine == 4 && in.name == vaPresetName (k); };
        const Instrument before = s.instruments[1];
        p.applyVaPreset (7);
        const bool applied = same (7);
        p.stepVaPreset (1); const bool next = same (8);
        p.stepVaPreset (-1); p.stepVaPreset (-1); const bool prev = same (6);
        p.applyVaPreset (0); p.stepVaPreset (-1); const bool wrapDown = same (vaNumPresets() - 1);
        p.stepVaPreset (1); const bool wrapUp = same (0);
        p.applyVaPreset (-1);
        const Instrument init = vaInit(); bool initOk = s.instruments[1].engine == 4 && s.instruments[1].name == init.name;
        for (const auto& key : vaKeys()) if (std::abs (key.get (s.instruments[1]) - key.get (init)) > 1.0e-6f) initOk = false;
        for (int n = 0; n < 40 && p.canUndo(); ++n) p.undo();   // all the way back: before the first preset the instrument was the classic one again, with its own name
        bool undone = s.instruments[1].engine == 0 && s.instruments[1].name == "Mine";
        for (const auto& key : vaKeys()) if (std::abs (key.get (s.instruments[1]) - key.get (before)) > 1.0e-6f) undone = false;
        p.redo(); const bool redone = same (7);
        p.applyVaPreset (12);
        const bool boxesOk = p.testEngineBoxesInStep(); p.applyVaPreset (12);
        int driven = 0; const int notDriven = p.testDriveVaControls (driven);   // every knob, choice and box of the page reaches the instrument
        p.applyVaPreset (12);
        const int h1300 = p.requiredHeight (1300), h1900 = p.requiredHeight (1900), h700 = p.requiredHeight (700);
        const bool layoutOk = boxesOk && notDriven == 0 && driven >= 67 && h1300 > 250 && h1300 < 700 && h1900 > h1300 && h1900 < 1000 && h700 > 150 && h700 < h1300;   // the front panel scales with the width: wider = taller, never wider than the page
        log << "analog synth page: a new song starts with an analog synth (" << (defaultIsAnalog ? "yes" : "NO") << "); a preset from the page replaces every control and names the instrument (" << (applied ? "yes" : "NO") << "), next / previous step through the list and wrap around ("
            << (next && prev && wrapDown && wrapUp ? "yes" : "NO") << "), init sound (" << (initOk ? "yes" : "NO") << "), undo walks back to the classic instrument (" << (undone ? "yes" : "NO") << "), redo (" << (redone ? "yes" : "NO") << "); the engine boxes of both pages stay in step (" << (boxesOk ? "yes" : "NO") << "); " << driven << " controls driven from the page, " << notDriven << " did not reach the instrument; page height " << h1900 << " px at 1900 wide, " << h1300 << " at 1300, "
            << h700 << " at 700" << (defaultIsAnalog && applied && next && prev && wrapDown && wrapUp && initOk && undone && redone && layoutOk ? "" : "  FAIL") << "\n";
    }

    // ---- switching the engine of a synth (0.3.119): every control goes back to its default for the new engine, undo brings the old sound back
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        s.initEmpty();
        auto pnl = std::make_unique<SynthPanel> (s);
        SynthPanel& p = *pnl;
        p.setBounds (0, 0, 1300, 900);
        p.setInstrument (0);
        auto json = [] (const Instrument& i) { return juce::JSON::toString (Song::instrumentToVar (i, false), true); };
        auto scribble = [&] (const char* name)
        {
            auto& in = s.instruments[0];
            in.name = name; in.vaChorus = 0.7f; in.cutoff = 900.0f; in.uniVoices = 5; in.attack = 1.0f; in.gain = 1.2f; in.fatBody = 0.5f; in.fatWarm = 0.4f; in.mix2 = 0.9f; in.fltEnv = 0.8f;
            in.drive = 0.6f; in.width = 1.8f; in.lfoDepth = 0.5f; in.sustain = 0.1f; in.subLevel = 0.5f; in.grLayers = 3; in.adFat = 0.9f; in.wtFold = 0.7f;
            p.refresh();   // (the page takes this as the state an undo goes back to)
        };
        juce::StringArray bad;
        // the default synth itself: one plain saw, everything else on its default
        {
            const Instrument d = vaInit(), plain;
            const bool plainOk = d.engine == 4 && d.type == Instrument::Synth && d.wave == Instrument::Saw && d.mix2 == plain.mix2 && d.fltEnv == plain.fltEnv && d.vaChorus == 0.0f && d.vaDrift == 0.0f && d.vaTol == 0.0f
                                 && d.uniVoices == 1 && d.cutoff == plain.cutoff && d.reso == plain.reso && d.attack == plain.attack && d.decay == plain.decay && d.sustain == plain.sustain && d.release == plain.release
                                 && d.fltKey == plain.fltKey && d.lfo2Target == plain.lfo2Target && d.lfoDepth == 0.0f && d.drive == 0.0f && d.fatBody == 0.0f && d.fatWarm == 0.0f && d.gain > 0.02f && d.gain < 1.5f;
            if (! plainOk) bad.add ("the default synth is not all defaults");
            const Instrument ini = s.instruments[0];
            if (ini.engine != 4 || ini.mix2 != 0.0f || ini.vaChorus != 0.0f) bad.add ("a new song does not start with the plain default synth");
        }
        int lastEngine = 4;
        for (int to : { 0, 1, 2, 3 })   // (a tab that was never visited: its default synth; 0.3.127: a tab that was visited before gets its own sound back, see the next block)
        {
            scribble ("Bassline");
            const auto before = json (s.instruments[0]);
            p.testSetEngine (to);
            Instrument got = s.instruments[0];
            const bool remembered = got.engStash[(size_t) lastEngine] != nullptr;   // the tab that was left is remembered
            got.engStash = {};
            Instrument want = defaultSynth (to); want.name = "Bassline";
            const bool same = json (got) == json (want);
            if (! same) bad.add ("engine " + juce::String (to) + " is not the default synth of that engine");
            if (! remembered) bad.add ("the sound of the tab that was left (engine " + juce::String (lastEngine) + ") was not remembered");
            p.undo();
            if (json (s.instruments[0]) != before) bad.add ("undo after switching to engine " + juce::String (to) + " does not bring the old sound back");
            p.testSetEngine (to);   // (and forward again, for the next round)
            lastEngine = to;
        }
        // an analog preset name does not stay on another engine; the same engine again changes nothing
        {
            s.instruments[0] = vaPresetInstrument (3);
            const auto presetName = s.instruments[0].name;
            p.refresh();
            p.testSetEngine (1);
            if (s.instruments[0].name != "Synth" || s.instruments[0].engine != 1) bad.add ("a preset name stayed after switching the engine");
            const auto keep = json (s.instruments[0]);
            s.instruments[0].cutoff = 1234.0f;
            p.testSetEngine (1);
            if (s.instruments[0].cutoff != 1234.0f) bad.add ("choosing the same engine reset the instrument");
            (void) presetName; (void) keep; (void) lastEngine;
        }
        // loudness of the plain defaults: a held C-4 of the classic default and of the analog default, in dB against each other
        const auto cl = vaRenderInst (defaultSynth (0), 60, 1.0, 2.0), an = vaRenderInst (defaultSynth (4), 60, 1.0, 2.0);
        const double dB = 20.0 * std::log10 (juce::jmax (1.0e-9f, vaLoudest (an)) / juce::jmax (1.0e-9f, vaLoudest (cl)));
        log << "synth model switch: the first visit of every model (classic, wavetable, granular, additive) gives its default synth with everything on default, the model that was left is remembered, undo brings the old sound back, a preset name is dropped, the same engine changes nothing; the plain analog default is " << juce::String (dB, 1) << " dB against the plain classic default"
            << (bad.isEmpty() && std::abs (dB) < 6.0 ? "" : "  FAIL: " + bad.joinIntoString (" | ")) << "\n";
    }

    // ---- a wavetable that evolves into another (0.3.127): LFO 1 / LFO 2 / the matrix move the mix of layer B (table A to table B) and its position
    {
        juce::StringArray bad;
        auto mk = [] { Instrument i = defaultSynth (1); i.wtTable = 0; i.wtTableB = 7; i.wtPosB = 0.5f; i.wtMixB = 0.0f; i.attack = 0.002f; i.sustain = 1.0f; i.release = 0.05f; return i; };
        const auto plain = vaRenderInst (mk(), 60, 1.2, 1.4);
        const float plainRms = ftRms (plain, 0.1, 1.0);
        // per window of 50 ms: how far the sound is from the plain table A
        auto windows = [&] (const std::vector<float>& x, float& lo, float& hi)
        {
            lo = 1.0e9f; hi = 0.0f;
            std::vector<float> df (x.size()); for (size_t i = 0; i < x.size() && i < plain.size(); ++i) df[i] = x[i] - plain[i];
            for (double t = 0.1; t < 1.0; t += 0.05) { const float r = ftRms (df, t, t + 0.05) / juce::jmax (1.0e-6f, plainRms); lo = juce::jmin (lo, r); hi = juce::jmax (hi, r); }
        };
        float lo = 0, hi = 0;
        { Instrument a = mk(); a.lfoTarget = Instrument::LfoMixB; a.lfoDepth = 1.0f; a.lfoRate = 2.0f;
          const auto x = vaRenderInst (a, 60, 1.2, 1.4); windows (x, lo, hi);
          if (! vaFiniteBounded (x, 6.0f) || hi < 0.1f || lo > 0.0005f) bad.add ("LFO 1 on the table mix does not move the sound from table A towards table B and back (" + juce::String (lo, 5) + " / " + juce::String (hi, 3) + ")"); }
        { Instrument a = mk(); a.lfo2Target = 10; a.lfo2Depth = 1.0f; a.lfo2Rate = 2.0f;
          const auto x = vaRenderInst (a, 60, 1.2, 1.4); windows (x, lo, hi);
          if (! vaFiniteBounded (x, 6.0f) || hi < 0.1f || lo > 0.0005f) bad.add ("LFO 2 on the table mix does not move the sound from table A towards table B and back (" + juce::String (lo, 5) + " / " + juce::String (hi, 3) + ")"); }
        // the matrix: a macro at 1 on the mix (amount 1) is the same as Mix B at 1; on the position of B it moves the sound
        {
            Instrument a = mk(); a.macro[0] = 1.0f; a.mmSrc[0] = modsys::SrcMacro1; a.mmDst[0] = modsys::DstWtMixB; a.mmAmt[0] = 1.0f;
            Instrument b = mk(); b.wtMixB = 1.0f;
            const auto xa = vaRenderInst (a, 60, 1.2, 1.4), xb = vaRenderInst (b, 60, 1.2, 1.4);
            std::vector<float> df (xa.size()); for (size_t i = 0; i < xa.size() && i < xb.size(); ++i) df[i] = xa[i] - xb[i];
            if (ftRms (df, 0.1, 1.0) > 0.002f * juce::jmax (1.0e-6f, ftRms (xb, 0.1, 1.0)) || ftRms (xb, 0.1, 1.0) < 0.01f) bad.add ("a macro at 1 on the table mix is not the same as Mix B at 1");
            Instrument c = mk(); c.wtMixB = 0.5f; Instrument d = c; d.macro[0] = 1.0f; d.mmSrc[0] = modsys::SrcMacro1; d.mmDst[0] = modsys::DstWtPosB; d.mmAmt[0] = 0.8f;
            const auto xc = vaRenderInst (c, 60, 1.2, 1.4), xd = vaRenderInst (d, 60, 1.2, 1.4);
            std::vector<float> dd (xc.size()); for (size_t i = 0; i < xc.size() && i < xd.size(); ++i) dd[i] = xc[i] - xd[i];
            if (ftRms (dd, 0.1, 1.0) < 0.05f * juce::jmax (1.0e-6f, ftRms (xc, 0.1, 1.0)) || ! vaFiniteBounded (xd, 6.0f)) bad.add ("the matrix does not move the position of layer B");
        }
        // an instrument that does not use any of this sounds as before: LFO 1 and LFO 2 on their old targets, with a table in layer B, are untouched by the new code path
        {
            Instrument a = mk(); a.wtMixB = 0.4f; a.lfoTarget = Instrument::LfoPos; a.lfoDepth = 0.6f; a.lfoRate = 3.0f; a.lfo2Target = 0; a.lfo2Depth = 0.5f;
            const auto x1 = vaRenderInst (a, 60, 1.0, 1.2), x2 = vaRenderInst (a, 60, 1.0, 1.2);
            if (x1 != x2 || ! vaFiniteBounded (x1, 6.0f)) bad.add ("a table in layer B with the old LFO targets does not render the same twice");
        }
        // saved and read back
        {
            Instrument a = mk(); a.lfoTarget = Instrument::LfoMixB; a.lfo2Target = 10; a.lfoDepth = 0.5f; a.lfo2Depth = 0.5f; a.mmSrc[2] = modsys::SrcLfo1; a.mmDst[2] = modsys::DstWtPosB; a.mmAmt[2] = 0.4f;
            const Instrument b = Song::instrumentFromVar (juce::JSON::parse (juce::JSON::toString (Song::instrumentToVar (a, false))));
            if (b.lfoTarget != Instrument::LfoMixB || b.lfo2Target != 10 || b.mmDst[2] != modsys::DstWtPosB) bad.add ("the table-mix targets are not saved and read back (LFO 1 " + juce::String ((int) b.lfoTarget) + ", LFO 2 " + juce::String (b.lfo2Target) + ", matrix destination " + juce::String (b.mmDst[2]) + ")");
            Instrument old = mk(); old.lfoTarget = Instrument::LfoDrive; old.lfo2Target = 9;
            const Instrument o2 = Song::instrumentFromVar (juce::JSON::parse (juce::JSON::toString (Song::instrumentToVar (old, false))));
            if (o2.lfoTarget != Instrument::LfoDrive || o2.lfo2Target != 9) bad.add ("the old LFO targets changed in a saved song");
        }
        log << "wavetable evolves into another: LFO 1 / LFO 2 on the table mix go from table A towards table B and back (a half cycle is exactly table A), the matrix moves the mix (a macro at 1 = Mix B at 1) and the position of B, saved and read back, old targets unchanged"
            << (bad.isEmpty() ? "" : "  FAIL: " + bad.joinIntoString (" | ")) << "\n";
    }

    // ---- 0.3.194: every SOUND page reads along the signal chain (source, filter, shape, amp); the source group of an engine comes first; the picture above the panel is the same size for every engine and page
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        s.initEmpty();
        auto pnl = std::make_unique<SynthPanel> (s);
        SynthPanel& p = *pnl;
        p.setInstrument (0);
        juce::StringArray bad;
        const char* lead[4] = { nullptr, "WAVETABLE", "GRANULAR", "ADDITIVE" };
        const std::vector<std::vector<const char*>> chain = {
            { "WAVETABLE", "WT LAYER B", "WT WARP 2", "WT MOTION", "ADDITIVE", "ADD SPECTRUM B", "ADD MOTION", "ADD SPACE", "GRANULAR", "GRAIN PITCH", "GRAIN MOVE", "GRAIN BODY", "GRAIN CHAOS", "OSC 1", "OSC FM", "OSC 2", "FM", "SUB / NOISE", "UNISON", "PITCH ENV" },
            { "FILTER", "FILTER PLUS" }, { "DRIVE", "CHARACTER", "OUTPUT", "FATTEN" }, { "AMP" } };
        for (int eng = 0; eng <= 3; ++eng)
        {
            const juce::String E = "engine " + juce::String (eng);
            p.setBounds (0, 0, 1300, 900);
            p.testSetEngine (eng); p.testPickPage (0);
            p.setBounds (0, 0, 1300, 901); p.setBounds (0, 0, 1300, 900);
            auto key = [] (juce::Rectangle<int> r) { return (juce::int64) r.getY() * 100000 + r.getX(); };
            juce::int64 before = -1, first = (std::numeric_limits<juce::int64>::max) (); int found = 0;
            for (size_t stage = 0; stage < chain.size(); ++stage)
            {
                juce::int64 lo = (std::numeric_limits<juce::int64>::max) (), hi = -1;
                for (const char* n : chain[stage])
                {
                    const auto r = p.testGroupDesign (n);
                    if (r.isEmpty()) continue;
                    ++found; lo = juce::jmin (lo, key (r)); hi = juce::jmax (hi, key (r));
                }
                if (hi < 0) { bad.add (E + ": stage " + juce::String ((int) stage + 1) + " is empty"); continue; }
                if (lo <= before) bad.add (E + ": stage " + juce::String ((int) stage + 1) + " does not come after the one before it");
                before = hi; first = juce::jmin (first, lo);
            }
            if (found != p.testShownGroups() - 1) bad.add (E + ": " + juce::String (found) + " groups in the four stages of " + juce::String (p.testShownGroups() - 1) + " on the page");
            if (eng > 0 && key (p.testGroupDesign (lead[eng])) != first) bad.add (E + ": " + juce::String (lead[eng]) + " does not open the page");
            p.setMaxHeight (0); p.setBounds (0, 0, 1300, p.requiredHeight (1300));
            int dw = 0, dh = 0, outside = 0; float sc = 0; p.testClassicRows (&dw, &dh, &sc, &outside);
            if (outside > 0) bad.add (E + ": " + juce::String (outside) + " things outside the window");
            if (p.testOverlaps() > 0) bad.add (E + ": " + juce::String (p.testOverlaps()) + " controls overlap");
        }
        // the analog page: source left of the filter, the filter left of drive / output, the amplifier under that, the modulators under all of them
        {
            p.testSetEngine (4); p.testPickPage (0); p.setMaxHeight (0); p.setBounds (0, 0, 1500, p.requiredHeight (1500));
            const juce::String saved = Config::get().synthLayout; Config::get().synthLayout = {};
            auto d = [&p] (const char* n) { return p.testDesignOf (n); };
            const std::vector<const char*> source { "OSC 1", "OSC 2", "SYNC / FM", "SUB / NOISE", "UNISON", "CHARACTER", "MIXER" }, filter { "FILTER / ENVELOPE", "FILTER RESPONSE", "FILTER 2" }, mods { "PITCH ENVELOPE", "LFO 1", "LFO 2" };
            std::vector<const char*> all = source; all.insert (all.end(), filter.begin(), filter.end()); all.insert (all.end(), mods.begin(), mods.end()); all.push_back ("OUTPUT"); all.push_back ("AMP ENVELOPE");
            for (size_t a = 0; a < all.size(); ++a)
            {
                const auto r = d (all[a]);
                if (r.isEmpty() || r.getX() < 0.0f || r.getY() < 0.0f || r.getRight() > p.testVaDesign().x + 0.5f || r.getBottom() > p.testVaDesign().y + 0.5f) bad.add ("analog page: " + juce::String (all[a]) + " is missing or outside the page");
                for (size_t b = a + 1; b < all.size(); ++b) if (r.intersects (d (all[b]))) bad.add ("analog page: " + juce::String (all[a]) + " overlaps " + all[b]);
            }
            for (const char* a : source) for (const char* b : filter) if (d (a).getRight() > d (b).getX()) bad.add ("analog page: " + juce::String (a) + " is not left of " + b);
            for (const char* a : filter) if (d (a).getRight() > d ("OUTPUT").getX()) bad.add ("analog page: " + juce::String (a) + " is not left of the drive");
            if (d ("OUTPUT").getBottom() > d ("AMP ENVELOPE").getY()) bad.add ("analog page: the amplifier is not under drive / output");
            for (const char* m : mods) for (const char* a : { "SYNC / FM", "MIXER", "FILTER 2", "AMP ENVELOPE", "CHARACTER" }) if (d (m).getY() < d (a).getBottom()) bad.add ("analog page: " + juce::String (m) + " is not in the band under " + a);
            if (p.testOverlaps() > 0) bad.add ("analog page: " + juce::String (p.testOverlaps()) + " controls overlap");
            Config::get().synthLayout = saved;
            p.setBounds (0, 0, 1300, 900);
        }
        // the picture: one height for every engine and page, the panel right under it
        {
            auto eh = std::make_unique<Engine> (s);
            auto svp = std::make_unique<SampleView> (s, *eh);
            SampleView& sv = *svp;
            sv.setInstrument (0);
            int seen = -1, n = 0;
            for (int h : { 700, 900, 1100 })
                for (int eng : { 0, 1, 2, 3, 4, 5, 7 })   // (7: the vowel engine)
                    for (int pg = 0; pg < 4; ++pg)
                    {
                        if (eng == 4 && pg == 1) continue;   // (the analog page has no MOD page)
                        { const juce::ScopedLock sl (s.lock); s.instruments[0] = defaultSynth (eng == 5 ? 1 : eng); }   // (6th round: two layers)
                        sv.setInstrument (0);
                        if (eng == 5) sv.testSynth().addLayer (3);
                        sv.setBounds (0, 0, 1300, h + 1); sv.testSynth().testPickPage (pg); sv.setBounds (0, 0, 1300, h + 2); sv.setBounds (0, 0, 1300, h);
                        const int ph = sv.testPictureHeight();
                        ++n;
                        seen = SampleView::synthPicHeight (h);
                        if (ph < SampleView::kSynthPicH || ph > 600 || sv.testPanelTop() != ph) bad.add ("picture " + juce::String (ph) + " px / panel at " + juce::String (sv.testPanelTop()) + " (engine " + juce::String (eng) + ", page " + juce::String (pg) + ", window " + juce::String (h) + " high)");
                    }
            if (n < 40) bad.add ("the picture test did not run on every engine and page");
        }
        log << "synth panels: every SOUND page reads source, filter, shape, amp (WAVETABLE, GRANULAR and ADDITIVE first), the analog page runs source - filter - drive / amp with the modulators under them (inside the page, nothing overlapping), the picture above the panel is " << SampleView::kSynthPicH << " px on every engine, page and window height"
            << (bad.isEmpty() ? "" : "  FAIL: " + bad.joinIntoString (" | ")) << "\n";
    }

    // ---- the screens above the synth page (0.3.163): what the engine tells them, that their pictures move with a note, dragging on them (one undo step) and their colours
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        s.initEmpty();
        auto eh = std::make_unique<Engine> (s);
        Engine& e = *eh;
        e.prepareToPlay (512, 44100.0);
        juce::AudioBuffer<float> buf (2, 512);
        auto play = [&] (int blocks) { for (int i = 0; i < blocks; ++i) e.getNextAudioBlock ({ &buf, 0, 512 }); };
        juce::StringArray bad;
        auto setup = [&] (int eng)
        {
            const juce::ScopedLock sl (s.lock);
            auto& in = s.instruments[0];
            auto shape = [] (Instrument& x)
            {
                x.attack = 0.05f; x.decay = 0.2f; x.sustain = 0.6f; x.release = 0.4f;
                x.filtType = Instrument::LowPass; x.cutoff = 900.0f; x.reso = 0.4f; x.fltEnv = 0.4f; x.fltDecay = 1.5f; x.lfoRate = 3.0f; x.lfoDepth = 0.4f; x.wtPos = 0.35f;
            };
            const int model = eng == 5 ? 1 : eng;
            in = defaultSynth (model); in.type = Instrument::Synth; in.engine = model;
            shape (in);
            if (eng == 5)   // two layers: a wavetable and a granular one
            {
                Instrument second = defaultSynth (2); second.grSource = 1; shape (second);
                layers::add (in, second);
                for (int k = 0; k < 2; ++k) in.lyLevel[k] = 0.8f;
            }
        };
        // the engine: voices, their ages and levels, where the filter is, the sound; and nothing when nobody watches
        for (int eng : { 0, 1, 2, 3, 4, 5, 7 })   // (7: the vowel engine)
        {
            setup (eng);
            e.synthWatch.store (0);
            e.previewNote (0, 0, 60); e.previewNote (0, 0, 67);
            play (4);
            Engine::SynthSnap a, b;
            const bool ra = e.readSynth (a);
            play (20);
            const bool rb = e.readSynth (b);
            std::array<float, 2048> w {}; e.copySynthScope (w.data(), (int) w.size());
            float pk = 0.0f; for (float v : w) pk = juce::jmax (pk, std::abs (v));
            const juce::String who = "engine " + juce::String (eng) + ": ";
            const int want = eng == 5 ? 4 : 2;   // (the Layers engine: a voice for every layer that is on)
            if (! ra || ! rb || b.voices != want) bad.add (who + juce::String (b.voices) + " voices watched instead of " + juce::String (want));
            else
            {
                if (! (b.age[0] > a.age[0] + 0.15f) || b.rel[0] >= 0.0f) bad.add (who + "the age of a held note does not run (" + juce::String (a.age[0]) + " > " + juce::String (b.age[0]) + ")");
                if (! (b.level[0] > 0.2f && b.level[0] <= 1.01f)) bad.add (who + "level " + juce::String (b.level[0]));
                if (eng != 5 && ! (b.cutoff > 950.0f)) bad.add (who + "the filter envelope does not show: cutoff " + juce::String (b.cutoff));
                if (eng == 1 && ! (b.wtPos >= 0.0f)) bad.add (who + "no wavetable position");
                if (eng == 5 && ! (b.layer[0] > 0.1f && b.layer[1] > 0.1f && b.layer[2] == 0.0f)) bad.add (who + "layer levels " + juce::String (b.layer[0]) + " / " + juce::String (b.layer[1]) + " / " + juce::String (b.layer[2]));
            }
            if (! (pk > 0.01f)) bad.add (who + "no sound in the scope");
            e.previewOff (0, 60); e.previewOff (0, 67);
            play (3);
            Engine::SynthSnap c; e.readSynth (c);
            if (c.voices > 0 && ! (c.rel[0] >= 0.0f)) bad.add (who + "a released note still counts as held");
            play (400);
            e.readSynth (c);
            if (c.voices != 0) bad.add (who + juce::String (c.voices) + " voices after the notes ended");
        }
        {
            setup (0);
            e.synthWatch.store (-1);
            const unsigned before = e.synthScopeCount();
            e.previewNote (0, 0, 60); play (8);
            Engine::SynthSnap c; e.readSynth (c);
            if (e.synthScopeCount() != before || c.voices != 0) bad.add ("the engine records although nothing watches");
            e.previewOff (0, 60); play (200);
        }
        // the screens: live pictures per engine, and what painting one costs
        juce::String cost;
        {
            auto wdp = std::make_unique<WaveDisplay> (s); WaveDisplay& wd = *wdp;
            wd.engine = &e; wd.instrument = 0; wd.setSize (1180, 280);
            for (int eng : { 0, 1, 2, 3, 4, 5, 7 })   // (7: the vowel engine)
            {
                setup (eng);
                const juce::String who = "screens of engine " + juce::String (eng) + ": ";
                wd.pollNow();
                const auto idle = wd.createComponentSnapshot (wd.getLocalBounds());
                e.previewNote (0, 0, 60); play (24);
                wd.pollNow(); wd.pollNow();
                const auto lit = wd.createComponentSnapshot (wd.getLocalBounds());
                int diff = 0;
                for (int y = 0; y < lit.getHeight(); y += 3) for (int x = 0; x < lit.getWidth(); x += 3) if (lit.getPixelAt (x, y) != idle.getPixelAt (x, y)) ++diff;
                if (diff < 150) bad.add (who + "a note changes only " + juce::String (diff) + " sample points of the picture");
                if (eng != 5 && (wd.testSnap().voices != 1 || ! (wd.testScopePeak() > 0.01f))) bad.add (who + "no live data");
                const double t0 = juce::Time::getMillisecondCounterHiRes();
                for (int i = 0; i < 10; ++i) wd.createComponentSnapshot (wd.getLocalBounds());
                const double each = (juce::Time::getMillisecondCounterHiRes() - t0) / 10.0;
                cost << (eng == 0 ? "" : ", ") << juce::String (each, 1);
                if (each > 80.0) bad.add (who + "painting takes " + juce::String (each, 1) + " ms");
                e.previewOff (0, 60); play (400); wd.pollNow();
            }
            // places: every panel inside the picture and apart from the others, at every size the page can give it
            for (int w : { 520, 760, 900, 1180, 1900 })
                for (int h : { 140, 200, 280, 600 })
                {
                    const auto t = synscr::tilesFor ((float) w, (float) h);
                    std::vector<juce::Rectangle<float>> rs;
                    for (auto r : { t.src, t.flt, t.amp, t.mod, t.out }) if (! r.isEmpty()) rs.push_back (r);
                    if (t.src.isEmpty() || t.amp.isEmpty()) bad.add ("no source or envelope panel at " + juce::String (w) + " x " + juce::String (h));
                    for (size_t i = 0; i < rs.size(); ++i)
                    {
                        if (rs[i].getX() < -0.5f || rs[i].getY() < -0.5f || rs[i].getRight() > w + 1.5f || rs[i].getBottom() > h + 1.5f) bad.add ("a panel outside the picture at " + juce::String (w) + " x " + juce::String (h));
                        for (size_t k = i + 1; k < rs.size(); ++k) if (rs[i].reduced (0.5f).intersects (rs[k].reduced (0.5f))) bad.add ("two panels overlap at " + juce::String (w) + " x " + juce::String (h));
                    }
                }
        }
        // dragging on the screens (through the whole page, so that Undo is the page's own)
        {
            auto svp = std::make_unique<SampleView> (s, e); SampleView& sv = *svp;
            setup (0);
            sv.setInstrument (0); sv.setBounds (0, 0, 1180, 640);
            WaveDisplay& wd = sv.testWave();
            auto event = [&wd] (juce::Point<float> at, juce::Point<float> down, int clicks)
            { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &wd, &wd, juce::Time::getCurrentTime(), down, juce::Time::getCurrentTime(), clicks, at != down); };
            auto drag = [&] (juce::Point<float> from, juce::Point<float> to) { wd.mouseDown (event (from, from, 1)); wd.mouseDrag (event ((from + to) * 0.5f, from, 1)); wd.mouseDrag (event (to, from, 1)); wd.mouseUp (event (to, from, 1)); };
            auto wheel = [&] (juce::Point<float> at, float dy) { juce::MouseWheelDetails d; d.deltaX = 0.0f; d.deltaY = dy; d.isReversed = false; d.isSmooth = false; d.isInertial = false; wd.mouseWheelMove (event (at, at, 0), d); };
            auto in = [&s] () -> Instrument& { return s.instruments[0]; };
            auto flt = synscr::screenOf (wd.testTiles().flt);
            // filter: across = cutoff, up = resonance; one drag is one undo step
            const auto h0 = synscr::filterHandle (flt, in());
            const auto to = juce::Point<float> (synscr::filterX (flt, 3000.0), h0.y - 20.0f);
            drag (h0, to);
            if (std::abs (in().cutoff - 3000.0f) > 40.0f || ! (in().reso > 0.45f)) bad.add ("filter drag: cutoff " + juce::String (in().cutoff) + ", reso " + juce::String (in().reso));
            if (! sv.testSynth().canUndo()) bad.add ("a drag on the filter screen made no undo step");
            sv.testSynth().undo();
            if (std::abs (in().cutoff - 900.0f) > 0.5f || std::abs (in().reso - 0.4f) > 0.001f) bad.add ("undo after a filter drag: cutoff " + juce::String (in().cutoff) + ", reso " + juce::String (in().reso));
            if (sv.testSynth().canUndo()) bad.add ("one drag made more than one undo step");
            sv.testSynth().redo();
            if (std::abs (in().cutoff - 3000.0f) > 40.0f) bad.add ("redo after a filter drag");
            sv.testSynth().undo();
            // the wheel: two turns shortly after each other are one step
            wheel (flt.getCentre(), 0.2f); wheel (flt.getCentre(), 0.2f);
            if (std::abs (in().fltEnv - 0.48f) > 0.001f) bad.add ("wheel on the filter: envelope " + juce::String (in().fltEnv));
            sv.testSynth().undo();
            if (std::abs (in().fltEnv - 0.4f) > 0.001f || sv.testSynth().canUndo()) bad.add ("two turns of the wheel are not one undo step");
            // double-click: default
            wd.mouseDown (event (flt.getCentre(), flt.getCentre(), 2)); wd.mouseDoubleClick (event (flt.getCentre(), flt.getCentre(), 2)); wd.mouseUp (event (flt.getCentre(), flt.getCentre(), 2));
            if (std::abs (in().cutoff - Instrument().cutoff) > 0.5f) bad.add ("double-click on the filter: cutoff " + juce::String (in().cutoff));
            // a switched-off filter stays off and nothing changes
            setup (0); { const juce::ScopedLock sl (s.lock); in().filtType = Instrument::FilterOff; } sv.setInstrument (0);
            flt = synscr::screenOf (wd.testTiles().flt);
            drag (flt.getCentre(), flt.getCentre() + juce::Point<float> (60.0f, -10.0f));
            if (in().filtType != Instrument::FilterOff || std::abs (in().cutoff - 900.0f) > 0.5f) bad.add ("a drag on a switched-off filter changed it");
            // LFO: right = faster, up = deeper
            setup (0); sv.setInstrument (0);
            auto mod = synscr::screenOf (wd.testTiles().mod);
            drag (mod.getCentre(), { mod.getRight() - mod.getWidth() * 0.2f, mod.getY() + mod.getHeight() * 0.2f });
            if (! (in().lfoRate > 3.5f && in().lfoDepth > 0.6f)) bad.add ("motion drag: rate " + juce::String (in().lfoRate) + ", depth " + juce::String (in().lfoDepth));
            // the sources: classic = the mix of oscillator 2, wavetable and granular = position, additive = draw the spectrum
            for (int eng : { 0, 4, 1, 2, 3 })
            {
                setup (eng);
                if (eng == 3) { const juce::ScopedLock sl (s.lock); in().adShape = Instrument::kAdDrawn; }
                sv.setInstrument (0);
                auto src = synscr::screenOf (wd.testTiles().src);
                const juce::String before = juce::JSON::toString (Song::instrumentToVar (in(), false), true);
                const juce::Point<float> from (src.getX() + src.getWidth() * 0.3f, src.getBottom() - src.getHeight() * 0.3f), end (src.getX() + src.getWidth() * 0.8f, src.getY() + src.getHeight() * 0.25f);
                const float mix = in().mix2;
                drag (from, end);
                if (juce::JSON::toString (Song::instrumentToVar (in(), false), true) == before) bad.add ("a drag on the source screen of engine " + juce::String (eng) + " changes nothing");
                if ((eng == 0 || eng == 4) && ! (in().mix2 > mix + 0.2f)) bad.add ("source drag, mix of oscillator 2: " + juce::String (mix) + " > " + juce::String (in().mix2));
                if (eng == 1 && std::abs (in().wtPos - 0.8f) > 0.02f) bad.add ("source drag, wavetable position " + juce::String (in().wtPos));
                if (eng == 2 && std::abs (in().grPos - 0.8f) > 0.02f) bad.add ("source drag, grain position " + juce::String (in().grPos));
                sv.testSynth().undo();
                if (eng != 3 && juce::JSON::toString (Song::instrumentToVar (in(), false), true) != before) bad.add ("undo of a source drag, engine " + juce::String (eng));
            }
            // the envelope points live in their own panel
            setup (0); sv.setInstrument (0);
            {
                const auto amp = synscr::screenOf (wd.testTiles().amp);
                for (int i = 0; i < 3; ++i) if (! amp.expanded (4.0f).contains (wd.testEnvHandle (i))) bad.add ("envelope point " + juce::String (i) + " outside its panel");
                const auto p1 = wd.testEnvHandle (1);
                const float sus = in().sustain;
                drag (p1, p1 + juce::Point<float> (30.0f, 14.0f));
                if (! (in().decay > 0.21f && in().sustain < sus - 0.03f)) bad.add ("envelope drag: decay " + juce::String (in().decay) + ", sustain " + juce::String (in().sustain));
                sv.testSynth().undo();
                if (std::abs (in().decay - 0.2f) > 0.001f || std::abs (in().sustain - sus) > 0.001f) bad.add ("undo of an envelope drag");
            }
            // the page keeps its colours under every theme
            setup (0); sv.setInstrument (0);
            const juce::String was = Config::get().scheme;
            auto shoot = [&] (const juce::String& scheme) { Config::get().scheme = scheme; sv.sendLookAndFeelChange(); sv.resized(); return sv.createComponentSnapshot (sv.getLocalBounds()); };
            const auto one = shoot ("Prism"), two = shoot ("Porcelain");
            Config::get().scheme = was; sv.sendLookAndFeelChange();
            int other = 0;
            for (int y = 0; y < one.getHeight() - 24; y += 2) for (int x = 0; x < one.getWidth(); x += 2) if (one.getPixelAt (x, y) != two.getPixelAt (x, y)) ++other;
            if (other > 400) bad.add ("the synth page changes with the theme (" + juce::String (other) + " sample points)");
        }
        e.synthWatch.store (-1);
        log << "synth screens: live voices / filter / layers / scope from the engine on all 6 engines, pictures that move with a note (paint " << cost << " ms per engine), panels inside and apart at 20 sizes, drags and wheel on source, filter, envelope and LFO as one undo step each, the same colours under another theme"
            << (bad.isEmpty() ? "" : "  FAIL: " + bad.joinIntoString (" | ")) << "\n";
    }

    // ---- the "Prism" theme: the look of the effect panels and synth pages for the whole program (0.3.165)
    {
        juce::StringArray bad;
        const juce::String was = Config::get().scheme;
        const bool wasDark = uiDark;
        Config::get().scheme = "Prism";
        const auto th = Config::get().theme();
        if (! themeNames().contains ("Prism") || ! th.studio) bad.add ("the theme is not there");
        for (const auto& n : themeNames()) if (n != "Prism" && themeByName (n).studio) bad.add (n + " wears the studio look too");
        auto off = [] (juce::Colour a, juce::uint32 b) { const juce::Colour c (b); return std::abs (a.getRed() - c.getRed()) + std::abs (a.getGreen() - c.getGreen()) + std::abs (a.getBlue() - c.getBlue()); };
        if (off (studioFrom (th), 0xff62d6ff) > 24 || off (studioTo (th), 0xffb583ff) > 24) bad.add ("the run of the accent is not sky blue to violet: " + studioFrom (th).toDisplayString (false) + " " + studioTo (th).toDisplayString (false));
        // lettering that can be read
        auto apart = [] (juce::Colour a, juce::Colour b) { return std::abs (a.getPerceivedBrightness() - b.getPerceivedBrightness()); };
        if (apart (th.text, th.card) < 0.5f || apart (th.text, th.patBg) < 0.5f || apart (th.textDim, th.card) < 0.25f) bad.add ("text on the panels is hard to read");
        for (auto c : { studioFrom (th), th.accent, studioTo (th) }) if (apart (th.accentText, c) < 0.35f) bad.add ("text on a lit button is hard to read");
        for (int type = 1; type <= 14; ++type) { const auto h = fxui::accentOf (type); for (auto c : { h.a, h.b, h.c }) if (apart (th.accentText, c) < 0.35f) bad.add ("the name in a mixer slot of effect " + juce::String (type) + " is hard to read"); }
        // a filled slot of the mixer wears the colours of its effect, a switched-off and an empty one stay dark
        {
            ModernLookAndFeel look; look.apply (th);
            auto sp = std::make_unique<Song>(); Song& s = *sp;
            s.initEmpty();
            resetSlot (s.tracks[0].fx[0], 5); resetSlot (s.tracks[0].fx[1], 1); s.tracks[0].fx[1].bypass = true;
            FxRack rack (s, 0, [] (int, int) {}, [] (int, int, PluginAction) {});
            rack.setLookAndFeel (&look); rack.setBounds (0, 0, 140, kNumFxSlots * 20); rack.sendLookAndFeelChange();
            const auto img = rack.createComponentSnapshot (rack.getLocalBounds());
            const auto left = img.getPixelAt (5, 10), right = img.getPixelAt (134, 10);
            const auto hue = fxui::accentOf (5);
            if (off (left, hue.a.getARGB()) > 90 || off (right, hue.c.getARGB()) > 90) bad.add ("a slot does not wear its effect's colours: " + left.toDisplayString (false) + " " + right.toDisplayString (false));
            if (img.getPixelAt (5, 30).getPerceivedBrightness() > 0.35f || img.getPixelAt (5, 50).getPerceivedBrightness() > 0.35f) bad.add ("a switched-off or empty slot is lit");
            rack.setLookAndFeel (nullptr);
        }
        Config::get().scheme = was; uiDark = wasDark;
        log << "Prism theme: listed, only it wears the studio look, accent from sky blue to violet, readable text, mixer slots in their effect's colours"
            << (bad.isEmpty() ? "" : "  FAIL: " + bad.joinIntoString (" | ")) << "\n";
    }

    // ---- the bends of the amplifier envelope and the lower filter picture (0.3.164)
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        s.initEmpty();
        auto eh = std::make_unique<Engine> (s);
        Engine& e = *eh;
        e.prepareToPlay (512, 44100.0);
        e.synthWatch.store (0);
        juce::AudioBuffer<float> buf (2, 512);
        juce::StringArray bad;
        auto setup = [&] (int eng, float ca, float cd, float cr)
        {
            const juce::ScopedLock sl (s.lock);
            auto& in = s.instruments[0];
            in = eng == 4 ? vaInit() : defaultSynth (eng);
            in.type = Instrument::Synth; in.engine = eng; in.wave = Instrument::Sine; in.mix2 = 0.0f; in.subLevel = 0.0f; in.uniVoices = 1; in.gain = 0.4f;
            if (eng == 4) { in.vaFilt = 6; in.lvl1 = 1.0f; in.vaDrift = 0.0f; in.vaTol = 0.0f; in.drive = 0.0f; in.vaChorus = 0.0f; } else in.filtType = Instrument::FilterOff;
            in.attack = 0.2f; in.decay = 0.2f; in.sustain = 0.35f; in.release = 0.3f; in.envCurveA = ca; in.envCurveD = cd; in.envCurveR = cr;
        };
        // one note, let go after offAt seconds: the left channel
        auto render = [&] (double offAt)
        {
            std::vector<float> out;
            e.previewNote (0, 0, 57);
            bool off = false;
            for (int b = 0; b < 190; ++b)
            {
                if (! off && b * 512 >= offAt * 44100.0) { e.previewOff (0, 57); off = true; }
                e.getNextAudioBlock ({ &buf, 0, 512 });
                for (int i = 0; i < 512; ++i) out.push_back (buf.getSample (0, i));
            }
            return out;
        };
        auto peak = [] (const std::vector<float>& x, double from, double to)
        { float p = 0.0f; for (size_t i = (size_t) (from * 44100.0); i < (size_t) (to * 44100.0) && i < x.size(); ++i) p = juce::jmax (p, std::abs (x[i])); return p; };
        auto step = [] (const std::vector<float>& x) { float p = 0.0f; for (size_t i = 1; i < x.size(); ++i) p = juce::jmax (p, std::abs (x[i] - x[i - 1])); return p; };
        juce::String told;
        for (int eng : { 0, 4 })
        {
            const juce::String who = eng == 4 ? "VA: " : "classic: ";
            float at[3][3] {};
            float straightStep = 0.0f;
            for (int k = 0; k < 3; ++k)
            {
                const float c = k == 0 ? -1.0f : k == 1 ? 0.0f : 1.0f;
                setup (eng, c, 0.0f, 0.0f); at[0][k] = peak (render (1.0), 0.035, 0.060);
                setup (eng, 0.0f, c, 0.0f); at[1][k] = peak (render (1.0), 0.225, 0.250);
                setup (eng, 0.0f, 0.0f, c); at[2][k] = peak (render (1.0), 1.040, 1.065);
            }
            for (int seg = 0; seg < 3; ++seg)
                if (! (at[seg][0] < at[seg][1] * 0.85f && at[seg][1] < at[seg][2] * 0.96f))
                    bad.add (who + "bend of segment " + juce::String (seg) + ": " + juce::String (at[seg][0], 4) + " / " + juce::String (at[seg][1], 4) + " / " + juce::String (at[seg][2], 4));
            told << who << "25 % into the attack " << juce::String (at[0][0], 3) << " / " << juce::String (at[0][1], 3) << " / " << juce::String (at[0][2], 3) << " (sag / straight / bulge); ";
            // no clicks: no step from one sample to the next bigger than the straight envelope's (with a little room), and every voice ends
            setup (eng, 0.0f, 0.0f, 0.0f); straightStep = step (render (1.0));
            for (auto c : { std::array<float, 4> { 1.0f, 1.0f, 1.0f, 1.0f }, std::array<float, 4> { -1.0f, -1.0f, -1.0f, 1.0f }, std::array<float, 4> { 1.0f, -1.0f, 1.0f, 0.07f }, std::array<float, 4> { -1.0f, 1.0f, -1.0f, 0.26f } })
            {
                setup (eng, c[0], c[1], c[2]);
                const auto x = render (c[3]);   // (also let go in the middle of the attack and of the decay)
                if (step (x) > straightStep * 1.35f + 0.004f) bad.add (who + "a step of " + juce::String (step (x), 4) + " with bends " + juce::String (c[0]) + " " + juce::String (c[1]) + " " + juce::String (c[2]) + " (straight " + juce::String (straightStep, 4) + ")");
                for (int i = 0; i < 120; ++i) e.getNextAudioBlock ({ &buf, 0, 512 });
                Engine::SynthSnap snap; e.readSynth (snap);
                if (snap.voices != 0 || buf.getMagnitude (0, 512) > 1.0e-3f) bad.add (who + "a bent voice does not end");
            }
        }
        {   // saved with the song; a song without bends writes none; the analog presets and INIT make the slopes straight
            Instrument in = defaultSynth (0);
            const auto plain = Song::instrumentToVar (in, false);
            if (plain.hasProperty ("ca") || plain.hasProperty ("cd") || plain.hasProperty ("cr")) bad.add ("straight slopes are written to the song");
            in.envCurveA = 0.5f; in.envCurveD = -0.25f; in.envCurveR = 1.0f;
            const Instrument back = Song::instrumentFromVar (Song::instrumentToVar (in, false));
            if (back.envCurveA != 0.5f || back.envCurveD != -0.25f || back.envCurveR != 1.0f) bad.add ("the bends are not saved");
            vaApplyPreset (in, 3);
            if (in.envCurveA != 0.0f || in.envCurveD != 0.0f || in.envCurveR != 0.0f) bad.add ("an analog preset keeps old bends");
        }
        // the filter picture: 0 dB low in the picture, the resonance moves the point over most of its height, and the curve goes through the point
        double travel = 1.0;
        for (int kind = 0; kind < 5; ++kind)
        {
            Instrument in = kind >= 3 ? vaInit() : defaultSynth (0);
            if (kind >= 3) in.vaFilt = kind == 3 ? 0 : 2; else { in.filtType = kind == 2 ? Instrument::HighPass : Instrument::LowPass; in.fltSlope = kind == 1 ? 1 : 0; }
            in.cutoff = 1500.0f;
            const juce::Rectangle<float> r (0.0f, 0.0f, 600.0f, 200.0f);
            for (float res : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
            {
                in.reso = res;
                const double at = synscr::filterDb (in, in.cutoff), want = synscr::resoDb (in, res);
                if (std::abs (at - want) > 2.0) bad.add ("filter picture " + juce::String (kind) + " at reso " + juce::String (res) + ": the curve stands at " + juce::String (at, 1) + " dB, the point at " + juce::String (want, 1));
            }
            in.reso = 0.0f; const float low = synscr::filterHandle (r, in).y; in.reso = 1.0f; const float high = synscr::filterHandle (r, in).y;
            travel = juce::jmin (travel, (double) (low - high) / r.getHeight());
            if (high < r.getY() + 6.0f || low > r.getBottom() - 6.0f) bad.add ("filter picture " + juce::String (kind) + ": the point leaves the picture");
        }
        const double zeroAt = (synscr::filterY ({ 0.0f, 0.0f, 100.0f, 100.0f }, 0.0)) / 100.0;
        if (travel < 0.6 || zeroAt < 0.6) bad.add ("filter picture: the resonance moves over " + juce::String (travel, 2) + " of the height, 0 dB stands at " + juce::String (zeroAt, 2));
        // the mouse
        {
            auto svp = std::make_unique<SampleView> (s, e); SampleView& sv = *svp;
            setup (3, 0.0f, 0.0f, 0.0f);
            { const juce::ScopedLock sl (s.lock); auto& in = s.instruments[0]; in.attack = 0.112f; in.decay = 0.001f; in.sustain = 1.0f; in.release = 0.305f; in.filtType = Instrument::LowPass; in.cutoff = 2150.0f; in.reso = 0.3f; }
            sv.setInstrument (0); sv.setBounds (0, 0, 1180, 640);
            WaveDisplay& wd = sv.testWave();
            auto event = [&wd] (juce::Point<float> at, juce::Point<float> down, int clicks)
            { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &wd, &wd, juce::Time::getCurrentTime(), down, juce::Time::getCurrentTime(), clicks, at != down); };
            auto drag = [&] (juce::Point<float> from, juce::Point<float> by) { wd.mouseDown (event (from, from, 1)); wd.mouseDrag (event (from + by * 0.5f, from, 1)); wd.mouseDrag (event (from + by, from, 1)); wd.mouseUp (event (from + by, from, 1)); };
            auto in = [&s] () -> Instrument& { return s.instruments[0]; };
            auto& page = sv.testSynth();
            // the case of the report: decay almost nothing and sustain full; the corner can still be taken and pulled down
            if (wd.testEnvHandle (0).getDistanceFrom (wd.testEnvHandle (1)) < 11.0f) bad.add ("the attack and decay points lie on each other");
            drag (wd.testEnvHandle (1), { 0.0f, 30.0f });
            if (! (in().sustain < 0.85f) || std::abs (in().attack - 0.112f) > 0.001f || std::abs (in().decay - 0.001f) > 0.001f) bad.add ("pulling the decay corner down: sustain " + juce::String (in().sustain) + ", attack " + juce::String (in().attack) + ", decay " + juce::String (in().decay));
            page.undo();
            if (in().sustain != 1.0f) bad.add ("undo of the sustain");
            // the points follow the mouse
            for (int h : { 0, 1, 3 })
            {
                const auto p0 = wd.testEnvHandle (h);
                wd.mouseDown (event (p0, p0, 1)); wd.mouseDrag (event (p0 + juce::Point<float> (24.0f, 0.0f), p0, 1));
                const float moved = wd.testEnvHandle (h).x - p0.x;
                wd.mouseUp (event (p0 + juce::Point<float> (24.0f, 0.0f), p0, 1));
                if (std::abs (moved - 24.0f) > 3.0f) bad.add ("envelope point " + juce::String (h) + " moved " + juce::String (moved) + " px for a drag of 24");
                page.undo();
            }
            // the flat line is the sustain
            drag ((wd.testEnvHandle (1) + wd.testEnvHandle (2)) * 0.5f, { 0.0f, 25.0f });
            if (! (in().sustain < 0.9f)) bad.add ("dragging the held part: sustain " + juce::String (in().sustain));
            page.undo();
            // the diamond bends its slope, double-click makes it straight again, the line itself can be taken too
            const auto d = wd.testEnvHandle (4);
            drag (d, { 0.0f, -22.0f });
            const float bent = in().envCurveA;
            if (! (bent > 0.2f) || std::abs (in().attack - 0.112f) > 0.001f) bad.add ("attack bend " + juce::String (bent));
            if (! (wd.testEnvHandle (4).y < d.y - 8.0f)) bad.add ("the diamond does not follow its slope");
            page.undo(); if (in().envCurveA != 0.0f) bad.add ("undo of a bend");
            page.redo(); if (in().envCurveA != bent) bad.add ("redo of a bend");
            const auto d2 = wd.testEnvHandle (4);
            wd.mouseDown (event (d2, d2, 2)); wd.mouseDoubleClick (event (d2, d2, 2)); wd.mouseUp (event (d2, d2, 2));
            if (in().envCurveA != 0.0f) bad.add ("double-click on a bend");
            const auto r0 = wd.testEnvHandle (2), r1 = wd.testEnvHandle (3);
            drag (r0 + (r1 - r0) * 0.75f, { 0.0f, 20.0f });
            if (! (in().envCurveR < -0.1f)) bad.add ("dragging the release line: bend " + juce::String (in().envCurveR));
            page.undo();
            // the filter point stays under the mouse
            const auto flt = synscr::screenOf (wd.testTiles().flt);
            const auto f0 = synscr::filterHandle (flt, in());
            drag (f0, { 0.0f, -40.0f });
            const auto f1 = synscr::filterHandle (flt, in());
            if (std::abs ((f0.y - f1.y) - 40.0f) > 3.0f || std::abs (f1.x - f0.x) > 2.0f) bad.add ("the filter point moved " + juce::String (f0.y - f1.y) + " px up for a drag of 40");
            page.undo();
        }
        e.synthWatch.store (-1);
        log << "envelope bends and filter picture: " << told << "bent notes without clicks that end, saved with the song, points that follow the mouse, sustain from the corner or the flat line, bends by diamond or line with undo and double-click; the resonance moves over " << juce::String (travel * 100.0, 0) << " % of the filter picture with 0 dB at " << juce::String (zeroAt * 100.0, 0) << " % from the top"
            << (bad.isEmpty() ? "" : "  FAIL: " + bad.joinIntoString (" | ")) << "\n";
    }

    // ---- every tab remembers its sound (0.3.127): going to another tab and back loses nothing; saved with the song; presets and the sound itself are not touched by it
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        s.initEmpty();
        auto pnl = std::make_unique<SynthPanel> (s);
        SynthPanel& p = *pnl;
        p.setBounds (0, 0, 1300, 900);
        p.setInstrument (0);
        juce::StringArray bad;
        auto json = [] (const Instrument& i) { return juce::JSON::toString (Song::instrumentToVar (i, false), true); };
        auto noStash = [] (Instrument i) { i.engStash = {}; return i; };
        auto plainJson = [&] (int e) { return json (noStash (s.instruments[e])); };
        const juce::String plainDefaultJson = json (s.instruments[0]);
        if (plainDefaultJson.contains ("\"stash\"")) bad.add ("an instrument that never left its tab writes a stash (old songs would change)");
        // wavetable: make a sound; granular: make another; back: the first one is there, exactly
        p.testSetEngine (1);
        { auto& in = s.instruments[0]; in.name = "Mine"; in.wtTable = 5; in.wtPos = 0.7f; in.wtTableB = 3; in.wtMixB = 0.45f; in.wtWarpMode = 2; in.wtWarp = 0.35f; in.cutoff = 3100.0f; in.lfoTarget = Instrument::LfoMixB; in.lfoDepth = 0.6f; p.refresh(); }
        const juce::String wtJson = plainJson (0);
        p.testSetEngine (2);
        { Instrument want = defaultSynth (2); want.name = "Mine"; if (plainJson (0) != json (want)) bad.add ("a tab that was never visited is not the default synth"); }
        { auto& in = s.instruments[0]; in.grSize = 250.0f; in.grPos = 0.3f; in.grDensity = 80.0f; in.cutoff = 900.0f; p.refresh(); }
        const juce::String grJson = plainJson (0);
        p.testSetEngine (3);
        { Instrument want = defaultSynth (3); want.name = "Mine"; if (plainJson (0) != json (want)) bad.add ("the additive tab is not the default synth on its first visit"); }
        s.instruments[0].adPartials = 40; s.instruments[0].adBright = 0.35f; p.refresh();
        const juce::String adJson = plainJson (0);
        p.testSetEngine (1);
        if (plainJson (0) != wtJson) bad.add ("the wavetable tab did not come back with its sound");
        p.testSetEngine (2);
        if (plainJson (0) != grJson) bad.add ("the granular tab did not come back with its sound");
        p.testSetEngine (3);
        if (plainJson (0) != adJson) bad.add ("the additive tab did not come back with its sound");
        p.testSetEngine (4);
        { Instrument want = defaultSynth (4); want.name = "Mine"; if (plainJson (0) != json (want)) bad.add ("the analog tab (the starting tab) did not come back as it was");
          if (s.instruments[0].engStash[4] != nullptr || s.instruments[0].engStash[1] == nullptr || s.instruments[0].engStash[2] == nullptr || s.instruments[0].engStash[3] == nullptr) bad.add ("the remembered tabs are not the other tabs"); }
        // undo and redo go through the tabs without losing any of them
        p.testSetEngine (1);
        p.undo();
        if (s.instruments[0].engine != 4 || s.instruments[0].engStash[1] == nullptr) bad.add ("undo of a tab change lost the remembered tab");
        p.redo();
        if (s.instruments[0].engine != 1 || plainJson (0) != wtJson) bad.add ("redo of a tab change did not bring the remembered sound");
        // the sound is the same with or without the remembered tabs (they are only a memory), and the stash is not part of a preset
        {
            const Instrument withS = s.instruments[0], without = noStash (withS);
            const auto a = vaRenderInst (withS, 60, 0.6, 0.8), b = vaRenderInst (without, 60, 0.6, 0.8);
            if (a != b) bad.add ("the remembered tabs change the sound of the instrument");
            synUserEnsureLoaded();
            const size_t nUser = synUser().size();
            synUserAdd (withS, "stash test preset");
            const bool presetClean = synUser().size() == nUser + 1 && synUser().back().data["stash"].isVoid();
            if (synUser().size() == nUser + 1) synUser().pop_back();
            if (! presetClean) bad.add ("a user preset carries the remembered tabs");
            Instrument pre = defaultSynth (1); pre.name = "Pre";
            Instrument base = withS; synApplyPreset (base, pre);
            if (base.engStash[2] == nullptr || base.engStash[3] == nullptr || base.engStash[4] == nullptr || base.engStash[1] != nullptr || base.name != "Pre") bad.add ("applying a preset lost the remembered tabs");
            p.testInitPreset();   // INIT VOICE on the tab that is shown: the other tabs stay
            if (s.instruments[0].engStash[2] == nullptr || s.instruments[0].engStash[3] == nullptr || s.instruments[0].engStash[4] == nullptr) bad.add ("INIT VOICE lost the remembered tabs");
            p.undo();
        }
        // saved with the song: the instrument comes back with every tab; a second panel switches to a tab and finds its sound
        {
            const Instrument saved = s.instruments[0];
            const auto v = Song::instrumentToVar (saved, false);
            const Instrument back = Song::instrumentFromVar (juce::JSON::parse (juce::JSON::toString (v)));
            if (back.engine != saved.engine) bad.add ("the engine was not saved");
            for (int e = 0; e < 6; ++e)
            {
                if ((back.engStash[(size_t) e] != nullptr) != (saved.engStash[(size_t) e] != nullptr)) { bad.add ("tab " + juce::String (e) + " is not in the saved song as it was"); continue; }
                if (saved.engStash[(size_t) e] != nullptr && json (*back.engStash[(size_t) e]) != json (*saved.engStash[(size_t) e])) bad.add ("tab " + juce::String (e) + " came back from the song with another sound");
            }
            auto sp2 = std::make_unique<Song>(); Song& s2 = *sp2;
            s2.initEmpty(); s2.instruments[0] = back;
            auto pnl2 = std::make_unique<SynthPanel> (s2);
            pnl2->setBounds (0, 0, 1300, 900); pnl2->setInstrument (0);
            pnl2->testSetEngine (2);
            if (s2.instruments[0].grSize != 250.0f || s2.instruments[0].grPos != 0.3f || s2.instruments[0].grDensity != 80.0f) bad.add ("after loading the song the granular tab does not have its sound");
            // a hostile song: a stash inside a stash, an engine out of range, no data
            juce::Array<juce::var> st; { auto* e1 = new juce::DynamicObject(); e1->setProperty ("e", 99); e1->setProperty ("d", v); st.add (juce::var (e1)); auto* e2 = new juce::DynamicObject(); e2->setProperty ("e", 2); st.add (juce::var (e2)); }
            auto vv = Song::instrumentToVar (saved, false); vv.getDynamicObject()->setProperty ("stash", st);
            const Instrument odd = Song::instrumentFromVar (vv);
            for (auto& sn : odd.engStash) if (sn != nullptr && (sn->engStash[1] != nullptr || sn->engStash[2] != nullptr)) bad.add ("a remembered tab holds a remembered tab");
        }
        log << "synth models remember their sound: wavetable, granular, additive and analog each come back as they were left, undo / redo keep them, saved with the song and read back, not part of a preset, no effect on the sound, an instrument that never changed its model writes nothing new"
            << (bad.isEmpty() ? "" : "  FAIL: " + bad.joinIntoString (" | ")) << "\n";
    }

    // ---- the classic synth pages (0.3.122): one fixed arrangement per engine, scaled evenly to the window like the analog page
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        s.initEmpty();
        auto pnl = std::make_unique<SynthPanel> (s);
        SynthPanel& p = *pnl;
        p.setInstrument (0);
        juce::StringArray bad;
        juce::String info;
        int typedTotal = 0;
        for (int pass = 0; pass < 6; ++pass)   // (4 = the analog page, which has the same dials; 5 = a layered synth showing its first layer)
        {
            const int eng = pass < 5 ? pass : 1;
            const juce::String E = pass < 5 ? "engine " + juce::String (eng) : juce::String ("a layered synth");
            p.setBounds (0, 0, 1300, 900);
            if (pass == 5) { { const juce::ScopedLock sl (s.lock); s.instruments[0] = defaultSynth (1); } p.refresh(); p.addLayer (3); p.selectLayer (0); }
            else p.testSetEngine (eng);
            p.setBounds (0, 0, 1300, 901); p.setBounds (0, 0, 1300, 900);   // (the owner of the panel lays it out again after a model change)
            if (s.instruments[0].engine != (pass == 5 ? 5 : eng) || p.modelShown() != eng) bad.add (E + ": not chosen");
            for (int w : { 700, 1300, 1900 })
            {
                p.setMaxHeight (0);
                p.setBounds (0, 0, w, p.requiredHeight (w));
            }
            p.setBounds (0, 0, 1300, p.requiredHeight (1300));
            const int outOfLook = p.testDialsOutOfLook();
            if (outOfLook > 0) bad.add (E + ": " + juce::String (outOfLook) + " dials not in the common look");
            int typed = 0; const int typedBad = p.testTypeValues (typed);
            typedTotal += typed;
            if (typedBad > 0 || typed < 8) bad.add (E + ": " + juce::String (typedBad) + " of " + juce::String (typed) + " typed values did not reach the instrument");
            if (eng == 4) continue;
            p.setBounds (0, 0, 1300, 900);
            p.testSetEngine (eng);   // (a typed value may have moved things: the engine again is a no-op, the page stays)
            std::vector<std::vector<juce::Rectangle<float>>> boxes;
            int lastH = 0, rowsRef = -1, dw = 0, dh = 0;
            for (int w : { 760, 1000, 1300, 1700 })
            {
                p.setMaxHeight (0);
                p.setBounds (0, 0, w, p.requiredHeight (w));
                int outside = 0; float sc = 0.0f;
                const int rows = p.testClassicRows (&dw, &dh, &sc, &outside);
                if (rowsRef < 0) rowsRef = rows;
                if (rows != rowsRef) bad.add (E + ": " + juce::String (rows) + " rows at " + juce::String (w) + " wide, " + juce::String (rowsRef) + " before");
                if (outside > 0) bad.add (E + ": " + juce::String (outside) + " boxes or knobs outside the page at " + juce::String (w) + " wide");
                if (sc < 0.3f || sc > 1.5f) bad.add (E + ": scale " + juce::String (sc, 2) + " at " + juce::String (w) + " wide");
                if (p.requiredHeight (w) < lastH) bad.add (E + ": a wider page is lower");
                lastH = p.requiredHeight (w);
                boxes.push_back (p.testClassicBoxes());
            }
            for (size_t k = 1; k < boxes.size(); ++k)
            {
                if (boxes[k].size() != boxes[0].size()) { bad.add (E + ": the number of groups changes with the width"); continue; }
                for (size_t i = 0; i < boxes[k].size(); ++i)
                    if (std::abs (boxes[k][i].getX() - boxes[0][i].getX()) > 3.0f || std::abs (boxes[k][i].getY() - boxes[0][i].getY()) > 3.0f || std::abs (boxes[k][i].getWidth() - boxes[0][i].getWidth()) > 3.0f)
                        { bad.add (E + ": group " + juce::String ((int) i) + " is placed differently at another width"); break; }
            }
            // the height it may take: the page shrinks to fit it, down to a readable size
            p.setMaxHeight (330);
            const int hLim = p.requiredHeight (1300);
            p.setMaxHeight (0);
            const int hFree = p.requiredHeight (1300);
            if (hLim > hFree || hLim > juce::jmax (330 + 160, (int) (0.62f * (float) dh) + 100)) bad.add (E + ": the height limit did not shrink the page (" + juce::String (hLim) + " px against " + juce::String (hFree) + ")");
            info << (info.isEmpty() ? "" : ", ") << rowsRef << " rows, design " << dw << " x " << dh;
        }
        log << "classic synth pages: every engine keeps one arrangement at every window size (" << info << "; the last one is a layered synth), nothing outside the page, the height limit shrinks the page, every page uses the same dial, "
            << typedTotal << " values typed into the value boxes reached the instrument"
            << (bad.isEmpty() ? "" : "  FAIL: " + bad.joinIntoString (" | ")) << "\n";
    }

    // ---- save and load: every preset comes back with every control, the name and the engine
    {
        juce::StringArray bad;
        for (int i = 0; i <= kVaNumPresets; ++i)   // the factory presets, the imported ones and the init sound
        {
            const Instrument a = i < kVaNumPresets ? vaPresetInstrument (i) : vaInit();
            const auto v = Song::instrumentToVar (a, false);
            const Instrument b = Song::instrumentFromVar (juce::JSON::parse (juce::JSON::toString (v)));
            for (const auto& k : vaKeys())
                if (std::abs (k.get (a) - k.get (b)) > 1.0e-5f * juce::jmax (1.0f, std::abs (k.get (a)))) bad.add (juce::String (a.name) + ": " + k.key + " " + juce::String (k.get (a)) + " -> " + juce::String (k.get (b)));
            if (b.engine != 4 || b.name != a.name || b.type != Instrument::Synth) bad.add (juce::String (a.name) + ": engine / name / type");
        }
        // a plain classic instrument must not write any of the new keys (old songs stay byte for byte the same), and damaged values are brought back inside their range
        const Instrument plain;
        const auto pv = Song::instrumentToVar (plain, false);
        bool clean = true; for (const auto& k : vaKeys()) if (k.ser != nullptr && pv.hasProperty (k.ser)) clean = false;
        auto dv = Song::instrumentToVar (vaInit(), false);
        dv.getDynamicObject()->setProperty ("vf", 99); dv.getDynamicObject()->setProperty ("vch", -5.0); dv.getDynamicObject()->setProperty ("eng", 77); dv.getDynamicObject()->setProperty ("l2s", 40);
        const Instrument dmg = Song::instrumentFromVar (dv);
        auto ov = Song::instrumentToVar (vaInit(), false); ov.getDynamicObject()->setProperty ("eng", 6);   // (a song of 0.3.176-0.3.179 with the physical engine, removed in 0.3.180: it plays the Classic engine)
        const bool clamped = dmg.vaFilt == 6 && dmg.vaChorus == 0.0f && dmg.engine == 5 && dmg.lfo2Shape == 6 && Song::instrumentFromVar (ov).engine == 0;   // (engine 77 -> the highest engine, 5)
        log << "analog presets, save / load of all " << kVaNumPresets + 1 << " (every control, name, engine): " << (bad.isEmpty() ? "identical" : bad.joinIntoString (" | ")) << "; a classic instrument writes none of the new keys: " << (clean ? "yes" : "NO")
            << "; damaged values are clamped: " << (clamped ? "yes" : "NO") << (bad.isEmpty() && clean && clamped ? "" : "  FAIL") << "\n";
    }

    // ---- random settings: any combination of controls inside their ranges stays finite and quiet enough, and the voice ends after its release
    {
        uint32_t rng = 20260101u; int badCount = 0; float worst = 0.0f; juce::String first;
        for (int n = 0; n < 160; ++n)
        {
            Instrument in = vaBase(); in.gain = 0.5f;
            for (const auto& k : vaKeys())
            {
                const float u = 0.5f + 0.5f * va::rnd11 (rng);
                float v = k.lo + (k.hi - k.lo) * u;
                if (std::string (k.key) == "cut") v = 20.0f * std::pow (1000.0f, u);
                if (std::string (k.key) == "gain") v = 0.5f;
                if (std::string (k.key) == "a" || std::string (k.key) == "d" || std::string (k.key) == "r" || std::string (k.key) == "fdec" || std::string (k.key) == "frel" || std::string (k.key) == "fatk") v = juce::jmin (v, 0.4f);
                k.set (in, juce::jlimit (k.lo, k.hi, v));
            }
            const int note = 24 + (int) (va::xorshift (rng) % 72u);
            const auto x = vaRenderInst (in, note, 0.8, 2.6);
            const float pk = vaPeak (x), tail = ftRms (x, 2.3, 2.55);
            worst = juce::jmax (worst, pk);
            if (! vaFiniteBounded (x, 12.0f) || tail > 0.01f) { ++badCount; if (first.isEmpty()) first = "note " + juce::String (note) + " peak " + juce::String (pk, 2) + " tail " + juce::String (tail, 4) + " seed step " + juce::String (n); }
        }
        log << "analog engine, 160 random settings of every control on random notes: largest peak " << juce::String (worst, 2) << ", " << badCount << " not finite / too loud / still sounding after the release (want 0)" << (first.isEmpty() ? "" : " first: " + first) << (badCount == 0 ? "" : "  FAIL") << "\n";
    }
    return log;
}

// ---------------------------------------------------------------- microtonal mode (0.3.78)
inline juce::String runMicrotonalTests()
{
    juce::String log;
    juce::StringArray bad;
    // the maths of a tuning
    {
        Tuning st; const auto q = tuningFromDef (tuningPresets()[1]);
        const auto ji = tuningFromDef (tuningPresets()[10]);
        const auto bp = tuningFromDef (tuningPresets().back());
        if (! st.standard() || std::abs (st.semis (72) - 12.0) > 1e-9 || std::abs (st.semis (48) + 12.0) > 1e-9) bad.add ("standard semis");
        if (q.standard() || std::abs (q.cents (61) - 50.0) > 1e-9 || std::abs (q.cents (72) - 600.0) > 1e-9 || std::abs (q.cents (36) + 1200.0) > 1e-9) bad.add ("24 equal steps cents");
        if (std::abs (ji.cents (67) - 701.955) > 0.01 || std::abs (ji.cents (72) - 1200.0) > 1e-9) bad.add ("just intonation fifth / octave");
        if (std::abs (bp.cents (60 + 13) - 1901.955) > 1e-6 || bp.stepOf (60 + 14) != 1 || bp.periodOf (59) != -1 || bp.stepOf (59) != 12) bad.add ("Bohlen-Pierce period / floor division");
        for (int n = 0; n < 127; ++n) if (q.cents (n + 1) <= q.cents (n) || ji.cents (n + 1) <= ji.cents (n)) { bad.add ("steps not rising at " + juce::String (n)); break; }
        for (int n : { 0, 37, 60, 61, 100, 127 }) if (q.nearestStep (q.cents (n)) != n || ji.nearestStep (ji.cents (n)) != n) bad.add ("nearestStep of a step is not itself");
        if (noteName (60, st) != "C-4" || noteName (73, q) != "134") bad.add ("note names: " + noteName (73, q));
    }
    // a Scala file
    {
        Tuning t; juce::String why;
        const bool ok = parseScala ("! test.scl\n!\nA small scale\n 4\n!\n 9/8\n 5/4\n 700.0\n 2/1\n", t, why);
        const bool junk = parseScala ("hello", t, why) || parseScala ("! x\nd\n3\n1.0\n", t, why) || parseScala ("! x\nd\n2\n0/0\n2/1\n", t, why);
        Tuning u; juce::String w2; parseScala ("! t\nd\n3\n9/8\n3/2\n2/1\n", u, w2);
        if (! ok || junk || u.steps != 3 || std::abs (u.period - 1200.0) > 1e-6 || std::abs (u.list[1] - ratioCents (9.0 / 8)) > 1e-9 || std::abs (u.list[2] - ratioCents (1.5)) > 1e-9) bad.add ("Scala file");
    }
    // save and load of the song, and what the engine plays
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        s.initEmpty();
        s.tuning = tuningFromDef (tuningPresets()[10]);
        auto sp2 = std::make_unique<Song>();
        const bool loaded = sp2->fromVar (s.toVar());
        bool same = loaded && sp2->tuning.custom && sp2->tuning.steps == 12;
        for (int i = 0; same && i < 12; ++i) same = std::abs (sp2->tuning.list[i] - s.tuning.list[i]) < 1e-9;
        auto sp3 = std::make_unique<Song>(); sp3->initEmpty();
        auto sp4 = std::make_unique<Song>(); sp4->fromVar (sp3->toVar());
        if (! same || ! sp4->tuning.standard()) bad.add ("save / load of the tuning");
        // pitch: a sine note, the frequency from the zero crossings
        auto freqOf = [] (const Tuning& tu, int note)
        {
            auto sg = std::make_unique<Song>(); Song& z = *sg;
            ftBase (z, 256, 2);
            Instrument in; in.type = Instrument::Synth; in.engine = 0; in.wave = Instrument::Sine; in.attack = 0.0f; in.sustain = 1.0f; in.release = 0.05f;
            z.instruments.push_back (in); z.tracks[1].inst = 1; z.tuning = tu;
            z.patterns[0].at (0, 1) = { note, 1, kNone, 0, 0 };
            const auto x = ftRender (z, 1.0);
            int crossings = 0; double first = 0.0, last = 0.0;   // rising zero crossings, placed between the samples by interpolation
            for (size_t k = 4410; k + 1 < 39690 && k < x.size(); ++k)
                if (x[k - 1] < 0.0f && x[k] >= 0.0f)
                {
                    const double pos = (double) (k - 1) + (double) (-x[k - 1]) / (double) (x[k] - x[k - 1]);
                    if (crossings == 0) first = pos;
                    last = pos; ++crossings;
                }
            return crossings > 1 ? (double) (crossings - 1) * 44100.0 / (last - first) : 0.0;
        };
        const Tuning st, q = tuningFromDef (tuningPresets()[1]);
        const double fC4 = freqOf (st, 60), fQ = freqOf (q, 61), fUp = freqOf (q, 62), fCs = freqOf (st, 61);
        auto cents = [] (double f1, double f0) { return 1200.0 * std::log2 (f1 / f0); };
        if (std::abs (fC4 - 261.63) > 3.0 || std::abs (cents (fQ, fC4) - 50.0) > 6.0 || std::abs (cents (fUp, fCs)) > 4.0) bad.add ("engine pitch (C4 " + juce::String (fC4, 1) + " Hz, quarter tone " + juce::String (cents (fQ, fC4), 1) + " cents, step 62 vs C# " + juce::String (cents (fUp, fCs), 1) + ")");
        log << "microtonal tuning: maths, names, Scala files, save / load; engine: middle C " << juce::String (fC4, 1) << " Hz, one step of 24 equal steps " << juce::String (cents (fQ, fC4), 1) << " cents above it, step 62 of 24 equal steps vs C# of 12: " << juce::String (cents (fUp, fCs), 1) << " cents apart; ";
    }
    // switching tuning keeps the music
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        s.initEmpty();
        auto& p = s.patterns[0];
        const std::vector<int> notes { 0, 20, 36, 60, 64, 67, 90, 127 };
        for (int r = 0; r < 8; ++r) p.at (r, 3).note = notes[(size_t) r];
        const auto q = tuningFromDef (tuningPresets()[1]);
        tuningApply (s, q, true);
        // 12 -> 24: a step is half a semitone, so note n becomes 60 + 2 (n - 60); what leaves 0..127 moves a whole octave (24 steps)
        bool ok = ! s.tuning.standard() && p.at (3, 3).note == 60 && p.at (4, 3).note == 68 && p.at (5, 3).note == 74 && p.at (2, 3).note == 12;
        for (int r = 0; r < 8; ++r) ok = ok && p.at (r, 3).note >= 0 && p.at (r, 3).note <= 127;
        if (! ok) bad.add ("switching 12 -> 24: " + juce::String (p.at (2, 3).note) + " / " + juce::String (p.at (4, 3).note));
        auto sp1 = std::make_unique<Song>(); Song& s1 = *sp1; s1.initEmpty();
        for (int r = 0; r < 8; ++r) s1.patterns[0].at (r, 3).note = 48 + r * 2;
        tuningApply (s1, q, true); tuningApply (s1, Tuning {}, true);
        bool back = s1.tuning.standard();
        for (int r = 0; r < 8; ++r) back = back && s1.patterns[0].at (r, 3).note == 48 + r * 2;
        if (! back) bad.add ("switching 12 -> 24 -> 12 loses notes");
        auto sp2 = std::make_unique<Song>(); Song& s2 = *sp2; s2.initEmpty(); s2.patterns[0].at (0, 0).note = 61;
        tuningApply (s2, q, false);
        if (s2.patterns[0].at (0, 0).note != 61) bad.add ("not converting changed a note");
    }
    // riffs
    {
        const auto q = tuningFromDef (tuningPresets()[1]);
        auto build = [] (Pattern& p) { p = Pattern (64); for (int i = 0; i < 6; ++i) { auto& c = p.at (i * 8, 2); c.note = 60 + i * 2; c.inst = 1; c.vol = 100; } };
        int nTot = 0; bool okPlace = true, okMicro = true, okDet = true;
        for (int style = 0; style < 4; ++style)
        {
            Pattern p; build (p); const Pattern orig = p;
            RiffParams rp; rp.t0 = 0; rp.t1 = 3; rp.style = style; rp.density = 100; rp.maxNotes = 3; rp.seed = 42u + (unsigned) style;
            const int n = microRiffs (p, q, rp);
            nTot += n;
            int added = 0, micro = 0;
            for (int r = 0; r < 64; ++r)
                for (int t = 0; t < 4; ++t)
                {
                    const auto& a = p.at (r, t); const auto& o = orig.at (r, t);
                    if (o.isEmpty()) { if (! a.isEmpty()) { ++added; if (t != 2 || a.note < 0 || a.note > 127 || a.inst != 1 || a.vol < 1 || a.vol > 100) okPlace = false; if (riffIsMicro (q, a.note)) ++micro; } }
                    else if (a.note != o.note || a.inst != o.inst || a.vol != o.vol) okPlace = false;
                }
            if (added != n || n < 5) okPlace = false;
            if (style != 3 && micro * 2 < added) okMicro = false;
            Pattern p2; build (p2); if (microRiffs (p2, q, rp) != n) okDet = false;
            for (int r = 0; r < 64; ++r) if (p2.at (r, 2).note != p.at (r, 2).note) okDet = false;
        }
        Pattern tight (16); for (int r = 0; r < 16; ++r) tight.at (r, 0).note = 60;   // no empty row anywhere
        RiffParams rp0; rp0.t0 = 0; rp0.t1 = 0; rp0.density = 100;
        const int none = microRiffs (tight, q, rp0);
        Pattern lone (16); lone.at (3, 0).note = 60; const int alone = microRiffs (lone, q, rp0);   // one note: nothing is between
        Pattern part; build (part); RiffParams rp1; rp1.t0 = 2; rp1.t1 = 2; rp1.r0 = 0; rp1.r1 = 16; rp1.density = 100; microRiffs (part, q, rp1);
        bool inside = true; for (int r = 17; r < 64; ++r) if (part.at (r, 2).note != (r % 8 == 0 && r / 8 < 6 ? 60 + (r / 8) * 2 : kNone)) inside = false;
        if (! okPlace) bad.add ("riffs: written outside empty rows, changed a note, or too few");
        if (! okMicro) bad.add ("riffs: too few in-between steps");
        if (! okDet) bad.add ("riffs: the same seed gave another result");
        if (none != 0 || alone != 0) bad.add ("riffs: wrote where nothing fits");
        if (! inside) bad.add ("riffs: left the chosen rows");
        log << "microtonal riffs: 4 styles wrote " << nTot << " notes into empty rows between 6 notes only (originals untouched, mostly in-between steps, same seed = same riff, nothing when no row is free, the row range is kept)";
    }
    log << (bad.isEmpty() ? "" : "  FAIL: " + bad.joinIntoString (" | ")) << "\n";
    return log;
}

// ---- the four older engines sound exactly as before (0.3.124, the Layers engine): the bits of a render of 14 instruments, hashed. The reference
// hashes were taken from the build before the layers were added; any change of a sample in any of these renders changes its hash.
inline std::vector<Instrument> goldenInstruments()
{
    auto mk = [] (std::function<void (Instrument&)> f) { Instrument in; in.type = Instrument::Synth; in.attack = 0.01f; in.sustain = 0.8f; in.release = 0.1f; in.gain = 0.6f; f (in); return in; };
    std::vector<Instrument> v;
    v.push_back (mk ([] (Instrument& i) { i.engine = 0; i.wave = Instrument::Saw; i.uniVoices = 3; i.filtType = Instrument::LowPass; i.cutoff = 1500.0f; i.reso = 0.4f; i.fltEnv = 0.5f; i.lfoDepth = 0.3f; i.lfoTarget = Instrument::LfoFilter; }));
    v.push_back (mk ([] (Instrument& i) { i.engine = 0; i.wave = Instrument::Square; i.mix2 = 0.6f; i.osc2Mode = 1; i.wave2 = Instrument::Triangle; i.semi2 = 7.0f; i.subLevel = 0.4f; i.noiseLevel = 0.2f; i.noiseColor = 1; i.drive = 0.4f;
                           i.fmAmount = 0.3f; i.vaChorus = 0.5f; i.fatBody = 0.4f; i.fatWarm = 0.4f; i.tilt = 0.3f; i.width = 1.4f; }));
    v.push_back (mk ([] (Instrument& i) { i.engine = 0; i.wave = Instrument::Saw; i.mix2 = 0.5f; i.osc2Mode = 2; i.fine2 = 9.0f; i.uniVoices = 7; i.uniDetune = 20.0f; i.uniStack = 2; i.filtType = Instrument::Morph; i.fltMorph = 0.5f; i.fltSlope = 1; i.fltDrive = 0.4f;
                           i.cutoff = 900.0f; i.reso = 0.5f; i.fmFeedback = 0.3f; }));
    v.push_back (mk ([] (Instrument& i) { i.engine = 1; i.wtTable = 3; i.wtPos = 0.35f; i.wtWarpMode = 1; i.wtWarp = 0.5f; i.uniVoices = 5; i.uniStack = 1; i.wtTableB = 6; i.wtPosB = 0.5f; i.wtMixB = 0.4f; i.wtFold = 0.3f; }));
    v.push_back (mk ([] (Instrument& i) { i.engine = 1; i.wtTable = 5; i.wtWarpMode = 11; i.wtWarp = 0.6f; i.wtWarpMode2 = 8; i.wtWarp2 = 0.4f; i.wtStep = 1; i.wtSpread = 0.5f; i.uniVoices = 4; i.wtTableB = 2; i.wtEnv = 0.4f; i.wtPhase = 0.2f; i.wtPhaseRand = 0.3f; }));
    v.push_back (mk ([] (Instrument& i) { i.engine = 1; i.wtTable = 1; i.wtWarpMode = 6; i.wtWarp = 0.4f; i.wtVel = 0.3f; i.wtKey = 0.2f; i.filtType = Instrument::BandPass; i.cutoff = 2200.0f; i.lfo2Depth = 0.4f; i.lfo2Target = 0; i.glide = 0.1f; i.drift = 0.4f; i.crush = 0.3f; }));
    v.push_back (mk ([] (Instrument& i) { i.engine = 2; i.grSource = 3; i.grSize = 120.0f; i.grDensity = 30.0f; i.grLayers = 2; i.grHarmMode = 1; i.grHarm = 0.4f; i.grSpread = 0.8f; i.grScan = 0.2f; i.grTone = 0.6f; }));
    v.push_back (mk ([] (Instrument& i) { i.engine = 2; i.grSource = 1; i.grSync = 3; i.grShape = 2; i.grReverse = 0.3f; i.grWander = 0.3f; i.grPosEnv = 0.3f; i.grBend = 0.3f; i.lfo2Depth = 0.5f; i.lfo2Target = 5; i.filtType = Instrument::LowPass; i.cutoff = 3000.0f; }));
    v.push_back (mk ([] (Instrument& i) { i.engine = 3; i.adShape = 6; i.adPartials = 48; i.adFat = 0.5f; i.adBloom = 0.3f; i.adShimmer = 0.3f; i.adMorph = 0.4f; i.adShapeB = 11; i.adPanSpread = 0.3f; }));
    v.push_back (mk ([] (Instrument& i) { i.engine = 3; i.adShape = 12; i.adPartials = 64; i.adPeakAmt = 0.5f; i.adPeakMode = 1; i.adDamp = 0.4f; i.adBrightEnv = 0.4f; i.adKeyTrack = 0.3f; i.filtType = Instrument::HighPass; i.cutoff = 300.0f; }));
    v.push_back (mk ([] (Instrument& i) { i.engine = 0; i.wave = Instrument::Triangle; i.filtType = Instrument::Peak; i.cutoff = 1200.0f; i.reso = 0.6f; i.lfoDepth = 0.5f; i.lfoTarget = Instrument::LfoPan; i.lfo2Depth = 0.4f; i.lfo2Target = 4; i.pitchEnv = 7.0f; i.driveMode = 2; i.drive = 0.5f; }));
    v.push_back (mk ([] (Instrument& i) { i.engine = 1; i.wtTable = 0; i.ampVel = 0.5f; i.envKey = 0.4f; i.lfoFade = 0.3f; i.lfoDepth = 0.4f; i.lfoTarget = Instrument::LfoPos; i.detuneRand = 12.0f; i.semi1 = 7; i.octave = -1; i.crushRate = 0.3f; }));
    v.push_back (mk ([] (Instrument& i) { i.engine = 3; i.adShape = 1; i.adPartials = 16; i.noiseLevel = 0.3f; i.subLevel = 0.3f; i.mix2 = 0.3f; i.vaChorus = 0.6f; i.fatBody = 0.5f; i.fatWarm = 0.5f; }));
    v.push_back (mk ([] (Instrument& i) { i.engine = 2; i.grSource = 5; i.grKey = 0.0f; i.grLayers = 4; i.grDetune = 25.0f; i.grSizeJit = 0.5f; i.grTimeJit = 0.5f; i.grAmpJit = 0.4f; i.grToneJit = 0.4f; i.uniVoices = 3; }));
    return v;
}

inline juce::String runEngineGoldenTest (bool listHashes)
{
    // reference: the hash of (left, right) of every render (note 52 held 0.5 s, and note 76 held 0.4 s, 1.2 s in all)
    static const juce::uint64 ref[] = { 0x6f8aa30d960bf288ull, 0xb4715eba6f68df0ull, 0x4db6d3c31d3d88f5ull, 0xb4e47e7d6be63f7ull, 0x47d47647b860fc9dull, 0x2e549993b727a2a4ull, 0xe15654479d6fc171ull, 0x86f173109b130fa3ull,
                                        0xe48097eaa754d7fdull, 0x8e49c81e3472ff69ull, 0xb6da46ac4a08d06full, 0x1aa1d4131e1e31a3ull, 0x125308f782b5195bull, 0x5138aa66bda44ea8ull, 0xcf2d6ce323dfc3feull, 0x27c22fde3b5a68e6ull,
                                        0x2f9602b2325097fbull, 0x826b8e2b6cc5b273ull, 0x8b802a4151981c0ull, 0x8c0ff59284e48ab6ull, 0xda51779bdaa7ccc3ull, 0x9254c482e10524cull, 0x6f1271b4d31dc2f3ull, 0x89dbbcfb7c2b5763ull,
                                        0x279d194fe1c6799eull, 0x90939def7203c642ull, 0xb6684fffd35c5fddull, 0xefd451e8ff0f77ceull, 0 };   // (the last 0 only keeps the array from being empty)
    const auto list = goldenInstruments();
    juce::String line, hashes; int bad = 0, n = 0;
    for (size_t k = 0; k < list.size(); ++k)
        for (int note : { 52, 76 })
        {
            std::vector<float> r;
            const auto l = vaRenderInst (list[k], note, note == 52 ? 0.5 : 0.4, 1.2, &r);
            juce::uint64 h = 1469598103934665603ull;
            auto mix = [&h] (float f) { juce::uint32 b; std::memcpy (&b, &f, 4); for (int s = 0; s < 4; ++s) { h ^= (b >> (8 * s)) & 0xffu; h *= 1099511628211ull; } };
            for (float x : l) mix (x);
            for (float x : r) mix (x);
            hashes << "0x" << juce::String::toHexString ((juce::int64) h) << "ull, ";
            if (n >= 28 || ref[n] != h) ++bad;
            ++n;
        }
    const bool haveRef = true;
    line << "engine golden: " << n << " renders of the classic, wavetable, granular and additive engines " << (haveRef ? juce::String (bad == 0 ? "are bit for bit what they were with the analog filters of 0.3.263" : "CHANGED (" + juce::String (bad) + ")") : juce::String ("(no reference yet)"))
         << (bad != 0 ? "  FAIL" : "") << "\n";
    if (listHashes) line << "GOLDEN " << hashes << "\n";
    return line;
}

// ---- the Layers engine (0.3.124; since 0.3.128 every layer is the sound of its engine tab)
static double layMaxDiff (const std::vector<float>& a, const std::vector<float>& b)
{
    if (a.size() != b.size()) return 1.0e9;
    double m = 0.0;
    for (size_t i = 0; i < a.size(); ++i) m = juce::jmax (m, (double) std::abs (a[i] - b[i]));
    return m;
}

// the slot the tests give the layer of a model: 0 wavetable, 1 granular, 2 additive, 3 classic, 4 analog VA
inline int layerSlotOf (int e) { for (int k = 0; k < Instrument::kLayers; ++k) if (Instrument::layerEngine (k) == e) return k; return 0; }

// a layered instrument whose layers play the given models (0 classic, 1 wavetable, 2 granular, 3 additive, 4 analog VA), at full level;
// every sound is the default synth of its model with a fast attack, full sustain and a short release, then shaped by `shape` (called with the model)
inline Instrument layersWith (std::initializer_list<int> engines, const std::function<void (int, Instrument&)>& shape = {})
{
    Instrument h = defaultSynth (5);
    h.name = "Layers test";
    for (int k = 0; k < Instrument::kLayers; ++k) { h.lyMode[k] = 0; h.lySnd[(size_t) k] = nullptr; }
    for (int e : engines)
    {
        auto s = std::make_shared<Instrument> (layerDefaultSound (e));
        s->attack = 0.002f; s->sustain = 1.0f; s->release = 0.05f;
        if (e == 2 && s->grSource == 0) s->grSource = 1;   // (a grain layer needs something to cut from: the host's own sample is not there)
        if (shape) shape (e, *s);
        h.lySnd[(size_t) layerSlotOf (e)] = s;
        h.lyMode[layerSlotOf (e)] = 1;
    }
    return h;
}

// the sound of `src` (an instrument of engine 0..4) as the only layer of a layered instrument
inline Instrument layersOf (const Instrument& src)
{
    Instrument h = src;
    h.engStash = {};
    layers::toStack (h);
    return h;
}

// notes { row, note } (note 0 = note off) on track 1, a row is 0.0625 s; the mix rendered for `secs`
inline std::vector<float> layRenderNotes (const Instrument& in, std::initializer_list<std::pair<int, int>> notes, double secs, std::vector<float>* right = nullptr)
{
    auto sp = std::make_unique<Song>(); Song& s = *sp;
    ftBase (s, 256, 2);
    s.instruments.push_back (in);
    s.tracks[1].inst = 1;
    for (const auto& n : notes) { const int note = n.second > 0 ? n.second : (int) kNoteOff; s.patterns[0].at (n.first, 1) = { note, 1, kNone, 0, 0 }; }
    return ftRender (s, secs, {}, -1, right);
}

inline juce::String runLayersTests()
{
    juce::String log;
    auto fail = [] (juce::StringArray& bad) { return bad.isEmpty() ? juce::String() : "  FAIL: " + bad.joinIntoString (" | "); };
    const float norm2 = 1.0f / std::sqrt (2.0f);   // (two layers at full level: the mix is scaled back by this)

    // ---- one layer plays its engine: the sound of a tab as the only layer of a Layers instrument is what that engine plays (a Layers note is a real voice of the engine of every layer)
    {
        juce::StringArray bad; double worst = 0.0; int n = 0;
        auto list = goldenInstruments();
        for (int pi : { 0, 7, 33, 61 }) list.push_back (vaPresetInstrument (pi));   // (and four of the analog presets)
        for (size_t k = 0; k < list.size(); ++k)
            for (int note : { 52, 76 })
            {
                const Instrument& a = list[k];
                std::vector<float> ra, rb;
                const auto la = vaRenderInst (a, note, 0.4, 1.0, &ra), lb = vaRenderInst (layersOf (a), note, 0.4, 1.0, &rb);
                const double d = juce::jmax (layMaxDiff (la, lb), layMaxDiff (ra, rb));
                worst = juce::jmax (worst, d); ++n;
                if (d > 1.0e-4) bad.add ("sound " + juce::String ((int) k) + " (engine " + juce::String (a.engine) + ") note " + juce::String (note) + " differs by " + juce::String (d, 6));
            }
        log << "layers: " << n << " renders of the classic, wavetable, granular, additive and analog VA engines played by a single layer of the Layers engine match the engines (largest difference " << juce::String (worst, 7) << ")" << fail (bad) << "\n";
    }

    // ---- more layers: they add up (a second source is heard), but the mix is scaled back, so five layers are not much louder than one; every layer has its own tuning, balance and level; the master gain scales the mix
    {
        juce::StringArray bad;
        auto saw = [] (int e, Instrument& s) { if (e == 0) s.wave = Instrument::Saw; };
        const Instrument one = layersWith ({ 1 }), two = layersWith ({ 1, 0 }, saw), all = layersWith ({ 0, 1, 2, 3, 4 }, saw);
        const auto a = vaRenderInst (one, 57, 0.6, 1.0), b = vaRenderInst (two, 57, 0.6, 1.0), c = vaRenderInst (all, 57, 0.6, 1.0);
        const float la = vaLoudest (a), lb = vaLoudest (b), lc = vaLoudest (c);
        if (layMaxDiff (a, b) < 0.01) bad.add ("the classic layer is not heard");
        if (lc > 2.2f * la) bad.add ("five layers are " + juce::String (lc / la, 2) + " times as loud as one");
        if (lc < 0.3f * la || lb < 0.3f * la) bad.add ("the layers do not add (" + juce::String (la, 3) + " / " + juce::String (lb, 3) + " / " + juce::String (lc, 3) + ")");
        auto sine = [] (int e, Instrument& s) { if (e == 0) { s.wave = Instrument::Sine; s.filtType = Instrument::FilterOff; } };
        Instrument tuned = layersWith ({ 0 }, sine); tuned.lyTune[3] = 12.0f;
        const double f1 = vaFreq (vaRenderInst (tuned, 57, 0.8, 1.0), 4000, 30000), want = 2.0 * vaNoteHz (57);
        if (std::abs (f1 - want) > 0.01 * want) bad.add ("a layer tuned +12 plays " + juce::String (f1, 1) + " Hz, wanted " + juce::String (want, 1));
        Instrument bal = layersWith ({ 0 }, sine); bal.lyPan[3] = 1.0f;
        std::vector<float> rr; const auto ll = vaRenderInst (bal, 57, 0.4, 0.8, &rr);
        std::vector<float> lft (ll.size());   // (the render returns the mid signal: the left channel is twice it minus the right)
        for (size_t i = 0; i < ll.size() && i < rr.size(); ++i) lft[i] = 2.0f * ll[i] - rr[i];
        if (ftRms (lft, 0.1, 0.3) > 0.01f * ftRms (rr, 0.1, 0.3) || ftRms (rr, 0.1, 0.3) < 0.01f) bad.add ("balance fully right: left " + juce::String (ftRms (lft, 0.1, 0.3), 4) + ", right " + juce::String (ftRms (rr, 0.1, 0.3), 4));
        Instrument full = layersWith ({ 0 }, sine), half = full, off = full, loud = full;
        half.lyLevel[3] = 0.5f; off.lyLevel[3] = 0.0f; loud.gain = 1.0f;
        const float lf = vaLoudest (vaRenderInst (full, 57, 0.6, 1.0)), lh = vaLoudest (vaRenderInst (half, 57, 0.6, 1.0)), ll2 = vaLoudest (vaRenderInst (loud, 57, 0.6, 1.0));
        if (lf < 0.01f || std::abs (lh / lf - 0.5f) > 0.03f) bad.add ("a layer at half level is " + juce::String (lh / juce::jmax (1.0e-9f, lf), 3) + " of the loudness (want 0.5)");
        if (std::abs (ll2 / juce::jmax (1.0e-9f, lf) - 2.0f) > 0.06f) bad.add ("the master gain at 1.0 is " + juce::String (ll2 / juce::jmax (1.0e-9f, lf), 3) + " times the default 0.5 (want 2)");
        if (vaPeak (vaRenderInst (off, 57, 0.6, 1.0)) > 1.0e-6f) bad.add ("a layer at level 0 is heard");
        if (vaPeak (vaRenderInst (layersWith ({}), 57, 0.6, 1.0)) != 0.0f) bad.add ("an instrument with no layer on is not silent");
        log << "layers: a second layer is heard, five layers are " << juce::String (lc / juce::jmax (1.0e-9f, la), 2) << " times as loud as one (want < 2.2), tuning +12 plays " << juce::String (f1, 1) << " Hz (want " << juce::String (want, 1)
            << "), balance moves a layer, level 0.5 gives " << juce::String (lh / juce::jmax (1.0e-9f, lf), 2) << " of the loudness, the master gain scales the mix, no layer on is silent" << fail (bad) << "\n";
    }

    // ---- every layer has its own filter and envelope (the ones of its tab): a low-pass on the classic layer leaves the wavetable layer alone; a layer with a short release ends while another rings on
    {
        juce::StringArray bad;
        auto hi = [] (const std::vector<float>& x) { return ftRms (x, 0.2, 0.7); };
        auto shape = [] (int e, Instrument& s)
        {
            if (e == 0) { s.wave = Instrument::Saw; s.filtType = Instrument::LowPass; s.cutoff = 200.0f; s.reso = 0.1f; s.fltEnv = 0.0f; }
            if (e == 1) s.filtType = Instrument::FilterOff;
        };
        const float ra = hi (vaRenderInst (layersWith ({ 0 }, shape), 80, 0.8, 1.0)), rw = hi (vaRenderInst (layersWith ({ 1 }, shape), 80, 0.8, 1.0)), rm = hi (vaRenderInst (layersWith ({ 0, 1 }, shape), 80, 0.8, 1.0));
        if (! (rw > 3.0f * ra)) bad.add ("the low-pass of the classic layer does not filter it (" + juce::String (ra, 4) + " against " + juce::String (rw, 4) + " without)");
        if (rm < 0.8f * norm2 * rw) bad.add ("the filter of the classic layer reaches the wavetable layer (mix " + juce::String (rm, 4) + ", wavetable layer alone " + juce::String (norm2 * rw, 4) + " in the mix)");
        auto env = [] (int e, Instrument& s) { if (e == 0) { s.wave = Instrument::Sine; s.release = 0.01f; } if (e == 3) s.release = 1.5f; };
        auto tail = [] (const Instrument& h) { return ftRms (vaRenderInst (h, 57, 0.3, 1.6), 0.7, 1.0); };
        const float tc = tail (layersWith ({ 0 }, env)), ta = tail (layersWith ({ 3 }, env)), tm = tail (layersWith ({ 0, 3 }, env));
        if (tc > 0.001f) bad.add ("the layer with the short release is still sounding (" + juce::String (tc, 4) + ")");
        if (ta < 0.002f || tm < 0.5f * norm2 * ta) bad.add ("the layer with the long release does not ring on in the mix (" + juce::String (tm, 4) + " against " + juce::String (norm2 * ta, 4) + ")");
        log << "layers: every layer has its own filter (the classic layer at 200 Hz: " << juce::String (ra, 4) << " against " << juce::String (rw, 4) << " unfiltered, the mix keeps the wavetable layer: " << juce::String (rm, 4) << ") and its own envelope (tails " << juce::String (tc, 4) << " / " << juce::String (ta, 3) << " / " << juce::String (tm, 3) << ")" << fail (bad) << "\n";
    }

    // ---- the analog VA layer plays at the pitch of the note (it is the analog engine's own voice)
    {
        juce::StringArray bad;
        auto va = [] (int, Instrument& s) { s.wave = Instrument::Sine; s.vaFilt = 6; s.uniVoices = 1; s.mix2 = 0.0f; s.subLevel = 0.0f; s.vaChorus = 0.0f; s.vaTol = 0.0f; s.vaDrift = 0.0f; };
        const Instrument h = layersWith ({ 4 }, va);
        const auto x = vaRenderInst (h, 57, 0.8, 1.0);
        const double f = vaFreq (x, 4000, 30000), want = vaNoteHz (57);
        if (std::abs (f - want) > 0.015 * want) bad.add ("the analog layer plays " + juce::String (f, 1) + " Hz, wanted " + juce::String (want, 1));
        if (ftRms (x, 0.1, 0.5) < 0.01f || ! vaFiniteBounded (x, 4.0f)) bad.add ("the analog layer is silent or not finite");
        Instrument both = layersWith ({ 4, 1 }, va);
        if (layMaxDiff (x, vaRenderInst (both, 57, 0.8, 1.0)) < 0.01) bad.add ("the wavetable layer is not heard next to the analog layer");
        log << "layers: the analog VA layer plays " << juce::String (f, 1) << " Hz for the note (want " << juce::String (want, 1) << ") and mixes with the others" << fail (bad) << "\n";
    }

    // ---- the effect send: a layer goes through the effects of the instrument (the FX page) as much as its send says; with no send it passes them
    {
        juce::StringArray bad;
        auto sine = [] (int, Instrument& s) { s.wave = Instrument::Sine; s.filtType = Instrument::FilterOff; s.release = 0.02f; };
        const Instrument dry = layersWith ({ 0 }, sine);
        Instrument wet = dry; synFx (wet, 0, FxReverb, { 0.8f, 0.4f, 0.3f, 1.0f });
        Instrument past = wet; past.lySend[3] = 0.0f;
        Instrument half = wet; half.lySend[3] = 0.5f;
        const auto xd = vaRenderInst (dry, 60, 0.3, 2.0), xw = vaRenderInst (wet, 60, 0.3, 2.0), xp = vaRenderInst (past, 60, 0.3, 2.0), xh = vaRenderInst (half, 60, 0.3, 2.0);
        const float tw = ftRms (xw, 0.8, 1.4), tp = ftRms (xp, 0.8, 1.4), th = ftRms (xh, 0.8, 1.4);
        if (! (tw > 0.0005f && tw > 5.0f * tp)) bad.add ("the send does not put the layer through the effects (tail " + juce::String (tw, 5) + " with the send, " + juce::String (tp, 5) + " without)");
        if (layMaxDiff (xd, xp) > 1.0e-5) bad.add ("a layer with no send is changed by the effects of the instrument (" + juce::String (layMaxDiff (xd, xp), 7) + ")");
        if (! (th > 0.3f * tw && th < 0.7f * tw)) bad.add ("half the send gives " + juce::String (th / juce::jmax (1.0e-9f, tw), 2) + " of the tail (want about 0.5)");
        log << "layers: the effect send: the tail of a reverb is " << juce::String (tw, 4) << " with the send at 1, " << juce::String (th, 4) << " at 0.5 and " << juce::String (tp, 5) << " at 0; a layer with no send sounds as without effects" << fail (bad) << "\n";
    }

    // ---- notes: a Layers note is one voice per layer that is on, played together; overlapping notes, mono and legato, and a voice limit never leave a layer sounding after the note-off
    {
        juce::StringArray bad; juce::String info;
        for (int mode = 0; mode < 3; ++mode)
        {
            Instrument h = layersWith ({ 1, 0, 4 }, [] (int e, Instrument& s) { if (e == 0) s.wave = Instrument::Saw; });
            h.playMode = mode;
            const auto x = layRenderNotes (h, { { 0, 60 }, { 4, 64 }, { 8, 67 }, { 16, 0 } }, 2.6);
            const float held = ftRms (x, 0.6, 0.95), tail = ftRms (x, 1.5, 2.5);
            info << (info.isEmpty() ? "" : ", ") << "mode " << mode << " held " << juce::String (held, 3) << " tail " << juce::String (tail, 5);
            if (! vaFiniteBounded (x, 6.0f) || held < 0.01f || tail > 5.0e-4f) bad.add ("play mode " + juce::String (mode) + ": held " + juce::String (held, 4) + ", tail " + juce::String (tail, 5));
        }
        Instrument lim = layersWith ({ 1, 0, 4 }); lim.playVoices = 2;
        const auto xl = layRenderNotes (lim, { { 0, 60 }, { 2, 64 }, { 4, 67 }, { 6, 71 }, { 16, 0 } }, 2.6);
        if (! vaFiniteBounded (xl, 6.0f) || ftRms (xl, 0.5, 0.9) < 0.01f || ftRms (xl, 1.5, 2.5) > 5.0e-4f) bad.add ("a voice limit of 2 with three layers: held " + juce::String (ftRms (xl, 0.5, 0.9), 4) + ", tail " + juce::String (ftRms (xl, 1.5, 2.5), 5));
        log << "layers: notes: three overlapping notes with three layers each in poly / mono / legato (" << info << ") and under a voice limit end at the note-off" << fail (bad) << "\n";
    }

    // ---- save and load: every layer control and the sound of every layer comes back; a plain instrument writes none of the layer keys; damaged values are brought back into range
    {
        juce::StringArray bad;
        Instrument a = layersWith ({ 1, 2, 3, 0, 4 });
        a.lyMode[2] = 0; a.gain = 0.7f;
        for (int k = 0; k < Instrument::kLayers; ++k) { a.lyLevel[k] = 0.15f * (float) (k + 1); a.lyPan[k] = -0.5f + 0.25f * (float) k; a.lyTune[k] = -7.5f + 3.1f * (float) k; a.lySend[k] = 0.1f + 0.2f * (float) k; }
        { auto s = std::make_shared<Instrument> (*a.lySnd[0]); s->wtTable = 5; s->wtPos = 0.61f; s->cutoff = 777.0f; s->attack = 0.123f; a.lySnd[0] = s; }
        const auto txt = juce::JSON::toString (Song::instrumentToVar (a, false));
        const Instrument b = Song::instrumentFromVar (juce::JSON::parse (txt));
        for (int k = 0; k < Instrument::kLayers; ++k)
            if ((a.lyMode[k] != 0) != (b.lyMode[k] != 0) || std::abs (a.lyLevel[k] - b.lyLevel[k]) > 1.0e-5f || std::abs (a.lyPan[k] - b.lyPan[k]) > 1.0e-5f || std::abs (a.lyTune[k] - b.lyTune[k]) > 1.0e-5f || std::abs (a.lySend[k] - b.lySend[k]) > 1.0e-5f) bad.add ("layer " + juce::String (k) + " changed");
        if (b.engine != 5 || b.lyVer != 3 || ! txt.contains ("\"lyv\"") || std::abs (b.gain - 0.7f) > 1.0e-5f) bad.add ("the engine, the version or the master gain changed");
        for (int k = 0; k < Instrument::kLayers; ++k)
            if (b.lySnd[(size_t) k] == nullptr || b.lySnd[(size_t) k]->engine != Instrument::layerEngine (k)) bad.add ("the sound of layer " + juce::String (k) + " did not come back");
        if (b.lySnd[0] != nullptr && (b.lySnd[0]->wtTable != 5 || std::abs (b.lySnd[0]->wtPos - 0.61f) > 1.0e-5f || b.lySnd[0]->cutoff != 777.0f || std::abs (b.lySnd[0]->attack - 0.123f) > 1.0e-5f)) bad.add ("the wavetable layer's sound changed");
        if (layMaxDiff (vaRenderInst (a, 60, 0.4, 0.8), vaRenderInst (b, 60, 0.4, 0.8)) > 1.0e-4) bad.add ("the saved Layers instrument sounds different");
        // old songs: an instrument of another engine writes none of the layer keys and loads with the default layers
        const Instrument plain;
        const auto pv = Song::instrumentToVar (plain, false);
        bool clean = true; for (const char* key : { "lym0", "lyl0", "lyp0", "lyt0", "lys0", "lym4", "lys4", "lyv", "lysnd", "stash", "lyxr", "lysl", "f2t" }) if (pv.hasProperty (key)) clean = false;
        if (! clean) bad.add ("a plain instrument writes layer keys");
        const Instrument old = Song::instrumentFromVar (juce::JSON::parse (juce::JSON::toString (pv)));
        if (old.lyMode[0] != 1 || old.lyMode[1] != 0 || old.lyLevel[2] != 1.0f || old.lySend[3] != 1.0f || old.lyVer != 3) bad.add ("an old instrument does not load with the default layers");
        auto dv = Song::instrumentToVar (a, false);
        auto* o = dv.getDynamicObject();
        o->setProperty ("lym1", 99); o->setProperty ("lyl2", 7.0); o->setProperty ("lyp3", -9.0); o->setProperty ("lyt0", 80.0); o->setProperty ("lys4", 5.0);
        const Instrument dmg = Song::instrumentFromVar (dv);
        if (dmg.lyMode[1] == 0 || dmg.lyLevel[2] != 1.0f || dmg.lyPan[3] != -1.0f || dmg.lyTune[0] != 24.0f || dmg.lySend[4] != 1.0f) bad.add ("damaged values are not clamped");
        log << "layers: save / load of every layer control and the sound of every layer (as a song stores them); a plain instrument writes none of the layer keys; an old instrument loads with the default layers; damaged values are clamped" << fail (bad) << "\n";
    }

    // ---- old Layers instruments (0.3.124 - 0.3.127: one flat sound for all layers) are turned into the sounds of the tabs when a song loads
    {
        juce::StringArray bad;
        Instrument flat = defaultSynth (5);
        flat.lyMode[0] = 1; flat.lyMode[1] = 1; flat.lyMode[2] = 0; flat.lyMode[3] = 2; flat.lyMode[4] = 1;   // wavetable, granular, no additive, the oscillator into filter 2 only, the sample
        flat.lyTune[3] = 7.0f; flat.lyLevel[1] = 0.4f; flat.lyPan[0] = -0.3f;
        flat.wtTable = 5; flat.wtPos = 0.6f; flat.grSize = 300.0f; flat.grSource = 2; flat.wave = Instrument::Triangle; flat.filtType = Instrument::LowPass; flat.cutoff = 1200.0f;
        flat.f2Type = 1; flat.f2Cut = 700.0f; flat.f2Reso = 0.2f; flat.mix2 = 0.4f; flat.subLevel = 0.3f; flat.gain = 0.6f; flat.attack = 0.002f; flat.sustain = 1.0f;
        auto fv = Song::instrumentToVar (flat, false);
        fv.getDynamicObject()->removeProperty ("lyv");   // (what a song of 0.3.124 - 0.3.127 holds: no version key)
        const Instrument b = Song::instrumentFromVar (juce::JSON::parse (juce::JSON::toString (fv)));
        if (b.engine != 5 || b.lyVer != 3) bad.add ("the old Layers instrument is not a new one (engine " + juce::String (b.engine) + ", version " + juce::String (b.lyVer) + ")");
        if (b.lyMode[0] == 0 || b.lyMode[1] == 0 || b.lyMode[2] != 0 || b.lyMode[3] == 0 || b.lyMode[4] != 0) bad.add ("the layers that were on are not the layers that are on now (" + juce::String (b.lyMode[0]) + juce::String (b.lyMode[1]) + juce::String (b.lyMode[2]) + juce::String (b.lyMode[3]) + juce::String (b.lyMode[4]) + "; the sample layer goes)");
        if (std::abs (b.lyTune[3] - 7.0f) > 1.0e-5f || std::abs (b.lyLevel[1] - 0.4f) > 1.0e-5f || std::abs (b.lyPan[0] + 0.3f) > 1.0e-5f) bad.add ("the level, balance or tuning of a layer was lost");
        if (b.gain != Instrument().gain) bad.add ("the master gain is not neutral after the conversion");
        const auto& w = b.lySnd[0]; const auto& g = b.lySnd[1]; const auto& c = b.lySnd[3];
        if (w == nullptr || w->engine != 1 || w->wtTable != 5 || std::abs (w->wtPos - 0.6f) > 1.0e-5f || w->filtType != Instrument::LowPass || w->cutoff != 1200.0f || std::abs (w->mix2 - 0.4f) > 1.0e-5f || std::abs (w->gain - 0.6f) > 1.0e-5f) bad.add ("the wavetable layer is not the wavetable engine with the old sound");
        if (g == nullptr || g->engine != 2 || g->grSize != 300.0f || g->grSource != 2 || g->mix2 != 0.0f || g->subLevel != 0.0f) bad.add ("the granular layer is not the granular engine with the old sound (oscillator 2 and the sub stay on the first layer only)");
        if (c == nullptr || c->engine != 0 || c->wave != Instrument::Triangle || c->filtType != (Instrument::FilterType) 1 || c->cutoff != 700.0f || std::abs (c->reso - 0.2f) > 1.0e-5f || c->mix2 != 0.0f) bad.add ("the oscillator layer did not take filter 2 as its filter");
        if (b.lySnd[2] != nullptr || b.lySnd[4] != nullptr) bad.add ("a layer that was off got a sound");
        const auto x = vaRenderInst (b, 60, 0.6, 0.8);
        if (! vaFiniteBounded (x, 6.0f) || ftRms (x, 0.1, 0.5) < 0.005f) bad.add ("the converted instrument is silent or not finite");
        const Instrument b2 = Song::instrumentFromVar (juce::JSON::parse (juce::JSON::toString (Song::instrumentToVar (b, false))));   // (a converted instrument is not converted again)
        if (b2.lyVer != 3 || b2.lySnd[0] == nullptr || b2.lySnd[0]->wtTable != 5 || layMaxDiff (x, vaRenderInst (b2, 60, 0.6, 0.8)) > 1.0e-4) bad.add ("a converted instrument changed when it was saved and loaded again");
        // the flat sound of an instrument that was left on another tab sits in its stash (0.3.127)
        Instrument h = defaultSynth (1); h.wtTable = 3;
        { auto fl = std::make_shared<Instrument> (flat); fl->lyVer = 1; h.engStash[5] = fl; }
        auto hv = Song::instrumentToVar (h, false);
        if (auto* st = hv["stash"].getArray()) for (auto& e : *st) if ((int) e["e"] == 5) e["d"].getDynamicObject()->removeProperty ("lyv");
        const Instrument hb = Song::instrumentFromVar (juce::JSON::parse (juce::JSON::toString (hv)));
        if (hb.engine != 1 || hb.wtTable != 3 || hb.engStash[1] != nullptr) bad.add ("the live wavetable tab of an instrument with an old Layers sound in its stash changed");
        if (hb.engStash[5] == nullptr || hb.engStash[5]->lyVer != 2 || hb.engStash[5]->lyMode[4] != 0) bad.add ("the Layers sound in the stash is not converted");
        if (hb.engStash[2] == nullptr || hb.engStash[2]->grSize != 300.0f || hb.engStash[0] == nullptr || hb.engStash[0]->cutoff != 700.0f) bad.add ("the layers of the stashed Layers sound did not get their tabs' sounds");
        log << "layers: an old flat Layers instrument becomes the sounds of the tabs (wavetable, granular, classic with filter 2 as its filter; the sample layer goes; levels, balance and tuning stay; oscillator 2 / sub on the first layer only), also from the stash of another tab, and is not converted twice" << fail (bad) << "\n";
    }

    // ---- stability: random layers with random sounds on random notes stay finite, are not much louder than a single voice, and end after the release
    {
        juce::Random rnd (4711);
        int badCount = 0; float worst = 0.0f; juce::String first;
        for (int t = 0; t < 40; ++t)
        {
            Instrument in = defaultSynth (5); in.gain = 0.5f * (0.5f + rnd.nextFloat()); in.name = "Random layers"; in.playMode = rnd.nextInt (3);
            in.sample.setSize (1, 2205); in.sampleRate = 44100.0; for (int i = 0; i < 2205; ++i) in.sample.setSample (0, i, 0.5f * (float) std::sin (0.07 * i));
            for (int k = 0; k < Instrument::kLayers; ++k) { in.lyMode[k] = rnd.nextInt (2); in.lyLevel[k] = rnd.nextFloat(); in.lyPan[k] = rnd.nextFloat() * 2.0f - 1.0f; in.lyTune[k] = (rnd.nextFloat() * 2.0f - 1.0f) * 24.0f; in.lySend[k] = rnd.nextFloat(); }
            for (int e = 0; e < 5; ++e)
            {
                auto s = std::make_shared<Instrument> (layerDefaultSound (e));
                s->attack = 0.002f; s->sustain = 0.8f; s->release = 0.05f; s->gain = 0.6f;
                s->subLevel = rnd.nextFloat() * 0.5f; s->noiseLevel = rnd.nextFloat() * 0.3f; s->mix2 = rnd.nextFloat() * 0.5f; s->osc2Mode = rnd.nextInt (3);
                s->filtType = (Instrument::FilterType) rnd.nextInt (7); s->cutoff = 40.0f * std::pow (400.0f, rnd.nextFloat()); s->reso = rnd.nextFloat(); s->fltEnv = rnd.nextFloat() * 2.0f - 1.0f; s->vaFilt = rnd.nextInt (7);
                s->uniVoices = 1 + rnd.nextInt (8); s->wave = (Instrument::Wave) rnd.nextInt (5); s->wtTable = rnd.nextInt (16); s->grSource = rnd.nextInt (7);
                s->adPartials = 1 + rnd.nextInt (64); s->lfoDepth = rnd.nextFloat(); s->lfoTarget = (Instrument::LfoTarget) rnd.nextInt (8); s->lfo2Depth = rnd.nextFloat(); s->lfo2Target = rnd.nextInt (10);
                s->fmAmount = rnd.nextFloat() * 0.5f; s->vaChorus = rnd.nextFloat() * 0.5f; s->drive = rnd.nextFloat() * 0.5f; s->glide = rnd.nextFloat() * 0.2f;
                in.lySnd[(size_t) layerSlotOf (e)] = s;
            }
            const int note = 28 + rnd.nextInt (60);
            const auto x = vaRenderInst (in, note, 0.4, 1.2);
            const float pk = vaPeak (x), tail = ftRms (x, 1.0, 1.15);
            worst = juce::jmax (worst, pk);
            if (! vaFiniteBounded (x, 6.0f) || tail > 1.0e-3f) { ++badCount; if (first.isEmpty()) first = "setting " + juce::String (t) + " note " + juce::String (note) + " peak " + juce::String (pk, 2) + " tail " + juce::String (tail, 4); }
        }
        log << "layers: 40 random settings of layers, sounds, levels and balances on random notes: largest peak " << juce::String (worst, 2) << ", " << badCount << " not finite / too loud / still sounding after the release (want 0)" << (first.isEmpty() ? "" : " first: " + first) << (badCount == 0 ? "" : "  FAIL") << "\n";
    }

    // ---- the layers on the synth page (0.3.192): any model, at most five, the same one more than once; add, remove, choose, mix, models; one undo step each; saved with the song
    {
        juce::StringArray bad;
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        s.initEmpty();
        auto pnl = std::make_unique<SynthPanel> (s);
        SynthPanel& p = *pnl;
        p.setInstrument (0);
        p.setBounds (0, 0, 1300, 900);
        auto& in = s.instruments[0];
        auto json = [] (const Instrument& i) { return juce::JSON::toString (Song::instrumentToVar (i, false), true); };
        auto cut = [&in] (int k) { return layers::sound (in, k).cutoff; };
        if (in.engine != 4) bad.add ("a new synth is not the default synth (VA)");
        p.testSetEngine (1);
        if (in.engine != 1) bad.add ("the model of a new synth cannot be changed");
        if (! p.testPopDial ("FILTER", "Cutoff", 1234.0)) bad.add ("no cutoff dial");
        const auto single = json (in);
        if (p.removeLayer (0)) bad.add ("the only layer could be removed");
        p.setLayerMix (0, 0, 1.0f);
        if (layers::isStack (in)) bad.add ("an unchanged mix made layers");
        if (p.addLayer (4) != 1 || ! layers::isStack (in) || layers::count (in) != 2 || p.layerIndex() != 1 || p.modelShown() != 4) bad.add ("adding a VA layer");
        if (layers::sound (in, 0).engine != 1 || std::abs (cut (0) - 1234.0f) > 1.0f) bad.add ("the first layer did not keep the sound");
        p.undo();
        if (json (in) != single) bad.add ("undo of an added layer does not bring the single synth back");
        p.redo();
        if (! layers::isStack (in) || layers::count (in) != 2) bad.add ("redo of an added layer");
        if (p.addLayer (1) != 2 || layers::sound (in, 2).engine != 1 || layers::sound (in, 0).engine != 1) bad.add ("a model cannot be used twice");
        const float c0 = cut (2);
        if (! p.testPopDial ("FILTER", "Cutoff", 2000.0)) bad.add ("no cutoff dial on a layer");
        if (std::abs (cut (2) - 2000.0f) > 2.0f || std::abs (cut (0) - 1234.0f) > 1.0f) bad.add ("a dial did not change only the chosen layer");
        p.selectLayer (0);
        if (p.layerIndex() != 0 || p.modelShown() != 1) bad.add ("choosing a layer");
        p.undo();
        if (std::abs (cut (2) - c0) > 1.0f || std::abs (cut (0) - 1234.0f) > 1.0f || p.layerIndex() != 2) bad.add ("undo does not go to the layer the dial belonged to (cutoffs " + juce::String (cut (0)) + " / " + juce::String (cut (2)) + ")");
        p.redo();
        if (std::abs (cut (2) - 2000.0f) > 2.0f) bad.add ("redo of a layer's dial");
        if (p.addLayer (2) != 3 || p.addLayer (3) != 4 || layers::count (in) != 5) bad.add ("five layers");
        if (p.addLayer (0) != -1 || p.addLayer (-1) != -1 || layers::count (in) != 5) bad.add ("a sixth layer was made");
        const auto five = json (in);
        if (! p.removeLayer (3) || layers::count (in) != 4 || layers::used (in, 3)) bad.add ("removing a layer");
        p.undo();
        if (json (in) != five) bad.add ("undo of a removed layer");
        p.redo();
        p.selectLayer (2);
        if (p.addLayer (-1) != 3 || layers::sound (in, 3).engine != 1 || std::abs (cut (3) - 2000.0f) > 2.0f) bad.add ("a copy of the chosen layer");
        // another model for one layer only; the model that was left is remembered
        p.selectLayer (0);
        p.testSetEngine (3);
        if (layers::sound (in, 0).engine != 3 || layers::sound (in, 2).engine != 1 || in.engine != 5) bad.add ("another model for one layer");
        p.testSetEngine (1);
        if (std::abs (cut (0) - 1234.0f) > 1.0f) bad.add ("the sound of the model that was left did not come back");
        // how notes are taken belongs to the synth, the glide to the layer
        p.testPickPage (3); p.setBounds (0, 0, 1300, 901); p.setBounds (0, 0, 1300, 900);
        if (! p.testPopDial ("PLAY", "Voices", 4.0) || in.playVoices != 4 || layers::sound (in, 0).playVoices != 0) bad.add ("the voice limit does not belong to the whole synth");
        if (! p.testPopDial ("PLAY", "Glide", 0.2) || std::abs (layers::sound (in, 0).glide - 0.2f) > 0.01f || layers::sound (in, 2).glide != 0.0f) bad.add ("the glide does not belong to the layer");
        p.testPickPage (0);
        // the mix
        p.setLayerMix (0, 1, 0.2f); p.setLayerMix (0, 1, 0.4f);
        if (std::abs (in.lyPan[0] - 0.4f) > 1.0e-4f) bad.add ("balance of a layer");
        p.undo();
        if (in.lyPan[0] != 0.0f) bad.add ("one drag of the balance is not one undo step");
        p.setLayerMix (1, 0, 0.5f); p.setLayerMix (1, 2, 7.0f); p.setLayerMix (1, 3, 0.25f);
        if (std::abs (in.lyLevel[1] - 0.5f) > 1.0e-4f || std::abs (in.lyTune[1] - 7.0f) > 1.0e-4f || std::abs (in.lySend[1] - 0.25f) > 1.0e-4f) bad.add ("level, tuning or send of a layer");
        p.setLayerOn (1, false);
        if (in.lyMode[1] != 0) bad.add ("switching a layer off");
        p.setLayerOn (1, true);
        p.soloLayer (2);
        for (int k = 0; k < 5; ++k) if (layers::used (in, k) && (in.lyMode[k] != 0) != (k == 2)) bad.add ("solo, layer " + juce::String (k));
        p.soloLayer (2);
        for (int k = 0; k < 5; ++k) if (layers::used (in, k) && in.lyMode[k] == 0) bad.add ("the second solo click, layer " + juce::String (k));
        // saved with the song
        {
            const Instrument back = Song::instrumentFromVar (juce::JSON::parse (juce::JSON::toString (Song::instrumentToVar (in, false))));
            if (layers::count (back) != layers::count (in) || vaRenderInst (back, 57, 0.4, 0.7) != vaRenderInst (in, 57, 0.4, 0.7)) bad.add ("five layers do not come back from a saved song");
            for (int k = 0; k < 5; ++k) if (layers::used (back, k) != layers::used (in, k) || (layers::used (in, k) && layers::sound (back, k).engine != layers::sound (in, k).engine)) bad.add ("layer " + juce::String (k) + " after loading");
        }
        // back to one plain layer: a single synth again
        for (int k = 4; k >= 1; --k) if (layers::used (in, k)) p.removeLayer (k);
        if (layers::isStack (in) && layers::count (in) != 1) bad.add ("removing down to one layer");
        if (layers::isStack (in)) { p.setLayerMix (0, 0, 0.9f); p.setLayerMix (0, 0, 1.0f); p.addLayer (0); p.removeLayer (p.layerIndex()); }
        if (layers::isStack (in) || in.engine != 1 || std::abs (in.cutoff - 1234.0f) > 1.0f || in.playVoices != 4) bad.add ("one plain layer is not a single synth again (engine " + juce::String (in.engine) + ")");
        const auto plainAgain = json (in);
        p.setLayerMix (0, 0, 0.7f);
        if (! layers::isStack (in) || std::abs (in.lyLevel[0] - 0.7f) > 1.0e-4f) bad.add ("the mix of a single synth does not make it a layer");
        p.undo();
        if (json (in) != plainAgain) bad.add ("undo of the mix of a single synth");
        log << "layers: the synth page: a new synth is the default synth and changes its model; layers of any model (twice the same too), at most five, added, copied, removed and chosen; dials, models and the mix act on one layer (the voice limit on the synth); each is one undo step; saved with the song; one plain layer is a single synth again" << fail (bad) << "\n";
    }

    // ---- the rack at the left and the pop-out windows of the screens (0.3.192)
    {
        juce::StringArray bad;
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        s.initEmpty();
        auto eh = std::make_unique<Engine> (s);
        auto svp = std::make_unique<SampleView> (s, *eh);
        SampleView& sv = *svp;
        auto& in = s.instruments[0];
        { const juce::ScopedLock sl (s.lock); in = defaultSynth (1); }
        sv.setInstrument (0);
        auto& rack = sv.testRack();
        for (int n = 1; n <= 5; ++n)
        {
            if (n > 1) rack.onAdd (n % 5);
            for (int h : { 520, 640, 900, 1300 })
            {
                sv.setBounds (0, 0, 1180, h);
                const juce::String who = juce::String (n) + " layers, " + juce::String (h) + " high: ";
                if (rack.testCards() != n) bad.add (who + juce::String (rack.testCards()) + " cards");
                if (! rack.testLayoutClean()) bad.add (who + "a part of the rack is cut off or the cards overlap");
                if (rack.testRect (LayerRack::Add, -1).isEmpty() != (n == 5)) bad.add (who + "the add card");
                if (rack.testRect (LayerRack::Stack, -1).isEmpty()) bad.add (who + "no stack presets button");
                if (sv.testWave().getX() < sv.testRackPort().getRight() - 1) bad.add (who + "the picture overlaps the rack");
            }
        }
        sv.setBounds (0, 0, 1180, 900);
        rack.testClick (LayerRack::Card, 0);
        if (sv.testSynth().layerIndex() != 0 || sv.testWave().layer != 0) bad.add ("a click on a card does not choose the layer");
        rack.testClick (LayerRack::Level, 0, 0.25f);
        if (std::abs (in.lyLevel[0] - 0.25f) > 0.02f) bad.add ("the level bar: " + juce::String (in.lyLevel[0]));
        rack.testClick (LayerRack::Pan, 0, 1.0f);
        if (std::abs (in.lyPan[0] - 1.0f) > 0.02f) bad.add ("the balance slider: " + juce::String (in.lyPan[0]));
        rack.testClick (LayerRack::Tune, 0, 0.75f);
        if (std::abs (in.lyTune[0] - 12.0f) > 1.0f) bad.add ("the tuning slider: " + juce::String (in.lyTune[0]));
        rack.testClick (LayerRack::Send, 0, 0.5f);
        if (std::abs (in.lySend[0] - 0.5f) > 0.05f) bad.add ("the send slider: " + juce::String (in.lySend[0]));
        rack.testClick (LayerRack::Power, 0);
        if (in.lyMode[0] != 0) bad.add ("the power button");
        rack.testClick (LayerRack::Power, 0);
        rack.testClick (LayerRack::Solo, 1);
        if (in.lyMode[1] == 0 || in.lyMode[0] != 0) bad.add ("the solo button");
        rack.testClick (LayerRack::Solo, 1);
        rack.onModel (2, 4);
        if (layers::sound (in, 2).engine != 4 || sv.testSynth().layerIndex() != 2) bad.add ("the model box of a card");
        rack.testClick (LayerRack::Remove, 4);
        if (layers::count (in) != 4 || rack.testCards() != 4) bad.add ("the remove cross");
        for (int i = 0; i < LayerChooser::kTiles; ++i) if (LayerChooser::modelOf (i) != (i < 5 ? i : i == 5 ? 7 : -1)) bad.add ("the chooser tiles");   // (tile 6: the vowel engine)

        // the pop-out windows: every screen of every model
        juce::String counts;
        for (int eng = 0; eng < 5; ++eng)
        {
            { const juce::ScopedLock sl (s.lock); in = defaultSynth (eng); }
            sv.setInstrument (0);
            counts << (eng == 0 ? "" : "; ") << layers::modelName (eng) << " ";
            for (int tile = 1; tile <= 5; ++tile)
                for (auto size : { juce::Point<int> (1180, 640), juce::Point<int> (1500, 950) })
                {
                    sv.closePopout();
                    sv.setBounds (0, 0, size.x, size.y);
                    sv.testOpenPopout (tile);
                    const juce::String who = juce::String (layers::modelName (eng)) + " screen " + juce::String (tile) + " at " + juce::String (size.x) + ": ";
                    auto* po = sv.testPopout();
                    if (po == nullptr) { bad.add (who + "no window"); continue; }
                    if (! sv.getLocalBounds().contains (po->testCard())) bad.add (who + "the window is bigger than the page");
                    const int shown = po->settings().testPopShown();
                    if (size.x == 1500) counts << (tile == 1 ? "" : "/") << shown;
                    if (shown < 3) bad.add (who + "only " + juce::String (shown) + " settings");
                    if (po->settings().testPopOutside() > 0) bad.add (who + juce::String (po->settings().testPopOutside()) + " settings outside / too small");
                    if (po->settings().testOverlaps() > 0) bad.add (who + juce::String (po->settings().testOverlaps()) + " settings overlap");
                    if (po->settings().testPopBoxOverlaps() > 0) bad.add (who + juce::String (po->settings().testPopBoxOverlaps()) + " boxes overlap or stand outside");
                    if (po->picture().getWidth() < 400 || po->picture().getHeight() < 100) bad.add (who + "the picture is " + juce::String (po->picture().getWidth()) + " x " + juce::String (po->picture().getHeight()));
                }
        }
        // a dial in the window changes the sound, the page can undo it; the envelope bends have dials there; Esc closes
        sv.closePopout();
        { const juce::ScopedLock sl (s.lock); in = defaultSynth (1); }
        sv.setInstrument (0); sv.setBounds (0, 0, 1300, 800);
        sv.testOpenPopout (2);
        const float before = in.cutoff;
        if (sv.testPopout() == nullptr || ! sv.testPopout()->settings().testPopDial ("FILTER", "Cutoff", 900.0) || std::abs (in.cutoff - 900.0f) > 1.0f) bad.add ("a dial of the filter window");
        if (! sv.testSynth().canUndo()) bad.add ("a change in a window makes no undo step");
        sv.testSynth().undo();
        if (std::abs (in.cutoff - before) > 1.0f || sv.testPopout() == nullptr) bad.add ("undo with a window open");
        sv.testOpenPopout (3);
        if (sv.testPopout() == nullptr || ! sv.testPopout()->settings().testPopDial ("ENV SHAPE", "A bend", 0.5) || std::abs (in.envCurveA - 0.5f) > 0.01f) bad.add ("the bend dial of the envelope window");
        if (! sv.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)) || sv.testPopout() != nullptr) bad.add ("Esc does not close the window");
        if (sv.testWave().paused) bad.add ("the picture of the page stays still after the window closed");
        { const juce::String ring = sv.testOrbitRing(); if (ring != "ok") bad.add ("Orbit Desk ring: " + ring); }   // 0.3.244
        { const juce::String mouth = sv.testMouth(); if (mouth != "ok") bad.add ("the mouth: " + mouth); }         // 0.3.254
        { const juce::String lens = sv.testLens(); if (lens != "ok") bad.add ("the Granular page: " + lens); }      // 0.3.257
        {   // 0.3.245: the wavetable picture is drawn as it sounds: no warp = the frame itself, mirror = the same both ways, pulse width = silent at the end, fold = folded peaks
            Instrument w = defaultSynth (1); w.wtTable = 0; w.wtPos = 0.0f; w.wtMixB = 0.0f; w.wtWarp = 0.0f; w.wtWarp2 = 0.0f; w.wtFold = 0.0f; w.wtStep = 0;
            std::vector<float> c; const int n = 256;
            const float* f0 = SynthTables::get().frameFor (nullptr, 0, 0, 0);
            synscr::wtCycle (w, 0.0f, n, c);
            float err = 0.0f; for (int i = 0; i < n; ++i) err = juce::jmax (err, std::abs (c[(size_t) i] - f0[(size_t) (i * SynthTables::kSize / n)]));
            if (err > 1.0e-3f) bad.add ("wavetable picture: no warp is not the frame (" + juce::String (err, 4) + ")");
            w.wtWarpMode = 5; w.wtWarp = 0.6f; synscr::wtCycle (w, 0.0f, n, c);
            err = 0.0f; for (int i = 1; i < n; ++i) err = juce::jmax (err, std::abs (c[(size_t) i] - c[(size_t) (n - i)]));
            if (err > 0.02f) bad.add ("wavetable picture: mirror is not symmetric (" + juce::String (err, 3) + ")");
            w.wtWarpMode = 8; w.wtWarp = 0.5f; synscr::wtCycle (w, 0.0f, n, c);
            if (std::abs (c[(size_t) (n * 9 / 10)]) > 1.0e-6f) bad.add ("wavetable picture: pulse width does not go silent");
            w.wtWarp = 0.0f; w.wtFold = 0.8f; synscr::wtCycle (w, 0.0f, n, c);
            const float g = (1.0f + 0.8f * 5.0f) * juce::MathConstants<float>::halfPi, x = f0[(size_t) (n / 4 * SynthTables::kSize / n)];
            if (std::abs (c[(size_t) (n / 4)] - std::sin (x * g)) > 1.0e-3f) bad.add ("wavetable picture: the fold is not the engine's");
        }
        // 0.3.210: "Modulate with" from the menu of a setting makes a row of the matrix (amount 0.5), the same choice again takes it away, an unknown setting is refused
        {
            { const juce::ScopedLock sl (s.lock); in = defaultSynth (1); }
            sv.setInstrument (0);
            auto rows = [&in] { int n = 0; for (int r = 0; r < Instrument::kMods; ++r) if (in.mmSrc[r] != 0 && in.mmDst[r] != 0) ++n; return n; };
            if (! sv.testSynth().testToggleMod (modsys::SrcLfo1, "FILTER", "Cutoff") || rows() != 1 || in.mmSrc[0] != modsys::SrcLfo1 || in.mmDst[0] != modsys::DstCut1 || std::abs (in.mmAmt[0] - 0.5f) > 0.001f) bad.add ("modulate with: the row is not made");
            sv.testSynth().testToggleMod (modsys::SrcEnv2, "WAVETABLE", "Position");
            if (rows() != 2) bad.add ("modulate with: a second row");
            sv.testSynth().testToggleMod (modsys::SrcLfo1, "FILTER", "Cutoff");
            if (rows() != 1 || in.mmSrc[0] != 0) bad.add ("modulate with: the same choice again does not take the row away");
            if (sv.testSynth().testToggleMod (modsys::SrcLfo1, "FILTER", "Env time")) bad.add ("modulate with: a setting that cannot be modulated");
            { const juce::ScopedLock sl (s.lock); in = defaultSynth (1); }
            sv.setInstrument (0);
        }
        // a click on a screen opens it, a drag does not
        {
            WaveDisplay& wd = sv.testWave();
            auto event = [&wd] (juce::Point<float> at, juce::Point<float> down)
            { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &wd, &wd, juce::Time::getCurrentTime(), down, juce::Time::getCurrentTime(), 1, at != down); };
            const auto tl = wd.testTiles();
            const juce::Rectangle<float> panels[5] = { tl.src, tl.flt, tl.amp, tl.mod, tl.out };
            for (int i = 0; i < 5; ++i)
            {
                sv.closePopout();
                const juce::Point<float> at (panels[i].getCentreX(), panels[i].getY() + 8.0f);   // (the title of the screen)
                wd.mouseDown (event (at, at)); wd.mouseUp (event (at, at));
                if (sv.testPopout() == nullptr || sv.testPopout()->screen() != i + 1) bad.add ("a click on screen " + juce::String (i + 1) + " does not open it");
            }
            sv.closePopout();
            const juce::Point<float> from = panels[1].getCentre(), to = from + juce::Point<float> (40.0f, -12.0f);
            wd.mouseDown (event (from, from)); wd.mouseDrag (event (to, from)); wd.mouseUp (event (to, from));
            if (sv.testPopout() != nullptr) bad.add ("a drag on a screen opened it");
        }
        // with layers: the window belongs to the chosen layer; another instrument closes it
        sv.testSynth().addLayer (1);
        sv.testSynth().selectLayer (1);
        sv.testOpenPopout (2);
        const float first = layers::sound (in, 0).cutoff;
        if (sv.testPopout() == nullptr || ! sv.testPopout()->settings().testPopDial ("FILTER", "Cutoff", 650.0) || std::abs (layers::sound (in, 1).cutoff - 650.0f) > 1.0f || layers::sound (in, 0).cutoff != first) bad.add ("the window of a layer");
        { const juce::ScopedLock sl (s.lock); s.instruments.push_back (defaultSynth (0)); }
        sv.setInstrument (1);
        if (sv.testPopout() != nullptr) bad.add ("another instrument does not close the window");
        log << "layers: the rack (1 - 5 cards at four heights; choose, level, balance, tuning, send, power, solo, model, remove) and the pop-out windows (every screen of every model at two sizes; settings shown " << counts
            << "): they change the chosen layer, undo works, Esc and another instrument close them, a click opens a screen and a drag does not" << fail (bad) << "\n";
    }

    // ---- fatten works on a layered synth: it thickens the layers that are on (only raises, twice does the same as once)
    {
        juce::StringArray bad;
        Instrument a = layersWith ({ 1, 2, 3 });
        { auto off = std::make_shared<Instrument> (layerDefaultSound (0)); a.lySnd[3] = off; a.lyMode[3] = 0; }
        const auto untouched = a.lySnd[3];
        const bool c1 = fattenInstrument (a, 1.0f); const Instrument once = a; const bool c2 = fattenInstrument (a, 1.0f);
        auto snd = [] (const Instrument& i, int e) -> const Instrument& { return *i.lySnd[(size_t) layerSlotOf (e)]; };
        if (! c1) bad.add ("fatten changed nothing");
        if (c2 || snd (once, 1).uniVoices != snd (a, 1).uniVoices || snd (once, 2).grLayers != snd (a, 2).grLayers || snd (once, 3).adFat != snd (a, 3).adFat || snd (once, 1).gain != snd (a, 1).gain) bad.add ("fatten twice is not the same as once");
        if (snd (once, 1).uniVoices < 2 || snd (once, 2).grLayers < 2 || snd (once, 3).adFat < 0.5f) bad.add ("fatten did not thicken the wavetable, granular and additive layers");
        if (once.lySnd[3] != untouched) bad.add ("fatten changed the sound of a layer that is off");
        log << "layers: fatten thickens the layers that are on (wavetable voices " << snd (once, 1).uniVoices << ", grain layers " << snd (once, 2).grLayers << ", additive fat " << juce::String (snd (once, 3).adFat, 2) << "), leaves the others and twice does the same as once" << fail (bad) << "\n";
    }
    return log;
}

// ---- the modulation matrix (0.3.125)
static void mmRow (Instrument& in, int k, int src, int dst, float amt, int via = 0) { in.mmSrc[k] = src; in.mmDst[k] = dst; in.mmAmt[k] = amt; in.mmVia[k] = via; }

inline juce::String runModTests()
{
    using namespace modsys;
    juce::String log;
    auto fail = [] (juce::StringArray& bad) { return bad.isEmpty() ? juce::String() : "  FAIL: " + bad.joinIntoString (" | "); };
    auto sine = [] { Instrument a = defaultSynth (0); a.wave = Instrument::Sine; a.attack = 0.002f; a.sustain = 1.0f; a.release = 0.05f; a.gain = 0.6f; a.filtType = Instrument::FilterOff; return a; };
    auto fseries = [] (const std::vector<float>& x, double t0, double t1, double step)
    {
        std::vector<double> f;
        for (double t = t0; t + step <= t1; t += step) f.push_back (vaFreq (x, (size_t) (t * 44100.0), (size_t) ((t + step) * 44100.0)));
        return f;
    };
    auto spread = [] (const std::vector<double>& f) { double lo = 1.0e9, hi = 0.0; for (double v : f) if (v > 0.0) { lo = juce::jmin (lo, v); hi = juce::jmax (hi, v); } return hi > 0.0 ? hi / lo : 0.0; };
    auto transitions = [] (const std::vector<double>& f)
    {
        double lo = 1.0e9, hi = 0.0; for (double v : f) if (v > 0.0) { lo = juce::jmin (lo, v); hi = juce::jmax (hi, v); }
        const double mid = 0.5 * (lo + hi); int n = 0; for (size_t i = 1; i < f.size(); ++i) if ((f[i - 1] > mid) != (f[i] > mid)) ++n;
        return n;
    };

    // ---- rows that do nothing change nothing; no row at all is what it always was
    {
        juce::StringArray bad;
        Instrument a = sine(), b = a;
        mmRow (b, 0, SrcMacro1, DstPitch, 0.0f); mmRow (b, 1, SrcNone, DstPitch, 0.5f); mmRow (b, 2, SrcMacro1, DstNone, 0.5f); b.macro[0] = 1.0f;
        if (vaRenderInst (a, 60, 0.5, 0.8) != vaRenderInst (b, 60, 0.5, 0.8)) bad.add ("an empty row changed the sound");
        Instrument c = a; mmRow (c, 0, SrcMacro1, DstPitch, 0.5f); c.macro[0] = 1.0f;
        if (vaRenderInst (a, 60, 0.5, 0.8) == vaRenderInst (c, 60, 0.5, 0.8)) bad.add ("a real row changed nothing");
        const auto r1 = vaRenderInst (c, 60, 0.5, 0.8), r2 = vaRenderInst (c, 60, 0.5, 0.8);
        if (r1 != r2) bad.add ("the same instrument with a matrix sounds different twice");
        log << "mod: empty rows change nothing, a real row does, and a matrix renders the same twice" << fail (bad) << "\n";
    }

    // ---- the sources, one by one
    juce::String srcLine; juce::StringArray badSrc;
    {
        // macro -> level (amount -1 at macro 0.5 = half the level)
        { Instrument a = sine(), b = a; mmRow (b, 0, SrcMacro1, DstLevel, -1.0f); b.macro[0] = 0.5f;
          const float r = ftRms (vaRenderInst (b, 60, 0.6, 0.9), 0.2, 0.5) / ftRms (vaRenderInst (a, 60, 0.6, 0.9), 0.2, 0.5);
          srcLine << "macro -> level " << juce::String (r, 2) << " (want 0.5), "; if (std::abs (r - 0.5f) > 0.05f) badSrc.add ("macro -> level " + juce::String (r, 2)); }
        // envelope -> filter cutoff: bright at the start of the note, dark after the decay
        { Instrument a = sine(); a.wave = Instrument::Saw; a.filtType = Instrument::LowPass; a.cutoff = 120.0f; a.reso = 0.1f; a.meA[0] = 0.002f; a.meD[0] = 0.15f; a.meS[0] = 0.0f; mmRow (a, 0, SrcEnv1, DstCut1, 1.0f);
          const auto x = vaRenderInst (a, 36, 1.0, 1.3);
          auto bright = [&] (double t0, double t1) { double d = 0.0, e = 0.0; for (size_t i = (size_t) (t0 * 44100.0) + 1; i < (size_t) (t1 * 44100.0) && i < x.size(); ++i) { const double df = x[i] - x[i - 1]; d += df * df; e += (double) x[i] * x[i]; } return std::sqrt (d / juce::jmax (1.0e-12, e)); };
          const double early = bright (0.01, 0.05), late = bright (0.7, 0.95);
          srcLine << "env -> cutoff brightness " << juce::String (early / late, 1) << "x early, "; if (! (early > 1.8 * late)) badSrc.add ("env -> cutoff: early " + juce::String (early, 3) + " late " + juce::String (late, 3)); }
        // env sustain level: pitch follows the sustain (0.6 x 0.1 x 12 semitones)
        { Instrument a = sine(), b = a; b.meA[0] = 0.002f; b.meD[0] = 0.05f; b.meS[0] = 0.6f; mmRow (b, 0, SrcEnv1, DstPitch, 0.1f);
          const double r = vaFreq (vaRenderInst (b, 69, 0.8, 1.0), (size_t) (0.4 * 44100), (size_t) (0.6 * 44100)) / vaFreq (vaRenderInst (a, 69, 0.8, 1.0), (size_t) (0.4 * 44100), (size_t) (0.6 * 44100));
          const double want = std::exp2 (0.06);
          srcLine << "env sustain " << juce::String (r, 3) << " (want " << juce::String (want, 3) << "), "; if (std::abs (r - want) > 0.01) badSrc.add ("env sustain " + juce::String (r, 3)); }
        // free LFO as vibrato; the tempo sync: one step slower is half as many changes
        { Instrument a = sine(); a.mlShape[0] = ShSine; a.mlRate[0] = 5.0f; mmRow (a, 0, SrcLfo3, DstPitch, 0.05f);
          const double sp = spread (fseries (vaRenderInst (a, 69, 1.4, 1.6), 0.2, 1.4, 0.04));
          srcLine << "LFO 3 vibrato " << juce::String (sp, 3) << "x, "; if (sp < 1.04) badSrc.add ("LFO 3 vibrato spread " + juce::String (sp, 3));
          Instrument q = sine(); q.mlShape[0] = ShSquare; mmRow (q, 0, SrcLfo3, DstPitch, 0.1f);
          Instrument qHz = q; qHz.mlRate[0] = 3.0f;
          Instrument q4 = q; q4.mlSync[0] = 4;   // 1/4 note
          Instrument q2 = q; q2.mlSync[0] = 5;   // 1/2 note
          const int nHz = transitions (fseries (vaRenderInst (qHz, 69, 1.6, 1.8), 0.1, 1.7, 0.02)), n4 = transitions (fseries (vaRenderInst (q4, 69, 1.6, 1.8), 0.1, 1.7, 0.02)), n2 = transitions (fseries (vaRenderInst (q2, 69, 1.6, 1.8), 0.1, 1.7, 0.02));
          srcLine << "square at 3 Hz " << nHz << " changes in 1.6 s (want about 9), 1/4 note " << n4 << " against 1/2 note " << n2 << ", ";
          if (nHz < 7 || nHz > 11) badSrc.add ("square 3 Hz: " + juce::String (nHz) + " changes");
          if (! (n4 >= n2 + 2 && std::abs (n4 - 2 * n2) <= 3)) badSrc.add ("tempo sync: 1/4 gives " + juce::String (n4) + " changes, 1/2 gives " + juce::String (n2)); }
        // a drawn curve played once: a rising ramp lifts the pitch for one second, then the last value stays
        { Instrument a = sine(); a.mlShape[0] = ShDrawn; a.mlMode[0] = 1; a.mlRate[0] = 1.0f; for (int i = 0; i < kCurve; ++i) a.mlCurve[0][(size_t) i] = -1.0f + 2.0f * (float) i / (float) (kCurve - 1);
          mmRow (a, 0, SrcLfo3, DstPitch, 0.1f);
          const auto x = vaRenderInst (a, 69, 2.2, 2.4);
          auto fa = [&] (double t) { return vaFreq (x, (size_t) ((t - 0.02) * 44100), (size_t) ((t + 0.02) * 44100)); };
          const double f1 = fa (0.15), f2 = fa (0.5), f3 = fa (0.85), h1 = fa (1.4), h2 = fa (2.1);
          srcLine << "drawn ramp once " << juce::String (f1, 0) << " < " << juce::String (f2, 0) << " < " << juce::String (f3, 0) << " Hz, then " << juce::String (h1, 0) << " = " << juce::String (h2, 0) << ", ";
          if (! (f1 < f2 && f2 < f3 && f3 < 0.995 * h1 + 5.0 && std::abs (h1 - h2) < 0.006 * h1)) badSrc.add ("drawn ramp once"); }
        // the loud voice follows itself: pitch rises with the follower
        { Instrument a = sine(), b = a; mmRow (b, 0, SrcFollow, DstPitch, 1.0f);
          const double r = vaFreq (vaRenderInst (b, 69, 0.8, 1.0), (size_t) (0.3 * 44100), (size_t) (0.5 * 44100)) / vaFreq (vaRenderInst (a, 69, 0.8, 1.0), (size_t) (0.3 * 44100), (size_t) (0.5 * 44100));
          srcLine << "follower -> pitch " << juce::String (r, 2) << "x, "; if (r < 1.2) badSrc.add ("follower -> pitch " + juce::String (r, 2)); }
        // velocity (full: +half an octave), key (a note above middle C is a little sharper), via (a macro scales the amount)
        { Instrument a = sine(), b = a; mmRow (b, 0, SrcVel, DstPitch, 0.5f);
          const double r = vaFreq (vaRenderInst (b, 69, 0.8, 1.0), 20000, 30000) / vaFreq (vaRenderInst (a, 69, 0.8, 1.0), 20000, 30000);
          srcLine << "velocity " << juce::String (r, 2) << "x, "; if (r < 1.2) badSrc.add ("velocity " + juce::String (r, 2));
          Instrument k = sine(); mmRow (k, 0, SrcKey, DstPitch, 0.5f);
          const double hi = vaFreq (vaRenderInst (k, 72, 0.8, 1.0), 20000, 30000) / vaFreq (vaRenderInst (sine(), 72, 0.8, 1.0), 20000, 30000), lo = vaFreq (vaRenderInst (k, 48, 0.8, 1.0), 20000, 30000) / vaFreq (vaRenderInst (sine(), 48, 0.8, 1.0), 20000, 30000);
          srcLine << "key " << juce::String (lo, 3) << " / " << juce::String (hi, 3) << " (want 0.933 / 1.072), "; if (std::abs (hi - std::exp2 (0.1)) > 0.015 || std::abs (lo - std::exp2 (-0.1)) > 0.015) badSrc.add ("key " + juce::String (lo, 3) + " / " + juce::String (hi, 3));
          Instrument v0 = sine(); mmRow (v0, 0, SrcMacro1, DstPitch, 0.5f, SrcMacro2); v0.macro[0] = 1.0f; v0.macro[1] = 0.0f;
          Instrument v1 = v0; v1.macro[1] = 1.0f;
          const double base = vaFreq (vaRenderInst (sine(), 69, 0.8, 1.0), 20000, 30000), r0 = vaFreq (vaRenderInst (v0, 69, 0.8, 1.0), 20000, 30000) / base, r1 = vaFreq (vaRenderInst (v1, 69, 0.8, 1.0), 20000, 30000) / base;
          srcLine << "via " << juce::String (r0, 3) << " with the scaling macro at 0, " << juce::String (r1, 3) << " at 1";
          if (std::abs (r0 - 1.0) > 0.01 || r1 < 1.3) badSrc.add ("via " + juce::String (r0, 3) + " / " + juce::String (r1, 3)); }
        // random: every note gets its own value
        { Instrument a = sine(); mmRow (a, 0, SrcRand, DstPitch, 0.5f);
          auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 256, 2);
          s.instruments.push_back (a); s.tracks[1].inst = 1;
          for (int k = 0; k < 4; ++k) { s.patterns[0].at (k * 8, 1) = { 69, 1, kNone, 0, 0 }; }
          const auto x = ftRender (s, 2.2, {}, -1, nullptr);
          std::vector<double> f; for (int k = 0; k < 4; ++k) f.push_back (vaFreq (x, (size_t) ((k * 0.5 + 0.2) * 44100), (size_t) ((k * 0.5 + 0.45) * 44100)));
          const double sp2 = spread (f);
          srcLine << ", random: four notes differ by up to " << juce::String (sp2, 2) << "x"; if (sp2 < 1.04) badSrc.add ("random gives the same value to every note (" + juce::String (sp2, 3) + ")"); }
        log << "mod: sources: " << srcLine << fail (badSrc) << "\n";
    }

    // ---- every destination moves the sound (a Layers instrument with the five layers on, each sound with the same matrix row and a macro at 1 as the source). Filter 2 and the five layer levels were
    //      the flat Layers engine of 0.3.124 - 0.3.127: no engine has them now (the destinations stay so old songs load), so they are left out.
    {
        juce::StringArray bad;
        auto rich = [] (int e, Instrument& s)
        {
            s.attack = 0.002f; s.sustain = 1.0f; s.release = 0.05f; s.gain = 0.5f; s.macro[0] = 1.0f; s.uniVoices = 1;
            s.filtType = Instrument::LowPass; s.cutoff = 1500.0f; s.reso = 0.3f;
            if (e == 0) { s.wave = Instrument::Square; s.pulseW = 0.5f; s.mix2 = 0.3f; s.wave2 = Instrument::Saw; s.subLevel = 0.3f; s.noiseLevel = 0.2f; s.drive = 0.1f; s.fmAmount = 0.2f; }
            if (e == 1) { s.wtWarpMode = 1; s.wtWarp = 0.3f; s.wtTableB = 7; s.wtPosB = 0.3f; s.wtMixB = 0.4f; }
            if (e == 2) { s.grSource = 1; }
            if (e == 3) { s.adShape = 1; s.adShapeB = 2; s.adMorph = 0.3f; s.adPeakAmt = 0.5f; s.adPeak = 0.4f; s.adBright = 0.5f; }
            if (e == 4) { s.wave = Instrument::Saw; s.vaFilt = 0; s.mix2 = 0.2f; s.drive = 0.1f; s.fmAmount = 0.2f; }
        };
        Instrument r = layersWith ({ 0, 1, 2, 3, 4 }, rich);
        for (int k = 0; k < 5; ++k) r.lyLevel[k] = 0.6f;
        const auto base = vaRenderInst (r, 60, 0.6, 0.8);
        if (vaRenderInst (r, 60, 0.6, 0.8) != base) bad.add ("the rich instrument does not render the same twice");
        const float baseRms = ftRms (base, 0.1, 0.5);
        int worked = 0, tried = 0;
        for (int d = DstPitch; d < DstCount; ++d)
        {
            if (d == DstCut2 || d == DstReso2 || (d >= DstLy1 && d <= DstLy5)) continue;
            ++tried;
            Instrument m = r;
            for (int e = 0; e < 5; ++e) { const auto k = (size_t) layerSlotOf (e); auto c = std::make_shared<Instrument> (*m.lySnd[k]); mmRow (*c, 0, SrcMacro1, d, (d == DstLevel || d >= DstWtMixB) ? -0.5f : 0.5f); m.lySnd[k] = c; }
            const auto x = vaRenderInst (m, 60, 0.6, 0.8);
            std::vector<float> df (x.size()); for (size_t i = 0; i < x.size() && i < base.size(); ++i) df[i] = x[i] - base[i];
            const float rel = ftRms (df, 0.1, 0.5) / juce::jmax (1.0e-6f, baseRms);
            if (rel < 0.004f || ! vaFiniteBounded (x, 6.0f)) bad.add (juce::String (dstName (d)) + " moves the sound by only " + juce::String (rel, 4));
            else ++worked;
        }
        log << "mod: " << worked << " of " << tried << " destinations change the sound (a macro at 1 -> each destination of the matrix in turn, in the sound of every layer of a Layers instrument with every layer, FM, osc 2, sub and noise on; the filter 2 and layer level destinations are not used any more)" << fail (bad) << "\n";
    }

    // ---- save and load
    {
        juce::StringArray bad;
        Instrument a = sine();
        for (int k = 0; k < Instrument::kMods; ++k) mmRow (a, k, 1 + k % (SrcCount - 1), 1 + (k * 5) % (DstCount - 1), -0.9f + 0.12f * (float) k, k % 3 == 0 ? SrcMacro2 : 0);
        for (int e = 0; e < Instrument::kMEnv; ++e) { a.meA[e] = 0.01f * (float) (e + 1); a.meD[e] = 0.2f + 0.1f * (float) e; a.meS[e] = 0.3f + 0.2f * (float) e; a.meR[e] = 0.4f + 0.3f * (float) e; }
        for (int l = 0; l < Instrument::kMLfo; ++l)
        {
            a.mlShape[l] = ShDrawn - l; a.mlSync[l] = l * 3; a.mlMode[l] = l % 2; a.mlRate[l] = 0.7f + 3.0f * (float) l; a.mlPhase[l] = 0.25f * (float) l; a.mlFade[l] = 0.5f * (float) l;
            for (int i = 0; i < kCurve; ++i) a.mlCurve[(size_t) l][(size_t) i] = std::sin (0.4f * (float) (i + l)) * 0.9f;
        }
        for (int k = 0; k < Instrument::kMacros; ++k) a.macro[k] = 0.2f * (float) (k + 1);
        const Instrument b = Song::instrumentFromVar (juce::JSON::parse (juce::JSON::toString (Song::instrumentToVar (a, false))));
        bool same = true;
        for (int k = 0; k < Instrument::kMods; ++k) same = same && a.mmSrc[k] == b.mmSrc[k] && a.mmDst[k] == b.mmDst[k] && a.mmVia[k] == b.mmVia[k] && std::abs (a.mmAmt[k] - b.mmAmt[k]) < 1.0e-5f;
        for (int e = 0; e < Instrument::kMEnv; ++e) same = same && a.meA[e] == b.meA[e] && a.meD[e] == b.meD[e] && a.meS[e] == b.meS[e] && a.meR[e] == b.meR[e];
        for (int l = 0; l < Instrument::kMLfo; ++l)
        {
            same = same && a.mlShape[l] == b.mlShape[l] && a.mlSync[l] == b.mlSync[l] && a.mlMode[l] == b.mlMode[l] && a.mlRate[l] == b.mlRate[l] && a.mlPhase[l] == b.mlPhase[l] && a.mlFade[l] == b.mlFade[l];
            if (a.mlShape[l] == ShDrawn) for (int i = 0; i < kCurve; ++i) same = same && std::abs (a.mlCurve[(size_t) l][(size_t) i] - b.mlCurve[(size_t) l][(size_t) i]) < 1.0e-5f;
        }
        for (int k = 0; k < Instrument::kMacros; ++k) same = same && std::abs (a.macro[k] - b.macro[k]) < 1.0e-6f;
        if (! same) bad.add ("matrix, envelopes, LFOs, curve or macros changed on the way through a saved song");
        const Instrument plain;
        const auto pv = Song::instrumentToVar (plain, false);
        bool clean = true; for (const char* key : { "mms0", "mmd0", "mma0", "mmv0", "mea0", "med0", "mes0", "mer0", "mls0", "mly0", "mlm0", "mlr0", "mlp0", "mlf0", "mlc0", "mac0", "mac3" }) if (pv.hasProperty (key)) clean = false;
        if (! clean) bad.add ("a plain instrument writes modulation keys");
        const Instrument old = Song::instrumentFromVar (juce::JSON::parse (juce::JSON::toString (pv)));
        bool empty = true; for (int k = 0; k < Instrument::kMods; ++k) empty = empty && old.mmSrc[k] == 0 && old.mmDst[k] == 0 && old.mmAmt[k] == 0.0f;
        if (! empty || old.mlRate[0] != 2.0f || old.meD[1] != 0.5f) bad.add ("an old instrument does not load with an empty matrix and the default envelopes");
        auto dv = Song::instrumentToVar (a, false);
        auto* o = dv.getDynamicObject();
        o->setProperty ("mms0", 99); o->setProperty ("mmd1", -4); o->setProperty ("mma2", 9.0); o->setProperty ("mea0", -3.0); o->setProperty ("mes1", 5.0); o->setProperty ("mlr0", 1.0e6); o->setProperty ("mls1", 40); o->setProperty ("mly2", 77); o->setProperty ("mac0", 4.0);
        const Instrument dmg = Song::instrumentFromVar (dv);
        if (dmg.mmSrc[0] != SrcCount - 1 || dmg.mmDst[1] != 0 || dmg.mmAmt[2] != 1.0f || dmg.meA[0] != 0.0f || dmg.meS[1] != 1.0f || dmg.mlRate[0] != 40.0f || dmg.mlShape[1] != kShapes - 1 || dmg.mlSync[2] != 8 || dmg.macro[0] != 1.0f) bad.add ("damaged values are not clamped");
        log << "mod: save / load of the matrix, envelopes, LFOs, drawn curves and macros; a plain instrument writes none of the keys; an old instrument loads empty; damaged values are clamped" << fail (bad) << "\n";
    }

    // ---- stability: random matrices on every engine stay finite, bounded, and end after the release
    {
        juce::Random rnd (31337);
        int badCount = 0; float worst = 0.0f; juce::String first;
        const int engines[5] = { 0, 1, 2, 3, 5 };
        for (int t = 0; t < 60; ++t)
        {
            Instrument in = defaultSynth (engines[t % 5]); in.attack = 0.002f; in.sustain = 0.8f; in.release = 0.05f; in.gain = 0.6f; in.name = "Random matrix";
            if (in.engine == 5) for (int k = 0; k < Instrument::kLayers; ++k) { in.lyMode[k] = rnd.nextInt (2); in.lyLevel[k] = rnd.nextFloat(); }
            in.grSource = 1 + rnd.nextInt (6); in.filtType = (Instrument::FilterType) rnd.nextInt (7); in.cutoff = 100.0f + 4000.0f * rnd.nextFloat(); in.f2Type = rnd.nextInt (5); in.fmAmount = rnd.nextFloat() * 0.4f;
            in.sample.setSize (1, 2205); in.sampleRate = 44100.0; for (int i = 0; i < 2205; ++i) in.sample.setSample (0, i, 0.5f * (float) std::sin (0.07 * i));
            const int rows = 1 + rnd.nextInt (Instrument::kMods);
            for (int k = 0; k < rows; ++k) mmRow (in, k, 1 + rnd.nextInt (SrcCount - 1), 1 + rnd.nextInt (DstCount - 1), rnd.nextFloat() * 2.0f - 1.0f, rnd.nextInt (3) == 0 ? 1 + rnd.nextInt (SrcCount - 1) : 0);
            for (int e = 0; e < Instrument::kMEnv; ++e) { in.meA[e] = rnd.nextFloat() * 0.3f; in.meD[e] = 0.01f + rnd.nextFloat(); in.meS[e] = rnd.nextFloat(); in.meR[e] = 0.01f + rnd.nextFloat(); }
            for (int l = 0; l < Instrument::kMLfo; ++l)
            {
                in.mlShape[l] = rnd.nextInt (kShapes); in.mlSync[l] = rnd.nextInt (9); in.mlMode[l] = rnd.nextInt (2); in.mlRate[l] = 0.02f + 40.0f * rnd.nextFloat(); in.mlPhase[l] = rnd.nextFloat() * 0.99f; in.mlFade[l] = rnd.nextFloat() * 2.0f;
                for (int i = 0; i < kCurve; ++i) in.mlCurve[(size_t) l][(size_t) i] = rnd.nextFloat() * 2.0f - 1.0f;
            }
            for (int k = 0; k < Instrument::kMacros; ++k) in.macro[k] = rnd.nextFloat();
            if (in.engine == 5)   // (a layer plays the sound of its tab with that tab's own matrix: every layer gets this sound)
                for (int e = 0; e < 5; ++e) { auto c = std::make_shared<Instrument> (in); c->engine = e; c->engStash = {}; c->lySnd = {}; in.lySnd[(size_t) layerSlotOf (e)] = c; }
            const int note = 24 + rnd.nextInt (72);
            const auto x = vaRenderInst (in, note, 0.4, 1.2);
            const float pk = vaPeak (x), tail = ftRms (x, 1.0, 1.15);
            worst = juce::jmax (worst, pk);
            if (! vaFiniteBounded (x, 12.0f) || tail > 1.0e-3f) { ++badCount; if (first.isEmpty()) first = "setting " + juce::String (t) + " engine " + juce::String (in.engine) + " note " + juce::String (note) + " peak " + juce::String (pk, 2) + " tail " + juce::String (tail, 4); }
        }
        log << "mod: 60 random matrices (up to 16 rows, random envelopes, LFOs, curves, macros) on every engine: largest peak " << juce::String (worst, 2) << ", " << badCount << " not finite / too loud / still sounding after the release (want 0)" << (first.isEmpty() ? "" : " first: " + first) << (badCount == 0 ? "" : "  FAIL") << "\n";
    }

    // ---- the MOD page: the page buttons, what is on the page, the matrix through its boxes, the drawn curve, undo / redo, typed values, nothing outside the page at any width
    {
        juce::StringArray bad;
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        s.initEmpty();
        auto pnl = std::make_unique<SynthPanel> (s);
        SynthPanel& p = *pnl;
        p.setInstrument (0);
        p.setBounds (0, 0, 1300, 900);
        if (p.testPage() != 0) bad.add ("the synth page does not start on the SOUND page");
        int typedTotal = 0, groupsOn = 0;
        const int engines[4] = { 0, 1, 2, 3 };
        for (const int eng : engines)
        {
            const juce::String E = "engine " + juce::String (eng);
            p.testPickPage (0);
            p.testSetEngine (eng);
            p.setBounds (0, 0, 1300, 901); p.setBounds (0, 0, 1300, 900);
            const int soundGroups = p.testShownGroups();
            if (p.testMatrixVisible() || p.testCurveVisible (0)) bad.add (E + ": the matrix or a curve shows on the SOUND page");
            p.testPickPage (1);
            p.setBounds (0, 0, 1300, 901); p.setBounds (0, 0, 1300, 900);
            if (p.testPage() != 1) bad.add (E + ": the MOD button did not choose the MOD page");
            groupsOn = p.testShownGroups();
            if (groupsOn != 10) bad.add (E + ": the MOD page shows " + juce::String (groupsOn) + " groups (want 10: three envelopes, five LFOs, the matrix and the macros on the rail)");
            if (soundGroups < 5) bad.add (E + ": the SOUND page shows only " + juce::String (soundGroups) + " groups");
            if (! p.testMatrixVisible() || ! p.testCurveVisible (0) || ! p.testCurveVisible (1) || ! p.testCurveVisible (2)) bad.add (E + ": the matrix or a curve is not visible on the MOD page");
            for (int w : { 700, 1000, 1300, 1700, 1900 })
            {
                p.setMaxHeight (0);
                p.setBounds (0, 0, w, p.requiredHeight (w));
                int outside = 0, dw = 0, dh = 0; float sc = 0.0f;
                p.testClassicRows (&dw, &dh, &sc, &outside);
                if (outside > 0) bad.add (E + ": " + juce::String (outside) + " boxes, dials or pictures outside the MOD page at " + juce::String (w) + " wide");
                if (p.testOverlaps() > 0) bad.add (E + ": " + juce::String (p.testOverlaps()) + " controls overlap on the MOD page at " + juce::String (w) + " wide");
                if (! p.testPageButtonsClear()) bad.add (E + ": the page buttons of the rail overlap each other or the tabs, or are cut off, at " + juce::String (w) + " wide");
                if (p.testRailIntrusions() > 0 || p.testRailMacros() != 4) bad.add (E + ": the rail is not clear of the page / has " + juce::String (p.testRailMacros()) + " macros at " + juce::String (w) + " wide");
                if (sc < 0.3f || sc > 1.5f) bad.add (E + ": scale " + juce::String (sc, 2) + " at " + juce::String (w) + " wide");
            }
            p.setBounds (0, 0, 1300, p.requiredHeight (1300));
            if (p.testDialsOutOfLook() > 0) bad.add (E + ": dials of the MOD page are not in the common look");
            int typed = 0; const int typedBad = p.testTypeValues (typed);
            typedTotal += typed;
            if (typedBad > 0 || typed < 40) bad.add (E + ": " + juce::String (typedBad) + " of " + juce::String (typed) + " values typed on the MOD page did not reach the instrument");
        }
        // the analog engine has no MOD page (the rail has PLAY, SOUND and FX); coming back to another engine shows the page that was chosen
        p.testSetEngine (4);
        p.setBounds (0, 0, 1300, 901); p.setBounds (0, 0, 1300, 900);
        if (! p.testPageButtonsClear() || p.testRailMacros() != 0) bad.add ("the analog page does not show its rail (PLAY, SOUND, FX; no macros)");
        p.testSetEngine (0);
        p.setBounds (0, 0, 1300, 901); p.setBounds (0, 0, 1300, 900);
        if (p.testPage() != 1 || p.testShownGroups() != 10 || ! p.testPageButtonsClear()) bad.add ("back from the analog page the MOD page is not shown with its buttons");

        // 0.3.133: the black bar at the left of every engine and page holds the (coloured) page buttons, and the groups of the other engines wear the colour styles of the analog panels
        {
            juce::StringArray bar;
            int seenPages = 0;
            for (int eng = 0; eng < 5; ++eng)
                for (int pg = 0; pg < 4; ++pg)
                {
                    if (eng >= 4 && pg == 1) continue;   // (no MOD page)
                    p.testSetEngine (eng); p.testPickPage (pg);
                    p.setBounds (0, 0, 1300, 901); p.setBounds (0, 0, 1300, 900);
                    ++seenPages;
                    const juce::String W = "engine " + juce::String (eng) + ", page " + juce::String (pg);
                    if (! p.testRailBarHolds()) bar.add (W + ": no black bar at the left, or it does not hold the page buttons / macros");
                    else if (p.testRailBar().getX() > 4 || p.testRailBar().getWidth() < 80) bar.add (W + ": the bar is not at the left edge / too narrow (" + juce::String (p.testRailBar().getWidth()) + " px)");
                    if (p.testPageColours() != 4) bar.add (W + ": the page buttons do not have four different colours of the theme (" + juce::String (p.testPageColours()) + ")");
                }
            if (seenPages != 19) bar.add ("the bar test did not run on every engine and page (" + juce::String (seenPages) + " of 19)");
            if (p.testGroupStyle ("FILTER") != 1 || p.testGroupStyle ("FILTER PLUS") != 1 || p.testGroupStyle ("AMP") != 2 || p.testGroupStyle ("CHARACTER") != 3 || p.testGroupStyle ("FATTEN") != 3 || p.testGroupStyle ("WAVETABLE") != 3 || p.testGroupStyle ("OSC 1") != 0 || p.testGroupStyle ("UNISON") != 0)
                bar.add ("the groups of the classic engines do not wear the styles of the analog panels (FILTER " + juce::String (p.testGroupStyle ("FILTER")) + ", AMP " + juce::String (p.testGroupStyle ("AMP")) + ", CHARACTER " + juce::String (p.testGroupStyle ("CHARACTER")) + ", WAVETABLE " + juce::String (p.testGroupStyle ("WAVETABLE")) + ")");
            log << "synth black bar: on every engine and page (" << seenPages << " in all) a black bar at the left holds the four coloured page buttons (and the macros); filter groups, amp and character groups wear the colour styles of the analog panels"
                << (bar.isEmpty() ? "" : "  FAIL: " + bar.joinIntoString (" | ")) << "\n";
            p.testSetEngine (0); p.testPickPage (1);
            p.setBounds (0, 0, 1300, 901); p.setBounds (0, 0, 1300, 900);
        }

        // 0.3.135: the bar is the same size on every engine and page and does not scale with the page; the layout editor moves and scales sections
        {
            juce::StringArray lay;
            int barW = 0; juce::Point<int> btn; int combos = 0;
            for (int eng = 0; eng < 5; ++eng)
                for (int pg = 0; pg < 4; ++pg)
                {
                    if (eng >= 4 && pg == 1) continue;
                    for (int w : { 1000, 1900 })
                    {
                        p.testSetEngine (eng); p.testPickPage (pg); p.setMaxHeight (0);
                        p.setBounds (0, 0, w, p.requiredHeight (w));
                        const int bw = p.testRailBar().getWidth(); const auto bs = p.testPageButtonSize();
                        ++combos;
                        if (barW == 0) { barW = bw; btn = bs; }
                        else if (bw != barW || bs != btn) lay.add ("engine " + juce::String (eng) + " page " + juce::String (pg) + " at " + juce::String (w) + ": the bar is " + juce::String (bw) + " px with buttons " + juce::String (bs.x) + "x" + juce::String (bs.y) + " (want " + juce::String (barW) + ", " + juce::String (btn.x) + "x" + juce::String (btn.y) + ")");
                        if (! p.testEditButtons()) lay.add ("engine " + juce::String (eng) + " page " + juce::String (pg) + ": the LAYOUT / RESET buttons are not in the bar");
                    }
                }
            // the editor: move, scale, keep, reset (the settings file is not written)
            p.testEditNoSave();
            const juce::String saved = Config::get().synthLayout; Config::get().synthLayout = {};
            for (int eng : { 0, 1, 4 })
            {
                p.testSetEngine (eng); p.testPickPage (0); p.setMaxHeight (0); p.setBounds (0, 0, 1500, p.requiredHeight (1500));
                const juce::String sec = eng == 4 ? "FILTER / ENVELOPE" : "FILTER", other = eng == 4 ? "OSC 1" : "AMP";
                const juce::String E = "engine " + juce::String (eng) + ", section " + sec;
                const auto f0 = p.testDesignOf (sec), o0 = p.testDesignOf (other);
                if (f0.isEmpty() || o0.isEmpty()) { lay.add (E + ": section not found"); continue; }
                p.testEditMove (sec, 40.0f, 96.0f); p.setBounds (0, 0, 1500, p.requiredHeight (1500));
                const auto f1 = p.testDesignOf (sec), o1 = p.testDesignOf (other);
                if (std::abs (f1.getX() - f0.getX() - 40.0f) > 4.1f || std::abs (f1.getY() - f0.getY() - 96.0f) > 4.1f) lay.add (E + ": moved by (" + juce::String (f1.getX() - f0.getX()) + ", " + juce::String (f1.getY() - f0.getY()) + ") instead of (40, 96)");
                if (std::abs (o1.getX() - o0.getX()) > 0.6f || std::abs (o1.getY() - o0.getY()) > 0.6f) lay.add (E + ": another section moved too");
                if (! p.testEditing()) lay.add (E + ": the editor is not on");
                p.testEditScale (sec, 1.5f); p.setBounds (0, 0, 1500, p.requiredHeight (1500));
                const auto f2 = p.testDesignOf (sec);
                if (std::abs (p.testScaleOf (sec) - 1.5f) > 0.06f || std::abs (f2.getWidth() - f1.getWidth() * 1.5f) > f1.getWidth() * 0.08f) lay.add (E + ": scale " + juce::String (p.testScaleOf (sec), 2) + " (want 1.5)");
                { int dw = 0, dh = 0, outside = 0; float sc = 0.0f; p.testClassicRows (&dw, &dh, &sc, &outside); if (eng != 4 && outside > 0) lay.add (E + ": " + juce::String (outside) + " things outside the page after the move and scale"); }
                if (! Config::get().synthLayout.contains (juce::String (eng) + "/0/" + sec + "|")) lay.add (E + ": the place was not kept");
                p.testSetEngine (eng == 0 ? 1 : 0); p.testSetEngine (eng);   // (the places stay when the engine is changed and chosen again)
                p.setBounds (0, 0, 1500, p.requiredHeight (1500));
                if (std::abs (p.testScaleOf (sec) - 1.5f) > 0.06f) lay.add (E + ": the place is gone after the engine tab changed");
                p.testEditReset(); p.setBounds (0, 0, 1500, p.requiredHeight (1500));
                const auto f3 = p.testDesignOf (sec);
                if (std::abs (f3.getX() - f0.getX()) > 0.6f || std::abs (f3.getY() - f0.getY()) > 0.6f || std::abs (f3.getWidth() - f0.getWidth()) > 0.6f) lay.add (E + ": RESET did not bring the section back");
                if (Config::get().synthLayout.isNotEmpty()) lay.add (E + ": RESET left places behind");
            }
            Config::get().synthLayout = saved;
            log << "synth layout: the bar is " << barW << " px with " << btn.x << "x" << btn.y << " buttons on all " << combos << " engine / page / width combinations; sections move, scale, stay and reset"
                << (lay.isEmpty() ? "" : "  FAIL: " + lay.joinIntoString (" | ")) << "\n";
            p.testSetEngine (0); p.testPickPage (1);
            p.setBounds (0, 0, 1300, 901); p.setBounds (0, 0, 1300, 900);
        }

        // the matrix through its boxes: every row, every source and destination reach the instrument; undo and redo follow; the sound changes
        auto& in = s.instruments[0];
        {
            const Instrument fresh = defaultSynth (0); in = fresh;   // (a clean classic instrument)
            p.refresh();
            int wrong = 0;
            for (int r = 0; r < Instrument::kMods; ++r)
            {
                const int src = 1 + r % (SrcCount - 1), dst = 1 + (r * 7) % (DstCount - 1), via = r % 2 == 0 ? 0 : 1 + (r * 3) % (SrcCount - 1);
                const float amt = -1.0f + 0.125f * (float) r;
                p.testMatrixRow (r, src, dst, juce::jlimit (-1.0f, 1.0f, amt), via);
                if (in.mmSrc[r] != src || in.mmDst[r] != dst || in.mmVia[r] != via || std::abs (in.mmAmt[r] - juce::jlimit (-1.0f, 1.0f, amt)) > 0.006f) ++wrong;
            }
            if (wrong > 0) bad.add (juce::String (wrong) + " of 16 matrix rows did not reach the instrument through their boxes");
            for (int r = 0; r < Instrument::kMods; ++r) p.testMatrixRow (r, 0, 0, 0.0f, 0);   // (empty again)
            p.refresh();
            const auto base = vaRenderInst (in, 60, 0.6, 0.8);
            p.testMatrixRow (3, SrcMacro1, DstLevel, -0.5f, 0);
            Instrument a = in; a.macro[0] = 0.0f; const float r0 = ftRms (vaRenderInst (a, 60, 0.6, 0.8), 0.1, 0.5);
            a.macro[0] = 1.0f; const float r1 = ftRms (vaRenderInst (a, 60, 0.6, 0.8), 0.1, 0.5);
            if (r0 < 1.0e-4f || r1 / r0 < 0.4f || r1 / r0 > 0.6f) bad.add ("a row made in the boxes (macro 1 -> level, -0.5) does not halve the level: " + juce::String (r1 / juce::jmax (1.0e-9f, r0), 2));
            if (vaRenderInst (in, 60, 0.6, 0.8) != base) bad.add ("a row with the macro at 0 changed the sound");
            p.testMatrixRow (3, 0, 0, 0.0f, 0);
            // undo / redo of a row: source, destination and amount are three steps
            p.refresh();
            p.testMatrixRow (5, SrcLfo3, DstPan, 0.5f, 0);
            if (in.mmSrc[5] != SrcLfo3 || in.mmDst[5] != DstPan) bad.add ("row 6 did not take");
            for (int i = 0; i < 3; ++i) p.undo();
            if (in.mmSrc[5] != 0 || in.mmDst[5] != 0 || in.mmAmt[5] != 0.0f) bad.add ("undo did not take the row back (" + juce::String (in.mmSrc[5]) + " " + juce::String (in.mmDst[5]) + " " + juce::String (in.mmAmt[5], 2) + ")");
            for (int i = 0; i < 3; ++i) p.redo();
            if (in.mmSrc[5] != SrcLfo3 || in.mmDst[5] != DstPan || std::abs (in.mmAmt[5] - 0.5f) > 0.006f) bad.add ("redo did not bring the row back");
        }

        // the drawn curve of LFO 3: a click on a sine turns it into a drawn curve that starts as the sine, the point goes where it was clicked, undo / redo bring it back
        {
            in.mlShape[0] = ShSine; in.mlCurve[0] = defaultCurve(); p.refresh();
            const auto before = in.mlCurve[0];
            p.testCurveClick (0, 8, 0.9f);
            if (in.mlShape[0] != ShDrawn || p.testShapeCombo (0) != ShDrawn) bad.add ("a click on the picture did not make the shape Drawn");
            if (std::abs (in.mlCurve[0][8] - 0.9f) > 1.0e-4f) bad.add ("the clicked point is at " + juce::String (in.mlCurve[0][8], 3) + ", not 0.9");
            const float sine4 = std::sin (6.2831853f * 4.0f / (float) (kCurve - 1));
            if (std::abs (in.mlCurve[0][4] - sine4) > 1.0e-3f) bad.add ("the drawn curve does not start as the shape that was shown (point 4: " + juce::String (in.mlCurve[0][4], 3) + " against " + juce::String (sine4, 3) + ")");
            p.undo();
            if (in.mlShape[0] != ShSine || std::abs (in.mlCurve[0][8] - before[8]) > 1.0e-6f || p.testShapeCombo (0) != ShSine) bad.add ("undo did not bring the shape and the curve back");
            p.redo();
            if (in.mlShape[0] != ShDrawn || std::abs (in.mlCurve[0][8] - 0.9f) > 1.0e-4f) bad.add ("redo did not bring the drawn curve back");
            p.testCurveClick (1, 31, -1.0f); p.testCurveClick (1, 0, 1.0f);
            if (in.mlShape[1] != ShDrawn || in.mlCurve[1][31] != -1.0f || in.mlCurve[1][0] != 1.0f) bad.add ("the first and the last point of a curve cannot be drawn");
            p.testCurveClick (2, 99, 5.0f);
            if (in.mlCurve[2][kCurve - 1] != 1.0f) bad.add ("a click beyond the picture is not held inside it");
        }
        p.testPickPage (0);
        p.setBounds (0, 0, 1300, 901); p.setBounds (0, 0, 1300, 900);
        if (p.testPage() != 0 || p.testMatrixVisible()) bad.add ("the SOUND button did not bring the SOUND page back");
        log << "mod: the MOD page: the page buttons of the left rail clear of the tabs and Undo at 700 to 1900 wide (no MOD button on the analog page), " << groupsOn << " groups (three envelopes, five LFOs, the matrix, the macros of the rail) on every engine, nothing outside or overlapping at five widths, "
            << typedTotal << " values typed into dials and amount bars reached the instrument, all 16 matrix rows set through their boxes, a row halves the level, undo / redo of a row, a clicked curve becomes Drawn from the shape shown and undo / redo follow" << fail (bad) << "\n";
    }

    // ---- 0.3.258: a row that moves any setting by its key (here the fine tuning): the Classic engine with LFO 3, the analog engine with its own LFO 1 (its depth 0),
    //      the knob keeps its value, a row with amount 0 changes nothing, the number survives a save
    {
        juce::StringArray bad;
        auto synIdx = [] (const char* k) { const auto& t = synKeys(); for (size_t i = 0; i < t.size(); ++i) if (juce::String (t[i].key) == k) return (int) i; return -1; };
        auto vaIdx = [] (const char* k) { const auto& t = vaKeys(); for (size_t i = 0; i < t.size(); ++i) if (juce::String (t[i].key) == k) return (int) i; return -1; };
        auto render = [] (const Instrument& in, Instrument* after)
        {
            auto sp = std::make_unique<Song>(); Song& s = *sp;
            ftBase (s, 64, 4);
            s.instruments.push_back (in); s.tracks[1].inst = 1;
            s.patterns[0].at (0, 1) = { 57, 1, kNone, 0, 0 };
            auto x = ftRender (s, 2.0);
            if (after != nullptr) *after = s.instruments[1];
            return x;
        };
        const int kf = synIdx ("fine1"), vf = vaIdx ("fine1");
        if (kf < 0 || vf < 0) bad.add ("no fine1 key");
        Instrument a = sine(); a.mlRate[0] = 2.0f; a.mlShape[0] = ShSine;
        Instrument b = a; mmRow (b, 0, SrcLfo3, kDstKey + kf, 1.0f);
        Instrument z = a; mmRow (z, 0, SrcLfo3, kDstKey + kf, 0.0f);
        Instrument back;
        const auto xa = render (a, nullptr), xb = render (b, &back), xz = render (z, nullptr);
        const double sa = spread (fseries (xa, 0.2, 1.9, 0.05)), sb = spread (fseries (xb, 0.2, 1.9, 0.05));
        if (sa > 1.01) bad.add ("the plain sine wavers (" + juce::String (sa, 3) + ")");
        if (sb < 1.06) bad.add ("Classic: LFO 3 on the fine tuning does not move the pitch (" + juce::String (sb, 3) + ")");
        if (std::abs (back.fine1 - a.fine1) > 1.0e-6f) bad.add ("Classic: the knob did not keep its value (" + juce::String (back.fine1) + ")");
        float dz = 0.0f; for (size_t i = 0; i < xa.size() && i < xz.size(); ++i) dz = juce::jmax (dz, std::abs (xa[i] - xz[i]));
        if (dz > 1.0e-6f) bad.add ("a row with amount 0 changes the sound (" + juce::String (dz) + ")");
        Instrument v; v.type = Instrument::Synth; v.engine = 4; v.attack = 0.001f; v.sustain = 1.0f; v.release = 0.05f; v.gain = 0.6f; v.vaFilt = 6; v.wave = Instrument::Sine;
        v.lfoRate = 2.0f; v.lfoDepth = 0.0f; v.lfoShape = 0;
        Instrument vb = v; mmRow (vb, 3, SrcLfo1, kDstVa + vf, 1.0f);
        Instrument vback;
        const double va0 = spread (fseries (render (v, nullptr), 0.2, 1.9, 0.05)), va1 = spread (fseries (render (vb, &vback), 0.2, 1.9, 0.05));
        if (va0 > 1.01) bad.add ("the plain analog sine wavers (" + juce::String (va0, 3) + ")");
        if (va1 < 1.06) bad.add ("analog: LFO 1 on the fine tuning does not move the pitch (" + juce::String (va1, 3) + ")");
        if (std::abs (vback.fine1 - v.fine1) > 1.0e-6f) bad.add ("analog: the knob did not keep its value");
        const Instrument rb = Song::instrumentFromVar (Song::instrumentToVar (b, false));
        if (rb.mmDst[0] != kDstKey + kf) bad.add ("the key destination is not saved (" + juce::String (rb.mmDst[0]) + ")");
        const Instrument rv = Song::instrumentFromVar (Song::instrumentToVar (vb, false));
        if (rv.mmDst[3] != kDstVa + vf) bad.add ("the analog key destination is not saved (" + juce::String (rv.mmDst[3]) + ")");
        log << "mod: any setting by its key: Classic + LFO 3 on fine1 moves the pitch x" << juce::String (sb, 3) << " (plain x" << juce::String (sa, 3) << "), analog + its LFO 1 at depth 0 x" << juce::String (va1, 3)
            << " (plain x" << juce::String (va0, 3) << "), the knobs keep their value, amount 0 is bit-identical, both numbers saved" << fail (bad) << "\n";
    }
    return log;
}

// dev: one factory preset of the synth as it plays one note, to a WAV file (--syn-render out.wav --syn-preset NAME --syn-note N --syn-secs HOLD)
inline juce::String runSynRender (const juce::File& out, const juce::String& name, int note, double hold)
{
    int idx = -1;
    for (int i = 0; i < (int) synFactory().size(); ++i) if (name == synFactory()[(size_t) i].name) { idx = i; break; }
    if (idx < 0) return "no preset " + name;
    const Instrument in = synFactoryInstrument (idx);
    std::vector<float> r;
    const auto l = vaRenderInst (in, note, hold, hold + 6.0, &r);
    juce::AudioBuffer<float> b (2, (int) l.size());
    b.copyFrom (0, 0, l.data(), (int) l.size()); b.copyFrom (1, 0, r.data(), (int) juce::jmin (l.size(), r.size()));
    out.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (out), 44100.0, 2, 24, {}, 0));
    if (w == nullptr || ! w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples())) return "not written";
    return "ok";
}

// the loudness gains of the factory presets of the other engines (written by --syn-gain-gen into SynthPresetGains.inc)
static bool synIsDeepNote (int idx) { return juce::String (synFactory()[(size_t) idx].name) == "HTX"; }   // (a long effect played on D2, and louder than the other presets)
static int synTestNote (int idx) { return synIsDeepNote (idx) ? 38 : juce::String (synFactory()[(size_t) idx].bank) == "Bass" ? 36 : 60; }
static double synTestHold (int idx, const Instrument& in) { return synIsDeepNote (idx) ? 20.0 : juce::jmax (1.5, (double) in.attack * 1.6 + 0.8); }
static float synTestTarget (int idx) { return synIsDeepNote (idx) ? kVaTargetRms * 2.8f : kVaTargetRms; }
static float synTestPeakCap (int idx) { return synIsDeepNote (idx) ? 0.8f : kVaPeakCap; }
inline juce::String runSynGainGen (const juce::String& only = {})   // only: measure just the preset of this name (its gain, then its peak and loudness at that gain)
{
    juce::String out, report;
    const int n = (int) synFactory().size();
    for (int i = 0; i < n; ++i)
    {
        if (only.isNotEmpty() && only != synFactory()[(size_t) i].name) continue;
        Instrument in = synFactoryInstrument (i, 0.25f);
        const double hold = synTestHold (i, in);
        // the voice gain is linear, but what comes after it (the effects of the preset, the master limiter) is not: measure, scale, and measure again at the new gain until it settles
        float g = 0.25f;
        for (int it = 0; it < 6; ++it)
        {
            const float used = juce::jlimit (0.02f, 1.5f, g);
            in.gain = used;
            const auto x = vaRenderInst (in, synTestNote (i), hold, hold + 1.0);
            const float r = vaLoudest (x), pk = vaPeak (x);
            if (r <= 1.0e-6f) { g = 1000.0f; break; }   // (silent: reported)
            const float next = juce::jmin (used * synTestTarget (i) / r, pk > 1.0e-6f ? used * synTestPeakCap (i) / pk : 1.5f);
            const bool settled = std::abs (next / used - 1.0f) < 0.01f || (used >= 1.5f && next >= 1.5f) || (used <= 0.02f && next <= 0.02f);
            g = next;
            if (settled) break;
        }
        if (g > 1.5f || g < 0.02f) report << synFactory()[(size_t) i].engine << "/" << synFactory()[(size_t) i].name << " needs gain " << juce::String (g, 3) << "\n";
        out << juce::String (juce::jlimit (0.02f, 1.5f, g), 4) << ", ";
        if (only.isNotEmpty())
        {
            in.gain = juce::jlimit (0.02f, 1.5f, g);
            const auto x = vaRenderInst (in, synTestNote (i), hold, hold + 1.0);
            out << "preset " << (i + 1) << " of " << n << ", peak " << juce::String (vaPeak (x), 3) << ", loudest " << juce::String (20.0 * std::log10 (juce::jmax (1.0e-9f, vaLoudest (x))), 2) << " dBFS ";
        }
        if (i % 8 == 7) out << "\n";
    }
    return out + "\n// " + report.replace ("\n", "; ");
}

// ---- the finishing touches (0.3.126): effects inside the synth, the Play page, FM between the two oscillators
static void sfxSet (Instrument& in, int slot, int type)   // a slot with the default values of its effect
{
    in.fxType[slot] = type; in.fxBypass[slot] = 0;
    const auto& d = effectDef (type);
    for (int k = 0; k < kMaxFxParams; ++k) in.fxP[slot][k] = k < d.numParams ? d.params[k].def : 0.0f;
}

inline juce::String runPlayFxTests()
{
    juce::String log;
    auto fail = [] (juce::StringArray& bad) { return bad.isEmpty() ? juce::String() : "  FAIL: " + bad.joinIntoString (" | "); };
    auto sine = [] { Instrument a = defaultSynth (0); a.wave = Instrument::Sine; a.attack = 0.002f; a.sustain = 1.0f; a.release = 0.05f; a.gain = 0.6f; a.filtType = Instrument::FilterOff; return a; };
    auto song2 = [] (const Instrument& in, const std::function<void (Song&)>& notes, double secs)
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        ftBase (s, 256, 2);
        s.instruments.push_back (in); s.tracks[1].inst = 1;
        notes (s);
        return ftRender (s, secs, {});
    };
    auto cellOn = [] (Song& s, int row, int note) { s.patterns[0].at (row, 1) = { note, 1, kNone, 0, 0 }; };
    auto cellOff = [] (Song& s, int row) { s.patterns[0].at (row, 1) = { kNoteOff, 1, kNone, 0, 0 }; };
    auto fq = [] (const std::vector<float>& x, double t0, double t1) { return vaFreq (x, (size_t) (t0 * 44100.0), (size_t) (t1 * 44100.0)); };

    // ---- the effects of the synth: an empty or bypassed chain is exactly what it was; every effect is heard, stays finite, rings out and lets go
    {
        juce::StringArray bad;
        Instrument a = sine(); a.wave = Instrument::Saw;
        const auto base = vaRenderInst (a, 60, 0.5, 1.2);
        Instrument j = a; for (int s = 0; s < Instrument::kSynFx; ++s) for (int k = 0; k < kMaxFxParams; ++k) j.fxP[s][k] = 0.7f;   // (values without a type)
        if (vaRenderInst (j, 60, 0.5, 1.2) != base) bad.add ("parameters of an empty slot changed the sound");
        Instrument b = a; sfxSet (b, 0, 3); b.fxBypass[0] = 1; sfxSet (b, 2, 5); b.fxBypass[2] = 1;
        if (b.hasSynFx() || vaRenderInst (b, 60, 0.5, 1.2) != base) bad.add ("bypassed effects changed the sound");
        juce::String heard;
        for (int ty = 1; ty < kNumEffects; ++ty)
        {
            Instrument e = a; sfxSet (e, 1, ty);
            const auto x = vaRenderInst (e, 60, 0.5, 1.2);
            const float pk = vaPeak (x);
            heard << effectDef (ty).name << " " << juce::String (pk / juce::jmax (1.0e-6f, vaPeak (base)), 2) << "x, ";
            if (! e.hasSynFx() || x == base) bad.add (juce::String (effectDef (ty).name) + " is not heard");
            if (! vaFiniteBounded (x, 4.0f) || pk < 0.01f) bad.add (juce::String (effectDef (ty).name) + " is not finite / silent");
        }
        // a delay goes on after the note has ended; a reverb rings out and the chain is let go
        Instrument d = a; sfxSet (d, 0, 2); d.fxP[0][1] = 0.7f; d.fxP[0][2] = 0.5f;
        const auto xd = vaRenderInst (d, 60, 0.4, 2.0);
        const float tailD = ftRms (xd, 0.8, 1.0), tailB = ftRms (vaRenderInst (a, 60, 0.4, 2.0), 0.8, 1.0);
        if (tailD < 1.0e-3f || tailB > 1.0e-6f) bad.add ("the delay tail after the note: " + juce::String (tailD, 5) + " against " + juce::String (tailB, 5));
        Instrument rv = a; sfxSet (rv, 3, 3); rv.fxP[3][0] = 0.3f; rv.fxP[3][2] = 0.5f;
        const auto xr = vaRenderInst (rv, 60, 0.3, 7.0);
        if (! vaFiniteBounded (xr, 4.0f) || ftRms (xr, 0.5, 1.0) < 1.0e-3f || ftRms (xr, 6.0, 7.0) > 1.0e-3f) bad.add ("the reverb does not ring out (" + juce::String (ftRms (xr, 0.5, 1.0), 4) + " -> " + juce::String (ftRms (xr, 6.0, 7.0), 5) + ")");
        // after a long silence the chain starts again from nothing: the second note sounds like the first
        Instrument fl = a; sfxSet (fl, 2, 1); fl.fxP[2][1] = 1000.0f;
        const auto xf = song2 (fl, [&] (Song& s) { cellOn (s, 0, 60); cellOff (s, 4); cellOn (s, 100, 60); cellOff (s, 104); }, 7.0);
        const float f1 = ftRms (xf, 0.1, 0.22), f2 = ftRms (xf, 6.35, 6.47);
        if (f1 < 1.0e-3f || std::abs (f2 / f1 - 1.0f) > 0.05f) bad.add ("a note after a long silence sounds different (" + juce::String (f1, 4) + " against " + juce::String (f2, 4) + ")");
        // an instrument with effects next to one without, on other tracks: both sound
        auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 256, 2);
        Instrument plain = a, fx = a; sfxSet (fx, 0, 5); s.instruments.push_back (plain); s.instruments.push_back (fx);
        s.tracks[1].inst = 1; s.tracks[2].inst = 2;
        s.patterns[0].at (0, 1) = { 60, 1, kNone, 0, 0 }; s.patterns[0].at (0, 2) = { 67, 2, kNone, 0, 0 };
        const auto mixed = ftRender (s, 0.6, {});
        s.patterns[0].at (0, 2) = { kNone, 0, kNone, 0, 0 };
        const auto only = ftRender (s, 0.6, {});
        if (ftRms (mixed, 0.1, 0.5) <= 1.05f * ftRms (only, 0.1, 0.5)) bad.add ("the instrument with effects is not heard next to one without");
        log << "synth effects: empty and bypassed chains change nothing (bit for bit), every effect is heard and finite (" << heard << "), a delay goes on after the note (" << juce::String (tailD, 4) << "), a reverb rings out, a note after a long silence is the same as the first, two instruments side by side" << fail (bad) << "\n";
    }

    // ---- save / load: the new keys are only written when they differ from the defaults; damaged values are held inside their range
    {
        juce::StringArray bad;
        const Instrument plain = defaultSynth (0), plain4 = defaultSynth (4);
        for (const auto& i : { plain, plain4 })
        {
            const auto v = Song::instrumentToVar (i, false);
            for (const char* k : { "fxt0", "fxt1", "fxt2", "fxt3", "fxb0", "fxp0", "pmd", "pvc", "pgm", "pbr", "fmba", "fmab" })
                if (v.hasProperty (k)) bad.add (juce::String ("an unchanged instrument writes ") + k);
        }
        Instrument e = defaultSynth (1); sfxSet (e, 0, 5); sfxSet (e, 3, 2); e.fxP[0][0] = 0.83f; e.fxBypass[3] = 1; e.playMode = 2; e.playVoices = 5; e.glideMode = 1; e.bendRange = 7.0f; e.fmB2A = 0.4f; e.fmA2B = 0.3f;
        const Instrument b = Song::instrumentFromVar (juce::JSON::parse (juce::JSON::toString (Song::instrumentToVar (e, false))));
        bool same = b.playMode == 2 && b.playVoices == 5 && b.glideMode == 1 && b.bendRange == 7.0f && std::abs (b.fmB2A - 0.4f) < 1.0e-6f && std::abs (b.fmA2B - 0.3f) < 1.0e-6f;
        for (int s = 0; s < Instrument::kSynFx; ++s) { same = same && b.fxType[s] == e.fxType[s] && b.fxBypass[s] == e.fxBypass[s]; for (int k = 0; k < kMaxFxParams; ++k) same = same && std::abs (b.fxP[s][k] - e.fxP[s][k]) < 1.0e-5f * juce::jmax (1.0f, std::abs (e.fxP[s][k])); }
        if (! same) bad.add ("the new settings did not come back");
        auto dv = Song::instrumentToVar (e, false);
        auto* o = dv.getDynamicObject();
        o->setProperty ("fxt0", 99); o->setProperty ("pmd", 9); o->setProperty ("pvc", -3); o->setProperty ("pbr", 500.0); o->setProperty ("fmba", 7.0); o->setProperty ("fmab", -2.0);
        juce::Array<juce::var> wild; for (int k = 0; k < kMaxFxParams; ++k) wild.add (1.0e9);
        o->setProperty ("fxp3", wild);
        const Instrument d = Song::instrumentFromVar (dv);
        if (d.fxType[0] < 0 || d.fxType[0] >= kNumEffects || d.playMode != 2 || d.playVoices != 0 || d.bendRange != 48.0f || d.fmB2A != 1.0f || d.fmA2B != 0.0f) bad.add ("damaged values are not clamped");
        for (int k = 0; k < effectDef (d.fxType[3]).numParams; ++k) if (d.fxP[3][k] > effectDef (d.fxType[3]).params[k].max) bad.add ("an effect parameter above its range");
        // a whole song with such an instrument
        auto sp = std::make_unique<Song>(); Song& s = *sp; s.initEmpty(); s.instruments.push_back (e);
        auto sp2 = std::make_unique<Song>(); sp2->fromVar (s.toVar());
        if (sp2->instruments.size() != s.instruments.size() || sp2->instruments.back().fxType[0] != 5 || sp2->instruments.back().playMode != 2) bad.add ("the song did not keep the settings");
        log << "synth effects / play / FM: an unchanged instrument writes none of the new keys, the settings come back from a saved song, damaged values are clamped" << fail (bad) << "\n";
    }

    // ---- the Play page: legato, the glide mode, mono, the voice limit, the bend range
    {
        juce::StringArray bad;
        Instrument a = sine(); a.attack = 0.5f;
        Instrument leg = a; leg.playMode = 2;
        auto two = [&] (Song& s) { cellOn (s, 0, 60); cellOn (s, 12, 67); };
        const auto xp = song2 (a, two, 1.6), xl = song2 (leg, two, 1.6);
        const float rp = ftRms (xp, 0.77, 0.80), rl = ftRms (xl, 0.77, 0.80);
        if (! (rl > 4.0f * rp)) bad.add ("legato starts over (" + juce::String (rl, 3) + " against " + juce::String (rp, 3) + " when poly)");
        const double fl = fq (xl, 0.9, 1.1);
        if (std::abs (fl / vaNoteHz (67) - 1.0) > 0.015) bad.add ("legato plays " + juce::String (fl, 1) + " Hz, not " + juce::String (vaNoteHz (67), 1));
        Instrument legG = leg; legG.glide = 0.3f; legG.attack = 0.002f;
        const auto xg = song2 (legG, two, 1.8);
        const double g1 = fq (xg, 0.77, 0.81), g2 = fq (xg, 1.4, 1.6);
        if (! (g1 > 270.0 && g1 < 350.0) || std::abs (g2 / vaNoteHz (67) - 1.0) > 0.015) bad.add ("legato with glide: " + juce::String (g1, 0) + " Hz at the start, " + juce::String (g2, 0) + " Hz later");
        // the glide mode: 0 glides every note, 1 only a note that starts while the last one is held
        Instrument gl = sine(); gl.glide = 0.3f;
        auto gapped = [&] (Song& s) { cellOn (s, 0, 60); cellOff (s, 4); cellOn (s, 12, 67); };
        const double m0 = fq (song2 (gl, gapped, 1.4), 0.77, 0.81);
        Instrument gl1 = gl; gl1.glideMode = 1;
        const double m1 = fq (song2 (gl1, gapped, 1.4), 0.77, 0.81), h1 = fq (song2 (gl1, two, 1.4), 0.77, 0.81);
        if (! (m0 > 270.0 && m0 < 350.0)) bad.add ("glide mode always: " + juce::String (m0, 0) + " Hz (want a glide)");
        if (std::abs (m1 / vaNoteHz (67) - 1.0) > 0.03) bad.add ("glide mode legato only glides after a gap: " + juce::String (m1, 0) + " Hz");
        if (! (h1 > 270.0 && h1 < 350.0)) bad.add ("glide mode legato only does not glide over held notes: " + juce::String (h1, 0) + " Hz");
        // mono and the voice limit on keys played by hand (two or three notes together)
        auto keys = [&] (const Instrument& in, std::initializer_list<int> notes, double gap)
        {
            auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 256, 2);
            s.instruments.push_back (in); s.tracks[1].inst = 1;
            std::vector<int> nv (notes); std::vector<bool> done (nv.size(), false);
            return ftRender (s, 1.2, [&] (Engine& e, double t) { for (size_t i = 0; i < nv.size(); ++i) if (! done[i] && t >= (double) i * gap) { e.previewNote (1, 1, nv[i]); done[i] = true; } });
        };
        auto band = [&] (const std::vector<float>& x, int note) { return vaBand (x, 44100.0, vaNoteHz (note), (size_t) (0.5 * 44100.0)); };
        {
            const auto xk = keys (sine(), { 60, 64 }, 0.1);
            Instrument mo = sine(); mo.playMode = 1;
            const auto xm = keys (mo, { 60, 64 }, 0.1);
            const double pk = band (xk, 60) / juce::jmax (1.0e-30, band (xk, 64)), mk = band (xm, 60) / juce::jmax (1.0e-30, band (xm, 64));
            if (! (pk > 0.1 && pk < 10.0)) bad.add ("poly keys: the first note is " + juce::String (vaDb (pk), 1) + " dB from the second");
            if (! (mk < 1.0e-3)) bad.add ("mono keys: the first note still sounds (" + juce::String (vaDb (mk), 1) + " dB)");
            Instrument cap = sine(); cap.playVoices = 2;
            const auto xc = keys (cap, { 60, 64, 67 }, 0.1);
            const double c60 = band (xc, 60) / juce::jmax (1.0e-30, band (xc, 67)), c64 = band (xc, 64) / juce::jmax (1.0e-30, band (xc, 67));
            const auto xk3 = keys (sine(), { 60, 64, 67 }, 0.1);
            const double u60 = band (xk3, 60) / juce::jmax (1.0e-30, band (xk3, 67));
            if (! (u60 > 0.1)) bad.add ("three keys without a limit: the first is " + juce::String (vaDb (u60), 1) + " dB");
            if (! (c60 < 1.0e-3 && c64 > 0.1)) bad.add ("voice limit 2: the oldest note stays (" + juce::String (vaDb (c60), 1) + " dB) or the second goes (" + juce::String (vaDb (c64), 1) + " dB)");
        }
        // the bend range: the wheel moves the instrument's own range (0 = the range of the configuration)
        {
            MpeTracker t; MpeSettings off; off.mode = 0;
            t.feed (juce::MidiMessage::pitchWheel (1, 16383), off);
            const float cfg = t.bendSemis (1, off), own = t.bendSemis (1, off, 12), own0 = t.bendSemis (1, off, 0);
            if (std::abs (cfg - 2.0f) > 0.01f || std::abs (own - 12.0f) > 0.01f || own0 != cfg) bad.add ("the wheel range: " + juce::String (cfg, 2) + " / " + juce::String (own, 2) + " / " + juce::String (own0, 2));
            int seen = -1, seen0 = -1;
            Instrument br = sine(); br.bendRange = 7.0f;
            auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 256, 2); s.instruments.push_back (br); s.tracks[1].inst = 1;
            bool on = false;
            ftRender (s, 0.4, [&] (Engine& e, double tm) { if (! on) { e.previewNote (1, 1, 60); on = true; } else if (tm > 0.2) seen = e.previewBendRange (1, 60); });
            auto sp0 = std::make_unique<Song>(); Song& s0 = *sp0; ftBase (s0, 256, 2); s0.instruments.push_back (sine()); s0.tracks[1].inst = 1;
            bool on0 = false;
            ftRender (s0, 0.4, [&] (Engine& e, double tm) { if (! on0) { e.previewNote (1, 1, 60); on0 = true; } else if (tm > 0.2) seen0 = e.previewBendRange (1, 60); });
            if (seen != 7 || seen0 != 0) bad.add ("the engine reports the wheel range " + juce::String (seen) + " / " + juce::String (seen0) + " (want 7 / 0)");
        }
        log << "play page: legato continues the held voice (no new attack, " << juce::String (fl, 1) << " Hz) and glides over, the glide mode (always / legato only), mono keys cut the old note, the voice limit drops the oldest, the pitch wheel uses the range of the instrument" << fail (bad) << "\n";
    }

    // ---- FM between the two oscillators
    {
        juce::StringArray bad;
        Instrument a = sine(); a.wave = Instrument::Sine; a.wave2 = Instrument::Sine; a.semi2 = 12.0f; a.mix2 = 0.0f;
        const auto base = vaRenderInst (a, 57, 0.8, 1.0);
        auto bd = [&] (const std::vector<float>& x, double hz) { return vaBand (x, 44100.0, hz, 4096); };
        const double f = vaNoteHz (57);
        const double b3 = bd (base, 3.0 * f) / juce::jmax (1.0e-30, bd (base, f));
        Instrument ba = a; ba.fmB2A = 0.5f;   // oscillator 2 (silent, one octave up) bends oscillator 1: sidebands at 3 f, 5 f
        const auto xb = vaRenderInst (ba, 57, 0.8, 1.0);
        const double s3 = bd (xb, 3.0 * f) / juce::jmax (1.0e-30, bd (xb, f)), o2 = bd (xb, 2.0 * f) / juce::jmax (1.0e-30, bd (xb, f));
        if (! (b3 < 1.0e-6 && s3 > 1.0e-3)) bad.add ("FM B to A: the sideband at 3 f is " + juce::String (vaDb (s3), 1) + " dB (without: " + juce::String (vaDb (b3), 1) + " dB)");
        if (! (o2 < 0.05 * s3 + 1.0e-6)) bad.add ("FM B to A: oscillator 2 itself is heard (" + juce::String (vaDb (o2), 1) + " dB at 2 f)");
        Instrument ab = a; ab.mix2 = 0.5f; ab.fmA2B = 0.5f;   // oscillator 1 bends oscillator 2: sidebands around 2 f at 3 f
        Instrument ab0 = a; ab0.mix2 = 0.5f;
        const auto xa = vaRenderInst (ab, 57, 0.8, 1.0), xa0 = vaRenderInst (ab0, 57, 0.8, 1.0);
        const double a3 = bd (xa, 3.0 * f) / juce::jmax (1.0e-30, bd (xa, 2.0 * f)), a30 = bd (xa0, 3.0 * f) / juce::jmax (1.0e-30, bd (xa0, 2.0 * f));
        if (! (a30 < 1.0e-6 && a3 > 1.0e-3)) bad.add ("FM A to B: the sideband at 3 f is " + juce::String (vaDb (a3), 1) + " dB (without: " + juce::String (vaDb (a30), 1) + " dB)");
        Instrument ab1 = a; ab1.fmA2B = 0.5f;   // (oscillator 2 silent: nothing to bend)
        if (vaRenderInst (ab1, 57, 0.8, 1.0) != base) bad.add ("FM A to B changed the sound with oscillator 2 silent");
        // the Wavetable engine and the oscillator layer of the Layers engine take it too; the other engines do not change
        Instrument wt = defaultSynth (1); wt.attack = 0.002f; wt.gain = 0.6f; Instrument wt2 = wt; wt2.fmB2A = 0.6f; wt2.mix2 = 0.0f;
        if (vaRenderInst (wt, 57, 0.5, 0.7) == vaRenderInst (wt2, 57, 0.5, 0.7)) bad.add ("FM B to A on the Wavetable engine changes nothing");
        Instrument gr = defaultSynth (2); Instrument gr2 = gr; gr2.fmB2A = 0.6f; gr2.fmA2B = 0.6f;
        if (vaRenderInst (gr, 57, 0.5, 0.7) != vaRenderInst (gr2, 57, 0.5, 0.7)) bad.add ("FM A / B changes the Granular engine");
        Instrument ly = defaultSynth (5); Instrument ly2 = ly; layers::edit (ly2, 0, [] (Instrument& x) { x.fmB2A = 0.6f; });
        const auto xly = vaRenderInst (ly2, 57, 0.5, 0.7);
        if (! vaFiniteBounded (xly, 4.0f)) bad.add ("FM B to A on the Layers engine is not finite");
        // a wild setting stays finite and bounded
        Instrument wild = a; wild.mix2 = 1.0f; wild.fmB2A = 1.0f; wild.fmA2B = 1.0f; wild.fmAmount = 1.0f; wild.fmFeedback = 1.0f; wild.semi2 = 7.0f; wild.fine2 = 33.0f;
        const auto xw = vaRenderInst (wild, 57, 0.8, 1.0);
        if (! vaFiniteBounded (xw, 6.0f)) bad.add ("a wild FM setting is not finite / bounded");
        log << "FM A <-> B: oscillator 2 as a silent modulator puts sidebands on oscillator 1 (" << juce::String (vaDb (s3), 1) << " dB at 3 f), oscillator 1 bends oscillator 2 (" << juce::String (vaDb (a3), 1) << " dB), nothing when oscillator 2 is silent, no effect on the engines without oscillators, wild settings stay finite" << fail (bad) << "\n";
    }
    return log;
}

// ---- the preset browser of the other engines (0.3.126): factory presets and the user's own
inline juce::String runSynPresetTests()
{
    juce::String log;
    auto fail = [] (juce::StringArray& bad) { return bad.isEmpty() ? juce::String() : "  FAIL: " + bad.joinIntoString (" | "); };
    synUserFileOverride() = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tk_syn_user_presets_test.json");
    synUserFileOverride().deleteFile();
    synUser().clear(); synUserLoaded() = true;
    {
        juce::StringArray bad;
        const auto& f = synFactory();
        int perEngine[6] {}, crazy[6] {}; juce::StringArray names; double worstDb = 0.0; int renders = 0, capped = 0; juce::String worstName; std::map<juce::uint64, juce::String> seen;
        std::map<int, std::vector<float>> plainOf;   // the plain synth of every engine, on the two test notes (36 for the Bass banks, 60 for the rest)
        auto hashOf = [] (const std::vector<float>& v) { juce::uint64 h = 1469598103934665603ull; for (float x : v) { juce::uint32 b; std::memcpy (&b, &x, 4); h = (h ^ b) * 1099511628211ull; } return h; };
        // every generated text: known keys, values inside their ranges (the parser would clamp them, the table must not need it)
        for (const auto& r : synRows())
        {
            Instrument t = defaultSynth (r.engine); juce::String why;
            if (! synApplyParams (t, r.text, &why, true)) bad.add (juce::String (r.name) + ": " + why);
            if (juce::String (r.name).length() > 24 || juce::String (r.name).isEmpty()) bad.add (juce::String (r.name) + ": name length");
        }
        for (int i = 0; i < (int) f.size(); ++i)
        {
            const auto& p = f[(size_t) i];
            if (p.engine < 0 || p.engine > 5 || p.engine == 4) { bad.add (juce::String (p.name) + ": engine " + juce::String (p.engine)); continue; }
            ++perEngine[p.engine];
            if (juce::String (p.bank) == "Crazy") ++crazy[p.engine];
            const juce::String key = juce::String (p.engine) + "/" + p.name;
            if (names.contains (key)) bad.add (key + " twice");
            names.add (key);
            const Instrument in = synFactoryInstrument (i);
            if (in.engine != p.engine || in.type != Instrument::Synth || in.name != juce::String (p.name)) bad.add (juce::String (p.name) + ": engine / name / type");
            if (i + 1 >= (int) (sizeof (kSynGains) / sizeof (kSynGains[0])) || kSynGains[i + 1] <= 0.0f) { bad.add (juce::String (p.name) + ": no calibrated gain"); continue; }
            const double hold = synTestHold (i, in);
            const int note = synTestNote (i);
            const auto x = vaRenderInst (in, note, hold, hold + 1.0);
            ++renders;
            if (! vaFiniteBounded (x, 4.0f)) bad.add (juce::String (p.name) + ": not finite / too loud");
            const float r = vaLoudest (x), pk = vaPeak (x);
            const double db = 20.0 * std::log10 (juce::jmax (1.0e-9f, r / synTestTarget (i)));
            const bool cap = pk > 0.55f || in.gain >= 1.49f;   // a very short or peaky sound: held back by the peak cap or the gain limit, so it may be quieter than the target
            if (cap) ++capped;
            if (db > 2.0 || (db < -2.0 && ! cap) || db < -9.0) bad.add (juce::String (p.name) + ": " + juce::String (db, 1) + " dB from the target");
            if (std::abs (db) > worstDb) { worstDb = std::abs (db); worstName = juce::String (p.engine) + "/" + p.name; }
            // every preset is another sound than the plain synth of its engine and than every other preset
            auto pit = plainOf.find (p.engine * 100 + note);
            if (pit == plainOf.end()) pit = plainOf.emplace (p.engine * 100 + note, vaRenderInst (defaultSynth (p.engine), note, hold, hold + 1.0)).first;
            if (pit->second.size() == x.size() && x == pit->second) bad.add (juce::String (p.name) + " sounds like the default synth");
            const auto hv = hashOf (x);
            const auto hit = seen.find (hv);
            if (hit != seen.end()) bad.add (juce::String (p.name) + " sounds like " + hit->second); else seen[hv] = p.name;
            // save / load: the same sound
            const Instrument back = Song::instrumentFromVar (juce::JSON::parse (juce::JSON::toString (Song::instrumentToVar (in, false))));
            if (vaRenderInst (back, note, 0.5, 0.8) != vaRenderInst (in, note, 0.5, 0.8)) bad.add (juce::String (p.name) + " does not survive save / load");
        }
        for (int e : { 0, 1, 2, 3, 5 })
        {
            if (perEngine[e] < 200) bad.add ("engine " + juce::String (e) + " has " + juce::String (perEngine[e]) + " presets (want 200)");
            if (crazy[e] < 10) bad.add ("engine " + juce::String (e) + " has " + juce::String (crazy[e]) + " crazy presets (want 10 or more)");
        }
        // the parser: effects, matrix rows, free modulators, macros, Layers segments; unknown keys and values outside a range are reported (and still clamped)
        {
            Instrument t = defaultSynth (1); juce::String why;
            const bool ok = synApplyParams (t, "wtTable=7 cutoff=1234.5 fx0=3 fx0p0=0.8 fx1=2 fx1p1=0.55 mm0s=4 mm0d=9 mm0a=-0.4 mm1s=13 mm1d=4 mm1a=0.5 me1a=0.3 me1s=0.6 ml0shape=5 ml0rate=7 mac2=0.75", &why, true);
            if (! ok || t.wtTable != 7 || std::abs (t.cutoff - 1234.5f) > 0.01f || t.fxType[0] != 3 || std::abs (t.fxP[0][0] - 0.8f) > 1.0e-4f || t.fxType[1] != 2 || std::abs (t.fxP[1][1] - 0.55f) > 1.0e-4f
                || t.mmSrc[0] != 4 || t.mmDst[0] != 9 || std::abs (t.mmAmt[0] + 0.4f) > 1.0e-4f || t.mmSrc[1] != 13 || t.mmDst[1] != 4 || std::abs (t.meA[1] - 0.3f) > 1.0e-4f || std::abs (t.meS[1] - 0.6f) > 1.0e-4f
                || t.mlShape[0] != 5 || std::abs (t.mlRate[0] - 7.0f) > 1.0e-4f || std::abs (t.macro[2] - 0.75f) > 1.0e-4f) bad.add ("parser: effects / matrix / modulators / macros: " + why);
            Instrument u = defaultSynth (5); why.clear();
            synApplyParams (u, "playMode=2 fx0=3 @3 lv=0.6 lt=-12 lp=0.25 ls=0.5 wave=2 cutoff=900 @4 lv=1 cut=2000 flt=0 @1 lv=0.4 grSource=2", &why, true);
            const auto& l3 = u.lySnd[3]; const auto& l4 = u.lySnd[4]; const auto& l1 = u.lySnd[1];   // layer 3 = a Classic sound, 4 = analog, 1 = granular
            if (! why.isEmpty() || u.playMode != 2 || u.fxType[0] != 3 || l3 == nullptr || l4 == nullptr || l1 == nullptr || l3->wave != Instrument::Saw || std::abs (l3->cutoff - 900.0f) > 0.01f || std::abs (l4->cutoff - 2000.0f) > 0.01f || l1->grSource != 2
                || u.lyMode[3] == 0 || u.lyMode[4] == 0 || u.lyMode[1] == 0 || u.lyMode[0] != 0 || u.lyMode[2] != 0 || std::abs (u.lyLevel[3] - 0.6f) > 1.0e-4f || std::abs (u.lyTune[3] + 12.0f) > 1.0e-4f || std::abs (u.lyPan[3] - 0.25f) > 1.0e-4f
                || std::abs (u.lySend[3] - 0.5f) > 1.0e-4f) bad.add ("parser: Layers segments: " + why);
            Instrument w = defaultSynth (0); why.clear();
            const bool strictOk = synApplyParams (w, "cutoff=99999 nonsense=1 fx0p0=1", &why, true);
            if (strictOk || std::abs (w.cutoff - 20000.0f) > 0.01f || ! why.contains ("nonsense") || ! why.contains ("cutoff")) bad.add ("parser: unknown keys / values outside a range: " + why);
        }
        log << "synth presets: " << (int) f.size() << " factory presets for the Classic, Wavetable, Granular, Additive and Layers engines (" << perEngine[0] << " / " << perEngine[1] << " / " << perEngine[2] << " / " << perEngine[3] << " / " << perEngine[5]
            << "; crazy ones " << crazy[0] << " / " << crazy[1] << " / " << crazy[2] << " / " << crazy[3] << " / " << crazy[5] << "), every text parses with known keys inside their ranges, all finite, each within " << juce::String (worstDb, 1) << " dB of the loudness target (the furthest: " << worstName << "; "
            << capped << " short or peaky ones are held back by the peak cap and may be quieter), all different from each other and from the default synth, save / load keeps the sound, the parser reads effects / matrix / modulators / macros / Layers segments" << fail (bad) << "\n";
    }
    {
        juce::StringArray bad;
        // user presets: add, replace the same name, per engine, saved to the file and read back, removed; a damaged file loads as empty
        Instrument a = defaultSynth (1); a.wtPos = 0.77f; a.fxType[0] = 3; a.fxP[0][2] = 0.4f; a.playMode = 2;
        Instrument b = defaultSynth (0); b.cutoff = 1234.0f;
        synUserAdd (a, "Mine"); synUserAdd (b, "Mine"); synUserAdd (a, "mine");   // (a second "Mine" of engine 1 replaces the first)
        if (synUser().size() != 2 || synUserOf (1).size() != 1 || synUserOf (0).size() != 1) bad.add ("add / replace: " + juce::String ((int) synUser().size()) + " presets");
        if (! synUserSave()) bad.add ("save failed");
        synUserLoad();
        if (synUser().size() != 2) bad.add ("load gave " + juce::String ((int) synUser().size()) + " presets");
        else
        {
            const auto ia = synUserOf (1), ib = synUserOf (0);
            if (ia.empty() || ib.empty()) bad.add ("the presets of an engine are not found");
            else
            {
                const Instrument ra = synUserInstrument (ia[0]), rb = synUserInstrument (ib[0]);
                if (ra.engine != 1 || ra.wtPos != 0.77f || ra.fxType[0] != 3 || ra.playMode != 2 || ra.name != "mine" || rb.engine != 0 || rb.cutoff != 1234.0f) bad.add ("a user preset came back different");
            }
        }
        synUser().erase (synUser().begin());
        synUserSave(); synUserLoad();
        if (synUser().size() != 1) bad.add ("remove");
        synUserFileOverride().replaceWithText ("{ this is not json");
        synUserLoad();
        if (! synUser().empty()) bad.add ("a damaged file gave presets");
        synUserFileOverride().replaceWithText ("{ \"presets\": [ 5, { \"engine\": 4, \"name\": \"x\", \"data\": { } }, { \"engine\": 1, \"name\": \"\", \"data\": { } }, { \"engine\": 1, \"name\": \"ok\", \"data\": { \"type\": 1 } } ] }");
        synUserLoad();
        if (synUser().size() != 1 || synUser()[0].name != "ok") bad.add ("garbage entries were not skipped (" + juce::String ((int) synUser().size()) + " kept)");
        synUserFileOverride().deleteFile(); synUser().clear();
        log << "synth user presets: add, replace by name, per engine, saved to the file and read back, remove, a damaged file or damaged entries are skipped" << fail (bad) << "\n";
    }
    synUserFileOverride() = juce::File();
    return log;
}

// ---- the panel of the finishing touches (0.3.126): the left rail, the FX page, the PLAY page, the FM group of the oscillators, the preset bar of every engine
inline juce::String runSynPanelFinishTests()
{
    juce::String log;
    auto fail = [] (juce::StringArray& bad) { return bad.isEmpty() ? juce::String() : "  FAIL: " + bad.joinIntoString (" | "); };
    synUserFileOverride() = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tk_syn_user_presets_panel_test.json");
    synUserFileOverride().deleteFile();
    synUser().clear(); synUserLoaded() = true;

    auto sp = std::make_unique<Song>(); Song& s = *sp;
    s.initEmpty();
    auto pnl = std::make_unique<SynthPanel> (s);
    SynthPanel& p = *pnl;
    p.setInstrument (0);
    p.setBounds (0, 0, 1300, 900);
    auto lay = [&] (int w) { p.setMaxHeight (0); p.setBounds (0, 0, w, 901); p.setBounds (0, 0, w, p.requiredHeight (w)); };
    auto& in = s.instruments[0];

    // ---- every engine, every page, five widths: the rail is clear of the page, nothing outside or overlapping, every dial in the common look
    {
        juce::StringArray bad; int layouts = 0;
        for (const int eng : { 0, 1, 2, 3, 4 })
        {
            const juce::String E = "engine " + juce::String (eng);
            p.testSetEngine (eng);
            for (const int page : { 0, 1, 2, 3 })
            {
                if (eng >= 4 && page == 1) continue;   // (no MOD page with the analog engine and on the Layers page)
                const juce::String P = E + " page " + juce::String (page);
                p.testPickPage (page);
                lay (1300);
                if (p.testPage() != page) bad.add (P + ": the button did not choose the page");
                const int groupsNow = p.testShownGroups();
                if (page == 1 && groupsNow != 10) bad.add (P + ": " + juce::String (groupsNow) + " groups");
                if (page == 2 && groupsNow != (eng >= 4 ? 4 : 5)) bad.add (P + ": " + juce::String (groupsNow) + " groups (want four effect slots and the macros)");
                if (page == 3 && groupsNow != (eng == 4 ? 1 : 3)) bad.add (P + ": " + juce::String (groupsNow) + " groups (want PLAY and TOUCH and the macros)");
                for (const int w : { 700, 1000, 1300, 1700, 1900 })
                {
                    lay (w); ++layouts;
                    const juce::String W = P + " at " + juce::String (w) + " wide";
                    if (! p.testPageButtonsClear()) bad.add (W + ": the buttons of the rail are not clear");
                    if (p.testRailIntrusions() > 0 || p.testRailMacros() != (eng >= 4 ? 0 : 4)) bad.add (W + ": the rail is not clear of the page / " + juce::String (p.testRailMacros()) + " macros");
                    if (eng == 4 && page == 0) continue;   // (the analog panel is scaled by its own rules, tested with the analog page)
                    int outside = 0, dw = 0, dh = 0; float sc = 0.0f;
                    p.testClassicRows (&dw, &dh, &sc, &outside);
                    if (outside > 0) bad.add (W + ": " + juce::String (outside) + " boxes, dials or pictures outside the page");
                    if (p.testOverlaps() > 0) bad.add (W + ": " + juce::String (p.testOverlaps()) + " controls overlap");
                    if (sc < 0.3f || sc > 1.5f) bad.add (W + ": scale " + juce::String (sc, 2));
                }
                lay (1300);
                if (! (eng == 4 && page == 0) && p.testDialsOutOfLook() > 0) bad.add (P + ": dials are not in the common look");
            }
        }
        log << "synth panel: the left rail (PLAY, SOUND, MOD, FX and the four macros; no MOD and no macros with the analog engine and the Layers page), " << layouts << " layouts (6 engines x pages x 5 widths from 700 to 1900): rail clear of the page, nothing outside or overlapping, the FX page has four slots, the PLAY page two groups, dials in the common look" << fail (bad) << "\n";
    }

    // ---- the FX page (0.3.126; since 0.3.162 a compact effect panel in every slot)
    {
        juce::StringArray bad;
        p.testSetEngine (0); p.testPickPage (2); lay (1300);
        for (int sl = 0; sl < 4; ++sl) if (p.testFxDials (sl) != 0 || in.fxType[sl] != 0 || ! p.testFxPanel (sl).isVisible() || ! p.testFxPanel (sl).compact()) bad.add ("slot " + juce::String (sl + 1) + " is not an empty panel");
        if (in.hasSynFx()) bad.add ("a fresh instrument has effect processing");
        if (p.testFxShownControls() != 0) bad.add (juce::String (p.testFxShownControls()) + " controls behind the panels are shown");
        auto event = [] (FxPanel& f, juce::Point<float> at, juce::Point<float> from, int clicks)
        {
            const auto now = juce::Time::getCurrentTime();
            return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &f, &f, now, from, now, clicks, at != from);
        };
        auto drag = [&event] (FxPanel& f, juce::Point<float> from, juce::Point<float> to) { f.mouseDown (event (f, from, from, 1)); if (from != to) f.mouseDrag (event (f, to, from, 1)); f.mouseUp (event (f, to, from, 1)); };
        auto click = [&drag] (FxPanel& f, juce::Rectangle<int> r) { drag (f, r.getCentre().toFloat(), r.getCentre().toFloat()); };
        int wrong = 0, wrongDefaults = 0, changes = 0, outsideCells = 0, knobs = 0, chips = 0, switches = 0;
        for (int t = 1; t < kNumEffects; ++t)
            for (int sl = 0; sl < 4; ++sl)
            {
                p.testFxType (sl, t); ++changes;
                const auto& d = effectDef (t);
                auto& f = p.testFxPanel (sl);
                const juce::String E = juce::String (d.name) + " in slot " + juce::String (sl + 1);
                if (in.fxType[sl] != t || f.getType() != t || p.testFxDials (sl) != (t == kFxSpectral ? 8 : t == 13 ? d.numParams - 1 : d.numParams)) { ++wrong; continue; }   // (Spectral: its eight main settings; Convolver: no file of its own in a synth)
                for (int k = 0; k < d.numParams; ++k) if (std::abs (in.fxP[sl][k] - d.params[k].def) > 1.0e-4f * (1.0f + std::abs (d.params[k].def))) ++wrongDefaults;
                if (f.summaryText().isEmpty() || f.nameRect().intersects (f.power())) bad.add (E + ": header");
                const auto& cs = f.controls();
                for (size_t i = 0; i < cs.size(); ++i)
                {
                    if (! f.getLocalBounds().contains (cs[i].cell) || cs[i].cell.intersects (f.screen())) ++outsideCells;
                    for (size_t j = 0; j < i; ++j) if (cs[i].cell.intersects (cs[j].cell)) ++outsideCells;
                }
                (void) f.createComponentSnapshot (f.getLocalBounds());
                if (sl == (t % 4))   // every control of every effect, once, in one of the slots
                    for (const auto& c : cs)
                    {
                        const int k = c.prm; const auto& pd = d.params[k]; const juce::String C = E + ", " + pd.name;
                        float& v = in.fxP[sl][k];
                        if (c.kind == FxPanel::Kind::Knob)
                        {
                            ++knobs;
                            const auto at = f.controlRect (k).getCentre().toFloat();
                            f.change (k, pd.min); const float low = v;
                            drag (f, at, at.translated (0.0f, -120.0f)); if (! (v > low)) bad.add (C + ": the knob does not turn up");
                            drag (f, at, at.translated (0.0f, 600.0f)); if (std::abs (v - low) > 0.001f) bad.add (C + ": the knob does not reach its minimum");
                            f.mouseDoubleClick (event (f, at, at, 2)); if (std::abs (v - pd.def) > 0.001f * (1.0f + std::abs (pd.def))) bad.add (C + ": double-click gives " + juce::String (v));
                        }
                        else if (c.kind == FxPanel::Kind::Chips)
                            for (int o = 0; o < (int) c.options.size(); ++o) { ++chips; click (f, f.controlRect (k, o)); if (std::abs (v - c.options[(size_t) o].second) > 0.001f) bad.add (C + ": choice " + c.options[(size_t) o].first); }
                        else
                        {
                            ++switches;
                            const float was = v; click (f, f.controlRect (k)); const float then = v; click (f, f.controlRect (k));
                            if (std::abs (then - (was > 0.5f ? 0.0f : 1.0f)) > 0.001f || std::abs (v - (was > 0.5f ? 1.0f : 0.0f)) > 0.001f) bad.add (C + ": switch");
                        }
                    }
                click (f, f.power()); if (in.fxBypass[sl] != 1 || ! f.isBypassed()) bad.add (E + ": bypass");
                click (f, f.power()); if (in.fxBypass[sl] != 0 || f.isBypassed()) bad.add (E + ": active again");
                p.testFxType (sl, 0);
                if (p.testFxDials (sl) != 0 || in.hasSynFx()) ++wrong;
            }
        if (wrong > 0 || wrongDefaults > 0 || outsideCells > 0) bad.add ("after " + juce::String (changes) + " effect changes: " + juce::String (wrong) + " wrong panels, " + juce::String (wrongDefaults) + " wrong default values, " + juce::String (outsideCells) + " controls outside or overlapping");
        // the pictures: a drag sets the values, and is one undo step
        p.testFxType (0, 2);
        {
            auto& f = p.testFxPanel (0); auto& view = static_cast<fxview::DelayView&> (f.display());
            const auto a = view.taps(); const float x = a.getX() + view.lead() + view.room() / 5.0f;
            const float time = in.fxP[0][0], fb = in.fxP[0][1];
            drag (f, a.getCentre(), { x + 1.0f, a.getCentreY() - 28.0f });
            if (std::abs (in.fxP[0][0] - 1.0f) > 0.001f || std::abs (in.fxP[0][1] - (fb + 0.2f)) > 0.02f) bad.add ("delay picture: " + juce::String (in.fxP[0][0], 3) + " / " + juce::String (in.fxP[0][1], 3));
            p.undo();
            if (std::abs (in.fxP[0][0] - time) > 0.001f || std::abs (in.fxP[0][1] - fb) > 0.001f) bad.add ("one undo does not take back a drag in the picture");
            p.redo(); if (std::abs (in.fxP[0][0] - 1.0f) > 0.001f) bad.add ("redo of a drag in the picture");
        }
        if (! in.hasSynFx()) bad.add ("a delay in slot 1 does not switch the effect processing on");
        p.testFxType (1, kFxHalftime);
        {
            auto& f = p.testFxPanel (1); auto& view = static_cast<fxview::HalfView&> (f.display());
            const auto from = view.fadePoint (0); drag (f, from, from.translated (view.fades().getWidth() * 0.4f, 0.0f));
            if (std::abs (in.fxP[1][5] - 0.4f) > 0.05f || in.fxP[1][6] != 0.0f) bad.add ("DividedTime picture: fade in " + juce::String (in.fxP[1][5], 3));
        }
        p.testFxType (1, 5);
        { auto& f = p.testFxPanel (1); f.change (1, f.parseValue (1, "1000")); }   // (Distort > Tone, 200..20000 Hz, as typed)
        if (std::abs (in.fxP[1][1] - 1000.0f) > 0.01f) bad.add ("1000 typed into the Tone knob gave " + juce::String (in.fxP[1][1], 1) + " Hz");
        // undo / redo of an effect change: the old effect, its panel and its values come back
        p.testFxType (2, 4);
        p.testFxPanel (2).change (1, 6.0f);
        const float depth = in.fxP[2][1];
        p.testFxType (2, 5);
        if (in.fxType[2] != 5 || p.testFxPanel (2).getType() != 5) bad.add ("slot 3 did not change to Distort");
        p.undo();
        if (in.fxType[2] != 4 || std::abs (in.fxP[2][1] - depth) > 1.0e-3f || p.testFxPanel (2).getType() != 4)
            bad.add ("undo of another effect did not bring the old effect and its values back (type " + juce::String (in.fxType[2]) + ", depth " + juce::String (in.fxP[2][1], 3) + " against " + juce::String (depth, 3) + ")");
        p.redo();
        if (in.fxType[2] != 5 || p.testFxPanel (2).getType() != 5) bad.add ("redo did not bring the new effect back");
        // bypass of a slot: through its switch, undo
        p.testFxType (3, 1);
        click (p.testFxPanel (3), p.testFxPanel (3).power());
        if (in.fxBypass[3] != 1) bad.add ("the switch of slot 4 did not reach the instrument");
        p.undo();
        if (in.fxBypass[3] != 0 || p.testFxPanel (3).isBypassed() || p.testFxPanel (3).getType() != 1) bad.add ("undo of the bypass");
        p.redo();
        if (in.fxBypass[3] != 1 || ! p.testFxPanel (3).isBypassed() || p.testFxDials (3) != effectDef (1).numParams) bad.add ("redo of the bypass");
        click (p.testFxPanel (3), p.testFxPanel (3).power());
        // the page with four effects: nothing outside or overlapping at any width, and in the instrument window as it opens all four panels are in sight
        p.testFxType (3, kFxStretch);
        for (const int w : { 700, 1000, 1180, 1700, 1900 })
        {
            lay (w);
            int outside = 0; p.testClassicRows (nullptr, nullptr, nullptr, &outside);
            if (outside > 0 || p.testOverlaps() > 0) bad.add ("four effects at " + juce::String (w) + " wide: " + juce::String (outside) + " outside, " + juce::String (p.testOverlaps()) + " overlapping");
        }
        const int avail = 640 - 24 - SampleView::kSynthPicH;   // (the instrument window as it opens: its height less the status line and the picture)
        for (const int eng : { 0, 1, 2, 3, 4 })
        {
            p.testSetEngine (eng); p.testPickPage (2);
            for (int sl = 0; sl < 4; ++sl) p.testFxType (sl, 2 + sl);
            p.setMaxHeight (avail); p.setBounds (0, 0, 1168, p.requiredHeight (1168));   // (1180 wide less the scroll bar)
            for (int sl = 0; sl < 4; ++sl)
            {
                const auto b = p.testFxPanel (sl).getBoundsInParent();
                if (b.getBottom() > avail + 1 || b.getRight() > 1169 || b.getWidth() < 430) bad.add ("engine " + juce::String (eng) + ", slot " + juce::String (sl + 1) + " in the instrument window: " + b.toString());
            }
        }
        p.setMaxHeight (0); p.testSetEngine (0); p.testPickPage (2); lay (1300);
        if (p.testDialsOutOfLook() > 0) bad.add ("dials of the FX page are not in the common look");
        for (int sl = 0; sl < 4; ++sl) p.testFxType (sl, 0);
        if (in.hasSynFx()) bad.add ("empty slots still switch the effect processing on");
        log << "synth panel, FX page: " << changes << " effect changes in the four compact panels, " << knobs << " knobs, " << chips << " choices and " << switches << " switches reach the instrument, bypass, pictures (one drag = one undo step), undo / redo, all four panels in sight in the instrument window with every engine"
            << fail (bad) << "\n";
    }

    // ---- the PLAY page: the boxes and dials reach the instrument; the FM group of the oscillators is there with the engines that have oscillators
    {
        juce::StringArray bad;
        p.testSetEngine (0); p.testPickPage (3); lay (1300);
        p.testSetCombo ("PLAY", 0, 2);
        if (in.playMode != 2) bad.add ("the play mode box did not reach the instrument");
        p.testSetCombo ("PLAY", 1, 1);
        if (in.glideMode != 1) bad.add ("the glide mode box did not reach the instrument");
        p.undo();
        if (in.glideMode != 0 || in.playMode != 2) bad.add ("undo of the glide mode");
        p.redo();
        if (in.glideMode != 1 || in.playMode != 2) bad.add ("redo of the glide mode");
        int typed = 0; const int typedBad = p.testTypeValues (typed);
        if (typedBad > 0 || typed < 7) bad.add (juce::String (typedBad) + " of " + juce::String (typed) + " values typed on the PLAY page did not reach the instrument");
        if (in.playVoices < 1 || in.bendRange < 1 || in.glide <= 0.0f) bad.add ("the Voices / Bend / Glide dials did not reach the instrument (" + juce::String (in.playVoices) + " / " + juce::String (in.bendRange) + " / " + juce::String (in.glide, 3) + ")");
        // the FM group
        int shownWith = 0;
        for (const int eng : { 0, 1, 2, 3, 4 })
        {
            p.testSetEngine (eng); p.testPickPage (0); lay (1300);
            const bool want = eng == 0 || eng == 1;
            if (p.testGroupShown ("OSC FM") != want) bad.add ("engine " + juce::String (eng) + ": the OSC FM group is " + (want ? "missing" : "shown"));
            if (want) ++shownWith;
        }
        p.testSetEngine (0); lay (1300);
        int typed2 = 0; const int typedBad2 = p.testTypeValues (typed2);
        if (typedBad2 > 0) bad.add (juce::String (typedBad2) + " of " + juce::String (typed2) + " values typed on the SOUND page did not reach the instrument");
        if (std::abs (in.fmB2A - 0.37f) > 0.02f || std::abs (in.fmA2B - 0.37f) > 0.02f) bad.add ("the FM dials B > A / A > B did not reach the instrument (" + juce::String (in.fmB2A, 3) + " / " + juce::String (in.fmA2B, 3) + ")");
        log << "synth panel, PLAY page: play mode and glide mode boxes with undo / redo, " << typed << " values typed into the dials, the OSC FM group (B > A, A > B) shown with " << shownWith << " of 5 models (not with the granular, additive and analog ones), " << typed2 << " values typed on the SOUND page" << fail (bad) << "\n";
    }

    // ---- the preset bar of every engine but the analog one: banks, presets, < >, INIT, SAVE, DELETE, undo
    {
        juce::StringArray bad; int steps = 0;
        for (const int eng : { 0, 1, 2, 3, 4 })
        {
            const juce::String E = "engine " + juce::String (eng);
            p.testSetEngine (eng); p.testPickPage (0); lay (1300);
            if (eng == 4)
            {
                if (p.testPresetRowVisible() || p.testPresetRowButtonsVisible() != 0) bad.add (E + ": the preset bar shows on the analog page (it has its own)");
                continue;
            }
            for (const int w : { 700, 1000, 1300, 1900 })
            {
                lay (w);
                if (! p.testPresetRowVisible()) bad.add (E + ": the preset bar is not in place at " + juce::String (w) + " wide");
                if (w >= 1300 && p.testPresetRowButtonsVisible() != 2) bad.add (E + ": SAVE / DELETE are not shown at " + juce::String (w) + " wide");
                if (p.testOverlaps() > 0) bad.add (E + ": controls overlap at " + juce::String (w) + " wide");
            }
            lay (1300);
            p.testInitPreset();   // (the Classic engine is still the instrument of the earlier tests: every control back on its default)
            if (vaRenderInst (in, 60, 0.5, 0.8) != vaRenderInst (defaultSynth (eng), 60, 0.5, 0.8)) bad.add (E + ": INIT VOICE does not sound like the default synth");
            auto fac = synFactoryOf (eng);
            {   // the order of the Bank / Voice boxes and of < >: bank by bank (the banks in the order they first appear), the list order inside a bank
                std::vector<juce::String> bankOrder;
                for (int i : fac) { const juce::String bk = synFactory()[(size_t) i].bank; if (std::find (bankOrder.begin(), bankOrder.end(), bk) == bankOrder.end()) bankOrder.push_back (bk); }
                auto rankOf = [&] (int i) { return (int) (std::find (bankOrder.begin(), bankOrder.end(), juce::String (synFactory()[(size_t) i].bank)) - bankOrder.begin()); };
                std::stable_sort (fac.begin(), fac.end(), [&] (int x, int y) { return rankOf (x) < rankOf (y); });
            }
            const int nf = (int) fac.size();
            auto facName = [&] (int k) { return juce::String (synFactory()[(size_t) fac[(size_t) k]].name); };
            if (p.testPresetCount() != nf || nf < 200) bad.add (E + ": " + juce::String (p.testPresetCount()) + " presets (" + juce::String (nf) + " factory)");
            if (p.testBankText().isEmpty()) bad.add (E + ": no bank shown");
            const juce::String name0 = in.name;
            const auto plain = vaRenderInst (in, 60, 0.5, 0.8);
            p.testPickPreset (3); ++steps;
            if (in.name != facName (3) || in.engine != eng) bad.add (E + ": the preset did not name the instrument (" + in.name + ")");
            if (p.testPresetText() != in.name) bad.add (E + ": the preset box shows '" + p.testPresetText() + "'");
            if (p.testBankText() != juce::String (synFactory()[(size_t) fac[3]].bank)) bad.add (E + ": the bank box shows '" + p.testBankText() + "'");
            if (vaRenderInst (in, 60, 0.5, 0.8) == plain) bad.add (E + ": the preset sounds like the plain synth");
            p.undo();
            if (in.name != name0 || vaRenderInst (in, 60, 0.5, 0.8) != plain) bad.add (E + ": undo did not bring the old sound and name back");
            p.redo();
            if (in.name != facName (3)) bad.add (E + ": redo did not bring the preset back");
            p.testStepPreset (1); ++steps; if (in.name != facName (4)) bad.add (E + ": > gave " + in.name);
            p.testStepPreset (-1); ++steps; if (in.name != facName (3)) bad.add (E + ": < gave " + in.name);
            p.testPickPreset (0); p.testStepPreset (-1); if (in.name != facName (nf - 1)) bad.add (E + ": < at the first preset gave " + in.name + " (want the last)");
            p.testStepPreset (1); if (in.name != facName (0)) bad.add (E + ": > at the last preset gave " + in.name + " (want the first)");
            p.testPickPreset (5);
            p.testInitPreset(); ++steps;
            if (in.name != defaultSynth (eng).name || vaRenderInst (in, 60, 0.5, 0.8) != plain) bad.add (E + ": INIT did not bring the default synth back");
            // SAVE: a preset of the user's own, in the USER bank, by name; picked again later; DELETE
            p.testPickPreset (2);
            in.cutoff = juce::jlimit (30.0f, 18000.0f, in.cutoff * 0.5f + 100.0f);
            p.refresh();
            const juce::String mine = "Panel Test " + juce::String (eng);
            p.testSavePreset (mine); ++steps;
            if (p.testPresetCount() != nf + 1 || in.name != mine || p.testBankText() != "USER" || p.testPresetText() != mine) bad.add (E + ": SAVE: " + juce::String (p.testPresetCount()) + " presets, name '" + in.name + "', bank '" + p.testBankText() + "'");
            if (! synUserFileOverride().existsAsFile()) bad.add (E + ": SAVE wrote no file");
            const auto saved = vaRenderInst (in, 60, 0.5, 0.8);
            p.testPickPreset (1);
            if (in.name != facName (1)) bad.add (E + ": a factory preset after SAVE");
            p.testPickPreset (nf);
            if (in.name != mine || vaRenderInst (in, 60, 0.5, 0.8) != saved) bad.add (E + ": the saved preset came back as another sound");
            if (eng == 0)
            {
                p.testSetEngine (1); lay (1300);
                if (p.testPresetCount() != (int) synFactoryOf (1).size()) bad.add ("a preset of the Classic engine is in the list of the Wavetable engine");
                p.testSetEngine (0); lay (1300);
                if (p.testPresetCount() != nf + 1) bad.add ("the user preset is gone after another engine was shown");
            }
            p.testDeletePreset (mine); ++steps;
            if (p.testPresetCount() != nf) bad.add (E + ": DELETE left " + juce::String (p.testPresetCount()) + " presets");
        }
        {   // the stack presets of the layer rack: a factory one replaces the whole synth, one of the user's own is saved, picked again and deleted
            p.testSetEngine (1); lay (1300); p.testInitPreset();
            const juce::String before = in.name;
            const int five = synFactoryIndex (5, "Five Layers");
            if (five < 0) bad.add ("no factory stack preset");
            else
            {
                p.testPickStack (five); ++steps;
                if (! layers::isStack (in) || layers::count (in) < 2 || in.name != "Five Layers" || p.layerIndex() != layers::first (in)) bad.add ("a factory stack preset: " + juce::String (layers::count (in)) + " layers, " + in.name);
                p.undo();
                if (layers::isStack (in) || in.engine != 1 || in.name != before) bad.add ("undo of a stack preset");
                p.redo();
                p.saveStackPreset ("Panel Stack"); ++steps;
                if (synUserOf (5).size() != 1 || in.name != "Panel Stack") bad.add ("saving a stack preset");
                const auto saved = vaRenderInst (in, 60, 0.5, 0.8);
                const int n = layers::count (in);
                p.undo(); p.testInitPreset();
                if (! synUserOf (5).empty())
                {
                    p.testPickStack (-1, synUserOf (5)[0]); ++steps;
                    if (layers::count (in) != n || vaRenderInst (in, 60, 0.5, 0.8) != saved) bad.add ("the saved stack preset came back as another sound");
                }
                p.deleteStackPreset ("Panel Stack"); ++steps;
                if (! synUserOf (5).empty()) bad.add ("deleting a stack preset");
            }
        }
        log << "synth panel, preset bar and stack presets: banks and presets of the Classic, Wavetable, Granular and Additive models (none on the analog page, which has its own), in place at 700 to 1900 wide, a pick names the instrument and changes the sound, undo / redo, < > wrap around, INIT, SAVE into USER (kept in the file, picked again = the same sound, not in another engine's list), DELETE (" << steps << " steps)" << fail (bad) << "\n";
    }
    synUserFileOverride().deleteFile();
    synUserFileOverride() = juce::File();
    synUser().clear();
    return log;
}

inline juce::String runAnalogTests()
{
    juce::String log = "---- analog engine (engine 4)\n";
    log << runEngineGoldenTest (true);
    log << "---- layers engine (engine 5)\n";
    log << runLayersTests();
    log << "---- modulation (0.3.125)\n";
    log << runModTests();
    log << "---- finishing touches (0.3.126)\n";
    log << runPlayFxTests();
    log << runSynPresetTests();
    log << runSynPanelFinishTests();
    log << runAnalogDspTests();
    log << runAnalogVoiceTests();
    log << runAnalogPresetTests();
    log << runMicrotonalTests();
    return log;
}
}
