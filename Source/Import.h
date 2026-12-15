#pragma once
#include "Song.h"

namespace tk
{
// Imports replace the contents of `song` (the caller holds song.lock). On failure the song is left untouched.
// Renoise .xrns: patterns, order, tempo, instruments with their C-4 sample (loops, base note, transpose).
// MadTracker .mt2: patterns, order, tempo, track names/volumes, instruments/samples (incl. drum tracks).
bool importRenoise (const juce::File& file, Song& song, juce::String& err);
bool importMadTracker (const juce::File& file, Song& song, juce::String& err);

// What an import could not carry over, counted per kind, with the place where it was first met (0.3.267).
struct ImportReport
{
    struct Item { juce::String what, where; int count = 0; };
    juce::String kind;                        // "ProTracker module"
    std::vector<Item> items;
    void miss (const juce::String& what, const juce::String& where)
    {
        for (auto& i : items) if (i.what == what) { ++i.count; return; }
        items.push_back ({ what, where, 1 });
    }
    juce::StringArray lines() const
    {
        juce::StringArray l;
        for (const auto& i : items) l.add (i.what + (i.count > 1 ? ": " + juce::String (i.count) + " times" + (i.where.isNotEmpty() ? ", first in " + i.where : juce::String()) : i.where.isNotEmpty() ? ": " + i.where : juce::String()));
        return l;
    }
};

// Classic modules (0.3.267): ProTracker .mod, FastTracker 2 .xm, Impulse Tracker .it. What a file is, is read from its contents.
bool importModule (const juce::File& file, Song& song, juce::String& err, ImportReport* report = nullptr);
bool importModule (const void* data, size_t size, const juce::String& name, Song& song, juce::String& err, ImportReport* report = nullptr);
bool isModuleFile (const juce::File& file);   // by its name: .mod, .xm, .it, or mod.something as on the Amiga
} // namespace tk
