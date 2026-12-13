#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

// Building blocks of the analog (virtual analogue) engine, engine 4 of the synth instrument (0.3.72).
// Everything here is plain DSP without any dependency on the song or the engine, so the self-test can run each part on its own.
namespace tk::va
{
constexpr int kMaxUni = 8;       // unison voices per oscillator
constexpr int kDlyLen = 8192;    // delay line of the per-voice chorus (a power of two; long enough for 4x oversampling)
constexpr int kCtl = 4;          // the modulation and the filter coefficients are updated every kCtl samples
constexpr float kPi = 3.14159265358979f;

inline float clampf (float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }

// tanh as a rational function: within 0.2 % up to |x| = 1.5, exactly +-1 from |x| = 3 on, no branches except the clamp
inline float fastTanh (float x)
{
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

//==============================================================================
// Band-limited waveforms. p = phase 0..1, dt = phase step per sample. A jump (saw, pulse) is smoothed by a cubic B-spline kernel four samples wide
// (a 4-point PolyBLEP), the corners of a triangle by the integral of it (PolyBLAMP): nothing above half the sample rate is generated, so nothing
// folds back as aliasing. (The two-sample PolyBLEP of the classic engine leaves the aliasing at about -36 dB; this one is much better.)
inline float stepF (double d)   // residual of the smoothed unit step, d samples from the jump (0 <= d < 2): 0.5 at the jump, 0 from 2 samples on
{
    if (d >= 2.0) return 0.0f;
    if (d >= 1.0) { const double e = 2.0 - d; return (float) (e * e * e * e * (1.0 / 24.0)); }
    return (float) (0.5 - d * (2.0 / 3.0) + d * d * d * (1.0 / 3.0) - d * d * d * d * 0.125);
}

inline float rampB (double d)   // residual of the smoothed ramp (slope change of 1 per sample), d samples from the corner; even in d
{
    if (d >= 2.0) return 0.0f;
    if (d >= 1.0) { const double e = 2.0 - d; return (float) (e * e * e * e * e * (1.0 / 120.0)); }
    const double d2 = d * d;
    return (float) (7.0 / 30.0 - d * 0.5 + d2 * (1.0 / 3.0) - d2 * d2 * (1.0 / 12.0) + d2 * d2 * d * (1.0 / 40.0));
}

inline float blep (double t, double dt)   // correction of a jump of +2 at phase 0 (a wrap), for the sample at phase t
{
    if (t < 2.0 * dt) return -2.0f * stepF (t / dt);
    if (t > 1.0 - 2.0 * dt) return 2.0f * stepF ((1.0 - t) / dt);
    return 0.0f;
}

inline float blamp (double t, double dt)  // correction of a slope change of 1 per unit of phase at phase 0 (multiply by the real slope change)
{
    if (t < 2.0 * dt) return rampB (t / dt) * (float) dt;
    if (t > 1.0 - 2.0 * dt) return rampB ((1.0 - t) / dt) * (float) dt;
    return 0.0f;
}

// The ideal waveform at phase p, with all its jumps: what a hard-synced oscillator jumps to and from.
inline float naiveWave (int w, double p, double pw)
{
    switch (w)
    {
        case 0: return (float) std::sin (6.283185307179586 * p);
        case 1: return (float) (2.0 * std::abs (2.0 * p - 1.0) - 1.0);
        case 2: return (float) (2.0 * p - 1.0);
        case 3: return p < pw ? 1.0f : -1.0f;
        default: return 0.0f;
    }
}

inline uint32_t xorshift (uint32_t& r) { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return r; }
inline float rnd11 (uint32_t& r) { return (float) (xorshift (r) & 0xffffff) / 8388608.0f - 1.0f; }   // -1 .. 1

// 0 sine, 1 triangle, 2 saw, 3 pulse (pw = width), 4 white noise
inline float wave (int w, double p, double dtIn, double pw, uint32_t& rng)
{
    const double dt = dtIn < 1.0e-7 ? 1.0e-7 : dtIn > 0.24 ? 0.24 : dtIn;
    switch (w)
    {
        case 0: return (float) std::sin (6.283185307179586 * p);
        case 1:
        {
            float y = (float) (2.0 * std::abs (2.0 * p - 1.0) - 1.0);   // +1 at p = 0, -1 at p = 0.5; the slope changes by -8 and +8 per unit of phase there
            double q = p + 0.5; q -= std::floor (q);
            y -= 8.0f * blamp (p, dt);
            y += 8.0f * blamp (q, dt);
            return y;
        }
        case 2: return (float) (2.0 * p - 1.0) - blep (p, dt);
        case 3:
        {
            float y = p < pw ? 1.0f : -1.0f;
            double q = p - pw; q -= std::floor (q);
            y += blep (p, dt);
            y -= blep (q, dt);
            return y;
        }
        default: return rnd11 (rng);
    }
}

//==============================================================================
// The slave of a hard sync: its phase starts over whenever the master's cycle does. Every jump of its waveform (its own wrap, the edges of a pulse,
// the reset) is corrected with the same four-sample kernels, from a small buffer of corrections for the samples around the event. The correction
// for the sample before the event is only known once the event is, so the output runs one sample late.
struct SyncSlave
{
    double p = 0.0;
    float prev = 0.0f, c[4] {};   // c[j]: correction waiting for the sample (now - 1 + j)
    static float slopeOf (int w, double ph) { return w == 1 ? (ph < 0.5 ? -4.0f : 4.0f) : w == 2 ? 2.0f : 0.0f; }   // slope per unit of phase
    void addStep (double T, float h) { for (int j = 0; j < 4; ++j) { const double x = (double) (j - 1) - T; c[j] += h * (x < 0.0 ? stepF (-x) : -stepF (x)); } }
    void addRamp (double T, float m) { for (int j = 0; j < 4; ++j) c[j] += m * rampB (std::abs ((double) (j - 1) - T)); }
    // one sample. d = phase step; reset: the master wraps during this step, at fraction s of it. Returns the finished sample before this one.
    float step (int w, double pw, double dIn, bool reset, double s)
    {
        const double d = dIn < 1.0e-7 ? 1.0e-7 : dIn > 0.24 ? 0.24 : dIn;
        const float v = naiveWave (w, p, pw);
        const double e = p + (reset ? s * d : d);
        if (w == 2) { if (e >= 1.0) addStep ((1.0 - p) / d, -2.0f); }
        else if (w == 3)
        {
            if (p < pw && e >= pw) addStep ((pw - p) / d, -2.0f);
            if (e >= 1.0) addStep ((1.0 - p) / d, 2.0f);
        }
        else if (w == 1)
        {
            if (p < 0.5 && e >= 0.5) addRamp ((0.5 - p) / d, 8.0f * (float) d);
            if (e >= 1.0) addRamp ((1.0 - p) / d, -8.0f * (float) d);
        }
        if (reset)
        {
            const double pe = e >= 1.0 ? e - 1.0 : e;
            addStep (s, naiveWave (w, 0.0, pw) - naiveWave (w, pe, pw));
            if (w == 1) addRamp (s, (slopeOf (w, 0.0) - slopeOf (w, pe)) * (float) d);
            p = (1.0 - s) * d;
        }
        else p = e >= 1.0 ? e - 1.0 : e;
        const float out = prev + c[0];
        prev = v; c[0] = c[1]; c[1] = c[2]; c[2] = c[3]; c[3] = 0.0f;
        return out;
    }
};

//==============================================================================
// Moog-style ladder: four (or three) one-pole low-pass stages with the feedback solved without a delay (zero-delay feedback, trapezoidal
// integrators), so the cutoff and the resonance stay exact at every frequency and the resonance can run into self-oscillation. The input of the loop
// is saturated, which is where the warmth and the way it limits itself when it sings come from.
struct LadderK
{
    float G = 0.1f, k = 0.0f, comp = 1.0f;
    int poles = 4;
    void set (float fc, float sr, float reso, int p)
    {
        const float g = std::tan (kPi * std::min (fc, sr * 0.49f) / sr);
        G = g / (1.0f + g);
        poles = p;
        const float rr = clampf (reso, 0.0f, 1.0f), kk = 4.0f * rr + 6.0f * std::max (0.0f, rr - 0.9f);   // 4.0 = the edge of self-oscillation; the last tenth of the knob goes past it
        k = (p == 4 ? 1.0f : 2.0f) * kk;
        comp = 1.0f + 0.5f * k * (p == 4 ? 1.0f : 0.5f);   // the pass band loses level as the resonance rises; give part of it back
    }
};
struct LadderS
{
    float s1 = 0.0f, s2 = 0.0f, s3 = 0.0f, s4 = 0.0f;
    float process (const LadderK& c, float x)
    {
        const float G = c.G, a = 1.0f - G;
        float S, Gp;
        if (c.poles == 4) { S = a * (G * G * G * s1 + G * G * s2 + G * s3 + s4); Gp = G * G * G * G; }
        else { S = a * (G * G * s1 + G * s2 + s3); Gp = G * G * G; }
        const float u = fastTanh ((x * c.comp - c.k * S) / (1.0f + c.k * Gp));
        const float v1 = (u - s1) * G;  const float y1 = v1 + s1;  s1 = y1 + v1;
        const float v2 = (y1 - s2) * G; const float y2 = v2 + s2;  s2 = y2 + v2;
        const float v3 = (y2 - s3) * G; const float y3 = v3 + s3;  s3 = y3 + v3;
        float y = y3;
        if (c.poles == 4) { const float v4 = (y3 - s4) * G; y = v4 + s4; s4 = y + v4; }
        if (! (y > -64.0f && y < 64.0f)) { s1 = s2 = s3 = s4 = 0.0f; return 0.0f; }   // never let a blown filter through (and NaN fails the test too)
        return y;
    }
    void reset() { s1 = s2 = s3 = s4 = 0.0f; }
};

// State-variable filter (trapezoidal), 12 dB per octave: low-pass, band-pass, high-pass, notch from one structure. Resonance 0..1 maps the damping
// from 2 (no peak) down to 0.025 (Q = 40): very resonant but not unstable. The band-pass state is soft-limited.
struct SvfK
{
    float a1 = 0.0f, a2 = 0.0f, a3 = 0.0f, k = 2.0f;
    void set (float fc, float sr, float reso)
    {
        const float g = std::tan (kPi * std::min (fc, sr * 0.49f) / sr);
        k = 2.0f * std::exp (-4.3820266f * clampf (reso, 0.0f, 1.0f));
        a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
};
struct SvfS
{
    float ic1 = 0.0f, ic2 = 0.0f;
    void run (const SvfK& c, float x, float& lp, float& bp, float& hp)
    {
        const float v3 = x - ic2;
        const float v1 = c.a1 * ic1 + c.a2 * v3;
        const float v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
        const float v1s = v1 > 1.5f || v1 < -1.5f ? 1.5f * fastTanh (v1 * (1.0f / 1.5f)) : v1;
        ic1 = 2.0f * v1s - ic1;
        ic2 = 2.0f * v2 - ic2;
        if (! (ic1 > -64.0f && ic1 < 64.0f && ic2 > -64.0f && ic2 < 64.0f)) { ic1 = ic2 = 0.0f; lp = bp = hp = 0.0f; return; }
        lp = v2; bp = v1 * c.k; hp = x - c.k * v1 - v2;
    }
    void reset() { ic1 = ic2 = 0.0f; }
};

//==============================================================================
// The LFO shapes of the analog engine: 0 sine, 1 triangle, 2 square, 3 sample & hold, 4 saw up, 5 saw down, 6 smooth random
inline float lfoValue (int shape, double ph, float prev, float next)
{
    switch (shape)
    {
        case 0: return (float) std::sin (6.283185307179586 * ph);
        case 1: return (float) (1.0 - 4.0 * std::abs (ph - 0.5));
        case 2: return ph < 0.5 ? 1.0f : -1.0f;
        case 3: return next;
        case 4: return (float) (2.0 * ph - 1.0);
        case 5: return (float) (1.0 - 2.0 * ph);
        default: { const float f = (float) (0.5 - 0.5 * std::cos (3.14159265358979 * ph)); return prev + (next - prev) * f; }
    }
}

//==============================================================================
// Everything one analog voice remembers between two blocks. (Plain numbers only: the Voice that holds it is cleared with `*v = Voice {}`.)
struct VaState
{
    bool init = false;
    double p1[kMaxUni] {}, p2[kMaxUni] {}, pSub = 0.0;     // oscillator phases (every unison voice has its own)
    SyncSlave sl[kMaxUni];                                 // oscillator 2 while it is hard-synced
    float o2prev[kMaxUni] {};                              // FM: the last output of oscillator 2
    float fe = 0.0f; int fst = 0;                          // filter envelope: level and stage (0 attack, 1 decay, 2 sustain, 3 release)
    double lfoPh[2] {};
    float lfoPrev[2] {}, lfoNext[2] {};
    float fadeLvl = 0.0f;
    LadderS lad[2];
    SvfS f1[2], f2[2];
    float drA[2] {}, drAto[2] {}, drB[2] {}, drBto[2] {};  // pitch drift of the two oscillators: a slow and a quicker random walk each
    int drCnt = 0;
    float tolP1 = 0.0f, tolP2 = 0.0f, tolCut = 0.0f, tolRes = 0.0f, tolLvl = 1.0f, tolT = 1.0f, tolPw = 0.0f;   // part tolerances of this note
    int dW = 0;                                            // chorus: write position
    double cph[3] {};                                      // chorus: phases of the three modulators
    float cd[3] {};                                        // chorus: current delays (samples)
    int ctl = 0;                                           // samples left until the next control update
    // the control-rate results (kept between blocks, so the sound does not depend on how the song is cut into blocks)
    double m1[kMaxUni] {}, m2[kMaxUni] {};                 // pitch factor of every unison voice of oscillator 1 / 2
    float ampModC = 1.0f, panModC = 0.0f, driveModC = 0.0f, pw1 = 0.5f, pw2 = 0.5f, mix2e = 0.0f, fmIdx = 0.0f;
    float cdInc[3] {};                                     // chorus: change of the three delays per sample
    LadderK lk; SvfK sk1, sk2;
};
}
