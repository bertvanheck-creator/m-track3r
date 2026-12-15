#pragma once
#include "DrumPad.h"
#include <cmath>
#include <algorithm>

// The sound of one hit of a drum pad (engine 8, 0.3.271): see DrumPad.h for what the four sources are. Everything here is computed, nothing is read
// from a recording. A hit renders at the rate of the voice (the engine always runs a drum voice at 2x or more, so the squares of the metal, the click
// and the drive stay clean). Envelopes, pitch and filter settings are worked out every kCtl samples and slid in between (the punch of the pitch too:
// its fastest time is a few blocks); the click runs per sample. What only changes when a dial moves is set up once per engine block (prepare).
namespace tk
{
namespace drum
{
constexpr int kCtl = 16;
constexpr int kModes = 8;
constexpr float kLn1000 = 6.907755f;   // ln (1000): -60 dB

// what a hit knows when it starts (drawn once per hit)
struct StartInfo
{
    float vel = 1.0f;        // 0 .. 1
    float semis = 0.0f;      // the pitch of the note: semitones the whole pad moves (key follow, or the melodic mode of the kit)
    unsigned seed = 1u;
};

struct Svf   // the state-variable filter of Andrew Simper (trapezoidal), one channel
{
    float ic1 = 0.0f, ic2 = 0.0f;
    float a1 = 1.0f, a2 = 0.0f, a3 = 0.0f, k = 2.0f;
    void set (float fc, float fs, float res)
    {
        fc = juce::jlimit (10.0f, fs * 0.46f, fc);
        const float g = std::tan (juce::MathConstants<float>::pi * fc / fs);
        k = 2.0f - 1.96f * juce::jlimit (0.0f, 1.0f, res);
        a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    void copyCoef (const Svf& o) { a1 = o.a1; a2 = o.a2; a3 = o.a3; k = o.k; }
    // type 0 low-pass, 1 band-pass (peak gain 1), 2 high-pass
    float run (float x, int type)
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2;
        if (! (std::abs (ic1) < 1.0e6f && std::abs (ic2) < 1.0e6f)) { ic1 = ic2 = 0.0f; return 0.0f; }
        return type == 0 ? v2 : type == 1 ? v1 * k : x - k * v1 - v2;
    }
};

struct Biquad
{
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f, z1 = 0.0f, z2 = 0.0f;
    bool on = false;
    float run (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y;
        return y;
    }
    // RBJ cookbook: 0 low shelf, 1 peak, 2 high shelf
    void design (int type, float f, float fs, float db, float q)
    {
        on = std::abs (db) > 0.01f;
        if (! on) { z1 = z2 = 0.0f; return; }
        f = juce::jlimit (10.0f, fs * 0.45f, f);
        const double A = std::pow (10.0, db / 40.0), w = 2.0 * juce::MathConstants<double>::pi * f / fs, cw = std::cos (w), sw = std::sin (w);
        double B0, B1, B2, A0, A1, A2;
        if (type == 1)
        {
            const double al = sw / (2.0 * q);
            B0 = 1 + al * A; B1 = -2 * cw; B2 = 1 - al * A; A0 = 1 + al / A; A1 = -2 * cw; A2 = 1 - al / A;
        }
        else
        {
            const double al = sw / 2.0 * std::sqrt (2.0), sA = 2.0 * std::sqrt (A) * al;   // (shelf slope 1)
            if (type == 0) { B0 = A * ((A + 1) - (A - 1) * cw + sA); B1 = 2 * A * ((A - 1) - (A + 1) * cw); B2 = A * ((A + 1) - (A - 1) * cw - sA);
                             A0 = (A + 1) + (A - 1) * cw + sA; A1 = -2 * ((A - 1) + (A + 1) * cw); A2 = (A + 1) + (A - 1) * cw - sA; }
            else           { B0 = A * ((A + 1) + (A - 1) * cw + sA); B1 = -2 * A * ((A - 1) + (A + 1) * cw); B2 = A * ((A + 1) + (A - 1) * cw - sA);
                             A0 = (A + 1) - (A - 1) * cw + sA; A1 = 2 * ((A - 1) - (A + 1) * cw); A2 = (A + 1) - (A - 1) * cw - sA; }
        }
        b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0); a1 = (float) (A1 / A0); a2 = (float) (A2 / A0);
    }
};

// the curve of a decay: below 0 a fast fall with a soft tail, above 0 it holds on and then drops. The decay time stays the time to -60 dB.
inline float curvePow (float c) { return c < 0.0f ? 1.0f / (1.0f - 1.5f * c) : 1.0f + 2.0f * c; }
// an envelope at time t: attack (rising), hold, decay with its curve
inline float envAt (float t, float atk, float hold, float dec, float p)
{
    if (t < 0.0f) return 0.0f;
    if (t < atk) { const float x = t / atk; return x * x * (3.0f - 2.0f * x); }
    t -= atk;
    if (t < hold) return 1.0f;
    t -= hold;
    const float x = t / juce::jmax (1.0e-4f, dec);
    const float e = kLn1000 * (p == 1.0f ? x : std::pow (x, p));
    return e > 16.0f ? 0.0f : std::exp (-e);
}
// how long an envelope lasts until it is below -100 dB
inline float envEnd (float atk, float hold, float dec, float p) { return atk + hold + dec * std::pow (100.0f / 60.0f, 1.0f / p); }

// Bessel function of the first kind J_m (x), by its series (small x only: the strike position of a membrane)
inline double besselJ (int m, double x)
{
    double sum = 0.0, term = 1.0;
    for (int j = 1; j <= m; ++j) term *= (x * 0.5) / j;
    for (int k = 0; k < 40; ++k)
    {
        sum += term;
        term *= -(x * x * 0.25) / ((k + 1.0) * (k + 1.0 + m));
        if (std::abs (term) < 1.0e-14) break;
    }
    return sum;
}

// The modes of the tone models: frequency ratio, weight and decay (bar / bell), the order m and Bessel zero of a membrane mode
struct ModeSet { int n; float ratio[kModes]; float weight[kModes]; float decay[kModes]; int order[kModes]; float zero[kModes]; };
inline const ModeSet& modeSet (int model)
{
    static const ModeSet mem { 8, { 1.0f, 1.594f, 2.136f, 2.296f, 2.653f, 2.918f, 3.156f, 3.501f }, { 1, 1, 1, 1, 1, 1, 1, 1 }, { 1, 1, 1, 1, 1, 1, 1, 1 },
                               { 0, 1, 2, 0, 3, 1, 4, 2 }, { 2.4048f, 3.8317f, 5.1356f, 5.5201f, 6.3802f, 7.0156f, 7.5883f, 8.4172f } };
    static const ModeSet bar { 6, { 1.0f, 2.756f, 5.404f, 8.933f, 13.344f, 18.638f, 0, 0 }, { 1.0f, 0.75f, 0.55f, 0.4f, 0.28f, 0.2f, 0, 0 }, { 1.0f, 0.55f, 0.32f, 0.2f, 0.13f, 0.09f, 0, 0 },
                               { 0, 1, 0, 1, 0, 1, 0, 0 }, {} };
    static const ModeSet bell { 8, { 1.0f, 2.0f, 2.39f, 3.01f, 4.0f, 5.06f, 5.33f, 8.03f }, { 0.55f, 0.8f, 0.6f, 0.35f, 1.0f, 0.45f, 0.4f, 0.22f }, { 1.0f, 0.62f, 0.5f, 0.42f, 0.45f, 0.3f, 0.28f, 0.18f },
                                { 0, 0, 0, 0, 0, 0, 0, 0 }, {} };
    return model == 3 ? bell : model == 2 ? bar : mem;
}

// the ratios of the six square oscillators of the metal (0: not used)
inline const float* metalSet (int s)
{
    static const float r[5][6] = {
        { 1.0f, 1.4826f, 1.8003f, 2.5460f, 2.6303f, 3.8968f },   // 808 (205.3, 304.4, 369.6, 522.7, 540, 800 Hz)
        { 1.0f, 1.3348f, 1.6956f, 2.2347f, 2.6983f, 3.4529f },   // bright
        { 1.0f, 1.4815f, 0.0f, 0.0f, 0.0f, 0.0f },               // cowbell (540 / 800 Hz): two tones
        { 1.0f, 1.5940f, 2.0000f, 2.6600f, 3.1700f, 4.1200f },   // bell
        { 1.0f, 1.0410f, 1.0890f, 1.1470f, 1.2160f, 1.3020f },   // cluster
    };
    return r[juce::jlimit (0, 4, s)];
}

inline float polyBlep (double t, double dt)
{
    if (t < dt) { const double x = t / dt; return (float) (x + x - x * x - 1.0); }
    if (t > 1.0 - dt) { const double x = (t - 1.0) / dt; return (float) (x * x + x + x + 1.0); }
    return 0.0f;
}

// One hit of a pad
struct Hit
{
    // what the control blocks slide between
    struct Ctl { double fLog = 0.0; float tEnv = 0.0f, fmEnv = 0.0f, nEnv = 0.0f, xEnv = 0.0f, shG = 1.0f; float mAmp[kModes] {}; };

    bool started = false, done = false;
    double t = 0.0;                   // seconds since the hit began
    int ctl = 0;
    unsigned rng = 1u;
    // drawn at the start
    float velG = 1.0f, toneOct = 0.0f, pitchSt = 0.0f, decMul = 1.0f, clickG = 1.0f;
    float clapAt[8] {};
    Ctl from, to;
    // prepared once per engine block
    float fsP = 0.0f, drvG = 1.0f, drvN = 1.0f, shapeK = 0.0f, shapeN = 1.0f, xPow[6] {}, cLpK = 0.0f, xMake = 1.4f;
    int crHold = 0, xUsed = 0;
    // tone
    double ph = 0.0, fmPh = 0.0, fCur = 0.0, fMul = 1.0;
    double mx[kModes] {}, my[kModes] {}, mc[kModes] {}, ms[kModes] {};
    float mW[kModes] {};
    int mCount = 0;
    // noise
    float pk[3] {}, pkR[3] {}, br = 0.0f, brR = 0.0f, dHeld = 0.0f, dHeldR = 0.0f, dPh = 0.0f;
    unsigned lfsr = 0x7fffu;
    Svf nF[2];
    // metal
    double xph[6] {}, xdt[6] {};
    Svf xF[2];
    // click
    float cT = 0.0f, cLp = 0.0f;
    double cPh = 0.0;
    Svf cF;
    // shape
    float crHeld[2] {}; int crLeft = 0;
    Biquad eq[2][3];
    Svf lpF[2], hpF[2], aa[2][2];   // (aa: nothing above 19 kHz leaves the voice, so the way back to the rate of the song folds nothing down)
    float dc[2] {}, dcIn[2] {};
    float relG = 1.0f;
    bool aaOn = false;

    float rnd11() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (float) ((double) (rng & 0xffffff) / 8388608.0 - 1.0); }
    float white() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (float) ((double) (rng >> 8) / 8388608.0 - 1.0); }

    // a decay time of the pad, with the length of the pad and the velocity / random change of this hit
    float lenOf (const DrumPad& p, float d) const { return d * p.length * decMul; }

    void start (const DrumPad& p, const StartInfo& s)
    {
        *this = Hit {};
        started = true;
        rng = s.seed != 0u ? s.seed : 1u;
        for (int k = 0; k < 4; ++k) rnd11();
        const float vel = juce::jlimit (0.0f, 1.0f, s.vel), soft = 1.0f - vel;
        velG = 1.0f - p.velLevel * (1.0f - std::pow (vel, 1.6f));
        velG *= std::exp2 (p.rndLevel * 0.5f * rnd11());                     // (+-3 dB)
        toneOct = -p.velTone * soft * 1.5f + p.rndTone * 0.6f * rnd11();
        clickG = juce::jlimit (0.0f, 2.0f, 1.0f - p.velTone * soft * 0.8f);
        pitchSt = -p.velPitch * soft + p.rndPitch * 0.01f * rnd11() + s.semis;
        decMul = juce::jmax (0.1f, (1.0f - p.velDecay * soft * 0.6f) * (1.0f + p.rndDecay * 0.4f * rnd11()));
        // the bursts of a clap: a little early or late, as hands are
        for (int i = 0; i < 8; ++i) clapAt[i] = (float) i * p.nClapGap * (1.0f + (i > 0 ? p.nClapRnd * 0.45f * rnd11() : 0.0f));
        ph = p.tPhase;
        lfsr = 0x5a5au ^ (rng & 0x7fffu); if (lfsr == 0u) lfsr = 1u;
        for (int k = 0; k < 6; ++k) xph[k] = (double) (rnd11() * 0.5f + 0.5f);   // (the metal starts at random phases: every hit a little different)
        initModes (p);
    }

    void initModes (const DrumPad& p)
    {
        mCount = 0;
        if (p.tMode == 0) return;
        const auto& m0 = modeSet (p.tMode);
        mCount = m0.n;
        double sum = 0.0, sq = 0.0;
        for (int k = 0; k < mCount; ++k)
        {
            double a;
            if (p.tMode == 1)
            {
                const double r = 0.04 + 0.8 * p.mPos;   // (the very rim is a node of every mode)
                a = std::abs (besselJ (m0.order[k], m0.zero[k] * r));
                if (k == 0) a = juce::jmax (a, 0.25);
            }
            else if (p.tMode == 2)
                a = m0.weight[k] * ((m0.order[k] & 1) != 0 ? 0.15 + 0.85 * p.mPos : 1.0) * std::pow (0.55 + 0.45 * p.mPos, (double) k);
            else
                a = m0.weight[k] * std::pow (0.6 + 0.4 * p.mPos, (double) k * 0.5);
            mW[k] = (float) a; sum += a; sq += a * a;
        }
        const double norm = 1.0 / juce::jmax (1.0e-6, 0.55 * sum + 0.45 * std::sqrt (sq));
        const double th = 2.0 * juce::MathConstants<double>::pi * p.tPhase;
        for (int k = 0; k < mCount; ++k) { mW[k] = (float) (mW[k] * norm); mx[k] = std::cos (th); my[k] = std::sin (th); }
    }

    float modeRatio (const DrumPad& p, int k) const
    {
        float r = 1.0f + (modeSet (p.tMode).ratio[k] - 1.0f) * p.mSpread;
        if (p.mHarm > 0.0f) r += ((float) (k + 1) - r) * p.mHarm;
        return juce::jmax (0.05f, r);
    }

    // what the dials set (not the time): once per engine block
    void prepare (const DrumPad& p, float fs)
    {
        fsP = fs;
        eq[0][0].design (0, p.eqLoF, fs, p.eqLo, 0.707f); eq[0][1].design (1, p.eqMidF, fs, p.eqMid, p.eqMidQ); eq[0][2].design (2, p.eqHiF, fs, p.eqHi, 0.707f);
        for (int b = 0; b < 3; ++b) { const auto z1 = eq[1][b].z1, z2 = eq[1][b].z2; eq[1][b] = eq[0][b]; eq[1][b].z1 = eq[0][b].on ? z1 : 0.0f; eq[1][b].z2 = eq[0][b].on ? z2 : 0.0f; }
        for (int c = 0; c < 2; ++c) { lpF[c].set (p.lp, fs, 0.0f); hpF[c].set (p.hp, fs, 0.0f); aa[c][0].set (19500.0f, fs, 0.0776f); aa[c][1].set (19500.0f, fs, 0.630f); }   // (a 4-pole Butterworth: Q 0.54 and 1.31)
        aaOn = fs > 60000.0f;
        if (p.cLvl > 0.0f) cF.set (p.cTone * std::exp2 (toneOct * 0.5f), fs, 0.35f);
        cLpK = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * juce::jmin (p.cTone, fs * 0.45f) / fs);
        drvG = 1.0f + 20.0f * std::pow (p.drive, 1.3f);
        drvN = p.dType == 1 ? 0.5f / juce::jmin (1.0f, 0.5f * drvG) : p.dType == 2 ? 1.0f : 0.5f / std::tanh (0.5f * drvG);
        shapeK = 1.0f + 9.0f * p.tShape * std::sqrt (p.tShape);
        shapeN = 1.0f / std::tanh (shapeK);
        crHold = p.crush > 0.0f ? (int) (p.crush * p.crush * 30.0f * fs / 96000.0f) : 0;
        const float* rs = metalSet (p.xSet);
        xUsed = 0;
        // (a band-pass or high-pass far above the squares leaves only their weak upper harmonics: as the 808 does, the metal gets the level back
        //  after it, about the square root of how far the filter stands above the oscillators)
        xMake = (p.xFilt == 1 ? 2.2f : 1.4f) * (p.xFilt > 0 ? juce::jlimit (1.0f, 4.0f, std::sqrt (p.xCut / juce::jmax (20.0f, 2.0f * p.xFreq))) : 1.0f);
        for (int k = 0; k < 6; ++k) { xPow[k] = rs[k] > 0.0f ? std::pow (rs[k], p.xSpread) : 0.0f; xUsed += rs[k] > 0.0f ? 1 : 0; }
    }

    // the values at time tn (envelopes, pitch); `filters`: also set the filters for them
    Ctl valuesAt (const DrumPad& p, float tn, double pitchMul, bool filters)
    {
        Ctl c;
        const float tp = curvePow (p.tCurve);
        c.tEnv = envAt (tn, p.tAtk, p.tHold, lenOf (p, p.tDec), tp);
        // pitch: the end pitch, the envelope above it and the punch (in semitones)
        const float pe = envAt (tn, 0.0f, 0.0f, juce::jmax (0.0005f, p.pDec) * kLn1000 * p.length, curvePow (p.pCurve));   // (Pitch time: the time to fall to 1 / e)
        const float pu = p.punch > 0.0f ? p.punch * std::exp (-tn / juce::jmax (0.0003f, p.punchT)) : 0.0f;
        const double semis = (double) p.tune + (double) pitchSt + (double) p.pAmt * pe + (double) pu;
        c.fLog = std::log2 ((double) p.tFreq) + semis / 12.0 + std::log2 (juce::jmax (1.0e-3, pitchMul));
        c.fmEnv = p.fmAmt > 0.0f ? envAt (tn, 0.0f, 0.0f, lenOf (p, p.fmDec), 1.0f) : 0.0f;
        if (mCount > 0)
        {
            const auto& m0 = modeSet (p.tMode);
            for (int k = 0; k < mCount; ++k)
            {
                const float rk = modeRatio (p, k);
                const float dk = lenOf (p, p.tDec) * (p.tMode == 1 ? std::pow (1.0f / rk, p.mDamp * 1.6f) : std::pow (m0.decay[k], 0.4f + 1.2f * p.mDamp));
                c.mAmp[k] = mW[k] * envAt (tn, p.tAtk, p.tHold, juce::jmax (0.002f, dk), tp);
            }
        }
        // noise: the bursts of a clap, then the decay of the last one
        if (p.nLvl > 0.0f)
        {
            const int nb = juce::jlimit (1, 8, p.nClap);
            float e = envAt (tn - clapAt[nb - 1], p.nAtk, 0.0f, lenOf (p, p.nDec), curvePow (p.nCurve));
            for (int i = 0; i < nb - 1; ++i)
                if (tn >= clapAt[i]) e += std::exp (-(tn - clapAt[i]) / juce::jmax (0.0008f, p.nClapGap * 0.38f));
            c.nEnv = e;
            if (filters)
            {
                const float fe = p.nFEnv != 0.0f ? p.nFEnv * envAt (tn, 0.0f, 0.0f, lenOf (p, p.nFDec), 1.0f) : 0.0f;
                nF[0].set (p.nCut * std::exp2 (fe + toneOct), fsP, p.nRes);
                nF[1].copyCoef (nF[0]);
            }
        }
        if (p.xLvl > 0.0f)
        {
            c.xEnv = envAt (tn, p.xAtk, 0.0f, lenOf (p, p.xDec), curvePow (p.xCurve));
            if (filters)
            {
                xF[0].set (p.xCut * std::exp2 (toneOct), fsP, p.xRes);
                xF[1].copyCoef (xF[0]);
                const double base = (double) p.xFreq * std::exp2 (((double) p.tune + pitchSt) / 12.0) * pitchMul;
                for (int k = 0; k < 6; ++k) xdt[k] = juce::jmin (0.45, base * xPow[k] / fsP);
            }
        }
        // the transient shaper works on the time since the hit: the first milliseconds (snap) against what comes after (body)
        const float sA = p.snap > 0.0f ? 2.5f * p.snap : 0.92f * p.snap;
        const float bA = p.body > 0.0f ? 1.2f * p.body : 0.95f * p.body;
        c.shG = (1.0f + sA * std::exp (-tn / 0.004f)) * (1.0f + bA * (1.0f - std::exp (-tn / 0.022f)));
        return c;
    }

    bool finished (const DrumPad& p) const
    {
        float end = 0.0f;
        if (p.tLvl > 0.0f) end = juce::jmax (end, envEnd (p.tAtk, p.tHold, lenOf (p, p.tDec), curvePow (p.tCurve)));
        if (p.nLvl > 0.0f) end = juce::jmax (end, clapAt[juce::jlimit (1, 8, p.nClap) - 1] + envEnd (p.nAtk, 0.0f, lenOf (p, p.nDec), curvePow (p.nCurve)));
        if (p.xLvl > 0.0f) end = juce::jmax (end, envEnd (p.xAtk, 0.0f, lenOf (p, p.xDec), curvePow (p.xCurve)));
        if (p.cLvl > 0.0f) end = juce::jmax (end, p.cLen * 12.0f);
        return (float) t > end + 0.03f;   // (30 ms for the filters to ring out)
    }

    // one sample of the hit (stereo). released / relFast: the hit is being let go (stage 3 of the voice). Returns false when it is over.
    bool next (const DrumPad& p, double pitchMul, float noiseG, bool released, bool relFast, float& outL, float& outR)
    {
        const float fs = fsP;
        if (ctl <= 0)
        {
            if (t > 0.0 && finished (p)) { done = true; return false; }
            from = t == 0.0 ? valuesAt (p, 0.0f, pitchMul, false) : to;
            to = valuesAt (p, (float) t + (float) kCtl / fs, pitchMul, true);
            if (mCount > 0)
            {
                const double f0 = std::exp2 (to.fLog);
                for (int k = 0; k < mCount; ++k)
                {
                    const double fk = f0 * modeRatio (p, k);
                    if (fk > fs * 0.45) { to.mAmp[k] = 0.0f; if (t == 0.0) from.mAmp[k] = 0.0f; }
                    const double w = 2.0 * juce::MathConstants<double>::pi * juce::jmin (fk, (double) fs * 0.45) / fs;
                    mc[k] = std::cos (w); ms[k] = std::sin (w);
                    const double m = std::sqrt (mx[k] * mx[k] + my[k] * my[k]);   // (keeps the rotation on the circle)
                    if (m > 1.0e-9) { mx[k] /= m; my[k] /= m; }
                }
            }
            fCur = std::exp2 (from.fLog);
            fMul = std::exp2 ((to.fLog - from.fLog) / kCtl);
            ctl = kCtl;
        }
        const float a = 1.0f - (float) ctl / (float) kCtl;   // where in the block (0 .. 1)
        --ctl;

        // TONE
        float tone = 0.0f;
        if (p.tLvl > 0.0f)
        {
            const double f = fCur;
            fCur *= fMul;
            if (mCount == 0)
            {
                const float env = from.tEnv + (to.tEnv - from.tEnv) * a;
                const float fmE = from.fmEnv + (to.fmEnv - from.fmEnv) * a;
                const float idx = p.fmAmt * p.fmAmt * 9.0f * fmE;
                double dt = f / fs;
                double pm = 0.0;
                if (idx > 1.0e-4f)
                {
                    const double mod = std::sin (juce::MathConstants<double>::twoPi * fmPh);
                    fmPh += dt * p.fmRatio; fmPh -= std::floor (fmPh);
                    if (p.tWave <= 1) pm = idx * mod * 0.159155;           // phase modulation (in cycles)
                    else dt *= std::exp2 ((double) idx * 0.35 * mod);      // (saw and square: through their frequency, so the edges stay clean)
                }
                dt = juce::jmin (dt, 0.45);
                double q = ph + pm; q -= std::floor (q);
                float w;
                switch (p.tWave)
                {
                    case 0:  w = (float) std::sin (juce::MathConstants<double>::twoPi * q); break;
                    case 1:  w = (float) (q < 0.25 ? 4.0 * q : q < 0.75 ? 2.0 - 4.0 * q : 4.0 * q - 4.0); break;
                    case 2:  w = (float) (2.0 * ph - 1.0) - polyBlep (ph, dt); break;
                    default: { double h = ph + 0.5; h -= std::floor (h); w = (ph < 0.5 ? 1.0f : -1.0f) + polyBlep (ph, dt) - polyBlep (h, dt); break; }
                }
                ph += dt; if (ph >= 1.0) ph -= 1.0;
                if (p.tShape > 0.0f) w = std::tanh (shapeK * w) * shapeN;
                tone = w * env;
            }
            else
            {
                for (int k = 0; k < mCount; ++k)
                {
                    const double nx = mx[k] * mc[k] - my[k] * ms[k], ny = mx[k] * ms[k] + my[k] * mc[k];
                    mx[k] = nx; my[k] = ny;
                    tone += (float) ny * (from.mAmp[k] + (to.mAmp[k] - from.mAmp[k]) * a);
                }
                if (p.tShape > 0.0f) tone = std::tanh (shapeK * tone) * shapeN;
            }
            tone *= p.tLvl;
        }

        // NOISE
        float nzL = 0.0f, nzR = 0.0f;
        const float ne = from.nEnv + (to.nEnv - from.nEnv) * a;
        if (p.nLvl > 0.0f && ne > 1.0e-6f)
        {
            if (p.nColor == 3)   // one-bit noise, clocked a little above the filter: the grit of early drum machines
            {
                dPh += juce::jlimit (200.0f, fs * 0.5f, p.nCut * 1.4f) / fs;
                if (dPh >= 1.0f)
                {
                    dPh -= std::floor (dPh);
                    const unsigned bit = (lfsr ^ (lfsr >> 1)) & 1u; lfsr = (lfsr >> 1) | (bit << 14);
                    dHeld = (lfsr & 1u) != 0 ? 0.8f : -0.8f;
                    dHeldR = (lfsr & 8u) != 0 ? 0.8f : -0.8f;
                }
            }
            auto colour = [&] (float w, float* b, float& brown, float held) -> float
            {
                switch (p.nColor)
                {
                    case 1: b[0] = 0.99765f * b[0] + w * 0.0990460f; b[1] = 0.96300f * b[1] + w * 0.2965164f; b[2] = 0.57000f * b[2] + w * 1.0526913f;
                            return (b[0] + b[1] + b[2] + w * 0.1848f) * 0.3f;
                    case 2: brown = (brown + 0.04f * w) * 0.985f; return brown * 3.0f;
                    case 3: return held;
                    default: return w;
                }
            };
            nzL = nF[0].run (colour (white() * noiseG, pk, br, dHeld), p.nFilt);
            nzR = nzL;
            if (p.nWidth > 0.0f)   // the other side gets noise of its own: mid stays, the sides drift apart
            {
                const float r1 = nF[1].run (colour (white() * noiseG, pkR, brR, dHeldR), p.nFilt);
                const float s = 0.5f * (r1 - nzL) * p.nWidth;
                nzR = nzL + s; nzL -= s;
            }
            const float g = ne * p.nLvl * (1.0f + 1.4f * p.nRes * (p.nFilt == 1 ? 1.0f : 0.3f));
            nzL *= g; nzR *= g;
        }

        // METAL
        float metal = 0.0f;
        const float xe = from.xEnv + (to.xEnv - from.xEnv) * a;
        if (p.xLvl > 0.0f && xe > 1.0e-6f)
        {
            float sq[6] {};
            float sum = 0.0f;
            for (int k = 0; k < 6; ++k)
            {
                if (xPow[k] <= 0.0f) continue;
                const double dt = xdt[k];
                double h = xph[k] + 0.5; h -= std::floor (h);
                sq[k] = (xph[k] < 0.5 ? 1.0f : -1.0f) + polyBlep (xph[k], dt) - polyBlep (h, dt);
                sum += sq[k];
                xph[k] += dt; if (xph[k] >= 1.0) xph[k] -= 1.0;
            }
            sum /= (float) juce::jmax (1, xUsed);
            if (p.xRing > 0.0f) { const float ring = (sq[0] * sq[1] + sq[2] * sq[3] + sq[4] * sq[5]) / (xUsed > 2 ? 3.0f : 1.0f); sum += (ring - sum) * p.xRing; }
            const float y = xF[1].run (xF[0].run (sum, p.xFilt), p.xFilt);
            metal = y * xe * p.xLvl * xMake;
        }

        // CLICK
        float click = 0.0f;
        if (p.cLvl > 0.0f && cT < p.cLen * 12.0f)
        {
            const float L = juce::jmax (0.0002f, p.cLen);
            constexpr float tp = juce::MathConstants<float>::twoPi;
            switch (p.cType)
            {
                case 0: click = std::cos (tp * p.cTone * cT) * std::exp (-cT / L); break;                              // a short tone burst that starts on its peak
                case 1: click = cF.run (white() * noiseG * 1.8f, 1) * std::exp (-cT / L) * 2.5f; break;                 // a burst of noise
                case 2: { const float D = juce::jmax (0.0004f, L * 2.0f);                                               // a soft knock
                          cLp += ((cT < D ? std::sin (juce::MathConstants<float>::pi * cT / D) : 0.0f) - cLp) * cLpK; click = cLp * 1.6f; break; }
                case 3: click = std::sin (tp * p.cTone * cT) * std::exp (-cT / (L * 0.5f)) * 1.3f; break;              // a high ping
                default: { const float f = p.cTone * (1.0f + 15.0f * std::exp (-cT / L)); cPh += f / fs; cPh -= std::floor (cPh);
                           click = (float) std::sin (tp * cPh) * std::exp (-cT / (L * 3.0f)); break; }                  // a fast falling sweep
            }
            click *= p.cLvl * clickG;
            cT += 1.0f / fs;
        }

        // SHAPE
        const float g = from.shG + (to.shG - from.shG) * a;
        const float mono = tone + metal + click;
        float x[2] { (mono + nzL) * g, (mono + nzR) * g };
        const bool stereo = p.nWidth > 0.0f && p.nLvl > 0.0f;
        bool take = false;
        if (crHold >= 0 && p.crush > 0.0f && --crLeft < 0) { crLeft = crHold; take = true; }
        for (int c = 0; c < (stereo ? 2 : 1); ++c)
        {
            float y = x[c];
            if (p.drive > 0.0f)
                switch (p.dType)
                {
                    case 1:  y = juce::jlimit (-1.0f, 1.0f, drvG * y) * drvN; break;
                    case 2:  y = std::sin (1.5707963f * drvG * y); break;
                    case 3:  { const float u = drvG * y; y = (u > 0.0f ? std::tanh (u) : std::tanh (0.7f * u) / 0.7f) * drvN; break; }
                    default: y = std::tanh (drvG * y) * drvN; break;
                }
            if (p.crush > 0.0f)
            {
                if (take) { const float st = std::exp2 (1.0f - (16.0f - 13.0f * p.crush)); crHeld[c] = std::round (y / st) * st; }
                y = crHeld[c];
            }
            const float d = y - dcIn[c] + 0.9995f * dc[c]; dcIn[c] = y; dc[c] = d; y = d;   // (a DC blocker: the tape drive and the squares leave an offset)
            for (int b = 0; b < 3; ++b) if (eq[c][b].on) y = eq[c][b].run (y);
            if (p.hp > 20.5f) y = hpF[c].run (y, 2);
            if (p.lp < 19900.0f) y = lpF[c].run (y, 0);
            if (aaOn) y = aa[c][1].run (aa[c][0].run (y, 0), 0);
            x[c] = y;
        }
        if (! stereo) x[1] = x[0];

        if (released)
        {
            relG = relFast ? relG - 1.0f / (0.004f * fs) : relG * std::exp (-kLn1000 / (juce::jmax (0.005f, p.gateRel) * fs));
            if (relG <= 1.0e-4f) { done = true; return false; }
        }
        const float lv = p.level * velG * relG;
        outL = x[0] * lv * juce::jmin (1.0f, 1.0f - p.pan);
        outR = x[1] * lv * juce::jmin (1.0f, 1.0f + p.pan);
        if (! (std::abs (outL) < 1.0e4f && std::abs (outR) < 1.0e4f)) { outL = outR = 0.0f; done = true; return false; }
        t += 1.0 / fs;
        return true;
    }
};

// How loud a pad sounds: the loudest 50 ms (rms of the middle of left and right) and the peak of one hit at full velocity, as a new song plays it
// with the default gain of the instrument (without the random change of every hit). The dice and the factory sounds are set to a loudness with it.
constexpr float kHeard = 0.64f;   // (a new song: the track at 0.8, the master at 0.8)
inline float loudness (const DrumPad& src, float* peakOut = nullptr)
{
    DrumPad p = src;
    p.rndLevel = p.rndPitch = p.rndTone = p.rndDecay = 0.0f; p.gate = 0;
    constexpr float fs = 88200.0f;
    constexpr int bin = 882, maxBins = 400;   // (10 ms, at most 4 s)
    auto h = std::make_unique<Hit>();
    StartInfo si; si.vel = 1.0f; si.seed = 4242u;
    h->start (p, si); h->prepare (p, fs);
    std::vector<double> e; e.reserve (maxBins);
    float peak = 0.0f;
    bool on = true;
    for (int b = 0; b < maxBins && on; ++b)
    {
        double sum = 0.0;
        for (int i = 0; i < bin; ++i)
        {
            float l = 0.0f, r = 0.0f;
            if (! h->next (p, 1.0, std::sqrt (2.0f), false, false, l, r)) { on = false; break; }
            const float m = 0.5f * (l + r);
            sum += (double) m * m;
            peak = juce::jmax (peak, std::abs (l), std::abs (r));
        }
        e.push_back (sum);
    }
    double best = 0.0;
    for (size_t i = 0; i < e.size(); ++i)
    {
        double w = 0.0;
        for (size_t k = i; k < juce::jmin (e.size(), i + 5); ++k) w += e[k];
        best = juce::jmax (best, w);
    }
    if (peakOut != nullptr) *peakOut = peak * kHeard;
    return kHeard * (float) std::sqrt (best / (5.0 * bin));
}
} // namespace drum
} // namespace tk
