// The front panel of the DividedTime effect (until 0.3.160 called Halftime), built around a picture of one loop: what comes in above the middle line, what goes out below it (the real sound while
// it plays, a drawn example of what the settings do otherwise), with the fade in / fade out as an envelope on top that is dragged right there. Under it the loop
// length on a ruler, the three speeds, the frequency band that is slowed (drawn as the response of its filters, with Solo) and the Smooth, Mix, Tape and Tone knobs.
// Everything is drawn and handled here; a right-click on a control offers to automate it.
#pragma once
#include "Look.h"
#include "Effects.h"
#include <array>
#include <functional>

namespace tk
{
class HalftimePanel : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    static constexpr int kW = 640, kH = 446;
    std::function<float (int)> get;                  // the value of parameter n
    std::function<void (int, float)> set;
    std::function<void (int)> automate;
    std::function<void (juce::PopupMenu&, int k, int id)> learnAdd; std::function<bool (int result, int id, int k)> learnPick;   // (0.3.266) MIDI learn
    std::function<const HalfScope*()> scope;         // the picture of the sound in the effect (may be missing: then the example is drawn)

    HalftimePanel() { setSize (kW, kH); startTimerHz (30); }

    void paint (juce::Graphics& g) override
    {
        if (! get) return;
        const bool on = get (11) > 0.5f;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff17132a), 0.0f, 0.0f, juce::Colour (0xff0d0b16), 0.0f, (float) kH, false));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 14.0f);
        paintHeader (g, on);
        paintDisplay (g, on);
        paintRuler (g, on);
        paintSpeed (g, on);
        paintBand (g, on);
        paintKnobs (g, on);
    }

    //==============================================================================
    void mouseDown (const juce::MouseEvent& e) override
    {
        drag = -1;
        const auto p = e.getPosition();
        const int prm = paramAt (p);
        if (prm < 0 || ! get || ! set) return;
        if (e.mods.isPopupMenu())
        {
            juce::PopupMenu m;
            m.addItem (1, "Automate " + juce::String (effectDef (kFxHalftime).params[prm].name), automate != nullptr);
            if (learnAdd) learnAdd (m, prm, 10);
            m.addItem (2, "Default value");
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe = juce::Component::SafePointer<HalftimePanel> (this), prm] (int id)
            {
                if (safe == nullptr) return;
                if (id >= 10 && safe->learnPick) safe->learnPick (id, 10, prm);
                if (id == 1 && safe->automate) safe->automate (prm);
                if (id == 2) safe->change (prm, effectDef (kFxHalftime).params[prm].def);
            });
            return;
        }
        if (prm == 10 || prm == 11) { change (prm, get (prm) > 0.5f ? 0.0f : 1.0f); return; }
        if (prm == 1) { for (int i = 0; i < 3; ++i) if (modeRect (i).contains (p)) change (1, modeSpeed (i)); return; }
        drag = prm;
        if (prm == 0) { dragTo (p); return; }
        if (prm == 5 || prm == 6) { dragTo (p); return; }
        if (prm == 8 || prm == 9)
        {
            const float xl = bandX (get (8)), xh = bandX (get (9)), x = (float) p.x;
            if (x > xl + 9.0f && x < xh - 9.0f) { drag = kMoveBand; startLo = get (8); startHi = get (9); }   // grabbed in the middle: both edges move
            else dragTo (p);
            return;
        }
        startNorm = valueToNorm (effectDef (kFxHalftime).params[prm], get (prm));   // a knob
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (drag < 0 || ! set) return;
        if (isKnob (drag)) change (drag, normToValue (effectDef (kFxHalftime).params[drag], startNorm + (float) (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) / 160.0f));
        else if (drag == kMoveBand)
        {
            float f = std::pow (1000.0f, (float) e.getDistanceFromDragStartX() / (float) bandRect().getWidth());
            f = juce::jlimit (20.0f / startLo, 20000.0f / startHi, f);
            change (8, startLo * f); change (9, startHi * f);
        }
        else dragTo (e.getPosition());
    }
    void mouseUp (const juce::MouseEvent&) override { drag = -1; }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const int prm = paramAt (e.getPosition());
        if (prm == 8 || prm == 9) { change (8, 20.0f); change (9, 20000.0f); }
        else if (prm >= 2 && prm <= 7) change (prm, effectDef (kFxHalftime).params[prm].def);
    }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const int prm = paramAt (e.getPosition());
        if (! get || ! set || prm < 0 || w.deltaY == 0.0f) return;
        const int step = w.deltaY > 0.0f ? 1 : -1;
        if (prm == 0) change (0, halfLoopBeats (loopIndex() + step));
        else if (prm == 1) { int m = 1; for (int i = 0; i < 3; ++i) if (std::abs (get (1) - modeSpeed (i)) < 0.01f) m = i; change (1, modeSpeed (juce::jlimit (0, 2, m - step))); }
        else if (isKnob (prm)) { const auto& d = effectDef (kFxHalftime).params[prm]; change (prm, normToValue (d, valueToNorm (d, get (prm)) + 0.04f * (float) step)); }
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        static const char* tips[12] = {
            "Loop: short loops keep the tempo (like a pitch shifter), medium ones chop the groove, long ones slow the whole rhythm down.",
            "Slow down: 1.5x gives fifths and triplet grooves, 2x the classic half-time, 4x quarter speed.",
            "Tape: the speed glides down at the start of every loop, like a tape that is slowing.",
            "Tone: takes the highs off the slowed sound.",
            "Mix: the original against the slowed sound.",
            "Fade in: drag to let the effect come in gently at the start of every loop.",
            "Fade out: drag to let the effect fade back to the original at the end of every loop.",
            "Smooth: low keeps the hits sharp (percussive), high avoids clicks in long sounds (sustain).",
            "Band: only these frequencies are slowed down. Drag an edge, or the middle to move both; double-click for everything.",
            "Band: only these frequencies are slowed down. Drag an edge, or the middle to move both; double-click for everything.",
            "Solo: hear only the band that is being slowed down.",
            "Power: switches DividedTime on and off (automate it to drop it in)." };
        const int prm = paramAt (e.getPosition());
        setTooltip (prm >= 0 ? juce::String (tips[prm]) + " Right-click: automate." : juce::String());
        if (prm != hover) { hover = prm; setMouseCursor (prm < 0 ? juce::MouseCursor::NormalCursor : prm == 5 || prm == 6 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::PointingHandCursor); repaint(); }
    }
    void mouseExit (const juce::MouseEvent&) override { if (hover >= 0) { hover = -1; repaint(); } }

    // where the controls are (also used by the tests)
    static juce::Rectangle<int> powerRect()          { return { kW - 134, 11, 118, 28 }; }
    static juce::Rectangle<int> displayRect()        { return { 14, 48, kW - 28, 198 }; }
    static juce::Rectangle<int> fadeStrip()          { return { 26, 56, kW - 52, 30 }; }
    static juce::Rectangle<int> waveRect()           { return { 26, 92, kW - 52, 146 }; }
    static juce::Point<int> fadePoint (int side, float v) { const auto s = fadeStrip(); const int dx = juce::roundToInt (v * (float) s.getWidth()); return { side == 0 ? s.getX() + dx : s.getRight() - dx, s.getY() + 7 }; }
    static juce::Rectangle<int> loopRect (int i)     { return { 90 + i * 65 - 28, 253, 56, 46 }; }
    static juce::Rectangle<int> modeRect (int i)     { return { 22, 332 + i * 34, 108, 29 }; }
    static juce::Rectangle<int> soloRect()           { return { 332, 312, 66, 21 }; }
    static juce::Rectangle<int> bandRect()           { return { 154, 340, 244, 72 }; }
    static juce::Point<int> bandPoint (float f)      { return { juce::roundToInt (bandX (f)), bandRect().getCentreY() }; }
    static juce::Rectangle<int> knobRect (int k)     { return { 421 + k * 51, 348, 46, 46 }; }
    static int knobParam (int k)                     { static const int p[4] = { 7, 4, 2, 3 }; return p[juce::jlimit (0, 3, k)]; }
    static float modeSpeed (int i)                   { return i == 0 ? 2.0f / 3.0f : i == 1 ? 0.5f : 0.25f; }
    bool showsSound() const                          { return live; }
    void refresh()                                   { timerCallback(); }

private:
    static constexpr int kMoveBand = 100;
    static bool isKnob (int prm) { return prm == 2 || prm == 3 || prm == 4 || prm == 7; }
    static juce::Colour ink()   { return juce::Colour (0xfff2effc); }
    static juce::Colour muted() { return juce::Colour (0xff8f88ad); }
    static juce::Colour card()  { return juce::Colour (0xff1d1932); }
    static juce::Colour edge()  { return juce::Colour (0xff322b52); }
    static juce::Colour cool()  { return juce::Colour (0xff7383c4); }   // the sound that comes in
    // the warm colours of the slowed sound, from amber over rose to violet (grey while the power is off)
    static juce::Colour warm (float t, bool on)
    {
        t = juce::jlimit (0.0f, 1.0f, t);
        const juce::Colour a (0xffffb45e), b (0xffff6f91), c (0xffa27dff);
        const auto col = t < 0.5f ? a.interpolatedWith (b, t * 2.0f) : b.interpolatedWith (c, t * 2.0f - 1.0f);
        return on ? col : juce::Colour (0xff6d6884).interpolatedWith (juce::Colour (0xff57536c), t);
    }
    static juce::ColourGradient warmAcross (float x0, float x1, bool on, float alpha = 1.0f)
    {
        juce::ColourGradient gr (warm (0.0f, on).withAlpha (alpha), x0, 0.0f, warm (1.0f, on).withAlpha (alpha), x1, 0.0f, false);
        gr.addColour (0.5, warm (0.5f, on).withAlpha (alpha));
        return gr;
    }
    static void text (juce::Graphics& g, const juce::String& s, juce::Rectangle<int> r, juce::Colour c, float size, bool bold = false, juce::Justification j = juce::Justification::centred)
    {
        g.setColour (c); g.setFont (uiFont (size, bold)); g.drawText (s, r, j, false);
    }
    static void panelCard (juce::Graphics& g, juce::Rectangle<int> r)
    {
        g.setColour (card()); g.fillRoundedRectangle (r.toFloat(), 10.0f);
        g.setColour (edge()); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 10.0f, 1.0f);
    }
    static juce::String hz (float f) { return f >= 1000.0f ? juce::String (f / 1000.0f, f >= 10000.0f ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (f)) + " Hz"; }
    static juce::String percent (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; }
    static float bandX (float f) { const auto r = bandRect(); return (float) r.getX() + (float) r.getWidth() * (std::log (juce::jlimit (20.0f, 20000.0f, f) / 20.0f) / std::log (1000.0f)); }
    static float bandHz (int x) { const auto r = bandRect(); return 20.0f * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, (float) (x - r.getX()) / (float) r.getWidth())); }
    int loopIndex() const { int best = 0; for (int i = 1; i < kNumHalfLoops; ++i) if (std::abs (std::log (get (0) / halfLoopBeats (i))) < std::abs (std::log (get (0) / halfLoopBeats (best)))) best = i; return best; }
    juce::String speedText() const { const float s = get (1); const float f = 1.0f / juce::jmax (0.25f, s); return (std::abs (f - std::round (f)) < 0.01f ? juce::String (juce::roundToInt (f)) : juce::String (f, 1)) + "x"; }
    // how much of the effect is heard at a point of the loop (as the processor does it)
    float fadeAt (float ph) const
    {
        const float fi = get (5), fo = get (6);
        float a = 1.0f;
        if (fi > 0.0f && ph < fi) { const float x = ph / fi; a = x * x * (3.0f - 2.0f * x); }
        if (fo > 0.0f && 1.0f - ph < fo) { const float x = juce::jmax (0.0f, (1.0f - ph) / fo); a *= x * x * (3.0f - 2.0f * x); }
        return a;
    }

    //==============================================================================
    void paintHeader (juce::Graphics& g, bool on)
    {
        g.setGradientFill (warmAcross (18.0f, 130.0f, on));
        g.setFont (uiFont (19.0f, true)); g.drawText ("DividedTime", 18, 12, 132, 26, juce::Justification::centredLeft, false);
        const int li = loopIndex();
        text (g, speedText() + juce::String::fromUTF8 (" slower  \xc2\xb7  loop of ") + juce::String (halfLoopName (li)) + (li > 5 ? " bars" : " bar"), { 156, 13, 300, 26 }, muted(), 13.0f, false, juce::Justification::centredLeft);
        const auto r = powerRect().toFloat();
        g.setColour (card()); g.fillRoundedRectangle (r, 14.0f);
        if (on) g.setGradientFill (warmAcross (r.getX(), r.getRight(), true)); else g.setColour (edge());
        g.drawRoundedRectangle (r.reduced (0.75f), 13.5f, hover == 11 ? 2.2f : 1.4f);
        const juce::Rectangle<float> dot (on ? r.getRight() - 25.0f : r.getX() + 5.0f, r.getY() + 4.0f, 20.0f, 20.0f);
        g.setColour (warm (0.1f, on)); g.fillEllipse (dot);
        if (on) { g.setColour (warm (0.1f, true).withAlpha (0.22f)); g.fillEllipse (dot.expanded (3.5f)); }
        text (g, on ? "ACTIVE" : "OFF", powerRect().withTrimmedLeft (on ? 4 : 28).withTrimmedRight (on ? 28 : 4), on ? ink() : muted(), 12.0f, true);
    }

    void paintDisplay (juce::Graphics& g, bool on)
    {
        panelCard (g, displayRect());
        const auto w = waveRect().toFloat(), s = fadeStrip().toFloat();
        const float loop = juce::jmax (0.125f, get (0)), mid = w.getCentreY(), half = w.getHeight() * 0.5f - 19.0f;   // (room for the labels above and below the bars)

        // the beats (or parts of a beat) of the loop
        const float step = loop <= 1.0f ? loop / 4.0f : loop <= 8.0f ? 1.0f : 4.0f;
        for (float b = step; b < loop - 0.001f; b += step)
        {
            const bool bar = std::abs (std::fmod (b + 0.001f, 4.0f)) < 0.01f;
            g.setColour (edge().withAlpha (bar ? 1.0f : 0.55f)); g.fillRect (w.getX() + w.getWidth() * b / loop, w.getY(), 1.0f, w.getHeight());
        }

        // the sound: from the effect while it plays, else an example (a drum pattern) with the settings worked out on it
        std::array<float, HalfScope::kBins> in {}, out {};
        float head = -1.0f, from = -1.0f;
        const HalfScope* sc = scope ? scope() : nullptr;
        if (live && sc != nullptr)
        {
            for (int i = 0; i < HalfScope::kBins; ++i) { in[(size_t) i] = sc->in[i].load (std::memory_order_relaxed); out[(size_t) i] = sc->out[i].load (std::memory_order_relaxed); }
            head = sc->phase.load (std::memory_order_relaxed); from = sc->source.load (std::memory_order_relaxed);
        }
        else
        {
            auto demo = [loop] (float ph)
            {
                const float b = ph * loop;
                const float kick = std::exp (-std::fmod (b, 2.0f) * 3.2f), snare = 0.72f * std::exp (-std::fmod (b + 1.0f, 2.0f) * 4.5f), hat = 0.36f * std::exp (-std::fmod (b, 0.5f) * 13.0f);
                return juce::jmax (kick, snare, hat) * (0.8f + 0.2f * std::sin (b * 97.0f) * std::sin (b * 41.0f + ph * 300.0f));
            };
            const float speed = get (1), ramp = get (2);
            float src = 0.0f;
            for (int i = 0; i < HalfScope::kBins; ++i)
            {
                const float ph = ((float) i + 0.5f) / (float) HalfScope::kBins;
                const float sm = ramp > 0.0f ? juce::jmin (1.0f, ph / ramp) : 1.0f;
                const float amount = on ? get (4) * fadeAt (ph) : 0.0f;
                in[(size_t) i] = demo (ph);
                out[(size_t) i] = in[(size_t) i] * (1.0f - amount) + demo (src) * amount;
                src += (1.0f - (1.0f - speed) * sm * sm * (3.0f - 2.0f * sm)) / (float) HalfScope::kBins;
            }
        }
        const float bw = w.getWidth() / (float) HalfScope::kBins;
        for (int i = 0; i < HalfScope::kBins; ++i)
        {
            const float x = w.getX() + bw * (float) i, t = (float) i / (float) (HalfScope::kBins - 1);
            const bool played = head < 0.0f || t <= head;
            const float hi = std::sqrt (juce::jlimit (0.0f, 1.0f, in[(size_t) i])) * half, ho = std::sqrt (juce::jlimit (0.0f, 1.0f, out[(size_t) i])) * half;
            g.setColour (cool().withAlpha (played ? 0.85f : 0.35f)); g.fillRect (x, mid - 1.0f - hi, bw - 1.0f, hi);
            g.setColour (warm (t, on).withAlpha (played ? 1.0f : 0.4f)); g.fillRect (x, mid + 1.0f, bw - 1.0f, ho);
        }
        g.setColour (edge().brighter (0.25f)); g.fillRect (w.getX(), mid - 0.5f, w.getWidth(), 1.0f);
        if (head >= 0.0f)
        {
            const float hx = w.getX() + w.getWidth() * head;
            g.setColour (ink().withAlpha (0.16f)); g.fillRect (hx - 3.0f, w.getY(), 6.0f, w.getHeight());
            g.setColour (ink()); g.fillRect (hx - 0.75f, w.getY(), 1.5f, w.getHeight());
            if (on && from >= 0.0f)   // where the slowed sound is being read from
            {
                const float fx = w.getX() + w.getWidth() * from;
                g.setColour (warm (from, true)); for (float y = w.getY() + 6.0f; y < mid; y += 7.0f) g.fillRect (fx - 0.75f, y, 1.5f, 4.0f);
                juce::Path tri; tri.addTriangle (fx - 5.0f, w.getY(), fx + 5.0f, w.getY(), fx, w.getY() + 7.0f); g.fillPath (tri);
            }
        }
        auto tag = [&] (const juce::String& str, juce::Rectangle<int> r, juce::Colour c)
        {
            g.setColour (card().withAlpha (0.85f)); g.fillRoundedRectangle (r.toFloat(), 4.0f);
            text (g, str, r, c, 11.0f, true);
        };
        const auto wi = waveRect();
        tag ("IN", { wi.getX() + 2, wi.getY() + 2, 26, 16 }, cool().brighter (0.4f));
        tag ("OUT", { wi.getX() + 2, wi.getBottom() - 18, 34, 16 }, warm (0.15f, on));
        tag (head >= 0.0f ? "LIVE" : "EXAMPLE", { wi.getRight() - 66, wi.getY() + 2, 64, 16 }, head >= 0.0f ? ink() : muted());

        // the fades: how much of the effect there is along the loop, with a handle at the end of each fade
        juce::Path env; env.startNewSubPath (s.getX(), s.getBottom());
        for (int i = 0; i <= 200; ++i) { const float t = (float) i / 200.0f; env.lineTo (s.getX() + s.getWidth() * t, s.getBottom() - (s.getHeight() - 7.0f) * fadeAt (juce::jlimit (0.0f, 1.0f, t))); }
        juce::Path area (env); area.lineTo (s.getRight(), s.getBottom()); area.closeSubPath();
        g.setGradientFill (warmAcross (s.getX(), s.getRight(), on, 0.17f)); g.fillPath (area);
        g.setGradientFill (warmAcross (s.getX(), s.getRight(), on)); g.strokePath (env, juce::PathStrokeType (1.6f));
        for (int side = 0; side < 2; ++side)
        {
            const float v = get (side == 0 ? 5 : 6);
            const auto at = fadePoint (side, v).toFloat();
            const bool hot = hover == 5 + side || drag == 5 + side;
            if (v > 0.001f) { g.setColour (warm (side == 0 ? v : 1.0f - v, on).withAlpha (hot ? 0.8f : 0.35f)); for (float y = at.y + 8.0f; y < w.getBottom(); y += 6.0f) g.fillRect (at.x - 0.5f, y, 1.0f, 3.0f); }
            const juce::Rectangle<float> knob (at.x - 6.0f, at.y - 6.0f, 12.0f, 12.0f);
            if (hot) { g.setColour (ink().withAlpha (0.2f)); g.fillEllipse (knob.expanded (4.0f)); }
            g.setColour (ink()); g.fillEllipse (knob);
            g.setColour (warm (side == 0 ? v : 1.0f - v, on)); g.fillEllipse (knob.reduced (3.0f));
        }
        const auto st = fadeStrip();
        auto fadeText = [&] (const juce::String& name, float v) { return name + "  " + (v < 0.001f ? juce::String ("off") : percent (v)); };
        text (g, fadeText ("FADE IN", get (5)), { st.getCentreX() - 150, st.getY() + 11, 140, 18 }, muted().brighter (0.3f), 11.0f, true, juce::Justification::centredRight);
        text (g, fadeText ("FADE OUT", get (6)), { st.getCentreX() + 10, st.getY() + 11, 140, 18 }, muted().brighter (0.3f), 11.0f, true, juce::Justification::centredLeft);
    }

    void paintRuler (juce::Graphics& g, bool on)
    {
        const float y = 269.0f, x0 = (float) loopRect (0).getCentreX(), x1 = (float) loopRect (kNumHalfLoops - 1).getCentreX();
        const int sel = loopIndex();
        const float xs = (float) loopRect (sel).getCentreX();
        text (g, "LOOP", { 16, 258, 44, 22 }, ink(), 12.0f, true, juce::Justification::centredLeft);
        text (g, "bars", { 16, 278, 44, 16 }, muted(), 11.0f, false, juce::Justification::centredLeft);
        g.setColour (edge()); g.fillRoundedRectangle (x0, y - 2.5f, x1 - x0, 5.0f, 2.5f);
        if (sel > 0) { g.setGradientFill (warmAcross (x0, x1, on)); g.fillRoundedRectangle (x0, y - 2.5f, xs - x0, 5.0f, 2.5f); }
        for (int i = 0; i < kNumHalfLoops; ++i)
        {
            const float x = (float) loopRect (i).getCentreX(), t = (float) i / (float) (kNumHalfLoops - 1);
            if (i != sel) { g.setColour (i < sel ? warm (t, on) : edge().brighter (0.35f)); g.fillEllipse (x - 5.0f, y - 5.0f, 10.0f, 10.0f); }
            else
            {
                g.setColour (warm (t, on).withAlpha (0.25f)); g.fillEllipse (x - 14.0f, y - 14.0f, 28.0f, 28.0f);
                g.setColour (warm (t, on)); g.fillEllipse (x - 9.0f, y - 9.0f, 18.0f, 18.0f);
                g.setColour (ink()); g.fillEllipse (x - 3.5f, y - 3.5f, 7.0f, 7.0f);
            }
            text (g, halfLoopName (i), loopRect (i).withTrimmedTop (29), i == sel ? ink() : muted(), i == sel ? 13.0f : 12.0f, i == sel);
        }
    }

    void paintSpeed (juce::Graphics& g, bool on)
    {
        panelCard (g, { 14, 306, 124, 128 });
        text (g, "SLOW DOWN", { 22, 310, 108, 20 }, muted(), 11.0f, true);
        static const char* mn[3] = { "1.5x", "2x", "4x" };
        static const char* what[3] = { "triplet", "half", "quarter" };
        for (int i = 0; i < 3; ++i)
        {
            const auto r = modeRect (i);
            const bool lit = std::abs (get (1) - modeSpeed (i)) < 0.01f;
            if (lit) g.setGradientFill (warmAcross ((float) r.getX(), (float) r.getRight() + 40.0f, on)); else g.setColour (edge().withAlpha (0.45f));
            g.fillRoundedRectangle (r.toFloat(), 7.0f);
            text (g, mn[i], r.withTrimmedLeft (10), lit ? juce::Colour (0xff1a1026) : ink(), 15.0f, true, juce::Justification::centredLeft);
            text (g, what[i], r.withTrimmedRight (9), lit ? juce::Colour (0xff1a1026).withAlpha (0.75f) : muted(), 11.0f, lit, juce::Justification::centredRight);
        }
    }

    void paintBand (juce::Graphics& g, bool on)
    {
        panelCard (g, { 146, 306, 260, 128 });
        text (g, "BAND", { 156, 312, 60, 20 }, muted(), 11.0f, true, juce::Justification::centredLeft);
        const bool solo = get (10) > 0.5f;
        const auto so = soloRect();
        if (solo) g.setColour (warm (0.1f, on)); else g.setColour (edge().withAlpha (hover == 10 ? 0.9f : 0.5f));
        g.fillRoundedRectangle (so.toFloat(), 10.0f);
        {
            const auto col = solo ? juce::Colour (0xff1a1026) : ink(); g.setColour (col);
            const float cx = (float) so.getX() + 16.0f, cy = (float) so.getCentreY() + 1.0f;   // headphones
            juce::Path hp; hp.addCentredArc (cx, cy, 6.0f, 6.0f, 0.0f, -1.57f, 1.57f, true); g.strokePath (hp, juce::PathStrokeType (1.6f));
            g.fillRoundedRectangle (cx - 7.5f, cy - 1.0f, 4.0f, 6.0f, 1.5f); g.fillRoundedRectangle (cx + 3.5f, cy - 1.0f, 4.0f, 6.0f, 1.5f);
            text (g, "Solo", so.withTrimmedLeft (26), col, 12.0f, true, juce::Justification::centredLeft);
        }
        const auto r = bandRect().toFloat();
        for (float f : { 100.0f, 1000.0f, 10000.0f })
        {
            g.setColour (edge().withAlpha (0.8f)); g.fillRect (bandX (f), r.getY(), 1.0f, r.getHeight());
            text (g, f >= 1000.0f ? juce::String (juce::roundToInt (f / 1000.0f)) + "k" : juce::String (juce::roundToInt (f)), { juce::roundToInt (bandX (f)) + 3, bandRect().getY(), 28, 14 }, muted().withAlpha (0.7f), 10.0f, false, juce::Justification::centredLeft);
        }
        // the response of the crossovers (24 dB per octave)
        const float lo = get (8), hi = get (9);
        auto gain = [lo, hi] (float f)
        {
            float a = 1.0f;
            if (lo > 22.0f) { const float q = std::pow (f / lo, 4.0f); a *= q / (1.0f + q); }
            if (hi < 19900.0f) a /= 1.0f + std::pow (f / hi, 4.0f);
            return a;
        };
        juce::Path line;
        for (int i = 0; i <= 122; ++i)
        {
            const float x = r.getX() + r.getWidth() * (float) i / 122.0f, y = r.getBottom() - 3.0f - (r.getHeight() - 22.0f) * gain (bandHz (juce::roundToInt (x)));
            if (i == 0) line.startNewSubPath (x, y); else line.lineTo (x, y);
        }
        juce::Path fill (line); fill.lineTo (r.getRight(), r.getBottom()); fill.lineTo (r.getX(), r.getBottom()); fill.closeSubPath();
        g.setGradientFill (warmAcross (r.getX(), r.getRight(), on, 0.28f)); g.fillPath (fill);
        g.setGradientFill (warmAcross (r.getX(), r.getRight(), on)); g.strokePath (line, juce::PathStrokeType (2.0f));
        for (int k = 8; k <= 9; ++k)
        {
            const float x = bandX (get (k));
            const bool hot = hover == k || drag == k || drag == kMoveBand;
            g.setColour (ink().withAlpha (hot ? 0.9f : 0.55f)); g.fillRect (x - 0.75f, r.getY() + 14.0f, 1.5f, r.getHeight() - 14.0f);
            g.setColour (ink()); g.fillRoundedRectangle (x - 4.0f, r.getCentreY() - 9.0f, 8.0f, 22.0f, 4.0f);
        }
        text (g, hi >= 19900.0f && lo <= 22.0f ? juce::String ("all frequencies") : hz (lo) + "  to  " + hz (hi), { 154, 414, 244, 17 }, ink().withAlpha (0.85f), 11.5f);
    }

    void paintKnobs (juce::Graphics& g, bool on)
    {
        panelCard (g, { 414, 306, 212, 128 });
        static const char* names[4] = { "SMOOTH", "MIX", "TAPE", "TONE" };
        for (int k = 0; k < 4; ++k)
        {
            const int prm = knobParam (k);
            const auto r = knobRect (k).toFloat();
            const float v = valueToNorm (effectDef (kFxHalftime).params[prm], get (prm)), t = (float) k / 3.0f;
            const auto c = r.getCentre(); const float rad = r.getWidth() * 0.5f - 3.0f, a0 = -2.45f, a1 = 2.45f, a = a0 + (a1 - a0) * v;
            const bool hot = hover == prm || drag == prm;
            g.setGradientFill (juce::ColourGradient (juce::Colour (hot ? 0xff453c6e : 0xff37305a), c.x, r.getY(), juce::Colour (0xff17132a), c.x, r.getBottom(), false));
            g.fillEllipse (r.reduced (8.0f));
            juce::Path back, arc;
            back.addCentredArc (c.x, c.y, rad, rad, 0.0f, a0, a1, true);
            arc.addCentredArc (c.x, c.y, rad, rad, 0.0f, a0, a, true);
            g.setColour (edge()); g.strokePath (back, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            if (v > 0.003f) { g.setColour (warm (t, on)); g.strokePath (arc, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
            g.setColour (ink()); g.fillEllipse (c.x + std::sin (a) * (rad - 9.0f) - 2.5f, c.y - std::cos (a) * (rad - 9.0f) - 2.5f, 5.0f, 5.0f);
            const auto col = knobRect (k).withSizeKeepingCentre (51, 46);
            text (g, names[k], { col.getX(), 322, col.getWidth(), 18 }, muted(), 11.0f, true);
            const float x = get (prm);
            const juce::String val = prm == 3 ? (x >= 19999.0f ? juce::String ("open") : x >= 1000.0f ? juce::String (x / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (x)) + " Hz")
                                   : prm == 2 && x < 0.001f ? juce::String ("off") : percent (x);
            text (g, val, { col.getX(), 398, col.getWidth(), 16 }, ink(), 11.5f, true);
        }
        text (g, get (7) < 0.33f ? "punchy" : get (7) > 0.66f ? "sustain" : "balanced", { knobRect (0).getCentreX() - 28, 413, 56, 15 }, muted(), 10.5f);
    }

    //==============================================================================
    int paramAt (juce::Point<int> p) const
    {
        if (! get) return -1;
        if (powerRect().contains (p)) return 11;
        if (soloRect().contains (p)) return 10;
        if (p.y >= loopRect (0).getY() && p.y < loopRect (0).getBottom() && p.x >= loopRect (0).getX() && p.x < loopRect (kNumHalfLoops - 1).getRight()) return 0;
        for (int i = 0; i < 3; ++i) if (modeRect (i).contains (p)) return 1;
        for (int k = 0; k < 4; ++k) if (knobRect (k).withTop (322).withBottom (416).contains (p)) return knobParam (k);
        if (bandRect().expanded (8, 4).contains (p)) return std::abs ((float) p.x - bandX (get (8))) <= std::abs ((float) p.x - bandX (get (9))) ? 8 : 9;
        if (displayRect().contains (p))
        {
            const int di = std::abs (p.x - fadePoint (0, get (5)).x), dO = std::abs (p.x - fadePoint (1, get (6)).x);
            const bool strip = fadeStrip().expanded (8, 4).contains (p);
            if (strip || juce::jmin (di, dO) <= 8) return di < dO || (di == dO && p.x < kW / 2) ? 5 : 6;
        }
        return -1;
    }
    void dragTo (juce::Point<int> p)
    {
        if (drag == 0)
        {
            int best = 0; for (int i = 1; i < kNumHalfLoops; ++i) if (std::abs (p.x - loopRect (i).getCentreX()) < std::abs (p.x - loopRect (best).getCentreX())) best = i;
            change (0, halfLoopBeats (best));
        }
        else if (drag == 5 || drag == 6)
        {
            const auto s = fadeStrip();
            const float x = juce::jlimit (0.0f, 1.0f, (float) (p.x - s.getX()) / (float) s.getWidth());
            change (drag, drag == 5 ? x : 1.0f - x);
        }
        else if (drag == 8) { const float f = bandHz (p.x); change (8, juce::jmin (f < 22.0f ? 20.0f : f, get (9))); }
        else if (drag == 9) { const float f = bandHz (p.x); change (9, juce::jmax (f > 19000.0f ? 20000.0f : f, get (8))); }
    }
    void change (int prm, float v) { if (set) set (prm, v); repaint(); }
    void timerCallback() override
    {
        if (! get) return;
        // is sound coming through the effect now? (blocks are still counted up, and the picture holds something)
        bool now = false;
        if (const HalfScope* sc = scope ? scope() : nullptr)
        {
            const auto t = sc->tick.load (std::memory_order_relaxed);
            idle = t == lastTick ? idle + 1 : 0;
            lastTick = t;
            if (t != 0 && idle < 12) for (int i = 0; i < HalfScope::kBins && ! now; ++i) now = sc->in[i].load (std::memory_order_relaxed) > 0.002f || sc->out[i].load (std::memory_order_relaxed) > 0.002f;
        }
        float h = 0.0f; for (int i = 0; i < 12; ++i) h = h * 31.0f + get (i);
        if (h != shownHash) { shownHash = h; live = now; repaint(); }   // (changed elsewhere: undo, automation, another player)
        else if (now || live) { live = now; repaint (displayRect()); }
    }

    int drag = -1, hover = -1, idle = 0;
    juce::uint32 lastTick = 0;
    bool live = false;
    float startNorm = 0.0f, startLo = 20.0f, startHi = 20000.0f, shownHash = -1.0f;
};
} // namespace tk
