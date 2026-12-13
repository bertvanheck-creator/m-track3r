#pragma once
// Data of the advanced synth engines: the band-limited wavetables (kTables tables of kFrames frames, one copy per octave so a
// high note never aliases) and the built-in grain textures of the granular engine. Built once, on the first get() (the Engine
// constructor asks for it, so never on the audio thread), read-only afterwards.
#include <juce_core/juce_core.h>
#include "Song.h"
#include <cmath>
#include <vector>

namespace tk
{
struct SynthTables
{
    static constexpr int kTables = 12, kFrames = 16, kSize = 2048, kLevels = 11, kTextures = 4, kTexRate = 44100, kTexLen = kTexRate * 3;

    static const char* tableName (int t)
    {
        static const char* n[] = { "Basic shapes", "Pulse width", "Harmonic sweep", "Vowels", "Sync saw", "Wavefolder", "Organ", "Digital", "FM bells", "Resonance", "Octaves", "Metal" };
        return n[juce::jlimit (0, kTables - 1, t)];
    }
    static const char* textureName (int t)
    {
        static const char* n[] = { "Pad", "Voices", "Bells", "Noise" };
        return n[juce::jlimit (0, kTextures - 1, t)];
    }

    // One frame: kSize samples + 1 guard sample (a copy of the first), so linear interpolation needs no wrap.
    // Level L holds the harmonics up to 1024 >> L.
    const float* frame (int table, int level, int fr) const
    {
        return wt.data() + (size_t) ((table * kLevels + level) * kFrames + fr) * (size_t) (kSize + 1);
    }
    const std::vector<float>& texture (int t) const { return tex[juce::jlimit (0, kTextures - 1, t)]; }

    static constexpr int kUser = kTables;   // table number of the wavetable the user imported (Instrument::wtUser)

    // A frame of a built-in table, or of the imported one when `table` is kUser and there is one
    const float* frameFor (const UserWavetable* u, int table, int level, int fr) const
    {
        if (table >= kTables && u != nullptr && u->mip.size() == (size_t) kLevels * kFrames * (size_t) (kSize + 1))
            return u->mip.data() + (size_t) (level * kFrames + fr) * (size_t) (kSize + 1);
        return frame (juce::jmin (table, kTables - 1), level, fr);
    }

    // Imported wavetable: 16 frames of 2048 samples -> the band-limited copies per octave, every frame at the same peak level
    static std::shared_ptr<UserWavetable> buildUser (const juce::String& name, std::vector<float> src)
    {
        auto u = std::make_shared<UserWavetable>();
        u->name = name;
        src.resize ((size_t) kFrames * kSize, 0.0f);
        u->mip.assign ((size_t) kLevels * kFrames * (size_t) (kSize + 1), 0.0f);
        const Fft fft;
        std::vector<double> re (kSize), im (kSize), r2 (kSize), i2 (kSize);
        for (int f = 0; f < kFrames; ++f)
        {
            for (int i = 0; i < kSize; ++i) { re[(size_t) i] = src[(size_t) (f * kSize + i)]; im[(size_t) i] = 0.0; }
            fft.run (re.data(), im.data(), false);
            re[0] = im[0] = 0.0;
            re[(size_t) kSize / 2] = im[(size_t) kSize / 2] = 0.0;
            double scale = 1.0;
            for (int lv = 0; lv < kLevels; ++lv)
            {
                const int top = juce::jmin (kSize / 2 - 1, (kSize / 2) >> lv);
                for (int k = 0; k < kSize; ++k)
                {
                    const int h = k <= kSize / 2 ? k : kSize - k;
                    const bool keep = h >= 1 && h <= top;
                    r2[(size_t) k] = keep ? re[(size_t) k] : 0.0; i2[(size_t) k] = keep ? im[(size_t) k] : 0.0;
                }
                fft.run (r2.data(), i2.data(), true);
                if (lv == 0)
                {
                    double peak = 1.0e-9;
                    for (double v : r2) peak = juce::jmax (peak, std::abs (v));
                    scale = peak > 1.0e-6 ? 0.9 / peak : 0.0;   // (a silent frame stays silent)
                }
                auto* dst = u->mip.data() + (size_t) (lv * kFrames + f) * (size_t) (kSize + 1);
                for (int i = 0; i < kSize; ++i) dst[i] = (float) (r2[(size_t) i] * scale);
                dst[kSize] = dst[0];
            }
        }
        u->src = std::move (src);
        return u;
    }

    // Audio -> 16 frames of 2048 samples. A file whose length is a whole number of 2048-sample cycles (the usual wavetable format)
    // is read cycle by cycle (16 of them, spread evenly over the file); any other audio is cut into 16 equal pieces, each stretched
    // to one cycle and levelled so its end meets its start.
    static std::vector<float> framesFromAudio (const float* mono, int n)
    {
        std::vector<float> out ((size_t) kFrames * kSize, 0.0f);
        if (mono == nullptr || n < 2) return out;
        if (n % kSize == 0 && n / kSize <= 1024)
        {
            const int nf = n / kSize;
            for (int f = 0; f < kFrames; ++f)
            {
                const int sf = nf <= 1 ? 0 : (int) std::lround ((double) f * (nf - 1) / (kFrames - 1));
                for (int i = 0; i < kSize; ++i) out[(size_t) (f * kSize + i)] = mono[sf * kSize + i];
            }
            return out;
        }
        const double seg = (double) n / kFrames;
        for (int f = 0; f < kFrames; ++f)
        {
            float* d = out.data() + (size_t) f * kSize;
            for (int i = 0; i < kSize; ++i)
            {
                const double x = juce::jmin ((double) n - 1.001, f * seg + (double) i * seg / kSize);
                const int q = (int) x;
                d[i] = mono[q] + (mono[juce::jmin (n - 1, q + 1)] - mono[q]) * (float) (x - q);
            }
            const float jump = d[kSize - 1] - d[0];
            for (int i = 0; i < kSize; ++i) d[i] -= jump * (float) i / (float) (kSize - 1);
        }
        return out;
    }

    static const SynthTables& get() { static const SynthTables t; return t; }

private:
    std::vector<float> wt;
    std::vector<float> tex[kTextures];

    SynthTables() { buildWavetables(); buildTextures(); }

    struct Fft
    {
        std::vector<double> cs, sn;
        std::vector<int> rev;
        Fft()
        {
            cs.resize (kSize / 2); sn.resize (kSize / 2); rev.resize (kSize);
            for (int i = 0; i < kSize / 2; ++i) { cs[(size_t) i] = std::cos (juce::MathConstants<double>::twoPi * i / kSize); sn[(size_t) i] = std::sin (juce::MathConstants<double>::twoPi * i / kSize); }
            for (int i = 0; i < kSize; ++i) { int r = 0; for (int b = 0; b < 11; ++b) if (i & (1 << b)) r |= 1 << (10 - b); rev[(size_t) i] = r; }
        }
        void run (double* re, double* im, bool inverse) const
        {
            for (int i = 0; i < kSize; ++i) { const int j = rev[(size_t) i]; if (j > i) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); } }
            for (int len = 2; len <= kSize; len <<= 1)
            {
                const int half = len / 2, stp = kSize / len;
                for (int i = 0; i < kSize; i += len)
                    for (int k = 0; k < half; ++k)
                    {
                        const double wr = cs[(size_t) (k * stp)], wi = inverse ? sn[(size_t) (k * stp)] : -sn[(size_t) (k * stp)];
                        const int a = i + k, b = a + half;
                        const double xr = re[b] * wr - im[b] * wi, xi = re[b] * wi + im[b] * wr;
                        re[b] = re[a] - xr; im[b] = im[a] - xi; re[a] += xr; im[a] += xi;
                    }
            }
        }
    };

    // One cycle of frame f (0..15) of a table, not band-limited yet
    static void makeFrame (int table, int f, double* out, const double* sinTab)
    {
        const double x = (double) f / (kFrames - 1), twoPi = juce::MathConstants<double>::twoPi;
        auto harm = [&] (const double* amp, int count)   // sum of sine harmonics 1..count
        {
            for (int i = 0; i < kSize; ++i)
            {
                double s = 0.0;
                for (int h = 1; h <= count; ++h) if (amp[h] != 0.0) s += amp[h] * sinTab[(h * i) & (kSize - 1)];
                out[i] = s;
            }
        };
        double amp[80] {};
        switch (table)
        {
            case 0:   // sine -> triangle -> saw -> square
            {
                const double seg = x * 3.0; const int a = juce::jmin (2, (int) seg); const double fr = seg - a;
                for (int i = 0; i < kSize; ++i)
                {
                    const double p = (double) i / kSize;
                    const double sh[4] = { std::sin (twoPi * p), p < 0.25 ? 4.0 * p : p < 0.75 ? 2.0 - 4.0 * p : 4.0 * p - 4.0,
                                           2.0 * (p + 0.5 - std::floor (p + 0.5)) - 1.0, p < 0.5 ? 1.0 : -1.0 };
                    out[i] = sh[a] + (sh[a + 1] - sh[a]) * fr;
                }
                break;
            }
            case 1:   // pulse, 50% -> 5%
            {
                const double w = 0.5 - 0.45 * x;
                for (int i = 0; i < kSize; ++i) out[i] = (double) i / kSize < w ? 1.0 : -1.0;
                break;
            }
            case 2:   // a band of harmonics that moves up
            {
                const double c = 1.0 + x * 15.0;
                for (int h = 1; h <= 40; ++h) amp[h] = std::exp (-(h - c) * (h - c) / (2.0 * 1.3 * 1.3)) + 0.2 / h;
                harm (amp, 40);
                break;
            }
            case 3:   // vowels a e i o u (formants over a 110 Hz voice)
            {
                static const double F[5][3] = { { 800, 1150, 2900 }, { 400, 1700, 2600 }, { 270, 2140, 2950 }, { 450, 800, 2830 }, { 325, 700, 2700 } };
                const double seg = x * 4.0; const int a = juce::jmin (3, (int) seg); const double fr = seg - a;
                for (int h = 1; h <= 64; ++h)
                {
                    double s = 0.08 / h;
                    for (int k = 0; k < 3; ++k)
                    {
                        const double fk = F[a][k] + (F[a + 1][k] - F[a][k]) * fr, bw = 80.0 + 50.0 * k, d = (h * 110.0 - fk) / bw;
                        s += (k == 0 ? 1.0 : k == 1 ? 0.6 : 0.3) * std::exp (-d * d);
                    }
                    amp[h] = s;
                }
                harm (amp, 64);
                break;
            }
            case 4:   // saw hard-synced to a slave 1x .. 8x faster
            {
                const double ratio = 1.0 + x * 7.0;
                for (int i = 0; i < kSize; ++i) { const double q = (double) i / kSize * ratio; out[i] = (2.0 * (q - std::floor (q)) - 1.0) * (1.0 - 0.6 * (double) i / kSize); }
                break;
            }
            case 5:   // sine through a wavefolder
            {
                const double g = 1.0 + x * 7.0;
                for (int i = 0; i < kSize; ++i) out[i] = std::sin (g * juce::MathConstants<double>::halfPi * std::sin (twoPi * i / kSize));
                break;
            }
            case 6:   // organ drawbar settings
            {
                static const int hn[9] = { 1, 2, 3, 4, 5, 6, 8, 10, 12 };
                static const double P[5][9] = { { 1, 0, 0, 0, 0, 0, 0, 0, 0 }, { 1, .8, .5, 0, 0, 0, 0, 0, 0 }, { 1, .9, .3, .8, 0, .5, 0, 0, 0 },
                                                { .8, .6, .8, .7, .5, .6, .7, .4, .3 }, { 1, 1, 1, 1, 1, 1, 1, 1, 1 } };
                const double seg = x * 4.0; const int a = juce::jmin (3, (int) seg); const double fr = seg - a;
                for (int k = 0; k < 9; ++k) amp[hn[k]] = P[a][k] + (P[a + 1][k] - P[a][k]) * fr;
                harm (amp, 12);
                break;
            }
            case 8:   // FM bells: a sine bent by a sine three times as fast, deeper and deeper
            {
                const double idx = x * 5.0;
                for (int i = 0; i < kSize; ++i) { const double p = twoPi * i / kSize; out[i] = std::sin (p + idx * std::sin (3.0 * p)); }
                break;
            }
            case 9:   // resonance: a narrow peak that climbs through the harmonics (a filter sweep frozen in a table)
            {
                const double c = 1.0 + x * 31.0;
                for (int h = 1; h <= 48; ++h) amp[h] = 1.4 * std::exp (-(h - c) * (h - c) / (2.0 * 0.9 * 0.9)) + 0.5 / (h * h) + (h == 1 ? 0.5 : 0.0);
                harm (amp, 48);
                break;
            }
            case 10:  // octaves: the fundamental, then one octave after another is added on top
            {
                static const int oc[6] = { 1, 2, 4, 8, 16, 32 };
                for (int k = 0; k < 6; ++k) amp[oc[k]] = juce::jlimit (0.0, 1.0, x * 5.0 - (k - 1.0)) / (1.0 + 0.25 * k);
                amp[1] = 1.0;
                harm (amp, 32);
                break;
            }
            case 11:  // metal: only the prime harmonics, more and more of them
            {
                static const int pr[14] = { 1, 2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41 };
                for (int k = 0; k < 14; ++k) amp[pr[k]] = juce::jlimit (0.0, 1.0, 1.0 + x * 13.0 - k) / std::sqrt ((double) (k + 1));
                harm (amp, 41);
                break;
            }
            case 7: default:  // digital: four random spectra, morphed
            {
                double key[4][41];
                unsigned rng = 0x1234567u;
                for (auto& k : key)
                    for (int h = 1; h <= 40; ++h)
                    {
                        rng = rng * 1664525u + 1013904223u;
                        const double r = (double) (rng >> 8) / 16777216.0;
                        k[h] = (r > 0.55 ? r : 0.0) / std::sqrt ((double) h);
                    }
                for (auto& k : key) k[1] = 1.0;
                const double seg = x * 3.0; const int a = juce::jmin (2, (int) seg); const double fr = seg - a;
                for (int h = 1; h <= 40; ++h) amp[h] = key[a][h] + (key[a + 1][h] - key[a][h]) * fr;
                harm (amp, 40);
                break;
            }
        }
    }

    void buildWavetables()
    {
        wt.assign ((size_t) kTables * kLevels * kFrames * (kSize + 1), 0.0f);
        const Fft fft;
        std::vector<double> sinTab (kSize), td (kSize), re (kSize), im (kSize), r2 (kSize), i2 (kSize);
        for (int i = 0; i < kSize; ++i) sinTab[(size_t) i] = std::sin (juce::MathConstants<double>::twoPi * i / kSize);
        for (int t = 0; t < kTables; ++t)
            for (int f = 0; f < kFrames; ++f)
            {
                makeFrame (t, f, td.data(), sinTab.data());
                re = td; std::fill (im.begin(), im.end(), 0.0);
                fft.run (re.data(), im.data(), false);
                re[0] = im[0] = 0.0;                          // no DC
                re[(size_t) kSize / 2] = im[(size_t) kSize / 2] = 0.0;
                double scale = 1.0;
                for (int lv = 0; lv < kLevels; ++lv)
                {
                    const int top = juce::jmin (kSize / 2 - 1, (kSize / 2) >> lv);   // highest harmonic kept
                    for (int k = 0; k < kSize; ++k)
                    {
                        const int h = k <= kSize / 2 ? k : kSize - k;
                        const bool keep = h >= 1 && h <= top;
                        r2[(size_t) k] = keep ? re[(size_t) k] : 0.0; i2[(size_t) k] = keep ? im[(size_t) k] : 0.0;
                    }
                    fft.run (r2.data(), i2.data(), true);
                    if (lv == 0)
                    {
                        double peak = 1.0e-9;
                        for (double v : r2) peak = juce::jmax (peak, std::abs (v));
                        scale = 0.9 / peak;                   // every frame at the same peak level
                    }
                    auto* dst = wt.data() + (size_t) ((t * kLevels + lv) * kFrames + f) * (size_t) (kSize + 1);
                    for (int i = 0; i < kSize; ++i) dst[i] = (float) (r2[(size_t) i] * scale);
                    dst[kSize] = dst[0];
                }
            }
    }

    // Three seconds each, pitched so that C-4 plays them as they are (the pitched ones are on C-4 = 261.63 Hz)
    void buildTextures()
    {
        const int N = kTexLen;
        const double sr = kTexRate, f0 = 261.6256, twoPi = juce::MathConstants<double>::twoPi;
        static constexpr int TS = 4096;
        std::vector<float> st (TS + 1);
        for (int i = 0; i <= TS; ++i) st[(size_t) i] = (float) std::sin (twoPi * i / TS);
        auto sn = [&st] (double ph) { const double x = (ph - std::floor (ph)) * TS; const int i = (int) x; return st[(size_t) i] + (st[(size_t) i + 1] - st[(size_t) i]) * (float) (x - i); };
        for (auto& t : tex) t.assign ((size_t) N, 0.0f);

        // 0 pad: 16 harmonics, each a detuned pair that slowly fades in and out
        for (int h = 1; h <= 16; ++h)
        {
            const double det = 0.0015 * (1.0 + (h % 3) * 0.4), a = 1.0 / std::pow ((double) h, 0.9), rate = 0.11 + 0.037 * h;
            double p1 = h * 0.37, p2 = h * 0.71;
            const double d1 = f0 * h * (1.0 + det) / sr, d2 = f0 * h * (1.0 - det) / sr;
            for (int i = 0; i < N; ++i)
            {
                const float am = (float) (a * (0.55 + 0.45 * sn (rate * i / sr + h * 0.27)));
                tex[0][(size_t) i] += am * (sn (p1) + sn (p2));
                p1 += d1; p2 += d2;
            }
        }
        // 1 voices: a sung note that walks through the vowels, with vibrato
        {
            static const double F[5][3] = { { 800, 1150, 2900 }, { 400, 1700, 2600 }, { 270, 2140, 2950 }, { 450, 800, 2830 }, { 325, 700, 2700 } };
            double ph = 0.0; float amp[31] {};
            for (int i = 0; i < N; ++i)
            {
                if ((i & 63) == 0)
                {
                    const double vp = (double) i / N * 5.0; const int a = juce::jmin (4, (int) vp), b = (a + 1) % 5; const double fr = vp - a;
                    for (int h = 1; h <= 30; ++h)
                    {
                        double s = 0.03 / h;
                        for (int k = 0; k < 3; ++k) { const double fk = F[a][k] + (F[b][k] - F[a][k]) * fr, d = (h * f0 - fk) / (110.0 + 60.0 * k); s += (k == 0 ? 1.0 : k == 1 ? 0.6 : 0.3) * std::exp (-d * d); }
                        amp[h] = (float) s;
                    }
                }
                ph += f0 * (1.0 + 0.004 * sn (5.2 * i / sr)) / sr;
                float s = 0.0f;
                for (int h = 1; h <= 30; ++h) s += amp[h] * sn (ph * h);
                tex[1][(size_t) i] = s;
            }
        }
        // 2 bells: a slow melody of struck inharmonic partials; the tails wrap around the end
        {
            static const double ratio[8] = { 1.0, 1.506, 2.0, 2.514, 3.011, 4.166, 5.433, 6.796 };
            static const int mel[6] = { 0, 7, 12, 4, 9, 16 };
            for (int j = 0; j < 6; ++j)
            {
                const double fn = f0 * std::pow (2.0, mel[j] / 12.0);
                const int start = j * (N / 6), dur = (int) (sr * 1.6);
                for (int k = 0; k < 8; ++k)
                {
                    const double d = fn * ratio[k] / sr, dec = 2.2 + 1.4 * k, a = 1.0 / (1.0 + k * 0.7);
                    if (d > 0.45) continue;
                    for (int i = 0; i < dur; ++i)
                        tex[2][(size_t) ((start + i) % N)] += (float) (a * std::exp (-dec * i / sr)) * sn (d * i);
                }
            }
        }
        // 3 noise: wind through a band-pass that sweeps, plus crackle
        {
            unsigned rng = 0x2545f491u; double ic1 = 0.0, ic2 = 0.0;
            for (int i = 0; i < N; ++i)
            {
                rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
                const double x = (double) (rng & 0xffffff) / 8388608.0 - 1.0;
                const double fc = 300.0 * std::pow (16.0, 0.5 + 0.5 * sn (0.37 * i / sr)), g = std::tan (juce::MathConstants<double>::pi * fc / sr), k = 0.35;
                const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2, v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
                ic1 = 2.0 * v1 - ic1; ic2 = 2.0 * v2 - ic2;
                tex[3][(size_t) i] = (float) (v1 * k * 2.0 + ((rng >> 24) > 253 ? x * 1.5 : 0.0) + x * 0.04);
            }
        }
        for (auto& t : tex)
        {
            float peak = 1.0e-9f;
            for (float v : t) peak = juce::jmax (peak, std::abs (v));
            for (float& v : t) v *= 0.9f / peak;
        }
    }
};
}
