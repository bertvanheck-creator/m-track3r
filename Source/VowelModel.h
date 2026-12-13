#pragma once
#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>
#include <vector>
#include <cmath>

// The Vowel engine (engine 7, 0.3.247): a voice (a glottal pulse and breath) through five formant resonators in a row, as a throat does it.
// Where the tongue stands on the IPA vowel chart chooses the formants: x 0 front .. 0.5 central .. 1 back, y 0 close .. 1/3 close-mid ..
// 2/3 open-mid .. 1 open, and the lips 0 spread .. 1 rounded. The chart is a grid of the cardinal vowels (3 columns x 4 rows, unrounded and
// rounded); a place between them is interpolated (in octaves). Values: an adult voice, Hz.
namespace tk
{
namespace vowel
{
constexpr int kFormants = 5;

struct Formants { float f[kFormants]; float bw[kFormants]; };

// [rounded][row][column] -> F1, F2, F3
inline const float (&grid())[2][4][3][3]
{
    static const float g[2][4][3][3] = {
        { { { 280, 2250, 2890 }, { 320, 1650, 2500 }, { 320, 1250, 2400 } },     // i  ɨ  ɯ
          { { 400, 2080, 2700 }, { 420, 1550, 2500 }, { 450, 1150, 2400 } },     // e  ɘ  ɤ
          { { 600, 1850, 2550 }, { 580, 1450, 2450 }, { 640, 1190, 2390 } },     // ɛ  ɜ  ʌ
          { { 800, 1550, 2500 }, { 780, 1300, 2450 }, { 750, 1050, 2450 } } },   // a  ä  ɑ
        { { { 270, 1800, 2250 }, { 300, 1350, 2250 }, { 300,  800, 2250 } },     // y  ʉ  u
          { { 400, 1650, 2300 }, { 420, 1250, 2300 }, { 430,  850, 2400 } },     // ø  ɵ  o
          { { 580, 1550, 2350 }, { 580, 1200, 2350 }, { 580,  880, 2450 } },     // œ  ɞ  ɔ
          { { 780, 1400, 2400 }, { 760, 1150, 2400 }, { 720, 1000, 2450 } } } }; // ɶ  -  ɒ
    return g;
}

// The formants of a place on the chart. shiftSemis moves all of them (a smaller or larger throat), reso 0 (wide, soft) .. 1 (narrow, ringing).
inline Formants at (float x, float y, float round, float shiftSemis = 0.0f, float reso = 0.5f)
{
    x = juce::jlimit (0.0f, 1.0f, x); y = juce::jlimit (0.0f, 1.0f, y); round = juce::jlimit (0.0f, 1.0f, round);
    const float cx = x * 2.0f, cy = y * 3.0f;
    const int c0 = juce::jmin (1, (int) cx), r0 = juce::jmin (2, (int) cy);
    const float fx = cx - (float) c0, fy = cy - (float) r0;
    const auto& g = grid();
    Formants o {};
    for (int k = 0; k < 3; ++k)
    {
        float lg[2];
        for (int rd = 0; rd < 2; ++rd)
        {
            const float a = std::log2 (g[rd][r0][c0][k]), b = std::log2 (g[rd][r0][c0 + 1][k]);
            const float c = std::log2 (g[rd][r0 + 1][c0][k]), d = std::log2 (g[rd][r0 + 1][c0 + 1][k]);
            lg[rd] = (a + (b - a) * fx) * (1.0f - fy) + (c + (d - c) * fx) * fy;
        }
        o.f[k] = std::exp2 (lg[0] + (lg[1] - lg[0]) * round);
    }
    o.f[3] = 3350.0f - 150.0f * round; o.f[4] = 3850.0f;
    const float mul = std::exp2 (juce::jlimit (-24.0f, 24.0f, shiftSemis) / 12.0f);
    const float bwMul = std::exp2 (1.6f - 3.2f * juce::jlimit (0.0f, 1.0f, reso));   // 0: x3, 0.5: x1, 1: /3
    static const float bw0[kFormants] = { 70.0f, 95.0f, 130.0f, 220.0f, 280.0f };
    for (int k = 0; k < kFormants; ++k)
    {
        o.f[k] *= mul;
        o.bw[k] = (bw0[k] + 0.04f * o.f[k]) * bwMul;
    }
    return o;
}

// The parts of the mouth besides the tongue and the rounding of the lips (0.3.254). Everything 0: the plain vowel of the chart, unchanged.
// lip -1 nearly closed .. 1 wide open, jaw -1 clenched .. 1 dropped, tip 0 flat .. 1 the tip of the tongue curled up ("r"), palate -1 flat ..
// 1 high and arched, throat -1 squeezed (twang) .. 1 wide (a yawn), nasal 0 .. 1 the soft palate lowered (air through the nose).
struct Mouth
{
    float lip = 0.0f, jaw = 0.0f, tip = 0.0f, palate = 0.0f, throat = 0.0f, nasal = 0.0f;
    bool neutral() const { return lip == 0.0f && jaw == 0.0f && tip == 0.0f && palate == 0.0f && throat == 0.0f && nasal == 0.0f; }
};
inline void shape (Formants& o, const Mouth& m)
{
    if (m.neutral()) return;
    const float lip = juce::jlimit (-1.0f, 1.0f, m.lip), jaw = juce::jlimit (-1.0f, 1.0f, m.jaw), tip = juce::jlimit (0.0f, 1.0f, m.tip);
    const float pal = juce::jlimit (-1.0f, 1.0f, m.palate), thr = juce::jlimit (-1.0f, 1.0f, m.throat), nas = juce::jlimit (0.0f, 1.0f, m.nasal);
    // in octaves: an open mouth raises the first formant, a small front room the second and third, a wide throat lowers the first
    const float oct[kFormants] = { 0.40f * lip + 0.50f * jaw - 0.32f * thr, 0.20f * lip + 0.08f * jaw - 0.24f * pal + 0.18f * thr, 0.10f * lip - 0.17f * pal, -0.10f * pal - 0.12f * tip, -0.06f * pal };
    for (int k = 0; k < kFormants; ++k) o.f[k] *= std::exp2 (oct[k]);
    if (tip > 0.0f) o.f[2] *= std::pow (juce::jmin (1.0f, 1.18f * o.f[1] / o.f[2]), tip);   // the curled tip pulls the third formant down to the second: the "r"
    if (thr < 0.0f)   // the squeezed throat: the upper formants come together and ring
    {
        o.f[3] *= 1.0f + 0.10f * thr; o.f[4] *= 1.0f + 0.16f * thr;
        for (int k = 2; k < kFormants; ++k) o.bw[k] *= 1.0f + 0.5f * thr;
    }
    o.bw[0] *= 1.0f + 1.4f * nas; o.bw[1] *= 1.0f + 0.4f * nas;
    for (int k = 1; k < kFormants; ++k) o.f[k] = juce::jmax (o.f[k], o.f[k - 1] * 1.08f);
}
// the nose: two resonances of its own, each with a notch beside it that moves away as the soft palate comes down (0: they cancel out)
inline float nosePole (int k) { return k == 0 ? 270.0f : 1050.0f; }
inline float noseBw (int k) { return k == 0 ? 100.0f : 170.0f; }
inline float noseZero (int k, float nasal) { return nosePole (k) * (1.0f + (k == 0 ? 0.9f : 0.35f) * juce::jlimit (0.0f, 1.0f, nasal)); }

// A named vowel at its place on the chart (the dots the picture shows and a click snaps to). sym: the IPA symbol (UTF-8), word: an example.
struct Named { const char* sym; const char* word; float x, y, round; };
inline const std::vector<Named>& named()
{
    static const std::vector<Named> v = {
        { "i", "fleece", 0.0f, 0.0f, 0.0f },      { "y", "(french) tu", 0.0f, 0.0f, 1.0f },
        { "\xc9\xa8", "rose (us)", 0.5f, 0.0f, 0.0f },        { "\xca\x89", "goose (uk)", 0.5f, 0.0f, 1.0f },
        { "\xc9\xaf", "(japanese) u", 1.0f, 0.0f, 0.0f },     { "u", "goose", 1.0f, 0.0f, 1.0f },
        { "\xc9\xaa", "kit", 0.2f, 0.17f, 0.0f },             { "\xca\x8a", "foot", 0.8f, 0.17f, 1.0f },
        { "e", "face", 0.0f, 0.333f, 0.0f },      { "\xc3\xb8", "(french) peu", 0.0f, 0.333f, 1.0f },
        { "\xc9\x99", "about", 0.5f, 0.5f, 0.0f },
        { "\xc9\xa4", "(korean) eo", 1.0f, 0.333f, 0.0f },    { "o", "goat", 1.0f, 0.333f, 1.0f },
        { "\xc9\x9b", "dress", 0.0f, 0.667f, 0.0f },          { "\xc5\x93", "(french) peur", 0.0f, 0.667f, 1.0f },
        { "\xc9\x9c", "nurse", 0.5f, 0.667f, 0.0f },
        { "\xca\x8c", "strut", 1.0f, 0.667f, 0.0f },          { "\xc9\x94", "thought", 1.0f, 0.667f, 1.0f },
        { "\xc3\xa6", "trap", 0.0f, 0.85f, 0.0f },            { "\xc9\x90", "(german) oder", 0.5f, 0.85f, 0.0f },
        { "a", "(spanish) casa", 0.0f, 1.0f, 0.0f },          { "\xc3\xa4", "father", 0.5f, 1.0f, 0.0f },
        { "\xc9\x91", "palm", 1.0f, 1.0f, 0.0f },             { "\xc9\x92", "lot (uk)", 1.0f, 1.0f, 1.0f } };
    return v;
}

// The closest named vowel to a place and rounding (index into named())
inline int nearest (float x, float y, float round)
{
    int best = 0; float bd = 1.0e9f;
    const auto& v = named();
    for (int i = 0; i < (int) v.size(); ++i)
    {
        const float dx = v[(size_t) i].x - x, dy = v[(size_t) i].y - y, dr = (v[(size_t) i].round - round) * 0.35f;
        const float d = dx * dx + dy * dy + dr * dr;
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

// The chart is a trapezoid: the close row is full width, the open row starts at half of it (as the IPA draws it). u 0..1 along a row, y 0..1
// down: the place in a unit box (0..1 both ways); and back.
inline juce::Point<float> chartToBox (float x, float y) { const float left = 0.5f * y; return { left + (1.0f - left) * x, y }; }
inline juce::Point<float> boxToChart (float bx, float by)
{
    const float y = juce::jlimit (0.0f, 1.0f, by), left = 0.5f * y;
    return { juce::jlimit (0.0f, 1.0f, (bx - left) / juce::jmax (0.05f, 1.0f - left)), y };
}

// One Klatt resonator (unity gain at 0 Hz); coefficients for f, bw at the rate sr
struct Reso
{
    float a = 1.0f, b = 0.0f, c = 0.0f, y1 = 0.0f, y2 = 0.0f;
    void set (float f, float bw, double sr)
    {
        const double T = 1.0 / sr;
        const double cc = -std::exp (-juce::MathConstants<double>::twoPi * bw * T);
        const double bb = 2.0 * std::exp (-juce::MathConstants<double>::pi * bw * T) * std::cos (juce::MathConstants<double>::twoPi * juce::jmin ((double) f, 0.45 * sr) * T);
        b = (float) bb; c = (float) cc; a = (float) (1.0 - bb - cc);
    }
    float run (float x) { const float y = a * x + b * y1 + c * y2; y2 = y1; y1 = y; return y; }
};

// The glottal pulse (Rosenberg): the change of the air flow through the vocal folds over one cycle p 0..1, with the folds open for `open` of
// the cycle (0.3 pressed .. 0.8 lax). Also the flow itself (0..1), used to pulse the breath noise.
inline float glottal (double p, float open, float& flow)
{
    const float tp = open * 0.62f, tn = open * 0.38f;
    const float t = (float) p;
    if (t < tp) { flow = 0.5f * (1.0f - std::cos (juce::MathConstants<float>::pi * t / tp)); return 0.5f * juce::MathConstants<float>::pi / tp * std::sin (juce::MathConstants<float>::pi * t / tp) * tn; }
    if (t < tp + tn) { const float u = (t - tp) / tn; flow = std::cos (juce::MathConstants<float>::halfPi * u); return -juce::MathConstants<float>::halfPi * std::sin (juce::MathConstants<float>::halfPi * u); }
    flow = 0.0f; return 0.0f;
}
} // namespace vowel
} // namespace tk
