#pragma once
#include "Song.h"
#include <map>

namespace tk
{
// The fonts of the program. Windows: Segoe UI and Cascadia Mono / Consolas; Linux: the first of these that is installed ("" = none: the system's own choice)
inline const juce::String& uiFamily()
{
   #if JUCE_WINDOWS
    static const juce::String name ("Segoe UI");
   #else
    static const juce::String name = []
    {
        const auto have = juce::Font::findAllTypefaceNames();
        for (const char* n : { "Segoe UI", "Open Sans", "Noto Sans", "Ubuntu", "Inter", "Cantarell", "Roboto", "Liberation Sans", "DejaVu Sans" }) if (have.contains (n)) return juce::String (n);
        return juce::Font::getDefaultSansSerifFontName();
    }();
   #endif
    return name;
}
inline const juce::String& monoFamily()
{
    static const juce::String name = []
    {
        const auto have = juce::Font::findAllTypefaceNames();
       #if JUCE_WINDOWS
        return juce::String (have.contains ("Cascadia Mono") ? "Cascadia Mono" : "Consolas");
       #else
        for (const char* n : { "Cascadia Mono", "SF Mono", "Menlo", "JetBrains Mono", "Ubuntu Mono", "Noto Sans Mono", "DejaVu Sans Mono", "Liberation Mono" }) if (have.contains (n)) return juce::String (n);
        return juce::Font::getDefaultMonospacedFontName();
       #endif
    }();
    return name;
}

// Text colour `c` on background `bg`: when the two are too close in brightness the text turns towards black (light background) or white.
// The piano keys of the computer keyboard for the chosen layout: 17 lower-row characters, then 17 upper-row ones (note order from C).
// `vks` holds the key to poll for each one (AZERTY digits row: the digit key itself, since the typed character needs no shift).
inline void noteKeys (juce::String& chars, juce::String& vks, int layout)
{
    juce::String low = "zsxdcvgbhnjm,l.;/", high = "q2w3er5t6y7ui9o0p", vkHigh = high;
    switch (layout)
    {
        case 1: // AZERTY
            low  = "wsxdcvgbhnj,;l:m!";
            high = juce::String (L"aéz\"er(t-yèuiçoàp");
            vkHigh = "a2z3er5t6y7ui9o0p";
            break;
        case 2: // QWERTZ
            low  = "ysxdcvgbhnjm,l.;/";
            high = "q2w3er5t6z7ui9o0p"; vkHigh = high;
            break;
        default: break;
    }
    chars = low + high;
    vks = low + vkHigh;
}

// A digit typed on the top row: on an AZERTY keyboard those keys type & é " ' ( - è _ ç à (Belgian: § for 6, ! for 8) unless Shift is held,
// so for that layout the key itself decides (its virtual-key code is the digit), and the typed symbol is a fallback. -1 when it is no digit key.
inline int digitKeyValue (const juce::KeyPress& key, int layout)
{
    if (layout != 1) return -1;
    const auto m = key.getModifiers();
    if (m.isCtrlDown() || m.isAltDown() || m.isCommandDown()) return -1;
    const int kc = key.getKeyCode();
    if (kc >= '0' && kc <= '9') return kc - '0';
    const juce::juce_wchar french[] = { '&', 0xe9, '"', '\'', '(', '-', 0xe8, '_', 0xe7, 0xe0 };
    const juce::juce_wchar belgian[] = { '&', 0xe9, '"', '\'', '(', 0xa7, 0xe8, '!', 0xe7, 0xe0 };
    const auto c = key.getTextCharacter();
    for (int i = 0; i < 10; ++i)
        if (c == french[i] || c == belgian[i]) return (i + 1) % 10;
    return -1;
}

inline juce::Colour contrastOn (juce::Colour c, juce::Colour bg)
{
    const float d = c.getPerceivedBrightness() - bg.getPerceivedBrightness();
    if (std::abs (d) >= 0.4f) return c;
    return c.interpolatedWith (bg.getPerceivedBrightness() > 0.5f ? juce::Colours::black : juce::Colours::white, 0.8f).withAlpha (c.getAlpha());
}

// 0.3.264: the contrast between two colours as the web guidelines measure it (4.5 : 1 is the least for small text)
inline double contrastRatio (juce::Colour a, juce::Colour b)
{
    auto lum = [] (juce::Colour c)
    {
        auto lin = [] (float v) { return v <= 0.04045f ? (double) v / 12.92 : std::pow (((double) v + 0.055) / 1.055, 2.4); };
        return 0.2126 * lin (c.getFloatRed()) + 0.7152 * lin (c.getFloatGreen()) + 0.0722 * lin (c.getFloatBlue());
    };
    const double x = lum (a), y = lum (b);
    return (juce::jmax (x, y) + 0.05) / (juce::jmin (x, y) + 0.05);
}
// `c` moved towards `to` until it stands out enough on every one of the backgrounds
inline juce::Colour readableOn (juce::Colour c, juce::Colour to, std::initializer_list<juce::Colour> bgs, double least)
{
    for (int i = 0; i <= 20; ++i)
    {
        const auto t = c.interpolatedWith (to, (float) i / 20.0f);
        bool ok = true;
        for (const auto& b : bgs) if (contrastRatio (t, b) < least) ok = false;
        if (ok) return t;
    }
    return to;
}

struct Theme
{
    juce::Colour window, panel, field, text, textDim, accent, accentText;
    juce::Colour patBg, patBeat, patText, patDim, rowNum, rowNumDim, band, bandText, cursor, cursorText, grid, selection;
    juce::Colour card, raised, border, accent2, cInst, cVol, cFx, danger;
    juce::Colour bandBar;   // the small bar at the left edge of the active row
    bool dark = true;
    bool retro = false; // Windows 95 look: square corners, beveled edges
    bool studio = false; // the manner of the effect and synth panels ("Prism"): gradient panels, section titles in their own colours, the effect dials
    int lumen = 0;       // 0.3.218, the Lumen manner of the synth and sample pages for the whole program: 1 Lumen Blue, 2 Lumen Dark, 3 Lumen Light
                         // (flat surfaces, one accent, thin-ring dials; the synth and sample pages wear the look of the same name)
    juce::Colour rollBg, rollBlack, rollGrid, rollNote, rollRoot, chordTint;   // piano roll: white-key rows, black-key rows, grid, notes, root rows, scale / chord rows
};

// 2026 "Midnight": deep blue-black surfaces, violet accent, mint secondary.
inline Theme midnightTheme()
{
    Theme t;
    t.dark = true;
    t.window = juce::Colour (0xff090b10); t.card = juce::Colour (0xff12151d); t.panel = juce::Colour (0xff1b1f2a);
    t.raised = juce::Colour (0xff252a38); t.field = juce::Colour (0xff0d1017); t.border = juce::Colour (0xff232837);
    t.text = juce::Colour (0xffe8ebf3); t.textDim = juce::Colour (0xff7c859b);
    t.accent = juce::Colour (0xff7c6cff); t.accentText = juce::Colours::white; t.accent2 = juce::Colour (0xff2ee6c5);
    t.danger = juce::Colour (0xffff5c7a);
    t.patBg = juce::Colour (0xff0d1017); t.patBeat = juce::Colour (0xff171c2a);
    t.patText = juce::Colour (0xffdde2f0); t.patDim = juce::Colour (0xff3a4156);
    t.rowNum = juce::Colour (0xffc9cfe0); t.rowNumDim = juce::Colour (0xff4f566c);
    t.band = juce::Colour (0xff1d2233); t.bandText = juce::Colour (0xfff5f6fb);
    t.cursor = juce::Colour (0xff7c6cff); t.cursorText = juce::Colours::white;
    t.grid = juce::Colour (0xff252b3b); t.selection = juce::Colour (0xff6a5cf0);
    t.cInst = juce::Colour (0xffffc86b); t.cVol = juce::Colour (0xff5eead4); t.cFx = juce::Colour (0xfff58ac8);
    return t;
}

inline Theme daylightTheme()
{
    Theme t;
    t.dark = false;
    t.window = juce::Colour (0xffe9ebf2); t.card = juce::Colour (0xfffbfbfd); t.panel = juce::Colour (0xffeff1f6);
    t.raised = juce::Colour (0xffe1e4ed); t.field = juce::Colours::white; t.border = juce::Colour (0xffd9dce7);
    t.text = juce::Colour (0xff171a24); t.textDim = juce::Colour (0xff6a7287);
    t.accent = juce::Colour (0xff5a48f0); t.accentText = juce::Colours::white; t.accent2 = juce::Colour (0xff0fae95);
    t.danger = juce::Colour (0xffe0364f);
    t.patBg = juce::Colour (0xfffbfbfd); t.patBeat = juce::Colour (0xfff1f2f8);
    t.patText = juce::Colour (0xff1c2030); t.patDim = juce::Colour (0xffc9cddb);
    t.rowNum = juce::Colour (0xff2a2f42); t.rowNumDim = juce::Colour (0xff9aa1b5);
    t.band = juce::Colour (0xffe3e0ff); t.bandText = juce::Colour (0xff171a24);
    t.cursor = juce::Colour (0xff5a48f0); t.cursorText = juce::Colours::white;
    t.grid = juce::Colour (0xffe6e8f0); t.selection = juce::Colour (0xff7a6cf5);
    t.cInst = juce::Colour (0xffb06a00); t.cVol = juce::Colour (0xff0b8a74); t.cFx = juce::Colour (0xffc0307f);
    return t;
}

// Builds a theme from a handful of base colours; the pattern-view colours are derived from them.
inline Theme makeTheme (bool dark, uint32_t window, uint32_t card, uint32_t panel, uint32_t raised, uint32_t field, uint32_t border,
                        uint32_t text, uint32_t dim, uint32_t accent, uint32_t accent2, uint32_t cInst, uint32_t cVol, uint32_t cFx, bool contrast = true)
{
    Theme t;
    t.dark = dark;
    t.window = juce::Colour (window); t.card = juce::Colour (card); t.panel = juce::Colour (panel);
    t.raised = juce::Colour (raised); t.field = juce::Colour (field); t.border = juce::Colour (border);
    t.text = juce::Colour (text); t.textDim = juce::Colour (dim);
    t.accent = juce::Colour (accent); t.accentText = juce::Colours::white; t.accent2 = juce::Colour (accent2);
    if (contrast)   // 0.3.90: more contrast between the surfaces and hardly any lines: the borders are only a faint step away from the panel they sit on
    {
        if (dark)
        {
            t.window = t.window.darker (0.45f); t.field = t.field.darker (0.35f);
            t.card = t.card.brighter (0.07f); t.panel = t.panel.brighter (0.16f); t.raised = t.raised.brighter (0.22f);
            t.border = t.card.interpolatedWith (t.text, 0.075f);
        }
        else
        {
            t.window = t.window.darker (0.10f); t.panel = t.panel.darker (0.035f); t.raised = t.raised.darker (0.08f);
            t.border = t.card.interpolatedWith (t.text, 0.085f);
        }
    }
    t.danger = dark ? juce::Colour (0xffff5c7a) : juce::Colour (0xffe0364f);
    t.patBg = t.field; t.patBeat = t.field.interpolatedWith (t.text, dark ? 0.075f : 0.06f);
    t.patText = t.text; t.patDim = t.field.interpolatedWith (t.text, dark ? 0.30f : 0.30f);
    t.rowNum = t.text.interpolatedWith (t.field, 0.12f); t.rowNumDim = t.field.interpolatedWith (t.text, 0.40f);
    t.band = t.field.interpolatedWith (t.accent, dark ? 0.22f : 0.20f); t.bandText = t.text;
    t.cursor = t.accent; t.cursorText = juce::Colours::white;
    t.grid = t.field.interpolatedWith (t.text, 0.13f); t.selection = t.accent.withMultipliedBrightness (dark ? 0.92f : 1.05f);
    t.cInst = juce::Colour (cInst); t.cVol = juce::Colour (cVol); t.cFx = juce::Colour (cFx);
    return t;
}

// Every colour the user can change in the Colors window: key (in the config), label, group, the field of the theme.
struct ColourEntry { const char* key; const char* label; const char* group; juce::Colour Theme::* field; };
inline const std::vector<ColourEntry>& colourEntries()
{
    static const std::vector<ColourEntry> e = {
        { "window", "Window background", "Program", &Theme::window }, { "card", "Panels", "Program", &Theme::card },
        { "panel", "Buttons and inner panels", "Program", &Theme::panel }, { "raised", "Raised parts and hover", "Program", &Theme::raised },
        { "field", "Text fields", "Program", &Theme::field }, { "border", "Borders", "Program", &Theme::border },
        { "text", "Text", "Program", &Theme::text }, { "textDim", "Dim text", "Program", &Theme::textDim },
        { "accent", "Accent (selected things, sliders)", "Program", &Theme::accent }, { "accentText", "Text on the accent", "Program", &Theme::accentText },
        { "accent2", "Second accent (play line, highlights)", "Program", &Theme::accent2 }, { "danger", "Warnings", "Program", &Theme::danger },
        { "patBg", "Background", "Pattern editor", &Theme::patBg }, { "patBeat", "Rows on the beat", "Pattern editor", &Theme::patBeat },
        { "patText", "Notes", "Pattern editor", &Theme::patText }, { "patDim", "Empty cells", "Pattern editor", &Theme::patDim },
        { "cInst", "Instrument numbers", "Pattern editor", &Theme::cInst }, { "cVol", "Volume values", "Pattern editor", &Theme::cVol },
        { "cFx", "Effect commands", "Pattern editor", &Theme::cFx },
        { "rowNum", "Row numbers on the beat", "Pattern editor", &Theme::rowNum }, { "rowNumDim", "Other row numbers", "Pattern editor", &Theme::rowNumDim },
        { "band", "Active row", "Pattern editor", &Theme::band }, { "bandText", "Text on the active row", "Pattern editor", &Theme::bandText },
        { "cursor", "Cursor", "Pattern editor", &Theme::cursor }, { "cursorText", "Text in the cursor", "Pattern editor", &Theme::cursorText },
        { "selection", "Selection", "Pattern editor", &Theme::selection }, { "grid", "Lines between tracks", "Pattern editor", &Theme::grid },
        { "rollBg", "Background (white-key rows)", "Piano roll", &Theme::rollBg }, { "rollBlack", "Background (black-key rows)", "Piano roll", &Theme::rollBlack },
        { "rollGrid", "Grid lines", "Piano roll", &Theme::rollGrid }, { "rollNote", "Notes (other columns shift in hue)", "Piano roll", &Theme::rollNote },
        { "chordTint", "Rows of the scale and the chords", "Piano roll", &Theme::chordTint }, { "rollRoot", "Rows of the root note", "Piano roll", &Theme::rollRoot },
    };
    return e;
}

inline const juce::StringArray& themeNames()
{
    // 0.3.89: five new dark and five new light themes (flat, four clear surface steps, one confident accent + a second colour), and MadTracker 2 as the bonus
    static const juce::StringArray n { "Aurora", "Prism", "Lumen Blue", "Lumen Dark", "Lumen Light", "Graphite", "Eclipse", "Abyss", "Bronze", "Porcelain", "Linen", "Glacier", "Meadow", "Blush", "MadTracker 2" };
    return n;
}

inline Theme themeByName (const juce::String& n)
{
    auto darkText = [] (Theme& t, uint32_t ink) { t.accentText = t.cursorText = juce::Colour (ink); };   // a light accent takes dark lettering
    // 0.3.218: the three Lumen themes, the colours of the three looks of the synth and sample pages (SynthSkin.h makePal: keep them the same)
    if (n == "Lumen Blue" || n == "Lumen Dark" || n == "Lumen Light")
    {
        const int k = n == "Lumen Blue" ? 1 : n == "Lumen Dark" ? 2 : 3;
        Theme t;
        if (k == 1)        // midnight blue, turquoise; rose for the play line
            t = makeTheme (true, 0xff0b1322, 0xff111c31, 0xff182540, 0xff22324f, 0xff07101e, 0xff1e2d49, 0xffe8eefb, 0xff7f93b6, 0xff35d0c0, 0xffff7a9c, 0xff35d0c0, 0xff8fb0e6, 0xffff7a9c, false);
        else if (k == 2)   // graphite, amber; sky blue for the play line
            t = makeTheme (true, 0xff0f1114, 0xff16181d, 0xff1d2026, 0xff262a31, 0xff0a0b0e, 0xff262a31, 0xffeceef2, 0xff8a909b, 0xfff2a93b, 0xff5cc8ff, 0xfff2a93b, 0xff9fb3c8, 0xff5cc8ff, false);
        else               // paper, vermilion; blue for the play line
            t = makeTheme (false, 0xfff1efe9, 0xffffffff, 0xfff6f4ee, 0xffe8e5de, 0xffffffff, 0xffd9d5ca, 0xff1c1e22, 0xff6f7480, 0xffd0441e, 0xff2f7cf6, 0xffb83c1a, 0xff5b6472, 0xff2f7cf6, false);
        t.lumen = k;
        if (k == 1) darkText (t, 0xff04201d);
        if (k == 2) darkText (t, 0xff1a1204);
        t.selection = t.accent;
        t.band = t.field.interpolatedWith (t.accent, k == 3 ? 0.14f : 0.18f);
        t.patBeat = t.field.interpolatedWith (t.text, k == 3 ? 0.045f : 0.055f);
        t.grid = t.field.interpolatedWith (t.text, k == 3 ? 0.10f : 0.11f);
        return t;
    }
    // ---------------------------------------------------------------- dark
    if (n == "Prism")      // 0.3.165: the colours of the effect panels and synth pages: violet black, an accent running from sky blue to violet
    {
        auto t = makeTheme (true, 0xff0d0b16, 0xff1c1933, 0xff262142, 0xff352e5a, 0xff151226, 0xff322b52, 0xfff2effc, 0xff8f88ad, 0xff8f9dff, 0xff46e0b4, 0xffffb45e, 0xff46d6e8, 0xffff7ad0, false);
        t.studio = true;
        darkText (t, 0xff1a1026);
        t.patBg = juce::Colour (0xff110e1e); t.patBeat = juce::Colour (0xff1b1732); t.patDim = juce::Colour (0xff3d3666);
        t.rowNum = juce::Colour (0xffd8d2f0); t.rowNumDim = juce::Colour (0xff625a88); t.grid = juce::Colour (0xff2a2449);
        t.band = juce::Colour (0xff2e2756); t.selection = juce::Colour (0xff6258b8);
        return t;
    }
    if (n == "Graphite")   // neutral charcoal like a pro audio tool, electric blue and amber
    {
        auto t = makeTheme (true, 0xff111214, 0xff1a1c20, 0xff23262c, 0xff30343c, 0xff0d0e10, 0xff353a43, 0xffecedf0, 0xff8b909b, 0xff4c8dff, 0xffffb454, 0xffffc86b, 0xff6ee7b7, 0xfff0879f);
        return t;
    }
    if (n == "Eclipse")    // plum black with hot pink and orange
    {
        auto t = makeTheme (true, 0xff0d0912, 0xff150f1e, 0xff1f1730, 0xff2d2244, 0xff0a070f, 0xff33264d, 0xfff3ecfb, 0xff9a86b8, 0xffff4fa3, 0xffffa94d, 0xffffd27a, 0xff6ee7d0, 0xffc4a1ff);
        return t;
    }
    if (n == "Abyss")      // deep sea teal with cyan and coral
    {
        auto t = makeTheme (true, 0xff051214, 0xff0a1d20, 0xff102a2e, 0xff1a3d42, 0xff071518, 0xff1d4248, 0xffe6fbfa, 0xff76a3a8, 0xff22d3ee, 0xffff7a6b, 0xffffd27a, 0xff6ef0d8, 0xffff8fb8);
        darkText (t, 0xff031418);
        return t;
    }
    if (n == "Bronze")     // warm black-brown with gold and jade
    {
        auto t = makeTheme (true, 0xff14100c, 0xff1d1812, 0xff2a231a, 0xff3a3025, 0xff100d09, 0xff433829, 0xfff6efe4, 0xffa8977f, 0xffe3a53b, 0xff5fd0b0, 0xfff0c060, 0xff7fe8a8, 0xfff29c8b);
        darkText (t, 0xff1a1000);
        return t;
    }
    // ---------------------------------------------------------------- light
    if (n == "Porcelain")  // cool white with indigo and teal
        return makeTheme (false, 0xffe8ebf2, 0xffffffff, 0xfff3f5fa, 0xffe4e8f1, 0xffffffff, 0xffd5dae6, 0xff141a2b, 0xff68718a, 0xff4f5bff, 0xff00a88f, 0xffb06a00, 0xff0b8a74, 0xffc0307f);
    if (n == "Linen")      // warm off-white with terracotta and sea green
        return makeTheme (false, 0xffece6dd, 0xfffcf9f4, 0xfff5efe6, 0xffe9e1d4, 0xfffffdfa, 0xffdcd2c1, 0xff2b241b, 0xff857866, 0xffd9572b, 0xff2a8c82, 0xffa8600a, 0xff2a7a52, 0xffa83a6e);
    if (n == "Glacier")    // icy blue-white with a clear blue and violet
        return makeTheme (false, 0xffe3eef5, 0xfff8fcff, 0xffeaf3f9, 0xffd9e8f2, 0xffffffff, 0xffc6dbe9, 0xff10263a, 0xff5f7b92, 0xff0284c7, 0xff7c3aed, 0xffb06a00, 0xff0b8a74, 0xffc0307f);
    if (n == "Meadow")     // soft sage with leaf green and amber
        return makeTheme (false, 0xffe6eee3, 0xfff8fbf5, 0xffedf3e9, 0xffdde8d8, 0xffffffff, 0xffcad9c3, 0xff182a1b, 0xff67806a, 0xff2f9e44, 0xffd97706, 0xffb4730a, 0xff0b8a74, 0xffc0307f);
    if (n == "Blush")      // rose and lilac with raspberry and violet
        return makeTheme (false, 0xfff3e8ee, 0xfffffafc, 0xfffaeff4, 0xffefdde6, 0xffffffff, 0xffe6cfdb, 0xff2d1a26, 0xff947083, 0xffe0306f, 0xff7c4dff, 0xffb06a00, 0xff0b8a74, 0xffc0307f);
    if (n == "MadTracker 2") // the look of the original MadTracker 2: light classic-Windows chrome around a dark charcoal pattern area
    {
        auto t = makeTheme (false, 0xffeeeeee, 0xffeeeeee, 0xffeeeeee, 0xffe1e1e1, 0xffffffff, 0xff8a8a8a, 0xff000000, 0xff5a5a5a, 0xff3a6ea5, 0xff1c8a3c, 0xffe6d27a, 0xff8fdcae, 0xfff29090, false);
        t.patBg = juce::Colour (0xff2d2d33); t.patBeat = juce::Colour (0xff35353c); t.patText = juce::Colour (0xffd9d9d9); t.patDim = juce::Colour (0xff5c5c66);
        t.rowNum = juce::Colours::white; t.rowNumDim = juce::Colour (0xffc8c8c8);
        t.band = juce::Colour (0xffe9e9e9); t.bandText = juce::Colours::black; t.grid = juce::Colour (0xffb9b9b9);
        t.cursor = juce::Colour (0xff3a6ea5); t.cursorText = juce::Colours::white; t.selection = juce::Colour (0xff3a6ea5);
        t.retro = true; // square corners and classic bevels, like the original
        return t;
    }
    // Aurora (the default, also what an old scheme name falls back to): deep navy with emerald and violet
    auto t = makeTheme (true, 0xff070d17, 0xff0e1726, 0xff152238, 0xff203150, 0xff09111d, 0xff243756, 0xffe9f2ff, 0xff7f93b3, 0xff34d399, 0xff8b7cff, 0xffffd27a, 0xff5eead4, 0xfff58ac8);
    darkText (t, 0xff04170f);
    return t;
}

struct Config
{
    bool showZeroes = false, trackNumbering = true, hex = false, fading = true;
    bool keyjazz = true, playAfterLoad = false, confirmOverwrite = true, autosave = true;
    bool softClip = false, recordVelocity = false, showAutomation = true, centerRow = false, follow = true, previewSamples = true, indexedBrowser = false, autoSyncBpm = true;
    int fps = 0, octave = 3, editStep = 1;
    int keyLayout = 0;                 // computer keyboard used as piano: 0 QWERTY, 1 AZERTY, 2 QWERTZ
    int exportFormat = 0, exportBits = 24, exportRate = 44100, exportKbps = 256; // last export choices: 0 = WAV, 1 = MP3
    bool exportDither = true, smoothScroll = true, dcFilter = true;
    bool metronome = false;    // click on every beat while playing (to the speakers only, never in an export)
    float metroVol = 0.5f;     // its volume, 0 - 1
    int recCount = 1;          // the count-in of a recording onto a track, in bars (0.3.266)
    struct Voice { int mode = 0, range = 1, sens = 50, glide = 35, octave = 0, grid = 1; bool exact = true, tune = true, key = false, dynamics = false, velocity = true, withSong = true; } voice;   // the live voice (0.3.267)
    int outMode = 0;           // the last stage of songs with the new sound (0.3.264): 0 limiter, 1 soft clipping, 2 hard clipping
    bool topHidden = false;   // 0.3.264: the order / song / instruments panels above the view are folded away
    bool loopSong = false; // Play starts over at the first pattern after the last one instead of stopping
    bool softStep = false; // step mode: the pattern slides the last row (off: strobing dots on some screens); set "softStep" in the config file to try it
    bool conScroll = true; // smooth mode: the previous / next pattern flow in above and below the playing one
    juce::uint32 beatColour = 0;  // colour of the rows marked every LPB rows (0 = the scheme's own)
    juce::uint32 chordColour = 0; // piano roll: colour of the rows that belong to the scale / the chord (0 = the scheme's accent)
    int patternBg = 0;            // background of the pattern steps: 0 = the scheme's own, 1 = dark, 2 = light
    juce::uint32 rowColour = 0;   // colour of the active row (0 = the scheme's own), used while stopped, smooth and not smooth
    float topFont = 1.0f;    // font size in the top bar and panels, 0.7 - 2.0
    float rowScale = 1.0f;   // height of the pattern rows, 0.7 - 2.5
    float patFont = 1.0f;    // font size of the pattern cells, 0.7 - 2.5
    float topScale = 1.0f;   // size of the top bar and the order / info / instrument panels, 0.7 - 1.6 (on top of uiScale)
    float synthZoom = 1.0f;  // (unused since 0.3.122: the classic synth page scales itself to the window)
    float uiScale = 1.0f;   // whole-UI zoom (windows, layout and fonts), 0.7 - 2.0
    int scrollStep = 4;   // pattern rows moved per mouse-wheel notch
    int sampleSort = 0;   // (older versions of the sample browser; see browserSort)
    int browserSort = 3;  // sample browser: column * 2 + (0 ascending / 1 descending); columns 0 name, 1 date changed, 2 type, 3 size
    int browserMode = 0;  // sample browser colours: 0 follows the theme, 1 dark, 2 light
    int instPanelW = 340; // width of the instrument panel in the top row (the divider between it and the middle panel is draggable)
    juce::String scheme = "Aurora";
    juce::String samplePath, songPath;
    static constexpr int kMaxRecent = 12;
    juce::StringArray recent;        // the songs that were opened or saved last, the newest first (0.3.266)
    bool checkVersion = false; juce::int64 versionAsked = 0; juce::String versionSkip;   // ask once a week whether there is a newer version (off until it is switched on)
    juce::String instWinSamp, instWinSynth;   // size and place of the floating sample editor / synth editor window ("x y w h"), 0.3.120
    juce::String dockWin[4];   // 0.3.220: the place of the Mixer / Automation / Lanes / Session window when undocked ("x y w h")
    int dockFloat = 0;         // ... and which of them are in their own window (bit 0-3): they open there again at the next start
    juce::String paletteRecent;   // 0.3.221: the commands last run from the command palette (one id a line, newest first)
    // 0.3.265: the folders CLAP plug-ins are installed in (the CLAP standard names them, so they are filled in for everyone)
    static juce::String usualClapFolders()
    {
       #if JUCE_WINDOWS
        const auto common = juce::SystemStats::getEnvironmentVariable ("CommonProgramW6432", juce::SystemStats::getEnvironmentVariable ("CommonProgramFiles", "C:\\Program Files\\Common Files"));
        return common + "\\CLAP;" + juce::File::getSpecialLocation (juce::File::windowsLocalAppData).getChildFile ("Programs\\Common\\CLAP").getFullPathName();
       #elif JUCE_MAC
        return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Audio/Plug-Ins/CLAP").getFullPathName() + ";/Library/Audio/Plug-Ins/CLAP";
       #else
        return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (".clap").getFullPathName() + ";/usr/lib/clap;/usr/local/lib/clap";
       #endif
    }
    juce::String clapPaths = usualClapFolders();
   #if JUCE_LINUX
    juce::String vst2Paths, vst3Paths = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (".vst3").getFullPathName() + ";/usr/lib/vst3;/usr/local/lib/vst3";
   #elif JUCE_MAC
    juce::String vst2Paths, vst3Paths = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Audio/Plug-Ins/VST3").getFullPathName() + ";/Library/Audio/Plug-Ins/VST3";
   #else
    juce::String vst2Paths, vst3Paths;   // extra plug-in folders to scan (separated by ;), besides the default locations
   #endif
    juce::String coopName, coopAddress; int coopPort = 4455; // co-op session defaults (the password is never stored)
    int synthSkin = 1;            // 0.3.208: the look of the synth pages: 0 follow the theme, 1 blue, 2 dark, 3 light (SynthSkin.h)
    bool synthCards = true;       // 0.3.201: the synth page as cards (a picture and the settings of each stage together); off = the classic page
    juce::String synthLayout;     // 0.3.135: where the user put the sections of the synth pages (one line per section: "engine/page/name|x|y|scale"); empty = the standard arrangement
    juce::String startupTemplate; // file name of the template (in templateDir()) a new / freshly started song is based on; empty = blank song
    juce::String audioState; // AudioDeviceManager XML (device type, device, rate, buffer); empty = Windows Audio default
    juce::StringArray midiInputs;
    // MPE controllers (Configuration > MIDI): zone mode (0 off, 1 auto: follow the controller, 2 lower zone, 3 upper zone), the pitch bend range of a note and
    // of the master channel in semitones, and what pressure (0 none, 1 volume, 2 filter) and slide / CC 74 (0 none, 1 filter, 2 volume) do to a note.
    int mpeMode = 1, mpeBend = 48, mpeMaster = 2, mpePressure = 1, mpeSlide = 1;
    // Key pressure of a Hall-effect computer keyboard (0.3.269, KeyPressure.h): 0 off, 1 after the strike, 2 the depth of the key; where it begins (mm) and its curve (1 = straight); what plug-ins and
    // hardware get (0 nothing, 1 channel aftertouch, 2 polyphonic aftertouch); velocity from how fast the key went down
    int keyPress = 0, keyPressOut = 1; float keyPressStart = 1.5f, keyPressCurve = 1.0f; bool keyStrike = false;
    // Beat generator: the user's own drum samples per kit (909, 808, acoustic, lofi, hard) and voice (kick, snare, hat, rim, open hat, clap);
    // an empty entry = the built-in synthesised drum.
    juce::String beatSamples[5][6];
    // Style pickers (beat generator): the styles the user starred, as "b:<name>" ("m:" entries are left from the melody builder, removed in 0.3.222)
    juce::StringArray favStyles;
    // Visual synth live mode (0.3.227): what the controls of a MIDI controller do, "c<ch>:<cc>=target;n<ch>:<note>=target" (VisualLive.h)
    juce::String visMidi;
    bool isFavStyle (char kind, const juce::String& name) const { return favStyles.contains (juce::String::charToString ((juce::juce_wchar) kind) + ":" + name); }
    void setFavStyle (char kind, const juce::String& name, bool on)
    {
        const auto key = juce::String::charToString ((juce::juce_wchar) kind) + ":" + name;
        if (on) favStyles.addIfNotAlreadyThere (key); else favStyles.removeString (key);
    }
    // Plug-in picker: categories the user set by hand (key = plug-in identifier, value = category); the rest is sorted automatically.
    juce::StringPairArray pluginCats;
    // The Colors window: the user's own colours, per scheme (scheme name -> colour key -> ARGB)
    std::map<juce::String, std::map<juce::String, juce::uint32>> colours;
    bool hasOwnColour (const char* key) const { const auto it = colours.find (scheme); return it != colours.end() && it->second.count (key) != 0; }
    void setOwnColour (const char* key, juce::Colour c) { colours[scheme][key] = c.withAlpha (1.0f).getARGB(); }
    void clearOwnColour (const char* key) { const auto it = colours.find (scheme); if (it != colours.end()) it->second.erase (key); }
    void clearOwnColours() { colours.erase (scheme); }

    static Config& get()
    {
        static Config c;
        return c;
    }

    static juce::File templateDir() { return file().getParentDirectory().getChildFile ("templates"); }
    static juce::File tempSampleDir() { return file().getParentDirectory().getChildFile ("temp samples"); }   // edited / recorded samples are written here; saving a song copies them next to it

    Theme theme() const
    {
        auto t = themeByName (scheme);
        t.bandBar = t.accent;
        // the pattern steps on a dark or a light background, whatever the scheme (only when the scheme has the other one)
        const bool patIsDark = t.patBg.getPerceivedBrightness() < 0.5f;
        if (patternBg == 1 && ! patIsDark)
        {
            t.patBg = juce::Colour (0xff101218); t.patBeat = juce::Colour (0xff1a1d27); t.patText = juce::Colour (0xffdde2f0); t.patDim = juce::Colour (0xff3a4156);
            t.rowNum = juce::Colour (0xffc9cfe0); t.rowNumDim = juce::Colour (0xff4f566c); t.grid = juce::Colour (0xff252b3b);
            t.band = t.patBg.interpolatedWith (t.accent, 0.28f); t.bandText = juce::Colours::white;
            t.cInst = juce::Colour (0xffffc86b); t.cVol = juce::Colour (0xff5eead4); t.cFx = juce::Colour (0xfff58ac8);
        }
        else if (patternBg == 2 && patIsDark)
        {
            t.patBg = juce::Colour (0xfffbfbfd); t.patBeat = juce::Colour (0xfff0f2f8); t.patText = juce::Colour (0xff1c2030); t.patDim = juce::Colour (0xffc9cddb);
            t.rowNum = juce::Colour (0xff2a2f42); t.rowNumDim = juce::Colour (0xff9aa1b5); t.grid = juce::Colour (0xffe2e5ee);
            t.band = t.patBg.interpolatedWith (t.accent, 0.22f); t.bandText = juce::Colour (0xff171a24);
            t.cInst = juce::Colour (0xffb06a00); t.cVol = juce::Colour (0xff0b8a74); t.cFx = juce::Colour (0xffc0307f);
        }
        t.bandText = contrastOn (t.bandText, t.band);
        if (beatColour != 0) t.patBeat = juce::Colour (beatColour);
        if (rowColour != 0)
        {
            const juce::Colour c (rowColour);
            t.band = c;
            t.bandBar = c.getPerceivedBrightness() > 0.55f ? c.darker (0.55f) : c.brighter (0.7f);
            t.bandText = c.getPerceivedBrightness() > 0.55f ? juce::Colours::black : juce::Colours::white;
        }
        // the piano roll's own colours follow the pattern colours until the user sets them
        t.rollBg = t.patBeat; t.rollBlack = t.patBg.darker (t.patBg.getPerceivedBrightness() < 0.5f ? 0.25f : 0.04f); t.rollGrid = t.grid;
        t.rollNote = t.accent; t.rollRoot = t.accent2; t.chordTint = chordColour != 0 ? juce::Colour (chordColour) : t.accent;
        // the user's own colours for this scheme (the Colors window) come last
        if (const auto it = colours.find (scheme); it != colours.end() && ! it->second.empty())
        {
            const auto& own = it->second;
            for (const auto& e : colourEntries())
                if (const auto f = own.find (e.key); f != own.end()) t.*(e.field) = juce::Colour (f->second);
            if (own.count ("band") != 0)
            {
                t.bandBar = t.band.getPerceivedBrightness() > 0.55f ? t.band.darker (0.55f) : t.band.brighter (0.7f);
                if (own.count ("bandText") == 0) t.bandText = t.band.getPerceivedBrightness() > 0.55f ? juce::Colours::black : juce::Colours::white;
            }
            else if (own.count ("accent") != 0 && rowColour == 0) t.bandBar = t.accent;
        }
        // 0.3.264: the dim text stays readable on every surface it is drawn on (a colour you chose yourself is left alone)
        if (const auto it = colours.find (scheme); it == colours.end() || it->second.count ("textDim") == 0)
            t.textDim = readableOn (t.textDim, t.text, { t.window, t.panel, t.card, t.field }, 4.6);
        return t;
    }

    // Piano roll: the colour of the rows that belong to the scale and to the chord of the chord track
    juce::Colour chordTint() const { return theme().chordTint; }

    static juce::File file()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
            .getChildFile ("TrackerDAW").getChildFile ("config.json");
    }

    void load()
    {
        const auto v = juce::JSON::parse (file());
        if (! v.isObject()) return;
        auto b = [&] (const char* k, bool& dst) { if (v.hasProperty (k)) dst = (bool) v[k]; };
        b ("showZeroes", showZeroes); b ("trackNumbering", trackNumbering); b ("hex", hex); b ("fading", fading);
        b ("keyjazz", keyjazz); b ("playAfterLoad", playAfterLoad); b ("confirmOverwrite", confirmOverwrite); b ("autosave", autosave);
        b ("softClip", softClip); b ("recordVelocity", recordVelocity); b ("showAutomation", showAutomation); b ("centerRow", centerRow); b ("follow", follow); b ("previewSamples", previewSamples); b ("indexedBrowser", indexedBrowser); b ("autoSyncBpm", autoSyncBpm);
        if (v.hasProperty ("octave")) octave = juce::jlimit (0, 8, (int) v["octave"]);
        if (v.hasProperty ("editStep")) editStep = juce::jlimit (0, 64, (int) v["editStep"]);
        if (v.hasProperty ("keyLayout")) keyLayout = juce::jlimit (0, 2, (int) v["keyLayout"]);
        if (v.hasProperty ("fps")) fps = juce::jlimit (0, 480, (int) v["fps"]);
        if (v.hasProperty ("scheme")) scheme = v["scheme"].toString();
        if (v.hasProperty ("exportFormat")) exportFormat = juce::jlimit (0, 1, (int) v["exportFormat"]);
        if (v.hasProperty ("exportBits")) exportBits = (int) v["exportBits"] == 16 ? 16 : (int) v["exportBits"] == 32 ? 32 : 24;
        if (v.hasProperty ("exportRate")) exportRate = juce::jlimit (22050, 192000, (int) v["exportRate"]);
        if (v.hasProperty ("exportKbps")) exportKbps = juce::jlimit (64, 320, (int) v["exportKbps"]);
        if (v.hasProperty ("beatColour")) beatColour = (juce::uint32) (juce::int64) v["beatColour"];
        if (v.hasProperty ("rowColour")) rowColour = (juce::uint32) (juce::int64) v["rowColour"];
        if (v.hasProperty ("chordColour")) chordColour = (juce::uint32) (juce::int64) v["chordColour"];
        if (v.hasProperty ("patternBg")) patternBg = juce::jlimit (0, 2, (int) v["patternBg"]);
        colours.clear();
        if (auto* co = v["colours"].getDynamicObject())
            for (auto& sch : co->getProperties())
                if (auto* so = sch.value.getDynamicObject())
                    for (auto& kv : so->getProperties()) colours[sch.name.toString()][kv.name.toString()] = (juce::uint32) (juce::int64) kv.value;
        b ("metronome", metronome);
        if (v.hasProperty ("recCount")) recCount = juce::jlimit (0, 4, (int) v["recCount"]);
        if (const auto& q = v["voice"]; q.isObject())
        {
            auto n = [&q] (const char* k, int& d, int lo, int hi) { if (q.hasProperty (k)) d = juce::jlimit (lo, hi, (int) q[k]); };
            auto t = [&q] (const char* k, bool& d) { if (q.hasProperty (k)) d = (bool) q[k]; };
            n ("mode", voice.mode, 0, 1); n ("range", voice.range, 0, 2); n ("sens", voice.sens, 0, 100); n ("glide", voice.glide, 0, 200); n ("octave", voice.octave, -3, 3); n ("grid", voice.grid, 0, 3);
            t ("exact", voice.exact); t ("tune", voice.tune); t ("key", voice.key); t ("dynamics", voice.dynamics); t ("velocity", voice.velocity); t ("withSong", voice.withSong);
        }
        if (v.hasProperty ("metroVol")) metroVol = juce::jlimit (0.0f, 1.0f, (float) (double) v["metroVol"]);
        if (v.hasProperty ("outMode")) outMode = juce::jlimit (0, 2, (int) v["outMode"]);
        if (v.hasProperty ("topFont")) topFont = juce::jlimit (0.7f, 2.0f, (float) (double) v["topFont"]);
        if (v.hasProperty ("rowScale")) rowScale = juce::jlimit (0.7f, 2.5f, (float) (double) v["rowScale"]);
        if (v.hasProperty ("patFont")) patFont = juce::jlimit (0.7f, 2.5f, (float) (double) v["patFont"]);
        if (v.hasProperty ("topScale")) topScale = juce::jlimit (0.7f, 1.6f, (float) (double) v["topScale"]);
        if (v.hasProperty ("synthZoom")) synthZoom = juce::jlimit (0.6f, 2.5f, (float) (double) v["synthZoom"]);
        if (v.hasProperty ("uiScale")) uiScale = juce::jlimit (0.7f, 2.0f, (float) (double) v["uiScale"]);
        if (v.hasProperty ("scrollStep")) scrollStep = juce::jlimit (1, 64, (int) v["scrollStep"]);
        if (v.hasProperty ("sampleSort")) sampleSort = juce::jlimit (0, 2, (int) v["sampleSort"]);
        if (v.hasProperty ("browserSort")) browserSort = juce::jlimit (0, 7, (int) v["browserSort"]);
        if (v.hasProperty ("browserMode")) browserMode = juce::jlimit (0, 2, (int) v["browserMode"]);
        if (v.hasProperty ("instPanelW")) instPanelW = juce::jlimit (200, 4000, (int) v["instPanelW"]);
        b ("exportDither", exportDither); b ("smoothScroll", smoothScroll); b ("loopSong", loopSong); b ("topHidden", topHidden); b ("conScroll", conScroll); b ("softStep", softStep); b ("dcFilter", dcFilter);
        samplePath = v["samplePath"].toString();
        instWinSamp = v["instWinSamp"].toString(); instWinSynth = v["instWinSynth"].toString();
        for (int k = 0; k < 4; ++k) dockWin[k] = v[juce::Identifier ("dockWin" + juce::String (k))].toString();
        if (v.hasProperty ("dockFloat")) dockFloat = juce::jlimit (0, 15, (int) v["dockFloat"]);
        paletteRecent = v["paletteRecent"].toString();
        vst2Paths = v["vst2Paths"].toString(); if (v.hasProperty ("vst3Paths")) vst3Paths = v["vst3Paths"].toString();
        if (v.hasProperty ("clapPaths")) clapPaths = v["clapPaths"].toString();
        songPath = v["songPath"].toString();
        recent.clear(); if (auto* ra = v["recent"].getArray()) for (auto& x : *ra) if (recent.size() < kMaxRecent && x.toString().isNotEmpty()) recent.add (x.toString());
        checkVersion = (bool) v["checkVersion"]; versionAsked = (juce::int64) v["versionAsked"]; versionSkip = v["versionSkip"].toString();
        audioState = v["audioState"].toString();
        startupTemplate = v["startupTemplate"].toString();
        synthLayout = v["synthLayout"].toString();
        if (v.hasProperty ("synthCards")) synthCards = (bool) v["synthCards"];
        if (v.hasProperty ("synthSkin")) synthSkin = juce::jlimit (0, 5, (int) v["synthSkin"]);
        coopName = v["coopName"].toString(); coopAddress = v["coopAddress"].toString();
        if (v.hasProperty ("coopPort")) coopPort = juce::jlimit (1024, 65535, (int) v["coopPort"]);
        midiInputs.clear();
        if (v.hasProperty ("mpeMode")) mpeMode = juce::jlimit (0, 3, (int) v["mpeMode"]);
        if (v.hasProperty ("mpeBend")) mpeBend = juce::jlimit (1, 96, (int) v["mpeBend"]);
        if (v.hasProperty ("mpeMaster")) mpeMaster = juce::jlimit (1, 96, (int) v["mpeMaster"]);
        if (v.hasProperty ("mpePressure")) mpePressure = juce::jlimit (0, 2, (int) v["mpePressure"]);
        if (v.hasProperty ("mpeSlide")) mpeSlide = juce::jlimit (0, 2, (int) v["mpeSlide"]);
        keyPress = juce::jlimit (0, 2, (int) v["keyPress"]); b ("keyStrike", keyStrike);
        if (v.hasProperty ("keyPressOut")) keyPressOut = juce::jlimit (0, 2, (int) v["keyPressOut"]);
        if (v.hasProperty ("keyPressStart")) keyPressStart = juce::jlimit (0.8f, 3.0f, (float) (double) v["keyPressStart"]);
        if (v.hasProperty ("keyPressCurve")) keyPressCurve = juce::jlimit (0.4f, 2.5f, (float) (double) v["keyPressCurve"]);
        if (auto* bs = v["beatSamples"].getArray())
            for (int i = 0; i < juce::jmin (30, bs->size()); ++i) beatSamples[i / 6][i % 6] = (*bs)[i].toString();
        visMidi = v["visMidi"].toString();
        favStyles.clear();
        if (auto* fs = v["favStyles"].getArray())
            for (auto& f : *fs) if (f.toString().isNotEmpty()) favStyles.addIfNotAlreadyThere (f.toString());
        pluginCats.clear();
        if (auto* pc = v["pluginCats"].getArray())
            for (int i = 0; i + 1 < pc->size(); i += 2) pluginCats.set ((*pc)[i].toString(), (*pc)[i + 1].toString());
        if (auto* a = v["midi"].getArray())
            for (auto& m : *a) midiInputs.add (m.toString());
    }

    void save() const
    {
        { const auto cl = juce::JUCEApplicationBase::getCommandLineParameters(); if (cl.contains ("--shot") || cl.contains ("--test-") || cl.contains ("--export ") || cl.contains ("--demo-")) return; }   // dev: a run for pictures, a self-test or a headless export changes no settings
        if (juce::JUCEApplicationBase::getCommandLineParameters().contains ("--ui-scale")) return;   // dev: a try-out run on a small screen changes no settings
        auto* o = new juce::DynamicObject();
        o->setProperty ("showZeroes", showZeroes); o->setProperty ("trackNumbering", trackNumbering);
        o->setProperty ("hex", hex); o->setProperty ("fading", fading);
        o->setProperty ("keyjazz", keyjazz); o->setProperty ("playAfterLoad", playAfterLoad);
        o->setProperty ("confirmOverwrite", confirmOverwrite); o->setProperty ("autosave", autosave); o->setProperty ("softClip", softClip);
        o->setProperty ("recordVelocity", recordVelocity); o->setProperty ("showAutomation", showAutomation); o->setProperty ("centerRow", centerRow); o->setProperty ("follow", follow); o->setProperty ("previewSamples", previewSamples); o->setProperty ("indexedBrowser", indexedBrowser); o->setProperty ("autoSyncBpm", autoSyncBpm);
        o->setProperty ("octave", octave); o->setProperty ("editStep", editStep);
        o->setProperty ("keyLayout", keyLayout); o->setProperty ("fps", fps); o->setProperty ("scheme", scheme);
        o->setProperty ("exportFormat", exportFormat); o->setProperty ("exportBits", exportBits); o->setProperty ("exportRate", exportRate);
        o->setProperty ("conScroll", conScroll); o->setProperty ("topHidden", topHidden); o->setProperty ("softStep", softStep); o->setProperty ("sampleSort", sampleSort); o->setProperty ("browserSort", browserSort); o->setProperty ("browserMode", browserMode); o->setProperty ("exportKbps", exportKbps); o->setProperty ("instPanelW", instPanelW); o->setProperty ("scrollStep", scrollStep); o->setProperty ("uiScale", uiScale); o->setProperty ("synthZoom", synthZoom); o->setProperty ("topScale", topScale); o->setProperty ("topFont", topFont); o->setProperty ("rowScale", rowScale); o->setProperty ("patFont", patFont); o->setProperty ("rowColour", (juce::int64) rowColour); o->setProperty ("beatColour", (juce::int64) beatColour); o->setProperty ("exportDither", exportDither); o->setProperty ("smoothScroll", smoothScroll); o->setProperty ("loopSong", loopSong); o->setProperty ("dcFilter", dcFilter);
        o->setProperty ("chordColour", (juce::int64) chordColour); o->setProperty ("patternBg", patternBg);
        if (recCount != 1) o->setProperty ("recCount", recCount);
        {   // (only what differs from the standard settings; nothing at all when the voice was never used)
            auto* q = new juce::DynamicObject(); juce::var qv (q); const Voice d; const auto& w = voice;
            auto n = [q] (const char* k, auto x, auto std) { if (x != std) q->setProperty (k, x); };
            n ("mode", w.mode, d.mode); n ("range", w.range, d.range); n ("sens", w.sens, d.sens); n ("glide", w.glide, d.glide); n ("octave", w.octave, d.octave); n ("grid", w.grid, d.grid);
            n ("exact", w.exact, d.exact); n ("tune", w.tune, d.tune); n ("key", w.key, d.key); n ("dynamics", w.dynamics, d.dynamics); n ("velocity", w.velocity, d.velocity); n ("withSong", w.withSong, d.withSong);
            if (q->getProperties().size() > 0) o->setProperty ("voice", qv);
        }
        o->setProperty ("metronome", metronome); o->setProperty ("metroVol", (double) metroVol); o->setProperty ("outMode", outMode);
        {
            auto* co = new juce::DynamicObject();
            for (auto& sch : colours)
            {
                if (sch.second.empty()) continue;
                auto* so = new juce::DynamicObject();
                for (auto& kv : sch.second) so->setProperty (kv.first, (juce::int64) kv.second);
                co->setProperty (sch.first, juce::var (so));
            }
            o->setProperty ("colours", juce::var (co));
        }
        o->setProperty ("vst2Paths", vst2Paths); o->setProperty ("vst3Paths", vst3Paths); o->setProperty ("clapPaths", clapPaths);
        o->setProperty ("samplePath", samplePath); o->setProperty ("songPath", songPath);
        if (! recent.isEmpty()) { juce::Array<juce::var> ra; for (auto& x : recent) ra.add (x); o->setProperty ("recent", ra); }
        if (checkVersion || versionAsked != 0) { o->setProperty ("checkVersion", checkVersion); o->setProperty ("versionAsked", versionAsked); o->setProperty ("versionSkip", versionSkip); }
        o->setProperty ("instWinSamp", instWinSamp); o->setProperty ("instWinSynth", instWinSynth);
        for (int k = 0; k < 4; ++k) if (dockWin[k].isNotEmpty()) o->setProperty ("dockWin" + juce::String (k), dockWin[k]);
        o->setProperty ("dockFloat", dockFloat);
        if (paletteRecent.isNotEmpty()) o->setProperty ("paletteRecent", paletteRecent);
        o->setProperty ("audioState", audioState);
        o->setProperty ("startupTemplate", startupTemplate);
        o->setProperty ("synthLayout", synthLayout);
        o->setProperty ("synthCards", synthCards);
        o->setProperty ("synthSkin", synthSkin);
        o->setProperty ("coopName", coopName); o->setProperty ("coopAddress", coopAddress); o->setProperty ("coopPort", coopPort);
        juce::Array<juce::var> m;
        for (auto& s : midiInputs) m.add (s);
        o->setProperty ("midi", m);
        o->setProperty ("mpeMode", mpeMode); o->setProperty ("mpeBend", mpeBend); o->setProperty ("mpeMaster", mpeMaster);
        o->setProperty ("mpePressure", mpePressure); o->setProperty ("mpeSlide", mpeSlide);
        if (keyPress != 0 || keyStrike || keyPressOut != 1 || std::abs (keyPressStart - 1.5f) > 0.001f || std::abs (keyPressCurve - 1.0f) > 0.001f)
        {
            o->setProperty ("keyPress", keyPress); o->setProperty ("keyStrike", keyStrike); o->setProperty ("keyPressOut", keyPressOut);
            o->setProperty ("keyPressStart", keyPressStart); o->setProperty ("keyPressCurve", keyPressCurve);
        }
        juce::Array<juce::var> bs;
        for (auto& kit : beatSamples) for (auto& s : kit) bs.add (s);
        o->setProperty ("beatSamples", bs);
        juce::Array<juce::var> fsa;
        for (auto& f : favStyles) fsa.add (f);
        o->setProperty ("favStyles", fsa);
        if (visMidi.isNotEmpty()) o->setProperty ("visMidi", visMidi);
        juce::Array<juce::var> pc;
        for (auto& k : pluginCats.getAllKeys()) { pc.add (k); pc.add (pluginCats[k]); }
        o->setProperty ("pluginCats", pc);
        file().getParentDirectory().createDirectory();
        file().replaceWithText (juce::JSON::toString (juce::var (o)));
    }
};

//==============================================================================
// Corners. Every "rounded rectangle" in the code goes through these helpers; kSquareUi = true draws them all with sharp, square
// corners instead (tried in 0.2.99, the user did not like it).
static const bool kSquareUi = false;

template <typename T>
inline void sqFill (juce::Graphics& g, juce::Rectangle<T> r, float radius)
{
    if (kSquareUi) g.fillRect (r); else g.fillRoundedRectangle (r.toFloat(), radius);
}
inline void sqFill (juce::Graphics& g, float x, float y, float w, float h, float radius)
{
    if (kSquareUi) g.fillRect (x, y, w, h); else g.fillRoundedRectangle (x, y, w, h, radius);
}
template <typename T>
inline void sqDraw (juce::Graphics& g, juce::Rectangle<T> r, float radius, float thickness = 1.0f)
{
    if (kSquareUi) g.drawRect (r.toFloat(), thickness); else g.drawRoundedRectangle (r.toFloat(), radius, thickness);
}
inline void sqDraw (juce::Graphics& g, float x, float y, float w, float h, float radius, float thickness = 1.0f)
{
    if (kSquareUi) g.drawRect (juce::Rectangle<float> (x, y, w, h), thickness); else g.drawRoundedRectangle (x, y, w, h, radius, thickness);
}
template <typename T, typename... A>
inline void sqAdd (juce::Path& p, juce::Rectangle<T> r, A... rest)
{
    if (kSquareUi) p.addRectangle (r); else p.addRoundedRectangle (r, rest...);
}
template <typename... A>
inline void sqAdd (juce::Path& p, float x, float y, float w, float h, A... rest)
{
    if (kSquareUi) p.addRectangle (x, y, w, h); else p.addRoundedRectangle (x, y, w, h, rest...);
}
} // namespace tk
