#pragma once
#include "Engine.h"
#include "LayerModel.h"
#include "SynthSkin.h"

// The rack at the left of the synth page (0.3.192): a card for every layer of the synth (at most five). A card chooses the synth model of its layer, shows the name of
// its sound, and has the mix of the layer: level, balance, on / off and solo (the chosen card also its tuning and effect send). The dashed card adds a layer and asks
// which model it gets. The rack only shows and asks: everything it does goes through the synth panel (one undo step each).
namespace tk
{
namespace rackui
{
// a small picture of what a model does: one line of two cycles
inline juce::Path modelWave (const Instrument& in, juce::Rectangle<float> r)
{
    juce::Path p;
    const int n = juce::jmax (8, (int) r.getWidth());
    const auto* wk = in.engine == 4 ? vaFindKey ("wave") : nullptr;
    const int shape = in.engine == 4 ? (wk != nullptr ? juce::roundToInt (wk->get (in)) : 2) : (int) in.wave;
    const float pos = in.engine == 1 ? in.wtPos : 0.0f;
    for (int i = 0; i <= n; ++i)
    {
        const float x = (float) i / (float) n, t = x * 2.0f, f = t - std::floor (t), w = juce::MathConstants<float>::twoPi * t;
        float v = 0.0f;
        switch (in.engine)
        {
            case 1:  v = 0.72f * std::sin (w) + 0.34f * std::sin (w * (3.0f + std::floor (pos * 4.0f)) + 1.3f) * (0.35f + 0.65f * x); break;
            case 2:  { const float g = x * 5.0f, gf = g - std::floor (g); v = std::sin (gf * 26.0f) * std::pow (std::sin (gf * juce::MathConstants<float>::pi), 2.0f); } break;
            case 3:  v = 0.62f * std::sin (w) + 0.30f * std::sin (2.0f * w) + 0.22f * std::sin (5.0f * w) + 0.12f * std::sin (9.0f * w); break;
            case 7:  v = std::exp (-f * 5.0f) * (0.75f * std::sin (f * juce::MathConstants<float>::twoPi * 3.2f) + 0.3f * std::sin (f * juce::MathConstants<float>::twoPi * 9.5f)); break;   // vowel: a pulse that rings in its formants
            case 8:  v = std::exp (-x * 3.2f) * std::sin (juce::MathConstants<float>::twoPi * (7.0f * x - 4.2f * x * x)); break;   // drum: a kick, its pitch falling
            default:
                v = shape == 0 ? std::sin (w) : shape == 1 ? 1.0f - 4.0f * std::abs (f - 0.5f) : shape == 2 ? 2.0f * f - 1.0f : shape == 3 ? (f < 0.5f ? 0.8f : -0.8f)
                    : std::sin (w * 13.7f) * std::sin (w * 5.3f + 1.0f);
        }
        const float px = r.getX() + x * r.getWidth(), py = r.getCentreY() - juce::jlimit (-1.0f, 1.0f, v) * r.getHeight() * 0.46f;
        if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
    }
    return p;
}
inline Instrument iconSound (int model) { Instrument s; s.type = Instrument::Synth; s.engine = model; s.wave = Instrument::Saw; return s; }
} // namespace rackui

// The tiles a new layer is chosen from
class LayerChooser : public juce::Component
{
public:
    static constexpr int kW = 188, kH = 56, kPad = 8, kHead = 24, kFoot = 20;
    std::function<void (int)> onPick;   // the model (its engine: 0 - 4, 7), or -1: a copy of the shown layer
    static constexpr int kTiles = layers::kModels + 1;
    explicit LayerChooser (int copyOfLayer) : copyN (copyOfLayer) { setSize (2 * kW + 3 * kPad, kHead + ((kTiles + 1) / 2) * (kH + kPad) + kFoot); }
    static int modelOf (int tile) { return tile < layers::kModels ? layers::modelEngine (tile) : -1; }
    juce::Rectangle<int> tile (int i) const { return { kPad + (i % 2) * (kW + kPad), kHead + (i / 2) * (kH + kPad), kW, kH }; }
    void paint (juce::Graphics& g) override
    {
        g.setColour (synfx::ink()); g.setFont (uiFont (13.0f, true));
        g.drawText ("Choose the synth model of the new layer", kPad, 0, getWidth() - 2 * kPad, kHead, juce::Justification::centredLeft);
        static const char* about[] = { "two oscillators, sub, FM", "a table of waves you move through", "a cloud of grains from a sample", "up to 128 sine partials", "virtual analog (the default)", "a voice that sings vowels", "" };
        for (int i = 0; i < kTiles; ++i)
        {
            const auto r = tile (i).toFloat();
            synfx::card (g, r, 8.0f);
            if (i == hover) { g.setColour (synfx::accent (synfx::kSource).b); g.drawRoundedRectangle (r.reduced (1.0f), 8.0f, 2.0f); }
            auto in = tile (i).reduced (10, 6);
            auto icon = in.removeFromLeft (36).withSizeKeepingCentre (34, 20).toFloat();
            const bool copy = i == kTiles - 1;
            g.setColour (synfx::accent (copy ? synfx::kTone : synfx::kSource).a);
            if (! copy) g.strokePath (rackui::modelWave (rackui::iconSound (modelOf (i)), icon), juce::PathStrokeType (1.6f));
            else { g.drawRoundedRectangle (icon.reduced (8.0f, 3.0f).translated (-3.0f, -2.0f), 3.0f, 1.4f); g.drawRoundedRectangle (icon.reduced (8.0f, 3.0f).translated (3.0f, 2.0f), 3.0f, 1.4f); }
            in.removeFromLeft (8);
            g.setColour (synfx::ink()); g.setFont (uiFont (13.0f, true));
            g.drawText (! copy ? juce::String (layers::modelName (modelOf (i))) : "Copy of layer " + juce::String (copyN), in.removeFromTop (in.getHeight() / 2), juce::Justification::bottomLeft);
            g.setColour (synfx::muted()); g.setFont (uiFont (12.5f));
            g.drawFittedText (! copy ? juce::String (about[i]) : juce::String ("the same sound once more"), in, juce::Justification::topLeft, 1, 0.8f);
        }
        g.setColour (synfx::muted()); g.setFont (uiFont (12.5f));
        g.drawText ("The same model may be used more than once - at most five layers.", kPad, getHeight() - kFoot - 2, getWidth() - 2 * kPad, kFoot, juce::Justification::centredLeft);
    }
    void mouseMove (const juce::MouseEvent& e) override { const int i = at (e.getPosition()); if (i != hover) { hover = i; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { if (hover >= 0) { hover = -1; repaint(); } }
    void mouseUp (const juce::MouseEvent& e) override { const int i = at (e.getPosition()); if (i >= 0) pick (i); }
    void pick (int i)
    {
        auto fn = onPick;
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
        if (fn) fn (modelOf (i));
    }

private:
    int at (juce::Point<int> p) const { for (int i = 0; i < kTiles; ++i) if (tile (i).contains (p)) return i; return -1; }
    int copyN = 1, hover = -1;
};

//==============================================================================
class LayerRack : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    enum Kind { None, Card, Model, Power, Solo, Remove, Level, Pan, Tune, Send, Add, Stack };
    struct Hit { juce::Rectangle<int> r; Kind kind = None; int layer = -1; };

    std::function<void (int)> onSelect, onSolo, onAdd, onRemove, onDuplicate;
    std::function<void (int, int)> onModel;                    // layer, model
    std::function<void (int, bool)> onPower;
    std::function<void (int, int, float)> onMix;               // layer, 0 level / 1 balance / 2 tuning / 3 send, value
    std::function<void (juce::Component*)> onStackMenu;

    LayerRack (Song& s, Engine& e) : song (s), engine (e) { setWantsKeyboardFocus (false); startTimerHz (20); }

    void setSynth (int instrument, int selectedLayer) { inst = instrument; sel = selectedLayer; plan(); repaint(); }
    // the height the rack wants in a view this high: that height, or more when even the smallest cards do not fit
    int heightFor (int viewH) const
    {
        const auto* in = host();
        if (in == nullptr) return viewH;
        const int n = layers::count (*in);
        return juce::jmax (viewH, kHead + n * (cardH (2) + kGap) + extraH (2) + (n < layers::kMax ? addMin + kGap : 0) + kFoot);
    }
    void resized() override { plan(); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (synfx::page());
        const auto* in = host();
        if (in == nullptr) return;
        const int n = layers::count (*in);
        const int sk = synfx::skinKind();
        const juce::String cnt = juce::String (n) + " / " + juce::String (layers::kMax);
        if (sk == 4)   // 0.3.243 Console 5: "/// LAYERS" and the count in a small recessed window
        {
            const auto acc = synfx::accent (0).b;
            g.setColour (acc);
            for (int i = 0; i < 3; ++i) { juce::Path p; const float x = 14.0f + (float) i * 6.0f; p.startNewSubPath (x + 4.0f, 8.0f); p.lineTo (x, (float) kHead - 6.0f); g.strokePath (p, juce::PathStrokeType (2.4f)); }
            g.setColour (synfx::ink()); g.setFont (uiFont (15.0f, true).withExtraKerningFactor (0.06f));
            g.drawText ("LAYERS", 40, 3, 90, kHead - 6, juce::Justification::centredLeft);
            const juce::Rectangle<float> w ((float) getWidth() - 62.0f, 6.0f, 48.0f, (float) kHead - 12.0f);
            g.setColour (juce::Colour (0xff1b2026)); g.fillRoundedRectangle (w, 4.0f);
            g.setColour (juce::Colours::white.withAlpha (0.8f)); g.drawRoundedRectangle (w.expanded (0.5f).translated (0.0f, 0.5f), 4.5f, 1.0f);
            g.setColour (acc.brighter (0.3f)); g.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.0f, juce::Font::bold)));
            g.drawText (cnt, w, juce::Justification::centred);
        }
        else if (sk == 5)   // Orbit Desk: "Layers" and the count in a soft pill
        {
            g.setColour (synfx::ink()); g.setFont (uiFont (15.0f, true));
            g.drawText ("Layers", 14, 3, 90, kHead - 6, juce::Justification::centredLeft);
            const juce::Rectangle<float> w ((float) getWidth() - 60.0f, 6.0f, 46.0f, (float) kHead - 12.0f);
            g.setColour (synfx::pal().hi.withAlpha (0.8f)); g.fillRoundedRectangle (w, w.getHeight() * 0.5f);
            g.setColour (synfx::pal().soft); g.drawRoundedRectangle (w.reduced (0.5f), w.getHeight() * 0.5f, 1.0f);
            g.setColour (synfx::accent (0).b); g.setFont (uiFont (12.0f, true)); g.drawText (cnt, w, juce::Justification::centred);
        }
        else
        {
            g.setColour (synfx::ink()); g.setFont (uiFont (13.0f, true));
            g.drawText ("LAYERS", 12, 4, 70, kHead - 8, juce::Justification::centredLeft);
            g.setColour (synfx::muted());
            g.drawText (cnt, 80, 4, 60, kHead - 8, juce::Justification::centredLeft);
        }
        for (const auto& h : hits) if (h.kind == Card) paintCard (g, *in, h.r, h.layer, n);
        int slot = n;
        for (const auto& r : freeBoxes)
        {
            ++slot;
            if (sk == 4)   // an empty slot: a recessed plate with four screws and its number
            {
                const auto f = r.toFloat().reduced (1.0f);
                g.setColour (juce::Colour (0xffe4e3dd)); g.fillRoundedRectangle (f, 6.0f);
                g.setColour (juce::Colours::black.withAlpha (0.08f)); g.fillRoundedRectangle (f.withHeight (3.0f).translated (0.0f, 1.0f).reduced (6.0f, 0.0f), 1.5f);
                g.setColour (synfx::edge()); g.drawRoundedRectangle (f.reduced (0.5f), 6.0f, 1.0f);
                g.setColour (juce::Colours::white.withAlpha (0.8f)); g.drawLine (f.getX() + 6.0f, f.getBottom() + 0.5f, f.getRight() - 6.0f, f.getBottom() + 0.5f, 1.0f);
                for (const auto p : { f.getTopLeft().translated (9.0f, 9.0f), f.getTopRight().translated (-9.0f, 9.0f), f.getBottomLeft().translated (9.0f, -9.0f), f.getBottomRight().translated (-9.0f, -9.0f) }) synfx::screw (g, p, 3.0f);
                g.setColour (synfx::muted().withAlpha (0.85f)); g.setFont (uiFont (11.5f, true).withExtraKerningFactor (0.18f));
                g.drawText ("SLOT " + juce::String (slot) + "  -  EMPTY", r, juce::Justification::centred);
                continue;
            }
            if (sk == 5)
            {
                const auto f = r.toFloat().reduced (1.0f);
                g.setColour (synfx::pal().hi.withAlpha (0.28f)); g.fillRoundedRectangle (f, 16.0f);
                juce::Path p, d; p.addRoundedRectangle (f.reduced (0.7f), 16.0f);
                const float dash[2] = { 4.0f, 5.0f };
                juce::PathStrokeType (1.0f).createDashedStroke (d, p, dash, 2);
                g.setColour (synfx::pal().soft.withMultipliedBrightness (synfx::light() ? 0.92f : 1.2f)); g.fillPath (d);
                g.setColour (synfx::muted().withAlpha (0.7f)); g.setFont (uiFont (12.0f));
                g.drawText ("Free slot " + juce::String (slot), r, juce::Justification::centred);
                continue;
            }
            dashed (g, r.toFloat(), synfx::muted().withAlpha (0.28f));
            g.setColour (synfx::muted().withAlpha (0.8f)); g.setFont (uiFont (12.5f));
            g.drawText ("free (max. 5)", r, juce::Justification::centred);
        }
        for (const auto& h : hits)
        {
            if (h.kind == Add)
            {
                const bool hot = hover.kind == Add;
                if (synfx::skinKind() == 4)   // (Console 5: a raised plate with an orange plus)
                {
                    const auto f = h.r.toFloat().reduced (1.0f);
                    g.setColour (juce::Colours::black.withAlpha (0.14f)); g.fillRoundedRectangle (f.translated (0.0f, 1.5f), 6.0f);
                    g.setGradientFill (juce::ColourGradient (hot ? juce::Colours::white : juce::Colour (0xfffbfaf6), 0.0f, f.getY(), juce::Colour (0xffe8e7e1), 0.0f, f.getBottom(), false)); g.fillRoundedRectangle (f, 6.0f);
                    g.setColour (hot ? synfx::accent (0).b : juce::Colour (0xff9fa09a)); g.drawRoundedRectangle (f.reduced (0.5f), 6.0f, 1.0f);
                }
                else if (synfx::skinKind() == 5)
                {
                    const auto f = h.r.toFloat().reduced (1.0f);
                    g.setColour (synfx::pal().hi.withAlpha (hot ? 0.95f : 0.75f)); g.fillRoundedRectangle (f, 16.0f);
                    g.setColour (synfx::accent (0).b.withAlpha (hot ? 0.8f : 0.45f)); g.drawRoundedRectangle (f.reduced (0.5f), 16.0f, 1.2f);
                }
                else dashed (g, h.r.toFloat(), synfx::accent (synfx::kSource).b.withAlpha (hot ? 0.95f : 0.6f));
                auto r = h.r.reduced (6, 2);
                if (r.getHeight() >= 70)
                {
                    r = r.withSizeKeepingCentre (r.getWidth(), 66);
                    g.setColour (synfx::skinKind() >= 4 ? synfx::accent (0).b : synfx::accent (synfx::kSource).a); g.setFont (uiFont (26.0f, synfx::skinKind() >= 4)); g.drawText ("+", r.removeFromTop (28), juce::Justification::centred);
                    g.setColour (synfx::ink()); g.setFont (uiFont (13.0f, true)); g.drawText ("Add layer", r.removeFromTop (20), juce::Justification::centred);
                    g.setColour (synfx::muted()); g.setFont (uiFont (12.5f)); g.drawText ("then choose the synth model", r, juce::Justification::centred);
                }
                else { g.setColour (synfx::ink()); g.setFont (uiFont (13.0f, true)); g.drawText ("+  Add layer", r, juce::Justification::centred); }
            }
            else if (h.kind == Stack)
            {
                const auto r = h.r.toFloat();
                g.setColour (hover.kind == Stack ? synfx::plate().interpolatedWith (synfx::ink(), 0.1f) : synfx::plate()); g.fillRoundedRectangle (r, 6.0f);
                g.setColour (synfx::edge()); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
                g.setColour (synfx::ink()); g.setFont (uiFont (13.0f, true)); g.drawText ("Stack presets...", h.r, juce::Justification::centred);
            }
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragKind = None;
        const Hit h = at (e.getPosition());
        if (h.kind == None) return;
        if (e.mods.isPopupMenu()) { if (h.layer >= 0) cardMenu (h.layer); return; }
        if (isSlider (h.kind)) { dragKind = h.kind; dragLayer = h.layer; slide (h.kind, h.layer, e.x); return; }
        press (h.kind, h.layer);
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (dragKind != None) slide (dragKind, dragLayer, e.x); }
    void mouseUp (const juce::MouseEvent&) override { dragKind = None; }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const Hit h = at (e.getPosition());
        if (isSlider (h.kind) && onMix) onMix (h.layer, mixOf (h.kind), h.kind == Level || h.kind == Send ? 1.0f : 0.0f);
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        const Hit h = at (e.getPosition());
        if (h.kind != hover.kind || h.layer != hover.layer) { hover = h; repaint(); }
        setMouseCursor (h.kind == None ? juce::MouseCursor::NormalCursor : isSlider (h.kind) ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::PointingHandCursor);
    }
    void mouseExit (const juce::MouseEvent&) override { hover = {}; repaint(); }

    juce::String getTooltip() override
    {
        const auto* in = host();
        if (in == nullptr || dragKind != None) return {};
        const Hit h = at (getMouseXYRelative());
        const bool st = layers::isStack (*in);
        const int k = juce::jmax (0, h.layer);
        switch (h.kind)
        {
            case Card:   return soundName (*in, k) + "  -  click to edit this layer, right-click to duplicate or remove it";
            case Model:  return "The synth model of this layer. Every model can be used by more than one layer. The sound of the model you leave is remembered (Undo brings it back).";
            case Power:  return "Layer on / off";
            case Solo:   return "Solo: only this layer sounds (click again: all layers)";
            case Remove: return "Remove this layer (Undo brings it back)";
            case Level:  return "Level of this layer: " + juce::String (juce::roundToInt (100.0f * (st ? in->lyLevel[k] : 1.0f))) + " % (double-click: 100 %)";
            case Pan:    return "Balance of this layer: " + panText (st ? in->lyPan[k] : 0.0f) + " (double-click: centre)";
            case Tune:   return "Tuning of this layer in semitones (double-click: 0)";
            case Send:   return "How much of this layer goes through the effects of the synth (double-click: all of it)";
            case Add:    return "Add a layer: another sound that plays with the same notes. At most five.";
            case Stack:  return "Presets of a whole stack of layers: the factory ones, your own, and saving this one";
            case None:   break;
        }
        return {};
    }

    // ---- tests
    juce::Rectangle<int> testRect (Kind k, int layer) const { for (const auto& h : hits) if (h.kind == k && (h.layer == layer || k == Add || k == Stack)) return h.r; return {}; }
    int testCards() const { int n = 0; for (const auto& h : hits) n += h.kind == Card ? 1 : 0; return n; }
    bool testClick (Kind k, int layer, float frac = 0.5f)
    {
        const auto r = testRect (k, layer);
        if (r.isEmpty()) return false;
        if (isSlider (k)) slide (k, layer, r.getX() + juce::roundToInt (frac * (float) r.getWidth())); else if (k != Model && k != Add && k != Stack) press (k, layer);
        return true;
    }
    bool testLayoutClean() const   // every box inside the rack, the cards under each other
    {
        const auto me = getLocalBounds();
        int bottom = 0;
        for (const auto& h : hits) { if (! me.contains (h.r) || h.r.getWidth() < 12 || h.r.getHeight() < 10) return false; if (h.kind == Card) { if (h.r.getY() < bottom) return false; bottom = h.r.getBottom(); } }
        return true;
    }

private:
    static constexpr int kHead = 30, kFoot = 40, kGap = 6, addMin = 30;
    static int cardH (int density) { return density == 0 ? 138 : density == 1 ? 106 : 56; }
    static int extraH (int density) { return density == 2 ? 20 : 42; }
    static bool isSlider (Kind k) { return k == Level || k == Pan || k == Tune || k == Send; }
    static int mixOf (Kind k) { return k == Level ? 0 : k == Pan ? 1 : k == Tune ? 2 : 3; }
    static juce::String panText (float p) { const int v = juce::roundToInt (p * 100.0f); return v == 0 ? juce::String ("centre") : juce::String (std::abs (v)) + (v < 0 ? " % left" : " % right"); }
    static juce::String soundName (const Instrument& in, int k) { const auto& s = layers::sound (in, k); return s.name.isEmpty() || s.name == "Synth" ? juce::String ("Init") : s.name; }
    const Instrument* host() const { return inst >= 0 && inst < (int) song.instruments.size() && song.instruments[(size_t) inst].type == Instrument::Synth ? &song.instruments[(size_t) inst] : nullptr; }

    void plan()
    {
        hits.clear(); freeBoxes.clear(); density = 0;
        const auto* in = host();
        if (in == nullptr) return;
        const int n = layers::count (*in), x = 8, w = juce::jmax (60, getWidth() - 14);
        const int chosen = layers::valid (*in, sel), room = getHeight() - kHead - kFoot;
        const bool canAdd = n < layers::kMax && ! layers::isDrum (*in);   // (the drum synth takes no layers)
        auto need = [&] (int d) { return n * (cardH (d) + kGap) + extraH (d) + (canAdd ? (d == 0 ? 74 : addMin) + kGap : 0); };
        while (density < 2 && need (density) > room) ++density;
        int y = kHead;
        for (int k = 0; k < layers::kMax; ++k)
        {
            if (layers::isStack (*in) ? ! layers::used (*in, k) : k != 0) continue;
            const juce::Rectangle<int> c (x, y, w, cardH (density) + (k == chosen ? extraH (density) : 0));
            cardParts (c, k, k == chosen, n);
            hits.push_back ({ c, Card, k });   // (after its parts: the parts win a click)
            y = c.getBottom() + kGap;
        }
        const int bottom = getHeight() - kFoot;
        if (canAdd)
        {
            int free = layers::kMax - n - 1;
            const int left = bottom - y;
            const int addH = juce::jlimit (addMin, 128, left - free * (34 + kGap));
            hits.push_back ({ { x, y, w, juce::jmax (addMin, addH) }, Add, -1 });
            y += juce::jmax (addMin, addH) + kGap;
            while (free > 0 && (bottom - y) / free - kGap < 30) --free;
            if (free > 0)
            {
                const int h = juce::jmin (cardH (0), (bottom - y) / free - kGap);
                for (int i = 0; i < free; ++i) { freeBoxes.push_back ({ x, y, w, h }); y += h + kGap; }
            }
        }
        hits.push_back ({ { x, getHeight() - kFoot + 7, w, 26 }, Stack, -1 });
    }
    void cardParts (juce::Rectangle<int> c, int k, bool chosen, int n)
    {
        auto r = c.reduced (8, 0);
        r.removeFromTop (density == 2 ? 5 : 8);
        auto top = r.removeFromTop (density == 2 ? 22 : 26);
        top.removeFromLeft (28);   // (the number)
        if (n > 1) { hits.push_back ({ top.removeFromRight (18).withSizeKeepingCentre (18, 18), Remove, k }); top.removeFromRight (4); }
        hits.push_back ({ top, Model, k });
        if (density == 2)
        {
            r.removeFromTop (4);
            auto row = r.removeFromTop (18);
            hits.push_back ({ row.removeFromRight (22), Solo, k }); row.removeFromRight (3);
            hits.push_back ({ row.removeFromRight (22), Power, k }); row.removeFromRight (6);
            hits.push_back ({ row.removeFromLeft (row.getWidth() / 2 - 3), Level, k }); row.removeFromLeft (6);
            hits.push_back ({ row, Pan, k });
            if (chosen) { r.removeFromTop (3); auto ex = r.removeFromTop (16); hits.push_back ({ ex.removeFromLeft (ex.getWidth() / 2 - 3).withTrimmedLeft (34), Tune, k }); ex.removeFromLeft (6); hits.push_back ({ ex.withTrimmedLeft (34), Send, k }); }
            return;
        }
        r.removeFromTop (4);
        r.removeFromTop (18);                          // the name
        if (density == 0) r.removeFromTop (32);        // the picture
        r.removeFromTop (2);
        hits.push_back ({ r.removeFromTop (16).withTrimmedLeft (44), Level, k });
        r.removeFromTop (5);
        auto row = r.removeFromTop (20);
        hits.push_back ({ row.removeFromRight (24), Solo, k }); row.removeFromRight (4);
        hits.push_back ({ row.removeFromRight (24), Power, k }); row.removeFromRight (8);
        hits.push_back ({ row.withTrimmedLeft (44), Pan, k });
        if (chosen)
        {
            r.removeFromTop (6); hits.push_back ({ r.removeFromTop (14).withTrimmedLeft (44), Tune, k });
            r.removeFromTop (6); hits.push_back ({ r.removeFromTop (14).withTrimmedLeft (44), Send, k });
        }
    }
    static void dashed (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
    {
        juce::Path p, d; p.addRoundedRectangle (r.reduced (0.7f), 9.0f);
        const float dash[2] = { 5.0f, 4.0f };
        juce::PathStrokeType (1.2f).createDashedStroke (d, p, dash, 2);
        g.setColour (c); g.fillPath (d);
    }
    juce::Rectangle<int> part (Kind k, int layer) const { for (const auto& h : hits) if (h.kind == k && h.layer == layer) return h.r; return {}; }
    void paintCard (juce::Graphics& g, const Instrument& in, juce::Rectangle<int> c, int k, int n) const
    {
        const bool st = layers::isStack (in), chosen = k == layers::valid (in, sel), on = ! st || in.lyMode[k] != 0;
        const auto col = layers::colourOn (k, synfx::light());
        const auto cf = c.toFloat();
        synfx::card (g, cf, 10.0f);
        if (chosen && synfx::skinKind() >= 4)   // (Console 5 / Orbit Desk: the chosen layer is ringed in the orange of the look)
        {
            const auto acc = synfx::accent (0).b;
            g.setColour (acc.withAlpha (0.18f)); g.drawRoundedRectangle (cf.expanded (1.5f), 11.5f, 3.0f);
            g.setColour (acc); g.drawRoundedRectangle (cf.reduced (1.0f), 10.0f, 2.0f);
        }
        else if (chosen) { g.setColour (col); g.drawRoundedRectangle (cf.reduced (1.0f), 10.0f, 2.0f); }
        const float gl = juce::jlimit (0.0f, 1.0f, glow[k]);
        if (gl > 0.01f) { g.setColour (col.withAlpha (gl)); g.fillRoundedRectangle (cf.getX() + 2.0f, cf.getY() + 12.0f, 3.0f, cf.getHeight() - 24.0f, 1.5f); }
        const auto model = part (Model, k);
        const auto badge = juce::Rectangle<int> (c.getX() + 8, model.getCentreY() - 11, 22, 22);
        g.setColour (col.withAlpha (0.22f)); g.fillRoundedRectangle (badge.toFloat(), 5.0f);
        g.setColour (col); g.setFont (uiFont (13.0f, true)); g.drawText (juce::String (st ? layers::ordinal (in, k) : 1), badge, juce::Justification::centred);
        const auto& snd = layers::sound (in, k);
        {   // the box of the model
            const auto m = model.toFloat();
            g.setColour (synfx::light() ? synfx::plate() : synfx::well()); g.fillRoundedRectangle (m, 6.0f);   // (0.3.213: the surfaces of the look, not a dark box on a light page)
            g.setColour (hover.kind == Model && hover.layer == k ? col.withAlpha (0.8f) : synfx::pal().outline); g.drawRoundedRectangle (m.reduced (0.5f), 6.0f, 1.0f);
            auto t = model.reduced (8, 0);
            const auto arrow = t.removeFromRight (10).toFloat();
            juce::Path a; a.addTriangle (arrow.getX(), arrow.getCentreY() - 2.5f, arrow.getRight(), arrow.getCentreY() - 2.5f, arrow.getCentreX(), arrow.getCentreY() + 3.5f);
            g.setColour (synfx::muted()); g.fillPath (a);
            g.setColour (col.withAlpha (on ? 1.0f : 0.45f));
            g.strokePath (rackui::modelWave (snd, t.removeFromLeft (20).withSizeKeepingCentre (18, 12).toFloat()), juce::PathStrokeType (1.4f));
            t.removeFromLeft (6);
            g.setColour (synfx::ink().withAlpha (on ? 1.0f : 0.5f)); g.setFont (uiFont (13.5f, true));
            g.drawFittedText (layers::modelName (snd.engine), t, juce::Justification::centredLeft, 1, 0.8f);
        }
        if (n > 1)
        {
            const auto x = part (Remove, k).toFloat().reduced (5.5f);
            g.setColour (hover.kind == Remove && hover.layer == k ? juce::Colour (0xffff5c7a) : synfx::muted());
            g.drawLine (x.getX(), x.getY(), x.getRight(), x.getBottom(), 1.4f); g.drawLine (x.getRight(), x.getY(), x.getX(), x.getBottom(), 1.4f);
        }
        const float a = on ? 1.0f : 0.4f;
        if (density < 2)
        {
            auto r = c.reduced (10, 0); r.setY (model.getBottom() + 4);
            g.setColour (synfx::ink().withAlpha (a)); g.setFont (uiFont (13.0f));
            g.drawText (soundName (in, k), r.getX(), r.getY(), r.getWidth(), 18, juce::Justification::centredLeft, true);
            if (density == 0) { g.setColour (col.withAlpha (0.9f * a)); g.strokePath (rackui::modelWave (snd, juce::Rectangle<float> ((float) r.getX(), (float) r.getY() + 21.0f, (float) r.getWidth(), 26.0f)), juce::PathStrokeType (1.5f)); }
        }
        auto label = [&] (const char* s, juce::Rectangle<int> box, int w)
        {
            g.setColour (synfx::muted().withAlpha (a)); g.setFont (uiFont (13.5f, true));
            g.drawText (s, box.getX() - w, box.getY() - 2, w - 4, box.getHeight() + 4, juce::Justification::centredLeft);
        };
        const float level = st ? in.lyLevel[k] : 1.0f, pan = st ? in.lyPan[k] : 0.0f;
        {
            const auto r = part (Level, k);
            if (density < 2) label ("LEVEL", r, 44);
            const auto b = r.toFloat().reduced (0.0f, 3.0f);
            g.setColour (synfx::light() ? synfx::plate() : synfx::well()); g.fillRoundedRectangle (b, 4.0f);
            if (level > 0.001f) { g.setColour (col.withAlpha (a)); g.fillRoundedRectangle (b.withWidth (juce::jmax (4.0f, b.getWidth() * level)), 4.0f); }
            g.setColour (synfx::edge()); g.drawRoundedRectangle (b, 4.0f, 1.0f);
        }
        auto thumbBar = [&] (juce::Rectangle<int> r, float at01, float from01)
        {
            const float x0 = (float) r.getX() + 5.0f, x1 = (float) r.getRight() - 5.0f, y = (float) r.getCentreY(), x = x0 + (x1 - x0) * at01, xf = x0 + (x1 - x0) * from01;
            g.setColour (synfx::edge()); g.fillRoundedRectangle (x0, y - 1.0f, x1 - x0, 2.0f, 1.0f);
            if (std::abs (x - xf) > 0.5f) { g.setColour (col.withAlpha (0.8f * a)); g.fillRect (juce::jmin (x, xf), y - 1.0f, std::abs (x - xf), 2.0f); }
            g.setColour (synfx::ink().withAlpha (a)); g.fillEllipse (x - 5.0f, y - 5.0f, 10.0f, 10.0f);
        };
        { const auto r = part (Pan, k); if (density < 2) label ("PAN", r, 44); thumbBar (r, 0.5f + 0.5f * pan, 0.5f); }
        if (chosen)
        {
            const float tune = st ? in.lyTune[k] : 0.0f, send = st ? in.lySend[k] : 1.0f;
            const auto t = part (Tune, k), s = part (Send, k);
            label ("TUNE", t, density < 2 ? 44 : 34); thumbBar (t, 0.5f + tune / 48.0f, 0.5f);
            label ("SEND", s, density < 2 ? 44 : 34); thumbBar (s, send, 0.0f);
            if (std::abs (tune) >= 0.5f) { g.setColour (col); g.setFont (uiFont (11.0f, true)); g.drawText ((tune > 0 ? "+" : "") + juce::String (juce::roundToInt (tune)), tune > 0 ? t.withTrimmedRight (t.getWidth() / 2 + 8) : t.withTrimmedLeft (t.getWidth() / 2 + 8), juce::Justification::centred); }
        }
        auto toggle = [&] (Kind kind, bool lit)
        {
            const auto r = part (kind, k).toFloat();
            g.setColour (lit ? col : synfx::plate()); g.fillRoundedRectangle (r, 5.0f);
            if (hover.kind == kind && hover.layer == k) { g.setColour (synfx::ink().withAlpha (0.6f)); g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f); }
            return r;
        };
        {
            const auto r = toggle (Power, on);
            const auto m = r.getCentre(); const float rad = juce::jmin (r.getWidth(), r.getHeight()) * 0.24f;
            g.setColour (on ? synfx::onLit() : synfx::muted());
            juce::Path p; p.addCentredArc (m.x, m.y + 0.5f, rad, rad, 0.0f, 0.65f, juce::MathConstants<float>::twoPi - 0.65f, true);
            g.strokePath (p, juce::PathStrokeType (1.5f)); g.drawLine (m.x, m.y - rad - 1.0f, m.x, m.y, 1.5f);
        }
        {
            bool solo = st && on && n > 1;
            for (int j = 0; solo && j < layers::kMax; ++j) if (j != k && layers::used (in, j) && in.lyMode[j] != 0) solo = false;
            const auto r = toggle (Solo, solo);
            g.setColour (solo ? synfx::onLit() : synfx::muted()); g.setFont (uiFont (13.5f, true)); g.drawText ("S", r, juce::Justification::centred);
        }
    }
    Hit at (juce::Point<int> p) const { for (const auto& h : hits) if (h.r.expanded (0, isSlider (h.kind) ? 2 : 0).contains (p)) return h; return {}; }
    void slide (Kind k, int layer, int mx)
    {
        const auto r = part (k, layer);
        if (r.isEmpty() || ! onMix) return;
        const float pad = k == Level ? 0.0f : 5.0f;
        const float t = juce::jlimit (0.0f, 1.0f, ((float) (mx - r.getX()) - pad) / juce::jmax (1.0f, (float) r.getWidth() - 2.0f * pad));
        float v = k == Pan ? 2.0f * t - 1.0f : k == Tune ? std::round (48.0f * t - 24.0f) : t;
        if (k == Pan && std::abs (v) < 0.06f) v = 0.0f;
        onMix (layer, mixOf (k), v);
        repaint();
    }
    void press (Kind k, int layer)
    {
        const auto* in = host();
        if (in == nullptr) return;
        if (k == Card) { if (onSelect) onSelect (layer); }
        else if (k == Power) { if (onPower) onPower (layer, layers::isStack (*in) && in->lyMode[juce::jmax (0, layer)] == 0); }
        else if (k == Solo) { if (onSolo) onSolo (layer); }
        else if (k == Remove) { if (onRemove) onRemove (layer); }
        else if (k == Model) modelMenu (layer);
        else if (k == Add) choose();
        else if (k == Stack) { if (onStackMenu) onStackMenu (this); }
    }
    void modelMenu (int layer)
    {
        const auto* in = host();
        if (in == nullptr) return;
        juce::PopupMenu m;
        const int now = layers::sound (*in, layer).engine;
        for (int i = 0; i < layers::kModels; ++i) { const int e = layers::modelEngine (i); m.addItem (e + 1, layers::modelName (e), true, e == now); }
        if (! layers::isStack (*in)) { m.addSeparator(); m.addItem (8 + 1, layers::modelName (8), true, now == 8); }   // (0.3.271: the drum synth is a whole instrument, never a layer of a stack)
        juce::Component::SafePointer<LayerRack> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (part (Model, layer))),
                         [safe, layer] (int r) { if (safe != nullptr && r > 0 && safe->onModel) safe->onModel (layer, r - 1); });
    }
    void cardMenu (int layer)
    {
        const auto* in = host();
        if (in == nullptr) return;
        juce::PopupMenu m;
        m.addItem (1, "Duplicate this layer", layers::count (*in) < layers::kMax);
        m.addItem (2, "Remove this layer", layers::count (*in) > 1);
        m.addItem (3, "Solo", layers::count (*in) > 1);
        juce::Component::SafePointer<LayerRack> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options(), [safe, layer] (int r)
        {
            if (safe == nullptr) return;
            if (r == 1 && safe->onDuplicate) safe->onDuplicate (layer);
            else if (r == 2 && safe->onRemove) safe->onRemove (layer);
            else if (r == 3 && safe->onSolo) safe->onSolo (layer);
        });
    }
    void choose()
    {
        const auto* in = host();
        auto* top = getTopLevelComponent();
        if (in == nullptr || top == nullptr) return;
        auto c = std::make_unique<LayerChooser> (layers::isStack (*in) ? layers::ordinal (*in, layers::valid (*in, sel)) : 1);
        juce::Component::SafePointer<LayerRack> safe (this);
        c->onPick = [safe] (int model) { if (safe != nullptr && safe->onAdd) safe->onAdd (model); };
        auto& box = juce::CallOutBox::launchAsynchronously (std::move (c), top->getLocalArea (this, testRect (Add, -1)), top);
        box.setLookAndFeel (&look);
    }
    void timerCallback() override
    {
        if (! isShowing()) return;
        const auto* in = host();
        Engine::SynthSnap s;
        const bool live = in != nullptr && engine.synthWatch.load() == inst && engine.readSynth (s);
        bool changed = false;
        for (int k = 0; k < layers::kMax; ++k)
        {
            float v = 0.0f;
            if (live && s.voices > 0) v = layers::isStack (*in) ? s.layer[k] : k == 0 ? s.level[0] : 0.0f;
            v = juce::jmax (juce::jlimit (0.0f, 1.0f, v), glow[k] * 0.8f);
            if (v < 0.01f) v = 0.0f;
            if (std::abs (v - glow[k]) > 0.015f || (v == 0.0f && glow[k] != 0.0f)) { glow[k] = v; changed = true; }
        }
        if (changed) repaint();
    }

    Song& song;
    Engine& engine;
    int inst = 0, sel = 0, density = 0;
    std::vector<Hit> hits;
    std::vector<juce::Rectangle<int>> freeBoxes;
    Hit hover;
    Kind dragKind = None; int dragLayer = 0;
    float glow[layers::kMax] {};
    synfx::SynLook look;   // (the call-out of the chooser)
};
} // namespace tk
