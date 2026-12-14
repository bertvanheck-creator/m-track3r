// The formulas of the effects that their panels draw as well (0.3.161): the processors in Effects.cpp and the pictures in FxDisplays.h use these same
// functions, so a curve on a panel is the curve of the sound.
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <complex>

namespace tk { namespace fxmath
{
using Cx = std::complex<double>;
constexpr double kPi = 3.14159265358979323846;

inline double toDb (double g) { return 20.0 * std::log10 (g + 1.0e-12); }
inline Cx unit (double f, double sr) { return std::polar (1.0, -2.0 * kPi * f / sr); }   // z^-1 at frequency f

// Filter: type 0 low-pass, 1 high-pass, 2 band-pass
struct Coefs { float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
inline Coefs filterCoefs (float type, float cutoff, float reso, double sr)
{
    const float cut = juce::jlimit (20.0f, (float) (sr * 0.45), cutoff);
    const float q = juce::jmax (0.3f, reso);
    const double w = juce::MathConstants<double>::twoPi * cut / sr;
    const double cs = std::cos (w), al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
    Coefs c;
    if (type < 0.5f) { c.b0 = (float) ((1 - cs) * 0.5 / a0); c.b1 = (float) ((1 - cs) / a0); c.b2 = c.b0; }
    else if (type < 1.5f) { c.b0 = (float) ((1 + cs) * 0.5 / a0); c.b1 = (float) (-(1 + cs) / a0); c.b2 = c.b0; }
    else { c.b0 = (float) (al / a0); c.b1 = 0.0f; c.b2 = -c.b0; }
    c.a1 = (float) (-2.0 * cs / a0);
    c.a2 = (float) ((1.0 - al) / a0);
    return c;
}
inline double filterGain (const Coefs& c, double f, double sr)
{
    const Cx z = unit (f, sr), z2 = z * z;
    return std::abs (((double) c.b0 + (double) c.b1 * z + (double) c.b2 * z2) / (1.0 + (double) c.a1 * z + (double) c.a2 * z2));
}

// the transistor ladder as a low-pass (Model: Ladder): its feedback for a setting of Reso, and its gain
inline float ladderK (float reso) { return 3.92f * std::pow (juce::jlimit (0.0f, 1.0f, (reso - 0.5f) / 11.5f), 0.45f); }
inline double ladderGain (float cutoff, float reso, double f, double sr)
{
    const double k = ladderK (reso), w = std::tan (kPi * juce::jmin (f, sr * 0.499) / sr) / std::tan (kPi * juce::jlimit (20.0, sr * 0.45, (double) cutoff) / sr);
    const Cx s = 1.0 + Cx (0.0, w), s2 = s * s;
    return std::abs ((1.0 + 0.75 * k) / (s2 * s2 + k));
}

// Phaser: the coefficient of its all-pass stages when the sweep is at m (-1 .. 1), and the gain of the whole effect at a frequency
inline double phaserSweepHz (float centre, float depth, double m, double sr) { return juce::jlimit (20.0, sr * 0.45, centre * std::pow (2.0, 2.5 * depth * m)); }
inline float phaserCoef (double hz, double sr) { const double tn = std::tan (juce::MathConstants<double>::pi * hz / sr); return (float) ((tn - 1.0) / (tn + 1.0)); }
inline int phaserStages (float p) { return juce::jlimit (2, 12, juce::roundToInt (p / 2.0f) * 2); }
inline double phaserGain (float a, int stages, float feedback, float mix, double f, double sr)
{
    const Cx z = unit (f, sr);
    const Cx ap = std::pow (((double) a + z) / (1.0 + (double) a * z), stages);
    const Cx wet = ap / (1.0 - (double) feedback * ap * z);
    return std::abs ((1.0 - (double) mix) + (double) mix * wet);
}

// Chorus and flanger: the delay (ms) of side c (0 left, 1 right) when the oscillator is at `phase` (0 .. 1)
inline double chorusDelayMs (float base, float depth, double phase, int c) { return base + depth * std::sin (juce::MathConstants<double>::twoPi * (phase + c * 0.25)); }
inline double flangerDelayMs (float base, float depth, float stereo, double phase, int c)
{
    const double m = 0.5 + 0.5 * std::sin (juce::MathConstants<double>::twoPi * (phase + c * 0.5 * stereo));
    return base + 6.0 * depth * m;
}
// the comb of a delay with feedback, mixed with the sound itself
inline double combGain (double delaySamples, float feedback, float mix, double f, double sr)
{
    const Cx zd = std::polar (1.0, -2.0 * kPi * f * delaySamples / sr);
    return std::abs ((1.0 - (double) mix) + (double) mix * zd / (1.0 - (double) feedback * zd));
}

// Distort: the shape (before the tone filter and the level)
inline float distortShape (float x, float drive) { const float k = 1.0f + drive * 40.0f; return std::tanh (x * k) / std::tanh (k); }

// Compressor (also each band of the multiband): the change in dB for a level in dB, without the make-up gain
// (knee: the width in dB around the threshold over which it goes gradually from doing nothing to the full ratio, 0.3.264)
inline float compReductionDb (float levelDb, float thresh, float ratio, float knee = 0.0f)
{
    const float over = levelDb - thresh;
    if (knee > 0.0f && std::abs (over) * 2.0f < knee) { const float x = over + knee * 0.5f; return -x * x / (2.0f * knee) * (1.0f - 1.0f / ratio); }
    return over > 0.0f ? -over * (1.0f - 1.0f / ratio) : 0.0f;
}

constexpr double kMultiLowHz = 160.0, kMultiHighHz = 2800.0;   // the crossovers of the multiband compressor

// Reverb: eight combs in a row of lengths (samples at 44.1 kHz); how long the tail takes to fall 60 dB, for the lows and for the highs
constexpr int kReverbComb[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
inline float reverbFeedback (float size) { return size * 0.28f + 0.7f; }
inline float reverbDamp (float damping) { return damping * 0.4f; }
inline double reverbSeconds (float size, float damping, bool highs)
{
    const double d = reverbDamp (damping);
    const double g = reverbFeedback (size) * (highs ? (1.0 - d) / (1.0 + d) : 1.0);   // (the damping low-pass in the loop passes less of the highs)
    const double mean = (1116 + 1188 + 1277 + 1356 + 1422 + 1491 + 1557 + 1617) / 8.0 / 44100.0;
    return g >= 0.99999 ? 60.0 : -60.0 / (20.0 * std::log10 (juce::jmax (1.0e-6, g))) * mean;
}
}} // namespace tk::fxmath
