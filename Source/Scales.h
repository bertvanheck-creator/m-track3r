#pragma once
#include "Song.h"
#include <array>
#include <cmath>
#include <random>

namespace tk
{
// Scales as semitone offsets from the root (the "unusual" ones follow the scale table the user supplied).
struct ScaleDef { const char* name; std::vector<int> notes; };

inline const std::vector<ScaleDef>& melodyScales()
{
    static const std::vector<ScaleDef> s = {
        { "Major (Ionian)", { 0, 2, 4, 5, 7, 9, 11 } },
        { "Natural Minor (Aeolian)", { 0, 2, 3, 5, 7, 8, 10 } },
        { "Dorian", { 0, 2, 3, 5, 7, 9, 10 } },
        { "Phrygian", { 0, 1, 3, 5, 7, 8, 10 } },
        { "Lydian", { 0, 2, 4, 6, 7, 9, 11 } },
        { "Mixolydian", { 0, 2, 4, 5, 7, 9, 10 } },
        { "Locrian", { 0, 1, 3, 5, 6, 8, 10 } },
        { "Minor Pentatonic", { 0, 3, 5, 7, 10 } },
        { "Blues", { 0, 3, 5, 6, 7, 10 } },
        { "Whole Tone", { 0, 2, 4, 6, 8, 10 } },
        { "Phrygian Dominant", { 0, 1, 4, 5, 7, 8, 10 } },
        { "Major Pentatonic (Asia)", { 0, 2, 4, 7, 9 } },
        { "New Pentatonic", { 0, 2, 4, 6, 9 } },
        { "Pentatonic (Japan)", { 0, 1, 5, 7, 8 } },
        { "Pentatonic (Balinese)", { 0, 1, 5, 6, 8 } },
        { "Pentatonic (Pelog)", { 0, 1, 3, 7, 10 } },
        { "Hemitonic Pentatonic 3", { 0, 2, 3, 7, 11 } },
        { "Pentatonic variation", { 0, 4, 7, 9, 10 } },
        { "Harmonic Minor", { 0, 2, 3, 5, 7, 8, 11 } },
        { "Harmonic Minor Dom 7th", { 0, 3, 7, 11 } },
        { "Melodic Minor", { 0, 2, 3, 5, 7, 9, 11 } },
        { "Melodic Minor Dom 7th", { 0, 3, 5, 9 } },
        { "Esoteric 6th", { 2, 5, 9, 11 } },
        { "Augmented", { 0, 3, 4, 7, 8, 11 } },
        { "Diminished", { 0, 2, 3, 5, 6, 8, 9, 11 } },
        { "Enigmatic", { 0, 1, 4, 6, 8, 10, 11 } },
        { "Gypsy (Byzantine)", { 0, 1, 4, 5, 7, 8, 11 } },
        { "Arabian (Major Locrian)", { 0, 2, 4, 5, 6, 8, 10 } },
        { "Persian", { 0, 1, 4, 5, 7, 10, 11 } },
        { "Spanish (8 tone)", { 0, 1, 3, 4, 5, 6, 8, 10 } },
        { "Hungarian Gypsy", { 0, 2, 3, 6, 7, 8, 10 } },
        { "Native American", { 0, 2, 4, 6, 9, 11 } },
        { "Major Bebop", { 0, 2, 4, 5, 7, 8, 9, 11 } },
        { "Chromatic", { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } },
    };
    return s;
}

// Chord progressions as scale degrees (one chord per bar, repeating every four bars).
struct ProgDef { const char* name; std::array<int, 4> deg; };
inline const std::vector<ProgDef>& melodyProgressions()
{
    static const std::vector<ProgDef> s = {
        { "I - V - vi - IV  (pop)", { 0, 4, 5, 3 } },
        { "vi - IV - I - V  (emotional)", { 5, 3, 0, 4 } },
        { "I - vi - IV - V  (50s)", { 0, 5, 3, 4 } },
        { "i - VI - III - VII  (minor epic)", { 0, 5, 2, 6 } },
        { "i - VII - VI - V  (andalusian)", { 0, 6, 5, 4 } },
        { "i - iv - v - i  (dark)", { 0, 3, 4, 0 } },
        { "I - IV - V - I  (classic)", { 0, 3, 4, 0 } },
        { "I - IV - vi - V  (hopeful)", { 0, 3, 5, 4 } },
    };
    return s;
}
}
