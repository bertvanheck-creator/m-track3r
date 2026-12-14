#pragma once
#include <array>
#include <cmath>

// The modulation system of the synth (0.3.125): sources (three free envelopes, five LFOs, an output follower, velocity, key, a random value per note,
// four macros), destinations (the sound controls that can be moved) and the matrix that joins them. One header for the engine and the page, so the two
// always agree on numbers and names. (The matrix works with the Classic, Wavetable, Granular, Additive and Layers engines; the Analog VA engine has its own.)
namespace tk::modsys
{
constexpr int kRows = 16;     // rows of the matrix
constexpr int kEnvs = 3;      // free envelopes (ADSR)
constexpr int kLfos = 3;      // free LFOs (LFO 3, 4 and 5; LFO 1 and 2 are the two that were always there)
constexpr int kMacros = 4;
constexpr int kCurve = 32;    // points of a drawn curve

enum Src { SrcNone = 0, SrcEnv1, SrcEnv2, SrcEnv3, SrcLfo1, SrcLfo2, SrcLfo3, SrcLfo4, SrcLfo5, SrcFollow, SrcVel, SrcKey, SrcRand,
           SrcMacro1, SrcMacro2, SrcMacro3, SrcMacro4, SrcWheel, SrcCount };   // SrcWheel (0.3.266): the modulation wheel (played live, or the Mod wheel lane of the track)
enum Dst { DstNone = 0, DstPitch, DstLevel, DstPan, DstCut1, DstReso1, DstCut2, DstReso2, DstDrive, DstWtPos, DstWtWarp, DstGrPos, DstGrSize, DstGrDens,
           DstAdBright, DstAdMorph, DstAdPeak, DstFm, DstPulse, DstOsc2, DstSub, DstNoise, DstLy1, DstLy2, DstLy3, DstLy4, DstLy5,
           DstWtMixB, DstWtPosB, DstCount };   // (0.3.127: the mix and the position of wavetable layer B, added at the end so every saved number keeps its meaning)
// 0.3.258: any setting that can be automated can be modulated too. Such a destination is the number of its key: kDstKey + the index of synKeys () (SynthParams.h) or
// kDstVa + the index of vaKeys () (AnalogParams.h). The engine moves the setting itself around its value (every few samples): amount 1.0 = half of its range.
constexpr int kDstKey = 1000, kDstVa = 2000, kDstKeyEnd = 3000;
inline bool isKeyDst (int d) { return d >= kDstKey && d < kDstKeyEnd; }
inline bool validDst (int d) { return (d >= 0 && d < DstCount) || isKeyDst (d); }
enum LfoShape { ShSine = 0, ShTri, ShSawUp, ShSawDown, ShSquare, ShHold, ShSmooth, ShDrawn, kShapes };

inline const char* srcName (int i)
{
    static const char* n[SrcCount] = { "None", "Env 1", "Env 2", "Env 3", "LFO 1", "LFO 2", "LFO 3", "LFO 4", "LFO 5", "Follower", "Velocity", "Key", "Random",
                                       "Macro 1", "Macro 2", "Macro 3", "Macro 4", "Mod wheel" };
    return n[i < 0 ? 0 : i >= SrcCount ? SrcCount - 1 : i];
}
inline const char* dstName (int i)
{
    static const char* n[DstCount] = { "None", "Pitch", "Level", "Pan", "Filter 1 cutoff", "Filter 1 reso", "Filter 2 cutoff", "Filter 2 reso", "Drive",
                                       "WT position", "WT warp", "Grain position", "Grain size", "Grain density", "Add brightness", "Add / vowel morph", "Add peak",
                                       "FM amount", "Pulse width", "Osc 2 level", "Sub level", "Noise level",
                                       "WT layer level", "Grain layer level", "Add layer level", "Osc layer level", "Smp layer level", "WT table mix (A to B)", "WT position B" };
    return n[i < 0 ? 0 : i >= DstCount ? DstCount - 1 : i];
}
// what amount 1.0 does to the destination (shown in the tooltip of the amount)
inline const char* dstScaleText (int i)
{
    static const char* n[DstCount] = { "", "12 semitones", "plus or minus 100 % of the level", "the whole pan range", "4 octaves", "half of the resonance range", "4 octaves", "half of the resonance range",
                                       "half of the drive range", "half of the table", "the whole warp range", "half of the sample", "x2.8 longer or shorter", "x4 more or fewer grains",
                                       "half of the brightness range", "half of the morph range", "half of the spectrum", "half of the FM range", "40 % of the width",
                                       "half of the mix", "half of the level", "half of the level", "100 % of the layer level", "100 % of the layer level", "100 % of the layer level",
                                       "100 % of the layer level", "100 % of the layer level", "the whole mix: 1.0 goes from only table A to only table B", "half of the table" };
    return n[i < 0 ? 0 : i >= DstCount ? DstCount - 1 : i];
}

inline const char* lfoShapeName (int i)
{
    static const char* n[kShapes] = { "Sine", "Triangle", "Saw up", "Saw down", "Square", "Random", "Smooth rnd", "Drawn" };
    return n[i < 0 ? 0 : i >= kShapes ? kShapes - 1 : i];
}
// the tempo sync of the free LFOs: 0 = the rate in Hz, 1..8 = one cycle per this many beats
inline double syncBeats (int s)
{
    static const double b[9] = { 0.0, 0.125, 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0 };
    return b[s < 0 ? 0 : s > 8 ? 8 : s];
}
inline const char* syncName (int i)
{
    static const char* n[9] = { "Hz", "1/32", "1/16", "1/8", "1/4", "1/2", "1 bar", "2 bars", "4 bars" };
    return n[i < 0 ? 0 : i > 8 ? 8 : i];
}

// the value of an LFO (-1..1) at phase ph (0..1). prev / hold: the last two random values (Random steps to `hold`, Smooth random glides from `prev` to it).
// A drawn curve has kCurve points, the first at phase 0 and the last at phase 1.
inline float lfoValue (int shape, double ph, const float* curve, float prev, float hold)
{
    switch (shape)
    {
        case ShSine:    return (float) std::sin (6.283185307179586 * ph);
        case ShTri:     return (float) (1.0 - 4.0 * std::abs (ph - 0.5));
        case ShSawUp:   return (float) (2.0 * ph - 1.0);
        case ShSawDown: return (float) (1.0 - 2.0 * ph);
        case ShSquare:  return ph < 0.5 ? 1.0f : -1.0f;
        case ShHold:    return hold;
        case ShSmooth:  { const float t = (float) ph; return prev + (hold - prev) * (t * t * (3.0f - 2.0f * t)); }
        default:
        {
            const double x = ph * (double) (kCurve - 1);
            int i = (int) x;
            if (i < 0) i = 0;
            if (i >= kCurve - 1) return curve[kCurve - 1];
            const float f = (float) (x - (double) i);
            return curve[i] + (curve[i + 1] - curve[i]) * f;
        }
    }
}

// a curve that starts as a triangle (the same as the Triangle shape), so choosing "Drawn" starts from something that sounds like an LFO
inline std::array<float, kCurve> defaultCurve()
{
    std::array<float, kCurve> c {};
    for (int i = 0; i < kCurve; ++i) c[(size_t) i] = lfoValue (ShTri, (double) i / (double) (kCurve - 1), nullptr, 0.0f, 0.0f);
    return c;
}
inline std::array<std::array<float, kCurve>, kLfos> defaultCurves() { const auto c = defaultCurve(); return { c, c, c }; }
}
