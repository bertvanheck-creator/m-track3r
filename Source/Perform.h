#pragma once
#include "Engine.h"
#include "Look.h"
#include "DeckUi.h"

namespace tk
{
// Live performance grid: every pattern is a pad. A pad press queues that pattern; it takes over at the next beat / bar / pattern end
// (the quantise setting), so the song can be played like clips. The strip at the bottom mutes tracks on the fly. The keys
// 1-8, Q-I, A-K and Z-, trigger the pads of the first four rows.
// A song with two decks (0.3.267) has its crossfader here too: the left and right arrow go to deck A and deck B at once, with Shift over the bars of a transition.
class PerformPanel : public juce::Component, private juce::Timer
{
public:
    PerformPanel (Song& s, Engine& e) : song (s), engine (e), strip (s, e)
    {
        addChildComponent (strip);
        quant.addItem ("Next row", 1);
        quant.addItem ("Next beat", 2);
        quant.addItem ("Next bar", 3);
        quant.addItem ("End of the pattern", 4);
        quant.setSelectedId (4, juce::dontSendNotification);
        quant.onChange = [this] { engine.liveQuant = quant.getSelectedId() - 1; };
        engine.liveQuant = 3;
        quantLbl.setText ("Switch at:", juce::dontSendNotification);
        stopBtn.onClick = [this] { engine.stop(); };
        addAndMakeVisible (quant); addAndMakeVisible (quantLbl); addAndMakeVisible (stopBtn);
        setWantsKeyboardFocus (true);
        startTimerHz (20);
        setSize (760, 520);
    }

    ~PerformPanel() override { if (engine.liveMode.load()) engine.stop(); engine.liveMode = false; }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        auto top = r.removeFromTop (28);
        quantLbl.setBounds (top.removeFromLeft (80)); quant.setBounds (top.removeFromLeft (180)); top.removeFromLeft (10);
        stopBtn.setBounds (top.removeFromLeft (90));
        r.removeFromTop (8);
        if (hasDecks()) { deckLine = r.removeFromTop (16); strip.setBounds (r.removeFromTop (34)); r.removeFromTop (8); }
        strip.setVisible (hasDecks());
        trackStrip = r.removeFromBottom (58);
        r.removeFromBottom (6);
        padArea = r;
    }

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        g.fillAll (th.card);
        const int n = (int) song.patterns.size();
        const int cols = 8, rows = juce::jmax (1, (n + cols - 1) / cols);
        const float pw = (float) padArea.getWidth() / cols, ph = juce::jmin (74.0f, (float) padArea.getHeight() / (float) rows);
        const int playing = engine.isPlaying() && engine.liveMode.load() ? engine.getLivePattern() : -1, queued = engine.getLiveQueued();
        const bool blink = (juce::Time::getMillisecondCounter() / 250) % 2 == 0;
        static const char* keys = "12345678qwertyuiasdfghjkzxcvbnm,";
        for (int i = 0; i < n; ++i)
        {
            const auto r = juce::Rectangle<float> (padArea.getX() + (float) (i % cols) * pw, padArea.getY() + (float) (i / cols) * ph, pw, ph).reduced (3.0f);
            const auto hue = juce::Colour::fromHSV ((float) ((i * 37) % 360) / 360.0f, 0.55f, th.dark ? 0.85f : 0.75f, 1.0f);
            const bool on = i == playing, q = i == queued;
            g.setColour (on ? hue : hue.withAlpha (th.dark ? 0.22f : 0.3f));
            tk::sqFill (g, r, 8.0f);
            if (q) { g.setColour (blink ? th.text : hue); tk::sqDraw (g, r.reduced (1.0f), 8.0f, 2.5f); }
            else if (on) { g.setColour (th.text.withAlpha (0.7f)); tk::sqDraw (g, r.reduced (1.0f), 8.0f, 1.5f); }
            g.setColour (on ? juce::Colours::black.withAlpha (0.85f) : th.text);
            g.setFont (uiFont (13.0f, true));
            const auto& p = song.patterns[(size_t) i];
            g.drawText (juce::String::formatted ("%02d", i) + (i < 32 ? juce::String ("  [") + juce::String::charToString ((juce::juce_wchar) keys[i]).toUpperCase() + "]" : juce::String()),
                        r.reduced (8, 5).toNearestInt(), juce::Justification::topLeft);
            g.setFont (uiFont (11.0f));
            g.drawText ((p.name.isEmpty() ? "Pattern" : p.name) + "  -  " + juce::String (p.numRows) + " rows", r.reduced (8, 5).toNearestInt(), juce::Justification::bottomLeft, true);
        }
        if (hasDecks())
        {
            g.setColour (th.textDim); g.setFont (uiFont (11.0f, true));
            const auto a = strip.stateOf (0), b = strip.stateOf (1);
            g.drawText ("DECKS  (left / right arrow = to deck A / B at the switch point, with Shift over " + (song.xfadeBars == 1 ? juce::String ("1 bar") : juce::String (song.xfadeBars) + " bars") + ")"
                        + (a.isNotEmpty() ? "     A " + a + "     B " + b : juce::String()), deckLine, juce::Justification::centredLeft);
        }
        // track mutes
        g.setColour (th.textDim);
        g.setFont (uiFont (11.0f, true));
        g.drawText ("TRACKS  (click = mute, shift-click = solo)", trackStrip.getX(), trackStrip.getY(), 400, 14, juce::Justification::centredLeft);
        const int nt = song.numTracks;
        const float tw = (float) trackStrip.getWidth() / (float) juce::jmax (1, nt);
        for (int t = 0; t < nt; ++t)
        {
            const auto r = juce::Rectangle<float> (trackStrip.getX() + t * tw, trackStrip.getY() + 18.0f, tw, (float) trackStrip.getHeight() - 18.0f).reduced (2.0f);
            const auto& tr = song.tracks[t];
            const float lvl = juce::jmin (1.0f, engine.getTrackLevel (t));
            g.setColour (tr.mute ? th.danger.withAlpha (0.55f) : tr.solo ? th.accent2 : th.panel);
            tk::sqFill (g, r, 5.0f);
            if (! tr.mute) { g.setColour (th.accent2.withAlpha (0.55f)); tk::sqFill (g, r.getX(), r.getBottom() - 3.0f - lvl * (r.getHeight() - 6.0f), r.getWidth(), 3.0f + lvl * (r.getHeight() - 6.0f), 4.0f); }
            g.setColour (th.text);
            g.setFont (uiFont (10.5f, true));
            g.drawText (juce::String (t), r.toNearestInt(), juce::Justification::centred);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        const auto p = e.getPosition();
        if (padArea.contains (p))
        {
            const int n = (int) song.patterns.size();
            const int cols = 8, rows = juce::jmax (1, (n + cols - 1) / cols);
            const float pw = (float) padArea.getWidth() / cols, ph = juce::jmin (74.0f, (float) padArea.getHeight() / (float) rows);
            const int i = (int) ((p.y - padArea.getY()) / ph) * cols + (int) ((p.x - padArea.getX()) / pw);
            if (i >= 0 && i < n && (int) ((p.y - padArea.getY()) / ph) < rows) launch (i);
        }
        else if (trackStrip.contains (p))
        {
            const int nt = song.numTracks;
            const int t = (int) ((p.x - trackStrip.getX()) / ((float) trackStrip.getWidth() / (float) juce::jmax (1, nt)));
            if (t >= 0 && t < nt && p.y > trackStrip.getY() + 18)
            {
                const juce::ScopedLock sl (song.lock);
                if (e.mods.isShiftDown()) song.tracks[t].solo = ! song.tracks[t].solo;
                else song.tracks[t].mute = ! song.tracks[t].mute;
            }
        }
        repaint();
    }

    bool keyPressed (const juce::KeyPress& k) override
    {
        static const juce::String keys = "12345678qwertyuiasdfghjkzxcvbnm,";
        const int i = keys.indexOfChar (juce::CharacterFunctions::toLowerCase (k.getTextCharacter()));
        if (i >= 0 && i < (int) song.patterns.size() && ! k.getModifiers().isCtrlDown()) { launch (i); return true; }
        if (k == juce::KeyPress::spaceKey) { engine.stop(); return true; }
        if (hasDecks() && (k.getKeyCode() == juce::KeyPress::leftKey || k.getKeyCode() == juce::KeyPress::rightKey))
        {
            const int d = k.getKeyCode() == juce::KeyPress::leftKey ? 0 : 1;
            if (k.getModifiers().isShiftDown() && engine.isPlaying() && ! engine.isLive()) strip.go (d, false);
            else engine.playDeck (d);
            return true;
        }
        return false;
    }

private:
    void launch (int pat)
    {
        if (! (engine.isPlaying() && engine.liveMode.load())) engine.playLive (pat);
        else engine.liveQueued = pat;
    }
    bool hasDecks() const { return ! song.orderB.empty(); }
    void timerCallback() override { if (strip.isVisible() != hasDecks()) resized(); repaint(); }

    Song& song;
    Engine& engine;
    juce::ComboBox quant;
    juce::Label quantLbl;
    juce::TextButton stopBtn { "Stop" };
    juce::Rectangle<int> padArea, trackStrip, deckLine;
    DeckStrip strip;
};
}
