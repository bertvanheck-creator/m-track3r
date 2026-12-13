// Oversampling of synth voices (0.3.156): a voice renders at 2 or 4 times the sample rate and is brought back down with half-band filters, so that what
// strong FM, ring modulation, sync, wavefolding or drive makes above half the sample rate is filtered away instead of folding back as aliasing.
#pragma once
#include <cmath>

namespace tk { namespace ovs {

// One halving of the rate: a windowed-sinc half-band low-pass with 4K-1 taps (K <= 16); every other tap is zero.
struct Half
{
    float z[64] {};
    int w = 0;
    float down (float a, float b, const float* h, int K)
    {
        z[w] = a; w = (w + 1) & 63;
        z[w] = b; w = (w + 1) & 63;
        const int c = w - 1 - (2 * K - 1);
        float y = 0.5f * z[c & 63];
        for (int j = 0; j < K; ++j) y += h[j] * (z[(c - 2 * j - 1) & 63] + z[(c + 2 * j + 1) & 63]);
        return y;
    }
};

constexpr int kFirst = 6, kLast = 16;   // 4x -> 2x needs only a short filter, 2x -> 1x the steep one

struct Taps
{
    float first[kFirst], last[kLast];
    Taps() { make (first, kFirst, 7.0); make (last, kLast, 7.0); }
    static double bessel (double x) { double s = 1.0, t = 1.0; for (int k = 1; k < 40; ++k) { t *= (x * x) / (4.0 * k * k); s += t; } return s; }
    static void make (float* h, int K, double beta)
    {
        double sum = 0.0, d[64];
        for (int j = 0; j < K; ++j)
        {
            const double m = 2.0 * j + 1.0, r = m / (2.0 * K);
            d[j] = std::sin (3.14159265358979323846 * m * 0.5) / (3.14159265358979323846 * m) * bessel (beta * std::sqrt (1.0 - r * r)) / bessel (beta);
            sum += d[j];
        }
        for (int j = 0; j < K; ++j) h[j] = (float) (d[j] * 0.25 / sum);   // unity gain at 0 Hz
    }
};
inline const Taps& taps() { static const Taps t; return t; }

}} // namespace tk::ovs
