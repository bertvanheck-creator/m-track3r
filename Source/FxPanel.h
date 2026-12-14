// The front panel of an effect (0.3.161), in the manner of the DividedTime panel: a header with the name, what is set and an Active switch; a large picture of
// what the effect does (FxDisplays.h), which can be dragged; and the controls as knobs and choices under it. The picture shows the sound of the effect while it
// plays (LIVE), else what the settings do to an example drum pattern (EXAMPLE: made with the effect itself). A right-click on a control offers to automate it.
// Compact form (0.3.162): a small panel in the same manner for a slot on the FX page of a synth. The name in its header opens the choice of effect, the picture
// stands at the left with fewer words on it, the knobs at the right; it also draws DividedTime and an empty slot.
#pragma once
#include "Look.h"
#include "Effects.h"
#include <functional>
#include <memory>

namespace tk
{
namespace fxui
{
inline juce::Colour ink()   { return juce::Colour (0xfff4f7ff); }
inline juce::Colour muted() { return juce::Colour (0xffaebbea); }
inline juce::Colour card()  { return juce::Colour (0xff2c3972); }
inline juce::Colour edge()  { return juce::Colour (0xff4a5ea6); }
inline juce::Colour cool()  { return juce::Colour (0xff7383c4); }   // the sound that comes in
inline juce::Colour dark()  { return juce::Colour (0xff121a3c); }   // text on a lit button

// every effect has its own three colours
struct Accent
{
    juce::Colour a, b, c;
    juce::Colour at (float t) const { t = juce::jlimit (0.0f, 1.0f, t); return t < 0.5f ? a.interpolatedWith (b, t * 2.0f) : b.interpolatedWith (c, t * 2.0f - 1.0f); }
};
inline Accent accentOf (int type)
{
    auto A = [] (juce::uint32 a, juce::uint32 b, juce::uint32 c) { return Accent { juce::Colour (a), juce::Colour (b), juce::Colour (c) }; };
    switch (type)
    {
        case 1:  return A (0xff46e0b4, 0xff45c8ee, 0xff7c9dff);   // Filter
        case 2:  return A (0xff62d6ff, 0xff7d95ff, 0xffb583ff);   // Delay
        case 3:  return A (0xff7fe8e0, 0xff74a9f5, 0xffbda6ff);   // Reverb
        case 4:  return A (0xff8cf0a6, 0xff4fdcc8, 0xff63b8ff);   // Chorus
        case 5:  return A (0xffffd84d, 0xffff9046, 0xffff5470);   // Distort
        case 6:  return A (0xffc6f261, 0xff55e08f, 0xff35c9c0);   // Compress
        case kFxHalftime: return A (0xffffb45e, 0xffff6f91, 0xffa27dff);   // DividedTime
        case 8:  return A (0xffffa070, 0xffff6480, 0xffe94fb0);   // Limiter
        case 9:  return A (0xffff7ad0, 0xffb577ff, 0xff6f86ff);   // Phaser
        case 10: return A (0xffff8fa8, 0xffd277f0, 0xff5fa6ff);   // Flanger
        case 11: return A (0xffffd861, 0xffb9ec60, 0xff4fe0a0);   // Gate
        case 12: return A (0xffffb45e, 0xffff6f91, 0xffa27dff);   // Multiband
        case 13: return A (0xffffdc9a, 0xffffa36b, 0xffee6d97);   // Convolver
        case kFxSpectral: return A (0xff35d6a0, 0xff9a7bff, 0xffff8a4c);   // Spectral: fundamental, harmonics, noise
        default: return A (0xffc6a4ff, 0xff82a4ff, 0xff63dcef);   // Stretch
    }
}

// Spectral (0.3.260): the colour of each part, in its cards and in its picture
inline juce::Colour partColour (int part)
{
    static const juce::uint32 c[] = { 0xff35d6a0, 0xff9a7bff, 0xffff8a4c, 0xffe8b33a };   // fundamental, harmonics, noise, generator
    return juce::Colour (c[juce::jlimit (0, 3, part)]);
}
inline void text (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, juce::Colour c, float size, bool bold = false, juce::Justification j = juce::Justification::centred)
{
    g.setColour (c); g.setFont (uiFont (size, bold)); g.drawText (s, r, j, false);
}
inline void panelCard (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (card()); g.fillRoundedRectangle (r, 10.0f);
    g.setColour (edge()); g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);
}
inline juce::String hz (float f) { return f >= 1000.0f ? juce::String (f / 1000.0f, f >= 10000.0f ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (f)) + " Hz"; }
inline juce::String dot() { return juce::String::fromUTF8 ("  \xc2\xb7  "); }
// a text that is squeezed a little rather than cut off
inline void fitted (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, juce::Colour c, float size, bool bold = false, juce::Justification j = juce::Justification::centred)
{
    g.setColour (c); g.setFont (uiFont (size, bold)); g.drawFittedText (s, r.toNearestInt(), j, 1, 0.75f);
}
// 0..1 (and -1..1, 0..1.5) settings without a unit are shown as a percentage
inline bool isPercent (const ParamDef& d) { return d.unit[0] == 0 && d.max <= 1.5f && d.min >= -1.0f && ! isToggleParam (d); }
inline juce::String shortValue (const ParamDef& d, float v)
{
    if (isPercent (d)) return juce::String (juce::roundToInt (v * 100.0f)) + " %";
    if (juce::String (d.unit) == "Hz" && d.max > 1000.0f) return hz (v);
    return valueText (d, v);
}
// the note length of a number of beats, when it is a common one
inline juce::String noteName (float beats)
{
    static const std::pair<float, const char*> n[] = { { 0.0625f, "1/64" }, { 0.125f, "1/32" }, { 0.25f, "1/16" }, { 1.0f / 3.0f, "1/8 triplet" }, { 0.375f, "dotted 1/16" }, { 0.5f, "1/8" },
        { 2.0f / 3.0f, "1/4 triplet" }, { 0.75f, "dotted 1/8" }, { 1.0f, "1/4" }, { 1.5f, "dotted 1/4" }, { 2.0f, "1/2" }, { 3.0f, "dotted 1/2" }, { 4.0f, "1 bar" } };
    for (const auto& k : n) if (std::abs (beats / k.first - 1.0f) < 0.006f) return k.second;
    return {};
}
} // namespace fxui

// What a picture draws from: the effect while it plays, else the example (may be empty)
struct FxData
{
    const FxScope* s = nullptr;
    bool live = false;
    int count() const { return s != nullptr ? (int) juce::jmin (s->slices.load (std::memory_order_relaxed), (juce::uint32) FxScope::kHist) : 0; }
    // the slice `age` slices ago (0 = the newest); 0 where there is none
    int index (int age) const { return (int) ((s->slices.load (std::memory_order_relaxed) - 1u - (juce::uint32) age) % (juce::uint32) FxScope::kHist); }
    float in (int age) const { return age < count() ? s->histIn[index (age)].load (std::memory_order_relaxed) : 0.0f; }
    float out (int age) const { return age < count() ? s->histOut[index (age)].load (std::memory_order_relaxed) : 0.0f; }
    float aux (int k, int age) const { return age < count() ? s->aux[k][index (age)].load (std::memory_order_relaxed) : 0.0f; }
    float meter (int k) const { return s != nullptr ? s->meter[k].load (std::memory_order_relaxed) : 0.0f; }
};

class FxPanel;
// The picture of one effect: it draws into FxPanel::displayRect() and may be dragged
struct FxDisplay
{
    explicit FxDisplay (FxPanel& p) : panel (p) {}
    virtual ~FxDisplay() = default;
    virtual void paint (juce::Graphics&, const FxData&) = 0;
    virtual std::vector<int> paramsAt (juce::Point<float>) { return {}; }   // what a drag at this place changes (for the menu and the double-click too)
    virtual void begin (juce::Point<float>) {}
    virtual void drag (juce::Point<float>, bool /*fine*/) {}
    virtual void wheel (juce::Point<float>, int /*step*/) {}
    virtual juce::String tip (juce::Point<float>) { return {}; }
    virtual juce::String summary() { return {}; }                          // the line beside the name
    virtual bool wantsExample() const { return false; }                    // a sound history when nothing plays
    virtual bool animates() const { return false; }                        // moves also when nothing plays
    virtual bool wantsSound() const { return true; }                       // shows the LIVE / EXAMPLE tag
    virtual bool drawsExample() const { return false; }                    // makes its example up itself (DividedTime)
    juce::Rectangle<float> plot() const;                                   // where the picture draws
    bool brief() const;                                                    // the compact panel: fewer words, smaller grips
    FxPanel& panel;
};
std::unique_ptr<FxDisplay> makeFxDisplay (int type, FxPanel&);

// What the effects inside a synth hear and do, for their panels on the FX page (set once by the main window): (instrument, slot)
inline std::function<const FxScope* (int, int)>& synFxScopeHook() { static std::function<const FxScope* (int, int)> f; return f; }
inline std::function<const HalfScope* (int, int)>& synHalfScopeHook() { static std::function<const HalfScope* (int, int)> f; return f; }

class FxPanel : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    static constexpr int kW = 640, kDisplayH = 210, kKnobH = 112, kChipH = 40;
    static constexpr int kSmallW = 540, kSmallH = 128;   // the compact panel (design units: the synth page scales it)
    std::function<float (int)> get;                  // the value of parameter n
    std::function<void (int, float)> set;
    std::function<void (int)> automate;
    std::function<void (juce::PopupMenu&, int k, int id)> learnAdd; std::function<bool (int result, int id, int k)> learnPick;   // (0.3.266) MIDI learn
    std::function<bool()> getBypass;
    std::function<void (bool)> setBypass;
    std::function<const FxScope*()> scope;           // what the effect hears and does (may be missing: then the example)
    std::function<float()> bpm;
    std::function<const HalfScope*()> halfScope;     // the same for DividedTime (compact panel only)
    std::function<void()> chooseType;                // compact panel: a click on the name (or on an empty slot)
    std::function<juce::String()> extraText;         // the button row of Compress, Gate (side chain) and Convolver (own file): what is chosen
    std::function<void()> extraClick;
    std::function<ImpulseRef()> impulse;             // Convolver: the impulse response of the slot (for the picture)
    static bool hasExtra (int type) { return type == 6 || type == 11 || type == 13; }
    juce::String slotName, headerTip;                // compact panel: "FX 1" and the tooltip of the name

    enum class Kind { Knob, Chips, Toggle, Extra };   // (Extra, 0.3.264: a button with a text: the side chain, the impulse response)
    struct Control
    {
        int prm = 0; Kind kind = Kind::Knob;
        juce::Rectangle<int> cell;
        std::vector<std::pair<juce::String, float>> options;   // chips: label and value
        juce::String label;                                    // shown instead of the name of the setting (in a titled card)
        int part = -1;                                         // Spectral: the part whose colour it wears
    };
    // a card with a title over a few controls, and a meter at its right (Spectral)
    struct Group { juce::Rectangle<int> card; juce::String title; int part = -1, meter = -1; };
    const std::vector<Group>& groupCards() const { return groups; }

    explicit FxPanel (int effectType, bool compactForm = false) : type (effectType), little (compactForm), accent (fxui::accentOf (effectType))
    {
        layout();
        view = makeFxDisplay (type, *this);
        startTimerHz (30);
    }
    ~FxPanel() override { stopTimer(); }
    // another effect in the same panel (a slot of a synth)
    void setType (int t)
    {
        if (t == type) return;
        typing.reset(); view.reset(); example.reset();
        type = t; accent = fxui::accentOf (t);
        ctls.clear(); rowCards.clear(); groups.clear();
        dragCtl = hover = -1; dragView = false; live = false; exampleDirty = true; shownHash = -1.0; lastExample = 0.0; lastTick = 0; idle = 0;
        layout();
        view = makeFxDisplay (type, *this);
        repaint();
    }
    bool compact() const { return little; }
    juce::Rectangle<int> screen() const { return little ? juce::Rectangle<int> (8, 29, 204, kSmallH - 35) : displayRect(); }
    juce::Rectangle<int> power() const  { return little ? juce::Rectangle<int> (kSmallW - 86, 5, 78, 19) : powerRect(); }
    juce::Rectangle<float> plot() const { return screen().toFloat().reduced (little ? 7.0f : 12.0f, little ? 5.0f : 10.0f); }
    float grip() const { return little ? 4.8f : 7.0f; }
    // the name in the header of the compact panel: a click chooses the effect
    juce::Rectangle<int> nameRect() const
    {
        if (! little) return {};
        const juce::String name = type == 0 ? juce::String ("No effect") : juce::String (effectDef (type).name);
        return { 44, 4, juce::roundToInt (juce::GlyphArrangement::getStringWidth (uiFont (14.0f, true), name)) + 26, 21 };
    }
    juce::String summaryText() const { return view->summary(); }
    bool picked() const { return pictureOp; }        // (true while a change comes from the picture: the changes of one drag there are one undo step)

    int getType() const { return type; }
    const ParamDef& def (int k) const { return effectDef (type).params[juce::jlimit (0, kMaxFxParams - 1, k)]; }
    float p (int k) const { return get ? get (k) : def (k).def; }
    float norm (int k) const { return valueToNorm (def (k), p (k)); }
    void change (int k, float v)
    {
        if (! set || k < 0 || k >= effectDef (type).numParams) return;
        v = juce::jlimit (def (k).min, def (k).max, v);
        if (type == kFxHalftime && k == 0) v = halfLoopBeats (loopIndex (v));
        if (type == kFxHalftime && k == 1) v = v > 0.58f ? 2.0f / 3.0f : v > 0.375f ? 0.5f : 0.25f;
        if (little && isSwitch (k)) v = v > 0.5f ? 1.0f : 0.0f;
        if (juce::String (def (k).name) == "Stages") v = (float) (juce::roundToInt (v / 2.0f) * 2);
        if (juce::String (def (k).name) == "Space" || juce::String (def (k).name) == "Type" || juce::String (def (k).name) == "Model") v = std::round (v);
        if (type == kFxSpectral && (k == spectral::pGenParts || k == spectral::pPitch || k == spectral::pNote || k == spectral::pStereo || k == spectral::pMonitor)) v = std::round (v);
        set (k, v);
        exampleDirty = true;
        repaint();
    }
    // 0.3.213: the colours of the page the panel stands on (the look of the synth page: its surfaces and its one accent); not set = the panel's own colours
    struct Skin { bool on = false; juce::Colour top, bot, card, screen, edge, ink, muted, dark, knob, acc; };
    std::function<Skin()> skinOf;
    Skin skinNow() const { return skinOf ? skinOf() : Skin {}; }
    juce::Colour ink() const   { const auto s = skinNow(); return s.on ? s.ink : fxui::ink(); }
    juce::Colour muted() const { const auto s = skinNow(); return s.on ? s.muted : fxui::muted(); }
    juce::Colour card() const  { const auto s = skinNow(); return s.on ? s.card : fxui::card(); }
    juce::Colour edge() const  { const auto s = skinNow(); return s.on ? s.edge : fxui::edge(); }
    juce::Colour dark() const  { const auto s = skinNow(); return s.on ? s.dark : fxui::dark(); }
    void panelCard (juce::Graphics& g, juce::Rectangle<float> r, bool isScreen = false) const
    {
        const auto s = skinNow();
        if (! s.on) { fxui::panelCard (g, r); return; }
        g.setColour (isScreen ? s.screen : s.card); g.fillRoundedRectangle (r, 8.0f);
        g.setColour (s.edge); g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
    }
    bool on() const { return ! (getBypass && getBypass()); }
    bool isBypassed() const { return ! on(); }
    // the colours of the effect, grey while it is bypassed (on a skinned page: the accent of the page)
    juce::Colour warm (float t) const
    {
        if (! on()) return juce::Colour (0xff6d6884).interpolatedWith (juce::Colour (0xff57536c), juce::jlimit (0.0f, 1.0f, t));
        const auto s = skinNow();
        return s.on ? s.acc.interpolatedWith (s.acc.brighter (0.3f), juce::jlimit (0.0f, 1.0f, t)) : accent.at (t);
    }
    juce::ColourGradient across (float x0, float x1, float alpha = 1.0f) const
    {
        juce::ColourGradient gr (warm (0.0f).withAlpha (alpha), x0, 0.0f, warm (1.0f).withAlpha (alpha), x1, 0.0f, false);
        gr.addColour (0.5, warm (0.5f).withAlpha (alpha));
        return gr;
    }
    float tempo() const { return bpm ? juce::jmax (1.0f, bpm()) : 120.0f; }
    double clock() const { return juce::Time::getMillisecondCounterHiRes() * 0.001; }
    float sampleRate() const { const FxScope* s = scope ? scope() : nullptr; const float r = s != nullptr ? s->rate.load (std::memory_order_relaxed) : 0.0f; return r > 8000.0f ? r : 44100.0f; }
    bool showsSound() const { return live; }
    FxData data() const
    {
        FxData d;
        if (type == 0 || type == kFxHalftime) return d;   // (DividedTime draws from its own picture, halfScope)
        if (live) { d.s = scope ? scope() : nullptr; d.live = d.s != nullptr; }
        if (! d.live && view->wantsExample() && example != nullptr) d.s = example->fxScope();
        return d;
    }

    static juce::Rectangle<int> powerRect()   { return { kW - 134, 10, 118, 28 }; }
    static juce::Rectangle<int> displayRect() { return { 14, 48, kW - 28, kDisplayH }; }
    const std::vector<Control>& controls() const { return ctls; }
    // where a control is (for the tests): the knob or switch of a parameter, or one of its choices
    juce::Rectangle<int> controlRect (int prm, int option = -1) const
    {
        for (const auto& c : ctls)
        {
            if (c.prm != prm) continue;
            if (c.kind == Kind::Chips) { if (option >= 0) return chipRect (c, option); continue; }
            if (option < 0) return knobRect (c);
        }
        return {};
    }
    FxDisplay& display() { return *view; }
    static int loopIndex (float beats) { int best = 0; for (int i = 1; i < kNumHalfLoops; ++i) if (std::abs (std::log (juce::jmax (0.01f, beats) / halfLoopBeats (i))) < std::abs (std::log (juce::jmax (0.01f, beats) / halfLoopBeats (best)))) best = i; return best; }
    void refresh() { exampleDirty = true; lastExample = 0.0; timerCallback(); repaint(); }
    void testTick() { timerCallback(); }

    //==============================================================================
    void paint (juce::Graphics& g) override
    {
        using namespace fxui;
        { const auto sk = skinNow(); g.setGradientFill (juce::ColourGradient (sk.on ? sk.top : juce::Colour (0xff17132a), 0.0f, 0.0f, sk.on ? sk.bot : juce::Colour (0xff0d0b16), 0.0f, (float) getHeight(), false)); }
        g.fillRoundedRectangle (getLocalBounds().toFloat(), little ? 10.0f : 14.0f);
        if (little) { g.setColour (edge()); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 10.0f, 1.0f); paintSmallHeader (g); }
        else paintHeader (g);
        if (type == 0) { paintEmpty (g); return; }
        panelCard (g, screen().toFloat(), true);
        const auto d = data();
        {
            juce::Graphics::ScopedSaveState save (g);
            g.reduceClipRegion (screen().reduced (2));
            view->paint (g, d);
        }
        if (view->wantsSound())
        {
            const bool sounding = d.live || (view->drawsExample() && live);
            const juce::String tag = sounding ? "LIVE" : view->animates() ? "PREVIEW" : view->wantsExample() || view->drawsExample() ? "EXAMPLE" : "";
            if (tag.isNotEmpty())
            {
                const auto s = screen().toFloat();
                // (compact DividedTime has a grip at the top right: its tag stands at the bottom)
                const juce::Rectangle<float> r = little ? juce::Rectangle<float> (s.getRight() - 50.0f, view->drawsExample() ? s.getBottom() - 15.0f : s.getY() + 3.0f, 47.0f, 12.0f) : juce::Rectangle<float> (s.getRight() - 74.0f, s.getY() + 6.0f, 66.0f, 16.0f);
                g.setColour (card().withAlpha (little ? 0.75f : 0.85f)); g.fillRoundedRectangle (r, 4.0f);
                text (g, tag, r, sounding ? ink() : muted(), little ? 8.5f : 11.0f, true);
            }
        }
        for (const auto& r : rowCards) panelCard (g, r.toFloat());
        paintGroups (g, d);
        for (const auto& c : ctls) paintControl (g, c);
        if (! little)
            text (g, "Drag a knob or the picture" + dot() + "double-click: default (on a value: type it)" + dot() + "right-click: automate",
                  { 14.0f, (float) getHeight() - 19.0f, (float) kW - 28.0f, 14.0f }, muted().withAlpha (0.75f), 10.5f);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragCtl = -1; dragView = false;
        if (typing != nullptr) typing.reset();
        const auto pos = e.getPosition();
        if (little && (type == 0 || nameRect().contains (pos))) { if (chooseType) chooseType(); return; }
        if (type == 0) return;
        if (power().contains (pos)) { if (! e.mods.isPopupMenu() && setBypass) { setBypass (on()); exampleDirty = true; repaint(); } return; }
        const int c = controlAt (pos);
        if (c >= 0)
        {
            const auto& k = ctls[(size_t) c];
            if (k.kind == Kind::Extra) { if (extraClick) extraClick(); return; }
            if (e.mods.isPopupMenu()) { menu ({ k.prm }, k.kind == Kind::Knob); return; }
            if (k.kind == Kind::Chips) { for (int i = 0; i < (int) k.options.size(); ++i) if (chipRect (k, i).contains (pos)) change (k.prm, k.options[(size_t) i].second); return; }
            if (k.kind == Kind::Toggle) { change (k.prm, p (k.prm) > 0.5f ? 0.0f : 1.0f); return; }
            dragCtl = c; startNorm = norm (k.prm);
            return;
        }
        if (screen().contains (pos))
        {
            const auto prms = view->paramsAt (e.position);
            if (prms.empty()) return;
            if (e.mods.isPopupMenu()) { menu (prms, false); return; }
            dragView = true;
            const juce::ScopedValueSetter<bool> fromPicture (pictureOp, true);
            view->begin (e.position);
            view->drag (e.position, e.mods.isShiftDown());
        }
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragCtl >= 0)
        {
            const int k = ctls[(size_t) dragCtl].prm;
            const float moved = (float) (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) / (e.mods.isShiftDown() ? 900.0f : 170.0f);
            change (k, normToValue (def (k), startNorm + moved));
        }
        else if (dragView) { const juce::ScopedValueSetter<bool> fromPicture (pictureOp, true); view->drag (e.position, e.mods.isShiftDown()); }
    }
    void mouseUp (const juce::MouseEvent&) override { dragCtl = -1; dragView = false; repaint(); }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const auto pos = e.getPosition();
        const int c = controlAt (pos);
        if (c >= 0)
        {
            const auto& k = ctls[(size_t) c];
            if (k.kind != Kind::Knob || k.prm < 0) return;
            if (valueRect (k).contains (pos)) typeValue (k.prm);
            else change (k.prm, def (k.prm).def);
        }
        else if (type != 0 && screen().contains (pos)) { const juce::ScopedValueSetter<bool> fromPicture (pictureOp, true); for (int k : view->paramsAt (e.position)) change (k, def (k).def); }
    }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (! get || ! set || w.deltaY == 0.0f) return;
        const int step = w.deltaY > 0.0f ? 1 : -1;
        const int c = controlAt (e.getPosition());
        if (c >= 0)
        {
            const auto& k = ctls[(size_t) c];
            if (k.kind == Kind::Extra) return;
            if (k.kind == Kind::Toggle) change (k.prm, step > 0 ? 1.0f : 0.0f);
            else if (type == kFxHalftime && k.prm == 0) change (0, halfLoopBeats (loopIndex (p (0)) + step));
            else if (type == kFxHalftime && k.prm == 1) change (1, step > 0 ? (p (1) < 0.375f ? 0.5f : 2.0f / 3.0f) : (p (1) > 0.58f ? 0.5f : 0.25f));
            else if (juce::String (def (k.prm).name) == "Stages") change (k.prm, p (k.prm) + 2.0f * (float) step);
            else if (k.kind == Kind::Chips) { if (juce::String (def (k.prm).unit) != "beat") change (k.prm, p (k.prm) + (float) step); }
            else change (k.prm, normToValue (def (k.prm), norm (k.prm) + (e.mods.isShiftDown() ? 0.008f : 0.04f) * (float) step));
        }
        else if (type != 0 && screen().contains (e.getPosition())) { const juce::ScopedValueSetter<bool> fromPicture (pictureOp, true); view->wheel (e.position, step); }
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        const auto pos = e.getPosition();
        const int c = controlAt (pos);
        juce::String tip;
        auto cursor = juce::MouseCursor::NormalCursor;
        if (little && (type == 0 || nameRect().contains (pos))) { tip = headerTip; cursor = juce::MouseCursor::PointingHandCursor; }
        else if (type == 0) {}
        else if (power().contains (pos)) { tip = "Active: click to bypass the effect and back."; cursor = juce::MouseCursor::PointingHandCursor; }
        else if (c >= 0)
        {
            tip = ctls[(size_t) c].kind != Kind::Extra ? controlTip (type, ctls[(size_t) c].prm)
                : type == 13 ? juce::String ("Click to load an impulse response (WAV, AIFF, FLAC, OGG or MP3): the recording of a room, a spring, a speaker. It is kept in the song.")
                             : juce::String ("The side chain: the effect follows how loud another track is (before the effects and the fader of that track) and works on this one."); cursor = juce::MouseCursor::PointingHandCursor;
            if (little && tip.isNotEmpty()) tip = tip.upToLastOccurrenceOf (" Right-click", false, false) + " Right-click: default or type a value.";
        }
        else if (screen().contains (pos))
        {
            tip = view->tip (e.position);
            if (! view->paramsAt (e.position).empty()) cursor = juce::MouseCursor::PointingHandCursor;
        }
        setTooltip (tip);
        setMouseCursor (cursor);
        if (c != hover) { hover = c; repaint(); }
        mouse = e.position;
    }
    void mouseExit (const juce::MouseEvent&) override { mouse = { -1.0f, -1.0f }; if (hover >= 0) { hover = -1; repaint(); } }
    juce::Point<float> mousePos() const { return mouse; }

private:
    //==============================================================================
    bool isSwitch (int k) const { return isToggleParam (def (k)) || juce::String (def (k).name) == "PingPong"; }
    // compact: choices in a strip on top of the right half, the knobs under it in one row (two rows for the effects with many settings)
    void layoutSmall()
    {
        const juce::Rectangle<int> area (218, 29, kSmallW - 224, kSmallH - 35);
        if (type == 0) { setSize (kSmallW, kSmallH); return; }
        rowCards.push_back (area);
        auto knobArea = area.reduced (3, 1);
        auto chips = [&] (int prm, std::vector<std::pair<juce::String, float>> opts)
        {
            Control c; c.prm = prm; c.kind = Kind::Chips; c.options = std::move (opts); c.cell = knobArea.removeFromTop (22); ctls.push_back (c);
        };
        int first = 0;
        if (type == 1) { chips (0, { { "Lowpass", 0.0f }, { "Highpass", 1.0f }, { "Bandpass", 2.0f } }); first = 1; }
        if (type == 2) chips (0, { { "1/16", 0.25f }, { "1/8T", 1.0f / 3.0f }, { "1/8", 0.5f }, { "1/4T", 2.0f / 3.0f }, { "1/8D", 0.75f }, { "1/4", 1.0f }, { "1/4D", 1.5f }, { "1/2", 2.0f }, { "1bar", 4.0f } });
        if (type == 13) { chips (0, { { "Room", 0.0f }, { "Hall", 1.0f }, { "Plate", 2.0f }, { "Spring", 3.0f }, { "Cathedral", 4.0f } }); first = 1; }
        // Spectral: the main settings only (all of them stay automatable)
        std::vector<int> pick;
        if (type == kFxSpectral) pick = { spectral::pFund, spectral::pHarm, spectral::pOdd, spectral::pEven, spectral::pNoise, spectral::pGenOn, spectral::pGenAmt, spectral::pMix };
        const int n = pick.empty() ? effectDef (type).numParams - first - (type == 13 ? 1 : 0) : (int) pick.size();   // (a synth has no impulse response of its own)
        const int rows = n > 6 ? 2 : 1, cols = juce::jmax (1, rows == 1 ? n : (n + 1) / 2);
        const int w = juce::jmin (78, knobArea.getWidth() / cols), h = knobArea.getHeight() / rows, x0 = knobArea.getCentreX() - w * cols / 2;
        for (int i = 0; i < n; ++i)
        {
            Control c; c.prm = pick.empty() ? first + i : pick[(size_t) i]; c.kind = isSwitch (c.prm) ? Kind::Toggle : Kind::Knob;
            c.cell = { x0 + (i % cols) * w, knobArea.getY() + (i / cols) * h, w, h };
            ctls.push_back (c);
        }
        setSize (kSmallW, kSmallH);
    }
    // Spectral: a titled card per part (fundamental and noise side by side, the harmonics, the generator), then the choices and the output
    void layoutSpectral()
    {
        using namespace spectral;
        int y = displayRect().getBottom() + 8;
        const int ch = 22 + kKnobH;
        auto group = [&] (juce::Rectangle<int> card, const char* title, int part, std::initializer_list<std::pair<int, const char*>> prms)
        {
            groups.push_back ({ card, title, part, part + 1 });
            const auto area = card.withTrimmedTop (20).withTrimmedRight (24).withTrimmedLeft (4);
            const int n = (int) prms.size(), w = area.getWidth() / n;
            int i = 0;
            for (const auto& [k, lab] : prms)
            {
                Control c; c.prm = k; c.kind = isSwitch (k) ? Kind::Toggle : Kind::Knob; c.label = lab; c.part = part;
                c.cell = { area.getX() + i * w, area.getY(), w, kKnobH };
                ctls.push_back (c); ++i;
            }
        };
        group ({ 14, y, 302, ch }, "FUNDAMENTAL", 0, { { pFund, "LEVEL" }, { pFundDyn, "DYN" }, { pFundThr, "THR" } });
        group ({ 324, y, 302, ch }, "NOISE", 2, { { pNoise, "LEVEL" }, { pNoiseDyn, "DYN" }, { pNoiseThr, "THR" } });
        y += ch + 8;
        group ({ 14, y, kW - 28, ch }, "HARMONICS", 1, { { pHarm, "LEVEL" }, { pOdd, "ODD" }, { pEven, "EVEN" }, { pTiltOdd, "TILT ODD" }, { pTiltEven, "TILT EVEN" }, { pHarmDyn, "DYN" }, { pHarmThr, "THR" } });
        y += ch + 8;
        group ({ 14, y, kW - 28, ch }, "GENERATOR", 3, { { pGenOn, "POWER" }, { pGenAmt, "AMOUNT" }, { pGenOddEven, "ODD/EVEN" }, { pGenDecay, "DECAY" }, { pGenSub, "SUB" }, { pGenFund, "FUND+" }, { pGenParts, "PARTIALS" } });
        y += ch + 8;
        const juce::Rectangle<int> card (14, y, kW - 28, kKnobH);
        groups.push_back ({ card, {}, -1, -1 });
        auto chips = [&] (int k, const char* lab, int row, std::vector<std::pair<juce::String, float>> opts)
        {
            Control c; c.prm = k; c.kind = Kind::Chips; c.label = lab; c.options = std::move (opts);
            c.cell = { card.getX(), card.getY() + 5 + row * 34, 346, 34 };
            ctls.push_back (c);
        };
        chips (pPitch, "PITCH", 0, { { "Auto", 0.0f }, { "Manual", 1.0f }, { "MIDI", 2.0f } });
        chips (pStereo, "STEREO", 1, { { "Stereo", 0.0f }, { "M/S", 1.0f } });
        chips (pMonitor, "MONITOR", 2, { { "Off", 0.0f }, { "Wet", 1.0f }, { juce::String::fromUTF8 ("\xce\x94+"), 2.0f }, { juce::String::fromUTF8 ("\xce\x94\xe2\x88\x92"), 3.0f } });
        const std::pair<int, const char*> right[] = { { pNote, "NOTE" }, { pAuto, "AUTO" }, { pMix, "MIX" }, { pOut, "OUTPUT" } };
        const int x0 = card.getX() + 354, w = (card.getRight() - 6 - x0) / 4;
        for (int i = 0; i < 4; ++i)
        {
            Control c; c.prm = right[i].first; c.kind = isSwitch (c.prm) ? Kind::Toggle : Kind::Knob; c.label = right[i].second;
            c.cell = { x0 + i * w, card.getY(), w, kKnobH };
            ctls.push_back (c);
        }
        setSize (kW, card.getBottom() + 8 + 16);
    }
    // Spectral: what is switched off by another setting is drawn faint (and still works)
    bool faint (int k) const
    {
        if (type != kFxSpectral) return false;
        using namespace spectral;
        if (k == pGenAmt || k == pGenOddEven || k == pGenDecay || k == pGenSub || k == pGenFund || k == pGenParts) return p (pGenOn) < 0.5f;
        if (k == pNote) return std::lround (p (pPitch)) != 1;
        if (k == pMix) return std::lround (p (pMonitor)) != 0;
        return false;
    }
    juce::Colour partCol (int part) const { return on() ? fxui::partColour (part) : warm (0.4f); }
    void paintGroups (juce::Graphics& g, const FxData& d)
    {
        using namespace fxui;
        for (const auto& gr : groups)
        {
            const auto r = gr.card.toFloat();
            panelCard (g, r);
            if (gr.title.isNotEmpty())
            {
                g.setColour (partCol (gr.part)); g.fillRoundedRectangle (r.getX() + 12.0f, r.getY() + 11.0f, 9.0f, 2.5f, 1.2f);
                text (g, gr.title, { r.getX() + 27.0f, r.getY() + 4.0f, 200.0f, 16.0f }, ink().withAlpha (0.85f), 11.0f, true, juce::Justification::centredLeft);
            }
            if (gr.meter >= 0)
            {
                const juce::Rectangle<float> m (r.getRight() - 17.0f, r.getY() + 26.0f, 6.0f, r.getHeight() - 38.0f);
                g.setColour (edge().withAlpha (0.55f)); g.fillRoundedRectangle (m, 3.0f);
                const float db = d.s != nullptr ? d.meter (gr.meter) : -120.0f, f = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
                if (f > 0.0f) { g.setColour (partCol (gr.part)); g.fillRoundedRectangle (m.withTop (m.getBottom() - m.getHeight() * f), 3.0f); }
            }
        }
    }
    void layout()
    {
        if (little) { layoutSmall(); return; }
        if (type == kFxSpectral) { layoutSpectral(); return; }
        // rows: knobs and switches share a row, a choice has a row of its own
        using Row = std::vector<Control>;
        std::vector<Row> rows;
        auto knobs = [&rows] (std::initializer_list<int> prms) { Row r; for (int k : prms) { Control c; c.prm = k; r.push_back (c); } rows.push_back (r); };
        auto chips = [&rows] (int prm, std::vector<std::pair<juce::String, float>> opts) { Control c; c.prm = prm; c.kind = Kind::Chips; c.options = std::move (opts); rows.push_back ({ c }); };
        switch (type)
        {
            case 1:  chips (0, { { "Lowpass", 0.0f }, { "Highpass", 1.0f }, { "Bandpass", 2.0f } }); chips (3, { { "Clean", 0.0f }, { "Ladder", 1.0f }, { "OTA", 2.0f } }); knobs ({ 1, 2, 4 }); break;
            case 2:  chips (0, { { "1/16", 0.25f }, { "1/8 T", 1.0f / 3.0f }, { "1/8", 0.5f }, { "1/4 T", 2.0f / 3.0f }, { "1/8 D", 0.75f }, { "1/4", 1.0f }, { "1/4 D", 1.5f }, { "1/2", 2.0f }, { "1 bar", 4.0f } }); knobs ({ 0, 1, 2, 3, 4, 5, 6 }); break;
            case 13: chips (0, { { "Room", 0.0f }, { "Hall", 1.0f }, { "Plate", 2.0f }, { "Spring", 3.0f }, { "Cathedral", 4.0f } }); knobs ({ 1, 2, 3, 4, 5, 6 }); rows.back().back().kind = Kind::Toggle; break;
            case kFxStretch: knobs ({ 0, 1, 2, 3, 4 }); knobs ({ 5, 6, 7, 8, 9, 10 }); rows.back()[0].kind = Kind::Toggle; break;
            default: { Row r; for (int k = 0; k < effectDef (type).numParams; ++k) { Control c; c.prm = k; r.push_back (c); } rows.push_back (r); break; }
        }
        if (hasExtra (type)) { Control c; c.prm = -1; c.kind = Kind::Extra; c.label = type == 13 ? "FILE" : "LISTENS TO"; rows.push_back ({ c }); }
        int y = displayRect().getBottom() + 8;
        for (auto& r : rows)
        {
            const bool isChips = r.size() == 1 && (r[0].kind == Kind::Chips || r[0].kind == Kind::Extra);
            const juce::Rectangle<int> card (14, y, kW - 28, isChips ? kChipH : kKnobH);
            rowCards.push_back (card);
            if (isChips) { r[0].cell = card; ctls.push_back (r[0]); }
            else
            {
                const int n = (int) r.size(), w = juce::jmin (122, card.getWidth() / juce::jmax (1, n)), x0 = card.getCentreX() - w * n / 2;
                for (int i = 0; i < n; ++i) { r[(size_t) i].cell = { x0 + i * w, y, w, kKnobH }; ctls.push_back (r[(size_t) i]); }
            }
            y = card.getBottom() + 8;
        }
        setSize (kW, y + 16);
    }
    // compact: name, dial and value under each other, in the middle of the cell
    static int smallDial (const Control& c) { return juce::jlimit (16, 40, juce::jmin (c.cell.getHeight() - 24, c.cell.getWidth() - 8)); }
    static int smallTop (const Control& c) { return c.cell.getY() + juce::jmax (0, (c.cell.getHeight() - 24 - smallDial (c)) / 2); }
    juce::Rectangle<int> knobRect (const Control& c) const
    {
        if (little) { const int s = smallDial (c); return { c.cell.getCentreX() - s / 2, smallTop (c) + 11, s, s }; }
        return { c.cell.getCentreX() - 23, c.cell.getY() + 27, 46, 46 };
    }
    juce::Rectangle<int> valueRect (const Control& c) const
    {
        if (little) return { c.cell.getX() + 1, smallTop (c) + 11 + smallDial (c), c.cell.getWidth() - 2, 13 };
        return { c.cell.getX() + 2, c.cell.getY() + 77, c.cell.getWidth() - 4, 18 };
    }
    juce::Rectangle<int> chipRect (const Control& c, int i) const
    {
        const auto area = little ? c.cell.reduced (1, 2) : c.cell.withTrimmedLeft (72).reduced (6, 7);
        const int n = juce::jmax (1, (int) c.options.size()), w = area.getWidth() / n;
        return { area.getX() + i * w + (little ? 1 : 2), area.getY(), w - (little ? 2 : 4), area.getHeight() };
    }
    int controlAt (juce::Point<int> p0) const { for (int i = 0; i < (int) ctls.size(); ++i) if (ctls[(size_t) i].cell.contains (p0)) return i; return -1; }

    void paintPower (juce::Graphics& g)
    {
        using namespace fxui;
        const auto r = power().toFloat();
        const bool lit = on();
        const float h = r.getHeight(), dia = h - 8.0f;
        g.setColour (card()); g.fillRoundedRectangle (r, h * 0.5f);
        if (lit) g.setGradientFill (across (r.getX(), r.getRight())); else g.setColour (edge());
        g.drawRoundedRectangle (r.reduced (0.75f), h * 0.5f - 0.5f, r.contains (mouse) ? 2.2f : 1.4f);
        const juce::Rectangle<float> d (lit ? r.getRight() - dia - 5.0f : r.getX() + 5.0f, r.getY() + 4.0f, dia, dia);
        g.setColour (warm (0.1f)); g.fillEllipse (d);
        if (lit) { g.setColour (warm (0.1f).withAlpha (0.22f)); g.fillEllipse (d.expanded (little ? 2.5f : 3.5f)); }
        const float pad = little ? dia + 7.0f : 28.0f;
        text (g, lit ? "ACTIVE" : "BYPASS", r.withTrimmedLeft (lit ? 4.0f : pad).withTrimmedRight (lit ? pad : 4.0f), lit ? ink() : muted(), little ? 9.5f : 12.0f, true);
    }
    void paintSmallHeader (juce::Graphics& g)
    {
        using namespace fxui;
        text (g, slotName, { 9.0f, 5.0f, 34.0f, 19.0f }, muted(), 11.0f, true, juce::Justification::centredLeft);
        const auto n = nameRect().toFloat();
        const bool over = n.contains (mouse);
        g.setColour (edge().withAlpha (over ? 0.85f : 0.45f)); g.fillRoundedRectangle (n, 6.0f);
        if (type == 0) g.setColour (ink().withAlpha (0.8f)); else g.setGradientFill (across (n.getX(), n.getRight()));
        g.setFont (uiFont (14.0f, true));
        g.drawText (type == 0 ? juce::String ("No effect") : juce::String (effectDef (type).name), n.withTrimmedLeft (7.0f), juce::Justification::centredLeft, false);
        juce::Path v; v.startNewSubPath (n.getRight() - 14.0f, n.getCentreY() - 2.0f); v.lineTo (n.getRight() - 10.5f, n.getCentreY() + 2.0f); v.lineTo (n.getRight() - 7.0f, n.getCentreY() - 2.0f);
        g.setColour (over ? ink() : muted()); g.strokePath (v, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (type == 0) return;
        fitted (g, view->summary(), { n.getRight() + 10.0f, 5.0f, (float) power().getX() - n.getRight() - 18.0f, 19.0f }, muted(), 10.5f, false, juce::Justification::centredLeft);
        paintPower (g);
    }
    void paintEmpty (juce::Graphics& g)
    {
        using namespace fxui;
        const auto r = juce::Rectangle<float> (8.0f, 29.0f, (float) kSmallW - 16.0f, (float) kSmallH - 35.0f);
        const bool over = r.contains (mouse);
        g.setColour (card().withAlpha (over ? 0.9f : 0.45f)); g.fillRoundedRectangle (r, 10.0f);
        juce::Path outline, dashes; outline.addRoundedRectangle (r.reduced (0.5f), 10.0f);
        const float d[2] = { 5.0f, 5.0f }; juce::PathStrokeType (1.2f).createDashedStroke (dashes, outline, d, 2);
        g.setColour (over ? muted() : edge()); g.fillPath (dashes);
        text (g, "+  Click to choose an effect", r, over ? ink() : muted(), 13.0f, true);
    }

    void paintHeader (juce::Graphics& g)
    {
        using namespace fxui;
        const juce::String name (effectDef (type).name);
        g.setGradientFill (across (18.0f, 140.0f));
        const auto font = uiFont (19.0f, true);
        g.setFont (font);
        const int nw = juce::roundToInt (juce::GlyphArrangement::getStringWidth (font, name)) + 6;
        g.drawText (name, 18, 11, nw, 26, juce::Justification::centredLeft, false);
        text (g, view->summary(), { (float) (18 + nw + 14), 12.0f, (float) (powerRect().getX() - 18 - nw - 24), 26.0f }, muted(), 13.0f, false, juce::Justification::centredLeft);
        paintPower (g);
    }

    void paintControl (juce::Graphics& g, const Control& c)
    {
        using namespace fxui;
        const int index = (int) (&c - ctls.data());
        const bool hot = hover == index || dragCtl == index;
        if (c.kind == Kind::Extra)
        {
            text (g, c.label, c.cell.withWidth (86).withTrimmedLeft (10).toFloat(), muted(), 11.0f, true, juce::Justification::centredLeft);
            const auto r = c.cell.withTrimmedLeft (92).reduced (6, 7).toFloat();
            g.setColour (edge().withAlpha (hot ? 0.85f : 0.45f)); g.fillRoundedRectangle (r, 7.0f);
            g.setFont (uiFont (12.5f, true)); g.setColour (ink());
            g.drawText (extraText ? extraText() : juce::String(), r.reduced (12.0f, 0.0f), juce::Justification::centredLeft, true);
            juce::Path v; const float x = r.getRight() - 18.0f, y = r.getCentreY(); v.startNewSubPath (x - 4.0f, y - 2.0f); v.lineTo (x, y + 2.5f); v.lineTo (x + 4.0f, y - 2.0f);
            g.setColour (muted()); g.strokePath (v, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            return;
        }
        const auto& d = def (c.prm);
        const float v = p (c.prm);
        const bool dim = faint (c.prm);
        if (dim) g.beginTransparencyLayer (0.42f);
        const juce::ScopedValueSetter<int> tintNow (tint, c.part);
        paintControlBody (g, c, index, hot, d, v);
        if (dim) g.endTransparencyLayer();
    }
    int tint = -1;   // (while a control of a part is drawn: its colour)
    juce::Colour arcColour (float t) const { return tint >= 0 && ! skinNow().on ? partCol (tint) : warm (t); }
    void paintControlBody (juce::Graphics& g, const Control& c, int index, bool hot, const ParamDef& d, float v)
    {
        using namespace fxui;
        if (c.kind == Kind::Chips)
        {
            const juce::String label = c.label.isNotEmpty() ? c.label : juce::String (d.name) == "Time" ? "NOTE" : juce::String (d.name).toUpperCase();
            if (! little) text (g, label, c.cell.withWidth (70).withTrimmedLeft (10).toFloat(), muted(), 11.0f, true, juce::Justification::centredLeft);
            for (int i = 0; i < (int) c.options.size(); ++i)
            {
                const auto r = chipRect (c, i).toFloat();
                const bool lit = std::abs (v - c.options[(size_t) i].second) < 0.004f;
                const bool over = r.contains (mouse);
                if (lit) g.setGradientFill (across (r.getX(), r.getRight() + 40.0f)); else g.setColour (edge().withAlpha (over ? 0.85f : 0.45f));
                g.fillRoundedRectangle (r, little ? 5.0f : 7.0f);
                if (little) fitted (g, c.options[(size_t) i].first, r, lit ? dark() : ink(), 10.0f, true);
                else text (g, c.options[(size_t) i].first, r, lit ? dark() : ink(), 12.0f, true);
            }
            return;
        }
        const auto cell = c.cell.toFloat();
        const juce::String name = c.label.isNotEmpty() ? c.label : juce::String (d.name).toUpperCase();
        if (little) fitted (g, name, { cell.getX(), (float) smallTop (c), cell.getWidth(), 11.0f }, muted(), 9.0f, true);
        else fitted (g, name, cell.withTrimmedTop (7.0f).withHeight (16.0f).reduced (2.0f, 0.0f), muted(), 11.0f, true);
        const auto r = knobRect (c).toFloat();
        const auto m = r.getCentre();
        const float t = ctls.size() > 1 ? (float) index / (float) (ctls.size() - 1) : 0.5f;
        if (c.kind == Kind::Toggle)
        {
            const bool lit = v > 0.5f;
            if (lit) { g.setColour (arcColour (t).withAlpha (0.25f)); g.fillEllipse (r.expanded (4.0f)); g.setColour (arcColour (t)); }
            else g.setColour (edge().withAlpha (hot ? 1.0f : 0.7f));
            g.fillEllipse (r.reduced (little ? 1.5f : 3.0f));
            text (g, lit ? "ON" : "OFF", r, lit ? dark() : ink(), little ? 8.5f : 12.0f, true);
        }
        else
        {
            const float n = valueToNorm (d, v), rad = r.getWidth() * 0.5f - (little ? 1.8f : 3.0f), a0 = -2.45f, a1 = 2.45f, a = a0 + (a1 - a0) * n;
            const float thick = little ? juce::jmax (2.2f, r.getWidth() * 0.095f) : 4.0f, pin = little ? juce::jmax (2.6f, r.getWidth() * 0.12f) : 5.0f, reach = little ? rad * 0.5f : rad - 9.0f;
            const bool bipolar = d.min < 0.0f && d.max > 0.0f;
            const float from = bipolar ? a0 + (a1 - a0) * valueToNorm (d, 0.0f) : a0;
            { const auto sk = skinNow(); g.setGradientFill (juce::ColourGradient (sk.on ? (hot ? sk.knob.brighter (0.15f) : sk.knob) : juce::Colour (hot ? 0xff453c6e : 0xff37305a), m.x, r.getY(), sk.on ? sk.bot : juce::Colour (0xff17132a), m.x, r.getBottom(), false)); }
            g.fillEllipse (r.reduced (little ? r.getWidth() * 0.18f : 8.0f));
            juce::Path back, arc;
            back.addCentredArc (m.x, m.y, rad, rad, 0.0f, a0, a1, true);
            arc.addCentredArc (m.x, m.y, rad, rad, 0.0f, juce::jmin (from, a), juce::jmax (from, a), true);
            g.setColour (edge()); g.strokePath (back, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            if (std::abs (a - from) > 0.015f) { g.setColour (arcColour (t)); g.strokePath (arc, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
            g.setColour (ink()); g.fillEllipse (m.x + std::sin (a) * reach - pin * 0.5f, m.y - std::cos (a) * reach - pin * 0.5f, pin, pin);
        }
        if (little)
        {
            if (c.kind == Kind::Knob) fitted (g, type == kFxHalftime && c.prm <= 1 ? valueText (d, v) : shortValue (d, v), valueRect (c).toFloat(), ink(), 10.0f, true);
            return;
        }
        text (g, c.kind == Kind::Toggle ? juce::String() : shortValue (d, v), valueRect (c).toFloat(), ink(), 11.5f, true);
        juce::String under;
        if (juce::String (d.unit) == "beat") { under = noteName (v); if (under.isEmpty()) under = juce::String (juce::roundToInt (v * 60000.0f / tempo())) + " ms"; }
        if (c.kind == Kind::Toggle && juce::String (d.name) == "Freeze") under = v > 0.5f ? "held" : "running";
        if (type == kFxSpectral && c.prm == spectral::pNote) under = hz ((float) spectral::noteHz (v));
        if (under.isNotEmpty()) text (g, under, cell.withTrimmedTop (94.0f).withHeight (14.0f), muted(), 10.5f);
    }

    static juce::String controlTip (int t, int k)
    {
        static const char* filter[] = { "Type: keeps the lows, the highs or a band.", "Cutoff: where the filter starts to work.", "Reso: how much the cutoff rings out.",
            "Model: Clean is exact, Ladder sounds like a transistor ladder (24 dB), OTA like a softer 12 dB synth filter.", "Drive: pushes the sound into the filter: warmer, then gritty." };
        static const char* delay[] = { "Time: the distance between the echoes, in beats.", "Feedback: how much of every echo comes back again.", "Mix: how loud the echoes are.", "PingPong: the echoes cross from side to side (a sound that sits in one side).", "Spread: the sound goes into the left echo only. With PingPong a centred sound then echoes left, right, left.",
            "Tone: every echo loses a little more of its highs.", "Low cut: every echo loses a little more of its lows." };
        static const char* reverb[] = { "Size: how long the room rings.", "Damping: how fast the highs die away.", "Mix: the room against the sound itself.", "Width: how wide the room is.", "PreDelay: the gap before the room answers." };
        static const char* chorus[] = { "Rate: how fast the delay moves.", "Depth: how far it moves.", "Delay: the middle of the delay.", "Feedback: sends the delayed sound round again.", "Mix: the delayed sound against the sound itself." };
        static const char* dist[] = { "Drive: how hard the sound hits the shape.", "Tone: takes the highs off after it.", "Mix: distorted against clean.", "Level: how loud the distorted sound is." };
        static const char* comp[] = { "Thresh: above this level the sound is turned down.", "Ratio: how strongly.", "Attack: how fast it grips.", "Release: how fast it lets go.", "Makeup: gain after the compressor.",
            "Knee: how gradually it begins around the threshold (0: at once).", "Mix: the compressed sound against the sound itself (parallel compression)." };
        static const char* lim[] = { "Gain: pushes the sound into the ceiling.", "Ceiling: nothing comes out louder than this.", "Release: how fast it lets go." };
        static const char* phaser[] = { "Rate: how fast the notches sweep.", "Depth: how far they sweep.", "Centre: the middle of the sweep.", "Feedback: sharpens the peaks.", "Stages: two stages make one notch.", "Mix: the notches are deepest at half." };
        static const char* flanger[] = { "Rate: how fast the comb sweeps.", "Depth: how far it sweeps.", "Delay: the shortest delay; shorter puts the teeth further apart.", "Feedback: sharpens the teeth (below zero: the other set).", "Stereo: how far left and right move apart.", "Mix: the teeth are deepest at half." };
        static const char* gate[] = { "Thresh: the gate opens above this level.", "Attack: how fast it opens.", "Hold: how long it stays open after the sound fell.", "Release: how fast it closes.", "Range: how far down a closed gate turns the sound." };
        static const char* multi[] = { "Thresh: above this level a band is turned down.", "Ratio: how strongly.", "Low: the level of the lows.", "Mid: the level of the mids.", "High: the level of the highs.", "Release: how fast the bands let go." };
        static const char* conv[] = { "Space: the kind of room.", "Length: how long its tail is.", "PreDelay: the gap before the room answers.", "Tone: takes the highs off the room.", "Width: from mono to wide.", "Mix: the room against the sound itself.",
            "Own file: plays the impulse response you loaded instead of the space." };
        static const char* stretchTips[] = { "Stretch: how many times longer.", "Window: short is grainy and rhythmic, long is smooth.", "Pitch: in semitones.", "Spread: from tonal to noisy.", "Octave: adds the sound an octave up.", "Freeze: holds the last seconds for ever.",
                                         "Catch up: after falling this far behind it jumps to what plays now.", "Low cut: nothing below this.", "High cut: nothing above this.", "Width: how different left and right are.", "Mix: the stretched sound against the sound itself." };
        static const char* divided[] = { "Loop: short loops keep the tempo, medium ones chop the groove, long ones slow the rhythm down.", "Speed: 1.5x, 2x or 4x slower.", "Ramp: the speed glides down at the start of every loop, like a tape.", "Tone: takes the highs off the slowed sound.", "Mix: the original against the slowed sound.",
                                         "Fade in: the effect comes in gently at the start of every loop.", "Fade out: the effect fades back at the end of every loop.", "Smooth: low keeps the hits sharp, high avoids clicks in long sounds.", "Band low: nothing under this is slowed.", "Band high: nothing above this is slowed.", "Solo: hear only the slowed band.", "Power: switches DividedTime on and off." };
        static const char* spectralTips[] = { "Fundamental: the level of the lowest partial, the pitch itself.", "Harmonics: the level of all the partials above the fundamental.",
            "Noise: the level of what lies between the harmonics (breath, bow, hiss). All the way down: off.", "Amount: how loud the generated partials are, against the tone that is found.",
            "Mix: the processed sound against the sound itself.", "Output: the level after everything.", "Odd: the level of harmonics 3, 5, 7 ... (all the way down: off).",
            "Even: the level of harmonics 2, 4, 6 ... (all the way down: off; a hollow, clarinet-like sound).", "Tilt odd: makes the higher odd harmonics louder or softer, dB per octave.",
            "Tilt even: makes the higher even harmonics louder or softer, dB per octave.", "Dyn: above the threshold the fundamental gets louder (right) or softer (left) the harder it is played.",
            "Thr: where the dynamics of the fundamental begin.", "Dyn: above the threshold the harmonics get louder (right) or softer (left) the harder it is played.",
            "Thr: where the dynamics of the harmonics begin.", "Dyn: above the threshold the noise gets louder (right) or softer (left) the harder it is played.",
            "Thr: where the dynamics of the noise begin.", "Generator: adds partials on the pitch that was found (a bass you can hear on small speakers).",
            "Odd/even: left only odd generated partials, right only even ones.", "Decay: how fast the generated partials get softer up the series.",
            "Sub: adds a tone an octave below the pitch.", "Fund+: adds a tone on the pitch itself (a fundamental that is missing).", "Partials: how many partials the generator makes.",
            "Pitch: found in the sound (Auto), a fixed note (Manual) or the lowest note that plays on the track (MIDI).", "Note: the pitch when Pitch is Manual.",
            "Stereo: left and right apart, or mid and side apart (M/S).", "Monitor: hear everything (Off), only the processed sound (Wet), only what is added or only what is taken away.",
            "Auto: keeps the processed sound as loud as what came in." };
        const char* const* list = nullptr;
        switch (t) { case 1: list = filter; break; case 2: list = delay; break; case 3: list = reverb; break; case 4: list = chorus; break; case 5: list = dist; break; case 6: list = comp; break;
                     case kFxHalftime: list = divided; break; case 8: list = lim; break; case 9: list = phaser; break; case 10: list = flanger; break; case 11: list = gate; break; case 12: list = multi; break; case 13: list = conv; break; case kFxStretch: list = stretchTips; break; case kFxSpectral: list = spectralTips; break; default: break; }
        return list != nullptr && k >= 0 && k < effectDef (t).numParams ? juce::String (list[k]) + " Right-click: automate." : juce::String();
    }

    void menu (const std::vector<int>& prms, bool canType)
    {
        juce::PopupMenu m;
        if (! little || automate != nullptr) { for (int k : prms) m.addItem (100 + k, "Automate " + juce::String (def (k).name), automate != nullptr); m.addSeparator(); }
 if (learnAdd) { for (int k : prms) learnAdd (m, k, 1000 + 2 * k); m.addSeparator(); }
        for (int k : prms) m.addItem (200 + k, "Default " + juce::String (def (k).name));
        if (canType && prms.size() == 1) m.addItem (300 + prms[0], "Type a value...");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe = juce::Component::SafePointer<FxPanel> (this)] (int id)
        {
            if (safe == nullptr || id < 100) return;
            if (id >= 1000) { if (safe->learnPick) safe->learnPick (id, 1000 + 2 * ((id - 1000) / 2), (id - 1000) / 2); return; }
            const int k = id % 100;
            if (id < 200) { if (safe->automate) safe->automate (k); }
            else if (id < 300) safe->change (k, safe->def (k).def);
            else safe->typeValue (k);
        });
    }
public:
    // the text of a typed value -> the setting (a percentage for the percent settings, "k" for thousands)
    float parseValue (int k, const juce::String& s) const
    {
        float v = s.retainCharacters ("0123456789.-,").replaceCharacter (',', '.').getFloatValue();
        if (s.containsIgnoreCase ("k")) v *= 1000.0f;
        if (fxui::isPercent (def (k))) v /= 100.0f;
        return v;
    }
    void typeValue (int k)
    {
        const Control* c = nullptr;
        for (const auto& x : ctls) if (x.prm == k && x.kind == Kind::Knob) c = &x;
        if (c == nullptr) return;
        typing = std::make_unique<juce::TextEditor>();
        typing->setBounds (valueRect (*c).expanded (2, 2));
        if (little) { typing->setFont (juce::FontOptions (10.5f)); typing->setIndents (1, 1); }
        typing->setJustification (juce::Justification::centred);
        typing->setText (fxui::isPercent (def (k)) ? juce::String (juce::roundToInt (p (k) * 100.0f)) : juce::String (p (k), 2), false);
        const juce::Component::SafePointer<FxPanel> safe (this);
        auto close = [safe] { juce::MessageManager::callAsync ([safe] { if (safe != nullptr) { safe->typing.reset(); safe->repaint(); } }); };
        typing->onReturnKey = [safe, k, close] { if (safe != nullptr && safe->typing != nullptr) safe->change (k, safe->parseValue (k, safe->typing->getText())); close(); };
        typing->onEscapeKey = close;
        typing->onFocusLost = close;
        addAndMakeVisible (*typing);
        typing->selectAll();
        if (isShowing()) typing->grabKeyboardFocus();
    }
private:
    //==============================================================================
    void timerCallback() override
    {
        if (! get || type == 0 || (little && ! isVisible())) return;
        // is sound coming through the effect now? (blocks are still counted up, and the recent slices hold something)
        bool now = false;
        if (type == kFxHalftime)
        {
            if (const HalfScope* s = halfScope ? halfScope() : nullptr)
            {
                const auto t = s->tick.load (std::memory_order_relaxed);
                idle = t == lastTick ? idle + 1 : 0;
                lastTick = t;
                if (t != 0 && idle < 12) for (int i = 0; i < HalfScope::kBins && ! now; ++i) now = s->in[i].load (std::memory_order_relaxed) > 0.002f || s->out[i].load (std::memory_order_relaxed) > 0.002f;
            }
        }
        else if (const FxScope* s = scope ? scope() : nullptr)
        {
            const auto t = s->tick.load (std::memory_order_relaxed);
            idle = t == lastTick ? idle + 1 : 0;
            lastTick = t;
            if (t != 0 && idle < 12) { FxData d; d.s = s; for (int a = 0, n = d.count(); a < n && ! now; ++a) now = d.in (a) > 0.001f || d.out (a) > 0.001f; }
        }
        double h = on() ? 1.0 : 2.0;
        for (int i = 0; i < effectDef (type).numParams; ++i) h = h * 31.0 + (double) p (i);
        h = h * 31.0 + (double) tempo();
        const bool changed = h != shownHash;
        if (changed) { shownHash = h; exampleDirty = true; }
        const bool was = live; live = now;
        bool made = false;
        if (! live && view->wantsExample() && exampleDirty && clock() - lastExample > 0.15) { makeExample(); made = true; }
        if (changed || was != live) repaint();
        else if (live || made || view->animates()) repaint (screen());
    }

    // What the settings do to a few seconds of drums: made with the effect itself
    void makeExample()
    {
        exampleDirty = false;
        lastExample = clock();
        if (example == nullptr) { example = std::make_unique<EffectProcessor>(); example->prepare (44100.0); }
        example->setType (0);
        example->setType (type);
        float prm[kMaxFxParams] {};
        for (int k = 0; k < effectDef (type).numParams; ++k) prm[k] = p (k);
        const int total = (int) (44100.0 * (type == kFxStretch ? 14.0 : 3.2));
        std::vector<float> L (512), R (512);
        juce::Random rnd (71);
        if (type == kFxSpectral)   // a tone with harmonics and breath (a reedy flute line), so the parts can be seen
        {
            static const float notes[] = { 110.0f, 146.83f, 164.81f, 130.81f };
            double ph = 0.0;
            for (int done = 0; done < total; done += 512)
            {
                for (int i = 0; i < 512; ++i)
                {
                    const double t = (done + i) / 44100.0, inNote = std::fmod (t, 0.8);
                    ph += 6.283185307 * notes[(int) (t / 0.8) % 4] / 44100.0;
                    const float s1 = (float) std::sin (ph), c1 = (float) std::cos (ph);
                    float prev = 0.0f, now = s1, sum = 0.0f;
                    for (int m = 1; m <= 16; ++m) { sum += now / (float) m; const float nx = 2.0f * c1 * now - prev; prev = now; now = nx; }
                    const float env = (float) (juce::jmin (1.0, inNote * 25.0) * (1.0 - 0.35 * inNote));
                    const float v = env * (0.22f * sum + 0.05f * (rnd.nextFloat() * 2.0f - 1.0f));
                    L[(size_t) i] = R[(size_t) i] = v;
                }
                example->process (prm, L.data(), R.data(), 512, (double) tempo());
            }
            return;
        }
        for (int done = 0; done < total; done += 512)
        {
            for (int i = 0; i < 512; ++i)
            {
                const double t = (done + i) / 44100.0;
                const double kick = std::fmod (t, 1.0), snare = std::fmod (t + 0.5, 1.0), hat = std::fmod (t, 0.25);
                const float n = rnd.nextFloat() * 2.0f - 1.0f;
                const float v = (float) (0.85 * std::exp (-kick * 11.0) * std::sin (6.283185307 * (48.0 * kick + 3.0 * (1.0 - std::exp (-kick * 35.0)))))
                              + (float) (0.5 * std::exp (-snare * 16.0)) * n + (float) (0.14 * std::exp (-hat * 45.0)) * n + 0.012f * (float) std::sin (6.283185307 * 220.0 * t);
                L[(size_t) i] = R[(size_t) i] = juce::jlimit (-1.0f, 1.0f, v);
            }
            example->process (prm, L.data(), R.data(), 512, (double) tempo());
        }
    }

    int type;
    const bool little;
    bool pictureOp = false;
    fxui::Accent accent;
    std::vector<Control> ctls;
    std::vector<juce::Rectangle<int>> rowCards;
    std::vector<Group> groups;
    std::unique_ptr<FxDisplay> view;
    std::unique_ptr<EffectProcessor> example;
    std::unique_ptr<juce::TextEditor> typing;
    int dragCtl = -1, hover = -1, idle = 0;
    bool dragView = false, live = false, exampleDirty = true;
    float startNorm = 0.0f;
    double shownHash = -1.0, lastExample = 0.0;
    juce::uint32 lastTick = 0;
    juce::Point<float> mouse { -1.0f, -1.0f };
};
inline juce::Rectangle<float> FxDisplay::plot() const { return panel.plot(); }
inline bool FxDisplay::brief() const { return panel.compact(); }
} // namespace tk

#include "FxDisplays.h"
