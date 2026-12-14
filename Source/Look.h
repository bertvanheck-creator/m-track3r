#pragma once
#include "Config.h"

namespace tk
{
// Windows 95 style bevel: raised (or sunken) 2px edge
static inline void drawWin95Bevel (juce::Graphics& g, juce::Rectangle<float> r, bool sunken)
{
    const auto hi = juce::Colours::white, mid = juce::Colour (0xffdfdfdf), sh = juce::Colour (0xff808080), dk = juce::Colour (0xff000000);
    const auto tl1 = sunken ? sh : hi, tl2 = sunken ? dk : mid, br1 = sunken ? hi : dk, br2 = sunken ? mid : sh;
    const float x = r.getX(), y = r.getY(), w = r.getWidth(), h = r.getHeight();
    g.setColour (tl1); g.fillRect (x, y, w - 1, 1.0f); g.fillRect (x, y, 1.0f, h - 1);
    g.setColour (tl2); g.fillRect (x + 1, y + 1, w - 3, 1.0f); g.fillRect (x + 1, y + 1, 1.0f, h - 3);
    g.setColour (br1); g.fillRect (x, y + h - 1, w, 1.0f); g.fillRect (x + w - 1, y, 1.0f, h);
    g.setColour (br2); g.fillRect (x + 1, y + h - 2, w - 2, 1.0f); g.fillRect (x + w - 2, y + 1, 1.0f, h - 2);
}

inline bool uiDark = true; // set by the look-and-feel when a theme is applied
inline bool uiLumen = false; // (0.3.218) a Lumen theme: every gradient of the program is drawn flat

// Eases a 0..1 "hover" level per widget so glows fade in and out instead of snapping.
class HoverAnim : private juce::Timer
{
public:
    static HoverAnim& get() { static HoverAnim h; return h; }

    // Current level of the component (moving towards 1 while hovered, 0 otherwise); call from paint code.
    float level (juce::Component& c, bool hovered)
    {
        auto it = std::find_if (items.begin(), items.end(), [&] (const Item& i) { return i.comp.getComponent() == &c; });
        if (it == items.end())
        {
            if (! hovered) return 0.0f;
            items.push_back ({ juce::Component::SafePointer<juce::Component> (&c), 0.0f, 1.0f });
            it = items.end() - 1;
        }
        it->target = hovered ? 1.0f : 0.0f;
        if (it->v != it->target && ! isTimerRunning()) startTimerHz (60);
        return it->v;
    }

private:
    struct Item { juce::Component::SafePointer<juce::Component> comp; float v, target; };
    std::vector<Item> items;

    void timerCallback() override
    {
        bool moving = false;
        for (auto& i : items)
        {
            if (i.comp == nullptr) continue;
            if (i.v != i.target)
            {
                const float d = i.target - i.v;
                i.v = std::abs (d) < 0.04f ? i.target : i.v + d * 0.28f;
                i.comp->repaint();
                moving = moving || i.v != i.target;
            }
        }
        items.erase (std::remove_if (items.begin(), items.end(), [] (const Item& i) { return i.comp == nullptr || (i.v == 0.0f && i.target == 0.0f); }), items.end());
        if (! moving) stopTimer();
    }
};

// Restricts drawing to everything outside a rounded rectangle (used so shadows never show through glass)
static inline void clipOutRoundedRect (juce::Graphics& g, juce::Rectangle<float> r, float radius)
{
    juce::Path p;
    p.addRectangle (r.expanded (80.0f));
    tk::sqAdd (p, r, radius);
    p.setUsingNonZeroWinding (false);
    g.reduceClipRegion (p, juce::AffineTransform());
}

// ---- depth helpers: layered soft shadows, glows and gradients (cheap rings instead of blurs) ----------------
static const bool kFlatUi = true;   // no ring shadows or glows (0.3.87: the stacked rings showed as visible lines); depth comes from fills and gradients
// Shadow outside the edge of a rounded rectangle: n rings that fade out, pushed down by "drop" pixels.
static inline void softShadow (juce::Graphics& g, juce::Rectangle<float> r, float radius, float alpha, int n, float drop)
{
    if (! uiDark || kFlatUi) return; // flat look: no ring shadows (the borders carry the depth)
    for (int i = n; i >= 1; --i)
    {
        const float f = 1.0f - (float) (i - 1) / (float) n;
        // pushed down far enough that the top edge hides under the surface: the shadow only shows at the sides and below
        g.setColour (juce::Colours::black.withAlpha (alpha * f * f * 0.5f));
        tk::sqDraw (g, r.expanded ((float) i).translated (0.0f, (float) i * 0.95f + drop * (float) i / (float) n), radius + (float) i, 1.5f);
    }
}

// Coloured glow hugging a rounded rectangle (active buttons, selected cells)
static inline void softGlow (juce::Graphics& g, juce::Rectangle<float> r, float radius, juce::Colour c, float alpha, int n)
{
    if (! uiDark || kFlatUi) return; // flat look: no glows
    for (int i = n; i >= 1; --i)
    {
        const float f = 1.0f - (float) (i - 1) / (float) n;
        g.setColour (c.withAlpha (alpha * f * f * 0.5f * (uiDark ? 1.0f : 0.4f)));
        tk::sqDraw (g, r.expanded ((float) i * 0.8f), radius + (float) i * 0.8f, 1.5f);
    }
}

// The studio look (like the effect panels): the accent is a run of three colours around the accent colour (sky blue, periwinkle, violet in Prism);
// taken from the accent itself, so an accent of the user's own keeps a run of its own
static inline juce::Colour studioFrom (const Theme& th) { return th.accent.withRotatedHue (-0.105f).withMultipliedSaturation (1.4f); }
static inline juce::Colour studioTo (const Theme& th) { return th.accent.withRotatedHue (0.09f).withMultipliedSaturation (1.1f); }

// The accent as a gradient (violet to blue-mint): active buttons, fills of sliders and knobs, switches
static inline juce::Colour accentEnd (const Theme& th) { return th.lumen > 0 ? th.accent : th.studio ? studioTo (th) : th.accent.interpolatedWith (th.accent2, th.dark ? 0.42f : 0.30f); }
static inline juce::ColourGradient accentGradient (juce::Rectangle<float> r, const Theme& th, bool horizontal = true)
{
    if (th.lumen > 0) return juce::ColourGradient (th.accent, r.getX(), r.getY(), th.accent, r.getRight(), r.getBottom(), false);   // (Lumen: one flat accent)
    const auto a = th.studio ? studioFrom (th) : th.accent.brighter (th.dark ? 0.08f : 0.0f), b = accentEnd (th);
    auto gr = horizontal ? juce::ColourGradient (a, r.getX(), r.getCentreY(), b, r.getRight(), r.getCentreY(), false)
                         : juce::ColourGradient (b, r.getX(), r.getY(), a, r.getX(), r.getBottom(), false);
    if (th.studio) gr.addColour (0.5, th.accent);
    return gr;
}

// The colours a section of the studio look wears (the same as on the effect panels and synth pages): 0 blue to violet, 1 green to blue, 2 lime to green,
// 3 amber to rose, 4 pink to violet
static inline juce::ColourGradient studioHue (int hue, float x0, float x1, float alpha = 1.0f)
{
    static const juce::uint32 c[5][3] = { { 0xff62d6ff, 0xff8f9dff, 0xffb583ff }, { 0xff46e0b4, 0xff45c8ee, 0xff7c9dff }, { 0xffc6f261, 0xff55e08f, 0xff35c9c0 },
                                          { 0xffffd861, 0xffffa36b, 0xffee6d97 }, { 0xffff7ad0, 0xffc47bff, 0xff7f8cff } };
    const auto& k = c[juce::jlimit (0, 4, hue)];
    juce::ColourGradient gr (juce::Colour (k[0]).withAlpha (alpha), x0, 0.0f, juce::Colour (k[2]).withAlpha (alpha), juce::jmax (x0 + 1.0f, x1), 0.0f, false);
    gr.addColour (0.5, juce::Colour (k[1]).withAlpha (alpha));
    return gr;
}

static inline juce::ColourGradient vGradient (juce::Rectangle<float> r, juce::Colour top, juce::Colour bottom)
{
    if (uiLumen) { top = bottom = top.interpolatedWith (bottom, 0.5f); }   // (Lumen: flat surfaces)
    return juce::ColourGradient (top, 0.0f, r.getY(), bottom, 0.0f, r.getBottom(), false);
}

// A raised surface: gradient fill, bright top edge, hairline border
static inline void drawSurface (juce::Graphics& g, juce::Rectangle<float> r, const Theme& th, juce::Colour base, float radius, float lift = 1.0f, bool shadow = true)
{
    if (th.retro) { g.setColour (base); g.fillRect (r); return; }
    if (th.lumen > 0) { juce::ignoreUnused (lift, shadow); g.setColour (base); tk::sqFill (g, r, radius); g.setColour (th.border); tk::sqDraw (g, r.reduced (0.5f), radius, 1.0f); return; }
    if (th.studio)
    {
        g.setGradientFill (vGradient (r, base.brighter (0.02f * lift), base.darker (0.22f * lift)));
        tk::sqFill (g, r, radius);
        g.setColour (th.border);
        tk::sqDraw (g, r.reduced (0.5f), radius, 1.0f);
        return;
    }
    if (shadow) softShadow (g, r, radius, th.dark ? 0.55f : 0.14f, 6, 3.0f);
    g.setGradientFill (vGradient (r, base.brighter ((th.dark ? 0.025f : 0.02f) * lift), base.darker ((th.dark ? 0.04f : 0.035f) * lift)));
    tk::sqFill (g, r, radius);
    g.setColour (th.border.withAlpha (0.5f));
    tk::sqDraw (g, r.reduced (0.5f), radius, 1.0f);
}

// Window backdrop: faint vertical gradient with soft accent light from the corners
static inline void paintBackdrop (juce::Graphics& g, juce::Rectangle<int> b, const Theme& th)
{
    const auto r = b.toFloat();
    if (th.retro || th.lumen > 0) { g.setColour (th.window); g.fillRect (r); return; }
    if (th.studio) { g.setGradientFill (vGradient (r, th.window.interpolatedWith (th.card, 0.65f), th.window)); g.fillRect (r); return; }
    g.setGradientFill (vGradient (r, th.window, th.window.darker (th.dark ? 0.10f : 0.05f)));
    g.fillRect (r);
    g.setGradientFill (juce::ColourGradient (th.accent.withAlpha (th.dark ? 0.07f : 0.10f), r.getX(), r.getY(), th.accent.withAlpha (0.0f), r.getX() + r.getWidth() * 0.55f, r.getY() + r.getHeight() * 0.35f, true));
    g.fillRect (r);
    g.setGradientFill (juce::ColourGradient (th.accent2.withAlpha (th.dark ? 0.04f : 0.06f), r.getRight(), r.getBottom(), th.accent2.withAlpha (0.0f), r.getRight() - r.getWidth() * 0.5f, r.getBottom() - r.getHeight() * 0.4f, true));
    g.fillRect (r);
    // soft light orbs behind the glass panels
    auto orb = [&] (float cx, float cy, float rad, juce::Colour c, float a)
    {
        g.setGradientFill (juce::ColourGradient (c.withAlpha (a), cx, cy, c.withAlpha (0.0f), cx + rad, cy, true));
        g.fillEllipse (cx - rad, cy - rad, rad * 2.0f, rad * 2.0f);
    };
    const float W = r.getWidth(), H = r.getHeight();
    orb (r.getX() + W * 0.30f, r.getY() + H * 0.16f, H * 0.32f, th.accent, th.dark ? 0.08f : 0.14f);
    orb (r.getX() + W * 0.72f, r.getY() + H * 0.12f, H * 0.28f, th.accent2, th.dark ? 0.06f : 0.12f);
    orb (r.getX() + W * 0.88f, r.getY() + H * 0.62f, H * 0.34f, th.accent.interpolatedWith (th.accent2, 0.5f), th.dark ? 0.05f : 0.09f);
}

// Rounded rectangle "card" surface used behind panels.
static inline void drawCard (juce::Graphics& g, juce::Rectangle<float> r, const Theme& th, float radius = 14.0f)
{
    if (th.retro)
    {
        g.setColour (th.card);
        g.fillRect (r);
        drawWin95Bevel (g, r, false);
        return;
    }
    if (th.lumen > 0)   // a flat panel with a hairline
    {
        g.setColour (th.card); tk::sqFill (g, r, juce::jmin (radius, 10.0f));
        g.setColour (th.border); tk::sqDraw (g, r.reduced (0.5f), juce::jmin (radius, 10.0f), 1.0f);
        return;
    }
    if (th.studio)
    {
        g.setGradientFill (vGradient (r, th.card.brighter (0.015f), th.card.darker (0.45f)));
        tk::sqFill (g, r, radius);
        g.setColour (th.border);
        tk::sqDraw (g, r.reduced (0.5f), radius, 1.0f);
        return;
    }
    {
        juce::Graphics::ScopedSaveState ss (g);
        clipOutRoundedRect (g, r, radius);
        softShadow (g, r, radius, th.dark ? 0.9f : 0.2f, 12, 7.0f);
    }
    // frosted glass: translucent tinted body over the glowing backdrop, a sheen on top, a lit rim
    g.setGradientFill (vGradient (r, th.card.withAlpha (th.dark ? 0.95f : 0.66f), th.card.darker (0.03f).withAlpha (th.dark ? 0.97f : 0.76f)));
    tk::sqFill (g, r, radius);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (th.dark ? 0.02f : 0.55f), r.getX(), r.getY(), juce::Colours::white.withAlpha (0.0f), r.getX(), r.getY() + juce::jmin (r.getHeight() * 0.45f, 90.0f), false));
    tk::sqFill (g, r.reduced (1.0f), radius - 1.0f);
    g.setColour (th.border.withAlpha (0.5f));
    tk::sqDraw (g, r.reduced (0.5f), radius, 1.0f);
}

// Font scale of the top bar and panels: components below one tagged "topUi" use Config::topFont (the pattern, mixer etc. keep 1).
static inline float topFontScale (const juce::Component& c)
{
    for (auto* p = &c; p != nullptr; p = p->getParentComponent())
        if (p->getProperties().contains ("topUi")) return Config::get().topFont;
    return 1.0f;
}

// 0.3.264: letters under 11 points were hard to read; what asks for less gets most of the way back to 11 (9 becomes 10.2)
static inline float readableSize (float h) { return h < 11.0f ? 11.0f - (11.0f - h) * 0.4f : h; }
static inline juce::Font uiFont (float h, bool bold = false)
{
    h = readableSize (h);
    return juce::Font (juce::FontOptions (uiFamily(), h, bold ? juce::Font::bold : juce::Font::plain));
}

static inline juce::Font monoFont (float h, bool bold = false)
{
    return juce::Font (juce::FontOptions (monoFamily(), h, bold ? juce::Font::bold : juce::Font::plain));
}

// Small caption text in the top-left of a card / strip. In the studio look it wears the colours of its section (`hue`, see studioHue) with a line under it.
static inline void drawCaption (juce::Graphics& g, const juce::String& text, juce::Rectangle<int> r, const Theme& th, float fontScale = 1.0f, int hue = 0)
{
    g.setColour (th.textDim);
    g.setFont (uiFont (11.0f * fontScale, true));
    if (th.lumen > 0) g.setFont (uiFont (10.5f * fontScale, true).withExtraKerningFactor (0.12f));   // (Lumen: small spaced capitals, quiet)
    if (th.studio)
    {
        const auto font = uiFont (12.0f * fontScale, true);
        const float x = (float) r.getX(), w = juce::GlyphArrangement::getStringWidth (font, text.toUpperCase());
        g.setFont (font);
        g.setGradientFill (studioHue (hue, x, x + juce::jmax (40.0f, w)));
        g.drawText (text.toUpperCase(), r, juce::Justification::centredLeft, false);
        auto line = studioHue (hue, x, x + w + 46.0f, 0.85f);
        line.setColour (1, line.getColour (1).withAlpha (0.55f));
        line.setColour (2, line.getColour (2).withAlpha (0.0f));
        g.setGradientFill (line);
        g.fillRect (x, (float) r.getCentreY() + 8.0f * fontScale + 0.5f, w + 46.0f, 1.4f);
        return;
    }
    g.drawText (text.toUpperCase(), r, juce::Justification::centredLeft, false);
}

//==============================================================================
// Transport icon button drawn with vector shapes
class IconButton : public juce::Button
{
public:
    enum Icon { Play, Loop, PlayCursor, Stop, Record };

    explicit IconButton (Icon i) : juce::Button (""), icon (i) {}

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto th = Config::get().theme();
        auto b = getLocalBounds().toFloat().reduced (1.0f);
        const bool on = getToggleState();
        juce::Colour bg = on ? (icon == Record ? th.danger : th.accent) : (down ? th.raised.brighter (0.15f) : over ? th.raised : th.panel);
        if (th.retro)
        {
            g.setColour (bg);
            tk::sqFill (g, b, 9.0f);
            if (! on) { g.setColour (th.border); tk::sqDraw (g, b.reduced (0.5f), 9.0f, 1.0f); }
        }
        else
        {
            const float hv = HoverAnim::get().level (*this, over || down);
            if (on) softGlow (g, b, 9.0f, bg, 0.9f + 0.4f * hv, 6);
            else
            {
                softShadow (g, b, 9.0f, th.dark ? 0.6f : 0.08f, 4, 1.5f);
                if (hv > 0.01f) softGlow (g, b, 9.0f, th.accent, 0.8f * hv, 6);
            }
            if (on && icon != Record && ! down) g.setGradientFill (accentGradient (b, th));
            else g.setGradientFill (vGradient (b, down ? bg.darker (0.1f) : bg.brighter ((on ? 0.05f : 0.03f) + 0.12f * hv), down ? bg.brighter (0.05f) : bg.darker (on ? 0.05f : 0.045f)));
            tk::sqFill (g, b, 9.0f);
            g.setColour (juce::Colours::white.withAlpha (on ? 0.18f : th.dark ? 0.05f : 0.7f));
            g.drawLine (b.getX() + 7, b.getY() + 0.5f, b.getRight() - 7, b.getY() + 0.5f, 1.0f);
            if (! on) { g.setColour (th.border.withAlpha (0.6f)); tk::sqDraw (g, b.reduced (0.5f), 9.0f, 1.0f); }
        }
        const juce::Colour fg = on ? ((th.studio || th.lumen > 0) && icon != Record ? th.accentText : juce::Colours::white) : (icon == Play ? (th.lumen > 0 ? th.accent : th.accent2) : icon == Record ? th.danger : th.text);
        g.setColour (fg);
        const auto c = b.getCentre();
        const float s = juce::jmin (b.getWidth(), b.getHeight()) * 0.27f;
        juce::Path p;
        switch (icon)
        {
            case Play:
                p.addTriangle (c.x - s * 0.7f, c.y - s, c.x - s * 0.7f, c.y + s, c.x + s, c.y);
                g.fillPath (p);
                break;
            case PlayCursor:
                p.addTriangle (c.x - s * 0.4f, c.y - s, c.x - s * 0.4f, c.y + s, c.x + s, c.y);
                g.fillPath (p);
                tk::sqFill (g, c.x - s * 1.05f, c.y - s, s * 0.35f, s * 2.0f, 1.0f);
                break;
            case Stop:
                tk::sqFill (g, c.x - s * 0.85f, c.y - s * 0.85f, s * 1.7f, s * 1.7f, 2.5f);
                break;
            case Record:
                g.fillEllipse (c.x - s * 0.85f, c.y - s * 0.85f, s * 1.7f, s * 1.7f);
                break;
            case Loop:
            {
                p.addCentredArc (c.x, c.y, s, s, 0.0f, 0.7f, juce::MathConstants<float>::twoPi - 0.5f, true);
                g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                juce::Path a;
                const float ax = c.x + std::sin (-0.5f) * s, ay = c.y - std::cos (-0.5f) * s;
                a.addTriangle (ax - 3.5f, ay - 3.0f, ax + 4.5f, ay - 1.0f, ax - 1.0f, ay + 4.5f);
                g.fillPath (a);
                break;
            }
        }
    }

private:
    Icon icon;
};

//==============================================================================
class ModernLookAndFeel : public juce::LookAndFeel_V4
{
public:
    ModernLookAndFeel() { if (uiFamily() != juce::Font::getDefaultSansSerifFontName()) setDefaultSansSerifTypefaceName (uiFamily()); }

    void apply (const Theme& t)
    {
        using namespace juce;
        th = t;
        uiDark = t.dark;
        uiLumen = t.lumen > 0;
        setColour (ResizableWindow::backgroundColourId, t.window);
        setColour (DocumentWindow::textColourId, t.text);
        setColour (TextButton::buttonColourId, t.panel);
        setColour (TextButton::buttonOnColourId, t.accent);
        setColour (TextButton::textColourOffId, t.text);
        setColour (TextButton::textColourOnId, t.accentText);
        setColour (ToggleButton::textColourId, t.text);
        setColour (ToggleButton::tickColourId, t.accent);
        setColour (Label::textColourId, t.text);
        setColour (Label::textWhenEditingColourId, t.text);
        setColour (Label::outlineColourId, Colours::transparentBlack);
        setColour (ComboBox::backgroundColourId, t.field);
        setColour (ComboBox::textColourId, t.text);
        setColour (ComboBox::outlineColourId, t.border);
        setColour (ComboBox::arrowColourId, t.textDim);
        setColour (TextEditor::backgroundColourId, t.field);
        setColour (TextEditor::textColourId, t.text);
        setColour (TextEditor::outlineColourId, t.border);
        setColour (TextEditor::focusedOutlineColourId, t.accent);
        setColour (TextEditor::highlightColourId, t.accent.withAlpha (0.45f));
        setColour (TextEditor::highlightedTextColourId, t.text);
        setColour (CaretComponent::caretColourId, t.accent2);
        setColour (ListBox::backgroundColourId, Colours::transparentBlack);
        setColour (ListBox::outlineColourId, Colours::transparentBlack);
        setColour (ListBox::textColourId, t.text);
        setColour (Slider::thumbColourId, t.accent);
        setColour (Slider::trackColourId, t.accent);
        setColour (Slider::backgroundColourId, t.raised);
        setColour (Slider::rotarySliderFillColourId, t.accent);
        setColour (Slider::rotarySliderOutlineColourId, t.raised);
        setColour (Slider::textBoxTextColourId, t.text);
        setColour (Slider::textBoxBackgroundColourId, t.field);
        setColour (Slider::textBoxOutlineColourId, t.border);
        setColour (Slider::textBoxHighlightColourId, t.accent.withAlpha (0.45f));
        setColour (PopupMenu::backgroundColourId, t.raised);
        setColour (PopupMenu::textColourId, t.text);
        setColour (PopupMenu::headerTextColourId, t.textDim);
        setColour (PopupMenu::highlightedBackgroundColourId, t.accent);
        setColour (PopupMenu::highlightedTextColourId, t.accentText);
        setColour (ScrollBar::thumbColourId, t.textDim);
        setColour (TabbedButtonBar::tabTextColourId, t.textDim);
        setColour (TabbedButtonBar::frontTextColourId, t.text);
        setColour (TabbedComponent::backgroundColourId, t.card);
        setColour (TabbedComponent::outlineColourId, t.border);
        setColour (AlertWindow::backgroundColourId, t.card);
        setColour (AlertWindow::textColourId, t.text);
        setColour (AlertWindow::outlineColourId, t.border);
        setColour (TooltipWindow::backgroundColourId, t.raised);
        setColour (TooltipWindow::textColourId, t.text);
        setColour (TooltipWindow::outlineColourId, t.border);
        setColour (FileChooserDialogBox::titleTextColourId, t.text);
        // file / sample chooser: the lists and boxes take their colours from here (the stock defaults are white-on-dark and vanish on light themes)
        setColour (DirectoryContentsDisplayComponent::textColourId, t.text);
        setColour (DirectoryContentsDisplayComponent::highlightColourId, t.accent.withAlpha (t.dark ? 0.55f : 0.35f));
        setColour (DirectoryContentsDisplayComponent::highlightedTextColourId, t.dark ? t.accentText : t.text);
        setColour (FileBrowserComponent::currentPathBoxBackgroundColourId, t.field);
        setColour (FileBrowserComponent::currentPathBoxTextColourId, t.text);
        setColour (FileBrowserComponent::currentPathBoxArrowColourId, t.textDim);
        setColour (FileBrowserComponent::filenameBoxBackgroundColourId, t.field);
        setColour (FileBrowserComponent::filenameBoxTextColourId, t.text);
        setColour (FileChooserDialogBox::titleTextColourId, t.text);
        setColour (TreeView::backgroundColourId, Colours::transparentBlack);
        setColour (TreeView::linesColourId, t.border);
        setColour (TreeView::dragAndDropIndicatorColourId, t.accent);
        setColour (TreeView::selectedItemBackgroundColourId, t.accent.withAlpha (0.35f));
        setColour (DirectoryContentsDisplayComponent::highlightColourId, t.accent.withAlpha (t.dark ? 0.55f : 0.35f));
        setColour (ProgressBar::backgroundColourId, t.raised);
        setColour (ProgressBar::foregroundColourId, t.accent);
    }

    //==========================================================================
    juce::Font getTextButtonFont (juce::TextButton& b, int h) override { const float s = topFontScale (b); return uiFont (juce::jmin (13.5f * s, (float) h * 0.5f * s + 2.0f), true); }
    // "fontScale" (a property of a slider or box on the scaled synth page): the text follows the size of the page, down to a readable size
    static float pageFontScale (const juce::Component* c)
    {
        if (c != nullptr && c->getProperties().contains ("fontScale")) return juce::jmax (0.58f, (float) c->getProperties()["fontScale"]);
        return 1.0f;
    }
    juce::Font getLabelFont (juce::Label& l) override { return uiFont (13.0f * topFontScale (l) * pageFontScale (l.getParentComponent())); }
    juce::Font getComboBoxFont (juce::ComboBox& c) override { return uiFont (13.0f * topFontScale (c) * pageFontScale (&c)); }
    juce::Font getPopupMenuFont() override { return uiFont (13.5f); }
    juce::Font getMenuBarFont (juce::MenuBarComponent&, int, const juce::String&) override { return uiFont (13.0f); }
    juce::Font getAlertWindowMessageFont() override { return uiFont (14.0f); }
    juce::Font getAlertWindowTitleFont() override { return uiFont (17.0f, true); }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& baseColour,
                               bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        if (b.getProperties().contains ("railColour"))   // a page button of the black bar at the left of the synth (0.3.133): every page has its own colour; the page that is shown is filled with it
        {
            const juce::Colour rc ((juce::uint32) (int) b.getProperties()["railColour"]);
            const float hv = HoverAnim::get().level (b, over || down);
            if (on)
            {
                if (! th.retro) softGlow (g, r, 7.0f, rc, 0.5f + 0.25f * hv, 5);
                g.setGradientFill (vGradient (r, rc.brighter (0.14f + 0.08f * hv), rc.darker (0.16f)));
                tk::sqFill (g, r, 7.0f);
            }
            else
            {
                g.setGradientFill (vGradient (r, rc.withAlpha (0.24f + 0.18f * hv), rc.withAlpha (0.09f + 0.12f * hv)));
                tk::sqFill (g, r, 7.0f);
                g.setColour (rc.withAlpha (0.55f + 0.35f * hv));
                tk::sqDraw (g, r, 7.0f, 1.0f);
            }
            return;
        }
        if ((bool) b.getProperties()["tab"] && th.lumen > 0)   // Lumen: the shown tab is a flat accent pill, the others only light up under the mouse
        {
            const float hv = HoverAnim::get().level (b, over);
            if (on) { g.setColour (th.accent); tk::sqFill (g, r, 7.0f); }
            else if (hv > 0.01f) { g.setColour (th.raised.withAlpha (hv)); tk::sqFill (g, r, 7.0f); }
            return;
        }
        if ((bool) b.getProperties()["tab"])
        {
            if (on)
            {
                if (! th.retro) softGlow (g, r, 8.0f, th.accent, 0.45f, 5);
                g.setGradientFill (vGradient (r, th.accent.withAlpha (th.dark ? 0.38f : 0.28f), th.accent.withAlpha (th.dark ? 0.12f : 0.08f)));
                tk::sqFill (g, r, 8.0f);
                g.setColour (th.accent.withAlpha (0.55f));
                tk::sqDraw (g, r, 8.0f, 1.0f);
                if (! th.retro)
                {
                    g.setColour (th.accent.withAlpha (0.35f));
                    tk::sqFill (g, r.getX() + 10, r.getBottom() - 5.0f, r.getWidth() - 20, 5.0f, 2.5f);
                }
                g.setGradientFill (accentGradient (r, th));
                tk::sqFill (g, r.getX() + 12, r.getBottom() - 3.0f, r.getWidth() - 24, 3.0f, 1.5f);
            }
            else
            {
                const float hv = HoverAnim::get().level (b, over);
                if (hv > 0.01f)
                {
                    if (! th.retro) softGlow (g, r, 8.0f, th.accent, 0.35f * hv, 4);
                    g.setColour (th.raised.withAlpha (0.7f * hv));
                    tk::sqFill (g, r, 8.0f);
                }
            }
            return;
        }
        if ((bool) b.getProperties()["slot"] && th.studio)
        {
            const float hv = HoverAnim::get().level (b, over);
            const bool own = b.getProperties().contains ("fxA");
            auto run = accentGradient (r, th);
            if (own)
            {
                auto col = [&] (const char* k) { return juce::Colour ((juce::uint32) (juce::int64) b.getProperties()[k]); };
                run = juce::ColourGradient (col ("fxA"), r.getX(), 0.0f, col ("fxC"), r.getRight(), 0.0f, false);
                run.addColour (0.5, col ("fxB"));
            }
            if (on) { g.setGradientFill (run); tk::sqFill (g, r, 6.0f); if (hv > 0.01f) { g.setColour (juce::Colours::white.withAlpha (0.18f * hv)); tk::sqFill (g, r, 6.0f); } return; }
            g.setColour (th.field.interpolatedWith (th.raised, hv)); tk::sqFill (g, r, 6.0f);
            if (own) { run.multiplyOpacity (0.55f); g.setGradientFill (run); } else g.setColour (th.border);   // (switched off: only the rim keeps the colour)
            tk::sqDraw (g, r, 6.0f, 1.0f);
            return;
        }
        if ((bool) b.getProperties()["slot"])
        {
            const float hv = HoverAnim::get().level (b, over);
            if (! th.retro && (on || hv > 0.01f)) softGlow (g, r, 6.0f, th.accent, on ? 0.35f + 0.25f * hv : 0.5f * hv, 4);
            g.setGradientFill (vGradient (r, on ? th.accent.withAlpha (th.dark ? 0.34f : 0.22f) : (over ? th.raised.brighter (0.05f) : th.field.brighter (th.dark ? 0.05f : 0.0f)),
                                          on ? th.accent.withAlpha (th.dark ? 0.16f : 0.10f) : (over ? th.raised : th.field.darker (th.dark ? 0.08f : 0.02f))));
            tk::sqFill (g, r, 6.0f);
            g.setColour (on ? th.accent.withAlpha (0.7f) : th.border);
            tk::sqDraw (g, r, 6.0f, 1.0f);
            return;
        }
        if (th.retro)
        {
            const auto full = b.getLocalBounds().toFloat();
            g.setColour (on ? juce::Colour (0xffd8d8d8) : th.panel);
            g.fillRect (full);
            drawWin95Bevel (g, full, on || down);
            return;
        }
        if (th.studio)   // the chips of the effect panels: flat and quiet when off, the run of the accent when on
        {
            const float rad = dynamic_cast<juce::Slider*> (b.getParentComponent()) != nullptr ? 4.0f : 7.0f;
            const float hv = HoverAnim::get().level (b, over || down);
            const auto lit = b.findColour (juce::TextButton::buttonOnColourId);
            if (on)
            {
                if (lit == th.accent) g.setGradientFill (accentGradient (r, th)); else g.setColour (lit);
                tk::sqFill (g, r, rad);
                if (hv > 0.01f || down) { g.setColour (juce::Colours::white.withAlpha (down ? 0.22f : 0.14f * hv)); tk::sqFill (g, r, rad); }
            }
            else
            {
                const auto base = baseColour == th.panel ? th.panel : baseColour;
                g.setColour (down ? th.raised.brighter (0.15f) : base.interpolatedWith (th.raised.brighter (0.08f), hv));
                tk::sqFill (g, r, rad);
                if (hv > 0.01f) g.setGradientFill (accentGradient (r, th)); else g.setColour (th.border);
                tk::sqDraw (g, r, rad, 1.0f);
            }
            return;
        }
        if (th.lumen > 0)   // Lumen: flat; off = the plate with a hairline, on = its own colour (the accent), the mouse lightens it
        {
            const float rad = dynamic_cast<juce::Slider*> (b.getParentComponent()) != nullptr ? 4.0f : 7.0f;
            const float hv = HoverAnim::get().level (b, over || down);
            if (on)
            {
                auto lit = b.findColour (juce::TextButton::buttonOnColourId);
                g.setColour (down ? lit.darker (0.1f) : lit.interpolatedWith (th.dark ? juce::Colours::white : juce::Colours::black, 0.08f * hv));
                tk::sqFill (g, r, rad);
            }
            else
            {
                const auto base = baseColour == th.panel || baseColour.isTransparent() ? th.panel : baseColour;
                g.setColour (down ? th.raised.darker (0.05f) : base.interpolatedWith (th.raised, hv));
                tk::sqFill (g, r, rad);
                g.setColour (th.border.interpolatedWith (th.textDim, 0.35f * hv));
                tk::sqDraw (g, r, rad, 1.0f);
            }
            return;
        }
        juce::Colour fill = on ? b.findColour (juce::TextButton::buttonOnColourId) : baseColour;
        if (! on) fill = down ? th.raised.brighter (0.12f) : over ? th.raised : th.panel.interpolatedWith (th.raised, th.dark ? 0.4f : 0.2f);
        else if (down) fill = fill.brighter (0.15f);
        else if (over) fill = fill.brighter (0.08f);
        // the small - / + buttons of a number box are part of that box: same height, same gentle corners
        const float rad = dynamic_cast<juce::Slider*> (b.getParentComponent()) != nullptr ? 4.0f : 8.0f;
        const float hv = HoverAnim::get().level (b, over || down);
        if (on) softGlow (g, r, rad, fill, 0.55f + 0.35f * hv, 5);
        else
        {
            softShadow (g, r, rad, th.dark ? 0.55f : 0.07f, 3, 1.0f);
            if (hv > 0.01f) softGlow (g, r, rad, th.accent, 0.7f * hv, 5);
        }
        if (on && fill == th.accent && ! down) g.setGradientFill (accentGradient (r, th));
        else g.setGradientFill (vGradient (r, down ? fill.darker (0.12f) : fill.brighter ((on ? 0.05f : 0.03f) + 0.10f * hv),
                                           down ? fill.brighter (0.04f) : fill.darker (on ? 0.05f : 0.045f)));
        tk::sqFill (g, r, rad);
        if (! on)
        {
            g.setColour (th.border.withAlpha (0.6f));
            tk::sqDraw (g, r, rad, 1.0f);
        }
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        const bool tab = (bool) b.getProperties()["tab"];
        juce::Colour c = b.findColour (b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId);
        if (tab) c = b.getToggleState() ? (th.lumen > 0 ? th.accentText : th.text) : th.textDim;
        if (b.getProperties().contains ("railColour"))   // (the black bar of the synth: dark lettering on the lit page, the page colour on the others)
        {
            const juce::Colour rc ((juce::uint32) (int) b.getProperties()["railColour"]);
            c = b.getToggleState() ? (rc.getPerceivedBrightness() > 0.5f ? juce::Colour (0xff0b0e12) : juce::Colour (0xfff6f8fb)) : rc.brighter (th.dark ? 0.25f : 0.0f);
            g.setColour (c);
            g.setFont (uiFont (13.0f, true));
            g.drawText (b.getButtonText(), b.getLocalBounds().reduced (4, 0), juce::Justification::centred, true);
            return;
        }
        if ((bool) b.getProperties()["slot"]) { c = b.getToggleState() ? (th.studio ? th.accentText : th.text) : th.textDim; g.setFont (uiFont (12.0f, b.getToggleState())); g.setColour (c); g.drawText (b.getButtonText(), b.getLocalBounds().reduced (6, 0), juce::Justification::centred, true); return; }
        if (! b.isEnabled()) c = c.withAlpha (0.4f);
        g.setColour (c);
        if (b.getButtonText() == "+" || b.getButtonText() == "-")   // (0.3.264: drawn, so a narrow button never shows "...")
        {
            const auto m = b.getLocalBounds().toFloat().getCentre();
            const float a = juce::jlimit (3.0f, 5.5f, (float) juce::jmin (b.getWidth(), b.getHeight()) * 0.24f);
            g.fillRect (m.x - a, m.y - 0.8f, 2.0f * a, 1.6f);
            if (b.getButtonText() == "+") g.fillRect (m.x - 0.8f, m.y - a, 1.6f, 2.0f * a);
            return;
        }
        g.setFont (tab ? uiFont (13.5f, true) : getTextButtonFont (b, b.getHeight()));
        g.drawText (b.getButtonText(), b.getLocalBounds().reduced (4, 0), juce::Justification::centred, true);
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override
    {
        const auto r = b.getLocalBounds().toFloat();
        const float tw = 28.0f, tH = 16.0f;
        // "labelAbove" (the switches of the top bar): the name sits centred above the switch, so every switch takes the same room
        const bool above = (bool) b.getProperties()["labelAbove"];
        const float lh = 14.0f * topFontScale (b);
        auto track = above ? juce::Rectangle<float> (r.getCentreX() - tw / 2, r.getCentreY() - (lh + 2.0f + tH) / 2 + lh + 2.0f, tw, tH)
                           : juce::Rectangle<float> (r.getX() + 2, r.getCentreY() - tH / 2, tw, tH);
        const bool on = b.getToggleState();
        if (on && ! th.retro) softGlow (g, track, tH / 2, th.accent, 0.5f, 4);
        if (on) g.setGradientFill (accentGradient (track, th));
        else g.setGradientFill (vGradient (track, over ? th.raised.brighter (0.1f) : th.raised.darker (0.12f), th.raised));
        tk::sqFill (g, track, tH / 2);
        const float kx = on ? track.getRight() - tH + 2 : track.getX() + 2;
        if (! th.retro) { g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillEllipse (kx, track.getY() + 3.0f, tH - 4, tH - 4); }
        g.setGradientFill (juce::ColourGradient (on ? juce::Colours::white : th.text.withAlpha (0.8f), kx, track.getY() + 2, on ? juce::Colour (0xffd8dcec) : th.textDim, kx, track.getY() + tH - 2, false));
        g.fillEllipse (kx, track.getY() + 2, tH - 4, tH - 4);
        g.setColour (b.isEnabled() ? th.text : th.textDim);
        if (above)
        {
            g.setFont (uiFont (11.0f * topFontScale (b), true));
            g.drawText (b.getButtonText(), 0, (int) (track.getY() - 2.0f - lh), b.getWidth(), (int) lh, juce::Justification::centred, false);
            return;
        }
        g.setFont (uiFont (13.0f * topFontScale (b)));
        g.drawText (b.getButtonText(), (int) track.getRight() + 8, 0, b.getWidth() - (int) track.getRight() - 8, b.getHeight(),
                    juce::Justification::centredLeft, true);
    }

    //==========================================================================
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
        const float d = juce::jmin (r.getWidth(), r.getHeight());
        r = r.withSizeKeepingCentre (d, d);
        const float rad = d / 2 - 1.5f;
        const auto c = r.getCentre();
        const float ang = a0 + pos * (a1 - a0);
        if (th.lumen > 0)   // the Lumen dial: a thin track ring, the value as an accent arc on it, a flat body with a pointer line
        {
            const float hv = HoverAnim::get().level (s, s.isMouseOverOrDragging());
            const float thick = juce::jlimit (2.0f, 3.5f, d * 0.07f);
            const bool two = s.getMinimum() < 0 && s.getMaximum() > 0;
            const float start = two ? a0 + (a1 - a0) * (float) s.valueToProportionOfLength (0.0) : a0;
            juce::Path back, arc;
            back.addCentredArc (c.x, c.y, rad - thick * 0.5f, rad - thick * 0.5f, 0.0f, a0, a1, true);
            arc.addCentredArc (c.x, c.y, rad - thick * 0.5f, rad - thick * 0.5f, 0.0f, juce::jmin (start, ang), juce::jmax (start, ang), true);
            g.setColour (th.border.interpolatedWith (th.textDim, 0.25f)); g.strokePath (back, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            if (std::abs (ang - start) > 0.015f)
            {
                g.setColour (s.isEnabled() ? th.accent : th.textDim.withAlpha (0.5f));
                g.strokePath (arc, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            const float br = rad - thick - juce::jmax (3.0f, d * 0.08f);
            const auto body = juce::Rectangle<float> (c.x - br, c.y - br, br * 2.0f, br * 2.0f);
            g.setColour (th.panel.interpolatedWith (th.raised, 0.5f + 0.5f * hv)); g.fillEllipse (body);
            g.setColour (th.border); g.drawEllipse (body.reduced (0.5f), 1.0f);
            g.setColour (s.isEnabled() ? th.text : th.textDim);
            g.drawLine (c.x + std::sin (ang) * br * 0.35f, c.y - std::cos (ang) * br * 0.35f, c.x + std::sin (ang) * (br - 2.0f), c.y - std::cos (ang) * (br - 2.0f), 2.0f);
            return;
        }
        if (th.studio)   // the dial of the effect panels: a dark round body, the value as a run of colour around it, a dot for the pointer
        {
            const float hv = HoverAnim::get().level (s, s.isMouseOverOrDragging());
            const float thick = juce::jlimit (2.2f, 4.5f, d * 0.085f), pin = juce::jlimit (2.6f, 5.5f, d * 0.11f);
            const auto body = r.withSizeKeepingCentre ((rad - thick - 1.5f) * 2.0f, (rad - thick - 1.5f) * 2.0f);
            g.setGradientFill (juce::ColourGradient (th.raised.brighter (0.03f + 0.18f * hv), c.x, body.getY(), th.field, c.x, body.getBottom(), false));
            g.fillEllipse (body);
            const bool two = s.getMinimum() < 0 && s.getMaximum() > 0;
            const float start = two ? a0 + (a1 - a0) * (float) s.valueToProportionOfLength (0.0) : a0;
            juce::Path back, arc;
            back.addCentredArc (c.x, c.y, rad, rad, 0.0f, a0, a1, true);
            arc.addCentredArc (c.x, c.y, rad, rad, 0.0f, juce::jmin (start, ang), juce::jmax (start, ang), true);
            g.setColour (th.border); g.strokePath (back, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            if (std::abs (ang - start) > 0.015f)
            {
                g.setGradientFill (accentGradient (r, th));
                if (! s.isEnabled()) g.setColour (th.textDim.withAlpha (0.5f));
                g.strokePath (arc, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            const float reach = juce::jmax (1.0f, body.getWidth() * 0.5f - pin * 0.9f);
            g.setColour (s.isEnabled() ? th.text : th.textDim);
            g.fillEllipse (c.x + std::sin (ang) * reach - pin * 0.5f, c.y - std::cos (ang) * reach - pin * 0.5f, pin, pin);
            return;
        }
        juce::Path bg;
        bg.addCentredArc (c.x, c.y, rad, rad, 0.0f, a0, a1, true);
        g.setColour (th.dark ? juce::Colours::black.withAlpha (0.45f) : th.border);
        g.strokePath (bg, juce::PathStrokeType (4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (th.raised);
        g.strokePath (bg, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const bool bipolar = s.getMinimum() < 0 && s.getMaximum() > 0;
        const float from = bipolar ? (a0 + a1) * 0.5f : a0;
        juce::Path v;
        v.addCentredArc (c.x, c.y, rad, rad, 0.0f, juce::jmin (from, ang), juce::jmax (from, ang), true);
        if (! th.retro)
        {
            const float hv = HoverAnim::get().level (s, s.isMouseOverOrDragging());
            g.setColour (th.accent.withAlpha (0.18f + 0.22f * hv));
            g.strokePath (v, juce::PathStrokeType (8.0f + 3.0f * hv, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (th.accent.withAlpha (0.30f + 0.2f * hv));
            g.strokePath (v, juce::PathStrokeType (5.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setGradientFill (juce::ColourGradient (th.accent, c.x - rad, c.y + rad, accentEnd (th), c.x + rad, c.y - rad, false));
        g.strokePath (v, juce::PathStrokeType (3.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const auto body = juce::Rectangle<float> (c.x - rad + 5, c.y - rad + 5, (rad - 5) * 2, (rad - 5) * 2);
        if (! th.retro)
        {
            for (int i = 4; i >= 1; --i)
            {
                g.setColour (juce::Colours::black.withAlpha (0.08f * (float) i / 4.0f));
                g.fillEllipse (body.expanded ((float) (5 - i) * 0.7f).translated (0.0f, 1.8f));
            }
            g.setGradientFill (juce::ColourGradient (th.raised.brighter (th.dark ? 0.05f : 0.0f), body.getX(), body.getY(), th.panel.darker (th.dark ? 0.08f : 0.05f), body.getRight(), body.getBottom(), false));
            g.fillEllipse (body);
            g.setColour (juce::Colours::white.withAlpha (th.dark ? 0.10f : 0.7f));
            g.drawEllipse (body.reduced (0.5f), 1.0f);
        }
        else
        {
            g.setColour (th.panel);
            g.fillEllipse (body);
        }
        const float ix = c.x + std::sin (ang) * (rad - 5), iy = c.y - std::cos (ang) * (rad - 5);
        g.setColour (th.text);
        g.drawLine (c.x + std::sin (ang) * (rad - 11), c.y - std::cos (ang) * (rad - 11), ix, iy, 2.0f);
    }

    int getSliderThumbRadius (juce::Slider&) override { return 7; }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                           juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        if (style == juce::Slider::LinearVertical)
        {
            const float cx = (float) x + w * 0.5f;
            const float top = (float) y + 6, bot = (float) y + h - 6;
            g.setColour (th.raised);
            tk::sqFill (g, cx - 2.5f, top, 5.0f, bot - top, 2.5f);
            if (! th.retro) { g.setColour (th.accent.withAlpha (0.18f)); tk::sqFill (g, cx - 5.0f, pos, 10.0f, bot - pos, 5.0f); }
            g.setGradientFill (accentGradient ({ cx - 2.5f, pos, 5.0f, bot - pos }, th, false));
            tk::sqFill (g, cx - 2.5f, pos, 5.0f, bot - pos, 2.5f);
            // unity tick
            const auto thumb = juce::Rectangle<float> (cx - 12, pos - 6, 24, 12);
            if (! th.retro) softShadow (g, thumb, 4.0f, 0.8f, 4, 2.5f);
            g.setGradientFill (vGradient (thumb, th.dark ? juce::Colour (0xfffbfcff) : juce::Colours::white, th.dark ? juce::Colour (0xffc9cee0) : juce::Colour (0xffe6e9f3)));
            tk::sqFill (g, thumb, 4.0f);
            g.setColour (th.dark ? juce::Colours::transparentBlack : th.border);
            tk::sqDraw (g, thumb.reduced (0.5f), 4.0f, 1.0f);
            g.setColour (th.accent);
            tk::sqFill (g, cx - 7, pos - 1, 14, 2, 1.0f);
        }
        else if (style == juce::Slider::LinearHorizontal)
        {
            const float cy = (float) y + h * 0.5f;
            const float l = (float) x + 4, r = (float) x + w - 4;
            g.setColour (th.raised);
            tk::sqFill (g, l, cy - 2.5f, r - l, 5.0f, 2.5f);
            g.setGradientFill (accentGradient ({ l, cy - 2.5f, juce::jmax (1.0f, pos - l), 5.0f }, th));
            tk::sqFill (g, l, cy - 2.5f, pos - l, 5.0f, 2.5f);
            if (! th.retro) { g.setColour (juce::Colours::black.withAlpha (0.3f)); g.fillEllipse (pos - 7, cy - 4.5f, 14, 14); g.setColour (th.accent.withAlpha (0.25f)); g.fillEllipse (pos - 10, cy - 10, 20, 20); }
            g.setGradientFill (juce::ColourGradient (juce::Colours::white, pos, cy - 7, juce::Colour (0xffd0d4e4), pos, cy + 7, false));
            g.fillEllipse (pos - 7, cy - 7, 14, 14);
            g.setColour (th.accent);
            g.drawEllipse (pos - 7, cy - 7, 14, 14, 2.0f);
        }
        else
            LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, 0, 0, style, s);
    }

    //==========================================================================
    void drawComboBox (juce::Graphics& g, int w, int h, bool down, int, int, int, int, juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setGradientFill (vGradient (r, down ? th.raised : th.field.darker (th.dark ? 0.05f : 0.03f), down ? th.raised : th.field.brighter (th.dark ? 0.04f : 0.0f)));
        tk::sqFill (g, r, 7.0f);
        if (! th.retro) { g.setColour (juce::Colours::black.withAlpha (th.dark ? 0.14f : 0.08f)); g.drawLine (r.getX() + 6, r.getY() + 1.0f, r.getRight() - 6, r.getY() + 1.0f, 1.2f); }
        const float hv = HoverAnim::get().level (box, box.isMouseOver (true));
        if (! th.retro && (box.hasKeyboardFocus (true) || hv > 0.01f)) softGlow (g, r, 7.0f, th.accent, box.hasKeyboardFocus (true) ? 0.5f : 0.5f * hv, 4);
        g.setColour (box.hasKeyboardFocus (true) ? th.accent : th.border);
        tk::sqDraw (g, r, 7.0f, 1.0f);
        juce::Path p;
        const float cx = (float) w - 14, cy = (float) h * 0.5f;
        p.startNewSubPath (cx - 4, cy - 2); p.lineTo (cx, cy + 2); p.lineTo (cx + 4, cy - 2);
        g.setColour (th.textDim);
        g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& l) override
    {
        l.setBounds (8, 1, box.getWidth() - 28, box.getHeight() - 2);
        l.setFont (getComboBoxFont (box));
    }

    void fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor& e) override
    {
        const auto bgc = e.findColour (juce::TextEditor::backgroundColourId);
        g.setGradientFill (vGradient ({ 0.0f, 0.0f, (float) w, (float) h }, bgc.darker (th.dark ? 0.05f : 0.03f), bgc.brighter (th.dark ? 0.03f : 0.0f)));
        tk::sqFill (g, 0, 0, (float) w, (float) h, 7.0f);
        if (! th.retro) { g.setColour (juce::Colours::black.withAlpha (th.dark ? 0.14f : 0.08f)); g.drawLine (6.0f, 1.0f, (float) w - 6.0f, 1.0f, 1.2f); }
    }

    void drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& e) override
    {
        if (! e.isEnabled()) return;
        const bool focus = e.hasKeyboardFocus (true) && ! e.isReadOnly();
        if (focus && ! th.retro) softGlow (g, { 0.5f, 0.5f, (float) w - 1, (float) h - 1 }, 7.0f, th.accent, 0.5f, 4);
        g.setColour (focus ? th.accent : th.border);
        tk::sqDraw (g, 0.5f, 0.5f, (float) w - 1, (float) h - 1, 7.0f, focus ? 1.6f : 1.0f);
    }

    //==========================================================================
    void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
    {
        g.setGradientFill (vGradient ({ 0.0f, 0.0f, (float) w, (float) h }, th.raised.brighter (th.dark ? 0.06f : 0.0f), th.raised.darker (th.dark ? 0.08f : 0.03f)));
        g.fillAll();
        g.setColour (juce::Colours::white.withAlpha (th.dark ? 0.07f : 0.6f));
        g.drawLine (1.0f, 1.0f, (float) w - 1.0f, 1.0f, 1.0f);
        g.setColour (th.border.brighter (0.15f));
        g.drawRect (0, 0, w, h, 1);
    }

    int getPopupMenuBorderSize() override { return 5; }

    void drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive, bool isHighlighted,
                            bool isTicked, bool hasSubMenu, const juce::String& text, const juce::String& shortcut,
                            const juce::Drawable*, const juce::Colour* textColour) override
    {
        if (isSeparator)
        {
            g.setColour (th.border.brighter (0.2f));
            g.fillRect (area.getX() + 8, area.getCentreY(), area.getWidth() - 16, 1);
            return;
        }
        auto r = area.reduced (2, 1).toFloat();
        if (isHighlighted && isActive)
        {
            if (! th.retro) softGlow (g, r, 6.0f, th.accent, 0.35f, 3);
            g.setGradientFill (th.studio ? accentGradient (r, th) : vGradient (r, th.accent.brighter (0.12f), th.accent.darker (0.1f)));
            tk::sqFill (g, r, 6.0f);
        }
        juce::Colour c = textColour != nullptr ? *textColour : th.text;
        if (isHighlighted && isActive) c = th.accentText;
        if (! isActive) c = c.withAlpha (0.4f);
        g.setColour (c);
        g.setFont (getPopupMenuFont());
        auto t = area.reduced (14, 0);
        if (isTicked)
        {
            g.setColour (isHighlighted ? th.accentText : th.accent2);
            g.fillEllipse ((float) area.getX() + 6, (float) area.getCentreY() - 2.5f, 5.0f, 5.0f);
            g.setColour (c);
        }
        if (shortcut.isNotEmpty())
        {
            g.setColour (c.withAlpha (0.6f));
            g.setFont (uiFont (12.0f));
            g.drawText (shortcut, t, juce::Justification::centredRight, false);
            g.setColour (c);
            g.setFont (getPopupMenuFont());
        }
        g.drawText (text, t.withTrimmedRight (hasSubMenu ? 14 : 0), juce::Justification::centredLeft, true);
        if (hasSubMenu)
        {
            juce::Path p;
            const float x = (float) area.getRight() - 14, y = (float) area.getCentreY();
            p.startNewSubPath (x, y - 4); p.lineTo (x + 4, y); p.lineTo (x, y + 4);
            g.strokePath (p, juce::PathStrokeType (1.5f));
        }
    }

    //==========================================================================
    void drawMenuBarBackground (juce::Graphics& g, int w, int h, bool, juce::MenuBarComponent&) override
    {
        g.setColour (th.window);
        g.fillRect (0, 0, w, h);
    }

    int getMenuBarItemWidth (juce::MenuBarComponent& m, int idx, const juce::String& text) override
    {
        return juce::roundToInt (juce::GlyphArrangement::getStringWidth (getMenuBarFont (m, idx, text), text)) + 22;
    }

    void drawMenuBarItem (juce::Graphics& g, int w, int h, int, const juce::String& text, bool over, bool open, bool, juce::MenuBarComponent& m) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (2.0f, 3.0f);
        if (open || over)
        {
            g.setColour (open ? th.raised : th.raised.withAlpha (0.6f));
            tk::sqFill (g, r, 6.0f);
        }
        g.setColour (open || over ? th.text : th.textDim);
        g.setFont (getMenuBarFont (m, 0, text));
        g.drawText (text, 0, 0, w, h, juce::Justification::centred, false);
    }

    //==========================================================================
    int getDefaultScrollbarWidth() override { return 10; }
    bool areScrollbarButtonsVisible() override { return false; }

    void drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int start, int size,
                        bool over, bool down) override
    {
        g.setColour (th.dark ? juce::Colour (0x10ffffff) : juce::Colour (0x0c000000));
        tk::sqFill (g, (float) x + 2, (float) y + 2, (float) w - 4, (float) h - 4, 3.0f);
        auto t = vertical ? juce::Rectangle<float> ((float) x + 2, (float) (y + start), (float) w - 4, (float) size)
                          : juce::Rectangle<float> ((float) (x + start), (float) y + 2, (float) size, (float) h - 4);
        g.setColour (th.textDim.withAlpha (down ? 0.9f : over ? 0.7f : 0.45f));
        tk::sqFill (g, t, 3.0f);
    }

    void drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setGradientFill (vGradient (r, th.raised.brighter (th.dark ? 0.08f : 0.0f), th.raised.darker (0.05f)));
        tk::sqFill (g, r, 6.0f);
        g.setColour (th.border.brighter (0.2f));
        tk::sqDraw (g, r, 6.0f, 1.0f);
        g.setColour (th.text);
        g.setFont (uiFont (12.5f));
        g.drawText (text, 8, 0, w - 16, h, juce::Justification::centredLeft, true);
    }

    // message boxes (save changes?, confirmations, errors): the card of the theme, a thin border, a small icon in the accent colour (or amber / red for warnings)
    void drawAlertBox (juce::Graphics& g, juce::AlertWindow& alert, const juce::Rectangle<int>&, juce::TextLayout& textLayout) override
    {
        const float corner = th.retro ? 0.0f : 8.0f;
        auto bounds = alert.getLocalBounds();
        g.setColour (th.border.brighter (th.dark ? 0.2f : 0.0f));
        g.fillRoundedRectangle (bounds.toFloat(), corner);
        const auto inner = bounds.reduced (1);
        g.setColour (alert.findColour (juce::AlertWindow::backgroundColourId));
        g.fillRoundedRectangle (inner.toFloat(), juce::jmax (0.0f, corner - 1.0f));

        int iconSpaceUsed = 0;
        if (alert.getAlertType() != juce::MessageBoxIconType::NoIcon)
        {
            const bool warn = alert.getAlertType() == juce::MessageBoxIconType::WarningIcon;
            const auto col = warn ? juce::Colour (0xffe8a33d) : th.accent;
            const float d = 40.0f;
            const auto ic = juce::Rectangle<float> (24.0f, 30.0f, d, d);
            g.setColour (col.withAlpha (0.18f));
            if (warn) { juce::Path tri; tri.addTriangle (ic.getCentreX(), ic.getY(), ic.getRight(), ic.getBottom(), ic.getX(), ic.getBottom()); g.fillPath (tri.createPathWithRoundedCorners (5.0f)); }
            else g.fillEllipse (ic);
            g.setColour (col);
            g.setFont (uiFont (d * 0.62f, true));
            const char ch = warn ? '!' : alert.getAlertType() == juce::MessageBoxIconType::InfoIcon ? 'i' : '?';
            g.drawText (juce::String::charToString ((juce::juce_wchar) ch), ic.translated (0.0f, warn ? 4.0f : 0.0f), juce::Justification::centred, false);
            iconSpaceUsed = 80;
        }
        g.setColour (alert.findColour (juce::AlertWindow::textColourId));
        textLayout.draw (g, juce::Rectangle<int> (inner.getX() + iconSpaceUsed, 30, inner.getWidth() - iconSpaceUsed, inner.getHeight() - getAlertWindowButtonHeight() - 20).toFloat());
    }

    void drawCallOutBoxBackground (juce::CallOutBox&, juce::Graphics& g, const juce::Path& path, juce::Image&) override
    {
        g.setColour (th.raised);
        g.fillPath (path);
        g.setColour (th.border.brighter (0.25f));
        g.strokePath (path, juce::PathStrokeType (1.0f));
    }

private:
    Theme th = themeByName ("Aurora");
};
} // namespace tk
