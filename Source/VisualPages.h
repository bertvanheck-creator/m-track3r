#pragma once
#include "VisualSynth.h"
#include "FloatWin.h"
#include "Look.h"

// The pages of the Visual synth window (0.3.223): the parts they share, the signal chain rack with its macros, and the modulation page.
// The song timeline, the preset browser and the live decks are in VisualSongPage.h, VisualBrowser.h and VisualLive.h.
namespace tk
{
// A short made-up piece for the checks and the thumbnails: a kick on every beat at 125 bpm, a chord, hi-hats; left and right differ a little.
// `l` / `r` end at time `t`.
inline void visTestAudio (double t, float* l, float* r, int n, double sr, float gain = 1.0f)
{
    for (int i = 0; i < n; ++i)
    {
        const double x = t - (double) (n - 1 - i) / sr;
        if (x < 0.0) { l[i] = r[i] = 0.0f; continue; }
        const double beat = std::fmod (x, 0.48), eighth = std::fmod (x + 0.24, 0.48);
        const double kick = std::sin (6.2831853 * (48.0 * beat + 90.0 * 0.03 * (1.0 - std::exp (-beat / 0.03)))) * std::exp (-beat / 0.12) * 0.7;
        const double chord = 0.09 * (std::sin (6.2831853 * 220.0 * x) + std::sin (6.2831853 * 277.2 * x) + std::sin (6.2831853 * 329.6 * x) * (0.6 + 0.4 * std::sin (x * 4.0)));
        const double noise = std::fmod (std::sin (std::floor (x * sr) * 12.9898) * 43758.5453, 1.0);
        const double hat = noise * std::exp (-eighth / 0.03) * 0.18;
        l[i] = (float) ((kick + chord + hat + 0.07 * std::sin (6.2831853 * 880.0 * x)) * gain);
        r[i] = (float) ((kick + chord + hat * 0.7 + 0.07 * std::sin (6.2831853 * 1318.5 * x + 1.0)) * gain);
    }
}

// The frame a driver arrives at after `seconds` of the made-up piece with these settings (the song plays; it ends just after a beat)
inline VisFrame visTestFrame (const VisualSettings& s, double seconds = 2.9, float gain = 1.0f, bool playing = true)
{
    VisualDriver d;
    std::array<float, VisualDriver::kSamples> l {}, r {};
    const int steps = juce::roundToInt (seconds * 60.0);
    for (int i = 1; i <= steps; ++i)
    {
        const double t = (double) i / 60.0;
        visTestAudio (t, l.data(), r.data(), VisualDriver::kSamples, 44100.0, gain);
        VisTransport tr; tr.playing = playing; tr.bpm = 125.0f; tr.beats = t * 125.0 / 60.0 - (seconds * 125.0 / 60.0 - std::floor (seconds * 125.0 / 60.0)) + 0.03;
        d.advance (s, l.data(), r.data(), 44100.0, 1.0f / 60.0f, tr);
    }
    return d.frame();
}

//==============================================================================
namespace visui
{
inline Theme th() { return Config::get().theme(); }
inline void caption (juce::Graphics& g, const juce::String& text, juce::Rectangle<int> r)
{
    g.setColour (th().accent);
    g.setFont (uiFont (11.5f, true).withExtraKerningFactor (0.1f));
    g.drawText (text.toUpperCase(), r, juce::Justification::centredLeft, true);
}
inline void box (juce::Graphics& g, juce::Rectangle<int> r)
{
    const auto t = th();
    g.setColour (t.panel);
    sqFill (g, r.toFloat(), 8.0f);
    g.setColour (t.border);
    sqDraw (g, r.toFloat().reduced (0.5f), 8.0f);
}
inline float textWidth (const juce::Font& f, const juce::String& s) { return juce::GlyphArrangement::getStringWidth (f, s); }
inline juce::String percent (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; }
inline juce::String signedPercent (float v) { const int p = juce::roundToInt (v * 100.0f); return (p > 0 ? "+" : "") + juce::String (p) + " %"; }
inline juce::String trackLabel (const Song& s, int t)
{
    if (t < 0 || t >= kMaxTracks) return "?";
    return trackTitle (s, t);
}
inline juce::String srcName (const Song& s, int src) { return visSrcName (src, [&s] (int t) { return visui::trackLabel (s, t); }); }
inline juce::String choiceName (int id, int v) { return juce::StringArray::fromTokens (visParams()[(size_t) id].choices, "|", "")[v]; }
inline juce::String valueText (int id, float v)
{
    const auto& p = visParams()[(size_t) id];
    if (p.choices != nullptr) return choiceName (id, juce::roundToInt (v));
    return p.step >= 1.0f ? juce::String (juce::roundToInt (v)) : juce::String (v, 2);
}
// The colour of palette `i` at 0..1 (the formula of the shaders)
inline juce::Colour paletteColour (int i, float t)
{
    const auto& p = vis::palette (i);
    float c[3];
    for (int k = 0; k < 3; ++k) c[k] = juce::jlimit (0.0f, 1.0f, p.a[k] + p.b[k] * std::cos (juce::MathConstants<float>::twoPi * (p.c[k] * t + p.d[k])));
    return juce::Colour::fromFloatRGBA (c[0], c[1], c[2], 1.0f);
}
inline void paletteStrip (juce::Graphics& g, juce::Rectangle<float> r, int pal, float radius)
{
    juce::ColourGradient gr (paletteColour (pal, 0.0f), r.getX(), 0, paletteColour (pal, 1.0f), r.getRight(), 0, false);
    for (int k = 1; k < 8; ++k) gr.addColour (k / 8.0, paletteColour (pal, k / 8.0f));
    g.setGradientFill (gr);
    sqFill (g, r, radius);
}
} // namespace visui

//==============================================================================
// Changes to the look and the rig, used by the pages, the full screen keys and the tests
namespace visact
{
inline void apply (Song& song, const VisualSettings& s) { const juce::ScopedLock sl (song.lock); song.visual = s; }
inline VisualSettings read (Song& song) { const juce::ScopedLock sl (song.lock); return song.visual; }
inline VisualRig readRig (Song& song) { const juce::ScopedLock sl (song.lock); return song.visualRig; }
inline void editRig (Song& song, const std::function<void (VisualRig&)>& fn) { const juce::ScopedLock sl (song.lock); fn (song.visualRig); }
inline void preset (Song& song, int i) { apply (song, visPreset ((i % kNumVisPresets + kNumVisPresets) % kNumVisPresets, read (song))); }
inline void random (Song& song) { auto& r = juce::Random::getSystemRandom(); apply (song, visRandom (r, read (song))); }
inline void randomFilters (Song& song) { auto& r = juce::Random::getSystemRandom(); apply (song, visRandomFilters (r, read (song))); }
inline juce::String filterNames (const VisualSettings& s)
{
    const auto all = juce::StringArray::fromTokens (visParams()[vpFx1].choices, "|", "");
    juce::StringArray on;
    for (int slot = 0; slot < kNumVisFilterSlots; ++slot) if (const int t = s.choice (vpFx1 + slot * 3); t > 0) on.add (all[t]);
    return on.isEmpty() ? juce::String ("Filters off") : on.joinIntoString ("  +  ");
}
inline void stepScene (Song& song, int by)
{
    auto s = read (song);
    const int at = s.choice (vpScene) == kVisCameraScene ? (by > 0 ? -1 : 0) : s.choice (vpScene);   // (from the camera: to the first or the last scene)
    s.set (vpScene, (float) (((at + by) % kNumVisDrawnScenes + kNumVisDrawnScenes) % kNumVisDrawnScenes));
    visResetKnobs (s, 0);
    apply (song, s);
}
inline void nudge (Song& song, int id, float by) { auto s = read (song); s.set (id, s.get (id) + by); apply (song, s); }
// A new look that fades in over `beats` (the picture quality stays)
inline void fadeTo (VisualDirector& d, VisualSettings look, int type = 1, double beats = 2.0)
{
    auto& song = d.getSong();
    const auto old = read (song);
    look.set (vpQuality, old.get (vpQuality));
    if (look == old) return;
    d.remember();
    d.startTransition (old, type, beats);
    apply (song, look);
}
// Adds or removes a link of a setting to a macro
inline void toggleMacroLink (Song& song, int macro, int param)
{
    editRig (song, [&] (VisualRig& r)
    {
        auto& l = r.macros[(size_t) macro].links;
        const auto it = std::find_if (l.begin(), l.end(), [param] (const VisMacroLink& k) { return k.param == param; });
        if (it != l.end()) l.erase (it); else l.push_back ({ param, 0.5f });
    });
}
inline void addRoute (Song& song, int src, int param)
{
    editRig (song, [&] (VisualRig& r)
    {
        if ((int) r.routes.size() >= kVisMaxRoutes) return;
        VisRoute rt;
        rt.src = src; rt.param = param;
        rt.amount = visSrcIsPulse (src) ? 0.25f : 0.3f;
        rt.attack = 0.0f; rt.release = visSrcIsPulse (src) ? 250.0f : 180.0f;
        rt.mode = visModulatable (param) ? 0 : 1;
        r.routes.push_back (rt);
    });
}
} // namespace visact

//==============================================================================
// Small pills to choose one of a few things (the transitions, lengths, formats)
class VisChips : public juce::Component, public juce::SettableTooltipClient
{
public:
    static constexpr int kRowH = 28;
    explicit VisChips (const juce::StringArray& items = {}) : names (items) {}
    bool wraps = false;   // more rows when they do not fit beside each other (each kRowH high)
    int heightFor (int width) const { int x = 0, rows = 1; for (auto& n : names) { const int w = pillW (n); if (x > 0 && x + w > width) { x = 0; ++rows; } x += w + kGap; } return rows * kRowH - 2; }
    void setItems (const juce::StringArray& items) { names = items; repaint(); }
    void setSelected (int i) { if (i != sel) { sel = i; repaint(); } }
    int getSelected() const { return sel; }
    std::function<void (int)> onChange;
    int wantedWidth() const { int w = 0; for (auto& n : names) w += pillW (n) + kGap; return w; }

    void paint (juce::Graphics& g) override
    {
        const auto t = visui::th();
        g.setFont (uiFont (12.5f));
        for (int i = 0; i < names.size(); ++i)
        {
            const auto r = pill (i).toFloat().reduced (0.0f, 0.5f);
            const bool on = i == sel, hot = i == hover;
            g.setColour (on ? t.accent : hot ? t.raised : t.field);
            sqFill (g, r, r.getHeight() * 0.5f);
            if (! on) { g.setColour (t.border); sqDraw (g, r.reduced (0.5f), r.getHeight() * 0.5f); }
            g.setColour (on ? t.accentText : t.text.withAlpha (isEnabled() ? 0.9f : 0.4f));
            g.drawText (names[i], r, juce::Justification::centred);
        }
    }
    void mouseMove (const juce::MouseEvent& e) override { const int h = at (e.getPosition()); if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = at (e.getPosition());
        if (i < 0 || ! isEnabled()) return;
        sel = i; repaint();
        if (onChange) onChange (i);
    }

private:
    static constexpr int kGap = 8;
    int pillW (const juce::String& s) const { return juce::roundToInt (visui::textWidth (uiFont (12.5f), s)) + 26; }
    juce::Rectangle<int> pill (int index) const
    {
        int x = 0, y = 0;
        for (int i = 0; i < names.size(); ++i)
        {
            const int w = pillW (names[i]);
            if (wraps && x > 0 && x + w > getWidth()) { x = 0; y += kRowH; }
            if (i == index) return { x, y, w, wraps ? kRowH - 2 : getHeight() };
            x += w + kGap;
        }
        return {};
    }
    int at (juce::Point<int> p) const { for (int i = 0; i < names.size(); ++i) if (pill (i).contains (p)) return i; return -1; }
    juce::StringArray names;
    int sel = 0, hover = -1;
};

//==============================================================================
// Thumbnails of looks, drawn once by the graphics card (stills; the big picture shows them moving) and kept for as long as the program runs
class VisThumbs : public juce::ChangeBroadcaster
{
public:
    static VisThumbs& get() { static VisThumbs t; return t; }
    static constexpr int kW = 320, kH = 180;

    static juce::String keyOf (const VisualSettings& s)
    {
        juce::uint64 h = 1469598103934665603ull;
        for (int i = 0; i < kNumVisParams; ++i)
        {
            if (i == vpQuality) continue;
            juce::uint32 b; const float f = s.v[(size_t) i]; std::memcpy (&b, &f, 4);
            h = (h ^ b) * 1099511628211ull;
        }
        return juce::String::toHexString ((juce::int64) h);
    }
    // The thumbnail of a look (an empty picture until it is drawn; a change message says when)
    juce::Image of (const VisualSettings& look)
    {
        const auto key = keyOf (look);
        if (const auto it = done.find (key); it != done.end()) return it->second;
        for (auto& q : queue) if (q.first == key) return {};
        auto s = look;
        s.set (vpQuality, 2.0f);
        queue.push_back ({ key, s });
        return {};
    }
    bool has (const VisualSettings& look) const { return done.count (keyOf (look)) != 0; }
    int waiting() const { return (int) queue.size() + (busy ? 1 : 0); }
    int ready() const { return (int) done.size(); }

    // Message thread (the window's timer): hands a few to `view` to draw
    void pump (VisualView& view)
    {
        if (busy && juce::Time::getMillisecondCounter() - busySince > 15000) busy = false;   // (a view that went away does not answer)
        if (busy || queue.empty() || ! view.isShowing() || view.getError().isNotEmpty()) return;
        busy = true;
        busySince = juce::Time::getMillisecondCounter();
        std::vector<VisFrame> frames;
        std::vector<juce::String> keys;
        while (! queue.empty() && frames.size() < 4)
        {
            frames.push_back (visTestFrame (queue.front().second, 1.6));
            keys.push_back (queue.front().first);
            queue.erase (queue.begin());
        }
        view.capture (frames, kW, kH, 16, [this, keys] (std::vector<juce::Image> pics)
        {
            busy = false;
            for (size_t i = 0; i < keys.size() && i < pics.size(); ++i) if (pics[i].isValid()) done[keys[i]] = pics[i];
            sendChangeMessage();
        });
    }

private:
    std::map<juce::String, juce::Image> done;
    std::vector<std::pair<juce::String, VisualSettings>> queue;
    bool busy = false;
    juce::uint32 busySince = 0;
};

// Draws a thumbnail (cut to fill `r`), or a dark placeholder while it is being made
inline void visDrawThumb (juce::Graphics& g, const juce::Image& img, juce::Rectangle<float> r, float radius)
{
    juce::Graphics::ScopedSaveState ss (g);
    juce::Path clip; sqAdd (clip, r, radius);
    g.reduceClipRegion (clip);
    g.setColour (juce::Colour (0xff05070c));
    g.fillRect (r);
    if (img.isValid())
    {
        const float s = juce::jmax (r.getWidth() / (float) img.getWidth(), r.getHeight() / (float) img.getHeight());
        const float w = img.getWidth() * s, h = img.getHeight() * s;
        g.drawImage (img, juce::Rectangle<float> (r.getCentreX() - w * 0.5f, r.getCentreY() - h * 0.5f, w, h), juce::RectanglePlacement::stretchToFit);
    }
}

//==============================================================================
// A slider that leaves the right mouse button to the window (the menu of a setting) instead of moving
struct VisSlider : public juce::Slider
{
    std::function<void()> onMenu;
    void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu()) { if (onMenu) onMenu(); return; } juce::Slider::mouseDown (e); }
    void mouseDrag (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) juce::Slider::mouseDrag (e); }
    void mouseUp (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) juce::Slider::mouseUp (e); }
};

//==============================================================================
// The settings, one row each, under a caption per group. Shows a part of them (one block of the rack) or all; a light band on a slider shows
// how far the macros and the routes move it, a tag under it names the routes; a source dropped on a row makes a route.
class VisualControls : public juce::Component, public juce::DragAndDropTarget
{
public:
    static constexpr int kRow = 27, kCaption = 30, kLabelW = 118, kTag = 19;

    explicit VisualControls (Song& s) : song (s)
    {
        for (int i = 0; i < kNumVisParams; ++i)
        {
            const auto& p = visParams()[(size_t) i];
            auto& label = labels[(size_t) i];
            label.setText (p.name, juce::dontSendNotification);
            label.setFont (uiFont (12.5f));
            label.setMinimumHorizontalScale (0.8f);
            label.setTooltip (p.tip);
            label.addMouseListener (this, false);
            addAndMakeVisible (label);
            if (p.choices != nullptr)
            {
                auto box = std::make_unique<juce::ComboBox>();
                const auto items = juce::StringArray::fromTokens (p.choices, "|", "");
                if (i == vpScene || i == vpLayer2 || i == vpLayer3)
                {   // the camera is listed first (its number is the last one, so that songs keep their scenes)
                    const int off = i == vpScene ? 0 : 1;
                    if (off == 1) box->addItem (items[0], 1);
                    box->addItem (items[items.size() - 1], items.size());
                    box->addSeparator();
                    for (int n = off; n < items.size() - 1; ++n) box->addItem (items[n], n + 1);
                }
                else if (i == vpBlend || i == vpBlend3)
                    for (int n = 0; n < items.size(); ++n)
                    {
                        if (const auto* group = visBlendGroupAt (n)) box->addSectionHeading (group);
                        box->addItem (items[n], n + 1);
                    }
                else box->addItemList (items, 1);
                box->setTooltip (p.tip);
                box->setWantsKeyboardFocus (false);
                box->onChange = [this, i] { if (auto* b = boxes[(size_t) i].get()) change (i, (float) (b->getSelectedId() - 1)); };
                addAndMakeVisible (*box);
                boxes[(size_t) i] = std::move (box);
            }
            else
            {
                auto sl = std::make_unique<VisSlider>();
                sl->setSliderStyle (juce::Slider::LinearHorizontal);
                sl->setRange (p.lo, p.hi, p.step);
                if (i == vpSpeed || i == vpZoom) sl->setSkewFactorFromMidPoint (1.0);
                sl->setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 20);
                const int decimals = p.step >= 1.0f ? 0 : p.step >= 0.01f ? 2 : 3;
                sl->textFromValueFunction = [decimals] (double v) { return decimals == 0 ? juce::String (juce::roundToInt (v)) : juce::String (std::abs (v) < 0.0005 ? 0.0 : v, decimals); };
                sl->updateText();
                sl->setDoubleClickReturnValue (true, p.def);
                sl->setTooltip (juce::String (p.tip) + (juce::String (p.tip).isEmpty() ? "" : ". ") + "Double-click: back to normal. Right-click: macros and routes");
                sl->setWantsKeyboardFocus (false);
                sl->setScrollWheelEnabled (false);   // (the wheel scrolls the list of settings)
                sl->onValueChange = [this, i] { if (auto* x = sliders[(size_t) i].get()) change (i, (float) x->getValue()); };
                sl->onMenu = [this, i] { if (onMenu) onMenu (i); };
                addAndMakeVisible (*sl);
                sliders[(size_t) i] = std::move (sl);
            }
        }
        for (int i = 0; i < kNumVisParams; ++i) visible.push_back (i);
        sync (true);
    }

    std::function<void()> onChange;
    std::function<void (int)> onMenu;                 // right-click on a setting
    std::function<void (int, int)> onDropSource;      // (source, setting)
    bool showTags = false;

    void setParams (std::vector<int> ids)
    {
        visible = std::move (ids);
        for (int i = 0; i < kNumVisParams; ++i)
        {
            const bool on = std::find (visible.begin(), visible.end(), i) != visible.end();
            labels[(size_t) i].setVisible (on);
            control (i)->setVisible (on);
        }
        resized();
        repaint();
    }
    // The routes as tags under the settings they move (empty: none)
    void setTags (const std::array<juce::String, kNumVisParams>& t)
    {
        if (t == tags) return;
        tags = t;
        if (auto* p = getParentComponent()) p->resized();
        resized();
        repaint();
    }
    void setModulated (const VisualSettings& m) { if (m != modulated) { modulated = m; repaint(); } }

    // Shows what the song holds (it may have been changed by a preset, the full screen keys, undo or loading a song)
    void sync (bool all = false)
    {
        VisualSettings now;
        { const juce::ScopedLock sl (song.lock); now = song.visual; }
        for (int i = 0; i < kNumVisParams; ++i)
        {
            if (! all && now.get (i) == shown.get (i)) continue;
            if (auto* b = boxes[(size_t) i].get())
            {
                b->setSelectedId (now.choice (i) + 1, juce::dontSendNotification);
                if (i == vpBlend || i == vpBlend3)
                    b->setTooltip (visui::choiceName (i, now.choice (i)) + ": " + visBlendTip (now.choice (i)) + (visBlendMorphs (now.choice (i)) ? ". The mix goes from the scene under it (0) to this layer (1)" : ""));
            }
            if (auto* x = sliders[(size_t) i].get()) x->setValue (now.get (i), juce::dontSendNotification);
        }
        shown = now;
        // what does nothing at the moment is greyed
        const bool layered = now.choice (vpLayer2) > 0;
        for (int i : { (int) vpMix, (int) vpBlend, (int) vpMask2, (int) vpPalette2 }) { labels[(size_t) i].setEnabled (layered); control (i)->setEnabled (layered); }
        const bool third = now.choice (vpLayer3) > 0;
        for (int i : { (int) vpMix3, (int) vpBlend3, (int) vpMask3, (int) vpPalette3 }) { labels[(size_t) i].setEnabled (third); control (i)->setEnabled (third); }
        for (int layer = 0; layer < 3; ++layer)
        {
            const int scene = visLayerScene (now, layer);
            for (int k = 0; k < 4; ++k)
            {
                const int id = vpKnobA1 + layer * 4 + k;
                const juce::String name = scene < 0 ? juce::String (visParams()[(size_t) id].name) : juce::String (visSceneKnobName (scene, k));
                if (labels[(size_t) id].getText() != name)
                {
                    labels[(size_t) id].setText (name, juce::dontSendNotification);
                    const auto tip = scene < 0 ? juce::String (visParams()[(size_t) id].tip)
                                               : name + " of the scene " + visui::choiceName (vpScene, scene) + ". The middle is the scene as it was made";
                    labels[(size_t) id].setTooltip (tip);
                    sliders[(size_t) id]->setTooltip (tip + ". Double-click: back to the middle. Right-click: macros and routes");
                }
                labels[(size_t) id].setEnabled (scene >= 0); control (id)->setEnabled (scene >= 0);
            }
        }
        const bool camera = now.choice (vpScene) == kVisCameraScene || now.choice (vpLayer2) == kVisCameraScene + 1 || now.choice (vpLayer3) == kVisCameraScene + 1;
        for (int i : { (int) vpCamStyle, (int) vpCamMirror }) { labels[(size_t) i].setEnabled (camera); control (i)->setEnabled (camera); }
        for (int slot = 0; slot < kNumVisFilterSlots; ++slot)
        {
            const bool used = now.choice (vpFx1 + slot * 3) > 0;
            for (int i : { vpFx1Amt + slot * 3, vpFx1Beat + slot * 3 }) { labels[(size_t) i].setEnabled (used); control (i)->setEnabled (used); }
        }
    }
    juce::Component* control (int i) const { return boxes[(size_t) i] != nullptr ? (juce::Component*) boxes[(size_t) i].get() : sliders[(size_t) i].get(); }
    const VisualSettings& getShown() const { return shown; }

    int wantedHeight() const
    {
        int h = 6; juce::String group;
        for (int i : visible)
        {
            const auto& p = visParams()[(size_t) i];
            if (! visIsKnob (i) && group != p.group) { group = p.group; h += kCaption; }
            h += kRow + (showTags && tags[(size_t) i].isNotEmpty() ? kTag : 0);
        }
        return h + 8;
    }
    void resized() override
    {
        int y = 6; juce::String group; captions.clear(); rowY.fill (-1);
        for (int i : visible)
        {
            const auto& p = visParams()[(size_t) i];
            if (! visIsKnob (i) && group != p.group) { group = p.group; captions.push_back ({ group, y }); y += kCaption; }
            rowY[(size_t) i] = y;
            labels[(size_t) i].setBounds (6, y + 1, kLabelW, kRow - 3);
            control (i)->setBounds (6 + kLabelW, y + 2, juce::jmax (60, getWidth() - kLabelW - 14), kRow - 5);
            y += kRow + (showTags && tags[(size_t) i].isNotEmpty() ? kTag : 0);
        }
    }
    void paint (juce::Graphics& g) override
    {
        const auto th = visui::th();
        for (const auto& c : captions)
        {
            visui::caption (g, c.first, { 8, c.second + 8, getWidth() - 16, 16 });
            g.setColour (th.border);
            g.fillRect (8, c.second + 26, getWidth() - 16, 1);
        }
    }
    void paintOverChildren (juce::Graphics& g) override
    {
        const auto th = visui::th();
        for (int i : visible)
        {
            auto* sl = sliders[(size_t) i].get();
            if (sl == nullptr || ! sl->isVisible()) continue;
            // the band: from where the slider stands to where the macros and routes have it now
            const float from = shown.get (i), to = modulated.get (i);
            const auto& p = visParams()[(size_t) i];
            if (std::abs (to - from) > (p.hi - p.lo) * 0.004f)
            {
                const auto b = sl->getBounds();
                const float x0 = (float) b.getX() + 8.0f, x1 = (float) b.getRight() - 48.0f - 10.0f;
                const float a = x0 + (x1 - x0) * (float) sl->valueToProportionOfLength (juce::jlimit (p.lo, p.hi, from));
                const float z = x0 + (x1 - x0) * (float) sl->valueToProportionOfLength (juce::jlimit (p.lo, p.hi, to));
                g.setColour (th.accent.withAlpha (0.38f));
                g.fillRoundedRectangle (juce::jmin (a, z), (float) b.getCentreY() - 3.5f, juce::jmax (3.0f, std::abs (z - a)), 7.0f, 3.5f);
            }
            if (showTags && tags[(size_t) i].isNotEmpty() && rowY[(size_t) i] >= 0)
            {
                g.setFont (uiFont (11.0f));
                int x = 6 + kLabelW;
                for (auto& t : juce::StringArray::fromTokens (tags[(size_t) i], "\n", ""))
                {
                    const int w = juce::roundToInt (visui::textWidth (uiFont (11.0f), t)) + 14;
                    const auto r = juce::Rectangle<float> ((float) x, (float) rowY[(size_t) i] + kRow - 2.0f, (float) w, 16.0f);
                    g.setColour (th.accent.withAlpha (0.14f)); sqFill (g, r, 4.0f);
                    g.setColour (th.accent.withAlpha (0.7f)); sqDraw (g, r.reduced (0.5f), 4.0f);
                    g.setColour (th.accent.brighter (0.3f)); g.drawText (t, r, juce::Justification::centred);
                    x += w + 6;
                }
            }
        }
        if (dropRow >= 0 && rowY[(size_t) dropRow] >= 0)
        {
            g.setColour (th.accent.withAlpha (visModulatable (dropRow) ? 0.9f : 0.3f));
            g.drawRoundedRectangle (juce::Rectangle<float> (3.0f, (float) rowY[(size_t) dropRow], (float) getWidth() - 6.0f, (float) kRow).reduced (0.5f), 5.0f, 1.5f);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu()) return;
        for (int i = 0; i < kNumVisParams; ++i)
            if (e.eventComponent == &labels[(size_t) i]) { if (onMenu) onMenu (i); return; }
    }

    // ---- a source dragged from the modulation page
    bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.toString().startsWith ("vissrc:"); }
    void itemDragMove (const SourceDetails& d) override { const int r = rowAt (d.localPosition.y); if (r != dropRow) { dropRow = r; repaint(); } }
    void itemDragExit (const SourceDetails&) override { dropRow = -1; repaint(); }
    void itemDropped (const SourceDetails& d) override
    {
        const int r = rowAt (d.localPosition.y);
        dropRow = -1;
        repaint();
        if (r >= 0 && visModulatable (r) && onDropSource) onDropSource (d.description.toString().fromFirstOccurrenceOf (":", false, false).getIntValue(), r);
    }
    int rowAt (int y) const
    {
        for (int i : visible) if (rowY[(size_t) i] >= 0 && y >= rowY[(size_t) i] && y < rowY[(size_t) i] + kRow + (showTags && tags[(size_t) i].isNotEmpty() ? kTag : 0)) return i;
        return -1;
    }

private:
    void change (int i, float value)
    {
        {
            const juce::ScopedLock sl (song.lock);
            const int before = song.visual.choice (i);
            song.visual.set (i, value);
            if ((i == vpScene || i == vpLayer2 || i == vpLayer3) && song.visual.choice (i) != before)
                visResetKnobs (song.visual, i == vpScene ? 0 : i == vpLayer2 ? 1 : 2);
        }
        sync();
        if (onChange) onChange();
    }

    Song& song;
    VisualSettings shown, modulated;
    std::vector<int> visible;
    std::array<juce::Label, kNumVisParams> labels;
    std::array<std::unique_ptr<juce::ComboBox>, kNumVisParams> boxes;
    std::array<std::unique_ptr<VisSlider>, kNumVisParams> sliders;
    std::array<juce::String, kNumVisParams> tags;
    std::array<int, kNumVisParams> rowY {};
    std::vector<std::pair<juce::String, int>> captions;
    int dropRow = -1;
};

// The menu of a setting (right-click): put it on a macro, let a sound move it, or set it back
inline void visSettingMenu (VisualDirector& d, int param, juce::Component* near, std::function<void()> changed)
{
    auto& song = d.getSong();
    const auto rig = visact::readRig (song);
    juce::PopupMenu m, macros, srcs;
    m.addSectionHeader (visParamName (param, visact::read (song)));
    if (visModulatable (param))
    {
        for (int i = 0; i < kVisMacros; ++i)
        {
            const auto& l = rig.macros[(size_t) i].links;
            const bool on = std::find_if (l.begin(), l.end(), [param] (const VisMacroLink& k) { return k.param == param; }) != l.end();
            macros.addItem (100 + i, rig.macros[(size_t) i].name, true, on);
        }
        m.addSubMenu ("Macro", macros);
    }
    if (visSteppable (param))
    {
        juce::PopupMenu tracks;
        for (int t = 0; t < song.numTracks; ++t) if (! song.tracks[t].joined) tracks.addItem (1000 + t, visui::trackLabel (song, t));
        if (visModulatable (param)) srcs.addSubMenu ("A track of the song", tracks);
        for (int s = kVisSrcBass; s < kVisSrcEnd; ++s)
            if (visModulatable (param) || visSrcIsPulse (s)) srcs.addItem (2000 + s, visSrcName (s));
        m.addSubMenu (visModulatable (param) ? "Moved by (a new route)" : "Steps on (a new route)", srcs);
    }
    m.addSeparator();
    m.addItem (1, "Back to normal (" + visui::valueText (param, visParams()[(size_t) param].def) + ")");
    juce::Component::SafePointer<juce::Component> sp (near);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (near), [&d, &song, param, changed, sp] (int r)
    {
        if (r == 1) { visact::nudge (song, param, visParams()[(size_t) param].def - visact::read (song).get (param)); }
        else if (r >= 100 && r < 100 + kVisMacros) visact::toggleMacroLink (song, r - 100, param);
        else if (r >= 1000 && r < 1000 + kMaxTracks) visact::addRoute (song, kVisSrcTrack + r - 1000, param);
        else if (r >= 2000 + kVisSrcBass && r < 2000 + kVisSrcEnd) visact::addRoute (song, r - 2000, param);
        else return;
        juce::ignoreUnused (d);
        if (changed) changed();
    });
}

//==============================================================================
// A page of the window. The window puts the one picture where the page wants it.
class VisPage : public juce::Component
{
public:
    explicit VisPage (VisualDirector& d) : director (d) {}
    virtual juce::Rectangle<int> previewArea() const = 0;
    virtual VisualView::Show previewShow() const { return VisualView::Output; }
    virtual void tick() {}                                     // about 15 times a second while it is shown
    virtual void shownNow() {}                                 // the page came to the front
    virtual bool pageKey (const juce::KeyPress&) { return false; }
    virtual void placeTiles (VisualView&) {}
    void paint (juce::Graphics& g) override { g.fillAll (visui::th().window); }
protected:
    Song& song() { return director.getSong(); }
    VisualDirector& director;
};

//==============================================================================
// The blocks of the rack: the picture from its sources to the screen, as the synth rack shows a sound
struct VisBlock { const char* title; const char* group; std::vector<int> params; int kind; };   // kind: 0 settings, 1 text, 2 colour (swatches), 3 scene, 4 morph
inline const std::vector<VisBlock>& visBlocks()
{
    static const std::vector<VisBlock> b {
        { "Scene A", "Sources", { vpScene, vpKnobA1, vpKnobA2, vpKnobA3, vpKnobA4, vpAuto, vpCamStyle, vpCamMirror }, 3 },
        { "Scenes B + C", "Sources", { vpLayer2, vpKnobB1, vpKnobB2, vpKnobB3, vpKnobB4, vpMix, vpBlend, vpMask2, vpPalette2, vpLayer3, vpKnobC1, vpKnobC2, vpKnobC3, vpKnobC4, vpMix3, vpBlend3, vpMask3, vpPalette3 }, 3 },
        { "Morph", "Sources", {}, 4 },
        { "Text", "Sources", {}, 1 },
        { "Shape", "Shape & motion", { vpDetail, vpWarp, vpMirrorX, vpMirrorY, vpKaleido, vpTile, vpPixel, vpTwist, vpFisheye }, 0 },
        { "Motion", "Shape & motion", { vpSpeed, vpZoom, vpRotate, vpSpin, vpDriftX, vpDriftY }, 0 },
        { "Colour", "Shape & motion", { vpHue, vpHueCycle, vpSat, vpBright, vpContrast, vpPosterize, vpInvert }, 2 },
        { "Echo", "Shape & motion", { vpTrails, vpEchoZoom, vpEchoRotate, vpEchoHue }, 0 },
        { "Light & film", "Finish & filters", { vpGlow, vpStreaks, vpStreakShape, vpRays, vpFilm, vpGrade }, 0 },
        { "Atmosphere", "Finish & filters", { vpMist, vpDust, vpFocus, vpFocusShape }, 0 },
        { "Finish", "Finish & filters", { vpChroma, vpScanlines, vpGrain, vpVignette, vpGlitch, vpEdges }, 0 },
        { "Filter 1", "Finish & filters", { vpFx1, vpFx1Amt, vpFx1Beat }, 0 },
        { "Filter 2", "Finish & filters", { vpFx2, vpFx2Amt, vpFx2Beat }, 0 },
        { "Filter 3", "Finish & filters", { vpFx3, vpFx3Amt, vpFx3Beat }, 0 },
        { "Sound", "Finish & filters", { vpReact, vpSmooth, vpPunch, vpFlash, vpStrobe, vpBeatSync, vpQuality }, 0 },
    };
    return b;
}
enum VisBlockId { vbSceneA = 0, vbScenesBC, vbMorph, vbText, vbShape, vbMotion, vbColour, vbEcho, vbLight, vbAtmosphere, vbFinish, vbFilter1, vbFilter2, vbFilter3, vbSound };   // (their places in visBlocks)
inline bool visBlockActive (int b, const VisualSettings& s, const VisualRig& rig)
{
    switch (b)
    {
        case vbScenesBC: return s.choice (vpLayer2) > 0 || s.choice (vpLayer3) > 0;
        case vbText: return rig.text.on;
        case vbAtmosphere: return s.get (vpMist) > 0.0f || s.get (vpDust) > 0.0f || s.get (vpFocus) > 0.0f;
        case vbFilter1: case vbFilter2: case vbFilter3: return s.choice (vpFx1 + (b - vbFilter1) * 3) > 0;
        default: return true;
    }
}
inline juce::String visBlockSummary (int b, const VisualSettings& s, const VisualRig& rig)
{
    using namespace visui;
    switch (b)
    {
        case vbSceneA: return choiceName (vpScene, s.choice (vpScene)) + (s.choice (vpAuto) > 0 ? visDot() + choiceName (vpAuto, s.choice (vpAuto)).toLowerCase() : juce::String());
        case vbMorph: return {};   // (VisRackList::update gives it)
        case vbScenesBC:
        {
            juce::StringArray on;
            if (s.choice (vpLayer2) > 0) on.add (choiceName (vpLayer2, s.choice (vpLayer2)) + (s.choice (vpLayer3) > 0 ? juce::String() : visDot() + choiceName (vpBlend, s.choice (vpBlend)) + " " + percent (s.get (vpMix))));
            if (s.choice (vpLayer3) > 0) on.add (choiceName (vpLayer3, s.choice (vpLayer3)));
            return on.isEmpty() ? juce::String ("Off") : on.joinIntoString ("  +  ");
        }
        case vbText: return rig.text.on ? (rig.text.title.isNotEmpty() ? rig.text.title : rig.text.artist) + visDot() + juce::StringArray::fromTokens (TK_VIS_TEXT_SHOWN, "|", "")[rig.text.shown].toLowerCase() : juce::String ("Off");
        case vbColour: return choiceName (vpPalette, s.choice (vpPalette)) + visDot() + "hue cycle " + juce::String (s.get (vpHueCycle), 2);
        case vbFilter1: case vbFilter2: case vbFilter3:
        {
            const int slot = b - vbFilter1;
            return s.choice (vpFx1 + slot * 3) == 0 ? juce::String ("Off") : choiceName (vpFx1, s.choice (vpFx1 + slot * 3)) + visDot() + percent (s.get (vpFx1Amt + slot * 3));
        }
        default: break;
    }
    juce::StringArray parts;
    for (int id : visBlocks()[(size_t) b].params)
        if (s.get (id) != visParams()[(size_t) id].def && parts.size() < 2) parts.add (juce::String (visParams()[(size_t) id].name) + " " + valueText (id, s.get (id)));
    if (parts.isEmpty())
        for (int id : visBlocks()[(size_t) b].params) if (parts.size() < 2) parts.add (juce::String (visParams()[(size_t) id].name) + " " + valueText (id, s.get (id)));
    return parts.joinIntoString (visDot());
}

// A small drawing for a block that has no picture of its own
inline void visBlockIcon (juce::Graphics& g, int b, juce::Rectangle<float> r, juce::Colour c)
{
    g.setColour (c);
    const auto m = r.getCentre();
    const float k = juce::jmin (r.getWidth(), r.getHeight()) * 0.3f;
    juce::Path p;
    switch (b)
    {
        case vbMorph: p.addEllipse (m.x - k * 1.25f, m.y - k * 0.75f, k * 1.5f, k * 1.5f); p.addEllipse (m.x - k * 0.25f, m.y - k * 0.75f, k * 1.5f, k * 1.5f); break;
        case vbText: g.setFont (uiFont (k * 1.5f, true)); g.drawText ("Aa", r, juce::Justification::centred); return;
        case vbShape: for (int i = 0; i < 4; ++i) { const float a = juce::MathConstants<float>::pi * i / 4.0f; p.startNewSubPath (m.x - std::cos (a) * k, m.y - std::sin (a) * k); p.lineTo (m.x + std::cos (a) * k, m.y + std::sin (a) * k); } break;
        case vbMotion: p.startNewSubPath (m.x - k, m.y); p.lineTo (m.x + k, m.y); p.startNewSubPath (m.x + k * 0.4f, m.y - k * 0.6f); p.lineTo (m.x + k, m.y); p.lineTo (m.x + k * 0.4f, m.y + k * 0.6f); break;
        case vbEcho: p.addRectangle (m.x - k, m.y - k * 0.8f, k * 1.2f, k * 1.2f); p.addRectangle (m.x - k * 0.2f, m.y - k * 0.4f, k * 1.2f, k * 1.2f); break;
        case vbAtmosphere: for (int i = 0; i < 3; ++i) { const float y = m.y - k * 0.7f + i * k * 0.7f, d = i == 1 ? k * 0.35f : 0.0f; p.startNewSubPath (m.x - k + d, y); p.cubicTo (m.x - k * 0.4f + d, y - k * 0.4f, m.x + d * 0.5f, y + k * 0.4f, m.x + k * 0.7f + d, y); } break;
        case vbFinish: p.addEllipse (m.x - k * 0.85f, m.y - k * 0.85f, k * 1.7f, k * 1.7f); p.startNewSubPath (m.x, m.y - k * 0.85f); p.lineTo (m.x, m.y + k * 0.85f); break;
        case vbLight: p.addEllipse (m.x - k * 0.35f, m.y - k * 0.35f, k * 0.7f, k * 0.7f); for (int i = 0; i < 8; ++i) { const float a = juce::MathConstants<float>::twoPi * i / 8.0f; p.startNewSubPath (m.x + std::cos (a) * k * 0.6f, m.y + std::sin (a) * k * 0.6f); p.lineTo (m.x + std::cos (a) * k, m.y + std::sin (a) * k); } break;
        case vbSound: for (int i = 0; i <= 16; ++i) { const float x = m.x - k + 2.0f * k * i / 16.0f, y = m.y - std::sin (i / 16.0f * juce::MathConstants<float>::twoPi) * k * 0.6f; if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y); } break;
        default: for (int i = 0; i < 3; ++i) { p.startNewSubPath (m.x - k, m.y - k + i * k); p.lineTo (m.x + k, m.y - k + i * k); p.startNewSubPath (m.x - k + i * k, m.y - k); p.lineTo (m.x - k + i * k, m.y + k); } break;
    }
    g.strokePath (p, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

class VisRackList : public juce::Component, private juce::ChangeListener
{
public:
    VisRackList() { VisThumbs::get().addChangeListener (this); }
    ~VisRackList() override { VisThumbs::get().removeChangeListener (this); }
    std::function<void (int)> onSelect;
    int selected = vbColour;

    void update (const VisualSettings& s, const VisualRig& rig, const juce::String& morph = {}, bool morphOn = false)
    {
        if (morph != morphSays || morphOn != morphing) { morphSays = morph; morphing = morphOn; if (vbMorph < summaries.size()) { summaries.set (vbMorph, morph); active[(size_t) vbMorph] = morphOn; } repaint(); }
        if (s == look && VisualRig::JSON (rig.text.on ? juce::var (rig.text.title) : juce::var()) == textKey && rig.text.on == textOn) return;
        look = s; textKey = VisualRig::JSON (rig.text.on ? juce::var (rig.text.title) : juce::var()); textOn = rig.text.on;
        summaries.clear(); active.clear();
        for (int b = 0; b < (int) visBlocks().size(); ++b) { summaries.add (visBlockSummary (b, s, rig)); active.push_back (visBlockActive (b, s, rig)); }
        summaries.set (vbMorph, morphSays); active[(size_t) vbMorph] = morphing;
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        const auto t = visui::th();
        juce::String group;
        int y = 0;
        rows.clear();
        for (int b = 0; b < (int) visBlocks().size(); ++b)
        {
            const auto& bl = visBlocks()[(size_t) b];
            if (group != bl.group) { group = bl.group; visui::caption (g, group, { 2, y + 4, getWidth() - 4, 18 }); y += 26; }
            const auto r = juce::Rectangle<int> (0, y, getWidth(), kRowH);
            rows.push_back (r);
            const bool sel = b == selected, hot = b == hover;
            g.setColour (sel ? t.accent.withAlpha (0.13f) : hot ? t.raised : t.panel);
            sqFill (g, r.toFloat(), 7.0f);
            g.setColour (sel ? t.accent : t.border);
            sqDraw (g, r.toFloat().reduced (0.5f), 7.0f, sel ? 1.4f : 1.0f);
            const auto icon = juce::Rectangle<float> ((float) r.getX() + 10.0f, (float) r.getY() + 8.0f, 58.0f, (float) kRowH - 16.0f);
            if (bl.kind == 3)
            {
                const int scene = b == 0 ? look.choice (vpScene) : look.choice (vpLayer2) - 1;
                if (scene >= 0) visDrawThumb (g, VisThumbs::get().of (sceneLook (scene)), icon, 5.0f);
                else { g.setColour (t.field); sqFill (g, icon, 5.0f); }
            }
            else if (bl.kind == 2) visui::paletteStrip (g, icon, look.choice (vpPalette), 5.0f);
            else { g.setColour (t.field); sqFill (g, icon, 5.0f); visBlockIcon (g, b, icon, t.text.withAlpha (0.8f)); }
            g.setColour (t.text);
            g.setFont (uiFont (13.0f, true));
            g.drawText (bl.title, r.getX() + 80, r.getY() + 7, r.getWidth() - 110, 18, juce::Justification::centredLeft);
            g.setColour (t.textDim);
            g.setFont (uiFont (11.5f));
            g.drawText (b < summaries.size() ? summaries[b] : juce::String(), r.getX() + 80, r.getY() + 25, r.getWidth() - 104, 16, juce::Justification::centredLeft, true);
            const bool on = b < (int) active.size() && active[(size_t) b];
            g.setColour (on ? t.accent : t.textDim.withAlpha (0.35f));
            g.fillEllipse ((float) r.getRight() - 18.0f, (float) r.getCentreY() - 3.5f, 7.0f, 7.0f);
            y += kRowH + 6;
        }
    }
    int wantedHeight() const { return (int) visBlocks().size() * (kRowH + 6) + 3 * 26; }
    void mouseMove (const juce::MouseEvent& e) override { const int h = rowAt (e.getPosition()); if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const int b = rowAt (e.getPosition());
        if (b < 0) return;
        selected = b; repaint();
        if (onSelect) onSelect (b);
    }
    static VisualSettings sceneLook (int scene)
    {
        VisualSettings s;
        s.set (vpScene, (float) scene); s.set (vpTrails, 0.2f); s.set (vpPalette, (float) (scene % kNumVisPalettes));
        return s;
    }

private:
    static constexpr int kRowH = 43;
    int rowAt (juce::Point<int> p) const { for (int i = 0; i < (int) rows.size(); ++i) if (rows[(size_t) i].contains (p)) return i; return -1; }
    void changeListenerCallback (juce::ChangeBroadcaster*) override { repaint(); }
    VisualSettings look;
    juce::String textKey, morphSays;
    bool textOn = false, morphing = false;
    juce::StringArray summaries;
    std::vector<bool> active;
    std::vector<juce::Rectangle<int>> rows;
    int hover = -1;
};

//==============================================================================
// The twelve palettes as swatches (the Colour block)
class VisSwatches : public juce::Component
{
public:
    explicit VisSwatches (Song& s) : song (s) {}
    void paint (juce::Graphics& g) override
    {
        const auto t = visui::th();
        const int sel = visact::read (song).choice (vpPalette);
        const auto names = juce::StringArray::fromTokens (visParams()[vpPalette].choices, "|", "");
        for (int i = 0; i < kNumVisPalettes; ++i)
        {
            const auto r = cell (i);
            visui::paletteStrip (g, r, i, 5.0f);
            g.setColour (juce::Colours::white);
            g.setFont (uiFont (10.5f, true));
            g.drawText (names[i] == "Monochrome" ? "Mono" : names[i], r.reduced (6.0f, 3.0f), juce::Justification::bottomLeft);
            if (i == sel) { g.setColour (t.text); sqDraw (g, r.expanded (1.5f), 6.0f, 2.0f); }
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < kNumVisPalettes; ++i)
            if (cell (i).contains (e.position)) { auto s = visact::read (song); s.set (vpPalette, (float) i); visact::apply (song, s); repaint(); if (onChange) onChange(); return; }
    }
    std::function<void()> onChange;
    int wantedHeight (int) const { return 3 * 40; }
private:
    juce::Rectangle<float> cell (int i) const
    {
        const float w = ((float) getWidth() - 3 * 6.0f) / 4.0f;
        return { (float) (i % 4) * (w + 6.0f), (float) (i / 4) * 40.0f + 2.0f, w, 32.0f };
    }
    Song& song;
};

// The text over the picture (the Text block; the video export has its own copy of the same fields)
class VisTextFields : public juce::Component
{
public:
    explicit VisTextFields (Song& s) : song (s)
    {
        on.setButtonText ("Show text over the picture");
        on.onClick = [this] { store(); };
        for (auto* e : { &title, &artist })
        {
            e->setFont (uiFont (13.0f));
            e->onTextChange = [this] { store(); };
            addAndMakeVisible (*e);
        }
        title.setTextToShowWhenEmpty ("Title", visui::th().textDim);
        artist.setTextToShowWhenEmpty ("Artist", visui::th().textDim);
        shown.setItems (juce::StringArray { "first 5 s", "whole time", "every section" });
        place.setItems (juce::StringArray::fromTokens (TK_VIS_TEXT_PLACE, "|", ""));
        shown.onChange = [this] (int) { store(); };
        place.onChange = [this] (int) { store(); };
        for (juce::Component* c : { (juce::Component*) &on, (juce::Component*) &shown, (juce::Component*) &place }) addAndMakeVisible (*c);
        sync();
    }
    void sync()
    {
        const auto t = visact::readRig (song).text;
        on.setToggleState (t.on, juce::dontSendNotification);
        if (! title.hasKeyboardFocus (true)) title.setText (t.title, false);
        if (! artist.hasKeyboardFocus (true)) artist.setText (t.artist, false);
        shown.setSelected (t.shown); place.setSelected (t.place);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        on.setBounds (r.removeFromTop (26)); r.removeFromTop (6);
        title.setBounds (r.removeFromTop (28)); r.removeFromTop (6);
        artist.setBounds (r.removeFromTop (28)); r.removeFromTop (10);
        shown.setBounds (r.removeFromTop (26)); r.removeFromTop (8);
        place.setBounds (r.removeFromTop (26));
    }
    static int wantedHeight() { return 26 + 6 + 28 + 6 + 28 + 10 + 26 + 8 + 26; }
private:
    void store()
    {
        visact::editRig (song, [this] (VisualRig& r)
        {
            r.text.on = on.getToggleState();
            r.text.title = title.getText(); r.text.artist = artist.getText();
            r.text.shown = shown.getSelected(); r.text.place = place.getSelected();
        });
    }
    Song& song;
    juce::ToggleButton on;
    juce::TextEditor title, artist;
    VisChips shown, place;
};

//==============================================================================
// The live camera, above the settings of the scenes: on / off, which camera, and what is the matter when it does not work
class VisCameraPanel : public juce::Component
{
public:
    explicit VisCameraPanel (Song& s) : song (s)
    {
        button.setTooltip ("Opens the webcam and makes it the first scene. The picture stays on this computer. It closes with the visual windows");
        button.setWantsKeyboardFocus (false);
        button.onClick = [this] { toggle(); };
        addAndMakeVisible (button);
        list.setWantsKeyboardFocus (false);
        list.onChange = [this] { if (VisCamera::get().isOn() && list.getSelectedId() - 1 != VisCamera::get().getChosen()) VisCamera::get().start (list.getSelectedId() - 1); sync(); };
        addChildComponent (list);
        status.setFont (uiFont (11.5f));
        status.setColour (juce::Label::textColourId, visui::th().textDim);
        status.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (status);
        sync();
    }
    static int wantedHeight() { return 30 + 6 + 34; }
    void toggle()
    {
        auto& cam = VisCamera::get();
        if (cam.isOn()) cam.stop();
        else
        {
            const auto names = VisCamera::devices();
            list.clear (juce::dontSendNotification);
            list.addItemList (names, 1);
            list.setSelectedId (juce::jlimit (0, juce::jmax (0, names.size() - 1), cam.getChosen()) + 1, juce::dontSendNotification);
            if (cam.start (cam.getChosen()))
            {   // as the first scene, unless a layer shows it already
                auto s = visact::read (song);
                if (s.choice (vpScene) != kVisCameraScene && s.choice (vpLayer2) != kVisCameraScene + 1 && s.choice (vpLayer3) != kVisCameraScene + 1)
                {
                    s.set (vpScene, (float) kVisCameraScene);
                    visResetKnobs (s, 0);
                    visact::apply (song, s);
                }
            }
        }
        sync();
        resized();
    }
    void sync()
    {
        auto& cam = VisCamera::get();
        button.setButtonText (cam.isOn() ? "Turn camera off" : "Turn camera on");
        list.setVisible (cam.isOn() && list.getNumItems() > 1);
        const auto say = cam.getError().isNotEmpty() ? cam.getError()
                       : cam.isOn() ? juce::String (cam.active() ? "Live. The camera is not part of exported videos." : "Waiting for the first picture...")
                                    : juce::String ("Webcam: the first scene in the list. Off until you turn it on.");
        if (say != status.getText()) status.setText (say, juce::dontSendNotification);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        auto top = r.removeFromTop (30);
        button.setBounds (top.removeFromLeft (list.isVisible() ? top.getWidth() / 2 : top.getWidth()));
        if (list.isVisible()) list.setBounds (top.withTrimmedLeft (6));
        r.removeFromTop (6);
        status.setBounds (r);
    }
private:
    Song& song;
    juce::TextButton button;
    juce::ComboBox list;
    juce::Label status;
};

//==============================================================================
// The morph of the look into another scene or preset (the Morph block of the rack, and the Presets page): what it goes into, how, how far, and
// "Keep this mix": what is on the screen is the scene from there on.
class VisMorphPanel : public juce::Component, private juce::ChangeListener
{
public:
    VisMorphPanel (VisualDirector& d, bool withScenes) : director (d), scenes (withScenes)
    {
        VisThumbs::get().addChangeListener (this);
        pickB.setButtonText ("Choose...");
        pickB.setTooltip ("What to morph into: another scene, a preset or one of your own looks");
        pickB.onClick = [this] { chooseB(); };
        how.setWantsKeyboardFocus (false);
        how.addItemList (visMorphNames(), 1);
        how.onChange = [this] { director.live.morphBlend = visMorphBlend (how.getSelectedId() - 1); sayHow(); };
        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setRange (0.0, 1.0, 0.005);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        slider.setWantsKeyboardFocus (false);
        slider.setScrollWheelEnabled (false);
        slider.setTooltip ("From A (the look now) to B. Every point between is a scene of its own");
        slider.onValueChange = [this] { director.setMorph ((float) slider.getValue()); tick(); };
        slider.onDragEnd = [this] { if (slider.getValue() <= 0.001) director.stopMorph(); else if (slider.getValue() >= 0.999) director.morphOver (0.0); tick(); };
        time.setItems ({ "1 bar", "4 bars", "16 bars" });
        time.setSelected (-1);
        time.setTooltip ("Lets the morph go by itself, in time with the song. Press \"Keep this mix\" on the way to stop it there");
        time.onChange = [this] (int i) { director.morphOver (i == 0 ? 4.0 : i == 1 ? 16.0 : 64.0); tick(); };
        keep.setButtonText ("Keep this mix");
        keep.setTooltip ("What you see now becomes the scene. You can change it, save it as a preset and morph on from it");
        keep.onClick = [this] { director.keepMorph(); tick(); };
        cancel.setButtonText ("Cancel");
        cancel.setTooltip ("Back to the look from before the morph");
        cancel.onClick = [this] { director.stopMorph(); tick(); };
        for (auto* b : { &pickB, &keep, &cancel }) b->setWantsKeyboardFocus (false);
        for (juce::Component* c : { (juce::Component*) &pickB, (juce::Component*) &how, (juce::Component*) &slider, (juce::Component*) &time, (juce::Component*) &keep, (juce::Component*) &cancel }) addAndMakeVisible (*c);
        sayHow();
        tick();
    }
    ~VisMorphPanel() override { VisThumbs::get().removeChangeListener (this); }

    int wantedHeight (int width) const { return noteY (width) + 46 + (scenes ? 30 + gridRows() * (cellH (width) + 8) : 0); }
    void tick()
    {
        const bool on = director.live.morphOn;
        const float m = on ? director.live.morph : 0.0f;
        if (! slider.isMouseButtonDown()) slider.setValue (m, juce::dontSendNotification);
        if (! director.isMorphing()) time.setSelected (-1);
        how.setSelectedId (visMorphIndex (director.live.morphBlend) + 1, juce::dontSendNotification);
        keep.setEnabled (on && m > 0.001f); cancel.setEnabled (on && m > 0.001f);
        if (percentAt != juce::roundToInt (m * 100.0f)) { percentAt = juce::roundToInt (m * 100.0f); repaint(); }
        const int mode = visact::readRig (director.getSong()).mode;
        const juce::String says = mode == 2 ? "The live mode has its own two decks and a crossfader (the Live page); the morph works on the look of the rack."
                                : mode == 1 ? "Follow the song is on: a part with a look of its own shows that look. A mix you keep goes into the rack."
                                : "Every point between A and B is a scene of its own. Keep the one you like, and morph on from there.";
        if (says != note) { note = says; repaint(); }
        // the two pictures, when nothing moved for a moment
        const auto now = visact::read (director.getSong());
        const auto target = on ? director.live.morphB : director.morphTarget();
        const auto ms = juce::Time::getMillisecondCounter();
        if (now != seen || target != seenB) { seen = now; seenB = target; movedAt = ms; if (first) { first = false; lookA = now; lookB = target; repaint(); } }
        else if ((now != lookA || target != lookB) && ms - movedAt > 350) { lookA = now; lookB = target; repaint(); }
        if (director.getMorphName() != nameB || director.getMorphScene() != sceneB) { nameB = director.getMorphName(); sceneB = director.getMorphScene(); repaint(); }
    }
    void paint (juce::Graphics& g) override
    {
        const auto t = visui::th();
        const int w = getWidth();
        const auto a = thumb (0, w).toFloat(), b = thumb (1, w).toFloat();
        if (! first) { visDrawThumb (g, VisThumbs::get().of (lookA), a, 5.0f); visDrawThumb (g, VisThumbs::get().of (lookB), b, 5.0f); }
        g.setColour (t.border); sqDraw (g, b.reduced (0.5f), 5.0f);
        g.setColour (t.textDim);
        g.setFont (uiFont (12.0f));
        g.drawText ("A" + visDot() + "the look now", thumb (0, w).withY (thumb (0, w).getBottom() + 2).withHeight (20), juce::Justification::centredLeft, true);
        g.drawText ("B" + visDot() + nameB, thumb (1, w).withY (thumb (1, w).getBottom() + 2).withHeight (20).withTrimmedRight (72), juce::Justification::centredLeft, true);
        g.drawText ("How", 0, how.getY(), kLabel, how.getHeight(), juce::Justification::centredLeft);
        g.drawText ("A <> B", 0, slider.getY(), kLabel, slider.getHeight(), juce::Justification::centredLeft);
        g.drawText (juce::String (percentAt) + " %", slider.getRight(), slider.getY(), w - slider.getRight(), slider.getHeight(), juce::Justification::centredRight);
        g.drawText ("By itself", 0, time.getY(), kLabel, time.getHeight(), juce::Justification::centredLeft);
        g.drawFittedText (note, 0, noteY (w), w, 34, juce::Justification::topLeft, 2, 1.0f);
        if (! scenes) return;
        visui::caption (g, "Into a scene (double-click: in one bar)", { 0, noteY (w) + 44, w, 18 });
        const auto names = juce::StringArray::fromTokens (visParams()[vpScene].choices, "|", "");
        for (int i = 0; i < kNumVisDrawnScenes; ++i)
        {
            const auto r = cell (i, w);
            if (! g.clipRegionIntersects (r)) continue;
            const auto pic = r.withTrimmedBottom (17).toFloat();
            visDrawThumb (g, VisThumbs::get().of (VisRackList::sceneLook (i)), pic, 4.0f);
            if (i == sceneB || i == hover) { g.setColour (i == sceneB ? t.accent : t.text.withAlpha (0.5f)); sqDraw (g, pic.reduced (0.5f), 4.0f, i == sceneB ? 2.0f : 1.0f); }
            g.setColour (i == sceneB ? t.text : t.textDim);
            g.setFont (uiFont (11.0f, i == sceneB));
            g.drawText (names[i], r.withTop (r.getBottom() - 16), juce::Justification::centredLeft, true);
        }
    }
    void resized() override
    {
        const int w = getWidth();
        int y = thumb (0, w).getBottom() + 2;
        pickB.setBounds (w - 68, y, 68, 20);
        y += 20 + 10;
        how.setBounds (kLabel, y, w - kLabel, 24); y += 24 + 8;
        slider.setBounds (kLabel - 6, y, w - kLabel - 34, 22); y += 22 + 8;
        time.setBounds (kLabel, y, w - kLabel, 26); y += 26 + 10;
        keep.setBounds (0, y, w * 3 / 5 - 4, 28);
        cancel.setBounds (w * 3 / 5 + 4, y, w - w * 3 / 5 - 4, 28);
    }
    void mouseMove (const juce::MouseEvent& e) override { const int h = sceneAt (e.getPosition()); if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (thumb (1, getWidth()).contains (e.getPosition())) { chooseB(); return; }
        if (const int i = sceneAt (e.getPosition()); i >= 0) { director.setMorphScene (i); tick(); }
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override { if (sceneAt (e.getPosition()) >= 0) { director.morphOver (4.0); tick(); time.setSelected (0); } }

private:
    static constexpr int kLabel = 56;
    juce::Rectangle<int> thumb (int i, int w) const { const int tw = (w - 10) / 2; return { i * (tw + 10), 0, tw, scenes ? tw * 9 / 16 : juce::jmin (78, tw * 9 / 16) }; }
    int noteY (int w) const { return thumb (0, w).getBottom() + 2 + 20 + 10 + 24 + 8 + 22 + 8 + 26 + 10 + 28 + 8; }
    static int cellW (int w) { return (w - 2 * 8) / 3; }
    static int cellH (int w) { return cellW (w) * 9 / 16 + 17; }
    static int gridRows() { return (kNumVisDrawnScenes + 2) / 3; }
    juce::Rectangle<int> cell (int i, int w) const { return { (i % 3) * (cellW (w) + 8), noteY (w) + 46 + 22 + (i / 3) * (cellH (w) + 8), cellW (w), cellH (w) }; }
    int sceneAt (juce::Point<int> p) const { if (scenes) for (int i = 0; i < kNumVisDrawnScenes; ++i) if (cell (i, getWidth()).contains (p)) return i; return -1; }
    void sayHow() { how.setTooltip (juce::String ("How the one comes through the other. ") + visMorphNames()[visMorphIndex (director.live.morphBlend)] + ": " + visBlendTip (director.live.morphBlend)); }
    void chooseB()
    {
        juce::PopupMenu m, only, built, mine;
        const auto names = juce::StringArray::fromTokens (visParams()[vpScene].choices, "|", "");
        for (int i = 0; i < kNumVisDrawnScenes; ++i) only.addItem (2000 + i, names[i], true, i == director.getMorphScene());
        for (int i = 0; i < kNumVisPresets; ++i) built.addItem (100 + i, visPresetName (i));
        const auto& user = VisUserPresets::get().all();
        for (int i = 0; i < (int) user.size(); ++i) mine.addItem (5000 + i, user[(size_t) i].name);
        m.addSubMenu ("Another scene (your colours and settings stay)", only);
        m.addSubMenu ("Built-in presets", built);
        m.addSubMenu ("My presets", mine, ! user.empty());
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&pickB), [sp = juce::Component::SafePointer<VisMorphPanel> (this)] (int r)
        {
            if (sp == nullptr || r <= 0) return;
            auto& d = sp->director;
            if (r >= 5000) { const auto& u = VisUserPresets::get().all(); if (r - 5000 < (int) u.size()) d.setMorphLook (u[(size_t) (r - 5000)].look, u[(size_t) (r - 5000)].name); }
            else if (r >= 2000) d.setMorphScene (r - 2000);
            else if (r >= 100) d.setMorphLook (visPreset (r - 100), visPresetName (r - 100));
            sp->tick();
        });
    }
    void changeListenerCallback (juce::ChangeBroadcaster*) override { repaint(); }

    VisualDirector& director;
    const bool scenes;
    juce::TextButton pickB, keep, cancel;
    juce::ComboBox how;
    juce::Slider slider;
    VisChips time;
    VisualSettings lookA, lookB, seen, seenB;
    juce::uint32 movedAt = 0;
    bool first = true;
    juce::String nameB, note;
    int sceneB = -1, hover = -1, percentAt = 0;
};

//==============================================================================
// The settings of the chosen block, on the right of the rack
class VisBlockEditor : public juce::Component
{
public:
    explicit VisBlockEditor (VisualDirector& d) : director (d), controls (d.getSong()), swatches (d.getSong()), text (d.getSong()), camera (d.getSong()), morph (d, true)
    {
        addChildComponent (camera);
        morphScroll.setViewedComponent (&morph, false);
        morphScroll.setScrollBarsShown (true, false);
        addChildComponent (morphScroll);
        scroll.setViewedComponent (&controls, false);
        scroll.setScrollBarsShown (true, false);
        addAndMakeVisible (scroll);
        addChildComponent (swatches);
        addChildComponent (text);
        controls.onMenu = [this] (int p) { visSettingMenu (director, p, controls.control (p), {}); };
        swatches.onChange = [this] { controls.sync(); };
        hint.setFont (uiFont (12.0f));
        hint.setColour (juce::Label::textColourId, visui::th().textDim);
        hint.setJustificationType (juce::Justification::topLeft);
        hint.setText ("Only the settings of the block you clicked are shown. Right-click a setting to put it on a macro or to let a sound move it. "
                      "Drag on the picture to turn the first scene's own settings (Shift: the other two).", juce::dontSendNotification);
        addAndMakeVisible (hint);
        setBlock (vbColour);
    }
    VisualControls& getControls() { return controls; }
    VisMorphPanel& getMorph() { return morph; }
    void setBlock (int b)
    {
        block = juce::jlimit (0, (int) visBlocks().size() - 1, b);
        const auto& bl = visBlocks()[(size_t) block];
        controls.setParams (bl.params);
        swatches.setVisible (bl.kind == 2);
        camera.setVisible (bl.kind == 3);
        text.setVisible (bl.kind == 1);
        scroll.setVisible (! bl.params.empty());
        morphScroll.setVisible (bl.kind == 4);
        hint.setVisible (bl.kind != 4);
        morph.tick();
        text.sync();
        resized();
        repaint();
    }
    void tick()
    {
        controls.sync();
        if (camera.isVisible()) camera.sync();
        controls.setModulated (director.getBrain().modulated());
        if (swatches.isVisible()) swatches.repaint();
        if (text.isVisible()) text.sync();
        if (morphScroll.isVisible()) morph.tick();
    }
    void paint (juce::Graphics& g) override
    {
        visui::box (g, getLocalBounds());
        visui::caption (g, visBlocks()[(size_t) block].title, { 18, 12, getWidth() - 36, 20 });
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (14, 10);
        r.removeFromTop (30);
        if (morphScroll.isVisible())
        {
            morphScroll.setBounds (r.withTrimmedRight (-10));
            const int w = r.getWidth();
            morph.setSize (w, morph.wantedHeight (w));
            return;
        }
        if (camera.isVisible()) { camera.setBounds (r.removeFromTop (VisCameraPanel::wantedHeight())); r.removeFromTop (8); }
        if (swatches.isVisible()) { swatches.setBounds (r.removeFromTop (swatches.wantedHeight (r.getWidth()))); r.removeFromTop (8); }
        if (text.isVisible()) { text.setBounds (r.removeFromTop (VisTextFields::wantedHeight())); r.removeFromTop (8); }
        const int ch = controls.wantedHeight();
        auto list = r.removeFromTop (juce::jmin (r.getHeight() - 60, ch));
        scroll.setBounds (list.expanded (8, 0));
        controls.setSize (scroll.getWidth() - (ch > list.getHeight() ? scroll.getScrollBarThickness() : 0), ch);
        r.removeFromTop (10);
        hint.setBounds (r.removeFromTop (70));
    }
private:
    VisualDirector& director;
    juce::Viewport scroll;
    VisualControls controls;
    VisSwatches swatches;
    VisTextFields text;
    VisCameraPanel camera;
    juce::Viewport morphScroll;
    VisMorphPanel morph;
    juce::Label hint;
    int block = vbColour;
};

//==============================================================================
// One macro: its name and the settings it moves, with how much (a pop-up from "Edit macro...")
class VisMacroEditor : public juce::Component
{
public:
    VisMacroEditor (Song& s, int index) : song (s), m (index)
    {
        name.setFont (uiFont (14.0f, true));
        name.setText (visact::readRig (song).macros[(size_t) m].name, false);
        name.onTextChange = [this] { const auto n = name.getText().substring (0, 24); visact::editRig (song, [&] (VisualRig& r) { r.macros[(size_t) m].name = n; }); };
        addAndMakeVisible (name);
        add.setButtonText ("+ Add a setting");
        add.onClick = [this]
        {
            juce::PopupMenu menu;
            juce::String group;
            for (int i = 0; i < kNumVisParams; ++i)
                if (visModulatable (i))
                {
                    if (group != visParams()[(size_t) i].group) { group = visParams()[(size_t) i].group; menu.addSectionHeader (group); }
                    menu.addItem (i + 1, visParamName (i, visact::read (song)));
                }
            VisMacroEditor* self = this;
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&add), [sp = juce::Component::SafePointer<VisMacroEditor> (self)] (int r)
            {
                if (sp == nullptr || r <= 0) return;
                visact::editRig (sp->song, [&] (VisualRig& rig) { rig.macros[(size_t) sp->m].links.push_back ({ r - 1, 0.5f }); });
                sp->rebuild();
            });
        };
        addAndMakeVisible (add);
        rebuild();
    }
    void rebuild()
    {
        rows.clear();
        const auto links = visact::readRig (song).macros[(size_t) m].links;
        for (int k = 0; k < (int) links.size(); ++k)
        {
            auto row = std::make_unique<Row>();
            row->label.setText (visParams()[(size_t) links[(size_t) k].param].name, juce::dontSendNotification);
            row->label.setFont (uiFont (12.5f));
            row->amount.setSliderStyle (juce::Slider::LinearHorizontal);
            row->amount.setRange (-100.0, 100.0, 1.0);
            row->amount.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 20);
            row->amount.textFromValueFunction = [] (double v) { return (v > 0 ? "+" : "") + juce::String (juce::roundToInt (v)) + " %"; };
            row->amount.setValue (links[(size_t) k].amount * 100.0, juce::dontSendNotification);
            row->amount.setDoubleClickReturnValue (true, 50.0);
            row->amount.onValueChange = [this, k, sl = &row->amount] { const float v = (float) sl->getValue() / 100.0f; visact::editRig (song, [&] (VisualRig& r) { if (k < (int) r.macros[(size_t) m].links.size()) r.macros[(size_t) m].links[(size_t) k].amount = v; }); };
            row->remove.setButtonText ("x");
            row->remove.setTooltip ("Take this setting off the macro");
            row->remove.onClick = [this, k]
            {
                visact::editRig (song, [&] (VisualRig& r) { auto& l = r.macros[(size_t) m].links; if (k < (int) l.size()) l.erase (l.begin() + k); });
                VisMacroEditor* self = this;
                juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<VisMacroEditor> (self)] { if (sp != nullptr) sp->rebuild(); });
            };
            for (juce::Component* c : { (juce::Component*) &row->label, (juce::Component*) &row->amount, (juce::Component*) &row->remove }) addAndMakeVisible (*c);
            rows.push_back (std::move (row));
        }
        setSize (440, 92 + (int) rows.size() * 30 + 36);
        resized();
    }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (visui::th().card);
        g.setColour (visui::th().textDim);
        g.setFont (uiFont (12.0f));
        g.drawText ("Turning the knob from the middle to the end moves each setting by its amount (part of its range).", 12, 46, getWidth() - 24, 34, juce::Justification::topLeft, true);
    }
    void resized() override
    {
        name.setBounds (12, 10, getWidth() - 24, 28);
        int y = 86;
        for (auto& r : rows)
        {
            r->label.setBounds (12, y, 140, 26);
            r->amount.setBounds (156, y + 2, getWidth() - 156 - 46, 22);
            r->remove.setBounds (getWidth() - 40, y + 2, 28, 22);
            y += 30;
        }
        add.setBounds (12, y + 6, 140, 26);
    }
private:
    struct Row { juce::Label label; juce::Slider amount; juce::TextButton remove; };
    Song& song;
    int m;
    juce::TextEditor name;
    juce::TextButton add;
    std::vector<std::unique_ptr<Row>> rows;
};

// The eight macro knobs under the picture
class VisMacroStrip : public juce::Component
{
public:
    explicit VisMacroStrip (VisualDirector& d) : director (d)
    {
        for (int i = 0; i < kVisMacros; ++i)
        {
            auto& k = knobs[(size_t) i];
            k.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            k.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            k.setRange (0.0, 1.0, 0.005);
            k.setDoubleClickReturnValue (true, 0.5);
            k.setWantsKeyboardFocus (false);
            k.setTooltip ("A macro: moves several settings at once (the middle leaves the look as it is). Double-click: back to the middle");
            k.onValueChange = [this, i] { const float v = (float) knobs[(size_t) i].getValue(); visact::editRig (director.getSong(), [&] (VisualRig& r) { r.macros[(size_t) i].value = v; }); repaint(); };
            k.onDragStart = [this, i] { selected = i; repaint(); };
            addAndMakeVisible (k);
        }
        edit.setButtonText ("Edit macro...");
        edit.setTooltip ("Rename the selected macro and choose the settings it moves");
        edit.onClick = [this]
        {
            auto ed = std::make_unique<VisMacroEditor> (director.getSong(), selected);
            juce::CallOutBox::launchAsynchronously (std::move (ed), edit.getScreenBounds(), nullptr);
        };
        addAndMakeVisible (edit);
    }
    void tick()
    {
        rig = visact::readRig (director.getSong());
        for (int i = 0; i < kVisMacros; ++i)
            if (! knobs[(size_t) i].isMouseButtonDown()) knobs[(size_t) i].setValue (rig.macros[(size_t) i].value, juce::dontSendNotification);
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        const auto t = visui::th();
        visui::box (g, getLocalBounds());
        visui::caption (g, "Macros", { 20, 14, 80, 20 });
        g.setColour (t.textDim);
        g.setFont (uiFont (12.0f));
        g.drawText ("eight knobs that each move several settings at once", 92, 14, getWidth() - 260, 20, juce::Justification::centredLeft, true);
        for (int i = 0; i < kVisMacros; ++i)
        {
            const auto b = knobs[(size_t) i].getBounds();
            g.setColour (i == selected ? t.accent : t.text);
            g.setFont (uiFont (13.0f, true));
            g.drawText (visui::percent ((float) knobs[(size_t) i].getValue()), b.getX() - 10, b.getBottom() + 2, b.getWidth() + 20, 18, juce::Justification::centred);
            g.setColour (i == selected ? t.accent : t.textDim);
            g.setFont (uiFont (12.0f));
            g.drawText (rig.macros[(size_t) i].name, b.getX() - 14, b.getBottom() + 20, b.getWidth() + 28, 16, juce::Justification::centred, true);
        }
        juce::StringArray links;
        for (auto& l : rig.macros[(size_t) selected].links) links.add (visParamName (l.param, visact::read (director.getSong())) + (l.amount >= 0.0f ? " (+)" : " (-)"));
        g.setColour (t.textDim);
        g.setFont (uiFont (12.0f));
        g.drawText (rig.macros[(size_t) selected].name + (links.isEmpty() ? juce::String (" moves nothing yet.") : " is linked to: " + links.joinIntoString (", ") + ".")
                        + " Right-click any setting > Macro to add it.", 20, getHeight() - 30, getWidth() - 40, 18, juce::Justification::centredLeft, true);
    }
    void resized() override
    {
        edit.setBounds (getWidth() - 136, 10, 118, 26);
        const int n = kVisMacros, size = juce::jlimit (40, 64, (getWidth() - 40) / n - 22);
        const float gap = (float) (getWidth() - 40) / n;
        for (int i = 0; i < n; ++i) knobs[(size_t) i].setBounds (20 + juce::roundToInt (gap * i + (gap - size) * 0.5f), 48, size, size);
    }
    static int wantedHeight() { return 48 + 64 + 40 + 36; }
private:
    VisualDirector& director;
    std::array<juce::Slider, kVisMacros> knobs;
    juce::TextButton edit;
    VisualRig rig;
    int selected = 0;
};

//==============================================================================
// Page 1: the signal chain rack (the blocks), the picture with the macros under it, and the settings of the chosen block
class VisRackPage : public VisPage
{
public:
    explicit VisRackPage (VisualDirector& d) : VisPage (d), editor (d), macros (d)
    {
        listScroll.setViewedComponent (&list, false);
        listScroll.setScrollBarsShown (true, false);
        addAndMakeVisible (listScroll);
        addAndMakeVisible (editor);
        addAndMakeVisible (macros);
        list.onSelect = [this] (int b) { editor.setBlock (b); };
    }
    VisualControls& getControls() { return editor.getControls(); }
    VisMorphPanel& getMorph() { return editor.getMorph(); }
    void selectBlock (int b) { list.selected = b; list.repaint(); editor.setBlock (b); }
    juce::Rectangle<int> previewArea() const override { return preview; }
    void tick() override
    {
        const bool on = director.live.morphOn && director.live.morph > 0.0f;
        list.update (visact::read (song()), director.getRig(), (on ? juce::String() : juce::String ("Into ")) + director.getMorphName() + (on ? visDot() + visui::percent (director.live.morph) : juce::String()), on);
        editor.tick();
        macros.tick();
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        auto left = r.removeFromLeft (juce::jlimit (240, 300, getWidth() / 5));
        listScroll.setBounds (left);
        list.setSize (left.getWidth() - (list.wantedHeight() > left.getHeight() ? listScroll.getScrollBarThickness() : 0), list.wantedHeight());
        r.removeFromLeft (14);
        editor.setBounds (r.removeFromRight (juce::jlimit (280, 340, getWidth() / 4)));
        r.removeFromRight (14);
        auto mac = r.removeFromBottom (VisMacroStrip::wantedHeight());
        macros.setBounds (mac);
        r.removeFromBottom (14);
        const int h = juce::jmin (r.getHeight(), r.getWidth() * 9 / 16);
        preview = r.withHeight (h).withY (r.getY());
    }
private:
    juce::Viewport listScroll;
    VisRackList list;
    VisBlockEditor editor;
    VisMacroStrip macros;
    juce::Rectangle<int> preview;
};

//==============================================================================
// Page 2: sound to anything. Sources on the left (dragged onto a setting on the right), the routes under the picture.
class VisSourceList : public juce::Component
{
public:
    explicit VisSourceList (VisualDirector& d) : director (d) {}
    void refresh()
    {
        auto& song = director.getSong();
        std::vector<Item> items;
        items.push_back ({ -1, "Tracks of the song" });
        { const juce::ScopedLock sl (song.lock);
          for (int t = 0; t < song.numTracks; ++t) if (! song.tracks[t].joined) items.push_back ({ kVisSrcTrack + t, visui::trackLabel (song, t) }); }
        items.push_back ({ -1, "Master" });
        for (int s : { (int) kVisSrcBass, (int) kVisSrcMid, (int) kVisSrcHigh, (int) kVisSrcLevel }) items.push_back ({ s, visSrcName (s) });
        items.push_back ({ -1, "Time" });
        for (int s : { (int) kVisSrcBeat, (int) kVisSrcBar, (int) kVisSrcSection }) items.push_back ({ s, visSrcName (s) });
        items.push_back ({ -1, "LFOs" });
        const auto rig = director.getRig();
        const auto shapes = juce::StringArray::fromTokens (TK_VIS_LFO_SHAPES, "|", ""), rates = juce::StringArray::fromTokens (TK_VIS_LFO_RATES, "|", "");
        for (int i = 0; i < kVisLfos; ++i) items.push_back ({ kVisSrcLfo1 + i, "LFO " + juce::String (i + 1) + visDot() + shapes[rig.lfos[(size_t) i].shape].toLowerCase() + " " + rates[rig.lfos[(size_t) i].rate] });
        for (int s : { (int) kVisSrcDrift1, (int) kVisSrcDrift2 }) items.push_back ({ s, visSrcName (s) });
        bool same = items.size() == list.size();
        for (size_t i = 0; same && i < items.size(); ++i) same = items[i].src == list[i].src && items[i].name == list[i].name;
        if (! same) { list = items; setSize (getWidth(), wantedHeight()); }
        repaint();
    }
    int wantedHeight() const { int h = 4; for (auto& it : list) h += it.src < 0 ? 30 : 34; return h; }
    void paint (juce::Graphics& g) override
    {
        const auto t = visui::th();
        int y = 4;
        for (auto& it : list)
        {
            if (it.src < 0) { visui::caption (g, it.name, { 12, y + 8, getWidth() - 24, 18 }); y += 30; continue; }
            const auto r = juce::Rectangle<int> (6, y, getWidth() - 12, 30);
            if (it.src == hover) { g.setColour (t.raised); sqFill (g, r.toFloat(), 6.0f); }
            g.setColour (t.textDim.withAlpha (0.6f));
            for (int k = 0; k < 3; ++k) { g.fillEllipse ((float) r.getX() + 7.0f, (float) r.getCentreY() - 5.0f + k * 4.0f, 2.0f, 2.0f); g.fillEllipse ((float) r.getX() + 11.0f, (float) r.getCentreY() - 5.0f + k * 4.0f, 2.0f, 2.0f); }
            g.setColour (t.text);
            g.setFont (uiFont (12.5f));
            g.drawText (it.name, r.getX() + 22, r.getY(), r.getWidth() - 110, r.getHeight(), juce::Justification::centredLeft, true);
            const auto bar = juce::Rectangle<float> ((float) r.getRight() - 78.0f, (float) r.getCentreY() - 2.5f, 70.0f, 5.0f);
            g.setColour (t.field); sqFill (g, bar, 2.5f);
            const float v = juce::jlimit (0.0f, 1.0f, director.getBrain().sourceValue (it.src));
            g.setColour (t.accent); sqFill (g, bar.withWidth (juce::jmax (2.0f, bar.getWidth() * v)), 2.5f);
            y += 34;
        }
    }
    void mouseMove (const juce::MouseEvent& e) override { const int s = srcAt (e.y); if (s != hover) { hover = s; repaint(); } setMouseCursor (s >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor); }
    void mouseExit (const juce::MouseEvent&) override { hover = -2; repaint(); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragging || e.getDistanceFromDragStart() < 4) return;
        const int s = srcAt (e.getMouseDownY());
        if (s < 0) return;
        if (auto* c = juce::DragAndDropContainer::findParentDragContainerFor (this))
        {
            dragging = true;
            juce::Image img (juce::Image::ARGB, 160, 26, true);
            { juce::Graphics g (img); const auto t = visui::th(); g.setColour (t.accent); sqFill (g, juce::Rectangle<float> (0, 0, 160, 26), 6.0f);
              g.setColour (t.accentText); g.setFont (uiFont (12.5f, true)); g.drawText (visui::srcName (director.getSong(), s), 8, 0, 146, 26, juce::Justification::centredLeft, true); }
            c->startDragging ("vissrc:" + juce::String (s), this, juce::ScaledImage (img), true);
        }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const bool wasDrag = dragging;
        dragging = false;
        if (wasDrag) return;
        const int s = srcAt (e.y);
        if (s >= kVisSrcLfo1 && s < kVisSrcLfo1 + kVisLfos) lfoMenu (s - kVisSrcLfo1);
    }
private:
    struct Item { int src; juce::String name; };
    int srcAt (int py) const
    {
        int y = 4;
        for (auto& it : list) { const int h = it.src < 0 ? 30 : 34; if (py >= y && py < y + h) return it.src; y += h; }
        return -2;
    }
    void lfoMenu (int i)
    {
        juce::PopupMenu m, shape, rate;
        const auto rig = visact::readRig (director.getSong());
        const auto shapes = juce::StringArray::fromTokens (TK_VIS_LFO_SHAPES, "|", ""), rates = juce::StringArray::fromTokens (TK_VIS_LFO_RATES, "|", "");
        for (int k = 0; k < shapes.size(); ++k) shape.addItem (1 + k, shapes[k], true, rig.lfos[(size_t) i].shape == k);
        for (int k = 0; k < rates.size(); ++k) rate.addItem (100 + k, rates[k], true, rig.lfos[(size_t) i].rate == k);
        m.addSectionHeader ("LFO " + juce::String (i + 1) + " (drag it onto a setting)");
        m.addSubMenu ("Shape", shape);
        m.addSubMenu ("Once every", rate);
        m.showMenuAsync (juce::PopupMenu::Options(), [this, i] (int r)
        {
            if (r <= 0) return;
            visact::editRig (director.getSong(), [&] (VisualRig& g) { if (r < 100) g.lfos[(size_t) i].shape = r - 1; else g.lfos[(size_t) i].rate = r - 100; });
        });
    }
    VisualDirector& director;
    std::vector<Item> list;
    int hover = -2;
    bool dragging = false;
};

// How a route reacts: follows the source with an attack and a release, or steps on every pulse
class VisRouteEditor : public juce::Component
{
public:
    VisRouteEditor (Song& s, int index) : song (s), i (index)
    {
        const auto r = visact::readRig (song).routes[(size_t) i];
        mode.setItems ({ "follows the source", "steps on every pulse" });
        mode.setSelected (r.mode);
        mode.onChange = [this] (int v) { visact::editRig (song, [&] (VisualRig& g) { if (i < (int) g.routes.size()) { if (v == 1 && ! visSteppable (g.routes[(size_t) i].param)) return; if (v == 0 && ! visModulatable (g.routes[(size_t) i].param)) return; g.routes[(size_t) i].mode = v; } }); };
        addAndMakeVisible (mode);
        for (auto* sl : { &attack, &release })
        {
            sl->setSliderStyle (juce::Slider::LinearHorizontal);
            sl->setRange (0.0, sl == &attack ? 2000.0 : 4000.0, 1.0);
            sl->setSkewFactorFromMidPoint (sl == &attack ? 120.0 : 300.0);
            sl->setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20);
            sl->setTextValueSuffix (" ms");
            addAndMakeVisible (*sl);
        }
        attack.setValue (r.attack, juce::dontSendNotification);
        release.setValue (r.release, juce::dontSendNotification);
        attack.onValueChange = [this] { const float v = (float) attack.getValue(); visact::editRig (song, [&] (VisualRig& g) { if (i < (int) g.routes.size()) g.routes[(size_t) i].attack = v; }); };
        release.onValueChange = [this] { const float v = (float) release.getValue(); visact::editRig (song, [&] (VisualRig& g) { if (i < (int) g.routes.size()) g.routes[(size_t) i].release = v; }); };
        setSize (380, 132);
    }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (visui::th().card);
        g.setColour (visui::th().textDim);
        g.setFont (uiFont (12.5f));
        g.drawText ("Up", 12, 52, 60, 22, juce::Justification::centredLeft);
        g.drawText ("Down", 12, 84, 60, 22, juce::Justification::centredLeft);
    }
    void resized() override
    {
        mode.setBounds (12, 12, getWidth() - 24, 26);
        attack.setBounds (70, 52, getWidth() - 82, 22);
        release.setBounds (70, 84, getWidth() - 82, 22);
    }
private:
    Song& song;
    int i;
    VisChips mode;
    juce::Slider attack, release;
};

class VisRouteTable : public juce::Component
{
public:
    explicit VisRouteTable (VisualDirector& d) : director (d)
    {
        add.setButtonText ("+ Route");
        add.setTooltip ("A new route: the low end of the mix moves the zoom (change both). Or drag a source from the left onto a setting on the right");
        add.onClick = [this] { visact::addRoute (director.getSong(), kVisSrcBass, vpZoom); };
        addAndMakeVisible (add);
        scroll.setViewedComponent (&body, false);
        scroll.setScrollBarsShown (true, false);
        addAndMakeVisible (scroll);
    }
    void tick()
    {
        const auto rig = visact::readRig (director.getSong());
        juce::Array<juce::var> rs;
        for (auto& r : rig.routes) { rs.add (r.src); rs.add (r.param); rs.add (r.mode); }
        const auto key = juce::JSON::toString (juce::var (rs), true) + juce::String (director.getSong().numTracks);
        if (key != builtKey) { builtKey = key; rebuild (rig); }
        for (int i = 0; i < (int) rows.size() && i < (int) rig.routes.size(); ++i)
        {
            auto& row = *rows[(size_t) i];
            const auto& r = rig.routes[(size_t) i];
            if (! row.amount.isMouseButtonDown()) row.amount.setValue (r.amount * 100.0, juce::dontSendNotification);
            row.response.setButtonText (response (r));
            row.history[(size_t) row.at] = director.getBrain().routeLevel (i);
            row.at = (row.at + 1) % (int) row.history.size();
            row.spark.repaint();
        }
    }
    void paint (juce::Graphics& g) override
    {
        visui::box (g, getLocalBounds());
        visui::caption (g, "Routes", { 16, 12, 80, 20 });
        g.setColour (visui::th().textDim);
        g.setFont (uiFont (12.0f));
        g.drawText (rows.empty() ? "nothing moves yet: drag a source from the left onto a setting on the right" : "what moves what", 80, 12, getWidth() - 200, 20, juce::Justification::centredLeft, true);
    }
    void resized() override
    {
        add.setBounds (getWidth() - 100, 8, 84, 26);
        scroll.setBounds (getLocalBounds().reduced (8).withTrimmedTop (36));
        body.setSize (scroll.getWidth() - scroll.getScrollBarThickness(), juce::jmax (10, (int) rows.size() * 44));
        layoutRows();
    }
private:
    struct Spark : juce::Component
    {
        std::array<float, 90>* data = nullptr; int* at = nullptr;
        void paint (juce::Graphics& g) override
        {
            if (data == nullptr) return;
            juce::Path p;
            const int n = (int) data->size();
            for (int k = 0; k < n; ++k)
            {
                const float v = (*data)[(size_t) ((*at + k) % n)];
                const float x = (float) k / (n - 1) * getWidth(), y = getHeight() - 2.0f - v * (getHeight() - 4.0f);
                if (k == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            g.setColour (visui::th().accent);
            g.strokePath (p, juce::PathStrokeType (1.5f));
        }
    };
    struct Row
    {
        juce::ComboBox src, param;
        juce::TextButton response, remove;
        juce::Slider amount;
        Spark spark;
        std::array<float, 90> history {};
        int at = 0;
    };
    static juce::String response (const VisRoute& r)
    {
        if (r.mode == 1) return "steps on every pulse";
        return juce::String (juce::roundToInt (r.attack)) + " ms up, " + juce::String (juce::roundToInt (r.release)) + " ms down";
    }
    void rebuild (const VisualRig& rig)
    {
        rows.clear();
        auto& song = director.getSong();
        for (int i = 0; i < (int) rig.routes.size(); ++i)
        {
            const auto& r = rig.routes[(size_t) i];
            auto row = std::make_unique<Row>();
            int sel = 0;
            {
                const juce::ScopedLock sl (song.lock);
                for (int t = 0; t < song.numTracks; ++t) if (! song.tracks[t].joined) row->src.addItem (visui::trackLabel (song, t), 1 + t);
            }
            row->src.addSeparator();
            for (int s = kVisSrcBass; s < kVisSrcEnd; ++s) row->src.addItem (visSrcName (s), 1 + s);
            sel = 1 + r.src;
            row->src.setSelectedId (sel, juce::dontSendNotification);
            row->src.onChange = [this, i, b = &row->src] { const int s = b->getSelectedId() - 1; visact::editRig (director.getSong(), [&] (VisualRig& g) { if (i < (int) g.routes.size()) g.routes[(size_t) i].src = s; }); };
            juce::String group;
            for (int p = 0; p < kNumVisParams; ++p)
                if (r.mode == 1 ? visSteppable (p) : visModulatable (p))
                {
                    if (group != visParams()[(size_t) p].group) { group = visParams()[(size_t) p].group; row->param.addSectionHeading (group); }
                    row->param.addItem (visParamName (p, visact::read (director.getSong())), 1 + p);
                }
            row->param.setSelectedId (1 + r.param, juce::dontSendNotification);
            row->param.onChange = [this, i, b = &row->param] { const int p = b->getSelectedId() - 1; visact::editRig (director.getSong(), [&] (VisualRig& g) { if (i < (int) g.routes.size() && p >= 0) g.routes[(size_t) i].param = p; }); };
            row->response.setButtonText (response (r));
            row->response.setTooltip ("How it reacts: how fast it goes up and comes down, or whether it steps on every pulse");
            row->response.onClick = [this, i, b = &row->response]
            {
                juce::CallOutBox::launchAsynchronously (std::make_unique<VisRouteEditor> (director.getSong(), i), b->getScreenBounds(), nullptr);
            };
            row->amount.setSliderStyle (juce::Slider::LinearHorizontal);
            row->amount.setRange (-100.0, 100.0, 1.0);
            row->amount.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 20);
            row->amount.textFromValueFunction = [] (double v) { return (v > 0 ? "+" : "") + juce::String (juce::roundToInt (v)) + " %"; };
            row->amount.setValue (r.amount * 100.0, juce::dontSendNotification);
            row->amount.onValueChange = [this, i, sl = &row->amount] { const float v = (float) sl->getValue() / 100.0f; visact::editRig (director.getSong(), [&] (VisualRig& g) { if (i < (int) g.routes.size()) g.routes[(size_t) i].amount = v; }); };
            row->remove.setButtonText ("x");
            row->remove.setTooltip ("Remove this route");
            row->remove.onClick = [this, i] { visact::editRig (director.getSong(), [&] (VisualRig& g) { if (i < (int) g.routes.size()) g.routes.erase (g.routes.begin() + i); }); };
            row->spark.data = &row->history; row->spark.at = &row->at;
            for (juce::Component* c : { (juce::Component*) &row->src, (juce::Component*) &row->param, (juce::Component*) &row->response, (juce::Component*) &row->amount, (juce::Component*) &row->remove, (juce::Component*) &row->spark })
            {
                c->setWantsKeyboardFocus (false);
                body.addAndMakeVisible (*c);
            }
            rows.push_back (std::move (row));
        }
        resized();
        repaint();
    }
    void layoutRows()
    {
        const int w = body.getWidth();
        for (int i = 0; i < (int) rows.size(); ++i)
        {
            auto& row = *rows[(size_t) i];
            const int y = i * 44 + 6;
            auto r = juce::Rectangle<int> (6, y, w - 12, 32);
            const int unit = juce::jmax (60, (r.getWidth() - 40) / 7);
            row.src.setBounds (r.removeFromLeft (unit + unit / 3)); r.removeFromLeft (8);
            row.param.setBounds (r.removeFromLeft (unit + unit / 3)); r.removeFromLeft (8);
            row.remove.setBounds (r.removeFromRight (28).reduced (0, 3)); r.removeFromRight (6);
            row.amount.setBounds (r.removeFromRight (juce::jmax (120, unit + 20)).reduced (0, 4)); r.removeFromRight (8);
            row.spark.setBounds (r.removeFromRight (juce::jmax (60, unit)).reduced (0, 2)); r.removeFromRight (8);
            row.response.setBounds (r.reduced (0, 2));
        }
    }
    VisualDirector& director;
    juce::TextButton add;
    juce::Viewport scroll;
    juce::Component body;
    std::vector<std::unique_ptr<Row>> rows;
    juce::String builtKey;
};

class VisModPage : public VisPage
{
public:
    explicit VisModPage (VisualDirector& d) : VisPage (d), sources (d), routes (d), controls (d.getSong())
    {
        srcScroll.setViewedComponent (&sources, false);
        srcScroll.setScrollBarsShown (true, false);
        addAndMakeVisible (srcScroll);
        addAndMakeVisible (routes);
        ctlScroll.setViewedComponent (&controls, false);
        ctlScroll.setScrollBarsShown (true, false);
        addAndMakeVisible (ctlScroll);
        controls.showTags = true;
        controls.onDropSource = [this] (int src, int param) { visact::addRoute (song(), src, param); };
        controls.onMenu = [this] (int p) { visSettingMenu (director, p, controls.control (p), {}); };
    }
    juce::Rectangle<int> previewArea() const override { return preview; }
    void shownNow() override { sources.refresh(); }
    void tick() override
    {
        if (++slow % 8 == 0) sources.refresh(); else sources.repaint();
        routes.tick();
        controls.sync();
        controls.setModulated (director.getBrain().modulated());
        std::array<juce::String, kNumVisParams> tags;
        const auto rig = director.getRig();
        for (auto& r : rig.routes)
            if (r.param >= 0 && r.param < kNumVisParams)
            {
                auto& t = tags[(size_t) r.param];
                const auto name = visui::srcName (song(), r.src);
                t += (t.isEmpty() ? "" : "\n") + (r.mode == 1 ? name + " steps" : name + " " + visui::signedPercent (r.amount));
            }
        controls.setTags (tags);
        if (controls.getHeight() != controls.wantedHeight()) resized();
    }
    void paint (juce::Graphics& g) override
    {
        VisPage::paint (g);
        visui::box (g, srcScroll.getBounds().expanded (0, 0).withTrimmedTop (-34));
        visui::caption (g, "Sources" + visDot() + "drag onto a setting", srcScroll.getBounds().withHeight (20).translated (12, -26));
        visui::box (g, ctlScroll.getBounds().expanded (6, 6));
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        auto left = r.removeFromLeft (juce::jlimit (240, 300, getWidth() / 5));
        left.removeFromTop (34);
        srcScroll.setBounds (left);
        sources.setSize (left.getWidth() - srcScroll.getScrollBarThickness(), sources.wantedHeight());
        r.removeFromLeft (14);
        auto right = r.removeFromRight (juce::jlimit (300, 360, getWidth() / 4)).reduced (6);
        ctlScroll.setBounds (right);
        controls.setSize (right.getWidth() - ctlScroll.getScrollBarThickness(), controls.wantedHeight());
        controls.resized();
        r.removeFromRight (14);
        const int h = juce::jmin (r.getHeight() * 55 / 100, r.getWidth() * 9 / 16);
        preview = r.removeFromTop (h);
        r.removeFromTop (14);
        routes.setBounds (r);
    }
private:
    juce::Viewport srcScroll, ctlScroll;
    VisSourceList sources;
    VisRouteTable routes;
    VisualControls controls;
    juce::Rectangle<int> preview;
    int slow = 0;
};
} // namespace tk
