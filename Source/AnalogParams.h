#pragma once
#include "Song.h"

namespace tk
{
// The controls of the analog engine (engine 4) by name: used to write the presets, to save the new fields with the song, and by the self-test (every key exists,
// every preset value lies inside its range). `ser` is the key in the song file for the fields that are new in 0.3.72 (null = an older field, saved elsewhere).
struct VaKey
{
    const char* key;
    float (*get) (const Instrument&);
    void (*set) (Instrument&, float);
    float lo, hi;
    const char* ser;
    bool isInt;
};

#define VA_F(k, member, lo, hi, ser) { k, [] (const Instrument& i) { return (float) i.member; }, [] (Instrument& i, float v) { i.member = (float) v; }, (float) (lo), (float) (hi), ser, false }
#define VA_I(k, member, lo, hi, ser) { k, [] (const Instrument& i) { return (float) i.member; }, [] (Instrument& i, float v) { i.member = (decltype (i.member)) std::lround (v); }, (float) (lo), (float) (hi), ser, true }

inline const std::vector<VaKey>& vaKeys()
{
    static const std::vector<VaKey> t {
        // oscillator 1
        VA_I ("wave", wave, 0, 4, nullptr), VA_F ("pw", pulseW, 0.05, 0.95, nullptr), VA_I ("oct", octave, -3, 3, nullptr), VA_I ("semi1", semi1, -24, 24, nullptr),
        VA_F ("fine1", fine1, -100, 100, nullptr), VA_F ("lvl1", lvl1, 0, 1, "va1"),
        // oscillator 2, sub, noise, mixer
        VA_I ("wave2", wave2, 0, 4, nullptr), VA_F ("semi2", semi2, -24, 24, nullptr), VA_F ("fine2", fine2, -100, 100, nullptr), VA_F ("mix2", mix2, 0, 1, nullptr),
        VA_F ("pw2", pulseW2, 0.05, 0.95, "pw2"), VA_I ("o2m", osc2Mode, 0, 2, nullptr), VA_F ("pe2", pitchEnv2, -48, 48, "pe2"),
        VA_F ("fm", fmAmount, 0, 1, nullptr), VA_F ("fmenv", fmEnv, -1, 1, nullptr),
        VA_F ("sub", subLevel, 0, 1, nullptr), VA_I ("subw", subWave, 0, 3, nullptr), VA_I ("subo", subOct, 1, 2, nullptr),
        VA_F ("noise", noiseLevel, 0, 1, nullptr), VA_I ("nc", noiseColor, 0, 3, nullptr),
        // unison
        VA_I ("uv", uniVoices, 1, 8, nullptr), VA_F ("ud", uniDetune, 0, 100, nullptr), VA_F ("us", uniSpread, 0, 1, nullptr), VA_I ("ust", uniStack, 0, 3, nullptr),
        // filter 1, its envelope, filter 2
        VA_I ("flt", vaFilt, 0, 6, "vf"), VA_F ("cut", cutoff, 20, 20000, nullptr), VA_F ("res", reso, 0, 1, nullptr), VA_F ("fenv", fltEnv, -1, 1, nullptr),
        VA_F ("fatk", fltAtk, 0, 4, "fat"), VA_F ("fdec", fltDecay, 0.005, 6, nullptr), VA_F ("fsus", fltSus, 0, 1, "fsu"), VA_F ("frel", fltRel, 0.005, 6, "fre"),
        VA_F ("fkey", fltKey, 0, 1.5, nullptr), VA_F ("fvel", fltVel, -1, 1, nullptr), VA_F ("fdrv", fltDrive, 0, 1, nullptr),
        VA_I ("f2", vaFilt2, 0, 3, "vf2"), VA_I ("f2m", vaFilt2Mode, 0, 1, "vf2m"), VA_F ("f2o", vaFilt2Off, -4, 4, "vf2o"), VA_F ("r2", vaReso2, 0, 1, "vr2"),
        // LFOs
        VA_I ("l1s", lfoShape, 0, 6, nullptr), VA_I ("l1t", lfoTarget, 0, 7, nullptr), VA_F ("l1r", lfoRate, 0.05, 30, nullptr), VA_F ("l1d", lfoDepth, 0, 1, nullptr),
        VA_F ("lfade", lfoFade, 0, 5, nullptr),
        VA_I ("l2s", lfo2Shape, 0, 6, nullptr), VA_I ("l2t", lfo2Target, 0, 9, nullptr), VA_F ("l2r", lfo2Rate, 0.01, 30, nullptr), VA_F ("l2d", lfo2Depth, 0, 1, nullptr),
        // pitch
        VA_F ("pe", pitchEnv, -48, 48, nullptr), VA_F ("pt", pitchTime, 0.005, 10, nullptr), VA_F ("glide", glide, 0, 1, nullptr),
        // analogue behaviour
        VA_F ("drift", vaDrift, 0, 1, "vdr"), VA_F ("tol", vaTol, 0, 1, "vtl"), VA_I ("free", vaFree, 0, 1, "vfr"), VA_F ("chorus", vaChorus, 0, 1, "vch"), VA_F ("rtune", detuneRand, 0, 100, nullptr),
        // output
        VA_F ("drive", drive, 0, 1, nullptr), VA_I ("drvm", driveMode, 0, 3, nullptr), VA_F ("avel", ampVel, 0, 1, nullptr), VA_F ("ekey", envKey, -1, 1, nullptr),
        VA_F ("width", width, 0, 2, nullptr), VA_F ("tilt", tilt, -1, 1, nullptr),
        // amplifier
        VA_F ("a", attack, 0, 4, nullptr), VA_F ("d", decay, 0.001, 6, nullptr), VA_F ("s", sustain, 0, 1, nullptr), VA_F ("r", release, 0.002, 6, nullptr), VA_F ("gain", gain, 0, 1.5, nullptr),
    };
    return t;
}
#undef VA_F
#undef VA_I

inline const VaKey* vaFindKey (const char* key)
{
    for (const auto& k : vaKeys()) if (std::strcmp (k.key, key) == 0) return &k;
    return nullptr;
}

// Sets one control by name; returns false when there is no such key. The value is kept inside the range of the control.
inline bool vaSet (Instrument& in, const char* key, float v)
{
    const auto* k = vaFindKey (key);
    if (k == nullptr) return false;
    k->set (in, juce::jlimit (k->lo, k->hi, v));
    return true;
}

// Brings every field that is saved by the analog engine back inside its range (a song file from a newer or damaged build)
inline void vaClamp (Instrument& in)
{
    for (const auto& k : vaKeys()) if (k.ser != nullptr) k.set (in, juce::jlimit (k.lo, k.hi, k.get (in)));
    in.engine = in.engine == 7 || in.engine == 8 ? in.engine : juce::jlimit (0, 4, in.engine);
}
}
