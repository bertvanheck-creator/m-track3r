// The colours and surfaces of the synth pages (0.3.163, three looks since 0.3.208): the manner of the effect panels (FxPanel.h). A panel for every section, its
// title in the colours of what it does, the same dials and choices as the effects. Looks: Blue (the front panel of the reference), Dark and Light; both of the
// last two take their surfaces from the colour theme of the program (Config), or a fixed graphite / cream when the theme is of the other kind. "Follow theme"
// (mode 0) is Dark with a dark theme and Light with a light one. The screens (LCD, pictures) stay dark in every look so the traces stay readable.
#pragma once
#include "FxPanel.h"
#include "Config.h"

namespace tk
{
namespace synfx
{
// which colours a section wears
constexpr int kSource = 0, kFilter = 1, kAmp = 2, kTone = 3, kScreen = 4, kMotion = 5, kHues = 6;

// everything that is not an accent: the surfaces and the inks of one look
struct Pal
{
    juce::Colour page, body, well, plate, edge, ink, muted, onLit, tabBar, panelTop, panelBot, outline, lcd, lcdLine, lcdInk, header, accent, mod;
    juce::Colour hi, soft, washA, washB, litA, litB, discA, discB, shadow;   // 0.3.247, Orbit Desk in the theme: highlight, pill line, page wash, lit pill, round screen, shadow tint
    float accentMul = 1.0f;   // the accents are darkened a little on a light page so a coloured ring or text reads on it
    bool light = false;
};

inline int& skinStamp() { static int s = 1; return s; }

// the look of the synth pages: since 0.3.247 always 5, Orbit Desk (in the colours of the theme). The other numbers (1 blue, 2 dark, 3 light, 4 Console 5)
// are gone; the setting in the config file is not read any more.
inline int skinKind() { return 5; }

inline Pal makePal (int, const Theme& th)
{
    // 0.3.247: one look, Orbit Desk, in the colours of the theme of the program: the page, the floating cards, the text and the accent come from the theme;
    // the round screen stays dark in every theme (tinted towards the theme), so the traces on it read. (Blue, Dark, Light and Console 5 are gone.)
    Pal p;
    const bool dk = th.dark;
    p.light = ! dk;
    p.accent = th.accent; p.onLit = th.accentText;
    {   // the second colour (modulation, vowel B): the second accent of the theme, unless it is too close to the first
        const float dh = std::abs (th.accent2.getHue() - th.accent.getHue());
        p.mod = juce::jmin (dh, 1.0f - dh) > 0.08f ? th.accent2 : th.accent.withRotatedHue (0.45f);
    }
    p.page = th.window; p.body = th.card; p.plate = th.panel; p.edge = th.border;
    p.outline = dk ? th.border.brighter (0.45f) : th.border.darker (0.12f);
    p.ink = th.text; p.muted = th.textDim; p.tabBar = th.panel;
    const float hue = th.window.getHue(), sat = juce::jmin (0.35f, th.window.getSaturation() + 0.08f);
    p.well = juce::Colour::fromHSV (hue, sat, dk ? juce::jmin (0.11f, th.window.getBrightness() * 0.85f + 0.02f) : 0.13f, 1.0f);
    p.hi = dk ? th.raised.brighter (0.12f) : juce::Colours::white;               // highlights: the top edge of a card, a soft pill
    p.soft = dk ? th.border.brighter (0.2f) : th.border.interpolatedWith (th.accent, 0.12f);   // the line around a soft pill
    p.washA = dk ? th.window.brighter (0.06f) : th.card.interpolatedWith (juce::Colours::white, 0.5f);
    p.washB = dk ? th.window.darker (0.25f) : th.window.darker (0.03f).interpolatedWith (th.accent, 0.05f);
    p.litA = th.card.interpolatedWith (th.accent, dk ? 0.16f : 0.06f); p.litB = th.card.interpolatedWith (th.accent, dk ? 0.26f : 0.13f);
    p.discA = p.well.brighter (0.3f); p.discB = p.well.darker (0.35f);
    p.shadow = dk ? juce::Colours::black : th.accent.darker (0.6f).withMultipliedSaturation (0.6f);
    p.panelTop = p.body; p.panelBot = p.body; p.lcd = p.well; p.lcdLine = p.edge; p.lcdInk = juce::Colour (0xffeef1f6); p.header = p.lcd;
    return p;
}

inline const Pal& pal()
{
    static Pal p;
    static int built = 0;
    if (built != skinStamp()) { p = makePal (skinKind(), Config::get().theme()); built = skinStamp(); }
    return p;
}

// whatever wants to know that the look changed (the looks of the controls first, then the pages)
struct SkinWatcher
{
    virtual ~SkinWatcher() = default;
    virtual void skinChanged() = 0;
    virtual bool isLook() const { return false; }
};
inline std::vector<SkinWatcher*>& skinWatchers() { static std::vector<SkinWatcher*> w; return w; }
inline void refreshSkin()
{
    ++skinStamp();
    const auto list = skinWatchers();
    for (auto* w : list) if (w->isLook()) w->skinChanged();
    for (auto* w : list) if (! w->isLook()) w->skinChanged();
}

inline juce::Colour page()    { return pal().page; }
inline juce::Colour body()    { return pal().body; }
inline juce::Colour well()    { return pal().well; }     // (the screens and the dark wells: dark in every look)
inline juce::Colour plate()   { return pal().plate; }    // (a small panel inside a section)
inline juce::Colour edge()    { return pal().edge; }
inline juce::Colour ink()     { return pal().ink; }
inline juce::Colour muted()   { return pal().muted; }
inline juce::Colour onLit()   { return pal().onLit; }    // (the text on a lit button or tab)
inline juce::Colour tabBar()  { return pal().tabBar; }
inline juce::Colour lcd()     { return pal().lcd; }
inline juce::Colour lcdLine() { return pal().lcdLine; }
inline juce::Colour lcdInk()  { return pal().lcdInk; }
inline juce::Colour header()  { return pal().header; }
inline bool light()           { return pal().light; }
// 0.3.213: the lines and the quiet text on a screen (the screens are dark in every look): neutral in the tone of the look, not the old fixed blue-violet
inline juce::Colour scrLine()  { return pal().light ? juce::Colour (0xff3b4049) : pal().outline; }
inline juce::Colour scrMuted() { return pal().light ? juce::Colour (0xffa3a8b2) : pal().muted.brighter (0.25f); }

// the colours of a section as drawn on a banner (bright in every look: the text on it is dark)
inline fxui::Accent accentBase (int)   // 0.3.209: one accent per look (the section colours are gone)
{
    const auto c = pal().accent;
    return fxui::Accent { c, c, c };
}
inline fxui::Accent accent (int hue) { return accentBase (hue); }
inline juce::Colour modColour() { return pal().mod; }

inline juce::ColourGradient across (const fxui::Accent& a, float x0, float x1)
{
    juce::ColourGradient gr (a.a, x0, 0.0f, a.c, juce::jmax (x0 + 1.0f, x1), 0.0f, false);
    gr.addColour (0.5, a.b);
    return gr;
}
// the panel of a section
inline void card (juce::Graphics& g, juce::Rectangle<float> r, float radius)
{
    g.setGradientFill (juce::ColourGradient (pal().panelTop, 0.0f, r.getY(), pal().panelBot, 0.0f, r.getBottom(), false));
    g.fillRoundedRectangle (r, radius);
    g.setColour (pal().outline); g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
}
// a section of the page: a plain panel with a 1 px line (the banner is gone)
inline void panel (juce::Graphics& g, juce::Rectangle<float> r, int, float radius)
{
    g.setColour (pal().body); g.fillRoundedRectangle (r, radius);
    g.setColour (pal().edge); g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
}
// the name of a section: plain capitals (0.3.209: no coloured band)
inline void banner (juce::Graphics& g, juce::Rectangle<float> r, int, const juce::String& s, float size, float, float textW = 0.0f)
{
    g.setColour (pal().muted);
    g.setFont (uiFont (size * 0.62f, true));
    g.drawText (s.toUpperCase(), juce::Rectangle<float> (r.getX() + 8.0f, r.getY(), textW > 0.0f ? textW : r.getWidth() - 12.0f, r.getHeight()), juce::Justification::centredLeft, true);
}
// its title, in the colours of the section
inline void title (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, int hue, float size)
{
    const auto font = uiFont (size, true);
    const float w = juce::GlyphArrangement::getStringWidth (font, s);
    g.setGradientFill (across (accent (hue), r.getX(), r.getX() + juce::jmax (40.0f, w)));
    g.setFont (font);
    g.drawText (s, r, juce::Justification::centredLeft, true);
}
// the line under a title: the colours of the section, fading out
inline void rule (juce::Graphics& g, float x, float y, float w, int hue)
{
    const auto a = accent (hue);
    juce::ColourGradient gr (a.a.withAlpha (0.8f), x, 0.0f, a.c.withAlpha (0.0f), x + juce::jmax (1.0f, w), 0.0f, false);
    gr.addColour (0.5, a.b.withAlpha (0.35f));
    g.setGradientFill (gr);
    g.fillRect (x, y, w, 1.2f);
}
// 0.3.242: the small line icons of the Console 5 / Orbit Desk looks (the stage tabs, the headings of the cards); which one a name gets
inline int iconFor (const juce::String& s)
{
    const auto t = s.toLowerCase();
    if (t.contains ("filter")) return 1;
    if (t.contains ("env") || t.contains ("amp")) return 2;
    if (t.contains ("lfo") || t.contains ("motion") || t.contains ("move")) return 3;
    if (t.contains ("voice") || t.contains ("unison") || t.contains ("glide")) return 4;
    if (t.contains ("effect") || t.contains ("fx") || t.contains ("control") || t.contains ("macro")) return 5;
    if (t.contains ("matrix") || t.contains ("modul") || t.contains ("route")) return 6;
    if (t.contains ("shap") || t.contains ("warp") || t.contains ("fold") || t.contains ("drive")) return 7;
    return 0;
}
inline void icon (juce::Graphics& g, juce::Rectangle<float> r, int kind, juce::Colour c, float stroke = 1.7f)
{
    const float x = r.getX(), y = r.getY(), w = r.getWidth(), h = r.getHeight();
    auto P = [&] (float u, float v) { return juce::Point<float> (x + u * w, y + v * h); };
    juce::Path p;
    g.setColour (c);
    switch (kind)
    {
        case 1: p.startNewSubPath (P (0.0f, 0.3f)); p.lineTo (P (0.45f, 0.3f)); p.quadraticTo (P (0.62f, 0.22f), P (0.68f, 0.4f)); p.lineTo (P (0.95f, 0.95f)); break;   // a low-pass curve
        case 2: p.startNewSubPath (P (0.0f, 0.95f)); p.lineTo (P (0.18f, 0.08f)); p.lineTo (P (0.42f, 0.5f)); p.lineTo (P (0.72f, 0.5f)); p.lineTo (P (1.0f, 0.95f)); break;   // an envelope
        case 3: p.startNewSubPath (P (0.0f, 0.85f)); p.lineTo (P (0.25f, 0.15f)); p.lineTo (P (0.5f, 0.85f)); p.lineTo (P (0.75f, 0.15f)); p.lineTo (P (1.0f, 0.85f)); break;   // a zigzag
        case 4: for (int i = 0; i < 3; ++i) { const float u = 0.2f + 0.3f * (float) i, t = i == 1 ? 0.05f : 0.3f; p.startNewSubPath (P (u, t)); p.lineTo (P (u, 1.0f - t)); } break;   // voices
        case 5: for (int i = 0; i < 3; ++i) { const float v = 0.18f + 0.32f * (float) i, k = i == 1 ? 0.7f : 0.3f; p.startNewSubPath (P (0.0f, v)); p.lineTo (P (1.0f, v)); g.fillEllipse (P (k, v).x - 2.2f, P (k, v).y - 2.2f, 4.4f, 4.4f); } break;   // sliders
        case 6: for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) g.fillEllipse (P (0.12f + 0.38f * (float) i, 0.12f + 0.38f * (float) j).x - 1.8f, P (0.12f + 0.38f * (float) i, 0.12f + 0.38f * (float) j).y - 1.8f, 3.6f, 3.6f); return;   // a grid
        case 7: p.startNewSubPath (P (0.0f, 0.9f)); p.cubicTo (P (0.45f, 0.9f), P (0.2f, 0.1f), P (0.6f, 0.1f)); p.lineTo (P (1.0f, 0.1f)); break;   // a bent line
        default: p.startNewSubPath (P (0.0f, 0.5f));   // a wave
                 for (int i = 1; i <= 24; ++i) { const float u = (float) i / 24.0f; p.lineTo (P (u, 0.5f - 0.42f * std::sin (u * juce::MathConstants<float>::twoPi))); }
                 break;
    }
    g.strokePath (p, juce::PathStrokeType (stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
// a screw head of the Console 5 chassis
inline void screw (juce::Graphics& g, juce::Point<float> c, float rad)
{
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff4f3ee), c.x - rad, c.y - rad, juce::Colour (0xff9a9c96), c.x + rad, c.y + rad, false));
    g.fillEllipse (c.x - rad, c.y - rad, rad * 2.0f, rad * 2.0f);
    g.setColour (juce::Colour (0xff7d807a)); g.drawEllipse (c.x - rad, c.y - rad, rad * 2.0f, rad * 2.0f, 0.8f);
    g.drawLine (c.x - rad * 0.6f, c.y + rad * 0.3f, c.x + rad * 0.6f, c.y - rad * 0.3f, 1.0f);
}

// the same colours as a theme, for everything the ordinary look draws on the synth pages (buttons, boxes, their menus, tool tips)
inline Theme skinTheme()
{
    const auto& p = pal();
    Theme t = p.light ? daylightTheme() : midnightTheme();
    t.dark = ! p.light; t.retro = false;
    t.window = p.page; t.card = p.body; t.panel = p.plate; t.raised = p.plate.interpolatedWith (p.ink, 0.10f); t.field = p.light ? p.plate : p.well; t.border = p.edge;
    t.text = p.ink; t.textDim = p.muted; t.accent = p.accent; t.accentText = p.onLit;   // (0.3.213: the one accent of the look, also on the buttons and boxes: it was violet on the dark looks) t.accent2 = accent (kFilter).a;
    t.cInst = juce::Colour (0xffffb45e); t.cFx = juce::Colour (0xffff6f91); t.cVol = accent (kFilter).b; t.danger = juce::Colour (0xffff5c7a);
    t.patBg = p.well; t.patDim = p.edge; t.selection = p.accent.interpolatedWith (p.body, 0.55f);
    return t;
}
struct SynLook : public ModernLookAndFeel, public SkinWatcher
{
    SynLook() { refresh(); skinWatchers().push_back (this); }
    ~SynLook() override { auto& w = skinWatchers(); w.erase (std::remove (w.begin(), w.end(), (SkinWatcher*) this), w.end()); }
    void refresh() { const bool wasDark = uiDark; apply (skinTheme()); uiDark = wasDark; }   // (apply also tells the whole program whether the theme is dark: that stays what it was)
    void skinChanged() override { refresh(); }
    bool isLook() const override { return true; }
    // 0.3.243: Console 5 / Orbit Desk: the buttons of the bottom strip ("look45" = 1 plain, 2 with a play mark): a raised metal-grey plate (Console 5) or a soft white pill (Orbit Desk)
    static int lookKind (juce::Button& b) { return skinKind() >= 4 ? (int) b.getProperties()["look45"] : 0; }
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& base, bool over, bool down) override
    {
        if (lookKind (b) == 0) { ModernLookAndFeel::drawButtonBackground (g, b, base, over, down); return; }
        auto r = b.getLocalBounds().toFloat().reduced (1.0f);
        if (skinKind() == 4)
        {
            const float rad = 6.0f;
            g.setColour (juce::Colours::black.withAlpha (0.16f)); g.fillRoundedRectangle (r.translated (0.0f, 1.5f), rad);
            g.setGradientFill (juce::ColourGradient (down ? juce::Colour (0xffe2e1db) : juce::Colour (over ? 0xffffffff : 0xfffbfaf6), 0.0f, r.getY(), down ? juce::Colour (0xfff3f2ee) : juce::Colour (0xffe6e5df), 0.0f, r.getBottom(), false));
            g.fillRoundedRectangle (r, rad);
            g.setColour (juce::Colour (0xff9fa09a)); g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
            g.setColour (juce::Colours::white.withAlpha (down ? 0.0f : 0.9f)); g.drawLine (r.getX() + rad, r.getY() + 1.5f, r.getRight() - rad, r.getY() + 1.5f, 1.0f);
        }
        else
        {
            const float rad = r.getHeight() * 0.5f;
            g.setColour (pal().shadow.withAlpha (0.10f)); g.fillRoundedRectangle (r.translated (0.0f, 2.0f).expanded (1.0f), rad + 1.0f);
            g.setColour (down ? pal().litA : over ? pal().hi : body()); g.fillRoundedRectangle (r, rad);
            g.setColour (over ? accent (0).b.withAlpha (0.45f) : pal().soft); g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
        }
    }
    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool over, bool down) override
    {
        const int k = lookKind (b);
        if (k == 0) { ModernLookAndFeel::drawButtonText (g, b, over, down); return; }
        auto r = b.getLocalBounds().toFloat().reduced (10.0f, 0.0f);
        const bool cons = skinKind() == 4;
        const auto acc = accent (0).b;
        if (k == 2)   // the play mark: an orange triangle (Console 5) or a white triangle on an orange disc (Orbit Desk)
        {
            const float d = juce::jmin (cons ? 18.0f : 24.0f, r.getHeight() - 8.0f);
            auto m = r.removeFromLeft (d + 4.0f).withSizeKeepingCentre (d, d);
            juce::Path tri;
            if (cons) { tri.addTriangle (m.getX() + d * 0.15f, m.getY(), m.getX() + d * 0.15f, m.getBottom(), m.getRight(), m.getCentreY()); g.setColour (acc); g.fillPath (tri); }
            else
            {
                g.setColour (acc.withAlpha (0.25f)); g.fillEllipse (m.expanded (2.0f));
                g.setGradientFill (juce::ColourGradient (acc.brighter (0.2f), m.getX(), m.getY(), acc.darker (0.15f), m.getRight(), m.getBottom(), false)); g.fillEllipse (m);
                tri.addTriangle (m.getX() + d * 0.38f, m.getY() + d * 0.28f, m.getX() + d * 0.38f, m.getBottom() - d * 0.28f, m.getX() + d * 0.74f, m.getCentreY());
                g.setColour (onLit()); g.fillPath (tri);
            }
            r.removeFromLeft (4.0f);
        }
        g.setColour (b.isEnabled() ? ink() : muted());
        g.setFont (juce::Font (juce::FontOptions (cons ? 13.0f : 13.5f, juce::Font::bold)).withExtraKerningFactor (cons ? 0.08f : 0.02f));
        g.drawFittedText (cons ? b.getButtonText().toUpperCase() : b.getButtonText(), r.toNearestInt(), k == 2 ? juce::Justification::centredLeft : juce::Justification::centred, 1, 0.8f);
    }
};
} // namespace synfx
} // namespace tk
