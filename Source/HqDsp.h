// The building blocks of the new sound (0.3.264, Song::hq): a band-limited sample reader, saturation without aliasing, a true-peak limiter for the
// master output, and a dense reverb. None of this runs in a song that was made before 0.3.264 (unless it is switched on there), so old songs keep
// sounding exactly as they did.
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include "Oversample.h"
#include <array>
#include <cmath>
#include <vector>

namespace tk { namespace hq
{
//==============================================================================
// A windowed-sinc kernel (Kaiser, 16 zero crossings to each side). At a pitch above the original the kernel is stretched, so whatever would
// fold back around half the sample rate is taken out first.
constexpr int kZero = 16, kRes = 256, kMaxStretch = 8;

struct SincTable
{
    float h[kZero * kRes + 2];
    SincTable()
    {
        const double beta = 8.5, i0 = ovs::Taps::bessel (beta);
        for (int k = 0; k < kZero * kRes + 2; ++k)
        {
            const double x = (double) k / kRes, r = x / kZero;
            const double px = 3.14159265358979323846 * x;
            const double s = k == 0 ? 1.0 : std::sin (px) / px;
            h[k] = r >= 1.0 ? 0.0f : (float) (s * ovs::Taps::bessel (beta * std::sqrt (1.0 - r * r)) / i0);
        }
    }
};
inline const SincTable& sincTable() { static const SincTable t; return t; }

// The weights of one read: `first` is the frame the first weight belongs to
struct SincRead
{
    float w[2 * kZero * kMaxStretch + 4];
    int first = 0, count = 0;

    // pos: where to read (frames); stride: how many frames one output sample moves
    void set (double pos, double stride)
    {
        const double ip = std::floor (pos);
        const double a = std::abs (stride);
        if (a <= 1.0001)
        {
            const double f = pos - ip;
            if (f < 1.0e-9) { first = (int) ip; count = 1; w[0] = 1.0f; return; }   // exactly on a frame: the sample itself
            first = (int) ip - kZero + 1; count = 2 * kZero;
            const float* h = sincTable().h;
            const double p = f * kRes;                      // distance of the frame at ip, in table steps
            const int i = (int) p; const float fr = (float) (p - i);
            for (int k = 0; k < kZero; ++k)                 // the frames at and before the position
            {
                const int q = k * kRes + i;
                w[kZero - 1 - k] = h[q] + (h[q + 1] - h[q]) * fr;
            }
            const double p2 = (1.0 - f) * kRes;
            const int j = (int) p2; const float fr2 = (float) (p2 - j);
            for (int k = 0; k < kZero; ++k)                 // the frames after it
            {
                const int q = k * kRes + j;
                w[kZero + k] = h[q] + (h[q + 1] - h[q]) * fr2;
            }
            return;
        }
        const double r = juce::jmin ((double) kMaxStretch, a), inv = 1.0 / r;
        const int side = (int) std::ceil (kZero * r);
        first = (int) ip - side + 1; count = 2 * side;
        const float* h = sincTable().h;
        const float g = (float) inv;
        for (int k = 0; k < count; ++k)
        {
            const double d = std::abs ((double) (first + k) - pos) * inv * kRes;
            const int q = (int) d;
            w[k] = q >= kZero * kRes ? 0.0f : g * (h[q] + (h[q + 1] - h[q]) * (float) (d - q));
        }
    }
    // a plain read; outside [0, len) there is silence
    float at (const float* s, int len) const
    {
        const int a = juce::jmax (0, -first), b = juce::jmin (count, len - first);
        const float* x = s + first;
        float y0 = 0.0f, y1 = 0.0f, y2 = 0.0f, y3 = 0.0f;
        int k = a;
        for (; k + 4 <= b; k += 4) { y0 += w[k] * x[k]; y1 += w[k + 1] * x[k + 1]; y2 += w[k + 2] * x[k + 2]; y3 += w[k + 3] * x[k + 3]; }
        for (; k < b; ++k) y0 += w[k] * x[k];
        return y0 + y1 + y2 + y3;
    }
    // inside a loop [ls, le): frames past its end are those of its start (mirrored when it plays to and fro); `before`: the loop has gone round, so
    // the frames before its start are those of its end
    float atLoop (const float* s, int len, int ls, int le, bool mirror, bool before) const
    {
        if (first >= (before ? ls : 0) && first + count <= le) return at (s, len);
        const int L = le - ls;
        if (L < 1) return at (s, len);
        float y = 0.0f;
        for (int k = 0; k < count; ++k)
        {
            int q = first + k;
            if (q >= le || (before && q < ls))
            {
                if (mirror)
                {
                    int m = (q - ls) % (2 * L); if (m < 0) m += 2 * L;
                    q = ls + (m < L ? m : 2 * L - 1 - m);
                }
                else { int m = (q - ls) % L; if (m < 0) m += L; q = ls + m; }
            }
            if (q >= 0 && q < len) y += w[k] * s[q];
        }
        return y;
    }
};

//==============================================================================
// Saturation without aliasing: instead of the curve at one point, the mean of the curve between the last sample and this one (first-order
// antiderivative anti-aliasing). Together with oversampling this takes the inharmonic tones out that a plain tanh leaves behind.
inline double logCosh (double x) { const double a = std::abs (x); return a + std::log1p (std::exp (-2.0 * a)) - 0.69314718055994530942; }

struct Shaper
{
    double x1 = 0.0, f1 = 0.0;
    bool started = false;
    template <typename F, typename AF>
    float run (double x, F f, AF af)
    {
        if (! std::isfinite (x)) x = 0.0;
        const double fx = af (x);
        double y;
        if (! started) { started = true; y = f (x); }
        else
        {
            const double d = x - x1;
            y = std::abs (d) < 1.0e-4 ? f (0.5 * (x + x1)) : (fx - f1) / d;
        }
        x1 = x; f1 = fx;
        return (float) y;
    }
    float tanh (double x) { return run (x, [] (double v) { return std::tanh (v); }, [] (double v) { return logCosh (v); }); }
    float clip (double x)
    {
        return run (x, [] (double v) { return juce::jlimit (-1.0, 1.0, v); },
                    [] (double v) { const double a = std::abs (v); return a <= 1.0 ? 0.5 * v * v : a - 0.5; });
    }
    float fold (double x) { return run (x, [] (double v) { return std::sin (v); }, [] (double v) { return -std::cos (v); }); }
};

// Twice the rate, with the same steep filter that brings it back
struct HalfUp
{
    float z[64] {};
    int w = 0;
    void up (float x, float& a, float& b, const float* h, int K)
    {
        z[w] = x; w = (w + 1) & 63;
        // the output at the place of an input frame is that frame; between two frames: the odd taps
        const int c = w - 1 - (K - 1);               // newest frame the centre may use
        float y = 0.0f;
        for (int j = 0; j < K; ++j) y += h[j] * (z[(c - j - 1) & 63] + z[(c + j) & 63]);
        a = 2.0f * y;                                // between frame c - 1 and frame c
        b = z[c & 63];                               // frame c
    }
};

// The Distort effect at four times the rate
struct DistCore
{
    HalfUp up1[2], up2[2];
    ovs::Half dn1[2], dn2[2];
    Shaper sh[2];
    std::array<float, 64> dry[2] {};
    int dw = 0;
    // the delay of the distorted sound at the normal rate (measured against the sound itself)
    static constexpr int kDelay = 36;
    float wet (int c, float x, float k, float norm)
    {
        const auto& t = ovs::taps();
        float a, b, q[4];
        up1[c].up (x, a, b, t.last, ovs::kLast);
        up2[c].up (a, q[0], q[1], t.first, ovs::kFirst);
        up2[c].up (b, q[2], q[3], t.first, ovs::kFirst);
        for (auto& v : q) v = sh[c].tanh ((double) v * k) * norm;
        const float d0 = dn1[c].down (q[0], q[1], t.first, ovs::kFirst), d1 = dn1[c].down (q[2], q[3], t.first, ovs::kFirst);
        return dn2[c].down (d0, d1, t.last, ovs::kLast);
    }
};

//==============================================================================
// The last stage of the song: nothing leaves above the ceiling, measured between the samples as well (true peak, four times oversampled). Below the
// ceiling the sound passes untouched (bit for bit, only later); above it the gain goes down smoothly before the peak arrives. One gain for both sides.
struct TruePeakLimiter
{
    static constexpr int kTaps = 12, kPh = 4, kDet = kTaps / 2;
    std::vector<float> dl[2], gmin, gavg;      // delayed sound; needed gains (a sliding minimum); gains to average
    float hist[2][kTaps * 2] {};
    float fir[kPh][kTaps] {};
    int L = 64, pos = 0, hpos = 0;
    double sum = 0.0;
    float env = 1.0f, rel = 0.0f, ceil = 0.966f;
    std::atomic<float> reduction { 0.0f };     // dB taken off now, for the screen
    double rate = 0.0;

    int latency() const { return L - 1 + kDet; }
    static int latencyFor (double sr) { return lookFor (sr) - 1 + kDet; }
    static int lookFor (double sr) { return juce::jlimit (16, 1024, (int) std::lround (sr * 0.0015)); }

    void prepare (double sr, float ceilingDb = -0.3f)
    {
        rate = sr; L = lookFor (sr);
        ceil = std::pow (10.0f, ceilingDb / 20.0f);
        rel = 1.0f - (float) std::exp (-1.0 / (0.09 * sr));
        for (int p = 0; p < kPh; ++p)
        {
            double s = 0.0, t[kTaps];
            for (int k = 0; k < kTaps; ++k)
            {
                const double x = (double) (k - (kTaps / 2 - 1)) - (double) p / kPh, px = 3.14159265358979323846 * x;
                const double r = x / (kTaps / 2.0);
                t[k] = std::abs (r) >= 1.0 ? 0.0 : (std::abs (x) < 1.0e-9 ? 1.0 : std::sin (px) / px) * ovs::Taps::bessel (5.0 * std::sqrt (1.0 - r * r)) / ovs::Taps::bessel (5.0);
                s += t[k];
            }
            for (int k = 0; k < kTaps; ++k) fir[p][k] = (float) (t[k] / s);
        }
        reset();
    }
    void reset()
    {
        for (auto& d : dl) d.assign ((size_t) latency() + 1, 0.0f);
        gmin.assign ((size_t) L, 1.0f); gavg.assign ((size_t) L, 1.0f);
        for (auto& h : hist) std::fill (std::begin (h), std::end (h), 0.0f);
        pos = hpos = 0; sum = L; env = 1.0f; minNow = 1.0f; minAge = 0; dpos = 0; reduction = 0.0f;
    }
    float minNow = 1.0f; int minAge = 0, dpos = 0;

    void process (float* l, float* r, int n)
    {
        const int D = (int) dl[0].size();
        float low = 1.0f;
        for (int i = 0; i < n; ++i)
        {
            float x[2] = { std::isfinite (l[i]) ? l[i] : 0.0f, std::isfinite (r[i]) ? r[i] : 0.0f };
            float pk = 0.0f;
            for (int c = 0; c < 2; ++c)
            {
                hist[c][hpos] = hist[c][hpos + kTaps] = x[c];
            }
            hpos = hpos + 1 >= kTaps ? 0 : hpos + 1;
            for (int c = 0; c < 2; ++c)
            {
                const float* h = hist[c] + hpos;   // the oldest first
                pk = juce::jmax (pk, std::abs (h[kTaps / 2 - 1]));
                if (juce::jmax (std::abs (h[kTaps / 2 - 1]), std::abs (h[kTaps / 2])) > 0.5f * ceil)   // (between two quiet frames there is no high peak)
                    for (int p = 1; p < kPh; ++p)
                    {
                        float y = 0.0f;
                        for (int k = 0; k < kTaps; ++k) y += fir[p][k] * h[k];
                        pk = juce::jmax (pk, std::abs (y));
                    }
            }
            const float need = pk > ceil ? ceil / pk : 1.0f;
            // the smallest gain needed by the last L frames
            gmin[(size_t) pos] = need;
            if (need <= minNow) { minNow = need; minAge = 0; }
            else if (++minAge >= L)
            {
                minNow = 1.0f; minAge = 0;
                for (int k = 0; k < L; ++k)   // k frames ago
                {
                    const float v = gmin[(size_t) ((pos - k + L) % L)];
                    if (v < minNow) { minNow = v; minAge = k; }
                }
            }
            env = minNow < env ? minNow : env + (1.0f - env) * rel;
            if (env > minNow) env = minNow;
            if (env > 0.99995f) env = 1.0f;
            sum += (double) env - (double) gavg[(size_t) pos];
            gavg[(size_t) pos] = env;
            pos = pos + 1 >= L ? 0 : pos + 1;
            const float g = (float) (sum / L);
            low = juce::jmin (low, g);
            for (int c = 0; c < 2; ++c) dl[c][(size_t) dpos] = x[c];
            dpos = dpos + 1 >= D ? 0 : dpos + 1;
            const float a = dl[0][(size_t) dpos], b = dl[1][(size_t) dpos];   // the frame of latency() ago
            l[i] = g >= 1.0f ? a : juce::jlimit (-ceil, ceil, a * g);
            r[i] = g >= 1.0f ? b : juce::jlimit (-ceil, ceil, b * g);
        }
        const float db = low < 1.0f ? -20.0f * std::log10 (juce::jmax (1.0e-6f, low)) : 0.0f, was = reduction.load (std::memory_order_relaxed);
        reduction.store (db > was ? db : juce::jmax (0.0f, was - 12.0f * (float) n / (float) juce::jmax (8000.0, rate)), std::memory_order_relaxed);
    }
};

//==============================================================================
// A dense reverb: the sound keeps its stereo place on the way in, goes through four all-passes a side and then into sixteen delay lines that feed each
// other (a Hadamard matrix). Eight of the lines drift slowly, so the tail has no ringing tones of its own. Decay and damping follow the old Reverb's knobs.
struct DenseReverb
{
    static constexpr int N = 16, kAp = 4;
    std::vector<float> line[N], ap[2][kAp], pre[2];
    int lw = 0, lmask = 0, aw[2][kAp] {}, pw = 0;
    double len[N] {}, sr = 44100.0;
    float lp[N] {}, hpz[2] {}, hpx[2] {}, inLp[2] {};
    double ph = 0.0;
    float modA[N] {}, modB[N] {};
    int ctl = 0;

    void prepare (double rate)
    {
        sr = rate;
        static const double ms[N] = { 29.71, 33.17, 37.13, 41.27, 43.91, 47.39, 53.09, 56.87, 59.33, 63.71, 67.93, 71.41, 76.13, 81.19, 86.53, 92.33 };
        int longest = 0;
        for (int i = 0; i < N; ++i) { len[i] = std::round (ms[i] * 0.001 * sr); longest = juce::jmax (longest, (int) len[i]); }
        const int size = juce::nextPowerOfTwo (longest + (int) (sr * 0.002) + 16);
        lmask = size - 1; lw = 0;
        for (auto& d : line) d.assign ((size_t) size, 0.0f);
        static const double apMs[2][kAp] = { { 4.77, 3.59, 12.73, 9.31 }, { 4.91, 3.43, 12.29, 9.67 } };
        for (int c = 0; c < 2; ++c)
        {
            for (int k = 0; k < kAp; ++k) { ap[c][k].assign ((size_t) juce::jmax (1, (int) (apMs[c][k] * 0.001 * sr)), 0.0f); aw[c][k] = 0; }
            pre[c].assign ((size_t) (sr * 0.26) + 4, 0.0f);
            hpz[c] = hpx[c] = inLp[c] = 0.0f;
        }
        pw = 0; ph = 0.0; ctl = 0;
        std::fill (std::begin (lp), std::end (lp), 0.0f);
        std::fill (std::begin (modA), std::end (modA), 0.0f); std::fill (std::begin (modB), std::end (modB), 0.0f);
    }

    // secLow: the time to fall 60 dB; damping 0..1; wl / wr: only the reverb
    void process (const float* l, const float* r, float* wl, float* wr, int n, float secLow, float damping, float preMs)
    {
        float g[N];
        for (int i = 0; i < N; ++i) g[i] = (float) std::pow (10.0, -3.0 * len[i] / sr / juce::jmax (0.05f, secLow));
        const float fc = 26000.0f * std::pow (0.13f, juce::jlimit (0.0f, 1.0f, damping));          // the highs die sooner in every round
        const float a = 1.0f - std::exp (-6.2831853f * juce::jmin (fc, (float) (sr * 0.45)) / (float) sr);
        const float hpR = 1.0f - 6.2831853f * 60.0f / (float) sr;                                   // no build-up below 60 Hz
        const int plen = (int) pre[0].size(), pd = juce::jlimit (0, plen - 2, (int) (preMs * 0.001f * (float) sr));
        constexpr float ag = 0.62f;
        for (int i = 0; i < n; ++i)
        {
            if (ctl-- <= 0)   // the slow drift of the first eight lines (every 32 samples a new goal)
            {
                ctl = 31;
                ph += 32.0 / sr;
                for (int k = 0; k < 8; ++k)
                {
                    const float goal = (float) (0.00042 * sr * (0.5 + 0.5 * std::sin (6.283185307179586 * (ph * (0.31 + 0.083 * k) + 0.137 * k))));
                    modB[k] = (goal - modA[k]) / 32.0f;
                }
            }
            float in[2] = { l[i], r[i] };
            pre[0][(size_t) pw] = in[0]; pre[1][(size_t) pw] = in[1];
            int pr = pw - pd; if (pr < 0) pr += plen;
            in[0] = pre[0][(size_t) pr]; in[1] = pre[1][(size_t) pr];
            if (++pw >= plen) pw = 0;
            for (int c = 0; c < 2; ++c)
            {
                const float y = in[c] - hpx[c] + hpR * hpz[c]; hpx[c] = in[c]; hpz[c] = y;
                float x = y;
                for (int k = 0; k < kAp; ++k)
                {
                    auto& b = ap[c][k]; int& w = aw[c][k];
                    const float d = b[(size_t) w], v = x + ag * d;
                    b[(size_t) w] = v; if (++w >= (int) b.size()) w = 0;
                    x = d - ag * v;
                }
                in[c] = x;
            }
            float s[N];
            for (int k = 0; k < N; ++k)
            {
                const double back = len[k] + (double) modA[k];
                const int ib = (int) back; const float f = (float) (back - ib);
                const float* d = line[k].data();
                float v;
                if (k < 8)   // a cubic read: a linear one would dull the moving lines
                {
                    const float y0 = d[(lw - ib + 1) & lmask], y1 = d[(lw - ib) & lmask], y2 = d[(lw - ib - 1) & lmask], y3 = d[(lw - ib - 2) & lmask];
                    v = y1 + 0.5f * f * (y2 - y0 + f * (2.0f * y0 - 5.0f * y1 + 4.0f * y2 - y3 + f * (3.0f * (y1 - y2) + y3 - y0)));
                    modA[k] += modB[k];
                }
                else v = d[(lw - ib) & lmask];
                lp[k] += a * (v - lp[k]);
                s[k] = lp[k] * g[k];
            }
            wl[i] = 1.25f * (s[0] - s[2] + s[4] - s[6] + s[8] - s[10] + s[12] - s[14]);
            wr[i] = 1.25f * (s[1] - s[3] + s[5] - s[7] + s[9] - s[11] + s[13] - s[15]);
            for (int h = 1; h < N; h <<= 1)   // the Hadamard matrix (all energy goes round, spread over every line)
                for (int b = 0; b < N; b += 2 * h)
                    for (int k = b; k < b + h; ++k) { const float u = s[k], v = s[k + h]; s[k] = u + v; s[k + h] = u - v; }
            for (int k = 0; k < N; ++k) line[k][(size_t) lw] = 0.25f * s[k] + ((k & 1) != 0 ? in[1] : in[0]) * ((k & 4) != 0 ? -0.5f : 0.5f) + 1.0e-20f;
            lw = (lw + 1) & lmask;
        }
    }
};
}} // namespace tk::hq
