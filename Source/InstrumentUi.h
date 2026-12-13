#pragma once
#include "Look.h"
#include "Song.h"
#include <vector>

// Small helpers shared by the instrument list (Panels.h) and the plug-in list (PluginOverview.h).
namespace tk
{
static inline juce::String dec2 (int v) { return juce::String (v).paddedLeft ('0', 2); }
static inline juce::String idxText (int v) { return Config::get().hex ? juce::String::toHexString (v).toUpperCase().paddedLeft ('0', 2) : dec2 (v); }

//==============================================================================
// Small symbols for the kinds of instrument: sine wave = built-in synth, waveform bars = sample, plug = VST plug-in.
inline void drawInstrumentIcon (juce::Graphics& g, int type, juce::Rectangle<float> r, juce::Colour c)
{
    g.setColour (c);
    if (type == Instrument::Sampler)
    {
        static const float h[] = { 0.30f, 0.65f, 1.0f, 0.55f, 0.85f, 0.40f, 0.70f };
        const float bw = r.getWidth() / 7.0f;
        for (int i = 0; i < 7; ++i)
        {
            const float bh = r.getHeight() * h[i];
            tk::sqFill (g, r.getX() + bw * (float) i + 0.5f, r.getCentreY() - bh * 0.5f, juce::jmax (1.2f, bw - 1.2f), bh, 0.8f);
        }
    }
    else if (type == Instrument::Hardware)   // a 5-pin DIN socket: a ring with five dots
    {
        const auto c0 = r.getCentre(); const float rad = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;
        g.drawEllipse (c0.x - rad, c0.y - rad, rad * 2.0f, rad * 2.0f, 1.4f);
        for (int k = 0; k < 5; ++k)
        {
            const float a = juce::MathConstants<float>::pi * (1.0f + 0.25f * (float) k);
            g.fillEllipse (c0.x + std::cos (a) * rad * 0.58f - 1.0f, c0.y + std::sin (a) * rad * 0.58f - 1.0f, 2.0f, 2.0f);
        }
    }
    else if (type == Instrument::Plugin)
    {
        const float w = r.getWidth(), x = r.getX(), y = r.getY(), hh = r.getHeight();
        g.fillRect (x + w * 0.28f, y, w * 0.12f, hh * 0.32f);          // two prongs
        g.fillRect (x + w * 0.60f, y, w * 0.12f, hh * 0.32f);
        tk::sqFill (g, x + w * 0.14f, y + hh * 0.30f, w * 0.72f, hh * 0.38f, 2.0f); // body
        g.fillRect (x + w * 0.44f, y + hh * 0.66f, w * 0.12f, hh * 0.34f); // cable
    }
    else
    {
        juce::Path p;
        const float cy = r.getCentreY(), amp = r.getHeight() * 0.38f;
        p.startNewSubPath (r.getX(), cy);
        for (int i = 1; i <= 24; ++i)
        {
            const float t = (float) i / 24.0f;
            p.lineTo (r.getX() + r.getWidth() * t, cy - std::sin (t * juce::MathConstants<float>::twoPi) * amp);
        }
        g.strokePath (p, juce::PathStrokeType (1.6f));
    }
}

//==============================================================================
// Per instrument: the tracks whose notes play it (only patterns that are in the song, plus the "Freeze" instrument of a frozen track).
// Empty = not used. Returns false when the song is busy (the caller keeps what it had and tries again later).
inline bool computeInstrumentUse (Song& song, std::vector<std::vector<int>>& out)
{
    const juce::ScopedTryLock tl (song.lock);
    if (! tl.isLocked()) return false;
    const int n = (int) song.instruments.size();
    out.assign ((size_t) n, {});
    std::vector<char> seen ((size_t) n * (size_t) kMaxTracks, 0), patDone (song.patterns.size(), 0);
    for (int pi : song.order)
    {
        if (pi < 0 || pi >= (int) song.patterns.size() || patDone[(size_t) pi]) continue;
        patDone[(size_t) pi] = 1;
        const auto& p = song.patterns[(size_t) pi];
        for (int t = 0; t < song.numTracks; ++t)
        {
            const int lead = song.leaderOf (t), own = song.tracks[lead].inst;
            for (int r = 0; r < p.numRows; ++r)
            {
                const auto& c = p.at (r, t);
                if (c.note < 0) continue;
                const int i = c.inst >= 0 ? c.inst : own;
                if (i >= 0 && i < n) seen[(size_t) i * (size_t) kMaxTracks + (size_t) lead] = 1;
            }
        }
    }
    for (int t = 0; t < song.numTracks; ++t)
    {
        const int fi = song.tracks[t].freezeInst;
        if (fi >= 0 && fi < n) seen[(size_t) fi * (size_t) kMaxTracks + (size_t) song.leaderOf (t)] = 1;
    }
    for (int i = 0; i < n; ++i)
        for (int t = 0; t < kMaxTracks; ++t)
            if (seen[(size_t) i * (size_t) kMaxTracks + (size_t) t]) out[(size_t) i].push_back (t);
    return true;
}
} // namespace tk
