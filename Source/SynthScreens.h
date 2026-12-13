// The screens on top of the synth page (0.3.163), in the manner of the effect panels: the oscillators or whatever the engine makes its sound from, the filter,
// the amplifier envelope, what moves (the LFOs, the pitch envelope) and the sound itself. While notes sound they move with them. This file holds their places
// and their drawing; WaveDisplay (SampleView.h) owns them and handles the mouse.
#pragma once
#include "AnalogUi.h"
#include "Engine.h"
#include "VowelModel.h"
#include <complex>

namespace tk
{
namespace synscr
{
struct Tiles { juce::Rectangle<float> src, flt, amp, mod, out; };   // empty: not shown at this size

// two rows of panels when there is room, else one row with as many as fit
inline Tiles tilesFor (float w, float h)
{
    constexpr float gap = 6.0f;
    Tiles t;
    juce::Rectangle<float> r (0.0f, 0.0f, w, h);
    if (h >= 170.0f && w >= 640.0f)
    {
        auto top = r.removeFromTop (std::round ((h - gap) * 0.57f));
        r.removeFromTop (gap);
        t.src = top.removeFromLeft (std::round ((w - gap) * 0.54f)); top.removeFromLeft (gap); t.flt = top;
        t.amp = r.removeFromLeft (std::round ((w - 2.0f * gap) * 0.42f)); r.removeFromLeft (gap);
        t.mod = r.removeFromLeft (std::round ((w - 2.0f * gap) * 0.31f)); r.removeFromLeft (gap);
        t.out = r;
        return t;
    }
    const int n = w >= 760.0f ? 4 : w >= 480.0f ? 3 : 2;
    const float share[4] = { 0.34f, n == 2 ? 0.0f : 0.23f, 0.25f, n == 4 ? 0.18f : 0.0f };
    const float total = share[0] + share[1] + share[2] + share[3], free = w - gap * (float) (n - 1);
    auto take = [&] (float s) { auto c = r.removeFromLeft (std::round (free * s / total)); r.removeFromLeft (gap); return c; };
    t.src = take (share[0]);
    if (n >= 3) t.flt = take (share[1]);
    t.amp = take (share[2]);
    if (n == 4) t.mod = take (share[3]);
    return t;
}
// 0.3.242 (Orbit Desk): while set, a panel has no card, no title and no dark field of its own: the picture is drawn straight onto the round screen behind it
inline bool& bare() { static bool b = false; return b; }
struct BareScope { bool old; explicit BareScope (bool b) : old (bare()) { bare() = b; } ~BareScope() { bare() = old; } };
// the picture inside a panel (under its title)
inline juce::Rectangle<float> screenOf (juce::Rectangle<float> tile)
{
    if (tile.isEmpty()) return {};
    if (bare()) return tile;
    return tile.reduced (5.0f).withTrimmedTop (tile.getHeight() > 76.0f ? 17.0f : 14.0f);
}
// a panel: title in the colours of what it does, a line about the settings, LIVE / PREVIEW at the right, the picture's dark field
inline void frame (juce::Graphics& g, juce::Rectangle<float> tile, const juce::String& name, int hue, const juce::String& summary, const juce::String& tag, bool lit, bool pop = false)
{
    if (tile.isEmpty() || bare()) return;
    synfx::card (g, tile, 9.0f);
    const float th = tile.getHeight() > 76.0f ? 18.0f : 15.0f;
    auto head = juce::Rectangle<float> (tile.getX() + 9.0f, tile.getY() + 3.0f, tile.getWidth() - 18.0f, th);
    if (pop)   // the picture opens in a larger window: two arrows pointing apart at the right of its title
    {
        const auto r = head.removeFromRight (13.0f).withSizeKeepingCentre (10.0f, 10.0f);
        juce::Path a;
        a.startNewSubPath (r.getX(), r.getBottom()); a.lineTo (r.getRight(), r.getY());
        a.startNewSubPath (r.getRight() - 4.5f, r.getY()); a.lineTo (r.getRight(), r.getY()); a.lineTo (r.getRight(), r.getY() + 4.5f);
        a.startNewSubPath (r.getX(), r.getBottom() - 4.5f); a.lineTo (r.getX(), r.getBottom()); a.lineTo (r.getX() + 4.5f, r.getBottom());
        g.setColour (synfx::muted()); g.strokePath (a, juce::PathStrokeType (1.4f));   // (0.3.213: the inks of the look: the title sits on the card, not on the screen)
        head.removeFromRight (6.0f);
    }
    if (tag.isNotEmpty())
    {
        const auto r = head.removeFromRight (lit ? 36.0f : 52.0f).reduced (0.0f, 2.0f);
        if (lit) g.setGradientFill (synfx::across (synfx::accent (hue), r.getX(), r.getRight())); else g.setColour (synfx::pal().edge);
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        fxui::text (g, tag, r, lit ? synfx::onLit() : synfx::muted(), 9.5f, true);
        head.removeFromRight (6.0f);
    }
    const auto font = uiFont (11.5f, true);
    const float nw = juce::jmin (head.getWidth(), juce::GlyphArrangement::getStringWidth (font, name) + 4.0f);
    synfx::title (g, name, head.removeFromLeft (nw), hue, 11.5f);   // (the picture keeps its slim title: the section card below has the banner)
    head.removeFromLeft (8.0f);
    if (head.getWidth() > 30.0f) fxui::fitted (g, summary, head, synfx::muted(), 11.0f, false, juce::Justification::centredLeft);
    const auto s = screenOf (tile);
    g.setColour (synfx::well()); g.fillRoundedRectangle (s, 6.0f);
    g.setColour (synfx::pal().outline.withAlpha (0.8f)); g.drawRoundedRectangle (s.reduced (0.5f), 6.0f, 1.0f);
}
// a curve with a soft area under it, in the colours of a section
inline void glowCurve (juce::Graphics& g, const juce::Path& line, juce::Rectangle<float> r, int hue, float baseY, float width, bool fill)
{
    const auto acc = synfx::accent (hue);
    if (fill)
    {
        juce::Path area (line);
        const auto b = line.getBounds();
        area.lineTo (b.getRight(), baseY); area.lineTo (b.getX(), baseY); area.closeSubPath();
        auto gr = synfx::across (acc, r.getX(), r.getRight()); gr.multiplyOpacity (0.17f);
        g.setGradientFill (gr); g.fillPath (area);
    }
    auto glow = synfx::across (acc, r.getX(), r.getRight()); glow.multiplyOpacity (0.22f);
    g.setGradientFill (glow); g.strokePath (line, juce::PathStrokeType (width * 2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setGradientFill (synfx::across (acc, r.getX(), r.getRight())); g.strokePath (line, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
inline void handle (juce::Graphics& g, juce::Point<float> p, int hue, bool hot)
{
    const float rad = hot ? 6.5f : 5.0f;
    g.setColour (synfx::accent (hue).b.withAlpha (0.28f)); g.fillEllipse (p.x - rad - 3.0f, p.y - rad - 3.0f, (rad + 3.0f) * 2.0f, (rad + 3.0f) * 2.0f);
    g.setColour (fxui::ink()); g.fillEllipse (p.x - rad, p.y - rad, rad * 2.0f, rad * 2.0f);
    g.setColour (synfx::accent (hue).b); g.fillEllipse (p.x - rad * 0.55f, p.y - rad * 0.55f, rad * 1.1f, rad * 1.1f);
}
inline void readout (juce::Graphics& g, juce::Rectangle<float> r, juce::Point<float> at, const juce::String& s, int hue)
{
    const float w = juce::GlyphArrangement::getStringWidth (uiFont (10.5f, true), s) + 16.0f, h = 17.0f;
    float x = at.x + 12.0f;
    if (x + w > r.getRight() - 2.0f) x = at.x - 12.0f - w;
    const juce::Rectangle<float> box (juce::jlimit (r.getX() + 2.0f, juce::jmax (r.getX() + 2.0f, r.getRight() - w - 2.0f), x), juce::jlimit (r.getY() + 2.0f, juce::jmax (r.getY() + 2.0f, r.getBottom() - h - 2.0f), at.y - h * 0.5f), w, h);
    g.setColour (synfx::well().withAlpha (0.92f)); g.fillRoundedRectangle (box, 5.0f);
    g.setColour (synfx::accent (hue).b.withAlpha (0.8f)); g.drawRoundedRectangle (box, 5.0f, 1.0f);
    fxui::text (g, s, box, fxui::ink(), 10.5f, true);
}
inline juce::String ms (float seconds) { return seconds < 0.9995f ? juce::String (juce::roundToInt (seconds * 1000.0f)) + " ms" : juce::String (seconds, 2) + " s"; }

//============================================================================== filter
constexpr double kFLo = 20.0, kFHi = 20000.0, kDbTop = 34.0, kDbBot = -18.0;   // (0 dB stands low: the resonance has the room above it, 0.3.164)
constexpr double kResoTop = 30.0;   // how high the picture draws the peak at full resonance
// The height of the peak in the picture follows the Resonance dial evenly, from the filter's own level at the cutoff without resonance up to kResoTop, so
// that the whole dial is easy to move. The curve is drawn to pass through that height (in the middle of the dial it stands higher than the filter itself).
inline double resoFloor (const Instrument& in)
{
    if (in.engine == 4) return in.vaFilt == 0 ? -12.0 : in.vaFilt == 1 ? -9.0 : -6.0;
    return in.fltSlope == 1 ? -12.0 : -6.0;
}
inline double resoDb (const Instrument& in, double reso) { return resoFloor (in) + (kResoTop - resoFloor (in)) * juce::jlimit (0.0, 1.0, reso); }
// the level (dB) of the picture at a frequency; fc: the frequency the filter works at (0 = the Cutoff setting)
inline double filterDb (const Instrument& in, double hz, double fc = 0.0)
{
    const double at = fc > 0.0 ? fc : (double) in.cutoff;
    if (in.engine == 4)
    {
        const double truth = vaui::filterDb (in, hz, fc);
        if (in.vaFilt > 3) return truth;   // band-pass, notch, off: as they are
        // the ladder loses level below the cutoff as the resonance rises: drawn smaller, so the curve stays in the picture
        const double lift = in.vaFilt <= 1 ? 0.6 * 20.0 * std::log10 (1.0 + (in.vaFilt == 0 ? 3.9 : 1.95) * (double) in.reso) : 0.0;
        const double add = resoDb (in, in.reso) - (vaui::filterDb (in, at, at, true) + lift);   // what the peak is short of
        const double A = std::pow (10.0, add / 40.0), Q = 1.2 + 4.0 * (double) in.reso;
        const std::complex<double> s (0.0, hz / juce::jmax (1.0, at));
        const double bell = std::abs ((s * s + (A / Q) * s + 1.0) / (s * s + s / (A * Q) + 1.0));
        return truth + lift + 20.0 * std::log10 (juce::jmax (1.0e-6, bell));
    }
    if (in.filtType == Instrument::FilterOff) return 0.0;
    using C = std::complex<double>;
    const C s (0.0, hz / juce::jmax (1.0, at));
    const bool band = in.filtType == Instrument::BandPass || in.filtType == Instrument::Notch;   // (their resonance narrows them: drawn as they are)
    const double k = band ? juce::jmax (0.04, 2.0 - 1.95 * (double) in.reso) : std::pow (10.0, -resoDb (in, in.reso) / (in.fltSlope == 1 ? 40.0 : 20.0));
    const C den = s * s + k * s + 1.0;
    const C lp = C (1.0) / den, bp = s / den, hp = s * s / den;
    const double m = juce::jlimit (0.0, 1.0, (double) in.fltMorph);
    C h;
    switch (in.filtType)
    {
        case Instrument::LowPass:  h = lp; break;
        case Instrument::HighPass: h = hp; break;
        case Instrument::BandPass: h = k * bp; break;
        case Instrument::Notch:    h = lp + hp; break;
        case Instrument::Peak:     h = lp - hp; break;
        default:                   h = (m < 0.5 ? 1.0 - 2.0 * m : 0.0) * lp + (m < 0.5 ? 2.0 * m : 2.0 - 2.0 * m) * k * bp + (m < 0.5 ? 0.0 : 2.0 * m - 1.0) * hp; break;
    }
    if (in.fltSlope == 1) h *= h;
    return 20.0 * std::log10 (juce::jmax (1.0e-6, std::abs (h)));
}
inline float filterX (juce::Rectangle<float> r, double f) { return r.getX() + (float) (std::log (juce::jlimit (kFLo, kFHi, f) / kFLo) / std::log (kFHi / kFLo)) * r.getWidth(); }
inline float filterY (juce::Rectangle<float> r, double db) { return r.getY() + (float) ((kDbTop - juce::jlimit (kDbBot, kDbTop, db)) / (kDbTop - kDbBot)) * r.getHeight(); }
// the point to grab: across at the cutoff, as high as the resonance stands (for a low-pass or high-pass on the curve)
inline juce::Point<float> filterHandle (juce::Rectangle<float> r, const Instrument& in) { return { filterX (r, in.cutoff), filterY (r, resoDb (in, in.reso)) }; }
// what a drag to p sets
inline float filterCutoffAt (juce::Rectangle<float> r, float x) { return (float) (kFLo * std::pow (kFHi / kFLo, (double) juce::jlimit (0.0f, 1.0f, (x - r.getX()) / juce::jmax (1.0f, r.getWidth())))); }
inline float filterResoAfter (juce::Rectangle<float> r, const Instrument& in, float from, float up)   // up: how far the drag went upward; the point stays under the mouse
{
    const double perReso = (kResoTop - resoFloor (in)) / (kDbTop - kDbBot) * r.getHeight();
    return juce::jlimit (0.0f, 1.0f, from + (float) (up / juce::jmax (1.0, perReso)));
}
inline bool filterOff (const Instrument& in) { return in.engine == 4 ? in.vaFilt == 6 : in.filtType == Instrument::FilterOff; }
inline juce::String filterSummary (const Instrument& in)
{
    static const char* va[] = { "ladder 24 dB", "ladder 18 dB", "low-pass 12 dB", "high-pass", "band-pass", "notch", "off" };
    static const char* cl[] = { "off", "low-pass", "high-pass", "band-pass", "notch", "peak", "morph" };
    if (filterOff (in)) return in.engine == 4 && in.vaFilt2 != 0 ? "filter 1 off" : "off";
    juce::String s = in.engine == 4 ? juce::String (va[juce::jlimit (0, 6, in.vaFilt)]) : juce::String (cl[juce::jlimit (0, 6, (int) in.filtType)]) + (in.fltSlope == 1 ? " 24 dB" : "");
    s << fxui::dot() << fxui::hz (in.cutoff) << fxui::dot() << "reso " << juce::roundToInt (in.reso * 100.0f) << " %";
    if (in.fltEnv != 0.0f) s << fxui::dot() << "env " << (in.fltEnv > 0.0f ? "+" : "") << juce::roundToInt (in.fltEnv * 100.0f) << " %";
    return s;
}
inline void drawFilter (juce::Graphics& g, juce::Rectangle<float> r, const Instrument& in, const Engine::SynthSnap& snap, bool hot)
{
    auto Y = [&] (double db) { return filterY (r, db); };
    g.setColour (synfx::scrLine().withAlpha (0.55f));
    for (double f : { 100.0, 1000.0, 10000.0 }) g.drawVerticalLine ((int) filterX (r, f), r.getY(), r.getBottom());
    for (double d : { 24.0, 12.0, -12.0 }) g.drawHorizontalLine ((int) Y (d), r.getX(), r.getRight());
    g.setColour (synfx::scrMuted().withAlpha (0.35f)); g.drawHorizontalLine ((int) Y (0.0), r.getX(), r.getRight());
    fxui::text (g, "100", { filterX (r, 100.0) - 14.0f, r.getBottom() - 11.0f, 28.0f, 10.0f }, synfx::scrMuted().withAlpha (0.85f), 9.5f, true);
    fxui::text (g, "1k", { filterX (r, 1000.0) - 14.0f, r.getBottom() - 11.0f, 28.0f, 10.0f }, synfx::scrMuted().withAlpha (0.85f), 9.5f, true);
    fxui::text (g, "10k", { filterX (r, 10000.0) - 14.0f, r.getBottom() - 11.0f, 28.0f, 10.0f }, synfx::scrMuted().withAlpha (0.85f), 9.5f, true);
    auto curve = [&] (double fc)
    {
        juce::Path p;
        const int n = juce::jlimit (40, 320, (int) r.getWidth() / 2);
        const double peakAt = juce::jlimit (kFLo, kFHi, fc > 0.0 ? fc : (double) in.cutoff);
        bool peakDone = false;
        auto point = [&] (double f, bool first) { const float x = filterX (r, f), y = Y (filterDb (in, f, fc)); if (first) p.startNewSubPath (x, y); else p.lineTo (x, y); };
        for (int i = 0; i <= n; ++i)
        {
            const double f = kFLo * std::pow (kFHi / kFLo, (double) i / n);
            if (! peakDone && f >= peakAt && i > 0) { point (peakAt, false); peakDone = true; }   // (so a narrow peak reaches its top)
            point (f, i == 0);
        }
        return p;
    };
    const bool off = filterOff (in);
    if (! off && in.fltEnv != 0.0f)   // where the filter envelope takes it at its peak: a thin line and an arrow along the bottom
    {
        const double peak = juce::jlimit (kFLo, kFHi, (double) in.cutoff * std::pow (2.0, (double) in.fltEnv * 6.0));
        g.setColour (synfx::accent (synfx::kFilter).c.withAlpha (0.45f)); g.strokePath (curve (peak), juce::PathStrokeType (1.0f));
        const float a = filterX (r, in.cutoff), b = filterX (r, peak), y = r.getBottom() - 17.0f;
        if (std::abs (b - a) > 8.0f)
        {
            g.drawLine (a, y, b, y, 1.4f);
            juce::Path tip; const float d = b > a ? -5.0f : 5.0f; tip.addTriangle (b, y, b + d, y - 3.5f, b + d, y + 3.5f); g.fillPath (tip);
        }
    }
    if (off) { g.setColour (synfx::scrMuted().withAlpha (0.6f)); g.strokePath (curve (0.0), juce::PathStrokeType (1.5f)); }
    else glowCurve (g, curve (0.0), r, synfx::kFilter, r.getBottom(), 2.2f, true);
    const bool live = ! off && snap.voices > 0 && snap.cutoff > 0.0f;
    if (live)   // the filter of the newest note, where its envelope and LFO have taken it
    {
        g.setColour (fxui::ink().withAlpha (0.8f)); g.strokePath (curve (snap.cutoff), juce::PathStrokeType (1.3f));
        const float x = filterX (r, snap.cutoff);
        g.setColour (fxui::ink().withAlpha (0.45f)); g.fillRect (x - 0.5f, r.getY(), 1.0f, r.getHeight());
        fxui::text (g, fxui::hz (snap.cutoff), { juce::jlimit (r.getX() + 2.0f, r.getRight() - 62.0f, x + 3.0f), r.getY() + 12.0f, 60.0f, 11.0f }, fxui::ink(), 9.5f, true, juce::Justification::centredLeft);
    }
    if (off) fxui::text (g, "The filter is off: choose a type in FILTER below", r.withHeight (16.0f).translated (0.0f, 4.0f), synfx::scrMuted(), 10.5f);
    else
    {
        const auto h = filterHandle (r, in);
        const float curveY = juce::jlimit (r.getY(), r.getBottom(), Y (filterDb (in, in.cutoff)));
        if (std::abs (curveY - h.y) > 4.0f)   // (a band-pass or notch: the point stands beside the curve)
        {
            const float dashes[2] = { 3.0f, 3.0f };
            g.setColour (synfx::accent (synfx::kFilter).b.withAlpha (0.6f)); g.drawDashedLine ({ h.x, h.y, h.x, curveY }, dashes, 2, 1.0f);
        }
        handle (g, h, synfx::kFilter, hot);
        if (hot) readout (g, r, h, fxui::hz (in.cutoff) + fxui::dot() + "reso " + juce::String (juce::roundToInt (in.reso * 100.0f)) + " %", synfx::kFilter);
    }
}

//============================================================================== the amplifier envelope
// every slope has a width of its own that grows with the root of its time: a short one is wide enough to grab and fine to set, a long one fits
constexpr float kEnvMin = 0.035f, kEnvShare = 0.225f, kEnvRelShare = 0.265f, kEnvHold = 0.18f;   // parts of the width of the picture
constexpr float kEnvTimeAD = 2.0f, kEnvTimeR = 4.0f;                                                // the longest attack / decay and release a drag gives
inline float envWidth (float t, float tMax, float share) { return kEnvMin + share * std::sqrt (juce::jlimit (0.0f, 1.0f, t / tMax)); }
inline float envTime (float width, float tMax, float share) { const float q = juce::jlimit (0.0f, 1.0f, (width - kEnvMin) / share); return tMax * q * q; }
// 0.3.244: the attack starts at no width: an attack of 0 is a straight line up (as on every ADSR), a short one nearly so
inline float envWidthA (float t, float tMax, float share) { return (kEnvMin + share) * std::sqrt (juce::jlimit (0.0f, 1.0f, t / tMax)); }
inline float envTimeA (float width, float tMax, float share) { const float q = juce::jlimit (0.0f, 1.0f, width / (kEnvMin + share)); return tMax * q * q; }
// the way the engine counts a slope before the bend, u = 0..1 of its time (the analog engine's are curved already); segment 0 attack (0 to 1), 1 decay and 2 release (1 to 0)
inline float envRaw (bool analog, int segment, float u)
{
    u = juce::jlimit (0.0f, 1.0f, u);
    if (! analog) return segment == 0 ? u : 1.0f - u;
    if (segment == 0) return juce::jmin (1.0f, 1.3f * (1.0f - std::exp (-1.466f * u)));
    const float rate = segment == 1 ? 4.6f : 6.9f, end = std::exp (-rate);
    return (std::exp (-rate * u) - end) / (1.0f - end);
}
// the loudness (0..1) at u of a slope, as the picture draws it and the engine plays it
inline float envLevel (const Instrument& in, int segment, float u)
{
    const float x = envRaw (in.type == Instrument::Synth && in.engine == 4, segment, u);
    if (segment == 0) return Instrument::envBend (x, in.envCurveA);
    if (segment == 1) return in.sustain + (1.0f - in.sustain) * Instrument::envBend (x, in.envCurveD);
    return in.sustain * Instrument::envBend (x, in.envCurveR);
}

//============================================================================== oscillators (classic and analog)
inline double oscShape (int wave, double q, double pw, int x)
{
    q = std::fmod (q, 1.0);
    switch (wave)
    {
        case Instrument::Sine: return std::sin (juce::MathConstants<double>::twoPi * q);
        case Instrument::Triangle: return 1.0 - 4.0 * std::abs (q - 0.5);
        case Instrument::Saw: return 2.0 * q - 1.0;
        case Instrument::Noise: return std::sin ((double) x * 12.9898) * 0.9;
        default: return q < pw ? 1.0 : -1.0;
    }
}
// the two oscillators and the sub as they stand before the filter: two cycles; thin lines = each oscillator, the bright one = the mix; with unison: the detuned copies faintly
inline void drawOscillators (juce::Graphics& g, juce::Rectangle<float> r, const Instrument& in)
{
    const float mid = r.getCentreY(), amp = r.getHeight() * 0.40f;
    g.setColour (synfx::scrLine().withAlpha (0.8f)); g.drawHorizontalLine ((int) mid, r.getX(), r.getRight());
    g.setColour (synfx::scrLine().withAlpha (0.45f)); g.drawVerticalLine ((int) r.getCentreX(), r.getY(), r.getBottom());
    const int n = juce::jmax (2, (int) r.getWidth());
    const double lvl = in.engine == 4 ? (double) in.lvl1 : 1.0, pw2 = in.engine == 4 ? (double) in.pulseW2 : (double) in.pulseW;
    const double ratio = std::pow (2.0, (in.semi2 + in.fine2 / 100.0) / 12.0), norm = 1.0 / (1.0 + 0.5 * (in.mix2 + in.subLevel));
    auto build = [&] (double detune, int what)   // what: 0 mix, 1 oscillator 1, 2 oscillator 2
    {
        juce::Path p;
        for (int x = 0; x < n; ++x)
        {
            const double cyc = x / (double) n * 2.0 * detune, ph = std::fmod (cyc, 1.0);
            const double a = what != 2 ? lvl * oscShape (in.wave, ph, in.pulseW, x) : 0.0;
            const double b = what != 1 ? (double) in.mix2 * oscShape (in.wave2, (in.osc2Mode == 2 ? ph : cyc) * ratio, pw2, x) : 0.0;   // (hard sync: it starts over with every cycle of the note)
            // the sub: one or two octaves down in its own wave (0.3.213: it was half a sine that started again every cycle)
            static const int subWaves[4] = { Instrument::Sine, Instrument::Triangle, Instrument::Saw, Instrument::Square };
            const double sub = in.subLevel > 0.0f ? (double) in.subLevel * oscShape (subWaves[juce::jlimit (0, 3, in.subWave)], cyc / (in.subOct >= 2 ? 4.0 : 2.0), 0.5, x) : 0.0;
            const double ab = in.osc2Mode == 1 && what == 0 ? a + (double) in.mix2 * (a * (b / juce::jmax (1.0e-6, (double) in.mix2)) - a) : a + b;   // (ring: the mix blends in osc 1 times osc 2, as the engine does)
            const double s = what == 0 ? (ab + sub) * norm : (a + b) * norm;
            const float y = mid - (float) juce::jlimit (-1.2, 1.2, s) * amp, px = r.getX() + (float) x * r.getWidth() / (float) (n - 1);
            if (x == 0) p.startNewSubPath (px, y); else p.lineTo (px, y);
        }
        return p;
    };
    const int copies = juce::jmin (3, (in.uniVoices - 1 + 1) / 2);
    if (in.uniVoices > 1)
        for (int k = 1; k <= copies; ++k)
            for (int sign : { -1, 1 })
            {
                const double cents = (double) sign * in.uniDetune * (double) k / (double) copies;
                g.setColour (synfx::accent (synfx::kSource).at (0.5f + 0.5f * (float) sign * (float) k / (float) copies).withAlpha (0.16f));
                g.strokePath (build (std::pow (2.0, cents * 3.0 / 1200.0), 0), juce::PathStrokeType (1.0f));   // (the spread is drawn three times as wide, to be seen)
            }
    if (in.mix2 > 0.0f)
    {
        g.setColour (synfx::accent (synfx::kSource).a.withAlpha (0.40f)); g.strokePath (build (1.0, 1), juce::PathStrokeType (1.0f));
        g.setColour (synfx::accent (synfx::kSource).c.withAlpha (0.55f)); g.strokePath (build (1.0, 2), juce::PathStrokeType (1.0f));
    }
    glowCurve (g, build (1.0, 0), r, synfx::kSource, mid, 2.2f, true);
}

//============================================================================== wavetable
// 0.3.245: the warp of the phase, as the engine does it (Engine.cpp, warpPhase): mode 1 bend +, 2 sync, 3 squeeze, 4 quantise, 5 mirror, 6 feedback, 7 bend -,
// 8 pulse width, 9 asymmetric, 10 flip, 11 FM from layer B (12 AM and 13 RM work on the level, after the table is read)
inline double wtWarpPhase (int mode, double amt, double p, float& win, float fbv, float bS)
{
    const double a = juce::jlimit (0.0, 1.0, amt), bend = std::exp2 (a * 3.0);
    switch (mode)
    {
        case 1: return p / (p + (1.0 - p) * bend);
        case 2: win *= (float) juce::jmin (1.0, (1.0 - p) * 24.0); p *= 1.0 + a * 7.0; return p - std::floor (p);
        case 3: { const double sq = 0.5 - 0.45 * a; return p < sq ? p / sq * 0.5 : 0.5 + (p - sq) / (1.0 - sq) * 0.5; }
        case 4: { const double st = (double) (4 << (int) ((1.0 - a) * 5.99)); return std::floor (p * st) / st; }
        case 5: return (1.0 - std::abs (2.0 * p - 1.0)) * (0.1 + 0.9 * a);
        case 6: p += 0.3 * a * (double) fbv; return p - std::floor (p);
        case 7: return 1.0 - (1.0 - p) / ((1.0 - p) + p * bend);
        case 8: { const double pwid = 1.0 - 0.9 * a; if (p >= pwid) { win = 0.0f; return 0.0; } return p / pwid; }
        case 9:
        {
            if (p < 0.5) { const double x = 2.0 * p; return 0.5 * (x / (x + (1.0 - x) * bend)); }
            const double x = 2.0 - 2.0 * p; return 1.0 - 0.5 * (x / (x + (1.0 - x) * bend));
        }
        case 10: if (p > 1.0 - a) win = -win; return p;
        case 11: p += 0.5 * a * (double) bS; return p - std::floor (p);
        default: return p;
    }
}
// one cycle of the wavetable voice at the frame position pos (0..1) as it sounds: the two warps, layer B (its mix, or as FM / AM / RM), stepped frames and
// the fold, the same sums as the engine (without the modulation of a playing note). n points, out[i] at the phase i / n.
inline void wtCycle (const Instrument& in, float pos, int n, std::vector<float>& out)
{
    constexpr int last = SynthTables::kFrames - 1;
    const auto& tables = SynthTables::get();
    const int maxT = in.wtUser != nullptr ? (int) SynthTables::kTables : SynthTables::kTables - 1;
    const int tb = juce::jlimit (0, maxT, in.wtTable), tbB = juce::jlimit (0, maxT, in.wtTableB);
    auto frames = [&] (int table, float p, const float*& a, const float*& b, float& fr)
    {
        const float fp = juce::jlimit (0.0f, 1.0f, p) * (float) last;
        const int f0 = juce::jmin (last - 1, (int) fp);
        a = tables.frameFor (in.wtUser.get(), table, 0, f0); b = tables.frameFor (in.wtUser.get(), table, 0, f0 + 1); fr = fp - (float) f0;
        if (in.wtStep != 0) { if (fr >= 0.5f) a = b; fr = 0.0f; }
    };
    auto read = [] (const float* a, const float* b, float fr, double p)
    {
        const double x = p * SynthTables::kSize;
        const int q = juce::jlimit (0, SynthTables::kSize - 1, (int) x);
        const float f = (float) (x - q);
        const float va = a[q] + (a[q + 1] - a[q]) * f, vb = b[q] + (b[q + 1] - b[q]) * f;
        return va + (vb - va) * fr;
    };
    const int m1 = in.wtWarp > 0.0f ? in.wtWarpMode : 0, m2 = in.wtWarp2 > 0.0f ? in.wtWarpMode2 : 0;
    const bool usesB = (m1 >= 11 && m1 <= 13) || (m2 >= 11 && m2 <= 13), mixB = in.wtMixB > 0.0f;
    const float* a = nullptr; const float* b = nullptr; const float* c = nullptr; const float* d = nullptr; float fr = 0.0f, frB = 0.0f;
    frames (tb, pos, a, b, fr);
    if (usesB || mixB) frames (tbB, in.wtPosB, c, d, frB);
    const bool foldOn = in.wtFold > 0.0f;
    const float foldGain = (1.0f + in.wtFold * 5.0f) * juce::MathConstants<float>::halfPi, foldMix = juce::jmin (1.0f, in.wtFold * 4.0f);
    out.assign ((size_t) n, 0.0f);
    float fbv = 0.0f;
    for (int pass = 0; pass < (m1 == 6 || m2 == 6 ? 2 : 1); ++pass)   // (feedback: a second time round, so the start follows the end of the cycle before it)
        for (int i = 0; i < n; ++i)
        {
            double p = (double) i / (double) n;
            float win = 1.0f;
            const float bS = usesB ? read (c, d, frB, p) : 0.0f;
            p = wtWarpPhase (m1, in.wtWarp, p, win, fbv, bS);
            if (m2 != 0) p = wtWarpPhase (m2, in.wtWarp2, p, win, fbv, bS);
            float o = read (a, b, fr, p) * win;
            if (mixB) o += in.wtMixB * (read (c, d, frB, p) * win - o);
            if (m1 == 12) o *= 1.0f + in.wtWarp * bS; else if (m1 == 13) o += in.wtWarp * (o * bS - o);
            if (m2 == 12) o *= 1.0f + in.wtWarp2 * bS; else if (m2 == 13) o += in.wtWarp2 * (o * bS - o);
            if (foldOn) o += foldMix * (std::sin (o * foldGain) - o);
            fbv = o;
            out[(size_t) i] = o;
        }
}
// the table as a landscape: its frames one behind the other, the one that plays bright (the white one: where the newest note reads now).
// 0.3.245: every frame is drawn as it sounds: the warps, layer B and the fold change the picture as they change the sound
inline void drawWavetable (juce::Graphics& g, juce::Rectangle<float> r, const Instrument& in, const Engine::SynthSnap& snap)
{
    const float depthX = r.getWidth() * 0.24f, depthY = r.getHeight() * 0.52f, w = r.getWidth() - depthX - 8.0f, amp = r.getHeight() * 0.20f;
    std::vector<float> cyc;
    auto build = [&] (float pos)   // pos 0..1: front to back
    {
        const float x0 = r.getX() + 4.0f + depthX * pos, y0 = r.getBottom() - amp - 5.0f - depthY * pos;
        juce::Path p;
        const int n = juce::jlimit (64, 400, (int) w);
        wtCycle (in, pos, n, cyc);
        for (int i = 0; i <= n; ++i)
        {
            const float v = cyc[(size_t) (i % n)], x = x0 + w * (float) i / (float) n, y = y0 - juce::jlimit (-1.2f, 1.2f, v) * amp;
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        return p;
    };
    const int shown = juce::jmin ((int) SynthTables::kFrames, r.getHeight() > 90.0f ? 16 : 9);
    for (int k = shown - 1; k >= 0; --k)
    {
        const float pos = (float) k / (float) (shown - 1);
        g.setColour (synfx::accent (synfx::kSource).at (pos).brighter (0.25f).withAlpha (0.26f + 0.30f * (1.0f - pos)));   // (0.3.213: a little brighter, so the frames behind read in every look)
        g.strokePath (build (pos), juce::PathStrokeType (1.1f));
    }
    glowCurve (g, build (in.wtPos), r, synfx::kTone, r.getBottom() - amp - 5.0f - depthY * in.wtPos, 2.2f, false);
    if (snap.voices > 0 && snap.wtPos >= 0.0f) { g.setColour (fxui::ink().withAlpha (0.9f)); g.strokePath (build (snap.wtPos), juce::PathStrokeType (1.3f)); }
}

//============================================================================== what moves: the LFOs and the pitch envelope
inline juce::String lfoTargetName (const Instrument& in)
{
    static const char* cl[] = { "Pitch", "Filter", "Amp", "Pulse", "Position", "Resonance", "Pan", "Drive", "Table mix" };
    if (in.engine == 4) return vaui::lfo1Targets()[(size_t) juce::jlimit (0, 7, (int) in.lfoTarget)];
    return cl[juce::jlimit (0, 8, (int) in.lfoTarget)];
}
inline float lfoAt (const Instrument& in, int shape, double cycles)
{
    static const float seq[5] = { 0.55f, -0.45f, 0.85f, -0.7f, 0.2f };
    const int c = (int) std::floor (cycles);
    const double ph = cycles - std::floor (cycles);
    const float next = seq[(c + 1) % 5], prev = seq[c % 5];
    if (in.engine == 4) return va::lfoValue (shape, ph, prev, next);
    return shape == 0 ? (float) std::sin (juce::MathConstants<double>::twoPi * ph) : shape == 1 ? (float) (1.0 - 4.0 * std::abs (ph - 0.5)) : shape == 2 ? (ph < 0.5 ? 1.0f : -1.0f) : next;
}
// a drag in the picture: across = rate (0.05 .. 30 Hz, evenly by ratio), up = depth
inline float lfoRateAt (juce::Rectangle<float> r, float x) { return (float) (0.05 * std::pow (600.0, (double) juce::jlimit (0.0f, 1.0f, (x - r.getX()) / juce::jmax (1.0f, r.getWidth())))); }
inline float lfoDepthAt (juce::Rectangle<float> r, float y) { return juce::jlimit (0.0f, 1.0f, (r.getBottom() - 6.0f - y) / juce::jmax (1.0f, r.getHeight() - 12.0f)); }
inline juce::Point<float> lfoHandle (juce::Rectangle<float> r, const Instrument& in)
{
    return { r.getX() + r.getWidth() * (float) (std::log (juce::jlimit (0.05, 30.0, (double) in.lfoRate) / 0.05) / std::log (600.0)), r.getBottom() - 6.0f - juce::jlimit (0.0f, 1.0f, in.lfoDepth) * (r.getHeight() - 12.0f) };
}
// phase1 / phase2: where the LFOs are in their cycle now (0..1)
inline void drawMotion (juce::Graphics& g, juce::Rectangle<float> r, const Instrument& in, float phase1, float phase2, bool live, bool hot)
{
    const float mid = r.getCentreY(), half = r.getHeight() * 0.5f - 5.0f;
    g.setColour (synfx::scrLine().withAlpha (0.8f)); g.drawHorizontalLine ((int) mid, r.getX(), r.getRight());
    g.setColour (synfx::scrLine().withAlpha (0.45f)); g.drawVerticalLine ((int) r.getCentreX(), r.getY(), r.getBottom());
    auto build = [&] (int shape, float depth)
    {
        juce::Path p;
        const int n = juce::jmax (2, (int) r.getWidth());
        for (int x = 0; x < n; ++x)
        {
            const float v = lfoAt (in, shape, (double) x / (double) n * 2.0);
            const float px = r.getX() + (float) x * r.getWidth() / (float) (n - 1), y = mid - v * depth * half;
            if (x == 0) p.startNewSubPath (px, y); else p.lineTo (px, y);
        }
        return p;
    };
    // a dot that runs along the curve (the first of the two cycles shown)
    auto dot = [&] (int shape, float depth, float phase, juce::Colour c)
    {
        const float x = r.getX() + r.getWidth() * 0.5f * phase, y = mid - lfoAt (in, shape, (double) phase) * depth * half;
        g.setColour (c.withAlpha (0.3f)); g.fillEllipse (x - 6.0f, y - 6.0f, 12.0f, 12.0f);
        g.setColour (fxui::ink()); g.fillEllipse (x - 3.0f, y - 3.0f, 6.0f, 6.0f);
        g.setColour (c.withAlpha (live ? 0.45f : 0.22f)); g.fillRect (x - 0.5f, r.getY() + 2.0f, 1.0f, r.getHeight() - 4.0f);
    };
    const bool on1 = in.lfoDepth > 0.0f, on2 = in.lfo2Depth > 0.0f;
    const float d1 = on1 ? juce::jmax (0.08f, juce::jmin (1.0f, in.lfoDepth)) : 0.3f;
    if (on2)
    {
        juce::Path dashed; const float dashes[2] = { 4.0f, 3.0f };
        juce::PathStrokeType (1.3f).createDashedStroke (dashed, build (in.lfo2Shape, juce::jmin (1.0f, in.lfo2Depth)), dashes, 2);
        g.setColour (synfx::accent (synfx::kMotion).c.withAlpha (0.85f)); g.fillPath (dashed);
    }
    if (on1) glowCurve (g, build (in.lfoShape, d1), r, synfx::kMotion, mid, 2.0f, true);
    else { g.setColour (synfx::scrMuted().withAlpha (0.55f)); g.strokePath (build (in.lfoShape, d1), juce::PathStrokeType (1.2f)); }
    if (on1) dot (in.lfoShape, d1, phase1, synfx::accent (synfx::kMotion).a);
    if (on2) dot (in.lfo2Shape, juce::jmin (1.0f, in.lfo2Depth), phase2, synfx::accent (synfx::kMotion).c);
    if (in.pitchEnv != 0.0f)   // the pitch envelope: from its start (semitones) to the note
    {
        const float h = juce::jlimit (-1.0f, 1.0f, in.pitchEnv / 24.0f) * half, len = r.getWidth() * juce::jlimit (0.08f, 0.9f, std::sqrt (in.pitchTime / 4.0f));
        juce::Path p; p.startNewSubPath (r.getX(), mid - h); p.quadraticTo (r.getX() + len * 0.22f, mid - h * 0.12f, r.getX() + len, mid);
        g.setColour (synfx::accent (synfx::kTone).b); g.strokePath (p, juce::PathStrokeType (1.5f));
        fxui::text (g, "pitch " + juce::String (in.pitchEnv > 0.0f ? "+" : "") + juce::String (in.pitchEnv, 1) + " st", { r.getRight() - 90.0f, r.getBottom() - 13.0f, 86.0f, 11.0f }, synfx::accent (synfx::kTone).b, 9.0f, true, juce::Justification::centredRight);
    }
    const auto h = lfoHandle (r, in);
    if (hot)   // the two directions of the drag
    {
        g.setColour (synfx::accent (synfx::kMotion).b.withAlpha (0.35f)); g.fillRect (h.x - 0.5f, r.getY(), 1.0f, r.getHeight()); g.fillRect (r.getX(), h.y - 0.5f, r.getWidth(), 1.0f);
        fxui::text (g, "across: rate    up: depth", { r.getX() + 2.0f, r.getY() + 2.0f, 130.0f, 11.0f }, fxui::ink().withAlpha (0.85f), 9.0f, true, juce::Justification::centredLeft);
    }
    handle (g, h, synfx::kMotion, hot);
}
// 0.3.246: one LFO alone (the card of the LFOs shows the one whose tab is chosen): which 0 = LFO 1, 1 = LFO 2, 2..4 = the free LFOs 3..5; two cycles and a dot where
// it is now. LFO 1 keeps its handle (drag: rate and depth). The free LFOs have no depth of their own (the matrix sets how far they move): drawn full height;
// one that plays a single cycle (Once) holds its last value in the second.
inline void drawOneLfo (juce::Graphics& g, juce::Rectangle<float> r, const Instrument& in, int which, float phase, bool live, bool hot)
{
    const float mid = r.getCentreY(), half = r.getHeight() * 0.5f - 5.0f;
    g.setColour (synfx::scrLine().withAlpha (0.8f)); g.drawHorizontalLine ((int) mid, r.getX(), r.getRight());
    g.setColour (synfx::scrLine().withAlpha (0.45f)); g.drawVerticalLine ((int) r.getCentreX(), r.getY(), r.getBottom());
    const bool fixed = which <= 1, once = ! fixed && in.mlMode[(size_t) juce::jlimit (0, 2, which - 2)] == 1;
    const int k = juce::jlimit (0, 2, which - 2);
    const int shape = which == 0 ? in.lfoShape : which == 1 ? in.lfo2Shape : in.mlShape[(size_t) k];
    const float depthRaw = which == 0 ? in.lfoDepth : which == 1 ? in.lfo2Depth : 1.0f;
    const bool on = depthRaw > 0.0f;
    const float depth = fixed ? (on ? juce::jmax (0.08f, juce::jmin (1.0f, depthRaw)) : 0.3f) : 0.92f;
    static const float seq[4] = { 0.6f, -0.4f, 0.8f, -0.7f };
    auto val = [&] (double cycles) -> float
    {
        if (fixed) return lfoAt (in, shape, cycles);
        if (once && cycles >= 1.0) cycles = 0.99999;
        const double ph = cycles - std::floor (cycles);
        if (shape == modsys::ShHold || shape == modsys::ShSmooth)   // (a made-up run of random values, to show what the shape does)
        {
            const double q = cycles * 2.0; const int seg = (int) std::floor (q) % 4; const double lp = q - std::floor (q);
            return shape == modsys::ShHold ? seq[seg] : modsys::lfoValue (modsys::ShSmooth, lp, nullptr, seq[seg], seq[(seg + 1) % 4]);
        }
        return modsys::lfoValue (shape, ph, in.mlCurve[(size_t) k].data(), 0.0f, 0.0f);
    };
    juce::Path p;
    const int n = juce::jmax (2, (int) r.getWidth());
    for (int x = 0; x < n; ++x)
    {
        const float v = juce::jlimit (-1.0f, 1.0f, val ((double) x / (double) (n - 1) * 2.0));
        const float px = r.getX() + (float) x * r.getWidth() / (float) (n - 1), y = mid - v * depth * half;
        if (x == 0) p.startNewSubPath (px, y); else p.lineTo (px, y);
    }
    if (on) glowCurve (g, p, r, synfx::kMotion, mid, 2.0f, true);
    else { g.setColour (synfx::scrMuted().withAlpha (0.55f)); g.strokePath (p, juce::PathStrokeType (1.2f)); }
    if (on)
    {
        const float x = r.getX() + r.getWidth() * 0.5f * phase, y = mid - juce::jlimit (-1.0f, 1.0f, val ((double) phase)) * depth * half;
        const auto c = synfx::accent (synfx::kMotion).a;
        g.setColour (c.withAlpha (0.3f)); g.fillEllipse (x - 6.0f, y - 6.0f, 12.0f, 12.0f);
        g.setColour (fxui::ink()); g.fillEllipse (x - 3.0f, y - 3.0f, 6.0f, 6.0f);
        g.setColour (c.withAlpha (live ? 0.45f : 0.22f)); g.fillRect (x - 0.5f, r.getY() + 2.0f, 1.0f, r.getHeight() - 4.0f);
    }
    if (once) fxui::text (g, "once, then holds", { r.getRight() - 120.0f, r.getBottom() - 13.0f, 116.0f, 11.0f }, fxui::ink().withAlpha (0.7f), 9.0f, true, juce::Justification::centredRight);
    if (which == 0)
    {
        const auto h = lfoHandle (r, in);
        if (hot)
        {
            g.setColour (synfx::accent (synfx::kMotion).b.withAlpha (0.35f)); g.fillRect (h.x - 0.5f, r.getY(), 1.0f, r.getHeight()); g.fillRect (r.getX(), h.y - 0.5f, r.getWidth(), 1.0f);
            fxui::text (g, "across: rate    up: depth", { r.getX() + 2.0f, r.getY() + 2.0f, 130.0f, 11.0f }, fxui::ink().withAlpha (0.85f), 9.0f, true, juce::Justification::centredLeft);
        }
        handle (g, h, synfx::kMotion, hot);
    }
}

//============================================================================== the sound itself
// a stable oscilloscope: the newest samples from the last upward crossing that leaves a full picture
inline void drawScope (juce::Graphics& g, juce::Rectangle<float> r, const float* wave, int n, bool live, const float* held = nullptr)
{
    const float mid = r.getCentreY(), half = r.getHeight() * 0.5f - 4.0f;
    g.setColour (synfx::scrLine().withAlpha (0.8f)); g.drawHorizontalLine ((int) mid, r.getX(), r.getRight());
    float peak = 0.0f;
    for (int i = 0; i < n; ++i) peak = juce::jmax (peak, std::abs (wave[i]));
    if (! live || peak < 1.0e-4f)
    {
        if (held != nullptr)   // 0.3.213: the last note, dimmed (the screen is not empty between notes)
        {
            drawScope (g, r, held, n, true, nullptr);
            g.setColour (synfx::well().withAlpha (0.62f)); g.fillRect (r);
            fxui::text (g, "last note", { r.getX() + 4.0f, r.getY() + 4.0f, 120.0f, 12.0f }, synfx::scrMuted(), 10.0f, true, juce::Justification::centredLeft);
            return;
        }
        fxui::fitted (g, "Play a note to see its sound", r.withHeight (14.0f).translated (0.0f, r.getHeight() * 0.5f - 20.0f), synfx::scrMuted(), 11.5f);
        return;
    }
    const int view = juce::jmin (n / 2, 900);
    int from = n - view;
    for (int i = n - view; i > 1; --i) if (wave[i - 1] <= 0.0f && wave[i] > 0.0f) { from = i; break; }
    const float zoom = juce::jmin (8.0f, 0.92f / juce::jmax (peak, 0.01f));   // (a quiet sound is drawn bigger: the level is written under it)
    juce::Path p;
    const int points = juce::jmax (2, (int) r.getWidth());
    for (int x = 0; x < points; ++x)
    {
        const int i = from + juce::jmin (view - 1, x * view / points);
        const float px = r.getX() + (float) x * r.getWidth() / (float) (points - 1), y = mid - juce::jlimit (-1.0f, 1.0f, wave[i] * zoom) * half;
        if (x == 0) p.startNewSubPath (px, y); else p.lineTo (px, y);
    }
    glowCurve (g, p, r, synfx::kAmp, mid, 1.6f, false);
    fxui::text (g, "peak " + juce::String (juce::Decibels::gainToDecibels (peak), 1) + " dB", { r.getRight() - 86.0f, r.getBottom() - 12.0f, 82.0f, 10.0f }, synfx::scrMuted(), 9.0f, true, juce::Justification::centredRight);
}

//============================================================================== the vowel engine (0.3.247): the IPA vowel chart, the throat, the movement
inline juce::String vowelSym (float x, float y, float rd) { return "/" + juce::String (juce::CharPointer_UTF8 (vowel::named()[(size_t) vowel::nearest (x, y, rd)].sym)) + "/"; }
inline juce::String vowelSymA (const Instrument& in) { return vowelSym (in.vwX, in.vwY, in.vwRound); }
inline juce::String vowelSymB (const Instrument& in) { return vowelSym (in.vwXB, in.vwYB, in.vwRoundB); }
inline const char* vowelMotionName (int m) { static const char* n[] = { "Manual", "Sweep", "Cycle", "Talk" }; return n[juce::jlimit (0, 3, m)]; }
inline const char* vowelSourceName (int s) { static const char* n[] = { "Voice", "Saw", "Buzz", "Whisper" }; return n[juce::jlimit (0, 3, s)]; }
// the line under the name: the vowels and how they move
inline juce::String vowelLine (const Instrument& in)
{
    const juce::String dot (juce::CharPointer_UTF8 (" \xc2\xb7 ")), arrow (juce::CharPointer_UTF8 (" \xe2\x86\x92 ")), both (juce::CharPointer_UTF8 (" \xe2\x86\x94 "));
    if (in.vwMotion == 3) return juce::String ("Talk") + dot + juce::String (in.vwRate, 2) + " steps/s";
    if (in.vwMotion == 0) return "A " + vowelSymA (in) + arrow + "B " + vowelSymB (in) + dot + "morph " + juce::String (juce::roundToInt (in.vwMorph * 100.0f)) + " %";
    return juce::String (vowelMotionName (in.vwMotion)) + dot + juce::String (in.vwRate, 2) + " Hz" + dot + vowelSymA (in) + (in.vwMotion == 2 ? both : arrow) + vowelSymB (in);
}
// the line of a tab of the source card (0 the chart, 1 the voice, 2 the movement)
inline juce::String vowelTabLine (const Instrument& in, int tab)
{
    const juce::String dot (juce::CharPointer_UTF8 ("  \xc2\xb7  "));
    if (tab == 1)
        return juce::String (vowelSourceName (in.vwSource)) + dot + "breath " + juce::String (juce::roundToInt (in.vwBreath * 100.0f)) + " %" + dot + "shift "
               + (in.vwShift > 0.0f ? "+" : "") + juce::String (in.vwShift, 1) + " st";
    return vowelLine (in);
}
// where the vowel stands t seconds into a note (the preview when no note sounds): front / back, open, rounding
inline void vowelPlaceAt (const Instrument& in, double t, float out[3])
{
    const float rate = juce::jlimit (0.05f, 20.0f, in.vwRate);
    if (in.vwMotion == 3)
    {
        const double steps = t * rate;
        const long k = (long) std::floor (steps);
        const float ph = (float) (steps - (double) k);
        auto pick = [] (long i) { unsigned h = (unsigned) (i * 2654435761u) ^ 0x9e3779b9u; h ^= h >> 15; h *= 0x85ebca6bu; h ^= h >> 13; return vowel::named()[(size_t) (h % (unsigned) vowel::named().size())]; };
        const auto a = pick (k - 1), b = pick (k);
        const float u = juce::jmin (1.0f, ph * 3.0f), s = u * u * (3.0f - 2.0f * u);
        out[0] = a.x + (b.x - a.x) * s; out[1] = a.y + (b.y - a.y) * s; out[2] = a.round + (b.round - a.round) * s;
        return;
    }
    float m = juce::jlimit (0.0f, 1.0f, in.vwMorph);
    if (in.vwMotion == 1) { const double len = 1.0 / rate + 0.8; const float u = (float) juce::jmin (1.0, std::fmod (t, len) * rate); m += (1.0f - m) * u * u * (3.0f - 2.0f * u); }
    else if (in.vwMotion == 2) m += (1.0f - m) * (0.5f - 0.5f * (float) std::cos (juce::MathConstants<double>::twoPi * t * rate));
    out[0] = in.vwX + (in.vwXB - in.vwX) * m; out[1] = in.vwY + (in.vwYB - in.vwY) * m; out[2] = in.vwRound + (in.vwRoundB - in.vwRound) * m;
}
// the box the chart is drawn in (room for the names of the rows at the left and of the columns at the top)
inline juce::Rectangle<float> vowelChartBox (juce::Rectangle<float> r)
{
    const float left = juce::jlimit (40.0f, 92.0f, r.getWidth() * 0.2f), top = juce::jlimit (18.0f, 28.0f, r.getHeight() * 0.1f);
    auto b = r.withTrimmedLeft (left).withTrimmedTop (top).withTrimmedRight (juce::jlimit (16.0f, 30.0f, r.getWidth() * 0.06f)).withTrimmedBottom (juce::jlimit (8.0f, 16.0f, r.getHeight() * 0.05f));
    const float ar = 1.3f;   // (the chart is wider than high, as the IPA draws it)
    if (b.getWidth() > b.getHeight() * ar) b = b.withSizeKeepingCentre (b.getHeight() * ar, b.getHeight());
    else b = b.withSizeKeepingCentre (b.getWidth(), b.getWidth() / ar);
    return b;
}
inline juce::Point<float> vowelChartPt (juce::Rectangle<float> box, float x, float y) { const auto p = vowel::chartToBox (x, y); return { box.getX() + p.x * box.getWidth(), box.getY() + p.y * box.getHeight() }; }
inline juce::Point<float> vowelChartAt (juce::Rectangle<float> box, juce::Point<float> m) { return vowel::boxToChart ((m.x - box.getX()) / juce::jmax (1.0f, box.getWidth()), (m.y - box.getY()) / juce::jmax (1.0f, box.getHeight())); }
// the chart: the trapezoid, its rows and columns, every named vowel (unrounded left of its dot, rounded right), vowel A and B and the way between them,
// and where the sound stands now (now: front / back, open, rounding; null: not shown). hot: 0 none, 1 A, 2 B (the handle under the mouse)
inline void drawVowelChart (juce::Graphics& g, juce::Rectangle<float> r, const Instrument& in, const float* now, int hot, bool full = true)
{
    const auto box = vowelChartBox (r);
    const auto acc = synfx::accent (synfx::kSource).a, accB = synfx::modColour(), ink = synfx::lcdInk(), quiet = synfx::scrMuted();
    juce::Path trap;
    trap.startNewSubPath (vowelChartPt (box, 0, 0)); trap.lineTo (vowelChartPt (box, 1, 0)); trap.lineTo (vowelChartPt (box, 1, 1)); trap.lineTo (vowelChartPt (box, 0, 1)); trap.closeSubPath();
    g.setGradientFill (juce::ColourGradient (acc.withAlpha (0.10f), box.getX(), box.getY(), accB.withAlpha (0.08f), box.getRight(), box.getBottom(), false));
    g.fillPath (trap);
    g.setColour (ink.withAlpha (0.55f)); g.strokePath (trap, juce::PathStrokeType (1.5f));
    g.setColour (ink.withAlpha (0.2f));
    for (float y : { 1.0f / 3.0f, 2.0f / 3.0f }) g.drawLine (juce::Line<float> (vowelChartPt (box, 0, y), vowelChartPt (box, 1, y)), 1.0f);
    g.drawLine (juce::Line<float> (vowelChartPt (box, 0.5f, 0), vowelChartPt (box, 0.5f, 1)), 1.0f);
    const float fs = juce::jlimit (10.5f, 16.0f, box.getHeight() * 0.07f), symW = fs * 1.4f;
    if (full)
    {
        g.setFont (uiFont (fs * 0.85f, false).withExtraKerningFactor (0.06f)); g.setColour (quiet);
        static const char* rows[] = { "CLOSE", "CLOSE-MID", "OPEN-MID", "OPEN" };
        for (int i = 0; i < 4; ++i)
        {
            const auto p = vowelChartPt (box, 0, (float) i / 3.0f);
            g.drawText (rows[i], juce::Rectangle<float> (r.getX() - 40.0f, p.y - 8.0f, p.x - r.getX() + 40.0f - symW - 10.0f, 16.0f), juce::Justification::centredRight, false);
        }
        static const char* cols[] = { "FRONT", "CENTRAL", "BACK" };
        for (int i = 0; i < 3; ++i)
        {
            const auto p = vowelChartPt (box, 0.5f * (float) i, 0);
            g.drawText (cols[i], juce::Rectangle<float> (p.x - 40.0f, p.y - fs - 10.0f, 80.0f, fs + 4.0f), juce::Justification::centred, false);
        }
    }
    // the named vowels
    const int nearA = vowel::nearest (in.vwX, in.vwY, in.vwRound), nearB = vowel::nearest (in.vwXB, in.vwYB, in.vwRoundB);
    g.setFont (uiFont (fs * 1.15f, false));
    const auto& nv = vowel::named();
    for (int i = 0; i < (int) nv.size(); ++i)
    {
        const auto& v = nv[(size_t) i];
        const auto p = vowelChartPt (box, v.x, v.y);
        const bool lit = i == nearA || i == nearB;
        g.setColour (lit ? ink : quiet.withAlpha (0.85f));
        g.fillEllipse (p.x - 2.8f, p.y - 2.8f, 5.6f, 5.6f);
        if (! full && ! lit) continue;
        const juce::String sym (juce::CharPointer_UTF8 (v.sym));
        const float w = symW;
        const auto tr = v.round > 0.5f ? juce::Rectangle<float> (p.x + 4.0f, p.y - fs, w, fs * 1.6f) : juce::Rectangle<float> (p.x - 4.0f - w, p.y - fs, w, fs * 1.6f);
        g.drawText (sym, tr, v.round > 0.5f ? juce::Justification::centredLeft : juce::Justification::centredRight, false);
    }
    // A, B and the way between them
    const auto pa = vowelChartPt (box, in.vwX, in.vwY), pb = vowelChartPt (box, in.vwXB, in.vwYB);
    {
        juce::Path way; way.startNewSubPath (pa); way.lineTo (pb);
        juce::Path dashed; const float dl[] = { 5.0f, 4.0f };
        juce::PathStrokeType (1.4f).createDashedStroke (dashed, way, dl, 2);
        g.setGradientFill (juce::ColourGradient (acc, pa.x, pa.y, accB, pb.x, pb.y, false));
        g.fillPath (dashed);
    }
    auto handleAt = [&] (juce::Point<float> p, juce::Colour c, const char* label, float rd, bool hotNow)
    {
        const float rad = hotNow ? 11.0f : 9.5f;
        g.setColour (c.withAlpha (0.22f)); g.fillEllipse (p.x - rad - 5.0f, p.y - rad - 5.0f, 2.0f * rad + 10.0f, 2.0f * rad + 10.0f);
        g.setColour (c); g.fillEllipse (p.x - rad, p.y - rad, 2.0f * rad, 2.0f * rad);
        g.setColour (juce::Colours::white.withAlpha (0.9f)); g.drawEllipse (p.x - rad, p.y - rad, 2.0f * rad, 2.0f * rad, 1.4f);
        if (rd > 0.02f)   // rounded lips: a ring around the handle, as full as the rounding
        {
            juce::Path arc; arc.addCentredArc (p.x, p.y, rad + 4.0f, rad + 4.0f, 0.0f, 0.0f, juce::MathConstants<float>::twoPi * juce::jlimit (0.0f, 1.0f, rd), true);
            g.setColour (c.brighter (0.4f)); g.strokePath (arc, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour (juce::Colours::white); g.setFont (uiFont (rad * 1.15f, true));
        g.drawText (label, juce::Rectangle<float> (p.x - rad, p.y - rad, 2.0f * rad, 2.0f * rad), juce::Justification::centred, false);
    };
    handleAt (pb, accB, "B", in.vwRoundB, hot == 2);
    handleAt (pa, acc, "A", in.vwRound, hot == 1);
    if (now != nullptr && now[0] >= 0.0f)
    {
        const auto p = vowelChartPt (box, now[0], now[1]);
        g.setColour (ink.withAlpha (0.18f)); g.fillEllipse (p.x - 12.0f, p.y - 12.0f, 24.0f, 24.0f);
        g.setColour (ink.withAlpha (0.35f)); g.fillEllipse (p.x - 7.0f, p.y - 7.0f, 14.0f, 14.0f);
        g.setColour (ink); g.fillEllipse (p.x - 4.0f, p.y - 4.0f, 8.0f, 8.0f);
    }
}
// which handle is at a point of the chart: 1 A, 2 B, 0 none
inline int vowelHandleAt (juce::Rectangle<float> r, const Instrument& in, juce::Point<float> m)
{
    const auto box = vowelChartBox (r);
    const float da = m.getDistanceFrom (vowelChartPt (box, in.vwX, in.vwY)), db = m.getDistanceFrom (vowelChartPt (box, in.vwXB, in.vwYB));
    if (juce::jmin (da, db) > 16.0f) return 0;
    return db < da ? 2 : 1;
}
// the movement: the chart without names, the way from A to B, the place now and where it was a moment ago (a fading trail)
inline void drawVowelMotion (juce::Graphics& g, juce::Rectangle<float> r, const Instrument& in, double t, const float* liveNow, int hot)
{
    float now[3]; vowelPlaceAt (in, t, now);
    if (liveNow != nullptr && liveNow[0] >= 0.0f) { now[0] = liveNow[0]; now[1] = liveNow[1]; now[2] = liveNow[2]; }
    drawVowelChart (g, r, in, nullptr, hot, false);
    const auto box = vowelChartBox (r);
    const auto ink = synfx::lcdInk();
    if (liveNow == nullptr || liveNow[0] < 0.0f)
        for (int k = 24; k >= 1; --k)   // the trail
        {
            float p[3]; vowelPlaceAt (in, juce::jmax (0.0, t - 0.018 * (double) k), p);
            const auto q = vowelChartPt (box, p[0], p[1]);
            const float a = 0.5f * (1.0f - (float) k / 25.0f), rad = 2.0f + 3.0f * (1.0f - (float) k / 25.0f);
            g.setColour (ink.withAlpha (a)); g.fillEllipse (q.x - rad, q.y - rad, 2.0f * rad, 2.0f * rad);
        }
    if (in.vwMotion == 1 || in.vwMotion == 2)   // arrows along the way
    {
        const auto pa = vowelChartPt (box, in.vwX, in.vwY), pb = vowelChartPt (box, in.vwXB, in.vwYB);
        const auto mid = pa + (pb - pa) * 0.5f;
        const float ang = std::atan2 (pb.y - pa.y, pb.x - pa.x);
        auto arrow = [&] (juce::Point<float> c, float a)
        {
            juce::Path ar; ar.startNewSubPath (-6.0f, -5.0f); ar.lineTo (3.0f, 0.0f); ar.lineTo (-6.0f, 5.0f);
            g.setColour (ink.withAlpha (0.85f)); g.strokePath (ar, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), juce::AffineTransform::rotation (a).translated (c));
        };
        if (pa.getDistanceFrom (pb) > 30.0f)
        {
            arrow (mid + juce::Point<float> (std::cos (ang), std::sin (ang)) * 10.0f + juce::Point<float> (-std::sin (ang), std::cos (ang)) * (in.vwMotion == 2 ? 8.0f : 0.0f), ang);
            if (in.vwMotion == 2) arrow (mid - juce::Point<float> (std::cos (ang), std::sin (ang)) * 10.0f - juce::Point<float> (-std::sin (ang), std::cos (ang)) * 8.0f, ang + juce::MathConstants<float>::pi);
        }
    }
    const auto p = vowelChartPt (box, now[0], now[1]);
    g.setColour (ink.withAlpha (0.2f)); g.fillEllipse (p.x - 13.0f, p.y - 13.0f, 26.0f, 26.0f);
    g.setColour (ink); g.fillEllipse (p.x - 5.0f, p.y - 5.0f, 10.0f, 10.0f);
    g.setFont (uiFont (13.0f, true));
    g.drawText (vowelSym (now[0], now[1], now[2]), juce::Rectangle<float> (p.x + 8.0f, p.y - 22.0f, 40.0f, 16.0f), juce::Justification::centredLeft, false);
}
//---- the mouth (VOICE, 0.3.254): the throat from the side (the face looks left). Every part is a handle: the tongue and its tip, the lips, the teeth, the jaw, the
// palate, the way to the nose, the throat, the larynx and the vocal folds
enum MouthPart { MpNone = 0, MpTongue, MpTip, MpLips, MpTeeth, MpJaw, MpPalate, MpNose, MpThroat, MpLarynx, MpGlottis, kMouthParts };
inline const char* mouthPartName (int p) { static const char* n[] = { "", "TONGUE", "TIP", "LIPS", "TEETH", "JAW", "PALATE", "NOSE", "THROAT", "LARYNX", "GLOTTIS" }; return n[juce::jlimit (0, kMouthParts - 1, p)]; }
// what the handles set (b: the tongue and the rounding of vowel B instead of A)
struct MouthVals
{
    float x = 0, y = 0, round = 0, lip = 0, jaw = 0, tip = 0, teeth = 0, palate = 0, nasal = 0, throat = 0, shift = 0, breath = 0, tension = 0;
    static MouthVals of (const Instrument& i, bool b)
    {
        MouthVals v;
        v.x = b ? i.vwXB : i.vwX; v.y = b ? i.vwYB : i.vwY; v.round = b ? i.vwRoundB : i.vwRound;
        v.lip = i.vwLip; v.jaw = i.vwJaw; v.tip = i.vwTip; v.teeth = i.vwTeeth; v.palate = i.vwPalate; v.nasal = i.vwNasal; v.throat = i.vwThroat;
        v.shift = i.vwShift; v.breath = i.vwBreath; v.tension = i.vwTension;
        return v;
    }
};
// set the values of one part (the others stay as they are)
inline void mouthPut (Instrument& i, int part, bool b, const MouthVals& v)
{
    auto uni = [] (float a) { return juce::jlimit (0.0f, 1.0f, std::round (a * 100.0f) / 100.0f); };
    auto bi = [] (float a) { return juce::jlimit (-1.0f, 1.0f, std::round (a * 100.0f) / 100.0f); };
    auto fine = [] (float a) { return juce::jlimit (0.0f, 1.0f, std::round (a * 1000.0f) / 1000.0f); };
    switch (part)
    {
        case MpTongue:  (b ? i.vwXB : i.vwX) = fine (v.x); (b ? i.vwYB : i.vwY) = fine (v.y); break;
        case MpTip:     i.vwTip = uni (v.tip); break;
        case MpLips:    (b ? i.vwRoundB : i.vwRound) = uni (v.round); i.vwLip = bi (v.lip); break;
        case MpTeeth:   i.vwTeeth = uni (v.teeth); break;
        case MpJaw:     i.vwJaw = bi (v.jaw); break;
        case MpPalate:  i.vwPalate = bi (v.palate); break;
        case MpNose:    i.vwNasal = uni (v.nasal); break;
        case MpThroat:  i.vwThroat = bi (v.throat); break;
        case MpLarynx:  i.vwShift = juce::jlimit (-12.0f, 12.0f, std::round (v.shift * 10.0f) / 10.0f); break;
        case MpGlottis: i.vwBreath = uni (v.breath); i.vwTension = uni (v.tension); break;
        default: break;
    }
}
// a drag of a part: dx to the right, up upwards (parts of the head's size); from: the values at the start of the drag
inline void mouthDrag (Instrument& i, int part, bool b, const MouthVals& from, float dx, float up)
{
    MouthVals v = from;
    switch (part)
    {
        case MpTongue:  v.x += dx / 0.30f; v.y -= up / 0.15f; break;
        case MpTip:     v.tip += up / 0.075f; break;
        case MpLips:    v.round -= dx / 0.10f; v.lip -= up / 0.07f; break;
        case MpTeeth:   v.teeth += up / 0.12f; break;
        case MpJaw:     v.jaw -= up / 0.08f; break;
        case MpPalate:  v.palate += up / 0.06f; break;
        case MpNose:    v.nasal -= up / 0.10f; break;
        case MpThroat:  v.throat += dx / 0.06f; break;
        case MpLarynx:  v.shift += up * 150.0f; break;
        case MpGlottis: v.breath += dx / 0.25f; v.tension += up / 0.25f; break;
        default: return;
    }
    mouthPut (i, part, b, v);
}
inline void mouthWheel (Instrument& i, int part, bool b, float step)
{
    MouthVals v = MouthVals::of (i, b);
    switch (part)
    {
        case MpTongue:  v.y -= 0.04f * step; break;
        case MpTip:     v.tip += 0.04f * step; break;
        case MpLips:    v.lip += 0.08f * step; break;
        case MpTeeth:   v.teeth += 0.04f * step; break;
        case MpJaw:     v.jaw += 0.08f * step; break;
        case MpPalate:  v.palate += 0.08f * step; break;
        case MpNose:    v.nasal += 0.04f * step; break;
        case MpThroat:  v.throat += 0.08f * step; break;
        case MpLarynx:  v.shift += 0.5f * step; break;
        case MpGlottis: v.breath += 0.04f * step; break;
        default: return;
    }
    mouthPut (i, part, b, v);
}
inline bool mouthChanged (const Instrument& i, int part, bool b)
{
    static const Instrument def;
    const auto v = MouthVals::of (i, b), d = MouthVals::of (def, b);
    switch (part)
    {
        case MpTongue:  return true;
        case MpTip:     return v.tip != d.tip;
        case MpLips:    return v.lip != d.lip || v.round != d.round;
        case MpTeeth:   return v.teeth != d.teeth;
        case MpJaw:     return v.jaw != d.jaw;
        case MpPalate:  return v.palate != d.palate;
        case MpNose:    return v.nasal != d.nasal;
        case MpThroat:  return v.throat != d.throat;
        case MpLarynx:  return v.shift != d.shift;
        case MpGlottis: return v.breath != d.breath || v.tension != d.tension;
        default: return false;
    }
}
// the name and the values of a part, for the label at the mouse
inline juce::String mouthText (const Instrument& i, int part, bool b)
{
    const auto v = MouthVals::of (i, b);
    const juce::String dot (juce::CharPointer_UTF8 (" \xc2\xb7 "));
    auto pc = [] (float a) { return juce::String (juce::roundToInt (a * 100.0f)) + " %"; };
    auto two = [&pc] (float a, const char* lo, const char* hi) { return std::abs (a) < 0.005f ? juce::String ("neutral") : juce::String (a < 0.0f ? lo : hi) + " " + pc (std::abs (a)); };
    switch (part)
    {
        case MpTongue:  return i.vwMotion == 3 ? juce::String ("Tongue: Talk chooses the vowels") : juce::String ("Tongue ") + (b ? "B " : "A ") + vowelSym (v.x, v.y, v.round) + dot + "back " + pc (v.x) + dot + "open " + pc (v.y);
        case MpTip:     return "Tongue tip: " + (v.tip < 0.005f ? juce::String ("flat") : "curled up " + pc (v.tip));
        case MpLips:    return "Lips: " + two (v.lip, "closed", "open") + dot + "round " + pc (v.round);
        case MpTeeth:   return "Teeth: hiss " + pc (v.teeth);
        case MpJaw:     return "Jaw: " + two (v.jaw, "clenched", "dropped");
        case MpPalate:  return "Palate: " + two (v.palate, "flat", "arched");
        case MpNose:    return "Nose: " + (v.nasal < 0.005f ? juce::String ("closed") : "open " + pc (v.nasal));
        case MpThroat:  return "Throat: " + two (v.throat, "squeezed", "wide");
        case MpLarynx:  return juce::String ("Larynx: shift ") + (v.shift > 0.0f ? "+" : "") + juce::String (v.shift, 1) + " st";
        case MpGlottis: return "Vocal folds: breath " + pc (v.breath) + dot + "tension " + pc (v.tension);
        default: return {};
    }
}
inline juce::String mouthTip (int part)
{
    static const char* t[] = {
        "The mouth from the side: drag its parts. A | B at the top chooses which vowel the tongue and the rounding belong to. Shift: fine. Double-click a part: back to its default. The wheel over a part turns it, elsewhere it turns Morph.",
        "The tongue: drag it to the front or the back and up or down; it chooses the vowel (A or B: the switch at the top).",
        "The tip of the tongue: drag up to curl it behind the teeth, an \"r\".",
        "The lips: up and down closes or opens them (nearly closed: \"m\", muffled), to the left rounds them (\"oo\").",
        "The teeth: drag up for air that hisses between them, an \"s\".",
        "The jaw: drag down to drop it (more open, brighter), up to clench it.",
        "The palate: drag up for a high, arched roof (a bigger mouth, darker), down for a flat one (thin, bright).",
        "The soft palate: drag down to open the way to the nose: a nasal voice, \"n\" and \"ng\".",
        "The throat: drag to the right to widen it (a yawn, dark), to the left to squeeze it (a twang, like a cartoon voice).",
        "The larynx: drag up for a smaller head (child, cartoon), down for a larger one (giant, monk): Shift, every formant together.",
        "The vocal folds: across = Breath, up = Tension." };
    return juce::String (t[juce::jlimit (0, kMouthParts - 1, part)]) + (part > 0 ? " Shift: fine. Double-click: default." : "");
}
// where everything stands in the picture
struct MouthGeo
{
    float side = 1.0f, ox = 0.0f, oy = 0.0f;
    float x = 0, y = 0, rd = 0;                                  // the vowel shown
    float jaw = 0, lipX = 0, lipUp = 0, lipLo = 0, arch = 0, thr = 0, gv = 0, nasal = 0, curl = 0;
    juce::Point<float> tip, velum;                               // (in head units)
    MouthGeo (juce::Rectangle<float> r, const Instrument& in, const float* pl)
    {
        side = juce::jmax (40.0f, juce::jmin (r.getWidth() / 0.84f, r.getHeight() / 0.74f));
        ox = r.getCentreX() - 0.47f * side; oy = r.getY() + 0.5f * (r.getHeight() - 0.74f * side) - 0.23f * side;
        x = juce::jlimit (0.0f, 1.0f, pl[0]); y = juce::jlimit (0.0f, 1.0f, pl[1]); rd = juce::jlimit (0.0f, 1.0f, pl[2]);
        auto bi = [] (float a) { return juce::jlimit (-1.0f, 1.0f, a); };
        const float lip = bi (in.vwLip), jw = bi (in.vwJaw);
        jaw = juce::jmax (-0.016f, 0.07f * y + (jw > 0.0f ? 0.055f : 0.05f) * jw);
        const float close = lip < 0.0f ? 1.0f + 0.92f * lip : 1.0f;
        const float gap = juce::jmax (0.003f, (0.014f + 0.05f * y) * (1.0f - 0.55f * rd) * close + 0.045f * juce::jmax (0.0f, lip));
        lipX = 0.17f - 0.035f * rd; lipUp = 0.464f - gap * 0.12f; lipLo = 0.464f + gap * 0.88f + juce::jmax (-0.004f, jaw * 0.35f * close);
        const float pa = bi (in.vwPalate); arch = pa > 0.0f ? 0.042f * pa : 0.026f * pa;
        thr = 0.045f * bi (in.vwThroat);
        gv = 0.885f - 0.0035f * juce::jlimit (-12.0f, 12.0f, in.vwShift);
        nasal = juce::jlimit (0.0f, 1.0f, in.vwNasal); curl = juce::jlimit (0.0f, 1.0f, in.vwTip);
        const juce::Point<float> flat (0.238f, 0.502f + jaw * 0.9f), up (0.285f, 0.437f + jaw * 0.25f - arch * 0.4f);
        tip = flat + (up - flat) * curl;
        velum = juce::Point<float> (0.655f, 0.412f) + juce::Point<float> (-0.05f, 0.085f) * nasal;
    }
    juce::Point<float> P (float u, float v) const { return { ox + u * side, oy + v * side }; }
    juce::Point<float> P (juce::Point<float> p) const { return P (p.x, p.y); }
    juce::Point<float> at (int part) const
    {
        switch (part)
        {
            case MpTongue:  return P (0.30f + 0.30f * x, 0.415f + 0.15f * y + 0.055f);
            case MpTip:     return P (tip);
            case MpLips:    return P (lipX - 0.012f, lipLo + 0.018f);
            case MpTeeth:   return P (0.216f, 0.436f);
            case MpJaw:     return P (0.285f, 0.697f + jaw);
            case MpPalate:  return P (0.385f, 0.382f - 1.05f * arch);
            case MpNose:    return P (velum);
            case MpThroat:  return P (0.6875f + 0.75f * thr, 0.631f);
            case MpLarynx:  return P (0.520f, gv + 0.005f);
            case MpGlottis: return P (0.622f, gv);
            default: return {};
        }
    }
    // the upper side of a tongue that stands at a place of the chart; plain: without the curled tip and the jaw (the faint ones for reference)
    juce::Path tongue (float tx, float ty, bool plain) const
    {
        const float jw = plain ? 0.07f * ty : jaw, sq = plain ? 0.0f : 0.6f * juce::jmin (0.0f, thr), k = plain ? 0.0f : curl;
        const auto tp = plain ? juce::Point<float> (0.238f, 0.502f + jw * 0.9f) : tip;
        const juce::Point<float> top (0.30f + 0.30f * tx, 0.415f + 0.15f * ty);
        juce::Point<float> c1 (0.24f + 0.10f * tx, 0.47f + 0.05f * ty - 0.03f * (1.0f - tx));
        c1 = c1 + (tp + juce::Point<float> (0.035f, 0.10f) - c1) * k;   // (curled up: a hollow behind the tip)
        juce::Path t;
        t.startNewSubPath (P (tp));
        t.cubicTo (P (c1), P (top.x - 0.08f * (1.0f - 0.6f * k), top.y + 0.03f * k), P (top));
        t.cubicTo (P (top.x + 0.09f, top.y), P (0.62f + 0.04f * tx + sq, 0.55f + 0.06f * ty), P (0.585f + 0.06f * tx + sq, 0.79f));
        return t;
    }
    juce::Path body() const
    {
        juce::Path b (tongue (x, y, false));
        b.quadraticTo (P (0.48f, 0.80f), P (0.40f, 0.745f + 0.5f * jaw));
        b.quadraticTo (P (0.27f, 0.66f + jaw), P (0.255f, 0.575f + jaw));
        b.quadraticTo (P (0.245f, 0.545f + jaw), P (tip.x + 0.012f, tip.y + 0.018f));
        b.closeSubPath();
        return b;
    }
    int hit (juce::Point<float> m) const
    {
        int best = MpNone; float bd = juce::jlimit (12.0f, 24.0f, side * 0.048f);
        for (int p = 1; p < kMouthParts; ++p) { const float d = m.getDistanceFrom (at (p)); if (d < bd) { bd = d; best = p; } }
        if (best == MpNone && body().contains (m)) best = MpTongue;
        return best;
    }
    // the switch between vowel A and B (0 A, 1 B)
    juce::Rectangle<float> chip (int k) const
    {
        const float w = side > 330.0f ? 52.0f : 24.0f, h = juce::jlimit (16.0f, 22.0f, side * 0.048f);
        const auto p = P (0.635f, 0.238f);
        return { p.x + (float) k * w, p.y, w, h };
    }
};
inline void drawVowelHead (juce::Graphics& g, juce::Rectangle<float> r, const Instrument& in, const float* place, int hot, bool editB)
{
    const MouthGeo m (r, in, place);
    const float side = m.side, jaw = m.jaw, a = m.arch, th = m.thr;
    auto P = [&m] (float u, float v) { return m.P (u, v); };
    const auto acc = synfx::accent (synfx::kSource).a, accB = synfx::modColour(), ink = synfx::lcdInk(), quiet = synfx::scrMuted(), line = synfx::scrLine().brighter (0.5f);
    const juce::PathStrokeType thin (1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), mid (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    // the head: it fades out above the nose
    juce::Path head;
    head.startNewSubPath (P (0.25f, 0.22f));
    head.cubicTo (P (0.24f, 0.27f), P (0.20f, 0.31f), P (0.12f, 0.38f));        // nose
    head.lineTo (P (0.185f, 0.412f));
    head.cubicTo (P (0.18f, 0.425f), P (m.lipX + 0.004f, 0.43f), P (m.lipX + 0.004f, m.lipUp - 0.028f));
    head.startNewSubPath (P (m.lipX + 0.008f, m.lipLo + 0.030f));
    head.cubicTo (P (0.205f, m.lipLo + 0.045f), P (0.21f, 0.54f + jaw), P (0.20f, 0.575f + jaw));
    head.cubicTo (P (0.19f, 0.64f + jaw), P (0.23f, 0.69f + jaw), P (0.30f, 0.70f + jaw));   // chin
    head.cubicTo (P (0.36f, 0.71f + jaw), P (0.40f, 0.78f), P (0.415f, m.gv - 0.055f));       // throat
    head.quadraticTo (P (0.385f, m.gv + 0.005f), P (0.425f, m.gv + 0.05f));                   // the bump of the larynx
    head.lineTo (P (0.43f, 1.0f));
    head.startNewSubPath (P (0.93f, 0.28f));
    head.quadraticTo (P (0.955f, 0.36f), P (0.94f, 0.44f));                                    // the back of the head
    head.cubicTo (P (0.92f, 0.58f), P (0.80f, 0.66f), P (0.78f, 1.0f));
    g.setGradientFill (juce::ColourGradient (line.withAlpha (0.0f), 0.0f, P (0.0f, 0.225f).y, line, 0.0f, P (0.0f, 0.33f).y, false));
    g.strokePath (head, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    // the nose: the passage over the palate; it lights up as the soft palate opens it
    {
        juce::Path nose;
        nose.startNewSubPath (P (0.178f, 0.398f));
        nose.cubicTo (P (0.20f, 0.335f), P (0.30f, 0.275f), P (0.45f, 0.278f));
        nose.cubicTo (P (0.58f, 0.282f), P (0.66f, 0.315f), P (0.668f, 0.405f));
        nose.lineTo (P (m.velum.x, m.velum.y - 0.008f));
        nose.quadraticTo (P (0.61f, 0.385f - 0.2f * a), P (0.55f, 0.372f - 0.3f * a));
        nose.cubicTo (P (0.52f, 0.357f - 0.7f * a), P (0.49f, 0.356f - 0.9f * a), P (0.46f, 0.355f - a));
        nose.cubicTo (P (0.34f, 0.350f - 1.3f * a), P (0.26f, 0.378f - a), P (0.208f, 0.412f));
        nose.closeSubPath();
        g.setColour (m.nasal > 0.0f ? acc.withAlpha (0.08f + 0.30f * m.nasal) : quiet.withAlpha (0.07f)); g.fillPath (nose);
        g.setColour (line.withAlpha (0.55f)); g.strokePath (nose, thin);
        if (m.nasal > 0.02f)   // the air that leaves through it
        {
            juce::Path air; air.startNewSubPath (P (0.635f, 0.43f)); air.cubicTo (P (0.63f, 0.32f), P (0.42f, 0.28f), P (0.21f, 0.375f)); air.lineTo (P (0.15f, 0.425f));
            juce::Path dashed; const float dl[] = { 5.0f, 5.0f };
            juce::PathStrokeType (1.6f).createDashedStroke (dashed, air, dl, 2);
            g.setColour (acc.brighter (0.4f).withAlpha (0.25f + 0.65f * m.nasal)); g.fillPath (dashed);
        }
    }
    // the hard palate, the soft palate and the back of the throat
    juce::Path pal;
    pal.startNewSubPath (P (0.226f, 0.455f));
    pal.cubicTo (P (0.26f, 0.405f - a), P (0.34f, 0.375f - 1.3f * a), P (0.46f, 0.38f - a));
    pal.cubicTo (P (0.49f, 0.381f - 0.9f * a), P (0.52f, 0.384f - 0.6f * a), P (0.55f, 0.392f - 0.3f * a));
    g.setColour (line); g.strokePath (pal, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    juce::Path soft;
    soft.startNewSubPath (P (0.55f, 0.392f - 0.3f * a)); soft.quadraticTo (P (0.61f, 0.400f - 0.1f * a), m.P (m.velum));
    g.setColour (line.interpolatedWith (acc, 0.25f + 0.5f * m.nasal)); g.strokePath (soft, juce::PathStrokeType (juce::jmax (4.0f, side * 0.016f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    juce::Path wall;
    wall.startNewSubPath (P (0.668f, 0.405f));
    wall.cubicTo (P (0.70f + th, 0.52f), P (0.69f + th, 0.72f), P (0.665f, m.gv + 0.04f)); wall.lineTo (P (0.665f, 1.0f));
    g.setColour (line); g.strokePath (wall, mid);
    juce::Path front;   // the front of the windpipe, under the tongue
    front.startNewSubPath (P (0.585f + 0.06f * m.x + 0.6f * juce::jmin (0.0f, th), 0.79f)); front.quadraticTo (P (0.575f, m.gv - 0.05f), P (0.578f, m.gv)); front.lineTo (P (0.583f, 1.0f));
    g.strokePath (front, thin);
    // the larynx: the shield in front of the vocal folds
    {
        juce::Path sh;
        sh.startNewSubPath (P (0.49f, m.gv - 0.035f)); sh.lineTo (P (0.565f, m.gv - 0.05f)); sh.lineTo (P (0.565f, m.gv + 0.045f)); sh.lineTo (P (0.505f, m.gv + 0.04f)); sh.closeSubPath();
        sh = sh.createPathWithRoundedCorners (side * 0.018f);
        g.setColour (quiet.withAlpha (0.16f)); g.fillPath (sh); g.setColour (line.withAlpha (0.7f)); g.strokePath (sh, thin);
    }
    // the faint tongues of i, e, (open) e and a
    static const float ref[4] = { 0.0f, 0.333f, 0.667f, 1.0f };
    for (int k = 0; k < 4; ++k)
    {
        juce::Path dashed; const float dl[] = { 4.0f, 5.0f };
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, m.tongue (0.0f, ref[k], true), dl, 2);
        g.setColour (acc.withRotatedHue (0.12f * (float) k - 0.15f).withAlpha (0.28f)); g.fillPath (dashed);
    }
    // the tongue
    {
        const auto b = m.body();
        g.setGradientFill (juce::ColourGradient (acc.withAlpha (hot == MpTongue ? 0.75f : 0.6f), P (0.4f, 0.42f).x, P (0.4f, 0.42f).y, acc.withAlpha (0.10f), P (0.4f, 0.8f).x, P (0.4f, 0.8f).y, false));
        g.fillPath (b);
        g.setColour (acc.brighter (0.3f)); g.strokePath (m.tongue (m.x, m.y, false), juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    // the teeth, and the air that hisses between them
    const float hiss = juce::jlimit (0.0f, 1.0f, in.vwTeeth);
    g.setColour (ink.withAlpha (0.75f));
    const float tw = 0.013f * side, thh = 0.030f * side;
    g.fillRoundedRectangle (P (0.210f, 0.447f).x, P (0.210f, 0.447f).y, tw, thh * (0.85f + 0.15f * hiss), 2.0f);
    g.fillRoundedRectangle (P (0.212f, 0.484f + jaw * 0.85f).x, P (0.212f, 0.484f + jaw * 0.85f).y, tw, thh, 2.0f);
    if (hiss > 0.0f)
        for (int k = -1; k <= 1; ++k)
        {
            const float v0 = 0.5f * (m.lipUp + m.lipLo);
            juce::Path s; s.startNewSubPath (P (0.20f, v0)); s.lineTo (P (m.lipX - 0.03f - 0.075f * hiss, v0 + 0.03f * (float) k * (0.5f + hiss)));
            juce::Path dashed; const float dl[] = { 3.0f, 3.0f };
            juce::PathStrokeType (1.6f).createDashedStroke (dashed, s, dl, 2);
            g.setColour (ink.withAlpha (0.25f + 0.6f * hiss)); g.fillPath (dashed);
        }
    // the lips
    {
        auto lip = [&] (float v, bool upper)
        {
            const float w = 0.036f * side, h = 0.026f * side;
            const auto c = P (m.lipX + 0.010f, upper ? v - 0.013f : v + 0.013f);
            juce::Path e; e.addEllipse (-w * 0.5f, -h * 0.5f, w, h);
            e.applyTransform (juce::AffineTransform::rotation (upper ? -0.35f : 0.35f).translated (c.x, c.y));
            g.setColour (acc.interpolatedWith (ink, 0.35f).withAlpha (hot == MpLips ? 0.95f : 0.7f)); g.fillPath (e);
        };
        lip (m.lipUp, true); lip (m.lipLo, false);
    }
    // the vocal folds: they close more with Tension, the breath goes through between them
    {
        const auto gc = P (0.622f, m.gv);
        const float gap = side * (0.004f + 0.02f * juce::jlimit (0.0f, 1.0f, in.vwBreath) + (in.vwSource == 3 ? 0.02f : 0.0f)) * (1.2f - 0.6f * in.vwTension);
        g.setColour (ink.withAlpha (0.85f));
        g.drawLine (gc.x - side * 0.038f, gc.y - gap, gc.x + side * 0.035f, gc.y - gap * 0.3f, 2.2f);
        g.drawLine (gc.x - side * 0.038f, gc.y + gap, gc.x + side * 0.035f, gc.y + gap * 0.3f, 2.2f);
    }
    // the handles, filled once they differ from the default
    const bool names = side > 300.0f;
    const auto dark = juce::Colour (0xff10141c);
    const auto nameFont = uiFont (juce::jlimit (9.0f, 11.0f, side * 0.024f), false).withExtraKerningFactor (0.08f);
    for (int p = 1; p < kMouthParts; ++p)
    {
        const auto c = m.at (p);
        const bool on = p == hot, changed = mouthChanged (in, p, editB);
        const auto col = editB && (p == MpTongue || p == MpLips) ? accB : acc;
        const float rad = p == MpTongue ? juce::jlimit (10.0f, 15.0f, side * 0.03f) : (on ? 7.5f : 5.5f) * juce::jlimit (0.7f, 1.0f, side / 420.0f);
        if (on) { g.setColour (col.withAlpha (0.3f)); g.fillEllipse (c.x - rad - 6.0f, c.y - rad - 6.0f, 2.0f * rad + 12.0f, 2.0f * rad + 12.0f); }
        g.setColour (changed ? col : dark.withAlpha (0.85f)); g.fillEllipse (c.x - rad, c.y - rad, 2.0f * rad, 2.0f * rad);
        g.setColour (on ? juce::Colours::white : changed ? juce::Colours::white.withAlpha (0.85f) : col.brighter (0.3f)); g.drawEllipse (c.x - rad, c.y - rad, 2.0f * rad, 2.0f * rad, on ? 1.8f : 1.5f);
        if (p == MpTongue)
        {
            g.setColour (juce::Colours::white); g.setFont (uiFont (rad * 1.25f, true));
            const auto sym = vowelSym (m.x, m.y, m.rd);
            g.drawText (sym.substring (1, sym.length() - 1), juce::Rectangle<float> (c.x - rad, c.y - rad, 2.0f * rad, 2.0f * rad), juce::Justification::centred, false);
        }
        else if (names && ! on)
        {
            const juce::String n = mouthPartName (p);
            g.setFont (nameFont); g.setColour (quiet);
            auto left = [&] (juce::Point<float> q) { g.drawText (n, juce::Rectangle<float> (q.x - 80.0f, q.y - 7.0f, 80.0f, 14.0f), juce::Justification::centredRight, false); };
            auto right = [&] (juce::Point<float> q) { g.drawText (n, juce::Rectangle<float> (q.x, q.y - 7.0f, 80.0f, 14.0f), juce::Justification::centredLeft, false); };
            switch (p)
            {
                case MpLips: left (c.translated (-14.0f, 5.0f)); break;
                case MpTeeth:   // (a line to its name, outside the face)
                {
                    const auto q = P (0.125f, 0.440f);
                    g.setColour (quiet.withAlpha (0.4f)); g.drawLine (q.x + 3.0f, q.y, c.x - 7.0f, c.y, 1.0f);
                    g.setColour (quiet); left (q);
                    break;
                }
                case MpTip: g.setColour (ink.withAlpha (0.75f)); right (c.translated (-2.0f - 26.0f * m.curl, 15.0f)); break;
                case MpPalate: g.drawText (n, juce::Rectangle<float> (c.x - 40.0f, c.y - 22.0f, 80.0f, 14.0f), juce::Justification::centred, false); break;
                case MpNose: right (P (0.695f, m.velum.y)); break;
                case MpThroat: right (c.translated (13.0f, 0.0f)); break;
                case MpGlottis: right (c.translated (0.055f * side, 0.0f)); break;
                case MpJaw: left (c.translated (-12.0f, 6.0f)); break;
                case MpLarynx: left (P (0.390f, m.gv)); break;
                default: break;
            }
        }
    }
    // vowel A or B
    if (in.vwMotion != 3)
        for (int k = 0; k < 2; ++k)
        {
            const auto c = m.chip (k);
            const bool on = (k == 1) == editB;
            const auto col = k == 1 ? accB : acc;
            g.setColour (on ? col : dark.withAlpha (0.55f)); g.fillRoundedRectangle (c.reduced (1.0f), c.getHeight() * 0.35f);
            g.setColour (on ? col.brighter (0.4f) : line.withAlpha (0.6f)); g.drawRoundedRectangle (c.reduced (1.0f), c.getHeight() * 0.35f, 1.0f);
            g.setColour (on ? juce::Colours::white : quiet); g.setFont (uiFont (juce::jlimit (9.5f, 12.0f, c.getHeight() * 0.6f), true));
            g.drawText (juce::String (k == 0 ? "A" : "B") + (c.getWidth() > 40.0f ? "  " + (k == 0 ? vowelSymA (in) : vowelSymB (in)) : juce::String()), c, juce::Justification::centred, false);
        }
    // the part under the mouse: its name and values
    if (hot != MpNone)
    {
        const auto font = uiFont (12.0f, true);
        const auto s = mouthText (in, hot, editB);
        const float w = juce::GlyphArrangement::getStringWidth (font, s) + 20.0f, h = 22.0f;
        const auto c = m.at (hot);
        auto box = juce::Rectangle<float> (w, h).withCentre ({ c.x, c.y + (c.y < r.getY() + 60.0f ? 34.0f : -32.0f) });
        const auto lim = r.reduced (juce::jmin (r.getWidth() * 0.06f, juce::jmax (0.0f, (r.getWidth() - w) * 0.5f)), 3.0f);
        box.setX (juce::jlimit (lim.getX(), juce::jmax (lim.getX(), lim.getRight() - w), box.getX()));
        g.setColour (dark.withAlpha (0.93f)); g.fillRoundedRectangle (box, 6.0f);
        g.setColour ((editB && (hot == MpTongue || hot == MpLips) ? accB : acc).withAlpha (0.9f)); g.drawRoundedRectangle (box, 6.0f, 1.2f);
        g.setColour (juce::Colours::white); g.setFont (font); g.drawText (s, box, juce::Justification::centred, false);
    }
}
} // namespace synscr
} // namespace tk
