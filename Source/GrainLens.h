#pragma once
// 0.3.257: the wave card of the Granular page: the whole sound on top, a magnifier on the part around Position under it, and under that the grains, one bar each.
// Yellow = Position, pale = the part Spray reaches, the second colour of the theme = the grains. Only drawing and places: the picture (WaveDisplay) does the mouse and the sound.
#include "SynthScreens.h"
#include <vector>
#include <cmath>

namespace tk
{
struct GrainLens
{
    enum Part { PtNone = 0, PtStrip, PtClose, PtGripL, PtGripR, PtMinus, PtPlus };

    // what the grains are cut from
    struct Src { const float* l = nullptr; const float* r = nullptr; int n = 0; double rate = 44100.0; juce::String name; double secs() const { return (double) juce::jmax (1, n) / juce::jmax (1.0, rate); } };
    // one grain: the part of the sound it reads (0..1 of the source), how far it is, its place in the stereo picture
    struct Grain { float from = 0.0f, span = 0.0f, phase = 0.0f, pan = 0.0f, level = 1.0f; bool reverse = false; };
    struct Head { float at = 0.0f, level = 1.0f; };   // where a sounding note reads

    float z = 1.0f;            // the scale of the text (that of the settings beside it)
    int zoomStep = 0;          // the - and + buttons
    float follow = -1.0f;      // >= 0: the magnifier follows a note that travels (Scan)
    float heldA = 0.0f, heldB = -1.0f;   // the part shown while a drag is going on (it does not run away under the mouse)
    int drag = PtNone, hot = PtNone;

    static float window (int shape, float x)   // the fade of a grain, as the engine makes it
    {
        const float tri = 1.0f - std::abs (2.0f * x - 1.0f);
        switch (shape)
        {
            case 1: return tri;
            case 2: return juce::jmin (1.0f, x * 40.0f) * (1.0f - x) * (1.0f - x);
            case 3: return x * x * juce::jmin (1.0f, (1.0f - x) * 40.0f);
            case 4: return juce::jmin (1.0f, tri * 5.0f);
            default: return tri * tri * (3.0f - 2.0f * tri);
        }
    }

    // ---- places
    struct Geo
    {
        juce::Rectangle<float> card, head, strip, funnel, close, wave, lane, minus, plus;
        float ix = 0.0f, iw = 1.0f;   // the sound runs from ix over iw pixels, in all three pictures
    };
    Geo geo (juce::Rectangle<float> r) const
    {
        Geo q;
        q.card = r.reduced (0.6f);
        auto in = q.card.reduced (14.0f * z, 0.0f);
        q.head = in.removeFromTop (48.0f * z);
        in.removeFromBottom (13.0f * z);
        const float h = in.getHeight();
        const float laneH = h >= 200.0f * z ? juce::jlimit (38.0f * z, 72.0f * z, h * 0.15f) : 0.0f;
        q.strip = in.removeFromTop (juce::jlimit (36.0f * z, 130.0f * z, h * 0.25f));
        q.funnel = in.removeFromTop (36.0f * z);
        if (laneH > 0.0f) { q.lane = in.removeFromBottom (laneH); in.removeFromBottom (6.0f * z); }
        q.close = in;
        q.wave = in.withTrimmedTop (7.0f * z).withTrimmedBottom (28.0f * z);
        q.ix = q.close.getX() + 24.0f * z; q.iw = juce::jmax (10.0f, q.close.getWidth() - 38.0f * z);
        auto b = q.head.withSizeKeepingCentre (q.head.getWidth(), 28.0f * z);
        q.plus = b.removeFromRight (36.0f * z); b.removeFromRight (6.0f * z); q.minus = b.removeFromRight (36.0f * z);
        return q;
    }
    // the part of the sound under the magnifier: as wide as Spray and the grains need, then the - and + buttons
    static float minSpan (const Src& s) { return juce::jlimit (0.0005f, 0.5f, 400.0f / (float) juce::jmax (800, s.n)); }
    float spanOf (const Instrument& in, const Src& s, int step) const
    {
        const float grain = in.grSize * 0.001f / (float) s.secs();
        const float want = juce::jmax (juce::jmax (in.grSpray * 1.34f, grain * 5.0f), 0.02f) * std::exp2 (-0.5f * (float) step);
        return juce::jlimit (minSpan (s), 1.0f, want);
    }
    void range (const Instrument& in, const Src& s, float& a, float& b) const
    {
        if (heldB > heldA) { a = heldA; b = heldB; return; }
        const float span = spanOf (in, s, zoomStep), c = follow >= 0.0f ? follow : juce::jlimit (0.0f, 1.0f, in.grPos);
        a = juce::jlimit (0.0f, 1.0f - span, c - span * 0.5f); b = a + span;
    }
    void hold (const Instrument& in, const Src& s) { float a, b; range (in, s, a, b); heldA = a; heldB = b; }
    void release() { heldA = 0.0f; heldB = -1.0f; drag = PtNone; }
    void stepZoom (const Instrument& in, const Src& s, int by) { if (spanOf (in, s, zoomStep + by) != spanOf (in, s, zoomStep)) zoomStep += by; }
    float closeX (const Geo& q, float a, float b, float t) const { return q.ix + q.iw * (t - a) / juce::jmax (1.0e-6f, b - a); }
    float closeT (const Geo& q, float a, float b, float x) const { return a + (b - a) * (x - q.ix) / q.iw; }
    float stripT (const Geo& q, float x) const { return juce::jlimit (0.0f, 1.0f, (x - q.ix) / q.iw); }
    // the two grips of Spray (at least a little apart, so they can be taken when Spray is 0)
    float gripX (const Geo& q, const Instrument& in, float a, float b, bool right) const
    {
        const float px = closeX (q, a, b, in.grPos), w = juce::jmax (11.0f * z, in.grSpray * 0.5f / juce::jmax (1.0e-6f, b - a) * q.iw);
        return px + (right ? w : -w);
    }
    Part hit (juce::Rectangle<float> r, const Instrument& in, const Src& s, juce::Point<float> p) const
    {
        const auto q = geo (r);
        if (q.minus.contains (p)) return PtMinus;
        if (q.plus.contains (p)) return PtPlus;
        if (q.strip.contains (p)) return PtStrip;
        if (q.close.contains (p) || q.lane.contains (p))
        {
            float a, b; range (in, s, a, b);
            if (q.close.contains (p))
                for (int k = 1; k >= 0; --k)
                {
                    const float gx = gripX (q, in, a, b, k == 1);
                    if (gx >= q.ix - 2.0f && gx <= q.ix + q.iw + 2.0f && std::abs (p.x - gx) <= 8.0f * z) return k == 1 ? PtGripR : PtGripL;
                }
            return PtClose;
        }
        return PtNone;
    }
    static juce::String tip (int part)
    {
        switch (part)
        {
            case PtStrip: return "The whole sound. Click or drag: Position. The frame is the part under the magnifier. Wheel: zoom.";
            case PtClose: return "The part around Position. Drag: Position. Wheel: zoom. Double-click: Position and the zoom back to default. While notes sound, the pieces you hear are lit; every bar below is a grain (high = left, low = right).";
            case PtGripL: case PtGripR: return "Spray: how far around Position the grains may start. Drag. Double-click: default.";
            case PtMinus: return "Show more of the sound under the magnifier.";
            case PtPlus: return "Show less of the sound, larger.";
            default: return {};
        }
    }

    // ---- the sound as columns of pixels (kept until something changes)
    struct Peaks
    {
        const float* src = nullptr; int n = 0, w = 0; float a = -1.0f, b = -1.0f, sum = 0.0f, peak = 0.0f;
        std::vector<float> lo, hi;
        void make (const Src& s, int width, float from, float to)
        {
            float check = 0.0f;   // (an edited sample: the same memory, other numbers)
            for (int i = 0; i < 61; ++i) check += s.l[(int) ((juce::int64) (s.n - 1) * i / 60)] * (float) (1 + i % 7);
            if (src == s.l && n == s.n && w == width && a == from && b == to && sum == check) return;
            src = s.l; n = s.n; w = width; a = from; b = to; sum = check; peak = 0.0f;
            lo.assign ((size_t) juce::jmax (1, width), 0.0f); hi = lo;
            for (int x = 0; x < width; ++x)
            {
                const int i0 = juce::jlimit (0, s.n - 1, (int) ((double) s.n * (from + (to - from) * (double) x / width)));
                const int i1 = juce::jlimit (i0 + 1, s.n, (int) ((double) s.n * (from + (to - from) * (double) (x + 1) / width)) + 2), st = juce::jmax (1, (i1 - i0) / 300);
                float mn = 1.0e9f, mx = -1.0e9f;
                for (int i = i0; i < i1; i += st) { const float v = s.r != nullptr ? 0.5f * (s.l[i] + s.r[i]) : s.l[i]; mn = juce::jmin (mn, v); mx = juce::jmax (mx, v); }
                lo[(size_t) x] = mn; hi[(size_t) x] = mx; peak = juce::jmax (peak, std::abs (mn), std::abs (mx));
            }
        }
    };
    Peaks whole, part;

    // the cloud the settings make, while nothing sounds: grains inside the spray, spread over left and right
    static std::vector<Grain> example (const Instrument& in, const Src& s)
    {
        std::vector<Grain> v;
        const float grain = in.grSize * 0.001f / (float) s.secs();
        const int cnt = juce::jlimit (1, 24, juce::roundToInt (in.grDensity * in.grSize * 0.001f));
        juce::uint32 seed = 12345u;
        auto rnd = [&seed] { seed = seed * 1664525u + 1013904223u; return (float) (seed >> 8) / 16777216.0f; };
        for (int i = 0; i < cnt; ++i)
        {
            Grain g; g.span = juce::jmin (1.0f, grain);
            const float u = cnt > 1 ? ((float) i + 0.2f + 0.6f * rnd()) / (float) cnt : 0.5f;   // (evenly over the spray, so a few grains show how wide it is)
            g.from = in.grPos + (u - 0.5f) * in.grSpray;
            g.pan = (rnd() * 2.0f - 1.0f) * in.grSpread; g.phase = 1.0f;
            g.reverse = rnd() < in.grReverse;
            if (g.reverse) g.from -= 0.0f;
            v.push_back (g);
        }
        return v;
    }

    // ---- the picture
    static juce::Colour posColour()   // yellow, or white where the theme itself is yellow
    {
        const juce::Colour y (0xffffd45e);
        for (const auto c : { synfx::accent (0).b, synfx::modColour() })
        {
            const float d = std::abs (c.getHue() - y.getHue());
            if (c.getSaturation() > 0.25f && juce::jmin (d, 1.0f - d) < 0.05f) return juce::Colours::white;
        }
        return y;
    }
    static juce::Colour lift (juce::Colour c, float least)   // a colour of the theme, bright enough for the dark screen (first stronger, then paler)
    {
        if (c.getPerceivedBrightness() < least) c = c.withBrightness (1.0f);
        const float p = c.getPerceivedBrightness();
        return p < least ? c.interpolatedWith (juce::Colours::white, juce::jlimit (0.0f, 0.7f, (least - p) / juce::jmax (0.05f, 1.0f - p))) : c;
    }

    void drawSound (juce::Graphics& g, const Peaks& pk, juce::Rectangle<float> box, float ix, float from, float to, const Instrument& in, const std::vector<Grain>& grains, float lit, float norm, float minLine) const
    {
        const int w = pk.w;
        const auto acc = synfx::accent (0).b, well = synfx::well();
        const auto base = lift (acc, 0.42f).interpolatedWith (well, 0.22f), pale = lift (acc, 0.6f).interpolatedWith (juce::Colours::white, 0.42f), green = lift (synfx::modColour(), 0.68f);
        std::vector<float> light ((size_t) juce::jmax (1, w), 0.0f);
        for (const auto& gr : grains)
            for (int k = -1; k <= 1; ++k)   // (a grain runs on from the end to the start)
            {
                const float x0 = (gr.from + (float) k - from) / (to - from) * (float) w, x1 = x0 + juce::jmax (1.5f, gr.span / (to - from) * (float) w);
                for (int x = juce::jmax (0, (int) x0); x < juce::jmin (w, (int) std::ceil (x1)); ++x)
                {
                    float u = juce::jlimit (0.0f, 1.0f, ((float) x + 0.5f - x0) / (x1 - x0));
                    if (gr.reverse) u = 1.0f - u;
                    const float v = window (in.grShape, u) * (0.35f + 0.65f * gr.level) * lit;
                    light[(size_t) x] = 1.0f - (1.0f - light[(size_t) x]) * (1.0f - juce::jlimit (0.0f, 1.0f, v));
                }
            }
        constexpr int kSteps = 10;
        juce::RectangleList<float> col[2][kSteps + 1], glow[kSteps + 1];
        const float mid = box.getCentreY(), hh = box.getHeight() * 0.5f;
        const float sw = juce::jlimit (0.0f, 0.5f, in.grSpray * 0.5f);
        for (int x = 0; x < w; ++x)
        {
            const float t = from + (to - from) * ((float) x + 0.5f) / (float) w;
            float d = std::abs (t - in.grPos); d = juce::jmin (d, 1.0f - d);
            const int in1 = d <= sw ? 1 : 0, st = juce::jlimit (0, kSteps, juce::roundToInt (light[(size_t) x] * (float) kSteps));
            float y0 = mid - juce::jlimit (-1.0f, 1.0f, pk.hi[(size_t) x] * norm) * hh, y1 = mid - juce::jlimit (-1.0f, 1.0f, pk.lo[(size_t) x] * norm) * hh;
            if (y1 - y0 < minLine) { const float c = (y0 + y1) * 0.5f; y0 = c - minLine * 0.5f; y1 = c + minLine * 0.5f; }
            col[in1][st].addWithoutMerging ({ ix + (float) x, y0, 1.0f, y1 - y0 });
            if (st > 0) glow[st].addWithoutMerging ({ ix + (float) x, box.getY(), 1.0f, box.getHeight() });
        }
        for (int s = 1; s <= kSteps; ++s) if (! glow[s].isEmpty()) { g.setColour (green.withAlpha (0.10f * (float) s / (float) kSteps)); g.fillRectList (glow[s]); }
        for (int k = 0; k < 2; ++k)
            for (int s = 0; s <= kSteps; ++s)
                if (! col[k][s].isEmpty()) { g.setColour ((k == 1 ? pale : base).interpolatedWith (green, (float) s / (float) kSteps)); g.fillRectList (col[k][s]); }
    }

    void paint (juce::Graphics& g, juce::Rectangle<float> r, const Instrument& in, const Src& s, const std::vector<Grain>& sounding, const std::vector<Head>& heads)
    {
        const auto q = geo (r);
        const auto acc = synfx::accent (0).b, well = synfx::well(), yellow = posColour(), green = lift (synfx::modColour(), 0.68f), pale = lift (acc, 0.6f).interpolatedWith (juce::Colours::white, 0.42f);
        const auto white = juce::Colours::white;
        const bool moving = ! sounding.empty() || ! heads.empty();
        // the card, like the cards of the settings
        {
            const float rad = 20.0f * z;
            g.setGradientFill (juce::ColourGradient (synfx::body().brighter (0.04f), 0.0f, q.card.getY(), synfx::body().darker (0.025f), 0.0f, q.card.getBottom(), false));
            g.fillRoundedRectangle (q.card, rad);
            g.setColour (white.withAlpha (0.9f)); g.drawRoundedRectangle (q.card, rad, 1.2f);
        }
        paintHead (g, q, s, yellow, pale, green, moving, (int) sounding.size());
        for (const auto& b : { q.strip, q.close, q.lane }) if (! b.isEmpty()) { g.setColour (well); g.fillRoundedRectangle (b, 12.0f * z); g.setColour (white.withAlpha (0.06f)); g.drawRoundedRectangle (b.reduced (0.5f), 12.0f * z, 1.0f); }
        if (s.l == nullptr || s.n < 2 || q.close.getHeight() < 20.0f) return;

        const auto grains = moving ? sounding : example (in, s);
        const float lit = moving ? 1.0f : 0.55f;
        float a, b; range (in, s, a, b);
        const int w = juce::jmax (2, (int) q.iw);
        whole.make (s, w, 0.0f, 1.0f);
        part.make (s, w, a, b);
        const float wholeNorm = 0.96f / juce::jmax (0.02f, whole.peak), partNorm = 0.94f / juce::jmax (0.02f, juce::jmax (part.peak, whole.peak * 0.3f));
        const double secs = s.secs();

        // ---- the whole sound
        const auto sb = q.strip.reduced (0.0f, 8.0f * z);
        auto stripX = [&] (float t) { return q.ix + q.iw * t; };
        g.setColour (white.withAlpha (0.15f)); g.fillRect (q.ix, sb.getCentreY() - 0.5f, q.iw, 1.0f);
        drawSound (g, whole, sb, q.ix, 0.0f, 1.0f, in, grains, lit, wholeNorm, 1.0f);
        if (in.grScan != 0.0f || in.grRange < 0.999f)   // the part Scan travels through
        {
            g.setColour (acc.withAlpha (0.8f));
            const float x0 = stripX (in.grPos), x1 = x0 + q.iw * juce::jlimit (0.0f, 1.0f, in.grRange), end = q.ix + q.iw, y = q.strip.getBottom() - 6.0f * z;
            g.fillRoundedRectangle (x0, y, juce::jmax (2.0f, juce::jmin (x1, end) - x0), 3.0f * z, 1.5f * z);
            if (x1 > end) g.fillRoundedRectangle (q.ix, y, x1 - end, 3.0f * z, 1.5f * z);
        }
        for (const auto& hd : heads) { g.setColour (white.withAlpha (0.35f + 0.5f * hd.level)); g.fillRect (stripX (hd.at) - 0.75f, sb.getY(), 1.5f, sb.getHeight()); }
        g.setColour (yellow); g.fillRect (stripX (in.grPos) - 1.25f, q.strip.getY() + 2.0f, 2.5f, q.strip.getHeight() - 4.0f);
        // ---- the magnifier: its frame on the whole sound, and the funnel down to the close-up
        const auto frame = juce::Rectangle<float> (stripX (a), q.strip.getY(), juce::jmax (5.0f, (b - a) * q.iw), q.strip.getHeight()).reduced (0.0f, 1.0f);
        {
            juce::Path f;
            f.startNewSubPath (frame.getX(), q.strip.getBottom()); f.lineTo (frame.getRight(), q.strip.getBottom());
            f.lineTo (q.close.getRight() - 8.0f * z, q.close.getY()); f.lineTo (q.close.getX() + 8.0f * z, q.close.getY()); f.closeSubPath();
            const auto edge = synfx::light() ? synfx::ink() : white;
            g.setColour (edge.withAlpha (0.07f)); g.fillPath (f);
            g.setColour (edge.withAlpha (0.45f));
            g.drawLine (frame.getX(), q.strip.getBottom(), q.close.getX() + 8.0f * z, q.close.getY(), 1.2f);
            g.drawLine (frame.getRight(), q.strip.getBottom(), q.close.getRight() - 8.0f * z, q.close.getY(), 1.2f);
        }
        g.setColour (white.withAlpha (0.06f)); g.fillRoundedRectangle (frame, 6.0f * z);
        g.setColour (white); g.drawRoundedRectangle (frame, 6.0f * z, 2.0f);

        // ---- the close-up
        const auto wb = q.wave;
        auto X = [&] (float t) { return closeX (q, a, b, t); };
        {
            juce::Graphics::ScopedSaveState save (g);
            g.reduceClipRegion (juce::Rectangle<float> (q.ix, q.close.getY(), q.iw, q.close.getHeight()).toNearestInt());
            g.setColour (white.withAlpha (0.15f)); g.fillRect (q.ix, wb.getCentreY() - 0.5f, q.iw, 1.0f);
            const float sw = in.grSpray * 0.5f;
            g.setColour (white.withAlpha (0.06f));
            if (sw > 0.0f) for (int k = -1; k <= 1; ++k) g.fillRect (juce::Rectangle<float>::leftTopRightBottom (X (in.grPos - sw + (float) k), wb.getY(), X (in.grPos + sw + (float) k), wb.getBottom()));
            drawSound (g, part, wb, q.ix, a, b, in, grains, lit, partNorm, juce::jmax (1.2f, 2.0f * z));
            for (const auto& hd : heads)   // the notes that stand somewhere else than Position (Scan, an LFO, the position envelope)
            {
                if (std::abs (hd.at - in.grPos) < 0.0015f) continue;
                const float x = X (hd.at);
                g.setColour (white.withAlpha (0.3f + 0.6f * hd.level)); g.fillRect (x - 0.75f, wb.getY(), 1.5f, wb.getHeight());
                juce::Path t; t.addTriangle (x - 5.0f * z, wb.getY(), x + 5.0f * z, wb.getY(), x, wb.getY() + 8.0f * z); g.fillPath (t);
            }
            if (sw > 0.0f)
                for (int k = 0; k < 2; ++k)
                {
                    const float x = gripX (q, in, a, b, k == 1);
                    g.setColour (white.withAlpha (0.75f));
                    for (float y = wb.getY(); y < wb.getBottom(); y += 9.0f) g.fillRect (x - 0.75f, y, 1.5f, juce::jmin (5.0f, wb.getBottom() - y));
                }
        }
        paintRuler (g, q, a, b, secs);
        // Spray: its name and its grips
        {
            const float x0 = juce::jmax (q.ix, gripX (q, in, a, b, false)), x1 = juce::jmin (q.ix + q.iw, gripX (q, in, a, b, true)), px = X (in.grPos);
            const float tagW = 58.0f * z, tagH = 21.0f * z;
            if (juce::jmin (x1, px) - x0 > tagW + 34.0f * z && wb.getHeight() > 80.0f * z)
            {
                const juce::Rectangle<float> t (x0 + 14.0f * z, wb.getY() + 1.0f * z, tagW, tagH);
                g.setColour (pale); g.fillRoundedRectangle (t, tagH * 0.5f);
                g.setColour (well); g.setFont (uiFont (13.5f * z, true)); g.drawText ("Spray", t, juce::Justification::centred, false);
            }
        }
        // Position
        const float px = X (in.grPos);
        if (px >= q.ix - 1.0f && px <= q.ix + q.iw + 1.0f)
        {
            g.setColour (yellow); g.fillRect (px - 1.5f, q.close.getY() - 3.0f * z, 3.0f, wb.getBottom() - q.close.getY() + 3.0f * z);
            const float tw = 146.0f * z, th = 25.0f * z;
            const auto tag = juce::Rectangle<float> (juce::jlimit (q.close.getX(), q.close.getRight() - tw, px - tw * 0.5f), q.funnel.getCentreY() - th * 0.5f + 2.0f * z, tw, th);
            g.fillRoundedRectangle (tag, th * 0.5f);
            g.setColour (juce::Colour (0xff1c1500)); g.setFont (uiFont (14.5f * z, true));
            g.drawFittedText ("Position " + timeText (in.grPos * secs, secs < 1.0 ? 3 : 2), tag.toNearestInt(), juce::Justification::centred, 1, 0.8f);
        }
        for (int k = 0; k < 2; ++k)
        {
            const float x = gripX (q, in, a, b, k == 1);
            if (x < q.ix - 2.0f || x > q.ix + q.iw + 2.0f) continue;
            const bool on = hot == (k == 1 ? PtGripR : PtGripL) || drag == (k == 1 ? PtGripR : PtGripL);
            const float gw = (on ? 12.0f : 9.0f) * z, gh = juce::jmin ((on ? 44.0f : 38.0f) * z, wb.getHeight() * 0.6f);
            const juce::Rectangle<float> gr (x - gw * 0.5f, wb.getCentreY() - gh * 0.5f, gw, gh);
            g.setColour (well); g.fillRoundedRectangle (gr.expanded (2.0f), gw * 0.5f + 2.0f);
            g.setColour (on ? pale : white); g.fillRoundedRectangle (gr, gw * 0.5f);
        }

        // ---- the grains: one bar each, high = left, low = right
        if (q.lane.isEmpty()) return;
        g.setFont (uiFont (13.5f * z, true)); g.setColour (synfx::scrMuted());
        const float lx = q.close.getX() + 8.0f * z;
        g.drawText ("L", juce::Rectangle<float> (lx, q.lane.getY() + 2.0f * z, 14.0f * z, 18.0f * z), juce::Justification::centredLeft, false);
        g.drawText ("R", juce::Rectangle<float> (lx, q.lane.getBottom() - 20.0f * z, 14.0f * z, 18.0f * z), juce::Justification::centredLeft, false);
        g.setColour (white.withAlpha (0.10f)); for (float x = q.ix; x < q.ix + q.iw; x += 8.0f) g.fillRect (x, q.lane.getCentreY() - 0.5f, 3.0f, 1.0f);
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (juce::Rectangle<float> (q.ix, q.lane.getY(), q.iw, q.lane.getHeight()).toNearestInt());
        const float bh = juce::jlimit (6.0f, 16.0f * z, q.lane.getHeight() * 0.24f), reach = q.lane.getHeight() * 0.5f - bh * 0.5f - 4.0f * z;
        const float many = grains.size() > 12 ? juce::jmax (0.22f, std::sqrt (12.0f / (float) grains.size())) : 1.0f;   // (a thick cloud: the bars show through each other)
        for (const auto& gr : grains)
            for (int k = -1; k <= 1; ++k)
            {
                const float x0 = X (gr.from + (float) k), gw = juce::jmax (bh, gr.span / (b - a) * q.iw);
                if (x0 > q.ix + q.iw || x0 + gw < q.ix) continue;
                const float y = q.lane.getCentreY() + juce::jlimit (-1.0f, 1.0f, gr.pan) * reach - bh * 0.5f;
                const juce::Rectangle<float> bar (x0, y, gw, bh);
                g.setColour (green.withAlpha ((moving ? 0.26f : 0.16f) * many)); g.fillRoundedRectangle (bar, bh * 0.5f);
                g.setColour (green.withAlpha ((moving ? 0.95f : 0.75f) * many)); g.drawRoundedRectangle (bar.reduced (0.7f), bh * 0.5f, 1.4f);
                if (! moving) continue;
                const float done = juce::jmin (gw, juce::jmax (bh, gw * gr.phase));   // how far it has played
                g.setColour (green.withAlpha ((0.45f + 0.55f * gr.level) * many));
                g.fillRoundedRectangle (gr.reverse ? bar.getRight() - done : bar.getX(), y, done, bh, bh * 0.5f);
            }
    }

    static juce::String timeText (double t, int dec) { return juce::String (std::abs (t) < 0.5e-5 ? 0.0 : t, dec) + " s"; }

private:
    void paintHead (juce::Graphics& g, const Geo& q, const Src& s, juce::Colour yellow, juce::Colour pale, juce::Colour green, bool moving, int nGrains) const
    {
        auto row = q.head.withTrimmedLeft (3.0f * z);
        const float ih = 17.0f * z;
        synfx::icon (g, row.removeFromLeft (ih * 1.35f).withSizeKeepingCentre (ih * 1.35f, ih * 0.9f), synfx::iconFor ("wave"), synfx::accent (0).b, juce::jmax (1.3f, 1.8f * z));
        row.removeFromLeft (9.0f * z);
        auto word = [&] (const juce::String& t, juce::Font f, juce::Colour c, float gap)
        {
            g.setFont (f); g.setColour (c);
            const float w = juce::GlyphArrangement::getStringWidth (f, t) + 2.0f;
            g.drawText (t, row.removeFromLeft (w), juce::Justification::centredLeft, false);
            row.removeFromLeft (gap);
        };
        word ("WAVE", uiFont (16.0f * z, true).withExtraKerningFactor (0.04f), synfx::ink(), 18.0f * z);
        word (s.name, uiFont (16.0f * z, true), synfx::ink(), 8.0f * z);
        word (timeText (s.secs(), 1), uiFont (15.0f * z, false), synfx::muted(), 10.0f * z);
        // what the colours mean
        const juce::String lab[3] = { "Position", "Spray", moving ? juce::String (nGrains) + (nGrains == 1 ? " grain sounds" : " grains sound") : juce::String ("Grains") };
        const juce::Colour col[3] = { yellow, pale, green };
        const auto f = uiFont (14.5f * z, true);
        const float room[3] = { 92.0f * z, 76.0f * z, 150.0f * z }, all = room[0] + room[1] + room[2];
        float x = q.minus.getX() - 10.0f * z - all;
        if (x > row.getX())
            for (int k = 0; k < 3; ++k)
            {
                const float cy = q.head.getCentreY(), d = 11.0f * z;
                g.setColour (col[k]); g.fillEllipse (x, cy - d * 0.5f, d, d);
                if (synfx::light()) { g.setColour (synfx::ink().withAlpha (0.35f)); g.drawEllipse (x, cy - d * 0.5f, d, d, 1.0f); }
                g.setColour (synfx::ink()); g.setFont (f);
                g.drawText (lab[k], juce::Rectangle<float> (x + d + 6.0f * z, q.head.getY(), room[k] - d - 8.0f * z, q.head.getHeight()), juce::Justification::centredLeft, false);
                x += room[k];
            }
        for (int k = 0; k < 2; ++k)
        {
            const auto b = k == 0 ? q.minus : q.plus;
            const bool on = hot == (k == 0 ? PtMinus : PtPlus);
            g.setColour (synfx::pal().plate.withAlpha (on ? 1.0f : 0.6f)); g.fillRoundedRectangle (b, b.getHeight() * 0.5f);
            g.setColour (on ? synfx::accent (0).b : synfx::pal().soft); g.drawRoundedRectangle (b.reduced (0.6f), b.getHeight() * 0.5f, 1.2f);
            g.setColour (synfx::ink());
            const float l = 11.0f * z, t = 2.0f * z;
            g.fillRect (b.getCentreX() - l * 0.5f, b.getCentreY() - t * 0.5f, l, t);
            if (k == 1) g.fillRect (b.getCentreX() - t * 0.5f, b.getCentreY() - l * 0.5f, t, l);
        }
    }
    void paintRuler (juce::Graphics& g, const Geo& q, float a, float b, double secs) const
    {
        const double t0 = a * secs, t1 = b * secs, want = (t1 - t0) * 92.0 * z / q.iw;   // (a label at least this far from the next)
        double step = 1.0e-4;
        static const double mul[3] = { 2.0, 2.5, 2.0 };
        for (int k = 0; step < want && k < 40; ++k) step *= mul[k % 3];
        const int dec = step >= 0.9999 ? 0 : step >= 0.0999 ? 1 : step >= 0.00999 ? 2 : step >= 0.000999 ? 3 : 4;
        const float y = q.wave.getBottom() + 3.0f * z;
        g.setFont (uiFont (13.0f * z, false));
        for (double t = std::ceil (t0 / step - 1.0e-6) * step; t <= t1 + step * 1.0e-6; t += step)
        {
            const float x = closeX (q, a, b, (float) (t / secs));
            g.setColour (juce::Colours::white.withAlpha (0.4f)); g.fillRect (x - 0.6f, y, 1.2f, 5.0f * z);
            g.setColour (synfx::scrMuted());
            auto box = juce::Rectangle<float> (x - 40.0f * z, y + 5.0f * z, 80.0f * z, 17.0f * z);
            auto just = juce::Justification::centred;
            if (box.getX() < q.close.getX() + 6.0f * z) { box.setX (x); just = juce::Justification::centredLeft; }
            else if (box.getRight() > q.close.getRight() - 6.0f * z) { box.setX (x - box.getWidth()); just = juce::Justification::centredRight; }
            g.drawText (timeText (t, dec), box, just, false);
        }
    }
};
}
