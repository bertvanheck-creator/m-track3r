#pragma once
// The page of the drum synth (engine 8, 0.3.271), shown by SampleView in place of the cards of the other synth models. Included by SampleView.h
// inside namespace tk. Its look follows the picture the user gave for 0.3.271, in the colours of the theme: cards with a line of the accent, dials with
// the value inside and the name under them, a round screen with the hit in the middle.
//   top:    the kit (a box with its name, step through, dice a whole kit), how the notes pick the pads (Kit / Melodic); undo / redo (placed by the page)
//   then:   the twelve pads (a click plays and chooses one; right-click: its menu), they light up while they sound
//   below:  the chosen pad: its name and six tabs (Tone, Noise, Metal, Click, Shape, Play). The cards of the tab stand in two columns; in the middle
//           the round screen (a click plays the hit, the dot on the ring sets the decay of the part) with the sound menu, dice, mutate and more under
//           it; at the right, under the cards, always the levels of the four parts (Source Mix)

// the two colours of the page, from the two accents of the theme: the frame (cards, rings, the round screen) takes the one nearer to violet, the lit
// things (the value of a dial, the chosen pad and tab, the levels) the other one, as in the picture the page was drawn after
namespace drumui
{
    inline float hueDist (juce::Colour c, float h) { const float d = std::abs (c.getHue() - h); return juce::jmin (d, 1.0f - d); }
    inline bool swapped() { const auto& P = synfx::pal(); return hueDist (P.mod, 0.7f) < hueDist (P.accent, 0.7f); }
    inline juce::Colour frame() { return swapped() ? synfx::pal().mod : synfx::pal().accent; }
    inline juce::Colour lite() { return swapped() ? synfx::pal().accent : synfx::pal().mod; }
    inline juce::String dot() { return juce::String ("  ") + juce::String::charToString ((juce::juce_wchar) 0x00b7) + "  "; }
}

// the dials and the level sliders of the drum page
struct DrumKnobLook : public juce::LookAndFeel_V4
{
    static int labelH (const juce::Component& s) { return juce::roundToInt (juce::jlimit (14.0f, 20.0f, (float) s.getHeight() * 0.21f)); }
    static float labelFont (int h) { return juce::jlimit (11.0f, 15.0f, (float) h * 0.8f); }
    juce::Slider::SliderLayout getSliderLayout (juce::Slider& s) override
    {
        juce::Slider::SliderLayout l;
        l.sliderBounds = s.getLocalBounds();
        if (s.isRotary()) { const int lh = labelH (s); l.textBoxBounds = { 0, s.getHeight() - lh, s.getWidth(), lh }; }
        return l;
    }
    int getSliderThumbRadius (juce::Slider&) override { return 10; }
    // the box under a dial shows its name; a click on it types a value
    void drawLabel (juce::Graphics& g, juce::Label& l) override
    {
        if (l.isBeingEdited()) { juce::LookAndFeel_V4::drawLabel (g, l); return; }
        const auto* s = dynamic_cast<juce::Slider*> (l.getParentComponent());
        g.setColour (synfx::ink().withAlpha (s != nullptr && ! s->isEnabled() ? 0.35f : 0.88f));
        g.setFont (uiFont (labelFont (l.getHeight()), false));
        g.drawFittedText (s != nullptr ? s->getName() : l.getText(), l.getLocalBounds(), juce::Justification::centred, 1, 0.7f);
    }
    juce::Font getLabelFont (juce::Label& l) override { return uiFont (labelFont (l.getHeight()), true); }
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const auto& P = synfx::pal();
        const float al = s.isEnabled() ? 1.0f : 0.35f;
        const auto area = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) (h - labelH (s) - 2));
        const float R = juce::jmax (8.0f, juce::jmin (area.getWidth() - 8.0f, area.getHeight() - 4.0f) * 0.5f), cx = area.getCentreX(), cy = area.getCentreY();
        const float lw = juce::jmax (2.4f, R * 0.085f), rr = R - lw * 0.5f;
        const bool bip = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
        const float av = a0 + pos * (a1 - a0), af = bip ? (a0 + a1) * 0.5f : a0;
        // the body: a dark disc a little inside the ring (dark in every theme, like the screens)
        const float br = R - lw * 2.2f;
        g.setGradientFill (juce::ColourGradient (P.well.brighter (0.4f).withMultipliedAlpha (al), cx, cy - br, P.well.darker (0.2f).withMultipliedAlpha (al), cx, cy + br, false));
        g.fillEllipse (cx - br, cy - br, br * 2.0f, br * 2.0f);
        // the track, the value on it, a dot at its end
        juce::Path tr; tr.addCentredArc (cx, cy, rr, rr, 0.0f, a0, a1, true);
        g.setColour ((P.light ? P.edge.darker (0.15f) : P.edge.brighter (0.6f)).withMultipliedAlpha (al));
        g.strokePath (tr, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (std::abs (av - af) > 0.005f)
        {
            juce::Path v; v.addCentredArc (cx, cy, rr, rr, 0.0f, juce::jmin (af, av), juce::jmax (af, av), true);
            g.setColour (drumui::lite().withAlpha (0.22f * al)); g.strokePath (v, juce::PathStrokeType (lw * 2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (drumui::lite().withMultipliedAlpha (al)); g.strokePath (v, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        const float dr = juce::jmax (2.5f, lw * 0.85f);
        g.setColour (juce::Colours::white.withAlpha (al)); g.fillEllipse (cx + rr * std::sin (av) - dr, cy - rr * std::cos (av) - dr, dr * 2.0f, dr * 2.0f);
        // the value in the middle
        g.setColour (P.lcdInk.withAlpha (al));
        g.setFont (uiFont (juce::jlimit (9.5f, 14.0f, br * 0.5f), true));
        g.drawFittedText (s.getTextFromValue (s.getValue()), juce::Rectangle<float> (cx - br + 2.0f, cy - 9.0f, br * 2.0f - 4.0f, 18.0f).toNearestInt(), juce::Justification::centred, 1, 0.6f);
    }
    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider& s) override
    {
        const auto& P = synfx::pal();
        const float al = s.isEnabled() ? 1.0f : 0.35f, cy = (float) y + (float) h * 0.5f, th = juce::jlimit (3.0f, 6.0f, (float) h * 0.18f);
        const auto track = juce::Rectangle<float> ((float) x, cy - th * 0.5f, (float) w, th);
        g.setColour ((P.light ? P.edge.darker (0.1f) : P.edge.brighter (0.45f)).withMultipliedAlpha (al)); g.fillRoundedRectangle (track, th * 0.5f);
        g.setColour (drumui::lite().withMultipliedAlpha (al)); g.fillRoundedRectangle (track.withRight (juce::jmax ((float) x, pos)), th * 0.5f);
        const float tr = juce::jlimit (6.0f, 10.0f, (float) h * 0.32f);
        g.setColour (drumui::lite().withAlpha (0.25f * al)); g.fillEllipse (pos - tr - 3.0f, cy - tr - 3.0f, (tr + 3.0f) * 2.0f, (tr + 3.0f) * 2.0f);
        g.setColour (juce::Colour (0xfff4f6fb).withMultipliedAlpha (al)); g.fillEllipse (pos - tr, cy - tr, tr * 2.0f, tr * 2.0f);
        g.setColour (drumui::lite().withMultipliedAlpha (al)); g.drawEllipse (pos - tr + 1.2f, cy - tr + 1.2f, tr * 2.0f - 2.4f, tr * 2.0f - 2.4f, 2.4f);
    }
};

// the buttons of the drum page: pills (lit in the second colour of the theme when chosen), a box with a name and an arrow, the arrows of the kit
class DrumPill : public juce::Button
{
public:
    enum Kind { Plain, Drop, Prev, Next };
    DrumPill() : juce::Button ({}) {}
    Kind kind = Plain;
    juce::String prefix;        // (Drop: the quiet word in front of the name)
    float fontSize = 15.0f;
    static float textW (const juce::String& s, float size) { return juce::GlyphArrangement::getStringWidth (uiFont (size, true), s); }
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto& P = synfx::pal();
        const auto r = getLocalBounds().toFloat().reduced (1.5f);
        const float rad = kind == Drop ? juce::jmin (12.0f, r.getHeight() * 0.5f) : r.getHeight() * 0.5f;
        const bool on = getToggleState();
        const float al = isEnabled() ? 1.0f : 0.4f;
        auto fill = on ? P.body.interpolatedWith (drumui::lite(), P.light ? 0.14f : 0.16f) : P.body.interpolatedWith (drumui::frame(), P.light ? 0.05f : 0.09f);
        if (over) fill = P.light ? fill.darker (0.04f) : fill.brighter (0.1f);
        if (down) fill = fill.darker (0.12f);
        if (on) { g.setColour (drumui::lite().withAlpha (0.16f * al)); g.drawRoundedRectangle (r.expanded (1.0f), rad + 1.0f, 3.0f); }
        g.setColour (fill.withMultipliedAlpha (al)); g.fillRoundedRectangle (r, rad);
        g.setColour ((on ? drumui::lite() : P.soft.interpolatedWith (drumui::frame(), 0.3f)).withMultipliedAlpha (al));
        g.drawRoundedRectangle (r, rad, on ? 1.8f : 1.1f);
        const auto ink = P.ink.withMultipliedAlpha (al);
        auto chevron = [&g] (juce::Point<float> c, float s, int dir)   // dir 0: down, -1: left, 1: right
        {
            juce::Path p;
            if (dir == 0) { p.startNewSubPath (c.x - s, c.y - s * 0.5f); p.lineTo (c.x, c.y + s * 0.5f); p.lineTo (c.x + s, c.y - s * 0.5f); }
            else { const float d = (float) dir; p.startNewSubPath (c.x - d * s * 0.5f, c.y - s); p.lineTo (c.x + d * s * 0.5f, c.y); p.lineTo (c.x - d * s * 0.5f, c.y + s); }
            g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        };
        g.setColour (ink);
        if (kind == Prev || kind == Next) { chevron (r.getCentre(), juce::jmin (6.0f, r.getHeight() * 0.18f), kind == Prev ? -1 : 1); return; }
        if (kind == Drop)
        {
            auto t = r.reduced (14.0f, 0.0f);
            chevron ({ t.getRight() - 6.0f, t.getCentreY() }, 5.0f, 0);
            t.removeFromRight (22.0f);
            if (prefix.isNotEmpty())
            {
                const auto pf = uiFont (fontSize - 1.0f, false);
                g.setColour (P.muted.withMultipliedAlpha (al)); g.setFont (pf);
                g.drawText (prefix, t.removeFromLeft (juce::GlyphArrangement::getStringWidth (pf, prefix) + 12.0f), juce::Justification::centredLeft);
            }
            g.setColour (ink); g.setFont (uiFont (fontSize + 1.0f, true));
            g.drawFittedText (getButtonText(), t.toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
            return;
        }
        g.setFont (uiFont (fontSize, true));
        g.drawFittedText (getButtonText(), r.reduced (8.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.7f);
    }
};

class DrumView : public juce::Component, private juce::Timer
{
public:
    DrumView (Song& s, Engine& e) : song (s), engine (e)
    {
        setWantsKeyboardFocus (false);
        static const char* tabNames[] = { "Tone", "Noise", "Metal", "Click", "Shape", "Play" };
        static const char* tabTips[] = { "The body of the drum: an oscillator with a pitch drop, or the ringing modes of a skin, a bar or a bell",
                                         "Noise through a filter: snares, claps, hats, breath",
                                         "Six square oscillators at metallic ratios: hi-hats, cymbals, cowbells",
                                         "A short transient on top: the beater, the stick, the attack",
                                         "What the whole pad goes through: transient shaper, drive, bit crush, EQ and filters",
                                         "How the pad plays: level, pan, tune, choke group, note off, velocity and the random change of every hit" };
        for (int t = 0; t < kTabs; ++t)
        {
            auto& b = tabs[t];
            b.setButtonText (tabNames[t]); b.setTooltip (tabTips[t]); b.setWantsKeyboardFocus (false);
            b.onClick = [this, t] { tab = t; for (int k = 0; k < kTabs; ++k) tabs[k].setToggleState (k == t, juce::dontSendNotification); layoutBody(); repaint(); };
            addAndMakeVisible (b);
        }
        tabs[0].setToggleState (true, juce::dontSendNotification);

        auto mkBtn = [this] (DrumPill& b, const char* text, const char* tip, std::function<void()> fn)
        {
            b.setButtonText (text); b.setTooltip (tip); b.setWantsKeyboardFocus (false); b.onClick = std::move (fn); addAndMakeVisible (b);
        };
        mkBtn (kitBtn, "Kit", "Load one of the kits: all twelve pads at once (undo brings the old ones back). Also: export and import a kit", [this] { kitMenu(); });
        mkBtn (prevKit, "", "The previous kit", [this] { stepKit (-1); });
        mkBtn (nextKit, "", "The next kit", [this] { stepKit (1); });
        mkBtn (diceKit, "Dice Kit", "A new kit: every pad gets a new sound of its kind (kick, snare, clap, hats, toms, cymbal)", [this] { rollKit(); });
        mkBtn (modeKit, "Kit", "Every note of the octave plays its own pad: C the kick, D the snare, F# the closed hat ... (every octave the same)", [this] { setMode (0); });
        mkBtn (modeMel, "Melodic", "Every note plays one pad at the pitch of the note: an 808 bass line, tuned toms, a melody of bells", [this] { setMode (1); });
        mkBtn (melPad, "Pad", "The pad the melodic mode plays", [this] { melPadMenu(); });
        mkBtn (soundBtn, "Sounds", "Load another sound into this pad (69 sounds in eight kinds)", [this] { soundMenu(); });
        mkBtn (diceBtn, "Dice", "A new sound of the same kind for this pad (hold Shift: choose the kind)", [this] { dicePad (juce::ModifierKeys::currentModifiers.isShiftDown()); });
        mkBtn (mutateBtn, "Mutate", "The same sound, a little different: every dial that is used moves a bit", [this] { mutatePad (0.12f); });
        mkBtn (moreBtn, "More", "Copy, paste, swap, rename, start from a plain pad", [this] { padMenu (padSel); });
        kitBtn.kind = DrumPill::Drop; kitBtn.prefix = "Kit";
        melPad.kind = DrumPill::Drop; melPad.prefix = "Pad";
        prevKit.kind = DrumPill::Prev; nextKit.kind = DrumPill::Next;
        for (auto* b : { &soundBtn, &diceBtn, &mutateBtn, &moreBtn }) b->fontSize = 13.5f;
        for (auto* b : { &modeKit, &modeMel }) b->setClickingTogglesState (false);

        for (int k = 0; k < 4; ++k)   // the levels of the four parts of the pad, always at hand
        {
            auto& m = mix[k];
            m.setSliderStyle (juce::Slider::LinearHorizontal); m.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            m.setRange (0.0, 1.0, 0.001); m.setWantsKeyboardFocus (false);
            m.setLookAndFeel (&knobLook);
            static const char* mk[4] = { "tl", "nl", "xl", "cl" };
            mixKey[k] = drum::findKey (mk[k]);
            m.setTooltip (juce::String ("The level of the ") + (k == 0 ? "tone" : k == 1 ? "noise" : k == 2 ? "metal" : "click") + " part. Double-click: off");
            m.setDoubleClickReturnValue (true, 0.0);
            m.onValueChange = [this, k, &m] { if (! syncing) setKey (*mixKey[k], (float) m.getValue(), &m); };
            addAndMakeVisible (m);
        }

        // every setting of a pad: a dial, or a box of choices
        const auto& ks = drum::keys();
        items.resize (ks.size());
        for (size_t i = 0; i < ks.size(); ++i)
        {
            const auto& k = ks[i];
            auto& it = items[i];
            it.key = &k;
            it.label = titleCase (k.label);
            if (k.unit == drum::Choice)
            {
                it.cb = std::make_unique<juce::ComboBox>();
                it.cb->addItemList (drum::choiceNames (k), 1);
                it.cb->setTooltip (juce::String (k.label) + ": " + k.tip);
                it.cb->setWantsKeyboardFocus (false);
                auto* cb = it.cb.get();
                it.cb->onChange = [this, cb, &k] { if (! syncing && cb->getSelectedItemIndex() >= 0) setKey (k, (float) cb->getSelectedItemIndex(), cb); };
                styleCombo (*it.cb);
                addChildComponent (*it.cb);
            }
            else
            {
                it.sl = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
                auto& sl = *it.sl;
                if (k.log && k.lo > 0.0f)
                    sl.setNormalisableRange ({ (double) k.lo, (double) k.hi,
                                               [] (double s, double e, double n) { return s * std::pow (e / s, n); },
                                               [] (double s, double e, double v) { return std::log (v / s) / std::log (e / s); } });
                else sl.setRange (k.lo, k.hi, k.unit == drum::Count ? 1.0 : 0.0);
                sl.setName (it.label);
                sl.setTooltip (juce::String (k.label) + ": " + k.tip + ". Click the name to type a value. Double-click the dial: back to the value of a plain pad");
                sl.setWantsKeyboardFocus (false);
                sl.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 54, 16);
                sl.textFromValueFunction = [&k] (double v) { return drum::text (k, (float) v); };
                sl.valueFromTextFunction = [&k] (const juce::String& t) { return (double) parseValue (k, t); };
                sl.setDoubleClickReturnValue (true, drum::get (drum::defaults(), k));
                sl.setLookAndFeel (&knobLook);
                sl.setColour (juce::Slider::textBoxTextColourId, synfx::ink());
                sl.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack); sl.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
                sl.setColour (juce::Slider::textBoxHighlightColourId, drumui::frame().withAlpha (0.4f));
                auto* raw = &sl;
                sl.onValueChange = [this, raw, &k] { if (! syncing) setKey (k, (float) raw->getValue(), raw); };
                addChildComponent (sl);
            }
        }
        // where every setting stands: tab, card, column (a key may carry a shorter name for its card: "pa=Amount")
        for (int t = 0; t < kTabs; ++t)
            for (const auto& bx : boxDefs (t))
            {
                Box b; b.title = bx.title; b.tab = t; b.col = bx.col; b.show = bx.show; b.graph = bx.graph;
                for (const char* spec : bx.keys)
                {
                    const juce::String sp (spec);
                    const auto key = sp.upToFirstOccurrenceOf ("=", false, false), name = sp.fromFirstOccurrenceOf ("=", false, false);
                    for (size_t i = 0; i < ks.size(); ++i)
                        if (key == ks[i].key)
                        {
                            b.items.push_back ((int) i); items[i].tab = t;
                            if (name.isNotEmpty()) { items[i].label = name; if (items[i].sl) items[i].sl->setName (name); }
                        }
                }
                boxes.push_back (std::move (b));
            }
        startTimerHz (30);
    }
    ~DrumView() override
    {
        stopTimer();
        for (auto& it : items) if (it.sl) it.sl->setLookAndFeel (nullptr);
        for (auto& m : mix) m.setLookAndFeel (nullptr);
    }

    std::function<void (const void*)> onBefore;   // before a change: the undo step (changes with the same key in a row are one step)
    std::function<void()> onAfter;               // after a change
    std::function<void()> onRenamed;             // a kit gave the instrument a new name

    void setInstrument (int i) { if (i != inst) { inst = i; padSel = 0; } refresh(); }
    int selectedPad() const { return padSel; }
    void selectPad (int p, bool play)
    {
        padSel = juce::jlimit (0, drum::kPads - 1, p);
        refresh();
        if (play) audition (padSel);
    }
    int shownTab() const { return tab; }
    void showTab (int t) { if (t >= 0 && t < kTabs) tabs[t].onClick(); }

    // the values of the chosen pad into the controls
    void refresh()
    {
        const auto* in = drumInst();
        syncing = true;
        if (in != nullptr)
        {
            const auto& p = in->dPads[(size_t) padSel];
            for (auto& it : items)
            {
                const float v = drum::get (p, *it.key);
                if (it.sl) it.sl->setValue (v, juce::dontSendNotification);
                if (it.cb) it.cb->setSelectedItemIndex ((int) std::lround (v), juce::dontSendNotification);
            }
            for (int k = 0; k < 4; ++k) mix[k].setValue (drum::get (p, *mixKey[k]), juce::dontSendNotification);
            modeKit.setToggleState (in->dkMode == 0, juce::dontSendNotification);
            modeMel.setToggleState (in->dkMode == 1, juce::dontSendNotification);
            melPad.setVisible (in->dkMode == 1);
            melPad.setButtonText (noteOf (in->dkPad) + "  " + in->dPads[(size_t) in->dkPad].name);
            kitBtn.setButtonText (in->name);
        }
        syncing = false;
        updateEnabled();
        picDirty = true;
        layoutAll();
        repaint();
    }

    // dev: a picture of the page with pad p chosen and tab t shown
    void testShow (int p, int t) { selectPad (p, false); showTab (t); renderPicture(); }

    void paint (juce::Graphics& g) override
    {
        if (picDirty && picLo.empty()) renderPicture();   // (the first time at once; later changes are drawn by the timer)
        const auto& P = synfx::pal();
        g.fillAll (P.page);
        const auto* in = drumInst();
        if (in == nullptr) return;
        for (int i = 0; i < drum::kPads; ++i) paintPad (g, i, *in);
        if (editR.isEmpty()) return;
        {   // the panel of the chosen pad
            const auto e = editR.toFloat();
            g.setColour (P.page.interpolatedWith (drumui::frame(), P.light ? 0.04f : 0.07f)); g.fillRoundedRectangle (e, 14.0f);
            g.setColour (drumui::frame().withAlpha (0.18f)); g.drawRoundedRectangle (e.reduced (0.5f), 14.0f, 1.0f);
        }
        {   // its name
            const auto& p = in->dPads[(size_t) padSel];
            auto h = headR;
            g.setColour (padColour (padSel, *in)); g.fillRoundedRectangle ((float) h.getX(), (float) h.getCentreY() - 22.0f, 5.0f, 44.0f, 2.5f);
            h.removeFromLeft (20);
            g.setColour (P.muted); g.setFont (uiFont (13.5f, false));
            g.drawText ("Pad " + juce::String (padSel + 1) + drumui::dot() + noteOf (padSel) + drumui::dot() + categoryOf (padSel, *in),
                        h.getX(), h.getCentreY() - 25, h.getWidth(), 18, juce::Justification::centredLeft);
            g.setColour (P.ink); g.setFont (uiFont (27.0f, true));
            g.drawFittedText (p.name, h.getX(), h.getCentreY() - 7, h.getWidth(), 32, juce::Justification::centredLeft, 1, 0.7f);
        }
        paintOrb (g, *in);
        for (const auto& b : boxes) if (! b.r.isEmpty()) paintCard (g, b);
        if (! mixCard.isEmpty()) paintMix (g);
    }

    void resized() override { layoutAll(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        orbDrag = false;
        for (int i = 0; i < drum::kPads; ++i)
            if (padR[i].contains (e.getPosition()))
            {
                if (e.mods.isPopupMenu()) { padSel = i; refresh(); padMenu (i); return; }
                selectPad (i, true);
                return;
            }
        if (onHandle (e.position)) { orbDrag = true; return; }
        if (onOrb (e.position)) audition (padSel);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! orbDrag || drumInst() == nullptr) return;
        const auto c = orbR.toFloat().getCentre();
        const float a = std::atan2 (e.position.x - c.x, c.y - e.position.y);
        const auto* hk = orbKey();
        setKey (*hk, drum::fromNorm (*hk, juce::jlimit (0.0f, 1.0f, (a + kArc) / (2.0f * kArc))), &orbDrag);
        syncOne (*hk);
        repaint (orbR.expanded (30));
    }
    void mouseUp (const juce::MouseEvent&) override { orbDrag = false; }
    void mouseMove (const juce::MouseEvent& e) override
    {
        bool pad = false;
        for (const auto& r : padR) pad = pad || r.contains (e.getPosition());
        setMouseCursor (onHandle (e.position) ? juce::MouseCursor::DraggingHandCursor
                                              : (pad || onOrb (e.position)) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (padR[padSel].contains (e.getPosition()) || headR.contains (e.getPosition())) rename();
    }

private:
    static constexpr int kTabs = 6;
    static constexpr float kArc = 2.35619449f;   // (the dot on the round screen moves from -135 to +135 degrees, as a dial)
    struct Item { const drum::Key* key = nullptr; std::unique_ptr<juce::Slider> sl; std::unique_ptr<juce::ComboBox> cb; int tab = -1; juce::String label; juce::Rectangle<int> lblR; bool lblAbove = false; };
    struct Box { juce::String title; int tab = 0, col = 0, show = 0; bool graph = false; std::vector<int> items; juce::Rectangle<int> r, graphR; };
    struct BoxDef { const char* title; int col; int show; bool graph; std::vector<const char*> keys; };   // show: 0 always, 1 only for the oscillator, 2 only for the modes

    static const std::vector<BoxDef>& boxDefs (int t)
    {
        static const std::vector<BoxDef> d[kTabs] = {
            { { "Body", 0, 0, false, { "tm", "tw", "tf", "ts", "tph" } }, { "Pitch Envelope", 0, 0, true, { "pa=Amount", "pd=Time", "pc=Curve", "pu=Punch", "put=Punch Time" } },
              { "Amplitude", 1, 0, false, { "ta", "th", "td", "tc" } }, { "FM", 1, 1, false, { "fa=Amount", "fr=Ratio", "fd=Time" } }, { "Modes", 1, 2, false, { "mp", "md", "ms", "mh" } } },
            { { "Noise", 0, 0, false, { "nc", "nw" } }, { "Filter", 0, 0, false, { "nf", "nfc", "nr", "ne=Env", "ned=Env Time" } },
              { "Amplitude", 1, 0, false, { "na", "nd", "ncu" } }, { "Bursts (Clap)", 1, 0, false, { "ncl", "ncg=Gap", "ncr=Loose" } } },
            { { "Oscillators", 0, 0, false, { "xs", "xf", "xsp", "xr" } }, { "Filter", 0, 0, false, { "xft", "xc", "xre" } }, { "Amplitude", 1, 0, false, { "xa", "xd", "xcu" } } },
            { { "Click", 0, 0, false, { "ct", "cto", "cle" } } },
            { { "Transient", 0, 0, false, { "sn", "bo" } }, { "Drive", 0, 0, false, { "dt=Type", "dr", "cr" } }, { "Filters", 0, 0, false, { "hp", "lp" } },
              { "EQ", 1, 0, false, { "el", "elf=Low Freq", "em", "emf=Mid Freq", "emq", "eh", "ehf=High Freq" } } },
            { { "Output", 0, 0, false, { "lv", "pn", "tu", "ln" } }, { "Trigger", 0, 0, false, { "ch", "gt", "pl", "gr", "kt" } },
              { "Velocity", 1, 0, false, { "vl=Level", "vt=Tone", "vp=Pitch", "vd=Decay" } }, { "Random", 1, 0, false, { "rp=Pitch", "rl=Level", "rt=Tone", "rd=Decay" } } } };
        return d[juce::jlimit (0, kTabs - 1, t)];
    }
    static juce::String titleCase (const juce::String& s)
    {
        auto w = juce::StringArray::fromTokens (s, " ", "");
        for (auto& x : w) if (x.isNotEmpty()) x = x.substring (0, 1).toUpperCase() + x.substring (1);
        return w.joinIntoString (" ");
    }

    Song& song;
    Engine& engine;
    DrumKnobLook knobLook;   // (before the controls: it must outlive them)
    int inst = -1, padSel = 0, tab = 0, kitIdx = -1;
    bool syncing = false, picDirty = true, orbDrag = false;
    std::vector<Item> items;
    std::vector<Box> boxes;
    DrumPill tabs[kTabs];
    DrumPill kitBtn, prevKit, nextKit, diceKit, modeKit, modeMel, melPad, soundBtn, diceBtn, mutateBtn, moreBtn;
    juce::Slider mix[4];
    const drum::Key* mixKey[4] {};
    juce::Rectangle<int> padR[drum::kPads], editR, headR, bodyR, colR[2], mixCard, mixRow[4], orbR, hintR;
    float zNow = 1.0f;
    float glow[drum::kPads] {};
    std::vector<float> picLo, picHi;   // the start of the hit as a wave: the lowest and the highest sample of every column (-1 .. 1)
    float picSecs = 1.0f, picWin = 0.1f;
    std::unique_ptr<DrumPad> clip;        // a copied pad
    std::unique_ptr<juce::FileChooser> chooser;

    const Instrument* drumInst() const
    {
        return inst >= 0 && inst < (int) song.instruments.size() && song.instruments[(size_t) inst].type == Instrument::Synth && song.instruments[(size_t) inst].engine == 8
                   ? &song.instruments[(size_t) inst] : nullptr;
    }
    static juce::String noteOf (int pad) { static const char* n[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; return n[juce::jlimit (0, 11, pad)]; }
    static juce::String roleOf (int pad) { static const char* r[12] = { "Kick", "Perc", "Snare", "Clap", "Kick", "Tom", "Hat", "Tom", "Hat", "Tom", "Hat", "Cymbal" }; return r[juce::jlimit (0, 11, pad)]; }
    static juce::String categoryOf (int pad, const Instrument& in)
    {
        const int s = drum::findSound (in.dPads[(size_t) pad].name);
        if (s >= 0) return drum::sounds()[(size_t) s].cat;
        for (const auto& c : drum::categories()) if (in.dPads[(size_t) pad].name.startsWithIgnoreCase (c) || in.dPads[(size_t) pad].name.containsIgnoreCase (c)) return c;
        return roleOf (pad);
    }
    static juce::Colour catColour (const juce::String& c)
    {
        if (c == "Kick") return juce::Colour (0xffff8a3d);
        if (c == "Snare") return juce::Colour (0xffff5c7a);
        if (c == "Clap") return juce::Colour (0xffff7fd1);
        if (c == "Hat") return juce::Colour (0xff3fd6e8);
        if (c == "Tom") return juce::Colour (0xffa98bff);
        if (c == "Cymbal") return juce::Colour (0xffffd447);
        if (c == "FX") return juce::Colour (0xff7d9bff);
        return juce::Colour (0xff5fe08f);   // Perc
    }
    static juce::Colour padColour (int pad, const Instrument& in)
    {
        const auto c = catColour (categoryOf (pad, in));
        return synfx::light() ? c.withMultipliedBrightness (0.78f).withMultipliedSaturation (1.1f) : c;
    }
    static juce::Colour partColour (int k)
    {
        static const juce::uint32 c[4] = { 0xffff8a3d, 0xffa98bff, 0xff3fd6e8, 0xffffd447 };
        const auto col = juce::Colour (c[juce::jlimit (0, 3, k)]);
        return synfx::light() ? col.withMultipliedBrightness (0.75f) : col;
    }
    static void styleCombo (juce::ComboBox& cb)
    {
        const auto& P = synfx::pal();
        cb.setColour (juce::ComboBox::backgroundColourId, P.well.interpolatedWith (drumui::frame(), 0.08f)); cb.setColour (juce::ComboBox::textColourId, P.lcdInk);
        cb.setColour (juce::ComboBox::outlineColourId, P.soft.interpolatedWith (drumui::frame(), 0.3f)); cb.setColour (juce::ComboBox::arrowColourId, P.lcdInk);
    }
    // a value typed into the box of a dial: the number, with ms / kHz / % / st understood
    static float parseValue (const drum::Key& k, const juce::String& text)
    {
        auto t = text.trim().toLowerCase();
        double v = t.getDoubleValue();
        if (k.unit == drum::Pan) { if (t.startsWith ("c")) return 0.0f; v = t.retainCharacters ("0123456789.").getDoubleValue() / 100.0 * (t.startsWith ("l") ? -1.0 : 1.0); }
        else if (k.unit == drum::Sec) { if (t.contains ("ms") || ! t.contains ("s")) v /= t.contains ("ms") ? 1000.0 : 1.0; }
        else if (k.unit == drum::Hz) { if (t.contains ("k")) v *= 1000.0; }
        else if (k.unit == drum::Pct || k.unit == drum::Signed) v /= 100.0;
        return juce::jlimit (k.lo, k.hi, (float) v);
    }

    // ---- changes
    template <typename F> void edit (const void* key, F&& change)
    {
        if (drumInst() == nullptr) return;
        if (onBefore) onBefore (key);
        {
            const juce::ScopedLock sl (song.lock);
            change (song.instruments[(size_t) inst]);
        }
        if (onAfter) onAfter();
        picDirty = true;
    }
    void setKey (const drum::Key& k, float v, const void* key)
    {
        edit (key, [&] (Instrument& in) { drum::set (in.dPads[(size_t) padSel], k, v); });
        if (k.unit == drum::Choice || &k == mixKey[0] || &k == mixKey[1] || &k == mixKey[2] || &k == mixKey[3]) { updateEnabled(); repaint(); }
        if (std::strcmp (k.key, "tl") == 0 || std::strcmp (k.key, "nl") == 0 || std::strcmp (k.key, "xl") == 0 || std::strcmp (k.key, "cl") == 0) syncOne (k);
    }
    void syncOne (const drum::Key& k)   // (the same setting shown twice: the level in the tab and in the mixer of the card)
    {
        const auto* in = drumInst();
        if (in == nullptr) return;
        syncing = true;
        const float v = drum::get (in->dPads[(size_t) padSel], k);
        for (auto& it : items) if (it.key == &k && it.sl) it.sl->setValue (v, juce::dontSendNotification);
        for (int m = 0; m < 4; ++m) if (mixKey[m] == &k) mix[m].setValue (v, juce::dontSendNotification);
        syncing = false;
    }
    void setPad (int p, const DrumPad& pad)
    {
        edit (nullptr, [&] (Instrument& in) { in.dPads[(size_t) p] = pad; drum::clamp (in.dPads[(size_t) p]); });
        refresh();
    }
    void setMode (int m)
    {
        edit (nullptr, [&] (Instrument& in) { in.dkMode = m; if (m == 1) in.dkPad = padSel; });
        refresh();
    }
    void applyKit (int k)
    {
        const auto& kits = drum::kits();
        k = (k % (int) kits.size() + (int) kits.size()) % (int) kits.size();
        kitIdx = k;
        edit (nullptr, [&] (Instrument& in) { drum::applyKit (in.dPads, k); in.name = juce::String (kits[(size_t) k].name) + " Kit"; });
        refresh();
        if (onRenamed) onRenamed();
        audition (padSel);
    }
    void stepKit (int d)
    {
        if (kitIdx < 0) if (const auto* in = drumInst()) kitIdx = drum::findKit (in->name.upToLastOccurrenceOf (" Kit", false, false));
        applyKit (kitIdx < 0 ? 0 : kitIdx + d);
    }
    void rollKit()
    {
        const auto seed = (unsigned) juce::Time::getMillisecondCounter();
        edit (nullptr, [&] (Instrument& in)
        {
            static const char* roles[12] = { "Kick", "Perc", "Snare", "Clap", "Kick", "Tom", "Hat", "Tom", "Hat", "Tom", "Hat", "Cymbal" };
            for (int i = 0; i < drum::kPads; ++i)
            {
                auto p = drum::generate (roles[i], seed + (unsigned) i * 7919u);
                if (i == 6 || i == 8) { p.xDec = juce::jmin (p.xDec, 0.08f); p.nDec = juce::jmin (p.nDec, 0.06f); p.name = i == 6 ? "Closed Hat" : "Pedal Hat"; }
                if (i == 10) { p.xDec = juce::jmax (p.xDec, 0.3f); p.nDec = juce::jmax (p.nDec, 0.22f); p.name = "Open Hat"; }
                if (i == 5 || i == 7 || i == 9) { const auto low = drum::generate ("Tom", seed); p = low; p.tFreq = low.tFreq * (i == 5 ? 0.8f : i == 7 ? 1.12f : 1.5f); p.name = i == 5 ? "Low Tom" : i == 7 ? "Mid Tom" : "High Tom"; }
                if (i == 6 || i == 8 || i == 10) p.choke = 1;
                in.dPads[(size_t) i] = p;
            }
            in.name = "Dice Kit";
        });
        kitIdx = -1;
        refresh();
        if (onRenamed) onRenamed();
        audition (padSel);
    }
    void dicePad (bool chooseKind)
    {
        const auto* in = drumInst();
        if (in == nullptr) return;
        auto go = [this] (const juce::String& cat) { auto p = drum::generate (cat, (unsigned) juce::Time::getMillisecondCounter() ^ (unsigned) (padSel * 977)); setPad (padSel, p); audition (padSel); };
        if (! chooseKind) { go (categoryOf (padSel, *in)); return; }
        juce::PopupMenu m;
        const auto cats = drum::categories();
        for (int i = 0; i < cats.size(); ++i) m.addItem (i + 1, "A new " + cats[i].toLowerCase());
        juce::Component::SafePointer<DrumView> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&diceBtn), [safe, cats, go] (int r) { if (safe != nullptr && r > 0) go (cats[r - 1]); });
    }
    void mutatePad (float amount)
    {
        const auto* in = drumInst();
        if (in == nullptr) return;
        setPad (padSel, drum::mutate (in->dPads[(size_t) padSel], amount, (unsigned) juce::Time::getMillisecondCounter()));
        audition (padSel);
    }
    void rename()
    {
        const auto* in = drumInst();
        if (in == nullptr) return;
        auto* w = new juce::AlertWindow ("Rename pad", "The name of pad " + juce::String (padSel + 1) + " (" + noteOf (padSel) + ")", juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", in->dPads[(size_t) padSel].name);
        w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<DrumView> safe (this);
        const int p = padSel;
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, p] (int r)
        {
            const auto name = w->getTextEditorContents ("name").trim().substring (0, 24);
            if (safe != nullptr && r == 1 && name.isNotEmpty()) { safe->edit (nullptr, [&] (Instrument& in) { in.dPads[(size_t) p].name = name; }); safe->refresh(); }
        }), true);
    }

    // ---- menus
    void kitMenu()
    {
        juce::PopupMenu m;
        const auto& kits = drum::kits();
        for (int i = 0; i < (int) kits.size(); ++i) m.addItem (i + 1, kits[(size_t) i].name, true, i == kitIdx);
        m.addSeparator();
        m.addItem (500, "Dice a whole kit");
        m.addSeparator();
        m.addItem (600, "Export kit...");
        m.addItem (601, "Import kit...");
        juce::Component::SafePointer<DrumView> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&kitBtn), [safe] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            if (r == 500) safe->rollKit();
            else if (r == 600) safe->exportKit();
            else if (r == 601) safe->importKit();
            else safe->applyKit (r - 1);
        });
    }
    void soundMenu()
    {
        const auto* in = drumInst();
        if (in == nullptr) return;
        juce::PopupMenu m;
        const auto& s = drum::sounds();
        for (const auto& cat : drum::categories())
        {
            juce::PopupMenu sub;
            for (int i = 0; i < (int) s.size(); ++i) if (cat == s[(size_t) i].cat) sub.addItem (i + 1, s[(size_t) i].name, true, in->dPads[(size_t) padSel].name == s[(size_t) i].name);
            m.addSubMenu (cat, sub);
        }
        juce::Component::SafePointer<DrumView> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&soundBtn), [safe] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            safe->setPad (safe->padSel, drum::sound (r - 1));
            safe->audition (safe->padSel);
        });
    }
    void padMenu (int p)
    {
        const auto* in = drumInst();
        if (in == nullptr) return;
        juce::PopupMenu m, swap, copyTo, sounds, dice;
        const auto& s = drum::sounds();
        for (const auto& cat : drum::categories())
        {
            juce::PopupMenu sub;
            for (int i = 0; i < (int) s.size(); ++i) if (cat == s[(size_t) i].cat) sub.addItem (1000 + i, s[(size_t) i].name, true, in->dPads[(size_t) p].name == s[(size_t) i].name);
            sounds.addSubMenu (cat, sub);
        }
        const auto cats = drum::categories();
        for (int i = 0; i < cats.size(); ++i) dice.addItem (2000 + i, "A new " + cats[i].toLowerCase());
        for (int i = 0; i < drum::kPads; ++i) if (i != p) { swap.addItem (300 + i, noteOf (i) + "  " + in->dPads[(size_t) i].name); copyTo.addItem (400 + i, noteOf (i) + "  " + in->dPads[(size_t) i].name); }
        m.addSectionHeader ("Pad " + juce::String (p + 1) + " (" + noteOf (p) + "): " + in->dPads[(size_t) p].name);
        m.addSubMenu ("Sound", sounds);
        m.addSubMenu ("Dice", dice);
        m.addItem (10, "Mutate a little");
        m.addItem (11, "Mutate more");
        m.addSeparator();
        m.addItem (20, "Copy pad");
        m.addItem (21, "Paste pad", clip != nullptr);
        m.addSubMenu ("Swap with", swap);
        m.addSubMenu ("Copy to", copyTo);
        m.addSeparator();
        m.addItem (30, "Rename...");
        m.addItem (31, "Plain pad (every setting on its default)");
        juce::Component::SafePointer<DrumView> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options(), [safe, p, cats] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            auto* in = safe->drumInst();
            if (in == nullptr) return;
            safe->padSel = p;
            if (r >= 2000) { safe->setPad (p, drum::generate (cats[r - 2000], (unsigned) juce::Time::getMillisecondCounter())); safe->audition (p); }
            else if (r >= 1000) { safe->setPad (p, drum::sound (r - 1000)); safe->audition (p); }
            else if (r >= 400) { const auto src = in->dPads[(size_t) p]; safe->setPad (r - 400, src); }
            else if (r >= 300)
            {
                const int o = r - 300;
                safe->edit (nullptr, [&] (Instrument& x) { std::swap (x.dPads[(size_t) p], x.dPads[(size_t) o]); });
                safe->refresh();
            }
            else if (r == 10) safe->mutatePad (0.12f);
            else if (r == 11) safe->mutatePad (0.35f);
            else if (r == 20) safe->clip = std::make_unique<DrumPad> (in->dPads[(size_t) p]);
            else if (r == 21 && safe->clip != nullptr) safe->setPad (p, *safe->clip);
            else if (r == 30) safe->rename();
            else if (r == 31) { DrumPad plain; plain.name = "Pad " + juce::String (p + 1); safe->setPad (p, plain); }
        });
    }
    void melPadMenu()
    {
        const auto* in = drumInst();
        if (in == nullptr) return;
        juce::PopupMenu m;
        for (int i = 0; i < drum::kPads; ++i) m.addItem (i + 1, noteOf (i) + "  " + in->dPads[(size_t) i].name, true, i == in->dkPad);
        juce::Component::SafePointer<DrumView> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&melPad), [safe] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            safe->edit (nullptr, [&] (Instrument& in) { in.dkPad = r - 1; });
            safe->refresh();
        });
    }
    void exportKit()
    {
        const auto* in = drumInst();
        if (in == nullptr) return;
        juce::Array<juce::var> pads;
        for (const auto& p : in->dPads) pads.add (drum::toVar (p));
        auto* o = new juce::DynamicObject();
        o->setProperty ("m3kit", 1); o->setProperty ("name", in->name); o->setProperty ("pads", pads);
        const auto text = juce::JSON::toString (juce::var (o));
        chooser = std::make_unique<juce::FileChooser> ("Export drum kit", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (juce::File::createLegalFileName (in->name) + ".m3kit"), "*.m3kit");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                              [text] (const juce::FileChooser& fc) { const auto f = fc.getResult(); if (f != juce::File()) f.withFileExtension ("m3kit").replaceWithText (text); });
    }
    void importKit()
    {
        chooser = std::make_unique<juce::FileChooser> ("Import drum kit", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.m3kit");
        juce::Component::SafePointer<DrumView> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (safe == nullptr || ! f.existsAsFile() || f.getSize() > 1024 * 1024) return;
            const auto v = juce::JSON::parse (f.loadFileAsString());
            auto* pads = v["pads"].getArray();
            if (pads == nullptr) return;
            safe->edit (nullptr, [&] (Instrument& in)
            {
                for (int k = 0; k < juce::jmin (drum::kPads, pads->size()); ++k) in.dPads[(size_t) k] = drum::fromVar ((*pads)[k]);
                if (v["name"].toString().isNotEmpty()) in.name = v["name"].toString().substring (0, 40);
            });
            safe->refresh();
            if (safe->onRenamed) safe->onRenamed();
        });
    }

    // ---- sound
    void audition (int p)
    {
        if (drumInst() == nullptr) return;
        engine.previewPad (song.numTracks - 1, inst, p, 1.0f);
    }

    // ---- what is shown
    void updateEnabled()
    {
        const auto* in = drumInst();
        if (in == nullptr) return;
        const auto& p = in->dPads[(size_t) padSel];
        auto on = [&] (const char* key)
        {
            const bool osc = p.tMode == 0;
            const std::string k (key);
            if (k == "tw" || k == "fa" || k == "fr" || k == "fd") return osc;
            if (k == "mp" || k == "md" || k == "ms" || k == "mh") return ! osc;
            if (k == "ncg" || k == "ncr") return p.nClap > 1;
            if (k == "gr") return p.gate == 1;
            if (k == "dt") return p.drive > 0.0f;
            if (k == "elf") return p.eqLo != 0.0f;
            if (k == "emf" || k == "emq") return p.eqMid != 0.0f;
            if (k == "ehf") return p.eqHi != 0.0f;
            if (k == "ned") return p.nFEnv != 0.0f;
            return true;
        };
        for (auto& it : items)
        {
            const bool e = on (it.key->key);
            if (it.sl && it.sl->isEnabled() != e) it.sl->setEnabled (e);
            if (it.cb && it.cb->isEnabled() != e) it.cb->setEnabled (e);
        }
        // the tabs of a part that is off are greyed a little: the level is the first thing to turn up there
        static const char* lv[4] = { "tl", "nl", "xl", "cl" };
        for (int t = 0; t < 4; ++t) tabs[t].setAlpha (drum::get (p, *drum::findKey (lv[t])) > 0.0f ? 1.0f : 0.55f);
        // the oscillator shows the card of its FM, the modes their own card
        if (oscShown != (p.tMode == 0)) { oscShown = p.tMode == 0; layoutBody(); }
    }
    bool oscShown = true;
    bool shown (const Box& b) const
    {
        if (b.show == 0) return true;
        const auto* in = drumInst();
        const bool osc = in == nullptr || in->dPads[(size_t) padSel].tMode == 0;
        return b.show == 1 ? osc : ! osc;
    }

    // ---- the round screen: what its dot sets, where the dot is
    const drum::Key* orbKey() const
    {
        static const char* k[kTabs] = { "td", "nd", "xd", "cle", "lv", "lv" };
        return drum::findKey (k[juce::jlimit (0, kTabs - 1, tab)]);
    }
    float ringRadius() const { return (float) orbR.getWidth() * 0.45f; }
    juce::Point<float> handlePos() const
    {
        const auto* in = drumInst();
        if (in == nullptr || orbR.isEmpty()) return { -1000.0f, -1000.0f };
        const auto* hk = orbKey();
        const float a = -kArc + 2.0f * kArc * drum::toNorm (*hk, drum::get (in->dPads[(size_t) padSel], *hk));
        const auto c = orbR.toFloat().getCentre();
        return { c.x + ringRadius() * std::sin (a), c.y - ringRadius() * std::cos (a) };
    }
    bool onHandle (juce::Point<float> p) const { return ! orbR.isEmpty() && p.getDistanceFrom (handlePos()) < 16.0f; }
    bool onOrb (juce::Point<float> p) const { return ! orbR.isEmpty() && p.getDistanceFrom (orbR.toFloat().getCentre()) < ringRadius(); }

    // ---- the places of everything
    int headH() const { return juce::roundToInt (44.0f * zNow); }
    int pX() const { return juce::roundToInt (16.0f * zNow); }

    void layoutAll()
    {
        auto r = getLocalBounds().reduced (12, 8);
        {   // the top row (the undo / redo of the page stand at its right end, placed by the page)
            auto top = r.removeFromTop (44);
            top.removeFromRight (232);
            auto place = [&top] (juce::Component& c, int w) { c.setBounds (top.removeFromLeft (w).reduced (0, 3)); top.removeFromLeft (10); };
            place (kitBtn, juce::jlimit (200, 320, top.getWidth() / 4));
            place (prevKit, 42); place (nextKit, 42);
            place (diceKit, 118);
            top.removeFromLeft (18);
            place (modeKit, 104); place (modeMel, 124);
            if (melPad.isVisible()) place (melPad, juce::jmin (240, juce::jmax (130, top.getWidth())));
        }
        r.removeFromTop (10);
        {   // the pads: one row when there is room, else two
            const bool oneRow = r.getWidth() >= 1000;
            const int rows = oneRow ? 1 : 2, cols = oneRow ? 12 : 6, gap = 10, ph = oneRow ? 88 : 62;
            auto area = r.removeFromTop (rows * ph + (rows - 1) * gap);
            const int w = (area.getWidth() - (cols - 1) * gap) / cols;
            for (int i = 0; i < drum::kPads; ++i)
                padR[i] = { area.getX() + (i % cols) * (w + gap), area.getY() + (i / cols) * (ph + gap), w, ph };
        }
        r.removeFromTop (12);
        editR = r;
        auto e = r.reduced (16, 10);
        auto head = e.removeFromTop (58);
        {   // the tabs: in the middle of the panel, right of the name of the pad
            float fsz = 15.0f;
            int tw[kTabs] {}, total = 0;
            auto measure = [&]
            {
                total = 0;
                for (int t = 0; t < kTabs; ++t) { tw[t] = juce::roundToInt (DrumPill::textW (tabs[t].getButtonText(), fsz)) + juce::roundToInt (fsz * 2.8f); total += tw[t] + (t > 0 ? 8 : 0); }
            };
            measure();
            const int infoW = juce::jlimit (200, 400, head.getWidth() * 3 / 10);
            if (head.getX() + infoW + total > head.getRight()) { fsz = 13.0f; measure(); }
            int x0 = juce::jmax (head.getX() + infoW, head.getCentreX() - total / 2);
            if (x0 + total > head.getRight()) x0 = juce::jmax (head.getX() + 140, head.getRight() - total);
            for (int t = 0; t < kTabs; ++t) { tabs[t].fontSize = fsz; tabs[t].setBounds (x0, head.getCentreY() - 20, tw[t], 40); x0 += tw[t] + 8; }
            headR = head.withWidth (juce::jmax (100, tabs[0].getX() - head.getX() - 16));
        }
        e.removeFromTop (12);
        bodyR = e;
        layoutBody();
    }

    void layoutBody()
    {
        for (auto& it : items) { if (it.sl) it.sl->setVisible (false); if (it.cb) it.cb->setVisible (false); it.lblR = {}; }
        for (auto& b : boxes) { b.r = {}; b.graphR = {}; }
        mixCard = {};
        if (bodyR.getWidth() < 200 || bodyR.getHeight() < 60) return;
        auto r = bodyR;
        const int gap = 14, sideW = juce::roundToInt ((float) (r.getWidth() - 2 * gap) * 0.34f);
        colR[0] = r.removeFromLeft (sideW); r.removeFromLeft (gap);
        colR[1] = r.removeFromRight (sideW); r.removeFromRight (gap);
        // the cards get smaller until the taller column fits
        for (float z = 1.0f; ; z -= 0.05f)
        {
            zNow = z;
            if (juce::jmax (column (0, false), column (1, false)) <= bodyR.getHeight() || z <= 0.6f) break;
        }
        column (0, true); column (1, true);
        // the round screen in the middle, the buttons of the pad under it
        auto m = r;
        const int bh = juce::roundToInt (36.0f * juce::jmax (0.8f, zNow));
        const auto row = m.removeFromBottom (bh);
        hintR = m.removeFromBottom (26);
        const int bw = juce::jmin (112, (row.getWidth() - 3 * 8) / 4);
        int x = row.getCentreX() - (4 * bw + 3 * 8) / 2;
        for (auto* b : { &soundBtn, &diceBtn, &mutateBtn, &moreBtn }) { b->setBounds (x, row.getY(), bw, bh); x += bw + 8; }
        const int d = juce::jmax (60, juce::jmin (m.getWidth() - 16, m.getHeight() - 16));
        orbR = { m.getCentreX() - d / 2, m.getY() + (m.getHeight() - d) / 2, d, d };
        picDirty = true;
    }
    // the cards of a column (the right one ends with the levels of the four parts); returns its height
    int column (int c, bool place)
    {
        const auto col = colR[c];
        const int gap = juce::roundToInt (12.0f * zNow);
        int y = col.getY();
        bool any = false;
        for (auto& b : boxes)
        {
            if (b.tab != tab || b.col != c || ! shown (b)) continue;
            if (any) y += gap;
            y += placeBox (b, col.getX(), y, col.getWidth(), place);
            any = true;
        }
        if (c == 1)
        {
            if (any) y += gap;
            const int rowH = juce::roundToInt (36.0f * zNow), h = headH() + 4 * rowH + juce::roundToInt (10.0f * zNow);
            if (place)
            {
                mixCard = { col.getX(), y, col.getWidth(), h };
                auto a = mixCard.reduced (pX(), 0).withTrimmedTop (headH());
                for (int k = 0; k < 4; ++k)
                {
                    mixRow[k] = a.removeFromTop (rowH);
                    auto s = mixRow[k];
                    s.removeFromLeft (juce::roundToInt (84.0f * zNow)); s.removeFromRight (juce::roundToInt (58.0f * zNow));
                    mix[k].setBounds (s);
                }
            }
            y += h;
        }
        return y - col.getY();
    }
    // one card: its title, its boxes of choices (in the title row when they fit), the graph of the pitch, its dials; returns its height
    int placeBox (Box& b, int x, int y, int w, bool place)
    {
        const float z = zNow;
        const int px = pX(), iw = w - 2 * px, hh = headH();
        std::vector<int> kn, cb;
        for (int i : b.items) (items[(size_t) i].cb != nullptr ? cb : kn).push_back (i);
        const auto lf = uiFont (juce::jmax (11.0f, 13.5f * z), false);
        auto comboW = [&] (int i)
        {
            float m = 0.0f;
            for (const auto& s : drum::choiceNames (*items[(size_t) i].key)) m = juce::jmax (m, juce::GlyphArrangement::getStringWidth (uiFont (juce::jmax (11.0f, 14.0f * z), false), s));
            return juce::jlimit (juce::roundToInt (92.0f * z), juce::roundToInt (176.0f * z), juce::roundToInt (m + 44.0f * z));
        };
        auto labelW = [&] (int i) { return juce::roundToInt (juce::GlyphArrangement::getStringWidth (lf, items[(size_t) i].label)) + 4; };
        int need = juce::roundToInt (juce::GlyphArrangement::getStringWidth (uiFont (juce::jmax (13.0f, 18.0f * z), true), b.title)) + 16;
        for (int i : cb) need += labelW (i) + 8 + comboW (i) + 12;
        const bool inHead = ! cb.empty() && need <= iw;
        const int ch = juce::roundToInt (30.0f * z);
        int yy = y + hh;
        if (inHead && place)
        {
            int rx = x + w - px;
            for (int k = (int) cb.size(); --k >= 0;)
            {
                auto& it = items[(size_t) cb[(size_t) k]];
                const int cw = comboW (cb[(size_t) k]), lw = labelW (cb[(size_t) k]);
                it.cb->setBounds (rx - cw, y + (hh - ch) / 2 + 2, cw, ch); it.cb->setVisible (true);
                it.lblR = { rx - cw - 8 - lw, y + 2, lw, hh }; it.lblAbove = false;
                rx -= cw + 8 + lw + 12;
            }
        }
        if (! inHead && ! cb.empty())
        {
            const int lh = juce::roundToInt (20.0f * z), n = (int) cb.size();
            const int cw = juce::jmax (60, juce::jmin ((iw - (n - 1) * 10) / n, juce::roundToInt (176.0f * z)));
            if (place)
            {
                int cx = x + px;
                for (int i : cb)
                {
                    auto& it = items[(size_t) i];
                    it.lblR = { cx + 2, yy, cw, lh }; it.lblAbove = true;
                    it.cb->setBounds (cx, yy + lh, cw, ch); it.cb->setVisible (true);
                    cx += cw + 10;
                }
            }
            yy += lh + ch + juce::roundToInt (10.0f * z);
        }
        if (b.graph)
        {
            const int gh = juce::roundToInt (118.0f * z);
            if (place) b.graphR = { x + px, yy + 2, iw, gh };
            yy += gh + juce::roundToInt (10.0f * z);
        }
        if (! kn.empty())
        {
            const int cellW = juce::jmin (juce::roundToInt (88.0f * z), iw / 5), cellH = juce::roundToInt ((float) cellW * 0.8f + 24.0f * z);
            const int per = juce::jmax (1, iw / cellW), n = (int) kn.size(), rows = (n + per - 1) / per, cols = (n + rows - 1) / rows;
            if (place)
                for (int k = 0; k < n; ++k)
                {
                    const int row = k / cols, ci = k % cols, inRow = juce::jmin (cols, n - row * cols);
                    const int step = juce::jmin (iw / inRow, cellW * 3 / 2), x0 = x + px + (iw - inRow * step) / 2 + (step - cellW) / 2;
                    auto& sl = *items[(size_t) kn[(size_t) k]].sl;
                    sl.setBounds (x0 + ci * step, yy + row * cellH, cellW, cellH); sl.setVisible (true);
                }
            yy += rows * cellH;
        }
        yy += juce::roundToInt (12.0f * z);
        if (place) b.r = { x, y, w, yy - y };
        return yy - y;
    }

    // ---- drawing
    void paintPad (juce::Graphics& g, int i, const Instrument& in)
    {
        const auto& P = synfx::pal();
        const auto r = padR[i].toFloat();
        if (r.isEmpty()) return;
        const bool sel = i == padSel;
        const auto col = padColour (i, in);
        const float gl = glow[i], rad = 10.0f;
        if (sel) { g.setColour (drumui::lite().withAlpha (0.2f)); g.drawRoundedRectangle (r.expanded (2.0f), rad + 2.0f, 4.0f); }
        g.setGradientFill (juce::ColourGradient (P.body.interpolatedWith (drumui::frame(), P.light ? 0.04f : 0.13f).brighter (P.light ? 0.0f : 0.06f), 0.0f, r.getY(),
                                                 P.body.interpolatedWith (drumui::frame(), P.light ? 0.02f : 0.07f), 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle (r, rad);
        if (gl > 0.01f) { g.setColour (col.withAlpha (0.12f + 0.45f * gl)); g.fillRoundedRectangle (r, rad); }
        g.setColour (col); g.fillRoundedRectangle (r.getX() + 10.0f, r.getY() + 7.0f, r.getWidth() - 20.0f, 4.0f, 2.0f);
        g.setColour (sel ? drumui::lite() : drumui::frame().withAlpha (P.light ? 0.25f : 0.3f)); g.drawRoundedRectangle (r.reduced (sel ? 1.2f : 0.5f), rad, sel ? 2.4f : 1.0f);
        const bool mel = in.dkMode == 1 && in.dkPad == i;
        g.setColour (P.muted); g.setFont (uiFont (12.0f, false));
        g.drawText (noteOf (i) + (mel ? "  " + juce::String::charToString ((juce::juce_wchar) 0x266a) : juce::String()), juce::Rectangle<float> (r.getX() + 11.0f, r.getY() + 16.0f, r.getWidth() - 22.0f, 15.0f), juce::Justification::centredLeft);
        if (in.dPads[(size_t) i].choke > 0)
            g.drawText ("ch " + juce::String (in.dPads[(size_t) i].choke), juce::Rectangle<float> (r.getRight() - 44.0f, r.getY() + 16.0f, 34.0f, 15.0f), juce::Justification::centredRight);
        g.setColour (P.ink); g.setFont (uiFont (r.getHeight() > 70.0f ? 14.5f : 12.5f, true));
        g.drawFittedText (in.dPads[(size_t) i].name, juce::Rectangle<float> (r.getX() + 10.0f, r.getY() + 32.0f, r.getWidth() - 18.0f, r.getHeight() - 38.0f).toNearestInt(),
                          juce::Justification::topLeft, 2, 0.8f);
    }
    // the back of a card: a soft line of the accent around it, its title
    void cardBack (juce::Graphics& g, juce::Rectangle<int> rr, const juce::String& title) const
    {
        const auto& P = synfx::pal();
        const auto r = rr.toFloat();
        const float rad = 12.0f;
        g.setColour (drumui::frame().withAlpha (P.light ? 0.06f : 0.1f)); g.drawRoundedRectangle (r.expanded (1.5f), rad + 1.5f, 3.0f);
        g.setGradientFill (juce::ColourGradient (P.body.interpolatedWith (drumui::frame(), P.light ? 0.05f : 0.13f), 0.0f, r.getY(),
                                                 P.body.interpolatedWith (drumui::frame(), P.light ? 0.03f : 0.07f), 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle (r, rad);
        g.setColour (drumui::frame().withAlpha (P.light ? 0.35f : 0.45f)); g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
        g.setColour (P.ink); g.setFont (uiFont (juce::jmax (13.0f, 18.0f * zNow), true));
        g.drawText (title, rr.getX() + pX(), rr.getY() + 2, rr.getWidth() - 2 * pX(), headH(), juce::Justification::centredLeft);
    }
    void paintCard (juce::Graphics& g, const Box& b)
    {
        const auto& P = synfx::pal();
        cardBack (g, b.r, b.title);
        g.setFont (uiFont (juce::jmax (11.0f, 13.5f * zNow), false));
        for (int i : b.items)   // the names of the boxes of choices
            if (const auto& it = items[(size_t) i]; it.cb != nullptr && it.cb->isVisible() && ! it.lblR.isEmpty())
            {
                g.setColour (it.cb->isEnabled() ? P.ink.withAlpha (0.8f) : P.muted.withAlpha (0.6f));
                g.drawFittedText (it.label, it.lblR, it.lblAbove ? juce::Justification::centredLeft : juce::Justification::centredRight, 1, 0.7f);
            }
        if (b.graph && ! b.graphR.isEmpty()) paintPitchGraph (g, b.graphR);
    }
    // how the pitch of the tone falls: the pitch envelope and the punch, in semitones over the time it takes
    void paintPitchGraph (juce::Graphics& g, juce::Rectangle<int> rr) const
    {
        const auto* in = drumInst();
        if (in == nullptr) return;
        const auto& P = synfx::pal();
        const auto& p = in->dPads[(size_t) padSel];
        const auto box = rr.toFloat();
        g.setColour (P.well.withAlpha (0.8f)); g.fillRoundedRectangle (box, 7.0f);
        const float labW = 46.0f;
        const auto plot = box.withTrimmedLeft (labW).reduced (6.0f, 9.0f);
        const float top = juce::jmax (24.0f, 12.0f * std::ceil (juce::jmax (std::abs (p.pAmt + p.punch), std::abs (p.pAmt)) / 12.0f));
        auto yOf = [&] (float st) { return plot.getCentreY() - juce::jlimit (-1.0f, 1.0f, st / top) * plot.getHeight() * 0.5f; };
        g.setFont (uiFont (juce::jmax (9.5f, 11.0f * zNow), false));
        for (int i = -2; i <= 2; ++i)
        {
            const float st = top * (float) i / 2.0f, y = yOf (st);
            g.setColour (synfx::scrLine().withAlpha (i == 0 ? 0.9f : 0.45f)); g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
            g.setColour (synfx::scrMuted());
            g.drawText ((st > 0.0f ? "+" : "") + juce::String (juce::roundToInt (st)) + " st", juce::Rectangle<float> (box.getX() + 2.0f, y - 7.0f, labW - 8.0f, 14.0f), juce::Justification::centredRight);
        }
        const float len = juce::jmax (0.1f, p.length);
        const float T = juce::jlimit (0.02f, 2.0f, juce::jmax (juce::jmax (0.0005f, p.pDec) * len * 9.0f, p.punch > 0.0f ? p.punchT * 6.0f : 0.0f));
        juce::Path line, area;
        const int n = juce::jmax (32, (int) plot.getWidth());
        area.startNewSubPath (plot.getX(), yOf (0.0f));
        for (int i = 0; i <= n; ++i)
        {
            const float t = T * (float) i / (float) n;
            const float pe = drum::envAt (t, 0.0f, 0.0f, juce::jmax (0.0005f, p.pDec) * drum::kLn1000 * len, drum::curvePow (p.pCurve));
            const float pu = p.punch > 0.0f ? p.punch * std::exp (-t / juce::jmax (0.0003f, p.punchT)) : 0.0f;
            const float x = plot.getX() + plot.getWidth() * (float) i / (float) n, y = yOf (p.pAmt * pe + pu);
            if (i == 0) line.startNewSubPath (x, y); else line.lineTo (x, y);
            area.lineTo (x, y);
        }
        area.lineTo (plot.getRight(), yOf (0.0f)); area.closeSubPath();
        g.setColour (drumui::lite().withAlpha (0.2f)); g.fillPath (area);
        g.setColour (drumui::lite()); g.strokePath (line, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (synfx::scrMuted());
        g.drawText (T < 1.0f ? juce::String (juce::roundToInt (T * 1000.0f)) + " ms" : juce::String (T, 2) + " s", plot.withTrimmedTop (plot.getHeight() - 14.0f).translated (0.0f, 6.0f), juce::Justification::centredRight);
    }
    void paintMix (juce::Graphics& g)
    {
        const auto& P = synfx::pal();
        cardBack (g, mixCard, "Source Mix");
        static const char* nm[4] = { "Tone", "Noise", "Metal", "Click" };
        for (int k = 0; k < 4; ++k)
        {
            const auto row = mixRow[k];
            const float d = juce::jmax (7.0f, 10.0f * zNow);
            g.setColour (partColour (k)); g.fillEllipse ((float) row.getX() + 2.0f, (float) row.getCentreY() - d * 0.5f, d, d);
            g.setColour (P.ink); g.setFont (uiFont (juce::jmax (12.0f, 15.5f * zNow), true));
            g.drawText (nm[k], row.getX() + juce::roundToInt (22.0f * zNow), row.getY(), juce::roundToInt (62.0f * zNow), row.getHeight(), juce::Justification::centredLeft);
            g.setFont (uiFont (juce::jmax (11.5f, 15.0f * zNow), false));
            g.drawText (juce::String (juce::roundToInt (mix[k].getValue() * 100.0)) + " %", row.withTrimmedLeft (row.getWidth() - juce::roundToInt (56.0f * zNow)), juce::Justification::centredRight);
        }
    }
    // the round screen: a dark disc in a ring of the accent, the start of the hit as a wave, its name and what the dot on the ring sets
    void paintOrb (juce::Graphics& g, const Instrument& in)
    {
        if (orbR.isEmpty()) return;
        const auto& P = synfx::pal();
        const auto& p = in.dPads[(size_t) padSel];
        const auto c = orbR.toFloat().getCentre();
        const float R = (float) orbR.getWidth() * 0.5f, ringR = ringRadius();
        const auto acc = drumui::frame();
        {   // the glow around it, the disc
            g.setGradientFill (juce::ColourGradient (acc.withAlpha (P.light ? 0.12f : 0.22f), c.x, c.y, acc.withAlpha (0.0f), c.x + R * 1.1f, c.y, true));
            g.fillEllipse (c.x - R * 1.1f, c.y - R * 1.1f, R * 2.2f, R * 2.2f);
            g.setGradientFill (juce::ColourGradient (P.well.interpolatedWith (acc, 0.2f).brighter (0.2f), c.x, c.y - ringR * 0.25f, P.well.darker (0.4f), c.x, c.y + ringR * 1.05f, true));
            g.fillEllipse (c.x - ringR, c.y - ringR, ringR * 2.0f, ringR * 2.0f);
        }
        for (int i = 0; i < 72; ++i)   // the ticks inside the ring
        {
            const float a = (float) i * juce::MathConstants<float>::twoPi / 72.0f;
            const bool major = i % 6 == 0;
            const float r0 = ringR * (major ? 0.86f : 0.89f), r1 = ringR * 0.93f;
            g.setColour (P.lcdInk.withAlpha (major ? 0.35f : 0.14f));
            g.drawLine (c.x + r0 * std::sin (a), c.y - r0 * std::cos (a), c.x + r1 * std::sin (a), c.y - r1 * std::cos (a), major ? 1.4f : 1.0f);
        }
        const auto* hk = orbKey();
        const float av = -kArc + 2.0f * kArc * drum::toNorm (*hk, drum::get (p, *hk));
        const float lw = juce::jmax (3.0f, R * 0.026f);
        {   // the ring, lit from the start to the dot
            juce::Path ring; ring.addCentredArc (c.x, c.y, ringR, ringR, 0.0f, 0.0f, juce::MathConstants<float>::twoPi, true);
            g.setColour (acc.withAlpha (0.2f)); g.strokePath (ring, juce::PathStrokeType (lw * 4.0f));
            g.setColour (acc.withAlpha (0.6f)); g.strokePath (ring, juce::PathStrokeType (lw));
            juce::Path val; val.addCentredArc (c.x, c.y, ringR, ringR, 0.0f, -kArc, av, true);
            g.setColour (acc.brighter (0.4f)); g.strokePath (val, juce::PathStrokeType (lw * 1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour (P.lcdInk.withAlpha (0.7f));   // the cross of the sight
        for (int q = 0; q < 4; ++q)
        {
            const float a = (float) q * juce::MathConstants<float>::halfPi;
            g.drawLine (c.x + ringR * 0.84f * std::sin (a), c.y - ringR * 0.84f * std::cos (a), c.x + ringR * 1.12f * std::sin (a), c.y - ringR * 1.12f * std::cos (a), 1.6f);
        }
        {   // the dot
            const auto h = handlePos();
            const float hr = juce::jlimit (7.0f, 11.0f, R * 0.045f);
            g.setColour (acc.withAlpha (0.35f)); g.fillEllipse (h.x - hr * 1.8f, h.y - hr * 1.8f, hr * 3.6f, hr * 3.6f);
            g.setColour (juce::Colour (0xfff4f6fb)); g.fillEllipse (h.x - hr, h.y - hr, hr * 2.0f, hr * 2.0f);
            g.setColour (acc); g.drawEllipse (h.x - hr + 1.5f, h.y - hr + 1.5f, hr * 2.0f - 3.0f, hr * 2.0f - 3.0f, 3.0f);
        }
        {   // the name, and what the dot sets
            g.setColour (P.lcdInk); g.setFont (uiFont (juce::jlimit (13.0f, 21.0f, R * 0.1f), true));
            g.drawFittedText (p.name, juce::Rectangle<float> (c.x - ringR * 0.7f, c.y - ringR * 0.6f, ringR * 1.4f, ringR * 0.16f).toNearestInt(), juce::Justification::centred, 1, 0.7f);
            g.setColour (synfx::scrMuted()); g.setFont (uiFont (juce::jlimit (11.0f, 15.5f, R * 0.072f), false));
            g.drawFittedText (orbInfo (p), juce::Rectangle<float> (c.x - ringR * 0.72f, c.y - ringR * 0.44f, ringR * 1.44f, ringR * 0.13f).toNearestInt(), juce::Justification::centred, 1, 0.7f);
        }
        if (picLo.size() > 1 && picLo.size() == picHi.size())   // the wave
        {
            const float wx = c.x - ringR * 0.72f, ww = ringR * 1.44f, wy = c.y + ringR * 0.12f, amp = ringR * 0.34f;
            const int n = (int) picLo.size();
            g.setColour (P.lcdInk.withAlpha (0.22f)); g.drawHorizontalLine (juce::roundToInt (wy), wx, wx + ww);
            juce::Path band, under;
            under.startNewSubPath (wx, wy);
            for (int i = 0; i < n; ++i)
            {
                const float x = wx + ww * (float) i / (float) (n - 1);
                if (i == 0) band.startNewSubPath (x, wy - picHi[0] * amp); else band.lineTo (x, wy - picHi[(size_t) i] * amp);
                under.lineTo (x, wy - 0.5f * (picHi[(size_t) i] + picLo[(size_t) i]) * amp);
            }
            for (int i = n; --i >= 0;) band.lineTo (wx + ww * (float) i / (float) (n - 1), wy - picLo[(size_t) i] * amp);
            band.closeSubPath();
            under.lineTo (wx + ww, wy); under.closeSubPath();
            g.setGradientFill (juce::ColourGradient (acc.brighter (0.3f).withAlpha (0.55f), 0.0f, wy - amp, acc.withAlpha (0.08f), 0.0f, wy, false));
            g.fillPath (under);
            g.setColour (acc.brighter (0.55f)); g.fillPath (band);
            g.strokePath (band, juce::PathStrokeType (1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (synfx::scrMuted()); g.setFont (uiFont (juce::jlimit (9.5f, 12.0f, R * 0.055f), false));
            g.drawText ("0", juce::Rectangle<float> (wx, wy + amp + 4.0f, 60.0f, 14.0f), juce::Justification::centredLeft);
            g.drawText (picWin < 1.0f ? juce::String (juce::roundToInt (picWin * 1000.0f)) + " ms" : juce::String (picWin, 2) + " s",
                        juce::Rectangle<float> (wx + ww - 60.0f, wy + amp + 4.0f, 60.0f, 14.0f), juce::Justification::centredRight);
        }
        if (! hintR.isEmpty())
        {
            g.setColour (P.muted); g.setFont (uiFont (12.5f, false));
            g.drawFittedText ("Click the screen to play" + drumui::dot() + "drag the dot: " + juce::String (hk->label).toLowerCase(), hintR, juce::Justification::centred, 1, 0.75f);
        }
    }
    juce::String orbInfo (const DrumPad& p) const
    {
        const auto dot = drumui::dot();
        auto t = [&p] (const char* key) { const auto* k = drum::findKey (key); return drum::text (*k, drum::get (p, *k)); };
        const auto len = picSecs < 1.0f ? juce::String (juce::roundToInt (picSecs * 1000.0f)) + " ms" : juce::String (picSecs, 2) + " s";
        switch (tab)
        {
            case 0:  return t ("tf") + dot + "Decay " + t ("td");
            case 1:  return t ("nf") + " " + t ("nfc") + dot + "Decay " + t ("nd");
            case 2:  return t ("xf") + dot + "Decay " + t ("xd");
            case 3:  return t ("ct") + " " + t ("cto") + dot + t ("cle");
            default: return "Level " + t ("lv") + dot + "Length " + len;
        }
    }

    // ---- the wave on the round screen: the start of the hit (a few periods of a kick or a tom, else most of the hit)
    void renderPicture()
    {
        picDirty = false;
        const auto* in = drumInst();
        if (in == nullptr) return;
        DrumPad p;
        { const juce::ScopedLock sl (song.lock); p = in->dPads[(size_t) padSel]; }
        constexpr float fs = 24000.0f;
        p.rndLevel = p.rndPitch = p.rndTone = p.rndDecay = 0.0f; p.gate = 0;
        drum::Hit h; drum::StartInfo si; si.vel = 1.0f; si.seed = 4242u;
        h.start (p, si); h.prepare (p, fs);
        std::vector<float> w;
        w.reserve ((size_t) (fs * 4.0f));
        int last = 0;
        for (int i = 0; i < (int) (fs * 4.0f); ++i)
        {
            float L = 0.0f, R = 0.0f;
            if (! h.next (p, 1.0, 1.0f, false, false, L, R)) break;
            const float m = 0.5f * (L + R);
            w.push_back (m);
            if (std::abs (m) > 1.0e-3f) last = i;
        }
        picSecs = (float) last / fs;
        const bool tonal = p.tLvl > 0.0f && juce::jmax (p.nLvl, p.xLvl) < 0.5f * p.tLvl && p.tFreq < 400.0f;
        picWin = tonal ? juce::jlimit (0.03f, 0.25f, 5.0f / p.tFreq) : juce::jlimit (0.02f, 0.3f, picSecs * 0.6f);
        const int cols = juce::jmax (64, juce::roundToInt ((float) orbR.getWidth() * 0.65f));
        picLo.assign ((size_t) cols, 1.0e9f); picHi.assign ((size_t) cols, -1.0e9f);
        const int span = juce::jmax (1, (int) (picWin * fs)), n = juce::jmin ((int) w.size(), span);
        float pk = 1.0e-6f;
        for (int i = 0; i < n; ++i) pk = juce::jmax (pk, std::abs (w[(size_t) i]));
        for (int i = 0; i < n; ++i)
        {
            const auto c = (size_t) juce::jlimit (0, cols - 1, (int) ((float) i / (float) span * (float) cols));
            const float v = w[(size_t) i] / pk;
            picLo[c] = juce::jmin (picLo[c], v); picHi[c] = juce::jmax (picHi[c], v);
        }
        for (int c = 0; c < cols; ++c) if (picLo[(size_t) c] > picHi[(size_t) c]) picLo[(size_t) c] = picHi[(size_t) c] = 0.0f;
        repaint (orbR.expanded (30));
    }

    void timerCallback() override
    {
        if (! isShowing()) return;
        if (picDirty) renderPicture();
        const auto* in = drumInst();
        if (in == nullptr) return;
        if (engine.synthWatch.load() != inst) engine.synthWatch.store (inst);
        Engine::SynthSnap s;
        const bool live = engine.readSynth (s);
        for (int i = 0; i < drum::kPads; ++i)
        {
            const float v = live ? juce::jlimit (0.0f, 1.0f, s.pad[i] * 1.6f) : 0.0f;
            const float now = juce::jmax (v, glow[i] * 0.82f);
            if (std::abs (now - glow[i]) > 0.01f || (now < 0.01f && glow[i] != 0.0f)) { glow[i] = now < 0.01f ? 0.0f : now; repaint (padR[i].expanded (4)); }
        }
    }
};
