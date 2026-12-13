// Spectral (0.3.260): takes a sound apart into its fundamental, its harmonics and the noise between them, and puts it back together with each part at its
// own level. Lift the fundamental, switch off the even harmonics, take the breath out of a flute or bring it forward. Each part can also react to how hard
// it is played (dynamics above a threshold), and a harmonic generator adds partials on the pitch that was found (a bass that is heard on small speakers).
//
// How: overlapping windows (sine window, a quarter apart) go through an FFT. The pitch of the sound is found on the side (a YIN difference function made
// with an FFT, on the sound at a quarter of the rate, so low basses are found too), or taken from the note that plays or from a fixed note. Every bin then
// belongs partly to a harmonic (how near it lies to a multiple of the pitch, and how far it stands above the floor between the harmonics) and the rest to the
// noise. The gains of the parts are mixed per bin, so with everything at 0 dB the sound comes out as it went in (only later: by the length of a window).
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <complex>
#include <vector>

namespace tk { namespace spectral
{
// the settings, in the order of the effect's parameters
enum Param { pFund, pHarm, pNoise, pGenAmt, pMix, pOut, pOdd, pEven, pTiltOdd, pTiltEven, pFundDyn, pFundThr, pHarmDyn, pHarmThr, pNoiseDyn, pNoiseThr,
             pGenOn, pGenOddEven, pGenDecay, pGenSub, pGenFund, pGenParts, pPitch, pNote, pStereo, pMonitor, pAuto, kNumParams };
constexpr float kOffDb = -48.0f;      // a level at its minimum switches its part off
constexpr int kBands = 160;           // the spectrum for the picture: bands from 20 Hz to 20 kHz
constexpr int kMaxHarm = 96;
inline float bandHz (float b) { return 20.0f * std::pow (1000.0f, b / (float) kBands); }
inline float bandOf (float hz) { return (float) kBands * std::log10 (juce::jmax (1.0f, hz) / 20.0f) / 3.0f; }
inline float gainOf (float db) { return db <= kOffDb + 0.05f ? 0.0f : std::pow (10.0f, db / 20.0f); }
inline double noteHz (double note) { return 440.0 * std::pow (2.0, (note - 69.0) / 12.0); }   // (the Note setting is a MIDI note: 69 = A 440)
// the window length: about 45 ms (2048 at 44.1 / 48 kHz)
inline int frameSize (double sr) { int n = 512; while (n < 16384 && n * 1.5 < sr * 0.045) n *= 2; return n; }
inline int latencyFor (double sr) { return frameSize (sr); }

// the weights of the generated partials (2 .. parts + 1), their squares adding up to one
inline void partialWeights (float oddEven, float decay, int parts, float* w)
{
    const float oddW = juce::jlimit (0.0f, 1.0f, 1.0f - oddEven), evenW = juce::jlimit (0.0f, 1.0f, 1.0f + oddEven), slope = 3.0f * (1.0f - juce::jlimit (0.0f, 1.0f, decay));
    double sum = 0.0;
    for (int i = 0; i < parts; ++i)
    {
        const int m = i + 2;
        w[i] = (m % 2 == 1 ? oddW : evenW) * std::pow ((float) (m - 1), -slope);
        sum += (double) w[i] * w[i];
    }
    const float g = sum > 1.0e-12 ? (float) (1.0 / std::sqrt (sum)) : 0.0f;
    for (int i = 0; i < parts; ++i) w[i] *= g;
}

class Fft
{
public:
    using Cx = std::complex<float>;
    void setSize (int n)
    {
        N = n; tw.resize ((size_t) N / 2);
        for (int k = 0; k < N / 2; ++k) tw[(size_t) k] = Cx ((float) std::cos (-2.0 * juce::MathConstants<double>::pi * k / N), (float) std::sin (-2.0 * juce::MathConstants<double>::pi * k / N));
    }
    void run (Cx* a, bool inverse) const
    {
        for (int i = 1, j = 0; i < N; ++i)
        {
            int bit = N >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap (a[i], a[j]);
        }
        const float sign = inverse ? -1.0f : 1.0f;
        for (int len = 2; len <= N; len <<= 1)
        {
            const int step = N / len, half = len / 2;
            for (int i = 0; i < N; i += len)
                for (int k = 0; k < half; ++k)
                {
                    const float wr = tw[(size_t) (k * step)].real(), wi = sign * tw[(size_t) (k * step)].imag();
                    const Cx u = a[i + k], t = a[i + k + half];
                    const Cx v (t.real() * wr - t.imag() * wi, t.real() * wi + t.imag() * wr);
                    a[i + k] = u + v; a[i + k + half] = u - v;
                }
        }
    }
    int N = 0;
    std::vector<Cx> tw;
};

class Live
{
public:
    using Cx = std::complex<float>;

    // what the analysis found (for the picture and the tests): read on the audio thread after process()
    float f0 = 0.0f, conf = 0.0f;               // the pitch in use (Hz, 0 = none) and how sure (0..1)
    float level[4] { -120.0f, -120.0f, -120.0f, -120.0f };   // dB (rms) of what comes out of each part: fundamental, harmonics, noise, generator
    float inLevel[3] { -120.0f, -120.0f, -120.0f };          // ... and of what came in (before the gains)
    float dynDb[3] {};                          // what the dynamics do now, dB
    float autoDb = 0.0f;                        // the automatic gain, dB
    float spec[4][kBands] {};                   // dB per band: what comes in, and what comes out of the fundamental, the harmonics and the noise
    juce::uint32 frames = 0;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        N = frameSize (sr); H = N / 4; mask = N - 1;
        fft.setSize (N);
        win.resize ((size_t) N);
        for (int i = 0; i < N; ++i) win[(size_t) i] = (float) std::sin (juce::MathConstants<double>::pi * (i + 0.5) / N);   // (squared, four a quarter apart add up to two)
        for (int c = 0; c < 2; ++c) { in[c].assign ((size_t) N, 0.0f); dry[c].assign ((size_t) N, 0.0f); acc[c].assign ((size_t) N, 0.0f); out[c].assign ((size_t) H, 0.0f); }
        a.assign ((size_t) N, Cx());
        pw.assign ((size_t) N / 2 + 1, 0.0f); gain.assign ((size_t) N / 2 + 1, 1.0f);
        harmOf.assign ((size_t) N / 2 + 1, 0); near.assign ((size_t) N / 2 + 1, 0.0f);
        // the pitch: the sound at about 24 kHz, 2048 samples of it (85 ms: basses down to 30 Hz)
        dec = juce::jmax (1, (int) std::lround (sr / 24000.0)); srd = sr / dec;
        D = 2048; pd.assign ((size_t) D, 0.0f); pa.assign ((size_t) D * 2, Cx()); pfft.setSize (D * 2); psq.assign ((size_t) D + 1, 0.0); cm.assign ((size_t) D + 2, 1.0f); hm.assign ((size_t) N / 2 + 1, 0.0f);
        ql = N / H / 2;   // (the window that is heard now is centred half a window before the newest one)
        for (auto& q : genQ) q = {};
        reset();
    }
    void reset()
    {
        for (int c = 0; c < 2; ++c) { std::fill (in[c].begin(), in[c].end(), 0.0f); std::fill (dry[c].begin(), dry[c].end(), 0.0f); std::fill (acc[c].begin(), acc[c].end(), 0.0f); std::fill (out[c].begin(), out[c].end(), 0.0f); }
        std::fill (pd.begin(), pd.end(), 0.0f);
        pos = hop = pdPos = decCount = 0; lp1 = lp2 = 0.0f;
        f0 = conf = 0.0f; fTrack = 0.0f; frames = 0;
        for (auto& l : level) l = -120.0f;
        for (auto& l : inLevel) l = -120.0f;
        for (auto& d : dynDb) d = 0.0f;
        for (auto& row : spec) for (auto& v : row) v = -120.0f;
        eIn = eOut = 1.0e-9; autoDb = 0.0f;
        theta = 0.0; genAmp0 = genAmp1 = 0.0f; genF0 = genF1 = 0.0f; genLevel = 0.0f;
        for (auto& q : genQ) q = {};
        qw = 0;
    }
    int latency() const { return N; }
    int frame() const { return N; }

    // p: the settings (spectral::Param order); noteHz: the note that plays on the lane (Pitch = MIDI), 0 = none
    void process (const float* p, float* l, float* r, int n, float noteHzNow)
    {
        prm = p; note = noteHzNow;
        const bool ms = p[pStereo] > 0.5f;
        const int monitor = juce::jlimit (0, 3, (int) std::lround (p[pMonitor]));
        const float mix = monitor == 0 ? juce::jlimit (0.0f, 1.0f, p[pMix]) : 1.0f;
        const float outG = std::pow (10.0f, juce::jlimit (-24.0f, 12.0f, p[pOut]) / 20.0f);
        const bool genOn = p[pGenOn] > 0.5f && monitor != 3;
        const int parts = juce::jlimit (1, 32, (int) std::lround (p[pGenParts]));
        float w[32];
        partialWeights (p[pGenOddEven], p[pGenDecay], parts, w);
        const float amt = juce::jlimit (0.0f, 1.0f, p[pGenAmt]), sub = juce::jlimit (0.0f, 1.0f, p[pGenSub]), fundPlus = juce::jlimit (0.0f, 1.0f, p[pGenFund]);
        const float autoG = monitor <= 1 && p[pAuto] > 0.5f ? std::pow (10.0f, autoDb / 20.0f) : 1.0f;
        const double nyq = 0.45 * sr;
        double genE = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const float L = l[i], R = r[i];
            // the dry sound, as late as the processed one
            const float dL = dry[0][(size_t) pos], dR = dry[1][(size_t) pos];
            dry[0][(size_t) pos] = L; dry[1][(size_t) pos] = R;
            in[0][(size_t) pos] = ms ? 0.5f * (L + R) : L;
            in[1][(size_t) pos] = ms ? 0.5f * (L - R) : R;
            pos = (pos + 1) & mask;
            // the pitch hears the sound at a lower rate (two one-pole low-passes first)
            {
                const float m = 0.5f * (L + R), k = dec > 1 ? 0.55f / (float) dec : 1.0f;
                lp1 += k * (m - lp1); lp2 += k * (lp1 - lp2);
                if (++decCount >= dec) { decCount = 0; pd[(size_t) pdPos] = dec > 1 ? lp2 : m; pdPos = (pdPos + 1) % D; }
            }
            float a0 = out[0][(size_t) hop], a1 = out[1][(size_t) hop];
            if (ms) { const float m = a0, s = a1; a0 = m + s; a1 = m - s; }
            // the generator: partials on the pitch of the sound that is heard now (the analysis of a window ago)
            float g = 0.0f;
            const float t = (float) hop / (float) H;
            const float amp = genAmp0 + (genAmp1 - genAmp0) * t, fr = genF0 + (genF1 - genF0) * t;
            if (fr > 0.0f && ((genOn && amp > 1.0e-6f) || genLevel > 1.0e-6f))
            {
                genLevel += 0.02f * ((genOn ? amp : 0.0f) - genLevel);
                theta += juce::MathConstants<double>::twoPi * fr / sr;
                if (theta >= 2.0 * juce::MathConstants<double>::twoPi) theta -= 2.0 * juce::MathConstants<double>::twoPi;   // (0 .. 4 pi: the sub, at half the angle, stays smooth)
                const float s1 = (float) std::sin (theta), c1 = (float) std::cos (theta);
                float sPrev = s1, sNow = 2.0f * c1 * s1, sum = 0.0f;   // sin (m theta) by the recurrence, from m = 2
                for (int m = 2; m < parts + 2 && m * fr < nyq; ++m) { sum += w[m - 2] * sNow; const float nx = 2.0f * c1 * sNow - sPrev; sPrev = sNow; sNow = nx; }
                g = genLevel * (amt * sum + fundPlus * s1 + sub * (float) std::sin (0.5 * theta));
                genE += (double) g * g;
            }
            else genLevel = 0.0f;
            const float wetL = (a0 + g) * autoG, wetR = (a1 + g) * autoG;
            l[i] = outG * (monitor == 0 ? dL + mix * (wetL - dL) : wetL);
            r[i] = outG * (monitor == 0 ? dR + mix * (wetR - dR) : wetR);
            if (++hop >= H) { hop = 0; analyse(); }
        }
        if (n > 0) { const float db = 10.0f * std::log10 ((float) (genE / n) + 1.0e-12f); level[3] = genOn ? juce::jmax (db, level[3] - 1.5f) : -120.0f; }
    }

private:
    // one window: the parts, their gains, and back
    void analyse()
    {
        const float* p = prm;
        ++frames;
        // the window in time order, both channels in one transform (the first in the real part, the second in the imaginary part)
        for (int i = 0; i < N; ++i) { const int k = (pos + i) & mask; a[(size_t) i] = Cx (in[0][(size_t) k] * win[(size_t) i], in[1][(size_t) k] * win[(size_t) i]); }
        fft.run (a.data(), false);
        const int half = N / 2;
        // the power per bin of both channels
        for (int k = 1; k < half; ++k)
        {
            const Cx x = a[(size_t) k], y = std::conj (a[(size_t) (N - k)]);
            pw[(size_t) k] = 0.25f * (std::norm (x + y) + std::norm (x - y));
        }
        pw[0] = pw[(size_t) half] = 0.0f;
        findPitch();
        const float binHz = (float) (sr / N);
        // which harmonic every bin is near, and the floor between the harmonics
        double floorSum[kMaxHarm + 2] {}; int floorCnt[kMaxHarm + 2] {};
        const bool voiced = f0 > 0.0f && conf > 0.02f;
        for (int k = 1; k < half; ++k)
        {
            harmOf[(size_t) k] = 0; near[(size_t) k] = 0.0f;
            if (! voiced) continue;
            const float f = k * binHz;
            const int m = (int) std::lround (f / f0);
            if (m < 1 || m > kMaxHarm) continue;
            // the main lobe of the window is three bins wide: a harmonic owns all of it, and fades out over the side lobes next to it
            const float d = std::abs (f - m * f0) / binHz, past = juce::jmax (0.0f, d - 1.5f) / 0.6f;
            const float wgt = std::exp (-0.5f * past * past);
            harmOf[(size_t) k] = m; near[(size_t) k] = wgt;
            if (wgt < 0.05f) { floorSum[m] += pw[(size_t) k]; ++floorCnt[m]; }
        }
        float floorOf[kMaxHarm + 2] {};
        for (int m = 1; m <= kMaxHarm; ++m) floorOf[m] = floorCnt[m] > 0 ? (float) (floorSum[m] / floorCnt[m]) : -1.0f;
        for (int m = 1; m <= kMaxHarm; ++m)   // (harmonics too close together for a floor of their own: the floor of a neighbour, or none)
            if (floorOf[m] < 0.0f) floorOf[m] = m > 1 && floorOf[m - 1] >= 0.0f ? floorOf[m - 1] : m < kMaxHarm && floorOf[m + 1] >= 0.0f ? floorOf[m + 1] : 0.0f;

        // the gains of the parts (dB) and the dynamics, from the level of each part as it came in
        double e[3] {};
        auto tonal = [&] (int k) -> float
        {
            const int m = harmOf[(size_t) k];
            if (m == 0) return 0.0f;
            const float pk = pw[(size_t) k], fl = floorOf[m];
            const float t = pk > 1.0e-20f ? juce::jlimit (0.0f, 1.0f, 1.0f - 2.0f * fl / pk) : 0.0f;
            return conf * near[(size_t) k] * t;
        };
        for (int k = 1; k < half; ++k)
        {
            const float h = hm[(size_t) k] = tonal (k), pk = pw[(size_t) k];
            if (harmOf[(size_t) k] == 1) e[0] += pk * h; else e[1] += pk * h;
            e[2] += pk * (1.0f - h);
        }
        const double toRms = 2.0 / ((double) N * N);
        float g[3];
        const float lv[3] = { p[pFund], p[pHarm], p[pNoise] }, dy[3] = { p[pFundDyn], p[pHarmDyn], p[pNoiseDyn] }, th[3] = { p[pFundThr], p[pHarmThr], p[pNoiseThr] };
        for (int s = 0; s < 3; ++s)
        {
            const float db = 10.0f * std::log10 ((float) (e[s] * toRms) + 1.0e-12f);
            inLevel[s] = db;
            const float want = juce::jlimit (-36.0f, 12.0f, juce::jlimit (-1.0f, 1.0f, dy[s]) * juce::jmax (0.0f, db - th[s]));
            dynDb[s] += (want < dynDb[s] ? 0.5f : 0.25f) * (want - dynDb[s]);
            g[s] = gainOf (lv[s]) * std::pow (10.0f, dynDb[s] / 20.0f);
        }
        // per harmonic: odd or even, and their tilts (dB per octave of the harmonic number)
        float hg[kMaxHarm + 2] {};
        const float odd = gainOf (p[pOdd]), even = gainOf (p[pEven]);
        for (int m = 2; m <= kMaxHarm; ++m)
        {
            const float oct = std::log2 ((float) m);
            hg[m] = g[1] * (m % 2 == 1 ? odd * std::pow (10.0f, p[pTiltOdd] * oct / 20.0f) : even * std::pow (10.0f, p[pTiltEven] * oct / 20.0f));
        }
        hg[1] = g[0];
        const int monitor = juce::jlimit (0, 3, (int) std::lround (p[pMonitor]));
        double eo[3] {}, ein = 0.0, eout = 0.0;
        for (int k = 1; k < half; ++k)
        {
            const float h = hm[(size_t) k], pk = pw[(size_t) k];
            const int m = harmOf[(size_t) k];
            const float gt = m >= 1 ? hg[m] : 0.0f;
            const float gk = h * gt + (1.0f - h) * g[2];
            if (m == 1) eo[0] += pk * h * gt * gt; else eo[1] += pk * h * gt * gt;
            eo[2] += pk * (1.0f - h) * g[2] * g[2];
            ein += pk; eout += pk * gk * gk;
            gain[(size_t) k] = monitor == 2 ? juce::jmax (0.0f, gk - 1.0f) : monitor == 3 ? juce::jmax (0.0f, 1.0f - gk) : gk;
        }
        for (int s = 0; s < 3; ++s) level[s] = 10.0f * std::log10 ((float) (eo[s] * toRms) + 1.0e-12f);
        // the automatic gain: what went out as loud as what came in (slowly)
        eIn += 0.06 * (ein - eIn); eOut += 0.06 * (eout - eOut);
        autoDb = eIn > 1.0e-9 * N * N ? juce::jlimit (-18.0f, 18.0f, (float) (10.0 * std::log10 ((eIn + 1.0e-12) / (eOut + 1.0e-12)))) : autoDb;
        // the picture
        spectrum (g, hg);
        // the gains, and the window back
        a[0] = Cx(); a[(size_t) half] = Cx();
        for (int k = 1; k < half; ++k)
        {
            const Cx x = a[(size_t) k], y = std::conj (a[(size_t) (N - k)]);
            const Cx l = 0.5f * (x + y), r = Cx (0.0f, -0.5f) * (x - y);
            const float gk = gain[(size_t) k];
            const Cx L = l * gk, R = r * gk;
            a[(size_t) k] = Cx (L.real() - R.imag(), L.imag() + R.real());          // L + j R
            a[(size_t) (N - k)] = Cx (L.real() + R.imag(), -L.imag() + R.real());   // conj (L) + j conj (R)
        }
        fft.run (a.data(), true);
        const float sc = 0.5f / (float) N;   // (the windows squared add up to two)
        for (int c = 0; c < 2; ++c)
        {
            auto& q = acc[(size_t) c];
            for (int i = 0; i < N; ++i) q[(size_t) i] += (c == 0 ? a[(size_t) i].real() : a[(size_t) i].imag()) * win[(size_t) i] * sc;
            for (int i = 0; i < H; ++i) out[(size_t) c][(size_t) i] = q[(size_t) i];
            std::copy (q.begin() + H, q.end(), q.begin());
            std::fill (q.end() - H, q.end(), 0.0f);
        }
        // the generator follows the pitch and the level of the tonal parts of the window that is heard next (a window later than this analysis)
        const float ampNow = voiced ? (float) std::sqrt (2.0 * (e[0] + e[1]) * toRms) * conf : 0.0f;
        genQ[(size_t) qw] = { voiced ? f0 : 0.0f, ampNow };
        qw = (qw + 1) % kQ;
        const auto& now = genQ[(size_t) ((qw - 1 - ql + 2 * kQ) % kQ)];
        genAmp0 = genAmp1; genF0 = genF1 > 0.0f ? genF1 : now.f;
        genAmp1 = now.amp; genF1 = now.f > 0.0f ? now.f : genF1;
        if (genF0 <= 0.0f) genF0 = genF1;
    }

    // the pitch: a YIN difference function (from an autocorrelation made with an FFT), or the note that plays, or a fixed note
    void findPitch()
    {
        const int mode = juce::jlimit (0, 2, (int) std::lround (prm[pPitch]));
        double energy = 0.0;
        for (int i = 0; i < D; ++i) { const float x = pd[(size_t) ((pdPos + i) % D)]; energy += (double) x * x; }
        const bool sounding = energy / D > 1.0e-8;
        if (mode == 1) { f0 = (float) noteHz (prm[pNote]); conf = sounding ? 1.0f : 0.0f; return; }
        if (mode == 2 && note > 0.0f) { f0 = note; conf = sounding ? 1.0f : 0.0f; return; }
        if (! sounding) { conf *= 0.5f; if (conf < 0.02f) conf = 0.0f; return; }
        for (int i = 0; i < D; ++i) pa[(size_t) i] = Cx (pd[(size_t) ((pdPos + i) % D)], 0.0f);
        for (int i = D; i < 2 * D; ++i) pa[(size_t) i] = Cx();
        psq[0] = 0.0;
        for (int i = 0; i < D; ++i) psq[(size_t) i + 1] = psq[(size_t) i] + (double) pa[(size_t) i].real() * pa[(size_t) i].real();
        pfft.run (pa.data(), false);
        for (auto& v : pa) v = Cx (std::norm (v), 0.0f);
        pfft.run (pa.data(), true);
        const float inv = 1.0f / (float) (2 * D);
        const int tMin = juce::jmax (2, (int) (srd / 1600.0)), tMax = juce::jmin (D - D / 3, (int) (srd / 30.0));
        // d (tau) per sample of overlap, then the cumulative mean normalised difference
        double run = 0.0;
        float best = 2.0f; int at = -1;
        for (int t = 1; t <= tMax + 1; ++t)
        {
            const double r = pa[(size_t) t].real() * inv;
            const double d = ((psq[(size_t) (D - t)] - psq[0]) + (psq[(size_t) D] - psq[(size_t) t]) - 2.0 * r) / (double) (D - t);
            run += d;
            cm[(size_t) t] = run > 1.0e-20 ? (float) (d * t / run) : 1.0f;
        }
        for (int t = tMin; t <= tMax; ++t)
        {
            if (cm[(size_t) t] < 0.15f)
            {
                while (t + 1 <= tMax && cm[(size_t) t + 1] < cm[(size_t) t]) ++t;
                best = cm[(size_t) t]; at = t; break;
            }
            if (cm[(size_t) t] < best) { best = cm[(size_t) t]; at = t; }
        }
        float found = 0.0f, sure = 0.0f;
        if (at > tMin && at < tMax)
        {
            const float y0 = cm[(size_t) at - 1], y1 = cm[(size_t) at], y2 = cm[(size_t) at + 1], den = y0 - 2.0f * y1 + y2;
            const float off = std::abs (den) > 1.0e-9f ? juce::jlimit (-0.5f, 0.5f, 0.5f * (y0 - y2) / den) : 0.0f;
            found = (float) (srd / (at + off));
            sure = juce::jlimit (0.0f, 1.0f, (0.4f - best) / 0.25f);
        }
        if (sure > 0.3f)
        {
            if (fTrack <= 0.0f || std::abs (std::log (found / fTrack)) > 0.03f) fTrack = found; else fTrack += 0.5f * (found - fTrack);
            f0 = fTrack;
        }
        conf += (sure - conf) * (sure > conf ? 0.7f : 0.3f);
        if (conf < 0.02f) conf = 0.0f;
    }

    // what the picture draws: per band the loudest bin (or between the two bins around it), in dB of a full-scale sine
    void spectrum (const float* g, const float* hg)
    {
        const float binHz = (float) (sr / N), half = (float) (N / 2 - 1);
        const float ref = (float) (juce::MathConstants<double>::pi * juce::MathConstants<double>::pi / (2.0 * (double) N * N));
        for (int b = 0; b < kBands; ++b)
        {
            const float lo = bandHz ((float) b) / binHz, hi = bandHz ((float) b + 1.0f) / binHz;
            float v[4] {};
            auto take = [&] (int k, float wgt)
            {
                if (k < 1 || k >= (int) half) return;
                const float h = hm[(size_t) k], pk = pw[(size_t) k] * wgt;
                const int m = harmOf[(size_t) k];
                const float gt = m >= 1 ? hg[m] : 0.0f;
                const float x[4] = { pk, m == 1 ? pk * h * gt * gt : 0.0f, m > 1 ? pk * h * gt * gt : 0.0f, pk * (1.0f - h) * g[2] * g[2] };
                for (int c = 0; c < 4; ++c) v[c] = juce::jmax (v[c], x[c]);
            };
            if (hi - lo < 1.0f) { const float c = 0.5f * (lo + hi); const int k = (int) c; const float f = c - (float) k; take (k, 1.0f - f); take (k + 1, f); }
            else for (int k = (int) std::ceil (lo); k < (int) std::ceil (hi); ++k) take (k, 1.0f);
            for (int c = 0; c < 4; ++c)
            {
                const float db = juce::jmax (-120.0f, 10.0f * std::log10 (v[c] * ref + 1.0e-13f));
                spec[c][b] = db > spec[c][b] ? db : spec[c][b] + 0.35f * (db - spec[c][b]);
            }
        }
    }

    double sr = 44100.0, srd = 22050.0;
    int N = 2048, H = 512, mask = 2047, pos = 0, hop = 0;
    Fft fft, pfft;
    std::vector<float> win, in[2], dry[2], acc[2], out[2], pw, gain, near, hm;
    std::vector<int> harmOf;
    std::vector<Cx> a, pa;
    const float* prm = nullptr;
    float note = 0.0f;
    // pitch
    int dec = 2, D = 2048, pdPos = 0, decCount = 0;
    float lp1 = 0.0f, lp2 = 0.0f, fTrack = 0.0f;
    std::vector<float> pd, cm;
    std::vector<double> psq;
    // automatic gain
    double eIn = 1.0e-9, eOut = 1.0e-9;
    // generator: the analyses wait a window before they are heard
    struct GenAt { float f = 0.0f, amp = 0.0f; };
    static constexpr int kQ = 16;
    GenAt genQ[kQ];
    int qw = 0, ql = 4;
    double theta = 0.0;
    float genAmp0 = 0.0f, genAmp1 = 0.0f, genF0 = 0.0f, genF1 = 0.0f, genLevel = 0.0f;
};
}} // namespace tk::spectral
