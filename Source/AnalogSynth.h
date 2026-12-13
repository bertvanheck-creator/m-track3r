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
// tanh (x) / x, the same rational curve as fastTanh (1 at 0, 1/|x| from |x| = 3 on): the gain a saturating stage has at the level x
inline float tanhDiv (float x)
{
    const float x2 = x * x;
    if (x2 >= 9.0f) return 1.0f / std::sqrt (x2);
    return (27.0f + x2) / (27.0f + 9.0f * x2);
}

// Transistor ladder (0.3.263): four (or three) one-pole low-pass stages, each one saturating like the transistor pair it models (the stage follows
// tanh (input) - tanh (output), as in the analog circuit), the feedback around all of them solved without a delay. The saturations are linearised at
// the state the stage is in (the "cheap" zero-delay method), so the cutoff and the resonance stay exact, the loop stays stable at every setting, and the
// filter bends a loud signal and limits its own resonance the way the hardware does - instead of only the input being clipped, which flattened the
// resonance (before 0.3.263). The signal enters at `drive` (the level of the circuit): the stages stay near their linear range for a normal signal,
// a resonance peak or a driven input bends, and the loudest the filter can get is about 1 / drive. A very quiet noise, as in every real circuit, lets
// the resonance start to sing by itself at the top of the knob.
struct LadderK
{
    float g = 0.1f, k = 0.0f, comp = 1.0f, drive = 0.5f;
    int poles = 4;
    // reso 0..1 of the analog engine: 4.0 (four poles) is the edge of self-oscillation; the last tenth of the knob goes past it
    void set (float fc, float sr, float reso, int p, float drv = 0.2f)
    {
        const float rr = clampf (reso, 0.0f, 1.0f), kk = 4.0f * rr + 6.0f * std::max (0.0f, rr - 0.9f);
        setK (fc, sr, (p == 4 ? 1.0f : 2.0f) * kk, p, 0.5f, drv);
    }
    // the raw feedback k, the bass that comes back (bassBack * k: the pass band loses level as the resonance rises), the level of the circuit
    void setK (float fc, float sr, float kRaw, int p, float bassBack, float drv)
    {
        g = std::tan (kPi * std::min (fc, sr * 0.49f) / sr);
        poles = p; k = kRaw; drive = drv;
        comp = 1.0f + bassBack * k;
    }
};
struct LadderS
{
    float s[4] {}, y = 0.0f;
    uint32_t seed = 0x2545F491u;
    float process (const LadderK& c, float x)
    {
        seed = seed * 1664525u + 1013904223u;
        const float noise = (float) (int32_t) seed * (1.0e-6f / 2147483648.0f);
        const float in = x * c.drive * c.comp + noise;   // (the bass that comes back enters with the signal, as in the circuits that add it)
        const float g = c.g, k = c.k;
        const int np = c.poles;
        // every stage: y_i = G_i * u_i + S_i, with the saturations taken at the level the stage is at now
        float G[4], S[4];
        float aIn = tanhDiv (in - k * y);
        for (int i = 0; i < np; ++i)
        {
            const float aOut = tanhDiv (s[i]);
            const float d = 1.0f / (1.0f + g * aOut);
            G[i] = g * aIn * d; S[i] = s[i] * d;
            aIn = aOut;   // (the next stage hears this one's output through the same transistor curve)
        }
        float Gt = G[0], St = S[0];
        for (int i = 1; i < np; ++i) { Gt *= G[i]; St = St * G[i] + S[i]; }
        const float yl = (Gt * in + St) / (1.0f + k * Gt);
        float u = in - k * yl;
        for (int i = 0; i < np; ++i)
        {
            const float yi = G[i] * u + S[i];
            s[i] = 2.0f * yi - s[i];
            u = yi;
        }
        y = u;
        if (! (y > -16.0f && y < 16.0f)) { reset(); return 0.0f; }   // never let a blown filter through (and NaN fails the test too)
        return y / c.drive;
    }
    void reset() { s[0] = s[1] = s[2] = s[3] = 0.0f; y = 0.0f; }
};

// State-variable filter (0.3.263), 12 dB per octave: low-pass, band-pass, high-pass from one structure, its two integrators saturating like the OTAs
// of an analog state-variable filter (linearised at their present level, solved without a delay). A loud signal and a tall resonance peak are rounded
// off instead of growing without end. `scale` sets the level inside: 1 for the low and high pass, the damping k for the band modes (their peak then
// sits at the input level, so a narrow band-pass is not lost in the saturation - before 0.3.263 it fell by 25 dB at a high resonance, and the notch
// stopped notching). The analog engine maps resonance 0..1 to a damping of 2 (no peak) .. 0.025 (Q = 40).
struct SvfK
{
    float g = 0.1f, k = 2.0f, drive = 0.15f;
    void set (float fc, float sr, float reso, float drv = 0.15f) { setK (fc, sr, 2.0f * std::exp (-4.3820266f * clampf (reso, 0.0f, 1.0f)), drv); }
    void setK (float fc, float sr, float kDamp, float drv) { g = std::tan (kPi * std::min (fc, sr * 0.49f) / sr); k = kDamp; drive = drv; }
};
struct SvfS
{
    float ic1 = 0.0f, ic2 = 0.0f, h = 0.0f;
    // lp / bp / hp of x; bp is normalised (its peak is 1 at every resonance)
    void run (const SvfK& c, float x, float& lp, float& bp, float& hp, float scale = 1.0f)
    {
        const float sc = c.drive * scale, u = x * sc;
        const float ga1 = c.g * tanhDiv (h), ga2 = c.g * tanhDiv (ic1);
        const float hh = (u - (c.k + ga2) * ic1 - ic2) / (1.0f + ga1 * (c.k + ga2));
        const float b = ga1 * hh + ic1;
        const float l = ga2 * b + ic2;
        ic1 = 2.0f * b - ic1;
        ic2 = 2.0f * l - ic2;
        h = hh;
        if (! (ic1 > -64.0f && ic1 < 64.0f && ic2 > -64.0f && ic2 < 64.0f)) { reset(); lp = bp = hp = 0.0f; return; }
        const float inv = 1.0f / sc;
        lp = l * inv; bp = b * c.k * inv; hp = hh * inv;
    }
    void reset() { ic1 = ic2 = h = 0.0f; }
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
