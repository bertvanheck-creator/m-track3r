#pragma once
#include "Panels.h"
#include "Look.h"
#include "Config.h"
#include "AnalogPresets.h"
#include "SynthSkin.h"
#include <complex>

// The look of the analog synth page (0.3.72+): a front panel with coloured sections, big knobs with a scale, glyph selectors,
// a filter-response display and the signal path. Since 0.3.163 every synth page wears the colours of the effect panels (SynthSkin.h).
namespace tk
{
namespace vaui
{
constexpr float kDesignW = 1730.0f, kDesignH = 542.0f;   // the panel is laid out in these units and scaled to the width of the page
constexpr float kKnobW = 68.0f, kKnobH = 90.0f, kTitleH = 18.0f, kPadY = 6.0f, kSelH = 26.0f;

inline juce::Colour col (uint32_t v) { return juce::Colour (v); }

// 0.3.213: the name a setting shows (the short names of the old small dials written out; the control keeps its own name)
inline juce::String niceName (const juce::String& n)
{
    static const std::vector<std::pair<const char*, const char*>> m {
        { "Brt env", "Bright env" }, { "Downsamp", "Downsample" }, { "Key>Brt", "Key \xe2\x86\x92 bright" }, { "Key>Pos", "Key \xe2\x86\x92 position" },
        { "Vol>Brt", "Velocity \xe2\x86\x92 bright" }, { "Vol>Pos", "Velocity \xe2\x86\x92 position" }, { "Mrph env", "Morph env" }, { "Pan odd/ev", "Pan odd/even" },
        { "Rand ph", "Random phase" }, { "Shim rate", "Shimmer rate" }, { "Wan rate", "Wander rate" }, { "Level jit", "Level jitter" }, { "Pitch jit", "Pitch jitter" },
        { "Size jit", "Size jitter" }, { "Time jit", "Time jitter" }, { "Tone jit", "Tone jitter" }, { "Peak amt", "Peak amount" },
        { "A > B", "FM 1 \xe2\x86\x92 2" }, { "B > A", "FM 2 \xe2\x86\x92 1" }, { "Key", "Key follow" }, { "Vel", "Velocity" }, { "Env key", "Key \xe2\x86\x92 env time" }, { "PULSE W.", "PULSE WIDTH" }, { "PULSE W. 2", "PULSE WIDTH 2" } };
    for (const auto& p : m) if (n == p.first) return juce::String (juce::CharPointer_UTF8 (p.second));
    return n;
}

struct Style
{
    juce::Colour fill, fill2, text, knob, knobRim, arc, pointer, selOn, selOnText, selOff, selOffText, rim;
    int hue = 0;   // the colours of the section (synfx)
};

// 0 oscillators and the rest, 1 filter, 2 amplifier, 3 character, 4 display, 5 modulation (synfx)
inline Style fxStyle (int k)
{
    const auto a = synfx::accent (k);
    Style s;
    s.fill = synfx::body(); s.fill2 = synfx::well(); s.text = synfx::ink(); s.knob = synfx::well(); s.knobRim = synfx::edge(); s.arc = a.b; s.pointer = fxui::ink();
    s.selOn = a.b; s.selOnText = synfx::onLit(); s.selOff = synfx::edge(); s.selOffText = synfx::ink(); s.rim = synfx::edge(); s.hue = k;
    return s;
}

inline const Style& style (int k)
{
    static Style st[synfx::kHues] = { fxStyle (0), fxStyle (1), fxStyle (2), fxStyle (3), fxStyle (4), fxStyle (5) };
    static int built = synfx::skinStamp();
    if (built != synfx::skinStamp()) { for (int i = 0; i < synfx::kHues; ++i) st[i] = fxStyle (i); built = synfx::skinStamp(); }   // (a look was chosen: the colours are made again, in place)
    return st[juce::jlimit (0, synfx::kHues - 1, k)];
}

// the colours around the controls
struct Frame { juce::Colour page, bar, text, title, pathBack, pathText, pathDim, chipOn, chipOff, chipOnLine, chipOffLine, chipArrow; };
inline Frame frame()
{
    return { synfx::page(), synfx::body(), synfx::ink(), synfx::accent (synfx::kFilter).a, synfx::well(), synfx::ink(), synfx::muted(),
             synfx::plate(), synfx::well(), synfx::accent (synfx::kFilter).a, synfx::edge(), synfx::muted() };
}

inline juce::String shortNum (double v)
{
    const double a = std::abs (v);
    if (a >= 10000.0) return juce::String (v / 1000.0, 0) + "k";
    if (a >= 1000.0) return juce::String (v / 1000.0, 1) + "k";
    if (std::abs (v - std::round (v)) < 1.0e-6) return juce::String ((int) std::lround (v));
    return juce::String (v, a < 1.0 ? 2 : 1);
}

// ------------------------------------------------------------------ the knob
struct KnobLook : public juce::LookAndFeel_V4
{
    static constexpr float kDialScale = 0.88f;   // 0.3.133: the dial (ring and body) is a bit smaller than its cell: the picture above the panel took twice the height, the panel has less room
    // The value sits in a box under the dial (0.3.123: a real text box of the slider, so a click on the number types a value, on every page of the synth)
    static juce::Rectangle<float> valueBoxOf (float w, float h)
    {
        const float sc = h / kKnobH;
        return { w * 0.5f - juce::jmin (w * 0.5f - 6.0f, 27.0f * sc), 64.0f * sc, juce::jmin (w - 12.0f, 54.0f * sc), 16.0f * sc };
    }
    juce::Slider::SliderLayout getSliderLayout (juce::Slider& s) override
    {
        juce::Slider::SliderLayout l;
        l.sliderBounds = s.getLocalBounds();
        l.textBoxBounds = valueBoxOf ((float) s.getWidth(), (float) s.getHeight()).toNearestInt();
        return l;
    }
    void drawLabel (juce::Graphics& g, juce::Label& l) override
    {
        if (auto* s = dynamic_cast<juce::Slider*> (l.getParentComponent()))
            if (! l.isBeingEdited() && ! s->isMouseOverOrDragging (true)) return;   // (the number shows while the mouse is on the dial)
        if (l.isBeingEdited()) { juce::LookAndFeel_V4::drawLabel (g, l); return; }
        g.setColour (synfx::ink()); g.setFont (getLabelFont (l));   // 0.3.241: the ink colour on the light plate of the box (it was the label colour on a dark well: the number could not be read)
        g.drawFittedText (l.getText(), l.getLocalBounds(), juce::Justification::centred, 1, 0.7f);
    }
    juce::Font getLabelFont (juce::Label& l) override
    {
        const auto* p = l.getParentComponent();
        return uiFont (juce::jmax (9.0f, 11.5f * (p != nullptr ? (float) p->getHeight() / kKnobH : 1.0f)), true);
    }
    // 0.3.242 (Console 5): a brushed metal cap in a ring of ticks, the value as a thick orange arc around it, the number in a box under it, the name under that
    void drawMetalKnob (juce::Graphics& g, int x, int y, int w, int, float pos, float a0, float a1, juce::Slider& s, float sc, juce::Colour acc, bool hot, bool drag)
    {
        const float cx = (float) x + (float) w * 0.5f, cy = (float) y + 33.0f * sc;
        const float ringR = 23.0f * sc, capR = 18.5f * sc;
        const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
        const float aVal = a0 + pos * (a1 - a0), aFrom = bipolar ? (a0 + a1) * 0.5f : a0;
        for (int i = 0; i <= 24; ++i)   // the ticks
        {
            const float a = a0 + (a1 - a0) * (float) i / 24.0f; const bool major = i % 6 == 0;
            const float r0 = ringR + 3.0f * sc, r1 = ringR + (major ? 7.5f : 5.0f) * sc;
            g.setColour (juce::Colour (0xff4a4d52).withAlpha (major ? 0.9f : 0.55f));
            g.drawLine (cx + r0 * std::sin (a), cy - r0 * std::cos (a), cx + r1 * std::sin (a), cy - r1 * std::cos (a), major ? 1.3f : 0.9f);
        }
        const float lw = juce::jmax (3.0f, 4.2f * sc);
        juce::Path track; track.addCentredArc (cx, cy, ringR - lw * 0.5f, ringR - lw * 0.5f, 0.0f, a0, a1, true);
        g.setColour (juce::Colour (0xffc6c6bf)); g.strokePath (track, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
        if (std::abs (aVal - aFrom) > 0.01f)
        {
            juce::Path val; val.addCentredArc (cx, cy, ringR - lw * 0.5f, ringR - lw * 0.5f, 0.0f, juce::jmin (aFrom, aVal), juce::jmax (aFrom, aVal), true);
            g.setColour (acc.withAlpha (0.25f)); g.strokePath (val, juce::PathStrokeType (lw * 2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
            g.setColour (acc); g.strokePath (val, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
        }
        const float ml = (float) (double) s.getProperties().getWithDefault ("modLo", 0.0), mh = (float) (double) s.getProperties().getWithDefault ("modHi", 0.0);
        if (mh - ml > 0.002f)   // what moves it: a blue run just outside the ring
        {
            juce::Path mp; const float rm = ringR + 1.5f * sc;
            mp.addCentredArc (cx, cy, rm, rm, 0.0f, a0 + ml * (a1 - a0), a0 + mh * (a1 - a0), true);
            g.setColour (synfx::modColour()); g.strokePath (mp, juce::PathStrokeType (juce::jmax (1.6f, 2.0f * sc)));
        }
        // the cap: a shadow, a metal body (light top left, darker bottom right), brushed rings, a lit rim
        const auto cap = juce::Rectangle<float> (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.28f)); g.fillEllipse (cap.translated (0.0f, 2.0f * sc).expanded (1.0f * sc));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfffbfbf8), cap.getX() + capR * 0.3f, cap.getY(), juce::Colour (0xff8f928c), cap.getRight() - capR * 0.2f, cap.getBottom(), false));
        g.fillEllipse (cap);
        {
            juce::ColourGradient sheen (juce::Colours::white.withAlpha (hot ? 0.75f : 0.6f), cx - capR * 0.25f, cy - capR * 0.35f, juce::Colours::white.withAlpha (0.0f), cx + capR * 0.6f, cy + capR * 0.6f, true);
            g.setGradientFill (sheen); g.fillEllipse (cap.reduced (capR * 0.12f));
        }
        for (int i = 1; i <= 5; ++i) { g.setColour (juce::Colours::black.withAlpha (0.035f)); g.drawEllipse (cap.reduced (capR * 0.15f * (float) i), 0.8f); }
        g.setColour (juce::Colour (0xff6e716b)); g.drawEllipse (cap, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.7f)); g.drawEllipse (cap.reduced (1.2f), 0.8f);
        g.setColour (juce::Colour (0xff25282c));
        g.drawLine (cx + std::sin (aVal) * capR * 0.25f, cy - std::cos (aVal) * capR * 0.25f, cx + std::sin (aVal) * capR * 0.86f, cy - std::cos (aVal) * capR * 0.86f, juce::jmax (2.0f, 2.6f * sc));
        // the number in its box, the name under it
        const auto box = valueBoxOf ((float) w, (float) s.getHeight()).translated ((float) x, (float) y);
        g.setColour (juce::Colour (0xfffaf9f5)); g.fillRoundedRectangle (box, 4.0f * sc);
        g.setColour (drag ? acc : juce::Colour (0xffa6a7a1)); g.drawRoundedRectangle (box.reduced (0.5f), 4.0f * sc, 1.0f);
        const bool editing = s.getNumChildComponents() > 0 && dynamic_cast<juce::Label*> (s.getChildComponent (0)) != nullptr && ((juce::Label*) s.getChildComponent (0))->isBeingEdited();
        if (! editing)
        {
            g.setColour (synfx::ink()); g.setFont (uiFont (juce::jmax (9.5f, 10.5f * sc), true));
            g.drawFittedText (s.getTextFromValue (s.getValue()), box.toNearestInt(), juce::Justification::centred, 1, 0.6f);
        }
        g.setColour (synfx::ink()); g.setFont (uiFont (juce::jmax (9.5f, 10.5f * sc), true).withExtraKerningFactor (0.03f));
        g.drawFittedText (niceName (s.getName()).toUpperCase(), (int) box.getX() - 14, (int) (box.getBottom() + 1.5f * sc), (int) box.getWidth() + 28, (int) (11.0f * sc), juce::Justification::centred, 1, 0.65f);
    }
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const float sc = (float) h / kKnobH;
        const bool grey = ! s.isEnabled();   // a knob that does nothing with the present settings (e.g. pulse width without a Square wave)
        if (grey) g.beginTransparencyLayer (0.3f);
        struct EndLayer { juce::Graphics& g; bool on; ~EndLayer() { if (on) g.endTransparencyLayer(); } } endLayer { g, grey };
        const auto acc = synfx::accent ((int) s.getProperties().getWithDefault ("hue", 0));
        const bool hot = s.isMouseOverOrDragging(), drag = s.isMouseButtonDown();
        if (synfx::skinKind() == 4) { drawMetalKnob (g, x, y, w, h, pos, a0, a1, s, sc, acc.b, hot, drag); return; }
        const float cx = (float) x + (float) w * 0.5f, cy = (float) y + 36.0f * sc;
        // 0.3.209 (Lumen): a thin ring (a track and the value in the accent), a dot at the end of the value, the value in the middle, the name under the dial
        const double lo = s.getMinimum(), hi = s.getMaximum();
        const bool bipolar = lo < 0.0 && hi > 0.0;
        const float aVal = a0 + pos * (a1 - a0), aFrom = bipolar ? (a0 + a1) * 0.5f : a0;
        const float rad = 21.5f * sc * 1.12f, lw = juce::jmax (2.4f, 3.6f * sc);
        juce::Path track, val;
        track.addCentredArc (cx, cy, rad, rad, 0.0f, a0, a1, true);
        g.setColour (synfx::edge()); g.strokePath (track, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (std::abs (aVal - aFrom) > 0.01f)
        {
            val.addCentredArc (cx, cy, rad, rad, 0.0f, juce::jmin (aFrom, aVal), juce::jmax (aFrom, aVal), true);
            g.setColour (acc.b); g.strokePath (val, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        {   // 0.3.210: what moves the dial: a ring outside the value ring, from the value to how far the modulator takes it
            const float ml = (float) (double) s.getProperties().getWithDefault ("modLo", 0.0), mh = (float) (double) s.getProperties().getWithDefault ("modHi", 0.0);
            if (mh - ml > 0.002f)
            {
                const float rm = rad + 5.5f * sc; juce::Path mp;
                mp.addCentredArc (cx, cy, rm, rm, 0.0f, a0 + ml * (a1 - a0), a0 + mh * (a1 - a0), true);
                g.setColour (synfx::modColour()); g.strokePath (mp, juce::PathStrokeType (juce::jmax (2.0f, 2.6f * sc), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
        }
        {
            const float dr = juce::jmax (2.0f, 2.6f * sc);
            g.setColour (hot ? acc.b : synfx::ink());
            g.fillEllipse (cx + std::sin (aVal) * rad - dr, cy - std::cos (aVal) * rad - dr, dr * 2.0f, dr * 2.0f);
        }
        {
            g.setColour (synfx::ink());
            g.setFont (uiFont (juce::jmax (8.5f, 10.5f * sc), true));
            const auto vb = juce::Rectangle<float> (cx - rad * 0.86f, cy - rad * 0.5f, rad * 1.72f, rad);
            g.drawFittedText (s.getTextFromValue (s.getValue()), vb.toNearestInt(), juce::Justification::centred, 1, 0.55f);
        }
        // automated by a lane of the pattern: an amber ring around the dial with a bead that follows the value (0.3.205)
        if ((bool) s.getProperties()["auto"])
        {
            const float ro = rad + 3.4f * sc;
            juce::Path ring; ring.addCentredArc (cx, cy, ro, ro, 0.0f, a0, a1, true);
            g.setColour (juce::Colour (0xffffb264).withAlpha (0.55f));
            g.strokePath (ring, juce::PathStrokeType (1.4f * sc));
            const float bd = 5.2f * sc;
            g.setColour (juce::Colour (0xffffb264));
            g.fillEllipse (cx + std::sin (aVal) * ro - bd * 0.5f, cy - std::cos (aVal) * ro - bd * 0.5f, bd, bd);
        }
        // the box of the value below (the number itself is the text box of the slider: click it to type a value)
        // (0.3.207, as on the front panel) the name stands under the dial; the value (in its box) appears while the mouse is on the dial
        const auto box = valueBoxOf ((float) w, (float) h).translated ((float) x, (float) y);
        if (hot || s.getChildren().size() > 0 && s.getChildComponent (0) != nullptr && ((juce::Label*) s.getChildComponent (0))->isBeingEdited())
        {
            g.setColour (synfx::plate());
            g.fillRoundedRectangle (box, 5.0f * sc);
            g.setColour (drag ? acc.b : synfx::edge());
            g.drawRoundedRectangle (box.reduced (0.5f), 5.0f * sc, 1.0f);
        }
        else
        {
            g.setColour (synfx::ink());
            g.setFont (uiFont (juce::jmax (9.5f, 11.0f * sc), true));
            g.drawFittedText (niceName (s.getName()).toUpperCase(), (int) box.getX() - 8, (int) box.getY(), (int) box.getWidth() + 16, (int) box.getHeight(), juce::Justification::centred, 1, 0.65f);
            const auto mt = s.getProperties().getWithDefault ("modTxt", juce::String()).toString();
            if (mt.isNotEmpty())   // (what moves it, under the name)
            {
                g.setColour (synfx::modColour()); g.setFont (uiFont (juce::jmax (7.5f, 9.5f * sc), true));
                g.drawFittedText (mt, (int) box.getX() - 14, (int) box.getBottom(), (int) box.getWidth() + 28, (int) (10.0f * sc), juce::Justification::centred, 1, 0.7f);
            }
        }
    }
};

// ------------------------------------------------------------------ small waveform glyphs
inline void drawWaveGlyph (juce::Graphics& g, int kind, juce::Rectangle<float> r, juce::Colour c, bool lfo)
{
    // wave: 0 sine, 1 triangle, 2 saw, 3 square, 4 noise;  lfo: 0 sine, 1 triangle, 2 square, 3 random steps, 4 saw up, 5 saw down, 6 smooth random
    const int k = lfo ? (kind == 0 ? 0 : kind == 1 ? 1 : kind == 2 ? 3 : kind == 3 ? 5 : kind == 4 ? 2 : kind == 5 ? 7 : 6) : kind;   // (the pictures of saw down and smooth random were the wrong way round)
    r = r.reduced (r.getWidth() * 0.2f, r.getHeight() * 0.26f);
    juce::Path p;
    const float x0 = r.getX(), x1 = r.getRight(), y0 = r.getY(), y1 = r.getBottom(), ym = r.getCentreY(), w = r.getWidth();
    auto X = [&] (float t) { return x0 + t * w; };
    switch (k)
    {
        case 0: for (int i = 0; i <= 24; ++i) { const float t = (float) i / 24.0f, y = ym - std::sin (t * juce::MathConstants<float>::twoPi) * r.getHeight() * 0.5f; if (i == 0) p.startNewSubPath (X (t), y); else p.lineTo (X (t), y); } break;
        case 1: p.startNewSubPath (x0, ym); p.lineTo (X (0.25f), y0); p.lineTo (X (0.75f), y1); p.lineTo (x1, ym); break;
        case 2: p.startNewSubPath (x0, y1); p.lineTo (X (0.5f), y0); p.lineTo (X (0.5f), y1); p.lineTo (x1, y0); break;
        case 3: p.startNewSubPath (x0, y1); p.lineTo (x0, y0); p.lineTo (X (0.5f), y0); p.lineTo (X (0.5f), y1); p.lineTo (x1, y1); break;
        case 4: { static const float n[9] = { 0.5f, 0.1f, 0.85f, 0.3f, 0.95f, 0.15f, 0.7f, 0.05f, 0.6f };
                  for (int i = 0; i < 9; ++i) { const float y = y0 + n[i] * r.getHeight(); if (i == 0) p.startNewSubPath (X ((float) i / 8.0f), y); else p.lineTo (X ((float) i / 8.0f), y); } break; }
        case 5: { static const float n[5] = { 0.7f, 0.2f, 0.9f, 0.4f, 0.1f };   // random steps
                  for (int i = 0; i < 5; ++i) { const float y = y0 + n[i] * r.getHeight(); if (i == 0) p.startNewSubPath (X (0.0f), y); else p.lineTo (X ((float) i / 5.0f), y); p.lineTo (X ((float) (i + 1) / 5.0f), y); } break; }
        case 6: { static const float n[5] = { 0.7f, 0.15f, 0.85f, 0.35f, 0.55f };   // smooth random
                  p.startNewSubPath (X (0.0f), y0 + n[0] * r.getHeight());
                  for (int i = 1; i < 5; ++i) p.cubicTo (X ((float) (i - 1) / 4.0f + 0.12f), y0 + n[i - 1] * r.getHeight(), X ((float) i / 4.0f - 0.12f), y0 + n[i] * r.getHeight(), X ((float) i / 4.0f), y0 + n[i] * r.getHeight());
                  break; }
        default: p.startNewSubPath (x0, y0); p.lineTo (X (0.5f), y1); p.lineTo (X (0.5f), y0); p.lineTo (x1, y1); break;   // 7: saw down
    }
    g.setColour (c);
    g.strokePath (p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// ------------------------------------------------------------------ a row (or column) of choices
class Selector : public juce::Component, public juce::SettableTooltipClient
{
public:
    enum Glyph { Text, Wave, Lfo };
    Selector (std::vector<juce::String> its, Glyph gl = Text, bool vert = false) : items (std::move (its)), glyph (gl), vertical (vert) { setWantsKeyboardFocus (false); }
    std::function<void (int)> onChange;
    void setIndex (int i) { if (i != idx) { idx = i; repaint(); } }
    void setStyle (const Style* s) { st = s; repaint(); }
    void paint (juce::Graphics& g) override
    {
        const int n = (int) items.size();
        if (n == 0) return;
        const float w = (float) getWidth(), h = (float) getHeight(), sc = h / (stacked() ? (float) n * kSelH * 0.92f : kSelH);
        for (int i = 0; i < n; ++i)
        {
            const auto cell = stacked() ? juce::Rectangle<float> (0.0f, h * (float) i / (float) n, w, h / (float) n) : juce::Rectangle<float> (w * (float) i / (float) n, 0.0f, w / (float) n, h);
            const bool on = i == idx;
            const auto c = cell.reduced (1.5f);
            if (on) g.setGradientFill (synfx::across (synfx::accent (st->hue), c.getX(), c.getRight() + 30.0f)); else g.setColour (st->selOff.withAlpha (hover == i ? 0.95f : 0.55f));
            g.fillRoundedRectangle (c, 5.0f);
            const auto fg = on ? st->selOnText : st->selOffText.withAlpha (0.9f);
            if (glyph == Text)
            {
                g.setColour (fg);
                g.setFont (uiFont (juce::jlimit (9.0f, 12.5f, 11.0f * sc), true));   // (0.3.213: was 7 px at the smallest)
                g.drawFittedText (items[(size_t) i], c.toNearestInt().reduced (1, 0), juce::Justification::centred, 1, 0.6f);
            }
            else drawWaveGlyph (g, i, c, fg, glyph == Lfo);
        }
    }
    void mouseMove (const juce::MouseEvent& e) override { const int i = at (e.getPosition()); if (i != hover) { hover = i; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        choose (at (e.getPosition()));
    }
    int numItems() const { return (int) items.size(); }
    void choose (int i) { if (i >= 0 && i < (int) items.size() && i != idx) { idx = i; repaint(); if (onChange) onChange (i); } }   // (what a click does)
private:
    bool stacked() const { return vertical && getHeight() * 2 >= getWidth(); }   // on a low, wide row (the cards of Orbit Desk) the choices stand next to each other: MIX / RING / SYNC was three unreadable lines there
    int at (juce::Point<int> p) const
    {
        const int n = (int) items.size();
        if (n == 0 || ! getLocalBounds().contains (p)) return -1;
        return juce::jlimit (0, n - 1, stacked() ? p.y * n / juce::jmax (1, getHeight()) : p.x * n / juce::jmax (1, getWidth()));
    }
    std::vector<juce::String> items;
    Glyph glyph; bool vertical;
    int idx = -1, hover = -1;
    const Style* st = &style (0);
};

// ------------------------------------------------------------------ the filter response (the curve of filter 1 and filter 2 with the settings now, without the envelope)
inline double filterDb (const Instrument& in, double hz, double fcNow = 0.0, bool firstOnly = false)   // fcNow: the frequency filter 1 works at (0 = the Cutoff setting)
{
    using C = std::complex<double>;
    auto svf = [] (int type, double fc, double res, double f)
    {
        const C s (0.0, f / juce::jmax (1.0, fc));
        const double k = 2.0 * std::exp (-4.382 * res);
        const C den = s * s + k * s + 1.0;
        switch (type) { case 0: return C (1.0) / den; case 1: return s * s / den; case 2: return k * s / den; default: return (s * s + 1.0) / den; }
    };
    auto stage1 = [&] (double f) -> C
    {
        const double fc = fcNow > 0.0 ? fcNow : (double) in.cutoff, res = in.reso;
        if (in.vaFilt == 6) return C (1.0);
        if (in.vaFilt <= 1)
        {
            const C s (0.0, f / juce::jmax (1.0, fc));
            const int poles = in.vaFilt == 0 ? 4 : 3;
            C g (1.0); for (int i = 0; i < poles; ++i) g *= C (1.0) / (C (1.0) + s);
            return g / (C (1.0) + (in.vaFilt == 0 ? 3.9 : 1.95) * res * g);
        }
        return svf (in.vaFilt == 2 ? 0 : in.vaFilt == 3 ? 1 : in.vaFilt == 4 ? 2 : 3, fc, res, f);
    };
    auto stage2 = [&] (double f) -> C
    {
        if (in.vaFilt2 == 0) return C (in.vaFilt2Mode == 1 ? 0.0 : 1.0);
        return svf (in.vaFilt2 == 1 ? 0 : in.vaFilt2 == 2 ? 1 : 2, (fcNow > 0.0 ? fcNow : (double) in.cutoff) * std::pow (2.0, (double) in.vaFilt2Off), in.vaReso2, f);
    };
    const C h = firstOnly ? stage1 (hz) : in.vaFilt2Mode == 1 ? stage1 (hz) + stage2 (hz) : stage1 (hz) * stage2 (hz);
    return 20.0 * std::log10 (juce::jmax (1.0e-6, std::abs (h)));
}

inline void drawFilterDisplay (juce::Graphics& g, juce::Rectangle<float> r, const Instrument& in)
{
    const auto acc = synfx::accentBase (synfx::kFilter);   // (the picture is on a dark screen in every look)
    g.setColour (synfx::lcd()); g.fillRoundedRectangle (r, 6.0f);
    constexpr double fLo = 20.0, fHi = 20000.0, dbTop = 18.0, dbBot = -42.0;
    auto X = [&] (double f) { return r.getX() + (float) (std::log (f / fLo) / std::log (fHi / fLo)) * r.getWidth(); };
    auto Y = [&] (double db) { return r.getY() + (float) ((dbTop - juce::jlimit (dbBot, dbTop, db)) / (dbTop - dbBot)) * r.getHeight(); };
    g.setColour (synfx::scrLine().withAlpha (0.7f));
    for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 }) g.drawVerticalLine ((int) X (f), r.getY(), r.getBottom());
    for (double d : { 12.0, -12.0, -24.0, -36.0 }) g.drawHorizontalLine ((int) Y (d), r.getX(), r.getRight());
    g.setColour (synfx::scrMuted().withAlpha (0.45f));
    g.drawHorizontalLine ((int) Y (0.0), r.getX(), r.getRight());
    juce::Path line, area;
    const int n = 160;
    for (int i = 0; i <= n; ++i)
    {
        const double f = fLo * std::pow (fHi / fLo, (double) i / n);
        const float x = X (f), y = Y (filterDb (in, f));
        if (i == 0) { line.startNewSubPath (x, y); area.startNewSubPath (x, r.getBottom()); area.lineTo (x, y); } else { line.lineTo (x, y); area.lineTo (x, y); }
    }
    area.lineTo (r.getRight(), r.getBottom()); area.closeSubPath();
    { juce::ColourGradient fill = synfx::across (acc, r.getX(), r.getRight()); fill.multiplyOpacity (0.22f); g.setGradientFill (fill); g.fillPath (area); }
    g.setGradientFill (synfx::across (acc, r.getX(), r.getRight())); g.strokePath (line, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    // the cutoff marker
    if (in.vaFilt != 6) { const float cx = X (juce::jlimit (fLo, fHi, (double) in.cutoff)); g.setColour (fxui::ink().withAlpha (0.55f)); for (float y = r.getY(); y < r.getBottom(); y += 6.0f) g.fillRect (cx - 0.5f, y, 1.0f, 3.0f); }
    g.setColour (fxui::ink().withAlpha (0.85f));
    g.setFont (uiFont (9.0f, true));
    static const char* t1[] = { "LADDER 24", "LADDER 18", "LP 12", "HP", "BP", "NOTCH", "OFF" };
    static const char* t2[] = { "", " + LP", " + HP", " + BP" };
    g.drawText (juce::String (t1[juce::jlimit (0, 6, in.vaFilt)]) + t2[juce::jlimit (0, 3, in.vaFilt2)] + "   " + juce::String (juce::roundToInt (in.cutoff)) + " Hz   RES " + juce::String (in.reso, 2),
                (int) r.getX() + 6, (int) r.getY() + 3, (int) r.getWidth() - 12, 12, juce::Justification::centredLeft, false);
    g.setColour (synfx::scrMuted());
    g.drawText ("100", (int) X (100.0) - 12, (int) r.getBottom() - 11, 24, 10, juce::Justification::centred, false);
    g.drawText ("1k", (int) X (1000.0) - 12, (int) r.getBottom() - 11, 24, 10, juce::Justification::centred, false);
    g.drawText ("10k", (int) X (10000.0) - 12, (int) r.getBottom() - 11, 24, 10, juce::Justification::centred, false);
}

// ------------------------------------------------------------------ names shared by the combo boxes and the signal path
inline const std::vector<juce::String>& lfo1Targets() { static const std::vector<juce::String> t { "Pitch", "Filter", "Amp", "Pulse width", "FM", "Resonance", "Pan", "Drive" }; return t; }
inline const std::vector<juce::String>& lfo2Targets() { static const std::vector<juce::String> t { "Pulse width", "Pitch", "Filter", "Amp", "Pan", "Osc2 pitch", "Osc2 level", "Resonance", "Drive", "FM" }; return t; }

// ------------------------------------------------------------------ the stages of the signal chain (design units 1730 x 30), each above its panels:
// 1 source (oscillators, sub, noise -> mixer), 2 filter 1 and 2, 3 drive and chorus, 4 amplifier -> out. A part that does nothing is dim.
inline void drawStageStrip (juce::Graphics& g, juce::Rectangle<float> r, const Instrument& in)
{
    const auto fr = frame();
    const auto text = fr.pathText, dimText = fr.pathDim;
    g.setColour (fr.pathBack);
    g.fillRoundedRectangle (r, 6.0f);
    auto label = [&] (float x, float w, const char* s, int hue)
    {
        g.setColour (synfx::accent (hue).b); g.setFont (uiFont (11.0f, true));
        g.drawText (s, juce::Rectangle<float> (r.getX() + x, r.getY(), w, r.getHeight()).toNearestInt(), juce::Justification::centredLeft, false);
    };
    auto chip = [&] (float x, float w, const juce::String& s, bool on, int hue)
    {
        const juce::Rectangle<float> b (r.getX() + x, r.getY() + 4.0f, w, r.getHeight() - 8.0f);
        g.setColour (on ? fr.chipOn : fr.chipOff); g.fillRoundedRectangle (b, 4.0f);
        g.setColour (on ? synfx::accent (hue).b.withAlpha (0.85f) : fr.chipOffLine); g.drawRoundedRectangle (b, 4.0f, 1.0f);
        g.setColour (on ? text : dimText.withAlpha (0.55f)); g.setFont (uiFont (10.0f, true));
        g.drawText (s, b.toNearestInt(), juce::Justification::centred, false);
    };
    auto arrow = [&] (float x0, float x1)
    {
        const float y = r.getCentreY();
        g.setColour (fr.chipArrow.withAlpha (0.8f)); g.drawLine (r.getX() + x0, y, r.getX() + x1, y, 1.2f); g.fillRect (r.getX() + x1 - 3.0f, y - 2.0f, 2.0f, 4.0f);
    };
    const char* o2 = in.osc2Mode == 2 ? "OSC 2 SYNC" : in.osc2Mode == 1 ? "OSC 2 RING" : "OSC 2";
    label (12.0f, 100.0f, "1  SOURCE", synfx::kSource);
    chip (112.0f, 86.0f, "OSC 1", in.lvl1 > 0.0f, synfx::kSource);
    chip (204.0f, 94.0f, o2, in.mix2 > 0.0f || in.fmAmount > 0.0f, synfx::kSource);
    chip (326.0f, 100.0f, "SUB", in.subLevel > 0.0f, synfx::kSource);
    chip (434.0f, 100.0f, "NOISE", in.noiseLevel > 0.0f, synfx::kSource);
    arrow (536.0f, 548.0f);
    chip (550.0f, 80.0f, "MIX", true, synfx::kSource);
    arrow (632.0f, 654.0f);
    label (656.0f, 90.0f, "2  FILTER", synfx::kFilter);
    chip (756.0f, 120.0f, "FILTER 1", in.vaFilt != 6, synfx::kFilter);
    arrow (878.0f, 902.0f);
    chip (904.0f, 120.0f, "FILTER 2", in.vaFilt2 != 0, synfx::kFilter);
    arrow (1026.0f, 1372.0f);
    chip (1374.0f, 90.0f, "3  DRIVE", in.drive > 0.0f, synfx::kTone);
    arrow (1466.0f, 1474.0f);
    chip (1476.0f, 84.0f, "CHORUS", in.vaChorus > 0.0f, synfx::kTone);
    arrow (1562.0f, 1574.0f);
    chip (1576.0f, 80.0f, "4  AMP", true, synfx::kAmp);
    arrow (1658.0f, 1668.0f);
    chip (1670.0f, 54.0f, "OUT", true, synfx::kAmp);
}
// which modulators are at work (a box of its own at the left of the modulation band)
inline void drawModTags (juce::Graphics& g, juce::Rectangle<float> r, const Instrument& in)
{
    const auto fr = frame();
    const auto text = fr.pathText, dimText = fr.pathDim;
    synfx::title (g, "MODULATION", { r.getX() + 6.0f, r.getY(), r.getWidth() - 6.0f, kTitleH }, synfx::kMotion, 11.0f);
    const auto body = r.withTrimmedTop (kTitleH);
    g.setColour (fr.pathBack);
    g.fillRoundedRectangle (body, 9.0f);
    struct Tag { juce::String name; bool on; juce::Colour c; int row; };
    const Tag tags[] = {
        { "PITCH EG", in.pitchEnv != 0.0f || in.pitchEnv2 != 0.0f, synfx::accent (synfx::kMotion).b, 0 },
        { "FILTER EG", in.fltEnv != 0.0f, synfx::accent (synfx::kFilter).b, 0 },
        { "AMP EG", true, synfx::accent (synfx::kAmp).b, 0 },
        { "LFO 1 > " + lfo1Targets()[(size_t) juce::jlimit (0, 7, (int) in.lfoTarget)], in.lfoDepth > 0.0f, synfx::accent (synfx::kMotion).a, 1 },
        { "LFO 2 > " + lfo2Targets()[(size_t) juce::jlimit (0, 9, in.lfo2Target)], in.lfo2Depth > 0.0f, synfx::accent (synfx::kMotion).a, 1 } };
    float tx = body.getX() + 12.0f; int row = 0;
    g.setFont (uiFont (11.0f, true));
    for (const auto& t : tags)
    {
        if (t.row != row) { row = t.row; tx = body.getX() + 12.0f; }
        const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), t.name) + 24.0f;
        const juce::Rectangle<float> b (tx, body.getY() + 14.0f + (float) row * 40.0f, w, 28.0f);
        g.setColour (t.c.withAlpha (t.on ? 0.22f : 0.07f)); g.fillRoundedRectangle (b, 14.0f);
        g.setColour (t.c.withAlpha (t.on ? 1.0f : 0.35f)); g.drawRoundedRectangle (b, 14.0f, 1.0f);
        g.setColour (t.on ? text : dimText.withAlpha (0.6f));
        g.drawText (t.name, b.toNearestInt(), juce::Justification::centred, false);
        tx += w + 10.0f;
    }
}
}
}
