#pragma once
// Fatten (0.3.118): one call that makes a synth instrument fuller and wider, whatever its engine. It only ever RAISES a control to a target
// (never lowers one the user already set higher; the output gain is raised once to make up for the level the extra layers share), so pressing
// it twice does the same as pressing it once, and it never touches the sound
// source (waveform, table, sample, spectrum), the filter, the envelopes or the pitch.
//   amount 1.0 = the full recipe, 0.5 = about half of it (new instruments get a milder one).
//   Classic:    4 unison voices, detuned and spread, a sub oscillator
//   Wavetable:  the same, plus a different table position per voice and a random start phase
//   Granular:   3 layers per grain, detuned and spread
//   Additive:   Fat and Width up
//   Analog VA:  3 unison voices, a sub oscillator, ensemble chorus, a little drift and tolerance
//   Classic / Wavetable / Granular / Additive also get the ensemble chorus, Body (low shelf) and Warmth (gentle saturation) of the Fatten stage.
#include "Song.h"
#include "AnalogPresets.h"
#include <array>

namespace tk
{
// Returns true when anything changed.
inline bool fattenInstrument (Instrument& in, float amount = 1.0f)
{
    if (in.type != Instrument::Synth || in.engine == 8) return false;   // (a drum kit has nothing to make fatter)
    if (in.type == Instrument::Synth && in.engine == 5)   // layers: the recipe of the model of every layer that is on, applied to the sound of that layer
    {
        bool any = false;
        for (int k = 0; k < Instrument::kLayers; ++k)
        {
            if (in.lyMode[k] == 0 || in.lySnd[(size_t) k] == nullptr) continue;
            auto c = std::make_shared<Instrument> (*in.lySnd[(size_t) k]);
            if (fattenInstrument (*c, amount)) { in.lySnd[(size_t) k] = c; any = true; }
        }
        return any;
    }
    auto snap = [&in] { return std::array<float, 17> { (float) in.uniVoices, in.uniDetune, in.uniSpread, in.subLevel, in.wtSpread, in.wtPhaseRand, (float) in.grLayers, in.grDetune,
                                                        in.grSpread, in.adFat, in.adWidth, in.vaChorus, in.vaTol, in.vaDrift, in.fatBody, in.fatWarm, in.width }; };
    const auto before = snap();
    const float a = juce::jlimit (0.0f, 1.0f, amount);
    auto up = [a] (float& x, float target, float lo, float hi) { x = juce::jlimit (lo, hi, juce::jmax (x, target * a)); };
    auto upN = [a] (int& x, int target, int lo, int hi) { x = juce::jlimit (lo, hi, juce::jmax (x, 1 + (int) std::lround ((double) (target - 1) * (double) a))); };

    switch (in.engine == 7 ? 7 : juce::jlimit (0, 4, in.engine))
    {
        case 0:   // classic
            upN (in.uniVoices, 4, 1, 16); up (in.uniDetune, 12.0f, 0.0f, 100.0f); up (in.uniSpread, 0.7f, 0.0f, 1.0f);
            up (in.subLevel, 0.25f, 0.0f, 1.0f);
            break;
        case 1:   // wavetable
            upN (in.uniVoices, 4, 1, 16); up (in.uniDetune, 10.0f, 0.0f, 100.0f); up (in.uniSpread, 0.8f, 0.0f, 1.0f);
            up (in.wtSpread, 0.35f, 0.0f, 1.0f); up (in.wtPhaseRand, 0.6f, 0.0f, 1.0f); up (in.subLevel, 0.2f, 0.0f, 1.0f);
            break;
        case 2:   // granular
            upN (in.grLayers, 3, 1, 4); up (in.grDetune, 14.0f, 0.0f, 100.0f); up (in.grSpread, 0.8f, 0.0f, 1.0f);
            break;
        case 3:   // additive
            up (in.adFat, 0.6f, 0.0f, 1.0f); up (in.adWidth, 0.85f, 0.0f, 1.0f);
            break;
        case 7:   // vowel: a choir needs breath; the chorus and the body below do the rest
            up (in.vwBreath, 0.25f, 0.0f, 1.0f);
            break;
        default:  // analog
            upN (in.uniVoices, 3, 1, 8); up (in.uniDetune, 10.0f, 0.0f, 100.0f); up (in.uniSpread, 0.6f, 0.0f, 1.0f);
            up (in.subLevel, 0.2f, 0.0f, 1.0f); up (in.vaChorus, 0.35f, 0.0f, 1.0f); up (in.vaTol, 0.3f, 0.0f, 1.0f); up (in.vaDrift, 0.2f, 0.0f, 1.0f);
            break;
    }
    if (in.engine != 4)
    {
        up (in.vaChorus, 0.35f, 0.0f, 1.0f); up (in.fatBody, 0.35f, 0.0f, 1.0f); up (in.fatWarm, 0.25f, 0.0f, 1.0f);
        up (in.width, 1.2f, 0.0f, 2.0f);
    }
    const bool changed = snap() != before;
    // the voices are a little quieter after this (the sub oscillator shares the level, the chorus and the saturation take a little): +1.9 dB brings it back,
    // and only when something changed, so a second press does nothing
    // (granular and additive do not lose level: their extra layers add to it)
    if (changed && (in.engine < 2 || in.engine >= 4)) in.gain = juce::jmin (1.5f, in.gain * (1.0f + 0.22f * a));
    return changed;
}

// Every synth instrument of the song; returns how many changed.
inline int fattenAllSynths (Song& song, float amount = 1.0f)
{
    int n = 0;
    for (auto& in : song.instruments) if (fattenInstrument (in, amount)) ++n;
    return n;
}
}
