#pragma once
#include "VisualBrowser.h"

// Page 5 of the Visual synth window (0.3.227): the live (VJ) mode. Two decks and a crossfader, sixteen preset pads, twelve effects that last while a key
// is held, tap tempo, and a MIDI controller that can learn every one of them.
namespace tk
{
// What a MIDI controller does in the live mode: "c<channel>:<cc>" or "n<channel>:<note>" -> "fader", "fade", "tap", "pad:i", "hold:i", "macro:i".
// Kept in the configuration (it belongs to the controller, not to a song).
class VisMidiMap
{
public:
    static juce::String keyOf (const juce::MidiMessage& m)
    {
        if (m.isController()) return "c" + juce::String (m.getChannel()) + ":" + juce::String (m.getControllerNumber());
        if (m.isNoteOnOrOff()) return "n" + juce::String (m.getChannel()) + ":" + juce::String (m.getNoteNumber());
        return {};
    }
    static juce::String targetName (const juce::String& t)
    {
        const int i = t.fromFirstOccurrenceOf (":", false, false).getIntValue();
        if (t == "fader") return "the crossfader";
        if (t == "fade") return "the 1-bar fade (Space)";
        if (t == "tap") return "tap tempo";
        if (t.startsWith ("pad:")) return "pad " + juce::String::charToString ((juce::juce_wchar) visPadKeys()[juce::jlimit (0, kVisPads - 1, i)]);
        if (t.startsWith ("hold:")) return visHoldNames()[i];
        if (t.startsWith ("macro:")) return "macro " + juce::String (i + 1);
        return t;
    }
    std::map<juce::String, juce::String> load() const
    {
        std::map<juce::String, juce::String> m;
        for (auto& p : juce::StringArray::fromTokens (Config::get().visMidi, ";", ""))
            if (p.contains ("=")) m[p.upToFirstOccurrenceOf ("=", false, false)] = p.fromFirstOccurrenceOf ("=", false, false);
        return m;
    }
    void set (const juce::String& key, const juce::String& target)
    {
        auto m = load();
        for (auto it = m.begin(); it != m.end();) { if (it->second == target) it = m.erase (it); else ++it; }   // (one control per target)
        m[key] = target;
        juce::StringArray parts;
        for (auto& p : m) parts.add (p.first + "=" + p.second);
        Config::get().visMidi = parts.joinIntoString (";");
        Config::get().save();
    }
    void clear() { Config::get().visMidi.clear(); Config::get().save(); }

    bool learning = false;
    juce::String target;      // what the next control will learn (empty: click something first)
    juce::String said;        // the last thing that was learned, for the page
};

//==============================================================================
class VisLivePage : public VisPage, private juce::ChangeListener
{
public:
    VisLivePage (VisualDirector& d, VisMidiMap& m) : VisPage (d), midi (m)
    {
        VisThumbs::get().addChangeListener (this);
        fader.setSliderStyle (juce::Slider::LinearHorizontal);
        fader.setRange (0.0, 1.0, 0.001);
        fader.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        fader.setWantsKeyboardFocus (false);
        fader.setTooltip ("The crossfader: deck A on the left, deck B on the right. Space fades over one bar, starting on the next beat");
        fader.onValueChange = [this] { const float v = (float) fader.getValue(); visact::editRig (song(), [v] (VisualRig& r) { r.live.fader = v; }); };
        fader.onDragStart = [this] { if (learnClick ("fader")) return; };
        addAndMakeVisible (fader);
        setWantsKeyboardFocus (true);
    }
    ~VisLivePage() override { VisThumbs::get().removeChangeListener (this); director.setHolds (0, 0); director.setHolds (1, 0); director.live.drawB = false; }

    juce::Rectangle<int> previewArea() const override { return tiles; }
    VisualView::Show previewShow() const override { return VisualView::Tiles; }
    void placeTiles (VisualView& v) override { v.setTiles (tileA.translated (-tiles.getX(), -tiles.getY()), tileO.translated (-tiles.getX(), -tiles.getY()), tileB.translated (-tiles.getX(), -tiles.getY())); }
    void shownNow() override { director.live.drawB = true; grabKeyboardFocus(); }
    void visibilityChanged() override { if (! isVisible()) { director.live.drawB = false; director.setHolds (0, 0); director.setHolds (1, 0); } }

    void tick() override
    {
        rig = visact::readRig (song());
        if (! fader.isMouseButtonDown()) fader.setValue (director.getBrain().isFading() || rig.mode == 2 ? director.getBrain().fader() : rig.live.fader, juce::dontSendNotification);
        director.setHolds (0, keyHolds());
        repaint();
    }
    // The keys of the live mode (also used by the full screen)
    static bool liveKey (VisualDirector& d, const juce::KeyPress& k)
    {
        if (k.getModifiers().isCommandDown() || k.getModifiers().isAltDown()) return false;
        if (k.getKeyCode() == juce::KeyPress::spaceKey) { d.fade(); return true; }
        const auto c = juce::CharacterFunctions::toUpperCase (k.getTextCharacter());
        for (int i = 0; i < kVisPads; ++i) if (c == (juce::juce_wchar) visPadKeys()[i]) { d.loadPad (i); return true; }
        for (int i = 0; i < kVisHolds; ++i) if (c == (juce::juce_wchar) visHoldKeys()[i]) return true;   // (held: see keyHolds)
        return false;
    }
    static unsigned keyHolds()
    {
        unsigned bits = 0;
        for (int i = 0; i < kVisHolds; ++i) if (juce::KeyPress::isKeyCurrentlyDown ((int) visHoldKeys()[i])) bits |= 1u << i;
        return bits;
    }
    bool pageKey (const juce::KeyPress& k) override { return liveKey (director, k); }
    bool keyPressed (const juce::KeyPress& k) override { return liveKey (director, k); }
    bool keyStateChanged (bool) override { director.setHolds (0, keyHolds()); return false; }

    void paint (juce::Graphics& g) override
    {
        VisPage::paint (g);
        const auto t = visui::th();
        // the labels over the decks
        auto label = [&] (juce::Rectangle<int> r, const juce::String& cap, const juce::String& text)
        {
            r = r.withY (tiles.getY());   // (above the pictures: the picture area is drawn by OpenGL, over anything painted here)
            visui::caption (g, cap, r.withHeight (18).translated (0, -24));
            const int w = juce::roundToInt (visui::textWidth (uiFont (11.5f, true).withExtraKerningFactor (0.1f), cap.toUpperCase())) + 10;
            g.setColour (t.textDim); g.setFont (uiFont (12.0f));
            g.drawText (text, r.getX() + w, r.getY() - 24, r.getWidth() - w, 18, juce::Justification::centredLeft, true);
        };
        label (tileA, "Deck A", rig.live.nameA.isNotEmpty() ? rig.live.nameA : juce::String ("the look of the rack"));
        label (tileO, "Output", rig.mode == 2 ? "what the audience sees" : "the live mode is off: the screen shows the rack");
        label (tileB, "Deck B" + visDot() + "next", rig.live.nameB.isNotEmpty() ? rig.live.nameB : juce::String ("empty"));
        // the crossfader
        visui::caption (g, "Crossfader", { tileA.getX(), fader.getY() - 24, 200, 18 });
        g.setColour (t.text); g.setFont (uiFont (13.0f, true));
        g.drawText ("A", fader.getX() - 22, fader.getY(), 18, fader.getHeight(), juce::Justification::centred);
        g.drawText ("B", fader.getRight() + 4, fader.getY(), 18, fader.getHeight(), juce::Justification::centred);
        g.setColour (t.textDim); g.setFont (uiFont (12.0f));
        g.drawText ("or press Space for a 1-bar fade on the beat", tileA.getX(), fader.getBottom() + 6, tileA.getWidth(), 18, juce::Justification::centredLeft, true);
        // tap tempo and the beat
        const bool playing = director.getEngine().isPlaying();
        g.setColour (learnOn ("tap") ? t.danger : t.accent);
        sqFill (g, tapR.toFloat(), 8.0f);
        g.setColour (t.accentText);
        g.setFont (uiFont (15.0f, true)); g.drawText ("TAP", tapR.withTrimmedBottom (tapR.getHeight() / 2).translated (0, 4), juce::Justification::centred);
        g.setFont (uiFont (11.5f)); g.drawText (juce::String (director.getBrain().bpm(), 1) + " BPM", tapR.withTrimmedTop (tapR.getHeight() / 2).translated (0, -4), juce::Justification::centred);
        const int beat = ((int) std::floor (director.getBrain().beatNow()) % 4 + 4) % 4;
        for (int i = 0; i < 4; ++i)
        {
            g.setColour (i == beat ? t.accent : t.raised);
            g.fillEllipse ((float) tapR.getRight() + 16.0f + i * 20.0f, (float) tapR.getCentreY() - 6.0f, 12.0f, 12.0f);
        }
        g.setColour (t.textDim); g.setFont (uiFont (12.0f));
        g.drawFittedText (playing ? "the beat comes from the song while it plays" : "tap when the music comes from elsewhere", tapR.getRight() + 104, tapR.getY(), tileB.getRight() - tapR.getRight() - 104, tapR.getHeight(), juce::Justification::centredLeft, 2);
        // the pads
        visui::box (g, padBox);
        visui::caption (g, "Presets", padBox.withHeight (20).translated (16, 12).withWidth (80));
        g.setColour (t.textDim); g.setFont (uiFont (12.0f));
        g.drawText ("click or press the key: loads into the deck that is off the screen. Right-click: another look", padBox.getX() + 96, padBox.getY() + 12, padBox.getWidth() - 110, 20, juce::Justification::centredLeft, true);
        for (int i = 0; i < kVisPads; ++i)
        {
            const auto r = pad (i).toFloat();
            bool found = false;
            const auto look = visLookByName (rig.live.pads[(size_t) i], visact::read (song()), &found);
            if (found) visDrawThumb (g, VisThumbs::get().of (look), r, 6.0f); else { g.setColour (t.field); sqFill (g, r, 6.0f); }
            const bool onA = rig.live.nameA == rig.live.pads[(size_t) i], onB = rig.live.nameB == rig.live.pads[(size_t) i];
            if (onA || onB || learnOn ("pad:" + juce::String (i))) { g.setColour (learnOn ("pad:" + juce::String (i)) ? t.danger : t.accent); sqDraw (g, r.reduced (1.0f), 6.0f, 2.0f); }
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.fillRoundedRectangle (r.getRight() - 20.0f, r.getY() + 4.0f, 16.0f, 16.0f, 3.0f);
            g.setColour (juce::Colours::white);
            g.setFont (uiFont (11.0f, true));
            g.drawText (juce::String::charToString ((juce::juce_wchar) visPadKeys()[i]), juce::Rectangle<float> (r.getRight() - 20.0f, r.getY() + 4.0f, 16.0f, 16.0f), juce::Justification::centred);
            g.setFont (uiFont (11.5f, true));
            const auto nr = r.reduced (6.0f, 5.0f);
            g.setColour (juce::Colours::black.withAlpha (0.6f)); g.drawFittedText (rig.live.pads[(size_t) i], nr.translated (1.0f, 1.0f).toNearestInt(), juce::Justification::bottomLeft, 2);
            g.setColour (juce::Colours::white); g.drawFittedText (rig.live.pads[(size_t) i], nr.toNearestInt(), juce::Justification::bottomLeft, 2);
            if (onA || onB)
            {
                g.setColour (t.accent); g.setFont (uiFont (10.5f, true));
                g.drawText (onA && onB ? "A B" : onA ? "A" : "B", juce::Rectangle<float> (r.getX() + 6.0f, r.getY() + 4.0f, 30.0f, 16.0f), juce::Justification::centredLeft);
            }
        }
        // the hold effects
        visui::box (g, holdBox);
        visui::caption (g, "Hold for effect", holdBox.withHeight (20).translated (16, 12).withWidth (140));
        g.setColour (t.textDim); g.setFont (uiFont (12.0f));
        g.drawText ("active while the key or the mouse button is held", holdBox.getX() + 156, holdBox.getY() + 12, holdBox.getWidth() - 170, 20, juce::Justification::centredLeft, true);
        const unsigned holds = director.live.holds;
        for (int i = 0; i < kVisHolds; ++i)
        {
            const auto r = hold (i).toFloat();
            const bool on = ((holds >> i) & 1u) != 0, learn = learnOn ("hold:" + juce::String (i));
            g.setColour (on ? t.accent : t.raised);
            sqFill (g, r, 7.0f);
            g.setColour (learn ? t.danger : on ? t.accent : t.border);
            sqDraw (g, r.reduced (0.5f), 7.0f, learn ? 2.0f : 1.0f);
            g.setColour (on ? t.accentText : t.text);
            g.setFont (uiFont (13.0f, true));
            g.drawText (visHoldNames()[i], r.withTrimmedBottom (r.getHeight() * 0.42f), juce::Justification::centredBottom);
            g.setColour (on ? t.accentText.withAlpha (0.8f) : t.textDim);
            g.setFont (uiFont (11.0f));
            g.drawText ("hold " + juce::String::charToString ((juce::juce_wchar) visHoldKeys()[i]), r.withTrimmedTop (r.getHeight() * 0.6f), juce::Justification::centredTop);
        }
        if (midi.learning)
        {
            const auto msg = midi.target.isEmpty() ? juce::String ("MIDI learn: click a pad, an effect, the crossfader or TAP, then move a control on the controller")
                                                   : "MIDI learn: move a knob or press a key on the controller for " + VisMidiMap::targetName (midi.target);
            g.setColour (t.danger);
            g.setFont (uiFont (12.5f, true));
            g.drawText (msg + (midi.said.isNotEmpty() ? "   (" + midi.said + ")" : juce::String()), tileO.getX(), fader.getBottom() + 6, tileO.getWidth(), 18, juce::Justification::centred, true);
        }
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        r.removeFromTop (24);
        const int gap = 16;
        const int wo = (r.getWidth() - 2 * gap) * 40 / 100, ws = (r.getWidth() - 2 * gap - wo) / 2;
        const int ho = juce::jmin (wo * 9 / 16, r.getHeight() * 45 / 100), hs = ws * 9 / 16;
        // the decks are smaller than the output: in the middle of its height (the whole band is one OpenGL picture, so the controls go under it)
        tileA = { r.getX(), r.getY() + (ho - hs) / 2, ws, hs };
        tileO = { r.getX() + ws + gap, r.getY(), wo, ho };
        tileB = { tileO.getRight() + gap, tileA.getY(), ws, hs };
        tiles = { r.getX(), r.getY(), r.getWidth(), ho };
        fader.setBounds (tileA.getX() + 26, tiles.getBottom() + 34, tileA.getWidth() - 52, 26);
        tapR = { tileB.getX(), tiles.getBottom() + 16, 82, 48 };
        auto bottom = r.withTrimmedTop (ho + 100);
        holdBox = bottom.removeFromRight (bottom.getWidth() * 42 / 100);
        bottom.removeFromRight (16);
        padBox = bottom;
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        for (int i = 0; i < kVisPads; ++i)
            if (pad (i).contains (e.getPosition()))
            {
                if (learnClick ("pad:" + juce::String (i))) return;
                if (e.mods.isPopupMenu())
                {
                    visLookMenu (director, nullptr, false, [this, i] (const VisualSettings&, const juce::String& n)
                    {
                        if (n.isNotEmpty() && n != "Rack look") visact::editRig (song(), [&] (VisualRig& g) { g.live.pads[(size_t) i] = n; });
                    });
                    return;
                }
                director.loadPad (i);
                return;
            }
        for (int i = 0; i < kVisHolds; ++i)
            if (hold (i).contains (e.getPosition()))
            {
                if (learnClick ("hold:" + juce::String (i))) return;
                mouseHold = i;
                director.setHolds (1, 1u << i);
                return;
            }
        if (tapR.contains (e.getPosition())) { if (! learnClick ("tap")) director.tap(); return; }
    }
    void mouseUp (const juce::MouseEvent&) override { if (mouseHold >= 0) { mouseHold = -1; director.setHolds (1, 0); } }

private:
    juce::Rectangle<int> pad (int i) const
    {
        const auto in = padBox.reduced (16).withTrimmedTop (32);
        const int w = (in.getWidth() - 7 * 8) / 8, h = (in.getHeight() - 10) / 2;
        return { in.getX() + (i % 8) * (w + 8), in.getY() + (i / 8) * (h + 10), w, h };
    }
    juce::Rectangle<int> hold (int i) const
    {
        const auto in = holdBox.reduced (16).withTrimmedTop (32);
        const int w = (in.getWidth() - 3 * 8) / 4, h = (in.getHeight() - 2 * 8) / 3;
        return { in.getX() + (i % 4) * (w + 8), in.getY() + (i / 4) * (h + 8), w, h };
    }
    bool learnOn (const juce::String& t) const { return midi.learning && midi.target == t; }
    bool learnClick (const juce::String& t)
    {
        if (! midi.learning) return false;
        midi.target = t; midi.said.clear();
        repaint();
        return true;
    }
    void changeListenerCallback (juce::ChangeBroadcaster*) override { repaint(); }

    VisMidiMap& midi;
    juce::Slider fader;
    VisualRig rig;
    juce::Rectangle<int> tiles, tileA, tileO, tileB, tapR, padBox, holdBox;
    int mouseHold = -1;
};
} // namespace tk
