#pragma once
#include "Song.h"

namespace tk
{
// Imports replace the contents of `song` (the caller holds song.lock). On failure the song is left untouched.
// Renoise .xrns: patterns, order, tempo, instruments with their C-4 sample (loops, base note, transpose).
// MadTracker .mt2: patterns, order, tempo, track names/volumes, instruments/samples (incl. drum tracks).
bool importRenoise (const juce::File& file, Song& song, juce::String& err);
bool importMadTracker (const juce::File& file, Song& song, juce::String& err);
} // namespace tk
