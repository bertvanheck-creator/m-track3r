#pragma once
#include "Song.h"

// The colour and number of a mixer channel (0.3.149): the track headers of the pattern editor and the strips of the mixer use the same ones.
namespace tk
{
inline juce::Colour trackHue (int channel0) { return juce::Colour::fromHSV (std::fmod (0.07f + 0.137f * (float) channel0, 1.0f), 0.55f, 0.9f, 1.0f); }

// 1-based number of the mixer strip a lane belongs to (note columns share the strip of their track)
inline int mixerNumberOf (const Song& s, int lane)
{
    const int ld = s.leaderOf (lane);
    int n = 0; for (int t = 0; t <= ld && t < s.numTracks; ++t) if (! s.tracks[t].joined) ++n;
    return n;
}
// 0.3.264: the track as every view names it: the number on its mixer strip and its name ("01 Kick"); with its standard name just "Track 01"
inline juce::String trackTitle (const Song& s, int lane)
{
    if (lane < 0 || lane >= kMaxTracks) return "?";
    const int ld = s.leaderOf (lane), n = mixerNumberOf (s, ld);
    const auto& nm = s.tracks[ld].name;
    const auto num = juce::String (n).paddedLeft ('0', 2);
    return nm.isEmpty() || nm == trackName (ld) ? "Track " + num : num + " " + nm;
}
// the strip the lane plays through (its own, or the one chosen with "play through mixer channel")
inline int mixerNumberOfRoute (const Song& s, int lane) { return mixerNumberOf (s, s.mixLane (lane)); }

// The coloured band / badge with the mixer number ("3", or "3 -> 1" with an arrow when the track plays through another channel)
inline void drawMixBand (juce::Graphics& g, juce::Rectangle<float> r, const Song& s, int lane, const juce::Font& font)
{
    const int own = mixerNumberOf (s, lane), route = mixerNumberOfRoute (s, lane);
    g.setColour (trackHue (route - 1).withAlpha (s.tracks[s.leaderOf (lane)].mute ? 0.45f : 0.9f));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (juce::Colours::black.withAlpha (0.78f));
    g.setFont (font);
    g.drawText (route != own ? juce::String (own) + juce::String (juce::CharPointer_UTF8 (" \xe2\x86\x92 ")) + juce::String (route) : juce::String (own), r.toNearestInt(), juce::Justification::centred);
}
}
