#pragma once
#include "MidiLearn.h"
#include "Engine.h"
#include "FxUi.h"
#include "Look.h"
#include "TrackColour.h"

namespace tk
{
inline juce::String volText (float v)
{
    if (v < 0.002f) return "-inf";
    const float db = 20.0f * std::log10 (v / 0.8f); // 0 dB is the default fader position
    return (db > 0.05f ? "+" : "") + juce::String (db, 1) + " dB";
}

inline juce::String panText (float p)
{
    const int v = juce::roundToInt (p * 100.0f);
    return v == 0 ? juce::String ("C") : (v < 0 ? "L " : "R ") + juce::String (std::abs (v));
}

// Tick marks and labels to the left of a vertical volume fader.
inline void drawFaderScale (juce::Graphics& g, const juce::Slider& s, int labelX, int labelW, const Theme& th)
{
    static const struct { float v; const char* t; } marks[] = { { 1.2f, "+3" }, { 0.8f, "0" }, { 0.4f, "-6" }, { 0.2f, "-12" }, { 0.05f, "-24" } };
    g.setFont (monoFont (10.5f));
    for (auto& m : marks)
    {
        const float y = (float) s.getY() + (float) s.getPositionOfValue (m.v);
        g.setColour (m.v == 0.8f ? th.text : th.textDim);
        g.drawText (m.t, labelX, (int) y - 6, labelW, 12, juce::Justification::centredRight);
        g.fillRect ((float) labelX + (float) labelW + 2.0f, y, 3.0f, 1.0f);
    }
}

// One mixer strip per track: name, mute/solo, pan, eight effect slots, fader + meter + dB readout.

// A peak that holds for about a second and then falls.
struct PeakHold
{
    float v = 0.0f; int hold = 0;
    float update (float lvl)
    {
        if (lvl >= v) { v = lvl; hold = 36; }
        else if (hold > 0) --hold;
        else v = juce::jmax (lvl, v - 0.02f);
        return v;
    }
};

class MixerStrip : public juce::Component
{
public:
    // `through` (not transparent): the strip plays through the channel of that colour; `ghost` / `ghostPeak` is what it sends there, drawn see-through
    static void drawMeter (juce::Graphics& g, juce::Rectangle<int> m, float lvl, const Theme& th, float peak = 0.0f,
                           juce::Colour through = {}, float ghost = 0.0f, float ghostPeak = 0.0f)
    {
        auto mf = m.toFloat();
        g.setColour (th.field);
        tk::sqFill (g, mf, 3.0f);
        g.setColour (th.border);
        tk::sqDraw (g, mf.reduced (0.5f), 3.0f, 1.0f);
        g.setColour (th.textDim.withAlpha (0.55f));
        for (float f : { 0.25f, 0.5f, 0.75f }) g.fillRect (mf.getX() + 1.0f, mf.getY() + mf.getHeight() * f, mf.getWidth() - 2.0f, 1.0f);   // quarter marks
        if (! through.isTransparent())
        {
            g.setColour (through.withAlpha (0.13f));
            tk::sqFill (g, mf.reduced (1.0f), 2.5f);
            g.setColour (through.withAlpha (0.75f));
            tk::sqDraw (g, mf.reduced (0.5f), 3.0f, 1.0f);
            if (const float gh = mf.getHeight() * juce::jlimit (0.0f, 1.0f, ghost); gh > 0.5f)
            {
                juce::ColourGradient grad (th.danger.withAlpha (0.42f), 0, mf.getY(), th.accent2.withAlpha (0.42f), 0, mf.getBottom(), false);
                grad.addColour (0.18, th.accent.withAlpha (0.42f));
                g.setGradientFill (grad);
                const auto bar = mf.withTrimmedTop (mf.getHeight() - gh).reduced (1.0f, 0.0f);
                tk::sqFill (g, bar, 2.5f);
                g.setColour (through.withAlpha (0.95f));
                g.fillRect (bar.getX(), bar.getY(), bar.getWidth(), 1.5f);   // its top, so that the level is easy to read
            }
            if (ghostPeak > 0.01f)
            {
                g.setColour ((ghostPeak > 0.98f ? th.danger : th.text).withAlpha (0.5f));
                g.fillRect (mf.getX() + 1.0f, mf.getBottom() - mf.getHeight() * juce::jmin (1.0f, ghostPeak) - 1.0f, mf.getWidth() - 2.0f, 2.0f);
            }
        }
        const float hgt = mf.getHeight() * lvl;
        if (hgt > 0.5f)
        {
            juce::ColourGradient grad (th.danger, 0, mf.getY(), th.accent2, 0, mf.getBottom(), false);
            grad.addColour (0.18, th.accent);
            g.setGradientFill (grad);
            tk::sqFill (g, mf.withTrimmedTop (mf.getHeight() - hgt).reduced (1.0f, 0.0f), 2.5f);
        }
        if (peak > 0.01f)
        {
            g.setColour (peak > 0.98f ? th.danger : th.text);
            g.fillRect (mf.getX() + 1.0f, mf.getBottom() - mf.getHeight() * juce::jmin (1.0f, peak) - 1.0f, mf.getWidth() - 2.0f, 2.0f);   // the peak hold
        }
    }

    // Left and right next to each other, each with its own peak line (and, for a routed track, its own see-through level)
    static void drawStereoMeter (juce::Graphics& g, juce::Rectangle<int> m, const float (&lvl)[2], const Theme& th, const float (&peak)[2],
                                 juce::Colour through = {}, const float* ghost = nullptr, const float* ghostPeak = nullptr)
    {
        for (int c = 0; c < 2; ++c)
            drawMeter (g, meterBar (m, c), lvl[c], th, peak[c], through, ghost != nullptr ? ghost[c] : 0.0f, ghostPeak != nullptr ? ghostPeak[c] : 0.0f);
    }
    static juce::Rectangle<int> meterBar (juce::Rectangle<int> m, int c) { const int w = (m.getWidth() - 2) / 2; return c == 0 ? m.withWidth (w) : m.withTrimmedLeft (m.getWidth() - w); }
    static void drawMeterLetters (juce::Graphics& g, juce::Rectangle<int> m, const Theme& th)
    {
        g.setColour (th.textDim);
        g.setFont (uiFont (9.0f, true));
        for (int c = 0; c < 2; ++c) { const auto b = meterBar (m, c); g.drawText (c == 0 ? "L" : "R", b.getX() - 1, m.getBottom() + 1, b.getWidth() + 2, 10, juce::Justification::centred); }
    }

    static constexpr int nameY = 18, btnY = 44, panY = 72, panH = 30, panTextY = 102, rackY = 126, rackH = kNumFxSlots * 18,
                         faderY = rackY + rackH + 8, readoutH = 24, minH = faderY + 90 + readoutH;

    MixerStrip (Song& s, Engine& e, int t, AutomateFn automate, PluginFxFn plug)
        : song (s), engine (e), track (t), rack (s, t, std::move (automate), std::move (plug))
    {
        name.setEditable (false, true);
        name.setJustificationType (juce::Justification::centred);
        name.setFont (uiFont (13.0f, true));
        name.onTextChange = [this] { edit ([&] { song.tracks[track].name = name.getText(); }); };
        addAndMakeVisible (name);
        vol.onMenu = [this] { midilearn::menu (vol, "Level of " + trackTitle (song, track), track, 0, true); };
        pan.onMenu = [this] { midilearn::menu (pan, "Pan of " + trackTitle (song, track), track, 1, true); };
        on.onMenu = [this] { midilearn::menu (on, "Mute " + trackTitle (song, track), track, kLearnMute, false); };
        solo.onMenu = [this] { midilearn::menu (solo, "Solo " + trackTitle (song, track), track, kLearnSolo, false); };

        on.setButtonText ("Mute");
        on.setClickingTogglesState (true);
        on.setTooltip ("Mute this track (it goes red and the strip dims)");
        on.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffd0453a));
        on.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        on.onClick = [this] { edit ([&] { song.tracks[track].mute = on.getToggleState(); }); repaint(); };
        solo.setButtonText ("Solo");
        solo.setClickingTogglesState (true);
        solo.setTooltip ("Solo: hear only the soloed tracks");
        solo.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xfff0c030));
        solo.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
        solo.onClick = [this] { edit ([&] { song.tracks[track].solo = solo.getToggleState(); }); repaint(); };

        vol.setTitle ("Level of " + trackTitle (song, track)); pan.setTitle ("Pan of " + trackTitle (song, track));
        vol.setSliderStyle (juce::Slider::LinearVertical);
        vol.setRange (0.0, 1.5, 0.001);
        vol.setSkewFactorFromMidPoint (0.6);
        vol.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        vol.setDoubleClickReturnValue (true, 0.8);
        vol.onValueChange = [this] { edit ([&] { song.tracks[track].vol = (float) vol.getValue(); }); repaint(); };

        dc.setButtonText ("DC");
        dc.setClickingTogglesState (true);
        dc.setTooltip ("Remove DC offset from this track (5 Hz high-pass, before the effects)");
        dc.onClick = [this] { edit ([&] { song.tracks[track].dcRemove = dc.getToggleState(); }); };

        pan.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        pan.setRange (-1.0, 1.0, 0.01);
        pan.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        pan.setDoubleClickReturnValue (true, 0.0);
        pan.setTooltip ("Pan (double-click to centre)");
        pan.onValueChange = [this] { edit ([&] { song.tracks[track].pan = (float) pan.getValue(); }); repaint(); };

        for (juce::Component* c : std::initializer_list<juce::Component*> { &on, &solo, &dc, &vol, &pan, &rack })
        {
            c->setWantsKeyboardFocus (false);
            addAndMakeVisible (c);
        }
        refresh();
    }

    FxRack& fxRack() { return rack; }
    int trackIndex() const { return track; }
    juce::Rectangle<int> meterArea() const { return meterBounds(); }

    // where the strip stands among the tracks that play through the same channel
    struct Place
    {
        bool joinLeft = false, joinRight = false;   // the neighbour belongs to the same group: the coloured band runs on into it
        int sends = 0;                              // how many tracks play through this strip
        bool operator== (const Place& o) const { return joinLeft == o.joinLeft && joinRight == o.joinRight && sends == o.sends; }
    };
    void setPlace (Place p) { if (! (p == place)) { place = p; repaint(); } }
    const Place& placing() const { return place; }

    void refresh()
    {
        const auto& tr = song.tracks[track];
        name.setText (tr.name, juce::dontSendNotification);
        on.setToggleState (tr.mute, juce::dontSendNotification);
        solo.setToggleState (tr.solo, juce::dontSendNotification);
        dc.setToggleState (tr.dcRemove, juce::dontSendNotification);
        vol.setValue (tr.vol, juce::dontSendNotification);
        pan.setValue (tr.pan, juce::dontSendNotification);
        rack.refresh();
    }

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        auto b = getLocalBounds().toFloat().reduced (3.0f, 2.0f);
        g.setColour (th.panel);
        tk::sqFill (g, b, 10.0f);
        g.setColour (th.border);
        tk::sqDraw (g, b.reduced (0.5f), 10.0f, 1.0f);

        // the header: a band in the colour of the track with its number
        const int num = mixerNumberOf (song, track), route = mixerNumberOfRoute (song, track);
        const float x0 = place.joinLeft ? 0.0f : b.getX() + 1.0f, x1 = place.joinRight ? (float) getWidth() : b.getRight() - 1.0f;
        auto band = juce::Rectangle<float> (x0, b.getY() + 1.0f, x1 - x0, 15.0f);
        g.setColour (trackHue (route - 1).withAlpha (0.9f));   // a track that plays through another channel has the colour of that channel
        if (th.retro || (! place.joinLeft && ! place.joinRight)) tk::sqFill (g, band, 6.0f);
        else
        {
            juce::Path p;   // in a group the bands make one bar: only its two ends are round
            p.addRoundedRectangle (band.getX(), band.getY(), band.getWidth(), band.getHeight(), 6.0f, 6.0f, ! place.joinLeft, ! place.joinRight, ! place.joinLeft, ! place.joinRight);
            g.fillPath (p);
        }
        g.setColour (juce::Colours::black.withAlpha (0.75f));
        g.setFont (uiFont (13.0f, true));
        juce::String label (num);
        if (route != num) label << juce::String (juce::CharPointer_UTF8 (" \xe2\x86\x92 ")) << juce::String (route);
        if (place.sends > 0) label << "  +" << juce::String (place.sends);   // that many tracks join this strip
        g.drawText (label, juce::Rectangle<float> (b.getX(), band.getY(), b.getWidth(), band.getHeight()).toNearestInt(), juce::Justification::centred);

        g.setColour (th.textDim);
        g.setFont (monoFont (10.5f));
        g.drawText (panText (pan.getValue() == 0.0 ? 0.0f : (float) pan.getValue()), 0, panTextY, getWidth(), 14, juce::Justification::centred);
        g.setFont (uiFont (9.0f, true));
        if (th.studio) g.setGradientFill (studioHue (3, 10.0f, 56.0f));
        g.drawText ("EFFECTS", 10, rackY - 11, getWidth() - 20, 10, juce::Justification::centredLeft);
        if (th.studio) g.setGradientFill (studioHue (2, 10.0f, 38.0f));
        g.drawText ("LEVEL", 10, faderY - 10, getWidth() - 20, 10, juce::Justification::centredLeft);
        if (const float cpu = engine.trackCpu (track); cpu >= 0.005f)   // (0.3.221) what the track costs: its share of the audio block
        {
            g.setColour (cpu >= 0.12f ? th.danger : th.textDim);
            g.drawText ("CPU " + juce::String (juce::jmax (1, juce::roundToInt (cpu * 100.0f))) + "%", 10, faderY - 10, getWidth() - 20, 10, juce::Justification::centredRight);
        }

        drawFaderScale (g, vol, vol.getX() - 28, 22, th);
        float lv[2], held[2], sent[2], sentHeld[2];
        for (int c = 0; c < 2; ++c)
        {
            lv[c] = juce::jlimit (0.0f, 1.0f, engine.getTrackLevel (track, c)); held[c] = peak[c].update (lv[c]);
            sent[c] = juce::jlimit (0.0f, 1.0f, engine.getRoutedLevel (track, c)); sentHeld[c] = ghostPeak[c].update (sent[c]);
        }
        drawStereoMeter (g, meterBounds(), lv, th, held, route != num ? trackHue (route - 1) : juce::Colour(), sent, sentHeld);
        drawMeterLetters (g, meterBounds(), th);

        g.setColour (juce::jmax (held[0], held[1]) > 0.98f ? th.danger : th.text);
        g.setFont (monoFont (11.5f, true));
        g.drawText (volText ((float) vol.getValue()), 0, getHeight() - readoutH - 4, getWidth(), readoutH, juce::Justification::centred);
        if (song.tracks[track].mute)
        {
            g.setColour (th.panel.withAlpha (0.55f));
            tk::sqFill (g, b.withTrimmedTop (72.0f), 10.0f);   // a muted strip is dimmed (name and buttons stay clear)
        }
    }

    void resized() override
    {
        const int w = getWidth(), pad = 10;
        name.setBounds (pad - 2, nameY, w - 2 * pad + 4, 22);
        const int bw = (w - 2 * pad - 4) / 2;
        on.setBounds (pad, btnY, bw, 22);
        solo.setBounds (pad + bw + 4, btnY, bw, 22);
        pan.setBounds (w / 2 - panH / 2, panY, panH, panH);
        dc.setBounds (pad, panY + 4, juce::jmin (34, (w - panH) / 2 - pad - 2), 22);
        rack.setBounds (pad - 1, rackY, w - 2 * pad + 2, rackH);
        vol.setBounds (faderBounds());
    }

private:
    juce::Rectangle<int> faderArea() const { return { 0, faderY, getWidth(), juce::jmax (40, getHeight() - faderY - readoutH - 8) }; }
    juce::Rectangle<int> faderBounds() const
    {
        auto a = faderArea();
        const int w = getWidth();
        return { 34, a.getY(), juce::jmax (24, w - 34 - 30), a.getHeight() };
    }
    juce::Rectangle<int> meterBounds() const
    {
        auto a = faderArea();
        return { getWidth() - 27, a.getY() + 6, 18, a.getHeight() - 17 };   // (under it: L and R)
    }
    template <typename F> void edit (F&& f) { const juce::ScopedLock sl (song.lock); f(); }

    Song& song;
    Engine& engine;
    int track;
    juce::Label name;
    LearnButton on, solo; juce::TextButton dc;
    LearnSlider vol, pan;
    FxRack rack;
    PeakHold peak[2], ghostPeak[2];
    Place place;
};

class MixerPanel : public juce::Component, private juce::Timer
{
public:
    MixerPanel (Song& s, Engine& e)
        : song (s), engine (e),
          masterRack (s, -1, [this] (int t, int p) { if (onAutomate) onAutomate (t, p); },
                      [this] (int t, int sl, PluginAction a) { if (onPluginFx) onPluginFx (t, sl, a); })
    {
        addAndMakeVisible (viewport);
        holder.back = [this] (juce::Graphics& g) { paintGroups (g); };
        viewport.setViewedComponent (&holder, false);
        viewport.setScrollBarsShown (true, true);

        masterVol.onMenu = [this] { midilearn::menu (masterVol, "Master level", -1, 0, true); };
        masterVol.setTitle ("Master level");
        masterVol.setSliderStyle (juce::Slider::LinearVertical);
        masterVol.setRange (0.0, 1.5, 0.001);
        masterVol.setSkewFactorFromMidPoint (0.6);
        masterVol.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        masterVol.setDoubleClickReturnValue (true, 0.8);
        masterVol.setWantsKeyboardFocus (false);
        masterVol.onValueChange = [this] { const juce::ScopedLock sl (song.lock); song.masterVol = (float) masterVol.getValue(); repaint(); };
        addAndMakeVisible (masterVol);
        addAndMakeVisible (masterRack);
        visualsBtn.setButtonText ("VISUALS");
        visualsBtn.setTooltip ("Visual synth: a moving picture made from the master output, with its own window and a full screen");
        visualsBtn.setWantsKeyboardFocus (false);
        visualsBtn.onClick = [this] { if (onVisuals) onVisuals(); };
        addAndMakeVisible (visualsBtn);
        rebuild();
        startTimerHz (30);
    }

    AutomateFn onAutomate;
    PluginFxFn onPluginFx;
    std::function<void()> onVisuals;   // the button above the master strip

    void devPick (int strip, int slot, int id) { if (strip >= 0 && strip < (int) strips.size()) strips[(size_t) strip]->fxRack().pick (slot, id); }   // (dev: a choice in a slot menu)

    void rebuild()
    {
        strips.clear();
        for (int t = 0; t < song.numTracks; ++t)
        {
            if (song.tracks[t].joined) continue; // extra note columns share the strip of their track
            strips.push_back (std::make_unique<MixerStrip> (song, engine, t, [this] (int tr, int p) { if (onAutomate) onAutomate (tr, p); },
                                                            [this] (int tr, int sl, PluginAction a) { if (onPluginFx) onPluginFx (tr, sl, a); }));
            holder.addAndMakeVisible (*strips.back());
        }
        masterVol.setValue (song.masterVol, juce::dontSendNotification);
        masterRack.refresh();
        resized();
    }

    void refresh()
    {
        if ((int) strips.size() != song.numLeaders()) rebuild();
        for (auto& st : strips) st->refresh();
        masterVol.setValue (song.masterVol, juce::dontSendNotification);
        masterRack.refresh();
        if (layoutKey (groupsOf (song)) != shownKey) resized();
    }

    // The strips from left to right, in groups: tracks that play through the same channel stand together, that channel first and the tracks that
    // join it behind it. A group stands where its first track is; a track on its own is a group of one. (The tracks themselves keep their order.)
    static std::vector<std::vector<int>> groupsOf (const Song& s)
    {
        std::vector<std::vector<int>> out;
        std::array<bool, kMaxTracks> done {};
        std::function<void (int, std::vector<int>&)> take = [&] (int t, std::vector<int>& group)
        {
            done[(size_t) t] = true; group.push_back (t);
            for (int u = 0; u < s.numTracks; ++u) if (! s.tracks[u].joined && ! done[(size_t) u] && s.mixLane (u) == t) take (u, group);
        };
        for (int t = 0; t < s.numTracks; ++t)
        {
            if (s.tracks[t].joined || done[(size_t) t]) continue;
            int head = t;   // follow the route to its end (or, when routes go round in a circle, to a track on the circle)
            std::array<bool, kMaxTracks> seen {};
            while (! seen[(size_t) head]) { seen[(size_t) head] = true; const int next = s.mixLane (head); if (next == head) break; head = next; }
            std::vector<int> group;
            take (head, group);
            out.push_back (std::move (group));
        }
        return out;
    }
    juce::Rectangle<int> testMasterMeter() const { return masterMeter(); }
    // (for the tests: where the strip of a track stands, and its strip)
    MixerStrip* stripOf (int track) { for (auto& st : strips) if (st->trackIndex() == track) return st.get(); return nullptr; }
    juce::Component& testHolder() { return holder; }

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        g.fillAll (th.card);
        auto m = masterBounds().toFloat().reduced (3.0f, 2.0f);
        g.setColour (th.accent.withAlpha (th.dark ? 0.12f : 0.10f));
        tk::sqFill (g, m, 10.0f);
        g.setColour (th.accent.withAlpha (0.5f));
        tk::sqDraw (g, m.reduced (0.5f), 10.0f, 1.0f);

        g.setColour (th.text);
        g.setFont (uiFont (13.0f, true));
        g.drawText (juce::String ("MASTER  ") + juce::String::fromUTF8 ("\xe2\x96\xbe"), masterBounds().withTrimmedTop (MixerStrip::nameY).withHeight (22), juce::Justification::centred);   // click: loudness / limiter presets

        // loudness: the peak level and the three LUFS values of the master output (momentary, short-term, integrated); click one to start a new measurement
        const float lvl = engine.getMasterLevel();
        const juce::String peakTxt = lvl < 0.001f ? juce::String ("-inf") : juce::String (20.0f * std::log10 (lvl), 1);
        auto lufsText = [] (float v) { return v <= -100.0f ? juce::String ("--") : juce::String (v, 1); };
        const auto& ld = engine.loud;
        const float integ = ld.integrated.load();
        for (int i = 0; i < 4; ++i)
        {
            const auto c = loudCell (i);
            g.setColour (th.textDim); g.setFont (uiFont (9.5f, true));
            g.drawText (i == 0 ? "PEAK dBFS" : i == 1 ? "MOMENTARY" : i == 2 ? "SHORT-TERM" : "INTEGRATED", c.withHeight (12), juce::Justification::centred);
            const juce::String v = i == 0 ? peakTxt : lufsText (i == 1 ? ld.momentary.load() : i == 2 ? ld.shortTerm.load() : integ);
            g.setColour (i == 0 ? (lvl > 0.98f ? th.danger : th.accent2) : i == 3 ? th.accent : th.text);
            g.setFont (monoFont (i == 0 ? 15.0f : 14.0f, true));
            g.drawText (v, c.withTrimmedTop (11).withHeight (17), juce::Justification::centred);
            if (i > 0) { g.setColour (th.textDim); g.setFont (monoFont (9.0f)); g.drawText ("LUFS", c.withTrimmedTop (27).withHeight (10), juce::Justification::centred); }
        }

        drawFaderScale (g, masterVol, masterVol.getX() - 28, 22, th);
        float mlv[2], mheld[2];
        for (int c = 0; c < 2; ++c) { mlv[c] = juce::jlimit (0.0f, 1.0f, engine.getMasterLevel (c)); mheld[c] = masterPeak[c].update (mlv[c]); }
        MixerStrip::drawStereoMeter (g, masterMeter(), mlv, th, mheld);
        MixerStrip::drawMeterLetters (g, masterMeter(), th);
        g.setColour (th.text);
        g.setFont (monoFont (11.5f, true));
        g.drawText (volText ((float) masterVol.getValue()), masterBounds().withTrimmedBottom (4).removeFromBottom (MixerStrip::readoutH), juce::Justification::centred);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        // strips stretch to fill the panel when they fit, otherwise scroll at a fixed width
        const int avail = r.getWidth() - 120;
        const int n = juce::jmax (1, (int) strips.size());
        stripW = juce::jlimit (96, 150, avail / n);
        if (stripW * n > avail) stripW = 100;
        masterW = stripW + 16;

        auto m = r.removeFromRight (masterW);   // the master strip sits at the right end, after the tracks
        masterX = m.getX();
        masterRack.setBounds (m.getX() + 9, MixerStrip::rackY, m.getWidth() - 18, MixerStrip::rackH);
        visualsBtn.setBounds (m.getX() + 12, 3, m.getWidth() - 24, 15);
        const int fh = juce::jmax (40, getHeight() - MixerStrip::faderY - MixerStrip::readoutH - 8);
        masterVol.setBounds (masterX + 34, MixerStrip::faderY, juce::jmax (24, masterW - 34 - 34), fh);
        viewport.setBounds (r);
        const int sb = viewport.getScrollBarThickness();
        const bool hBar = stripW * n > r.getWidth();
        const int h = juce::jmax (MixerStrip::minH, r.getHeight() - (hBar ? sb : 0));
        holder.setSize (juce::jmax (r.getWidth() - (h > r.getHeight() ? sb : 0), n * stripW), h);
        const auto groups = groupsOf (song);
        shownKey = layoutKey (groups);
        shownGroups = groups;
        int at = 0;
        for (const auto& group : groups)
            for (size_t k = 0; k < group.size(); ++k, ++at)
                if (auto* st = stripOf (group[k]))
                {
                    int sends = 0; for (int u : group) sends += u != group[k] && song.mixLane (u) == group[k] ? 1 : 0;
                    st->setPlace ({ k > 0, k + 1 < group.size(), sends });
                    st->setBounds (at * stripW, 0, stripW, h);
                }
        holder.repaint();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! masterBounds().contains (e.getPosition())) return;
        if (e.y < 42) { showLoudnessMenu(); return; }
        for (int i = 1; i < 4; ++i) if (loudCell (i).contains (e.getPosition())) { engine.loud.requestReset(); return; }
        if (loudCell (0).contains (e.getPosition())) engine.loud.requestReset();
    }

private:
    juce::Rectangle<int> loudCell (int i) const
    {
        const int w = (masterW - 20) / 2;
        return { masterX + 10 + (i % 2) * w, 46 + (i / 2) * 37, w, 37 };
    }

    // The limiter goes behind the last effect of the master chain. "Streaming" / "Club" set its gain from the loudness measured over the last play-through.
    void addLimiter (float gainDb, float ceilingDb, float releaseMs)
    {
        int slot = -1, last = -1;
        for (int s = 0; s < kNumFxSlots; ++s) { if (song.masterFx[s].type == 8) slot = s; if (song.masterFx[s].type != 0) last = s; }
        if (slot < 0) slot = last + 1;
        if (slot >= kNumFxSlots)
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Limiter", "All 8 master effect slots are in use. Remove one first.");
            return;
        }
        {
            const juce::ScopedLock sl (song.lock);
            resetSlot (song.masterFx[slot], 8);
            song.masterFx[slot].p[0] = juce::jlimit (0.0f, 24.0f, gainDb); song.masterFx[slot].p[1] = ceilingDb; song.masterFx[slot].p[2] = releaseMs;
        }
        masterRack.refresh();
    }

    void showLoudnessMenu()
    {
        juce::PopupMenu m;
        m.addSectionHeader ("Master loudness");
        m.addItem (1, "Add limiter: safe (ceiling -1 dB, no extra gain)");
        m.addItem (2, "Add limiter: loud (+6 dB gain, ceiling -0.3 dB)");
        m.addItem (3, "Add limiter and set the gain for -14 LUFS (streaming)");
        m.addItem (4, "Add limiter and set the gain for -9 LUFS (club / loud)");
        m.addSeparator();
        m.addItem (5, "Start a new loudness measurement");
        m.addSectionHeader ("Play the whole song first: the gain is set from the integrated value.");
        juce::Component::SafePointer<MixerPanel> sp (this);
        m.showMenuAsync (juce::PopupMenu::Options(), [sp] (int r)
        {
            if (sp == nullptr || r == 0) return;
            if (r == 1) sp->addLimiter (0.0f, -1.0f, 100.0f);
            else if (r == 2) sp->addLimiter (6.0f, -0.3f, 80.0f);
            else if (r == 5) sp->engine.loud.requestReset();
            else
            {
                const float integ = sp->engine.loud.integrated.load(), target = r == 3 ? -14.0f : -9.0f;
                if (integ <= -100.0f)
                {
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Loudness", "Play the whole song first, so the INTEGRATED value is measured. Then choose this again.");
                    return;
                }
                float have = 0.0f; for (int s = 0; s < kNumFxSlots; ++s) if (sp->song.masterFx[s].type == 8 && ! sp->song.masterFx[s].bypass) have = sp->song.masterFx[s].p[0];   // gain a limiter already adds (it is in the measurement)
                const float need = target - integ + have;   // the limiter adds gain; it cannot make a song quieter (use the master fader for that)
                sp->addLimiter (juce::jmax (0.0f, need), -1.0f, 100.0f);
                if (need < 0.0f)
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Loudness",
                                                            "The song is already louder (" + juce::String (integ, 1) + " LUFS) than the target (" + juce::String (target, 0)
                                                            + " LUFS). The limiter was added with no extra gain; lower the master fader to reach the target.");
            }
        });
    }

    juce::Rectangle<int> masterBounds() const { return { masterX, 0, masterW, getHeight() }; }
    juce::Rectangle<int> masterMeter() const
    {
        const int fh = juce::jmax (40, getHeight() - MixerStrip::faderY - MixerStrip::readoutH - 8);
        return { masterX + masterW - 33, MixerStrip::faderY + 6, 22, fh - 17 };
    }
    // behind the strips: a frame and a tint in the colour of the channel around the strips that belong together
    void paintGroups (juce::Graphics& g)
    {
        int at = 0;
        for (const auto& group : shownGroups)
        {
            const int count = (int) group.size();
            if (count > 1 && group[0] < song.numTracks)
            {
                const auto hue = trackHue (mixerNumberOf (song, group[0]) - 1);
                const auto r = juce::Rectangle<float> ((float) (at * stripW), 0.0f, (float) (count * stripW), (float) holder.getHeight()).reduced (0.75f, 0.25f);
                g.setColour (hue.withAlpha (0.30f));
                tk::sqFill (g, r, 12.0f);
                g.setColour (hue.withAlpha (0.95f));
                tk::sqDraw (g, r, 12.0f, 1.5f);
            }
            at += count;
        }
    }
    std::vector<int> layoutKey (const std::vector<std::vector<int>>& groups) const
    {
        std::vector<int> key;
        for (const auto& group : groups) { for (int t : group) { key.push_back (t); key.push_back (song.mixLane (t)); } key.push_back (-1); }
        return key;
    }
    void timerCallback() override
    {
        if ((int) strips.size() == song.numLeaders() && layoutKey (groupsOf (song)) != shownKey) resized();   // a route changed elsewhere
        repaint(); for (auto& s : strips) s->repaint();
    }

    Song& song;
    Engine& engine;
    juce::Viewport viewport;
    struct Holder : juce::Component { std::function<void (juce::Graphics&)> back; void paint (juce::Graphics& g) override { if (back) back (g); } };
    Holder holder;
    std::vector<std::vector<int>> shownGroups;
    std::vector<int> shownKey;
    std::vector<std::unique_ptr<MixerStrip>> strips;
    LearnSlider masterVol;
    juce::TextButton visualsBtn;
    FxRack masterRack;
    int stripW = 100, masterW = 116, masterX = 0;
    PeakHold masterPeak[2];
};
} // namespace tk
