// Extreme time stretching in the manner of PaulXStretch (Paul Nasca's algorithm): overlapping windows of the sound are taken apart into their spectrum,
// the loudness of every frequency is kept and its phase is made random, and the windows are put back together much further apart than they were taken.
// What comes out is a smooth, endless cloud with the colour of the original. One frame at a time (Core), so the same code serves the live effect and
// the rendering of a whole sample.
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <complex>
#include <functional>
#include <vector>

namespace tk { namespace stretch
{
struct Params
{
    float stretch = 8.0f;     // how many times longer
    float windowMs = 250.0f;  // length of a window: short = grainy and rhythmic, long = smooth and blurred
    float pitch = 0.0f;       // semitones
    float spread = 0.0f;      // 0..1: smears the spectrum, from tonal to noisy
    float octave = 0.0f;      // 0..1: adds the sound an octave up
    float lowCut = 20.0f, highCut = 20000.0f;
    float width = 1.0f;       // 0..1: how independent the random phases of left and right are
};

constexpr int kMinN = 1024, kMaxN = 65536;

// the window length in samples: the power of two nearest to what was asked
inline int frameSize (double sr, float windowMs)
{
    const double want = juce::jlimit ((double) kMinN, (double) kMaxN, windowMs * 0.001 * sr);
    int n = kMinN;
    while (n * 2 <= kMaxN && n * 1.41421356 < want) n *= 2;
    return n;
}

class Core
{
public:
    using Cx = std::complex<float>;
    int size() const { return N; }

    // (reserve once for the largest size, so changing the window does not allocate)
    void reserve()
    {
        tw.reserve (kMaxN / 2); a.reserve (kMaxN); wa.reserve (kMaxN); ws.reserve (kMaxN);
        for (auto& m : mag) m.reserve (kMaxN / 2 + 1);
        tmp.reserve (kMaxN / 2 + 1);
    }
    void setSize (int n)
    {
        if (n == N) return;
        N = n;
        const double pi = 3.14159265358979323846;
        tw.resize ((size_t) N / 2); a.resize ((size_t) N); wa.resize ((size_t) N); ws.resize ((size_t) N);
        for (int k = 0; k < N / 2; ++k) tw[(size_t) k] = Cx ((float) std::cos (-2.0 * pi * k / N), (float) std::sin (-2.0 * pi * k / N));
        double p = 0.0;
        for (int i = 0; i < N; ++i)
        {
            const double h = 0.5 - 0.5 * std::cos (2.0 * pi * i / N);
            wa[(size_t) i] = (float) h; p += h * h;
            ws[(size_t) i] = (float) std::sin (pi * (i + 0.5) / N);   // two windows half a length apart: their powers add up to one
        }
        norm = (float) (1.0 / std::sqrt (p / N));
        for (auto& m : mag) m.assign ((size_t) N / 2 + 1, 0.0f);
        tmp.assign ((size_t) N / 2 + 1, 0.0f);
    }

    // in: N samples per channel. out: N samples per channel, windowed: add them to the output, the next frame N / 2 later.
    void frame (const float* inL, const float* inR, float* outL, float* outR, const Params& p, double sr, juce::Random& rnd)
    {
        for (int i = 0; i < N; ++i) a[(size_t) i] = Cx (inL[i] * wa[(size_t) i], inR[i] * wa[(size_t) i]);
        fft (false);
        const int H = N / 2;
        for (int k = 1; k < H; ++k)   // the two channels went through one transform (left in the real part, right in the imaginary part)
        {
            const Cx x = a[(size_t) k], y = std::conj (a[(size_t) (N - k)]);
            mag[0][(size_t) k] = 0.5f * std::abs (x + y);
            mag[1][(size_t) k] = 0.5f * std::abs (x - y);
        }
        for (auto& m : mag) { m[0] = 0.0f; m[(size_t) H] = 0.0f; shape (m, p, sr); }
        const float width = juce::jlimit (0.0f, 1.0f, p.width);
        a[0] = Cx(); a[(size_t) H] = Cx();
        for (int k = 1; k < H; ++k)
        {
            const float ph = rnd.nextFloat() * 6.2831853f, ph2 = ph + width * (rnd.nextFloat() * 6.2831853f - 3.1415927f);
            const Cx l (mag[0][(size_t) k] * std::cos (ph), mag[0][(size_t) k] * std::sin (ph));
            const Cx r (mag[1][(size_t) k] * std::cos (ph2), mag[1][(size_t) k] * std::sin (ph2));
            a[(size_t) k]       = Cx (l.real() - r.imag(), l.imag() + r.real());     // l + j r
            a[(size_t) (N - k)] = Cx (l.real() + r.imag(), -l.imag() + r.real());    // conj (l) + j conj (r)
        }
        fft (true);
        const float g = norm / (float) N;
        for (int i = 0; i < N; ++i) { outL[i] = a[(size_t) i].real() * g * ws[(size_t) i]; outR[i] = a[(size_t) i].imag() * g * ws[(size_t) i]; }
    }

private:
    void shape (std::vector<float>& m, const Params& p, double sr)
    {
        const int H = N / 2;
        if (std::abs (p.pitch) > 0.005f)
        {
            const double ratio = std::pow (2.0, p.pitch / 12.0);
            const float comp = (float) (1.0 / std::sqrt (ratio));
            for (int k = 0; k <= H; ++k)
            {
                const double s = k / ratio; const int i = (int) s; const float f = (float) (s - i);
                tmp[(size_t) k] = i < H ? (m[(size_t) i] + (m[(size_t) i + 1] - m[(size_t) i]) * f) * (ratio > 1.0 ? comp : 1.0f) : 0.0f;
            }
            std::copy (tmp.begin(), tmp.end(), m.begin());
        }
        if (p.octave > 0.001f)
        {
            const float o = juce::jlimit (0.0f, 1.0f, p.octave), g = 1.0f / std::sqrt (1.0f + 0.5f * o * o);
            for (int k = H; k > 1; --k)   // from the top down: the bins below are still the originals
                m[(size_t) k] = (m[(size_t) k] + o * 0.5f * (m[(size_t) (k / 2)] + m[(size_t) ((k + 1) / 2)])) * g;
        }
        if (p.spread > 0.001f)
        {
            const float c = 0.97f * std::sqrt (juce::jlimit (0.0f, 1.0f, p.spread));
            float y = 0.0f;
            for (int k = 0; k <= H; ++k) { y = c * y + (1.0f - c) * m[(size_t) k] * m[(size_t) k]; tmp[(size_t) k] = y; }
            y = 0.0f;
            for (int k = H; k >= 0; --k) { y = c * y + (1.0f - c) * tmp[(size_t) k]; m[(size_t) k] = std::sqrt (juce::jmax (0.0f, y)); }
        }
        const bool lo = p.lowCut > 20.5f, hi = p.highCut < 19999.0f;
        if (lo || hi)
            for (int k = 1; k <= H; ++k)
            {
                const float f = (float) (k * sr / N);
                if (lo && f < p.lowCut) { const float x = f / p.lowCut; m[(size_t) k] *= x * x * x * x; }
                if (hi && f > p.highCut) { const float x = p.highCut / f; m[(size_t) k] *= x * x * x * x; }
            }
        m[0] = 0.0f; m[(size_t) H] = 0.0f;
    }

    void fft (bool inverse)
    {
        for (int i = 1, j = 0; i < N; ++i)
        {
            int bit = N >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap (a[(size_t) i], a[(size_t) j]);
        }
        const float sign = inverse ? -1.0f : 1.0f;
        for (int len = 2; len <= N; len <<= 1)
        {
            const int step = N / len;
            for (int i = 0; i < N; i += len)
                for (int k = 0; k < len / 2; ++k)
                {
                    const float wr = tw[(size_t) (k * step)].real(), wi = sign * tw[(size_t) (k * step)].imag();
                    const Cx u = a[(size_t) (i + k)], t = a[(size_t) (i + k + len / 2)];
                    const Cx v (t.real() * wr - t.imag() * wi, t.real() * wi + t.imag() * wr);
                    a[(size_t) (i + k)] = u + v;
                    a[(size_t) (i + k + len / 2)] = u - v;
                }
        }
    }

    int N = 0;
    float norm = 1.0f;
    std::vector<Cx> tw, a;
    std::vector<float> wa, ws, mag[2], tmp;
};

// A whole sound stretched at once: the result is about src length * stretch samples (at most maxOut).
inline juce::AudioBuffer<float> render (const juce::AudioBuffer<float>& src, double sr, const Params& p, int maxOut, const std::function<bool (double)>& progress = {})
{
    const int len = src.getNumSamples(), N = frameSize (sr, p.windowMs), hop = N / 2;
    const double stretch = juce::jlimit (1.0, 100.0, (double) p.stretch);
    const int outLen = (int) juce::jmin ((double) maxOut, len * stretch + hop);
    juce::AudioBuffer<float> out (2, juce::jmax (0, outLen));
    out.clear();
    if (len < 1 || outLen < 1 || src.getNumChannels() < 1) return out;
    Core core; core.setSize (N);
    std::vector<float> inL ((size_t) N), inR ((size_t) N), oL ((size_t) N), oR ((size_t) N);
    const float* a = src.getReadPointer (0);
    const float* b = src.getReadPointer (src.getNumChannels() > 1 ? 1 : 0);
    juce::Random rnd (31337);
    double readPos = 0.0;
    int done = 0;
    for (int at = 0; at < outLen; at += hop, readPos += hop / stretch)
    {
        const int i0 = (int) readPos;
        for (int i = 0; i < N; ++i) { const int k = i0 + i; inL[(size_t) i] = k < len ? a[k] : 0.0f; inR[(size_t) i] = k < len ? b[k] : 0.0f; }
        core.frame (inL.data(), inR.data(), oL.data(), oR.data(), p, sr, rnd);
        const int m = juce::jmin (N, outLen - at);
        out.addFrom (0, at, oL.data(), m);
        out.addFrom (1, at, oR.data(), m);
        if (progress && (++done & 15) == 0 && ! progress ((double) at / outLen)) break;
    }
    const int fade = juce::jmin (outLen / 4, (int) (0.05 * sr));
    if (fade > 1) out.applyGainRamp (outLen - fade, fade, 1.0f, 0.0f);
    return out;
}

// The live effect: the input goes into a long ring; the stretched sound reads it slowly. When it has fallen further behind than `catchUp` seconds it
// jumps to what comes in now. Frozen: nothing new is recorded and the last `catchUp` seconds are stretched round and round.
struct Live
{
    std::vector<float> ring[2], in[2], ola[2], frameOut[2];
    juce::int64 written = 0;
    double readPos = 0.0;
    juce::int64 lastRead = 0;   // where the window that is heard now starts (for the panel)
    int idx = 0, hop = 0;
    unsigned mask = 0;
    bool started = false;
    Core core;
    juce::Random rnd { 4242 };

    void prepare (double sr)
    {
        const int n = juce::nextPowerOfTwo ((int) (sr * 32.0) + kMaxN);
        for (int c = 0; c < 2; ++c) { ring[c].assign ((size_t) n, 0.0f); in[c].assign (kMaxN, 0.0f); ola[c].assign (kMaxN, 0.0f); frameOut[c].assign (kMaxN, 0.0f); }
        mask = (unsigned) n - 1u;
        written = 0; readPos = 0.0; lastRead = 0; idx = hop = 0; started = false;
        core.reserve();
    }

    void process (const Params& p, bool freeze, float catchUp, float mix, double sr, float* l, float* r, int n)
    {
        if (ring[0].empty()) return;
        const int N = frameSize (sr, p.windowMs);
        if (N != core.size())
        {
            core.setSize (N);
            for (auto& o : ola) std::fill (o.begin(), o.end(), 0.0f);
            hop = N / 2; idx = hop; started = false;
        }
        const juce::int64 ringLen = (juce::int64) mask + 1;
        for (int i = 0; i < n; ++i)
        {
            const float xl = l[i], xr = r[i];
            if (! freeze) { ring[0][(unsigned) written & mask] = xl; ring[1][(unsigned) written & mask] = xr; ++written; }
            if (idx >= hop)   // the next frame
            {
                idx = 0;
                for (int c = 0; c < 2; ++c) { std::copy (ola[c].begin() + hop, ola[c].begin() + N, ola[c].begin()); std::fill (ola[c].begin() + hop, ola[c].begin() + N, 0.0f); }
                if (written >= N)
                {
                    const double span = juce::jmax (0.5, (double) catchUp) * sr;
                    const double newest = (double) (written - N), oldest = (double) juce::jmax ((juce::int64) 0, written - ringLen + 1);
                    if (! started) { started = true; readPos = newest; }
                    if (! freeze && newest - readPos > span) readPos = newest;
                    if (readPos > newest) readPos = juce::jmax (oldest, newest - span);   // (frozen: round again)
                    readPos = juce::jlimit (oldest, newest, readPos);
                    const juce::int64 p0 = (juce::int64) readPos;
                    lastRead = p0;
                    for (int k = 0; k < N; ++k) { in[0][(size_t) k] = ring[0][(unsigned) (p0 + k) & mask]; in[1][(size_t) k] = ring[1][(unsigned) (p0 + k) & mask]; }
                    core.frame (in[0].data(), in[1].data(), frameOut[0].data(), frameOut[1].data(), p, sr, rnd);
                    for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::add (ola[c].data(), frameOut[c].data(), N);
                    readPos += hop / juce::jlimit (1.0, 100.0, (double) p.stretch);
                }
            }
            l[i] = xl + (ola[0][(size_t) idx] - xl) * mix;
            r[i] = xr + (ola[1][(size_t) idx] - xr) * mix;
            ++idx;
        }
    }
};
}} // namespace tk::stretch
