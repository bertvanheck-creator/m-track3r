#pragma once
#include <juce_core/juce_core.h>
#include <atomic>
#include <cmath>
#include <vector>

namespace tk
{
// Loudness of the master output after ITU-R BS.1770 / EBU R128: K-weighting, momentary (400 ms), short-term (3 s) and integrated
// (whole run, gated) values in LUFS, plus the highest sample peak. process() runs on the audio thread; the UI reads the atomics.
class LoudnessMeter
{
public:
    std::atomic<float> momentary { -120.0f }, shortTerm { -120.0f }, integrated { -120.0f }, peakDb { -120.0f };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        // stage 1: the head's high shelf (+4 dB above ~1.7 kHz); stage 2: a high-pass at ~38 Hz
        {
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double A = std::pow (10.0, G / 40.0), w0 = 2.0 * juce::MathConstants<double>::pi * f0 / sr, cs = std::cos (w0), al = std::sin (w0) / (2.0 * Q), sA = std::sqrt (A);
            const double a0 = (A + 1) - (A - 1) * cs + 2 * sA * al;
            st1.b0 = A * ((A + 1) + (A - 1) * cs + 2 * sA * al) / a0;
            st1.b1 = -2 * A * ((A - 1) + (A + 1) * cs) / a0;
            st1.b2 = A * ((A + 1) + (A - 1) * cs - 2 * sA * al) / a0;
            st1.a1 = 2 * ((A - 1) - (A + 1) * cs) / a0;
            st1.a2 = ((A + 1) - (A - 1) * cs - 2 * sA * al) / a0;
        }
        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double w0 = 2.0 * juce::MathConstants<double>::pi * f0 / sr, cs = std::cos (w0), al = std::sin (w0) / (2.0 * Q), a0 = 1 + al;
            st2.b0 = (1 + cs) / 2 / a0; st2.b1 = -(1 + cs) / a0; st2.b2 = (1 + cs) / 2 / a0;
            st2.a1 = -2 * cs / a0; st2.a2 = (1 - al) / a0;
        }
        blockLen = juce::jmax (1, (int) std::lround (sr * 0.1));
        resetNow();
    }

    void requestReset() { wantReset.store (true); }   // from any thread: starts a new measurement (done on the next audio block)

    void process (const float* l, const float* r, int n)
    {
        if (wantReset.exchange (false)) resetNow();
        float pk = peak;
        for (int i = 0; i < n; ++i)
        {
            const double xl = l[i], xr = r[i];
            pk = juce::jmax (pk, (float) std::abs (xl), (float) std::abs (xr));
            const double kl = st2.run (0, st1.run (0, xl)), kr = st2.run (1, st1.run (1, xr));
            acc += kl * kl + kr * kr;
            if (++accN >= blockLen)
            {
                pushBlock (acc / accN);
                acc = 0.0; accN = 0;
            }
        }
        if (pk != peak) { peak = pk; peakDb.store (toDb (pk)); }
    }

private:
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1[2] = { 0, 0 }, z2[2] = { 0, 0 };
        double run (int c, double x)
        {
            const double y = b0 * x + z1[c];
            z1[c] = b1 * x - a1 * y + z2[c];
            z2[c] = b2 * x - a2 * y;
            return y;
        }
    };
    static float toDb (double v) { return v <= 1.0e-9 ? -120.0f : (float) (20.0 * std::log10 (v)); }
    static double lufs (double meanSquare) { return meanSquare <= 1.0e-12 ? -120.0 : -0.691 + 10.0 * std::log10 (meanSquare); }

    void resetNow()
    {
        for (auto* b : { &st1, &st2 }) { b->z1[0] = b->z1[1] = b->z2[0] = b->z2[1] = 0.0; }
        acc = 0.0; accN = 0; blocks.clear(); blocks.reserve (40000); windows.clear(); windows.reserve (40000); sinceIntegrated = 0; peak = 0.0f;
        momentary = -120.0f; shortTerm = -120.0f; integrated = -120.0f; peakDb = -120.0f;
    }

    void pushBlock (double ms)   // one 100 ms block of K-weighted mean square (both channels summed)
    {
        if (blocks.size() >= 60000) return;   // ~100 minutes: enough
        blocks.push_back (ms);
        const size_t n = blocks.size();
        auto mean = [&] (size_t count) { double s = 0; for (size_t i = n - count; i < n; ++i) s += blocks[i]; return s / (double) count; };
        if (n >= 4)
        {
            const double m = mean (4);
            momentary.store ((float) lufs (m));
            windows.push_back (m);   // the 400 ms gating blocks overlap by 75 %
        }
        if (n >= 30) shortTerm.store ((float) lufs (mean (30)));
        if (++sinceIntegrated >= 5 && ! windows.empty())   // twice a second
        {
            sinceIntegrated = 0;
            const double absGate = std::pow (10.0, (-70.0 + 0.691) / 10.0);
            double sum = 0; size_t cnt = 0;
            for (double w : windows) if (w > absGate) { sum += w; ++cnt; }
            if (cnt == 0) { integrated.store (-120.0f); return; }
            const double relGate = sum / (double) cnt * std::pow (10.0, -1.0);   // 10 LU below the mean of what passed the first gate
            double sum2 = 0; size_t cnt2 = 0;
            for (double w : windows) if (w > absGate && w > relGate) { sum2 += w; ++cnt2; }
            integrated.store (cnt2 == 0 ? -120.0f : (float) lufs (sum2 / (double) cnt2));
        }
    }

    double sr = 44100.0, acc = 0.0;
    int blockLen = 4410, accN = 0, sinceIntegrated = 0;
    float peak = 0.0f;
    Biquad st1, st2;
    std::vector<double> blocks, windows;
    std::atomic<bool> wantReset { false };
};
} // namespace tk
