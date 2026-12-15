#pragma once
#include <map>
#include "MidiLearn.h"
#include "Panels.h"
#include "Engine.h"
#include "SampleFx.h"
#include "PitchEdit.h"
#include "Shortcuts.h"
#include "Config.h"
#include "Tempo.h"
#include "AnalogUi.h"
#include "AnalogImport.h"
#include "SynthPresets.h"
#include "Fatten.h"
#include "FloatWin.h"
#include "FxPanel.h"
#include "SynthScreens.h"
#include "GrainLens.h"
#include "LayerModel.h"
#include "SynthAuto.h"
#include "LayerRack.h"
#include "QuickStrip.h"
#include <functional>
#include <set>

namespace tk
{
// Waveform of the selected instrument (sampler) or one oscillator cycle (synth), with range selection.
class WaveDisplay : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    WaveDisplay (Song& s) : song (s) { startTimerHz (30); }
    ~WaveDisplay() override { if (engine != nullptr) { if (synthWatching >= 0 && engine->synthWatch.load() == synthWatching) engine->synthWatch.store (-1); if (engine->grainWatch.load() == instrument) engine->grainWatch.store (-1); if (sliceWatching) engine->sliceWatch.store (-1); if (headWatching) engine->headWatch.store (-1); } }

    Engine* engine = nullptr;   // set by the sample page: the granular display shows its live grains

    int instrument = 0;
    int layer = 0;                       // a layered synth: the slot of the layer the pictures show
    int solo = 0;                        // the pop-out: only this screen, as large as the component (1 source, 2 filter, 3 amp envelope, 4 motion, 5 output; 0 = all five)
    bool mini = false;                   // 0.3.209: a block of the flow strip: only the picture, the title of its panel lies outside the component
    bool paused = false;                 // the pop-out is open over this picture: it asks the engine for nothing
    std::function<void (int)> onPopOut;  // set on the picture of the page: a click on a screen (not a drag) opens it larger
    std::function<void()> onSelectionChanged;

    // the sound the synth screens show: the instrument, or the sound of the shown layer of a layered synth
    const Instrument& snd() const { return layers::sound (song.instruments[(size_t) instrument], layer); }

    void clearSelection() { selA = selB = -1; repaint(); if (onSelectionChanged) onSelectionChanged(); }
    bool hasSelection() const { return selA >= 0 && selB >= 0 && selB != selA; } // either direction: dragging right-to-left works too
    void selectAll (int n) { selA = 0; selB = n; repaint(); if (onSelectionChanged) onSelectionChanged(); }
    int selStart() const { return juce::jmin (selA, selB); }
    int selEnd() const { return juce::jmax (selA, selB); }

    // 0.3.214: what the overview, the ruler and the selection bar of the sample page need
    std::function<void()> onViewChanged;   // the shown part changed (wheel, overview)
    std::function<void()> onPainted;       // the whole sampler picture was painted again (an edit, a selection, a zoom)
    bool snapZero = false;                 // the ends of a dragged selection land on the nearest zero crossing
    bool selDragging = false;              // a selection is being dragged (the selection bar waits for the mouse to come up)
    int sampleLen() const { return instrument >= 0 && instrument < (int) song.instruments.size() ? song.instruments[(size_t) instrument].sample.getNumSamples() : 0; }
    void viewOf (double& start, double& count) const
    {
        const int len = sampleLen();
        if (len < 1) { start = 0.0; count = 1.0; return; }
        getView (len, start, count);
    }
    void setViewRange (double start, double count)
    {
        const int len = sampleLen();
        if (len < 2) return;
        viewInst = instrument; viewLenOf = len;
        count = juce::jlimit (juce::jmin (32.0, (double) len), (double) len, count);
        viewLen = count >= (double) len - 0.5 ? 0.0 : count;
        viewStart = viewLen == 0.0 ? 0.0 : juce::jlimit (0.0, (double) len - count, start);
        repaint();
        if (onViewChanged) onViewChanged();
    }
    void selectRange (int a, int b) { selA = a; selB = b; repaint(); if (onSelectionChanged) onSelectionChanged(); }
    // the nearest zero crossing (of all channels together) within 5 ms of p, or p itself
    int snapPos (int p) const
    {
        if (! snapZero || ! sampleWithAudio()) return p;
        const auto& in = song.instruments[(size_t) instrument];
        const int len = in.sample.getNumSamples(), nc = in.sample.getNumChannels();
        if (p <= 0 || p >= len) return p;
        auto v = [&] (int i) { float t = 0.0f; for (int c = 0; c < nc; ++c) t += in.sample.getSample (c, i); return t; };
        const int reach = juce::jlimit (8, 4000, (int) (in.sampleRate * 0.005));
        for (int d = 0; d <= reach; ++d)
            for (int sg = -1; sg <= 1; sg += 2)
            {
                const int i = p + sg * d;
                if (i < 1 || i >= len) continue;
                const float a = v (i - 1), b = v (i);
                if (b == 0.0f || (a < 0.0f) != (b < 0.0f)) return i;
            }
        return p;
    }

    int vowelPick = -1;       // 0.3.247: the source card of the vowel engine: 0 the vowel chart, 1 the throat (VOICE), 2 the movement; -1 = the chart
    int vwDrag = 0, vwHot = 0; // the vowel handle being dragged / under the mouse: 1 A, 2 B
    int mouthHot = 0, mouthPart = 0, mouthSide = -1;   // 0.3.254: the part of the mouth (synscr::MouthPart) under the mouse / being dragged; the vowel its tongue belongs to: 0 A, 1 B, -1 the one that sounds
    bool mouthOver = false;                            // the mouse is over the mouth: it stands still
    synscr::MouthVals mouthFrom;
    juce::Point<float> mouthDisc; float mouthDiscR = 0.0f;   // Orbit Desk: the circle the mouth takes clicks in (the ring around it is the dial of the card); 0 = the whole picture
    bool hitTest (int x, int y) override
    {
        if (vowelPick == 1 && mouthDiscR > 0.0f && juce::Point<float> ((float) x, (float) y).getDistanceFrom (mouthDisc) > mouthDiscR) return false;
        return juce::Component::hitTest (x, y);
    }
    bool mouthB() const { const auto& in = snd(); return mouthSide >= 0 ? mouthSide == 1 : in.vwMotion == 0 && in.vwMorph > 0.5f; }
    bool mouthShown() const { return synthTiles() && vowelPick == 1 && snd().engine == 7; }
    synscr::MouthGeo mouthGeo() const   // where the parts stand (the vowel that is edited)
    {
        const auto& in = snd(); const auto v = synscr::MouthVals::of (in, mouthB());
        const float pl[3] { v.x, v.y, v.round };
        return synscr::MouthGeo (synscr::screenOf (tiles().src), in, pl);
    }
    int lfoPick = -1;         // 0.3.246: the card of the LFOs: the LFO whose tab is chosen (0 = LFO 1 .. 4 = LFO 5) is drawn alone; -1 = LFO 1 and 2 together
    // ---- 0.3.257: the Granular page: the wave with its magnifier (GrainLens.h)
    bool lensCard = false;    // set by the card
    GrainLens lens;
    bool lensOn() const { return lensCard && synthTiles() && snd().engine == 2; }
    GrainLens::Src lensSrc() const
    {
        const auto& in = snd(); const auto& host = song.instruments[(size_t) instrument];   // (a granular layer cuts its grains from the sample of the instrument)
        GrainLens::Src s;
        if (in.grSource <= 0 && host.sample.getNumSamples() > 64)
        {
            s.l = host.sample.getReadPointer (0); s.r = host.sample.getNumChannels() > 1 ? host.sample.getReadPointer (1) : nullptr;
            s.n = host.sample.getNumSamples(); s.rate = host.sampleRate > 1.0 ? host.sampleRate : 44100.0; s.name = "Own sample";
            return s;
        }
        const int k = juce::jlimit (0, SynthTables::kTextures - 1, in.grSource - 1);
        const auto& t = SynthTables::get().texture (k);
        s.l = t.data(); s.n = (int) t.size(); s.rate = (double) SynthTables::kTexRate; s.name = SynthTables::textureName (k);
        if (in.grSource <= 0) s.name << " (no sample loaded)";
        return s;
    }
    void paintLens (juce::Graphics& g)
    {
        std::vector<GrainLens::Grain> grains; std::vector<GrainLens::Head> heads;
        for (int i = 0; i < snap.grains; ++i) { const auto& v = snap.g[i]; grains.push_back ({ v.from, v.span, v.phase, v.pan, v.level, v.reverse }); }
        for (int i = 0; i < snap.voices; ++i) heads.push_back ({ snap.centre[i], snap.level[i] });
        lens.paint (g, getLocalBounds().toFloat(), snd(), lensSrc(), grains, heads);
    }
    void lensFollow()   // a note that travels through the sound (Scan): the magnifier goes along
    {
        if (! lensOn()) return;
        int best = -1;
        for (int i = 0; i < snap.voices; ++i) if (best < 0 || snap.level[i] > snap.level[best]) best = i;
        if (best < 0 || snd().grScan == 0.0f || lens.drag != GrainLens::PtNone) { if (lens.follow >= 0.0f) { lens.follow = -1.0f; repaint(); } return; }
        const float to = snap.base[best];
        lens.follow = lens.follow < 0.0f || std::abs (to - lens.follow) > 0.3f ? to : lens.follow + (to - lens.follow) * 0.35f;
    }
    void lensDown (const juce::MouseEvent& e)
    {
        gestureNoted = false; dragTile = TileNone; dragPt = -1; pressTile = TileNone; pressMoved = false; dragDown = e.position;
        if (e.mods.isPopupMenu()) return;
        const auto src = lensSrc();
        const int p = lens.hit (getLocalBounds().toFloat(), snd(), src, e.position);
        if (p == GrainLens::PtNone) return;
        if (p == GrainLens::PtMinus || p == GrainLens::PtPlus) { lens.stepZoom (snd(), src, p == GrainLens::PtPlus ? 1 : -1); repaint(); return; }
        lens.drag = p; dragTile = TileSource;
        if (p != GrainLens::PtStrip) lens.hold (snd(), src);   // (the close-up stands still while it is dragged in)
        if (p == GrainLens::PtStrip || p == GrainLens::PtClose) lensDrag (e);
        else repaint();
    }
    void lensDrag (const juce::MouseEvent& e)
    {
        const auto src = lensSrc(); const auto q = lens.geo (getLocalBounds().toFloat());
        auto r3 = [] (float v) { return std::round (v * 1000.0f) / 1000.0f; };
        if (lens.drag == GrainLens::PtStrip) { const float t = r3 (lens.stripT (q, e.position.x)); synthEdit ([&] (Instrument& i) { i.grPos = t; }); return; }
        float a, b; lens.range (snd(), src, a, b);
        const float t = lens.closeT (q, a, b, e.position.x);
        if (lens.drag == GrainLens::PtClose)
        {
            const float fine = b - a < 0.05f ? juce::jlimit (0.0f, 1.0f, t) : r3 (juce::jlimit (0.0f, 1.0f, t));
            synthEdit ([&] (Instrument& i) { i.grPos = fine; });
        }
        else if (lens.drag == GrainLens::PtGripL || lens.drag == GrainLens::PtGripR)
        {
            const float px = 11.0f * lens.z / q.iw * (b - a);   // (with Spray at 0 the grips stand a little off the line)
            float d = lens.drag == GrainLens::PtGripR ? t - snd().grPos : snd().grPos - t;
            if (d <= px) d = 0.0f;
            synthEdit ([&] (Instrument& i) { i.grSpray = juce::jlimit (0.0f, 1.0f, std::round (d * 200.0f) / 100.0f); });
        }
    }
    void lensMove (const juce::MouseEvent& e)
    {
        const int p = lens.hit (getLocalBounds().toFloat(), snd(), lensSrc(), e.position);
        if (p != lens.hot) { lens.hot = p; repaint(); }
        setTooltip (GrainLens::tip (p));
        using MC = juce::MouseCursor;
        setMouseCursor (p == GrainLens::PtGripL || p == GrainLens::PtGripR ? MC::LeftRightResizeCursor : p == GrainLens::PtClose || p == GrainLens::PtStrip ? MC::DraggingHandCursor : p != GrainLens::PtNone ? MC::PointingHandCursor : MC::NormalCursor);
    }
    bool lensWheel (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)   // false: not over the sound (the page scrolls)
    {
        const int p = lens.hit (getLocalBounds().toFloat(), snd(), lensSrc(), e.position);
        if (p == GrainLens::PtNone || w.deltaY == 0.0f) return false;
        lens.stepZoom (snd(), lensSrc(), (w.deltaY > 0.0f) != w.isReversed ? 1 : -1);
        repaint();
        return true;
    }
    void lensDoubleClick (const juce::MouseEvent& e)
    {
        const int p = lens.hit (getLocalBounds().toFloat(), snd(), lensSrc(), e.position);
        const bool grip = p == GrainLens::PtGripL || p == GrainLens::PtGripR || lens.drag == GrainLens::PtGripL || lens.drag == GrainLens::PtGripR;
        lens.release(); dragTile = TileNone;
        const Instrument def;
        if (grip) { gestureNoted = false; synthEdit ([&] (Instrument& i) { i.grSpray = def.grSpray; }); }
        else if (p == GrainLens::PtClose || p == GrainLens::PtStrip) { gestureNoted = false; lens.zoomStep = 0; synthEdit ([&] (Instrument& i) { i.grPos = def.grPos; }); }
        gestureNoted = false;
    }
    bool roundMask = false;   // 0.3.242 (Orbit Desk): the picture is drawn bare (no card, no title, no dark field) onto the round screen the card draws behind it
    void paint (juce::Graphics& g) override
    {
        const bool synthSound = instrument >= 0 && instrument < (int) song.instruments.size() && song.instruments[(size_t) instrument].type == Instrument::Synth;
        if (synthSound)
        {
            if (lensOn()) { paintLens (g); return; }
            synscr::bare() = roundMask;
            paintSynth (g, snd());
            synscr::bare() = false;
            return;
        }
        // 0.3.214: a dark screen in the look of the page (Lumen): the wave in the accent of the look, one lane per channel, the beat grid, the loop in the colour of the loop
        const auto th = Config::get().theme();
        const juce::Colour scr = synfx::lcd(), ink = synfx::lcdInk(), quiet = synfx::scrMuted(), line = synfx::scrLine();
        const auto bounds = getLocalBounds().toFloat();
        g.setColour (scr);
        g.fillRoundedRectangle (bounds, 8.0f);
        auto frame = [&] { g.setColour (line); g.drawRoundedRectangle (bounds.reduced (0.5f), 8.0f, 1.0f); };
        if (instrument < 0 || instrument >= (int) song.instruments.size()) { frame(); return; }
        const auto& in = song.instruments[(size_t) instrument];
        const int w = getWidth(), h = getHeight();

        if (in.type == Instrument::Hardware)
        {
            g.setColour (quiet);
            g.setFont (uiFont (15.0f));
            g.drawText ("ext.Hardware  -  MIDI out to " + (in.hwPort.isEmpty() ? juce::String ("(no port chosen)") : in.hwPort) + ", channel " + juce::String (in.hwChan)
                        + "\nDouble-click it in the instrument list to open its editor (port, channel, controller matrix).",
                        getLocalBounds(), juce::Justification::centred);
            frame(); return;
        }
        if (in.type == Instrument::Plugin)
        {
            g.setColour (quiet);
            g.setFont (uiFont (15.0f));
            if (in.plugin.remote)   // a peer's plug-in that is not installed here (see MainComponent::resolveLocalPlugin)
            {
                g.setColour (th.danger);
                g.drawText (pluginFormatName (in.plugin) + " plug-in  -  " + in.plugin.name + "  -  not installed on this computer\n"
                            + (in.owner.isNotEmpty() ? "It belongs to " + in.owner + ". " : juce::String())
                            + "The notes stay in the song and play again as soon as you install it. A frozen track plays as audio.",
                            getLocalBounds().reduced (12), juce::Justification::centred);
                frame(); return;
            }
            g.drawText (pluginFormatName (in.plugin) + " plug-in instrument  -  " + in.plugin.name + "\nDouble-click it in the instrument list to open its window.",
                        getLocalBounds(), juce::Justification::centred);
            frame(); return;
        }
        const int len = in.sample.getNumSamples();
        if (len == 0)
        {
            g.setColour (quiet);
            g.setFont (uiFont (14.0f));
            g.drawText ("No sample yet  -  drop an audio file here, or record one", getLocalBounds(), juce::Justification::centred);
            frame(); return;
        }
        double vs, vn;
        getView (len, vs, vn);
        auto sx = [&] (double smp) { return (float) ((smp - vs) / vn * w); };
        const int nCh = juce::jlimit (1, 2, in.sample.getNumChannels());
        const float laneH = (float) h / (float) nCh;

        if (in.sampleBpm >= 20.0f && in.sampleRate > 0.0)   // the beat grid: every beat (or every 2nd, 4th ... when they get too close), the bars stronger
        {
            const double beat = 60.0 / in.sampleBpm * in.sampleRate, pxBeat = beat / vn * w;
            int every = 1;
            while (pxBeat * every < 14.0 && every < 65536) every *= 2;
            const int b0 = juce::jmax (0, (int) std::floor (vs / beat) / every * every), b1 = (int) std::ceil ((vs + vn) / beat);
            for (int b = b0; b <= b1; b += every)
            {
                g.setColour (line.withAlpha (b % 4 == 0 ? 0.95f : 0.45f));
                g.fillRect (juce::roundToInt (sx (b * beat)), 0, 1, h);
            }
        }
        for (int c = 0; c < nCh; ++c)   // the zero line of each lane, and the line between the lanes
        {
            g.setColour (line.withAlpha (0.8f));
            g.fillRect (0, (int) (laneH * ((float) c + 0.5f)), w, 1);
            if (c > 0) { g.setColour (line); g.fillRect (0, (int) (laneH * (float) c), w, 1); }
        }
        if (hasSelection())
        {
            const float x0 = sx (selStart()), x1 = sx (selEnd());
            g.setColour (ink.withAlpha (0.11f));
            g.fillRect (x0, 0.0f, x1 - x0, (float) h);
            g.setColour (ink.withAlpha (0.6f));
            g.fillRect (x0, 0.0f, 1.0f, (float) h); g.fillRect (x1 - 1.0f, 0.0f, 1.0f, (float) h);
        }
        const auto loopCol = synfx::modColour();
        const bool looped = in.loopEnd > in.loopStart;
        if (looped)                                                   // loop region: tinted band, draggable start / end markers
        {
            const float x0 = sx (in.loopStart), x1 = sx (in.loopEnd);
            g.setColour (loopCol.withAlpha (0.12f));
            g.fillRect (x0, 0.0f, x1 - x0, (float) h);
        }
        const auto waveCol = synfx::accent (0).b;
        for (int c = 0; c < nCh; ++c)
        {
            const float mid = laneH * ((float) c + 0.5f), amp = laneH * 0.45f;
            const auto* d = in.sample.getReadPointer (juce::jmin (c, in.sample.getNumChannels() - 1));
            g.setColour (waveCol);
            if (vn <= w * 0.6) // zoomed in past one sample per pixel: the actual sample curve (with points when very close)
            {
                juce::Path path;
                const int i0 = juce::jmax (0, (int) vs - 1), i1 = juce::jmin (len - 1, (int) (vs + vn) + 1);
                for (int i = i0; i <= i1; ++i)
                {
                    const float x = sx ((double) i + 0.5), y = mid - d[i] * amp;
                    if (i == i0) path.startNewSubPath (x, y); else path.lineTo (x, y);
                }
                g.strokePath (path, juce::PathStrokeType (1.5f));
                if (vn <= w / 6.0)
                    for (int i = i0; i <= i1; ++i)
                        g.fillEllipse (sx ((double) i + 0.5) - 2.5f, mid - d[i] * amp - 2.5f, 5.0f, 5.0f);
            }
            else
            {
                // (only the columns that are being repainted: the play head repaints a thin strip, and a long sample must not be scanned again for that)
                const auto clip = g.getClipBounds();
                for (int x = juce::jmax (0, clip.getX() - 1), xEnd = juce::jmin (w, clip.getRight() + 1); x < xEnd; ++x)
                {
                    const int a = juce::jlimit (0, len, (int) (vs + (double) x / w * vn)), b = juce::jmax (a + 1, (int) (vs + (double) (x + 1) / w * vn));
                    float lo = 0.0f, hi = 0.0f;
                    for (int i = a; i < juce::jmin (b, len); ++i) { lo = juce::jmin (lo, d[i]); hi = juce::jmax (hi, d[i]); }
                    g.drawVerticalLine (x, mid - juce::jmin (1.0f, hi) * amp, mid - juce::jmax (-1.0f, lo) * amp + 1);
                }
            }
        }
        if (nCh > 1)   // the names of the lanes
        {
            g.setFont (uiFont (10.0f, true));
            g.setColour (quiet);
            g.drawText ("L", 8, (int) laneH - 18, 12, 12, juce::Justification::centredLeft, false);
            g.drawText ("R", 8, h - 18, 12, 12, juce::Justification::centredLeft, false);
        }
        if (! in.slices.empty()) // the slices that sound light up (and fade out after the note ends)
            for (int i = 0; i < (int) in.slices.size() && i < 128; ++i)
            {
                const float gl = glow[i];
                if (gl < 0.02f) continue;
                const float x0 = juce::jmax (0.0f, sx ((double) in.slices[(size_t) i])), x1 = juce::jmin ((float) w, sx (i + 1 < (int) in.slices.size() ? (double) in.slices[(size_t) i + 1] : (double) len));
                if (x1 <= x0) continue;
                g.setColour (ink.withAlpha (0.05f + 0.16f * gl));
                g.fillRect (x0, 0.0f, x1 - x0, (float) h);
                g.setColour (waveCol.withAlpha (0.35f + 0.65f * gl));
                g.fillRect (x0, (float) h - 4.0f, x1 - x0, 4.0f);
            }
        if (! in.slices.empty()) // slice markers with the key that plays each slice
        {
            g.setFont (uiFont (10.5f, true));
            for (int i = 0; i < (int) in.slices.size(); ++i)
            {
                const float x = sx ((double) in.slices[(size_t) i]);
                if (x < -40.0f || x > (float) w) continue;
                const bool actS = i == dragSlice || i == hoverSlice;
                g.setColour (actS ? waveCol : ink.withAlpha (0.75f));
                if (actS) g.fillRect (x - 1.0f, 0.0f, 3.0f, (float) h); else g.drawVerticalLine ((int) x, 0.0f, (float) h);
                const auto lbl = noteName (in.rootNote + i);
                g.fillRect (x, 0.0f, 30.0f, 14.0f);
                g.setColour (scr);
                g.drawText (lbl, (int) x + 2, 0, 28, 14, juce::Justification::centredLeft);
            }
        }
        if (looped)
        {
            g.setFont (uiFont (10.5f, true));
            for (int k = 0; k < 2; ++k)
            {
                const float x = sx (k == 0 ? in.loopStart : in.loopEnd);
                const bool act = dragLoop == k || hoverLoop == k;
                g.setColour (act ? loopCol.brighter (0.4f) : loopCol);
                g.fillRect (x - (act ? 1.0f : 0.5f), 0.0f, act ? 2.0f : 1.0f, (float) h);
                // flag: the start points right, the end points left
                const float fx = k == 0 ? x : x - 38.0f;
                tk::sqFill (g, fx, 2.0f, 38.0f, 15.0f, 3.0f);
                g.setColour (loopCol.getPerceivedBrightness() > 0.6f ? juce::Colours::black.withAlpha (0.85f) : juce::Colours::white);
                g.drawText (k == 0 ? "LOOP >" : "< LOOP", (int) fx, 2, 38, 15, juce::Justification::centred);
            }
        }
        Theme envLook = th;   // the envelope: in the ink of the screen, apart from the wave (accent) and the loop
        envLook.accent = ink.withAlpha (0.85f); envLook.accent2 = juce::Colours::white; envLook.card = scr; envLook.text = ink; envLook.patBg = scr;
        if (envOverlay || in.type != Instrument::Sampler) drawEnvelope (g, envLook, in, len / in.sampleRate);   // (0.3.216: the sample page shows the envelope on its own screen instead)

        // Click marker (dashed, in the ink of the screen since 0.3.214: the orange of the pattern was too close to the amber wave of the Dark look): where you clicked last = the point the wheel zooms in on.
        if (const int mk = markerPos (len); mk >= 0)
        {
            const float x = sx ((double) mk);
            if (x >= -1.0f && x <= (float) w + 1.0f)
            {
                const auto col = ink;
                g.setColour (col);
                for (float y = 0.0f; y < (float) h; y += 7.0f) g.fillRect (x - 0.75f, y, 1.5f, 4.0f);
                juce::Path tip;
                tip.addTriangle (x - 5.0f, (float) h, x + 5.0f, (float) h, x, (float) h - 9.0f);
                g.fillPath (tip);
                const juce::String lbl = "zoom here  " + juce::String ((double) mk / in.sampleRate, 3) + " s";
                g.setFont (uiFont (10.5f, true));
                const float lw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), lbl) + 10.0f, lx = x + 7.0f + lw > (float) w ? x - 7.0f - lw : x + 7.0f;
                g.setColour (scr.withAlpha (0.85f));
                tk::sqFill (g, lx, (float) h - 36.0f, lw, 15.0f, 3.0f);
                g.setColour (col);
                g.drawText (lbl, juce::Rectangle<float> (lx, (float) h - 36.0f, lw, 15.0f), juce::Justification::centred);
            }
        }

        // Play heads (solid, bright, with a flag): where the sounding voices of this sample read it now. Off the shown part: an arrow at that edge.
        {
            const auto col = juce::Colours::white;
            const float mid = (float) h * 0.5f;
            for (int i = 0; i < nHeads; ++i)
            {
                const float x = sx (heads[i] + 0.5);
                if (x < 0.0f || x > (float) w)
                {
                    const bool left = x < 0.0f;
                    juce::Path arrow;
                    arrow.addTriangle (left ? 1.0f : (float) w - 1.0f, mid, left ? 11.0f : (float) w - 11.0f, mid - 7.0f, left ? 11.0f : (float) w - 11.0f, mid + 7.0f);
                    g.setColour (col.withAlpha (0.85f));
                    g.fillPath (arrow);
                    continue;
                }
                g.setColour (col.withAlpha (0.16f));
                g.fillRect (x - 3.0f, 0.0f, 6.0f, (float) h);
                g.setColour (col);
                g.fillRect (x - 1.0f, 0.0f, 2.0f, (float) h);
                juce::Path flag;
                flag.addTriangle (x - 6.0f, 0.0f, x + 6.0f, 0.0f, x, 9.0f);
                g.fillPath (flag);
            }
        }
        frame();
        if (onPainted && g.getClipBounds().getWidth() >= w - 1) onPainted();   // (a full repaint: the overview, the ruler and the status line follow)
    }

    // Wheel = zoom around the mouse, Shift+wheel (or a horizontal wheel) = scroll. Samplers only.
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const synscr::BareScope bareNow (roundMask);   // (0.3.242: the places of the pictures as drawn)
        if (lensOn()) { if (! lensWheel (e, w)) juce::Component::mouseWheelMove (e, w); return; }
        if (synthTiles()) { synthWheel (e, w); return; }
        if (instrument < 0 || instrument >= (int) song.instruments.size()) return;
        const auto& in = song.instruments[(size_t) instrument];
        const int len = in.sample.getNumSamples();
        if (in.type != Instrument::Sampler || len < 2) return;
        double vs, vn;
        getView (len, vs, vn);
        const double wd = juce::jmax (1, getWidth());
        if (e.mods.isShiftDown() || w.deltaX != 0.0f)
        {
            const double d = (w.deltaX != 0.0f ? w.deltaX : w.deltaY) * (w.isReversed ? -1.0 : 1.0);
            vs = juce::jlimit (0.0, (double) len - vn, vs - d * vn * 0.6);
        }
        else
        {
            // The zoom stays on the click marker (the dashed line) while that is on screen, otherwise on the point under the mouse.
            // A turn of the wheel keeps the choice for half a second, so zooming out past the marker does not make the view jump.
            const double now = juce::Time::getMillisecondCounterHiRes(), mk = (double) markerPos (len);
            if (now - lastWheelMs > 500.0) wheelOnMarker = mk >= vs && mk <= vs + vn;
            lastWheelMs = now;
            const double frac = wheelOnMarker && mk >= 0.0 ? juce::jlimit (0.0, 1.0, (mk - vs) / vn) : (double) e.position.x / wd;
            const double anchor = wheelOnMarker && mk >= 0.0 ? mk : vs + frac * vn;
            vn = juce::jlimit (juce::jmin (32.0, (double) len), (double) len, vn / std::exp ((double) w.deltaY * 3.0));
            vs = juce::jlimit (0.0, (double) len - vn, anchor - frac * vn);
        }
        viewStart = vs; viewLen = vn >= (double) len ? 0.0 : vn;
        if (viewLen == 0.0) viewStart = 0.0;
        repaint();
        if (onViewChanged) onViewChanged();
    }

    std::function<void()> onEnvEdit; // an envelope handle was dragged
    bool envOverlay = true;          // a sampler: the envelope over the wave, with handles (0.3.216: off on the sample page, which has the Envelope screen)

    // Loop markers: 0 = start, 1 = end, -1 = none (only when the sample has a loop; the nearest one within 7 px)
    int loopHit (float x) const
    {
        if (instrument < 0 || instrument >= (int) song.instruments.size()) return -1;
        const auto& in = song.instruments[(size_t) instrument];
        const int len = in.sample.getNumSamples();
        if (in.type != Instrument::Sampler || len == 0 || in.loopEnd <= in.loopStart) return -1;
        double vs, vn;
        getView (len, vs, vn);
        const float xs = (float) ((in.loopStart - vs) / vn * getWidth()), xe = (float) ((in.loopEnd - vs) / vn * getWidth());
        const float ds = std::abs (x - xs), de = std::abs (x - xe);
        if (juce::jmin (ds, de) > 7.0f) return -1;
        return ds <= de ? 0 : 1;
    }
    std::function<void()> onLoopEditBegin;                 // called once before a marker drag (undo snapshot)

    // Slice markers, edited in place: drag one to move it, double-click the waveform to add one, right-click one to remove it.
    std::function<void()> onSlicesEdited;                  // a slice was moved, added or removed here
    int dragSlice = -1, hoverSlice = -1;
    bool sampleWithAudio() const
    {
        return instrument >= 0 && instrument < (int) song.instruments.size() && song.instruments[(size_t) instrument].type == Instrument::Sampler
            && song.instruments[(size_t) instrument].sample.getNumSamples() > 1;
    }
    int sliceHit (juce::Point<float> pt) const   // the flag (label tab at the top) of a marker under the mouse, or -1; the line itself cannot be grabbed
    {
        if (! sampleWithAudio() || pt.y < 0.0f || pt.y > 14.0f) return -1;
        const auto& in = song.instruments[(size_t) instrument];
        double vs, vn;
        getView (in.sample.getNumSamples(), vs, vn);
        int best = -1; float bx = -1.0e9f;
        for (int i = 0; i < (int) in.slices.size(); ++i)   // later flags are drawn on top: the one that starts last under the mouse wins
        {
            const float x = (float) (((double) in.slices[(size_t) i] - vs) / vn * getWidth());
            if (pt.x >= x - 1.0f && pt.x <= x + 31.0f && x > bx) { bx = x; best = i; }
        }
        return best;
    }
    void selectSlice (int i)   // the whole slice: from its marker to the next one (or the end of the sample)
    {
        if (! sampleWithAudio()) return;
        const auto& in = song.instruments[(size_t) instrument];
        if (i < 0 || i >= (int) in.slices.size()) return;
        selA = in.slices[(size_t) i];
        selB = i + 1 < (int) in.slices.size() ? in.slices[(size_t) i + 1] : in.sample.getNumSamples();
        repaint();
        if (onSelectionChanged) onSelectionChanged();
    }
    bool noMarkers = false;   // (0.3.266: the sound of an audio clip has no slices)
    void addSliceAt (int pos)
    {
        if (! sampleWithAudio()) return;
        if (onLoopEditBegin) onLoopEditBegin();
        {
            const juce::ScopedLock sl (song.lock);
            auto& in = song.instruments[(size_t) instrument];
            pos = juce::jlimit (0, in.sample.getNumSamples() - 1, pos);
            if (in.slices.empty() && pos > 0) in.slices.push_back (0);   // the first marker also makes a slice of what is before it
            if (std::find (in.slices.begin(), in.slices.end(), pos) == in.slices.end() && in.slices.size() < 128)
            {
                in.slices.push_back (pos);
                std::sort (in.slices.begin(), in.slices.end());
            }
        }
        if (onSlicesEdited) onSlicesEdited();
        repaint();
    }
    void removeSlice (int index)
    {
        if (! sampleWithAudio()) return;
        if (onLoopEditBegin) onLoopEditBegin();
        {
            const juce::ScopedLock sl (song.lock);
            auto& in = song.instruments[(size_t) instrument];
            if (index >= 0 && index < (int) in.slices.size()) in.slices.erase (in.slices.begin() + index);
            if (in.slices.size() == 1 && in.slices[0] == 0) in.slices.clear();   // only the start left: no slices
        }
        hoverSlice = -1;
        if (onSlicesEdited) onSlicesEdited();
        repaint();
    }
    int dragLoop = -1, hoverLoop = -1;
    const juce::Colour loopColour { 0xff3ddc84 };

    void mouseMove (const juce::MouseEvent& e) override
    {
        const synscr::BareScope bareNow (roundMask);   // (0.3.242: the places of the pictures as drawn)
        if (lensOn()) { lensMove (e); return; }
        if (synthTiles()) { synthMove (e); return; }
        setTooltip ({});
        const int lh = loopHit (e.position.x);
        if (lh != hoverLoop) { hoverLoop = lh; repaint(); }
        int h = -1;
        if (instrument >= 0 && instrument < (int) song.instruments.size() && song.instruments[(size_t) instrument].type != Instrument::Plugin && song.instruments[(size_t) instrument].type != Instrument::Hardware)
            h = hitHandle (e.position, song.instruments[(size_t) instrument]);
        if (h != hoverPt) { hoverPt = h; repaint(); }
        const int sh = (h < 0 && hoverLoop < 0) ? sliceHit (e.position) : -1;
        if (sh != hoverSlice) { hoverSlice = sh; repaint(); }
        setMouseCursor (h >= 0 ? juce::MouseCursor::PointingHandCursor : (hoverLoop >= 0 || sh >= 0) ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
    }
    void mouseExit (const juce::MouseEvent&) override { hoverPt = -1; hoverLoop = -1; hoverSlice = -1; hoverTile = TileNone; mouthHot = 0; mouthOver = false; vwHot = 0; lens.hot = 0; repaint(); }

    // Additive engine, shape "Drawn": dragging in the picture sets the level of the partial under the mouse (and of the ones passed on the way)
    int adDrawLast = -1; bool adDrawing = false;
    bool adDrawAt (const juce::MouseEvent& e, bool first)
    {
        if (! synthTiles()) return false;
        const auto& in = snd();
        if (in.engine != 3 || (in.adShape != Instrument::kAdDrawn && in.adShapeB != Instrument::kAdDrawn)) return false;
        const auto q = adGeom();
        const float x0 = q.x0, span = q.span, base = q.base, top = q.top;
        if (first && ! synscr::screenOf (tiles().src).contains (e.position)) return false;
        const int n = juce::jlimit (1, (int) Instrument::kAdMax, in.adPartials);
        const double str = 1.0 + (double) in.adStretch * 0.12, maxRatio = std::pow ((double) n, str);
        const float bw = juce::jmax (1.5f, span / (float) n * 0.6f);
        int best = 0; float bd = 1.0e9f;
        for (int k = 0; k < n; ++k)
        {
            const float px = x0 + (float) (std::pow ((double) (k + 1), str) / maxRatio) * (span - bw) + bw * 0.5f;
            if (std::abs (px - e.position.x) < bd) { bd = std::abs (px - e.position.x); best = k; }
        }
        const float lvl = juce::jlimit (0.0f, 1.0f, (base - e.position.y) / top);
        {
            const juce::ScopedLock sl (song.lock);
            const int a = first || adDrawLast < 0 ? best : juce::jmin (adDrawLast, best), b = first || adDrawLast < 0 ? best : juce::jmax (adDrawLast, best);
            layers::edit (song.instruments[(size_t) instrument], layer, [&] (Instrument& i) { for (int k = a; k <= b; ++k) i.adDrawn.v[k] = lvl * lvl; });
        }
        adDrawLast = best;
        repaint();
        return true;
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const synscr::BareScope bareNow (roundMask);   // (0.3.242: the places of the pictures as drawn)
        if (lensOn()) { lensDown (e); return; }
        if (synthTiles()) { synthDown (e); return; }
        if (instrument >= 0 && instrument < (int) song.instruments.size() && song.instruments[(size_t) instrument].type != Instrument::Plugin && song.instruments[(size_t) instrument].type != Instrument::Hardware)
        {
            const auto& in = song.instruments[(size_t) instrument];
            dragPt = hitHandle (e.position, in);
            if (dragPt >= 0)
            {
                const auto env = envOf (in);
                frozenSpan = env.span; dragDown = e.position; dragOrigin = handle (env, dragPt); noteEnvStart (in, env);
                repaint(); return;
            }
        }
        if (adDrawAt (e, true)) { adDrawing = true; return; }
        dragLoop = loopHit (e.position.x);
        if (dragLoop >= 0) { if (onLoopEditBegin) onLoopEditBegin(); repaint(); return; }
        const int sh = sliceHit (e.position);
        if (sh >= 0)
        {
            if (e.mods.isPopupMenu()) { removeSlice (sh); return; }   // right-click a marker: remove it
            dragSlice = sh; if (onLoopEditBegin) onLoopEditBegin(); repaint(); return;
        }
        if (e.mods.isPopupMenu()) return;
        selA = snapPos (posAt (e.x)); selB = selA; setMarker (posAt (e.x)); selDragging = sampleWithAudio(); repaint();
        if (onSelectionChanged) onSelectionChanged();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        const synscr::BareScope bareNow (roundMask);   // (0.3.242: the places of the pictures as drawn)
        if (lensOn()) { if (lens.drag != GrainLens::PtNone) lensDrag (e); return; }
        if (synthTiles() && e.position.getDistanceFrom (dragDown) >= 3.0f) pressMoved = true;
        if (synthTiles() && dragTile != TileNone) { if (onPopOut == nullptr || pressMoved) synthDrag (e); return; }   // (on the page a click opens the screen: only a drag changes the sound)
        if (adDrawing) { adDrawAt (e, false); return; }
        if (dragLoop >= 0)
        {
            const juce::ScopedLock sl (song.lock);
            auto& in = song.instruments[(size_t) instrument];
            const int p = posAt (e.x);
            if (dragLoop == 0) in.loopStart = juce::jlimit (0, in.loopEnd - 2, p); else in.loopEnd = juce::jlimit (in.loopStart + 2, in.sample.getNumSamples(), p);
            repaint(); return;
        }
        if (dragSlice >= 0)   // a slice marker follows the mouse, between its neighbours
        {
            {
                const juce::ScopedLock sl (song.lock);
                auto& in = song.instruments[(size_t) instrument];
                if (dragSlice < (int) in.slices.size())
                {
                    const int lo = dragSlice > 0 ? in.slices[(size_t) dragSlice - 1] + 1 : 0;
                    const int hi = dragSlice + 1 < (int) in.slices.size() ? in.slices[(size_t) dragSlice + 1] - 1 : in.sample.getNumSamples() - 1;
                    in.slices[(size_t) dragSlice] = juce::jlimit (lo, juce::jmax (lo, hi), posAt (e.x));
                }
            }
            if (onSlicesEdited) onSlicesEdited();
            repaint(); return;
        }
        if (e.mods.isPopupMenu()) return;
        if (dragPt < 0 && synthTiles()) return;
        if (dragPt >= 0 && synthTiles()) noteGesture();
        if (dragPt < 0) { selB = snapPos (posAt (e.x)); setMarker (posAt (e.x)); repaint(); if (onSelectionChanged) onSelectionChanged(); return; }   // (the marker follows the end of the drag, where the mouse is)
        if (instrument < 0 || instrument >= (int) song.instruments.size()) return;
        {
            const juce::ScopedLock sl (song.lock);
            auto drag = [&] (Instrument& in)
            {
            const auto env = envOf (in);
            if (dragPt >= 4 || env.synth) dragEnvelope (in, env, (e.position - dragDown) * (e.mods.isShiftDown() ? 0.2f : 1.0f));
            else {
            // Shift = fine adjust: the handle moves at a fifth of the mouse speed from where it was grabbed.
            const auto pos = e.mods.isShiftDown() ? dragOrigin + (e.position - dragDown) * 0.2f : e.position;
            const double t = juce::jmax (0.0, env.t0 + (double) (pos.x - env.x) / juce::jmax (1.0f, env.w) * env.tSpan);
            const double lvl = juce::jlimit (0.0, 1.0, (double) (env.bot - pos.y) / (env.bot - env.top));
            const bool smp = env.sampleSecs > 0.0;
            if (dragPt == 0) in.attack = (float) juce::jlimit (0.0, 2.0, t);
            else if (dragPt == 1)
            {
                in.decay = (float) juce::jlimit (0.001, 2.0, t - in.attack);
                in.sustain = (float) lvl;
            }
            else if (dragPt == 2) // sustain end: vertical = sustain level; for samples horizontal also sets the release start
            {
                in.sustain = (float) lvl;
                if (smp) in.release = (float) juce::jlimit (0.002, juce::jmax (0.002, juce::jmin (4.0, env.sampleSecs - in.attack - in.decay)), env.sampleSecs - t);
            }
            else in.release = (float) juce::jlimit (0.002, 4.0, t - env.noteOff);
            }
            };
            auto& host = song.instruments[(size_t) instrument];
            if (host.type == Instrument::Synth) layers::edit (host, layer, drag); else drag (host);
        }
        if (onEnvEdit) onEnvEdit();
        repaint();
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override // double-click a handle: back to its default
    {
        const synscr::BareScope bareNow (roundMask);   // (0.3.242: the places of the pictures as drawn)
        if (lensOn()) { lensDoubleClick (e); return; }
        if (synthTiles() && synthDoubleClick (e)) return;
        if (instrument < 0 || instrument >= (int) song.instruments.size() || song.instruments[(size_t) instrument].type == Instrument::Plugin || song.instruments[(size_t) instrument].type == Instrument::Hardware) return;
        const int h = hitHandle (e.position, synthTiles() ? snd() : song.instruments[(size_t) instrument]);
        if (h >= 0 && synthTiles()) { gestureNoted = false; noteGesture(); }
        if (h < 0)   // not on an envelope handle: on a slice flag select that slice, elsewhere a new slice marker (samples only)
        {
            if (const int fl = sliceHit (e.position); fl >= 0) { selectSlice (fl); return; }
            if (! e.mods.isPopupMenu() && ! noMarkers && sampleWithAudio() && loopHit (e.position.x) < 0) { addSliceAt (posAt (e.x)); selA = selB = 0; if (onSelectionChanged) onSelectionChanged(); }
            return;
        }
        {
            const juce::ScopedLock sl (song.lock);
            auto back = [h] (Instrument& in)
            {
                const Instrument def;
                if (h == 4) in.envCurveA = 0.0f;   // a slope: straight again
                else if (h == 5) in.envCurveD = 0.0f;
                else if (h == 6) in.envCurveR = 0.0f;
                else if (h == 0) in.attack = def.attack;
                else if (h == 1) { in.decay = def.decay; in.sustain = def.sustain; }
                else if (h == 2) { in.sustain = def.sustain; if (in.type == Instrument::Sampler) in.release = def.release; }
                else in.release = def.release;
            };
            auto& host = song.instruments[(size_t) instrument];
            if (host.type == Instrument::Synth) layers::edit (host, layer, back); else back (host);
        }
        dragPt = -1; frozenSpan = 0.0;
        if (onEnvEdit) onEnvEdit();
        repaint();
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        const synscr::BareScope bareNow (roundMask);   // (0.3.242: the places of the pictures as drawn)
        const int open = synthTiles() && onPopOut != nullptr && ! pressMoved && ! e.mods.isPopupMenu() && e.getNumberOfClicks() < 2 && e.position.getDistanceFrom (dragDown) < 4.0f ? (int) pressTile : 0;
        const bool selDone = selDragging; selDragging = false;
        dragSlice = -1; dragPt = -1; dragLoop = -1; frozenSpan = 0.0; adDrawing = false; adDrawLast = -1; dragTile = TileNone; vwDrag = 0; mouthPart = 0; pressTile = TileNone; gestureNoted = false; lens.release(); repaint();
        if (open != 0) onPopOut (open);
        if (selDone && onSelectionChanged) onSelectionChanged();   // (the selection bar comes up)
    }
    std::function<void()> onSynthEditBegin;   // called once before a gesture on a synth screen changes the sound (an undo step)

    // Click marker and play heads, for the self-test and the dev screenshots (the mouse and the timer do this otherwise).
    void putMarker (int pos) { setMarker (pos); repaint(); }
    int marker() const { return instrument >= 0 && instrument < (int) song.instruments.size() ? markerPos (song.instruments[(size_t) instrument].sample.getNumSamples()) : -1; }
    int headCount() const { return nHeads; }
    double headAt (int i) const { return i >= 0 && i < nHeads ? heads[i] : -1.0; }
    void pollNow() { pollHeads (true); pollGrains (true); pollSynth (true); }
    void pollHeadsNow() { pollHeads (true); }   // (0.3.215: the loop picture shows the play heads while this waveform is hidden)   // (true: also when the component is not on screen)
    // test hooks of the synth screens: their places, where an envelope handle is, and what the engine told them last
    synscr::Tiles testTiles() const { return tiles(); }
    juce::Point<float> testEnvHandle (int i) const { return handle (envOf (snd()), i); }
    const Engine::SynthSnap& testSnap() const { return synSnap; }
    float testScopePeak() const { float p = 0.0f; for (float v : synWave) p = juce::jmax (p, std::abs (v)); return p; }
    float xOfSample (double smp) const     // where a sample position is drawn now
    {
        const int len = instrument >= 0 && instrument < (int) song.instruments.size() ? song.instruments[(size_t) instrument].sample.getNumSamples() : 0;
        if (len < 1) return 0.0f;
        double vs, vn;
        getView (len, vs, vn);
        return (float) ((smp - vs) / vn * (double) getWidth());
    }
    double viewSpan() const   // how many samples are shown
    {
        const int len = instrument >= 0 && instrument < (int) song.instruments.size() ? song.instruments[(size_t) instrument].sample.getNumSamples() : 0;
        double vs = 0.0, vn = (double) len;
        if (len > 0) getView (len, vs, vn);
        return vn;
    }

private:
    struct Env { double a, d, r, sus, noteOff, span, sampleSecs; float top, bot; double t0 = 0.0, tSpan = 0.0; float x = 0.0f, w = 1.0f;   // x, w: where it is drawn
                 bool synth = false; float wa = 0.0f, wd = 0.0f, wh = 0.0f, wr = 0.0f; float scale = 1.0f; };   // a synth: the widths of attack, decay, the held part and the release, and how far they are stretched to fill the picture

    // The envelope shown for a note held for the length of the sample (or a short hold for synths), then released.
    Env envOf (const Instrument& in) const
    {
        Env e;
        e.a = in.attack; e.d = in.decay; e.r = in.release; e.sus = in.sustain;
        e.sampleSecs = in.type == Instrument::Sampler && in.sampleRate > 0.0 ? in.sample.getNumSamples() / in.sampleRate : 0.0;
        if (e.sampleSecs > 0.0) { e.noteOff = juce::jmax (e.a + e.d, e.sampleSecs - e.r); e.span = juce::jmax (e.sampleSecs, e.noteOff + e.r); }
        else { e.noteOff = e.a + e.d + 0.5; e.span = e.noteOff + e.r; }
        if (dragPt >= 0 && frozenSpan > 0.0) e.span = frozenSpan;
        e.span = juce::jmax (e.span, 0.01);
        e.top = 22.0f;
        e.bot = (float) getHeight() - 10.0f;
        e.x = 0.0f; e.w = (float) getWidth();
        if (in.type == Instrument::Synth)   // (a synth: in the screen of the amplifier)
        {
            const auto s = synscr::screenOf (tiles().amp).reduced (8.0f, 7.0f);
            e.x = s.getX(); e.w = s.getWidth(); e.top = s.getY(); e.bot = s.getBottom();
            e.synth = true;
            e.wa = e.w * synscr::envWidthA (in.attack, synscr::kEnvTimeAD, synscr::kEnvShare);
            e.wd = e.w * synscr::envWidth (in.decay, synscr::kEnvTimeAD, synscr::kEnvShare);
            e.wh = e.w * synscr::kEnvHold;
            e.wr = e.w * synscr::envWidth (in.release, synscr::kEnvTimeR, synscr::kEnvRelShare);
            // short envelopes are stretched to use the picture (with room left to make them longer); while a point is held the stretch stays, so the point
            // follows the mouse, and only gives way when the envelope would leave the picture
            const float used = juce::jmax (0.05f, (e.wa + e.wd + e.wh + e.wr) / e.w);
            e.scale = dragPt >= 0 && frozenScale > 0.0f ? juce::jmin (frozenScale, juce::jmax (1.0f, 1.0f / used)) : juce::jlimit (1.0f, 1.9f, 0.82f / used);
            e.wa *= e.scale; e.wd *= e.scale; e.wh *= e.scale; e.wr *= e.scale;
        }
        e.t0 = 0.0; e.tSpan = e.span;
        if (e.sampleSecs > 0.0) // zoomed into the sample: the envelope is drawn over the part that is shown
        {
            double vs, vn;
            const int len = in.sample.getNumSamples();
            getView (len, vs, vn);
            if (vn < (double) len - 0.5) { e.t0 = vs / in.sampleRate; e.tSpan = vn / in.sampleRate; }
        }
        return e;
    }

    float envX (const Env& e, double t) const
    {
        if (! e.synth) return e.x + (float) ((t - e.t0) / e.tSpan) * e.w;
        auto part = [] (double done, double all, float width) { return all > 1.0e-9 ? (float) juce::jlimit (0.0, 1.0, done / all) * width : width; };
        if (t <= e.a) return e.x + (t <= 0.0 && e.a > 0.0 ? 0.0f : part (t, e.a, e.wa));
        if (t <= e.a + e.d) return e.x + e.wa + part (t - e.a, e.d, e.wd);
        if (t <= e.noteOff) return e.x + e.wa + e.wd + part (t - e.a - e.d, e.noteOff - e.a - e.d, e.wh);
        return e.x + e.wa + e.wd + e.wh + part (t - e.noteOff, e.r, e.wr);
    }
    float envY (const Env& e, double lvl) const { return e.bot - (float) lvl * (e.bot - e.top); }

    // Draggable handles: 0 attack peak, 1 decay/sustain corner, 2 end of the sustain (level; for samples also where the release starts),
    // 3 end of the release (synths only); 4, 5, 6: the bend of the attack, decay and release slope (a diamond in its middle)
    // where slope 0 / 1 / 2 (attack, decay, release) is at u = 0..1 of its time
    juce::Point<float> envSlope (const Env& e, const Instrument& in, int segment, float u) const
    {
        float x;
        if (e.synth) x = e.x + (segment == 0 ? e.wa * u : segment == 1 ? e.wa + e.wd * u : e.wa + e.wd + e.wh + e.wr * u);
        else x = envX (e, segment == 0 ? e.a * u : segment == 1 ? e.a + e.d * u : e.noteOff + e.r * u);
        return { x, envY (e, synscr::envLevel (in, segment, u)) };
    }
    bool envBendShown (const Env& e, const Instrument& in, int segment) const   // a slope that is wide and high enough to take hold of
    {
        if (std::abs (envSlope (e, in, segment, 1.0f).x - envSlope (e, in, segment, 0.0f).x) < 22.0f) return false;
        return segment == 0 || (segment == 1 ? in.sustain < 0.98f : in.sustain > 0.02f);
    }
    juce::Point<float> handle (const Env& e, int i) const
    {
        if (i >= 4) return envSlope (e, song.instruments[(size_t) instrument], i - 4, 0.5f);
        if (e.synth)
        {
            if (i == 0) return { e.x + e.wa, envY (e, 1.0) };
            if (i == 1) return { e.x + e.wa + e.wd, envY (e, e.sus) };
            if (i == 2) return { e.x + e.wa + e.wd + e.wh, envY (e, e.sus) };
            return { e.x + e.wa + e.wd + e.wh + e.wr, envY (e, 0.0) };
        }
        if (i == 0) return { envX (e, e.a), envY (e, 1.0) };
        if (i == 1) return { envX (e, e.a + e.d), envY (e, e.sus) };
        if (i == 2) return { envX (e, e.noteOff), envY (e, e.sus) };
        return { envX (e, e.noteOff + e.r), envY (e, 0.0) };
    }

    int hitHandle (juce::Point<float> p, const Instrument& in) const
    {
        if (! envOverlay && in.type == Instrument::Sampler) return -1;
        const auto e = envOf (in);
        int best = -1;
        float bd = 14.0f;
        for (int i = 0; i < (e.sampleSecs > 0.0 ? 3 : 4); ++i)
        {
            const float d = handle (e, i).getDistanceFrom (p);
            if (d < bd) { bd = d; best = i; }
        }
        for (int k = 0; k < 3; ++k)
            if (envBendShown (e, in, k))
            {
                const float d = envSlope (e, in, k, 0.5f).getDistanceFrom (p);
                if (d < juce::jmin (bd, 11.0f)) { bd = d; best = 4 + k; }
            }
        if (best >= 0 || ! e.synth) return best;
        // on a synth the lines themselves can be taken hold of too: a slope bends, the flat part sets the sustain
        const juce::Line<float> held (handle (e, 1), handle (e, 2));
        juce::Point<float> on;
        float nearest = 8.0f;
        if (held.getDistanceFromPoint (p, on) < nearest) { nearest = held.getDistanceFromPoint (p, on); best = 2; }
        for (int k = 0; k < 3; ++k)
        {
            if (! envBendShown (e, in, k)) continue;
            auto from = envSlope (e, in, k, 0.0f);
            for (int i = 1; i <= 24; ++i)
            {
                const auto to = envSlope (e, in, k, (float) i / 24.0f);
                const float d = juce::Line<float> (from, to).getDistanceFromPoint (p, on);
                if (d < nearest) { nearest = d; best = 4 + k; }
                from = to;
            }
        }
        return best;
    }

    void noteEnvStart (const Instrument& in, const Env& e) { envFrom = { in.attack, in.decay, in.sustain, in.release, in.envCurveA, in.envCurveD, in.envCurveR }; frozenScale = e.scale; }
    // a drag by `by` pixels from where it started: a slope bends (up = bulging upward); on a synth a point moves with the mouse
    void dragEnvelope (Instrument& in, const Env& e, juce::Point<float> by)
    {
        const float height = juce::jmax (1.0f, e.bot - e.top);
        if (dragPt >= 4)
        {
            float& c = dragPt == 4 ? in.envCurveA : dragPt == 5 ? in.envCurveD : in.envCurveR;
            c = juce::jlimit (-1.0f, 1.0f, std::round ((envFrom[(size_t) dragPt] - by.y / (height * 0.5f)) * 100.0f) / 100.0f);
            return;
        }
        // the time of a slope whose width has grown by `grown` pixels (untouched while the mouse stays on its column)
        auto longer = [&] (float t, float tMax, float share, float lo, float grown, bool atk = false)
        {
            if (std::abs (grown) < 1.5f) return t;
            const float top = juce::jmax (tMax, t), add = grown / juce::jmax (1.0f, e.w * e.scale);
            const float nt = atk ? synscr::envTimeA (synscr::envWidthA (t, top, share) + add, top, share) : synscr::envTime (synscr::envWidth (t, top, share) + add, top, share);
            return juce::jlimit (lo, top, std::round (nt * 1000.0f) / 1000.0f);
        };
        const float sus = juce::jlimit (0.0f, 1.0f, std::round ((envFrom[2] - by.y / height) * 100.0f) / 100.0f);
        if (dragPt == 0) in.attack = longer (envFrom[0], synscr::kEnvTimeAD, synscr::kEnvShare, 0.0f, by.x, true);
        else if (dragPt == 1) { in.decay = longer (envFrom[1], synscr::kEnvTimeAD, synscr::kEnvShare, 0.001f, by.x); in.sustain = sus; }
        else if (dragPt == 2) in.sustain = sus;
        else in.release = longer (envFrom[3], synscr::kEnvTimeR, synscr::kEnvRelShare, 0.002f, by.x);
    }

    void drawEnvelope (juce::Graphics& g, const Theme& th, const Instrument& in, double) const
    {
        const auto e = envOf (in);
        const float w = (float) getWidth();
        juce::Path line;
        line.startNewSubPath (envSlope (e, in, 0, 0.0f));
        for (int k = 0; k < 3; ++k)
        {
            if (k == 2) line.lineTo (handle (e, 2));
            for (int i = 1; i <= 24; ++i) line.lineTo (envSlope (e, in, k, (float) i / 24.0f));
        }
        juce::Path fill (line);
        fill.closeSubPath();
        g.setColour (th.accent.withAlpha (in.type == Instrument::Sampler ? 0.05f : 0.16f));   // (over a sample: a faint veil, the wave stays readable)
        g.fillPath (fill);
        g.setColour (th.accent);
        g.strokePath (line, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        struct Pt { double t, lvl; const char* name; double val; bool secs; int handleIdx; };
        const bool smp = e.sampleSecs > 0.0;
        const Pt pts[] = { { e.a, 1.0, "A", e.a, true, 0 }, { e.a + e.d, e.sus, "D", e.d, true, 1 },
                           { e.noteOff, e.sus, "S", e.sus, false, 2 }, { e.noteOff + e.r, 0.0, "R", e.r, true, smp ? -1 : 3 } };
        g.setFont (uiFont (11.0f, true));
        const bool synthSound = in.type == Instrument::Synth;
        double prev = 0.0;
        float lastR = -100.0f;   // (0.3.214: the right end of the last value: the next one never covers it)
        for (auto& p : pts)
        {
            const float x = envX (e, p.t), y = envY (e, p.lvl);
            if (x < -12.0f || x > w + 12.0f) { prev = p.t; continue; }  // zoomed: this point is outside the shown part
            const bool isHandle = p.handleIdx >= 0, active = isHandle && (p.handleIdx == dragPt || p.handleIdx == hoverPt);
            g.setColour (th.accent.withAlpha (active ? 0.6f : 0.3f));
            g.drawVerticalLine ((int) x, synthSound ? e.top : e.top - 6.0f, e.bot);
            const float rad = active ? 7.0f : isHandle ? 5.5f : 3.0f;
            g.setColour (active ? th.accent2 : th.accent);
            g.fillEllipse (x - rad, y - rad, rad * 2.0f, rad * 2.0f);
            if (isHandle) { g.setColour (th.card); g.fillEllipse (x - rad * 0.4f, y - rad * 0.4f, rad * 0.8f, rad * 0.8f); }
            if (synthSound) { prev = p.t; continue; }   // (the values of a synth stand in the title of its screen)
            const auto txt = juce::String (p.name) + " " + (p.secs ? juce::String (p.val, 3) + "s" : juce::String (juce::roundToInt (p.val * 100.0)) + "%");
            // (0.3.214: under the flags of the loop and the slices, on a small plate, side by side)
            const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), txt) + 8.0f;
            const float tx = juce::jmax (lastR + 6.0f, juce::jlimit (4.0f, juce::jmax (4.0f, w - tw - 4.0f), (envX (e, prev) + x) * 0.5f - tw * 0.5f));
            lastR = tx + tw;
            g.setColour (th.patBg.withAlpha (0.78f));
            g.fillRoundedRectangle (tx, 21.0f, tw, 15.0f, 3.0f);
            g.setColour (th.text);
            g.drawText (txt, juce::Rectangle<float> (tx, 21.0f, tw, 15.0f), juce::Justification::centred);
            prev = p.t;
        }
        const int held = dragPt >= 0 ? dragPt : hoverPt;
        for (int k = 0; k < 3; ++k)
        {
            if (! envBendShown (e, in, k)) continue;
            const auto at = envSlope (e, in, k, 0.5f);
            const bool active = held == 4 + k;
            if (active)   // the slope that is bent stands out
            {
                juce::Path seg; seg.startNewSubPath (envSlope (e, in, k, 0.0f));
                for (int i = 1; i <= 24; ++i) seg.lineTo (envSlope (e, in, k, (float) i / 24.0f));
                g.setColour (th.accent2.withAlpha (0.75f)); g.strokePath (seg, juce::PathStrokeType (3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            const float rad = active ? 6.5f : 4.5f;
            juce::Path diamond; diamond.addQuadrilateral (at.x, at.y - rad, at.x + rad, at.y, at.x, at.y + rad, at.x - rad, at.y);
            g.setColour (synthSound ? synfx::well() : th.patBg); g.fillPath (diamond);
            g.setColour (active ? th.accent2 : th.accent); g.strokePath (diamond, juce::PathStrokeType (1.5f));
        }
    }

    // Granular engine: the engine is asked for the grains of this instrument 30 times a second; the display moves only while something sounds.
    void timerCallback() override
    {
        if (engine == nullptr) return;
        {   // slice highlight: ask the engine which slices sound, fade the light after the note ends
            const bool want = isShowing() && instrument >= 0 && instrument < (int) song.instruments.size()
                              && song.instruments[(size_t) instrument].type == Instrument::Sampler && ! song.instruments[(size_t) instrument].slices.empty();
            if (want) engine->sliceWatch.store (instrument);
            else if (sliceWatching) engine->sliceWatch.store (-1);
            sliceWatching = want;
            bool changed = false;
            const juce::uint64 bits[2] = { want ? engine->sliceLit[0].load() : 0, want ? engine->sliceLit[1].load() : 0 };
            for (int i = 0; i < 128; ++i)
            {
                const float old = glow[i];
                glow[i] = (bits[i >> 6] >> (i & 63)) & 1 ? 1.0f : (old > 0.02f ? old * 0.82f : 0.0f);
                if (glow[i] != old) changed = true;
            }
            if (changed) repaint();
        }
        pollHeads();
        pollSynth (false);
        pollGrains (false);
    }
    void pollGrains (bool force)
    {
        if (engine == nullptr) return;
        if (paused && ! force) return;
        const bool gran = (force || isShowing()) && synthTiles() && snd().engine == 2;
        if (! gran)
        {
            if (watching >= 0) { if (engine->grainWatch.load() == watching) engine->grainWatch.store (-1); watching = -1; }
            if (snap.grains != 0 || snap.voices != 0) { snap.grains = snap.voices = 0; repaint(); }
            return;
        }
        if (watching != instrument) { watching = instrument; engine->grainWatch.store (instrument); snap.grains = snap.voices = 0; repaint(); return; }
        const bool was = snap.grains != 0 || snap.voices != 0;
        if (! engine->readGrains (snap)) return;
        lensFollow();
        if (was || snap.grains != 0 || snap.voices != 0) repaint();
    }
    Engine::GrainSnap snap;
    int watching = -1;

    //========================================================================== the synth screens (0.3.163, SynthScreens.h)
    enum Tile { TileNone = 0, TileSource, TileFilter, TileAmp, TileMotion, TileOutput };
    synscr::Tiles tiles() const
    {
        if (solo == TileNone) return synscr::tilesFor ((float) getWidth(), (float) getHeight());
        synscr::Tiles t;
        if (mini)
        {
            const auto l = getLocalBounds().toFloat();
            const float trim = l.getHeight() + 27.0f > 76.0f ? 17.0f : 14.0f;
            const auto tile = l.expanded (5.0f).withTop (l.getY() - 5.0f - trim);
            (solo == TileSource ? t.src : solo == TileFilter ? t.flt : solo == TileAmp ? t.amp : solo == TileMotion ? t.mod : t.out) = tile;
            return t;
        }
        (solo == TileSource ? t.src : solo == TileFilter ? t.flt : solo == TileAmp ? t.amp : solo == TileMotion ? t.mod : t.out) = getLocalBounds().toFloat();
        return t;
    }
    bool synthTiles() const { return instrument >= 0 && instrument < (int) song.instruments.size() && song.instruments[(size_t) instrument].type == Instrument::Synth; }
    // the panel (title and picture) under a point
    Tile frameAt (juce::Point<float> p) const
    {
        const auto t = tiles();
        if (t.src.contains (p)) return TileSource;
        if (t.flt.contains (p)) return TileFilter;
        if (t.amp.contains (p)) return TileAmp;
        if (t.mod.contains (p)) return TileMotion;
        if (t.out.contains (p)) return TileOutput;
        return TileNone;
    }
    Tile pressTile = TileNone; bool pressMoved = false;   // a click (not a drag) on a screen of the page opens it larger
    Tile tileAt (juce::Point<float> p) const
    {
        const auto t = tiles();
        if (synscr::screenOf (t.src).contains (p)) return TileSource;
        if (synscr::screenOf (t.flt).contains (p)) return TileFilter;
        if (synscr::screenOf (t.amp).contains (p)) return TileAmp;
        if (synscr::screenOf (t.mod).contains (p)) return TileMotion;
        return TileNone;
    }
    struct AdGeom { float x0, span, base, top; };
    AdGeom adGeom() const
    {
        const auto s = synscr::screenOf (tiles().src);
        return { s.getX() + 8.0f, juce::jmax (1.0f, s.getWidth() - 16.0f), s.getBottom() - 5.0f, juce::jmax (1.0f, s.getHeight() - 12.0f) };
    }
    void noteGesture() { if (! gestureNoted) { gestureNoted = true; if (onSynthEditBegin) onSynthEditBegin(); } }
    // one change made on a screen: part of the running gesture (one undo step), written under the song's lock, and the dials below follow
    template <typename F>
    void synthEdit (F&& change)
    {
        if (! synthTiles()) return;
        noteGesture();
        { const juce::ScopedLock sl (song.lock); layers::edit (song.instruments[(size_t) instrument], layer, change); }
        if (onEnvEdit) onEnvEdit();
        repaint();
    }
    // a drag on the source screen: classic and analog: across = pulse width, up = the mix of oscillator 2; wavetable and granular: across = position
    void sourceDrag (juce::Point<float> p)
    {
        const auto s = synscr::screenOf (tiles().src);
        const float tx = juce::jlimit (0.0f, 1.0f, (p.x - s.getX()) / juce::jmax (1.0f, s.getWidth()));
        const int eng = snd().engine;
        if (eng == 1) synthEdit ([&] (Instrument& i) { i.wtPos = tx; });
        else if (eng == 2) synthEdit ([&] (Instrument& i) { i.grPos = tx; });
        else
        {
            const float dx = (p.x - dragDown.x) / juce::jmax (1.0f, s.getWidth()), dy = (dragDown.y - p.y) / juce::jmax (1.0f, s.getHeight());
            synthEdit ([&] (Instrument& i)
            {
                if (i.wave == Instrument::Square) i.pulseW = juce::jlimit (0.05f, 0.95f, std::round ((sourceFrom.x + dx) * 100.0f) / 100.0f);
                i.mix2 = juce::jlimit (0.0f, 1.0f, std::round ((sourceFrom.y + dy) * 100.0f) / 100.0f);
            });
        }
    }
    void synthDown (const juce::MouseEvent& e)
    {
        gestureNoted = false; dragTile = TileNone; dragPt = -1; pressTile = TileNone; pressMoved = false;
        dragDown = e.position;
        if (e.mods.isPopupMenu()) return;
        const auto& in = snd();
        const Tile t = tileAt (e.position);
        if (onPopOut != nullptr) pressTile = frameAt (e.position);
        if (t == TileAmp || t == TileNone)
        {
            dragPt = hitHandle (e.position, in);
            if (dragPt >= 0) { pressTile = TileNone; frozenScale = 0.0f; const auto env = envOf (in); frozenSpan = env.span; dragOrigin = handle (env, dragPt); noteEnvStart (in, env); repaint(); }
            return;
        }
        if (t == TileSource)
        {
            if (in.engine == 3)
            {
                if (in.adShape == Instrument::kAdDrawn || in.adShapeB == Instrument::kAdDrawn) { pressTile = TileNone; noteGesture(); if (adDrawAt (e, true)) { adDrawing = true; if (onEnvEdit) onEnvEdit(); } }
                return;
            }
            dragTile = t; sourceFrom = { in.pulseW, in.mix2 };
            if (in.engine == 7)
            {
                if (vowelPick == 1)   // the mouth: the part under the mouse, or the switch between vowel A and B
                {
                    mouthOver = true; pressTile = TileNone;
                    const auto mg = mouthGeo();
                    for (int k = 0; k < 2; ++k) if (in.vwMotion != 3 && mg.chip (k).contains (e.position)) { mouthSide = k; dragTile = TileNone; repaint(); return; }
                    mouthHot = mouthPart = mg.hit (e.position);
                    if (mouthPart == 0) dragTile = TileNone;
                    mouthFrom = synscr::MouthVals::of (in, mouthB());
                    repaint();
                    return;
                }
                else { vwDrag = synscr::vowelHandleAt (synscr::screenOf (tiles().src), in, e.position); if (vwDrag == 0) vwDrag = 1; }
                vowelDrag (e.position, e.mods.isShiftDown());
                return;
            }
            if (onPopOut == nullptr && (in.engine == 1 || in.engine == 2)) sourceDrag (e.position);
            return;
        }
        if (t == TileFilter && synscr::filterOff (in)) return;
        if (t == TileMotion && lfoPick > 0) return;   // (0.3.246: the picture of LFO 2 - 5 alone: the drag sets LFO 1, so not here)
        dragTile = t; resoFrom = in.reso;
        if (onPopOut == nullptr) synthDrag (e);
    }
    void synthDrag (const juce::MouseEvent& e)
    {
        const auto tl = tiles();
        if (dragTile == TileSource && snd().engine == 7) vowelDrag (e.position, e.mods.isShiftDown());
        else if (dragTile == TileSource) sourceDrag (e.position);
        else if (dragTile == TileFilter)
        {
            const auto s = synscr::screenOf (tl.flt);
            synthEdit ([&] (Instrument& i) { i.cutoff = (float) juce::roundToInt (synscr::filterCutoffAt (s, e.position.x)); const float up = (dragDown.y - e.position.y) * (e.mods.isShiftDown() ? 0.2f : 1.0f); i.reso = std::round (synscr::filterResoAfter (s, i, resoFrom, up) * 100.0f) / 100.0f; });
        }
        else if (dragTile == TileMotion)
        {
            const auto s = synscr::screenOf (tl.mod);
            synthEdit ([&] (Instrument& i) { i.lfoRate = std::round (synscr::lfoRateAt (s, e.position.x) * 100.0f) / 100.0f; i.lfoDepth = std::round (synscr::lfoDepthAt (s, e.position.y) * 100.0f) / 100.0f; });
        }
    }
    void synthWheel (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
    {
        if (w.deltaY == 0.0f) return;
        const float step = (w.deltaY > 0.0f ? 1.0f : -1.0f) * (e.mods.isShiftDown() ? 0.25f : 1.0f);
        const Tile t = tileAt (e.position);
        const int eng = snd().engine;
        const bool usable = (t == TileSource && eng != 3) || (t == TileFilter && ! synscr::filterOff (snd())) || t == TileMotion;
        if (! usable) return;
        const auto now = juce::Time::getMillisecondCounter();
        gestureNoted = t == wheelTile && now - wheelTime < 800;   // (turns shortly after each other are one undo step)
        wheelTile = t; wheelTime = now;
        if (t == TileSource && mouthShown())   // the mouth: the wheel turns the part under the mouse
            if (const int part = mouthGeo().hit (e.position); part != 0)
            {
                const bool b = mouthB();
                synthEdit ([&] (Instrument& i) { synscr::mouthWheel (i, part, b, step); });
                gestureNoted = false;
                return;
            }
        synthEdit ([&] (Instrument& i)
        {
            auto bump = [step] (float v, float by, float lo, float hi) { return juce::jlimit (lo, hi, std::round ((v + by * step) * 100.0f) / 100.0f); };
            if (t == TileFilter) i.fltEnv = bump (i.fltEnv, 0.04f, -1.0f, 1.0f);
            else if (t == TileMotion) i.pitchEnv = juce::jlimit (-48.0f, 48.0f, std::round ((i.pitchEnv + step) * 2.0f) / 2.0f);
            else if (i.engine == 1) i.wtPos = bump (i.wtPos, 0.04f, 0.0f, 1.0f);
            else if (i.engine == 2) i.grSpray = bump (i.grSpray, 0.04f, 0.0f, 1.0f);
            else if (i.engine == 7) i.vwMorph = bump (i.vwMorph, 0.04f, 0.0f, 1.0f);
            else i.mix2 = bump (i.mix2, 0.04f, 0.0f, 1.0f);
        });
        gestureNoted = false;
    }
    bool synthDoubleClick (const juce::MouseEvent& e)
    {
        const Tile t = tileAt (e.position);
        if (t == TileAmp || t == TileNone) return false;   // (the envelope handles: as before)
        const auto& in = snd();
        if (t == TileSource && in.engine == 3) return true;
        if (t == TileFilter && synscr::filterOff (in)) return true;
        gestureNoted = false;
        const Instrument def;
        if (t == TileSource && mouthShown())   // a part of the mouth back to its default
        {
            const bool b = mouthB(); const int part = mouthGeo().hit (e.position);
            if (part != 0) synthEdit ([&] (Instrument& i) { synscr::mouthPut (i, part, b, synscr::MouthVals::of (def, b)); });
            gestureNoted = false; mouthPart = 0; dragTile = TileNone;
            return true;
        }
        synthEdit ([&] (Instrument& i)
        {
            if (t == TileFilter) { i.cutoff = def.cutoff; i.reso = def.reso; i.fltEnv = def.fltEnv; }
            else if (t == TileMotion) { i.lfoRate = def.lfoRate; i.lfoDepth = def.lfoDepth; }
            else if (i.engine == 1) i.wtPos = def.wtPos;
            else if (i.engine == 2) { i.grPos = def.grPos; i.grSpray = def.grSpray; }
            else if (i.engine == 7) i.vwMorph = def.vwMorph;
            else { i.pulseW = def.pulseW; i.mix2 = def.mix2; }
        });
        gestureNoted = false;
        return true;
    }
    juce::String synthTip (Tile t) const
    {
        const auto& in = snd();
        if (t == TileSource)
            return in.engine == 1 ? "The wavetable: its frames from front to back. The bright wave is the Position (drag across or use the wheel; double-click: default). The white one shows where a sounding note reads."
                 : in.engine == 2 ? "The grain source from start to end. Drag: Position. Wheel: Spray (the range around it). While notes sound every grain is a dot: left to right where it reads, up and down its pan."
                 : in.engine == 3 ? "The partials of the additive sound. With the shape Drawn: drag in the bars to draw the spectrum."
                 : in.engine == 7 && vowelPick == 1 ? synscr::mouthTip (mouthHot)
                 : in.engine == 7 ? "The IPA vowel chart: front to back, close to open; a rounded vowel stands right of its dot. Drag A or B (near a vowel it snaps to it; Shift: free). Wheel: Morph. The bright dot is where the sound stands now."
                 : "The oscillators before the filter (two cycles; thin: each oscillator; faint: the unison voices). Drag up or down: mix of oscillator 2; with a Square wave on oscillator 1, across: pulse width. Wheel: mix. Double-click: default.";
        if (t == TileFilter)
            return synscr::filterOff (in) ? "The filter is off. Choose a type in the FILTER section below."
                 : "The response of the filter. Drag: across = Cutoff, up or down = Resonance. Wheel: how far the filter envelope moves it (the thin curve). Double-click: default. The white curve follows the newest note.";
        if (t == TileAmp) return "The volume of a note. Drag the points: attack, decay and sustain, sustain, release. Drag a slope (or its diamond) up or down to bend it, drag the flat line to set the sustain. Shift: fine. Double-click: back to the default (a slope: straight). While notes sound a dot shows where each of them is.";
        if (t == TileMotion && lfoPick > 0) return "LFO " + juce::String (lfoPick + 1) + ", two cycles. Its settings are in the card; the matrix sets what it moves and how far.";
        if (t == TileMotion && lfoPick == 0) return "LFO 1, two cycles. Drag: across = rate, up = depth. Wheel: pitch envelope amount. Double-click: LFO 1 back to default.";
        if (t == TileMotion) return "LFO 1 (solid) and LFO 2 (dashed), two cycles. Drag: across = rate of LFO 1, up = its depth. Wheel: pitch envelope amount. Double-click: LFO 1 back to default.";
        return {};
    }
    void synthMove (const juce::MouseEvent& e)
    {
        const Tile t = tileAt (e.position), panel = frameAt (e.position);
        const auto& in = snd();
        const int h = t == TileAmp || t == TileNone ? hitHandle (e.position, in) : -1;
        const Tile lit = onPopOut != nullptr && t == TileNone ? panel : t;
        if (mouthShown())
        {
            const int part = t == TileSource ? mouthGeo().hit (e.position) : 0;
            if (part != mouthHot || ! mouthOver) { mouthHot = part; mouthOver = true; repaint(); }
        }
        if (h != hoverPt || lit != hoverTile) { hoverPt = h; hoverTile = lit; repaint(); }
        const auto tp = synscr::screenOf (tiles().out);
        juce::String tipText = t != TileNone ? synthTip (t) : tp.contains (e.position) ? juce::String ("The sound of this instrument as it plays now: its voices and its effects, before the track.") : juce::String();
        if (onPopOut != nullptr && panel != TileNone && h < 0) tipText = (tipText.isEmpty() ? juce::String() : tipText + " ") + "Click: open it larger, with more settings.";
        setTooltip (tipText);
        const bool draw = t == TileSource && in.engine == 3 && (in.adShape == Instrument::kAdDrawn || in.adShapeB == Instrument::kAdDrawn);
        if (in.engine == 7 && vowelPick != 1)
        {
            const int hot = t == TileSource ? synscr::vowelHandleAt (synscr::screenOf (tiles().src), in, e.position) : 0;
            if (hot != vwHot) { vwHot = hot; repaint (tiles().src.getSmallestIntegerContainer()); }
        }
        if (mouthShown())
        {
            bool chip = false;
            for (int k = 0; k < 2; ++k) chip = chip || (in.vwMotion != 3 && mouthGeo().chip (k).contains (e.position));
            using MC = juce::MouseCursor;
            setMouseCursor (chip ? MC::PointingHandCursor : mouthHot == 0 ? MC::NormalCursor : mouthHot == synscr::MpTongue || mouthHot == synscr::MpLips || mouthHot == synscr::MpGlottis ? MC::DraggingHandCursor
                            : mouthHot == synscr::MpThroat ? MC::LeftRightResizeCursor : MC::UpDownResizeCursor);
            return;
        }
        const bool drags = (t == TileSource && in.engine != 3) || (t == TileFilter && ! synscr::filterOff (in)) || (t == TileMotion && lfoPick <= 0);
        setMouseCursor (h >= 4 || h == 2 ? juce::MouseCursor::UpDownResizeCursor : h == 0 || h == 3 ? juce::MouseCursor::LeftRightResizeCursor : h >= 0 || draw ? juce::MouseCursor::PointingHandCursor
                        : onPopOut != nullptr && panel != TileNone ? juce::MouseCursor::PointingHandCursor : drags ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
    }
    void paintSynth (juce::Graphics& g, const Instrument& in)
    {
        if (! synscr::bare()) g.fillAll (synfx::page());
        const auto t = tiles();
        const auto& host = song.instruments[(size_t) instrument];   // (a granular layer cuts its grains from the sample of the instrument)
        const bool pop = onPopOut != nullptr;
        const bool live = synSnap.voices > 0;
        const juce::String liveTag = live ? "LIVE" : "";
        const auto dot = fxui::dot();
        // the source of the sound
        static const char* waves[] = { "sine", "triangle", "saw", "square", "noise" };
        juce::String name = in.engine == 1 ? "WAVETABLE" : in.engine == 2 ? "GRAINS" : in.engine == 3 ? "PARTIALS" : in.engine == 7 ? "VOWEL" : "OSCILLATORS", about;
        const auto src = synscr::screenOf (t.src);
        auto dirty = [&g] (juce::Rectangle<float> r) { return ! r.isEmpty() && g.clipRegionIntersects (r.getSmallestIntegerContainer()); };
        if (in.engine == 1)
            about = (in.wtTable >= SynthTables::kTables && in.wtUser != nullptr ? "user table: " + in.wtUser->name : juce::String (SynthTables::tableName (juce::jlimit (0, SynthTables::kTables - 1, in.wtTable))))
                    + dot + "frame " + juce::String (1 + juce::roundToInt (juce::jlimit (0.0f, 1.0f, in.wtPos) * (SynthTables::kFrames - 1))) + " / " + juce::String ((int) SynthTables::kFrames);
        else if (in.engine == 2)
        {
            const bool own = in.grSource <= 0 && host.sample.getNumSamples() > 64;
            const bool moving = snap.voices > 0 || snap.grains > 0;
            about = (own ? juce::String ("own sample") : juce::String (SynthTables::textureName (juce::jlimit (0, SynthTables::kTextures - 1, in.grSource - 1))))
                    + (in.grSource <= 0 && ! own ? " (no sample loaded: using Pad)" : "")
                    + (moving ? dot + juce::String (snap.grains) + (snap.grains == 1 ? " grain" : " grains") + ", " + juce::String (snap.voices) + (snap.voices == 1 ? " voice" : " voices") : dot + "position " + juce::String (juce::roundToInt (in.grPos * 100.0f)) + " %");
        }
        else if (in.engine == 7) about = synscr::vowelTabLine (in, vowelPick);
        else if (in.engine == 3)
        {
            const int n = juce::jlimit (1, (int) Instrument::kAdMax, in.adPartials);
            about = juce::String (n) + (n == 1 ? " partial" : " partials") + (in.adShape == Instrument::kAdDrawn || in.adShapeB == Instrument::kAdDrawn ? dot + "drag in the bars to draw the spectrum" : juce::String());
        }
        else
            about = juce::String (waves[juce::jlimit (0, 4, (int) in.wave)]) + (in.mix2 > 0.0f ? " + " + juce::String (waves[juce::jlimit (0, 4, (int) in.wave2)]) + " " + juce::String (juce::roundToInt (in.mix2 * 100.0f)) + " %" : juce::String())
                    + (in.uniVoices > 1 ? dot + juce::String (in.uniVoices) + " unison" : juce::String()) + (in.engine == 4 ? dot + "before the filter" : juce::String());
        const bool srcLive = (in.engine == 1 && live && synSnap.wtPos >= 0.0f) || (in.engine == 2 && (snap.voices > 0 || snap.grains > 0)) || (in.engine == 7 && live && synSnap.vw[0] >= 0.0f);   // (the oscillator and partial pictures show the settings, not the notes)
        if (dirty (t.src))
        {
            synscr::frame (g, t.src, name, in.engine == 1 || in.engine == 2 || in.engine == 3 ? synfx::kTone : synfx::kSource, about, srcLive ? "LIVE" : "", srcLive, pop);
            juce::Graphics::ScopedSaveState save (g);
            g.reduceClipRegion (src.reduced (1.0f).getSmallestIntegerContainer());
            if (in.engine == 1) synscr::drawWavetable (g, src, in, synSnap);
            else if (in.engine == 2) paintGrains (g, src, in);
            else if (in.engine == 3) paintPartials (g, in);
            else if (in.engine == 7) paintVowel (g, src, in, srcLive);
            else synscr::drawOscillators (g, src.reduced (6.0f, 3.0f), in);
        }
        // the filter
        if (dirty (t.flt))
        {
            const bool fltLive = live && synSnap.cutoff > 0.0f && ! synscr::filterOff (in);
            synscr::frame (g, t.flt, "FILTER", synfx::kFilter, synscr::filterSummary (in), fltLive ? "LIVE" : "", fltLive, pop);
            juce::Graphics::ScopedSaveState save (g);
            const auto s = synscr::screenOf (t.flt);
            g.reduceClipRegion (s.reduced (1.0f).getSmallestIntegerContainer());
            synscr::drawFilter (g, s, in, synSnap, dragTile == TileFilter || hoverTile == TileFilter);
        }
        // the amplifier envelope, with a dot for every note that sounds
        if (dirty (t.amp))
        {
        synscr::frame (g, t.amp, "AMP ENVELOPE", synfx::kAmp, "A " + synscr::ms (in.attack) + dot + "D " + synscr::ms (in.decay) + dot + "S " + juce::String (juce::roundToInt (in.sustain * 100.0f)) + " %" + dot + "R " + synscr::ms (in.release)
                       + (in.envCurveA != 0.0f || in.envCurveD != 0.0f || in.envCurveR != 0.0f ? dot + "bent" : juce::String()), liveTag, live, pop);
        {
            juce::Graphics::ScopedSaveState save (g);
            g.reduceClipRegion (synscr::screenOf (t.amp).reduced (1.0f).getSmallestIntegerContainer());
            auto th = synfx::skinTheme();
            th.accent = synfx::accent (synfx::kAmp).b; th.accent2 = fxui::ink();
            drawEnvelope (g, th, in, 0.0);
            const auto env = envOf (in);
            if (const int h = dragPt >= 0 ? dragPt : hoverPt; h >= 0)   // what the held point or slope is set to
            {
                auto pct = [] (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; };
                auto bend = [] (float c) { return c == 0.0f ? juce::String ("straight") : juce::String (c > 0.0f ? "+" : "") + juce::String (juce::roundToInt (c * 100.0f)) + " %"; };
                const juce::String what = h == 0 ? "attack " + synscr::ms (in.attack)
                                        : h == 1 ? "decay " + synscr::ms (in.decay) + dot + "sustain " + pct (in.sustain)
                                        : h == 2 ? "sustain " + pct (in.sustain)
                                        : h == 3 ? "release " + synscr::ms (in.release)
                                        : h == 4 ? "attack bend " + bend (in.envCurveA) : h == 5 ? "decay bend " + bend (in.envCurveD) : "release bend " + bend (in.envCurveR);
                synscr::readout (g, synscr::screenOf (t.amp), handle (env, h), what, synfx::kAmp);
            }
            for (int i = synSnap.voices - 1; i >= 0; --i)
            {
                const double age = synSnap.age[i], rel = synSnap.rel[i];
                // held: along attack and decay, then it creeps to where the picture lets go; let go: down the release
                const double at = rel >= 0.0 ? env.noteOff + juce::jmin (rel, env.r) : age < env.a + env.d ? age : env.a + env.d + (env.noteOff - env.a - env.d) * (1.0 - std::exp (-(age - env.a - env.d)));
                const float x = envX (env, at), y = envY (env, juce::jlimit (0.0, 1.0, (double) synSnap.level[i]));
                const float fade = i == 0 ? 1.0f : 0.6f;
                g.setColour (synfx::accent (synfx::kAmp).a.withAlpha (0.30f * fade)); g.fillEllipse (x - 7.0f, y - 7.0f, 14.0f, 14.0f);
                g.setColour (fxui::ink().withAlpha (fade)); g.fillEllipse (x - 3.5f, y - 3.5f, 7.0f, 7.0f);
                if (i == 0) { g.setColour (fxui::ink().withAlpha (0.3f)); g.fillRect (x - 0.5f, env.top, 1.0f, env.bot - env.top); }
            }
        }
        }
        // what moves
        if (dirty (t.mod))
        {
            if (lfoPick >= 0)   // 0.3.246: the chosen LFO alone
            {
                const int k = juce::jlimit (0, 4, lfoPick), fk = juce::jlimit (0, 2, k - 2);
                const float rate = k == 0 ? in.lfoRate : k == 1 ? in.lfo2Rate : in.mlRate[(size_t) fk];
                const float depth = k == 0 ? in.lfoDepth : k == 1 ? in.lfo2Depth : 1.0f;
                const juce::String nm = "LFO " + juce::String (k + 1);
                const juce::String m = k >= 2 ? nm + dot + (in.mlSync[(size_t) fk] > 0 ? juce::String ("synced") : juce::String (rate, 2) + " Hz")
                                     : depth > 0.0f ? nm + dot + juce::String (rate, 2) + " Hz" + dot + juce::String (juce::roundToInt (depth * 100.0f)) + " %" : nm + " off (depth 0)";
                synscr::frame (g, t.mod, "MOTION", synfx::kMotion, m, depth > 0.0f ? (live ? juce::String ("LIVE") : juce::String ("PREVIEW")) : juce::String(), live, pop);
                juce::Graphics::ScopedSaveState save (g);
                const auto s = synscr::screenOf (t.mod);
                g.reduceClipRegion (s.reduced (1.0f).getSmallestIntegerContainer());
                const double secs = juce::Time::getMillisecondCounterHiRes() * 0.001;
                const float ph = k == 0 && live ? synSnap.lfo1 : k == 1 && live ? synSnap.lfo2 : (float) std::fmod (secs * (double) juce::jmax (0.01f, rate), 1.0);
                synscr::drawOneLfo (g, s.reduced (6.0f, 1.0f), in, k, ph, live, k == 0 && (dragTile == TileMotion || hoverTile == TileMotion));
            }
            else
            {
            const bool lfo = in.lfoDepth > 0.0f;
            const juce::String m = lfo ? "LFO 1 > " + synscr::lfoTargetName (in) + dot + juce::String (in.lfoRate, 2) + " Hz" + dot + juce::String (juce::roundToInt (in.lfoDepth * 100.0f)) + " %" : juce::String ("LFO 1 off (depth 0)");
            synscr::frame (g, t.mod, "MOTION", synfx::kMotion, m, lfo || in.lfo2Depth > 0.0f ? (live ? juce::String ("LIVE") : juce::String ("PREVIEW")) : juce::String(), live, pop);
            juce::Graphics::ScopedSaveState save (g);
            const auto s = synscr::screenOf (t.mod);
            g.reduceClipRegion (s.reduced (1.0f).getSmallestIntegerContainer());
            const double secs = juce::Time::getMillisecondCounterHiRes() * 0.001;
            const float p1 = live ? synSnap.lfo1 : (float) std::fmod (secs * (double) in.lfoRate, 1.0), p2 = live ? synSnap.lfo2 : (float) std::fmod (secs * (double) in.lfo2Rate, 1.0);
            synscr::drawMotion (g, s.reduced (6.0f, 1.0f), in, p1, p2, live, dragTile == TileMotion || hoverTile == TileMotion);
            }
        }
        if (dirty (t.out))
        {
            const bool sounding = testScopePeak() >= 1.0e-4f;
            synscr::frame (g, t.out, "OUTPUT", synfx::kAmp, live ? juce::String (synSnap.voices) + (synSnap.voices == 1 ? " voice" : synSnap.voices >= Engine::SynthSnap::kVoices ? " voices or more" : " voices") : juce::String(), sounding ? "LIVE" : "", sounding, pop);
            juce::Graphics::ScopedSaveState save (g);
            const auto s = synscr::screenOf (t.out);
            g.reduceClipRegion (s.reduced (1.0f).getSmallestIntegerContainer());
            synscr::drawScope (g, s.reduced (6.0f, 1.0f), synWave.data(), (int) synWave.size(), sounding, synHeldOk ? synHeld.data() : nullptr);
        }
    }
    // 0.3.247: the vowel engine: the tab of the card chooses the picture (the chart, the throat, the movement); a sounding note shows where its vowel stands
    void paintVowel (juce::Graphics& g, juce::Rectangle<float> src, const Instrument& in, bool srcLive)
    {
        const double secs = juce::Time::getMillisecondCounterHiRes() * 0.001;
        float now[3]; synscr::vowelPlaceAt (in, secs, now);
        const float* liveNow = srcLive ? synSnap.vw : nullptr;
        if (liveNow != nullptr) for (int c = 0; c < 3; ++c) now[c] = liveNow[c];
        if (vowelPick == 1)   // (while the mouse is over it, it stands still at the vowel that is edited)
        {
            const bool b = mouthB();
            if (mouthOver || mouthPart != 0) { const auto v = synscr::MouthVals::of (in, b); now[0] = v.x; now[1] = v.y; now[2] = v.round; }
            juce::Graphics::ScopedSaveState keep (g);
            if (mouthDiscR > 0.0f) { juce::Path c; c.addEllipse (mouthDisc.x - mouthDiscR, mouthDisc.y - mouthDiscR, 2.0f * mouthDiscR, 2.0f * mouthDiscR); g.reduceClipRegion (c); }
            synscr::drawVowelHead (g, src, in, now, mouthPart != 0 ? mouthPart : mouthHot, b);
        }
        else if (vowelPick == 2) synscr::drawVowelMotion (g, src, in, secs, liveNow, vwDrag != 0 ? vwDrag : vwHot);
        else synscr::drawVowelChart (g, src, in, now, vwDrag != 0 ? vwDrag : vwHot, src.getWidth() > 220.0f);
    }
    // a drag in the vowel picture: the chart and the movement move vowel A or B (near a named vowel it snaps to it, with its rounding); the mouth: the part
    // that was under the mouse
    void vowelDrag (juce::Point<float> p, bool fine)
    {
        const auto s = synscr::screenOf (tiles().src);
        if (vowelPick == 1)
        {
            if (mouthPart == 0) return;
            const float k = (fine ? 0.25f : 1.0f) / mouthGeo().side, dx = (p.x - dragDown.x) * k, up = (dragDown.y - p.y) * k;
            const bool b = mouthB();
            synthEdit ([&] (Instrument& i) { synscr::mouthDrag (i, mouthPart, b, mouthFrom, dx, up); });
            return;
        }
        const auto box = synscr::vowelChartBox (s);
        const auto c = synscr::vowelChartAt (box, p);
        int snapTo = -1; float best = 9.0f;
        const auto& nv = vowel::named();
        for (int k = 0; k < (int) nv.size() && ! fine; ++k)
        {
            const float d = p.getDistanceFrom (synscr::vowelChartPt (box, nv[(size_t) k].x, nv[(size_t) k].y));
            if (d < best) { best = d; snapTo = k; }
        }
        const bool b = vwDrag == 2;
        synthEdit ([&] (Instrument& i)
        {
            float& x = b ? i.vwXB : i.vwX; float& y = b ? i.vwYB : i.vwY; float& rd = b ? i.vwRoundB : i.vwRound;
            if (snapTo >= 0)
            {
                // (a rounded and an unrounded vowel share a dot: keep the rounding that is closer)
                const auto& a = nv[(size_t) snapTo];
                int pickK = snapTo;
                for (int k = 0; k < (int) nv.size(); ++k)
                    if (nv[(size_t) k].x == a.x && nv[(size_t) k].y == a.y && std::abs (nv[(size_t) k].round - rd) < std::abs (nv[(size_t) pickK].round - rd)) pickK = k;
                x = nv[(size_t) pickK].x; y = nv[(size_t) pickK].y; rd = nv[(size_t) pickK].round;
            }
            else { x = std::round (c.x * 1000.0f) / 1000.0f; y = std::round (c.y * 1000.0f) / 1000.0f; }
        });
    }
    // granular: the grain source from start to end, the play position and the range the spray covers; while notes sound, every grain
    void paintGrains (juce::Graphics& g, juce::Rectangle<float> area, const Instrument& in)
    {
        const auto th = synfx::skinTheme();
        g.setOrigin (juce::roundToInt (area.getX()), juce::roundToInt (area.getY()));
        const int w = juce::jmax (1, juce::roundToInt (area.getWidth())), h = juce::jmax (1, juce::roundToInt (area.getHeight())), mid = h / 2;
        const auto& tabs = SynthTables::get();
        const auto& host = song.instruments[(size_t) instrument];
        const bool own = in.grSource <= 0 && host.sample.getNumSamples() > 64;
        const auto& tex = tabs.texture (own ? 0 : in.grSource - 1);
        const float* src = own ? host.sample.getReadPointer (0) : tex.data();
        const int n = own ? host.sample.getNumSamples() : (int) tex.size();
        { auto fill = synfx::across (synfx::accent (synfx::kSource), 0.0f, (float) w); fill.multiplyOpacity (0.75f); g.setGradientFill (fill); }
        for (int x = 0; x < w; ++x)
        {
            const int a = (int) ((juce::int64) n * x / w), b = juce::jmax (a + 1, (int) ((juce::int64) n * (x + 1) / w));
            const int stp = juce::jmax (1, (b - a) / 64);
            float lo = 0.0f, hi = 0.0f;
            for (int k = a; k < b && k < n; k += stp) { lo = juce::jmin (lo, src[k]); hi = juce::jmax (hi, src[k]); }
            g.fillRect ((float) x, (float) mid - hi * ((float) h * 0.42f), 1.0f, (hi - lo) * ((float) h * 0.42f) + 1.0f);
        }
        const auto mark = synfx::accent (synfx::kTone).b;
        const float px = juce::jlimit (0.0f, 1.0f, in.grPos) * (float) w, sw = in.grSpray * 0.5f * (float) w;
        const bool moving = snap.voices > 0 || snap.grains > 0;
        auto band = [&] (float cx, float alpha)   // the range the spray covers around a position; it wraps around the ends
        {
            g.setColour (mark.withAlpha (alpha));
            for (int k = -1; k <= 1; ++k) g.fillRect (cx - sw + (float) (k * w), 0.0f, sw * 2.0f, (float) h);
        };
        const auto acc = synfx::accent (0).b;
        if (! moving)
        {
            band (px, 0.18f);
            {   // 0.3.212: a picture of the cloud the settings make, without a note: grains inside the spray band (density x size = how many overlap), spread = how far up and down
                const int cnt = juce::jlimit (4, 48, juce::roundToInt (in.grDensity * in.grSize / 1000.0f * 2.0f + 4.0f));
                const float rr = 2.0f + juce::jlimit (0.0f, 1.0f, in.grSize / 600.0f) * 9.0f;
                juce::uint32 seed = 12345u;
                auto rnd = [&seed] { seed = seed * 1664525u + 1013904223u; return (float) (seed >> 8) / 16777216.0f; };
                for (int i = 0; i < cnt; ++i)
                {
                    const float gx = px + (rnd() - 0.5f) * 2.0f * sw, gy = (float) mid + (rnd() - 0.5f) * 2.0f * in.grSpread * (float) h * 0.34f, a = 0.3f + 0.35f * rnd();
                    g.setColour (synfx::well().withAlpha (0.55f)); g.fillEllipse (gx - rr * 2.4f, gy - rr * 2.4f, rr * 4.8f, rr * 4.8f);   // (a dark halo: the grain stands out from the waveform in the same colour)
                    g.setColour (acc.withAlpha (a * 0.6f)); g.fillEllipse (gx - rr * 1.7f, gy - rr * 1.7f, rr * 3.4f, rr * 3.4f);
                    g.setColour (juce::Colours::white.interpolatedWith (acc, 0.25f).withAlpha (juce::jmin (1.0f, a + 0.45f))); g.fillEllipse (gx - rr * 0.7f, gy - rr * 0.7f, rr * 1.4f, rr * 1.4f);
                }
            }
            g.setColour (mark);
            g.fillRect (px - 1.0f, 0.0f, 2.0f, (float) h);
            synscr::handle (g, { juce::jlimit (6.0f, (float) w - 6.0f, px), 9.0f }, synfx::kTone, hoverTile == TileSource);
            return;
        }
        g.setColour (synfx::well().withAlpha (0.5f)); g.fillRect (0.0f, 0.0f, (float) w, (float) h);   // (0.3.212: the source steps back so the grains stand out)
        // the Position knob stays as a thin dim line; every sounding voice shows where it reads now
        g.setColour (mark.withAlpha (0.35f));
        g.drawVerticalLine ((int) px, 0.0f, (float) h);
        for (int i = 0; i < snap.voices; ++i)
        {
            const float lv = 0.35f + 0.65f * snap.level[i], bx = snap.base[i] * (float) w, cx = snap.centre[i] * (float) w;
            band (cx, 0.16f * lv);
            if (std::abs (cx - bx) > 1.5f)   // modulated: a dashed line where the position is without the LFO, and the swing to where it is
            {
                g.setColour (mark.withAlpha (0.55f * lv));
                for (float y = 0.0f; y < (float) h; y += 8.0f) g.fillRect (bx - 0.5f, y, 1.0f, 4.0f);
                if (std::abs (cx - bx) < (float) w * 0.5f) g.fillRect (juce::jmin (bx, cx), 3.0f, std::abs (cx - bx), 2.0f);
            }
            g.setColour (mark.withAlpha (lv));
            g.fillRect (cx - 1.0f, 0.0f, 2.0f, (float) h);
            juce::Path head;
            head.addTriangle (cx - 6.0f, 0.0f, cx + 6.0f, 0.0f, cx, 9.0f);
            g.fillPath (head);
        }
        // every grain: where it reads (x), its pan (up = left, down = right), its window (size and brightness), its direction (tail)
        for (int i = 0; i < snap.grains; ++i)
        {
            const auto& gv = snap.g[i];
            const float x = gv.phase, tri = 1.0f - std::abs (2.0f * x - 1.0f);
            float win;
            switch (in.grShape)
            {
                case 1: win = tri; break;
                case 2: win = juce::jmin (1.0f, x * 40.0f) * (1.0f - x) * (1.0f - x); break;
                case 3: win = x * x * juce::jmin (1.0f, (1.0f - x) * 40.0f); break;
                case 4: win = juce::jmin (1.0f, tri * 5.0f); break;
                default: win = tri * tri * (3.0f - 2.0f * tri); break;
            }
            win *= 0.3f + 0.7f * gv.level;
            const float gx = gv.pos * (float) w, gy = (float) mid + gv.pan * (float) h * 0.34f, rad = 2.0f + 5.0f * win;
            const auto col = gv.reverse ? th.danger : acc.brighter (0.55f);
            g.setColour (col.withAlpha (0.06f + 0.14f * win));
            g.fillRect (gx - 3.0f - 6.0f * win, 0.0f, 6.0f + 12.0f * win, (float) h);   // (the column the grain lights, wider while it is loud)
            g.setColour (col.withAlpha (0.10f + 0.25f * win));
            g.drawVerticalLine ((int) gx, 0.0f, (float) h);
            g.setColour (col.withAlpha (0.25f + 0.5f * win));
            g.fillRect (gv.reverse ? gx : gx - 14.0f * (0.3f + x), gy - 1.5f, 14.0f * (0.3f + x), 3.0f);   // tail: grows as the grain travels
            g.setColour (col.withAlpha (0.14f + 0.3f * win));
            g.fillEllipse (gx - rad * 2.6f, gy - rad * 2.6f, rad * 5.2f, rad * 5.2f);   // glow
            g.setColour (col.withAlpha (0.55f + 0.45f * win));
            g.fillEllipse (gx - rad * 1.3f, gy - rad * 1.3f, rad * 2.6f, rad * 2.6f);
        }
    }
    // additive: one bar per partial (its level before damping and shimmer), stretched partials stand further apart
    void paintPartials (juce::Graphics& g, const Instrument& in)
    {
        float amp[Instrument::kAdMax];
        const int n = in.additiveSpectrum (amp, in.adBright, in.adPeak);
        float mx = 1.0e-6f;
        for (int k = 0; k < n; ++k) mx = juce::jmax (mx, amp[k]);
        const auto q = adGeom();
        const double maxRatio = std::pow ((double) n, 1.0 + (double) in.adStretch * 0.12);
        const float bw = juce::jmax (1.5f, q.span / (float) n * 0.6f);
        const auto acc = synfx::accent (synfx::kSource);
        for (int k = 0; k < n; ++k)
        {
            const float a = std::sqrt (amp[k] / mx);
            const float px = q.x0 + (float) (std::pow ((double) (k + 1), 1.0 + (double) in.adStretch * 0.12) / maxRatio) * (q.span - bw);
            const float top = q.base - a * q.top;
            g.setColour (acc.at ((px - q.x0) / q.span).withAlpha (0.35f + 0.6f * a));
            g.fillRoundedRectangle (px, top, bw, juce::jmax (1.0f, a * q.top), juce::jmin (2.0f, bw * 0.5f));
            g.setColour (fxui::ink().withAlpha (0.35f + 0.5f * a)); g.fillRect (px, top, bw, 1.5f);
            if (in.adFat > 0.0f)   // the detuned twin, drawn as a thin shadow
            {
                g.setColour (synfx::accent (synfx::kTone).b.withAlpha (0.25f + 0.4f * a));
                g.fillRect (px + bw + 0.5f, top, juce::jmax (1.0f, bw * 0.35f * in.adFat), juce::jmax (1.0f, a * q.top));
            }
        }
    }
    // the engine is asked 30 times a second what the voices of the shown synth do and for its sound; the screens move only while something changes
    void pollSynth (bool force)
    {
        if (engine == nullptr || (paused && ! force)) return;
        const bool want = (force || isShowing()) && synthTiles();
        if (! want)
        {
            if (synthWatching >= 0) { if (engine->synthWatch.load() == synthWatching) engine->synthWatch.store (-1); synthWatching = -1; synSnap = {}; synWave.fill (0.0f); synHeldOk = false; }
            return;
        }
        if (synthWatching != instrument) { synthWatching = instrument; synSnap = {}; synWave.fill (0.0f); synHeldOk = false; engine->synthWatch.store (instrument); repaint(); if (! force) return; }
        engine->synthWatch.store (instrument);
        engine->watchLayer.store (layers::isStack (song.instruments[(size_t) instrument]) ? layers::valid (song.instruments[(size_t) instrument], layer) : -1);
        const bool was = synSnap.voices > 0 || testScopePeak() >= 1.0e-4f;
        Engine::SynthSnap now;
        if (! engine->readSynth (now)) return;
        synSnap = now;
        const unsigned count = engine->synthScopeCount();
        const bool fresh = count != scopeSeen;
        scopeSeen = count;
        if (fresh) engine->copySynthScope (synWave.data(), (int) synWave.size()); else if (synSnap.voices == 0) synWave.fill (0.0f);   // (nothing is rendered: nothing sounds)
        if (fresh && synSnap.voices > 0 && testScopePeak() >= 1.0e-3f) { synHeld = synWave; synHeldOk = true; }   // 0.3.213: the last sound stays on the screen, dimmed, until the next note
        if (was || synSnap.voices > 0 || testScopePeak() >= 1.0e-4f) { repaint(); return; }
        const auto& in = snd();
        if (in.lfoDepth > 0.0f || in.lfo2Depth > 0.0f || lfoPick >= 2) repaint (tiles().mod.getSmallestIntegerContainer());   // the preview of the LFOs runs
        if (in.engine == 7 && in.vwMotion != 0) repaint (tiles().src.getSmallestIntegerContainer());   // the preview of the vowel movement runs
    }
    Engine::SynthSnap synSnap;
    std::array<float, 2048> synWave {};
    std::array<float, 2048> synHeld {};
    bool synHeldOk = false;
    int synthWatching = -1;
    unsigned scopeSeen = 0;
    Tile dragTile = TileNone, hoverTile = TileNone, wheelTile = TileNone;
    juce::uint32 wheelTime = 0;
    bool gestureNoted = false;
    juce::Point<float> sourceFrom;
    float resoFrom = 0.0f;
    float glow[128] {};
    bool sliceWatching = false;

    int dragPt = -1, hoverPt = -1;
    double frozenSpan = 0.0;
    juce::Point<float> dragDown, dragOrigin;
    float frozenScale = 0.0f;
    std::array<float, 7> envFrom {};   // attack, decay, sustain, release and the three bends as they were when a point or slope was taken hold of

    // The part of the sample shown: [start, start + count) in samples. Forgotten when another instrument is selected or the sample changes.
    void getView (int len, double& start, double& count) const
    {
        if (viewInst != instrument || viewLenOf != len) { viewInst = instrument; viewLenOf = len; viewStart = 0.0; viewLen = 0.0; }
        count = viewLen > 0.0 ? juce::jmin ((double) len, viewLen) : (double) len;
        start = juce::jlimit (0.0, (double) len - count, viewStart);
    }
    int posAt (int x) const
    {
        if (instrument >= (int) song.instruments.size()) return 0;
        const int len = song.instruments[(size_t) instrument].sample.getNumSamples();
        double vs, vn;
        getView (len, vs, vn);
        return juce::jlimit (0, len, (int) std::lround (vs + (double) juce::jlimit (0, getWidth(), x) / juce::jmax (1, getWidth()) * vn));
    }
    mutable double viewStart = 0.0, viewLen = 0.0;
    mutable int viewInst = -1, viewLenOf = -1;

    // The click marker: where you clicked (or where a selection drag ended) = the point the wheel zooms in on. It belongs to the sample it was set in
    // (another instrument or a sample of another length forgets it) and only exists for a sampler that holds audio.
    int clickPos = -1, clickInst = -1, clickLen = -1;
    void setMarker (int pos)
    {
        if (! sampleWithAudio()) { clickPos = -1; return; }
        clickPos = pos; clickInst = instrument; clickLen = song.instruments[(size_t) instrument].sample.getNumSamples();
    }
    int markerPos (int len) const { return clickPos >= 0 && clickInst == instrument && clickLen == len ? juce::jmin (clickPos, len) : -1; }
    double lastWheelMs = 0.0;
    bool wheelOnMarker = false;

    // Play heads: the read positions (frames of the sample) of the voices that sound this sampler, from the engine; headPx = where each was last painted.
    double heads[Engine::kHeads] {};
    float headPx[Engine::kHeads] {};
    int nHeads = 0;
    bool headWatching = false, fastTimer = false;

    // Called by the timer: asks the engine for the voices of the shown sampler and repaints just the strips around the heads that moved.
    void pollHeads (bool force = false)
    {
        if (engine == nullptr) return;
        const bool want = (force || isShowing()) && sampleWithAudio();
        if (want) engine->headWatch.store (instrument);
        else if (headWatching) engine->headWatch.store (-1);
        headWatching = want;
        double hp[Engine::kHeads];
        const int n = want ? engine->readHeads (hp) : 0;
        if ((n > 0) != fastTimer) { fastTimer = n > 0; startTimerHz (fastTimer ? 60 : 30); }   // (smooth while something plays, idle otherwise)
        if (n == 0 && nHeads == 0) return;
        const int len = want ? song.instruments[(size_t) instrument].sample.getNumSamples() : 0;
        double vs = 0.0, vn = 1.0;
        if (len > 0) getView (len, vs, vn);
        const float w = (float) getWidth();
        float px[Engine::kHeads];
        bool changed = n != nHeads;
        for (int i = 0; i < n; ++i)
        {
            px[i] = (float) ((hp[i] + 0.5 - vs) / vn * (double) w);
            if (i >= nHeads || std::abs (px[i] - headPx[i]) >= 0.5f) changed = true;
        }
        if (! changed) return;
        auto strip = [this, w] (float x) { const int c = (int) juce::jlimit (0.0f, w, x); repaint (c - 12, 0, 25, getHeight()); };   // (the flag is 12 px wide, the edge arrow 11)
        for (int i = 0; i < nHeads; ++i) strip (headPx[i]);
        for (int i = 0; i < n; ++i) { strip (px[i]); heads[i] = hp[i]; headPx[i] = px[i]; }
        nHeads = n;
    }

    Song& song;
    int selA = -1, selB = -1;
};

//==============================================================================
// All the knobs of the synth voice: two oscillators, sub/noise, unison, filter, LFO, pitch envelope, amp envelope.
// Knobs and boxes of the synth page. (Until 0.3.122 Ctrl + wheel was a zoom of the page; the page now scales itself to the window, like the analog page.)
class ZoomSlider : public juce::Slider
{
public:
    using juce::Slider::Slider;
    std::function<void()> onContext;   // right-click: the menu of the dial (automate, reset ...) (0.3.205)
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() && onContext) { onContext(); return; }
        juce::Slider::mouseDown (e);
    }
};
class ZoomCombo : public juce::ComboBox
{
};

// The amount bar of a row of the modulation matrix (0.3.125): a thin bar with the zero in the middle, filled towards the value, the number in a box at its right.
struct BarLook : public juce::LookAndFeel_V4
{
    juce::Font getLabelFont (juce::Label& l) override { return uiFont (juce::jmax (9.0f, (float) l.getHeight() * 0.72f)); }   // (0.3.213: was 0.6 of the box, 7 px at the least)
    int getSliderThumbRadius (juce::Slider&) override { return 0; }
    void drawLabel (juce::Graphics& g, juce::Label& l) override   // (0.3.213: the number in the ink of the page)
    {
        if (l.isBeingEdited()) { juce::LookAndFeel_V4::drawLabel (g, l); return; }
        g.setColour (synfx::ink()); g.setFont (getLabelFont (l));
        g.drawFittedText (l.getText(), l.getLocalBounds(), juce::Justification::centredRight, 1, 0.8f);
    }
    // 0.3.213 (Lumen): a flat track in the well of the page, the amount from the zero in the colour of modulation, a fine line at the zero
    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float, float, float, juce::Slider::SliderStyle, juce::Slider& s) override
    {
        const bool grey = ! s.isEnabled() || (bool) s.getProperties()["idle"];   // (idle: the row has no source or no destination yet)
        const bool hot = s.isMouseOverOrDragging();
        const auto& pl = synfx::pal();
        const auto r = juce::Rectangle<float> ((float) x, (float) y + (float) h * 0.25f, (float) w, (float) h * 0.5f);
        g.setColour (pl.light ? pl.plate : pl.well); g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        const double lo = s.getMinimum(), hi = s.getMaximum();
        const float zx = r.getX() + r.getWidth() * (float) ((0.0 - lo) / (hi - lo)), vx = r.getX() + r.getWidth() * (float) s.valueToProportionOfLength (s.getValue());
        if (std::abs (vx - zx) > 0.5f)
        {
            g.setColour (synfx::modColour().withAlpha (grey ? 0.35f : 1.0f));
            g.fillRoundedRectangle (juce::Rectangle<float> (juce::jmin (zx, vx), r.getY() + 1.0f, std::abs (vx - zx), r.getHeight() - 2.0f), (r.getHeight() - 2.0f) * 0.5f);
        }
        g.setColour (hot ? pl.outline : pl.edge); g.drawRoundedRectangle (r.reduced (0.5f), r.getHeight() * 0.5f, 1.0f);
        g.setColour (synfx::muted().withAlpha (0.8f)); g.fillRect (zx - 0.5f, r.getY() - 2.0f, 1.0f, r.getHeight() + 4.0f);
    }
};

// A setting of a card as a row (0.3.210, Lumen): the name at the left, a thin track with a round thumb, the number at the right (click it to type). A bar in the colour of
// modulation above the track shows how far a modulator moves the setting ("modLo" / "modHi": proportions of the track).
// 0.3.213: the name of a setting as a row shows it: a name in capitals (the analog engine) in the same case as the other engines ("ENV KEY" -> "Env key"), short words such as FM and LFO stay
inline juce::String rowName (const juce::String& name)
{
    const auto n = vaui::niceName (name);
    if (n.isEmpty() || n.containsAnyOf ("abcdefghijklmnopqrstuvwxyz")) return n;
    auto words = juce::StringArray::fromTokens (n.toLowerCase(), " ", "");
    static const juce::StringArray keep { "fm", "lfo", "am", "rm", "mpe", "pw", "bp", "hp", "lp", "st" };
    for (auto& w : words) if (keep.contains (w.trimCharactersAtEnd (".0123456789"))) w = w.toUpperCase();
    auto t = words.joinIntoString (" ");
    return vaui::niceName (t.substring (0, 1).toUpperCase() + t.substring (1));
}

struct RowLook : public juce::LookAndFeel_V4
{
    static constexpr float kH = 36.0f, kLab = 130.0f, kVal = 68.0f, kPadT = 8.0f;
    static float scOf (const juce::Component& c) { return juce::jmax (0.3f, (float) (double) c.getProperties().getWithDefault ("rz", (double) c.getHeight() / (double) kH)); }
    static float labOf (const juce::Component& c) { return (float) (double) c.getProperties().getWithDefault ("rlab", (double) kLab); }   // (0.3.257: the rows that stand beside each other have a shorter name and number)
    static float valOf (const juce::Component& c) { return (float) (double) c.getProperties().getWithDefault ("rval", (double) kVal); }
    void drawLabel (juce::Graphics& g, juce::Label& l) override
    {
        if (l.isBeingEdited()) { juce::LookAndFeel_V4::drawLabel (g, l); return; }
        const auto* sl = dynamic_cast<juce::Slider*> (l.getParentComponent());
        g.setColour (sl != nullptr && sl->isMouseButtonDown() ? synfx::accent (0).b : synfx::ink()); g.setFont (getLabelFont (l));
        if (synfx::skinKind() == 4) { g.drawFittedText (l.getText(), l.getLocalBounds().withTrimmedLeft (juce::roundToInt ((float) l.getWidth() * 0.14f)), juce::Justification::centred, 1, 0.8f); return; }   // (Console 5: in the middle of its box)
        g.drawFittedText (l.getText(), l.getLocalBounds(), l.getJustificationType(), 1, 0.8f);
    }
    juce::Slider::SliderLayout getSliderLayout (juce::Slider& s) override
    {
        const float sc = scOf (s), W = (float) s.getWidth(), H = (float) s.getHeight();
        juce::Slider::SliderLayout l;
        l.sliderBounds = juce::Rectangle<float> ((labOf (s) + kPadT) * sc, 0.0f, juce::jmax (10.0f, W - (labOf (s) + valOf (s) + 2.0f * kPadT) * sc), H).toNearestInt();
        l.textBoxBounds = juce::Rectangle<float> (W - valOf (s) * sc, H * 0.5f - 11.0f * sc, valOf (s) * sc, 22.0f * sc).toNearestInt();
        return l;
    }
    juce::Label* createSliderTextBox (juce::Slider& s) override
    {
        auto* l = juce::LookAndFeel_V4::createSliderTextBox (s);
        l->setJustificationType (juce::Justification::centredRight);
        return l;
    }
    juce::Font getLabelFont (juce::Label& l) override { const auto* p = l.getParentComponent(); return uiFont (juce::jmax (9.0f, 16.5f * (p != nullptr ? scOf (*p) : 1.0f)), true); }
    int getSliderThumbRadius (juce::Slider&) override { return 0; }
    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float, float, float, juce::Slider::SliderStyle, juce::Slider& s) override
    {
        const float sc = scOf (s);
        const bool grey = ! s.isEnabled();
        if (grey) g.beginTransparencyLayer (0.35f);
        struct EndLayer { juce::Graphics& g; bool on; ~EndLayer() { if (on) g.endTransparencyLayer(); } } endLayer { g, grey };
        const auto acc = synfx::accent ((int) s.getProperties().getWithDefault ("hue", 0)).b;
        const bool hot = s.isMouseOverOrDragging();
        const auto modTxt = s.getProperties().getWithDefault ("modTxt", juce::String()).toString();
        const float up = modTxt.isNotEmpty() ? 6.0f * sc : 0.0f;
        g.setColour (hot ? synfx::ink() : synfx::muted());
        g.setFont (uiFont (juce::jmax (9.0f, 16.0f * sc), false));
        g.drawFittedText (rowName (s.getName()), juce::Rectangle<float> (2.0f * sc, -up, (labOf (s) - 6.0f) * sc, (float) s.getHeight()).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
        if (modTxt.isNotEmpty())
        {
            g.setColour (synfx::modColour()); g.setFont (uiFont (juce::jmax (8.5f, 11.5f * sc), true));
            g.drawFittedText (modTxt, juce::Rectangle<float> (2.0f * sc, (float) s.getHeight() * 0.5f + 4.0f * sc, (labOf (s) - 6.0f) * sc, 12.0f * sc).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
        }
        const float cy = (float) y + (float) h * 0.5f, tw = 4.0f * sc, fx = (float) x, fw = (float) w;
        const bool drag = s.isMouseButtonDown();
        if (hot) { g.setColour (synfx::edge().withAlpha (0.55f)); g.fillRoundedRectangle (-2.0f * sc, 1.0f * sc, (float) s.getWidth() + 4.0f * sc, (float) s.getHeight() - 2.0f * sc, 6.0f * sc); }   // (a soft band behind the row under the mouse)
        if (synfx::skinKind() == 4)   // 0.3.242 Console 5: the number sits in a small recessed field
        {
            const auto vb = juce::Rectangle<float> ((float) s.getWidth() - (kVal - 10.0f) * sc, (float) s.getHeight() * 0.5f - 12.0f * sc, (kVal - 10.0f) * sc, 24.0f * sc);
            g.setColour (juce::Colour (0xfffaf9f5)); g.fillRoundedRectangle (vb, 4.0f * sc);
            g.setColour (s.isMouseButtonDown() ? acc : juce::Colour (0xffa6a7a1)); g.drawRoundedRectangle (vb.reduced (0.5f), 4.0f * sc, 1.0f);
            g.setColour (juce::Colours::black.withAlpha (0.06f)); g.fillRect (vb.getX() + 2.0f, vb.getY() + 1.0f, vb.getWidth() - 4.0f, 1.5f);
        }
        g.setColour (hot ? synfx::pal().outline : synfx::edge()); g.fillRoundedRectangle (fx, cy - tw * 0.5f, fw, tw, tw * 0.5f);
        const double lo = s.getMinimum(), hi = s.getMaximum();
        const bool bipolar = lo < 0.0 && hi > 0.0;
        const float pv = (float) s.valueToProportionOfLength (s.getValue()), p0 = bipolar ? (float) s.valueToProportionOfLength (0.0) : 0.0f;
        const float a = fx + fw * juce::jmin (pv, p0), b = fx + fw * juce::jmax (pv, p0);
        if (b - a > 0.5f) { g.setColour (acc); g.fillRoundedRectangle (a, cy - tw * 0.5f, b - a, tw, tw * 0.5f); }
        const float ml = (float) (double) s.getProperties().getWithDefault ("modLo", 0.0), mh = (float) (double) s.getProperties().getWithDefault ("modHi", 0.0);
        if (mh - ml > 0.002f)
        {
            g.setColour (synfx::modColour());
            g.fillRoundedRectangle (fx + fw * ml, cy - 9.5f * sc, juce::jmax (2.0f, fw * (mh - ml)), 2.6f * sc, 1.3f * sc);
        }
        const float tx = fx + fw * pv, tr = (drag ? 9.0f : hot ? 8.2f : 7.0f) * sc;
        if (hot) { g.setColour (acc.withAlpha (drag ? 0.32f : 0.18f)); g.fillEllipse (tx - tr - 4.0f * sc, cy - tr - 4.0f * sc, (tr + 4.0f * sc) * 2.0f, (tr + 4.0f * sc) * 2.0f); }
        g.setColour (synfx::page()); g.fillEllipse (tx - tr, cy - tr, tr * 2.0f, tr * 2.0f);
        g.setColour (hot ? acc.brighter (0.25f) : acc); g.drawEllipse (tx - tr + 1.5f * sc, cy - tr + 1.5f * sc, (tr - 1.5f * sc) * 2.0f, (tr - 1.5f * sc) * 2.0f, 3.0f * sc);
    }
};

// A macro of the bottom strip (0.3.211): its name at the left (in the colour of modulation when a row of the matrix uses it, the number instead of the name while the mouse is on it),
// a thin track filled in the accent and a round thumb that grows under the mouse. ("used": the matrix uses this macro)
struct MacroLook : public juce::LookAndFeel_V4
{
    static constexpr float kLab = 30.0f, kPadT = 8.0f;
    juce::Slider::SliderLayout getSliderLayout (juce::Slider& s) override
    {
        juce::Slider::SliderLayout l;
        if (s.isRotary()) { l.sliderBounds = s.getLocalBounds(); return l; }
        if (synfx::skinKind() == 5) { l.sliderBounds = juce::Rectangle<int> (54, 0, juce::jmax (10, s.getWidth() - 54 - 58), s.getHeight()); return l; }   // (Orbit Desk: a chip with the name, the track, the number)
        l.sliderBounds = juce::Rectangle<int> ((int) (kLab + kPadT), 0, juce::jmax (10, s.getWidth() - (int) (kLab + 2.0f * kPadT)), s.getHeight());
        return l;
    }
    int getSliderThumbRadius (juce::Slider&) override { return 0; }
    // 0.3.242 Console 5: a small metal knob with its name under it
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const auto acc = synfx::accent (0).b;
        const bool used = (bool) s.getProperties()["used"], hot = s.isMouseOverOrDragging();
        const float d = juce::jmin ((float) w - 8.0f, (float) h - 20.0f), cx = (float) x + (float) w * 0.5f, cy = (float) y + 4.0f + d * 0.5f;
        const float ringR = d * 0.5f - 1.0f, capR = ringR - 5.0f, aVal = a0 + pos * (a1 - a0);
        juce::Path tr; tr.addCentredArc (cx, cy, ringR - 1.5f, ringR - 1.5f, 0.0f, a0, a1, true);
        g.setColour (juce::Colour (0xffc6c6bf)); g.strokePath (tr, juce::PathStrokeType (3.0f));
        if (pos > 0.002f) { juce::Path v; v.addCentredArc (cx, cy, ringR - 1.5f, ringR - 1.5f, 0.0f, a0, aVal, true); g.setColour (acc); g.strokePath (v, juce::PathStrokeType (3.0f)); }
        const auto cap = juce::Rectangle<float> (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.28f)); g.fillEllipse (cap.translated (0.0f, 1.5f));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfffbfbf8), cap.getX(), cap.getY(), juce::Colour (0xff8f928c), cap.getRight(), cap.getBottom(), false));
        g.fillEllipse (cap);
        g.setColour (juce::Colours::white.withAlpha (hot ? 0.6f : 0.4f)); g.fillEllipse (cap.reduced (capR * 0.35f).translated (-capR * 0.15f, -capR * 0.2f));
        g.setColour (juce::Colour (0xff6e716b)); g.drawEllipse (cap, 1.0f);
        g.setColour (juce::Colour (0xff25282c)); g.drawLine (cx + std::sin (aVal) * capR * 0.2f, cy - std::cos (aVal) * capR * 0.2f, cx + std::sin (aVal) * capR * 0.85f, cy - std::cos (aVal) * capR * 0.85f, 2.2f);
        g.setColour (hot ? acc : used ? synfx::modColour() : synfx::ink()); g.setFont (uiFont (12.5f, true));
        g.drawText (hot ? juce::String (s.getValue(), 2) : s.getName(), juce::Rectangle<float> ((float) x - 6.0f, cy + d * 0.5f + 1.0f, (float) w + 12.0f, 16.0f), juce::Justification::centred, false);
    }
    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float, float, float, juce::Slider::SliderStyle, juce::Slider& s) override
    {
        const bool hot = s.isMouseOverOrDragging(), drag = s.isMouseButtonDown(), used = (bool) s.getProperties()["used"];
        const auto acc = synfx::accent (0).b, mod = synfx::modColour();
        const float cy = (float) y + (float) h * 0.5f, p = (float) s.valueToProportionOfLength (s.getValue()), tx = (float) x + (float) w * p;
        if (synfx::skinKind() == 5)   // 0.3.242 Orbit Desk: a soft pill: the name in a chip, a thin track, the number at the right
        {
            const auto r = s.getLocalBounds().toFloat().reduced (0.5f);
            g.setColour (juce::Colours::black.withAlpha (0.04f)); g.fillRoundedRectangle (r.translated (0.0f, 2.0f), r.getHeight() * 0.5f);
            g.setColour (synfx::body()); g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
            g.setColour (juce::Colours::white); g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);
            const auto chip = juce::Rectangle<float> (10.0f, cy - 11.0f, 36.0f, 22.0f);
            g.setColour ((used ? mod : synfx::muted()).withAlpha (0.12f)); g.fillRoundedRectangle (chip, 6.0f);
            g.setColour (used ? mod : synfx::ink()); g.setFont (uiFont (13.0f, true)); g.drawText (s.getName(), chip, juce::Justification::centred, false);
            g.setColour (synfx::edge()); g.fillRoundedRectangle ((float) x, cy - 2.0f, (float) w, 4.0f, 2.0f);
            if (p > 0.001f) { g.setColour (acc); g.fillRoundedRectangle ((float) x, cy - 2.0f, (float) w * p, 4.0f, 2.0f); }
            const float tr = drag ? 8.0f : 7.0f;
            g.setColour (juce::Colours::white); g.fillEllipse (tx - tr, cy - tr, tr * 2.0f, tr * 2.0f);
            g.setColour (acc); g.drawEllipse (tx - tr + 1.25f, cy - tr + 1.25f, (tr - 1.25f) * 2.0f, (tr - 1.25f) * 2.0f, 2.5f);
            g.setColour (synfx::ink()); g.setFont (uiFont (14.0f, true));
            g.drawText (juce::String (s.getValue(), 2), juce::Rectangle<float> (r.getRight() - 56.0f, 0.0f, 46.0f, (float) s.getHeight()), juce::Justification::centredRight, false);
            return;
        }
        // the name, or the number while the mouse is here
        g.setFont (uiFont (11.5f, true));
        g.setColour (drag || hot ? acc : used ? mod : synfx::muted());
        g.drawText (hot || drag ? juce::String (s.getValue(), 2) : s.getName(), juce::Rectangle<int> (0, 0, (int) kLab, s.getHeight()), juce::Justification::centredLeft, false);
        if (used && ! hot && ! drag) { g.setColour (mod); g.fillEllipse (kLab - 8.0f, cy - 2.0f, 4.0f, 4.0f); }
        g.setColour (hot ? synfx::pal().outline : synfx::edge()); g.fillRoundedRectangle ((float) x, cy - 2.0f, (float) w, 4.0f, 2.0f);
        if (p > 0.001f) { g.setColour (acc.withAlpha (drag ? 1.0f : 0.9f)); g.fillRoundedRectangle ((float) x, cy - 2.0f, (float) w * p, 4.0f, 2.0f); }
        const float tr = drag ? 8.5f : hot ? 8.0f : 6.5f;
        if (hot || drag) { g.setColour (acc.withAlpha (drag ? 0.30f : 0.18f)); g.fillEllipse (tx - tr - 4.0f, cy - tr - 4.0f, (tr + 4.0f) * 2.0f, (tr + 4.0f) * 2.0f); }
        g.setColour (synfx::page()); g.fillEllipse (tx - tr, cy - tr, tr * 2.0f, tr * 2.0f);
        g.setColour (acc); g.drawEllipse (tx - tr + 1.25f, cy - tr + 1.25f, (tr - 1.25f) * 2.0f, (tr - 1.25f) * 2.0f, 2.5f);
    }
};

// The picture of a free LFO (LFO 3 - 5): the curve of its shape, which you can draw with the mouse. A click on a shape that is not "Drawn" turns it into a drawn curve
// that starts as the picture you see, so any shape is a starting point. The first point is the start of the cycle, the last the end.
class CurveView : public juce::Component, public juce::TooltipClient
{
public:
    std::function<int()> shapeOf;                 // modsys::LfoShape of the LFO
    std::function<void (float*)> readCurve;       // fills modsys::kCurve points with the drawn curve
    std::function<void()> beginDrag;              // the state before a drag (one undo step per drag)
    std::function<void (int, float)> setPoint;    // point i of the drawn curve gets the value v
    std::function<void()> bake;                   // choose "Drawn", starting from the curve that is shown
    std::function<void()> endDrag;
    juce::String getTooltip() override { return "The shape of this LFO. Click or drag here to draw your own curve (the shape becomes Drawn, starting from the curve you see). Left = start of the cycle, right = end; the line in the middle is zero."; }
    void paint (juce::Graphics& g) override
    {
        const auto arc = synfx::accent (synfx::kMotion).b;
        const auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (synfx::well()); g.fillRoundedRectangle (r, 6.0f);
        g.setColour (synfx::scrLine()); g.drawRoundedRectangle (r, 6.0f, 1.0f);
        const int shape = shapeOf ? shapeOf() : 0;
        std::array<float, modsys::kCurve> c {}; if (readCurve) readCurve (c.data());
        auto yOf = [&] (float v) { return 3.0f + (1.0f - (v * 0.5f + 0.5f)) * ((float) getHeight() - 6.0f); };
        g.setColour (synfx::scrLine()); g.fillRect (r.getX() + 2.0f, yOf (0.0f) - 0.5f, r.getWidth() - 4.0f, 1.0f);
        constexpr int N = 96;
        static const float seq[4] = { 0.6f, -0.4f, 0.8f, -0.7f };
        juce::Path p;
        for (int i = 0; i < N; ++i)
        {
            const double ph = (double) i / (double) (N - 1);
            float v;
            if (shape == modsys::ShHold || shape == modsys::ShSmooth)   // (a made-up run of random values, to show what the shape does)
            {
                const int seg = juce::jmin (3, (int) (ph * 4.0)); const double lp = ph * 4.0 - (double) seg;
                v = shape == modsys::ShHold ? seq[seg] : modsys::lfoValue (modsys::ShSmooth, lp, nullptr, seq[seg], seq[(seg + 1) % 4]);
            }
            else v = modsys::lfoValue (shape, ph, c.data(), 0.0f, 0.0f);
            const float px = 2.0f + (float) ph * ((float) getWidth() - 4.0f), py = yOf (v);
            if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
        }
        g.setColour (arc); g.strokePath (p, juce::PathStrokeType (1.6f));
        if (shape == modsys::ShDrawn)
        {
            g.setColour (arc.brighter (0.3f));
            for (int i = 0; i < modsys::kCurve; ++i)
                g.fillEllipse (2.0f + (float) i / (float) (modsys::kCurve - 1) * ((float) getWidth() - 4.0f) - 1.5f, yOf (c[(size_t) i]) - 1.5f, 3.0f, 3.0f);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override { last = -1; if (beginDrag) beginDrag(); if (shapeOf && shapeOf() != modsys::ShDrawn && bake) bake(); edit (e.position); }
    void mouseDrag (const juce::MouseEvent& e) override { edit (e.position); }
    void mouseUp (const juce::MouseEvent&) override { last = -1; if (endDrag) endDrag(); }
    // the whole of a click on point i with value v (for the tests: the same calls as a mouse click)
    void simulate (int i, float v) { if (beginDrag) beginDrag(); if (shapeOf && shapeOf() != modsys::ShDrawn && bake) bake(); if (setPoint) setPoint (juce::jlimit (0, modsys::kCurve - 1, i), juce::jlimit (-1.0f, 1.0f, v)); if (endDrag) endDrag(); repaint(); }
private:
    int last = -1; float lastV = 0.0f;
    void edit (juce::Point<float> pos)
    {
        const int idx = juce::jlimit (0, modsys::kCurve - 1, juce::roundToInt ((pos.x - 2.0f) / juce::jmax (1.0f, (float) getWidth() - 4.0f) * (float) (modsys::kCurve - 1)));
        float v = juce::jlimit (-1.0f, 1.0f, 1.0f - 2.0f * (pos.y - 3.0f) / juce::jmax (1.0f, (float) getHeight() - 6.0f));
        if (std::abs (v) < 0.05f) v = 0.0f;
        if (setPoint)
        {
            if (last >= 0 && last != idx)   // a quick drag skips points: the ones in between are drawn as a straight line
                for (int i = last; i != idx; i += (idx > last ? 1 : -1))
                    setPoint (i, lastV + (v - lastV) * (float) std::abs (i - last) / (float) std::abs (idx - last));
            setPoint (idx, v);
        }
        last = idx; lastV = v; repaint();
    }
};

class SynthPanel : public juce::Component, private juce::Timer
{
public:
    // the theme was changed: the knobs, selectors and boxes take the colours of the new one
    void lookAndFeelChanged() override
    {
        for (auto& c : ctls) { applyVaStyle (*c); if (c->bar) styleBar (*c); }
        for (auto* cb : { &vaBank, &vaVoice, &pBank, &pVoice }) styleVaCombo (*cb, vaui::style (0));
        refreshPageColours();
        repaint();
    }
    ~SynthPanel() override { for (auto& c : ctls) if (c->sl) c->sl->setLookAndFeel (nullptr); setLookAndFeel (nullptr); }
    explicit SynthPanel (Song& s) : song (s)
    {
        startTimerHz (12);
        using I = Instrument;
        auto fm = [] (float I::* m) { return std::pair<std::function<float (const I&)>, std::function<void (I&, float)>> { [m] (const I& i) { return i.*m; }, [m] (I& i, float v) { i.*m = v; } }; };
        auto im = [] (int I::* m) { return std::pair<std::function<float (const I&)>, std::function<void (I&, float)>> { [m] (const I& i) { return (float) (i.*m); }, [m] (I& i, float v) { i.*m = (int) std::lround (v); } }; };
        const std::vector<juce::String> waves { "Sine", "Triangle", "Saw", "Square", "Noise" };

        const int gOsc1 = addGroup ("OSC 1"), gOscFm = addGroup ("OSC FM"), gOsc2 = addGroup ("OSC 2"), gSub = addGroup ("SUB / NOISE"), gUni = addGroup ("UNISON"),
                  gFlt = addGroup ("FILTER"), gLfo = addGroup ("LFO"), gPit = addGroup ("PITCH ENV"), gAmp = addGroup ("AMP"), gFat = addGroup ("FATTEN");
        // behind the Advanced button: the sound engine of oscillator 1 and everything that goes with it
        // (the sound engine of oscillator 1 is chosen in the box at the top right of the page, the same box as on the analog page: see vaEngineCtl)
        const int gWt = addGroup ("WAVETABLE", true, 1), gWb = addGroup ("WT LAYER B", true, 1), gWm = addGroup ("WT MOTION", true, 1), gWx = addGroup ("WT WARP 2", true, 1),
                  gAd = addGroup ("ADDITIVE", true, 3), gAm = addGroup ("ADD MOTION", true, 3), gAb = addGroup ("ADD SPECTRUM B", true, 3), gAs = addGroup ("ADD SPACE", true, 3), gGr = addGroup ("GRANULAR", true, 2), gGp = addGroup ("GRAIN PITCH", true, 2),
                  gGm = addGroup ("GRAIN MOVE", true, 2), gGb = addGroup ("GRAIN BODY", true, 2), gGx = addGroup ("GRAIN CHAOS", true, 2), gFm = addGroup ("FM", true),
                  gLfo2 = addGroup ("LFO 2", true), gChr = addGroup ("CHARACTER", true), gDrv = addGroup ("DRIVE", true), gFp = addGroup ("FILTER PLUS", true), gOut = addGroup ("OUTPUT", true);
        groups[(size_t) gChr].title = "LO-FI"; groups[(size_t) gOut].title = "TONE / WIDTH";
        for (int g : { gWt, gAd, gGr }) groups[(size_t) g].lead = true;   // (the group of the engine stands in the first row, next to OSC 2)
        leadAfter = gOsc2;

        combo (gOsc1, waves, { [] (const I& i) { return (float) i.wave; }, [] (I& i, float v) { i.wave = (I::Wave) (int) v; } });
        hideIn (0b1110);   // the waveform of oscillator 1 is only used by the Classic engine
        knob (gOsc1, "Octave", -3, 3, 1, 0, im (&I::octave));
        knob (gOsc1, "Semi", -24, 24, 1, 0, im (&I::semi1)); tip ("Transpose oscillator 1 (every engine) in semitones");
        knob (gOsc1, "Fine", -100, 100, 1, 0, fm (&I::fine1)); tip ("Fine tune of oscillator 1 in cents");
        knob (gOsc1, "Pulse", 0.05, 0.95, 0.01, 0, fm (&I::pulseW));
        hideIn (0b1100); clPwCtl = ctls.back().get();
        tip ("Pulse width of the Square wave (of both oscillators): 0.5 = square, smaller or larger = thinner and more nasal. Does nothing with the other waves.");
        groups[(size_t) gOsc1].nameB = "PITCH"; groups[(size_t) gOsc1].nameBMask = 0b1100;
        groups[(size_t) gUni].hide = 0b1100;   // unison and FM do nothing with the granular and additive engines

        // FM between the two oscillators (0.3.126): oscillator 2 bends the phase of oscillator 1 (it can be silent: Mix 0 and it is only a modulator) and the other way round
        groups[(size_t) gOscFm].hide = 0b11100;   // (the granular and additive engines have no oscillator to bend)
        knob (gOscFm, "B > A", 0, 1, 0.01, 0, fm (&I::fmB2A));
        tip ("FM from oscillator 2 to oscillator 1: oscillator 2 bends the phase of oscillator 1. It does not have to be heard: with OSC 2 Mix at 0 it is only the modulator (set its Semi to a whole number for a harmonic sound, to something odd for bells and metal). ");
        knob (gOscFm, "A > B", 0, 1, 0.01, 0, fm (&I::fmA2B));
        tip ("FM from oscillator 1 to oscillator 2: oscillator 1 bends the phase of oscillator 2. Needs OSC 2 Mix above 0 (it is oscillator 2 you hear changing). Both can be on at once.");

        combo (gOsc2, waves, { [] (const I& i) { return (float) i.wave2; }, [] (I& i, float v) { i.wave2 = (I::Wave) (int) v; } });
        combo (gOsc2, { "Osc2 mix", "Osc2 ring", "Osc2 sync" }, im (&I::osc2Mode));
        tip ("What oscillator 2 does: mixes in (default), multiplies with the voice (ring modulation: bells, metal) or restarts with every cycle of the note (hard sync: sweep Semi of oscillator 2). Needs Mix above 0.");
        knob (gOsc2, "Semi", -24, 24, 1, 0, fm (&I::semi2));
        knob (gOsc2, "Fine", -100, 100, 1, 0, fm (&I::fine2));
        knob (gOsc2, "Mix", 0, 1, 0.01, 0, fm (&I::mix2));

        combo (gSub, { "Sub sine", "Sub tri", "Sub saw", "Sub sq" }, im (&I::subWave));
        tip ("Waveform of the sub oscillator");
        combo (gSub, { "Sub -1 oct", "Sub -2 oct" }, { [] (const I& i) { return (float) (i.subOct - 1); }, [] (I& i, float v) { i.subOct = 1 + (int) v; } });
        combo (gSub, { "White", "Pink", "Brown", "Blue" }, im (&I::noiseColor));
        tip ("Colour of the noise: white = hiss, pink = softer, brown = rumble, blue = very bright");
        knob (gSub, "Sub", 0, 1, 0.01, 0, fm (&I::subLevel));
        knob (gSub, "Noise", 0, 1, 0.01, 0, fm (&I::noiseLevel));

        combo (gUni, { "Stack off", "Octave", "Oct + 5th", "Sub octave", "Chord" }, im (&I::uniStack));
        tip ("Unison stack: every other unison voice plays an octave higher, an octave and a fifth higher, or an octave lower. Chord spreads the voices over a wide chord on the note, up to five octaves and a major third (needs 2 or more voices)");
        knob (gUni, "Voices", 1, 16, 1, 0, im (&I::uniVoices));
        knob (gUni, "Detune", 0, 100, 0.5, 0, fm (&I::uniDetune));
        knob (gUni, "Spread", 0, 1, 0.01, 0, fm (&I::uniSpread));

        combo (gFlt, { "Off", "Low-pass", "High-pass", "Band-pass", "Notch", "Peak", "Morph" }, { [] (const I& i) { return (float) i.filtType; }, [] (I& i, float v) { i.filtType = (I::FilterType) (int) v; } });
        knob (gFlt, "Cutoff", 20, 20000, 1, 1000, fm (&I::cutoff));
        knob (gFlt, "Reso", 0, 1, 0.01, 0, fm (&I::reso));
        knob (gFlt, "Env", -1, 1, 0.01, 0, fm (&I::fltEnv));
        knob (gFlt, "Env time", 0.01, 3, 0.01, 0.3, fm (&I::fltDecay));
        knob (gFlt, "Key", 0, 1, 0.01, 0, fm (&I::fltKey));

        combo (gLfo, { "Sine", "Triangle", "Square", "Random" }, { [] (const I& i) { return (float) i.lfoShape; }, [] (I& i, float v) { i.lfoShape = (int) v; } });
        combo (gLfo, { "Pitch", "Filter", "Amp", "Pulse", "Position", "Resonance", "Pan", "Drive", "Table mix" }, { [] (const I& i) { return (float) i.lfoTarget; }, [] (I& i, float v) { i.lfoTarget = (I::LfoTarget) (int) v; } });
        tip ("What LFO 1 moves. Position = the wavetable / grain position. Table mix = the mix of wavetable layer B (a table that slowly turns into another: choose a table for B on the WAVETABLE group and set Mix B to where it should rest).");
        knob (gLfo, "Rate", 0.05, 30, 0.01, 3, fm (&I::lfoRate));
        knob (gLfo, "Depth", 0, 1, 0.01, 0, fm (&I::lfoDepth));
        knob (gLfo, "LFO fade", 0, 5, 0.01, 1, fm (&I::lfoFade)); tip ("LFO 1 and LFO 2 fade in over this many seconds after the note starts (vibrato that arrives late)");

        knob (gPit, "Amount", -48, 48, 0.5, 0, fm (&I::pitchEnv));
        knob (gPit, "Time", 0.005, 10, 0.001, 0.1, fm (&I::pitchTime));

        knob (gAmp, "Attack", 0, 2, 0.001, 0.1, fm (&I::attack));
        knob (gAmp, "Decay", 0.001, 2, 0.001, 0.2, fm (&I::decay));
        knob (gAmp, "Sustain", 0, 1, 0.01, 0, fm (&I::sustain));
        knob (gAmp, "Release", 0.002, 4, 0.001, 0.3, fm (&I::release));
        knob (gAmp, "Gain", 0, 1.5, 0.01, 0, fm (&I::gain));

        button (gFat, "Fatten", [this] { applyFatten(); });
        tip ("One click for a fuller, wider sound: raises unison / layers / fat / width to a good setting for this engine and turns on a little chorus, body and warmth. It only raises: what you set higher stays. Undo brings the old sound back.");
        knob (gFat, "Warmth", 0, 1, 0.01, 0, fm (&I::fatWarm)); tip ("A gentle saturation at the end of the voice: adds harmonics, so the sound stays full on small speakers. The level stays about the same.");
        knob (gFat, "Body", 0, 1, 0.01, 0, fm (&I::fatBody)); tip ("Weight: adds the part of the sound below about 180 Hz once more (up to +5 dB), so the sound has a bigger bottom");
        knob (gFat, "Chorus", 0, 1, 0.01, 0, fm (&I::vaChorus)); tip ("An ensemble chorus inside every voice: three slowly moving copies spread over left and right. Wide and shimmering.");

        { std::vector<juce::String> t; for (int k = 0; k < SynthTables::kTables; ++k) t.push_back (SynthTables::tableName (k)); t.push_back ("User table"); combo (gWt, t, im (&I::wtTable)); ctls.back()->name = "Table"; }
        combo (gWt, { "Warp off", "Bend +", "Sync", "Squeeze", "Quantise", "Mirror", "Feedback", "Bend -", "Pulse width", "Asym", "Flip", "FM from B", "AM from B", "RM from B" }, im (&I::wtWarpMode));
        tip ("How the Warp knob reshapes each cycle. Bend: leans the wave to one side. Sync: restarts a faster cycle (hard-sync sound). Squeeze: makes the first half shorter. Quantise: steps the wave (lo-fi). Mirror: plays the first part of the wave forwards and then backwards. Feedback: the voice bends its own phase (growl). Bend -: leans the other way. Pulse width: squeezes the cycle and leaves the rest silent. Asym: bends the two halves in opposite directions. Flip: turns the end of the cycle upside down. FM / AM / RM from B: layer B (its table and Pos B) bends the phase, moves the level, or is multiplied with the sound; Mix B can stay at 0.");
        button (gWt, "Import...", [this] { if (onImportWt) onImportWt(); });
        tip ("Import your own wavetable from an audio file. A file made of 2048-sample cycles (the usual wavetable format) is read cycle by cycle; any other sound is cut into 16 pieces. It becomes the table \"User table\" of this instrument and is saved with the song.");
        knob (gWt, "Position", 0, 1, 0.001, 0, fm (&I::wtPos)); tip ("Where in the table the sound is read: 0 = first waveform, 1 = last, smoothly blended in between");
        knob (gWt, "Env", -1, 1, 0.01, 0, fm (&I::wtEnv)); tip ("Moves the position at the start of every note and lets it fall back (a sweep through the table)");
        knob (gWt, "Env time", 0.01, 5, 0.01, 0.5, fm (&I::wtEnvTime)); tip ("How long that sweep takes (seconds)");
        knob (gWt, "Warp", 0, 1, 0.01, 0, fm (&I::wtWarp)); tip ("Amount of the warp mode chosen above");
        knob (gWt, "Fold", 0, 1, 0.01, 0, fm (&I::wtFold)); tip ("Wavefolder after the table: folds the peaks back, adding bright harmonics");

        { std::vector<juce::String> t; for (int k = 0; k < SynthTables::kTables; ++k) t.push_back (SynthTables::tableName (k)); t.push_back ("User table"); combo (gWb, t, im (&I::wtTableB)); ctls.back()->name = "Table B"; }
        tip ("The table of layer B: a second wavetable that sounds together with the first (turn Mix B up)");
        knob (gWb, "Pos B", 0, 1, 0.001, 0, fm (&I::wtPosB)); tip ("Position of layer B in its table. The envelope, the LFOs and the motion controls move both layers.");
        knob (gWb, "Mix B", 0, 1, 0.01, 0, fm (&I::wtMixB)); tip ("How much of layer B you hear: 0 = only the first table, 1 = only layer B");

        combo (gWx, { "Warp 2 off", "Bend +", "Sync", "Squeeze", "Quantise", "Mirror", "Feedback", "Bend -", "Pulse width", "Asym", "Flip", "FM from B", "AM from B", "RM from B" }, im (&I::wtWarpMode2));
        tip ("A second warp, applied after the first: for example Sync into Bend, or FM from B into Pulse width");
        knob (gWx, "Warp 2", 0, 1, 0.01, 0, fm (&I::wtWarp2)); tip ("Amount of the second warp");
        knob (gWx, "Phase", 0, 1, 0.01, 0, fm (&I::wtPhase)); tip ("Where in the cycle every note starts");
        knob (gWx, "Rand ph", 0, 1, 0.01, 0, fm (&I::wtPhaseRand)); tip ("How random the start of every note and unison voice is: 0 = always the same attack, 1 = every note different and wider");

        combo (gWm, { "Smooth", "Stepped" }, im (&I::wtStep));
        tip ("Smooth blends from one waveform to the next. Stepped jumps from frame to frame, like the first digital wavetable synths.");
        knob (gWm, "Spread", 0, 1, 0.01, 0, fm (&I::wtSpread)); tip ("Every unison voice reads a slightly different position: a wider, moving sound (needs 2 or more unison voices)");
        knob (gWm, "Vol>Pos", -1, 1, 0.01, 0, fm (&I::wtVel)); tip ("The note volume moves the position: louder notes read further in the table (or earlier, when negative)");
        knob (gWm, "Key>Pos", -1, 1, 0.01, 0, fm (&I::wtKey)); tip ("The key moves the position: higher notes read further in the table (or earlier, when negative)");
        knob (gWm, "Random", 0, 1, 0.01, 0, fm (&I::wtRand)); tip ("Every note starts at a slightly different, random position");

        combo (gAd, { "Smooth", "Organ", "Comb", "Random", "Square", "Triangle", "Vowel A", "Vowel E", "Vowel I", "Vowel O", "Vowel U", "Bell", "Drawn" }, im (&I::adShape));
        tip ("The basic spectrum. Smooth: every partial, falling off evenly. Organ: only drawbar harmonics. Comb: every third partial stands out. Random: an uneven, digital spectrum. Square / Triangle: odd harmonics only. Vowel A to U: the formants of a sung vowel, at the same frequencies for every note. Bell: a few partials far apart (use Stretch). Drawn: draw the level of every partial in the picture above with the mouse.");
        knob (gAd, "Partials", 1, Instrument::kAdMax, 1, 0, im (&I::adPartials)); tip ("How many sine partials make the sound (1 = a pure sine, up to 128). More partials keep low notes bright.");
        knob (gAd, "Bright", 0, 1, 0.01, 0, fm (&I::adBright)); tip ("How fast the partials get quieter going up: low = dark and round, 0.6 = saw-like, high = buzzing");
        knob (gAd, "Odd/Even", -1, 1, 0.01, 0, fm (&I::adOddEven)); tip ("Left: only odd harmonics (hollow, square-like). Right: only even harmonics (an octave up, organ-like).");
        knob (gAd, "Stretch", -1, 1, 0.01, 0, fm (&I::adStretch)); tip ("Pulls the partials apart or together so they are no longer exact harmonics: bells, metal, piano-like strings");
        knob (gAd, "Fat", 0, 1, 0.01, 0, fm (&I::adFat)); tip ("Every partial sounds twice, left and right, detuned against each other: a wide, slowly beating sound. 0 = clean and mono.");

        knob (gAm, "Peak", 0, 1, 0.001, 0, fm (&I::adPeak)); tip ("Where the resonant bump sits in the spectrum. An LFO set to Position moves it.");
        knob (gAm, "Peak amt", 0, 1, 0.01, 0, fm (&I::adPeakAmt)); tip ("How strong the bump is: like a resonant filter, but made inside the spectrum");
        knob (gAm, "Damp", 0, 1, 0.01, 0, fm (&I::adDamp)); tip ("High partials die away faster than low ones while the note sounds: plucked and struck sounds");
        knob (gAm, "Shimmer", 0, 1, 0.01, 0, fm (&I::adShimmer)); tip ("Every partial slowly swells and fades on its own, so the sound keeps moving");
        knob (gAm, "Shim rate", 0.05, 10, 0.01, 1, fm (&I::adShimRate)); tip ("Speed of the shimmer");
        knob (gAm, "Brt env", -1, 1, 0.01, 0, fm (&I::adBrightEnv)); tip ("Brightness sweep at the start of every note: positive starts bright and falls back, negative starts dark");
        knob (gAm, "Env time", 0.01, 10, 0.01, 0.5, fm (&I::adBrightTime)); tip ("How long that sweep takes (seconds); the morph sweep uses the same time");

        combo (gAb, { "Smooth", "Organ", "Comb", "Random", "Square", "Triangle", "Vowel A", "Vowel E", "Vowel I", "Vowel O", "Vowel U", "Bell", "Drawn" }, im (&I::adShapeB));
        tip ("Spectrum B: a second spectrum the sound can move to (turn Morph up)");
        knob (gAb, "Morph", 0, 1, 0.001, 0, fm (&I::adMorph)); tip ("Blends from the first spectrum (0) to spectrum B (1), partial by partial. Automate it or use the morph sweep for a sound that changes colour.");
        knob (gAb, "Mrph env", -1, 1, 0.01, 0, fm (&I::adMorphEnv)); tip ("Morph sweep at the start of every note: positive starts towards B and falls back, negative starts towards the first spectrum (when Morph is up)");
        combo (gAb, { "Peak: partial", "Peak: formant" }, im (&I::adPeakMode));
        tip ("Where the bump of Peak sits. Partial: at a partial number, so it moves with the note. Formant: at a fixed frequency (200 Hz to 6 kHz), like the body of an instrument or a voice.");
        knob (gAb, "Key>Brt", -1, 1, 0.01, 0, fm (&I::adKeyTrack)); tip ("Brightness follows the key: positive makes high notes rounder and low notes brighter, as on most real instruments");
        knob (gAb, "Vol>Brt", 0, 1, 0.01, 0, fm (&I::adVelBright)); tip ("Brightness follows the note volume: soft notes are darker, loud notes brighter");

        knob (gAs, "Width", 0, 1, 0.01, 0.6, fm (&I::adWidth)); tip ("How far the left and right copy of every partial stand apart: 0 = mono, 1 = completely left and right (needs Fat to be heard)");
        knob (gAs, "Pan odd/ev", 0, 1, 0.01, 0, fm (&I::adPanSpread)); tip ("Spreads the partials over the stereo field: even harmonics to one side, odd harmonics to the other");
        knob (gAs, "Bloom", 0, 1, 0.01, 0, fm (&I::adBloom)); tip ("The partials enter one after another, from the fundamental up: the sound opens like a slow filter sweep (up to 3 seconds)");
        combo (gAs, { "Phase: auto", "Phase: aligned", "Phase: random" }, im (&I::adPhase));
        tip ("How the partials start. Aligned: all together, a hard, punchy attack. Random: every note different, soft and wide. Auto: random when Fat is on.");

        // the vowel engine (engine 7, 0.3.247): a voice through five formants; where the tongue stands on the vowel chart chooses them
        {
            const int gVa = addGroup ("VOWEL A", true, 7), gVb = addGroup ("VOWEL B", true, 7), gVf = addGroup ("FORMANTS", true, 7),
                      gVx = addGroup ("EXCITATION", true, 7), gVe = addGroup ("EXPRESSION", true, 7), gMo = addGroup ("MOUTH", true, 7), gVm = addGroup ("MOVEMENT", true, 7);
            juce::ignoreUnused (gVf, gVe);
            std::vector<juce::String> names;
            for (const auto& nv : vowel::named()) names.push_back (juce::String (juce::CharPointer_UTF8 ("/")) + juce::String (juce::CharPointer_UTF8 (nv.sym)) + "/  " + nv.word);
            auto pick = [] (float I::* x, float I::* y, float I::* r)
            {
                return std::pair<std::function<float (const I&)>, std::function<void (I&, float)>> {
                    [x, y, r] (const I& i) { return (float) vowel::nearest (i.*x, i.*y, i.*r); },
                    [x, y, r] (I& i, float v) { const auto& nv = vowel::named()[(size_t) juce::jlimit (0, (int) vowel::named().size() - 1, (int) std::lround (v))]; i.*x = nv.x; i.*y = nv.y; i.*r = nv.round; } };
            };
            combo (gVa, names, pick (&I::vwX, &I::vwY, &I::vwRound));
            tip ("Vowel A: choose a vowel (the IPA sign and a word it is heard in). It sets Front/Back, Open and Round; the box shows the vowel closest to where they stand.");
            knob (gVa, "Front/Back", 0, 1, 0.001, 0, fm (&I::vwX)); tip ("Where the tongue is highest: 0 = at the front of the mouth (ee, eh), 0.5 = in the middle (uh), 1 = at the back (oo, aw). Moves the second formant most.");
            knob (gVa, "Open", 0, 1, 0.001, 0, fm (&I::vwY)); tip ("How far the mouth opens: 0 = close (ee, oo), 1 = open (ah). Moves the first formant most.");
            knob (gVa, "Round", 0, 1, 0.01, 0, fm (&I::vwRound)); tip ("The lips: 0 = spread, 1 = rounded (oo, oh): every formant a little lower, a darker vowel");
            combo (gVb, names, pick (&I::vwXB, &I::vwYB, &I::vwRoundB));
            tip ("Vowel B: the vowel Morph and the movement go to");
            knob (gVb, "Front/Back", 0, 1, 0.001, 0, fm (&I::vwXB)); tip ("Front/Back of vowel B");
            knob (gVb, "Open", 0, 1, 0.001, 0, fm (&I::vwYB)); tip ("Open of vowel B");
            knob (gVb, "Round", 0, 1, 0.01, 0, fm (&I::vwRoundB)); tip ("Round of vowel B");
            knob (gVf, "Shift", -12, 12, 0.01, 0, fm (&I::vwShift)); tip ("Moves every formant up or down (semitones): a smaller throat (up: child, cartoon) or a larger one (down: giant, monk). The pitch of the note does not change.");
            knob (gVf, "Resonance", 0, 1, 0.01, 0, fm (&I::vwReso)); tip ("How narrow the formants are: low = soft and breathy, high = ringing, almost whistling");
            combo (gVx, { "Voice", "Saw", "Buzz", "Whisper" }, im (&I::vwSource));
            tip ("What goes into the throat. Voice: the pulse of the vocal folds (natural). Saw: brighter, like a talk box. Buzz: a narrow pulse, nasal and robotic. Whisper: only breath, no pitch.");
            knob (gVx, "Breath", 0, 1, 0.01, 0, fm (&I::vwBreath)); tip ("Breath noise with the voice; it pulses with the air that comes through");
            knob (gVx, "Tension", 0, 1, 0.01, 0, fm (&I::vwTension)); tip ("The vocal folds: low = lax and soft, high = pressed and bright (only with the Voice source)");
            knob (gVe, "Vibrato", 0, 1, 0.01, 0, fm (&I::vwVib)); tip ("Vibrato that comes in a moment after the start of the note (1 = plus or minus one semitone)");
            knob (gVe, "Vib rate", 0.5, 12, 0.01, 5.5, fm (&I::vwVibRate)); tip ("Speed of the vibrato (Hz)");
            knob (gMo, "Lips", -1, 1, 0.01, 0, fm (&I::vwLip)); tip ("How far the lips are open: -1 = nearly closed (muffled, \"m\"), 0 = as the vowel has them, 1 = wide. (Round belongs to vowel A and B.) The picture of the mouth: drag the lips.");
            knob (gMo, "Jaw", -1, 1, 0.01, 0, fm (&I::vwJaw)); tip ("The jaw: -1 = clenched, 0 = as the vowel has it, 1 = dropped (more open, brighter)");
            knob (gMo, "Teeth", 0, 1, 0.01, 0, fm (&I::vwTeeth)); tip ("Air that hisses between the teeth, an \"s\" with the voice");
            knob (gMo, "Tongue tip", 0, 1, 0.01, 0, fm (&I::vwTip)); tip ("The tip of the tongue: 0 = flat, 1 = curled up behind the teeth, an \"r\"");
            knob (gMo, "Palate", -1, 1, 0.01, 0, fm (&I::vwPalate)); tip ("The roof of the mouth: -1 = flat (thin, bright), 1 = high and arched (hollow, dark)");
            knob (gMo, "Nose", 0, 1, 0.01, 0, fm (&I::vwNasal)); tip ("The way to the nose: 0 = closed, 1 = open: a nasal voice, \"n\" and \"ng\"");
            knob (gMo, "Throat", -1, 1, 0.01, 0, fm (&I::vwThroat)); tip ("The throat behind the tongue: -1 = squeezed (a twang), 1 = wide (a yawn, dark)");
            combo (gVm, { "Manual", "Sweep", "Cycle", "Talk" }, im (&I::vwMotion));
            tip ("How the vowel moves. Manual: it stands at Morph. Sweep: every note goes from Morph to vowel B. Cycle: back and forth between Morph and B. Talk: a new vowel at every step, as in speech.");
            knob (gVm, "Morph", 0, 1, 0.001, 0, fm (&I::vwMorph)); tip ("How far the sound stands from vowel A towards vowel B (an LFO set to Position and the matrix move it too)");
            knob (gVm, "Speed", 0.05, 20, 0.01, 1, fm (&I::vwRate)); tip ("Speed of the movement: Hz of the cycle, steps per second of Talk; a sweep takes 1 / Speed seconds");
        }

        { std::vector<juce::String> t { "Own sample" }; for (int k = 0; k < SynthTables::kTextures; ++k) t.push_back (SynthTables::textureName (k)); combo (gGr, t, im (&I::grSource)); }
        tip ("What the grains are cut from: a sample you load with the button, or one of the built-in textures");
        combo (gGr, { "Smooth", "Triangle", "Plucked", "Swell", "Box" }, im (&I::grShape));
        tip ("The fade of every grain. Smooth and Triangle blend into a pad, Plucked gives every grain an attack, Swell fades in, Box keeps the grain at full level (harder, buzzier).");
        button (gGr, "Load sample...", [this] { if (onLoadGrain) onLoadGrain(); });
        tip ("Load an audio file (up to 30 seconds) as the grain source. C-4 plays it at its original pitch. It is saved inside the song.");
        knob (gGr, "Position", 0, 1, 0.001, 0, fm (&I::grPos)); tip ("Where in the source a note starts reading");
        knob (gGr, "Size", 5, 1000, 1, 100, fm (&I::grSize)); tip ("Length of a grain in milliseconds (up to a full second): short = buzzy and pitched, long = smooth and recognisable");
        knob (gGr, "Density", 1, 200, 0.5, 30, fm (&I::grDensity)); tip ("Grains per second (at most 64 sound together per note). Not used while Sync is on.");
        knob (gGr, "Spray", 0, 1, 0.01, 0, fm (&I::grSpray)); tip ("Random spread of the start position of every grain");
        knob (gGr, "Spread", 0, 1, 0.01, 0, fm (&I::grSpread)); tip ("Random stereo position of every grain");
        knob (gGr, "Scan", -2, 2, 0.01, 0, fm (&I::grScan)); tip ("How fast the position travels through the source: 0 = frozen, 1 = original speed, negative = backwards");
        knob (gGr, "Reverse", 0, 1, 0.01, 0, fm (&I::grReverse)); tip ("Chance that a grain plays backwards");

        combo (gGp, { "Harmony off", "Octaves", "Fifths", "Major", "Minor" }, im (&I::grHarmMode));
        tip ("The intervals the Harmony knob lets grains jump to. Octaves: one or two octaves up, one down. Fifths: fifths and octaves. Major / Minor: the notes of that chord above the note you play.");
        knob (gGp, "Tune", -24, 24, 1, 0, fm (&I::grTune)); tip ("Transposes the grains in semitones, without changing which notes you write");
        knob (gGp, "Pitch jit", 0, 12, 0.05, 0, fm (&I::grPitch)); tip ("Random pitch of every grain, in semitones");
        knob (gGp, "Harmony amount", 0, 1, 0.01, 0, fm (&I::grHarm)); tip ("Chance that a grain plays at one of the intervals chosen above: a shimmer or a chord out of one note");
        knob (gGp, "Key follow", 0, 1, 0.01, 0, fm (&I::grKey)); tip ("How much the pitch follows the note: 1 = normal, 0 = every key plays the source at its own pitch (for textures, speech and drums)");
        knob (gGp, "Bend", -1, 1, 0.01, 0, fm (&I::grBend)); tip ("The pitch slides inside every grain: left = falls (up to an octave, a tape-stop feel), right = rises (chirps, risers)");

        combo (gGm, { "Loop", "Ping-pong", "Once" }, im (&I::grScanMode));
        tip ("What the travelling position (Scan) does at the end of the range. Loop: starts again. Ping-pong: turns around. Once: stops there and the grains stay on that spot.");
        combo (gGm, { "Sync off", "1/4 note", "1/8 note", "1/16 note", "1/32 note", "1/64 note" }, im (&I::grSync));
        tip ("Locks the grain rate to the song tempo: one grain per note of this length, instead of the Density knob");
        knob (gGm, "Range", 0.01, 1, 0.001, 0, fm (&I::grRange)); tip ("The part of the source the position travels through, counted from Position: 1 = the whole source");
        knob (gGm, "Pos env", -1, 1, 0.01, 0, fm (&I::grPosEnv)); tip ("Moves the position at the start of every note and lets it fall back (a sweep through the source)");
        knob (gGm, "Env time", 0.01, 10, 0.01, 0.5, fm (&I::grPosEnvTime)); tip ("How long that sweep takes (seconds)");
        knob (gGm, "Wander", 0, 1, 0.01, 0, fm (&I::grWander)); tip ("The position drifts on its own, at random: the sound keeps changing without an LFO");
        knob (gGm, "Wan rate", 0.05, 10, 0.01, 1, fm (&I::grWanderRate)); tip ("How fast the position drifts (changes of direction per second)");

        button (gGb, "Presets", [this] { showGrainPresets (presetBtn != nullptr ? presetBtn : this); });
        presetBtn = ctls.back()->bt.get();   // the menu opens under the button
        tip ("Ready-made grain settings: cloud pad, shimmer, frozen moment, glitch, tape stop and more. The source and the other groups stay as they are; Undo brings the old sound back.");
        knob (gGb, "Layers", 1, 4, 1, 0, im (&I::grLayers)); tip ("Every grain is started this many times, the copies detuned and panned apart: a thicker cloud");
        knob (gGb, "Detune", 0, 100, 0.5, 0, fm (&I::grDetune)); tip ("How far the extra layers are detuned, in cents");
        knob (gGb, "Tone", 0, 1, 0.01, 0, fm (&I::grTone)); tip ("A low-pass filter on every grain: right = open and bright, left = dark and soft");
        knob (gGb, "Tone jit", 0, 1, 0.01, 0, fm (&I::grToneJit)); tip ("Every grain gets a different brightness");

        button (gGx, "Randomise", [this] { randomiseGrains(); });
        tip ("Rolls the dice on every grain control (the source and the envelopes stay). Undo brings the old sound back.");
        knob (gGx, "Size jit", 0, 1, 0.01, 0, fm (&I::grSizeJit)); tip ("Random grain length: grains get shorter by up to this much");
        knob (gGx, "Time jit", 0, 1, 0.01, 0, fm (&I::grTimeJit)); tip ("Random grain timing: 0 = a steady stream (buzz at high density), 1 = an irregular cloud");
        knob (gGx, "Level jit", 0, 1, 0.01, 0, fm (&I::grAmpJit)); tip ("Random loudness of every grain");

        groups[(size_t) gFm].hide = 0b1100;
        knob (gFm, "Amount", 0, 1, 0.01, 0, fm (&I::fmAmount)); tip ("Frequency modulation of oscillator 1 by a hidden sine: metallic, bell and growl sounds (classic and wavetable engine)");
        knob (gFm, "Ratio", 0.25, 12, 0.01, 2, fm (&I::fmRatio)); tip ("Pitch of the modulator relative to the note: whole numbers sound harmonic, others bell-like");
        knob (gFm, "Env", -1, 1, 0.01, 0, fm (&I::fmEnv)); tip ("The FM amount sweeps at the start of a note (plucks, bells): positive = starts strong and fades, negative = swells in. Uses the Env time of the filter.");
        knob (gFm, "Feedback", 0, 1, 0.01, 0, fm (&I::fmFeedback)); tip ("Oscillator 1 bends its own phase: from a brighter saw to noise");

        combo (gLfo2, { "Sine", "Triangle", "Square", "Random" }, im (&I::lfo2Shape));
        combo (gLfo2, { "Position", "Pitch", "Filter", "Amp", "Pan", "Grain size", "Grain density", "Resonance", "Drive", "FM", "Table mix" }, im (&I::lfo2Target));
        tip ("What the second LFO moves. Position = the wavetable position or the grain position. Grain size and Grain density only work with the Granular engine. Table mix = the mix of wavetable layer B: the sound slowly turns from one table into the other.");
        knob (gLfo2, "Rate", 0.01, 30, 0.01, 2, fm (&I::lfo2Rate));
        knob (gLfo2, "Depth", 0, 1, 0.01, 0, fm (&I::lfo2Depth));

        // (Glide and Drift are on the PLAY page since 0.3.126, with Rand tune, Velocity and Env key)
        knob (gChr, "Crush", 0, 1, 0.01, 0, fm (&I::crush)); tip ("Bit reduction: from 16 bits down to about 2");
        knob (gChr, "Downsamp", 0, 1, 0.01, 0, fm (&I::crushRate)); tip ("Sample-rate reduction (sample and hold)");

        // the distortion after the filter
        combo (gDrv, { "Drive soft", "Drive clip", "Drive fold", "Drive tube" }, im (&I::driveMode));
        tip ("How Drive distorts: soft saturation, hard clipping, wavefolding or an asymmetric tube sound");
        knob (gDrv, "Drive", 0, 1, 0.01, 0, fm (&I::drive)); tip ("Distortion after the filter (the Drive of FILTER PLUS sits in front of it)");

        combo (gFp, { "12 dB", "24 dB" }, im (&I::fltSlope)); tip ("Steepness of the filter: 24 dB runs two stages");
        knob (gFp, "Drive", 0, 1, 0.01, 0, fm (&I::fltDrive)); tip ("Saturation in front of the filter: the filter works harder, the sound gets thicker");
        knob (gFp, "Morph", 0, 1, 0.01, 0, fm (&I::fltMorph)); tip ("The position of the Morph filter type: low-pass - band-pass - high-pass");
        knob (gFp, "Vel", -1, 1, 0.01, 0, fm (&I::fltVel)); tip ("Cutoff follows the note volume: loud notes brighter (positive) or darker (negative)");

        knob (gOut, "Tilt", -1, 1, 0.01, 0, fm (&I::tilt)); tip ("Tone tilt: negative = darker, positive = brighter");
        knob (gOut, "Width", 0, 2, 0.01, 0, fm (&I::width)); tip ("Stereo width of the sound: 0 = mono, 1 = as it is, 2 = wider");

        {   // scatter (0.3.195): in the window of the source only
            const int gSc = addGroup ("SCATTER");
            groups[(size_t) gSc].popOnly = true; groups[(size_t) gSc].hide = 0b11100;
            knob (gSc, "Scatter", 0, 24, 0.1, 0, fm (&I::uniScatter)); tip ("Every unison voice starts at a random pitch of its own, wavers there and glides into its note: how far apart they start, in semitones up and down (0 = off)");
            knob (gSc, "From", -24, 60, 0.5, 0, fm (&I::uniScatterAt)); tip ("Where the voices start: the middle of the cluster, in semitones above the note");
            knob (gSc, "Gather", 0.5, 30, 0.1, 6, fm (&I::uniGather)); tip ("Seconds until every voice has arrived at its note");
        }
        {
            const int gShape = addGroup ("ENV SHAPE");
            groups[(size_t) gShape].popOnly = true;
            knob (gShape, "A bend", -1, 1, 0.01, 0, fm (&I::envCurveA)); tip ("The curve of the attack: 0 = straight, positive and negative bend it the two ways. The same as dragging the slope in the picture.");
            knob (gShape, "D bend", -1, 1, 0.01, 0, fm (&I::envCurveD)); tip ("The curve of the decay: 0 = straight");
            knob (gShape, "R bend", -1, 1, 0.01, 0, fm (&I::envCurveR)); tip ("The curve of the release: 0 = straight");
        }

        // ---- the MOD page (0.3.125): three free envelopes, LFO 1 - 5, four macros and the matrix that joins every source to a destination.
        //      LFO 1 and 2 (always there) live on this page now, in front of the three new ones. Not for the analog engine (it has its own page).
        {
            auto onMod = [this] (int g, int order) { groups[(size_t) g].page = 1; groups[(size_t) g].hide |= 16; groups[(size_t) g].order = order; };
            groups[(size_t) gLfo].name = "LFO 1"; groups[(size_t) gLfo2].name = "LFO 2";
            const int gEnv[modsys::kEnvs] = { addGroup ("ENV 1"), addGroup ("ENV 2"), addGroup ("ENV 3") };
            const int gMac = addGroup ("MACROS");
            const int gL3[modsys::kLfos] = { addGroup ("LFO 3"), addGroup ("LFO 4"), addGroup ("LFO 5") };
            const int gMat = addGroup ("MATRIX");
            groups[(size_t) gLfo].page = 1; groups[(size_t) gLfo].order = 1005; groups[(size_t) gLfo2].page = 1; groups[(size_t) gLfo2].order = 1006;
            for (int k = 0; k < modsys::kEnvs; ++k) onMod (gEnv[k], 1001 + k);
            for (int k = 0; k < modsys::kLfos; ++k) onMod (gL3[k], 1007 + k);
            // the four macros are on the left rail since 0.3.126 (on every page, two by two under the page buttons)
            groups[(size_t) gMac].rail = true;
            groups[(size_t) gMac].placeFn = [this, gMac] (const juce::Rectangle<int>& d, const RectOf& rect)
            {
                int j = 0;
                const int cols = d.getWidth() >= 4 * kCw ? 4 : 2;   // (0.3.213: one row of four where there is room, as on the matrix card; two by two on the rail)
                for (auto& c : ctls)
                    if (c->group == gMac && c->sl) { c->sl->setBounds (rect ((float) d.getX() + ((float) d.getWidth() - (float) cols * (float) kCw) * 0.5f + (float) (j % cols) * (float) kCw, (float) (d.getY() + kHead + (j / cols) * kKh), (float) kCw, (float) kKh)); ++j; }
            };
            onMod (gMat, 1010);

            for (int k = 0; k < modsys::kEnvs; ++k)
            {
                const juce::String nm (k + 1);
                knob (gEnv[k], "Attack", 0, 4, 0.001, 0.4, Fns { [k] (const I& i) { return i.meA[k]; }, [k] (I& i, float v) { i.meA[k] = v; } });
                tip ("Envelope " + nm + " does nothing by itself: choose Env " + nm + " as the source of a row in the MATRIX. It starts with the note. Attack: the time it takes to rise to full.");
                knob (gEnv[k], "Decay", 0.001, 8, 0.001, 0.6, Fns { [k] (const I& i) { return i.meD[k]; }, [k] (I& i, float v) { i.meD[k] = v; } });
                tip ("Envelope " + nm + ": the time it takes to fall from full to the Sustain level");
                knob (gEnv[k], "Sustain", 0, 1, 0.01, 0, Fns { [k] (const I& i) { return i.meS[k]; }, [k] (I& i, float v) { i.meS[k] = v; } });
                tip ("Envelope " + nm + ": the level it holds while the note is held");
                knob (gEnv[k], "Release", 0.002, 8, 0.001, 0.6, Fns { [k] (const I& i) { return i.meR[k]; }, [k] (I& i, float v) { i.meR[k] = v; } });
                tip ("Envelope " + nm + ": the time it takes to fall to zero after the note ends");
            }
            for (int k = 0; k < modsys::kMacros; ++k)
            {
                knob (gMac, "Macro " + juce::String (k + 1), 0, 1, 0.01, 0, Fns { [k] (const I& i) { return i.macro[k]; }, [k] (I& i, float v) { i.macro[k] = v; } });
                tip ("Macro " + juce::String (k + 1) + " is a knob that does nothing by itself: use it as the source of rows in the MATRIX, and this one knob moves everything those rows point to.");
            }

            // the free LFOs: the curve of the shape (draw it with the mouse), the shape, tempo sync and loop / once in the head, rate, phase and fade as dials
            std::vector<juce::String> shapes, syncs;
            for (int i = 0; i < modsys::kShapes; ++i) shapes.push_back (modsys::lfoShapeName (i));
            for (int i = 0; i < 9; ++i) syncs.push_back (i == 0 ? juce::String ("Free (Hz)") : juce::String ("Sync ") + modsys::syncName (i));
            for (int k = 0; k < modsys::kLfos; ++k)
            {
                const juce::String nm (k + 3);
                curves[k] = std::make_unique<CurveView>();
                auto& cv = *curves[k];
                cv.shapeOf = [this, k] { const auto* in = curInst(); return in != nullptr ? in->mlShape[k] : 0; };
                cv.readCurve = [this, k] (float* out) { if (const auto* in = curInst()) for (int i = 0; i < modsys::kCurve; ++i) out[i] = in->mlCurve[(size_t) k][(size_t) i]; };
                cv.beginDrag = [this] { noteChange (nullptr); };
                cv.setPoint = [this, k] (int i, float v) { const juce::ScopedLock sl (song.lock); editSound ([&] (Instrument& s) { s.mlCurve[(size_t) k][(size_t) juce::jlimit (0, modsys::kCurve - 1, i)] = juce::jlimit (-1.0f, 1.0f, v); }); };
                cv.bake = [this, k] { bakeCurve (k); };
                cv.endDrag = [this] { changed(); if (onChanged) onChanged(); };
                addChildComponent (cv);
                groups[(size_t) gL3[k]].widget = &cv;
                groups[(size_t) gL3[k]].fixedW = 428; groups[(size_t) gL3[k]].knobX = 216;
                groups[(size_t) gL3[k]].placeExtra = [this, k] (const juce::Rectangle<int>& d, const RectOf& r) { curves[(size_t) k]->setBounds (r ((float) d.getX() + 8.0f, (float) d.getY() + (float) kHead + 4.0f, 200.0f, (float) kKh - 8.0f)); };

                combo (gL3[k], shapes, Fns { [k] (const I& i) { return (float) i.mlShape[k]; }, [k] (I& i, float v) { i.mlShape[k] = juce::jlimit (0, modsys::kShapes - 1, (int) std::lround (v)); } });
                mlShapeCtl[k] = ctls.back().get();
                tip ("The shape of LFO " + nm + ". Random steps to a new value every cycle, Smooth rnd glides between random values. Drawn: your own curve - click or drag in the picture to draw it (any shape you click becomes a drawn curve that starts as the picture you see).");
                combo (gL3[k], syncs, Fns { [k] (const I& i) { return (float) i.mlSync[k]; }, [k] (I& i, float v) { i.mlSync[k] = juce::jlimit (0, 8, (int) std::lround (v)); } });
                tip ("Free: the Rate knob sets the speed in Hz. Sync: one cycle lasts a note length or a number of bars of the song tempo (the speed follows the BPM).");
                combo (gL3[k], { "Loop", "Once" }, Fns { [k] (const I& i) { return (float) i.mlMode[k]; }, [k] (I& i, float v) { i.mlMode[k] = v > 0.5f ? 1 : 0; } });
                tip ("Loop: the LFO runs for as long as the note sounds. Once: it plays one cycle from the start of the note and then holds its last value (a drawn envelope).");
                knob (gL3[k], "Rate", 0.02, 40, 0.01, 2, Fns { [k] (const I& i) { return i.mlRate[k]; }, [k] (I& i, float v) { i.mlRate[k] = v; } });
                tip ("Speed of LFO " + nm + " in Hz (not used while Sync is set to a note length)");
                knob (gL3[k], "Phase", 0, 0.999, 0.001, 0, Fns { [k] (const I& i) { return i.mlPhase[k]; }, [k] (I& i, float v) { i.mlPhase[k] = v; } });
                tip ("Where in its cycle LFO " + nm + " starts with every note");
                knob (gL3[k], "Fade", 0, 5, 0.01, 1, Fns { [k] (const I& i) { return i.mlFade[k]; }, [k] (I& i, float v) { i.mlFade[k] = v; } });
                tip ("LFO " + nm + " fades in over this many seconds after the note starts");
            }

            // the matrix: 16 rows of  source - amount (a bar, zero in the middle) - destination - via (a second source that scales the amount)
            matGroup = gMat;
            std::vector<juce::String> srcItems, dstItems, viaItems;
            for (int i = 0; i < modsys::SrcCount; ++i) { srcItems.push_back (i == 0 ? juce::String ("(source)") : juce::String (modsys::srcName (i))); viaItems.push_back (i == 0 ? juce::String ("(no via)") : juce::String ("via ") + modsys::srcName (i)); }
            for (int i = 0; i < modsys::DstCount; ++i) dstItems.push_back (i == 0 ? juce::String ("(destination)") : juce::String (modsys::dstName (i)));
            for (const auto& k : synKeys()) dstItems.push_back (juce::String ("Setting: ") + k.key);   // 0.3.258: any setting that can be automated, by its key
            for (const auto& k : vaKeys()) dstItems.push_back (juce::String ("VA setting: ") + k.key);
            for (int r = 0; r < modsys::kRows; ++r)
            {
                const juce::String rn (r + 1);
                combo (gMat, srcItems, Fns { [r] (const I& i) { return (float) i.mmSrc[r]; }, [r] (I& i, float v) { i.mmSrc[r] = juce::jlimit (0, modsys::SrcCount - 1, (int) std::lround (v)); } });
                matCtl[r][0] = ctls.back().get();
                tip ("Row " + rn + ": the source. An envelope, an LFO, the output level (Follower), the note volume (Velocity), the key, a random value per note or a macro.");
                barSlider (gMat, "Amount", -1, 1, 0.01, Fns { [r] (const I& i) { return i.mmAmt[r]; }, [r] (I& i, float v) { i.mmAmt[r] = v; } });
                matCtl[r][1] = ctls.back().get();
                combo (gMat, dstItems, Fns { [r] (const I& i) { return (float) dstToItem (i.mmDst[r]); }, [r] (I& i, float v) { i.mmDst[r] = itemToDst ((int) std::lround (v)); } });
                matCtl[r][2] = ctls.back().get();
                tip ("Row " + rn + ": what the source moves. Destinations that need an engine (wavetable, grain, additive, FM, layers) only work with that engine.");
                combo (gMat, viaItems, Fns { [r] (const I& i) { return (float) i.mmVia[r]; }, [r] (I& i, float v) { i.mmVia[r] = juce::jlimit (0, modsys::SrcCount - 1, (int) std::lround (v)); } });
                matCtl[r][3] = ctls.back().get();
                tip ("Row " + rn + ": a second source that scales the amount (for example an LFO via a macro: the macro knob fades the vibrato in). Empty = the amount is used as it is.");
            }
            groups[(size_t) gMat].fixedW = 892; groups[(size_t) gMat].fixedH = 208; groups[(size_t) gMat].breakBefore = true;
            groups[(size_t) gMat].placeFn = [this, gMat] (const juce::Rectangle<int>& d, const RectOf& rect)
            {
                static const float px[4] = { 0.0f, 90.0f, 214.0f, 340.0f }, pw[4] = { 86.0f, 120.0f, 122.0f, 96.0f };
                for (int row = 0; row < modsys::kRows; ++row)
                    for (int part = 0; part < 4; ++part)
                    {
                        Ctl* c = matCtl[row][part];
                        const float x0 = (float) d.getX() + 8.0f + (float) (row / 8) * 440.0f, y0 = (float) d.getY() + (float) kHead + 3.0f + (float) (row % 8) * 22.0f;
                        if (c->sl) { c->sl->setTextBoxStyle (juce::Slider::TextBoxRight, false, juce::roundToInt (40.0f * zoom), juce::roundToInt (16.0f * zoom)); c->sl->setBounds (rect (x0 + px[part], y0, pw[part], 18.0f)); }
                        else { c->cb->getProperties().set ("fontScale", zoom * 0.92f); c->cb->setBounds (rect (x0 + px[part], y0, pw[part], 18.0f)); }
                    }
                (void) gMat;
            };
        }


        // ---- the PLAY page (0.3.126): how the notes are taken (poly / mono / legato, a limit on the voices, the glide, the range of the pitch wheel) and what the player feels
        //      (velocity, envelope times following the key, a little random tuning, drift). Every engine; the analog engine keeps its own copies of the touch dials on its panel.
        {
            const int gPlay = addGroup ("PLAY"), gTouch = addGroup ("TOUCH");
            groups[(size_t) gPlay].page = 3; groups[(size_t) gTouch].page = 3; groups[(size_t) gTouch].hide |= 16;
            combo (gPlay, { "Poly", "Mono", "Legato" }, im (&I::playMode));
            tip ("Poly: every note is a voice of its own (a tracker lane plays one note at a time anyway; this matters for the keyboard and for several note columns). Mono: a new note cuts the notes of this instrument that are still held. Legato: like mono, and a note that starts while another is held does not start over: the held voice takes the new pitch (with the Glide) and its envelopes carry on.");
            combo (gPlay, { "Glide always", "Glide legato" }, im (&I::glideMode));
            tip ("Always: every note slides in from the pitch of the last note of the track (when Glide is above 0). Legato only: only a note that starts while the last one is still held slides; after a gap the pitch jumps.");
            knob (gPlay, "Glide", 0, 1, 0.001, 0.15, fm (&I::glide)); tip ("Portamento: the time a note takes to slide in from the previous note on the same track (seconds). 0 = no glide.");
            knob (gPlay, "Voices", 0, 16, 1, 0, im (&I::playVoices));
            tip ("At most this many notes of this instrument sound together; a new note makes the oldest held one end. Any = no limit.");
            if (auto* sl = ctls.back()->sl.get()) { sl->textFromValueFunction = [] (double v) { return v < 0.5 ? juce::String ("Any") : juce::String (juce::roundToInt (v)); }; sl->valueFromTextFunction = [] (const juce::String& t) { return t.containsAnyOf ("0123456789") ? (double) t.getIntValue() : 0.0; }; sl->updateText(); }
            combo (gPlay, { "MPE on", "MPE off" }, im (&I::mpeOff));
            tip ("MPE on: an MPE controller (Seaboard, LinnStrument, Osmose ...) moves every note of this instrument with its own pitch bend, pressure and slide (as set in Configuration > MIDI). MPE off: the instrument ignores that expression and plays plain notes; the pitch wheel still bends them.");
            knob (gPlay, "Bend", 0, 48, 1, 0, fm (&I::bendRange));
            tip ("The range of the pitch wheel of your keyboard for this instrument, in semitones (12 = an octave up and down). Config = the range set in Configuration > MIDI.");
            if (auto* sl = ctls.back()->sl.get()) { sl->textFromValueFunction = [] (double v) { return v < 0.5 ? juce::String ("Config") : juce::String (juce::roundToInt (v)) + " st"; }; sl->valueFromTextFunction = [] (const juce::String& t) { return t.containsAnyOf ("0123456789") ? (double) t.getIntValue() : 0.0; }; sl->updateText(); }

            combo (gPlay, { "Oversample off", "Oversample 2x", "Oversample 4x" }, im (&I::overs));
            tip ("Renders every voice of this instrument at 2 or 4 times the sample rate and filters it back down: strong FM, ring modulation, sync, wavefolding and drive sound less harsh on high notes. Costs about 2 or 4 times the processor power.");
            knob (gTouch, "Velocity", 0, 1, 0.01, 0, fm (&I::ampVel)); tip ("How much the note volume sets the loudness: 1 = fully, 0 = every note equally loud");
            knob (gTouch, "Env key", -1, 1, 0.01, 0, fm (&I::envKey)); tip ("Envelope times follow the key: positive = high notes shorter, low notes longer (1 = an octave up halves the times)");
            knob (gTouch, "Rand tune", 0, 100, 0.5, 0, fm (&I::detuneRand)); tip ("Every note is tuned a random amount off, up to this many cents (an analogue synth that never stays in tune)");
            knob (gTouch, "Drift", 0, 1, 0.01, 0, fm (&I::drift)); tip ("Slow random pitch wander per voice, like an analogue oscillator");
        }

        // ---- the FX page (0.3.126): four effects inside the synth, in a row, on the sound of this instrument only (before the effects of the track). Every slot is a compact
        //      effect panel (FxPanel.h, 0.3.162). The controls behind it (type, bypass, one for every parameter) are never shown: they carry the values for undo / redo.
        {
            std::vector<juce::String> names;
            for (int t = 0; t < kNumEffects; ++t) names.push_back (t == 0 ? juce::String ("None") : juce::String (effectDef (t).name));
            for (int s = 0; s < Instrument::kSynFx; ++s)
            {
                const int g = addGroup ("FX " + juce::String (s + 1));
                groups[(size_t) g].page = 2; groups[(size_t) g].fixedW = FxPanel::kSmallW; groups[(size_t) g].fixedH = FxPanel::kSmallH; groups[(size_t) g].breakBefore = s == 2; groups[(size_t) g].bare = true;
                combo (g, names, Fns { [s] (const I& i) { return (float) i.fxType[s]; },
                                       [s] (I& i, float v)
                                       {
                                           const int t = juce::jlimit (0, kNumEffects - 1, (int) std::lround (v));
                                           if (t == i.fxType[s]) return;
                                           i.fxType[s] = t;   // (another effect: its own default values)
                                           const auto& d = effectDef (t);
                                           for (int k = 0; k < kMaxFxParams; ++k) i.fxP[s][k] = k < d.numParams ? d.params[k].def : 0.0f;
                                       } });
                ctls.back()->reflow = true; ctls.back()->fxSlot = s; ctls.back()->vis = [] { return false; };
                fxTypeCtl[s] = ctls.back().get();
                combo (g, { "On", "Bypass" }, Fns { [s] (const I& i) { return (float) i.fxBypass[s]; }, [s] (I& i, float v) { i.fxBypass[s] = v > 0.5f ? 1 : 0; } });
                ctls.back()->vis = [] { return false; };
                fxBypassCtl[s] = ctls.back().get();
                for (int k = 0; k < kMaxFxParams; ++k)
                {
                    knob (g, "-", 0, 1, 0.001, 0, Fns { [s, k] (const I& i) { return fxNorm (i, s, k); }, [s, k] (I& i, float v) { fxSetNorm (i, s, k, v); } });
                    ctls.back()->vis = [] { return false; };
                    fxCtl[s][k] = ctls.back().get();
                }
                makeFxSlot (g, s);
            }
        }
        for (auto& c : ctls)   // the effects and the way notes are taken belong to the whole synth, not to one layer
        {
            const auto& gn = groups[(size_t) c->group].name;
            if (gn.startsWith ("FX ")) c->host = true;
            else if (gn == "PLAY" && c->get)
            {
                Instrument probe; probe.playMode = 0; probe.playVoices = 0; probe.bendRange = 0.0f; probe.overs = 0;
                const float before = c->get (probe);
                probe.playMode = 1; probe.playVoices = 3; probe.bendRange = 5.0f; probe.overs = 2;
                c->host = c->get (probe) != before;
            }
        }

        // ---- the analog engine (engine 4): a front panel of its own (coloured sections at fixed places, scaled to the width of the page);
        //      the classic groups are hidden then (bit 16) and the analog controls are hidden with the other engines
        {
            vaDefaults = true;   // double-click on a knob goes back to the init sound
            auto va = [this] (const char* key) -> Fns
            {
                lastVaKey = key;
                const VaKey* k = vaFindKey (key);
                return { [k] (const I& i) { return k->get (i); }, [k] (I& i, float v) { k->set (i, v); } };
            };
            using Sel = vaui::Selector;
            vaFirstGroup = (int) groups.size();
            const int gHdr = addGroup ("ANALOG"), gBody = addGroup ("PANEL");
            groups[(size_t) gHdr].hide = 0b01111; groups[(size_t) gBody].hide = 0b01111;   // only with the analog engine

            // the header: engine, init, previous / next preset (the bank and voice boxes are made below)
            combo (gHdr, { "Classic", "Wavetable", "Granular", "Additive", "VA Synth" }, im (&I::engine));
            ctls.back()->relayout = true; vaEngineCtl = ctls.back().get();
            tip ("The sound engine of this instrument, top right on every page. Choosing one gives the default sound of that engine (undo brings the old one back). Classic: the waveform of OSC 1. Wavetable: a table of 16 waveforms you can move through. Granular: a cloud of short grains cut from a sample or a built-in texture. Additive: up to 64 sine partials, each one doubled and detuned. Analog VA: the virtual-analog voice with its own page, 200 factory presets and the AN1x banks you import. Every other engine has 200 factory presets too (ten or more of them crazy ones). Layers are added in the rack at the left. Oscillator 2, sub, noise, filter, LFO and envelopes work with every engine except the analog one.");
            button (gHdr, "INIT VOICE", [this] { applyVaPreset (-1); }); vaInitCtl = ctls.back().get();
            tip ("Back to the default sound of the analog engine: one saw through the ladder filter, everything else on its default. Undo brings the old sound back.");
            button (gHdr, "<", [this] { stepVaPreset (-1); }); vaPrevCtl = ctls.back().get(); tip ("The previous preset");
            button (gHdr, ">", [this] { stepVaPreset (1); }); vaNextCtl = ctls.back().get(); tip ("The next preset");
            button (gHdr, "IMPORT...", [this] { importVaPresets(); }); vaImportCtl = ctls.back().get();
            tip ("Import presets from Yamaha AN1x voice banks (.syx files, several at once). Every voice is translated to the controls of this engine and added to a new USER bank, set to the loudness of the factory sounds. The presets stay after you quit; DELETE removes them again.");
            button (gHdr, "DELETE...", [this] { showVaDeleteMenu(); }); vaDeleteCtl = ctls.back().get();
            tip ("Delete the preset that is shown in the Voice box, or the whole bank, when it is one you imported (a USER bank). The factory presets cannot be deleted.");

            const float KW = vaui::kKnobW;
            auto panel = [this] (const char* name, int st, float x, float y, float w, float h) { vaPanels.push_back ({ name, st, { x, y, w, h } }); return (int) vaPanels.size() - 1; };
            // the control just made goes to (rx, ry) inside the body of panel pn (design units)
            auto put = [this] (int pn, float rx, float ry, float w, float h)
            {
                auto& c = *ctls.back(); const auto& p = vaPanels[(size_t) pn];
                c.vkey = lastVaKey; lastVaKey = {};
                c.cell = { p.r.getX() + 8.0f + rx, p.r.getY() + vaui::kTitleH + vaui::kPadY + ry, w, h };
                c.style = p.style; applyVaStyle (c);
            };
            auto colX = [this, KW] (int pn, int i, int n) { return ((vaPanels[(size_t) pn].r.getWidth() - 16.0f) - (float) n * KW) * 0.5f + (float) i * KW; };
            auto kn = [&] (int pn, int i, int n, float ry, const char* name, double lo, double hi, double step, double skew, const char* key, const char* tp)
            {
                knob (gBody, name, lo, hi, step, skew, va (key));
                put (pn, colX (pn, i, n), ry, KW, vaui::kKnobH);
                if (tp != nullptr) tip (tp);
            };
            auto sl = [&] (int pn, float rx, float ry, float w, float h, std::vector<juce::String> items, Fns f, Sel::Glyph gl, bool vert, const char* tp)
            {
                selector (gBody, std::move (items), f, gl, vert);
                put (pn, rx, ry, w, h);
                if (tp != nullptr) tip (tp);
            };
            auto cbx = [&] (int pn, float rx, float ry, float w, float h, const std::vector<juce::String>& items, Fns f, const char* tp)
            {
                combo (gBody, items, f);
                put (pn, rx, ry, w, h);
                if (tp != nullptr) tip (tp);
            };

            // 0.3.194: the page follows the signal chain from left to right: 1 source (oscillators, sync / FM, sub / noise, unison, character, mixer), 2 filter, 3 drive and output,
            // 4 amplifier; the modulators stand in a band of their own under it. The strip above names the stages.
            auto knAt = [&] (int pn, float rx, float ry, const char* name, double lo, double hi, double step, double skew, const char* key, const char* tp)
            {
                knob (gBody, name, lo, hi, step, skew, va (key));
                put (pn, rx, ry, KW, vaui::kKnobH);
                if (tp != nullptr) tip (tp);
            };
            vaStripRect = { 0.0f, 0.0f, vaui::kDesignW, 30.0f };
            const int pO1 = panel ("OSC 1", 0, 0, 36, 152, 250), pO2 = panel ("OSC 2", 0, 160, 36, 152, 250), pSf = panel ("SYNC / FM", 0, 0, 292, 312, 128),
                      pSn = panel ("SUB / NOISE", 0, 320, 36, 220, 112), pUn = panel ("UNISON", 0, 320, 154, 220, 146), pCh = panel ("CHARACTER", 3, 320, 306, 220, 114),
                      pMx = panel ("MIXER", 0, 548, 36, 84, 384),
                      pFl = panel ("FILTER / ENVELOPE", 1, 644, 36, 356, 250), pLcd = panel ("FILTER RESPONSE", 4, 1008, 36, 352, 250), pF2 = panel ("FILTER 2", 1, 644, 292, 716, 128),
                      pOu = panel ("OUTPUT", 3, 1372, 36, 358, 128), pAm = panel ("AMP ENVELOPE", 2, 1372, 170, 358, 250),
                      pPt = panel ("PITCH ENVELOPE", 5, 478, 428, 288, 114), pL1 = panel ("LFO 1", 5, 774, 428, 508, 114), pL2 = panel ("LFO 2", 5, 1290, 428, 440, 114);
            (void) pLcd;
            vaPanels[(size_t) pOu].title = "DRIVE / OUTPUT";
            vaFlowRect = { 0.0f, 428.0f, 470.0f, 114.0f };   // (which modulators are at work)
            const std::vector<juce::String> w5 { "Sine", "Triangle", "Saw", "Square", "Noise" }, w4 { "Sine", "Triangle", "Saw", "Square" };

            // ---- 1 source
            kn (pO1, 0, 2, 0, "OCTAVE", -3, 3, 1, 0, "oct", "Octave of oscillator 1");
            kn (pO1, 1, 2, 0, "SEMI", -24, 24, 1, 0, "semi1", "Transpose oscillator 1 in semitones");
            sl (pO1, 0, 92, 136, 26, w5, va ("wave"), Sel::Wave, false, "Waveform of oscillator 1: sine, triangle, saw, square, noise. The saw, square and triangle are band-limited, so they stay clean up the keyboard.");
            kn (pO1, 0, 2, 122, "FINE", -100, 100, 1, 0, "fine1", "Fine tune of oscillator 1 in cents");
            kn (pO1, 1, 2, 122, "PULSE W.", 0.05, 0.95, 0.01, 0, "pw", "Pulse width of the Square wave (an LFO can sweep it: pulse-width modulation). Only active when oscillator 1 is a Square wave.");
            vaPw1Ctl = ctls.back().get();

            kn (pO2, 0, 2, 0, "SEMI", -24, 24, 1, 0, "semi2", "Transpose oscillator 2 in semitones (with sync or ring modulation: sweep it)");
            kn (pO2, 1, 2, 0, "FINE", -100, 100, 0.5, 0, "fine2", "Detune of oscillator 2 in cents: a few cents against oscillator 1 give the classic thick two-oscillator sound");
            sl (pO2, 0, 92, 136, 26, w5, va ("wave2"), Sel::Wave, false, "Waveform of oscillator 2");
            kn (pO2, 0, 2, 122, "PULSE W.", 0.05, 0.95, 0.01, 0, "pw2", "Pulse width of oscillator 2 (only active when it is a Square wave)");
            vaPw2Ctl = ctls.back().get();

            kn (pSf, 0, 4, 0, "SYNC PITCH", -48, 48, 0.5, 0, "pe2", "The pitch envelope on oscillator 2 only (semitones): sweeps the sync or the ring modulation. The Time knob of PITCH sets how fast it falls.");
            kn (pSf, 1, 4, 0, "FM DEPTH", 0, 1, 0.01, 0, "fm", "Oscillator 2 frequency-modulates oscillator 1 (linear FM): metallic, bell and electric-piano sounds");
            kn (pSf, 2, 4, 0, "FM ENV", -1, 1, 0.01, 0, "fmenv", "The FM amount sweeps with the filter envelope: positive = a bright, fast attack");
            sl (pSf, 224, 6, 72, 78, { "MIX", "RING", "SYNC" }, va ("o2m"), Sel::Text, true,
                "What oscillator 2 does. Mix: it sounds with oscillator 1. Ring: it is multiplied with oscillator 1 (bells, metal). Sync: oscillator 1 restarts at every cycle of oscillator 2 - the classic sync sweep when you move SEMI or SYNC PITCH.");

            sl (pSn, 0, 0, 204, 26, w4, va ("subw"), Sel::Wave, false, "Waveform of the sub oscillator");
            sl (pSn, 0, 29, 204, 26, { "-1 OCT", "-2 OCT" }, { [] (const I& i) { return (float) (i.subOct - 1); }, [] (I& i, float v) { i.subOct = 1 + (int) std::lround (v); } }, Sel::Text, false, "How many octaves below the note the sub oscillator plays");
            ctls.back()->vkey = "subo";
            sl (pSn, 0, 58, 204, 26, { "WHITE", "PINK", "BROWN", "BLUE" }, va ("nc"), Sel::Text, false, "Colour of the noise: white = hiss, pink = softer, brown = rumble, blue = very bright");

            sl (pUn, 0, 0, 204, 26, { "OFF", "+ OCT", "+ 5TH", "- OCT" }, va ("ust"), Sel::Text, false, "Unison stack: every other unison voice plays an octave higher, an octave and a fifth higher, or an octave lower (needs 2 or more voices)");
            kn (pUn, 0, 3, 30, "VOICES", 1, 8, 1, 0, "uv", "Unison voices on both oscillators (up to 8): a fat supersaw or a gentle ensemble");
            kn (pUn, 1, 3, 30, "DETUNE", 0, 100, 0.5, 0, "ud", "How far the unison voices are detuned, in cents");
            kn (pUn, 2, 3, 30, "SPREAD", 0, 1, 0.01, 0, "us", "Stereo spread of the unison voices");

            sl (pCh, 0, 17, 66, 56, { "SAME START", "FREE RUN" }, va ("free"), Sel::Text, true, "Same start: every note starts the oscillators at the same phase (a steady attack). Free run: every note starts somewhere else, like free-running analog oscillators.");
            knAt (pCh, 68, 0, "DRIFT", 0, 1, 0.01, 0, "drift", "Slow random wandering of the pitch of every oscillator, like warm analog oscillators");
            knAt (pCh, 136, 0, "TOLERANCE", 0, 1, 0.01, 0, "tol", "Every note is built from slightly different parts: tuning, cutoff, resonance, level and pulse width differ a little from note to note");

            kn (pMx, 0, 1, 0, "OSC 1", 0, 1, 0.01, 0, "lvl1", "Level of oscillator 1 in the mix (0 = silent: use oscillator 2, the sub or the noise alone)");
            kn (pMx, 0, 1, 90, "OSC 2", 0, 1, 0.01, 0, "mix2", "How much of oscillator 2 you hear (in ring mode: how much of the ring sound)");
            kn (pMx, 0, 1, 180, "SUB", 0, 1, 0.01, 0, "sub", "The sub oscillator, one or two octaves below the note (waveform and octave in SUB / NOISE)");
            kn (pMx, 0, 1, 270, "NOISE", 0, 1, 0.01, 0, "noise", "Noise (colour in SUB / NOISE)");

            // ---- 2 filter
            kn (pFl, 0, 5, 0, "CUTOFF", 20, 20000, 1, 1000, "cut", nullptr);
            kn (pFl, 1, 5, 0, "RESO", 0, 1, 0.01, 0, "res", "Resonance. The ladder filter rings and starts to self-oscillate at the top.");
            kn (pFl, 2, 5, 0, "DRIVE", 0, 1, 0.01, 0, "fdrv", "Saturation inside the filter: thicker and rounder, a little dirtier");
            kn (pFl, 3, 5, 0, "KEY", 0, 1.5, 0.01, 0, "fkey", "The cutoff follows the key: 1 = every note keeps the same brightness");
            kn (pFl, 4, 5, 0, "VEL", -1, 1, 0.01, 0, "fvel", "The cutoff follows the note volume: loud notes brighter (positive) or darker (negative)");
            sl (pFl, 0, 92, 340, 26, { "LP 24", "LP 18", "LP 12", "HP", "BP", "NOTCH", "OFF" }, va ("flt"), Sel::Text, false,
                "Filter 1. LP 24 and LP 18 are the saturating transistor-ladder low-pass filters (the classic analog bass and lead sound: they ring when the resonance is pushed). LP 12, HP, BP and NOTCH are state-variable filters.");
            kn (pFl, 0, 5, 122, "DEPTH", -1, 1, 0.01, 0, "fenv", "How far the filter envelope opens (up to 6 octaves) or closes (negative) the cutoff");
            kn (pFl, 1, 5, 122, "ATTACK", 0, 4, 0.001, 0.4, "fatk", "Filter envelope: attack time");
            kn (pFl, 2, 5, 122, "DECAY", 0.005, 6, 0.001, 0.4, "fdec", "Filter envelope: decay time");
            kn (pFl, 3, 5, 122, "SUSTAIN", 0, 1, 0.01, 0, "fsus", "Filter envelope: sustain level");
            kn (pFl, 4, 5, 122, "RELEASE", 0.005, 6, 0.001, 0.5, "frel", "Filter envelope: release time");

            knAt (pF2, 100, 0, "OFFSET", -4, 4, 0.05, 0, "f2o", "Cutoff of filter 2 in octaves above (or below) filter 1: it follows the cutoff knob and the filter envelope");
            knAt (pF2, 168, 0, "RESO 2", 0, 1, 0.01, 0, "r2", nullptr);
            sl (pF2, 260, 10, 340, 26, { "OFF", "LP 12", "HP 12", "BP" }, va ("f2"), Sel::Text, false, "A second filter after (or beside) filter 1: a band-pass made of a low-pass and a high-pass, vowels, a thinner sound");
            sl (pF2, 260, 46, 340, 26, { "SERIAL", "PARALLEL" }, va ("f2m"), Sel::Text, false, "Serial: the sound goes through filter 1 and then filter 2. Parallel: both filters hear the oscillators and their outputs are added.");

            // ---- 3 drive and output (in the order of the sound: drive, tilt, width, chorus)
            knAt (pOu, 0, 0, "DRIVE", 0, 1, 0.01, 0, "drive", "Distortion after the filters (the box beside it chooses how)");
            sl (pOu, 69, 2, 64, 88, { "SOFT", "CLIP", "FOLD", "TUBE" }, va ("drvm"), Sel::Text, true, "How Drive distorts: soft saturation, hard clipping, wavefolding or an asymmetric tube sound");
            knAt (pOu, 136, 0, "TILT", -1, 1, 0.01, 0, "tilt", "Tone tilt: negative = darker, positive = brighter");
            knAt (pOu, 204, 0, "WIDTH", 0, 2, 0.01, 0, "width", "Stereo width: 0 = mono, 1 = as it is, 2 = wider");
            knAt (pOu, 272, 0, "CHORUS", 0, 1, 0.01, 0, "chorus", "An ensemble chorus inside every voice: wide and shimmering");

            // ---- 4 amplifier
            kn (pAm, 0, 4, 10, "ATTACK", 0, 4, 0.001, 0.4, "a", "Amplifier envelope: attack time. The envelopes bend towards their targets like analogue ones.");
            kn (pAm, 1, 4, 10, "DECAY", 0.001, 6, 0.001, 0.5, "d", "Amplifier envelope: decay time");
            kn (pAm, 2, 4, 10, "SUSTAIN", 0, 1, 0.01, 0, "s", "Amplifier envelope: sustain level");
            kn (pAm, 3, 4, 10, "RELEASE", 0.002, 6, 0.001, 0.5, "r", "Amplifier envelope: release time");
            kn (pAm, 0, 3, 124, "GAIN", 0, 1.5, 0.01, 0, "gain", "Loudness of the instrument");
            kn (pAm, 1, 3, 124, "VELOCITY", 0, 1, 0.01, 0, "avel", "How much the note volume sets the loudness: 1 = fully, 0 = every note equally loud");
            kn (pAm, 2, 3, 124, "ENV KEY", -1, 1, 0.01, 0, "ekey", "Envelope times follow the key: positive = high notes shorter, low notes longer");

            // ---- modulation
            kn (pPt, 0, 4, 0, "ENV", -48, 48, 0.5, 0, "pe", "Pitch envelope (semitones): the note starts this far away and falls to its pitch");
            kn (pPt, 1, 4, 0, "TIME", 0.005, 10, 0.001, 0.1, "pt", "How long the pitch envelope takes (seconds)");
            kn (pPt, 2, 4, 0, "GLIDE", 0, 1, 0.001, 0.15, "glide", "Portamento: every note slides in from the previous note on the same track (seconds)");
            kn (pPt, 3, 4, 0, "RAND TUNE", 0, 100, 0.5, 0, "rtune", "Every note is tuned a random amount off, up to this many cents");

            cbx (pL1, 0, 6, 280, 24, vaui::lfo1Targets(), va ("l1t"), "What LFO 1 moves"); ctls.back()->name = "Target";
            sl (pL1, 0, 40, 280, 26, { "Sine", "Triangle", "Square", "Random", "Saw up", "Saw down", "Smooth random" }, va ("l1s"), Sel::Lfo, false, "Shape of LFO 1: sine, triangle, square, random steps, saw up, saw down, smooth random");
            knAt (pL1, 288, 0, "RATE", 0.05, 30, 0.01, 3, "l1r", "Speed of LFO 1 (Hz)");
            knAt (pL1, 356, 0, "DEPTH", 0, 1, 0.01, 0, "l1d", "How strongly LFO 1 moves its target");
            knAt (pL1, 424, 0, "FADE", 0, 5, 0.01, 1, "lfade", "Both LFOs fade in over this many seconds after the note starts (vibrato that arrives late)");

            cbx (pL2, 0, 6, 280, 24, vaui::lfo2Targets(), va ("l2t"), "What LFO 2 moves"); ctls.back()->name = "Target";
            sl (pL2, 0, 40, 280, 26, { "Sine", "Triangle", "Square", "Random", "Saw up", "Saw down", "Smooth random" }, va ("l2s"), Sel::Lfo, false, "Shape of LFO 2");
            knAt (pL2, 288, 0, "RATE", 0.01, 30, 0.01, 2, "l2r", "Speed of LFO 2 (Hz)");
            knAt (pL2, 356, 0, "DEPTH", 0, 1, 0.01, 0, "l2d", "How strongly LFO 2 moves its target");

            // the classic groups do nothing with the analog engine: its own page above carries every control
            for (int g : { gOsc1, gOsc2, gSub, gUni, gFlt, gLfo, gPit, gAmp, gFat, gFm, gLfo2, gChr, gDrv, gFp, gOut }) groups[(size_t) g].hide |= 16;
            vaDefaults = false;

            // 0.3.133: the groups of the other engines are coloured like the panels of the analog page: the filters in the second colour, the amp on the raised plane,
            // the character groups and the source group of an engine (wavetable, additive, granular) in the instrument colour; the rest stays slate
            for (size_t gi = 0; gi < groups.size() && (int) gi < vaFirstGroup; ++gi)
            {
                auto& gr = groups[gi];
                const juce::String key = gr.name;
                gr.style = key.startsWith ("FILTER") ? 1 : key.startsWith ("AMP") || key == "ENV SHAPE" ? 2 : (key == "FATTEN" || key == "CHARACTER" || key == "DRIVE" || key == "OUTPUT" || key == "FX SEND" || gr.lead) ? 3 : (key.startsWith ("LFO") || key.startsWith ("PITCH") || key.startsWith ("ENV") || key.contains ("MOTION") || key.startsWith ("MATRIX") || key.startsWith ("MOD")) ? synfx::kMotion : 0;
            }
            for (auto& c : ctls)
                if (c->group >= 0 && c->group < vaFirstGroup && c->style >= 0 && ! c->bar && groups[(size_t) c->group].style != 0) { c->style = groups[(size_t) c->group].style; applyVaStyle (*c); }

            // the bank / voice boxes of the header: the sixteen factory banks, the imported AN1x banks, and the banks the user imported
            vaUserEnsureLoaded();
            for (int c = 0; c < vaNumCategories(); ++c) vaBank.addItem (vaCategoryName (c), c + 1);
            vaBank.onChange = [this] { fillVoiceCombo (vaBank.getSelectedItemIndex()); vaVoice.setText ("choose a voice...", juce::dontSendNotification); };
            vaVoice.onChange = [this] { const int id = vaVoice.getSelectedId(); if (id >= 101) applyVaPreset (id - 101); };
            for (auto* cb : { &vaBank, &vaVoice })
            {
                cb->setWantsKeyboardFocus (false);
                styleVaCombo (*cb, vaui::style (0));
                addChildComponent (*cb);
            }
            vaBank.setTooltip ("The bank of presets: sixteen factory banks (200 presets), then the USER banks you imported (IMPORT...)");
            vaVoice.setTooltip ("The preset: replaces every analog control of this instrument and names it. Undo brings the old sound back.");
        }

        vaEndGroup = (int) groups.size();



        for (auto* b : { &undoBtn, &redoBtn }) { b->setWantsKeyboardFocus (false); addAndMakeVisible (*b); }   // (the sample page takes them to its bottom strip)
        undoBtn.setButtonText ("Undo"); undoBtn.setTooltip ("Undo the last change to this synth (Ctrl+Z)");
        redoBtn.setButtonText ("Redo"); redoBtn.setTooltip ("Redo (Ctrl+Y)");
        undoBtn.onClick = [this] { undo(); };
        redoBtn.onClick = [this] { redo(); };

        // the page buttons of the left rail (0.3.126), by page: 0 SOUND (the sound controls of the engine), 1 MOD (modulation: envelopes, LFOs, the matrix), 2 FX (the effects inside the synth),
        // 3 PLAY (mono / legato, glide, bend range, touch). On the rail they stand in the order PLAY, SOUND, MOD, FX.
        for (int i = 0; i < kPages; ++i)
        {
            auto& b = pageBtn[i];
            b.setButtonText (i == 0 ? "SOUND" : i == 1 ? "MOD" : i == 2 ? "FX" : "PLAY");
            b.getProperties().set ("tab", true);
            b.setClickingTogglesState (false);
            b.setWantsKeyboardFocus (false);
            b.setToggleState (i == curPage, juce::dontSendNotification);
            b.onClick = [this, i] { setPage (i); };
            b.setTooltip (i == 0 ? "The sound controls of this engine"
                        : i == 1 ? "Modulation: three free envelopes, five LFOs (two of them with a curve you draw), and the matrix that joins every source to the controls it moves (the four macros are on this rail)"
                        : i == 2 ? "Effects inside the synth: four slots (filter, delay, reverb, chorus, distortion, compressor, DividedTime, limiter) on the sound of this instrument"
                                 : "How the notes are played: poly, mono or legato, the glide, a limit on the voices, the range of the pitch wheel, velocity and tuning feel");
            addChildComponent (b);
        }
        refreshPageColours();
        initLayoutEditor();
        setupPresetRow();
        setLookAndFeel (&skinLook);   // (0.3.163: buttons, boxes and menus of the synth pages in the colours of the effect panels)
    }

    std::function<void()> onChanged;
    std::function<void()> onLayout;      // the set of visible groups changed: the owner gives the panel its new height
    std::function<void()> onImportWt;    // the Import button of the wavetable engine
    std::function<void()> onRenamed;     // a preset gave the instrument a new name
    std::function<void()> onLoadGrain;   // the Load sample button of the granular engine
    void relayout() { layout (getWidth(), true); repaint(); }
    void setAdvanced (bool) {}   // (the synth page always shows every group since 0.3.121: there is no Advanced button any more)

    void setInstrument (int i)
    {
        if (i != selected) layerSel = 0;
        selected = i;
        refresh();
    }

    // ---- automation of the dials (0.3.205): right-click a dial; the dials that a lane of the pattern drives are marked and follow the lane
    std::function<void (int inst, int param, float norm)> onAutomate;   // (the owner shows the automation page with a lane for the setting)
    struct Ctl;
    std::vector<Ctl*> autoCtls;
    int autoTick = 0;
    bool laneExists (int param) const
    {
        for (auto& pat : song.patterns) for (auto& l : pat.lanes) if (l.track == kInstrumentTrack && l.param == param && ! l.points.empty()) return true;
        return false;
    }
    void refreshAutoMarks()
    {
        for (auto* c : autoCtls) if (c->sl) { c->sl->getProperties().set ("auto", false); c->sl->repaint(); }
        autoCtls.clear();
        if (hostInst() == nullptr) return;
        static const Instrument base;
        std::set<int> params;
        const int lay = layers::isStack (*hostInst()) ? layers::valid (*hostInst(), layerSel) : -1;   // (0.3.248: the lanes of the shown layer of a stack)
        for (auto& pat : song.patterns) for (auto& l : pat.lanes)
            if (l.track == kInstrumentTrack && ! l.points.empty() && isSynAutoParam (l.track, l.param))
            { const auto d = synAutoDecode (l.param); if (d.inst == selected && d.layer == lay) params.insert (l.param); }
        for (int p : params)
        {
            const auto k = synAutoDecode (p);
            if (! k.ok) continue;
            for (float v : { k.hi, k.lo })
            {
                Instrument a; k.set (a, v);
                bool found = false;
                for (auto& c : ctls)
                    if (c->sl && c->get && ctlOn (*c) && std::abs (c->get (a) - c->get (base)) > 1.0e-6f)
                    { c->sl->getProperties().set ("auto", true); autoCtls.push_back (c.get()); c->sl->repaint(); found = true; break; }
                if (found) break;
            }
        }
    }
    void timerCallback() override
    {
        if (! isShowing() || hostInst() == nullptr) return;
        if (++autoTick % 12 == 1) refreshAutoMarks();
        if (autoTick % 3 == 0) updateModMarks();
        const auto* host = hostInst();
        for (auto* c : autoCtls)
        {
            if (c->sl == nullptr || c->sl->isMouseButtonDown()) continue;
            const float v = readCtl (*c, *host, layerSel);
            if (std::abs (c->sl->getValue() - v) > 1.0e-4 * (c->sl->getMaximum() - c->sl->getMinimum())) c->sl->setValue (v, juce::dontSendNotification);
        }
    }
    // 0.3.258: the place of a destination in the destination box of the matrix (the fixed ones, then every key of synKeys () and of vaKeys ()) and back
    static int dstToItem (int d)
    {
        if (d >= modsys::kDstVa && d < modsys::kDstKeyEnd && d - modsys::kDstVa < (int) vaKeys().size()) return modsys::DstCount + (int) synKeys().size() + d - modsys::kDstVa;
        if (d >= modsys::kDstKey && d < modsys::kDstVa && d - modsys::kDstKey < (int) synKeys().size()) return modsys::DstCount + d - modsys::kDstKey;
        return d >= 0 && d < modsys::DstCount ? d : 0;
    }
    static int itemToDst (int i)
    {
        const int ns = (int) synKeys().size(), nv = (int) vaKeys().size();
        if (i < 0) return 0;
        if (i < modsys::DstCount) return i;
        i -= modsys::DstCount;
        if (i < ns) return modsys::kDstKey + i;
        i -= ns;
        return i < nv ? modsys::kDstVa + i : 0;
    }
    // 0.3.210 (Lumen): what moves a setting. The rows of the matrix, LFO 1 and 2 and the filter envelope that are aimed at a dial or a slider show a ring (a bar on a slider row) in the
    // colour of modulation, from the value to how far the source moves it, and "LFO 1 +34 %" under its name. The ranges are a picture of what the amount does (not a measurement).
    struct ModAim { const char* grp; const char* name; float frac; float logBase; };
    static bool modAim (int dst, ModAim& a)
    {
        using namespace modsys;
        switch (dst)
        {
            case DstLevel: a = { "AMP", "Gain", 1.0f, 0 }; return true;
            case DstCut1: a = { "FILTER", "Cutoff", 0, 16.0f }; return true;
            case DstReso1: a = { "FILTER", "Reso", 0.5f, 0 }; return true;
            case DstDrive: a = { "DRIVE", "Drive", 0.5f, 0 }; return true;
            case DstWtPos: a = { "WAVETABLE", "Position", 0.5f, 0 }; return true;
            case DstWtWarp: a = { "WAVETABLE", "Warp", 1.0f, 0 }; return true;
            case DstGrPos: a = { "GRANULAR", "Position", 0.5f, 0 }; return true;
            case DstGrSize: a = { "GRANULAR", "Size", 0, 2.8f }; return true;
            case DstGrDens: a = { "GRANULAR", "Density", 0, 4.0f }; return true;
            case DstAdBright: a = { "ADDITIVE", "Bright", 0.5f, 0 }; return true;
            case DstAdMorph: a = { "ADD SPECTRUM B", "Morph", 0.5f, 0 }; return true;
            case DstAdPeak: a = { "ADD MOTION", "Peak", 0.5f, 0 }; return true;
            case DstFm: a = { "FM", "Amount", 0.5f, 0 }; return true;
            case DstPulse: a = { "OSC 1", "Pulse", 0.4f, 0 }; return true;
            case DstOsc2: a = { "OSC 2", "Mix", 0.5f, 0 }; return true;
            case DstSub: a = { "SUB / NOISE", "Sub", 0.5f, 0 }; return true;
            case DstNoise: a = { "SUB / NOISE", "Noise", 0.5f, 0 }; return true;
            case DstWtMixB: a = { "WT LAYER B", "Mix B", 1.0f, 0 }; return true;
            case DstWtPosB: a = { "WT LAYER B", "Pos B", 0.5f, 0 }; return true;
            default: return false;
        }
    }
    void updateModMarks()
    {
        if (! rowsMode()) return;
        struct Use { int dst; juce::String src; bool bipolar; float amt; };
        std::vector<Use> uses;
        {
            const juce::ScopedLock sl (song.lock);
            const auto* in = curInst();
            if (in == nullptr) return;
            for (int r = 0; r < Instrument::kMods; ++r)
                if (in->mmSrc[r] != 0 && in->mmDst[r] != 0 && std::abs (in->mmAmt[r]) > 0.001f)
                    uses.push_back ({ in->mmDst[r], modsys::srcName (in->mmSrc[r]), in->mmSrc[r] >= modsys::SrcLfo1 && in->mmSrc[r] <= modsys::SrcLfo5, in->mmAmt[r] });
            const int e = in->engine;
            if (in->lfoDepth > 0.001f)
            {
                int d = 0;
                switch (in->lfoTarget)
                {
                    case Instrument::LfoFilter: d = modsys::DstCut1; break;   case Instrument::LfoAmp: d = modsys::DstLevel; break;
                    case Instrument::LfoPulse: d = modsys::DstPulse; break;   case Instrument::LfoReso: d = modsys::DstReso1; break;
                    case Instrument::LfoDrive: d = modsys::DstDrive; break;   case Instrument::LfoMixB: d = modsys::DstWtMixB; break;
                    case Instrument::LfoPos: d = e == 2 ? modsys::DstGrPos : e == 3 ? modsys::DstAdBright : modsys::DstWtPos; break;
                    default: break;
                }
                if (d != 0) uses.push_back ({ d, "LFO 1", true, in->lfoDepth });
            }
            if (in->lfo2Depth > 0.001f)
            {
                static const int t2[11] = { 0, 0, modsys::DstCut1, modsys::DstLevel, 0, modsys::DstGrSize, modsys::DstGrDens, modsys::DstReso1, modsys::DstDrive, modsys::DstFm, modsys::DstWtMixB };
                int d = in->lfo2Target == 0 ? (e == 2 ? modsys::DstGrPos : e == 3 ? modsys::DstAdBright : modsys::DstWtPos) : t2[juce::jlimit (0, 10, in->lfo2Target)];
                if (d != 0) uses.push_back ({ d, "LFO 2", true, in->lfo2Depth });
            }
            if (std::abs (in->fltEnv) > 0.001f) uses.push_back ({ modsys::DstCut1, "Env", false, in->fltEnv });
        }
        for (auto& c : ctls)
        {
            if (! c->sl) continue;
            float lo = 0.0f, hi = 0.0f; juce::String txt; int n = 0;
            if (ctlOn (*c))
                for (const auto& u : uses)
                {
                    ModAim a;
                    if (modsys::isKeyDst (u.dst)) { if (ctlKeyDst (*c) != u.dst) continue; a = { "", "", 0.5f, 0.0f }; }   // (0.3.258: a setting moved by its key)
                    else if (! modAim (u.dst, a) || c->name != a.name || groups[(size_t) c->group].name != a.grp) continue;
                    const double v = c->sl->getValue();
                    const float p = (float) c->sl->valueToProportionOfLength (v);
                    float l, h;
                    if (a.logBase > 0.0f)
                    {
                        const double f = std::pow ((double) a.logBase, (double) std::abs (u.amt)), up = v * f, dn = v / f;
                        const float pu = (float) c->sl->valueToProportionOfLength (juce::jlimit (c->sl->getMinimum(), c->sl->getMaximum(), up)), pd = (float) c->sl->valueToProportionOfLength (juce::jlimit (c->sl->getMinimum(), c->sl->getMaximum(), dn));
                        if (u.bipolar) { l = pd; h = pu; } else if (u.amt > 0.0f) { l = p; h = pu; } else { l = pd; h = p; }
                    }
                    else
                    {
                        const float d = std::abs (u.amt) * a.frac;
                        if (u.bipolar) { l = p - d; h = p + d; } else if (u.amt > 0.0f) { l = p; h = p + d; } else { l = p - d; h = p; }
                    }
                    l = juce::jlimit (0.0f, 1.0f, l); h = juce::jlimit (0.0f, 1.0f, h);
                    if (n == 0) { lo = l; hi = h; txt = u.src + (u.amt >= 0.0f ? " +" : " -") + juce::String (juce::roundToInt (std::abs (u.amt) * 100.0f)) + "%"; }
                    else { lo = juce::jmin (lo, l); hi = juce::jmax (hi, h); txt = juce::String (n + 1) + " sources"; }
                    ++n;
                }
            bool ch = false;
            auto& pr = c->sl->getProperties();
            if (std::abs ((float) (double) pr.getWithDefault ("modLo", 0.0) - lo) > 0.001f || std::abs ((float) (double) pr.getWithDefault ("modHi", 0.0) - hi) > 0.001f || pr.getWithDefault ("modTxt", juce::String()).toString() != txt) ch = true;
            if (ch) { pr.set ("modLo", (double) lo); pr.set ("modHi", (double) hi); pr.set ("modTxt", txt); c->sl->repaint(); }
        }
    }
    // 0.3.210: connect a modulator to a setting from its own menu (right-click): a row of the matrix is made (amount 0.5) or taken away again
    void toggleMod (int src, int dst)
    {
        noteChange (nullptr);
        {
            const juce::ScopedLock sl (song.lock);
            editSound ([&] (Instrument& s)
            {
                for (int r = 0; r < Instrument::kMods; ++r)
                    if (s.mmSrc[r] == src && s.mmDst[r] == dst) { s.mmSrc[r] = 0; s.mmDst[r] = 0; s.mmAmt[r] = 0.0f; s.mmVia[r] = 0; return; }
                for (int r = 0; r < Instrument::kMods; ++r)
                    if (s.mmSrc[r] == 0 || s.mmDst[r] == 0) { s.mmSrc[r] = src; s.mmDst[r] = dst; s.mmAmt[r] = 0.5f; s.mmVia[r] = 0; return; }
            });
        }
        changed();
        auto* root = master != nullptr ? master : this;
        if (root->onChanged) root->onChanged();
        syncValues();
    }
    // 0.3.258: the matrix destination that moves the setting of a control by its key (0: the control is not such a setting)
    int ctlKeyDst (Ctl& c)
    {
        if (! c.get || c.host) return 0;   // (the effects of the synth and how it takes notes belong to the whole instrument, not to a sound)
        const bool pref = curEngine == 4;
        if (c.modKey == -2 || c.modKeyPref != pref) { bool va = false; c.modKey = synAutoFindKey (c.get, pref, va); c.modKeyVa = va; c.modKeyPref = pref; }
        return c.modKey < 0 ? 0 : (c.modKeyVa ? modsys::kDstVa : modsys::kDstKey) + c.modKey;
    }
    void showCtlMenu (Ctl& c)
    {
        auto* host = hostInst();
        if (host == nullptr || c.sl == nullptr) return;
        bool va = false;
        const int key = synAutoFindKey (c.get, curEngine == 4, va);
        const bool stack = layers::isStack (*host);
        const int param = key >= 0 ? synAutoParamId (selected, va, key, stack ? layers::valid (*host, layerSel) : -1) : 0;   // (0.3.248: a stack: the lane of the shown layer)
        const bool has = key >= 0 && laneExists (param);
        juce::PopupMenu m;
        m.addSectionHeader (c.name.isNotEmpty() ? c.name : juce::String ("Setting"));
        m.addItem (1, has ? "Edit the automation..." : "Automate this setting...", key >= 0);
        if (has) m.addItem (2, "Remove the automation (every pattern)");
        if (key >= 0) midilearn::add (m, 20, kInstrumentTrack, param);
        int dst = 0;
        const bool vaEng = curEngine == 4;   // (the analog engine reads only the rows that move a setting by its key)
        if (rowsMode() && c.sl != nullptr && ! vaEng)
            for (int d = 1; d < modsys::DstCount && dst == 0; ++d) { ModAim a; if (modAim (d, a) && c.name == a.name && groups[(size_t) c.group].name == a.grp) dst = d; }
        if (dst == 0 && key >= 0) dst = ctlKeyDst (c);   // 0.3.258: every other setting that can be automated
        if (dst != 0)
        {
            juce::PopupMenu mods;
            const auto* in = curInst();
            for (int sidx = 1; sidx < modsys::SrcCount; ++sidx)
            {
                if (vaEng && ! (sidx == modsys::SrcLfo1 || sidx == modsys::SrcLfo2 || sidx >= modsys::SrcVel)) continue;   // (its sources: its two LFOs, velocity, key, random, macros)
                bool on = false;
                if (in != nullptr) for (int r = 0; r < Instrument::kMods; ++r) if (in->mmSrc[r] == sidx && in->mmDst[r] == dst) on = true;
                mods.addItem (200 + sidx, modsys::srcName (sidx), true, on);
            }
            m.addSeparator();
            m.addSubMenu ("Modulate with (a ticked one is taken away again)", mods);
        }
        m.addSeparator();
        m.addItem (3, "Reset to the default value");
        if (key < 0) m.addItem (9, "This setting cannot be automated", false);
        auto* cp = &c;
        juce::Component::SafePointer<SynthPanel> self (this);
        m.showMenuAsync (juce::PopupMenu::Options(), [self, cp, param, key, has, dst] (int id)
        {
            if (self == nullptr || id <= 0) return;
            if (id > 200 && dst != 0) { self->toggleMod (id - 200, dst); return; }
            if (id == 20 || id == 21) { midilearn::chosen (id, 20, kInstrumentTrack, param); return; }
            auto* root = self->master != nullptr ? self->master : self.getComponent();
            if (id == 1 && key >= 0)
            {
                const auto k = synAutoDecode (param);
                const float n = k.ok ? valueToNorm (k.def, (float) cp->sl->getValue()) : 0.5f;
                if (root->onAutomate) root->onAutomate (self->selected, param, juce::jlimit (0.0f, 1.0f, n));
                self->refreshAutoMarks();
            }
            else if (id == 2 && has)
            {
                { const juce::ScopedLock sl (self->song.lock);
                  for (auto& pat : self->song.patterns)
                      pat.lanes.erase (std::remove_if (pat.lanes.begin(), pat.lanes.end(), [param] (const AutoLane& l) { return l.track == kInstrumentTrack && l.param == param; }), pat.lanes.end()); }
                self->refreshAutoMarks();
                if (root->onChanged) root->onChanged();
            }
            else if (id == 3) cp->sl->setValue (cp->sl->getDoubleClickReturnValue(), juce::sendNotificationSync);
        });
    }

    // every dial and box shows the value of the instrument (or of its chosen layer)
    void syncValues()
    {
        const auto* host = hostInst();
        if (host == nullptr) return;
        layerSel = layers::valid (*host, layerSel);
        { const int e = layers::sound (*host, layerSel).engine; curEngine = layers::isModel (e) ? e : juce::jlimit (0, 4, e); }
        syncFxPanels();
        for (auto& c : ctls)
        {
            if (! c->get) continue;
            const float v = readCtl (*c, *host, layerSel);
            if (c->sl) c->sl->setValue (v, juce::dontSendNotification);
            if (c->cb) c->cb->setSelectedItemIndex ((int) v, juce::dontSendNotification);
            if (c->sel) c->sel->setIndex ((int) v);
        }
        updateVaPwEnable(); updateModEnable(); updateModMarks();
        for (auto& cv : curves) if (cv != nullptr) cv->repaint();
    }

    void refresh()
    {
        if (hostInst() == nullptr) return;
        syncValues();
        if (popTile != 0) { repaint(); return; }   // (the pop-out has no preset bar and no history of its own)
        const auto& in = *curInst();
        if (curEngine == 4) syncVaCombos (in); else syncPresetRow (in);
        refreshPageButtons();
        lastState = captureState(); lastCtl = nullptr;
        updateUndoButtons();
        repaint();
    }

    // ---- layers: a synth is one sound or up to five. These are what the rack at the left does; each is one undo step.
    int layerIndex() const { return layerSel; }
    int instrumentIndex() const { return selected; }
    int modelShown() const { return curEngine; }
    void selectLayer (int k)
    {
        const auto* h = hostInst();
        if (h == nullptr || ! layers::isStack (*h) || ! layers::used (*h, k) || k == layerSel) return;
        layerSel = k;
        afterStructure (false);
    }
    // a new layer with the default sound of a model (0 - 4), or (model < 0) a copy of the shown layer; the slot, or -1 when the synth has five already
    int addLayer (int model)
    {
        const auto* h = hostInst();
        if (h == nullptr || h->type != Instrument::Synth || (layers::isStack (*h) && layers::count (*h) >= layers::kMax)) return -1;
        noteWhole (nullptr);
        int k = -1;
        {
            const juce::ScopedLock sl (song.lock);
            auto& in = song.instruments[(size_t) selected];
            std::shared_ptr<Instrument> snd = model >= 0 ? std::make_shared<Instrument> (defaultSynth (layers::isModel (model) ? model : juce::jlimit (0, 4, model)))
                                              : layers::isStack (in) ? std::make_shared<Instrument> (layers::sound (in, layerSel)) : layers::copyWithoutAudio (in);
            k = layers::add (in, *snd);
        }
        if (k >= 0) layerSel = k;
        afterStructure (false);
        return k;
    }
    bool removeLayer (int k)
    {
        const auto* h = hostInst();
        if (h == nullptr || ! layers::isStack (*h) || ! layers::used (*h, k) || layers::count (*h) <= 1) return false;
        noteWhole (nullptr);
        {
            const juce::ScopedLock sl (song.lock);
            auto& in = song.instruments[(size_t) selected];
            const bool shownOne = k == layerSel;
            layers::remove (in, k);
            if (shownOne) { layerSel = layers::first (in); for (int j = k - 1; j >= 0; --j) if (layers::used (in, j)) { layerSel = j; break; } }
            if (layers::collapse (in)) layerSel = 0;
        }
        afterStructure (false);
        return true;
    }
    // the mix of a layer: 0 level, 1 balance, 2 tuning (semitones), 3 effect send. One drag is one undo step.
    void setLayerMix (int k, int what, float v)
    {
        const auto* h = hostInst();
        if (h == nullptr || h->type != Instrument::Synth || what < 0 || what > 3) return;
        const bool was = layers::isStack (*h);
        v = what == 1 ? juce::jlimit (-1.0f, 1.0f, v) : what == 2 ? juce::jlimit (-24.0f, 24.0f, v) : juce::jlimit (0.0f, 1.0f, v);
        if (! was) { if (std::abs (v - (what == 1 || what == 2 ? 0.0f : 1.0f)) < 1.0e-6f) return; k = 0; }
        else if (! layers::used (*h, k)) return;
        noteWhole (&mixKey[juce::jlimit (0, layers::kMax - 1, k)][what]);
        {
            const juce::ScopedLock sl (song.lock);
            auto& in = song.instruments[(size_t) selected];
            layers::toStack (in);
            (what == 0 ? in.lyLevel : what == 1 ? in.lyPan : what == 2 ? in.lyTune : in.lySend)[k] = v;
        }
        if (! was) layerSel = 0;
        lastState = captureState();
        if (! was && onLayout) onLayout();   // (the preset bar says which layer it shows)
        if (onChanged) onChanged();
    }
    void setLayerOn (int k, bool on)
    {
        const auto* h = hostInst();
        if (h == nullptr || h->type != Instrument::Synth) return;
        const bool was = layers::isStack (*h);
        if (! was) { if (on) return; k = 0; }
        else if (! layers::used (*h, k) || (h->lyMode[k] != 0) == on) return;
        noteWhole (nullptr);
        {
            const juce::ScopedLock sl (song.lock);
            auto& in = song.instruments[(size_t) selected];
            layers::toStack (in);
            in.lyMode[k] = on ? 1 : 0;
        }
        if (! was) layerSel = 0;
        lastState = captureState();
        if (onLayout) onLayout();
        if (onChanged) onChanged();
    }
    // solo: only this layer sounds; once more: all of them again
    void soloLayer (int k)
    {
        const auto* h = hostInst();
        if (h == nullptr || ! layers::isStack (*h) || ! layers::used (*h, k)) return;
        bool others = false;
        for (int j = 0; j < layers::kMax; ++j) if (j != k && layers::used (*h, j) && h->lyMode[j] != 0) others = true;
        const bool all = ! others && h->lyMode[k] != 0;
        noteWhole (nullptr);
        {
            const juce::ScopedLock sl (song.lock);
            auto& in = song.instruments[(size_t) selected];
            for (int j = 0; j < layers::kMax; ++j) if (layers::used (in, j)) in.lyMode[j] = all || j == k ? 1 : 0;
        }
        lastState = captureState();
        if (onChanged) onChanged();
    }
    // the presets of a whole stack of layers (engine 5): the factory ones, the user's, and saving the one that is shown
    void showStackMenu (juce::Component* anchor)
    {
        const auto* h = hostInst();
        if (h == nullptr) return;
        synUserEnsureLoaded();
        juce::PopupMenu m;
        for (const auto& bank : presetBanks (5))
        {
            juce::PopupMenu sub;
            if (bank == "USER") { for (int i : synUserOf (5)) sub.addItem (kUserId + i, synUser()[(size_t) i].name, true, synUser()[(size_t) i].name == h->name); }
            else for (int i : synFactoryOf (5)) if (bank == synFactory()[(size_t) i].bank) sub.addItem (kFactoryId + i, synFactory()[(size_t) i].name, true, juce::String (synFactory()[(size_t) i].name) == h->name);
            m.addSubMenu (bank, sub, sub.getNumItems() > 0);
        }
        m.addSeparator();
        m.addItem (1, "Save these layers as a preset...", layers::isStack (*h));
        juce::PopupMenu del;
        juce::StringArray mine;
        for (int i : synUserOf (5)) { mine.add (synUser()[(size_t) i].name); del.addItem (2 + mine.size() - 1, mine[mine.size() - 1]); }
        m.addSubMenu ("Delete one of your stack presets", del, ! mine.isEmpty());
        juce::Component::SafePointer<SynthPanel> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (anchor), [safe, mine] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            if (r == 1) safe->askSaveStack();
            else if (r >= kFactoryId) safe->applyPresetId (r);
            else if (r - 2 < mine.size()) safe->askDeleteStack (mine[r - 2]);
        });
    }
    void askDeleteStack (const juce::String& name)
    {
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Delete the preset", "Delete the stack preset \"" + name + "\"? This cannot be undone.", "Delete", "Cancel", this,
            juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<SynthPanel> (this), name] (int ok) { if (ok == 1 && safe != nullptr) safe->deleteStackPreset (name); }));
    }
    void deleteStackPreset (const juce::String& name)
    {
        for (int u : synUserOf (5))
            if (synUser()[(size_t) u].name == name) { synUser().erase (synUser().begin() + u); break; }
        synUserSave();
        if (const auto* in = curInst()) { rebuildPresetBanks (in->engine); syncPresetRow (*in); }
    }
    void askSaveStack()
    {
        const auto* h = hostInst();
        if (h == nullptr || ! layers::isStack (*h)) return;
        auto* w = new juce::AlertWindow ("Save the layers", "The name of the preset (a preset of the same name is replaced). It is kept in the USER bank of the stack presets.", juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", h->name.isEmpty() ? juce::String ("My layers") : h->name);
        w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<SynthPanel> (this), w] (int r) { if (r == 1 && safe != nullptr) safe->saveStackPreset (w->getTextEditorContents ("name")); }), true);
    }
    void saveStackPreset (const juce::String& name)
    {
        const auto* h = hostInst();
        if (h == nullptr || ! layers::isStack (*h) || name.trim().isEmpty()) return;
        synUserEnsureLoaded();
        const juce::String nm = name.trim().substring (0, 40);
        {
            const juce::ScopedLock sl (song.lock);
            auto& in = song.instruments[(size_t) selected];
            in.name = nm;
            synUserAdd (*layers::copyWithoutAudio (in), nm);
        }
        synUserSave();
        if (onRenamed) onRenamed();
        if (onChanged) onChanged();
    }

    // Undo / redo of the synth controls of the selected instrument (every knob and box of this panel; not the loaded grain sample).
    bool canUndo() const { return findState (undoStack) >= 0; }
    bool canRedo() const { return findState (redoStack) >= 0; }
    void undo() { stepHistory (undoStack, redoStack); }
    void redo() { stepHistory (redoStack, undoStack); }


    // The presets of the analog engine (200 factory + the imported AN1x ones): the bank and voice boxes of the header, and next / previous. A preset replaces every analog control and names the instrument (one undo step).
    void stepVaPreset (int d)
    {
        if (selected < 0 || selected >= (int) song.instruments.size()) return;
        const int cur = vaFindPreset (curInst()->name);
        std::vector<int> order;   // bank by bank, as the Bank / Voice boxes list them (the 200 factory presets are not stored in bank order)
        for (int i = 0; i < vaNumPresets(); ++i) order.push_back (i);
        std::stable_sort (order.begin(), order.end(), [] (int a, int b) { return vaPresetCategory (a) < vaPresetCategory (b); });
        const int n = (int) order.size(), pos = (int) (std::find (order.begin(), order.end(), cur) - order.begin());
        applyVaPreset (order[(size_t) (pos >= n ? (d > 0 ? 0 : n - 1) : (pos + d + n) % n)]);
    }

    void applyVaPreset (int k)   // k = -1: the init sound
    {
        if (hostInst() == nullptr) return;
        if (noteWhole (nullptr)) { undoStack.back().setName = true; undoStack.back().name = hostInst()->name; }   // undo brings the old name back too
        {
            const juce::ScopedLock sl (song.lock);
            editSound ([k] (Instrument& in)
            {
                if (k < 0)
                {
                    const Instrument init = vaInit();
                    for (const auto& key : vaKeys()) key.set (in, key.get (init));
                    in.envCurveA = in.envCurveD = in.envCurveR = 0.0f;
                    in.type = Instrument::Synth; in.engine = 4; in.name = init.name;
                }
                else vaApplyPreset (in, k);
            });
        }
        refresh();
        if (onLayout) onLayout();
        if (onChanged) onChanged();
        if (onRenamed) onRenamed();
    }

    // The Fatten button: the recipe of Fatten.h for the model of the shown sound (one undo step)
    void applyFatten()
    {
        if (hostInst() == nullptr) return;
        noteWhole (nullptr);
        {
            const juce::ScopedLock sl (song.lock);
            editSound ([] (Instrument& in) { fattenInstrument (in, 1.0f); });
        }
        refreshBoth();
        if (onChanged) onChanged();
    }

    // Ready-made starting points for the grain cloud. A preset first puts every grain control back to its default (the source, the
    // envelopes, the filter and the other groups stay), then sets what makes its character. One undo step.
    void showGrainPresets (juce::Component* anchor)
    {
        juce::PopupMenu m;
        static const char* names[] = { "Init (plain grains)", "Cloud pad", "Shimmer", "Frozen moment", "Glitch", "Tape stop", "Riser", "Rhythmic 1/16", "Thick unison", "Dusty and dark" };
        for (int i = 0; i < 10; ++i) { m.addItem (i + 1, names[i]); if (i == 0) m.addSeparator(); }
        juce::Component::SafePointer<SynthPanel> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (anchor), [safe] (int r) { if (safe != nullptr && r > 0) safe->applyGrainPreset (r - 1); });
    }

    void applyGrainPreset (int k)
    {
        if (hostInst() == nullptr) return;
        noteWhole (nullptr);
        {
            const juce::ScopedLock sl (song.lock);
            editSound ([k] (Instrument& in)
            {
            const Instrument d;
            in.grShape = d.grShape; in.grPos = d.grPos; in.grSize = d.grSize; in.grDensity = d.grDensity; in.grSpray = d.grSpray; in.grPitch = d.grPitch;
            in.grSpread = d.grSpread; in.grScan = d.grScan; in.grReverse = d.grReverse; in.grTune = d.grTune; in.grKey = d.grKey; in.grHarmMode = d.grHarmMode;
            in.grHarm = d.grHarm; in.grSizeJit = d.grSizeJit; in.grTimeJit = d.grTimeJit; in.grAmpJit = d.grAmpJit; in.grScanMode = d.grScanMode; in.grRange = d.grRange;
            in.grPosEnv = d.grPosEnv; in.grPosEnvTime = d.grPosEnvTime; in.grSync = d.grSync; in.grLayers = d.grLayers; in.grDetune = d.grDetune; in.grBend = d.grBend;
            in.grTone = d.grTone; in.grToneJit = d.grToneJit; in.grWander = d.grWander; in.grWanderRate = d.grWanderRate;
            switch (k)
            {
                case 1: in.grSize = 250.0f; in.grDensity = 30.0f; in.grSpray = 0.35f; in.grSpread = 0.9f; in.grScan = 0.1f; in.grPitch = 0.05f; in.grTimeJit = 0.6f;
                        in.grLayers = 2; in.grDetune = 14.0f; in.grTone = 0.7f; in.grWander = 0.3f; in.grWanderRate = 0.4f; break;
                case 2: in.grSize = 120.0f; in.grDensity = 45.0f; in.grHarmMode = 1; in.grHarm = 0.45f; in.grSpread = 1.0f; in.grSpray = 0.2f; in.grScan = 0.05f;
                        in.grLayers = 2; in.grDetune = 8.0f; in.grTone = 0.9f; in.grReverse = 0.2f; in.grTimeJit = 0.5f; break;
                case 3: in.grScan = 0.0f; in.grSize = 400.0f; in.grDensity = 20.0f; in.grSpray = 0.03f; in.grTimeJit = 0.4f; in.grWander = 0.1f; in.grWanderRate = 0.3f;
                        in.grTone = 0.8f; in.grSpread = 0.8f; break;
                case 4: in.grShape = 4; in.grSize = 25.0f; in.grDensity = 60.0f; in.grSpray = 0.8f; in.grReverse = 0.5f; in.grSizeJit = 0.8f; in.grTimeJit = 1.0f;
                        in.grAmpJit = 0.6f; in.grPitch = 2.0f; in.grSpread = 1.0f; break;
                case 5: in.grShape = 2; in.grBend = -1.0f; in.grSize = 300.0f; in.grDensity = 12.0f; in.grScan = 0.6f; in.grSpray = 0.02f; break;
                case 6: in.grBend = 0.6f; in.grSize = 200.0f; in.grDensity = 35.0f; in.grScan = 0.3f; in.grPosEnv = 0.5f; in.grPosEnvTime = 2.0f; in.grTimeJit = 0.3f; break;
                case 7: in.grShape = 2; in.grSync = 3; in.grSize = 60.0f; in.grSpray = 0.1f; in.grScan = 0.25f; in.grSpread = 0.5f; break;
                case 8: in.grLayers = 4; in.grDetune = 25.0f; in.grSize = 150.0f; in.grDensity = 40.0f; in.grSpread = 1.0f; in.grSpray = 0.1f; in.grScan = 1.0f;
                        in.grTone = 0.85f; in.grTimeJit = 0.3f; break;
                case 9: in.grTone = 0.35f; in.grToneJit = 0.6f; in.grSize = 180.0f; in.grDensity = 22.0f; in.grSpray = 0.25f; in.grAmpJit = 0.5f; in.grTimeJit = 0.7f;
                        in.grPitch = 0.15f; in.grScan = 0.4f; in.grWander = 0.2f; break;
                default: break;
            }
            });
        }
        refreshBoth();
        if (onChanged) onChanged();
    }

    // Rolls the dice on the grain controls; the source, the envelopes and the filter stay.
    void randomiseGrains()
    {
        if (hostInst() == nullptr) return;
        noteWhole (nullptr);
        {
            const juce::ScopedLock sl (song.lock);
            editSound ([] (Instrument& in)
            {
            auto& r = juce::Random::getSystemRandom();
            auto f = [&r] { return r.nextFloat(); };
            in.grShape = r.nextInt (5);
            in.grPos = f();
            in.grSize = 15.0f + 600.0f * f() * f();
            in.grDensity = 4.0f + 120.0f * f() * f();
            in.grSpray = 0.6f * f() * f();
            in.grSpread = f();
            in.grScan = f() < 0.3f ? 0.0f : juce::jlimit (-1.0f, 1.5f, f() * 2.0f - 0.5f);
            in.grReverse = f() < 0.5f ? 0.0f : f();
            in.grPitch = f() < 0.6f ? 0.0f : 3.0f * f() * f();
            static const float tunes[6] = { 0.0f, 0.0f, 0.0f, 12.0f, -12.0f, 7.0f };
            in.grTune = tunes[r.nextInt (6)];
            in.grHarmMode = r.nextInt (5);
            in.grHarm = in.grHarmMode > 0 ? 0.6f * f() : 0.0f;
            in.grKey = 1.0f;
            in.grSizeJit = 0.7f * f(); in.grTimeJit = f(); in.grAmpJit = 0.6f * f();
            in.grScanMode = r.nextInt (3);
            in.grRange = f() < 0.5f ? 1.0f : 0.05f + 0.6f * f();
            in.grPosEnv = f() < 0.7f ? 0.0f : f() - 0.5f;
            in.grPosEnvTime = 0.1f + 2.0f * f();
            in.grSync = 0;
            in.grLayers = 1 + (f() < 0.4f ? r.nextInt (3) : 0); in.grDetune = 5.0f + 25.0f * f();
            in.grBend = f() < 0.75f ? 0.0f : f() * 1.6f - 0.8f;
            in.grTone = f() < 0.5f ? 1.0f : 0.4f + 0.6f * f(); in.grToneJit = f() < 0.6f ? 0.0f : 0.6f * f();
            in.grWander = f() < 0.5f ? 0.0f : 0.5f * f(); in.grWanderRate = 0.2f + 2.0f * f();
            });
        }
        refreshBoth();
        if (onChanged) onChanged();
    }

    void setMaxHeight (int h) { vaMaxH = h; }

    // test hook: pick an engine in the engine box, like a click
    void testSetEngine (int to)
    {
        for (auto& c : ctls) if (c->relayout && c->cb) { c->cb->setSelectedItemIndex (to, juce::sendNotificationSync); return; }
    }

    // test hook: the engine is chosen in two boxes (the classic page and the header of the analog page): whichever is used, both must show the engine, and the page must follow
    bool testEngineBoxesInStep()
    {
        bool ok = true;
        for (int to : { 0, 4, 2, 4 })
            for (auto& c : ctls)
                if (c->relayout && c->cb)
                {
                    c->cb->setSelectedItemIndex (to, juce::sendNotificationSync);
                    for (auto& o : ctls) if (o->relayout && o->cb && o->cb->getSelectedItemIndex() != to) ok = false;
                    if (curEngine != to || song.instruments[(size_t) selected].engine != to) ok = false;
                }
        return ok;
    }

    // test hook: moves every control of the analog page like a user would (a knob, a click on a choice, a pick from a box) and counts the ones whose value did not reach the instrument
    int testDriveVaControls (int& count)
    {
        int bad = 0; count = 0;
        if (selected < 0 || selected >= (int) song.instruments.size()) return 0;
        auto cur = [this] (Ctl& c) { return c.get (song.instruments[(size_t) selected]); };
        for (auto& c : ctls)
        {
            if (c->group < vaFirstGroup || c->group >= vaEndGroup || c.get() == vaEngineCtl || c.get() == vaInitCtl || c.get() == vaPrevCtl || c.get() == vaNextCtl || c.get() == vaImportCtl || c.get() == vaDeleteCtl) continue;
            ++count;
            if (c->sl)
            {
                const double v = c->sl->proportionOfLengthToValue (0.37); c->sl->setValue (v, juce::sendNotificationSync);
                if (std::abs (cur (*c) - (float) c->sl->getValue()) > 1.0e-3f * (1.0f + (float) std::abs (v))) ++bad;
            }
            else if (c->sel)
            {
                c->sel->choose (0); const int n = c->sel->numItems(); c->sel->choose (n - 1);
                if (n < 2 || (int) cur (*c) != n - 1) ++bad;
            }
            else if (c->cb)
            {
                c->cb->setSelectedItemIndex (0, juce::sendNotificationSync); const int n = c->cb->getNumItems(); c->cb->setSelectedItemIndex (n - 1, juce::sendNotificationSync);
                if (n < 2 || (int) cur (*c) != n - 1) ++bad;
            }
        }
        return bad;
    }

    int requiredHeight (int width)
    {
        layout (width, false);
        return layoutH;
    }

    // (0.3.199) fill: the page grows to the height it is given even when that makes it wider than the window (the view then scrolls sideways); used once the user has dragged the picture strip smaller
    void setFill (bool f) { vaFill = f; }
    int fillWidth() const   // the width of the page when its height (setMaxHeight) sets the scale
    {
        if (vaMaxH <= 0 || popTile != 0) return 0;
        if (vaPage()) { const auto e = vaExtent(); const float sc = juce::jlimit (kMinZoom, 1.4f, ((float) vaMaxH - (float) vaTop - 10.0f) / e.y); return juce::roundToInt ((float) kRailBtnW + 2.0f * vaPad + e.x * sc) + 1; }
        const float sc = juce::jlimit (kMinZoom, 1.5f, ((float) vaMaxH - (float) topNow() - 6.0f) / (float) classicPlan().h);
        return kRailW + juce::roundToInt ((float) classicPlan().w * sc) + 1;
    }

    // the width at which the page is still drawn at its smallest readable size (kMinZoom): a narrower window scrolls sideways instead of shrinking the page further
    int minPanelWidth() const
    {
        if (popTile != 0) return 0;
        if (vaPage()) return juce::roundToInt ((float) kRailBtnW + 2.0f * vaPad + vaExtent().x * kMinZoom) + 1;
        return kRailW + juce::roundToInt ((float) classicPlan().w * kMinZoom) + 1;
    }

    void paint (juce::Graphics& g) override
    {
        if (popTile != 0) { paintPopup (g); return; }
        if (headerOnly) { paintHeader (g); return; }
        if (curEngine == 4 && pageNow() == 0) { paintVa (g); return; }
        const auto th = synfx::skinTheme();
        g.fillAll (vaui::frame().page);
        if (presetRowOn())   // the preset bar on top of the page
        {
            const auto fr = vaui::frame();
            g.setColour (fr.bar);
            g.fillRoundedRectangle (4.0f, (float) kTabsH + 2.0f, (float) getWidth() - 8.0f, 36.0f, 8.0f);
            g.setColour (fr.text);
            g.setFont (uiFont (13.0f, true));
            g.drawText ("BANK", 16 + presetDx(), kTabsH + 2, 44, 36, juce::Justification::centredLeft, false);
            g.drawText ("VOICE", 220 + presetDx(), kTabsH + 2, 56, 36, juce::Justification::centredLeft, false);
            paintLayerTag (g);
        }
        paintRailBar (g, th);   // the black bar at the left behind the page buttons and the macros (0.3.133)
        for (const auto& t : classicPlan().tags)
            paintStageTag (g, juce::Rectangle<float> (edOx + (float) t.box.getX() * edZ, edOy + (float) t.box.getY() * edZ, (float) t.box.getWidth() * edZ, (float) t.box.getHeight() * edZ), t.label, edZ);
        for (size_t gi = 0; gi < groups.size(); ++gi)
        {
            const auto& gr = groups[gi];
            if (! shown (gr) || gr.bare) continue;
            paintGroupBox (g, gr);
        }
    }

    void resized() override { layout (getWidth(), true); repaint(); }

private:
    // Sizes of the page at the scale `zoom` (set by layout: the page always shows the same arrangement, scaled to the window)
    static constexpr int kTabsH = 0;    // (up to 0.3.191 a strip of engine tabs stood here)
    int top = kTabsH + 4, cellW = 64, knobH = 84, headH = 22, nameW = 80, boxH = 18;
    float zoom = 1.0f;
    static constexpr float kMinZoom = 0.7f;   // (0.3.197: the editing page is never drawn smaller than this; below it the page scrolls)
    void applyZoom()
    {
        zoom = juce::jlimit (0.3f, 1.5f, zoom);
        auto z = [this] (int v) { return juce::roundToInt ((float) v * zoom); };
        top = topNow(); cellW = z (64); knobH = z (84); headH = z (22); nameW = z (80); boxH = z (18);
    }
    // the preset bar (BANK, VOICE, < >, INIT, SAVE, DELETE) sits under the tab strip of every engine's page but the analog panel (which has its own bar); the pages start under it
    static constexpr int kPresetH = 40;
    bool presetRowOn() const { return curEngine != 4; }
    int topNow() const { return kTabsH + 4 + (presetRowOn() ? kPresetH : 0); }
    float scale = 1.0f;   // the size of the classic page relative to its design size (set by layout)

public:
    struct Ctl
    {
        int group = 0;
        juce::String name;
        juce::String vkey;             // 0.3.207: analog page: the key of the control (the canvas of the Sound page places it by this)
        std::unique_ptr<juce::Slider> sl;
        std::unique_ptr<juce::ComboBox> cb;
        std::unique_ptr<juce::TextButton> bt;
        std::unique_ptr<vaui::Selector> sel;
        juce::Rectangle<float> cell;   // analog page: the place in design units
        int style = -1;                // analog page: the colour style of its section
        bool relayout = false;
        bool row = false;      // 0.3.210: shown as a slider row (a card) instead of a dial
        bool bar = false;      // a bar with the zero in the middle (the amount of a matrix row), not a dial
        bool reflow = false;   // a change of this control changes which groups are shown (another effect in a slot)
        bool host = false;     // a control of the whole synth (effects, how notes are taken); every other one belongs to the shown layer
        int hide = 0;   // bit e set = this control does nothing with engine e, so it is not shown then
        int fxSlot = -1;                // the type box of slot n of the effects of the synth (a change of it changes the names, ranges and texts of the dials of that slot)
        std::function<bool()> vis;      // a dial that is only shown sometimes (the dials of an effect: as many as it has parameters)
        int modKey = -2; bool modKeyVa = false, modKeyPref = false;   // 0.3.258: the key of the setting (-1: none, -2: not looked up yet), found with the analog table first or not
        std::function<float (const Instrument&)> get;
        std::function<void (Instrument&, float)> set;
    };
private:
    using RectOf = std::function<juce::Rectangle<int> (float, float, float, float)>;   // design units -> the page (set by layout)
    // hide: as for a control; nameB: the title with the engines of nameBMask; popOnly: a group that only the pop-out windows show;
    // page: 0 = the SOUND page, 1 = the MOD page (0.3.125); order: where it comes in the flow of its page (0 = the order it was made in); fixedW / fixedH: its size in design units (0 = from its controls);
    // breakBefore: starts a row (MOD page); knobX: where its dials start inside the box (0 = at the left edge); widget: a picture that belongs to the group (shown with it);
    // placeFn: places all of its controls itself (the matrix); placeExtra: places the widget (after the controls were placed the usual way)
    struct Group
    {
        juce::String name; juce::Rectangle<int> box; bool adv = false; int eng = -1; int hide = 0; juce::String nameB; int nameBMask = 0; bool popOnly = false;
        int page = 0, order = 0, fixedW = 0, fixedH = 0, knobX = 0, wrap = 0; bool breakBefore = false; juce::Component* widget = nullptr;
        bool rail = false;   // a group of the left rail (the macros): at the left of every page, outside the flow of the page (0.3.126)
        bool lead = false;   // the source group of an engine (WAVETABLE, ADDITIVE, GRANULAR): it stands in the first row, right after OSC 2 (0.3.127)
        std::function<void (const juce::Rectangle<int>&, const RectOf&)> placeFn, placeExtra;
        int style = 0;         // 0.3.133: the colour style of the box (the same four as the panels of the analog page: 0 slate, 1 second colour, 2 raised, 3 instrument colour)
        bool bare = false;     // its widget draws the whole box itself (the effect slots of the FX page)
        int cw = 0;            // the width of a dial cell in this group in design units (0 = kCw)
        juce::String title;    // the title that is drawn (empty = the name)
        float gz = 1.0f;       // 0.3.135: the scale this box is drawn at (the page zoom times the scale the user gave the section; 1 in the rail)
    };
    // undo: the value of every control of one instrument (layer: whose sound they are; extra: the drawn LFO curves; stash: the remembered sounds of the other models),
    // or (whole) the instrument as it was before a layer was added or taken away, a model was chosen or a preset was applied
    struct State { int inst = -1; int layer = 0; std::vector<float> vals; std::vector<float> extra; bool setName = false; juce::String name; decltype (Instrument::engStash) stash; std::shared_ptr<const Instrument> whole; };
    // bit e of a mask: something is not used by engine e. The vowel engine (7) has no oscillator either: what the additive engine (3) does not use, it does not use.
    int engBits (int mask) const { return curEngine == 7 ? ((mask >> 7) | (mask >> 3)) & 1 : (mask >> curEngine) & 1; }
    bool shown (const Group& g) const
    {
        if (popTile != 0) return popShows (g);
        if (g.popOnly) return false;
        if (g.rail) return ! noModPage();   // (the macros: on every page, with every engine that has a MOD page)
        if (g.page != pageNow()) return false;   // (page 0 of the analog engine is its own panel; its PLAY and FX pages are made of groups like the others)
        if (engBits (g.hide) != 0) return false;
        return ! g.adv || g.eng < 0 || g.eng == curEngine;   // (the advanced groups are always on since 0.3.121)
    }
    bool ctlOn (const Ctl& c) const { return engBits (c.hide) == 0 && (! c.vis || c.vis()); }
    // the box of a group: a card, its title (the choices of the group sit to the right of it) and a line under it, in the colours of the group
    void paintGroupBox (juce::Graphics& g, const Group& gr) const
    {
        const auto box = gr.box.toFloat();
        const float gz = gr.gz;
        if (popTarget > 0.0f)   // 0.3.207: in a card the group is a flat plate with a small caption (the big banner is the card's)
        {
            g.setColour (synfx::edge()); g.fillRect (box.getX(), box.getY(), box.getWidth(), 1.0f);   // 0.3.209 (Lumen): no plate, a hairline and a small caption
            g.setColour (synfx::muted()); g.setFont (uiFont (juce::jmax (8.0f, 11.0f * gz), true).withExtraKerningFactor (0.1f));
            g.drawFittedText (engBits (gr.nameBMask) != 0 ? gr.nameB.toUpperCase() : (gr.title.isNotEmpty() ? gr.title : gr.name).toUpperCase(),
                              box.withHeight ((float) kHead * gz).withTrimmedLeft (10.0f * gz).withWidth ((float) (kNameW - 6) * gz).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
            return;
        }
        synfx::panel (g, box, gr.style, 9.0f * juce::jmax (0.6f, gz));
        synfx::banner (g, { box.getX(), box.getY(), box.getWidth(), (float) kHead * gz }, gr.style,
                       engBits (gr.nameBMask) != 0 ? gr.nameB : gr.title.isNotEmpty() ? gr.title : gr.name, juce::jmax (8.0f, 12.0f * gz), 9.0f * juce::jmax (0.6f, gz), (float) kNameW * gz);
    }
    Ctl* vaPw1Ctl = nullptr; Ctl* vaPw2Ctl = nullptr; Ctl* clPwCtl = nullptr;
    // the pulse width knobs only do something with a Square wave: grey them out otherwise
    void updateVaPwEnable()
    {
        if (hostInst() == nullptr || vaPw1Ctl == nullptr || vaPw2Ctl == nullptr) return;
        const auto& in = *curInst();
        if (clPwCtl != nullptr && clPwCtl->sl)   // (the classic engines: one width for both oscillators; oscillator 1 of the wavetable engine is the table)
        {
            const bool on = (in.engine == 0 && in.wave == Instrument::Square) || (in.wave2 == Instrument::Square && in.mix2 > 0.0f);
            if (clPwCtl->sl->isEnabled() != on) { clPwCtl->sl->setEnabled (on); clPwCtl->sl->repaint(); }
        }
        const bool a = in.wave == Instrument::Square, b = in.wave2 == Instrument::Square;
        if (vaPw1Ctl->sl && vaPw1Ctl->sl->isEnabled() != a) { vaPw1Ctl->sl->setEnabled (a); vaPw1Ctl->sl->repaint(); }
        if (vaPw2Ctl->sl && vaPw2Ctl->sl->isEnabled() != b) { vaPw2Ctl->sl->setEnabled (b); vaPw2Ctl->sl->repaint(); }
    }
    void hideIn (int mask) { ctls.back()->hide = mask; }

    using Fns = std::pair<std::function<float (const Instrument&)>, std::function<void (Instrument&, float)>>;   // the getter and the setter of a control

    // ---- the MOD page (0.3.125)
    // the instrument itself, and the sound the dials show (a layered synth: the sound of the shown layer; the effects and the way notes are taken belong to the instrument)
    const Instrument* hostInst() const { return selected >= 0 && selected < (int) song.instruments.size() ? &song.instruments[(size_t) selected] : nullptr; }
    const Instrument* curInst() const { const auto* h = hostInst(); return h != nullptr ? &layers::sound (*h, layerSel) : nullptr; }
    template <typename F> void editSound (F&& change) { if (hostInst() != nullptr) layers::edit (song.instruments[(size_t) selected], layerSel, change); }   // (call with the song locked)
    static float readCtl (const Ctl& c, const Instrument& host, int layer) { return c.get (c.host ? host : layers::sound (host, layer)); }
    static void writeCtl (const Ctl& c, Instrument& host, int layer, float v) { if (c.host) c.set (host, v); else layers::edit (host, layer, [&] (Instrument& s) { c.set (s, v); }); }
    BarLook barLook;   // (before the controls: it must outlive them)
    RowLook rowLook;
    std::unique_ptr<CurveView> curves[modsys::kLfos];   // the pictures of LFO 3 - 5
    Ctl* mlShapeCtl[modsys::kLfos] {};                  // the shape boxes of LFO 3 - 5
    Ctl* matCtl[modsys::kRows][4] {};                   // the matrix: per row the boxes source, amount, destination, via
    int matGroup = -1;
    void styleBar (Ctl& c)
    {
        const auto th = synfx::skinTheme();
        c.sl->setColour (juce::Slider::textBoxTextColourId, th.text);
        c.sl->setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        c.sl->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        c.sl->setColour (juce::Slider::textBoxHighlightColourId, vaui::style (0).arc.withAlpha (0.45f));
        c.sl->setColour (juce::Slider::rotarySliderFillColourId, vaui::style (0).arc);
    }
    // the amount of a matrix row: a bar with the zero in the middle and the number at its right (double-click = 0)
    void barSlider (int group, const juce::String& name, double lo, double hi, double step, Fns fns)
    {
        auto c = std::make_unique<Ctl>();
        c->group = group; c->name = name; c->get = fns.first; c->set = fns.second; c->bar = true;
        auto sl = std::make_unique<ZoomSlider> (juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight);
        sl->setRange (lo, hi, step);
        sl->setTextBoxStyle (juce::Slider::TextBoxRight, false, 40, 16);
        sl->setName (name);
        sl->setWantsKeyboardFocus (false);
        sl->setDoubleClickReturnValue (true, 0.0);
        sl->setLookAndFeel (&barLook);
        auto* raw = c.get();
        sl->onValueChange = [this, raw] { apply (*raw, (float) raw->sl->getValue()); };
        addAndMakeVisible (*sl);
        c->sl = std::move (sl);
        styleBar (*c);
        ctls.push_back (std::move (c));
    }
    // the shape of LFO k becomes "Drawn", starting from the curve that was shown (the random shapes keep the curve that was there)
    void bakeCurve (int k)
    {
        {
            const juce::ScopedLock sl (song.lock);
            const auto* in = curInst();
            if (in == nullptr || in->mlShape[k] == modsys::ShDrawn) return;
            editSound ([k] (Instrument& s)
            {
                const int sh = s.mlShape[k];
                if (sh != modsys::ShHold && sh != modsys::ShSmooth)
                    for (int i = 0; i < modsys::kCurve; ++i) s.mlCurve[(size_t) k][(size_t) i] = modsys::lfoValue (sh, (double) i / (double) (modsys::kCurve - 1), nullptr, 0.0f, 0.0f);
                s.mlShape[k] = modsys::ShDrawn;
            });
        }
        if (mlShapeCtl[k] != nullptr && mlShapeCtl[k]->cb != nullptr) mlShapeCtl[k]->cb->setSelectedItemIndex (modsys::ShDrawn, juce::dontSendNotification);
    }
    // a row of the matrix without a source or a destination does nothing: its bar is shown dimmed; the tooltip of the amount tells what 1.0 does to the destination of its row
    void updateModEnable()
    {
        const auto* in = curInst();
        if (in == nullptr) return;
        for (int r = 0; r < modsys::kRows; ++r)
        {
            auto* amt = matCtl[r][1];
            if (amt == nullptr || amt->sl == nullptr) continue;
            const bool live = in->mmSrc[r] != 0 && in->mmDst[r] != 0;
            if ((bool) amt->sl->getProperties()["idle"] == live) { amt->sl->getProperties().set ("idle", ! live); amt->sl->repaint(); }
            amt->sl->setTooltip (in->mmDst[r] != 0 ? juce::String ("Row ") + juce::String (r + 1) + ": how strongly the source moves " + modsys::dstName (in->mmDst[r]) + ". 1.0 = " + modsys::dstScaleText (in->mmDst[r])
                                                       + ", negative turns it around. Double-click = 0."
                                                    : juce::String ("Row ") + juce::String (r + 1) + ": the amount, from -1 to 1 (what 1.0 does depends on the destination you choose). Double-click = 0.");
        }
    }
    // the page that is shown: the one that was chosen (it stays when the engine changes), except that the analog engine has no MOD page (its own panel is the SOUND page)
    bool noModPage() const { return curEngine == 4; }
    int pageNow() const { return noModPage() && curPage == 1 ? 0 : curPage; }
    void refreshPageButtons() { for (int i = 0; i < kPages; ++i) pageBtn[i].setToggleState (pageNow() == i, juce::dontSendNotification); }
    // 0.3.133: the black bar at the left of every page of every engine, with a coloured button for each page: SOUND in the accent colour, MOD in the second colour, FX in the effect colour, PLAY in the instrument colour
    static juce::Colour pageColour (int pg, const Theme&) { return juce::Colour (pg == 0 ? 0xff46e0b4 : pg == 1 ? 0xffa98bff : pg == 2 ? 0xffff6f91 : 0xffffb45e); }
    void refreshPageColours()
    {
        const auto th = synfx::skinTheme();
        for (int i = 0; i < kPages; ++i) { pageBtn[i].getProperties().set ("railColour", (int) pageColour (i, th).getARGB()); pageBtn[i].repaint(); }
    }
    static juce::Colour railBarColour (const Theme&) { return synfx::well(); }
    void paintRailBar (juce::Graphics& g, const Theme& th) const
    {
        if (railBox.isEmpty()) return;
        const auto r = railBox.toFloat();
        const float rad = 8.0f;   // (the same on every page: the bar does not scale)
        g.setColour (railBarColour (th));
        g.fillRoundedRectangle (r, rad);
        g.setColour (synfx::pal().outline);
        g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
    }
    void setPage (int p)
    {
        p = juce::jlimit (0, kPages - 1, p);
        if (p == curPage) return;
        curPage = p;
        refreshPageButtons();
        if (onLayout) onLayout();   // (the other page has another height)
        relayout();
    }

    // ---- the FX page (0.3.126): the dials of a slot are normalised 0..1 sliders over the range of the parameter of its effect (the same skew as the mixer), so one dial can be any parameter
    Ctl* fxCtl[Instrument::kSynFx][kMaxFxParams] {};
    Ctl *fxTypeCtl[Instrument::kSynFx] {}, *fxBypassCtl[Instrument::kSynFx] {};
    std::unique_ptr<FxPanel> fxSlotPanel[Instrument::kSynFx];
    char fxPictureKey[Instrument::kSynFx] {};   // (stands for "the picture of slot n" in the undo history)
    static bool fxIsSwitch (const ParamDef& d) { return juce::String (d.name) == "Type" || juce::String (d.name) == "PingPong" || isToggleParam (d); }
    static bool fxHas (const Instrument& i, int s, int k) { const int t = i.fxType[s]; return t > 0 && t < kNumEffects && k >= 0 && k < effectDef (t).numParams; }
    static float fxNorm (const Instrument& i, int s, int k) { return fxHas (i, s, k) ? valueToNorm (effectDef (i.fxType[s]).params[k], i.fxP[s][k]) : 0.0f; }
    static void fxSetNorm (Instrument& i, int s, int k, float n)
    {
        if (! fxHas (i, s, k)) return;
        const auto& d = effectDef (i.fxType[s]).params[k];
        float v = normToValue (d, n);
        if (fxIsSwitch (d)) v = std::round (v);
        i.fxP[s][k] = juce::jlimit (d.min, d.max, v);
    }
    // the panel of one slot: it reads the instrument and writes to it the way a dial does (undo, onChanged)
    void makeFxSlot (int g, int s)
    {
        fxSlotPanel[s] = std::make_unique<FxPanel> (0, true);
        auto& p = *fxSlotPanel[s];
        p.slotName = "FX " + juce::String (s + 1);
        p.skinOf = []   // 0.3.213: the slots wear the look of the synth page (its surfaces and its accent); the picture stays a dark screen
        {
            FxPanel::Skin k; const auto& pl = synfx::pal();
            k.on = true; k.top = pl.body; k.bot = pl.body; k.card = pl.light ? pl.plate : pl.well; k.screen = pl.lcd; k.edge = pl.edge; k.ink = pl.ink; k.muted = pl.muted;
            k.dark = pl.onLit; k.knob = pl.plate; k.acc = synfx::accent (0).b;
            return k;
        };
        p.headerTip = "The effect of slot " + juce::String (s + 1) + ": click to choose it (filter, delay, reverb, chorus, distortion, compressor, DividedTime, limiter, phaser, flanger, gate, multiband, convolver or stretch, the same ones as the mixer). The four slots run in a row on the sound of this instrument, before the effects of the track; a reverb or delay keeps ringing after the note has ended. Choosing another effect gives it its default values.";
        p.get = [this, s] (int k) { const auto* in = hostInst(); return in != nullptr ? in->fxP[s][juce::jlimit (0, kMaxFxParams - 1, k)] : 0.0f; };
        p.set = [this, s] (int k, float v)
        {
            if (selected < 0 || selected >= (int) song.instruments.size() || k < 0 || k >= kMaxFxParams || ! fxHas (song.instruments[(size_t) selected], s, k)) return;
            noteChange (fxSlotPanel[s]->picked() ? (const void*) &fxPictureKey[s] : (const void*) fxCtl[s][k]);   // (one drag of a knob, or of the picture, is one undo step)
            { const juce::ScopedLock sl (song.lock); song.instruments[(size_t) selected].fxP[s][k] = v; }
            changed();
            if (fxCtl[s][k] != nullptr && fxCtl[s][k]->sl != nullptr) fxCtl[s][k]->sl->setValue (fxNorm (song.instruments[(size_t) selected], s, k), juce::dontSendNotification);
            if (onChanged) onChanged();
        };
        p.getBypass = [this, s] { const auto* in = hostInst(); return in != nullptr && in->fxBypass[s] != 0; };
        p.setBypass = [this, s] (bool b) { if (fxBypassCtl[s] != nullptr && fxBypassCtl[s]->cb != nullptr) fxBypassCtl[s]->cb->setSelectedItemIndex (b ? 1 : 0, juce::sendNotificationSync); };
        p.bpm = [this] { return song.bpm; };
        p.scope = [this, s] () -> const FxScope* { return synFxScopeHook() != nullptr ? synFxScopeHook() (selected, s) : nullptr; };
        p.halfScope = [this, s] () -> const HalfScope* { return synHalfScopeHook() != nullptr ? synHalfScopeHook() (selected, s) : nullptr; };
        p.chooseType = [this, s]
        {
            const auto* in = hostInst();
            if (in == nullptr) return;
            juce::PopupMenu m;
            for (int t = 0; t < kNumEffects; ++t) { m.addItem (t + 1, t == 0 ? juce::String ("None") : juce::String (effectDef (t).name), true, t == in->fxType[s]); if (t == 0) m.addSeparator(); }
            const juce::Component::SafePointer<SynthPanel> safe (this);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (fxSlotPanel[s].get()).withMousePosition(),
                             [safe, s] (int id) { if (safe != nullptr && id > 0) safe->chooseFx (s, id - 1); });
        };
        addChildComponent (p);
        groups[(size_t) g].widget = &p;
        groups[(size_t) g].placeFn = [this, s] (const juce::Rectangle<int>& d, const RectOf& rof)
        {
            const auto r = rof ((float) d.getX(), (float) d.getY(), (float) d.getWidth(), (float) d.getHeight());
            auto& panel = *fxSlotPanel[s];
            panel.setBounds (0, 0, FxPanel::kSmallW, FxPanel::kSmallH);   // (its own units; scaled to the page like every group)
            panel.setTransform (juce::AffineTransform::scale ((float) r.getWidth() / (float) FxPanel::kSmallW, (float) r.getHeight() / (float) FxPanel::kSmallH).translated ((float) r.getX(), (float) r.getY()));
        };
    }
    void chooseFx (int s, int type) { if (fxTypeCtl[s] != nullptr && fxTypeCtl[s]->cb != nullptr) fxTypeCtl[s]->cb->setSelectedItemIndex (type, juce::sendNotificationSync); }
public:
    // the pictures of the effect panels now, without waiting for their timers (screenshots)
    void refreshFxPictures() { for (auto& p : fxSlotPanel) if (p != nullptr) p->refresh(); }
private:
    // the panels show the effects of the instrument, and the hidden controls behind them its values
    void syncFxPanels()
    {
        const auto* in = hostInst();
        if (in == nullptr) return;
        for (int s = 0; s < Instrument::kSynFx; ++s)
        {
            for (int k = 0; k < kMaxFxParams; ++k)
                if (fxCtl[s][k] != nullptr && fxCtl[s][k]->sl != nullptr) fxCtl[s][k]->sl->setValue (fxCtl[s][k]->get (*in), juce::dontSendNotification);
            if (fxSlotPanel[s] == nullptr) continue;
            fxSlotPanel[s]->setType (juce::jlimit (0, kNumEffects - 1, in->fxType[s]));
            fxSlotPanel[s]->repaint();
        }
    }

    void applyVaStyle (Ctl& c)
    {
        if (c.style < 0) return;
        const auto& st = vaui::style (c.style);
        if (c.sl)
        {
            if (! c.row) { c.sl->setLookAndFeel (&vaLook); c.sl->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 54, 16); }   // (the look places this text box in the box under the dial)
            c.sl->setColour (juce::Slider::textBoxTextColourId, st.text); c.sl->setColour (juce::Slider::backgroundColourId, st.knob); c.sl->setColour (juce::Slider::trackColourId, st.knobRim);
            c.sl->setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack); c.sl->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            c.sl->setColour (juce::Slider::textBoxHighlightColourId, st.arc.withAlpha (0.45f));
            c.sl->setColour (juce::Slider::rotarySliderFillColourId, st.arc); c.sl->setColour (juce::Slider::thumbColourId, st.pointer);
            c.sl->getProperties().set ("hue", st.hue);
        }
        if (c.sel) c.sel->setStyle (&st);
        if (c.cb) styleVaCombo (*c.cb, st);
    }
    int addGroup (const juce::String& n, bool adv = false, int eng = -1) { groups.push_back ({ n, {}, adv, eng }); return (int) groups.size() - 1; }
    void tip (const juce::String& t)
    {
        auto& c = *ctls.back();
        if (c.sl) c.sl->setTooltip (t); else if (c.cb) c.cb->setTooltip (t); else if (c.sel) c.sel->setTooltip (t); else if (c.bt) c.bt->setTooltip (t);
    }
    void button (int group, const juce::String& text, std::function<void()> fn)
    {
        auto c = std::make_unique<Ctl>();
        c->group = group;
        c->bt = std::make_unique<juce::TextButton> (text);
        c->bt->setWantsKeyboardFocus (false);
        c->bt->onClick = std::move (fn);
        addAndMakeVisible (*c->bt);
        ctls.push_back (std::move (c));
    }

    template <typename P>
    void knob (int group, const juce::String& name, double lo, double hi, double step, double skewMid, P fns)
    {
        auto c = std::make_unique<Ctl>();
        c->group = group; c->name = name; c->get = fns.first; c->set = fns.second;
        auto sl = std::make_unique<ZoomSlider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
        sl->setRange (lo, hi, step);
        if (skewMid > 0) sl->setSkewFactorFromMidPoint (skewMid);
        sl->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 58, 15);
        sl->setTooltip (name);
        sl->setName (name);
        sl->setWantsKeyboardFocus (false);
        sl->setDoubleClickReturnValue (true, pointerFor (c->get, lo, hi));
        auto* raw = c.get();
        sl->onValueChange = [this, raw] { apply (*raw, (float) raw->sl->getValue()); };
        sl->onContext = [this, raw] { showCtlMenu (*raw); };
        addAndMakeVisible (*sl);
        c->sl = std::move (sl);
        if (! vaDefaults) { c->style = 0; applyVaStyle (*c); }   // the pages of the other engines use the same dial as the analog page (0.3.123)
        ctls.push_back (std::move (c));
    }

    // 0.3.213: what a box of choices sets, from its first choice (shown at the left of its row in a card)
    static juce::String comboName (const std::vector<juce::String>& items)
    {
        if (items.empty()) return {};
        const auto& f = items.front();
        static const std::vector<std::pair<const char*, const char*>> m {
            { "Osc2 mix", "Mode" }, { "Sub sine", "Sub wave" }, { "Sub -1 oct", "Sub octave" }, { "White", "Noise" }, { "Stack off", "Stack" }, { "Off", "Type" },
            { "Pitch", "Target" }, { "Position", "Target" }, { "Warp off", "Warp" }, { "Warp 2 off", "Warp 2" }, { "Peak: partial", "Peak" }, { "Phase: auto", "Phase" },
            { "Own sample", "Source" }, { "Harmony off", "Harmony" }, { "Sync off", "Sync" }, { "Drive soft", "Drive mode" }, { "12 dB", "Slope" },
            { "Poly", "Voice mode" }, { "Glide always", "Glide" }, { "MPE on", "MPE" }, { "Oversample off", "Quality" }, { "On", "Slot" }, { "Classic", "Engine" } };
        for (const auto& p : m) if (f == p.first) return p.second;
        if (f == "Smooth") return items.size() == 2 ? "Motion" : items.size() == 5 ? "Window" : "Shape";
        if (f == "Sine") return items.size() == 5 && items[4] == "Noise" ? "Wave" : "Shape";
        if (f == "Loop") return items.size() == 2 ? "Mode" : "Scan";
        if (f == "Free (Hz)") return "Sync";
        return {};
    }
    // 0.3.213: what a choice shows once its name stands beside it ("Drive mode: Soft", not "Drive mode: Drive soft")
    static juce::String comboItem (const juce::String& name, const juce::String& it)
    {
        if (name.isEmpty()) return it;
        static const std::vector<std::pair<const char*, const char*>> m {
            { "Sub sine", "Sine" }, { "Sub tri", "Triangle" }, { "Sub saw", "Saw" }, { "Sub sq", "Square" }, { "Sub -1 oct", "1 octave down" }, { "Sub -2 oct", "2 octaves down" },
            { "Stack off", "Off" }, { "Warp off", "Off" }, { "Warp 2 off", "Off" }, { "Harmony off", "Off" }, { "Sync off", "Off" },
            { "Drive soft", "Soft" }, { "Drive clip", "Clip" }, { "Drive fold", "Fold" }, { "Drive tube", "Tube" },
            { "Peak: partial", "Partial" }, { "Peak: formant", "Formant" }, { "Phase: auto", "Auto" }, { "Phase: aligned", "Aligned" }, { "Phase: random", "Random" },
            { "Glide always", "Always" }, { "Glide legato", "Legato only" }, { "MPE on", "On" }, { "MPE off", "Off" },
            { "Oversample off", "Off" }, { "Oversample 2x", "2x oversampling" }, { "Oversample 4x", "4x oversampling" } };
        for (const auto& p : m) if (it == p.first) return p.second;
        return it;
    }
    void combo (int group, const std::vector<juce::String>& items, Fns fns)
    {
        auto c = std::make_unique<Ctl>();
        c->group = group; c->get = fns.first; c->set = fns.second; c->name = comboName (items);
        auto cb = std::make_unique<ZoomCombo>(); cb->setTitle (c->name);
        int id = 1;
        for (auto& it : items) cb->addItem (comboItem (c->name, it), id++);
        cb->setWantsKeyboardFocus (false);
        auto* raw = c.get();
        cb->onChange = [this, raw] { apply (*raw, (float) raw->cb->getSelectedItemIndex()); };
        addAndMakeVisible (*cb);
        c->cb = std::move (cb);
        if (! vaDefaults) { c->style = 0; applyVaStyle (*c); }
        ctls.push_back (std::move (c));
    }

    // a row or column of choices (analog page)
    void selector (int group, std::vector<juce::String> items, Fns fns, vaui::Selector::Glyph gl, bool vert)
    {
        auto c = std::make_unique<Ctl>();
        c->group = group; c->get = fns.first; c->set = fns.second;
        auto sel = std::make_unique<vaui::Selector> (std::move (items), gl, vert);
        auto* raw = c.get();
        sel->onChange = [this, raw] (int i) { apply (*raw, (float) i); };
        addAndMakeVisible (*sel);
        c->sel = std::move (sel);
        ctls.push_back (std::move (c));
    }

    State captureState (int layer = -1) const   // (layer -1: the shown one)
    {
        State s;
        if (hostInst() == nullptr) return s;
        s.inst = selected;
        const auto& host = *hostInst();
        s.layer = layers::valid (host, layer < 0 ? layerSel : layer);
        const auto& in = layers::sound (host, s.layer);
        for (auto& c : ctls) s.vals.push_back (c->get ? readCtl (*c, host, s.layer) : 0.0f);
        for (int k = 0; k < Instrument::kMLfo; ++k) for (int i = 0; i < modsys::kCurve; ++i) s.extra.push_back (in.mlCurve[(size_t) k][(size_t) i]);   // the drawn LFO curves
        for (float c : { in.envCurveA, in.envCurveD, in.envCurveR }) s.extra.push_back (c);   // the bends of the amplifier envelope
        s.stash = in.engStash;   // (shared, never changed: a switch of the model undoes with it)
        return s;
    }
    std::shared_ptr<const Instrument> wholeSnapshot()
    {
        const juce::ScopedLock sl (song.lock);
        return layers::copyWithoutAudio (song.instruments[(size_t) selected]);
    }
    void pushStep (State s)
    {
        undoStack.push_back (std::move (s));
        if (undoStack.size() > 300) undoStack.erase (undoStack.begin());
        redoStack.erase (std::remove_if (redoStack.begin(), redoStack.end(), [this] (const State& q) { return q.inst == selected; }), redoStack.end());
    }
    // after a change: what the next undo step starts from (in a pop-out: the page below shows the change)
    void changed()
    {
        if (master != nullptr) { master->syncValues(); master->lastState = master->captureState(); master->repaint(); }
        else lastState = captureState();
    }
    void afterStructure (bool renamed)
    {
        refresh();
        if (onLayout) onLayout(); else relayout();
        if (onChanged) onChanged();
        if (renamed && onRenamed) onRenamed();
    }
    void refreshBoth() { if (master != nullptr) master->refresh(); refresh(); }

public:
    // Called before a change: the state before it becomes an undo step. Changes of the same knob shortly after each other
    // (one drag) are one step. (Also called by the screens above the page, before they change the sound.)
    bool noteChange (const void* c)
    {
        if (master != nullptr) return master->noteChange (c);
        const auto now = juce::Time::getMillisecondCounter();
        bool made = false;
        if (lastState.inst == selected && ! lastState.vals.empty() && (c == nullptr || c != lastCtl || now - lastChange > 800)) { pushStep (lastState); made = true; }
        lastCtl = c; lastChange = now;
        updateUndoButtons();
        return made;
    }
    // the same before a change of the whole synth: undo brings every layer back as it was
    bool noteWhole (const void* key)
    {
        if (master != nullptr) return master->noteWhole (key);
        if (hostInst() == nullptr) return false;
        const auto now = juce::Time::getMillisecondCounter();
        bool made = false;
        if (key == nullptr || key != lastCtl || now - lastChange > 800) { State s = captureState(); s.whole = wholeSnapshot(); pushStep (std::move (s)); made = true; }
        lastCtl = key; lastChange = now;
        updateUndoButtons();
        return made;
    }
private:

    int findState (const std::vector<State>& st) const
    {
        for (int i = (int) st.size() - 1; i >= 0; --i) if (st[(size_t) i].inst == selected) return i;
        return -1;
    }

    void stepHistory (std::vector<State>& from, std::vector<State>& to)
    {
        const int i = findState (from);
        if (i < 0 || hostInst() == nullptr) return;
        const State st = from[(size_t) i];
        from.erase (from.begin() + i);
        {
            State cur = captureState (st.whole != nullptr ? -1 : st.layer);
            if (st.whole != nullptr) cur.whole = wholeSnapshot();
            if (st.setName) { cur.setName = true; cur.name = hostInst()->name; }   // (a preset also changed the name)
            to.push_back (std::move (cur));
        }
        {
            const juce::ScopedLock sl (song.lock);
            auto& in = song.instruments[(size_t) selected];
            if (st.whole != nullptr)
            {
                Instrument r = *st.whole;   // (the audio, the root note, the owner and the output stay as they are now)
                if (! layers::isStack (r) && ! layers::isStack (in) && in.wtUser != nullptr) r.wtUser = in.wtUser;
                r.sample = std::move (in.sample); r.zones = std::move (in.zones); r.sampleRate = in.sampleRate; r.rootNote = in.rootNote; r.owner = in.owner; r.outTrack = in.outTrack;
                r.name = st.setName ? st.name : in.name;
                in = std::move (r);
            }
            else
            {
                const size_t n = juce::jmin (ctls.size(), st.vals.size());
                for (size_t k = 0; k < n; ++k) if (ctls[k]->host && ctls[k]->set) ctls[k]->set (in, st.vals[k]);
                layers::edit (in, st.layer, [&] (Instrument& s)
                {
                    for (size_t k = 0; k < n; ++k) if (! ctls[k]->host && ! ctls[k]->relayout && ctls[k]->set) ctls[k]->set (s, st.vals[k]);
                    if (st.extra.size() == (size_t) (Instrument::kMLfo * modsys::kCurve + 3))
                    {
                        for (int k = 0; k < Instrument::kMLfo; ++k) for (int p = 0; p < modsys::kCurve; ++p) s.mlCurve[(size_t) k][(size_t) p] = st.extra[(size_t) (k * modsys::kCurve + p)];
                        const size_t at = (size_t) (Instrument::kMLfo * modsys::kCurve);
                        s.envCurveA = st.extra[at]; s.envCurveD = st.extra[at + 1]; s.envCurveR = st.extra[at + 2];
                    }
                    s.engStash = st.stash;
                });
                if (st.setName) in.name = st.name;
            }
        }
        layerSel = st.layer;
        refresh();
        if (st.setName && onRenamed) onRenamed();
        if (onLayout) onLayout(); else relayout();   // the model may have changed: other groups (or another effect: other dials)
        if (onChanged) onChanged();
    }

    void updateUndoButtons() { undoBtn.setEnabled (canUndo()); redoBtn.setEnabled (canRedo()); }

public:
    // Another synth model for the shown sound (the box of the analog page, or the box of a layer card in the rack). The sound of the model that is left is remembered:
    // choosing it again brings it back. A model that was never chosen starts with every control on its default. One undo step.
    void switchEngine (int to)
    {
        if (hostInst() == nullptr) return;
        to = layers::isModel (to) ? to : juce::jlimit (0, 4, to);
        if (curInst()->engine == to) return;
        if (to == 8 && layers::isStack (*hostInst())) return;   // (0.3.271: the drum synth is a whole instrument, never a layer of a stack)
        const juce::String was = hostInst()->name;
        if (noteWhole (nullptr)) { undoStack.back().setName = true; undoStack.back().name = was; }   // undo brings the old name back too
        {
            const juce::ScopedLock sl (song.lock);
            editSound ([to] (Instrument& s) { layers::switchModel (s, to); });
        }
        afterStructure (hostInst()->name != was);
        if (curEngine == 4) repaint();
    }
private:

    void apply (Ctl& c, float v)
    {
        if (c.relayout) { switchEngine ((int) std::lround (v)); return; }
        noteChange (&c);
        {
            const juce::ScopedLock sl (song.lock);
            if (hostInst() != nullptr) writeCtl (c, song.instruments[(size_t) selected], layerSel, v);
        }
        changed();
        updateVaPwEnable(); updateModEnable();
        if (c.fxSlot >= 0 || &c == fxBypassCtl[0] || &c == fxBypassCtl[1] || &c == fxBypassCtl[2] || &c == fxBypassCtl[3]) syncFxPanels();   // another effect in a slot, or bypass: its panel follows
        if (onChanged) onChanged();
        if (c.reflow) { if (onLayout) onLayout(); else relayout(); }   // another effect: other dials
        if (curEngine == 4) repaint();
    }

    // Double-click resets a knob to the default of a fresh instrument
    double pointerFor (const std::function<float (const Instrument&)>& get, double lo, double hi) const
    {
        return juce::jlimit (lo, hi, (double) get (vaDefaults ? vaInit() : Instrument()));
    }
    bool vaDefaults = false;   // while the controls of the analog page are made: their double-click value is the init sound
    synfx::SynLook skinLook;     // the buttons, boxes and menus of the synth pages
    vaui::KnobLook vaLook;      // (before the controls: it must outlive them)
    struct VaPanel { juce::String name; int style; juce::Rectangle<float> r; juce::String title {}; };   // title: what is drawn (empty = the name)
    juce::String lastVaKey; int vaTabs[3] = { 0, 0, 0 };   // (the canvas: the tab of the oscillators, the envelopes, the LFOs)
    std::vector<VaPanel> vaPanels;           // the sections of the analog page, in design units (vaui::kDesignW x kDesignH)
    juce::Rectangle<float> vaFlowRect, vaStripRect;   // the box of the modulators and the strip of the stages above the page
    bool vaFill = false;
    int vaMaxH = 0;   // the height the page may take (0 = no limit): the analog panel shrinks to fit it, down to a readable size
    float vaScale = 1.0f, vaOffX = 10.0f; const float vaPad = 10.0f; const int vaTop = kTabsH + 46;   // (vaOffX: where the panel starts when the page is wider than it can grow; under the tab strip and the preset row)
    int vaFirstGroup = 1000, vaEndGroup = 1000;
    // the groups of the analog page: [vaFirstGroup, vaEndGroup)
    Ctl *vaEngineCtl = nullptr, *vaInitCtl = nullptr, *vaPrevCtl = nullptr, *vaNextCtl = nullptr, *vaImportCtl = nullptr, *vaDeleteCtl = nullptr;
    juce::ComboBox vaBank, vaVoice;
    std::unique_ptr<juce::FileChooser> vaChooser;
    juce::File vaImportDir;

    // the bank box again from the list of banks (after an import or a delete); selects bank `select` (or keeps the one that was shown when it is -1 and still there)
    void rebuildVaBanks (int select)
    {
        const int keep = vaBank.getSelectedItemIndex();
        vaBank.clear (juce::dontSendNotification);
        for (int c = 0; c < vaNumCategories(); ++c) vaBank.addItem (vaCategoryName (c), c + 1);
        int cat = select >= 0 ? select : keep;
        if (cat < 0 || cat >= vaNumCategories()) cat = 0;
        vaBank.setSelectedItemIndex (cat, juce::dontSendNotification);
        fillVoiceCombo (cat);
        vaVoice.setText ("choose a voice...", juce::dontSendNotification);
        if (selected >= 0 && selected < (int) song.instruments.size()) syncVaCombos (song.instruments[(size_t) selected]);
    }

    // IMPORT: AN1x voice banks (.syx) -> USER banks (one per file); the translation runs here, a bank of 128 voices takes a few seconds
    void importVaPresets()
    {
        vaChooser = std::make_unique<juce::FileChooser> ("Import AN1x voice banks (.syx files)",
                                                         vaImportDir.isDirectory() ? vaImportDir : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.syx", true);
        vaChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                                [safe = juce::Component::SafePointer<SynthPanel> (this)] (const juce::FileChooser& fc) { if (safe != nullptr) safe->importVaFiles (fc.getResults()); });
    }
    void importVaFiles (const juce::Array<juce::File>& files)
    {
        if (files.isEmpty()) return;
        vaImportDir = files[0].getParentDirectory();
        juce::String summary; int total = 0, firstCat = -1;
        juce::MouseCursor::showWaitCursor();
        for (const auto& f : files)
        {
            juce::MemoryBlock mb;
            if (! f.existsAsFile() || f.getSize() > 8 * 1024 * 1024 || ! f.loadFileAsData (mb)) { summary << f.getFileName() << ": could not be read (or it is not a voice bank: too big)\n"; continue; }
            VaImportReport rep;
            const auto items = vaImportBank (mb.getData(), mb.getSize(), rep);
            const int cat = vaImportCommit (items, "USER " + f.getFileNameWithoutExtension());
            if (cat >= 0) { if (firstCat < 0) firstCat = cat; total += rep.added; }
            summary << f.getFileName() << ": " << (rep.voices == 0 ? juce::String ("no AN1x voices found (it must be a bulk dump of a voice bank).") : rep.text()) << "\n";
        }
        juce::MouseCursor::hideWaitCursor();
        if (total > 0)
        {
            const bool ok = vaUserSave();
            rebuildVaBanks (firstCat);
            if (! ok) summary << "(The presets could not be saved to the user file: they are gone when you quit.)\n";
        }
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Import presets", summary.trimEnd());
    }

    // DELETE: the preset shown in the Voice box, or the bank shown in the Bank box, when they are the user's own
    void showVaDeleteMenu()
    {
        int presetIdx = vaVoice.getSelectedId() >= 101 ? vaVoice.getSelectedId() - 101 : -1;
        if (presetIdx < 0 && selected >= 0 && selected < (int) song.instruments.size()) presetIdx = vaFindPreset (song.instruments[(size_t) selected].name);
        const bool presetOk = presetIdx >= kVaNumPresets && presetIdx < vaNumPresets();
        const int bankCat = vaBank.getSelectedItemIndex();
        const bool bankOk = bankCat >= kVaFirstUserCategory && bankCat < vaNumCategories();
        juce::PopupMenu m;
        m.addItem (1, presetOk ? "Delete the preset \"" + juce::String (vaPresetName (presetIdx)) + "\"" : juce::String ("Delete the preset (choose one of your own first)"), presetOk);
        m.addItem (2, bankOk ? "Delete the bank \"" + juce::String (vaCategoryName (bankCat)) + "\" (" + juce::String (vaUserPresetsInBank (bankCat)) + " presets)" : juce::String ("Delete the bank (choose a USER bank first)"), bankOk);
        m.addSeparator();
        m.addItem (3, "The factory presets cannot be deleted", false);
        juce::Component* anchor = vaDeleteCtl != nullptr && vaDeleteCtl->bt != nullptr ? (juce::Component*) vaDeleteCtl->bt.get() : (juce::Component*) this;
        const juce::String presetName = presetOk ? juce::String (vaPresetName (presetIdx)) : juce::String(), bankName = bankOk ? juce::String (vaCategoryName (bankCat)) : juce::String();
        const int nInBank = bankOk ? vaUserPresetsInBank (bankCat) : 0;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (anchor), [safe = juce::Component::SafePointer<SynthPanel> (this), presetIdx, bankCat, presetName, bankName, nInBank] (int r)
        {
            if (safe == nullptr || (r != 1 && r != 2)) return;
            const bool wholeBank = r == 2;
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, wholeBank ? "Delete the bank" : "Delete the preset",
                wholeBank ? "Delete the bank \"" + bankName + "\" with its " + juce::String (nInBank) + " presets? Import the file again to get them back."
                          : "Delete the preset \"" + presetName + "\"? Import the file again to get it back.",
                "Delete", "Cancel", safe.getComponent(),
                juce::ModalCallbackFunction::create ([safe, presetIdx, bankCat, wholeBank] (int ok) { if (ok == 1 && safe != nullptr) safe->deleteVaPresets (wholeBank, presetIdx, bankCat); }));
        });
    }
    void deleteVaPresets (bool wholeBank, int presetIdx, int bankCat)
    {
        const bool done = wholeBank ? vaUserRemoveBank (bankCat) > 0 : vaUserRemovePreset (presetIdx);
        if (! done) return;
        vaUserSave();
        rebuildVaBanks (wholeBank ? 0 : juce::jmin (bankCat, vaNumCategories() - 1));
        if (onChanged) onChanged();
    }

    // ---- the preset bar of the other engines (0.3.126): factory presets (SynthPresets.h), the user's own (SAVE...), previous / next, INIT.
    //      A preset replaces every sound control and names the instrument (one undo step); the sample, the root note, the imported wavetable and the owner stay.
    juce::Rectangle<int> railBox;
    juce::ComboBox pBank, pVoice;
    juce::TextButton pInit, pPrev, pNext, pSave, pDel;
    int presetBankEngine = -1;
    static constexpr int kFactoryId = 1000, kUserId = 100000;   // (the factory presets are ~1000 in all: the ids must not run into the user's)
    static juce::StringArray presetBanks (int engine)   // the banks of the factory presets of an engine, in order, then USER
    {
        juce::StringArray b;
        for (int i : synFactoryOf (engine)) b.addIfNotAlreadyThere (synFactory()[(size_t) i].bank);
        b.add ("USER");
        return b;
    }
    void rebuildPresetBanks (int engine)
    {
        pBank.clear (juce::dontSendNotification);
        const auto banks = presetBanks (engine);
        for (int i = 0; i < banks.size(); ++i) pBank.addItem (banks[i], i + 1);
        presetBankEngine = engine;
    }
    void fillPresetVoices (int bank)
    {
        pVoice.clear (juce::dontSendNotification);
        const auto banks = presetBanks (presetBankEngine);
        if (bank < 0 || bank >= banks.size()) return;
        if (banks[bank] == "USER") { for (int i : synUserOf (presetBankEngine)) pVoice.addItem (synUser()[(size_t) i].name, kUserId + i); }
        else for (int i : synFactoryOf (presetBankEngine)) if (banks[bank] == synFactory()[(size_t) i].bank) pVoice.addItem (synFactory()[(size_t) i].name, kFactoryId + i);
    }
    // what the bar shows for the instrument: its engine's banks, and the preset it is named after (or "(custom)")
    void syncPresetRow (const Instrument& in)
    {
        if (presetBankEngine != in.engine || pBank.getNumItems() == 0) rebuildPresetBanks (in.engine);
        int id = 0, bank = -1;
        const int fi = synFactoryIndex (in.engine, in.name);
        if (fi >= 0) { id = kFactoryId + fi; bank = presetBanks (in.engine).indexOf (synFactory()[(size_t) fi].bank); }
        else for (int u : synUserOf (in.engine)) if (synUser()[(size_t) u].name == in.name) { id = kUserId + u; bank = presetBanks (in.engine).size() - 1; }
        if (id != 0 && bank >= 0) { pBank.setSelectedItemIndex (bank, juce::dontSendNotification); fillPresetVoices (bank); pVoice.setSelectedId (id, juce::dontSendNotification); }
        else
        {
            if (pBank.getSelectedId() == 0) pBank.setSelectedItemIndex (0, juce::dontSendNotification);
            fillPresetVoices (pBank.getSelectedItemIndex());
            pVoice.setText ("(custom)", juce::dontSendNotification);
        }
    }
    // a preset of a model goes to the shown sound; a preset of a stack (engine 5) replaces the whole synth
    void applySynPreset (const Instrument& preset)
    {
        if (hostInst() == nullptr) return;
        if (noteWhole (nullptr)) { undoStack.back().setName = true; undoStack.back().name = hostInst()->name; }   // undo brings the old name back too
        {
            const juce::ScopedLock sl (song.lock);
            if (preset.engine == 5) { synApplyPreset (song.instruments[(size_t) selected], preset); layerSel = 0; }
            else editSound ([&preset] (Instrument& s) { synApplyPreset (s, preset); });
        }
        afterStructure (true);
    }
    void applyPresetId (int id)
    {
        if (id >= kUserId) { if (id - kUserId < (int) synUser().size()) applySynPreset (synUserInstrument (id - kUserId)); }
        else if (id >= kFactoryId && id - kFactoryId < (int) synFactory().size()) applySynPreset (synFactoryInstrument (id - kFactoryId));
    }
    std::vector<int> presetIds (int engine) const   // every preset of the engine in the order of the Bank / Voice boxes (bank by bank), factory first, then the user's
    {
        std::vector<int> ids;
        for (const auto& b : presetBanks (engine)) for (int i : synFactoryOf (engine)) if (b == synFactory()[(size_t) i].bank) ids.push_back (kFactoryId + i);
        for (int i : synUserOf (engine)) ids.push_back (kUserId + i);
        return ids;
    }
    int currentPresetId() const
    {
        const auto* in = curInst();
        if (in == nullptr) return 0;
        const int fi = synFactoryIndex (in->engine, in->name);
        if (fi >= 0) return kFactoryId + fi;
        for (int u : synUserOf (in->engine)) if (synUser()[(size_t) u].name == in->name) return kUserId + u;
        return 0;
    }
    void stepPreset (int d)
    {
        const auto* in = curInst();
        if (in == nullptr) return;
        const auto ids = presetIds (in->engine);
        if (ids.empty()) return;
        const int cur = currentPresetId();
        int at = (int) (std::find (ids.begin(), ids.end(), cur) - ids.begin());
        at = at >= (int) ids.size() ? (d > 0 ? 0 : (int) ids.size() - 1) : (at + d + (int) ids.size()) % (int) ids.size();
        applyPresetId (ids[(size_t) at]);
    }
    void initPreset()
    {
        const auto* in = curInst();
        if (in == nullptr) return;
        applySynPreset (defaultSynth (in->engine));
    }
    // SAVE...: asks for a name (the name of the instrument is the default); a preset of the same name is replaced; the instrument takes the name
    void askSavePreset()
    {
        const auto* in = curInst();
        if (in == nullptr) return;
        const juce::String def = synFactoryIndex (in->engine, in->name) >= 0 || in->name.isEmpty() ? "My " + juce::String (in->name.isEmpty() ? "preset" : in->name) : in->name;
        auto* w = new juce::AlertWindow ("Save preset", "The name of the preset (a preset of the same name is replaced). It is kept in the USER bank of this engine.", juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", def);
        w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<SynthPanel> (this), w] (int r) { if (r == 1 && safe != nullptr) safe->saveUserPreset (w->getTextEditorContents ("name")); }), true);
    }
    void saveUserPreset (const juce::String& name)
    {
        if (hostInst() == nullptr || name.trim().isEmpty()) return;
        synUserEnsureLoaded();
        const juce::String nm = name.trim().substring (0, 40);
        {
            const juce::ScopedLock sl (song.lock);
            editSound ([&nm] (Instrument& s) { s.name = nm; });
            synUserAdd (*curInst(), nm);
        }
        synUserSave();
        rebuildPresetBanks (curInst()->engine);
        syncPresetRow (*curInst());
        if (onRenamed) onRenamed();
        if (onChanged) onChanged();
    }
    // DELETE...: the preset shown, when it is one of the user's own
    void showPresetDeleteMenu()
    {
        const int id = currentPresetId();
        const bool userOk = id >= kUserId && id - kUserId < (int) synUser().size();
        const juce::String nm = userOk ? synUser()[(size_t) (id - kUserId)].name : juce::String();
        juce::PopupMenu m;
        m.addItem (1, userOk ? "Delete the preset \"" + nm + "\"" : juce::String ("Delete the preset (choose one of your own first)"), userOk);
        m.addSeparator();
        m.addItem (2, "The factory presets cannot be deleted", false);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&pDel), [safe = juce::Component::SafePointer<SynthPanel> (this), nm] (int r)
        {
            if (safe == nullptr || r != 1) return;
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Delete the preset", "Delete the preset \"" + nm + "\"? This cannot be undone.", "Delete", "Cancel", safe.getComponent(),
                juce::ModalCallbackFunction::create ([safe, nm] (int ok) { if (ok == 1 && safe != nullptr) safe->deleteUserPreset (nm); }));
        });
    }
    void deleteUserPreset (const juce::String& name)
    {
        const auto* in = curInst();
        if (in == nullptr) return;
        for (int u : synUserOf (in->engine))
            if (synUser()[(size_t) u].name == name) { synUser().erase (synUser().begin() + u); break; }
        synUserSave();
        rebuildPresetBanks (in->engine);
        syncPresetRow (*in);
    }
    void setupPresetRow()
    {
        synUserEnsureLoaded();
        for (auto* cb : { &pBank, &pVoice }) { cb->setWantsKeyboardFocus (false); styleVaCombo (*cb, vaui::style (0)); addChildComponent (*cb); }
        pBank.onChange = [this] { fillPresetVoices (pBank.getSelectedItemIndex()); pVoice.setText ("choose a voice...", juce::dontSendNotification); };
        pVoice.onChange = [this] { const int id = pVoice.getSelectedId(); if (id >= kFactoryId) applyPresetId (id); };
        pBank.setTooltip ("The bank of presets of this engine: the factory banks, then USER (the presets you save with SAVE...)");
        pVoice.setTooltip ("The preset: replaces every sound control of this instrument (the sample, the root note and an imported wavetable stay) and names it. Undo brings the old sound back.");
        auto setup = [this] (juce::TextButton& b, const char* text, const char* tipText, std::function<void()> fn) { b.setButtonText (text); b.setTooltip (tipText); b.setWantsKeyboardFocus (false); b.onClick = std::move (fn); addChildComponent (b); };
        setup (pInit, "INIT VOICE", "Back to the default sound of this engine: every control on its default. Undo brings the old sound back.", [this] { initPreset(); });
        setup (pPrev, "<", "The previous preset of this engine", [this] { stepPreset (-1); });
        setup (pNext, ">", "The next preset of this engine", [this] { stepPreset (1); });
        setup (pSave, "SAVE...", "Save the sound of this instrument as a preset of your own (USER bank of this engine). A preset of the same name is replaced.", [this] { askSavePreset(); });
        setup (pDel, "DELETE...", "Delete the preset that is shown, when it is one of your own. The factory presets cannot be deleted.", [this] { showPresetDeleteMenu(); });
    }

    // the preset bar of a layered synth says which layer it works on
    int presetDx() const { const auto* h = hostInst(); return h != nullptr && layers::isStack (*h) ? 78 : 0; }
    void paintLayerTag (juce::Graphics& g) const
    {
        const auto* h = hostInst();
        if (h == nullptr || ! layers::isStack (*h)) return;
        g.setColour (layers::colourOn (layerSel, synfx::light()));
        g.setFont (uiFont (13.0f, true));
        g.drawText ("LAYER " + juce::String (layers::ordinal (*h, layerSel)), 16, kTabsH + 2, 76, 36, juce::Justification::centredLeft, false);
    }

    static void styleVaCombo (juce::ComboBox& cb, const vaui::Style& st)
    {
        (void) st;   // (0.3.210: one set of colours, the ones of the look: a well with a hairline, the ink of the look, the accent on the arrow)
        cb.setColour (juce::ComboBox::backgroundColourId, synfx::plate()); cb.setColour (juce::ComboBox::textColourId, synfx::ink());
        cb.setColour (juce::ComboBox::outlineColourId, synfx::edge()); cb.setColour (juce::ComboBox::arrowColourId, synfx::accent (0).b);
    }
    void fillVoiceCombo (int cat)
    {
        vaVoice.clear (juce::dontSendNotification);
        for (int i = 0; i < vaNumPresets(); ++i) if (vaPresetCategory (i) == cat) vaVoice.addItem (vaPresetName (i), 101 + i);
    }
    void syncVaCombos (const Instrument& in)
    {
        const int cur = vaFindPreset (in.name);
        if (cur >= 0) { vaBank.setSelectedItemIndex (vaPresetCategory (cur), juce::dontSendNotification); fillVoiceCombo (vaPresetCategory (cur)); vaVoice.setSelectedId (101 + cur, juce::dontSendNotification); }
        else
        {
            if (vaBank.getSelectedId() == 0) { vaBank.setSelectedItemIndex (0, juce::dontSendNotification); fillVoiceCombo (0); }
            vaVoice.setText ("(custom)", juce::dontSendNotification);
        }
    }

    // The analog page: fixed places (design units) scaled to the width of the page; the header holds the preset boxes
    void layoutVa (int width, bool place)
    {
        const float railPx = (float) kRailBtnW;   // the page buttons of the rail (PLAY, SOUND, FX: the analog engine has no MOD page) stand left of the panel
        const auto ext = vaExtent();   // (the standard design size, or more when the user moved panels outwards)
        const float wScale = ((float) width - railPx - 2.0f * vaPad) / ext.x;
        float sc = wScale;
        if (vaMaxH > 0) sc = vaFill ? juce::jmax (((float) vaMaxH - (float) vaTop - 10.0f) / ext.y, juce::jmin (wScale, kMinZoom)) : juce::jmax (juce::jmin (wScale, ((float) vaMaxH - (float) vaTop - 10.0f) / ext.y), juce::jmin (wScale, kMinZoom));
        vaScale = juce::jlimit (0.38f, 1.4f, sc);
        vaOffX = railPx + juce::jmax (vaPad, ((float) width - railPx - ext.x * vaScale) * 0.5f);
        const int barH = juce::jmax (railDesignH(), juce::roundToInt (ext.y * vaScale));
        layoutH = vaTop + barH + 10;
        railBox = { 2, vaTop, kRailBtnW - 4, barH };   // the black bar behind the page buttons (0.3.133)
        edOx = vaOffX; edOy = (float) vaTop; edZ = vaScale;
        if (! place) return;
        const int right = width, dx = presetDx();
        layoutPresetRow (width);          // (hides the preset bar of the other engines)
        {
            static const int order[3] = { 3, 0, 2 };
            for (int i = 0; i < 3; ++i) { pageBtn[order[i]].setVisible (true); pageBtn[order[i]].setBounds (8, vaTop + 4 + i * kRailStep, kRailBtnW - 16, kRailBtnH); }
            pageBtn[1].setVisible (false);
        }
        const int hy = kTabsH + 7;       // the row of the preset boxes
        vaBank.setVisible (true); vaVoice.setVisible (true);
        vaBank.setBounds (60 + dx, hy, 150, 24); vaVoice.setBounds (276 + dx, hy, 210, 24);
        for (auto& g : groups) if (g.widget != nullptr) g.widget->setVisible (false);   // (the curve pictures of the MOD page)
        for (auto& c : ctls)
        {
            const bool mine = c->group >= vaFirstGroup && c->group < vaEndGroup;
            juce::Component* comp = c->sl ? (juce::Component*) c->sl.get() : c->cb ? (juce::Component*) c->cb.get() : c->sel ? (juce::Component*) c->sel.get() : (juce::Component*) c->bt.get();
            comp->setVisible (mine && c.get() != vaEngineCtl);   // (the model is chosen in the rack; its box stays as the control behind it)
            if (! mine) continue;
            if (c.get() == vaEngineCtl) continue;
            else if (c.get() == vaInitCtl) comp->setBounds (498 + dx, hy, 104, 24);
            else if (c.get() == vaPrevCtl) comp->setBounds (610 + dx, hy, 28, 24);
            else if (c.get() == vaNextCtl) comp->setBounds (642 + dx, hy, 28, 24);
            else if (c.get() == vaImportCtl || c.get() == vaDeleteCtl)
            {
                const bool room = 682 + dx + 92 + 8 + 92 < right - 8;   // (a narrow page has no room for them: the buttons wait for a wider one)
                comp->setBounds ((c.get() == vaImportCtl ? 682 : 782) + dx, hy, 92, 24);
                comp->setVisible (room);
            }
            else { const auto cl = vaMapCell (c->cell); comp->setBounds (juce::Rectangle<float> (vaOffX + cl.getX() * vaScale, (float) vaTop + cl.getY() * vaScale, cl.getWidth() * vaScale, cl.getHeight() * vaScale).toNearestInt()); }
        }
        layoutEditorButtons (width);
    }

    void paintVa (juce::Graphics& g)
    {
        const int w = getWidth();
        const auto fr = vaui::frame();
        g.fillAll (fr.page);
        g.setColour (fr.bar);
        g.fillRoundedRectangle (4.0f, (float) kTabsH + 2.0f, (float) w - 8.0f, 36.0f, 8.0f);
        g.setColour (fr.text);
        g.setFont (uiFont (13.0f, true));
        g.drawText ("BANK", 16 + presetDx(), kTabsH + 2, 44, 36, juce::Justification::centredLeft, false);
        g.drawText ("VOICE", 220 + presetDx(), kTabsH + 2, 56, 36, juce::Justification::centredLeft, false);
        paintLayerTag (g);
        paintRailBar (g, synfx::skinTheme());   // the black bar of the page buttons (0.3.133)
        const Instrument* cur = curInst();
        g.saveState();
        g.addTransform (juce::AffineTransform::scale (vaScale).translated (vaOffX, (float) vaTop));
        for (size_t pi = 0; pi < vaPanels.size(); ++pi)
        {
            const auto pl = vaPlace ((int) pi);   // (a panel the user moved or scaled is drawn there)
            paintVaPanel (g, (int) pi, pl.x, pl.y, pl.s, cur);
        }
        if (cur != nullptr) { vaui::drawStageStrip (g, vaStripRect, *cur); vaui::drawModTags (g, vaFlowRect, *cur); }
        g.restoreState();
    }

    // one panel of the analog page with its top left corner at (x, y), at the scale s
    void paintVaPanel (juce::Graphics& g, int pi, float x, float y, float s, const Instrument* cur) const
    {
        const auto& p = vaPanels[(size_t) pi];
        juce::Graphics::ScopedSaveState save (g);
        g.addTransform (juce::AffineTransform::translation (-p.r.getX(), -p.r.getY()).scaled (s).translated (x, y));
        const int hue = p.style == synfx::kScreen ? synfx::kFilter : p.style;
        const auto body = p.r.withTrimmedTop (vaui::kTitleH);
        if (vaCanvas())
        {
            g.setColour (synfx::plate()); g.fillRoundedRectangle (p.r, 8.0f);
            g.setColour (synfx::accent (hue).b.withAlpha (0.55f)); g.drawRoundedRectangle (p.r.reduced (0.5f), 8.0f, 1.0f);
            g.setColour (synfx::accent (hue).a); g.setFont (uiFont (12.5f, true));
            g.drawText ((p.title.isNotEmpty() ? p.title : p.name).toUpperCase(), p.r.withHeight ((float) vaui::kTitleH).withTrimmedLeft (10.0f), juce::Justification::centredLeft, false);
        }
        else
        {
            synfx::panel (g, p.r, hue, 9.0f);
            synfx::banner (g, { p.r.getX(), p.r.getY(), p.r.getWidth(), (float) vaui::kTitleH }, hue, p.title.isNotEmpty() ? p.title : p.name, 11.5f, 9.0f);
        }
        if (p.style == 4 && cur != nullptr) vaui::drawFilterDisplay (g, body.reduced (8.0f, 8.0f), *cur);
    }

    // The classic page (engines 0 - 3): ONE fixed arrangement per engine, like the analog page. The groups are flowed once at a design
    // size (the basic groups first, the advanced groups on rows of their own), and that picture is scaled evenly to the window.
    // (a knob cell is 68 x 90 like on the analog page: the same dial, name above, value box below)
    static constexpr int kCw = 64, kKh = 84, kHead = 22, kPad = 8, kGap = 8, kNameW = 80, kBw = 96, kBoxH = 18, kRowH = kHead + kKh + 8, kFlowW = 1320;
    // the boxes in design units (the page without the rail: it starts at 0). A box has the natural size of its group; s is the scale the user gave the group (1 = natural), so it stands there as (w * s) x (h * s)
    // 0.3.194: the pages follow the signal chain. A line of a page is a list of stages; every stage has a label strip at its left and holds its groups in order.
    struct StageTag { juce::String label; juce::Rectangle<int> box; };
    struct Sect { const char* label; std::vector<const char*> groups; };
    using Rows = std::vector<std::vector<Sect>>;
    static constexpr int kTagW = 22;
    struct ClassicPlan { std::vector<juce::Rectangle<int>> box; std::vector<float> s; std::vector<StageTag> tags; int w = 1, h = 1; };
    // ---- 0.3.135: sections the user moved or scaled ("LAYOUT" button): per engine, page and section name; kept in Config::synthLayout (one line "engine/page/name|x|y|scale")
    struct Place { float x = 0.0f, y = 0.0f, s = 1.0f; };
    mutable std::map<juce::String, Place> placeCache; mutable juce::String placeSrc;
    const std::map<juce::String, Place>& placeMap() const
    {
        const auto& src = Config::get().synthLayout;
        if (src != placeSrc)
        {
            placeSrc = src; placeCache.clear();
            for (const auto& ln : juce::StringArray::fromLines (src))
            {
                const auto t = juce::StringArray::fromTokens (ln, "|", "");
                if (t.size() == 4) placeCache[t[0]] = { t[1].getFloatValue(), t[2].getFloatValue(), juce::jlimit (0.5f, 2.0f, t[3].getFloatValue()) };
            }
        }
        return placeCache;
    }
    static void storePlaces (const std::map<juce::String, Place>& m)
    {
        juce::String s;
        for (const auto& kv : m) s << kv.first << "|" << juce::String (kv.second.x, 1) << "|" << juce::String (kv.second.y, 1) << "|" << juce::String (kv.second.s, 3) << "\n";
        Config::get().synthLayout = s;
    }
    juce::String placeKey (int gi) const { return juce::String (curEngine) + "/" + juce::String (pageNow()) + "/" + groups[(size_t) gi].name; }
    // the left rail (0.3.126): the page buttons (PLAY, SOUND, MOD, FX; no MOD with the analog engine) and, with the other engines, the four macros two by two under them.
    // It is part of the plan (design units), so it scales with the page.
    // 0.3.135: the rail is ONE size on every engine and page, in real pixels (it does not scale with the page: it was bigger on the PLAY and FX pages, and narrower with the Analog VA and Layers engines)
    static constexpr int kRailW = 144, kRailBtnW = 144, kRailBtnH = 26, kRailStep = 30;
    int railDesignW() const { return kRailW; }
    int railButtons() const { return noModPage() ? 3 : 4; }
    int railMacroY() const { return 4 + railButtons() * kRailStep + 4; }
    int railToolY() const { return railMacroY() + (noModPage() ? 0 : kHead + 2 * kKh + 8) + 4; }   // (0.3.135: under the macros: the LAYOUT and RESET buttons)
    int railDesignH() const { return railToolY() + 2 * kRailStep + 4; }
    int flowW() const { return kFlowW - 152; }   // (the rail is not part of the plan since 0.3.135: 152 = the old rail)
    // the SOUND page of the four classic engines: 1 source, 2 filter, 3 shape (distortion, tone, thickening), 4 amplifier - read from left to right and from top to bottom
    static const Rows& soundRows (int eng)
    {
        static const Sect shape { "3  SHAPE", { "DRIVE", "CHARACTER", "OUTPUT", "FATTEN" } }, amp { "4  AMP", { "AMP" } };
        static const Sect filter { "2  FILTER", { "FILTER", "FILTER PLUS" } };
        static const Rows r0 = { { { "1  SOURCE", { "OSC 1", "OSC FM", "OSC 2", "FM" } } },
                                 { { "1  SOURCE", { "SUB / NOISE", "UNISON", "PITCH ENV" } }, filter },
                                 { shape, amp } };
        static const Rows r1 = { { { "1  SOURCE", { "WAVETABLE", "WT LAYER B", "WT WARP 2", "WT MOTION" } } },
                                 { { "1  SOURCE", { "OSC 1", "OSC 2", "OSC FM", "FM" } } },
                                 { { "1  SOURCE", { "SUB / NOISE", "UNISON", "PITCH ENV" } }, filter },
                                 { shape, amp } };
        static const Rows r2 = { { { "1  SOURCE", { "GRANULAR", "GRAIN PITCH", "GRAIN MOVE" } } },
                                 { { "1  SOURCE", { "GRAIN BODY", "GRAIN CHAOS", "OSC 1", "OSC 2" } } },
                                 { { "1  SOURCE", { "SUB / NOISE", "PITCH ENV" } }, filter },
                                 { shape, amp } };
        static const Rows r3 = { { { "1  SOURCE", { "ADDITIVE", "ADD SPECTRUM B", "ADD MOTION" } } },
                                 { { "1  SOURCE", { "ADD SPACE", "OSC 1", "OSC 2" } } },
                                 { { "1  SOURCE", { "SUB / NOISE", "PITCH ENV" } }, filter },
                                 { shape, amp } };
        static const Rows r7 = { { { "1  SOURCE", { "VOWEL A", "VOWEL B", "FORMANTS" } } },
                                 { { "1  SOURCE", { "EXCITATION", "EXPRESSION", "MOUTH", "MOVEMENT" } } },
                                 { { "1  SOURCE", { "OSC 1", "SUB / NOISE", "PITCH ENV" } }, filter },
                                 { shape, amp } };
        return eng == 0 ? r0 : eng == 1 ? r1 : eng == 2 ? r2 : eng == 7 ? r7 : r3;
    }
    // the MOD page: the envelopes, the LFOs, then the matrix that joins them to the sound
    static const Rows& modRows()
    {
        static const Rows r = { { { "ENVELOPES", { "ENV 1", "ENV 2", "ENV 3" } } }, { { "LFOS", { "LFO 1", "LFO 2", "LFO 3" } } }, { { "LFOS", { "LFO 4", "LFO 5" } } }, { { "ROUTING", { "MATRIX" } } } };
        return r;
    }
    const Rows* stageRows() const
    {
        if (curEngine < 0 || curEngine > 3) return nullptr;
        return pageNow() == 0 ? &soundRows (curEngine) : pageNow() == 1 ? &modRows() : nullptr;
    }
    // Places the groups `in` (of the sizes W x H) along `spec` from the height y0 on, a line broken where it would pass `limit`. The boxes of a line get one height and the lines
    // one width (a line that is much shorter stays as it is); the label strips of lines that start with the same stage are one strip. Returns the right edge and the bottom.
    juce::Point<int> flowStages (const Rows& spec, std::vector<size_t> in, const std::vector<int>& W, const std::vector<int>& H, std::vector<juce::Rectangle<int>>& box, std::vector<StageTag>& tags, int y0, int limit) const
    {
        struct Seg { juce::String label; std::vector<size_t> g; };
        std::vector<std::vector<Seg>> lines;
        const int tagW = kTagW + 4;
        for (const auto& row : spec)
        {
            std::vector<Seg> line; int x = kPad;
            for (const auto& sect : row)
            {
                bool open = false;
                for (const char* n : sect.groups)
                    for (size_t k = 0; k < in.size(); ++k)
                    {
                        const size_t gi = in[k];
                        if (groups[gi].name != juce::String (n)) continue;
                        const int add = (open ? 0 : tagW + (line.empty() ? 0 : kGap)) + W[gi];
                        if (x + add > limit - kPad && ! line.empty()) { lines.push_back (line); line.clear(); x = kPad; open = false; }
                        if (! open) { x += tagW + (line.empty() ? 0 : kGap); line.push_back ({ sect.label, {} }); open = true; }
                        line.back().g.push_back (gi); x += W[gi] + kGap;
                        in.erase (in.begin() + (std::ptrdiff_t) k); break;
                    }
            }
            if (! line.empty()) lines.push_back (line);
        }
        if (! in.empty()) lines.push_back ({ { juce::String(), in } });   // (a group that no stage names: a last line of its own)
        struct Done { std::vector<size_t> g; std::vector<size_t> t; std::vector<std::vector<size_t>> seg; int right = 0; };
        std::vector<Done> done;
        int y = y0, right = 0;
        for (const auto& line : lines)
        {
            Done d; int x = kPad, h = 0;
            for (const auto& s : line) for (size_t gi : s.g) h = juce::jmax (h, H[gi]);
            for (const auto& s : line)
            {
                if (x > kPad) x += kGap;
                d.t.push_back (tags.size()); tags.push_back ({ s.label, { x, y, s.label.isEmpty() ? 0 : kTagW, h } });
                if (s.label.isNotEmpty()) x += tagW;
                d.seg.push_back (s.g);
                for (size_t gi : s.g) { box[gi] = { x, y, W[gi], groups[gi].fixedH > 0 || groups[gi].rail ? H[gi] : h }; d.g.push_back (gi); x += W[gi] + kGap; d.right = box[gi].getRight(); }
            }
            right = juce::jmax (right, d.right); done.push_back (d); y += h + kGap;
        }
        for (const auto& d : done)   // one right edge: what is left of a line is shared out over its groups (their dials are centred in them)
        {
            const int left = right - d.right;
            int grow = 0; for (size_t gi : d.g) if (groups[gi].fixedW == 0 && ! groups[gi].placeFn) ++grow;
            if (left <= 0 || grow == 0 || left * 5 > right * 2) continue;
            int add = 0, given = 0, k = 0;
            for (size_t s = 0; s < d.seg.size(); ++s)
            {
                tags[d.t[s]].box.translate (add, 0);
                for (size_t gi : d.seg[s])
                {
                    box[gi].translate (add, 0);
                    if (groups[gi].fixedW != 0 || groups[gi].placeFn) continue;
                    const int e = ++k == grow ? left - given : left / grow;
                    box[gi].setWidth (box[gi].getWidth() + e); add += e; given += e;
                }
            }
        }
        for (size_t a = 0; a + 1 < done.size(); ++a)   // lines that begin with the same stage share one strip
        {
            auto& first = tags[done[a].t.front()];
            if (first.label.isEmpty() || first.box.getHeight() == 0) continue;
            for (size_t b = a + 1; b < done.size() && tags[done[b].t.front()].label == first.label; ++b)
            {
                auto& next = tags[done[b].t.front()];
                first.box.setBottom (next.box.getBottom()); next.box.setHeight (0);
            }
        }
        return { right, y - kGap };
    }
    // the label strip of a stage: its name from bottom to top, in the colours of what the stage does
    static void paintStageTag (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& label, float z)
    {
        if (label.isEmpty() || r.getHeight() < 2.0f) return;
        const int hue = label.contains ("FILTER") ? synfx::kFilter : label.contains ("AMP") ? synfx::kAmp : label.contains ("SHAPE") || label.contains ("OUTPUT") || label.contains ("FX") ? synfx::kTone
                      : label.contains ("SOURCE") || label.contains ("OSC") || label.contains ("ENGINE") || label.contains ("SUB") ? synfx::kSource : synfx::kMotion;
        const auto a = synfx::accent (hue);
        g.setColour (a.b.withAlpha (0.13f)); g.fillRoundedRectangle (r, 6.0f * z);
        g.setColour (a.b.withAlpha (0.5f)); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f * z, 1.0f);
        juce::Graphics::ScopedSaveState save (g);
        g.addTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi, r.getCentreX(), r.getCentreY()));
        g.setColour (a.a); g.setFont (uiFont (juce::jmax (8.0f, 11.0f * z), true));
        g.drawText (label, juce::Rectangle<float> (r.getHeight(), r.getWidth()).withCentre (r.getCentre()), juce::Justification::centred, false);
    }
    mutable int flowOverride = 0;
    int leadAfter = 0;   // the group the source group of an engine stands behind (OSC 2)
    bool leadOn (const Group& g) const { return g.lead && g.page == 0 && curEngine >= 1 && curEngine <= 3; }
    // 2 or 3 boxes with dials: the boxes stand in a column right of the dials when that is narrower than the boxes side by side in the header
    static bool comboColumn (int nK, int nC, int cw) { return nC >= 2 && nC <= 3 && nK >= 1 && nK * cw + kBw < kNameW + nC * kBw; }
    ClassicPlan classicPlan() const
    {
        std::vector<int> nKnobs (groups.size(), 0), nCombos (groups.size(), 0);
        for (auto& c : ctls) { if (! ctlOn (*c)) continue; if (c->sl) ++nKnobs[(size_t) c->group]; else ++nCombos[(size_t) c->group]; }
        ClassicPlan p;
        p.box.assign (groups.size(), {});
        p.s.assign (groups.size(), 1.0f);
        const auto& moved = placeMap();
        int bottom = 0; bool flowed = false;
        std::vector<std::vector<size_t>> rows;   // the groups of every row of the flow
        const Rows* staged = stageRows();
        std::vector<size_t> seq (groups.size());   // the flow order: on the other pages the order the groups were made in, unless a group has an `order` of its own (the MOD page)
        for (size_t i = 0; i < seq.size(); ++i) seq[i] = i;
        const auto keyOf = [this] (size_t a) { return groups[a].order != 0 ? groups[a].order * 2 : (leadOn (groups[a]) ? leadAfter * 2 + 1 : (int) a * 2); };
        std::stable_sort (seq.begin(), seq.end(), [&keyOf] (size_t a, size_t b) { return keyOf (a) < keyOf (b); });
        const int x0 = kPad;   // (the page starts right of the rail, which is outside the plan)
        const int limit = flowW() - kPad;
        int x = x0, y = 0, right = 0, rowH = kRowH, stagedH = 0;
        bool advRow = false;
        std::vector<int> W (groups.size(), 0), H (groups.size(), 0);
        std::vector<size_t> pending;
        for (const size_t gi : seq)
        {
            if (! shown (groups[gi])) continue;
            if (groups[gi].rail) { p.box[gi] = { 4, railMacroY(), kRailW - 8, kHead + 2 * kKh + 8 }; continue; }   // (in pixels, at the left of the page)
            const int cwg0 = groups[gi].cw > 0 ? groups[gi].cw : kCw;
            const bool colMode = groups[gi].fixedW == 0 && ! groups[gi].placeFn && comboColumn (nKnobs[gi], nCombos[gi], cwg0);   // 0.3.135: the boxes stand in a column right of the dials instead of a wide header row
            const int w = groups[gi].fixedW > 0 ? groups[gi].fixedW : colMode ? nKnobs[gi] * cwg0 + kBw + 2 * kPad : juce::jmax (nKnobs[gi] * cwg0, kNameW + nCombos[gi] * kBw) + 2 * kPad;
            int h = groups[gi].fixedH > 0 ? groups[gi].fixedH : kRowH;
            if (groups[gi].wrap > 0) h += juce::jmax (0, (nKnobs[gi] - 1) / groups[gi].wrap) * kKh;   // (more dials than fit in one row)
            W[gi] = w; H[gi] = h;
            if (const auto it = moved.find (placeKey ((int) gi)); it != moved.end())   // put there by the user: out of the flow
            {
                const float sc = it->second.s;
                p.box[gi] = { juce::roundToInt (it->second.x), juce::roundToInt (it->second.y), w, h }; p.s[gi] = sc;
                right = juce::jmax (right, p.box[gi].getX() + juce::roundToInt ((float) w * sc)); bottom = juce::jmax (bottom, p.box[gi].getY() + juce::roundToInt ((float) h * sc));
                continue;
            }
            flowed = true;
            pending.push_back (gi);
        }
        auto place = [&] (size_t gi, bool newRow)
        {
            const int w = W[gi], h = H[gi];
            if ((x + w > limit || newRow) && x > x0) { x = x0; y += rowH + kGap; rowH = kRowH; rows.emplace_back(); }
            if (rows.empty()) rows.emplace_back();
            rows.back().push_back (gi);
            p.box[gi] = { x, y, w, h };
            rowH = juce::jmax (rowH, h);
            right = juce::jmax (right, x + w);
            x += w + kGap;
        };
        if (staged != nullptr && ! pending.empty())
        {
            const auto e = flowStages (*staged, pending, W, H, p.box, p.tags, 0, 100000);
            right = juce::jmax (right, e.x); stagedH = e.y; pending.clear();
        }
        while (! pending.empty())
        {
            const size_t gi = pending[0]; pending.erase (pending.begin());
            const bool lead = leadOn (groups[gi]);
            const bool newRow = groups[gi].page != 0 ? groups[gi].breakBefore : (groups[gi].adv && ! lead && ! advRow && (x - x0) > (flowW() - 2 * kPad) * 2 / 5);
            if (groups[gi].adv && ! lead) advRow = true;
            place (gi, newRow);
        }
        // 0.3.135: no empty strip at the end of a row: what is left of the width of the widest row is shared out over the groups of the row (their dials are centred in them).
        // A short last row (more than a third empty) stays as it is; groups of a fixed size (pictures, the matrix, the cells of the Layers page) do not grow.
        if (! rows.empty())
        {
            int target = 0;
            for (const auto& r : rows) target = juce::jmax (target, p.box[r.back()].getRight());
            for (const auto& r : rows)
            {
                const int left = target - p.box[r.back()].getRight();
                std::vector<size_t> grow;
                for (const size_t gi : r) if (groups[gi].fixedW == 0 && ! groups[gi].placeFn) grow.push_back (gi);
                if (left <= 0 || grow.empty() || left * 3 > target - kPad) continue;
                int add = 0, given = 0, gi2 = 0;
                for (const size_t gi : r)
                {
                    p.box[gi].translate (add, 0);
                    if (gi2 < (int) grow.size() && grow[(size_t) gi2] == gi)
                    {
                        const int e = (gi2 + 1 == (int) grow.size()) ? left - given : left / (int) grow.size();
                        p.box[gi].setWidth (p.box[gi].getWidth() + e); add += e; given += e; ++gi2;
                    }
                }
            }
        }
        p.w = juce::jmax (1, right + kPad); p.h = juce::jmax (1, juce::jmax (flowed ? (staged != nullptr ? stagedH : y + rowH) : 0, bottom));
        if (edDragging && ! vaPage()) { p.w = juce::jmax (p.w, edHoldW); p.h = juce::jmax (p.h, edHoldH); }   // (a section is being dragged: the page keeps its size)
        return p;
    }

    // Scales the plan to the page: as wide as the window allows (like the analog page also limited by the height it may take, down to a readable size), centred
    // the size of a group in design units, from its dials (nK) and boxes (nC)
    // how many dials stand in a row of a group: its own wrap, or (0.3.208) in a card of the other engines three or four, so the dials can be big
    int wrapOf (size_t gi, int nK) const
    {
        if (groups[gi].wrap > 0) return groups[gi].wrap;
        if (popTarget > 0.0f && curEngine != 4 && (nK >= 7 || (bigDials && nK >= 5)) && groups[gi].fixedW == 0 && ! groups[gi].placeFn) return nK <= 6 ? 3 : 4;
        return 0;
    }
    juce::Point<int> groupSize (size_t gi, int nK0, int nC) const
    {
        const int cwg = groups[gi].cw > 0 ? groups[gi].cw : kCw;
        const int wr = wrapOf (gi, nK0), nK = wr > 0 ? juce::jmin (nK0, wr) : nK0;
        const bool colMode = groups[gi].fixedW == 0 && ! groups[gi].placeFn && comboColumn (nK, nC, cwg);   // 0.3.135: the boxes stand in a column right of the dials instead of a wide header row
        const int w = groups[gi].fixedW > 0 ? groups[gi].fixedW : colMode ? nK * cwg + kBw + 2 * kPad : juce::jmax (nK * cwg, kNameW + nC * kBw) + 2 * kPad;
        int h = groups[gi].fixedH > 0 ? groups[gi].fixedH : kRowH;
        if (wr > 0) h += juce::jmax (0, (nK0 - 1) / wr) * kKh;   // (more dials than fit in one row)
        return { w, h };
    }
    // the dials and boxes of a group inside its box d (design units), mapped to the page by rof; gs: the scale the user gave the group
    void placeGroup (size_t gi, const juce::Rectangle<int>& d, float gs, const RectOf& rof)
    {
        const int cwg = groups[gi].cw > 0 ? groups[gi].cw : kCw;
        int nK = 0, nC = 0;
        for (auto& c : ctls) if (c->group == (int) gi && ctlOn (*c)) { if (c->sl) ++nK; else ++nC; }
        const int wr = wrapOf (gi, nK);
        if (wr > 0) nK = juce::jmin (nK, wr);   // (the width of one row of dials)
        const bool colMode = groups[gi].fixedW == 0 && comboColumn (nK, nC, cwg);   // (0.3.135: the boxes in a column right of the dials)
        // the dials are centred in their box (a group that was widened to fill its row), except with a column of boxes, where dials and column are centred together
        const int used = nK * cwg + (colMode ? kBw : 0);
        float kx = (float) (d.getX() + (groups[gi].knobX > 0 ? groups[gi].knobX : juce::jmax (kPad, (d.getWidth() - used) / 2)));
        float cx = colMode ? kx + (float) (nK * cwg) : (float) (d.getX() + kNameW + 4);
        float cy = colMode ? (float) (d.getY() + kHead + 6) : (float) d.getY() + 2.0f;
        const float kx0 = kx;
        int knobNo = 0;
        for (auto& c : ctls)
        {
            if (c->group != (int) gi || ! ctlOn (*c)) continue;
            if (c->sl)
            {
                const int row = wr > 0 ? knobNo / wr : 0;
                if (wr > 0 && knobNo % wr == 0) kx = kx0;
                ++knobNo;
                c->sl->setBounds (rof (kx, (float) (d.getY() + kHead + row * kKh), (float) cwg, (float) kKh)); kx += (float) cwg;
            }   // (the dial draws its own name and value box)
            else if (c->cb) { c->cb->getProperties().set ("fontScale", zoom * gs * 0.92f); c->cb->setBounds (rof (cx, cy, (float) (kBw - 4), (float) kBoxH)); if (colMode) cy += (float) (kBoxH + 8); else cx += (float) kBw; }
            else if (c->bt) { c->bt->setBounds (rof (cx, cy, (float) (kBw - 4), (float) kBoxH)); if (colMode) cy += (float) (kBoxH + 8); else cx += (float) kBw; }
        }
        if (groups[gi].placeExtra) groups[gi].placeExtra (d, rof);
    }

    // ---- the pop-out window of a screen (0.3.192): the settings that belong to it, flowed into the width of the window. tile: 1 source, 2 filter, 3 amp envelope, 4 motion, 5 output
    struct PopItem { int group = -1, va = -1; juce::Rectangle<int> box; };
    std::vector<PopItem> popItems;
    float popOx = 0.0f;
    // what a window shows, in the order of the signal chain (the groups of the classic engines; the analog engine adds its panels, popPanels)
    static const Rows& popRows (int tile)
    {
        static const Rows n[8] = {
            {},
            { { { "ENGINE", { "WAVETABLE", "WT LAYER B", "WT WARP 2", "WT MOTION", "ADDITIVE", "ADD SPECTRUM B", "ADD MOTION", "ADD SPACE", "GRANULAR", "GRAIN PITCH", "GRAIN MOVE", "GRAIN BODY", "GRAIN CHAOS",
                                  "VOWEL A", "VOWEL B", "FORMANTS", "EXCITATION", "EXPRESSION", "MOUTH", "MOVEMENT" } } },
              { { "OSC", { "OSC 1", "OSC FM", "OSC 2", "FM" } } }, { { "SUB / UNI", { "SUB / NOISE", "UNISON", "SCATTER" } } } },
            { { { "FILTER", { "FILTER", "FILTER PLUS" } } }, { { "LFOS", { "LFO 1", "LFO 2" } } } },
            { { { "AMP", { "AMP", "ENV SHAPE" } } }, { { "TOUCH", { "TOUCH" } } } },
            { { { "ENVELOPES", { "PITCH ENV", "ENV 1", "ENV 2", "ENV 3" } } }, { { "LFOS", { "LFO 1", "LFO 2", "LFO 3", "LFO 4", "LFO 5" } } }, { { "ROUTING", { "MACROS", "MATRIX" } } } },
            { { { "SHAPE", { "DRIVE", "CHARACTER", "OUTPUT", "FATTEN" } } }, { { "PLAY", { "PLAY" } } }, { { "FX", { "FX 1", "FX 2", "FX 3", "FX 4" } } } },
              { { { "FX", { "FX 1", "FX 2", "FX 3", "FX 4" } } } },
              { { { "ROUTING", { "MACROS", "MATRIX" } } } } };   // (7: the matrix card of the synth page) (6: the effects card of the synth page; the window of the output screen holds them too)
        return n[juce::jlimit (0, 7, tile)];
    }
    // the panels of the analog engine in a window, and where they stand in it (design units)
    struct PopPanel { const char* name; float x, y; };
    static const std::vector<PopPanel>& popPanels (int tile)
    {
        static const std::vector<PopPanel> n[8] = {
            {},
            { { "OSC 1", 0, 0 }, { "OSC 2", 160, 0 }, { "SYNC / FM", 0, 256 }, { "SUB / NOISE", 320, 0 }, { "UNISON", 320, 118 }, { "CHARACTER", 320, 270 }, { "MIXER", 548, 0 } },
            { { "FILTER / ENVELOPE", 0, 0 }, { "FILTER RESPONSE", 364, 0 }, { "FILTER 2", 0, 256 } },
            { { "AMP ENVELOPE", 0, 0 } },
            { { "PITCH ENVELOPE", 0, 0 }, { "LFO 1", 0, 122 }, { "LFO 2", 516, 122 } },
            { { "OUTPUT", 0, 0 } },
            {}, {} };
        return n[juce::jlimit (0, 7, tile)];
    }
public:
    // 0.3.207: the source card shows one oscillator (or one stage) at a time, chosen by tabs: label and key (VA: 0 osc 1, 1 osc 2, 2 sub / noise; the others: the stage of popRows)
    int srcTab = 0;
    bool bigDials = false;   // 0.3.208: a card that has room in height lets its dials stand in rows of three, so they are drawn larger
    std::vector<std::pair<juce::String, int>> srcTabs() const
    {
        std::vector<std::pair<juce::String, int>> t;
        if (popTarget <= 0.0f || popTile < 1 || popTile > 5) return t;
        if (curEngine == 4)
        {
            if (popTile == 1) { t.push_back ({ "Osc 1", 0 }); t.push_back ({ "Osc 2", 1 }); t.push_back ({ "Sub / Noise", 2 }); }
            if (popTile == 4) { t.push_back ({ "LFO 1", 3 }); t.push_back ({ "LFO 2", 4 }); t.push_back ({ "Pitch", 5 }); }
            if (popTile == 2) { t.push_back ({ "Filter", 6 }); t.push_back ({ "Filter 2", 7 }); }
            return t;
        }
        if (popTile == 2) return t;
        const auto& tabs = srcTabDefs();
        for (size_t i = 0; i < tabs.size(); ++i)
        {
            bool any = false;
            for (const char* n : tabs[i].groups) for (const auto& g : groups) if (g.name == n && engBits (g.hide) == 0 && ! (g.adv && g.eng >= 0 && g.eng != curEngine)) any = true;
            if (any) t.push_back ({ tabs[i].label, (int) i });
        }
        return t;
    }
    struct SrcTabDef { const char* label; std::vector<const char*> groups; };
    // 0.3.207: the oscillator section of the other engines has tabs like the front panel: one oscillator (or one part of the source) at a time
    const std::vector<SrcTabDef>& srcTabDefs() const
    {
        static const std::vector<SrcTabDef> envT = { { "AMP", { "AMP", "ENV SHAPE" } }, { "PITCH ENV", { "PITCH ENV" } }, { "ENV 1", { "ENV 1" } }, { "ENV 2", { "ENV 2" } }, { "ENV 3", { "ENV 3" } } };
        static const std::vector<SrcTabDef> lfoT = { { "LFO 1", { "LFO 1" } }, { "LFO 2", { "LFO 2" } }, { "LFO 3", { "LFO 3" } }, { "LFO 4", { "LFO 4" } }, { "LFO 5", { "LFO 5" } } };
        static const std::vector<SrcTabDef> voiceT = { { "OUTPUT", { "DRIVE", "CHARACTER", "OUTPUT", "FATTEN" } }, { "PLAY", { "PLAY", "TOUCH" } } };
        if (popTile == 3) return envT;
        if (popTile == 4) return lfoT;
        if (popTile == 5) return voiceT;
        static const std::vector<SrcTabDef> e0 = { { "OSC 1", { "OSC 1", "FM" } }, { "OSC 2", { "OSC 2", "OSC FM" } }, { "SUB / NOISE", { "SUB / NOISE", "UNISON", "SCATTER" } } };
        static const std::vector<SrcTabDef> e1 = { { "WAVETABLE", { "WAVETABLE", "WT MOTION" } }, { "LAYER B", { "WT LAYER B", "WT WARP 2" } }, { "OSC 1", { "OSC 1", "FM" } }, { "OSC 2", { "OSC 2", "OSC FM" } }, { "SUB / NOISE", { "SUB / NOISE", "UNISON", "SCATTER" } } };
        static const std::vector<SrcTabDef> e2 = { { "GRANULAR", { "GRANULAR", "GRAIN PITCH" } }, { "MOTION", { "GRAIN MOVE", "GRAIN BODY" } }, { "CHAOS", { "GRAIN CHAOS" } }, { "PITCH", { "OSC 1", "SUB / NOISE" } } };
        static const std::vector<SrcTabDef> e3 = { { "SPECTRUM", { "ADDITIVE", "ADD SPECTRUM B" } }, { "MOTION", { "ADD MOTION", "ADD SPACE" } }, { "PITCH", { "OSC 1", "SUB / NOISE" } } };
        static const std::vector<SrcTabDef> e7 = { { "VOWEL", { "VOWEL A", "VOWEL B", "FORMANTS" } }, { "VOICE", { "EXCITATION", "EXPRESSION", "MOUTH" } }, { "MOTION", { "MOVEMENT" } }, { "PITCH", { "OSC 1", "SUB / NOISE" } } };
        return curEngine == 1 ? e1 : curEngine == 2 ? e2 : curEngine == 3 ? e3 : curEngine == 7 ? e7 : e0;
    }
    bool rowsOn() const { return rowsMode(); }
    float zoomNow() const { return zoom; }   // the scale the settings are drawn at after the last layout
    bool vaCanvas() const { return false; }   // (0.3.209: the one-canvas page is gone; the analog engine fills the cards of the flow page like the others)
    int srcTabKey() const { const auto t = srcTabs(); return t.empty() ? -1 : t[(size_t) juce::jlimit (0, (int) t.size() - 1, srcTab)].second; }
    static const std::vector<PopPanel>& vaTabPanels (int tab)   // 0.3.209: the panels of one oscillator tab of the analog engine (the place is not used: a card flows them)
    {
        static const std::vector<PopPanel> n[8] = {
            { { "OSC 1", 0, 0 }, { "MIXER", 0, 0 }, { "UNISON", 0, 0 } },
            { { "OSC 2", 0, 0 }, { "SYNC / FM", 0, 0 } },
            { { "SUB / NOISE", 0, 0 }, { "CHARACTER", 0, 0 } },
            { { "LFO 1", 0, 0 } }, { { "LFO 2", 0, 0 } }, { { "PITCH ENVELOPE", 0, 0 } },   // (3 - 5: the tabs of the LFO card, 0.3.213)
            { { "FILTER / ENVELOPE", 0, 0 } }, { { "FILTER 2", 0, 0 } } };                   // (6, 7: the tabs of the filter card)
        return n[juce::jlimit (0, 7, tab)];
    }
    // what a card (not a window) holds: the filter card only the filter, the envelopes and the LFOs have their own cards with tabs, the touch settings go to the voice card
    const Rows& rowsFor (int tile) const
    {
        static const Rows c2 = { { { "FILTER", { "FILTER", "FILTER PLUS" } } } };
        static const Rows c3 = { { { "ENVELOPES", { "AMP", "ENV SHAPE", "PITCH ENV", "ENV 1", "ENV 2", "ENV 3" } } } };
        static const Rows c4 = { { { "LFOS", { "LFO 1", "LFO 2", "LFO 3", "LFO 4", "LFO 5" } } } };
        static const Rows c5 = { { { "SHAPE", { "DRIVE", "CHARACTER", "OUTPUT", "FATTEN" } } }, { { "PLAY", { "PLAY" } } }, { { "TOUCH", { "TOUCH" } } } };
        if (popTarget > 0.0f) { if (tile == 5) return c5; if (curEngine != 4) { if (tile == 2) return c2; if (tile == 3) return c3; if (tile == 4) return c4; } }
        return popRows (tile);
    }
    bool popShows (const Group& g) const
    {
        if (engBits (g.hide) != 0 || (g.adv && g.eng >= 0 && g.eng != curEngine) || (g.rail && curEngine == 4)) return false;   // (the analog engine has no macros)
        if (vaCanvas()) return false;
        if (popTarget > 0.0f && popTile == 4 && (g.name == "MACROS" || g.name == "MATRIX")) return false;   // (the card of the matrix is tile 7)
        if (popTarget > 0.0f && popTile == 5 && g.name.startsWith ("FX ")) return false;   // (on the page the effects have a card of their own)
        if (popTarget > 0.0f && (popTile == 1 || popTile == 3 || popTile == 4 || popTile == 5) && curEngine != 4)
        {
            const int key = srcTabKey();
            if (key >= 0)
            {
                for (const char* n : srcTabDefs()[(size_t) key].groups) if (g.name == n) return true;
                return false;
            }
        }
        for (const auto& row : rowsFor (popTile)) for (const auto& sect : row) for (const char* n : sect.groups) if (g.name == n) return true;
        return false;
    }
    std::vector<StageTag> popTags;
    struct PopFrame { juce::Rectangle<int> r; int hue; juce::String title; };
    std::vector<PopFrame> popFrames;
    // ---- 0.3.207: the Sound page of the analog engine, built after the reference: ONE canvas (design units = pixels of the reference), three big sections side by side
    //      (oscillators | filter | envelopes over LFOs), tabs inside the sections, every control at its place
    struct CvSlot { const char* key; float x, y, w, h; int grp, tab, hue; };
    struct CvTab { juce::Rectangle<float> r; int grp, tab; const char* label; };
    static const std::vector<CvSlot>& cvSlots()
    {
        static const std::vector<CvSlot> v = [] {
            std::vector<CvSlot> s;
            const float K = 78, KH = 106;
            auto c4 = [] (int i) { return 39.5f + 125.0f * (float) i; };
            auto c5 = [] (int i) { return 27.0f + 100.0f * (float) i; };
            auto add = [&] (const char* k, float x, float y, float w, float h, int grp, int tab, int hue) { s.push_back ({ k, x, y, w, h, grp, tab, hue }); };
            // oscillators (x 0..534)
            add ("wave", 16, 164, 300, 28, 0, 0, 0); add ("oct", c4 (0), 206, K, KH, 0, 0, 0); add ("semi1", c4 (1), 206, K, KH, 0, 0, 0); add ("fine1", c4 (2), 206, K, KH, 0, 0, 0); add ("pw", c4 (3), 206, K, KH, 0, 0, 0);
            add ("wave2", 16, 164, 300, 28, 0, 1, 0); add ("semi2", c4 (0), 206, K, KH, 0, 1, 0); add ("fine2", c4 (1), 206, K, KH, 0, 1, 0); add ("pw2", c4 (2), 206, K, KH, 0, 1, 0);
            add ("subw", 16, 164, 300, 28, 0, 2, 0); add ("subo", 16, 206, 300, 28, 0, 2, 0); add ("nc", 16, 244, 300, 28, 0, 2, 0);
            add ("pe2", c4 (0), 320, K, KH, -1, 0, 0); add ("fm", c4 (1), 320, K, KH, -1, 0, 0); add ("fmenv", c4 (2), 320, K, KH, -1, 0, 0); add ("o2m", 400, 324, 104, 72, -1, 0, 0);
            add ("ust", 16, 436, 300, 26, -1, 0, 0); add ("free", 400, 404, 106, 54, -1, 0, 0);
            add ("uv", c5 (0), 470, K, KH, -1, 0, 0); add ("ud", c5 (1), 470, K, KH, -1, 0, 0); add ("us", c5 (2), 470, K, KH, -1, 0, 0); add ("drift", c5 (3), 470, K, KH, -1, 0, 0); add ("tol", c5 (4), 470, K, KH, -1, 0, 0);
            add ("lvl1", c4 (0), 586, K, KH, -1, 0, 0); add ("mix2", c4 (1), 586, K, KH, -1, 0, 0); add ("sub", c4 (2), 586, K, KH, -1, 0, 0); add ("noise", c4 (3), 586, K, KH, -1, 0, 0);
            // filter (x 553..993)
            const float fx = 553;
            add ("flt", fx + 16, 204, 408, 28, -1, 0, 1); add ("cut", fx + 60, 240, 150, 170, -1, 0, 1); add ("res", fx + 250, 240, 150, 170, -1, 0, 1);
            const char* r2[] = { "fdrv", "fkey", "fvel", "f2o", "r2" };
            for (int i = 0; i < 5; ++i) add (r2[i], fx + 16 + 82.0f * (float) i, 420, 70, 94, -1, 0, 1);
            add ("f2", fx + 16, 524, 208, 26, -1, 0, 1); add ("f2m", fx + 232, 524, 192, 26, -1, 0, 1);
            add ("drive", fx + 16, 560, K, KH, -1, 0, 3); add ("drvm", fx + 102, 564, 64, 88, -1, 0, 3); add ("tilt", fx + 170, 560, K, KH, -1, 0, 3); add ("width", fx + 252, 560, K, KH, -1, 0, 3); add ("chorus", fx + 334, 560, K, KH, -1, 0, 3);
            // envelopes (x 1011..1507, y 0..400)
            const float ex = 1011;
            const char* amp[] = { "a", "d", "s", "r" }; for (int i = 0; i < 4; ++i) add (amp[i], ex + 16 + 116.0f * (float) i + 23, 168, 70, 96, 1, 0, 2);
            const char* amp2[] = { "gain", "avel", "ekey" }; for (int i = 0; i < 3; ++i) add (amp2[i], ex + 16 + 116.0f * (float) i + 23, 274, 70, 96, 1, 0, 2);
            const char* fe[] = { "fenv", "fatk", "fdec", "fsus", "frel" }; for (int i = 0; i < 5; ++i) add (fe[i], ex + 16 + 92.0f * (float) i + 11, 168, 70, 96, 1, 1, 2);
            const char* pe[] = { "pe", "pt", "glide", "rtune" }; for (int i = 0; i < 4; ++i) add (pe[i], ex + 16 + 116.0f * (float) i + 23, 168, 70, 96, 1, 2, 2);
            // LFOs (x 1011..1507, y 418..738)
            const float lx = 1011;
            add ("l1t", lx + 16, 512, 250, 26, 2, 0, 5); add ("l1s", lx + 16, 546, 250, 30, 2, 0, 5);
            add ("l1r", lx + 26, 588, 70, 96, 2, 0, 5); add ("l1d", lx + 116, 588, 70, 96, 2, 0, 5); add ("lfade", lx + 206, 588, 70, 96, 2, 0, 5);
            add ("l2t", lx + 16, 512, 250, 26, 2, 1, 5); add ("l2s", lx + 16, 546, 250, 30, 2, 1, 5);
            add ("l2r", lx + 26, 588, 70, 96, 2, 1, 5); add ("l2d", lx + 116, 588, 70, 96, 2, 1, 5);
            return s;
        }();
        return v;
    }
    static const std::vector<CvTab>& cvTabs()
    {
        static const std::vector<CvTab> v = {
            { { 16, 44, 120, 62 }, 0, 0, "OSC 1" }, { { 144, 44, 120, 62 }, 0, 1, "OSC 2" }, { { 272, 44, 120, 62 }, 0, 2, "SUB / NOISE" },
            { { 1027, 44, 146, 40 }, 1, 0, "AMP ENV" }, { { 1181, 44, 146, 40 }, 1, 1, "FILTER ENV" }, { { 1335, 44, 146, 40 }, 1, 2, "PITCH ENV" },
            { { 1027, 462, 230, 40 }, 2, 0, "LFO 1" }, { { 1265, 462, 216, 40 }, 2, 1, "LFO 2" } };
        return v;
    }
    static std::vector<PopFrame> vaFrames()
    {
        return { { { 0, 0, 534, 738 }, synfx::kSource, "OSCILLATORS" }, { { 553, 0, 440, 738 }, synfx::kFilter, "FILTER" },
                 { { 1011, 0, 496, 400 }, synfx::kAmp, "ENVELOPES" }, { { 1011, 418, 496, 320 }, synfx::kMotion, "LFOs" } };
    }
    Ctl* ctlByKey (const char* k) { for (auto& c : ctls) if (c->vkey == k) return c.get(); return nullptr; }
    float cvVal (const char* k)
    {
        auto* c = ctlByKey (k); const Instrument* in = curInst();
        return c != nullptr && in != nullptr ? readCtl (*c, *in, layerSel) : 0.0f;
    }
    // a little picture of a wave: 0 sine, 1 triangle, 2 saw up, 3 square, 4 random steps, 5 saw down, 6 smooth random
    static void cvShape (juce::Graphics& g, juce::Rectangle<float> r, int kind, juce::Colour c, float th)
    {
        juce::Path p; const int n = 64;
        auto yAt = [&] (float t) -> float
        {
            const float ph = t - std::floor (t);
            switch (kind)
            {
                case 0: return std::sin (ph * juce::MathConstants<float>::twoPi);
                case 1: return ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph;
                case 2: return 2.0f * ph - 1.0f;
                case 3: return ph < 0.5f ? 1.0f : -1.0f;
                case 5: return 1.0f - 2.0f * ph;
                case 4: { const int st = (int) std::floor (t * 6.0f); return std::sin ((float) (st * 977 % 131)) ; }
                default: return std::sin (ph * 6.2831f) * 0.6f + std::sin (ph * 15.7f + 1.0f) * 0.4f;
            }
        };
        const float cyc = (kind == 4 || kind == 6) ? 1.0f : 2.0f;
        for (int i = 0; i <= n; ++i)
        {
            const float t = cyc * (float) i / (float) n;
            const float x = r.getX() + r.getWidth() * (float) i / (float) n, y = r.getCentreY() - yAt (t) * r.getHeight() * 0.42f;
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (c); g.strokePath (p, juce::PathStrokeType (th, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    void paintCanvas (juce::Graphics& g)
    {
        g.fillAll (vaui::frame().page);
        juce::Graphics::ScopedSaveState ss (g);
        g.addTransform (juce::AffineTransform::scale (zoom).translated (popOx + (float) kPad * zoom, (float) kPad * zoom));
        for (const auto& f : vaFrames())
        {
            const juce::Rectangle<float> r ((float) f.r.getX(), (float) f.r.getY(), (float) f.r.getWidth(), (float) f.r.getHeight());
            synfx::panel (g, r, f.hue, 12.0f);
            synfx::banner (g, { r.getX(), r.getY(), r.getWidth(), 38.0f }, f.hue, f.title, 22.0f, 12.0f);
        }
        const Instrument* in = curInst();
        if (in == nullptr) return;
        auto acc = [] (int hue) { return synfx::accent (hue); };
        // the tabs
        for (const auto& t : cvTabs())
        {
            const int hue = t.grp == 0 ? synfx::kSource : t.grp == 1 ? synfx::kAmp : synfx::kMotion;
            const bool on = vaTabs[t.grp] == t.tab;
            g.setColour (on ? acc (hue).b : synfx::plate()); g.fillRoundedRectangle (t.r, 7.0f);
            if (! on) { g.setColour (acc (hue).b.withAlpha (0.6f)); g.drawRoundedRectangle (t.r.reduced (0.5f), 7.0f, 1.2f); }
            g.setColour (on ? synfx::onLit() : synfx::ink());
            g.setFont (uiFont (t.grp == 0 ? 15.0f : 16.0f, true));
            auto tr = t.r;
            if (t.grp == 0)
            {
                g.drawText (t.label, tr.removeFromTop (28.0f), juce::Justification::centred, false);
                const int kind = t.tab == 0 ? (int) cvVal ("wave") : t.tab == 1 ? (int) cvVal ("wave2") : 3;
                static const int map5[] = { 0, 1, 2, 3, 4 };
                cvShape (g, tr.reduced (22.0f, 5.0f), map5[juce::jlimit (0, 4, kind)], on ? synfx::onLit() : synfx::muted(), 1.8f);
            }
            else g.drawText (t.label, tr, juce::Justification::centred, false);
        }
        // the LCD of the oscillators
        {
            const juce::Rectangle<float> lcd (16, 114, 502, 44);
            g.setColour (synfx::lcd()); g.fillRoundedRectangle (lcd, 6.0f);
            g.setColour (synfx::lcdLine()); g.drawRoundedRectangle (lcd.reduced (0.5f), 6.0f, 1.0f);
            static const char* wn[] = { "SINE", "TRIANGLE", "SAW", "SQUARE", "NOISE" };
            const int t = vaTabs[0];
            const juce::String txt = t == 0 ? wn[juce::jlimit (0, 4, (int) cvVal ("wave"))] : t == 1 ? wn[juce::jlimit (0, 4, (int) cvVal ("wave2"))] : "SUB / NOISE";
            g.setColour (synfx::lcdInk()); g.setFont (juce::Font (juce::FontOptions (monoFamily(), 34.0f, juce::Font::bold)));
            g.drawText (txt, lcd.reduced (14.0f, 0.0f), juce::Justification::centredLeft, false);
        }
        // the filter picture
        vaui::drawFilterDisplay (g, juce::Rectangle<float> (569, 46, 408, 150), *in);
        // the envelope picture and where it goes
        {
            const juce::Rectangle<float> gr (1027, 92, 464, 66);
            g.setColour (synfx::lcd()); g.fillRoundedRectangle (gr, 6.0f);
            const int t = vaTabs[1];
            juce::Path p, fill;
            const float x0 = gr.getX() + 8, x1 = gr.getRight() - 8, yT = gr.getY() + 8, yB = gr.getBottom() - 8;
            if (t == 2)
            {
                const float pe = cvVal ("pe"), tm = cvVal ("pt");
                const float w = (x1 - x0), amt = juce::jlimit (-1.0f, 1.0f, pe / 48.0f);
                p.startNewSubPath (x0, (yT + yB) * 0.5f - amt * (yB - yT) * 0.5f);
                for (int i = 1; i <= 60; ++i) { const float u = (float) i / 60.0f; p.lineTo (x0 + w * u, (yT + yB) * 0.5f - amt * std::exp (-u * 5.0f / juce::jmax (0.15f, juce::jmin (1.0f, tm * 2.0f))) * (yB - yT) * 0.5f); }
                fill = p; fill.lineTo (x1, (yT + yB) * 0.5f); fill.lineTo (x0, (yT + yB) * 0.5f); fill.closeSubPath();
            }
            else
            {
                const float a = cvVal (t == 0 ? "a" : "fatk"), d = cvVal (t == 0 ? "d" : "fdec"), s = cvVal (t == 0 ? "s" : "fsus"), r = cvVal (t == 0 ? "r" : "frel");
                float wa = 0.08f + 0.22f * juce::jmin (1.0f, a / 2.0f), wd = 0.08f + 0.25f * juce::jmin (1.0f, d / 3.0f), ws = 0.2f, wr = 0.08f + 0.25f * juce::jmin (1.0f, r / 3.0f);
                const float sum = wa + wd + ws + wr; wa /= sum; wd /= sum; ws /= sum; wr /= sum;
                const float W = x1 - x0, sy = yB - juce::jlimit (0.0f, 1.0f, s) * (yB - yT);
                p.startNewSubPath (x0, yB); p.lineTo (x0 + W * wa, yT); p.lineTo (x0 + W * (wa + wd), sy); p.lineTo (x0 + W * (wa + wd + ws), sy); p.lineTo (x1, yB);
                fill = p; fill.closeSubPath();
            }
            g.setColour (acc (synfx::kAmp).b.withAlpha (0.28f)); g.fillPath (fill);
            g.setColour (acc (synfx::kAmp).a); g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (synfx::muted()); g.setFont (uiFont (14.0f, false));
            g.drawText (juce::String ("goes to   ") + (t == 0 ? "Amplifier" : t == 1 ? "Cutoff of the filter" : "Pitch of the oscillators"), juce::Rectangle<float> (1027, 372, 464, 20), juce::Justification::centredLeft, false);
        }
        // the LFO picture
        {
            const juce::Rectangle<float> gr (1295, 512, 196, 164);
            g.setColour (synfx::lcd()); g.fillRoundedRectangle (gr, 6.0f);
            const int sh = (int) cvVal (vaTabs[2] == 0 ? "l1s" : "l2s");
            static const int kinds[] = { 0, 1, 3, 4, 2, 5, 6 };
            cvShape (g, gr.reduced (10.0f, 14.0f), kinds[juce::jlimit (0, 6, sh)], acc (synfx::kMotion).a, 2.4f);
        }
        // what moves a dial: small tags (L1, L2 = the LFOs, FE = the filter envelope) at the corner of the dials that a modulator is aimed at
        {
            static const char* t1[] = { "fine1", "cut", "gain", "pw", "fm", "res", "", "drive" };
            static const char* t2[] = { "pw", "fine1", "cut", "gain", "", "fine2", "mix2", "res", "drive", "fm" };
            struct Tag { juce::String key, text; int hue; };
            std::vector<Tag> tags;
            if (cvVal ("l1d") > 0.0f) tags.push_back ({ t1[juce::jlimit (0, 7, (int) cvVal ("l1t"))], "L1", synfx::kMotion });
            if (cvVal ("l2d") > 0.0f) tags.push_back ({ t2[juce::jlimit (0, 9, (int) cvVal ("l2t"))], "L2", synfx::kMotion });
            if (std::abs (cvVal ("fenv")) > 0.001f) tags.push_back ({ "cut", "FE", synfx::kAmp });
            std::map<juce::String, float> used;
            for (const auto& t : tags)
            {
                if (t.key.isEmpty()) continue;
                for (const auto& s : cvSlots())
                {
                    if (t.key != s.key || (s.grp >= 0 && vaTabs[s.grp] != s.tab)) continue;
                    float& n = used[t.key];
                    const juce::Rectangle<float> b (s.x + s.w - 30.0f - n, s.y + 2.0f, 28.0f, 15.0f);
                    n += 31.0f;
                    g.setColour (acc (t.hue).b); g.fillRoundedRectangle (b, 7.5f);
                    g.setColour (synfx::onLit()); g.setFont (uiFont (10.5f, true));
                    g.drawText (t.text, b, juce::Justification::centred, false);
                }
            }
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (headerOnly && juce::Rectangle<float> (56.0f + (float) presetDx(), 5.0f, 380.0f, 36.0f).contains (e.position))   // the LCD: click it to choose a voice
        {
            (curEngine == 4 ? vaVoice : pVoice).showPopup();
            return;
        }
        if (vaCanvas())
        {
            const juce::Point<float> p ((e.position.x - popOx) / zoom - (float) kPad, e.position.y / zoom - (float) kPad);
            for (const auto& t : cvTabs()) if (t.r.contains (p)) { vaTabs[t.grp] = t.tab; layoutCanvas (getWidth(), true); repaint(); return; }
        }
        juce::Component::mouseDown (e);
    }
    void layoutCanvas (int width, bool place)
    {
        const float planW = 1507.0f + 2.0f * (float) kPad, planH = 738.0f + 2.0f * (float) kPad;
        zoom = juce::jlimit (0.4f, 2.6f, (float) width / planW);
        applyZoom(); scale = zoom;
        popOx = juce::jmax (0.0f, ((float) width - planW * zoom) * 0.5f);
        layoutH = juce::roundToInt (planH * zoom) + 2;
        if (! place) return;
        popItems.clear(); popTags.clear(); popFrames.clear();
        for (auto* c : std::initializer_list<juce::Component*> { &undoBtn, &redoBtn, &layoutBtn, &layoutResetBtn, &overlay, &pBank, &pVoice, &pInit, &pPrev, &pNext, &pSave, &pDel, &vaBank, &vaVoice }) c->setVisible (false);
        for (auto& b : pageBtn) b.setVisible (false);
        for (auto& g : groups) { g.box = {}; if (g.widget != nullptr) g.widget->setVisible (false); }
        auto comp = [] (Ctl& c) { return c.sl ? (juce::Component*) c.sl.get() : c.cb ? (juce::Component*) c.cb.get() : c.sel ? (juce::Component*) c.sel.get() : (juce::Component*) c.bt.get(); };
        for (auto& c : ctls) comp (*c)->setVisible (false);
        for (const auto& s : cvSlots())
        {
            auto* c = ctlByKey (s.key);
            if (c == nullptr) continue;
            const bool on = s.grp < 0 || vaTabs[s.grp] == s.tab;
            auto* w = comp (*c);
            w->setVisible (on);
            if (! on) continue;
            if (c->style != s.hue) { c->style = s.hue; applyVaStyle (*c); }
            w->setBounds (juce::Rectangle<float> (popOx + ((float) kPad + s.x) * zoom, ((float) kPad + s.y) * zoom, s.w * zoom, s.h * zoom).toNearestInt());
        }
    }
    // ---- 0.3.210 (Lumen): the settings of a card as in the mockup: a row of big dials (the three or four that matter), under them one slider row per setting, the choices in
    //      a row of their own; a small caption where another group of the stage starts
    bool rowsMode() const { return popTarget > 0.0f && popTile >= 1 && popTile <= 5; }
    int rowsW = 520;   // the width of the plan (design units): at least kRowsW, wider when the card is wider than its scale needs
    static constexpr int kRowsW = 470, kRowSl = 36, kRowCb = 32, kRowCap = 30, kRowWid = 78, kColGap = 24;
    std::vector<int> popRules;   // the hairlines (design y) between the dials and the rows
    struct PopCap { juce::Rectangle<int> r; juce::String t; };
    std::vector<PopCap> popCaps;   // the small captions where another part of the stage starts (design units)
    std::vector<PopCap> popLabs;   // 0.3.213: the names at the left of the boxes of choices (design units)
    bool seeThrough = false;     // the card behind the settings draws the surface
    int gapX0 = 0, gapX1 = 0;    // (pixels) the strip between the two columns that lets the clicks through
    bool hitTest (int x, int y) override { if (gapX1 > gapX0 && x >= gapX0 && x < gapX1) return false; return juce::Component::hitTest (x, y); }
    int cardMode = 0;            // 0.3.242: 4 = Console 5 modules, 5 = Orbit Desk floating cards (0 = the plain rows)
    static constexpr int kSecGap = 18;   // (design units between two cards)
    struct PopSec { juce::Rectangle<int> r; bool head = false, dials = false; int col = 0; juce::String title; };
    std::vector<PopSec> popSecs;  // the cards of the parts of the stage (design units)
    juce::Slider* heroSl = nullptr;   // the first big dial (the Orbit Desk marker follows it; the wavetable frame buttons step it)
    static constexpr int kOrbCol = 400;  // Orbit Desk: the width (design units) of one of the two columns beside the round picture
    int ruleWU = 0;             // Orbit Desk: the hairline under the dials is as long as the left column (0 = the whole width)
    int midGapPx = 0;           // 0.3.242 (Orbit Desk): > 0 = two columns with this many pixels between them, for the round picture
    void setMidGap (int px) { midGapPx = px; }
    bool lensPlan = false;       // 0.3.257 (the Granular page): the dials and the first part at the left, the other parts in wide cards at the right, the wave in the room under those
    void setLens (bool on) { lensPlan = on; }
    juce::Rectangle<int> lensArea;   // (pixels) that room
    int rowsWantW = 0;           // set by the layout: the width (pixels) the rows need at most
    int rowsMaxH = 0;            // the height (pixels) the settings may take at most: the columns and the scale are chosen to fit it (0 = no limit)
    int rowsFillH = 0;           // the height (pixels) the card gives the settings: the rows grow a little to fill it (0 = as high as they need)
    void setFillHeight (int h) { rowsFillH = h; }
    void setMaxRowsH (int h) { rowsMaxH = h; }
    int wantedWidth() const { return rowsWantW; }
    std::vector<juce::String> rowGroupOrder() const
    {
        std::vector<juce::String> v;
        const int key = (popTile == 1 || popTile == 3 || popTile == 4 || popTile == 5) ? srcTabKey() : -1;
        if (key >= 0) { for (const char* n : srcTabDefs()[(size_t) key].groups) v.push_back (n); return v; }
        for (const auto& row : rowsFor (popTile)) for (const auto& sect : row) for (const char* n : sect.groups) v.push_back (n);
        return v;
    }
    void setRowStyle (Ctl& c, bool row)
    {
        if (! c.sl || c.row == row) return;
        c.row = row;
        if (row) { c.sl->setSliderStyle (juce::Slider::LinearHorizontal); c.sl->setLookAndFeel (&rowLook); c.sl->setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 18); }
        else { c.sl->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag); if (c.style >= 0) applyVaStyle (c); }
        c.sl->repaint();
    }
    void layoutRows (int width, bool place)
    {
        struct It { Ctl* c = nullptr; int kind = 0, gi = -1, sec = -1; juce::Rectangle<int> r; juce::String cap; int lab = 0; };   // kind: 0 dial, 1 slider row, 2 box row, 3 caption, 4 widget; sec: the part of the stage (-2: the dials)
        struct Sec { juce::String name; int gi = -1; std::vector<Ctl*> cs; };
        std::vector<It> its;
        std::vector<Sec> secs;
        auto groupSec = [&] (size_t gi)
        {
            Sec sc; sc.gi = (int) gi;
            const auto& gr = groups[gi];
            sc.name = engBits (gr.nameBMask) != 0 ? gr.nameB : gr.title.isNotEmpty() ? gr.title : gr.name;
            for (auto& c : ctls) if (c->group == (int) gi && ctlOn (*c) && ! c->bar) sc.cs.push_back (c.get());
            secs.push_back (std::move (sc));
        };
        if (curEngine == 4)
        {
            // the analog engine: its panels (the cells of the controls tell which panel they are in), in the order of the table, then the groups that are shown
            for (const auto& pp : ((popTile == 1 || popTile == 2 || popTile == 4) && srcTabKey() >= 0) ? vaTabPanels (srcTabKey()) : popPanels (popTile))
            {
                const juce::String nm (pp.name);
                if (nm == "FILTER RESPONSE" || nm == "OUTPUT") continue;   // (the card has the picture above: no second one)
                for (size_t i = 0; i < vaPanels.size(); ++i)
                    if (vaPanels[i].name == nm)
                    {
                        Sec sc; sc.name = nm;
                        for (auto& c : ctls) if (c->group >= vaFirstGroup && c->group < vaEndGroup && ! c->cell.isEmpty() && ctlOn (*c) && vaPanelOf (c->cell.getCentre()) == (int) i) sc.cs.push_back (c.get());
                        std::stable_sort (sc.cs.begin(), sc.cs.end(), [] (const Ctl* p, const Ctl* q) { return p->cell.getY() + 4.0f < q->cell.getY() || (std::abs (p->cell.getY() - q->cell.getY()) <= 4.0f && p->cell.getX() < q->cell.getX()); });
                        if (popTile == 4) sc.cs.erase (std::remove_if (sc.cs.begin(), sc.cs.end(), [] (const Ctl* c) { return c->vkey == "glide"; }), sc.cs.end());   // (0.3.213: Glide is a dial of the voice card)
                        if (nm == "FILTER / ENVELOPE")   // 0.3.213: the envelope of the filter under a caption of its own
                        {
                            Sec env; env.name = "FILTER ENVELOPE";
                            for (auto* c : sc.cs) if (c->vkey == "fenv" || c->vkey == "fatk" || c->vkey == "fdec" || c->vkey == "fsus" || c->vkey == "frel") env.cs.push_back (c);
                            sc.cs.erase (std::remove_if (sc.cs.begin(), sc.cs.end(), [&] (const Ctl* c) { return std::find (env.cs.begin(), env.cs.end(), c) != env.cs.end(); }), sc.cs.end());
                            sc.name = "FILTER";
                            if (! sc.cs.empty()) secs.push_back (std::move (sc));
                            if (! env.cs.empty()) secs.push_back (std::move (env));
                            break;
                        }
                        if (! sc.cs.empty()) secs.push_back (std::move (sc));
                        break;
                    }
            }
            for (size_t gi = 0; gi < groups.size() && (int) gi < vaFirstGroup; ++gi)
                if (shown (groups[gi]) && ! groups[gi].placeFn && ! groups[gi].rail) groupSec (gi);
        }
        else
            for (const auto& n : rowGroupOrder())
                for (size_t gi = 0; gi < groups.size() && (int) gi < vaFirstGroup; ++gi)
                    if (groups[gi].name == n && shown (groups[gi]) && ! groups[gi].placeFn && ! groups[gi].rail) { groupSec (gi); break; }
        // the dials: the first part's sliders (up to 3, the envelopes 4); a part with just one slider borrows from the next
        const size_t maxHero = popTile == 3 ? 4 : 3;
        std::vector<Ctl*> heroes;
        for (const auto& sc : secs)
        {
            for (auto* c : sc.cs) if (c->sl && heroes.size() < maxHero) heroes.push_back (c);
            if (heroes.size() >= 2) break;
        }
        int y = kPad;
        int ruleY = -1;
        const bool cm = cardMode != 0;   // 0.3.242: Console 5 / Orbit Desk: every part of the stage on a card (module) of its own, with its name on top
        const int colU = cardMode == 5 ? 370 : kOrbCol;   // (the width of a column of cards, design units)
        heroSl = heroes.empty() ? nullptr : heroes[0]->sl.get();
        if (! heroes.empty())
        {
            const int n = (int) heroes.size(), hw = juce::jmin (168, ((cm ? colU : kRowsW) - 2 * kPad) / n), hh = n >= 4 ? 112 : 128, x0 = 0;   // (centred below, when the width of the plan is known)
            const int hy = cm ? (cardMode == 4 ? kRowCap + 12 : 6) : 0;   // (Console 5: the module of the dials has a heading too)
            for (int i = 0; i < n; ++i) { It it; it.c = heroes[(size_t) i]; it.kind = 0; it.sec = -2; it.r = { x0 + i * hw, y + hy, hw, hh }; its.push_back (it); }
            if (cm) y += hy + hh + 6 + kSecGap;
            else { y += hh + 4; ruleY = y; y += 8; }
        }
        const int afterHeroes = (int) its.size(), yRest0 = y;
        for (size_t fi = 0; fi < secs.size(); ++fi)
        {
            const auto& sc = secs[fi];
            std::vector<Ctl*> rest;
            for (auto* c : sc.cs) if (std::find (heroes.begin(), heroes.end(), c) == heroes.end()) rest.push_back (c);
            const bool wid = sc.gi >= 0 && groups[(size_t) sc.gi].widget != nullptr && groups[(size_t) sc.gi].placeExtra;
            if (rest.empty() && ! wid) continue;
            if (cm && (int) its.size() > afterHeroes) y += kSecGap;   // (the gap between two cards)
            if (fi > 0 || cm)
            {
                auto cap = sc.name.toUpperCase();
                for (const char* pre : { "ADD ", "WT ", "GRAIN " }) if (cap.startsWith (pre) && cap.length() > (int) std::strlen (pre) + 2) cap = cap.substring ((int) std::strlen (pre));
                if (cap == "MOVE") cap = "MOVEMENT";
                It it; it.kind = 3; it.sec = (int) fi; it.cap = cap; it.r = { kPad, y, kRowsW - 2 * kPad, cm ? kRowCap + 8 : kRowCap }; its.push_back (it); y += cm ? kRowCap + 8 : kRowCap;
            }
            if (wid) { It it; it.kind = 4; it.sec = (int) fi; it.gi = sc.gi; it.r = { kPad, y + 2, kRowsW - 2 * kPad, kRowWid - 6 }; its.push_back (it); y += kRowWid; }
            for (auto* c : rest)
            {
                It it; it.c = c; it.sec = (int) fi;
                if (c->sl) { it.kind = 1; it.r = { kPad, y, kRowsW - 2 * kPad, kRowSl }; y += kRowSl; }
                else
                {
                    it.kind = 2;
                    const int lx = (c->cb && c->name.isNotEmpty()) ? (int) (RowLook::kLab + RowLook::kPadT) : 0;   // (a box with a name: the name at the left, as on a slider row)
                    it.r = { kPad + lx, y + 2, kRowsW - 2 * kPad - lx, kRowCb - 2 };
                    if (lx > 0) it.cap = rowName (c->name);
                    y += kRowCb + 4;
                }
                its.push_back (it);
            }
        }
        if ((int) its.size() == afterHeroes && ruleY >= 0) { y = ruleY; ruleY = -1; }
        auto putItems = [&]   // the rows and the dials where the plan has them
        {
            popItems.clear(); popTags.clear(); popFrames.clear(); popRules.clear(); popCaps.clear(); popLabs.clear();
            if (ruleY >= 0) popRules.push_back (ruleY);
            for (auto* c : std::initializer_list<juce::Component*> { &undoBtn, &redoBtn, &layoutBtn, &layoutResetBtn, &overlay, &pBank, &pVoice, &pInit, &pPrev, &pNext, &pSave, &pDel, &vaBank, &vaVoice }) c->setVisible (false);
            for (auto& b : pageBtn) b.setVisible (false);
            for (auto& c : ctls) { if (c->sl) c->sl->setVisible (false); else if (c->cb) c->cb->setVisible (false); else if (c->sel) c->sel->setVisible (false); else c->bt->setVisible (false); }
            for (auto& g : groups) { g.box = {}; if (g.widget != nullptr) g.widget->setVisible (false); }
            auto rof = [this] (const juce::Rectangle<int>& d) { return juce::Rectangle<float> ((float) d.getX() * zoom, (float) d.getY() * zoom, (float) d.getWidth() * zoom, (float) d.getHeight() * zoom).toNearestInt(); };
            for (const auto& it : its)
            {
                const auto b = rof (it.r);
                if (it.kind == 3) { popCaps.push_back ({ it.r, it.cap }); continue; }
                if (it.kind == 4) { groups[(size_t) it.gi].widget->setBounds (b); groups[(size_t) it.gi].widget->setVisible (true); continue; }
                if (it.c->sl) { setRowStyle (*it.c, it.kind == 1); it.c->sl->getProperties().set ("rz", (double) zoom); it.c->sl->getProperties().set ("rlab", it.lab > 0 ? (double) it.lab : (double) RowLook::kLab); it.c->sl->getProperties().set ("rval", it.lab > 0 ? 48.0 : (double) RowLook::kVal); it.c->sl->setBounds (b); it.c->sl->setVisible (true); }
                else if (it.c->cb)
                {
                    it.c->cb->getProperties().set ("fontScale", zoom * 1.12f); styleVaCombo (*it.c->cb, vaui::style (0)); it.c->cb->setBounds (b); it.c->cb->setVisible (true);
                    if (it.cap.isNotEmpty()) { const int lw = it.lab > 0 ? it.lab : (int) RowLook::kLab; popLabs.push_back ({ juce::Rectangle<int> (it.r.getX() - lw - (int) RowLook::kPadT, it.r.getY(), lw, it.r.getHeight()), it.cap }); }
                }
                else if (it.c->bt) { it.c->bt->setBounds (b); it.c->bt->setVisible (true); }
                else if (it.c->sel) { it.c->sel->setBounds (b); it.c->sel->setVisible (true); }
            }
        };
        lensArea = {};
        if (lensPlan && cardMode == 5)   // 0.3.257: the Granular page
        {
            const int L = colU, gap = 14, kGrid = 38, kLabW = 112, capH = kRowCap + 8;
            const int first = (int) its.size() > afterHeroes ? its[(size_t) afterHeroes].sec : -1;
            // the left column: the dials, under them the first part
            int leftEnd = yRest0 - kSecGap;
            for (int i = 0; i < afterHeroes; ++i) { const int hw = its[0].r.getWidth(); its[(size_t) i].r.setX ((L - afterHeroes * hw) / 2 + i * hw); }
            for (int i = afterHeroes; i < (int) its.size(); ++i)
            {
                auto& it = its[(size_t) i];
                if (it.sec != first) continue;
                it.r.setWidth (L - 2 * kPad - (it.r.getX() - kPad));
                leftEnd = juce::jmax (leftEnd, it.r.getBottom() + 10);
            }
            // the right column at a scale: the other parts in a grid of one, two or three rows beside each other; returns where the wave starts
            auto right = [&] (float zz, bool put)
            {
                const int RU = juce::jmax (200, (int) ((float) width / zz) - L - gap), nc = RU >= 720 ? 3 : RU >= 470 ? 2 : 1, X0 = L + gap + kPad + 2, inW = RU - 2 * kPad - 10, cg = 26, cw = (inW - (nc - 1) * cg) / nc;
                int yy = kPad + 2, col = 0, sec = -99, low = kPad - 2;
                bool any = false;
                for (int i = afterHeroes; i < (int) its.size(); ++i)
                {
                    auto& it = its[(size_t) i];
                    if (it.sec == first) continue;
                    if (it.sec != sec)
                    {
                        if (any) { if (col > 0) yy += kGrid; yy += 10 + 10 + 4; }
                        sec = it.sec; col = 0; any = true;
                    }
                    if (it.kind == 3) { if (put) it.r = { X0, yy, inW, capH }; yy += capH; continue; }
                    if (it.kind == 4) { if (col > 0) { yy += kGrid; col = 0; } if (put) it.r = { X0, yy + 2, inW, kRowWid - 6 }; yy += kRowWid; low = yy; continue; }
                    const int x = X0 + col * (cw + cg);
                    if (put)
                    {
                        it.lab = kLabW;
                        const int lx = it.kind == 2 && it.cap.isNotEmpty() ? kLabW + (int) RowLook::kPadT : 0;
                        it.r = it.kind == 1 ? juce::Rectangle<int> (x, yy, cw, kRowSl) : juce::Rectangle<int> (x + lx, yy + 3, cw - lx, kRowCb - 2);
                    }
                    low = yy + kGrid;
                    if (++col >= nc) { col = 0; yy += kGrid; }
                }
                return any ? low + 8 + 10 : kPad - 2;
            };
            const int minWave = 270;
            float zz = juce::jlimit (0.8f, juce::jmin (1.25f, juce::jmax (0.8f, popTarget)), (float) width / 1250.0f);
            auto tall = [&] (float q) { return juce::jmax (leftEnd + kPad, right (q, false) + minWave + 2); };
            for (; zz > 0.82f && rowsMaxH > 0 && (float) tall (zz) * zz > (float) rowsMaxH; zz -= 0.02f) {}
            const int top0 = right (zz, true), planU = tall (zz), RU = (int) ((float) width / zz) - L - gap;
            zoom = zz; applyZoom(); scale = zoom; popOx = 0.0f; ruleWU = 0; rowsW = juce::roundToInt ((float) width / zoom); rowsWantW = width;
            layoutH = juce::jmax (juce::roundToInt ((float) planU * zoom) + 2, rowsFillH);
            const int ax = juce::roundToInt ((float) (L + gap + 2) * zoom), ay = juce::roundToInt ((float) top0 * zoom);
            lensArea = { ax, ay, juce::roundToInt ((float) (RU - 4) * zoom), juce::jmax (40, layoutH - ay - 2) };
            if (! place) return;
            putItems();
            gapX0 = gapX1 = 0;
            popSecs.clear();
            std::map<int, size_t> at;
            for (const auto& it : its)
            {
                auto f = at.find (it.sec);
                if (f == at.end()) { PopSec sc; sc.r = it.r; sc.head = it.kind == 3; sc.dials = it.sec == -2; if (sc.head) sc.title = it.cap; sc.col = it.sec == -2 || it.sec == first ? 0 : 1; at[it.sec] = popSecs.size(); popSecs.push_back (sc); }
                else popSecs[f->second].r = popSecs[f->second].r.getUnion (it.r);
            }
            for (auto& sc : popSecs)
                sc.r = juce::Rectangle<int> (sc.col == 0 ? 2 : L + gap + 2, sc.r.getY() - (sc.head ? 4 : 8), (sc.col == 0 ? L : RU) - 4, sc.r.getHeight() + (sc.head ? 4 : 8) + 10);
            updateModMarks();
            return;
        }
        // 0.3.240: the rows stand in one, two or three columns, whichever lets the text be drawn the largest in the room the card has (width and height)
        const int nRest = (int) its.size() - afterHeroes, restEnd = y;
        auto topOf = [&] (int i) { return i >= nRest ? restEnd : its[(size_t) (afterHeroes + i)].r.getY(); };
        int splitT = -1;   // (two columns with the dials in one of them: where the second column should start so both are about as tall)
        bool orbFill = false; int orbFillAt = -1;   // (Orbit Desk: where the second column starts when the rows cannot be split: 0 = all of them, nRest = none)
        auto splitFor = [&] (int nc, std::vector<int>& st) -> int   // where each column starts; the height of the tallest one (-1: this many columns do not fit the rows)
        {
            st.assign ((size_t) nc, 0);
            for (int k = 1; k < nc; ++k)
            {
                const int target = splitT >= 0 && nc == 2 ? splitT : yRest0 + (restEnd - yRest0) * k / nc;
                int pick = -1;
                for (int pass = cm ? 0 : 1; pass < 2 && pick < 0; ++pass)   // (the looks with cards: a column starts with a whole card when it can)
                    for (int i = st[(size_t) k - 1] + 1; i < nRest; ++i)   // (a caption stays with the row under it)
                        if (its[(size_t) (afterHeroes + i - 1)].kind != 3 && (pass == 1 || its[(size_t) (afterHeroes + i)].kind == 3)
                            && (pick < 0 || std::abs (topOf (i) - target) < std::abs (topOf (pick) - target))) pick = i;
                if (pick < 0 && orbFill && nc == 2) pick = orbFillAt;   // (0.3.244 Orbit Desk: one card only - it stands opposite the dials, the circle stays free)
                if (pick < 0) return -1;
                st[(size_t) k] = pick;
            }
            int h = 0;
            for (int k = 0; k < nc; ++k) h = juce::jmax (h, topOf (k + 1 < nc ? st[(size_t) k + 1] : nRest) - topOf (st[(size_t) k]));
            return h;
        };
        // 0.3.241: one scale for every page (never below 1 unless the window is really narrow, at most 1.25), so the text is the same size everywhere; what does not fit
        // is reflowed into more columns, and what still does not fit scrolls. A row is at most about 470 units wide: no slider gets longer than a hand needs.
        struct Plan { int nc = 1, minRW = kRowsW, planH = 0; float z = 0.0f; bool feasible = true, over = false; std::vector<int> st; } best;
        const float zCap = juce::jmin (1.25f, juce::jmax (0.4f, popTarget));
        int nMax = 1;   // (the most columns the width allows at a scale of 1)
        for (int nc = 2; nc <= 3; ++nc) if ((float) width >= 0.97f * (float) (nc * kRowsW + (nc - 1) * kColGap)) nMax = nc;
        int nMin = juce::jmin (nMax, juce::jmax (1, (int) std::ceil ((float) (width + kColGap) / (float) (kRowsW + 120 + kColGap))));   // (a column is at most about 590 units wide)
        // 0.3.242: Orbit Desk: two columns with the round picture between them (the dials on top of the left one);
        //          Console 5: two columns of modules when they fit (the dials on top of the right one)
        const int twoGapPx = cardMode == 5 ? midGapPx : 16;
        const bool orb = cm && (cardMode == 5 ? midGapPx > 0 : nRest >= 2 && (float) (width - twoGapPx) / (float) (2 * colU) >= 0.85f);   // (Orbit Desk: always round the circle, however few rows)
        const int heroCol = cardMode == 4 ? 1 : 0, heroH = afterHeroes > 0 ? yRest0 - kPad : 0;
        if (orb)
        {
            orbFill = cardMode == 5; orbFillAt = afterHeroes > 0 ? 0 : nRest;
            nMin = nMax = 2;
            splitT = juce::jlimit (yRest0, restEnd, heroCol == 0 ? (restEnd + kPad - (afterHeroes > 0 ? 0 : yRest0 - kPad)) / 2 : (2 * yRest0 - kPad + restEnd) / 2);
        }
        bool haveBest = false;
        for (int nc = nMin; nc <= nMax; ++nc)
        {
            std::vector<int> st;
            const int colH = nRest > 0 ? splitFor (nc, st) : (nc == 1 || orbFill ? 0 : -1);
            if (colH < 0) continue;
            if (nRest == 0) st.assign ((size_t) nc, 0);
            Plan pl; pl.nc = nc; pl.st = st;
            pl.minRW = nc * kRowsW + (nc - 1) * kColGap;
            pl.planH = (nRest > 0 ? yRest0 + colH : y) + kPad;
            if (orb && nc == 2)   // (the column with the dials is taller by them)
            {
                const int p0 = topOf (st[1]) - topOf (0), p1 = restEnd - topOf (st[1]);
                pl.planH = kPad + juce::jmax (heroH + (heroCol == 0 ? p0 : p1), heroCol == 0 ? p1 : p0) + kPad;
            }
            const float zw = orb ? (float) juce::jmax (100, width - twoGapPx) / (float) (2 * colU) : (float) width / (float) pl.minRW;
            pl.z = juce::jmax (0.4f, juce::jmin (zCap, zw, juce::jmax (1.0f, rowsMaxH > 0 ? (float) rowsMaxH / (float) pl.planH : zCap)));
            pl.feasible = zw >= 0.97f;
            pl.over = rowsMaxH > 0 && (float) pl.planH * pl.z > (float) rowsMaxH + 1.0f;
            bool take = ! haveBest;
            if (haveBest)
            {
                if (pl.feasible != best.feasible) take = pl.feasible;
                else if (pl.over != best.over) take = ! pl.over;
                else if (pl.over) take = (float) pl.planH * pl.z < (float) best.planH * best.z;
                else take = pl.z > best.z * 1.04f;   // (more columns only when the text really gets larger)
            }
            if (take) { best = pl; haveBest = true; }
        }
        if (! haveBest)   // (nothing could be split this way: one column)
        {
            std::vector<int> st; const int colH = nRest > 0 ? splitFor (1, st) : 0;
            if (nRest == 0) st.assign (1, 0);
            best.nc = 1; best.st = st; best.minRW = kRowsW; best.planH = (nRest > 0 ? yRest0 + colH : y) + kPad;
            best.z = juce::jmax (0.4f, juce::jmin (zCap, (float) width / (float) kRowsW));
        }
        const bool orbit = orb && best.nc == 2;
        const int gapU = orbit ? juce::roundToInt ((float) twoGapPx / best.z) : kColGap;
        const int RW = orbit ? juce::jmax (2 * colU + gapU, juce::roundToInt ((float) width / best.z)) : juce::jmax (best.minRW, juce::roundToInt ((float) width / best.z)), nCols = best.nc, colW = (RW - (nCols - 1) * gapU) / nCols;
        int planH = best.planH;
        zoom = best.z; rowsW = RW; ruleWU = orbit ? colW - 2 * kPad : 0;
        rowsWantW = juce::roundToInt (zoom * (float) (nCols * (kRowsW + 120) + (nCols - 1) * gapU)) + 4;   // (the width the card needs so that no row is longer than about 590 units)
        if (afterHeroes > 0)
        {
            const int hw = its[0].r.getWidth(), hx = orbit ? heroCol * (colW + gapU) : 0, hwAll = orbit ? colW : RW;
            for (int i = 0; i < afterHeroes; ++i) its[(size_t) i].r.setX (hx + (hwAll - afterHeroes * hw) / 2 + i * hw);
        }
        std::vector<std::pair<int, int>> colRange;   // the rows (index in its) of each column
        for (int k = 0; k < nCols && nRest > 0; ++k)
        {
            const int a = best.st[(size_t) k], e = k + 1 < nCols ? best.st[(size_t) k + 1] : nRest;
            const int dy = (orbit && (k != heroCol || afterHeroes == 0) ? kPad : yRest0) - its[(size_t) (afterHeroes + a)].r.getY();   // (two columns: the one without the dials starts at the top)
            for (int i = a; i < e; ++i)
            {
                auto& r = its[(size_t) (afterHeroes + i)].r;
                const int ox = r.getX() - kPad;
                r.translate (k * (colW + gapU), dy); r.setWidth (colW - 2 * kPad - ox);
            }
            colRange.push_back ({ afterHeroes + a, afterHeroes + e });
        }
        if (cm)   // 0.3.243: a card that goes on in the next column gets its name on top there too (no card without a heading)
        {
            const int ch = kRowCap + 8;
            std::vector<It> cont;
            for (size_t k = 0; k < colRange.size(); ++k)
            {
                const auto cr = colRange[k];
                if (cr.first >= cr.second) continue;
                const auto f = its[(size_t) cr.first];
                if (f.kind == 3 || f.sec < 0) continue;
                juce::String cap;
                for (const auto& q : its) if (q.kind == 3 && q.sec == f.sec) { cap = q.cap; break; }
                if (cap.isEmpty()) continue;
                const int y0 = f.r.getY() - (f.kind == 2 ? 2 : 0);
                for (int i = cr.first; i < cr.second; ++i) its[(size_t) i].r.translate (0, ch);
                It c; c.kind = 3; c.sec = f.sec; c.cap = cap; c.r = { (int) k * (colW + gapU) + kPad, y0, colW - 2 * kPad, ch };
                cont.push_back (c);
                planH = juce::jmax (planH, its[(size_t) cr.second - 1].r.getBottom() + kPad);
            }
            for (auto& c : cont) its.push_back (c);
        }
        if (rowsFillH > 0 && ! colRange.empty())   // the rows grow (up to 16 units each) so the settings fill the height of the picture beside them
        {
            int nRows = 0;
            for (const auto& cr : colRange) { int n = 0; for (int i = cr.first; i < cr.second; ++i) if (its[(size_t) i].kind == 1 || its[(size_t) i].kind == 2) ++n; nRows = juce::jmax (nRows, n); }
            const int extra = juce::roundToInt ((float) rowsFillH / zoom) - planH, per = nRows > 0 ? juce::jlimit (0, 6, extra / nRows) : 0;
            if (per > 0)
            {
                int maxOff = 0;
                for (const auto& cr : colRange)
                {
                    int off = 0;
                    for (int i = cr.first; i < cr.second; ++i)
                    {
                        auto& it = its[(size_t) i];
                        it.r.translate (0, off);
                        if (it.kind == 1) { it.r.setHeight (it.r.getHeight() + per); off += per; }
                        else if (it.kind == 2) { it.r.setHeight (it.r.getHeight() + per / 2); off += per; }
                    }
                    maxOff = juce::jmax (maxOff, off);
                }
                planH += maxOff;
            }
        }
        if (vaMaxH > 0) zoom = juce::jlimit (0.4f, 1.6f, juce::jmax (juce::jmin (zoom, (float) (vaMaxH - 2) / (float) planH), juce::jmin (zoom, kMinZoom)));
        applyZoom(); scale = zoom;
        popOx = 0.0f; rowsW = RW;
        layoutH = juce::jmax (juce::roundToInt ((float) planH * zoom) + 2, rowsFillH);
        if (! place) return;
        putItems();
        popSecs.clear();
        gapX0 = orbit && cardMode == 5 ? juce::roundToInt ((float) colW * zoom) : 0;   // (Orbit Desk: the round screen between the columns takes the clicks)
        gapX1 = orbit && cardMode == 5 ? juce::roundToInt ((float) (colW + gapU) * zoom) : 0;
        if (cm)   // the cards: one per part of the stage and column, around its rows (design units)
        {
            std::map<int, size_t> at;
            for (const auto& it : its)
            {
                const bool wideDials = it.sec == -2 && ! orbit;   // (the dials over all the columns: one card across)
                const int col = wideDials ? 0 : juce::jlimit (0, nCols - 1, it.r.getCentreX() / juce::jmax (1, colW + gapU)), key = (it.sec + 2) * 8 + col;
                auto f = at.find (key);
                if (f == at.end())
                {
                    PopSec s; s.r = it.r; s.head = it.kind == 3; s.col = col; s.dials = it.sec == -2;
                    if (s.head) s.title = it.cap;
                    at[key] = popSecs.size(); popSecs.push_back (s);
                }
                else
                {
                    auto& s = popSecs[f->second];
                    s.r = s.r.getUnion (it.r);
                    if (it.kind == 3 && ! s.head) { s.head = true; s.title = it.cap; }
                }
            }
            for (auto& s : popSecs)
            {
                const int x0 = s.col * (colW + gapU) + 2;
                if (s.dials && ! orbit)   // (one card across the whole width)
                {
                    const int hy = cardMode == 4 ? kRowCap + 12 + 4 : 8;
                    if (cardMode == 4) { s.head = true; s.title = "CONTROLS"; }
                    s.r = juce::Rectangle<int> (2, s.r.getY() - hy, RW - 4, s.r.getHeight() + hy + 6);
                    continue;
                }
                if (s.dials && cardMode == 4)
                {
                    static const char* nm[6] = { "", "", "FILTER", "ENVELOPE", "LFO", "VOICE" };
                    s.head = true;
                    s.title = (popTile == 1 ? juce::String (curEngine == 1 ? "WAVETABLE" : curEngine == 2 ? "GRANULAR" : curEngine == 3 ? "ADDITIVE" : curEngine == 7 ? "VOWEL" : "OSCILLATOR") : juce::String (nm[juce::jlimit (0, 5, popTile)])) + " CONTROLS";
                    s.r = juce::Rectangle<int> (x0, s.r.getY() - (kRowCap + 12) - 4, colW - 4, s.r.getHeight() + (kRowCap + 12) + 4 + 6);
                    continue;
                }
                s.r = juce::Rectangle<int> (x0, s.r.getY() - (s.head ? 4 : 8), colW - 4, s.r.getHeight() + (s.head ? 4 : 8) + 10);
            }
        }
        updateModMarks();
    }
    void layoutPopup (int width, bool place)
    {
        if (vaCanvas()) { layoutCanvas (width, place); return; }
        if (rowsMode()) { layoutRows (width, place); return; }
        if (place) popRules.clear();
        std::vector<PopItem> items;
        std::vector<StageTag> tags;
        // the panels of the analog engine
        int panelsRight = 0, panelsBottom = 0;
        if (curEngine == 4)
        {
            // a card: the panels flow like the groups of the other engines (they wrap to the width of the card at the scale asked for); a window: where the table puts them
            int fx = kPad, fy = kPad, rowH = 0, widestP = 0;
            const int flowLimit = popTarget > 0.0f ? juce::roundToInt ((float) width / popTarget) : 0;
            for (const auto& pp : (popTarget > 0.0f && popTile == 1 && srcTabKey() >= 0) ? vaTabPanels (srcTabKey()) : popPanels (popTile))
                if (! (popTarget > 0.0f && ! vaCanvas() && (juce::String (pp.name) == "FILTER RESPONSE" || juce::String (pp.name) == "OUTPUT")))   // (a card has the filter picture above: no second one)
                for (size_t i = 0; i < vaPanels.size(); ++i)
                    if (vaPanels[i].name == juce::String (pp.name))
                    {
                        const int pw = juce::roundToInt (vaPanels[i].r.getWidth()), ph = juce::roundToInt (vaPanels[i].r.getHeight());
                        juce::Rectangle<int> b (kPad + juce::roundToInt (pp.x), kPad + juce::roundToInt (pp.y), pw, ph);
                        if (popTarget > 0.0f && ! vaCanvas())
                        {
                            if (fx > kPad && fx + pw + kPad > flowLimit) { fx = kPad; fy += rowH + kGap; rowH = 0; }
                            b = { fx, fy, pw, ph }; fx += pw + kGap; rowH = juce::jmax (rowH, ph); widestP = juce::jmax (widestP, pw);
                        }
                        items.push_back ({ -1, (int) i, b });
                        panelsRight = juce::jmax (panelsRight, b.getRight()); panelsBottom = juce::jmax (panelsBottom, b.getBottom());
                        break;
                    }
            (void) widestP;
            if (vaCanvas())
                for (const auto& f : vaFrames())
                {
                    panelsRight = juce::jmax (panelsRight, kPad + f.r.getRight()); panelsBottom = juce::jmax (panelsBottom, kPad + f.r.getBottom());
                }
        }
        // the groups
        std::vector<int> W (groups.size(), 0), H (groups.size(), 0);
        std::vector<size_t> flow; int widest = 1, beside = -1;
        for (size_t gi = 0; gi < groups.size() && (int) gi < vaFirstGroup; ++gi)
        {
            if (! shown (groups[gi])) continue;
            int nK = 0, nC = 0;
            for (auto& c : ctls) if (c->group == (int) gi && ctlOn (*c)) { if (c->sl) ++nK; else ++nC; }
            const auto sz = groups[gi].rail ? juce::Point<int> (4 * kCw + 2 * kPad, kHead + kKh + 8) : groupSize (gi, nK, nC);
            W[gi] = sz.x; H[gi] = sz.y;
            if (curEngine == 4 && groups[gi].name == "ENV SHAPE" && popTarget <= 0.0f) { beside = (int) gi; continue; }   // (stands beside the envelope panel, as tall as it)
            flow.push_back (gi); widest = juce::jmax (widest, sz.x);
        }
        if (beside >= 0)
        {
            const juce::Rectangle<int> b (panelsRight + kGap, kPad, W[(size_t) beside] + 2 * kCw, panelsBottom - kPad);
            items.push_back ({ beside, -1, b }); panelsRight = b.getRight();
        }
        static const int least[8] = { 0, 1200, 0, 0, 1110, 1140, 0, 0 };   // (so a stage of the source window stays on one line, the matrix stands beside the macros, the effects two by two)
        const int limit = popTarget > 0.0f ? juce::jmax (juce::roundToInt ((float) width / popTarget), widest + 3 * kPad + kTagW + 4)   // (a card: wrap to its width)
                                           : juce::jmax (juce::roundToInt ((float) width / 0.95f), widest + 3 * kPad + kTagW + 4, flow.empty() ? 0 : least[popTile]);
        int flowRight = 0, bottom = panelsBottom;
        std::vector<juce::Rectangle<int>> box (groups.size());
        if (! flow.empty())
        {
            const auto e = flowStages (rowsFor (popTile), flow, W, H, box, tags, panelsBottom > 0 ? panelsBottom + kGap : kPad, limit);
            flowRight = e.x; bottom = juce::jmax (bottom, e.y);
        }
        const int right = juce::jmax (panelsRight, flowRight);
        // both blocks stand in the middle
        const int planW = juce::jmax (right + kPad, curEngine == 4 && flow.empty() && popTarget <= 0.0f ? juce::roundToInt ((float) width / 0.95f) : limit), planH = bottom + kPad;
        const int panelShift = popTarget > 0.0f ? 0 : juce::jmax (0, (planW - kPad - panelsRight) / 2 - kPad / 2), flowShift = popTarget > 0.0f ? 0 : juce::jmax (0, (planW - kPad - flowRight) / 2 - kPad / 2);   // (0.3.209: a card's settings start at the left, under its title)
        for (auto& it : items) it.box.translate (panelShift, 0);
        std::vector<PopFrame> frames;
        if (vaCanvas()) { frames = vaFrames(); for (auto& f : frames) f.r.translate (kPad + panelShift, kPad); }
        for (const size_t gi : flow) items.push_back ({ (int) gi, -1, box[gi].translated (flowShift, 0) });
        for (auto& t : tags) t.box.translate (flowShift, 0);
        zoom = juce::jlimit (0.4f, vaCanvas() ? 2.6f : (popTarget > 1.0f ? popTarget : 1.6f), (float) width / (float) planW);   // (0.3.208: a card's scale is capped at the one the page asked for, so the page can choose a smaller one to fit its height)
        if (vaMaxH > 0) zoom = juce::jlimit (0.4f, 1.6f, juce::jmax (juce::jmin (zoom, (float) (vaMaxH - 2) / (float) planH), juce::jmin (zoom, kMinZoom)));   // (0.3.200: the settings grow into the height that is left, not only into the width)
        applyZoom(); scale = zoom;
        popOx = popTarget > 0.0f ? 0.0f : juce::jmax (0.0f, ((float) width - (float) planW * zoom) * 0.5f);
        layoutH = juce::roundToInt ((float) planH * zoom) + 2;
        if (! place) return;
        popItems = items; popTags = tags; popFrames = frames;
        for (auto* c : std::initializer_list<juce::Component*> { &undoBtn, &redoBtn, &layoutBtn, &layoutResetBtn, &overlay, &pBank, &pVoice, &pInit, &pPrev, &pNext, &pSave, &pDel, &vaBank, &vaVoice }) c->setVisible (false);
        for (auto& b : pageBtn) b.setVisible (false);
        for (auto& c : ctls) { if (c->sl) c->sl->setVisible (false); else if (c->cb) c->cb->setVisible (false); else if (c->sel) c->sel->setVisible (false); else c->bt->setVisible (false); }
        for (auto& g : groups) { g.box = {}; if (g.widget != nullptr) g.widget->setVisible (false); }
        auto rectOf = [this] (float rx, float ry, float rw, float rh) { return juce::Rectangle<float> (popOx + rx * zoom, ry * zoom, rw * zoom, rh * zoom).toNearestInt(); };
        const RectOf rof = rectOf;
        auto comp = [] (Ctl& c) { return c.sl ? (juce::Component*) c.sl.get() : c.cb ? (juce::Component*) c.cb.get() : c.sel ? (juce::Component*) c.sel.get() : (juce::Component*) c.bt.get(); };
        for (const auto& it : popItems)
        {
            if (it.group >= 0)
            {
                const size_t gi = (size_t) it.group;
                const auto& d = it.box;
                groups[gi].box = rof ((float) d.getX(), (float) d.getY(), (float) d.getWidth(), (float) d.getHeight());
                groups[gi].gz = zoom;
                for (auto& c : ctls) if (c->group == it.group) comp (*c)->setVisible (ctlOn (*c));
                if (groups[gi].widget != nullptr) groups[gi].widget->setVisible (true);
                if (groups[gi].placeFn) groups[gi].placeFn (d, rof);
                else placeGroup (gi, curEngine == 4 && groups[gi].name == "ENV SHAPE" && popTarget <= 0.0f ? d.withTrimmedTop (12) : d, 1.0f, rof);   // (level with the dials of the panel beside it)
                continue;
            }
            const auto& p = vaPanels[(size_t) it.va];
            for (auto& c : ctls)
            {
                if (c->group < vaFirstGroup || c->group >= vaEndGroup || c->cell.isEmpty() || vaPanelOf (c->cell.getCentre()) != it.va) continue;
                comp (*c)->setVisible (true);
                comp (*c)->setBounds (rof ((float) it.box.getX() + c->cell.getX() - p.r.getX(), (float) it.box.getY() + c->cell.getY() - p.r.getY(), c->cell.getWidth(), c->cell.getHeight()));
            }
        }
    }
    // 0.3.242: a card of the Orbit Desk look (soft, floating) or a module of the Console 5 look (raised, a heading band, a screw)
    void skinCard (juce::Graphics& g, const PopSec& s)
    {
        const auto r = juce::Rectangle<float> ((float) s.r.getX() * zoom, (float) s.r.getY() * zoom, (float) s.r.getWidth() * zoom, (float) s.r.getHeight() * zoom);
        if (cardMode == 5)
        {
            const float rad = 20.0f * zoom;
            for (int i = 3; i >= 1; --i) { g.setColour (juce::Colours::black.withAlpha (0.022f)); g.fillRoundedRectangle (r.translated (0.0f, 2.5f * (float) i).expanded (1.5f * (float) i), rad + 1.5f * (float) i); }
            g.setGradientFill (juce::ColourGradient (synfx::body().brighter (0.04f), 0.0f, r.getY(), synfx::body().darker (0.025f), 0.0f, r.getBottom(), false));
            g.fillRoundedRectangle (r, rad);
            g.setColour (juce::Colours::white.withAlpha (0.9f)); g.drawRoundedRectangle (r.reduced (0.6f), rad, 1.2f);
            return;
        }
        const float rad = 6.0f * zoom;
        g.setColour (juce::Colours::black.withAlpha (0.12f)); g.fillRoundedRectangle (r.translated (0.0f, 1.5f), rad);
        g.setColour (synfx::body()); g.fillRoundedRectangle (r, rad);
        if (s.head)
        {
            const float bh = (float) (kRowCap + 12) * zoom;
            const auto band = r.withHeight (bh);
            juce::Graphics::ScopedSaveState keep (g);
            juce::Path clip; clip.addRoundedRectangle (band.getX(), band.getY(), band.getWidth(), band.getHeight(), rad, rad, true, true, false, false);
            g.reduceClipRegion (clip);
            g.setGradientFill (juce::ColourGradient (synfx::plate(), 0.0f, band.getY(), synfx::body().darker (0.05f), 0.0f, band.getBottom(), false));
            g.fillRect (band);
        }
        if (s.head)
        {
            const float bh = (float) (kRowCap + 12) * zoom;
            g.setColour (synfx::edge()); g.fillRect (r.getX(), r.getY() + bh, r.getWidth(), 1.0f);
            synfx::screw (g, { r.getRight() - 12.0f * zoom, r.getY() + bh * 0.5f }, 4.0f * zoom);
            if (s.dials) skinHeading (g, juce::Rectangle<float> (r.getX() + 2.0f * zoom, r.getY() + 4.0f * zoom, r.getWidth() - 30.0f * zoom, (float) (kRowCap + 8) * zoom), s.title);
        }
        g.setColour (synfx::edge()); g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.85f)); g.drawLine (r.getX() + rad, r.getY() + 1.5f, r.getRight() - rad, r.getY() + 1.5f, 1.0f);
        g.drawLine (r.getX() + 1.5f, r.getY() + rad, r.getX() + 1.5f, r.getBottom() - rad, 1.0f);
    }
    void skinHeading (juce::Graphics& g, juce::Rectangle<float> box, const juce::String& t)
    {
        const bool orb = cardMode == 5;
        const float ih = (orb ? 17.0f : 15.0f) * zoom;
        auto row = box.reduced (10.0f * zoom, 0.0f);
        const auto ic = row.removeFromLeft (ih * 1.35f).withSizeKeepingCentre (ih * 1.35f, ih * 0.9f);
        synfx::icon (g, ic, synfx::iconFor (t), orb ? synfx::accent (0).b : synfx::ink(), juce::jmax (1.3f, 1.8f * zoom));
        row.removeFromLeft (9.0f * zoom);
        g.setColour (synfx::ink());
        g.setFont (uiFont (juce::jmax (10.0f, (orb ? 16.0f : 15.0f) * zoom), true).withExtraKerningFactor (orb ? 0.04f : 0.07f));
        g.drawFittedText (t, row.toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
    }
    void paintPopup (juce::Graphics& g)
    {
        if (vaCanvas()) { paintCanvas (g); return; }
        if (! seeThrough) g.fillAll (vaui::frame().page);   // (0.3.242: Console 5 / Orbit Desk: the card behind draws the module)
        updateModMarks();   // (the rings follow the sound as soon as the card is drawn)
        for (const auto& s : popSecs) skinCard (g, s);
        for (const int ry : popRules) { g.setColour (synfx::edge()); g.fillRect ((float) kPad * zoom, (float) ry * zoom, (float) (ruleWU > 0 ? ruleWU : rowsW - 2 * kPad) * zoom, 1.0f); }
        for (const auto& lb : popLabs)
        {
            g.setColour (synfx::muted()); g.setFont (uiFont (juce::jmax (9.0f, 16.0f * zoom), false));
            g.drawFittedText (lb.t, juce::Rectangle<float> (((float) lb.r.getX() + 2.0f) * zoom, (float) lb.r.getY() * zoom, ((float) lb.r.getWidth() - 6.0f) * zoom, (float) lb.r.getHeight() * zoom).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
        }
        for (const auto& cp : popCaps)
        {
            const auto box = juce::Rectangle<float> ((float) cp.r.getX() * zoom, (float) cp.r.getY() * zoom, (float) cp.r.getWidth() * zoom, (float) cp.r.getHeight() * zoom);
            if (cardMode != 0) { skinHeading (g, box, cp.t); continue; }
            g.setColour (synfx::edge()); g.fillRect (box.getX(), box.getY(), box.getWidth(), 1.0f);
            g.setColour (synfx::muted()); g.setFont (uiFont (juce::jmax (10.0f, 13.5f * zoom), true).withExtraKerningFactor (0.1f));
            g.drawFittedText (cp.t, box.withTrimmedLeft (2.0f * zoom).withHeight (24.0f * zoom).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
        }
        for (const auto& f : popFrames)
        {
            const juce::Rectangle<float> r (popOx + (float) f.r.getX() * zoom, (float) f.r.getY() * zoom, (float) f.r.getWidth() * zoom, (float) f.r.getHeight() * zoom);
            synfx::panel (g, r, f.hue, 12.0f * zoom);
            synfx::banner (g, { r.getX(), r.getY(), r.getWidth(), 32.0f * zoom }, f.hue, f.title, 19.0f * zoom, 12.0f * zoom);
        }
        for (const auto& t : popTags)
            if (popTarget <= 0.0f) paintStageTag (g, juce::Rectangle<float> (popOx + (float) t.box.getX() * zoom, (float) t.box.getY() * zoom, (float) t.box.getWidth() * zoom, (float) t.box.getHeight() * zoom), t.label, zoom);
        for (const auto& it : popItems)
        {
            if (it.group < 0) { paintVaPanel (g, it.va, popOx + (float) it.box.getX() * zoom, (float) it.box.getY() * zoom, zoom, curInst()); continue; }
            const auto& gr = groups[(size_t) it.group];
            if (gr.bare) continue;
            if (curEngine != 4 || gr.name != "ENV SHAPE" || popTarget > 0.0f) { paintGroupBox (g, gr); continue; }
            // beside a panel of the analog engine: drawn like one (the title above the card)
            juce::Graphics::ScopedSaveState save (g);
            g.addTransform (juce::AffineTransform::scale (zoom).translated (popOx, 0.0f));
            const auto r = it.box.toFloat();
            const auto body = r.withTrimmedTop (vaui::kTitleH);
            synfx::panel (g, r, synfx::kAmp, 9.0f);
            synfx::banner (g, { r.getX(), r.getY(), r.getWidth(), (float) vaui::kTitleH }, synfx::kAmp, gr.name, 11.5f, 9.0f);
        }
    }
public:
    // makes this panel the settings part of a pop-out window: the controls of one screen of `owner`, which keeps the history
    void setPopup (int tile, SynthPanel* owner)
    {
        popTile = tile; master = owner;
        if (owner != nullptr) { selected = owner->selected; layerSel = owner->layerSel; }
        refresh();
        relayout();
    }
    void externalRefresh() { if (master != nullptr) { selected = master->selected; layerSel = master->layerSel; } syncValues(); repaint(); }
    // the boxes of a window (groups and panels): how many pairs lie over each other, how many stand outside it
    int testPopBoxOverlaps() const
    {
        int n = 0;
        for (size_t a = 0; a < popItems.size(); ++a) for (size_t b = a + 1; b < popItems.size(); ++b) if (popItems[a].box.intersects (popItems[b].box)) ++n;
        for (const auto& it : popItems) if (it.box.getX() < 0 || it.box.getY() < 0 || popOx + (float) it.box.getRight() * zoom > (float) getWidth() + 1.0f) ++n;
        return n;
    }
    // the analog page: the size it is designed at
    juce::Point<float> testVaDesign() const { return { vaui::kDesignW, vaui::kDesignH }; }
    int testPopShown() const { int n = 0; for (auto& c : ctls) if ((c->sl && c->sl->isVisible()) || (c->cb && c->cb->isVisible()) || (c->sel && c->sel->isVisible()) || (c->bt && c->bt->isVisible())) ++n; return n; }
    bool testPopDial (const juce::String& group, const juce::String& name, double v)
    {
        for (auto& c : ctls) if (c->sl && c->sl->isVisible() && c->sl->getName() == name && groups[(size_t) c->group].name == group) { c->sl->setValue (v, juce::sendNotificationSync); return true; }
        return false;
    }
    // dev / tests: the "Modulate with" choice of the menu of a setting (a row of the matrix is made, or taken away when it was there); false = that setting cannot be modulated
    bool testToggleMod (int src, const juce::String& grp, const juce::String& name)
    {
        for (int d = 1; d < modsys::DstCount; ++d) { ModAim a; if (modAim (d, a) && name == a.name && grp == a.grp) { toggleMod (src, d); return true; } }
        return false;
    }
    int testPopOutside() const
    {
        int bad = 0; const auto me = getLocalBounds().expanded (2);
        for (auto& c : ctls) { const juce::Component* k = c->sl ? (const juce::Component*) c->sl.get() : c->cb ? (const juce::Component*) c->cb.get() : c->sel ? (const juce::Component*) c->sel.get() : (const juce::Component*) c->bt.get(); if (k->isVisible() && (! me.contains (k->getBounds()) || k->getWidth() < 8 || k->getHeight() < 6)) ++bad; }
        return bad;
    }
    void setHeaderOnly (bool b) { headerOnly = b; }
    void setPopTarget (float t) { popTarget = t; }
    int headerHeight() const { return kTabsH + 44; }
    juce::TextButton& undoButton() { return undoBtn; }
    juce::TextButton& redoButton() { return redoBtn; }
private:

    // (0.3.201) the page of the cards: only the preset bar (bank, voice, init, < >, save / delete; on the analog engine its own boxes)
    void layoutHeader (int width, bool place)
    {
        top = kTabsH + 4; layoutH = headerHeight(); railBox = {};
        if (! place) return;
        for (auto* c : std::initializer_list<juce::Component*> { &layoutBtn, &layoutResetBtn, &overlay }) c->setVisible (false);
        for (auto& b : pageBtn) b.setVisible (false);
        for (auto& g : groups) if (g.widget != nullptr) g.widget->setVisible (false);
        layoutPresetRow (width);   // (the classic engines; it hides the bar when the analog engine is shown)
        const bool va = curEngine == 4;
        const int hy = kTabsH + 7, dx = presetDx(), right = width;
        vaBank.setVisible (va); vaVoice.setVisible (va);
        if (va) { vaBank.setBounds (492 + dx, hy, 120, 26); vaVoice.setBounds (620 + dx, hy, 190, 26); vaBank.setVisible (612 + dx < right - 160); vaVoice.setVisible (810 + dx < right - 160); }
        else
        {   // the other engines: the same bar (0.3.207)
            auto put = [&] (juce::Component& c, int x, int w) { c.setBounds (x + dx, hy, w, 26); c.setVisible (x + dx + w < right - 160); };
            pPrev.setBounds (14 + dx, 5, 36, 36); pNext.setBounds (444 + dx, 5, 36, 36);
            put (pBank, 492, 120); put (pVoice, 620, 190); put (pInit, 818, 96); put (pSave, 922, 84); put (pDel, 1014, 84);
        }
        for (auto& c : ctls)
        {
            juce::Component* comp = c->sl ? (juce::Component*) c->sl.get() : c->cb ? (juce::Component*) c->cb.get() : c->sel ? (juce::Component*) c->sel.get() : (juce::Component*) c->bt.get();
            const bool keep = va && (c.get() == vaInitCtl || c.get() == vaPrevCtl || c.get() == vaNextCtl || c.get() == vaImportCtl || c.get() == vaDeleteCtl);
            if (! keep) { comp->setVisible (false); continue; }
            comp->setVisible (true);
            if (c.get() == vaInitCtl) { comp->setBounds (818 + dx, hy, 96, 26); comp->setVisible (914 + dx < right - 160); }
            else if (c.get() == vaPrevCtl) comp->setBounds (14 + dx, 5, 36, 36);
            else if (c.get() == vaNextCtl) comp->setBounds (444 + dx, 5, 36, 36);
            else { const int x = (c.get() == vaImportCtl ? 922 : 1014) + dx; comp->setBounds (x, hy, 84, 26); comp->setVisible (x + 84 < right - 160); }
        }
    }
    void paintHeader (juce::Graphics& g)
    {
        const auto fr = vaui::frame();
        g.fillAll (fr.page);
        g.setColour (fr.bar);
        if (true)
        {
            const float lx = 56.0f + (float) presetDx();
            g.setColour (synfx::header()); g.fillRoundedRectangle (lx, 5.0f, 380.0f, 36.0f, 6.0f);
            g.setColour (synfx::lcdLine()); g.drawRoundedRectangle (lx + 0.5f, 5.5f, 379.0f, 35.0f, 6.0f, 1.0f);
            g.setColour (synfx::lcdInk()); g.setFont (juce::Font (juce::FontOptions (monoFamily(), 27.0f, juce::Font::bold)));
            const auto nm = curEngine == 4 ? vaVoice.getText() : pVoice.getText();
            g.drawText (nm.startsWith ("choose") ? (curEngine == 4 ? vaBank.getText() : pBank.getText()) : nm, (int) lx + 14, 5, 360, 36, juce::Justification::centredLeft, false);
        }
        else
        {
        g.fillRoundedRectangle (4.0f, (float) kTabsH + 2.0f, (float) getWidth() - 8.0f, 36.0f, 8.0f);
        g.setColour (fr.text);
        g.setFont (uiFont (13.0f, true));
        g.drawText ("BANK", 16 + presetDx(), kTabsH + 2, 44, 36, juce::Justification::centredLeft, false);
        g.drawText ("VOICE", 220 + presetDx(), kTabsH + 2, 56, 36, juce::Justification::centredLeft, false);
        }
        paintLayerTag (g);
    }

    int comboStamp = 0;
    void layout (int width, bool place)
    {
        if (comboStamp != synfx::skinStamp())   // (0.3.210: the boxes take the colours of the look that is on now)
        {
            comboStamp = synfx::skinStamp();
            for (auto& c : ctls) if (c->cb) styleVaCombo (*c->cb, vaui::style (0));
            for (auto* cb : { &vaBank, &vaVoice, &pBank, &pVoice }) styleVaCombo (*cb, vaui::style (0));
        }
        if (popTile != 0) { layoutPopup (width, place); return; }
        if (headerOnly) { layoutHeader (width, place); return; }
        if (curEngine == 4 && pageNow() == 0) { layoutVa (width, place); return; }
        if (place) { vaBank.setVisible (false); vaVoice.setVisible (false); }
        const auto plan = classicPlan();
        const float wScale = ((float) width - (float) kRailW) / (float) plan.w;
        float sc = wScale;
        if (vaMaxH > 0) sc = vaFill ? juce::jmax (((float) vaMaxH - (float) topNow() - 6.0f) / (float) plan.h, juce::jmin (wScale, kMinZoom)) : juce::jmax (juce::jmin (wScale, ((float) vaMaxH - (float) topNow() - 6.0f) / (float) plan.h), juce::jmin (wScale, kMinZoom));
        zoom = juce::jlimit (0.3f, 1.5f, sc);
        applyZoom();
        scale = zoom;
        const float offX = (float) kRailW + juce::jmax (0.0f, ((float) width - (float) kRailW - (float) plan.w * zoom) * 0.5f);
        edOx = offX; edOy = (float) top; edZ = zoom;
        auto rectOf = [&] (float x, float y, float w, float h) { return juce::Rectangle<float> (offX + x * zoom, (float) top + y * zoom, w * zoom, h * zoom).toNearestInt(); };
        auto railOf = [&] (float x, float y, float w, float h) { return juce::Rectangle<float> (x, (float) top + y, w, h).toNearestInt(); };   // (0.3.135: the bar and what is on it are in real pixels, the same size on every page and engine; the page is centred right of it)
        if (place) layoutPresetRow (width);
        const RectOf rectFn = rectOf, railFn = railOf;
        const int barH = juce::jmax (railDesignH(), juce::roundToInt ((float) plan.h * zoom));
        railBox = railOf (2.0f, 0.0f, (float) kRailW - 4.0f, (float) barH);
        if (place)   // the page buttons of the rail, in the order PLAY, SOUND, MOD, FX
        {
            static const int order[4] = { 3, 0, 1, 2 };
            int slot = 0;
            for (int pg : order)
            {
                const bool on = pg != 1 || ! noModPage();
                pageBtn[pg].setVisible (on);
                if (on) pageBtn[pg].setBounds (railOf ((float) kPad, (float) (4 + slot++ * kRailStep), (float) railDesignW() - 2.0f * (float) kPad, (float) kRailBtnH));
            }
        }
        for (size_t gi = 0; gi < groups.size(); ++gi)
        {
            const bool vis = shown (groups[gi]);
            if (place)
            {
                for (auto& c : ctls)
                    if (c->group == (int) gi) { const bool on = vis && ctlOn (*c); if (c->sl) c->sl->setVisible (on); else if (c->cb) c->cb->setVisible (on); else if (c->sel) c->sel->setVisible (on); else c->bt->setVisible (on); }
                if (groups[gi].widget != nullptr) groups[gi].widget->setVisible (vis);
            }
            if (! vis) { groups[gi].box = {}; continue; }
            const auto& d = plan.box[gi];
            const float gs = groups[gi].rail ? 1.0f : plan.s[gi];   // the scale the user gave the section: everything in it is placed at (position + offset * gs), (size * gs)
            const RectOf base = groups[gi].rail ? railFn : rectFn;   // (the macros stand in the bar)
            const float ox = (float) d.getX(), oy = (float) d.getY();
            const RectOf rof = [base, gs, ox, oy] (float x, float y, float w, float h) { return base (ox + (x - ox) * gs, oy + (y - oy) * gs, w * gs, h * gs); };
            groups[gi].box = rof ((float) d.getX(), (float) d.getY(), (float) d.getWidth(), (float) d.getHeight());
            groups[gi].gz = (groups[gi].rail ? 1.0f : zoom) * gs;
            if (! place) continue;
            if (groups[gi].placeFn) { groups[gi].placeFn (d, rof); continue; }
            placeGroup (gi, d, gs, rof);
        }
        if (place && vaEngineCtl != nullptr && vaEngineCtl->cb != nullptr) vaEngineCtl->cb->setVisible (false);   // (the model is chosen in the rack; the box stays as the control behind it)
        layoutH = top + barH + 6;
        if (place) layoutEditorButtons (width);
    }

    // ---- 0.3.135: the layout editor. The LAYOUT button of the rail switches it on: a grid shows, every section (OSC 1, FILTER, AMP ...) gets an outline, a drag on a section moves it
    // (snapped to the grid) and a drag on the square in its corner scales it (the dials and boxes in it scale with it). The places are kept per engine and page in Config::synthLayout;
    // RESET puts the page back as it was. Nothing changes in the sound.
    struct EdItem { juce::String key, label; float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f, s = 1.0f; };   // design units; w x h is the natural size, it stands there as (w * s) x (h * s)
    struct EditOverlay : juce::Component
    {
        std::function<void (juce::Graphics&)> paintFn; std::function<bool (int, int)> hitFn;
        std::function<void (juce::Point<float>)> downFn, dragFn, moveFn; std::function<void()> upFn;
        void paint (juce::Graphics& g) override { if (paintFn) paintFn (g); }
        bool hitTest (int x, int y) override { return hitFn && hitFn (x, y); }
        void mouseDown (const juce::MouseEvent& e) override { if (downFn) downFn (e.position); }
        void mouseDrag (const juce::MouseEvent& e) override { if (dragFn) dragFn (e.position); }
        void mouseUp (const juce::MouseEvent&) override { if (upFn) upFn(); }
        void mouseMove (const juce::MouseEvent& e) override { if (moveFn) moveFn (e.position); }
    };
    bool editing = false, edDragging = false, edSave = true;
    int edHoldW = 0, edHoldH = 0, edMode = 0, edIdx = -1;   // (while a section is dragged the page keeps its size, so it does not rescale under the mouse)
    float edOx = 0.0f, edOy = 0.0f, edZ = 1.0f, edHoldVW = 0.0f, edHoldVH = 0.0f;   // design units -> pixels of the page now: x * edZ + edOx
    EdItem edStart; juce::Point<float> edDown;
    juce::TextButton layoutBtn, layoutResetBtn;
    EditOverlay overlay;

    // the analog page: where a panel stands now (its own place, or the one the user gave it)
    juce::String vaKey (int i) const { return "4/0/" + vaPanels[(size_t) i].name; }
    Place vaPlace (int i) const
    {
        const auto& p = vaPanels[(size_t) i]; const auto& m = placeMap();
        if (const auto it = m.find (vaKey (i)); it != m.end()) return it->second;
        return { p.r.getX(), p.r.getY(), 1.0f };
    }
    int vaPanelOf (juce::Point<float> c) const { for (size_t i = 0; i < vaPanels.size(); ++i) if (vaPanels[i].r.contains (c)) return (int) i; return -1; }
    juce::Rectangle<float> vaMapCell (const juce::Rectangle<float>& cell) const   // a control of a panel moves and scales with its panel
    {
        const int i = vaPanelOf (cell.getCentre());
        if (i < 0) return cell;
        const auto pl = vaPlace (i); const auto& p = vaPanels[(size_t) i];
        return { pl.x + (cell.getX() - p.r.getX()) * pl.s, pl.y + (cell.getY() - p.r.getY()) * pl.s, cell.getWidth() * pl.s, cell.getHeight() * pl.s };
    }
    juce::Point<float> vaExtent() const   // the design size of the analog page: the standard one, or what the moved panels need
    {
        float w = vaui::kDesignW, h = vaui::kDesignH;
        for (size_t i = 0; i < vaPanels.size(); ++i) { const auto pl = vaPlace ((int) i); w = juce::jmax (w, pl.x + vaPanels[i].r.getWidth() * pl.s + 8.0f); h = juce::jmax (h, pl.y + vaPanels[i].r.getHeight() * pl.s + 8.0f); }
        if (edDragging) { w = juce::jmax (w, edHoldVW); h = juce::jmax (h, edHoldVH); }
        return { w, h };
    }
    bool vaPage() const { return curEngine == 4 && pageNow() == 0; }

    std::vector<EdItem> editItems() const
    {
        std::vector<EdItem> v;
        if (vaPage())
        {
            for (size_t i = 0; i < vaPanels.size(); ++i) { const auto pl = vaPlace ((int) i); v.push_back ({ vaKey ((int) i), vaPanels[i].name, pl.x, pl.y, vaPanels[i].r.getWidth(), vaPanels[i].r.getHeight(), pl.s }); }
            return v;
        }
        const auto plan = classicPlan();
        for (size_t gi = 0; gi < groups.size(); ++gi)
            if (shown (groups[gi]) && ! groups[gi].rail && ! plan.box[gi].isEmpty())
                v.push_back ({ placeKey ((int) gi), groups[gi].title.isNotEmpty() ? groups[gi].title : groups[gi].name, (float) plan.box[gi].getX(), (float) plan.box[gi].getY(), (float) plan.box[gi].getWidth(), (float) plan.box[gi].getHeight(), plan.s[gi] });
        return v;
    }
    juce::String pagePrefix() const { return juce::String (curEngine) + "/" + juce::String (pageNow()) + "/"; }
    bool hasPagePlaces() const { for (const auto& kv : placeMap()) if (kv.first.startsWith (pagePrefix())) return true; return false; }
    // the first edit of a page fixes every section where it stands now, so the others do not flow into the gap
    void editFreeze()
    {
        auto m = placeMap();
        for (const auto& it : editItems()) if (m.find (it.key) == m.end()) m[it.key] = { it.x, it.y, it.s };
        storePlaces (m);
    }
    void editChanged() { if (onLayout) onLayout(); else relayout(); overlay.repaint(); }
    int editHit (juce::Point<float> p, int& mode) const
    {
        const auto items = editItems();
        auto rectOfItem = [this] (const EdItem& it) { return juce::Rectangle<float> (edOx + it.x * edZ, edOy + it.y * edZ, it.w * it.s * edZ, it.h * it.s * edZ); };
        for (int i = (int) items.size() - 1; i >= 0; --i)   // the corner squares first (a section lying over another one can still be scaled)
        {
            const auto r = rectOfItem (items[(size_t) i]);
            if (p.x > r.getRight() - 18.0f && p.x < r.getRight() + 4.0f && p.y > r.getBottom() - 18.0f && p.y < r.getBottom() + 4.0f) { mode = 2; return i; }
        }
        for (int i = (int) items.size() - 1; i >= 0; --i)
            if (rectOfItem (items[(size_t) i]).expanded (4.0f).contains (p)) { mode = 1; return i; }
        mode = 0; return -1;
    }
    void editDown (juce::Point<float> p)
    {
        int m = 0; const int i = editHit (p, m);
        edIdx = i; edMode = m;
        if (i < 0) return;
        if (vaPage()) { const auto e = vaExtent(); edHoldVW = e.x; edHoldVH = e.y; } else { const auto pl = classicPlan(); edHoldW = pl.w; edHoldH = pl.h; }
        editFreeze();
        edStart = editItems()[(size_t) i]; edDown = p; edDragging = true;
        overlay.repaint();
    }
    void editDrag (juce::Point<float> p)
    {
        if (edIdx < 0 || edMode == 0) return;
        auto snap = [] (float v, float g) { return std::round (v / g) * g; };
        Place pl { edStart.x, edStart.y, edStart.s };
        if (edMode == 1) { pl.x = juce::jmax (0.0f, snap (edStart.x + (p.x - edDown.x) / edZ, 8.0f)); pl.y = juce::jmax (0.0f, snap (edStart.y + (p.y - edDown.y) / edZ, 8.0f)); }
        else
        {
            const float rx = (p.x - edOx) / edZ - edStart.x, ry = (p.y - edOy) / edZ - edStart.y;
            pl.s = juce::jlimit (0.5f, 2.0f, snap (0.5f * (rx / juce::jmax (1.0f, edStart.w) + ry / juce::jmax (1.0f, edStart.h)), 0.05f));
        }
        auto m = placeMap(); m[edStart.key] = pl; storePlaces (m);
        editChanged();
    }
    void editUp()
    {
        const bool was = edDragging;
        edDragging = false; edIdx = -1; edMode = 0;
        if (was) { if (edSave) Config::get().save(); editChanged(); }
    }
    void resetLayout()
    {
        auto m = placeMap();
        for (auto it = m.begin(); it != m.end();) { if (it->first.startsWith (pagePrefix())) it = m.erase (it); else ++it; }
        storePlaces (m);
        if (edSave) Config::get().save();
        editChanged();
    }
    void setEditing (bool on)
    {
        editing = on; layoutBtn.setToggleState (on, juce::dontSendNotification);
        overlay.setVisible (on); if (on) overlay.toFront (false);
        overlay.repaint();
    }
    void paintEditor (juce::Graphics& g) const
    {
        const auto th = synfx::skinTheme();
        const float x0 = (float) kRailW, y0 = edOy, w = (float) overlay.getWidth(), h = (float) overlay.getHeight();
        const float step = 16.0f * edZ;
        if (step > 5.0f)
        {
            g.setColour (th.accent2.withAlpha (0.13f));
            for (float x = edOx; x < w; x += step) g.fillRect (x, y0, 1.0f, h - y0);
            for (float y = y0; y < h; y += step) g.fillRect (x0, y, w - x0, 1.0f);
        }
        const auto items = editItems();
        for (int i = 0; i < (int) items.size(); ++i)
        {
            const auto& it = items[(size_t) i];
            const juce::Rectangle<float> r (edOx + it.x * edZ, edOy + it.y * edZ, it.w * it.s * edZ, it.h * it.s * edZ);
            const bool act = i == edIdx;
            g.setColour (th.accent.withAlpha (act ? 0.22f : 0.07f)); g.fillRoundedRectangle (r, 6.0f);
            g.setColour (th.accent.withAlpha (act ? 1.0f : 0.8f)); g.drawRoundedRectangle (r.reduced (1.0f), 6.0f, act ? 2.5f : 1.5f);
            g.fillRect (r.getRight() - 13.0f, r.getBottom() - 13.0f, 12.0f, 12.0f);   // the corner square: drag it to scale
        }
        g.setColour (th.accent); g.setFont (uiFont (12.0f, true));
        const int bw = overlay.getWidth() - 164 - 112 - 890 - 8;
        if (bw > 120) g.drawText ("LAYOUT: drag a section to move it, drag the square in its corner to scale it. Click LAYOUT again when you are done.", 890, kTabsH + 7, bw, 24, juce::Justification::centredLeft);
    }
    void layoutEditorButtons (int)
    {
        const int y = railBox.getY() + railToolY();
        layoutBtn.setBounds (8, y, kRailW - 16, kRailBtnH); layoutResetBtn.setBounds (8, y + kRailStep, kRailW - 16, kRailBtnH);
        layoutBtn.setVisible (true); layoutResetBtn.setVisible (true);
        layoutBtn.setToggleState (editing, juce::dontSendNotification);
        layoutResetBtn.setEnabled (hasPagePlaces());
        overlay.setBounds (getLocalBounds());
        overlay.setVisible (editing);
        if (editing) overlay.toFront (false);
    }
    void initLayoutEditor()
    {
        for (auto* b : { &layoutBtn, &layoutResetBtn })
        {
            b->getProperties().set ("tab", true); b->getProperties().set ("railColour", (int) 0xff8d97a8);
            b->setClickingTogglesState (false); b->setWantsKeyboardFocus (false); addChildComponent (*b);
        }
        layoutBtn.setButtonText ("LAYOUT"); layoutResetBtn.setButtonText ("RESET");
        layoutBtn.setTooltip ("Arrange this page: move the sections (OSC 1, FILTER, AMP, ...) and scale them on a grid. Click again when you are done. It is kept for this engine and page.");
        layoutResetBtn.setTooltip ("Put the sections of this engine and page back in their standard places");
        layoutBtn.onClick = [this] { setEditing (! editing); };
        layoutResetBtn.onClick = [this] { resetLayout(); };
        overlay.paintFn = [this] (juce::Graphics& g) { paintEditor (g); };
        overlay.hitFn = [this] (int x, int y) { return x >= kRailW && (float) y >= edOy; };
        overlay.downFn = [this] (juce::Point<float> p) { editDown (p); };
        overlay.dragFn = [this] (juce::Point<float> p) { editDrag (p); };
        overlay.upFn = [this] { editUp(); };
        overlay.moveFn = [this] (juce::Point<float> p)
        {
            int m = 0; editHit (p, m);
            overlay.setMouseCursor (m == 2 ? juce::MouseCursor::BottomRightCornerResizeCursor : m == 1 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
        };
        addChildComponent (overlay);
    }

    // The preset bar of the engines but the analog one: BANK (the banks of the engine and USER), VOICE (its presets), < >, INIT, SAVE..., DELETE... (the same places as on the analog page)
    void layoutPresetRow (int width)
    {
        const bool on = presetRowOn();
        for (auto* c : std::initializer_list<juce::Component*> { &pBank, &pVoice, &pInit, &pPrev, &pNext, &pSave, &pDel }) c->setVisible (on);
        if (! on) return;
        const int right = width, hy = kTabsH + 7, dx = presetDx();
        pBank.setBounds (60 + dx, hy, 150, 24); pVoice.setBounds (276 + dx, hy, 210, 24);
        pInit.setBounds (498 + dx, hy, 104, 24); pPrev.setBounds (610 + dx, hy, 28, 24); pNext.setBounds (642 + dx, hy, 28, 24);
        const int sx = 682 + dx;
        const bool room = sx + 92 + 8 + 92 < right - 8;   // (a narrow page has no room for them: the buttons wait for a wider one)
        pSave.setBounds (sx, hy, 92, 24); pDel.setBounds (sx + 100, hy, 92, 24);
        pSave.setVisible (room); pDel.setVisible (room);
    }

public:
    // test hook: the classic page as a user sees it (the design size, the scale it has now, where the boxes are)
    int testClassicRows (int* designW = nullptr, int* designH = nullptr, float* scaleOut = nullptr, int* outside = nullptr)
    {
        const auto plan = classicPlan();
        if (designW != nullptr) *designW = plan.w;
        if (designH != nullptr) *designH = plan.h;
        if (scaleOut != nullptr) *scaleOut = zoom;
        if (outside != nullptr)
        {
            *outside = 0;
            const auto me = getLocalBounds();
            for (size_t gi = 0; gi < groups.size(); ++gi)
                if (shown (groups[gi]) && ! me.expanded (1).contains (groups[gi].box)) ++*outside;
            for (auto& c : ctls)
            {
                if (c->sl && c->sl->isVisible() && ! me.expanded (1).contains (c->sl->getBounds())) ++*outside;
                if (c->cb && c->cb->isVisible() && ! me.expanded (1).contains (c->cb->getBounds())) ++*outside;
            }
            for (auto& g : groups)
                if (g.widget != nullptr && g.widget->isVisible() && ! me.expanded (1).contains (g.widget->getBoundsInParent())) ++*outside;
        }
        std::vector<int> ys;
        for (size_t gi = 0; gi < plan.box.size(); ++gi)
            if (shown (groups[gi]) && std::find (ys.begin(), ys.end(), plan.box[gi].getY()) == ys.end()) ys.push_back (plan.box[gi].getY());
        return (int) ys.size();
    }
    int testShownGroups() const { int n = 0; for (auto& g : groups) if (shown (g)) ++n; return n; }
    bool testGroupShown (const juce::String& name) const { for (auto& g : groups) if (g.name == name) return shown (g); return false; }
    // test hooks (0.3.127): where a group stands in the plan (design units; empty when it is not shown)
    juce::Rectangle<int> testGroupDesign (const juce::String& name) const { const auto p = classicPlan(); for (size_t i = 0; i < groups.size(); ++i) if (groups[i].name == name && shown (groups[i])) return p.box[i]; return {}; }
    // test hooks (0.3.125): the SOUND / MOD pages. Which page is shown; a click on a page button; whether the page buttons stand between the engine tabs and Undo;
    // a matrix row set through its boxes (like a user); a click on point i of the curve of free LFO k (0..2 = LFO 3..5); how many visible controls / pictures overlap another one on the page
    int testPage() const { return curPage; }
    juce::Component* filmCtl (const juce::String& key)   // dev (TechnoFilm.inc): the control of a setting, when it is on the page
    {
        for (auto& c : ctls) if (c->vkey == key) for (juce::Component* w : std::initializer_list<juce::Component*> { c->sl.get(), c->sel.get(), c->cb.get(), c->bt.get() }) if (w != nullptr && w->isVisible() && ! w->getBounds().isEmpty()) return w;
        return nullptr;
    }
    juce::StringArray filmKeys() { juce::StringArray k; for (auto& c : ctls) if (c->vkey.isNotEmpty() && filmCtl (c->vkey) != nullptr) k.add (c->vkey); return k; }
    void testPickPage (int i) { auto& b = pageBtn[juce::jlimit (0, kPages - 1, i)]; if (b.onClick) b.onClick(); }
    // (0.3.126) the page buttons stand in the left rail: PLAY, SOUND, MOD, FX one under the other (no MOD with the analog engine), clear of each other, of the tab strip and of the page,
    // inside the window, wide enough to read, and exactly the button of the page that is shown is lit
    bool testPageButtonsClear() const
    {
        static const int order[4] = { 3, 0, 1, 2 };
        const int n = railButtons();
        if (noModPage() == pageBtn[1].isVisible()) return false;
        int lit = 0; const juce::TextButton* prev = nullptr;
        for (int k = 0; k < 4; ++k)
        {
            const auto& b = pageBtn[order[k]];
            if (order[k] == 1 && noModPage()) continue;
            if (! b.isVisible() || b.getWidth() < 40 || b.getHeight() < 14 || b.getX() < 0 || b.getRight() > getWidth() || b.getY() < 0 || b.getBottom() > getHeight() + 2) return false;
            if (prev != nullptr && ! (prev->getBottom() <= b.getY() && prev->getX() == b.getX() && prev->getWidth() == b.getWidth())) return false;
            if (b.getToggleState()) ++lit;
            prev = &b;
        }
        (void) n;
        return lit == 1 && pageBtn[pageNow()].getToggleState();
    }
    // the rail: where its buttons and (not with the analog engine) its four macro dials are, and whether anything of the page stands on it
    juce::Rectangle<int> testRailRect() const
    {
        juce::Rectangle<int> r;
        for (int k = 0; k < kPages; ++k) if (pageBtn[k].isVisible()) r = r.isEmpty() ? pageBtn[k].getBounds() : r.getUnion (pageBtn[k].getBounds());
        for (auto& c : ctls) if (c->group >= 0 && groups[(size_t) c->group].rail && c->sl && c->sl->isVisible()) r = r.getUnion (c->sl->getBounds());
        return r;
    }
    int testRailMacros() const { int n = 0; for (auto& c : ctls) if (c->group >= 0 && groups[(size_t) c->group].rail && c->sl && c->sl->isVisible()) ++n; return n; }
    // content of the page (everything that is not on the rail) must not touch the rail
    int testRailIntrusions() const
    {
        int n = 0;
        const auto rail = testRailRect().expanded (1);
        for (auto& c : ctls)
        {
            if (c->group >= 0 && groups[(size_t) c->group].rail) continue;
            juce::Component* comp = c->sl ? (juce::Component*) c->sl.get() : c->cb ? (juce::Component*) c->cb.get() : c->sel ? (juce::Component*) c->sel.get() : (juce::Component*) c->bt.get();
            if (comp != nullptr && comp->isVisible() && comp->getBounds().intersects (rail)) ++n;
        }
        return n;
    }
    // (0.3.133) the black bar at the left of every engine and page: where it is, whether it holds the page buttons and the macro dials, how many different colours the page buttons have
    // (four wanted: the colours of the theme), whether the lit button is filled with its own colour, and the colour style of a group
    juce::Rectangle<int> testRailBar() const { return railBox; }
    // test hooks (0.3.135): the layout editor (the tests never write the user's settings file)
    void testEditNoSave() { edSave = false; }
    juce::Rectangle<int> testPixelsOf (const juce::String& label) const
    {
        for (const auto& it : editItems()) if (it.label == label) return juce::Rectangle<float> (edOx + it.x * edZ, edOy + it.y * edZ, it.w * it.s * edZ, it.h * it.s * edZ).toNearestInt();
        return {};
    }
    juce::Rectangle<float> testDesignOf (const juce::String& label) const { for (const auto& it : editItems()) if (it.label == label) return { it.x, it.y, it.w * it.s, it.h * it.s }; return {}; }
    juce::Point<int> testPageButtonSize() const { return { pageBtn[3].getWidth(), pageBtn[3].getHeight() }; }
    float testScaleOf (const juce::String& label) const { for (const auto& it : editItems()) if (it.label == label) return it.s; return 0.0f; }
    bool testEditMove (const juce::String& label, float dx, float dy)   // a drag in the middle of the section, dx / dy in design units
    {
        setEditing (true);
        for (const auto& it : editItems())
            if (it.label == label)
            {
                const juce::Point<float> p (edOx + (it.x + it.w * it.s * 0.5f) * edZ, edOy + (it.y + it.h * it.s * 0.5f) * edZ);
                editDown (p); editDrag (p + juce::Point<float> (dx * edZ, dy * edZ)); editUp();
                return true;
            }
        return false;
    }
    bool testEditScale (const juce::String& label, float s)   // a drag on the corner square until the section has the scale s
    {
        setEditing (true);
        for (const auto& it : editItems())
            if (it.label == label)
            {
                const juce::Point<float> from (edOx + (it.x + it.w * it.s) * edZ - 6.0f, edOy + (it.y + it.h * it.s) * edZ - 6.0f);
                editDown (from); editDrag ({ edOx + (it.x + it.w * s) * edZ, edOy + (it.y + it.h * s) * edZ }); editUp();
                return true;
            }
        return false;
    }
    void testEditReset() { resetLayout(); setEditing (false); }
    bool testEditing() const { return editing && overlay.isVisible(); }
    bool testEditButtons() const { return layoutBtn.isVisible() && layoutResetBtn.isVisible() && railBox.contains (layoutBtn.getBounds()) && railBox.contains (layoutResetBtn.getBounds()); }
    bool testRailBarHolds() const
    {
        if (railBox.isEmpty()) return false;
        for (int k = 0; k < kPages; ++k) if (pageBtn[k].isVisible() && ! railBox.contains (pageBtn[k].getBounds())) return false;
        for (auto& c : ctls) if (c->group >= 0 && groups[(size_t) c->group].rail && c->sl && c->sl->isVisible() && ! railBox.contains (c->sl->getBounds())) return false;
        return true;
    }
    int testPageColours() const
    {
        const auto th = synfx::skinTheme();
        std::vector<juce::uint32> seen;
        for (int k = 0; k < kPages; ++k)
        {
            if (! pageBtn[k].getProperties().contains ("railColour") || (juce::uint32) (int) pageBtn[k].getProperties()["railColour"] != pageColour (k, th).getARGB()) return -1;
            const auto v = (juce::uint32) (int) pageBtn[k].getProperties()["railColour"];
            if (std::find (seen.begin(), seen.end(), v) == seen.end()) seen.push_back (v);
        }
        return (int) seen.size();
    }
    int testGroupStyle (const juce::String& name) const { for (auto& g : groups) if (g.name == name) return g.style; return -1; }
    // (0.3.126) the FX page: the type box of slot s chosen like a click; the number of dials that are shown in slot s; the name of dial k; its text; a dial moved like a user (0..1 over its range)
    void testFxType (int s, int type) { for (auto& c : ctls) if (c->fxSlot == s && c->cb) { c->cb->setSelectedItemIndex (type, juce::sendNotificationSync); return; } }
    FxPanel& testFxPanel (int s) { return *fxSlotPanel[s]; }
    int testFxDials (int s) const { std::set<int> have; for (const auto& c : fxSlotPanel[s]->controls()) have.insert (c.prm); return (int) have.size(); }
    int testFxShownControls() const { int n = 0; for (int s = 0; s < Instrument::kSynFx; ++s) { for (int k = 0; k < kMaxFxParams; ++k) n += fxCtl[s][k]->sl->isVisible() ? 1 : 0; n += (fxTypeCtl[s]->cb->isVisible() ? 1 : 0) + (fxBypassCtl[s]->cb->isVisible() ? 1 : 0); } return n; }
    // (0.3.126) the preset bar: how many presets of the engine are in the box (factory + user), a pick by id, INIT, SAVE (with a name), delete a user preset by name, the text of the boxes, whether the bar is in place
    int testPresetCount() const { return (int) presetIds (curEngine).size(); }
    void testPickPreset (int k) { const auto ids = presetIds (curEngine); if (k >= 0 && k < (int) ids.size()) applyPresetId (ids[(size_t) k]); }
    void testInitPreset() { initPreset(); }
    void testStepPreset (int d) { stepPreset (d); }
    void testSavePreset (const juce::String& name) { saveUserPreset (name); }
    void testDeletePreset (const juce::String& name) { deleteUserPreset (name); }
    void testPickStack (int factory, int user = -1) { applyPresetId (user >= 0 ? kUserId + user : kFactoryId + factory); }
    juce::String testPresetText() const { return pVoice.getText(); }
    juce::String testBankText() const { return pBank.getText(); }
    bool testPresetRowVisible() const { return pBank.isVisible() && pVoice.isVisible() && pInit.isVisible() && pPrev.isVisible() && pNext.isVisible() && pBank.getRight() <= pVoice.getX() && pVoice.getRight() <= pInit.getX() && pInit.getRight() <= pPrev.getX() && pPrev.getRight() <= pNext.getX() && pNext.getRight() <= getWidth() - 8 && pBank.getY() >= 0 && pBank.getBottom() <= top; }
    // a box of the group of that name (the which-th box of it) chosen like a click: the play mode, the glide mode, the bypass of an effect slot
    void testSetCombo (const juce::String& group, int which, int item)
    {
        int seen = 0;
        for (auto& c : ctls)
            if (c->cb && c->group >= 0 && groups[(size_t) c->group].name == group && seen++ == which) { c->cb->setSelectedItemIndex (item, juce::sendNotificationSync); return; }
    }
    int testPresetRowButtonsVisible() const { return (int) pSave.isVisible() + (int) pDel.isVisible(); }
    void testMatrixRow (int r, int src, int dst, float amt, int via)
    {
        if (r < 0 || r >= modsys::kRows) return;
        matCtl[r][0]->cb->setSelectedItemIndex (src, juce::sendNotificationSync);
        matCtl[r][2]->cb->setSelectedItemIndex (dst, juce::sendNotificationSync);
        matCtl[r][3]->cb->setSelectedItemIndex (via, juce::sendNotificationSync);
        matCtl[r][1]->sl->setValue (amt, juce::sendNotificationSync);
    }
    bool testMatrixVisible() const { for (int r = 0; r < modsys::kRows; ++r) for (int p = 0; p < 4; ++p) if (matCtl[r][p] == nullptr || ! (matCtl[r][p]->sl ? matCtl[r][p]->sl->isVisible() : matCtl[r][p]->cb->isVisible())) return false; return true; }
    void testCurveClick (int k, int i, float v) { if (k >= 0 && k < modsys::kLfos && curves[k] != nullptr) curves[k]->simulate (i, v); }
    bool testCurveVisible (int k) const { return k >= 0 && k < modsys::kLfos && curves[k] != nullptr && curves[k]->isVisible() && curves[k]->getWidth() > 20 && curves[k]->getHeight() > 12; }
    int testShapeCombo (int k) const { return mlShapeCtl[k] != nullptr && mlShapeCtl[k]->cb != nullptr ? mlShapeCtl[k]->cb->getSelectedItemIndex() : -1; }
    // every visible control and picture of the page: how many pairs overlap (they must not)
    int testOverlaps() const
    {
        std::vector<juce::Rectangle<int>> r;
        for (auto& c : ctls)
        {
            juce::Component* comp = c->sl ? (juce::Component*) c->sl.get() : c->cb ? (juce::Component*) c->cb.get() : c->sel ? (juce::Component*) c->sel.get() : (juce::Component*) c->bt.get();
            if (comp != nullptr && comp->isVisible()) r.push_back (comp->getBounds());
        }
        for (auto& g : groups) if (g.widget != nullptr && g.widget->isVisible()) r.push_back (g.widget->getBoundsInParent());
        int n = 0;
        for (size_t a = 0; a < r.size(); ++a) for (size_t b = a + 1; b < r.size(); ++b) if (r[a].reduced (1).intersects (r[b].reduced (1))) ++n;
        return n;
    }
    // The dials of the page that is shown: how many are not in the common look (the dial, its name above, the value box under it as a real text box).
    int testDialsOutOfLook()
    {
        int bad = 0;
        for (auto& c : ctls)
        {
            if (! c->sl || ! c->sl->isVisible() || c->bar) continue;   // (the amount bars of the matrix are not dials)
            bool box = false;
            for (auto* ch : c->sl->getChildren())
                if (auto* lb = dynamic_cast<juce::Label*> (ch))
                    box = lb->isVisible() && lb->getY() >= c->sl->getHeight() / 2 && lb->getBottom() <= c->sl->getHeight() + 1 && lb->getWidth() > 12;
            if (&c->sl->getLookAndFeel() != &vaLook || ! box) ++bad;
        }
        return bad;
    }
    // Types a value into the value box of every visible dial (like a click on the number and typing) and counts the ones that did not reach the instrument.
    int testTypeValues (int& count)
    {
        int bad = 0; count = 0;
        if (selected < 0 || selected >= (int) song.instruments.size()) return 0;
        for (auto& c : ctls)
        {
            if (! c->sl || ! c->sl->isVisible() || ! c->sl->isEnabled() || c.get() == vaEngineCtl) continue;
            juce::Label* lb = nullptr;
            for (auto* ch : c->sl->getChildren()) if (auto* l = dynamic_cast<juce::Label*> (ch)) lb = l;
            if (lb == nullptr) { ++bad; continue; }
            ++count;
            lb->setText (c->sl->getTextFromValue (c->sl->proportionOfLengthToValue (0.37)), juce::sendNotificationSync);
            const float v = (float) c->sl->getValue(), now = readCtl (*c, song.instruments[(size_t) selected], layerSel);
            if (std::abs (now - v) > 1.0e-3f * (1.0f + std::abs (v))) ++bad;
        }
        return bad;
    }
    // test hook: the boxes of the shown groups in design units, relative to the first one (they must be the same at every window size)
    std::vector<juce::Rectangle<float>> testClassicBoxes() const
    {
        std::vector<juce::Rectangle<float>> out;
        juce::Point<int> o;
        bool first = true;
        for (auto& g : groups)
        {
            if (! shown (g) || g.rail) continue;   // (the rail is in real pixels, not part of the scaled page)
            if (first) { o = g.box.getPosition(); first = false; }
            out.push_back (juce::Rectangle<float> ((float) (g.box.getX() - o.x) / zoom, (float) (g.box.getY() - o.y) / zoom, (float) g.box.getWidth() / zoom, (float) g.box.getHeight() / zoom));
        }
        return out;
    }
private:

    Song& song;
    int selected = 0, layoutH = 100, curEngine = 0, curPage = 0;   // curPage: 0 = SOUND, 1 = MOD (modulation, 0.3.125)
    juce::Component* presetBtn = nullptr;
    static constexpr int kPages = 4;   // SOUND, MOD, FX, PLAY
    juce::TextButton undoBtn, redoBtn, pageBtn[kPages];
    int layerSel = 0;                 // a layered synth: the slot of the layer the dials show
    int popTile = 0;                  // a pop-out: the screen whose settings these are (0: the page)
    SynthPanel* master = nullptr;     // a pop-out: the page it belongs to (it keeps the undo history)
    bool headerOnly = false;          // (0.3.201) the page of the cards: this panel shows only the preset bar; the settings stand in the cards
    float popTarget = 0.0f;           // (0.3.201) a card: the scale the settings are flowed for (the groups wrap to the width of the card); 0 = a pop-out window
    char mixKey[Instrument::kLayers][4] {};   // (stand for "the level / balance / tuning / send of layer k" in the undo history)
    // Undo of the synth controls: the value of every knob and box of one instrument before a change.
    std::vector<State> undoStack, redoStack;
    State lastState;              // the controls as they were after the last change (= before the next one)
    const void* lastCtl = nullptr;   // one drag of one knob is one undo step
    juce::uint32 lastChange = 0;
    std::vector<Group> groups;
    std::vector<std::unique_ptr<Ctl>> ctls;
};

//==============================================================================
// A screen of the synth page opened larger (0.3.192): a window inside the page (so the note keys keep playing) with the picture at a bigger size and under it every
// setting that belongs to it, the advanced ones too. tile: 1 source, 2 filter, 3 amp envelope, 4 motion, 5 output.
class ScreenPopout : public juce::Component
{
public:
    static constexpr int kTitleH = 40;
    std::function<void()> onClose;
    ScreenPopout (Song& s, Engine& e, SynthPanel& master_, int tile_) : song (s), master (master_), tile (tile_), view (s), panel (s)
    {
        setWantsKeyboardFocus (false);
        view.engine = &e; view.instrument = master.instrumentIndex(); view.layer = master.layerIndex(); view.solo = tile;
        addAndMakeVisible (view);
        port.setViewedComponent (&panel, false);
        port.setScrollBarsShown (true, false);
        port.setScrollBarThickness (10);
        port.setLookAndFeel (&look);
        addAndMakeVisible (port);
        closeBtn.setButtonText ("x"); closeBtn.setTooltip ("Close (Esc)"); closeBtn.setWantsKeyboardFocus (false);
        closeBtn.setLookAndFeel (&look);
        closeBtn.onClick = [this] { if (onClose) onClose(); };
        addAndMakeVisible (closeBtn);
        panel.setPopup (tile, &master);
    }
    ~ScreenPopout() override { port.setLookAndFeel (nullptr); closeBtn.setLookAndFeel (nullptr); }

    bool matches (int instrument, int layer) const { return view.instrument == instrument && view.layer == layer; }
    // the instrument changed under the window (undo, a preset, a drag in the picture): show it
    void sync()
    {
        panel.externalRefresh();
        if (panel.modelShown() != shownModel || panel.requiredHeight (juce::jmax (1, panel.getWidth())) != panel.getHeight()) resized(); else panel.relayout();
        view.repaint(); repaint();
    }
    static const char* hueName (int tile, int model)
    {
        if (tile == 1) return model == 1 ? "WAVETABLE" : model == 2 ? "GRAINS" : model == 3 ? "HARMONICS" : "OSCILLATORS";
        return tile == 2 ? "FILTER" : tile == 3 ? "AMP ENVELOPE" : tile == 4 ? "MOTION" : "OUTPUT";
    }
    juce::String titleText() const
    {
        const int i = master.instrumentIndex();
        if (i < 0 || i >= (int) song.instruments.size()) return {};
        const auto& in = song.instruments[(size_t) i];
        juce::String t = layers::isStack (in) ? "Layer " + juce::String (layers::ordinal (in, master.layerIndex())) + "  -  " : juce::String();
        t << layers::modelName (layers::sound (in, master.layerIndex()).engine);
        return t;
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.62f));
        const auto c = card.toFloat();
        juce::DropShadow (juce::Colours::black.withAlpha (0.7f), 30, { 0, 10 }).drawForRectangle (g, card);
        g.setColour (synfx::page()); g.fillRoundedRectangle (c, 12.0f);
        const int i = master.instrumentIndex();
        const bool stack = i >= 0 && i < (int) song.instruments.size() && layers::isStack (song.instruments[(size_t) i]);
        const auto edge = stack ? layers::colourOn (master.layerIndex(), synfx::light()) : synfx::accent (synfx::kSource).b;
        g.setColour (edge.withAlpha (0.8f)); g.drawRoundedRectangle (c.reduced (0.75f), 12.0f, 1.5f);
        const juce::String name (hueName (tile, panel.modelShown()));
        auto t = card.withHeight (kTitleH).reduced (16, 0);
        const int w = juce::roundToInt (juce::GlyphArrangement::getStringWidth (uiFont (15.0f, true), name)) + 14;
        synfx::title (g, name, t.removeFromLeft (w).toFloat(), tile == 2 ? synfx::kFilter : tile == 3 ? synfx::kAmp : tile == 4 ? synfx::kMotion : tile == 5 ? synfx::kTone : synfx::kSource, 15.0f);
        g.setColour (synfx::muted()); g.setFont (uiFont (12.5f));
        g.drawText (titleText(), t, juce::Justification::centredLeft, true);
    }
    void resized() override
    {
        const int W = getWidth(), H = getHeight();
        if (W < 40 || H < 40) return;
        shownModel = panel.modelShown();
        const int w = juce::jlimit (juce::jmin (W - 12, 560), 1700, juce::roundToInt ((float) W * 0.9f));
        const int maxH = juce::jmax (200, juce::roundToInt ((float) H * 0.96f));
        const int picH = juce::jlimit (110, 340, juce::roundToInt ((float) maxH * 0.3f));
        const int avail = juce::jmax (80, maxH - kTitleH - picH - 18);
        const int inner = w - 16;
        panel.setMaxHeight (avail);
        int ph = panel.requiredHeight (inner);
        const bool scroll = ph > avail + 2;
        if (scroll) ph = panel.requiredHeight (inner - 10);
        const int portH = juce::jmin (ph, avail);
        card = juce::Rectangle<int> (w, kTitleH + picH + portH + 14).withCentre ({ W / 2, H / 2 });
        auto r = card.reduced (8, 0);
        closeBtn.setBounds (card.getRight() - 38, card.getY() + 8, 28, 24);
        r.removeFromTop (kTitleH);
        view.setBounds (r.removeFromTop (picH));
        r.removeFromTop (6);
        port.setBounds (r.removeFromTop (portH));
        panel.setSize (inner - (scroll ? 10 : 0), ph);
        panel.relayout();
    }
    void mouseDown (const juce::MouseEvent& e) override { if (! card.contains (e.getPosition()) && onClose) onClose(); }   // (a click beside the window closes it)

    juce::Rectangle<int> testCard() const { return card; }
    int screen() const { return tile; }
    WaveDisplay& picture() { return view; }
    SynthPanel& settings() { return panel; }
    juce::Viewport& testPort() { return port; }

private:
    Song& song;
    SynthPanel& master;
    const int tile;
    int shownModel = -1;
    juce::Rectangle<int> card;
    synfx::SynLook look;
    WaveDisplay view;
    SynthPanel panel;
    juce::Viewport port;
    juce::TextButton closeBtn;
};

//==============================================================================
// a tab of a stage (0.3.209, Lumen): plain capitals, the chosen one in the ink colour with a 3 px accent line under it
class TextTab : public juce::TextButton
{
public:
    static float textW (const juce::String& s) { return juce::GlyphArrangement::getStringWidth (uiFont (14.0f, true), s.toUpperCase()); }
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const bool on = getToggleState();
        const int sk = synfx::skinKind();
        const auto acc = synfx::accent (0).b;
        if (sk == 4)   // 0.3.242 Console 5: segments of one bar; the chosen one lit in the accent
        {
            const int seg = (int) getProperties().getWithDefault ("seg", 0);
            const auto r = getLocalBounds().toFloat().reduced (0.0f, 0.5f);
            juce::Path p; p.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), 5.0f, 5.0f, seg & 1, seg >= 2, seg & 1, seg >= 2);
            if (on) g.setGradientFill (juce::ColourGradient (acc.brighter (0.15f), 0.0f, r.getY(), acc.darker (0.15f), 0.0f, r.getBottom(), false));
            else g.setGradientFill (juce::ColourGradient (synfx::plate(), 0.0f, r.getY(), synfx::body().darker (over ? 0.02f : 0.06f), 0.0f, r.getBottom(), false));
            g.fillPath (p);
            g.setColour (on ? acc.darker (0.3f) : synfx::edge()); g.strokePath (p, juce::PathStrokeType (1.0f));
            g.setFont (uiFont (14.0f, true).withExtraKerningFactor (0.05f));
            g.setColour (on ? juce::Colours::white : synfx::ink());
            g.drawText (getButtonText().toUpperCase(), getLocalBounds(), juce::Justification::centred, false);
            return;
        }
        if (sk == 5)   // Orbit Desk: soft pills
        {
            const auto r = getLocalBounds().toFloat().reduced (0.5f);
            g.setColour (on ? acc.withAlpha (0.14f) : synfx::body().withAlpha (over ? 0.9f : 0.6f)); g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
            g.setColour (on ? acc.withAlpha (0.8f) : synfx::pal().soft); g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.2f);
            g.setFont (uiFont (14.0f, true).withExtraKerningFactor (0.06f));
            g.setColour (on ? acc.darker (0.2f) : synfx::ink());
            g.drawText (getButtonText().toUpperCase(), getLocalBounds(), juce::Justification::centred, false);
            return;
        }
        g.setFont (uiFont (14.0f, true));
        g.setColour (on || over ? synfx::ink() : synfx::muted());
        g.drawText (getButtonText().toUpperCase(), getLocalBounds().reduced (4, 0), juce::Justification::centred, false);
        if (on) { g.setColour (synfx::accent (0).b); g.fillRoundedRectangle (4.0f, (float) getHeight() - 3.0f, (float) getWidth() - 8.0f, 3.0f, 1.5f); }
    }
};

//==============================================================================
// The editor of one stage (0.3.201, Lumen since 0.3.209): the tabs of the stage on top, under them the picture of the stage at the left and the title and the settings at the right.
class StageCard : public juce::Component
{
public:
    static constexpr int kTabsH = 38, kRowH = 36;
    int titleH() const { return 0; }
    TextTab tabBtn[6];
    StageCard (Song& s, Engine& e, SynthPanel& master_, int tile_) : song (s), master (master_), tile (tile_), view (s), panel (s)
    {
        setWantsKeyboardFocus (false);
        view.engine = &e; view.instrument = master.instrumentIndex(); view.layer = master.layerIndex(); view.solo = tile;
        addChildComponent (view); view.setVisible (! noPic());   // (6: the effects, no picture)
        addAndMakeVisible (panel);
        panel.setPopup (tile, &master);
        for (int i = 0; i < 6; ++i)
        {
            tabBtn[i].setWantsKeyboardFocus (false); tabBtn[i].setClickingTogglesState (false);
            tabBtn[i].onClick = [this, i] { panel.srcTab = i; if (onTab) onTab(); };
            addChildComponent (tabBtn[i]);
        }
    }
    std::function<void()> onTab;   // the source card: another oscillator was chosen (the owner lays the page out again)
    bool noPic() const { return tile == 6 || tile == 7; }   // (the effects and the matrix have no picture)
    static int skin() { return synfx::skinKind(); }
    bool cons() const { return skin() == 4 && tile >= 1 && tile <= 5; }   // 0.3.242: the Console 5 look: a page heading row, the picture in a module
    bool cardsLook() const { return skin() >= 4 && tile >= 1 && tile <= 5; }
    int tabsNow() const { return tile >= 1 && tile <= 5 && (panel.srcTabs().size() > 1 || cons()) ? (cons() ? 56 : kTabsH) : 0; }
    int titleRow() const { return cardsLook() ? 0 : kRowH; }   // (the looks with cards: every card has its own heading, so no title row over the settings)
    int orbGap() const { return orbD + 104; }                 // (the room between the two columns: the circle, its rings and some air)
    int availHeight = 0;   // the height of the page: the settings choose their columns and scale to fit it
    int sideW = 0;   // > 0 = the picture stands at the left of the settings, as tall as they (the editor of the flow page); 0 = the picture on top
    bool sideNow() const { return sideW > 0 && ! noPic(); }
    int orbD = 0;   // 0.3.242 (Orbit Desk): > 0 = the picture stands in the middle on a round screen this many pixels across, the settings in two columns around it
    bool orbNow() const { return orbD > 0 && ! noPic(); }
    bool lens = false;   // 0.3.257 (the Granular page): no round screen; the wave with its magnifier stands under the settings at the right
    bool lensNow() const { return lens && tile == 1 && panel.rowsOn(); }
    juce::String orbTitle, orbSub;   // (Orbit Desk: the name of the stage and the line about it, written on the round screen; set by the page)
    int panelW() const { return sideNow() ? juce::jmax (80, innerW - sideW - 8) : innerW; }
    void prepPanel (float target)
    {
        panel.cardMode = cardsLook() ? skin() : 0;
        panel.setMidGap (orbNow() ? orbGap() : 0);
        panel.setLens (lensNow());
        panel.setPopTarget (target);
        panel.setMaxRowsH ((sideNow() || orbNow() || lensNow()) && availHeight > 0 ? availHeight - tabsNow() - titleRow() - 8 : 0);
    }
    // the size of the card for this width, with a picture of at least picH pixels; the settings are flowed for the scale `target`. Returns the height.
    int measure (int width, int picH, float target)   // the height the card would get (nothing is placed)
    {
        prepPanel (target); panel.setFillHeight (0);
        const int iw = juce::jmax (80, width - 12), pw = sideNow() ? juce::jmax (80, iw - sideW - 8) : iw, ph = panel.requiredHeight (pw);
        if (orbNow()) return tabsNow() + juce::jmax (orbD + 90, titleRow() + ph) + 8;
        if (lensNow()) return tabsNow() + titleRow() + ph + 8;
        if (sideNow()) return tabsNow() + juce::jmax (picH, titleRow() + ph) + 8;
        return tabsNow() + (noPic() ? 0 : picH + 6) + titleRow() + ph + 8;
    }
    int fit (int width, int picH, float target)
    {
        innerW = juce::jmax (80, width - 12);
        prepPanel (target);
        shownModel = panel.modelShown();
        pic = noPic() ? 0 : picH;
        int h;
        panel.setFillHeight (0);
        panelH = panel.requiredHeight (panelW());
        if (orbNow()) { pic = juce::jmax (juce::jmax (orbD + 90, availHeight - tabsNow() - 8), titleRow() + panelH); h = tabsNow() + pic + 8; panel.setFillHeight (pic - titleRow()); panelH = panel.requiredHeight (panelW()); }
        else if (lensNow()) { pic = juce::jmax (availHeight - tabsNow() - 8, titleRow() + panelH); h = tabsNow() + pic + 8; panel.setFillHeight (pic - titleRow()); panelH = panel.requiredHeight (panelW()); }
        else if (sideNow()) { pic = juce::jmax (picH, titleRow() + panelH); h = tabsNow() + pic + 8; panel.setFillHeight (pic - titleRow()); panelH = panel.requiredHeight (panelW()); }
        else h = tabsNow() + (noPic() ? 0 : pic + 6) + titleRow() + panelH + 8;
        setSize (width, h);
        place();
        return h;
    }
    bool needsFit() const { return panel.modelShown() != shownModel || (innerW > 0 && const_cast<SynthPanel&> (panel).requiredHeight (panelW()) != panelH); }
    int controlsX() const { return sideNow() ? 6 + sideW + 8 : 6; }
    int controlsY() const { return tabsNow() + (sideNow() || orbNow() || lensNow() || noPic() ? 0 : pic + 6); }
    // ---- 0.3.242: the round screen of Orbit Desk and the picture module of Console 5
    juce::Rectangle<float> disc() const   // the round screen (Orbit Desk)
    {
        const float d = (float) orbD, cx = 6.0f + (float) innerW * 0.5f, cy = (float) tabsNow() + (float) pic * 0.5f - 6.0f;
        return { cx - d * 0.5f, cy - d * 0.5f, d, d };
    }
    juce::Rectangle<float> consModule() const { return { 6.0f, (float) tabsNow() + 2.0f, (float) sideW, (float) pic - 4.0f }; }   // (Console 5: the module the picture sits in)
    bool wtFrames() const { return tile == 1 && panel.modelShown() == 1 && panel.heroSl != nullptr; }   // (the wavetable: the frame buttons under the picture)
    juce::Rectangle<float> consScreen() const
    {
        auto m = consModule().reduced (8.0f);
        m.removeFromTop (34.0f);
        if (wtFrames()) m.removeFromBottom (44.0f);
        return m;
    }
    float heroNorm() const
    {
        if (panel.heroSl == nullptr) return 0.0f;
        return (float) juce::jlimit (0.0, 1.0, panel.heroSl->valueToProportionOfLength (panel.heroSl->getValue()));
    }
    int frameNow() const { return juce::roundToInt (heroNorm() * (float) (SynthTables::kFrames - 1)); }
    void stepFrame (int to)
    {
        auto* s = panel.heroSl;
        if (s == nullptr) return;
        const int f = juce::jlimit (0, SynthTables::kFrames - 1, to);
        s->setValue (s->proportionOfLengthToValue ((double) f / (double) (SynthTables::kFrames - 1)), juce::sendNotificationSync);
        repaint();
    }
    // the frame buttons: where they are (prev, next, and the frame dots of Orbit Desk)
    juce::Rectangle<float> framePrev, frameNext, frameText, frameDots;
    void placeFrameBar()
    {
        framePrev = frameNext = frameText = frameDots = {};
        if (! wtFrames()) return;
        if (orbNow())
        {
            const auto d = disc();
            const float cy = d.getBottom() - d.getHeight() * 0.15f, cx = d.getCentreX();
            framePrev = { cx - 86.0f, cy - 14.0f, 28.0f, 28.0f }; frameNext = { cx + 58.0f, cy - 14.0f, 28.0f, 28.0f };
            frameText = { cx - 56.0f, cy - 12.0f, 112.0f, 24.0f };
            frameDots = { cx - 60.0f, cy + 18.0f, 120.0f, 12.0f };
        }
        else if (cons() && sideNow())
        {
            const auto m = consModule().reduced (8.0f);
            const float y = m.getBottom() - 36.0f;
            framePrev = { m.getX() + 6.0f, y, 34.0f, 30.0f }; frameNext = { m.getRight() - 40.0f, y, 34.0f, 30.0f };
            frameText = { framePrev.getRight() + 6.0f, y, frameNext.getX() - framePrev.getRight() - 12.0f, 30.0f };
        }
    }
    // ---- 0.3.244 (Orbit Desk): the lit ring around the round screen is a knob: drag along it (or turn the wheel over it) to set the first dial of the stage
    bool ringDrag = false;
    float ringLast = 0.0f;
    bool onRing (juce::Point<float> p) const
    {
        if (! orbNow() || panel.heroSl == nullptr) return false;
        const auto d = disc();
        const float r = p.getDistanceFrom (d.getCentre()), R = d.getWidth() * 0.5f;
        return r >= R - 24.0f && r <= R + 26.0f;
    }
    float ringAt (juce::Point<float> p) const   // 0..1 clockwise from the top
    {
        const auto c = disc().getCentre();
        float a = std::atan2 (p.x - c.x, c.y - p.y);
        if (a < 0.0f) a += juce::MathConstants<float>::twoPi;
        return a / juce::MathConstants<float>::twoPi;
    }
    void ringSet (float v)
    {
        auto* s = panel.heroSl;
        if (s == nullptr) return;
        if (std::abs (v - ringLast) > 0.5f) v = ringLast > 0.5f ? 1.0f : 0.0f;   // (past the top: it stops at 0 or 100 %, it does not jump round)
        ringLast = v;
        s->setValue (s->proportionOfLengthToValue ((double) juce::jlimit (0.0f, 1.0f, v)), juce::sendNotificationSync);
        repaint();
    }
    void mouseMove (const juce::MouseEvent& e) override { setMouseCursor (onRing (e.position) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); }
    void mouseDrag (const juce::MouseEvent& e) override { if (ringDrag) ringSet (ringAt (e.position)); }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (! ringDrag) return;
        ringDrag = false;
        if (auto* s = panel.heroSl) if (s->onDragEnd) s->onDragEnd();
    }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (! onRing (e.position)) { juce::Component::mouseWheelMove (e, w); return; }
        ringLast = heroNorm();
        auto* s = panel.heroSl;
        if (s->onDragStart) s->onDragStart();
        ringSet (juce::jlimit (0.0f, 1.0f, ringLast + (w.deltaY + w.deltaX) * 0.05f));
        if (s->onDragEnd) s->onDragEnd();
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto p = e.position;
        if (onRing (p))
        {
            ringDrag = true;
            ringLast = ringAt (p);   // (a click goes straight to where it is)
            if (auto* s = panel.heroSl) if (s->onDragStart) s->onDragStart();
            ringSet (ringAt (p));
            return;
        }
        if (framePrev.contains (p)) { stepFrame (frameNow() - 1); return; }
        if (frameNext.contains (p)) { stepFrame (frameNow() + 1); return; }
        if (frameDots.expanded (0.0f, 4.0f).contains (p)) { const int k = juce::jlimit (0, 8, (int) ((p.x - frameDots.getX()) / (frameDots.getWidth() / 9.0f))); stepFrame (juce::roundToInt ((float) k * (float) (SynthTables::kFrames - 1) / 8.0f)); }
    }
    void place()
    {
        const int th = tabsNow();
        panel.seeThrough = (cardsLook() || orbNow()) && panel.rowsOn();
        if (orbNow())   // the picture on the round screen, in the box that fits inside the circle
        {
            const auto d = disc();
            const float w = d.getWidth() * 0.70f, D = d.getHeight();
            const float top = d.getY() + juce::jmax (D * 0.26f, D * 0.08f + 52.0f), bottom = d.getY() + D * 0.76f;   // (a small screen: the picture stays under the name and its line)
            view.setBounds (juce::Rectangle<float> (d.getCentreX() - w * 0.5f, top, w, juce::jmax (40.0f, bottom - top)).toNearestInt());
            view.roundMask = true;
            view.setVisible (true); view.toFront (false);
        }
        else if (cons() && sideNow())
        {
            view.roundMask = true;
            view.setBounds (consScreen().reduced (6.0f, 8.0f).toNearestInt());
            view.setVisible (true);
        }
        else { view.roundMask = false; view.setBounds (6, th, sideNow() ? sideW : innerW, pic); view.setVisible (! noPic()); }
        placeFrameBar();
        const auto tabs = panel.srcTabs();
        if (! tabs.empty()) panel.srcTab = juce::jlimit (0, (int) tabs.size() - 1, panel.srcTab);
        {   // 0.3.246: the card of the LFOs: the picture shows the LFO of the chosen tab alone
            int pick = -1;
            if (tile == 4 && ! tabs.empty())
            {
                const auto lab = tabs[(size_t) panel.srcTab].first;
                if (lab.startsWithIgnoreCase ("LFO ")) pick = juce::jlimit (0, 4, lab.getTrailingIntValue() - 1);
            }
            if (view.lfoPick != pick) { view.lfoPick = pick; view.repaint(); repaint(); }
            int vp = -1;   // 0.3.247: the source card of the vowel engine: the picture of the chosen tab
            if (tile == 1 && panel.modelShown() == 7 && ! tabs.empty())
            {
                const auto lab = tabs[(size_t) panel.srcTab].first;
                vp = lab == "VOICE" ? 1 : lab == "MOTION" ? 2 : 0;
            }
            if (view.vowelPick != vp) { view.vowelPick = vp; view.mouthHot = 0; view.repaint(); repaint(); }
            view.mouthDiscR = 0.0f;
            if (vp == 1 && orbNow())   // 0.3.254: the mouth fills the round screen under the name; the ring keeps its clicks
            {
                const auto d = disc();
                const float D = d.getHeight(), top = d.getY() + juce::jmax (D * 0.235f, D * 0.08f + 48.0f);
                view.setBounds (juce::Rectangle<float> (d.getCentreX() - D * 0.43f, top, D * 0.86f, d.getY() + D * 0.94f - top).toNearestInt());
                view.mouthDisc = d.getCentre() - view.getPosition().toFloat();
                view.mouthDiscR = D * 0.5f - 25.0f;
            }
        }
        const int nTabs = tabs.size() > 1 ? (int) tabs.size() : 0;
        int x = 6;
        if (cons())   // Console 5: segments at the right of the heading row
        {
            int tw = 0;
            for (int i = 0; i < nTabs && i < 6; ++i) tw += (int) TextTab::textW (tabs[(size_t) i].first) + 34;
            x = 6 + innerW - tw;
        }
        for (int i = 0; i < 6; ++i)
        {
            const bool on = th > 0 && i < nTabs;
            tabBtn[i].setVisible (on);
            if (! on) continue;
            tabBtn[i].setButtonText (tabs[(size_t) i].first);
            tabBtn[i].setToggleState (i == panel.srcTab, juce::dontSendNotification);
            tabBtn[i].getProperties().set ("seg", i == 0 ? (nTabs == 1 ? 3 : 1) : i == nTabs - 1 ? 2 : 0);   // (Console 5: which corners of the segment are round)
            if (cons()) { const int w = (int) TextTab::textW (tabs[(size_t) i].first) + 34; tabBtn[i].setBounds (x, (th - 32) / 2, w, 32); x += w; }
            else if (skin() == 5) { const int w = (int) TextTab::textW (tabs[(size_t) i].first) + 30; tabBtn[i].setBounds (x, (th - 30) / 2, w, 30); x += w + 8; }
            else { const int w = (int) TextTab::textW (tabs[(size_t) i].first) + 10; tabBtn[i].setBounds (x, 0, w, th); x += w + 22; }
        }
        panel.setBounds (controlsX(), controlsY() + titleRow(), panelW(), panelH);
        panel.relayout();
        view.lensCard = lensNow();
        if (lensNow())
        {
            view.roundMask = false;
            view.lens.z = panel.zoomNow();
            view.setBounds (panel.lensArea.translated (panel.getX(), panel.getY()));
            view.setVisible (true); view.toFront (false);
        }
    }
    void resized() override { if (innerW > 0) place(); }
    juce::String stageName() const
    {
        static const char* name[8] = { "", "", "Filter", "Envelopes", "LFOs", "Voice", "Effects", "Modulation" };
        const int m = panel.modelShown();
        return tile == 1 ? (m == 1 ? "Wavetable" : m == 2 ? "Granular" : m == 3 ? "Additive" : m == 7 ? "Vowel" : "Oscillators") : juce::String (name[juce::jlimit (0, 7, tile)]);
    }
    void paint (juce::Graphics& g) override
    {
        const juce::String t = stageName();
        if (cons() && innerW > 0)   // Console 5: the page heading (three slashes in the accent, the name in large capitals)
        {
            const float th = (float) tabsNow();
            auto r = juce::Rectangle<float> (12.0f, 0.0f, 420.0f, th);
            g.setColour (synfx::accent (0).b);
            for (int i = 0; i < 3; ++i)
            {
                juce::Path s; const float x0 = r.getX() + 9.0f * (float) i, cy = th * 0.5f;
                s.addQuadrilateral (x0 + 6.0f, cy - 11.0f, x0 + 10.0f, cy - 11.0f, x0 + 4.0f, cy + 11.0f, x0, cy + 11.0f);
                g.fillPath (s);
            }
            g.setColour (synfx::ink()); g.setFont (uiFont (27.0f, true).withExtraKerningFactor (0.02f));
            g.drawText (t.toUpperCase(), r.withTrimmedLeft (40.0f), juce::Justification::centredLeft, false);
            g.setColour (synfx::edge()); g.fillRect (6.0f, th - 1.0f, (float) innerW, 1.0f);
            if (sideNow()) paintConsPicture (g);
        }
        if (orbNow() && innerW > 0) paintOrbit (g);
        if (! cardsLook())
        {
            g.setColour (synfx::ink()); g.setFont (uiFont (17.0f, true));
            g.drawText (t, controlsX() + juce::roundToInt ((panel.rowsOn() ? 10.0f : 35.0f) * panel.zoomNow()), controlsY() + 2, innerW, kRowH - 6, juce::Justification::centredLeft, false);
        }
    }
    // Console 5: the module of the picture: a heading band (icon, WAVEFORM (WAVETABLE)), a recessed dark screen, the frame buttons under it
    void paintConsPicture (juce::Graphics& g)
    {
        const auto m = consModule();
        g.setColour (juce::Colours::black.withAlpha (0.12f)); g.fillRoundedRectangle (m.translated (0.0f, 1.5f), 6.0f);
        g.setColour (synfx::body()); g.fillRoundedRectangle (m, 6.0f);
        {
            juce::Graphics::ScopedSaveState keep (g);
            const auto band = m.withHeight (40.0f);
            juce::Path clip; clip.addRoundedRectangle (band.getX(), band.getY(), band.getWidth(), band.getHeight(), 6.0f, 6.0f, true, true, false, false);
            g.reduceClipRegion (clip);
            g.setGradientFill (juce::ColourGradient (synfx::plate(), 0.0f, band.getY(), synfx::body().darker (0.05f), 0.0f, band.getBottom(), false));
            g.fillRect (band);
        }
        g.setColour (synfx::edge()); g.fillRect (m.getX(), m.getY() + 40.0f, m.getWidth(), 1.0f);
        g.drawRoundedRectangle (m.reduced (0.5f), 6.0f, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.85f)); g.drawLine (m.getX() + 6.0f, m.getY() + 1.5f, m.getRight() - 6.0f, m.getY() + 1.5f, 1.0f);
        static const char* what[6] = { "", "WAVEFORM", "FILTER RESPONSE", "ENVELOPE", "LFO SHAPE", "VOICE" };
        const juce::String head = what[juce::jlimit (0, 5, tile)];
        auto hr = juce::Rectangle<float> (m.getX() + 12.0f, m.getY(), m.getWidth() - 40.0f, 40.0f);
        synfx::icon (g, hr.removeFromLeft (20.0f).withSizeKeepingCentre (20.0f, 13.0f), synfx::iconFor (tile == 1 ? juce::String ("wave") : head), synfx::ink(), 1.8f);
        hr.removeFromLeft (9.0f);
        g.setColour (synfx::ink()); g.setFont (uiFont (15.0f, true).withExtraKerningFactor (0.07f));
        const float hw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), head);
        g.drawText (head, hr, juce::Justification::centredLeft, false);
        g.setColour (synfx::muted()); g.setFont (uiFont (14.0f, false).withExtraKerningFactor (0.05f));
        g.drawText ("(" + stageName().toUpperCase() + ")", hr.withTrimmedLeft (hw + 7.0f), juce::Justification::centredLeft, true);
        synfx::screw (g, { m.getRight() - 14.0f, m.getY() + 20.0f }, 4.0f);
        const auto s = consScreen();   // the recessed screen
        g.setColour (juce::Colours::white.withAlpha (0.9f)); g.drawRoundedRectangle (s.expanded (1.5f).translated (0.0f, 1.0f), 6.0f, 1.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff242a32), s.getCentreX(), s.getY(), juce::Colour (0xff14181d), s.getCentreX(), s.getBottom(), false));
        g.fillRoundedRectangle (s, 5.0f);
        g.setColour (juce::Colours::black.withAlpha (0.5f)); g.drawRoundedRectangle (s.reduced (0.5f), 5.0f, 1.0f);
        if (wtFrames())
        {
            auto btn = [&] (juce::Rectangle<float> b, bool left)
            {
                g.setGradientFill (juce::ColourGradient (synfx::plate(), 0.0f, b.getY(), synfx::body().darker (0.06f), 0.0f, b.getBottom(), false));
                g.fillRoundedRectangle (b, 5.0f);
                g.setColour (synfx::edge()); g.drawRoundedRectangle (b.reduced (0.5f), 5.0f, 1.0f);
                juce::Path a; const auto c = b.getCentre();
                if (left) a.addTriangle (c.x + 4.0f, c.y - 6.0f, c.x + 4.0f, c.y + 6.0f, c.x - 5.0f, c.y);
                else a.addTriangle (c.x - 4.0f, c.y - 6.0f, c.x - 4.0f, c.y + 6.0f, c.x + 5.0f, c.y);
                g.setColour (synfx::ink()); g.fillPath (a);
            };
            btn (framePrev, true); btn (frameNext, false);
            g.setColour (synfx::ink()); g.setFont (uiFont (15.0f, true).withExtraKerningFactor (0.06f));
            g.drawText ("FRAME  " + juce::String (frameNow() + 1) + " / " + juce::String ((int) SynthTables::kFrames), frameText, juce::Justification::centred, false);
        }
    }
    // Orbit Desk: the round screen: a halo, the dark disc, ticks, cross marks and two thin orbits; the name of the stage on top and (wavetable) the frame buttons below
    void paintOrbit (juce::Graphics& g)
    {
        const auto d = disc();
        const auto c = d.getCentre();
        const float R = d.getWidth() * 0.5f;
        const auto acc = synfx::accent (0).b;
        auto ring = [&] (float rad) { return juce::Rectangle<float> (c.x - rad, c.y - rad, rad * 2.0f, rad * 2.0f); };
        // the orbits (thin lines further out)
        g.setColour (synfx::pal().outline.withAlpha (0.55f)); g.drawEllipse (ring (R + 34.0f), 1.0f);
        g.setColour (synfx::pal().outline.withAlpha (0.30f)); g.drawEllipse (ring (R + 48.0f), 1.0f);
        // the halo: a light ring with a soft shadow
        for (int i = 4; i >= 1; --i) { g.setColour (juce::Colours::black.withAlpha (synfx::light() ? 0.03f : 0.08f)); g.fillEllipse (ring (R + 16.0f + 2.0f * (float) i).translated (0.0f, 3.0f * (float) i)); }
        g.setGradientFill (juce::ColourGradient (synfx::pal().hi, c.x, c.y - R, synfx::plate().darker (0.06f), c.x, c.y + R, false));
        g.fillEllipse (ring (R + 16.0f));
        g.setColour (synfx::pal().hi); g.drawEllipse (ring (R + 15.5f), 1.0f);
        // the ticks on the halo
        for (int i = 0; i < 120; ++i)
        {
            const float a = (float) i / 120.0f * juce::MathConstants<float>::twoPi, major = i % 10 == 0 ? 1.0f : 0.0f;
            const float r0 = R + 5.0f, r1 = R + 9.0f + 3.0f * major;
            g.setColour (synfx::pal().outline.withAlpha (0.45f + 0.3f * major));
            g.drawLine (c.x + r0 * std::sin (a), c.y - r0 * std::cos (a), c.x + r1 * std::sin (a), c.y - r1 * std::cos (a), 0.8f);
        }
        // the dark disc
        juce::ColourGradient gr (synfx::pal().discA, c.x, c.y - R * 0.2f, synfx::pal().discB, c.x, c.y + R, true);
        g.setGradientFill (gr); g.fillEllipse (ring (R));
        g.setColour (juce::Colours::white.withAlpha (0.07f)); g.drawEllipse (ring (R - 7.0f), 1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.6f)); g.drawEllipse (ring (R), 1.5f);
        // the cross marks at the four sides
        g.setColour (synfx::ink().withAlpha (0.55f));
        for (int k = 0; k < 4; ++k)
        {
            const float a = (float) k * juce::MathConstants<float>::halfPi, sx = std::sin (a), cy = -std::cos (a);
            g.drawLine (c.x + (R - 10.0f) * sx, c.y + (R - 10.0f) * cy, c.x + (R + 24.0f) * sx, c.y + (R + 24.0f) * cy, 1.0f);
            const auto m = juce::Point<float> (c.x + (R + 16.0f) * sx, c.y + (R + 16.0f) * cy);
            g.drawLine (m.x - 5.0f * cy, m.y + 5.0f * sx, m.x + 5.0f * cy, m.y - 5.0f * sx, 1.0f);
        }
        // the name and the line about it
        const juce::String title = orbTitle.isNotEmpty() ? orbTitle : stageName();
        g.setColour (juce::Colours::white.withAlpha (0.95f)); g.setFont (uiFont (juce::jlimit (15.0f, 21.0f, R * 0.075f), true).withExtraKerningFactor (0.12f));
        g.drawText (title.toUpperCase(), juce::Rectangle<float> (c.x - R * 0.6f, d.getY() + R * 0.16f, R * 1.2f, 24.0f), juce::Justification::centred, false);
        g.setColour (juce::Colour (0xffa8adb7)); g.setFont (uiFont (14.0f, false).withExtraKerningFactor (0.1f));
        juce::String lfoSub;   // 0.3.246: the LFO card names the LFO of the chosen tab
        if (view.lfoPick >= 0 && view.instrument >= 0 && view.instrument < (int) song.instruments.size())
        {
            const auto& in = view.snd(); const int k = view.lfoPick, fk = juce::jlimit (0, 2, k - 2);
            const float rate = k == 0 ? in.lfoRate : k == 1 ? in.lfo2Rate : in.mlRate[(size_t) fk];
            lfoSub = "LFO " + juce::String (k + 1) + juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) + (k >= 2 && in.mlSync[(size_t) fk] > 0 ? juce::String ("synced") : juce::String (rate, 2) + " Hz");
        }
        if (view.vowelPick >= 0 && view.instrument >= 0 && view.instrument < (int) song.instruments.size())   // 0.3.247: the vowel card names what its tab shows
            lfoSub = synscr::vowelTabLine (view.snd(), view.vowelPick);
        const juce::String sub = view.vowelPick >= 0 && lfoSub.isNotEmpty() ? lfoSub : lfoSub.isNotEmpty() ? lfoSub.toUpperCase() : wtFrames() ? orbSub.toUpperCase() + juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) + juce::String ((int) SynthTables::kFrames) + " FRAMES" : orbSub.toUpperCase();   // (IPA signs keep their case)
        g.drawFittedText (sub, juce::Rectangle<float> (c.x - R * 0.62f, d.getY() + R * 0.16f + 26.0f, R * 1.24f, 20.0f).toNearestInt(), juce::Justification::centred, 1, 0.8f);
        if (wtFrames())
        {
            for (const auto& b : { framePrev, frameNext })
            {
                g.setColour (juce::Colours::white.withAlpha (0.10f)); g.fillEllipse (b);
                g.setColour (juce::Colours::white.withAlpha (0.25f)); g.drawEllipse (b.reduced (0.5f), 1.0f);
                juce::Path a; const auto m = b.getCentre(); const bool left = b == framePrev;
                a.startNewSubPath (m.x + (left ? 3.0f : -3.0f), m.y - 6.0f); a.lineTo (m.x + (left ? -3.0f : 3.0f), m.y); a.lineTo (m.x + (left ? 3.0f : -3.0f), m.y + 6.0f);
                g.setColour (juce::Colours::white.withAlpha (0.9f)); g.strokePath (a, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            g.setColour (juce::Colours::white.withAlpha (0.92f)); g.setFont (uiFont (14.0f, true).withExtraKerningFactor (0.08f));
            g.drawText ("FRAME   " + juce::String (frameNow() + 1) + " / " + juce::String ((int) SynthTables::kFrames), frameText, juce::Justification::centred, false);
            const int lit = juce::roundToInt (heroNorm() * 8.0f);
            for (int k = 0; k < 9; ++k)
            {
                const float x = frameDots.getX() + frameDots.getWidth() * ((float) k + 0.5f) / 9.0f, y = frameDots.getCentreY();
                g.setColour (k == lit ? acc : juce::Colours::white.withAlpha (0.28f));
                g.fillEllipse (x - (k == lit ? 3.5f : 2.5f), y - (k == lit ? 3.5f : 2.5f), k == lit ? 7.0f : 5.0f, k == lit ? 7.0f : 5.0f);
            }
        }
    }
    // Orbit Desk, over the picture: the lit arc of the rim up to the marker (the first big dial), the marker, and the small planets on the orbits
    void paintOverChildren (juce::Graphics& g) override
    {
        if (! orbNow()) return;
        const auto d = disc();
        const auto c = d.getCentre();
        const float R = d.getWidth() * 0.5f, v = heroNorm();
        const auto acc = synfx::accent (0).b;
        const float a0 = 0.0f, a1 = juce::jmax (0.004f, v) * juce::MathConstants<float>::twoPi;   // (0.3.244: 100 % = the whole way round)
        juce::Path arc; arc.addCentredArc (c.x, c.y, R - 1.5f, R - 1.5f, 0.0f, a0, a1, true);
        g.setColour (acc.withAlpha (0.18f)); g.strokePath (arc, juce::PathStrokeType (12.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (acc.withAlpha (0.35f)); g.strokePath (arc, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (acc); g.strokePath (arc, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        for (int i = 0; i < 18; ++i)   // the bright ticks along the lit arc
        {
            const float a = a0 + (a1 - a0) * (float) i / 17.0f, r0 = R + 5.0f, r1 = R + 11.0f;
            g.setColour (acc.withAlpha (0.55f));
            g.drawLine (c.x + r0 * std::sin (a), c.y - r0 * std::cos (a), c.x + r1 * std::sin (a), c.y - r1 * std::cos (a), 1.0f);
        }
        const auto mk = juce::Point<float> (c.x + (R - 1.5f) * std::sin (a1), c.y - (R - 1.5f) * std::cos (a1));
        g.setColour (acc.withAlpha (0.25f)); g.fillEllipse (mk.x - 16.0f, mk.y - 16.0f, 32.0f, 32.0f);
        g.setColour (acc); g.fillEllipse (mk.x - 10.0f, mk.y - 10.0f, 20.0f, 20.0f);
        g.setColour (juce::Colours::white); g.fillEllipse (mk.x - 5.5f, mk.y - 5.5f, 11.0f, 11.0f);
        auto planet = [&] (float rad, float ang, juce::Colour col, float size)
        {
            const auto p = juce::Point<float> (c.x + rad * std::sin (ang), c.y - rad * std::cos (ang));
            g.setColour (col.withAlpha (0.25f)); g.fillEllipse (p.x - size, p.y - size, size * 2.0f, size * 2.0f);
            g.setColour (col); g.fillEllipse (p.x - size * 0.55f, p.y - size * 0.55f, size * 1.1f, size * 1.1f);
        };
        planet (R + 34.0f, -0.55f, acc, 7.0f);
        planet (R + 34.0f, 3.55f, acc, 6.0f);
        planet (R + 48.0f, 2.25f, synfx::modColour(), 8.0f);
    }
    int tileNo() const { return tile; }
    Song& song; SynthPanel& master; const int tile;
    WaveDisplay view;
    SynthPanel panel;
private:
    int innerW = 0, panelH = 0, pic = 100, shownModel = -1;
};

// a tab of the synth page (the older look; no longer shown)
class FlatTab : public juce::TextButton
{
public:
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const bool on = getToggleState();
        g.setFont (uiFont (17.0f, false));
        g.setColour (on ? synfx::ink() : over ? synfx::ink().withAlpha (0.85f) : synfx::muted());
        g.drawText (getButtonText().toUpperCase(), getLocalBounds(), juce::Justification::centred, false);
    }
};

// a node of the signal path on top of the synth page (0.3.209): a marker on the line, the name of the stage above it and what it is set to under it; a click chooses it for the editor below
class FlowBlock : public juce::Component
{
public:
    juce::String title, body;
    bool on = false, mod = false;
    const int tile;
    std::function<void()> onClick;
    FlowBlock (int tile_, const juce::String& t, bool isMod) : title (t), mod (isMod), tile (tile_) { setWantsKeyboardFocus (false); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics& g) override
    {
        const float w = (float) getWidth(), h = (float) getHeight(), cy = h * 0.5f, cx = w * 0.5f;
        const auto hue = mod ? synfx::modColour() : synfx::accent (0).b;
        const int sk = synfx::skinKind();
        if (sk == 4)   // 0.3.242 Console 5: a raised button with an icon and the name; the chosen one glows in the accent
        {
            const bool hot = isMouseOver();
            const auto b = getLocalBounds().toFloat().withSizeKeepingCentre (w - 4.0f, juce::jmin (h - 8.0f, 40.0f));
            if (on) { g.setColour (hue.withAlpha (0.22f)); g.fillRoundedRectangle (b.expanded (3.0f), 9.0f); }
            g.setColour (juce::Colours::black.withAlpha (0.12f)); g.fillRoundedRectangle (b.translated (0.0f, 1.5f), 6.0f);
            g.setGradientFill (juce::ColourGradient (on ? juce::Colour (0xfffff4ea) : synfx::plate(), 0.0f, b.getY(), on ? juce::Colour (0xfff7dfcc) : synfx::body().darker (hot ? 0.02f : 0.06f), 0.0f, b.getBottom(), false));
            g.fillRoundedRectangle (b, 6.0f);
            g.setColour (on ? hue : synfx::edge()); g.drawRoundedRectangle (b.reduced (0.5f), 6.0f, on ? 2.0f : 1.0f);
            g.setFont (uiFont (13.5f, true).withExtraKerningFactor (0.05f));
            const auto t = title.toUpperCase();
            const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), t), total = 22.0f + 8.0f + tw + (mod ? 14.0f : 0.0f);
            float x = juce::jmax (b.getX() + 8.0f, b.getCentreX() - total * 0.5f);
            synfx::icon (g, juce::Rectangle<float> (x, b.getCentreY() - 7.0f, 22.0f, 14.0f), synfx::iconFor (tile == 1 ? juce::String ("wave") : title), on ? hue : synfx::ink(), 1.7f);
            x += 30.0f;
            g.setColour (synfx::ink()); g.drawText (t, juce::Rectangle<float> (x, b.getY(), b.getRight() - x - 4.0f, b.getHeight()), juce::Justification::centredLeft, true);
            if (mod) { g.setColour (synfx::modColour()); g.fillEllipse (x + tw + 8.0f, b.getCentreY() - 3.5f, 7.0f, 7.0f); }
            return;
        }
        if (sk == 5)   // Orbit Desk: a pill in the bar; the chosen one lit
        {
            const auto b = getLocalBounds().toFloat().withSizeKeepingCentre (w - 6.0f, juce::jmin (h - 16.0f, 34.0f));
            if (on)
            {
                g.setColour (hue.withAlpha (0.10f)); g.fillRoundedRectangle (b.expanded (2.0f), b.getHeight() * 0.5f + 2.0f);
                g.setGradientFill (juce::ColourGradient (synfx::pal().litA, 0.0f, b.getY(), synfx::pal().litB, 0.0f, b.getBottom(), false));
                g.fillRoundedRectangle (b, b.getHeight() * 0.5f);
                g.setColour (hue.withAlpha (0.85f)); g.drawRoundedRectangle (b.reduced (0.5f), b.getHeight() * 0.5f, 1.4f);
            }
            g.setColour (on ? hue.darker (0.25f) : isMouseOver() ? synfx::ink() : synfx::muted());
            g.setFont (uiFont (13.0f, true).withExtraKerningFactor (0.12f));
            g.drawText (title.toUpperCase(), b, juce::Justification::centred, true);
            return;
        }
        g.setColour (on || isMouseOver() ? synfx::ink() : synfx::muted());
        g.setFont (uiFont (12.5f, true).withExtraKerningFactor (0.13f));
        g.drawText (title.toUpperCase(), juce::Rectangle<float> (0.0f, cy - 36.0f, w, 18.0f), juce::Justification::centred, true);
        if (on)
        {
            g.setColour (hue.withAlpha (0.24f)); g.fillEllipse (cx - 16.0f, cy - 16.0f, 32.0f, 32.0f);
            g.setColour (hue); g.fillEllipse (cx - 10.0f, cy - 10.0f, 20.0f, 20.0f);
        }
        else
        {
            g.setColour (synfx::page()); g.fillEllipse (cx - 6.0f, cy - 6.0f, 12.0f, 12.0f);
            g.setColour (mod ? hue : synfx::pal().outline); g.drawEllipse (cx - 5.0f, cy - 5.0f, 10.0f, 10.0f, 2.0f);
        }
        g.setColour (on ? synfx::ink() : synfx::muted()); g.setFont (uiFont (14.0f));
        g.drawText (body, juce::Rectangle<float> (4.0f, cy + 15.0f, w - 8.0f, 20.0f), juce::Justification::centred, true);
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); }
};

// a small keyboard for the bottom strip of the synth page (0.3.208): click or drag to play the shown instrument. Note 60 is C-4 as in the tracker.
class MiniKeys : public juce::Component
{
public:
    std::function<void (int)> onOn, onOff;
    int firstNote = 48;
    MiniKeys() { setWantsKeyboardFocus (false); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    int whites() const { return juce::jlimit (7, 36, getWidth() / 24); }
    static bool isBlack (int n) { const int k = ((n % 12) + 12) % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }
    // the key under a point (black keys first); -1 = none
    int noteAt (juce::Point<float> p) const
    {
        const float kw = (float) getWidth() / (float) whites();
        int n = firstNote, i = 0;
        std::vector<std::pair<int, juce::Rectangle<float>>> white, black;
        while (i < whites())
        {
            if (isBlack (n)) { black.push_back ({ n, { (float) i * kw - kw * 0.3f, 0.0f, kw * 0.6f, (float) getHeight() * 0.6f } }); ++n; continue; }
            white.push_back ({ n, { (float) i * kw, 0.0f, kw, (float) getHeight() } }); ++i; ++n;
        }
        for (const auto& b : black) if (b.second.contains (p)) return b.first;
        for (const auto& w : white) if (w.second.contains (p)) return w.first;
        return -1;
    }
    void paint (juce::Graphics& g) override
    {
        const float kw = (float) getWidth() / (float) whites(), H = (float) getHeight();
        const auto lit = synfx::accentBase (synfx::kSource).b;
        int n = firstNote, i = 0;
        std::vector<std::pair<int, float>> black;
        while (i < whites())
        {
            if (isBlack (n)) { black.push_back ({ n, (float) i * kw }); ++n; continue; }
            const juce::Rectangle<float> r ((float) i * kw, 0.0f, kw, H);
            g.setColour (n == held ? lit : juce::Colour (0xfff2efe8)); g.fillRect (r.reduced (0.5f, 0.0f));
            g.setColour (juce::Colour (0xff9a9486)); g.drawRect (r, 1.0f);
            if (n % 12 == 0) { g.setColour (juce::Colour (0xff5c5648)); g.setFont (uiFont (10.0f, true)); g.drawText ("C-" + juce::String (n / 12 - 1), r.withTrimmedBottom (3.0f), juce::Justification::centredBottom, false); }
            ++i; ++n;
        }
        for (const auto& b : black)
        {
            const juce::Rectangle<float> r (b.second - kw * 0.3f, 0.0f, kw * 0.6f, H * 0.6f);
            g.setColour (b.first == held ? lit.darker (0.2f) : juce::Colour (0xff1a1c24)); g.fillRoundedRectangle (r, 2.0f);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override { press (noteAt (e.position)); }
    void mouseDrag (const juce::MouseEvent& e) override { const int n = noteAt (e.position); if (n != held) press (n); }
    void mouseUp (const juce::MouseEvent&) override { press (-1); }
private:
    int held = -1;
    void press (int n)
    {
        if (n == held) return;
        if (held >= 0 && onOff) onOff (held);
        held = n;
        if (held >= 0 && onOn) onOn (held);
        repaint();
    }
};

//==============================================================================
// 0.3.214: the Edit screen of the sample editor (mockups/sample-editor.html): a toolbar of flat pills in named groups, a strip with the whole
// sample above the waveform, a ruler, and a small bar of actions that floats over a selection.

// A button of the sample editor: a flat pill with a small line icon and its name (only the icon when the window is narrow; the name stays in the tool tip).
class ToolPill : public juce::Button
{
public:
    enum Icon { None, Cut, Copy, Paste, Crop, Trash, Silence, Normalize, FadeIn, FadeOut, Gain, Reverse, Stretch, Pitch, Fx, Trim, More, NewInst, Undo, Redo, Loop, Play };
    ToolPill (const juce::String& name, Icon ic) : juce::Button (name), icon (ic) { setWantsKeyboardFocus (false); }
    Icon icon;
    bool menu = false;       // opens a menu: a small caret after the name
    bool danger = false;     // removes audio: the name in red
    bool flat = false;       // no plate (the pills of the selection bar)
    bool iconOnly = false;   // always only the icon (Undo, Redo)
    bool compact = false;    // only the icon because the window is narrow (set by the layout)
    bool lit = false;        // the main action: in the accent of the look
    juce::Colour inkColour;  // another colour for the name (transparent: the ink of the look)

    bool showsText() const { return ! iconOnly && ! (compact && icon != None); }
    int preferredWidth() const
    {
        if (! showsText()) return 30 + (menu ? 9 : 0);
        const float tw = juce::GlyphArrangement::getStringWidth (uiFont (12.5f, true), getButtonText());
        return (int) std::ceil (20.0f + (icon != None ? 21.0f : 0.0f) + tw + (menu ? 13.0f : 0.0f));
    }

    static juce::Path iconPath (Icon ic)   // drawn in a box of 14 x 14
    {
        juce::Path p;
        auto ln = [&p] (float x0, float y0, float x1, float y1) { p.startNewSubPath (x0, y0); p.lineTo (x1, y1); };
        switch (ic)
        {
            case Cut:       p.addEllipse (1.2f, 9.6f, 3.6f, 3.6f); p.addEllipse (9.2f, 9.6f, 3.6f, 3.6f); ln (4.4f, 9.9f, 11.0f, 1.0f); ln (9.6f, 9.9f, 3.0f, 1.0f); break;
            case Copy:      p.addRoundedRectangle (4.5f, 4.5f, 8.5f, 9.0f, 1.5f); p.startNewSubPath (2.0f, 10.5f); p.lineTo (2.0f, 2.5f); p.quadraticTo (2.0f, 1.0f, 3.5f, 1.0f); p.lineTo (9.5f, 1.0f); break;
            case Paste:     p.addRoundedRectangle (2.0f, 2.5f, 10.0f, 11.0f, 1.5f); p.addRectangle (4.8f, 1.0f, 4.4f, 2.6f); break;
            case Crop:      p.startNewSubPath (3.5f, 0.5f); p.lineTo (3.5f, 10.5f); p.lineTo (13.5f, 10.5f); p.startNewSubPath (0.5f, 3.5f); p.lineTo (10.5f, 3.5f); p.lineTo (10.5f, 13.5f); break;
            case Trash:     ln (1.0f, 3.0f, 13.0f, 3.0f); p.startNewSubPath (5.0f, 3.0f); p.lineTo (5.0f, 1.0f); p.lineTo (9.0f, 1.0f); p.lineTo (9.0f, 3.0f);
                            p.startNewSubPath (2.6f, 3.0f); p.lineTo (3.4f, 13.0f); p.lineTo (10.6f, 13.0f); p.lineTo (11.4f, 3.0f); ln (5.8f, 5.6f, 5.8f, 10.4f); ln (8.2f, 5.6f, 8.2f, 10.4f); break;
            case Silence:   ln (1.0f, 7.0f, 13.0f, 7.0f); ln (1.0f, 3.5f, 1.0f, 10.5f); ln (13.0f, 3.5f, 13.0f, 10.5f); break;
            case Normalize: ln (1.0f, 1.0f, 13.0f, 1.0f); ln (1.0f, 13.0f, 13.0f, 13.0f); ln (7.0f, 3.5f, 7.0f, 10.5f);
                            p.startNewSubPath (4.5f, 6.0f); p.lineTo (7.0f, 3.5f); p.lineTo (9.5f, 6.0f); p.startNewSubPath (4.5f, 8.0f); p.lineTo (7.0f, 10.5f); p.lineTo (9.5f, 8.0f); break;
            case FadeIn:    p.startNewSubPath (1.0f, 12.0f); p.lineTo (13.0f, 2.0f); p.lineTo (13.0f, 12.0f); p.closeSubPath(); break;
            case FadeOut:   p.startNewSubPath (13.0f, 12.0f); p.lineTo (1.0f, 2.0f); p.lineTo (1.0f, 12.0f); p.closeSubPath(); break;
            case Gain:      ln (2.0f, 13.0f, 2.0f, 9.0f); ln (6.0f, 13.0f, 6.0f, 6.0f); ln (10.0f, 13.0f, 10.0f, 3.0f); ln (12.5f, 1.0f, 12.5f, 5.0f); ln (10.5f, 3.0f, 14.0f, 3.0f); break;
            case Reverse:   ln (1.5f, 4.0f, 12.5f, 4.0f); p.startNewSubPath (9.5f, 1.0f); p.lineTo (12.5f, 4.0f); p.lineTo (9.5f, 7.0f);
                            ln (12.5f, 10.0f, 1.5f, 10.0f); p.startNewSubPath (4.5f, 7.0f); p.lineTo (1.5f, 10.0f); p.lineTo (4.5f, 13.0f); break;
            case Stretch:   ln (1.0f, 2.5f, 1.0f, 11.5f); ln (13.0f, 2.5f, 13.0f, 11.5f); ln (3.5f, 7.0f, 10.5f, 7.0f);
                            p.startNewSubPath (5.5f, 5.0f); p.lineTo (3.5f, 7.0f); p.lineTo (5.5f, 9.0f); p.startNewSubPath (8.5f, 5.0f); p.lineTo (10.5f, 7.0f); p.lineTo (8.5f, 9.0f); break;
            case Pitch:     p.startNewSubPath (1.0f, 9.0f); p.quadraticTo (3.0f, 3.0f, 5.0f, 9.0f); p.quadraticTo (7.0f, 15.0f, 9.0f, 9.0f); ln (12.0f, 12.5f, 12.0f, 1.5f); p.startNewSubPath (10.0f, 3.5f); p.lineTo (12.0f, 1.5f); p.lineTo (14.0f, 3.5f); break;
            case Fx:        ln (7.0f, 1.0f, 7.0f, 13.0f); ln (1.0f, 7.0f, 13.0f, 7.0f); ln (3.2f, 3.2f, 5.0f, 5.0f); ln (9.0f, 9.0f, 10.8f, 10.8f); ln (10.8f, 3.2f, 9.0f, 5.0f); ln (5.0f, 9.0f, 3.2f, 10.8f); break;
            case Trim:      p.startNewSubPath (4.0f, 2.0f); p.lineTo (1.0f, 2.0f); p.lineTo (1.0f, 12.0f); p.lineTo (4.0f, 12.0f);
                            p.startNewSubPath (10.0f, 2.0f); p.lineTo (13.0f, 2.0f); p.lineTo (13.0f, 12.0f); p.lineTo (10.0f, 12.0f); ln (5.0f, 7.0f, 9.0f, 7.0f); break;
            case More:      p.addEllipse (1.0f, 5.8f, 2.4f, 2.4f); p.addEllipse (5.8f, 5.8f, 2.4f, 2.4f); p.addEllipse (10.6f, 5.8f, 2.4f, 2.4f); break;
            case NewInst:   p.addRoundedRectangle (1.0f, 1.0f, 12.0f, 12.0f, 2.5f); ln (7.0f, 4.0f, 7.0f, 10.0f); ln (4.0f, 7.0f, 10.0f, 7.0f); break;
            case Undo:      p.startNewSubPath (12.5f, 12.0f); p.cubicTo (12.5f, 6.5f, 9.5f, 4.5f, 2.5f, 4.5f); p.startNewSubPath (5.5f, 1.5f); p.lineTo (2.5f, 4.5f); p.lineTo (5.5f, 7.5f); break;
            case Redo:      p.startNewSubPath (1.5f, 12.0f); p.cubicTo (1.5f, 6.5f, 4.5f, 4.5f, 11.5f, 4.5f); p.startNewSubPath (8.5f, 1.5f); p.lineTo (11.5f, 4.5f); p.lineTo (8.5f, 7.5f); break;
            case Loop:      p.addRoundedRectangle (1.0f, 3.5f, 12.0f, 7.0f, 3.5f); p.startNewSubPath (7.5f, 1.5f); p.lineTo (9.5f, 3.5f); p.lineTo (7.5f, 5.5f); break;
            case Play:      p.startNewSubPath (3.0f, 1.5f); p.lineTo (12.5f, 7.0f); p.lineTo (3.0f, 12.5f); p.closeSubPath(); break;
            case None: default: break;
        }
        return p;
    }
    static void drawIcon (juce::Graphics& g, Icon ic, float x, float y, juce::Colour c)
    {
        auto p = iconPath (ic);
        p.applyTransform (juce::AffineTransform::translation (x, y));
        g.setColour (c);
        if (ic == More) g.fillPath (p);
        else g.strokePath (p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto& pl = synfx::pal();
        const auto r = getLocalBounds().toFloat().reduced (0.5f);
        const float alpha = isEnabled() ? 1.0f : 0.38f;
        juce::Colour fill = lit ? pl.accent : flat ? juce::Colours::transparentBlack : pl.plate;
        if (isEnabled() && (over || down)) fill = lit ? pl.accent.brighter (down ? 0.2f : 0.1f) : (flat ? pl.ink.withAlpha (down ? 0.13f : 0.08f) : pl.plate.interpolatedWith (pl.ink, down ? 0.14f : 0.08f));
        g.setColour (fill.withMultipliedAlpha (alpha)); g.fillRoundedRectangle (r, 7.0f);
        if (! flat && ! lit) { g.setColour (pl.edge.withMultipliedAlpha (alpha)); g.drawRoundedRectangle (r, 7.0f, 1.0f); }
        const auto ink = (lit ? pl.onLit : ! inkColour.isTransparent() ? inkColour : danger ? (pl.light ? juce::Colour (0xffcc3347) : juce::Colour (0xffff6b7f)) : pl.ink).withMultipliedAlpha (alpha);
        const float cy = r.getCentreY();
        if (! showsText())
        {
            const float cx = r.getCentreX() - (menu ? 4.0f : 0.0f);
            if (icon != None) drawIcon (g, icon, cx - 7.0f, cy - 7.0f, ink);
            if (menu) caret (g, cx + 10.0f, cy, ink);
            return;
        }
        float x = r.getX() + juce::jmax (10.0f, (r.getWidth() - (float) preferredWidth()) * 0.5f + 10.0f);
        if (icon != None) { drawIcon (g, icon, x, cy - 7.0f, ink); x += 21.0f; }
        g.setColour (ink); g.setFont (uiFont (12.5f, true));
        const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), getButtonText());
        g.drawText (getButtonText(), juce::Rectangle<float> (x, r.getY(), tw + 2.0f, r.getHeight()), juce::Justification::centredLeft, false);
        if (menu) caret (g, x + tw + 8.0f, cy, ink.withMultipliedAlpha (0.75f));
    }
private:
    static void caret (juce::Graphics& g, float x, float cy, juce::Colour c)
    {
        juce::Path p; p.startNewSubPath (x - 3.5f, cy - 1.8f); p.lineTo (x, cy + 1.8f); p.lineTo (x + 3.5f, cy - 1.8f);
        g.setColour (c); g.strokePath (p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
};

// The whole sample in a thin strip above the editor; the part the editor shows is a frame. Drag the frame (or click beside it) to move the view, a
// double-click shows the whole sample again.
class SampleOverview : public juce::Component, public juce::SettableTooltipClient
{
public:
    SampleOverview (Song& s, WaveDisplay& w) : song (s), wave (w) {}
    void invalidate() { built = false; repaint(); }
    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour (synfx::lcd()); g.fillRoundedRectangle (b, 6.0f);
        const int len = wave.sampleLen(), w = getWidth(), h = getHeight();
        const Instrument* in = wave.instrument >= 0 && wave.instrument < (int) song.instruments.size() ? &song.instruments[(size_t) wave.instrument] : nullptr;
        if (in != nullptr && in->type == Instrument::Sampler && len > 1 && w > 4)
        {
            build (*in, len, w);
            auto px = [&] (double smp) { return (float) (smp / (double) len * (double) w); };
            if (in->loopEnd > in->loopStart)
            {
                g.setColour (synfx::modColour().withAlpha (0.22f)); g.fillRect (px (in->loopStart), 1.0f, px (in->loopEnd) - px (in->loopStart), (float) h - 2.0f);
                g.setColour (synfx::modColour()); g.fillRect (px (in->loopStart), (float) h - 3.0f, px (in->loopEnd) - px (in->loopStart), 2.0f);
            }
            g.setColour (synfx::accent (0).b.withAlpha (0.85f));
            const float mid = (float) h * 0.5f, amp = (float) h * 0.42f;
            for (int x = 0; x < w && x < (int) lo.size(); ++x) g.drawVerticalLine (x, mid - hi[(size_t) x] * amp, mid - lo[(size_t) x] * amp + 1.0f);
            if (wave.hasSelection())
            {
                g.setColour (synfx::lcdInk().withAlpha (0.2f));
                g.fillRect (px (wave.selStart()), 0.0f, juce::jmax (1.0f, px (wave.selEnd()) - px (wave.selStart())), (float) h);
            }
            double vs, vn;
            wave.viewOf (vs, vn);
            if (vn < (double) len - 0.5)
            {
                const float x0 = px (vs), x1 = juce::jmax (x0 + 4.0f, px (vs + vn));
                g.setColour (juce::Colours::black.withAlpha (0.45f));
                g.fillRect (0.0f, 0.0f, x0, (float) h); g.fillRect (x1, 0.0f, (float) w - x1, (float) h);
                g.setColour (synfx::lcdInk().withAlpha (0.9f));
                g.drawRoundedRectangle (juce::Rectangle<float> (x0, 0.75f, x1 - x0, (float) h - 1.5f), 3.0f, 1.5f);
            }
        }
        g.setColour (synfx::scrLine()); g.drawRoundedRectangle (b.reduced (0.5f), 6.0f, 1.0f);
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const int len = wave.sampleLen();
        if (len < 2) return;
        double vs, vn;
        wave.viewOf (vs, vn);
        const double at = (double) e.position.x / juce::jmax (1, getWidth()) * len;
        grab = at >= vs && at <= vs + vn ? at - vs : vn * 0.5;   // on the frame: it moves with the mouse from where it was taken; beside it: it jumps there
        move (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override { move (e); }
    void mouseDoubleClick (const juce::MouseEvent&) override { wave.setViewRange (0.0, (double) wave.sampleLen()); }
    void mouseMove (const juce::MouseEvent&) override
    {
        double vs, vn;
        wave.viewOf (vs, vn);
        setMouseCursor (vn < (double) wave.sampleLen() - 0.5 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
    }
private:
    void move (const juce::MouseEvent& e)
    {
        const int len = wave.sampleLen();
        if (len < 2) return;
        double vs, vn;
        wave.viewOf (vs, vn);
        if (vn >= (double) len - 0.5) return;
        wave.setViewRange ((double) e.position.x / juce::jmax (1, getWidth()) * len - grab, vn);
    }
    // the outline of the whole sample, one column per pixel (made again when the sample, its length or the width changes)
    void build (const Instrument& in, int len, int w)
    {
        const int nc = in.sample.getNumChannels();
        float sum = 0.0f;
        for (int k = 0; k < 64; ++k) sum += in.sample.getSample (0, (int) ((juce::int64) k * (len - 1) / 63));
        const void* ptr = in.sample.getReadPointer (0);
        if (built && ptr == bPtr && len == bLen && w == bW && nc == bCh && sum == bSum && wave.instrument == bInst) return;
        lo.assign ((size_t) w, 0.0f); hi.assign ((size_t) w, 0.0f);
        for (int x = 0; x < w; ++x)
        {
            const int a = (int) ((juce::int64) x * len / w), e = juce::jmax (a + 1, (int) ((juce::int64) (x + 1) * len / w));
            float l = 0.0f, u = 0.0f;
            for (int c = 0; c < nc; ++c)
            {
                const auto* d = in.sample.getReadPointer (c);
                for (int i = a; i < juce::jmin (e, len); ++i) { l = juce::jmin (l, d[i]); u = juce::jmax (u, d[i]); }
            }
            lo[(size_t) x] = juce::jlimit (-1.0f, 1.0f, l); hi[(size_t) x] = juce::jlimit (-1.0f, 1.0f, u);
        }
        built = true; bPtr = ptr; bLen = len; bW = w; bCh = nc; bSum = sum; bInst = wave.instrument;
    }
    Song& song;
    WaveDisplay& wave;
    std::vector<float> lo, hi;
    bool built = false;
    const void* bPtr = nullptr;
    int bLen = 0, bW = 0, bCh = 0, bInst = -1;
    float bSum = 0.0f;
    double grab = 0.0;
};

// The ruler over the waveform: bars and beats when the tempo of the sample is known, otherwise seconds; the loop as a bracket in the colour of the loop.
class SampleRuler : public juce::Component
{
public:
    SampleRuler (Song& s, WaveDisplay& w) : song (s), wave (w) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics& g) override
    {
        const int len = wave.sampleLen(), w = getWidth(), h = getHeight();
        const Instrument* in = wave.instrument >= 0 && wave.instrument < (int) song.instruments.size() ? &song.instruments[(size_t) wave.instrument] : nullptr;
        g.setColour (synfx::edge()); g.fillRect (0, h - 1, w, 1);
        if (in == nullptr || in->type != Instrument::Sampler || len < 2 || in->sampleRate <= 0.0 || w < 10) return;
        double vs, vn;
        wave.viewOf (vs, vn);
        const double rate = in->sampleRate;
        auto sx = [&] (double smp) { return (float) ((smp - vs) / vn * (double) w); };
        const auto tickCol = synfx::pal().outline, textCol = synfx::muted();
        g.setFont (uiFont (10.5f, true));
        auto mark = [&] (double smp, bool major, const juce::String& label)
        {
            const int x = juce::roundToInt (sx (smp));
            if (x < -1 || x > w) return;
            g.setColour (tickCol); g.fillRect (x, major ? 3 : h - 7, 1, major ? h - 4 : 6);
            if (major && label.isNotEmpty()) { g.setColour (textCol); g.drawText (label, x + 4, 0, 80, h - 2, juce::Justification::centredLeft, false); }
        };
        if (in->sampleBpm >= 20.0f && 60.0 / in->sampleBpm * rate / vn * (double) w * 0.25 < 300.0)   // bars.beats (4 beats a bar): a label every 1/4 beat ... bars, wide enough apart (zoomed in further: seconds)
        {
            const double beat = 60.0 / in->sampleBpm * rate, pxBeat = beat / vn * (double) w;
            double lab = 0.25;
            while (pxBeat * lab < 56.0 && lab < 65536.0) lab *= 2.0;
            double tk = lab / 4.0;
            while (pxBeat * tk < 8.0 && tk < lab) tk *= 2.0;
            const double b0 = std::floor (vs / beat / tk) * tk, b1 = (vs + vn) / beat;
            for (double bt = juce::jmax (0.0, b0); bt <= b1 + 1.0e-9; bt += tk)
            {
                const double q = bt / lab;
                mark (bt * beat, std::abs (q - std::round (q)) < 1.0e-6, barText (bt));
            }
        }
        else   // seconds
        {
            static const double labs[] = { 0.0005, 0.001, 0.002, 0.005, 0.01, 0.02, 0.05, 0.1, 0.2, 0.5, 1.0, 2.0, 5.0, 10.0, 15.0, 30.0, 60.0, 120.0, 300.0, 600.0 };
            const double pxSec = (double) w / (vn / rate);
            double lab = labs[std::size (labs) - 1];
            for (double l : labs) if (pxSec * l >= 70.0) { lab = l; break; }
            const double sub = std::abs (lab / std::pow (10.0, std::floor (std::log10 (lab))) - 2.0) < 1.0e-6 ? 4.0 : 5.0;
            const double tk = lab / sub;
            const int dec = lab >= 1.0 ? 0 : lab >= 0.1 ? 1 : lab >= 0.01 ? 2 : lab >= 0.001 ? 3 : 4;
            const double t0 = std::floor (vs / rate / tk) * tk, t1 = (vs + vn) / rate;
            for (double t = juce::jmax (0.0, t0); t <= t1 + 1.0e-12; t += tk)
            {
                const double q = t / lab;
                const bool major = std::abs (q - std::round (q)) < 1.0e-6;
                mark (t * rate, major, major ? (t >= 60.0 ? juce::String ((int) (t / 60.0)) + ":" + juce::String ((int) std::fmod (t, 60.0)).paddedLeft ('0', 2) : juce::String (t, dec) + " s") : juce::String());
            }
        }
        if (in->loopEnd > in->loopStart)   // the loop: a bracket on the bottom edge
        {
            const float x0 = sx (in->loopStart), x1 = sx (in->loopEnd);
            g.setColour (synfx::modColour());
            g.fillRect (x0, (float) h - 3.0f, x1 - x0, 2.0f);
            g.fillRect (x0, (float) h - 8.0f, 2.0f, 6.0f); g.fillRect (x1 - 2.0f, (float) h - 8.0f, 2.0f, 6.0f);
        }
    }
    static juce::String barText (double bt)   // beats -> "bar", "bar.beat" or "bar.beat.sixteenth" (counted from 1)
    {
        const int bar = (int) std::floor (bt / 4.0 + 1.0e-9);
        const double inBar = bt - bar * 4.0;
        if (inBar < 1.0e-6) return juce::String (bar + 1);
        const int beatN = (int) std::floor (inBar + 1.0e-6);
        const double frac = inBar - beatN;
        if (frac < 1.0e-6) return juce::String (bar + 1) + "." + juce::String (beatN + 1);
        return juce::String (bar + 1) + "." + juce::String (beatN + 1) + "." + juce::String ((int) std::round (frac * 4.0) + 1);
    }
private:
    Song& song;
    WaveDisplay& wave;
};

//==============================================================================
// 0.3.215: the Loop screen of the sample editor (mockups/sample-editor.html, screen 2): the loop on the whole sample, the seam up close, and its settings.

// A row of choices of which one is lit (the look of the synth pages)
class SegRow : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<void (int)> onChange;
    explicit SegRow (const juce::StringArray& opts) : options (opts) { setWantsKeyboardFocus (false); }
    void setSelected (int i) { if (i != sel) { sel = i; repaint(); } }
    int selected() const { return sel; }
    void paint (juce::Graphics& g) override
    {
        const auto& pl = synfx::pal();
        const auto r = getLocalBounds().toFloat().reduced (0.5f);
        const float a = isEnabled() ? 1.0f : 0.4f;
        g.setColour (pl.plate.withMultipliedAlpha (a)); g.fillRoundedRectangle (r, 7.0f);
        g.setColour (pl.edge.withMultipliedAlpha (a)); g.drawRoundedRectangle (r, 7.0f, 1.0f);
        const int n = options.size();
        if (n == 0) return;
        const float w = (r.getWidth() - 4.0f) / (float) n;
        g.setFont (uiFont (12.0f, true));
        for (int i = 0; i < n; ++i)
        {
            const auto c = juce::Rectangle<float> (r.getX() + 2.0f + w * (float) i, r.getY() + 2.0f, w, r.getHeight() - 4.0f);
            if (i == sel) { g.setColour (pl.accent.withMultipliedAlpha (a)); g.fillRoundedRectangle (c.reduced (1.0f, 0.0f), 5.0f); }
            else if (i == hover && isEnabled()) { g.setColour (pl.ink.withAlpha (0.07f)); g.fillRoundedRectangle (c.reduced (1.0f, 0.0f), 5.0f); }
            g.setColour ((i == sel ? pl.onLit : pl.ink).withMultipliedAlpha (a));
            g.drawText (options[i], c.reduced (4.0f, 0.0f), juce::Justification::centred, true);
        }
    }
    void mouseMove (const juce::MouseEvent& e) override { const int h = at (e.x); if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = at (e.x);
        if (i < 0 || ! isEnabled()) return;
        sel = i; repaint();
        if (onChange) onChange (i);
    }
private:
    int at (int x) const { const int n = options.size(); return n == 0 ? -1 : juce::jlimit (0, n - 1, (int) ((float) (x - 2) / ((float) (getWidth() - 4) / (float) n))); }
    juce::StringArray options;
    int sel = -1, hover = -1;
};

// The outline of a whole sample, one column per pixel (all channels; made again when the sample or the width changes)
struct WaveOutline
{
    std::vector<float> lo, hi;
    void build (const Instrument& in, int inst, int w)
    {
        const int len = in.sample.getNumSamples(), nc = in.sample.getNumChannels();
        if (len < 2 || w < 1) { lo.clear(); hi.clear(); return; }
        float sum = 0.0f;
        for (int k = 0; k < 64; ++k) sum += in.sample.getSample (0, (int) ((juce::int64) k * (len - 1) / 63));
        const void* ptr = in.sample.getReadPointer (0);
        if (ptr == bPtr && len == bLen && w == bW && nc == bCh && sum == bSum && inst == bInst && (int) lo.size() == w) return;
        lo.assign ((size_t) w, 0.0f); hi.assign ((size_t) w, 0.0f);
        for (int x = 0; x < w; ++x)
        {
            const int a = (int) ((juce::int64) x * len / w), e = juce::jmax (a + 1, (int) ((juce::int64) (x + 1) * len / w));
            float l = 0.0f, u = 0.0f;
            for (int c = 0; c < nc; ++c) { const auto* d = in.sample.getReadPointer (c); for (int i = a; i < juce::jmin (e, len); ++i) { l = juce::jmin (l, d[i]); u = juce::jmax (u, d[i]); } }
            lo[(size_t) x] = juce::jlimit (-1.0f, 1.0f, l); hi[(size_t) x] = juce::jlimit (-1.0f, 1.0f, u);
        }
        bPtr = ptr; bLen = len; bW = w; bCh = nc; bSum = sum; bInst = inst;
    }
    void invalidate() { bPtr = nullptr; }
private:
    const void* bPtr = nullptr; int bLen = 0, bW = 0, bCh = 0, bInst = -1; float bSum = 0.0f;
};

inline void screenTitle (juce::Graphics& g, int x, int y, const juce::String& title, const juce::String& summary)
{
    g.setColour (synfx::lcdInk()); g.setFont (uiFont (11.0f, true).withExtraKerningFactor (0.12f));
    const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), title);
    g.drawText (title, x, y, (int) tw + 4, 16, juce::Justification::centredLeft, false);
    g.setColour (synfx::scrMuted()); g.setFont (uiFont (12.0f));
    g.drawText (summary, x + (int) tw + 14, y, 900, 16, juce::Justification::centredLeft, false);
}

// The loop on the whole sample: the band, its start and end as handles (drag them; a click moves the nearer one there; without a loop a drag makes
// one), the crossfade before the end, arrows for the direction, the beat grid and the play heads.
class LoopView : public juce::Component, private juce::Timer
{
public:
    LoopView (Song& s, WaveDisplay& w) : song (s), wave (w) { setWantsKeyboardFocus (true); startTimerHz (30); }
    std::function<void()> onBegin;           // before a change (an undo step)
    std::function<void()> onChanged;         // the loop moved
    std::function<int (int)> snap;           // where a dragged end lands (a zero crossing, or where it is)
    std::function<juce::String()> summary;   // the line after the title
    int active = 1;                          // the end the arrow keys move (0 start, 1 end)
    void invalidate() { outline.invalidate(); repaint(); }

    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour (synfx::lcd()); g.fillRoundedRectangle (b, 8.0f);
        const auto* in = inst();
        const int w = getWidth(), h = getHeight();
        screenTitle (g, 16, 10, "LOOP", summary ? summary() : juce::String());
        if (in != nullptr && in->sample.getNumSamples() > 1)
        {
            const int len = in->sample.getNumSamples();
            const auto pr = plot();
            outline.build (*in, wave.instrument, pr.getWidth());
            auto sx = [&] (double smp) { return (float) pr.getX() + (float) (smp / (double) len * (double) pr.getWidth()); };
            const bool looped = in->loopEnd > in->loopStart;
            if (in->sampleBpm >= 20.0f && in->sampleRate > 0.0)   // the beat grid
            {
                const double beat = 60.0 / in->sampleBpm * in->sampleRate;
                int every = 1;
                while (beat / len * pr.getWidth() * every < 12.0 && every < 65536) every *= 2;
                for (int k = 0; k * beat <= len; k += every)
                {
                    g.setColour (synfx::scrLine().withAlpha (k % 4 == 0 ? 0.95f : 0.45f));
                    g.fillRect (juce::roundToInt (sx (k * beat)), pr.getY(), 1, pr.getHeight());
                }
            }
            const float mid = (float) pr.getCentreY(), amp = (float) pr.getHeight() * 0.46f;
            const auto acc = synfx::accent (0).b;
            const float x0 = looped ? sx (in->loopStart) : 0.0f, x1 = looped ? sx (in->loopEnd) : 0.0f;
            for (int x = 0; x < (int) outline.lo.size(); ++x)
            {
                const float px = (float) (pr.getX() + x);
                g.setColour (! looped || (px >= x0 && px <= x1) ? acc : acc.withAlpha (0.35f));   // outside the loop: dimmed
                g.drawVerticalLine (pr.getX() + x, mid - outline.hi[(size_t) x] * amp, mid - outline.lo[(size_t) x] * amp + 1.0f);
            }
            const auto lc = synfx::modColour();
            if (looped)
            {
                g.setColour (lc.withAlpha (0.13f)); g.fillRect (x0, (float) pr.getY(), x1 - x0, (float) pr.getHeight());
                if (in->loopXfade > 0.0f && in->loopMode == 0 && in->sampleRate > 0.0)   // the crossfade: a ramp before the end
                {
                    const double xf = juce::jmin ((double) in->loopXfade * 0.001 * in->sampleRate, (double) in->loopStart, (in->loopEnd - in->loopStart) * 0.5);
                    const float xa = sx (in->loopEnd - xf);
                    juce::Path ramp; ramp.startNewSubPath (xa, (float) pr.getBottom()); ramp.lineTo (x1, (float) pr.getY()); ramp.lineTo (x1, (float) pr.getBottom()); ramp.closeSubPath();
                    g.setColour (lc.withAlpha (0.22f)); g.fillPath (ramp);
                }
                // the direction: arrows along the top of the band
                const float ay = (float) pr.getY() + 10.0f, cx = (x0 + x1) * 0.5f;
                if (x1 - x0 > 60.0f)
                {
                    juce::Path p;
                    auto head = [&p, ay] (float x, bool right) { const float d = right ? -6.0f : 6.0f; p.startNewSubPath (x + d, ay - 4.0f); p.lineTo (x, ay); p.lineTo (x + d, ay + 4.0f); };
                    const float half = juce::jmin (60.0f, (x1 - x0) * 0.3f);
                    p.startNewSubPath (cx - half, ay); p.lineTo (cx + half, ay);
                    if (in->loopMode != 2) head (cx + half, true);
                    if (in->loopMode != 0) head (cx - half, false);
                    g.setColour (lc); g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                }
                g.setFont (uiFont (10.5f, true));
                for (int k = 0; k < 2; ++k)   // the handles: a line and a tab at the bottom
                {
                    const float x = k == 0 ? x0 : x1;
                    const bool on = k == drag || k == hover || (hasKeyboardFocus (false) && k == active);
                    g.setColour (on ? lc.brighter (0.35f) : lc);
                    g.fillRect (x - (on ? 1.5f : 1.0f), (float) pr.getY(), on ? 3.0f : 2.0f, (float) pr.getHeight());
                    const float tx = k == 0 ? x : x - 46.0f;
                    g.fillRoundedRectangle (tx, (float) pr.getBottom() - 18.0f, 46.0f, 18.0f, 3.0f);
                    g.setColour (lc.getPerceivedBrightness() > 0.6f ? juce::Colours::black.withAlpha (0.85f) : juce::Colours::white);
                    g.drawText (k == 0 ? "START" : "END", juce::Rectangle<float> (tx, (float) pr.getBottom() - 18.0f, 46.0f, 18.0f), juce::Justification::centred);
                }
            }
            else
            {
                g.setColour (synfx::scrMuted()); g.setFont (uiFont (13.0f));
                g.drawText ("No loop  -  drag across the picture to make one, or select a range on the Edit screen and choose Loop = selection", pr.reduced (20, 0), juce::Justification::centred, true);
            }
            g.setColour (juce::Colours::white);   // the play heads
            for (int i = 0; i < wave.headCount(); ++i)
            {
                const float x = sx (wave.headAt (i));
                g.fillRect (x - 1.0f, (float) pr.getY(), 2.0f, (float) pr.getHeight());
            }
        }
        g.setColour (synfx::scrLine()); g.drawRoundedRectangle (b.reduced (0.5f), 8.0f, 1.0f);
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int h = hit (e.position.x);
        if (h != hover) { hover = h; repaint(); }
        setMouseCursor (h >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
    }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        const auto* in = inst();
        if (in == nullptr || in->sample.getNumSamples() < 2) return;
        if (onBegin) onBegin();
        const int p = posAt (e.position.x);
        if (in->loopEnd > in->loopStart)
        {
            drag = hit (e.position.x);
            if (drag < 0) drag = std::abs (p - in->loopStart) <= std::abs (p - in->loopEnd) ? 0 : 1;   // a click: the nearer end goes there
            active = drag;
            mouseDrag (e);
        }
        else { making = true; anchor = p; }
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        auto* in = instW();
        if (in == nullptr) return;
        const int len = in->sample.getNumSamples();
        int p = posAt (e.position.x);
        if (snap) p = snap (p);
        {
            const juce::ScopedLock sl (song.lock);
            if (making)
            {
                if (std::abs (p - anchor) < 4) return;
                in->loopStart = juce::jmin (anchor, p); in->loopEnd = juce::jmax (anchor, p);
                drag = p > anchor ? 1 : 0; active = drag; making = false;
            }
            else if (drag == 0) in->loopStart = juce::jlimit (0, in->loopEnd - 2, p);
            else if (drag == 1) in->loopEnd = juce::jlimit (in->loopStart + 2, len, p);
        }
        if (onChanged) onChanged();
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override { drag = -1; making = false; repaint(); }
    bool keyPressed (const juce::KeyPress& k) override   // fine moves of the active end: one sample, Shift ten, Ctrl to the next zero crossing
    {
        const bool left = k.isKeyCode (juce::KeyPress::leftKey), right = k.isKeyCode (juce::KeyPress::rightKey);
        auto* in = instW();
        if ((! left && ! right) || in == nullptr || in->loopEnd <= in->loopStart) return false;
        if (onBegin) onBegin();
        const int dir = right ? 1 : -1, len = in->sample.getNumSamples();
        int p = active == 0 ? in->loopStart : in->loopEnd;
        if (k.getModifiers().isCtrlDown())   // the next zero crossing that way
        {
            auto v = [&] (int i) { float t = 0.0f; for (int c = 0; c < in->sample.getNumChannels(); ++c) t += in->sample.getSample (c, i); return t; };
            for (int i = p + dir; i > 0 && i < len; i += dir) if ((v (i - 1) < 0.0f) != (v (i) < 0.0f)) { p = i; break; }
        }
        else p += dir * (k.getModifiers().isShiftDown() ? 10 : 1);
        {
            const juce::ScopedLock sl (song.lock);
            if (active == 0) in->loopStart = juce::jlimit (0, in->loopEnd - 2, p); else in->loopEnd = juce::jlimit (in->loopStart + 2, len, p);
        }
        if (onChanged) onChanged();
        repaint();
        return true;
    }
    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override { repaint(); }
private:
    void timerCallback() override   // the play heads (the waveform of the Edit screen is hidden: it is asked to look anyway)
    {
        if (! isShowing()) return;
        const int before = wave.headCount();
        wave.pollHeadsNow();
        if (before > 0 || wave.headCount() > 0) repaint();
    }
    juce::Rectangle<int> plot() const { return getLocalBounds().reduced (12, 0).withTrimmedTop (34).withTrimmedBottom (10); }
    const Instrument* inst() const { return wave.instrument >= 0 && wave.instrument < (int) song.instruments.size() && song.instruments[(size_t) wave.instrument].type == Instrument::Sampler ? &song.instruments[(size_t) wave.instrument] : nullptr; }
    Instrument* instW() { return const_cast<Instrument*> (inst()); }
    int posAt (float x) const
    {
        const auto* in = inst();
        const auto pr = plot();
        const int len = in != nullptr ? in->sample.getNumSamples() : 0;
        return juce::jlimit (0, len, (int) std::lround ((double) (x - (float) pr.getX()) / juce::jmax (1, pr.getWidth()) * len));
    }
    int hit (float x) const   // the end within 7 px of x, or -1
    {
        const auto* in = inst();
        if (in == nullptr || in->loopEnd <= in->loopStart) return -1;
        const auto pr = plot();
        const int len = in->sample.getNumSamples();
        const float xs = (float) pr.getX() + (float) in->loopStart / (float) len * (float) pr.getWidth(), xe = (float) pr.getX() + (float) in->loopEnd / (float) len * (float) pr.getWidth();
        const float ds = std::abs (x - xs), de = std::abs (x - xe);
        if (juce::jmin (ds, de) > 7.0f) return -1;
        return ds < de ? 0 : 1;
    }
    Song& song;
    WaveDisplay& wave;
    WaveOutline outline;
    int drag = -1, hover = -1, anchor = 0;
    bool making = false;
};

// The seam up close: the end of the loop at the left of the middle, its start at the right, as the sampler plays them one after the other. A dashed line
// is the jump without crossfade, the accent line is what plays (with the crossfade). The wheel zooms.
class SeamView : public juce::Component
{
public:
    SeamView (Song& s, WaveDisplay& w) : song (s), wave (w) {}
    float pxPerSample = 3.0f;
    // the jump at the seam (0 = seamless, 2 = from full up to full down) as it plays now, and without the crossfade
    static void jumps (const Instrument& in, float& now, float& plain, float& rough)
    {
        now = plain = rough = 0.0f;
        const int len = in.sample.getNumSamples();
        if (in.loopEnd <= in.loopStart || in.loopEnd > len || in.loopStart < 0 || len < 2) return;
        auto v = [&] (int i) { i = juce::jlimit (0, len - 1, i); float t = 0.0f; const int nc = in.sample.getNumChannels(); for (int c = 0; c < nc; ++c) t += in.sample.getSample (c, i); return t / (float) juce::jmax (1, nc); };
        const int e = in.loopEnd, st = in.loopStart;
        for (int k = 2; k < 66; ++k) rough += std::abs (v (e - k) - 2.0f * v (e - k - 1) + v (e - k - 2)) / 64.0f;   // (how much the wave bends anyway, sample to sample)
        if (in.loopMode == 0)
        {
            plain = std::abs (v (st) - v (e - 1) - (v (e - 1) - v (e - 2)));   // the step at the jump, minus the step the wave was already making
            now = xfFrames (in) > 0.0 ? std::abs (v (st) - v (st - 1) - (v (st - 1) - v (st - 2))) : plain;   // (with the crossfade the end has become what lies before the start)
        }
        else now = plain = 0.0f;   // (ping-pong and backward turn round: no jump, only a bend)
    }
    static int seamLevel (float jump, float rough) { return jump <= juce::jmax (0.01f, 3.0f * rough) ? 0 : jump <= juce::jmax (0.05f, 8.0f * rough) ? 1 : 2; }   // 0 seamless, 1 small, 2 a click
    static double xfFrames (const Instrument& in)
    {
        if (in.loopMode != 0 || in.loopXfade <= 0.0f || in.sampleRate <= 0.0 || in.loopEnd <= in.loopStart) return 0.0;
        return juce::jmin ((double) in.loopXfade * 0.001 * in.sampleRate, (double) in.loopStart, (in.loopEnd - in.loopStart) * 0.5);
    }
    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour (synfx::lcd()); g.fillRoundedRectangle (b, 8.0f);
        const auto* in = wave.instrument >= 0 && wave.instrument < (int) song.instruments.size() ? &song.instruments[(size_t) wave.instrument] : nullptr;
        const int w = getWidth(), h = getHeight();
        const float cx = (float) w * 0.5f;
        const bool looped = in != nullptr && in->type == Instrument::Sampler && in->loopEnd > in->loopStart && in->loopEnd <= in->sample.getNumSamples();
        juce::String sum = looped ? (in->loopMode == 0 ? "the end of the loop  <-  |  ->  its start, as they play one after the other" : in->loopMode == 1 ? "ping-pong: the loop turns round at its end and its start" : "backward: from the start of the loop it jumps back to its end")
                                  : juce::String ("no loop");
        screenTitle (g, 16, 10, "SEAM", sum + "   (" + juce::String (pxPerSample, pxPerSample < 1.0f ? 2 : 1) + " px a sample, wheel: zoom)");
        if (looped)
        {
            const auto pr = getLocalBounds().reduced (12, 0).withTrimmedTop (40).withTrimmedBottom (34);
            const float mid = (float) pr.getCentreY(), amp = (float) pr.getHeight() * 0.45f;
            const int len = in->sample.getNumSamples(), nc = in->sample.getNumChannels();
            auto v = [&] (double p) { const int i = juce::jlimit (0, len - 1, (int) std::floor (p)); const int j = juce::jmin (len - 1, i + 1); const float f = (float) (p - std::floor (p));
                                      float t = 0.0f; for (int c = 0; c < nc; ++c) t += in->sample.getSample (c, i) * (1.0f - f) + in->sample.getSample (c, j) * f; return t / (float) juce::jmax (1, nc); };
            g.setColour (synfx::scrLine()); g.fillRect ((float) pr.getX(), mid, (float) pr.getWidth(), 1.0f);
            for (float y = (float) pr.getY(); y < (float) pr.getBottom(); y += 7.0f) g.fillRect (cx - 0.5f, y, 1.0f, 4.0f);
            g.setColour (synfx::scrMuted()); g.setFont (uiFont (11.0f, true));
            g.drawText ("end of the loop", juce::Rectangle<float> (cx - 220.0f, (float) pr.getY(), 206.0f, 16.0f), juce::Justification::centredRight, false);
            g.drawText (in->loopMode == 1 ? "back from the end" : in->loopMode == 2 ? "start of the loop (from there: the end)" : "start of the loop", juce::Rectangle<float> (cx + 14.0f, (float) pr.getY(), 260.0f, 16.0f), juce::Justification::centredLeft, false);
            const double xf = xfFrames (*in), L = (double) (in->loopEnd - in->loopStart);
            const float half = (float) pr.getWidth() * 0.5f;
            // the source position for a point d samples from the seam (d < 0: before it, the end of the loop; d >= 0: after it)
            auto plainAt = [&] (double d) { if (d < 0.0) return v ((double) in->loopEnd + d); return in->loopMode == 0 ? v ((double) in->loopStart + d) : v ((double) in->loopEnd - 1.0 - d); };
            auto playsAt = [&] (double d)
            {
                if (d >= 0.0 || xf <= 0.0) return plainAt (d);
                const double p = (double) in->loopEnd + d;
                if (p <= (double) in->loopEnd - xf) return v (p);
                const double gph = juce::jlimit (0.0, 1.0, (p - ((double) in->loopEnd - xf)) / xf) * juce::MathConstants<double>::halfPi;
                return v (p) * (float) std::cos (gph) + v (p - L) * (float) std::sin (gph);
            };
            const int steps = juce::jmax (2, pr.getWidth());
            juce::Path pl, pn;
            for (int k = 0; k <= steps; ++k)
            {
                const float x = (float) pr.getX() + (float) k / (float) steps * (float) pr.getWidth();
                const double d = (double) (x - cx) / pxPerSample;
                const float yp = mid - plainAt (d) * amp, yn = mid - playsAt (d) * amp;
                if (k == 0) { pl.startNewSubPath (x, yp); pn.startNewSubPath (x, yn); } else { pl.lineTo (x, yp); pn.lineTo (x, yn); }
            }
            if (xf > 0.0)   // without the crossfade: dashed; the faded part of the end lit
            {
                juce::Path dashed; const float dl[] = { 4.0f, 4.0f };
                juce::PathStrokeType (1.2f).createDashedStroke (dashed, pl, dl, 2);
                g.setColour (synfx::scrMuted().withAlpha (0.8f)); g.fillPath (dashed);
                const float xa = juce::jmax ((float) pr.getX(), cx - (float) xf * pxPerSample);
                g.setColour (synfx::modColour().withAlpha (0.12f)); g.fillRect (xa, (float) pr.getY(), cx - xa, (float) pr.getHeight());
            }
            g.setColour (synfx::accent (0).b);
            g.strokePath (pn, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            if (pxPerSample >= 5.0f)   // close up: the samples as points
                for (float x = cx - std::floor (half / pxPerSample) * pxPerSample; x <= (float) pr.getRight(); x += pxPerSample)
                    if (x >= (float) pr.getX()) { const float y = mid - playsAt ((double) (x - cx) / pxPerSample) * amp; g.fillEllipse (x - 2.0f, y - 2.0f, 4.0f, 4.0f); }
            float now, plain, rough;
            jumps (*in, now, plain, rough);
            const int level = seamLevel (now, rough), levelPlain = seamLevel (plain, rough);
            const juce::String verdict = in->loopMode != 0 ? "It turns round: no jump at the seam."
                                       : level == 0 ? "Seamless: no click at the seam." : level == 1 ? "A small jump at the seam: a soft click is possible." : "A jump at the seam: it clicks. Try Find best loop, a crossfade or zero crossings.";
            g.setColour (level == 2 && in->loopMode == 0 ? juce::Colour (0xffff6b7f) : synfx::lcdInk()); g.setFont (uiFont (12.5f, true));
            g.drawText (verdict + (xf > 0.0 && levelPlain > 0 ? "  (without the crossfade it would " + juce::String (levelPlain == 2 ? "click" : "jump a little") + ")" : juce::String()),
                        juce::Rectangle<int> (16, h - 30, w - 32, 22), juce::Justification::centredLeft, true);
        }
        g.setColour (synfx::scrLine()); g.drawRoundedRectangle (b.reduced (0.5f), 8.0f, 1.0f);
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& d) override
    {
        pxPerSample = juce::jlimit (0.05f, 16.0f, pxPerSample * std::exp (d.deltaY * 2.0f));
        repaint();
    }
    void mouseDoubleClick (const juce::MouseEvent&) override { pxPerSample = 3.0f; repaint(); }
private:
    Song& song;
    WaveDisplay& wave;
};

// The pitch of a sample (YIN, 0.3.216): about 0.1 s of the loudest part after the start point and its attack. hz: the fundamental, clarity: 0..1 (1 = a pure
// tone). False when there is no clear pitch (noise, a drum, silence) or the sample is too short.
inline bool detectPitchHz (const juce::AudioBuffer<float>& b, double rate, int from, double& hz, float& clarity)
{
    hz = 0.0; clarity = 0.0f;
    const int len = b.getNumSamples(), nc = b.getNumChannels();
    if (len < 512 || nc < 1 || rate <= 0.0) return false;
    from = juce::jlimit (0, len - 1, from);
    const int maxTau = juce::jmin ((int) (rate / 40.0), (len - from) / 3);
    const int minTau = juce::jmax (2, (int) (rate / 2500.0));
    if (maxTau <= minTau + 4) return false;
    const int W = juce::jmin (len - from, juce::jmax ((int) (0.1 * rate), 2 * maxTau) + maxTau);
    auto mono = [&] (int i) { float t = 0.0f; for (int c = 0; c < nc; ++c) t += b.getSample (c, i); return t / (float) nc; };
    // where: the loudest stretch after the attack, in steps of a quarter window, within the first 70 % of what plays
    const int s0 = juce::jlimit (from, juce::jmax (from, len - W), from + (int) (0.03 * rate));
    const int s1 = juce::jlimit (s0, juce::jmax (s0, len - W), from + (int) ((len - from) * 0.7));
    int best = s0; double bestE = -1.0;
    for (int s = s0; s <= s1; s += juce::jmax (1, W / 4))
    {
        double e = 0.0;
        for (int i = s; i < s + W; i += 4) { const float v = mono (i); e += (double) v * v; }
        if (e > bestE) { bestE = e; best = s; }
    }
    if (bestE < 1.0e-9 * W) return false;   // (silence)
    std::vector<float> x ((size_t) W);
    for (int i = 0; i < W; ++i) x[(size_t) i] = mono (best + i);
    const int N = W - maxTau;
    std::vector<double> d ((size_t) maxTau + 1, 0.0), cm ((size_t) maxTau + 1, 1.0);
    for (int tau = 1; tau <= maxTau; ++tau)
    {
        double s = 0.0;
        for (int j = 0; j < N; ++j) { const double q = (double) x[(size_t) j] - (double) x[(size_t) (j + tau)]; s += q * q; }
        d[(size_t) tau] = s;
    }
    double run = 0.0;   // the cumulative mean normalised difference
    for (int tau = 1; tau <= maxTau; ++tau) { run += d[(size_t) tau]; cm[(size_t) tau] = run > 0.0 ? d[(size_t) tau] * tau / run : 1.0; }
    int tau = -1;
    for (int t = minTau; t < maxTau; ++t)
        if (cm[(size_t) t] < 0.15) { while (t + 1 < maxTau && cm[(size_t) t + 1] < cm[(size_t) t]) ++t; tau = t; break; }
    if (tau < 0)   // no dip below the threshold: the deepest one, if it is clear enough
    {
        int m = minTau;
        for (int t = minTau; t < maxTau; ++t) if (cm[(size_t) t] < cm[(size_t) m]) m = t;
        if (cm[(size_t) m] > 0.35) return false;
        tau = m;
    }
    double ft = tau;
    if (tau > 1 && tau + 1 <= maxTau)   // between the samples: a parabola through the dip
    {
        const double a = cm[(size_t) tau - 1], c0 = cm[(size_t) tau], c = cm[(size_t) tau + 1], den = a - 2.0 * c0 + c;
        if (std::abs (den) > 1.0e-12) ft = tau + 0.5 * (a - c) / den;
    }
    hz = rate / ft;
    clarity = (float) juce::jlimit (0.0, 1.0, 1.0 - cm[(size_t) tau]);
    return hz > 20.0 && hz < 5000.0;
}

// One note of the sampler as it sounds at the root key (0.3.216): what the engine reads, step by step, times the envelope. Loops (with their direction and
// "keep looping") and the start point are followed; the tempo sync and Keep length are not (the picture is of the plain sampler).
struct EnvNoteSim
{
    std::vector<float> lo, hi, rawLo, rawHi;   // per column: the note (sample x envelope), the sample alone
    double ranOut = -1.0;                      // seconds: where the sample ran out while the note still sounded (-1: it did not)
    double soundEnd = 0.0;                     // seconds: where the note is silent (the release is over, or the sample ran out)

    // the level of the amplifier envelope at time t (seconds) of a note let go at `off`, as the engine counts it (with the curves of the slopes)
    static float envAt (const Instrument& in, double t, double off)
    {
        const bool curves = in.envCurveA != 0.0f || in.envCurveD != 0.0f || in.envCurveR != 0.0f;
        auto pre = [&] (double u, int& st) -> float
        {
            if (in.attack > 0.0f && u < in.attack) { st = 0; return (float) (u / in.attack); }
            u -= juce::jmax (0.0f, in.attack);
            const double dt = juce::jmax (0.001, (double) in.decay);
            if (u < dt) { st = 1; return (float) (1.0 - (1.0 - in.sustain) * u / dt); }
            st = 2; return in.sustain;
        };
        auto heard = [&] (int st, float lv) -> float
        {
            if (! curves) return lv;
            if (st == 0) return Instrument::envBend (juce::jmin (1.0f, lv), in.envCurveA);
            if (st == 1) { const float span = 1.0f - in.sustain; return span < 1.0e-4f ? lv : in.sustain + span * Instrument::envBend ((lv - in.sustain) / span, in.envCurveD); }
            return lv;
        };
        int st = 0;
        if (t < off) { const float lv = pre (t, st); return heard (st, lv); }
        const float lv = pre (off, st), h = heard (st, lv);
        const double x = 1.0 - (t - off) / juce::jmax (0.002, (double) in.release);
        if (x <= 0.0) return 0.0f;
        return h * (curves ? Instrument::envBend ((float) x, in.envCurveR) : (float) x);
    }

    void run (const Instrument& in, double noteLen, double total, int cols)
    {
        lo.assign ((size_t) juce::jmax (1, cols), 0.0f); hi = lo; rawLo = lo; rawHi = lo;
        ranOut = -1.0; soundEnd = 0.0;
        const int len = in.sample.getNumSamples(), nc = in.sample.getNumChannels();
        const double rate = in.sampleRate > 0.0 ? in.sampleRate : 44100.0;
        if (len < 2 || cols < 1 || total <= 0.0) return;
        const double T = total * rate, fpc = T / cols, stride = juce::jmax (1.0, fpc / 24.0);
        const double step = std::exp2 ((double) in.smpFine / 1200.0) * stride;
        const int lpS = in.loopStart, lpE = in.loopEnd, mode = juce::jlimit (0, 2, in.loopMode);
        const double L = (double) (lpE - lpS), relEnd = noteLen + juce::jmax (0.002, (double) in.release);
        double pos = juce::jlimit (0.0, (double) (len - 2), (double) in.smpStart);
        int dir = 1;
        soundEnd = juce::jmin (total, relEnd);
        for (double k = 0.0; k < T; k += stride)
        {
            const double t = k / rate;
            if (t >= relEnd) { soundEnd = relEnd; break; }
            const bool looping = lpE > lpS && L > 0.0 && (t < noteLen || in.loopInRel);
            if (! looping && dir < 0) dir = 1;
            if (looping)
            {
                if (mode == 0) { if (pos >= lpE) pos -= L * std::floor ((pos - lpS) / L); }
                else if (dir > 0 && pos >= lpE) { pos = juce::jmax ((double) lpS, (double) lpE - 1.0 - std::fmod (pos - lpE, L)); dir = -1; }
                else if (dir < 0 && pos <= lpS)
                {
                    if (mode == 1) { pos = juce::jmin ((double) lpE - 1.0, lpS + std::fmod (lpS - pos, L)); dir = 1; }
                    else pos = juce::jmax ((double) lpS, (double) lpE - 1.0 - std::fmod (lpS - pos, L));
                }
            }
            const int ip = (int) pos;
            if (ip < 0 || ip >= len || (ip + 1 >= len && ! looping)) { ranOut = t; soundEnd = t; break; }   // (as the engine: a loop to the very end goes on)
            float v = 0.0f;
            for (int c = 0; c < nc; ++c) v += in.sample.getSample (c, ip);
            v /= (float) nc;
            const float e = envAt (in, t, noteLen), n = v * e;
            const size_t col = (size_t) juce::jlimit (0, cols - 1, (int) (k / fpc));
            lo[col] = juce::jmin (lo[col], n); hi[col] = juce::jmax (hi[col], n);
            rawLo[col] = juce::jmin (rawLo[col], v); rawHi[col] = juce::jmax (rawHi[col], v);
            pos += step * (double) dir;
        }
    }
};

// The note picture of the Envelope screen (0.3.216): the sample times the envelope over the time of one note, the envelope line with its points as handles
// (attack; decay and sustain; release), the dashed line where the note is let go (drag it: it changes only the picture), and under it the sample: the start
// point (a handle), how much later the softest note starts, the loop, and where the sample ends.
class EnvNoteView : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    EnvNoteView (Song& s, WaveDisplay& w) : song (s), wave (w) {}
    std::function<void()> onChanged;   // a point or the start point moved (the dials follow)
    double noteLen = 1.0;              // seconds the note is held in the picture
    void playFrom() { playT0 = juce::Time::getMillisecondCounterHiRes(); playing = true; startTimerHz (40); }
    const EnvNoteSim& sim() const { return note; }
    double shownTotal() const { return dragTotal > 0.0 ? dragTotal : totalFor (inst()); }

    double totalFor (const Instrument* in) const   // the time the picture spans: the note and its release, and a little room after them
    {
        if (in == nullptr) return 1.0;
        return juce::jmax (0.25, (noteLen + juce::jmax (0.002, (double) in->release)) * 1.12);
    }

    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour (synfx::lcd()); g.fillRoundedRectangle (b, 8.0f);
        const auto* in = inst();
        const juce::String dot (juce::CharPointer_UTF8 ("  \xc2\xb7  "));
        if (in == nullptr || in->sample.getNumSamples() < 2)
        {
            screenTitle (g, 16, 10, "NOTE", {});
            g.setColour (synfx::scrMuted()); g.setFont (uiFont (13.0f));
            g.drawText ("No sample yet", getLocalBounds(), juce::Justification::centred, false);
            g.setColour (synfx::scrLine()); g.drawRoundedRectangle (b.reduced (0.5f), 8.0f, 1.0f);
            return;
        }
        const double total = shownTotal(), rate = in->sampleRate > 0.0 ? in->sampleRate : 44100.0;
        const auto pr = plot();
        note.run (*in, noteLen, total, pr.getWidth());
        juce::String sum = "a note of " + secText (noteLen) + " at " + noteName (in->rootNote) + dot + "sample x envelope";
        if (note.ranOut >= 0.0 && note.ranOut < noteLen + in->release) sum += dot + "the sample ends at " + secText (note.ranOut) + (note.ranOut < noteLen ? ", before the note is let go" : ", before the release is over");
        screenTitle (g, 16, 10, "NOTE", sum);
        const float mid = (float) pr.getCentreY(), amp = (float) pr.getHeight() * 0.46f;
        // the time grid: a line every tenth of a second (or so), the labels under the picture
        const double gridStep = niceStep (total / juce::jmax (1.0, pr.getWidth() / 70.0));
        g.setFont (uiFont (10.5f, true));
        for (int k = 0; k * gridStep <= total + 1.0e-9; ++k)
        {
            const float x = tx (k * gridStep);
            const bool major = k % 5 == 0;
            g.setColour (synfx::scrLine().withAlpha (major ? 0.95f : 0.45f));
            g.fillRect (juce::roundToInt (x), pr.getY(), 1, pr.getHeight());
            if (major || gridStep * 5.0 * pr.getWidth() / total > 300.0)
            {
                g.setColour (synfx::scrMuted());
                g.drawText (secText (k * gridStep), juce::roundToInt (x) + 4, pr.getBottom() + 3, 70, 14, juce::Justification::centredLeft, false);
            }
        }
        const auto acc = synfx::accent (0).b;
        // the sample alone, faint; the note in the accent
        // (every column with the range of its two neighbours: a tone whose cycle spans about two columns showed only half a cycle per column, in stripes)
        auto column = [&] (const std::vector<float>& lo, const std::vector<float>& hi, juce::Colour c, bool skipSilent)
        {
            g.setColour (c);
            const int n = (int) lo.size();
            for (int x = 0; x < n; ++x)
            {
                if (skipSilent && hi[(size_t) x] <= lo[(size_t) x]) continue;
                float l = lo[(size_t) x], h = hi[(size_t) x];
                for (int k : { x - 1, x + 1 })
                    if (k >= 0 && k < n && hi[(size_t) k] > lo[(size_t) k]) { l = juce::jmin (l, lo[(size_t) k]); h = juce::jmax (h, hi[(size_t) k]); }
                g.drawVerticalLine (pr.getX() + x, mid - h * amp, mid - l * amp + 1.0f);
            }
        };
        column (note.rawLo, note.rawHi, synfx::lcdInk().withAlpha (0.13f), true);
        column (note.lo, note.hi, acc, false);
        // where the sample runs out
        if (note.ranOut >= 0.0)
        {
            const float x = tx (note.ranOut);
            g.setColour (synfx::scrMuted());
            for (float y = (float) pr.getY(); y < (float) pr.getBottom(); y += 6.0f) g.fillRect (x - 0.5f, y, 1.0f, 3.0f);
            g.setFont (uiFont (10.5f, true));
            g.drawText ("SAMPLE ENDS", juce::roundToInt (x) - 90, pr.getBottom() - 18, 86, 14, juce::Justification::centredRight, false);
        }
        // the envelope line and its points
        juce::Path env;
        for (int x = 0; x <= pr.getWidth(); x += 2)
        {
            const double t = (double) x / pr.getWidth() * total;
            const float y = mid - EnvNoteSim::envAt (*in, t, noteLen) * amp;
            if (x == 0) env.startNewSubPath ((float) pr.getX(), y); else env.lineTo ((float) (pr.getX() + x), y);
        }
        g.setColour (synfx::lcdInk()); g.strokePath (env, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        // the note-off line
        {
            const float x = tx (noteLen);
            const bool on = drag == 2 || hover == 2;
            g.setColour (synfx::lcdInk().withAlpha (on ? 1.0f : 0.75f));
            for (float y = (float) pr.getY() - 4.0f; y < (float) pr.getBottom(); y += 8.0f) g.fillRect (x - (on ? 1.0f : 0.5f), y, on ? 2.0f : 1.0f, 4.0f);
            g.setFont (uiFont (10.5f, true));
            g.drawText ("LET GO  " + secText (noteLen), juce::roundToInt (x) + 6, pr.getY() + 2, 120, 14, juce::Justification::centredLeft, false);
        }
        g.setFont (uiFont (11.0f, true));
        for (int k = 0; k < 4; ++k)
        {
            if (k == 2) continue;   // (the note-off is the dashed line)
            const auto p = point (*in, k);
            const bool on = drag == k || hover == k;
            g.setColour (synfx::lcdInk()); g.fillEllipse (p.x - (on ? 7.0f : 5.5f), p.y - (on ? 7.0f : 5.5f), on ? 14.0f : 11.0f, on ? 14.0f : 11.0f);
            g.setColour (acc); g.fillEllipse (p.x - 3.0f, p.y - 3.0f, 6.0f, 6.0f);
            juce::String t;
            if (k == 0) t = "A " + msText (in->attack);
            else if (k == 1) t = "D " + msText (in->decay) + "   S " + juce::String (juce::roundToInt (in->sustain * 100.0f)) + " %";
            else t = "R " + msText (in->release);
            g.setColour (synfx::lcdInk());
            const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), t) + 4.0f;
            float lx = p.x + 9.0f, ly = p.y - 20.0f;
            if (k == 3) ly = p.y - 22.0f;
            if (lx + tw > (float) pr.getRight()) lx = p.x - 9.0f - tw;
            if (ly < (float) pr.getY()) ly = p.y + 8.0f;
            g.drawText (t, juce::Rectangle<float> (lx, ly, tw, 14.0f), juce::Justification::centredLeft, false);
        }
        // the play line (Play the note)
        if (playing)
        {
            const double el = (juce::Time::getMillisecondCounterHiRes() - playT0) * 0.001;
            if (el <= total) { g.setColour (juce::Colours::white); g.fillRect (tx (el) - 1.0f, (float) pr.getY(), 2.0f, (float) pr.getHeight()); }
        }
        paintSampleBar (g, *in, rate, total);
        g.setColour (synfx::scrLine()); g.drawRoundedRectangle (b.reduced (0.5f), 8.0f, 1.0f);
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int h = hit (e.position);
        if (h != hover) { hover = h; repaint(); }
        setMouseCursor (h == 1 ? juce::MouseCursor::DraggingHandCursor : h >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
    }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        drag = hit (e.position);
        if (drag < 0) return;
        dragTotal = shownTotal();   // (the time scale stays put while a point is dragged)
        mouseDrag (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (drag < 0) return;
        const double t = tAt (e.position.x);
        if (drag == 2) { noteLen = juce::jlimit (0.02, 30.0, t); repaint(); if (onChanged) onChanged(); return; }
        {
            const juce::ScopedLock sl (song.lock);
            auto* in = instW();
            if (in == nullptr) return;
            const auto pr = plot();
            if (drag == 0) in->attack = (float) juce::jlimit (0.0, 2.0, t);
            else if (drag == 1)
            {
                in->decay = (float) juce::jlimit (0.001, 2.0, t - in->attack);
                in->sustain = (float) juce::jlimit (0.0, 1.0, std::round (((double) pr.getCentreY() - e.position.y) / (pr.getHeight() * 0.46) * 100.0) / 100.0);
            }
            else if (drag == 3) in->release = (float) juce::jlimit (0.002, 4.0, t - noteLen);
            else if (drag == 4)
            {
                const int len = in->sample.getNumSamples();
                const double rate = in->sampleRate > 0.0 ? in->sampleRate : 44100.0;
                in->smpStart = juce::jlimit (0, juce::jmax (0, len - 2), (int) std::lround (t * rate));
            }
        }
        repaint();
        if (onChanged) onChanged();
    }
    void mouseUp (const juce::MouseEvent&) override { drag = -1; dragTotal = 0.0; repaint(); }
    void mouseDoubleClick (const juce::MouseEvent& e) override   // the start point back to the start of the sample
    {
        if (hit (e.position) != 4) return;
        { const juce::ScopedLock sl (song.lock); if (auto* in = instW()) in->smpStart = 0; }
        repaint();
        if (onChanged) onChanged();
    }

private:
    void timerCallback() override
    {
        const double el = (juce::Time::getMillisecondCounterHiRes() - playT0) * 0.001;
        if (el > shownTotal() + 0.1) { playing = false; stopTimer(); }
        repaint (plot().expanded (2));
    }
    static juce::String secText (double s) { return juce::String (s, s < 10.0 ? 2 : 1) + " s"; }
    static juce::String msText (float s) { return s < 1.0f ? juce::String (juce::roundToInt (s * 1000.0f)) + " ms" : juce::String (s, 2) + " s"; }
    static double niceStep (double raw)
    {
        static const double steps[] = { 0.005, 0.01, 0.02, 0.05, 0.1, 0.2, 0.5, 1.0, 2.0, 5.0, 10.0 };
        for (double s : steps) if (s >= raw) return s;
        return 10.0;
    }
    juce::Rectangle<int> plot() const { return getLocalBounds().reduced (16, 0).withTrimmedTop (40).withTrimmedBottom (96); }
    juce::Rectangle<int> bar() const { const auto pr = plot(); return { pr.getX(), pr.getBottom() + 46, pr.getWidth(), 14 }; }
    float tx (double t) const { const auto pr = plot(); return (float) pr.getX() + (float) (t / shownTotal() * pr.getWidth()); }
    double tAt (float x) const { const auto pr = plot(); return juce::jmax (0.0, (double) (x - (float) pr.getX()) / juce::jmax (1, pr.getWidth()) * shownTotal()); }
    juce::Point<float> point (const Instrument& in, int k) const   // 0 attack, 1 decay / sustain, 2 note-off, 3 release end, 4 the start point (on the bar)
    {
        const auto pr = plot();
        const float mid = (float) pr.getCentreY(), amp = (float) pr.getHeight() * 0.46f;
        const double rate = in.sampleRate > 0.0 ? in.sampleRate : 44100.0;
        switch (k)
        {
            case 0: return { tx (in.attack), mid - EnvNoteSim::envAt (in, in.attack, noteLen + 1.0e9) * amp };
            case 1: return { tx (in.attack + in.decay), mid - in.sustain * amp };
            case 2: return { tx (noteLen), (float) pr.getY() + 8.0f };
            case 3: return { tx (noteLen + in.release), mid };
            default: return { tx (in.smpStart / rate), (float) bar().getCentreY() };
        }
    }
    int hit (juce::Point<float> p) const
    {
        const auto* in = inst();
        if (in == nullptr || in->sample.getNumSamples() < 2) return -1;
        const auto bb = bar();
        if (p.y >= (float) bb.getY() - 10.0f && p.y <= (float) bb.getBottom() + 10.0f)
            return std::abs (p.x - point (*in, 4).x) <= 8.0f ? 4 : -1;
        int best = -1; float bd = 10.0f;
        for (int k : { 3, 1, 0 })   // (the points first: at a short attack they sit on top of each other, the later one wins)
        {
            const auto q = point (*in, k);
            const float d = q.getDistanceFrom (p);
            if (d < bd) { bd = d; best = k; }
        }
        if (best >= 0) return best;
        const auto pr = plot();
        if (std::abs (p.x - tx (noteLen)) <= 6.0f && p.y >= (float) pr.getY() - 6.0f && p.y <= (float) pr.getBottom()) return 2;
        return -1;
    }
    // the sample under the picture, on the same scale: the part before the start point dimmed, the start point, the late start of soft notes, the loop, the end
    void paintSampleBar (juce::Graphics& g, const Instrument& in, double rate, double total)
    {
        const auto bb = bar();
        const int len = in.sample.getNumSamples();
        const double lenS = len / rate;
        const float x0 = (float) bb.getX(), xEnd = juce::jmin ((float) bb.getRight(), tx (lenS));
        const float xs = tx (in.smpStart / rate);
        const auto acc = synfx::accent (0).b;
        g.setColour (synfx::scrMuted()); g.setFont (uiFont (10.0f, true).withExtraKerningFactor (0.12f));
        g.drawText ("SAMPLE", bb.getX(), bb.getY() - 17, 80, 14, juce::Justification::centredLeft, false);
        g.setColour (synfx::scrLine()); g.fillRoundedRectangle (x0, (float) bb.getY(), (float) bb.getWidth(), (float) bb.getHeight(), 3.0f);
        g.setColour (acc.withAlpha (0.3f)); g.fillRect (x0, (float) bb.getY(), juce::jmax (0.0f, juce::jmin (xs, xEnd) - x0), (float) bb.getHeight());
        g.setColour (acc.withAlpha (0.85f)); g.fillRect (xs, (float) bb.getY(), juce::jmax (0.0f, xEnd - xs), (float) bb.getHeight());
        if (in.loopEnd > in.loopStart)
        {
            const float la = tx (in.loopStart / rate), lb = juce::jmin ((float) bb.getRight(), tx (in.loopEnd / rate));
            if (la < (float) bb.getRight())
            {
                g.setColour (synfx::modColour()); g.fillRect (la, (float) bb.getBottom() + 2.0f, juce::jmax (2.0f, lb - la), 3.0f);
            }
        }
        if (in.smpVelStart > 0.0f)   // how much later the softest note starts: a hatched stretch after the start point
        {
            const float xv = juce::jmin ((float) bb.getRight(), tx (in.smpStart / rate + in.smpVelStart * 0.001));
            g.saveState();
            g.reduceClipRegion (juce::Rectangle<float> (xs, (float) bb.getY(), juce::jmax (0.0f, xv - xs), (float) bb.getHeight()).toNearestInt());
            g.setColour (synfx::lcd().withAlpha (0.55f));
            for (float x = xs - 14.0f; x < xv; x += 5.0f) g.drawLine (x, (float) bb.getBottom(), x + 14.0f, (float) bb.getY(), 1.4f);
            g.restoreState();
        }
        const bool on = drag == 4 || hover == 4;
        g.setColour (synfx::lcdInk()); g.fillRect (xs - (on ? 1.5f : 1.0f), (float) bb.getY() - 7.0f, on ? 3.0f : 2.0f, (float) bb.getHeight() + 14.0f);
        g.setFont (uiFont (11.0f, true)); g.setColour (synfx::scrMuted());
        juce::String left = "START " + msText ((float) (in.smpStart / rate));
        if (in.smpVelStart > 0.0f) left += "   soft notes up to " + msText (in.smpVelStart * 0.001f) + " later";
        g.drawText (left, juce::roundToInt (xs) + 6, bb.getBottom() + 8, 420, 14, juce::Justification::centredLeft, false);
        const juce::String right = lenS > total ? "the sample goes on to " + secText (lenS) + "  >" : "the sample: " + secText (lenS);
        g.drawText (right, bb.getRight() - 260, bb.getBottom() + 8, 260, 14, juce::Justification::centredRight, false);
    }
    const Instrument* inst() const { return wave.instrument >= 0 && wave.instrument < (int) song.instruments.size() && song.instruments[(size_t) wave.instrument].type == Instrument::Sampler ? &song.instruments[(size_t) wave.instrument] : nullptr; }
    Instrument* instW() { return const_cast<Instrument*> (inst()); }
    Song& song;
    WaveDisplay& wave;
    EnvNoteSim note;
    int drag = -1, hover = -1;
    double dragTotal = 0.0, playT0 = 0.0;
    bool playing = false;
};

// The row sliders of the Envelope screen (0.3.216): a flat track in the well colour, the part that is set in the accent (from the middle when the range goes
// below and above zero), a round thumb.
struct EnvRowLook : public synfx::SynLook
{
    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider::SliderStyle st, juce::Slider& s) override
    {
        if (st != juce::Slider::LinearHorizontal) { synfx::SynLook::drawLinearSlider (g, x, y, w, h, pos, a0, a1, st, s); return; }
        const auto& pl = synfx::pal();
        const float a = s.isEnabled() ? 1.0f : 0.4f;
        const float cy = (float) y + (float) h * 0.5f, l = (float) x + 2.0f, r = (float) (x + w) - 2.0f;
        g.setColour (pl.well.withMultipliedAlpha (a)); g.fillRoundedRectangle (l, cy - 2.5f, r - l, 5.0f, 2.5f);
        const bool bip = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
        const float from = bip ? (float) s.getPositionOfValue (0.0) : l;
        g.setColour (pl.accent.withMultipliedAlpha (a)); g.fillRoundedRectangle (juce::jmin (from, pos), cy - 2.5f, std::abs (pos - from), 5.0f, 2.5f);
        if (bip) { g.setColour (pl.muted.withMultipliedAlpha (a)); g.fillRect (from - 0.5f, cy - 5.0f, 1.0f, 10.0f); }
        g.setColour (pl.body.withMultipliedAlpha (a)); g.fillEllipse (pos - 8.0f, cy - 8.0f, 16.0f, 16.0f);
        g.setColour (pl.accent.withMultipliedAlpha (a)); g.fillEllipse (pos - 5.5f, cy - 5.5f, 11.0f, 11.0f);
    }
};

// The small bar of actions that floats over a selection (the most used edits of a range, one click away).
class SampleSelBar : public juce::Component
{
public:
    std::vector<std::unique_ptr<ToolPill>> pills;
    ToolPill& add (const juce::String& name, ToolPill::Icon ic, const juce::String& tip, std::function<void()> fn)
    {
        auto p = std::make_unique<ToolPill> (name, ic);
        p->flat = true; p->setTooltip (tip); p->onClick = std::move (fn);
        addAndMakeVisible (*p);
        pills.push_back (std::move (p));
        return *pills.back();
    }
    int layoutWidth() const { int x = 4; for (auto& p : pills) if (p->isVisible()) x += p->preferredWidth() + 2; return x + 2; }
    void resized() override
    {
        int x = 4;
        for (auto& p : pills) if (p->isVisible()) { const int pw = p->preferredWidth(); p->setBounds (x, 3, pw, getHeight() - 6); x += pw + 2; }
    }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.35f)); g.drawRoundedRectangle (r.expanded (0.5f), 10.0f, 2.0f);
        g.setColour (synfx::body()); g.fillRoundedRectangle (r, 9.0f);
        g.setColour (synfx::pal().outline); g.drawRoundedRectangle (r.reduced (0.5f), 9.0f, 1.0f);
    }
};

// ---- 0.3.217: the Slices screen. The slices on the whole sample: the key of every slice above it, the lines between them (drag one to move it,
// double-click a line to wipe it, double-click elsewhere to add one), a click in a slice plays it; the slice that plays lights up.
class SliceView : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    SliceView (Song& s, WaveDisplay& w) : song (s), wave (w) { setWantsKeyboardFocus (false); startTimerHz (30); }
    std::function<void()> onBegin;            // before a change (an undo step)
    std::function<void()> onChanged;         // a line moved, or a slice was added or wiped
    std::function<void (int)> onPlay;        // play slice i (held until onStop)
    std::function<void()> onStop;
    std::function<int (int)> snap;           // where a line lands (a zero crossing, or where it is)
    std::function<juce::String()> summary;   // the line after the title
    std::function<int()> lit;                // the slice that plays now (-1: none)
    std::function<void()> onLitChanged;      // (the pads light the same slice)
    void invalidate() { outline.invalidate(); repaint(); }

    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour (synfx::lcd()); g.fillRoundedRectangle (b, 8.0f);
        screenTitle (g, 16, 10, "SLICES", summary ? summary() : juce::String());
        const auto* in = inst();
        if (in == nullptr || in->sample.getNumSamples() < 2)
        {
            g.setColour (synfx::scrMuted()); g.setFont (uiFont (13.0f));
            g.drawText ("No sample yet", getLocalBounds(), juce::Justification::centred, false);
            g.setColour (synfx::scrLine()); g.drawRoundedRectangle (b.reduced (0.5f), 8.0f, 1.0f);
            return;
        }
        const int len = in->sample.getNumSamples();
        const auto pr = plot();
        outline.build (*in, wave.instrument, pr.getWidth());
        const auto& sl = in->slices;
        const int n = (int) sl.size(), on = lit ? lit() : -1;
        const auto acc = synfx::accent (0).b, ink = synfx::lcdInk();
        auto xs = [&] (int i) { return i >= n ? (float) pr.getRight() : sx (sl[(size_t) i], len, pr); };
        for (int i = 0; i < n; ++i)   // every other slice a shade lighter; the one that plays in the accent
        {
            const float a = xs (i), e = xs (i + 1);
            if (i == on) { g.setColour (acc.withAlpha (0.2f)); g.fillRect (a, (float) pr.getY(), e - a, (float) pr.getHeight()); }
            else if (i % 2 == 1) { g.setColour (ink.withAlpha (0.05f)); g.fillRect (a, (float) pr.getY(), e - a, (float) pr.getHeight()); }
        }
        const float mid = (float) pr.getCentreY(), amp = (float) pr.getHeight() * 0.46f;
        g.setColour (n > 0 ? acc : acc.withAlpha (0.6f));
        for (int x = 0; x < (int) outline.lo.size(); ++x)
            g.drawVerticalLine (pr.getX() + x, mid - outline.hi[(size_t) x] * amp, mid - outline.lo[(size_t) x] * amp + 1.0f);
        if (n == 0)
        {
            g.setColour (synfx::scrMuted()); g.setFont (uiFont (13.0f));
            g.drawText ("No slices yet  -  click a method in the panel (it slices at once), or double-click the picture to add one", pr.reduced (20, 0).withHeight (22), juce::Justification::centred, true);
        }
        // the lines and the keys above them (a key is left out where the slices are too close for it)
        g.setFont (uiFont (10.0f, true));
        float lastTab = -1.0e9f;
        for (int i = 0; i < n; ++i)
        {
            const float x = xs (i);
            const bool me = i == on, hot = i == drag || i == hover;
            g.setColour (me || hot ? ink : ink.withAlpha (0.5f));
            g.fillRect (x - (me || hot ? 1.0f : 0.5f), (float) pr.getY() - 18.0f, me || hot ? 2.0f : 1.0f, (float) pr.getHeight() + 18.0f);
            const juce::String key = noteName (in->rootNote + i);
            const float tw = 34.0f;
            if (x - lastTab < tw + 2.0f && ! me) continue;
            lastTab = x;
            const juce::Rectangle<float> tab (x, (float) pr.getY() - 20.0f, tw, 16.0f);
            g.setColour (me ? acc : synfx::scrLine()); g.fillRoundedRectangle (tab, 3.0f);
            g.setColour (me ? (acc.getPerceivedBrightness() > 0.6f ? juce::Colours::black.withAlpha (0.85f) : juce::Colours::white) : ink);
            g.drawText (key, tab.withTrimmedLeft (4.0f), juce::Justification::centredLeft, false);
        }
        g.setColour (ink);   // the play heads
        for (int i = 0; i < wave.headCount(); ++i) g.fillRect (sx (wave.headAt (i), len, pr) - 0.5f, (float) pr.getY(), 1.0f, (float) pr.getHeight());
        g.setColour (synfx::scrLine()); g.drawRoundedRectangle (b.reduced (0.5f), 8.0f, 1.0f);
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int h = hitLine (e.position.x, e.position.y);
        if (h != hover) { hover = h; repaint(); }
        setMouseCursor (h >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
    }
    void mouseExit (const juce::MouseEvent&) override { if (hover >= 0) { hover = -1; repaint(); } }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto* in = inst();
        if (in == nullptr || in->sample.getNumSamples() < 2 || e.mods.isPopupMenu()) return;
        drag = hitLine (e.position.x, e.position.y);
        if (drag >= 0) { if (onBegin) onBegin(); moved = false; return; }
        const int i = sliceAtPos (in->slices, (double) posAt (e.position.x));
        if (i >= 0 && onPlay) { playing = true; onPlay (i); }
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (drag < 0) return;
        auto* in = instW();
        if (in == nullptr) return;
        int p = posAt (e.position.x);
        if (snap) p = snap (p);
        {
            const juce::ScopedLock lk (song.lock);
            auto& s = in->slices;
            if (drag >= (int) s.size()) return;
            const int lo = drag > 0 ? s[(size_t) drag - 1] + 64 : 0, hi = drag + 1 < (int) s.size() ? s[(size_t) drag + 1] - 64 : in->sample.getNumSamples() - 64;
            if (hi < lo) return;
            s[(size_t) drag] = juce::jlimit (lo, hi, p);
        }
        moved = true;
        if (onChanged) onChanged();
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (playing) { playing = false; if (onStop) onStop(); }
        drag = -1; repaint();
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        auto* in = instW();
        if (in == nullptr || in->sample.getNumSamples() < 2) return;
        const int h = hitLine (e.position.x, e.position.y);
        if (onBegin) onBegin();
        {
            const juce::ScopedLock lk (song.lock);
            auto& s = in->slices;
            if (h >= 0 && h < (int) s.size()) s.erase (s.begin() + h);   // on a line: wipe it
            else
            {
                int p = posAt (e.position.x);
                if (snap) p = snap (p);
                bool tooClose = false;
                for (int q : s) tooClose = tooClose || std::abs (q - p) < 64;
                if (! tooClose && in->rootNote + (int) s.size() < 120)
                {
                    if (s.empty() && p > 64) s.push_back (0);   // (the first slice starts at the start)
                    s.insert (std::upper_bound (s.begin(), s.end(), p), p);
                }
            }
        }
        drag = hover = -1;
        if (onChanged) onChanged();
        repaint();
    }
private:
    void timerCallback() override
    {
        if (! isShowing()) return;
        const int before = wave.headCount(), litBefore = lit ? lit() : -1;
        wave.pollHeadsNow();
        const int litNow = lit ? lit() : -1;
        if (before > 0 || wave.headCount() > 0 || litNow != shownLit) repaint();
        if (litNow != litBefore || litNow != shownLit) { shownLit = litNow; if (onLitChanged) onLitChanged(); }
    }
    juce::Rectangle<int> plot() const { return getLocalBounds().reduced (12, 0).withTrimmedTop (58).withTrimmedBottom (10); }
    static float sx (double smp, int len, juce::Rectangle<int> pr) { return (float) pr.getX() + (float) (smp / (double) juce::jmax (1, len) * (double) pr.getWidth()); }
    const Instrument* inst() const { return wave.instrument >= 0 && wave.instrument < (int) song.instruments.size() && song.instruments[(size_t) wave.instrument].type == Instrument::Sampler ? &song.instruments[(size_t) wave.instrument] : nullptr; }
    Instrument* instW() { return const_cast<Instrument*> (inst()); }
    int posAt (float x) const
    {
        const auto* in = inst();
        const auto pr = plot();
        const int len = in != nullptr ? in->sample.getNumSamples() : 0;
        return juce::jlimit (0, juce::jmax (0, len - 1), (int) std::lround ((double) (x - (float) pr.getX()) / juce::jmax (1, pr.getWidth()) * len));
    }
    int hitLine (float x, float y) const   // the line within 6 px of x (or its key tab), or -1
    {
        const auto* in = inst();
        if (in == nullptr || in->slices.empty()) return -1;
        const auto pr = plot();
        if (y < (float) pr.getY() - 22.0f) return -1;
        const int len = in->sample.getNumSamples();
        int best = -1; float bd = 7.0f;
        for (int i = 0; i < (int) in->slices.size(); ++i)
        {
            const float d = std::abs (x - sx (in->slices[(size_t) i], len, pr));
            if (d < bd) { bd = d; best = i; }
        }
        return best;
    }
    Song& song;
    WaveDisplay& wave;
    WaveOutline outline;
    int drag = -1, hover = -1, shownLit = -1;
    bool moved = false, playing = false;
};

// The pads: one per slice, with its own little waveform, its key and its number. Press a pad to hear the slice; the slice that plays lights up.
class SlicePads : public juce::Component, public juce::SettableTooltipClient
{
public:
    SlicePads (Song& s, WaveDisplay& w) : song (s), wave (w) {}
    std::function<void (int)> onPlay;
    std::function<void()> onStop;
    std::function<int()> lit;
    int padCount() const { const auto* in = inst(); return in != nullptr ? (int) in->slices.size() : 0; }

    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour (synfx::lcd()); g.fillRoundedRectangle (b, 8.0f);
        const auto* in = inst();
        const int n = padCount();
        if (n == 0)
        {
            g.setColour (synfx::scrMuted()); g.setFont (uiFont (13.0f));
            g.drawText ("The pads appear here when the sample has slices", getLocalBounds(), juce::Justification::centred, false);
        }
        else
        {
            const int on = down >= 0 ? down : lit ? lit() : -1;
            const auto acc = synfx::accent (0).b, ink = synfx::lcdInk();
            const int len = in->sample.getNumSamples();
            for (int i = 0; i < n; ++i)
            {
                const auto r = padRect (i);
                if (r.isEmpty()) continue;
                const bool me = i == on;
                g.setColour (me ? acc.withAlpha (0.22f) : ink.withAlpha (0.05f)); g.fillRoundedRectangle (r, 8.0f);
                g.setColour (me ? acc : synfx::scrLine()); g.drawRoundedRectangle (r.reduced (me ? 1.0f : 0.5f), 8.0f, me ? 2.0f : 1.0f);
                const bool lowPad = r.getHeight() < 54.0f;
                g.setColour (me ? acc : ink); g.setFont (uiFont (lowPad ? 11.0f : 12.0f, true));
                g.drawText (noteName (in->rootNote + i), juce::Rectangle<float> (r.getX() + 9.0f, r.getY() + 5.0f, r.getWidth() - 18.0f, 16.0f), juce::Justification::centredLeft, false);
                g.setColour (synfx::scrMuted()); g.setFont (uiFont (10.5f, true));
                g.drawText (juce::String (i + 1), juce::Rectangle<float> (r.getX() + 9.0f, r.getY() + 5.0f, r.getWidth() - 18.0f, 16.0f), juce::Justification::centredRight, false);
                // the little waveform of the slice
                const auto wr = juce::Rectangle<float> (r.getX() + 8.0f, r.getY() + 24.0f, r.getWidth() - 16.0f, r.getHeight() - 30.0f);
                if (wr.getHeight() < 6.0f || wr.getWidth() < 4.0f) continue;
                const int a = juce::jlimit (0, len, in->slices[(size_t) i]), e = juce::jlimit (a, len, i + 1 < n ? in->slices[(size_t) i + 1] : len);
                const int cols = (int) wr.getWidth(), nc = in->sample.getNumChannels();
                const float mid = wr.getCentreY(), amp = wr.getHeight() * 0.48f;
                g.setColour (acc.withAlpha (me ? 1.0f : 0.85f));
                for (int x = 0; x < cols && e > a; ++x)
                {
                    const int f0 = a + (int) ((juce::int64) x * (e - a) / cols), f1 = juce::jmax (f0 + 1, a + (int) ((juce::int64) (x + 1) * (e - a) / cols));
                    float lo = 0.0f, hi = 0.0f;
                    const int stepF = juce::jmax (1, (f1 - f0) / 48);   // (a sparse read: a pad is small)
                    for (int c = 0; c < nc; ++c) { const auto* d = in->sample.getReadPointer (c); for (int k = f0; k < juce::jmin (f1, len); k += stepF) { lo = juce::jmin (lo, d[k]); hi = juce::jmax (hi, d[k]); } }
                    g.drawVerticalLine ((int) wr.getX() + x, mid - juce::jlimit (-1.0f, 1.0f, hi) * amp, mid - juce::jlimit (-1.0f, 1.0f, lo) * amp + 1.0f);
                }
            }
        }
        g.setColour (synfx::scrLine()); g.drawRoundedRectangle (b.reduced (0.5f), 8.0f, 1.0f);
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const int n = padCount();
        for (int i = 0; i < n; ++i)
            if (padRect (i).contains (e.position)) { down = i; if (onPlay) onPlay (i); repaint(); return; }
    }
    void mouseUp (const juce::MouseEvent&) override { if (down >= 0) { down = -1; if (onStop) onStop(); repaint(); } }
    // the grid: 8 pads a row (16 when that leaves the pads too low), as many rows as needed
    juce::Rectangle<float> padRect (int i) const
    {
        const int n = padCount();
        if (n == 0 || i < 0 || i >= n) return {};
        const float W = (float) getWidth() - 24.0f, H = (float) getHeight() - 24.0f, gap = 8.0f;
        int cols = 8, rows = juce::jmax (2, (n + cols - 1) / cols);
        if ((H - (rows - 1) * gap) / rows < 44.0f) { cols = 16; rows = juce::jmax (1, (n + cols - 1) / cols); }
        const float pw = (W - (cols - 1) * gap) / cols, ph = juce::jmin (150.0f, (H - (rows - 1) * gap) / rows);
        if (ph < 18.0f || pw < 20.0f) return {};
        const int c = i % cols, r = i / cols;
        return { 12.0f + c * (pw + gap), 12.0f + r * (ph + gap), pw, ph };
    }
private:
    const Instrument* inst() const { return wave.instrument >= 0 && wave.instrument < (int) song.instruments.size() && song.instruments[(size_t) wave.instrument].type == Instrument::Sampler ? &song.instruments[(size_t) wave.instrument] : nullptr; }
    Song& song;
    WaveDisplay& wave;
    int down = -1;
};

#include "DrumView.h"

class SampleView : public juce::Component, public juce::FileDragAndDropTarget, public synfx::SkinWatcher
{
public:
    std::function<void()> onSlicesEdited;   // a slice marker was moved, added or removed in the waveform
    // Drag & drop of audio files from the file manager
    static bool isAudioFile (const juce::String& p) { return juce::File (p).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3"); }
    bool isInterestedInFileDrag (const juce::StringArray& files) override { for (auto& f : files) if (isAudioFile (f)) return true; return false; }
    void fileDragEnter (const juce::StringArray&, int, int) override { dropHover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dropHover = false; repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override
    {
        dropHover = false; repaint();
        for (auto& f : files) if (isAudioFile (f) && onDropFile) onDropFile (juce::File (f));
    }
    void paintOverChildren (juce::Graphics& g) override
    {
        if (! dropHover) return;
        g.setColour (juce::Colours::white.withAlpha (0.07f)); g.fillRect (getLocalBounds());
        g.setColour (juce::Colour (0xff7c6cff)); g.drawRect (getLocalBounds(), 2);
    }
    std::function<void (const juce::File&)> onDropFile;
    bool dropHover = false;

    // 0.3.266: the sound of an audio clip of the lane view in this editor (ClipEditor.h): only the Edit screen, without what belongs to an instrument (the loop, the
    // envelope, slices, the root key, ...), and a Play button that plays the selection or the whole clip
    void setClipMode (std::function<void()> play, std::function<void (bool)> allCopies)
    {
        clipMode = true; onClipPlay = std::move (play);
        wave.noMarkers = true;
        auditionBtn.setButtonText ("Play"); auditionBtn.setTooltip ("Plays the selection, or the whole clip; once more stops it");
        auditionBtn.onClick = [this] { if (onClipPlay) onClipPlay(); };
        allBtn.setButtonText ("Change every copy too"); allBtn.setWantsKeyboardFocus (false); allBtn.setLookAndFeel (&synSkin);
        allBtn.onClick = [this, allCopies] { if (allCopies) allCopies (allBtn.getToggleState()); };
        addChildComponent (allBtn);
        loopPill->setVisible (false); selBar->pills.back()->setVisible (false);
        sampleFolder = nullptr;
        resized();
    }
    void setClipCopies (int others)
    {
        allBtn.setToggleState (false, juce::dontSendNotification);
        allBtn.setButtonText ("Change the " + (others == 1 ? juce::String ("other clip") : juce::String (others) + " other clips") + " with this sound too");
        allBtn.setTooltip ("The same piece of the same sound plays in " + juce::String (others) + (others == 1 ? " other clip" : " other clips") + " of the song. On: what you do here happens to all of them");
        clipCopies = others; resized(); repaint();
    }
    void setClipPlaying (bool on) { auditionBtn.setButtonText (on ? "Stop" : "Play"); }
    void selectedRange (int& from, int& to) const { if (wave.hasSelection()) { from = wave.selStart(); to = wave.selEnd(); } }
    std::function<void()> onSampleEdited;   // an edit, an undo or a redo of the sample is being done

    void skinChanged() override { sendLookAndFeelChange(); resized(); repaint(); }   // (0.3.208: a look was chosen, or the colour theme changed)
    ~SampleView() override { auto& w = synfx::skinWatchers(); w.erase (std::remove (w.begin(), w.end(), (synfx::SkinWatcher*) this), w.end()); }
    SampleView (Song& s, Engine& e) : song (s), engine (e), wave (s), synth (s), rack (s, e)
    {
        addAndMakeVisible (wave);
        addChildComponent (splitBar);
        splitBar.onStart = [this] { picStart = picNow; };
        splitBar.onDragY = [this] (int dy) { picUser = juce::jmax (60, picStart + dy); resized(); };
        splitBar.onReset = [this] { picUser = 0; resized(); };
        synthPort.setViewedComponent (&synth, false);     // the advanced panel can be taller than the room below the waveform: it scrolls
        synthPort.setScrollBarsShown (true, true);
        synthPort.setScrollBarThickness (12);
        addAndMakeVisible (synthPort);
        synth.onChanged = [this] { syncLayer(); };
        synth.onAutomate = [this] (int inst, int param, float norm) { if (onAutomate) onAutomate (inst, param, norm); };
        synth.onLayout = [this] { resized(); syncLayer(); };
        drumView.setLookAndFeel (&synSkin);
        drumView.onBefore = [this] (const void* k) { synth.noteWhole (k); };
        drumView.onAfter = [this] { rack.repaint(); };
        drumView.onRenamed = [this] { rack.setSynth (selected, synth.layerIndex()); rack.repaint(); if (onRenamed) onRenamed (wave.instrument); };
        addChildComponent (drumView);
        rackPort.setViewedComponent (&rack, false);
        rackPort.setScrollBarsShown (true, false);
        rackPort.setScrollBarThickness (8);
        addChildComponent (rackPort);
        rack.onSelect = [this] (int k) { synth.selectLayer (k); syncLayer(); };
        rack.onModel = [this] (int k, int model) { synth.selectLayer (k); synth.switchEngine (model); syncLayer(); };
        rack.onPower = [this] (int k, bool on) { synth.setLayerOn (k, on); syncLayer(); };
        rack.onSolo = [this] (int k) { synth.soloLayer (k); syncLayer(); };
        rack.onMix = [this] (int k, int what, float v) { synth.setLayerMix (k, what, v); syncLayer(); };
        rack.onAdd = [this] (int model) { synth.addLayer (model); syncLayer(); };
        rack.onDuplicate = [this] (int k) { synth.selectLayer (k); synth.addLayer (-1); syncLayer(); };
        rack.onRemove = [this] (int k) { synth.removeLayer (k); syncLayer(); };
        rack.onStackMenu = [this] (juce::Component* anchor) { synth.showStackMenu (anchor); };
        wave.onPopOut = [this] (int tile) { openPopout (tile); };
        addChildComponent (synth.undoButton()); addChildComponent (synth.redoButton());   // (on the bottom strip of the synth page)
        boardPort.setViewedComponent (&board, false);
        boardPort.setScrollBarsShown (true, false);
        boardPort.setScrollBarThickness (12);
        addChildComponent (boardPort);
        {
            static const char* names[6] = { "Sound", "Modulation", "Voice", "Effects", "All", "" };
            for (int i = 0; i < 6; ++i)
            {
                stageTab[i].setButtonText (names[i]); stageTab[i].setWantsKeyboardFocus (false);
                stageTab[i].onClick = [this, i] { stageSel = i; resized(); };
                addChildComponent (stageTab[i]);
            }
            viewBtn.setWantsKeyboardFocus (false);
            viewBtn.setTooltip ("The look of the synth pages: Blue, Dark or Light. Dark and Light take their colours from the colour theme of the program; Auto picks Dark or Light to match it");
            viewBtn.onClick = [this]
            {
                juce::PopupMenu m;
                static const char* names[6] = { "Auto (follow the colour theme)", "Blue", "Dark", "Light", "Console 5 (hardware)", "Orbit Desk (round picture)" };
                for (int i = 0; i < 6; ++i) m.addItem (i + 1, names[i], true, Config::get().synthSkin == i);
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&viewBtn), [this] (int r)
                {
                    if (r <= 0) return;
                    Config::get().synthSkin = r - 1; Config::get().save(); synfx::refreshSkin();
                });
            };
            addChildComponent (viewBtn);
        }
        synth.onLoadGrain = [this] { chooseGrainSample(); };
        synth.onImportWt = [this] { chooseWavetable(); };
        synth.onRenamed = [this] { if (onRenamed) onRenamed (wave.instrument); };
        wave.onEnvEdit = [this] { refresh(); };
        wave.onSynthEditBegin = [this] { synth.noteChange (nullptr); };
        auto knob = [this] (juce::Slider& sl, const juce::String& name, double lo, double hi, double step, double skewMid,
                            std::function<void (Instrument&, float)> apply)
        {
            sl.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            sl.setRange (lo, hi, step);
            if (skewMid > 0) sl.setSkewFactorFromMidPoint (skewMid);
            sl.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 56, 16);
            sl.setTooltip (name);
            sl.setWantsKeyboardFocus (false);
            sl.onValueChange = [this, &sl, apply] { editInst ([&] (Instrument& in) { apply (in, (float) sl.getValue()); }); wave.repaint(); if (envView != nullptr) { envView->repaint(); refreshEnvUi(); repaint (envPanel); } };
            addAndMakeVisible (sl);
        };
        knob (attack, "Attack (s)", 0.0, 2.0, 0.001, 0.1, [] (Instrument& i, float v) { i.attack = v; });
        knob (decay, "Decay (s)", 0.001, 2.0, 0.001, 0.2, [] (Instrument& i, float v) { i.decay = v; });
        knob (sustain, "Sustain level", 0.0, 1.0, 0.01, 0.0, [] (Instrument& i, float v) { i.sustain = v; });
        knob (release, "Release (s)", 0.002, 4.0, 0.001, 0.3, [] (Instrument& i, float v) { i.release = v; });
        knob (gain, "Gain", 0.0, 1.5, 0.01, 0.0, [] (Instrument& i, float v) { i.gain = v; });
        for (auto* sl : { &attack, &decay, &release }) { sl->textFromValueFunction = [] (double v) { return timeText (v); }; sl->valueFromTextFunction = [] (const juce::String& t) { return timeParse (t); }; }
        sustain.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + " %"; };
        sustain.valueFromTextFunction = [] (const juce::String& t) { const double x = t.getDoubleValue(); return t.contains ("%") || x > 1.0 ? x / 100.0 : x; };
        gain.textFromValueFunction = [] (double v) { return gainText (v); }; gain.valueFromTextFunction = [] (const juce::String& t) { return gainParse (t); };
        for (auto* sl : { &attack, &decay, &sustain, &release, &gain }) { sl->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18); sl->updateText(); }

        rootNote.setSliderStyle (juce::Slider::IncDecButtons);
        rootNote.setRange (0, 119, 1);
        rootNote.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 46, 20);
        rootNote.setIncDecButtonsMode (juce::Slider::incDecButtonsNotDraggable);
        rootNote.textFromValueFunction = [] (double v) { return noteName ((int) v); };
        rootNote.onValueChange = [this] { editInst ([&] (Instrument& in) { in.rootNote = (int) rootNote.getValue(); }); pitchFound = {}; refreshEnvUi(); repaint (envPanel); };
        rootLabel.setText ("Root", juce::dontSendNotification);
        addAndMakeVisible (rootNote);
        addAndMakeVisible (rootLabel);

        waveCombo.addItemList ({ "Sine", "Triangle", "Saw", "Square" }, 1);
        waveCombo.onChange = [this]
        {
            editInst ([&] (Instrument& in) { in.wave = (Instrument::Wave) waveCombo.getSelectedItemIndex(); });
            wave.repaint();
        };
        addAndMakeVisible (waveCombo);

        auditionBtn.setButtonText ("Audition C-4");
        auditionBtn.onClick = [this]
        {
            const int track = song.numTracks - 1, inst = selected;
            engine.previewNote (track, inst, 60);
            juce::Timer::callAfterDelay (900, [this, track] { engine.previewOff (track, 60); });
        };
        addAndMakeVisible (auditionBtn);
        auditionBtn.setWantsKeyboardFocus (false);
        keys.onOn = [this] (int n) { engine.previewNote (song.numTracks - 1, selected, n); };
        keys.onOff = [this] (int n) { engine.previewOff (song.numTracks - 1, n); };
        addChildComponent (keys);
        for (int k = 0; k < 4; ++k)   // the four macros on the bottom strip (0.3.208; not with the analog engine, which has none)
        {
            auto& m = macroSl[k];
            m.setSliderStyle (juce::Slider::LinearHorizontal); m.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0); m.setRange (0.0, 1.0, 0.01);
            m.setName ("M" + juce::String (k + 1)); m.setDoubleClickReturnValue (true, 0.0);
            m.setTooltip ("Macro " + juce::String (k + 1) + ": a dial that the modulation matrix can use as a source (the MODULATION page)");
            m.setWantsKeyboardFocus (false);
            m.onDragStart = [this] { synth.noteChange (nullptr); };
            m.onValueChange = [this, k] { const float v = (float) macroSl[k].getValue(); editInst ([&] (Instrument& in) { in.macro[k] = v; }); synth.syncValues(); };
            addChildComponent (m);
        }
        quick.onBegin = [this] { synth.noteChange (nullptr); };   // 0.3.264: the filter and the loudness envelope, under the cards
        quick.onEdit = [this] (const std::function<void (Instrument&)>& fn)
        {
            editInst ([&] (Instrument& in) { layers::edit (in, synth.layerIndex(), [&fn] (Instrument& s) { fn (s); }); });
            synth.syncValues(); syncLayer();
        };
        addChildComponent (quick);
        keepBtn.setButtonText ("Keep length");
        keepBtn.setTooltip ("On: playing a higher or lower note changes only the pitch, not the speed / length of the sample (granular pitch shifting). Off: the classic tracker way, higher = faster.");
        keepBtn.setWantsKeyboardFocus (false);
        keepBtn.onClick = [this] { editInst ([&] (Instrument& in) { in.keepLength = keepBtn.getToggleState(); }); grainSl.setEnabled (keepBtn.getToggleState()); };
        addChildComponent (keepBtn);
        grainSl.setSliderStyle (juce::Slider::LinearHorizontal);
        grainSl.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 20);
        grainSl.setRange (10.0, 200.0, 1.0);
        grainSl.setTextValueSuffix (" ms");
        grainSl.setValue (60.0, juce::dontSendNotification);
        grainSl.setTooltip ("Grain length of Keep length. The grains are lined up with each other and hits are played untouched, so 20-50 ms is best (longer values are used as 50 ms): shorter = tighter, longer = smoother on low sounds");
        grainSl.setWantsKeyboardFocus (false);
        grainSl.onValueChange = [this] { editInst ([&] (Instrument& in) { in.grainMs = (float) grainSl.getValue(); }); };
        addChildComponent (grainSl);
        bpmSl.setSliderStyle (juce::Slider::LinearBar);
        bpmSl.setRange (0.0, 600.0, 0.01);
        bpmSl.setTextBoxIsEditable (true);
        bpmSl.textFromValueFunction = [] (double v) { return v < 20.0 ? juce::String ("no BPM") : juce::String (v, 2) + " BPM"; };
        bpmSl.valueFromTextFunction = [] (const juce::String& t) { return t.getDoubleValue(); };
        bpmSl.setTooltip ("Tempo of the loop in this sample. Double-click to type it, drag to change it (hold Shift for fine steps). Detect finds it by itself; 0 = unknown");
        bpmSl.setWantsKeyboardFocus (false);
        bpmSl.onValueChange = [this]
        {
            const float v = (float) bpmSl.getValue();
            editInst ([&] (Instrument& in) { in.sampleBpm = v < 20.0f ? 0.0f : v; });
            refreshTempoUi();
        };
        addChildComponent (bpmSl);
        auto tbtn = [this] (juce::TextButton& b, const juce::String& txt, const juce::String& tip, std::function<void()> fn)
        {
            b.setButtonText (txt); b.setTooltip (tip); b.setWantsKeyboardFocus (false); b.onClick = std::move (fn); addChildComponent (b);
        };
        tbtn (bpmDetectBtn, "Detect", "Find the tempo of this loop (onsets + the length of the sample)", [this] { detectTempo(); });
        tbtn (bpmDoubleBtn, "x2", "Double the tempo (the detector found half of it)", [this] { scaleTempo (2.0f); });
        tbtn (bpmHalfBtn, "/2", "Halve the tempo (the detector found double)", [this] { scaleTempo (0.5f); });
        tbtn (bpmTripleBtn, "x3", "Multiply the tempo by 3 (the loop is a third of the tempo, e.g. triplets)", [this] { scaleTempo (3.0f); });
        tbtn (bpmThirdBtn, "/3", "Divide the tempo by 3", [this] { scaleTempo (1.0f / 3.0f); });
        tbtn (bpmSongBtn, "To song", "Make the song tempo the tempo of this sample", [this]
        {
            float b = 0.0f; { const juce::ScopedLock sl (song.lock); if (selected < (int) song.instruments.size()) b = song.instruments[(size_t) selected].sampleBpm; }
            if (b >= 20.0f && onSetSongBpm) onSetSongBpm (b);
        });
        syncBtn.setButtonText ("Sync");
        syncBtn.setTooltip ("Play this sample at the song tempo");
        syncBtn.setWantsKeyboardFocus (false);
        syncBtn.onClick = [this] { editInst ([&] (Instrument& in) { in.bpmSync = syncBtn.getToggleState(); }); refreshTempoUi(); };
        addChildComponent (syncBtn);
        syncMode.addItem ("Stretch", 1); syncMode.addItem ("Speed", 2); syncMode.addItem ("Tonal", 3); syncMode.addItem ("Drums", 4);
        syncMode.setTooltip ("Stretch: the length changes, the pitch stays (high-quality time stretching; the original stays untouched and the stretched copy is made automatically; best within about +-20%).\nTonal: the same with longer frames (smoother on pads, vocals, bass, sustained notes).\nDrums: the same with short frames (tighter hits on beats and percussion).\nSpeed: plain faster / slower playback, the pitch follows the tempo, no processing at all.");
        syncMode.setWantsKeyboardFocus (false);
        syncMode.onChange = [this] { editInst ([&] (Instrument& in) { in.syncMode = syncMode.getSelectedId() - 1; }); refreshTempoUi(); };
        addChildComponent (syncMode);
        recordBtn.setButtonText ("Record...");
        recordBtn.setTooltip ("Record audio from a microphone / line input into the selected sampler instrument");
        recordBtn.setWantsKeyboardFocus (false);
        recordBtn.onClick = [this] { if (onRecord) onRecord (selected); };
        addChildComponent (recordBtn);
        waveCombo.setWantsKeyboardFocus (false);

        // 0.3.214: the toolbar of the Edit screen (mockups/sample-editor.html): the tools in named groups with icons; what is used less sits in three menus
        auto tool = [this] (int group, const juce::String& name, ToolPill::Icon ic, const juce::String& tip, const juce::String& sc, bool needsSel, std::function<void()> fn, int kind = 0) -> ToolPill&
        {
            ToolSlot s;
            s.b = std::make_unique<ToolPill> (name, ic); s.tip = tip; s.sc = sc; s.group = group; s.kind = kind; s.needsSel = needsSel;
            s.b->onClick = std::move (fn);
            s.b->setLookAndFeel (&synSkin);
            addAndMakeVisible (*s.b);
            tools.push_back (std::move (s));
            return *tools.back().b;
        };
        using I = ToolPill;
        tool (0, "Cut", I::Cut, "Cut the selection to the clipboard (it leaves the sample)", "edit.cut", true, [this] { cutSel(); });
        tool (0, "Copy", I::Copy, "Copy the selection to the clipboard", "edit.copy", true, [this] { copySel(); });
        tool (0, "Paste", I::Paste, "Paste the clipboard: over the selection, else at the dashed line (where you clicked), else at the end. Works between sample instruments", "edit.paste", false, [this] { pasteClip(); }, 3);
        tool (0, "Crop", I::Crop, "Keep only the selection", "samp.crop", true, [this] { crop(); });
        tool (0, "Delete", I::Trash, "Delete the selection", "samp.delete", true, [this] { deleteSel(); }).danger = true;
        tool (0, "Silence", I::Silence, "Zero the selection (or the whole sample)", "samp.silence", false, [this] { silence(); });
        tool (1, "Normalize", I::Normalize, "Scale the selection (or the whole sample) to full level", "samp.normalize", false, [this] { normalize(); });
        tool (1, "Fade in", I::FadeIn, "Fade in over the selection (or the whole sample)", "samp.fadein", false, [this] { fadeIn(); });
        tool (1, "Fade out", I::FadeOut, "Fade out over the selection (or the whole sample)", "samp.fadeout", false, [this] { fadeOut(); });
        gainPill = &tool (1, "Gain", I::Gain, "Louder or quieter by a few dB, or flip the polarity (selection or whole sample)", "", false, [this] { gainMenu(); });
        gainPill->menu = true;
        tool (2, "Reverse", I::Reverse, "Reverse the selection (or the whole sample)", "samp.reverse", false, [this] { reverse(); });
        tool (2, "Stretch...", I::Stretch, "Extreme time stretching as in PaulXStretch: of the selection, or the whole sample. Preview it, put it in a new sample instrument, or replace the sample.", "", false, [this] { showEffects (samplefx::kStretch); });
        tool (2, "Pitch...", I::Pitch, "Pitch editor: find the notes in the sample (chords too) and drag each one to another pitch, like Melodyne. Works on the selection, or on the whole sample.", "", false, [this] { showPitchEdit(); });
        tool (2, "Effects...", I::Fx, "Delay, reverb, filter, compressor, distortion, bitcrusher, chorus, stretch: preview, then apply and save as a WAV in the project's sample folder", "samp.effects", false, [this] { showEffects(); });
        tool (3, "Trim silence", I::Trim, "Cut silence at the start and end", "samp.trim", false, [this] { trimSilence(); });
        morePill = &tool (3, "More", I::More, "More tools: remove DC offset, mix to mono, an octave up or down, repeat the selection, the loop, select all", "", false, [this] { moreMenu(); });
        morePill->menu = true;
        makePill = &tool (4, "Make into", I::NewInst, "Turn the sample or the selection into something else: slices on the keys, a new instrument, a granular synth", "", false, [this] { makeMenu(); });
        makePill->menu = true;
        tool (5, "Undo", I::Undo, "Undo the last sample edit", "edit.undo", false, [this] { undo(); }, 1).iconOnly = true;
        tool (5, "Redo", I::Redo, "Redo the sample edit you undid", "edit.redo", false, [this] { redo(); }, 2).iconOnly = true;

        overview = std::make_unique<SampleOverview> (s, wave);
        ruler = std::make_unique<SampleRuler> (s, wave);
        addChildComponent (*overview); addChildComponent (*ruler);
        overview->setTooltip ("The whole sample. The frame is the part shown below: drag it, or click beside it to jump there; double-click shows the whole sample");
        selBar = std::make_unique<SampleSelBar>();
        selBar->add ("Crop", I::Crop, "Keep only the selection", [this] { crop(); });
        selBar->add ("Delete", I::Trash, "Delete the selection", [this] { deleteSel(); }).danger = true;
        selBar->add ("Fade in", I::FadeIn, "Fade in over the selection", [this] { fadeIn(); });
        selBar->add ("Fade out", I::FadeOut, "Fade out over the selection", [this] { fadeOut(); });
        selBar->add ("Normalize", I::Normalize, "Scale the selection to full level", [this] { normalize(); });
        loopPill = &selBar->add ("Loop this", I::Loop, "Loop the selected range", [this] { loopFromSelection(); });
        selBar->add ("To new instrument", I::NewInst, "Cut the selection out of this sample and make it a new instrument (same settings, added at the end of the instrument list)", [this] { cutToNew(); });
        addChildComponent (*selBar);
        snapBtn.setButtonText ("Snap to zero crossings");
        snapBtn.setTooltip ("On: the ends of a selection you drag land on the nearest zero crossing (within 5 ms), so cuts, crops and loops do not click");
        snapBtn.setToggleState (true, juce::dontSendNotification);
        snapBtn.setWantsKeyboardFocus (false);
        snapBtn.onClick = [this] { wave.snapZero = snapBtn.getToggleState(); };
        wave.snapZero = true;
        addChildComponent (snapBtn);
        for (juce::Component* c : { (juce::Component*) &attack, (juce::Component*) &decay, (juce::Component*) &sustain, (juce::Component*) &release, (juce::Component*) &gain,
                                    (juce::Component*) &rootNote, (juce::Component*) &rootLabel, (juce::Component*) &auditionBtn, (juce::Component*) &recordBtn, (juce::Component*) &keepBtn,
                                    (juce::Component*) &grainSl, (juce::Component*) &bpmSl, (juce::Component*) &bpmDetectBtn, (juce::Component*) &bpmDoubleBtn, (juce::Component*) &bpmHalfBtn,
                                    (juce::Component*) &bpmTripleBtn, (juce::Component*) &bpmThirdBtn, (juce::Component*) &bpmSongBtn, (juce::Component*) &syncBtn, (juce::Component*) &syncMode,
                                    (juce::Component*) &snapBtn, (juce::Component*) selBar.get(), (juce::Component*) &viewBtn })
            c->setLookAndFeel (&synSkin);   // (the sample page wears the look of the synth pages: Lumen)
        wave.engine = &engine;
        wave.envOverlay = false;   // (0.3.216: the envelope has its own screen; over the wave it drew the release at the end of the sample)
        wave.onSelectionChanged = [this] { updateTools(); };   // (also places the selection bar and the status line)
        wave.onViewChanged = [this] { overview->repaint(); ruler->repaint(); placeSelBar(); repaint (statusArea); };
        wave.onPainted = [this] { overview->repaint(); ruler->repaint(); repaint (statusArea); repaint (infoArea); };

        // 0.3.215: the screens of the sample page (Edit, Loop) and the Loop screen
        screenSeg = std::make_unique<SegRow> (juce::StringArray { "Edit", "Loop", "Envelope", "Slices" });
        screenSeg->setSelected (0);
        screenSeg->onChange = [this] (int i) { sampScreen = i; resized(); repaint(); };
        addChildComponent (*screenSeg);
        loopView = std::make_unique<LoopView> (s, wave);
        loopView->onBegin = [this] { snapshot(); };
        loopView->onChanged = [this] { loopChanged(); };
        loopView->snap = [this] (int p) { return loopSnapBtn.getToggleState() ? zeroNear (p) : p; };
        loopView->summary = [this] { return loopSummary(); };
        seamView = std::make_unique<SeamView> (s, wave);
        addChildComponent (*loopView); addChildComponent (*seamView);
        loopDirSeg = std::make_unique<SegRow> (juce::StringArray { "Forward", "Ping-pong", "Backward" });
        loopDirSeg->onChange = [this] (int i) { snapshot(); editInst ([&] (Instrument& in) { in.loopMode = i; }); loopChanged(); };
        loopDirSeg->setTooltip ("Forward: from the end back to the start. Ping-pong: forwards and backwards. Backward: the loop plays backwards. (With Keep length the loop always runs forward.)");
        loopBeatSeg = std::make_unique<SegRow> (juce::StringArray { "1 beat", "2 beats", "1 bar", "2 bars" });
        loopBeatSeg->onChange = [this] (int i) { static const double b[4] = { 1.0, 2.0, 4.0, 8.0 }; setLoopBeats (b[i]); };
        loopBeatSeg->setTooltip ("Make the loop exactly this long at the tempo of the sample (from where it starts now). Needs the tempo (Detect or type it)");
        loopRelSeg = std::make_unique<SegRow> (juce::StringArray { "Play on to the end", "Keep looping" });
        loopRelSeg->onChange = [this] (int i) { snapshot(); editInst ([&] (Instrument& in) { in.loopInRel = i == 1; }); loopChanged(); };
        loopRelSeg->setTooltip ("When the note is let go: the sample plays on past the loop to its end (a natural decay), or the loop keeps going while the release fades it out");
        for (auto* sg : { loopDirSeg.get(), loopBeatSeg.get(), loopRelSeg.get() }) addChildComponent (*sg);
        auto loopKnob = [this] (juce::Slider& sl, const juce::String& tip)
        {
            sl.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            sl.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 76, 18);
            sl.setWantsKeyboardFocus (false);
            sl.setLookAndFeel (&synSkin);
            sl.setTooltip (tip);
            addChildComponent (sl);
        };
        loopKnob (loopStartSl, "Where the loop starts (drag, or double-click the number to type seconds)");
        loopKnob (loopEndSl, "Where the loop ends (drag, or double-click the number to type seconds)");
        loopKnob (loopXfSl, "Crossfade: the last part of the loop fades into what lies just before its start, so the seam does not click (forward loops)");
        for (auto* sl : { &loopStartSl, &loopEndSl })
        {
            sl->textFromValueFunction = [this] (double v) { return juce::String (v / currentRate(), 3) + " s"; };
            sl->valueFromTextFunction = [this] (const juce::String& t) { return t.getDoubleValue() * currentRate(); };
            sl->onDragStart = [this] { snapshot(); };
        }
        loopStartSl.onValueChange = [this]
        {
            if (refreshingLoop) return;
            if (! loopStartSl.isMouseButtonDown()) snapshot();
            const int p = loopSnapBtn.getToggleState() ? zeroNear ((int) loopStartSl.getValue()) : (int) loopStartSl.getValue();
            editInst ([&] (Instrument& in) { if (in.loopEnd > in.loopStart) in.loopStart = juce::jlimit (0, in.loopEnd - 2, p); });
            loopChanged();
        };
        loopEndSl.onValueChange = [this]
        {
            if (refreshingLoop) return;
            if (! loopEndSl.isMouseButtonDown()) snapshot();
            const int p = loopSnapBtn.getToggleState() ? zeroNear ((int) loopEndSl.getValue()) : (int) loopEndSl.getValue();
            editInst ([&] (Instrument& in) { if (in.loopEnd > in.loopStart) in.loopEnd = juce::jlimit (in.loopStart + 2, in.sample.getNumSamples(), p); });
            loopChanged();
        };
        loopXfSl.setRange (0.0, 200.0, 0.5);
        loopXfSl.setSkewFactorFromMidPoint (20.0);
        loopXfSl.textFromValueFunction = [] (double v) { return v <= 0.0 ? juce::String ("off") : juce::String (v, v < 10.0 ? 1 : 0) + " ms"; };
        loopXfSl.valueFromTextFunction = [] (const juce::String& t) { return t.getDoubleValue(); };
        loopXfSl.onDragStart = [this] { snapshot(); };
        loopXfSl.onValueChange = [this]
        {
            if (refreshingLoop) return;
            if (! loopXfSl.isMouseButtonDown()) snapshot();
            editInst ([&] (Instrument& in) { in.loopXfade = (float) loopXfSl.getValue(); });
            loopChanged();
        };
        loopSnapBtn.setButtonText ("Start and end land on one");
        loopSnapBtn.setTooltip ("On: a start or end you drag (in the picture or with the dials) lands on the nearest zero crossing (within 5 ms)");
        loopSnapBtn.setToggleState (true, juce::dontSendNotification);
        loopSnapBtn.setWantsKeyboardFocus (false);
        loopSnapBtn.setLookAndFeel (&synSkin);
        addChildComponent (loopSnapBtn);
        loopSelBtn = std::make_unique<ToolPill> ("Loop = selection", ToolPill::Loop);
        loopSelBtn->setTooltip ("Loop the range selected on the Edit screen");
        loopSelBtn->onClick = [this] { loopFromSelection(); loopChanged(); };
        loopFindBtn = std::make_unique<ToolPill> ("Find best loop", ToolPill::None);
        loopFindBtn->lit = true;
        loopFindBtn->setTooltip ("Looks within 20 ms of the start and the end for the two points where the wave fits best (the softest seam)");
        loopFindBtn->onClick = [this] { findBestLoop(); };
        loopClearBtn = std::make_unique<ToolPill> ("No loop", ToolPill::None);
        loopClearBtn->setTooltip ("Clear the loop (Undo brings it back)");
        loopClearBtn->onClick = [this] { clearLoop(); loopChanged(); };
        for (auto* b : { loopSelBtn.get(), loopFindBtn.get(), loopClearBtn.get() }) { b->setLookAndFeel (&synSkin); addChildComponent (*b); }
        // 0.3.216: the Envelope screen
        envView = std::make_unique<EnvNoteView> (s, wave);
        envView->onChanged = [this] { envChanged(); };
        envView->setTooltip ("One note at the root key: the sample times the envelope. Drag the points (attack; decay and sustain; release). The dashed line is where the note is let go: drag it to see a longer or shorter note (only the picture). The line on the sample bar is the start point (double-click it: back to the start)");
        addChildComponent (*envView);
        envRootSl.setSliderStyle (juce::Slider::IncDecButtons);
        envRootSl.setRange (0, 119, 1);
        envRootSl.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 52, 24);
        envRootSl.setIncDecButtonsMode (juce::Slider::incDecButtonsNotDraggable);
        envRootSl.textFromValueFunction = [] (double v) { return noteName ((int) v); };
        envRootSl.setTooltip ("The root note: the key that plays the sample as it was recorded. Find pitch sets it");
        envRootSl.setWantsKeyboardFocus (false);
        envRootSl.setLookAndFeel (&synSkin);
        envRootSl.onValueChange = [this]
        {
            if (refreshingEnv) return;
            editInst ([&] (Instrument& in) { in.rootNote = (int) envRootSl.getValue(); });
            rootNote.setValue (envRootSl.getValue(), juce::dontSendNotification);
            pitchFound = {};
            envChanged();
        };
        addChildComponent (envRootSl);
        auto rowSl = [this] (juce::Slider& sl, double lo, double hi, double step, const juce::String& tip, std::function<juce::String (double)> txt,
                             std::function<double (const juce::String&)> parse, std::function<void (Instrument&, double)> apply)
        {
            sl.setSliderStyle (juce::Slider::LinearHorizontal);
            sl.setTextBoxStyle (juce::Slider::TextBoxRight, false, 78, 22);
            sl.setRange (lo, hi, step);
            sl.setLookAndFeel (&rowLook);
            sl.setTooltip (tip);
            sl.setWantsKeyboardFocus (false);
            sl.textFromValueFunction = std::move (txt);
            sl.valueFromTextFunction = std::move (parse);
            sl.onValueChange = [this, &sl, apply] { if (refreshingEnv) return; editInst ([&] (Instrument& in) { apply (in, sl.getValue()); }); envChanged(); };
            addChildComponent (sl);
        };
        rowSl (envFineSl, -100.0, 100.0, 1.0, "Fine tuning in cents (double-click: 0). Find pitch sets it",
               [] (double v) { return (v > 0.0 ? "+" : "") + juce::String (juce::roundToInt (v)) + " ct"; }, [] (const juce::String& t) { return t.getDoubleValue(); },
               [] (Instrument& in, double v) { in.smpFine = (float) v; });
        envFineSl.setDoubleClickReturnValue (true, 0.0);
        rowSl (envStartSl, 0.0, 1.0, 1.0, "Where a note starts to read the sample: skips silence or a click at the start (double-click: the start of the sample). The offset command 9xx still jumps to its own place",
               [this] (double v) { return timeText (v / currentRate()); }, [this] (const juce::String& t) { return timeParse (t) * currentRate(); },
               [] (Instrument& in, double v) { in.smpStart = (int) v; });
        envStartSl.setDoubleClickReturnValue (true, 0.0);
        rowSl (envVelVolSl, 0.0, 1.0, 0.01, "How much the velocity (the volume of the note) sets its loudness: 100 % = fully, 0 % = every note equally loud",
               [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + " %"; }, [] (const juce::String& t) { const double x = t.getDoubleValue(); return t.contains ("%") || x > 1.0 ? x / 100.0 : x; },
               [] (Instrument& in, double v) { in.smpVelVol = (float) v; });
        envVelVolSl.setDoubleClickReturnValue (true, 1.0);
        rowSl (envVelStartSl, 0.0, 500.0, 1.0, "Softer notes start later in the sample, the softest this much later: they skip the attack. A full hit plays from the start point",
               [] (double v) { return v < 0.5 ? juce::String ("off") : juce::String (juce::roundToInt (v)) + " ms"; }, [] (const juce::String& t) { return timeParse (t) * 1000.0; },
               [] (Instrument& in, double v) { in.smpVelStart = (float) v; });
        envVelStartSl.setSkewFactorFromMidPoint (60.0);
        envVelStartSl.setDoubleClickReturnValue (true, 0.0);
        rowSl (envGainSl, 0.0, 1.5, 0.01, "The level of the instrument", [] (double v) { return gainText (v); }, [] (const juce::String& t) { return gainParse (t); },
               [] (Instrument& in, double v) { in.gain = (float) v; });
        envGainSl.setSkewFactorFromMidPoint (0.5);
        // 0.3.267: the place of the notes and the sampler's own vibrato (an imported module brings them along)
        rowSl (envPanSl, -1.0, 1.0, 0.01, "Where the notes of this instrument stand between left and right (double-click: the middle). The Pan of the track and the command 8xx still move them",
               [] (double v) { const int n = juce::roundToInt (std::abs (v) * 100.0); return n == 0 ? juce::String ("middle") : juce::String (n) + (v < 0.0 ? " left" : " right"); },
               [] (const juce::String& t) { const double x = std::abs (t.getDoubleValue()) / 100.0; return t.containsIgnoreCase ("l") || t.trim().startsWithChar ('-') ? -x : x; },
               [] (Instrument& in, double v) { in.smpPan = (float) v; in.smpPanOn = std::abs (v) > 0.004 ? 1 : 0; });
        envPanSl.setDoubleClickReturnValue (true, 0.0);
        rowSl (envVibSl, 0.0, 200.0, 1.0, "Vibrato: how far the pitch swings, in cents (100 = a semitone). 0 = no vibrato (double-click)",
               [] (double v) { return v < 0.5 ? juce::String ("off") : juce::String (juce::roundToInt (v)) + " ct"; }, [] (const juce::String& t) { return t.getDoubleValue(); },
               [] (Instrument& in, double v) { in.smpVibDepth = (float) v; });
        envVibSl.setSkewFactorFromMidPoint (40.0);
        envVibSl.setDoubleClickReturnValue (true, 0.0);
        rowSl (envVibRateSl, 0.1, 20.0, 0.1, "How fast the vibrato swings", [] (double v) { return juce::String (v, 1) + " Hz"; }, [] (const juce::String& t) { return t.getDoubleValue(); },
               [] (Instrument& in, double v) { in.smpVibRate = (float) v; });
        envVibRateSl.setSkewFactorFromMidPoint (5.0);
        envVibRateSl.setDoubleClickReturnValue (true, 5.0);
        rowSl (envVibRiseSl, 0.0, 5.0, 0.01, "How long the vibrato takes to reach its depth after the note starts", [] (double v) { return v < 0.005 ? juce::String ("at once") : timeText (v); },
               [] (const juce::String& t) { return timeParse (t); }, [] (Instrument& in, double v) { in.smpVibRise = (float) v; });
        envVibRiseSl.setSkewFactorFromMidPoint (0.5);
        envVibRiseSl.setDoubleClickReturnValue (true, 0.0);
        envVoiceSeg = std::make_unique<SegRow> (juce::StringArray { "Poly", "Mono" });
        envVoiceSeg->setTooltip ("Poly: notes ring on over each other. Mono: a new note of this instrument cuts the one that still sounds (on any track)");
        envVoiceSeg->onChange = [this] (int i) { editInst ([&] (Instrument& in) { in.smpMono = i; }); envChanged(); };
        envChokeSeg = std::make_unique<SegRow> (juce::StringArray { "Off", "1", "2", "3", "4" });
        envChokeSeg->setTooltip ("A choke group: a note cuts every sounding note of the samplers in the same group (put an open and a closed hi-hat in one group: the closed one stops the open one)");
        envChokeSeg->onChange = [this] (int i) { editInst ([&] (Instrument& in) { in.chokeGroup = i; }); envChanged(); };
        addChildComponent (*envVoiceSeg); addChildComponent (*envChokeSeg);
        envFindBtn = std::make_unique<ToolPill> ("Find pitch", ToolPill::Pitch);
        envFindBtn->lit = true;
        envFindBtn->setTooltip ("Detects the pitch of the sample and sets the root note and the fine tuning, so every key plays in tune");
        envFindBtn->onClick = [this] { findPitch(); };
        envPlayBtn = std::make_unique<ToolPill> ("Play the note", ToolPill::Play);
        envPlayBtn->setTooltip ("Plays the root note for as long as the picture holds it (up to the dashed line), then lets it go");
        envPlayBtn->onClick = [this] { playEnvNote(); };
        for (auto* b : { envFindBtn.get(), envPlayBtn.get() }) { b->setLookAndFeel (&synSkin); addChildComponent (*b); }
        // 0.3.217: the Slices screen
        sliceView = std::make_unique<SliceView> (s, wave);
        sliceView->onBegin = [this] { snapshot(); };
        sliceView->onChanged = [this] { sliHow = -1; sliceChanged(); };
        sliceView->onPlay = [this] (int i) { playSlice (i); };
        sliceView->onStop = [this] { stopSlice(); };
        sliceView->snap = [this] (int p) { return zeroNear (p); };
        sliceView->summary = [this] { return sliViewSummary(); };
        sliceView->lit = [this] { return litSlice(); };
        sliceView->onLitChanged = [this] { if (slicePads != nullptr) slicePads->repaint(); };
        sliceView->setTooltip ("The slices of the sample, the key of each above it. Click in a slice to hear it. Drag a line to move it (it lands on a zero crossing); "
                               "double-click a line to wipe it, double-click anywhere else to add one");
        slicePads = std::make_unique<SlicePads> (s, wave);
        slicePads->onPlay = [this] (int i) { playSlice (i); };
        slicePads->onStop = [this] { stopSlice(); };
        slicePads->lit = [this] { return litSlice(); };
        slicePads->setTooltip ("A pad per slice: press it to hear the slice (it plays on the key shown). The slice that plays lights up, also when the song plays it");
        addChildComponent (*sliceView); addChildComponent (*slicePads);
        sliMethodSeg = std::make_unique<SegRow> (juce::StringArray { "Transients", "Vocal", "Grid", "Equal" });
        sliMethodSeg->setSelected (0);
        sliMethodSeg->setTooltip ("How to slice (it slices at once): at the hits (transients), at the sounds of a voice (vocal), on a beat grid at the tempo of the sample, or in equal parts");
        sliMethodSeg->onChange = [this] (int) { refreshSliUi(); repaint (sliPanel); sliceNow(); };
        sliMaxSeg = std::make_unique<SegRow> (juce::StringArray { "8", "16", "32", "64" });
        sliMaxSeg->setSelected (1);
        sliMaxSeg->setTooltip ("At most this many slices (the strongest hits are kept)");
        sliGridSeg = std::make_unique<SegRow> (juce::StringArray { "1/4", "1/8", "1/16", "1/32" });
        sliGridSeg->setSelected (2);
        sliGridSeg->setTooltip ("A slice on every quarter, eighth, sixteenth or 32nd note, at the tempo of the sample (else the song tempo)");
        sliCountSeg = std::make_unique<SegRow> (juce::StringArray { "4", "8", "16", "32" });
        sliCountSeg->setSelected (2);
        sliCountSeg->setTooltip ("Cut the sample into this many equal slices");
        for (auto* sg : { sliMaxSeg.get(), sliGridSeg.get(), sliCountSeg.get() }) sg->onChange = [this] (int) { sliceNow(); };
        sliEachSeg = std::make_unique<SegRow> (juce::StringArray { "Plays its slice", "Runs on", "Choke" });
        sliEachSeg->setTooltip ("What a slice does: stops where the next slice begins; runs on into the rest of the sample until the note ends; "
                                "or plays its slice and is cut by the next slice of this instrument (one at a time, like a drum machine)");
        sliEachSeg->onChange = [this] (int i) { editInst ([&] (Instrument& in) { in.sliceRunOn = i == 1 ? 1 : 0; in.smpMono = i == 2 ? 1 : 0; }); sliceChanged(); };
        for (auto* sg : { sliMethodSeg.get(), sliMaxSeg.get(), sliGridSeg.get(), sliCountSeg.get(), sliEachSeg.get() }) addChildComponent (*sg);
        auto sliKnob = [this] (juce::Slider& sl, const juce::String& tip)
        {
            sl.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            sl.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 76, 18);
            sl.setWantsKeyboardFocus (false);
            sl.setLookAndFeel (&synSkin);
            sl.setTooltip (tip);
            addChildComponent (sl);
        };
        sliKnob (sliSensSl, "Sensitivity: higher finds softer hits too (transients and vocal; it slices again when you let go)");
        sliSensSl.setRange (0.0, 100.0, 1.0);
        sliSensSl.setValue (50.0, juce::dontSendNotification);
        sliSensSl.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v)) + " %"; };
        sliSensSl.valueFromTextFunction = [] (const juce::String& t) { return t.getDoubleValue(); };
        sliKnob (sliMinSl, "The shortest slice: hits closer together than this become one slice (transients and vocal)");
        sliMinSl.setRange (10.0, 500.0, 1.0);
        sliMinSl.setSkewFactorFromMidPoint (80.0);
        sliMinSl.setValue (60.0, juce::dontSendNotification);
        sliMinSl.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v)) + " ms"; };
        sliMinSl.valueFromTextFunction = [] (const juce::String& t) { return t.getDoubleValue(); };
        for (auto* sl : { &sliSensSl, &sliMinSl })
        {
            sl->onDragEnd = [this] { sliceNow(); };
            sl->onValueChange = [this, sl] { repaint (sliPanel); if (! refreshingSli && ! sl->isMouseButtonDown()) sliceNow(); };
        }
        sliKnob (sliFadeSl, "A short fade at the start and the end of every slice, so the cuts do not click");
        sliFadeSl.setRange (0.0, 20.0, 0.1);
        sliFadeSl.setSkewFactorFromMidPoint (4.0);
        sliFadeSl.textFromValueFunction = [] (double v) { return v <= 0.0 ? juce::String ("off") : juce::String (v, v < 10.0 ? 1 : 0) + " ms"; };
        sliFadeSl.valueFromTextFunction = [] (const juce::String& t) { return t.getDoubleValue(); };
        sliFadeSl.onValueChange = [this] { if (refreshingSli) return; editInst ([&] (Instrument& in) { in.sliceFade = (float) sliFadeSl.getValue(); }); };
        sliRootSl.setSliderStyle (juce::Slider::IncDecButtons);
        sliRootSl.setRange (0, 119, 1);
        sliRootSl.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 52, 24);
        sliRootSl.setIncDecButtonsMode (juce::Slider::incDecButtonsNotDraggable);
        sliRootSl.textFromValueFunction = [] (double v) { return noteName ((int) v); };
        sliRootSl.setTooltip ("The key of the first slice: the next slices follow on the keys above it");
        sliRootSl.setWantsKeyboardFocus (false);
        sliRootSl.setLookAndFeel (&synSkin);
        sliRootSl.onValueChange = [this]
        {
            if (refreshingSli) return;
            editInst ([&] (Instrument& in) { in.rootNote = (int) sliRootSl.getValue(); });
            rootNote.setValue (sliRootSl.getValue(), juce::dontSendNotification);
            sliceChanged();
        };
        addChildComponent (sliRootSl);
        sliPatternBtn = std::make_unique<ToolPill> ("Make pattern from the break", ToolPill::None);
        sliPatternBtn->lit = true;
        sliPatternBtn->setTooltip ("Writes a new pattern that plays the break in its own order (a note per slice on its row), placed after the current pattern: rearrange the notes for a new beat");
        sliPatternBtn->onClick = [this] { if (samplerShown() && onMakePattern) onMakePattern (selected); };
        sliInstBtn = std::make_unique<ToolPill> (juce::String (juce::CharPointer_UTF8 ("Each slice \xe2\x86\x92 own instrument")), ToolPill::NewInst);
        sliInstBtn->setTooltip ("Every slice becomes a new instrument of its own (saved as a WAV next to the sample)");
        sliInstBtn->onClick = [this] { if (samplerShown() && onSlicesToInstruments) onSlicesToInstruments (selected); };
        sliWriteBtn = std::make_unique<ToolPill> ("Notes at the cursor", ToolPill::None);
        sliWriteBtn->setTooltip ("Writes the slices one after the other, a note a row, into the pattern at the cursor");
        sliWriteBtn->onClick = [this] { if (samplerShown() && onWriteSlices) { const auto& in = song.instruments[(size_t) selected]; onWriteSlices (selected, in.rootNote, (int) in.slices.size()); } };
        sliClearBtn = std::make_unique<ToolPill> ("Clear all slices", ToolPill::Trash);
        sliClearBtn->setTooltip ("Wipes every slice: the sample plays whole again (Undo brings them back)");
        sliClearBtn->onClick = [this] { clearSlices(); };
        for (auto* b : { sliPatternBtn.get(), sliInstBtn.get(), sliWriteBtn.get(), sliClearBtn.get() }) { b->setLookAndFeel (&synSkin); addChildComponent (*b); }
        wave.onLoopEditBegin = [this] { snapshot(); };
        wave.onSlicesEdited = [this] { sliHow = -1; if (sliceView != nullptr) { sliceView->repaint(); slicePads->repaint(); } if (onSlicesEdited) onSlicesEdited(); };
        setWantsKeyboardFocus (true);
        refreshTips();
    }

    // Adds each tool's shortcut to its tooltip (call again after the bindings change).
    void refreshTips()
    {
        for (auto& t : tools)
        {
            const auto k = t.sc.isNotEmpty() ? Shortcuts::get().text (t.sc) : juce::String();
            t.b->setTooltip (t.tip + (k.isEmpty() ? juce::String() : "  [" + k + "]"));
        }
    }

    void updateTools()
    {
        const bool samp = samplerShown();
        for (auto& t : tools)
        {
            bool en = samp && (! t.needsSel || wave.hasSelection());
            if (t.kind == 1) en = samp && ! undoStack.empty();
            else if (t.kind == 2) en = samp && ! redoStack.empty();
            else if (t.kind == 3) en = samp && clipBuffer().getNumSamples() > 0;
            t.b->setEnabled (en);
        }
        placeSelBar();
        repaint (statusArea);
        if (loopSelBtn != nullptr) loopSelBtn->setEnabled (samp && wave.hasSelection());
    }

    // ---- the layers and the pop-out windows of the synth page (0.3.192)
    std::unique_ptr<ScreenPopout> popout;
    // the pictures, the rack and an open window follow the layer the synth panel shows
    bool drumShown() const { return synthSelected() && song.instruments[(size_t) selected].engine == 8; }
    DrumView& drumPage() { return drumView; }   // (dev screenshots and the self-test)
    void syncLayer()
    {
        if (drumShown()) drumView.setInstrument (selected);
        const int k = synth.layerIndex();
        wave.layer = k;
        rack.setSynth (selected, k);
        if (popout != nullptr) { if (popout->matches (selected, k)) popout->sync(); else closePopout(); }
        wave.repaint();
        syncCards();
    }
    // (0.3.201) the cards follow the instrument and the layer; one that needs another height (another engine, a control that came or went) is laid out again
    void ensureCards()
    {
        if (! cards.empty()) return;
        for (int tile = 1; tile <= 7; ++tile)
        {
            auto c = std::make_unique<StageCard> (song, engine, synth, tile);
            auto& p = c->panel;
            p.onChanged = [this] { syncCards(); rack.repaint(); };
            c->onTab = [this] { resized(); };
            p.onLayout = [this] { synth.syncValues(); synth.relayout(); resized(); };
            p.onLoadGrain = [this] { chooseGrainSample(); };
            p.onImportWt = [this] { chooseWavetable(); };
            p.onRenamed = [this] { if (onRenamed) onRenamed (wave.instrument); };
            c->view.onEnvEdit = [this] { refresh(); };
            c->view.onSynthEditBegin = [this] { synth.noteChange (nullptr); };
            board.addAndMakeVisible (*c);
            cards.push_back (std::move (c));
        }
    }
    void syncCards()
    {
        if (! cardsOn() || cards.empty()) return;
        const int k = synth.layerIndex();
        bool again = false;
        for (auto& c : cards)
        {
            c->view.instrument = selected; c->view.layer = k;
            c->panel.externalRefresh();
            c->view.repaint(); c->repaint();
            if (c->isVisible() && c->needsFit()) again = true;
        }
        updateFlow();
        if (again && boardW > 0) { board.setSize (boardW, layoutCards (boardW, boardH)); }
    }
    // ---- 0.3.209: the flow page. On top the signal flow (SOURCE > FILTER > ENVELOPES > VOICE > EFFECTS, then the modulators LFOS and MATRIX) as a strip of blocks with a live picture each;
    //      under it the editor of the chosen block: its picture at the left, as tall as its settings, the settings at the right as large as the room allows.
    void ensureFlow()
    {
        if (! flowBlocks.empty()) return;
        static const char* nm[7] = { "Oscillators", "Filter", "Envelopes", "LFOs", "Voice", "Effects", "Matrix" };
        for (int i = 0; i < 7; ++i)
        {
            auto b = std::make_unique<FlowBlock> (i + 1, nm[i], i == 3 || i == 6);
            b->onClick = [this, i] { stageSel = i; resized(); repaint(); };
            addChildComponent (*b);
            flowBlocks.push_back (std::move (b));
        }
    }
    void updateFlow()
    {
        if (flowBlocks.empty()) return;
        const int m = synth.modelShown();
        const Instrument* host = selected >= 0 && selected < (int) song.instruments.size() ? &song.instruments[(size_t) selected] : nullptr;
        if (host == nullptr) return;
        const auto& in = layers::sound (*host, synth.layerIndex());
        quick.sync (in);
        static const char* waves[] = { "Sine", "Triangle", "Saw", "Square", "Noise" };
        const juce::String d = juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 "));
        for (int i = 0; i < 7; ++i)
        {
            auto& b = *flowBlocks[(size_t) i];
            b.on = i == stageSel;
            if (i == 0)
            {
                b.title = m == 1 ? "Wavetable" : m == 2 ? "Granular" : m == 3 ? "Additive" : m == 7 ? "Vowel" : "Oscillators";
                b.body = m == 7 ? synscr::vowelLine (in)
                       : m == 1 ? juce::String (SynthTables::tableName (juce::jlimit (0, SynthTables::kTables - 1, in.wtTable)))
                       : m == 2 ? juce::String (SynthTables::textureName (juce::jlimit (0, SynthTables::kTextures - 1, in.grSource - 1)))
                       : m == 3 ? juce::String (juce::jlimit (1, (int) Instrument::kAdMax, in.adPartials)) + " partials"
                       : juce::String (waves[juce::jlimit (0, 4, (int) in.wave)]) + (in.mix2 > 0.0f ? " + " + juce::String (waves[juce::jlimit (0, 4, (int) in.wave2)]) : juce::String()) + (in.uniVoices > 1 ? d + juce::String (in.uniVoices) + " uni" : juce::String());
            }
            if (i == 1) b.body = synscr::filterSummary (in);
            if (i == 2) b.body = "A " + synscr::ms (in.attack) + d + "R " + synscr::ms (in.release);
            if (i == 3) b.body = "LFO 1" + d + juce::String (in.lfoRate, 2) + " Hz";
            if (i == 4) b.body = "Output and play";
            if (i == 5)
            {
                juce::StringArray names;
                for (int s = 0; s < Instrument::kSynFx; ++s) if (host->fxType[s] > 0 && host->fxType[s] < kNumEffects && host->fxBypass[s] == 0) names.add (effectDef (host->fxType[s]).name);
                b.body = names.isEmpty() ? juce::String ("No effects") : names.joinIntoString (", ");
            }
            if (i == 6) b.body = "Macros, matrix";
            if (i < (int) cards.size() && cards[(size_t) i]->orbSub != b.body) { cards[(size_t) i]->orbSub = b.body; cards[(size_t) i]->repaint(); }   // (Orbit Desk writes it on the round screen)
            b.repaint();
        }
    }
    // the strip: five nodes of the voice with chevrons between them, a gap, then the modulators
    void layoutFlow (juce::Rectangle<int> area, bool va)
    {
        ensureFlow(); updateFlow();
        static const int order[7] = { 0, 1, 2, 4, 5, 3, 6 };
        const int sk = synfx::skinKind();
        const int n = va ? 6 : 7, arrow = sk == 5 ? 16 : sk == 4 ? 26 : 22, modGap = sk == 5 ? 40 : sk == 4 ? 44 : 62;   // (0.3.242: Console 5 buttons, Orbit Desk pills)
        const int gaps = 4 * arrow + modGap;
        const int bw = juce::jlimit (96, sk == 5 ? 136 : sk == 4 ? 172 : 164, (area.getWidth() - gaps) / n);
        int x = area.getX() + juce::jmax (0, (area.getWidth() - (n * bw + gaps)) / 2);
        flowArrows.clear(); flowMod = { 0, 0, 0, 2 }; flowLine = { 0, 0, 0, 2 };
        for (int k = 0; k < 7; ++k)
        {
            const int ix = order[k];
            auto& b = *flowBlocks[(size_t) ix];
            const bool shown = k < n;
            b.setVisible (shown);
            if (! shown) continue;
            b.setBounds (x, area.getY(), bw, area.getHeight());
            if (k == 0) flowLine.setX (x + bw / 2);
            if (k == 4) flowLine.setWidth (x + bw / 2 - flowLine.getX());
            if (k == 5) flowMod.setX (x + bw / 2);
            if (k == n - 1) flowMod.setWidth (x + bw / 2 - flowMod.getX());
            x += bw;
            if (k < 4) { flowArrows.push_back ({ x, area.getY(), arrow, area.getHeight() }); x += arrow; }
            else if (k == 4) x += modGap;
        }
        flowLine.setY (area.getCentreY()); flowMod.setY (area.getCentreY());
    }
    int layoutCards (int vw, int vh)
    {
        const int gap = 8;
        const bool va = synth.modelShown() == 4;
        stageSel = juce::jlimit (0, va ? 5 : 6, stageSel);
        for (auto& c : cards) { c->view.instrument = selected; c->view.layer = synth.layerIndex(); c->setVisible (false); }
        auto& cd = *cards[(size_t) stageSel];
        const int tile = cd.tileNo();
        const bool pic = tile != 6 && tile != 7;
        const int W = juce::jmax (300, vw - 2 * gap), availH = juce::jmax (200, vh - 2 * gap);
        cd.availHeight = availH;
        cd.sideW = 0;
        const bool rowsCard = tile >= 1 && tile <= 5;
        const int minPic = tile <= 2 ? 190 : 150;
        const int sideMinW = synfx::skinKind() >= 4 && rowsCard ? 860 : 1100;   // 0.3.243: the two looks keep their layout (round screen / picture module at the side) in narrower windows too
        const bool orbitOn = synfx::skinKind() == 5 && pic && rowsCard && W >= sideMinW;   // 0.3.242: Orbit Desk: the picture in the middle, the settings in two columns around it
        cd.lens = orbitOn && tile == 1 && synth.modelShown() == 2;   // 0.3.257: the Granular page has the wave with its magnifier in place of the round screen
        cd.orbD = orbitOn && ! cd.lens ? juce::jlimit (220, 640, juce::jmin (availH - cd.tabsNow() - 110, W - 104 - 700)) : 0;
        if (pic && W >= sideMinW && ! orbitOn)   // 0.3.241: the picture takes 34 / 30 / 28 % of the card (by its width) and gives way, down to 240 units, until the settings fit without scrolling; narrower windows stack the picture on top
        {
            const float share = W >= 1700 ? 0.28f : W >= 1450 ? 0.30f : 0.34f;
            int pickSide = -1, lowSide = (int) ((float) W * share), lowH = 1 << 30;
            for (int side = (int) ((float) W * share); side >= 240; side -= 30)
            {
                cd.sideW = side;
                const int mh = cd.measure (W, minPic, 1.25f);
                if (mh <= availH && cd.panel.zoomNow() >= 0.97f) { pickSide = side; break; }
                if (mh < lowH) { lowH = mh; lowSide = side; }
            }
            cd.sideW = pickSide > 0 ? pickSide : lowSide;
            cd.measure (W, minPic, 1.25f);   // the picture also takes the room the rows do not need (a row is at most about 590 units long)
            const int want = cd.panel.wantedWidth(), grown = juce::jlimit (240, (int) ((float) W * 0.62f), W - 20 - want);
            if (want > 0 && grown > cd.sideW) cd.sideW = grown;
        }
        static const float tg[12] = { 2.2f, 2.0f, 1.8f, 1.6f, 1.45f, 1.3f, 1.15f, 1.0f, 0.9f, 0.8f, 0.7f, 0.6f };
        float t = rowsCard ? 1.25f : tg[11]; bool bd = false, found = rowsCard;   // (the cards with rows keep one scale; what does not fit scrolls)
        for (int pass = tile == 6 ? 0 : 1; pass < 2 && ! found; ++pass)   // (0.3.213: the effects first try two slots side by side, so the card uses its width)
            for (int ti = pass == 0 ? -1 : 0; ti < 12 && ! found; ++ti)
            {
                const float tt = ti < 0 ? juce::jmin (tg[0], std::floor ((float) (W - 12) / (2.0f * (float) FxPanel::kSmallW + 48.0f) * 50.0f) / 50.0f) : tg[ti];   // (-1: as large as two side by side allow)
                if (pass == 0 && (float) (W - 12) / tt < 2.0f * (float) FxPanel::kSmallW + 48.0f) continue;
                for (int b = 1; b >= 0 && ! found; --b)
                {
                    cd.panel.bigDials = b != 0 && tile != 6;
                    if (cd.measure (W, minPic, tt) <= availH) { t = tt; bd = cd.panel.bigDials; found = true; }
                }
            }
        cd.panel.bigDials = found ? bd : false;
        int h = cd.fit (W, minPic, t);
        if (found && h < availH && pic) cd.fit (W, juce::jmin (cd.sideNow() ? 100000 : 300, cd.view.getHeight() + (availH - h)), t);   // (the picture takes the height that is left, on top of the settings at most 300)
        if (found && ! pic && cd.getHeight() < availH) cd.setSize (cd.getWidth(), availH);   // (the effects and the matrix: the card fills the page)
        cd.setVisible (true); cd.setTopLeftPosition (gap, gap);
        return cd.getHeight() + 2 * gap;
    }
    void openPopout (int tile)
    {
        if (! synthMode || tile < 1 || tile > 5) return;
        closePopout();
        stopHeld();
        popout = std::make_unique<ScreenPopout> (song, engine, synth, tile);
        auto changed = [this] { wave.repaint(); rack.repaint(); if (popout != nullptr) { popout->picture().repaint(); popout->repaint(); } };
        auto& p = popout->settings();
        p.onChanged = changed;
        p.onLayout = [this] { synth.syncValues(); synth.relayout(); if (popout != nullptr) popout->resized(); };
        p.onLoadGrain = [this] { chooseGrainSample(); };
        p.onImportWt = [this] { chooseWavetable(); };
        p.onRenamed = [this] { if (onRenamed) onRenamed (wave.instrument); };
        popout->picture().onEnvEdit = [this] { refresh(); };
        popout->picture().onSynthEditBegin = [this] { synth.noteChange (nullptr); };
        popout->onClose = [safe = juce::Component::SafePointer<SampleView> (this), which = popout.get()]   // (later: the call comes from inside the window)
        {
            juce::MessageManager::callAsync ([safe, which] { if (safe != nullptr && safe->popout.get() == which) safe->closePopout(); });
        };
        wave.paused = true;
        addAndMakeVisible (*popout);
        popout->setBounds (getLocalBounds());
        popout->toFront (false);
        if (isShowing()) grabKeyboardFocus();
    }
public:
    // closes the pop-out window (Esc); false when none was open
    bool closePopout()
    {
        if (popout == nullptr) return false;
        popout.reset();
        wave.paused = false;
        synth.syncValues();
        wave.repaint(); rack.repaint();
        if (isShowing()) grabKeyboardFocus();
        return true;
    }
    ScreenPopout* testPopout() { return popout.get(); }
    void midiTouch (int inst) { if (inst == selected) synth.noteChange (nullptr); }   // (one step of its undo for a whole movement)
    void midiMoved (int inst) { if (isShowing() && inst == selected) { synth.externalRefresh(); wave.repaint(); rack.repaint(); } }   // a learned knob of a MIDI controller moved a setting of that synth
    void testOpenPopout (int tile) { openPopout (tile); }
    void testPollCards() { for (auto& c : cards) c->view.pollNow(); }   // dev: the pictures of the cards ask the engine now (the live screens in a screenshot)
    void testSetPicHeight (int h) { picUser = h; resized(); }   // dev: the height of the picture strip, as if dragged (0 = automatic)
    LayerRack& testRack() { return rack; }
    juce::Viewport& testRackPort() { return rackPort; }
    juce::Button& testAudition() { return auditionBtn; }

    // ---- keyboard: the computer keys play the sample (like the pattern editor), Shift+letter etc. run the edit tools ----
    int baseOctave = 3;                                    // set by the main window from the toolbar octave
    struct HeldKey { int code, note, track; };
    std::vector<HeldKey> heldKeys;
    std::function<int (int)> onKeyStrike;                  // how hard a note key was hit, 1 .. 127; -1 = not known (0.3.269)

    bool runShortcut (const juce::String& id)
    {
        if (! id.startsWith ("samp.")) return false;
        const auto k = id.substring (5);
        const bool samp = selected < (int) song.instruments.size() && song.instruments[(size_t) selected].type == Instrument::Sampler;
        if (! samp) return true;
        if (k == "reverse") reverse(); else if (k == "normalize") normalize(); else if (k == "fadein") fadeIn(); else if (k == "fadeout") fadeOut();
        else if (k == "crop") crop(); else if (k == "delete") deleteSel(); else if (k == "silence") silence(); else if (k == "repeat") repeatSel();
        else if (k == "gainup") amplify (3.0f); else if (k == "gaindown") amplify (-3.0f); else if (k == "invert") invert(); else if (k == "dc") removeDc();
        else if (k == "trim") trimSilence(); else if (k == "mono") toMono(); else if (k == "octup") resample (2.0); else if (k == "octdown") resample (0.5);
        else if (clipMode && (k == "loopsel" || k == "loopclear" || k == "slice")) return true;
        else if (k == "loopsel") loopFromSelection(); else if (k == "loopclear") clearLoop(); else if (k == "effects") showEffects();
        else if (k == "slice") showScreen (3);   // (0.3.217: the Slices screen, in place of the slicer window)
        else if (k == "selectall")
        {
            const int n = song.instruments[(size_t) selected].sample.getNumSamples();
            if (n > 0) wave.selectAll (n);
        }
        else return false;
        return true;
    }

    void stopHeld()
    {
        for (auto& h : heldKeys) engine.previewOff (h.track, h.note);
        heldKeys.clear();
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key.isKeyCode (juce::KeyPress::escapeKey) && closePopout()) return true;
        for (auto& e : Shortcuts::get().entries())
            if (e.id.startsWith ("samp.") && Shortcuts::keyMatches (e.key, key))
                return runShortcut (e.id);

        const auto m = key.getModifiers();
        if (m.isCtrlDown() || m.isAltDown() || m.isCommandDown() || selected >= (int) song.instruments.size()) return false;
        juce::String chars, vks;
        noteKeys (chars, vks, Config::get().keyLayout);
        const auto ch = juce::CharacterFunctions::toLowerCase (key.getTextCharacter());
        int off = chars.substring (0, 17).indexOfChar (ch);
        if (off < 0) { const int b = chars.substring (17).indexOfChar (ch); off = b >= 0 ? 12 + b : -1; }
        if (off < 0) return false;
        const int code = key.getKeyCode();
        for (auto& h : heldKeys) if (h.code == code) return true;   // auto-repeat
        const int note = juce::jlimit (0, 119, (baseOctave + 1) * 12 + off), track = song.numTracks - 1;
        const int strike = onKeyStrike ? onKeyStrike (code) : -1;   // (0.3.269)
        heldKeys.push_back ({ code, note, track });
        engine.previewNote (track, selected, note, strike > 0 ? juce::jlimit (0.05f, 1.0f, (float) strike / 127.0f) : 1.0f);
        return true;
    }

    bool keyStateChanged (bool) override
    {
        for (size_t i = heldKeys.size(); i-- > 0;)
            if (! juce::KeyPress::isKeyCurrentlyDown (heldKeys[i].code))
            {
                engine.previewOff (heldKeys[i].track, heldKeys[i].note);
                heldKeys.erase (heldKeys.begin() + (long) i);
            }
        return false;
    }

    void visibilityChanged() override { if (isShowing()) grabKeyboardFocus(); else stopHeld(); }
    void focusLost (FocusChangeType) override { stopHeld(); }

    std::function<void (int)> onSlice, onRecord;
    std::function<void (float)> onSetSongBpm;   // "To song": make the song tempo this one
    std::function<void (const juce::String&)> onStatus;
    std::function<void (int, int, float)> onAutomate;   // right-click a dial > Automate: instrument, parameter id (kInstrumentTrack lane), the present value 0..1 (0.3.205)
    std::function<void (int)> onChooseGrain;   // pick a file as the grain source of synth `inst` (then call setGrainSample)
    std::function<void (int)> onRenamed;       // a preset of the analog engine gave instrument `inst` a new name (the owner refreshes its list)
    std::function<void (int)> onConverted;     // sampler `inst` was turned into a granular synth (the owner refreshes its lists)
    std::function<void (int, Instrument)> onCutToNew;   // the selection of sampler `inst` was cut out: add it to the song as a new instrument
    std::function<juce::File()> sampleFolder;   // where edited samples are saved: the project's sample folder
    std::function<juce::String (int, Instrument, juce::String)> onNewPiece;   // add a sound made from sampler `inst` as a new instrument with that name: says what happened

    void showEffects (int preset = -1)
    {
        if (selected >= (int) song.instruments.size() || song.instruments[(size_t) selected].type != Instrument::Sampler
            || song.instruments[(size_t) selected].sample.getNumSamples() == 0) return;
        const int a = wave.hasSelection() ? wave.selStart() : 0, e = wave.hasSelection() ? wave.selEnd() : 0;
        auto* p = new SampleFxPanel (song, engine, selected, a, e, sampleFolder,
                                     wave.hasSelection() ? "The effect is applied to the selected range only." : "The effect is applied to the whole sample. Select a range first to process only that part.");
        p->onBeforeApply = [this] { snapshot(); };
        p->onApplied = [this] { wave.clearSelection(); refresh(); };
        p->onClose = [this] { if (fxWin != nullptr) fxWin->setVisible (false); };
        p->onNewInstrument = [this, from = selected] (Instrument piece, juce::String name) { return onNewPiece ? onNewPiece (from, std::move (piece), name) : juce::String(); };
        if (preset >= 0) p->select (preset);
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (p);
        o.dialogTitle = "Sample effects - " + song.instruments[(size_t) selected].name;
        o.componentToCentreAround = this;
        o.dialogBackgroundColour = Config::get().theme().card;
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = true;
        o.resizable = false;
        fxWin.reset (floatwin::floatWin (o.create()));
        fxWin->setVisible (true);
        fxWin->toFront (true);
    }

    void showPitchEdit()
    {
        if (selected >= (int) song.instruments.size() || song.instruments[(size_t) selected].type != Instrument::Sampler
            || song.instruments[(size_t) selected].sample.getNumSamples() == 0) return;
        const int a = wave.hasSelection() ? wave.selStart() : 0, e = wave.hasSelection() ? wave.selEnd() : 0;
        auto* p = new PitchEditPanel (song, engine, selected, a, e, sampleFolder);
        p->onBeforeApply = [this] { snapshot(); };
        p->onApplied = [this] { wave.clearSelection(); refresh(); };
        p->onClose = [this] { if (pitWin != nullptr) pitWin->setVisible (false); };
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (p);
        o.dialogTitle = "Pitch editor - " + song.instruments[(size_t) selected].name;
        o.componentToCentreAround = this;
        o.dialogBackgroundColour = Config::get().theme().card;
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = true;
        o.resizable = false;
        pitWin.reset (floatwin::floatWin (o.create()));
        pitWin->setVisible (true);
        pitWin->toFront (true);
    }

    void setInstrument (int i)
    {
        const int to = juce::jlimit (0, juce::jmax (0, (int) song.instruments.size() - 1), i);
        if (to != selected) closePopout();
        selected = to;
        wave.instrument = selected;
        wave.clearSelection();
        pitchFound = {};
        refresh();
    }

    void refresh()
    {
        if (selected >= (int) song.instruments.size()) return;
        const auto& in = song.instruments[(size_t) selected];
        attack.setValue (in.attack, juce::dontSendNotification);
        decay.setValue (in.decay, juce::dontSendNotification);
        sustain.setValue (in.sustain, juce::dontSendNotification);
        release.setValue (in.release, juce::dontSendNotification);
        gain.setValue (in.gain, juce::dontSendNotification);
        rootNote.setValue (in.rootNote, juce::dontSendNotification);
        keepBtn.setToggleState (in.keepLength, juce::dontSendNotification);
        grainSl.setValue (in.grainMs, juce::dontSendNotification);
        grainSl.setEnabled (in.keepLength);
        bpmSl.setValue (in.sampleBpm, juce::dontSendNotification); bpmSl.updateText();
        syncBtn.setToggleState (in.bpmSync, juce::dontSendNotification);
        syncMode.setSelectedId (in.syncMode + 1, juce::dontSendNotification);
        for (int k = 0; k < 4; ++k)
        {
            macroSl[k].setValue (in.macro[k], juce::dontSendNotification);
            bool used = false;
            for (int r = 0; r < Instrument::kMods; ++r) if (in.mmSrc[r] == modsys::SrcMacro1 + k && in.mmDst[r] != 0) used = true;
            if (macroSl[k].getProperties().set ("used", used)) macroSl[k].repaint();
        }
        refreshTempoUi();
        waveCombo.setSelectedItemIndex ((int) in.wave, juce::dontSendNotification);
        waveCombo.setEnabled (in.type == Instrument::Synth);
        updateTools();
        rootNote.setEnabled (in.type == Instrument::Sampler);
        synth.setInstrument (selected);
        const bool nowSynth = in.type == Instrument::Synth;
        if (! nowSynth) closePopout();
        if (nowSynth != synthMode || nowSynth) { synthMode = nowSynth; resized(); }
        if (overview != nullptr && ! synthMode) { overview->invalidate(); ruler->repaint(); placeSelBar(); loopView->invalidate(); seamView->repaint(); refreshLoopUi(); refreshEnvUi(); sliHow = -1; sliForceLit = -1; if (sliceView != nullptr) sliceView->invalidate(); refreshSliUi(); }
        syncLayer();
        repaint();
        if (onContext) onContext();
    }
    int getSelected() const { return selected; }
    std::function<void()> onContext;   // the instrument shown (or its kind / name) may have changed: the floating window updates its title and size from this

    // Undo / redo of sample edits: every operation below stores the state of the instrument's sample first
    struct SampleState { int inst = 0; juce::AudioBuffer<float> buf; double rate = 44100.0; int loopA = 0, loopB = 0; std::vector<int> slices; juce::String source; bool edited = false;
                         int loopMode = 0; float loopXfade = 0.0f; bool loopInRel = false; int smpStart = 0; };
    std::vector<SampleState> undoStack, redoStack;

    bool capture (SampleState& st) const
    {
        const juce::ScopedLock sl (song.lock);
        if (selected >= (int) song.instruments.size()) return false;
        const auto& in = song.instruments[(size_t) selected];
        if (in.type != Instrument::Sampler || in.sample.getNumSamples() == 0) return false;
        st.inst = selected; st.buf = in.sample; st.rate = in.sampleRate; st.loopA = in.loopStart; st.loopB = in.loopEnd;
        st.slices = in.slices; st.source = in.source; st.edited = in.sampleEdited;
        st.loopMode = in.loopMode; st.loopXfade = in.loopXfade; st.loopInRel = in.loopInRel; st.smpStart = in.smpStart;
        return true;
    }
    void snapshot()
    {
        SampleState st;
        if (! capture (st)) return;
        if (onSampleEdited) onSampleEdited();
        undoStack.push_back (std::move (st));
        if (undoStack.size() > 12) undoStack.erase (undoStack.begin());   // (a long sample is a few MB per step)
        redoStack.clear();
        if (overview != nullptr) overview->invalidate();   // (the edit follows: the outline of the whole sample is made again)
        updateTools();
    }
    void restore (const SampleState& st)
    {
        if (onSampleEdited) onSampleEdited();
        {
            const juce::ScopedLock sl (song.lock);
            if (st.inst >= (int) song.instruments.size()) return;
            auto& in = song.instruments[(size_t) st.inst];
            in.sample = st.buf; in.sampleRate = st.rate; in.loopStart = st.loopA; in.loopEnd = st.loopB;
            in.slices = st.slices; in.source = st.source; in.sampleEdited = st.edited;
            in.loopMode = st.loopMode; in.loopXfade = st.loopXfade; in.loopInRel = st.loopInRel; in.smpStart = st.smpStart;
        }
        if (st.inst != selected) setInstrument (st.inst);
        wave.clearSelection();
        refresh();
    }
    void showAdvancedSynth() { synth.setAdvanced (true); resized(); }   // (dev screenshots)
    void showModPage (bool on) { synth.testPickPage (on ? 1 : 0); resized(); }   // (dev screenshots: the MOD page of the synth)
    void refreshFxPictures() { synth.refreshFxPictures(); }
    void showSynthPage (int page) { synth.testPickPage (page); resized(); }       // (dev screenshots: 0 SOUND, 1 MOD, 2 FX, 3 PLAY)
    juce::Component* filmStage (int s) { return s >= 0 && s < (int) flowBlocks.size() ? flowBlocks[(size_t) s].get() : nullptr; }   // dev (LessonFilm.inc): the tab of a card
    void setStage (int s) { stageSel = s; resized(); }   // (dev screenshots: a tab of the card page)
    juce::Component* filmCtl (const juce::String& key) { return stageSel >= 0 && stageSel < (int) cards.size() ? cards[(size_t) stageSel]->panel.filmCtl (key) : nullptr; }   // dev (TechnoFilm.inc)
    juce::StringArray filmKeys() { return stageSel >= 0 && stageSel < (int) cards.size() ? cards[(size_t) stageSel]->panel.filmKeys() : juce::StringArray(); }
    // 0.3.244 self-test: Orbit Desk on the card page of the envelopes: the ring around the round screen sets the attack (a click at 3 o'clock = 25 %, a drag on to
    // just before the top = nearly 100 % and not round past it), the lit arc reaches the whole way at 100 %, and an attack of 0 has no width in the picture
    juce::String testOrbitRing()
    {
        juce::StringArray bad;
        auto& cfg = Config::get();
        const bool keepClassic = sForceClassic; const int keepSkin = cfg.synthSkin, keepStage = stageSel;
        sForceClassic = false; cfg.synthSkin = 5; synfx::refreshSkin();
        setBounds (0, 0, 1590, 980); stageSel = 2; resized();
        auto& cd = *cards[(size_t) stageSel];
        auto* hs = cd.panel.heroSl;
        if (! cd.orbNow()) bad.add ("no round screen on the envelope card");
        else if (hs == nullptr) bad.add ("the envelope card has no first dial");
        else
        {
            const auto d = cd.disc(); const auto c = d.getCentre(); const float R = d.getWidth() * 0.5f;
            const auto now = juce::Time::getCurrentTime();
            auto ev = [&] (juce::Point<float> at, juce::Point<float> from) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &cd, &cd, now, from, now, 1, at != from); };
            auto ringPt = [&] (float frac) { const float a = frac * juce::MathConstants<float>::twoPi; return juce::Point<float> (c.x + R * std::sin (a), c.y - R * std::cos (a)); };
            if (cd.getComponentAt (ringPt (0.25f).toInt()) != &cd) bad.add ("something else takes the clicks on the ring");
            const auto p1 = ringPt (0.25f);
            cd.mouseDown (ev (p1, p1));
            const float v1 = (float) hs->valueToProportionOfLength (hs->getValue());
            if (std::abs (v1 - 0.25f) > 0.02f) bad.add ("a click at 3 o'clock gives " + juce::String (v1, 3));
            for (float f : { 0.5f, 0.8f, 0.97f, 0.03f }) cd.mouseDrag (ev (ringPt (f), p1));   // (the last step goes past the top: it must stay at the end)
            cd.mouseUp (ev (ringPt (0.03f), p1));
            const float v2 = (float) hs->valueToProportionOfLength (hs->getValue());
            if (v2 < 0.96f) bad.add ("a drag round to the top gives " + juce::String (v2, 3));
            if (synscr::envWidthA (0.0f, synscr::kEnvTimeAD, synscr::kEnvShare) != 0.0f) bad.add ("an attack of 0 still has a width");
            if (std::abs (synscr::envTimeA (synscr::envWidthA (0.3f, synscr::kEnvTimeAD, synscr::kEnvShare), synscr::kEnvTimeAD, synscr::kEnvShare) - 0.3f) > 0.001f) bad.add ("the width of the attack does not turn back into its time");
        }
        {   // 0.3.246: the LFO card shows the LFO of the chosen tab alone
            stageSel = 3; auto& lc = *cards[(size_t) stageSel];
            for (int tab : { 0, 3, 4, 1 })
            {
                lc.panel.srcTab = tab; resized();
                if (lc.view.lfoPick != tab) bad.add ("the LFO card shows LFO " + juce::String (lc.view.lfoPick + 1) + " on the tab of LFO " + juce::String (tab + 1));
            }
            lc.panel.srcTab = 0;
            if (cards[2]->view.lfoPick != -1) bad.add ("the envelope card thinks it shows an LFO");
        }
        sForceClassic = keepClassic; cfg.synthSkin = keepSkin; synfx::refreshSkin(); stageSel = keepStage; resized();
        return bad.isEmpty() ? juce::String ("ok") : "FAIL " + bad.joinIntoString ("; ");
    }
    // 0.3.254 self-test: the mouth of the Vowel engine (the card's tab VOICE): every part is taken by the mouse where it is drawn, a drag changes that part and no other,
    // a double-click sets it back, the ring around the screen keeps its clicks, and the A | B switch chooses the vowel of the tongue
    juce::String testMouth()
    {
        if (selected < 0 || selected >= (int) song.instruments.size()) return "FAIL no instrument";
        juce::StringArray bad;
        auto& cfg = Config::get();
        const bool keepClassic = sForceClassic; const int keepSkin = cfg.synthSkin, keepStage = stageSel;
        const Instrument keepIn = song.instruments[(size_t) selected];
        { const juce::ScopedLock sl (song.lock); Instrument v; v.type = Instrument::Synth; v.engine = 7; v.vwX = 0.4f; v.vwY = 0.4f; v.vwRound = 0.3f; song.instruments[(size_t) selected] = v; }
        sForceClassic = false; cfg.synthSkin = 5; synfx::refreshSkin();
        setBounds (0, 0, 1747, 1000); setInstrument (selected); stageSel = 0; resized();
        auto& cd = *cards[0];
        cd.panel.srcTab = 1; resized();
        auto& in = song.instruments[(size_t) selected];
        auto& wv = cd.view;
        if (! cd.orbNow() || wv.vowelPick != 1 || ! wv.mouthShown()) bad.add ("the tab VOICE does not show the mouth");
        else
        {
            const synscr::BareScope bareNow (wv.roundMask);
            const auto now = juce::Time::getCurrentTime();
            auto ev = [&] (juce::Point<float> at, juce::Point<float> from, int clicks) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &wv, &wv, now, from, now, clicks, at != from); };
            auto list = [] (const synscr::MouthVals& v) { return std::array<float, 13> { v.x, v.y, v.round, v.lip, v.jaw, v.tip, v.teeth, v.palate, v.nasal, v.throat, v.shift, v.breath, v.tension }; };
            static const unsigned mine[] = { 0, 3, 1 << 5, (1 << 2) | (1 << 3), 1 << 6, 1 << 4, 1 << 7, 1 << 8, 1 << 9, 1 << 10, (1 << 11) | (1 << 12) };   // (the values each part sets)
            static const float go[][2] = { {}, { 14, 8 }, { 0, -14 }, { -14, 10 }, { 0, -14 }, { 0, 12 }, { 0, -12 }, { 0, 14 }, { 12, 0 }, { 0, -14 }, { 30, -30 } };   // (pixels)
            for (int p = 1; p < synscr::kMouthParts; ++p)
            {
                const juce::String who = synscr::mouthPartName (p);
                const auto c = wv.mouthGeo().at (p);
                if (! wv.getLocalBounds().toFloat().contains (c) || cd.getComponentAt ((c + wv.getPosition().toFloat()).toInt()) != &wv) { bad.add (who + " cannot be reached"); continue; }
                const auto a = list (synscr::MouthVals::of (in, false));
                const juce::Point<float> to (c.x + go[p][0], c.y + go[p][1]);
                wv.mouseDown (ev (c, c, 1)); wv.mouseDrag (ev (to, c, 1)); wv.mouseUp (ev (to, c, 1));
                const auto b = list (synscr::MouthVals::of (in, false));
                for (int k = 0; k < 13; ++k)
                {
                    const bool want = (mine[p] >> k) & 1u, moved = a[(size_t) k] != b[(size_t) k];
                    if (want != moved) bad.add (who + (want ? " does not move value " : " also moves value ") + juce::String (k));
                }

                const auto d = wv.mouthGeo().at (p);
                wv.mouseDown (ev (d, d, 1)); wv.mouseUp (ev (d, d, 1)); wv.mouseDown (ev (d, d, 2)); wv.mouseDoubleClick (ev (d, d, 2)); wv.mouseUp (ev (d, d, 2));
                if (p != synscr::MpTongue && synscr::mouthChanged (in, p, false)) bad.add (who + ": a double-click does not set it back");
                if (p == synscr::MpTongue) { const juce::ScopedLock sl (song.lock); in.vwX = 0.4f; in.vwY = 0.4f; }
            }
            {   // vowel B
                const auto c = wv.mouthGeo().chip (1).getCentre();
                wv.mouseDown (ev (c, c, 1)); wv.mouseUp (ev (c, c, 1));
                const float xa = in.vwX, xb = in.vwXB;
                const auto t = wv.mouthGeo().at (synscr::MpTongue); const juce::Point<float> to (t.x + (xb > 0.5f ? -25.0f : 25.0f), t.y);
                wv.mouseDown (ev (t, t, 1)); wv.mouseDrag (ev (to, t, 1)); wv.mouseUp (ev (to, t, 1));
                if (! wv.mouthB() || in.vwX != xa || in.vwXB == xb) bad.add ("the switch to vowel B");
                wv.mouthSide = -1;
            }
            {   // nothing under the mouse: nothing changes
                const auto a = list (synscr::MouthVals::of (in, false));
                const juce::Point<float> c = wv.mouthGeo().P (0.82f, 0.45f), to (c.x - 40.0f, c.y - 40.0f);
                wv.mouseDown (ev (c, c, 1)); wv.mouseDrag (ev (to, c, 1)); wv.mouseUp (ev (to, c, 1));
                if (a != list (synscr::MouthVals::of (in, false))) bad.add ("a drag beside the mouth changes it");
            }
            const auto dc = cd.disc(); const float R = dc.getWidth() * 0.5f;
            for (float an : { 0.8f, 1.57f, 2.4f, 3.1f, 3.9f, 5.0f })
                if (cd.getComponentAt ((dc.getCentre() + juce::Point<float> (std::sin (an), -std::cos (an)) * (R - 8.0f)).toInt()) == &wv) { bad.add ("the picture takes clicks of the ring"); break; }
            if (! testSynth().canUndo()) bad.add ("a drag makes no undo step");
        }
        for (float side : { 230.0f, 460.0f })   // the handles do not stand on each other, whatever the vowel
            for (float x = 0.0f; x <= 1.0f; x += 0.25f)
                for (float y = 0.0f; y <= 1.0f; y += 0.25f)
                {
                    const float pl[3] { x, y, 0.5f };
                    const synscr::MouthGeo mg ({ 0.0f, 0.0f, side * 0.84f, side * 0.74f }, Instrument(), pl);
                    for (int p = 1; p < synscr::kMouthParts; ++p)
                    {
                        if (mg.hit (mg.at (p)) != p) bad.add (juce::String (synscr::mouthPartName (p)) + " is hidden by another part");
                        for (int q = 1; q < p; ++q) if (mg.at (p).getDistanceFrom (mg.at (q)) < side * 0.035f) bad.add (juce::String (synscr::mouthPartName (p)) + " stands on " + synscr::mouthPartName (q) + " at " + juce::String (x, 2) + " / " + juce::String (y, 2));
                    }
                }
        { const juce::ScopedLock sl (song.lock); song.instruments[(size_t) selected] = keepIn; }
        cd.panel.srcTab = 0;
        sForceClassic = keepClassic; cfg.synthSkin = keepSkin; synfx::refreshSkin(); stageSel = keepStage; setInstrument (selected); resized();
        return bad.isEmpty() ? juce::String ("ok") : "FAIL " + bad.joinIntoString ("; ");
    }
    // 0.3.257 self-test: the wave of the Granular page: no round screen, the picture stands free of the settings on every tab and in every size, Position and Spray follow the mouse
    // (on the whole sound and under the magnifier, which stands still meanwhile), the zoom, the double-clicks, undo; another engine gets its round screen back
    juce::String testLens()
    {
        if (selected < 0 || selected >= (int) song.instruments.size()) return "FAIL no instrument";
        juce::StringArray bad;
        auto& cfg = Config::get();
        const bool keepClassic = sForceClassic; const int keepSkin = cfg.synthSkin, keepStage = stageSel;
        const Instrument keepIn = song.instruments[(size_t) selected];
        { const juce::ScopedLock sl (song.lock); Instrument v; v.type = Instrument::Synth; v.engine = 2; v.grSource = 3; song.instruments[(size_t) selected] = v; }
        sForceClassic = false; cfg.synthSkin = 5; synfx::refreshSkin();
        setBounds (0, 0, 1747, 1000); setInstrument (selected); stageSel = 0; resized();
        auto& cd = *cards[0];
        auto& in = song.instruments[(size_t) selected];
        auto& wv = cd.view;
        for (int size = 0; size < 4; ++size)
            for (int tab = 0; tab < 4; ++tab)
            {
                static const int dims[4][2] = { { 1747, 1000 }, { 1300, 760 }, { 2400, 1300 }, { 1180, 640 } };
                setBounds (0, 0, dims[size][0], dims[size][1]); cd.panel.srcTab = tab; resized();
                const juce::String who = "tab " + juce::String (tab) + " at " + juce::String (dims[size][0]) + ": ";
                if (! cd.lensNow() || cd.orbNow() || ! wv.lensOn() || ! wv.isVisible()) { bad.add (who + "no wave card"); continue; }
                if (! cd.getLocalBounds().contains (wv.getBounds())) bad.add (who + "the wave card sticks out");
                if (wv.getWidth() < 420 || wv.getHeight() < 180) bad.add (who + "the wave card is too small (" + wv.getBounds().toString() + ")");
                int shown = 0;
                for (auto* c : cd.panel.getChildren())
                    if (c->isVisible() && ! c->getBounds().isEmpty())
                    {
                        ++shown;
                        const auto b = c->getBounds().translated (cd.panel.getX(), cd.panel.getY());
                        if (b.intersects (wv.getBounds())) bad.add (who + c->getName() + " stands under the wave");
                        if (b.getRight() > cd.getWidth()) bad.add (who + c->getName() + " sticks out");
                        for (auto* o : cd.panel.getChildren()) if (o != c && o->isVisible() && ! o->getBounds().isEmpty() && o->getBounds().reduced (3).intersects (c->getBounds().reduced (3))) bad.add (who + c->getName() + " stands on " + o->getName());
                    }
                if (shown < 3) bad.add (who + "only " + juce::String (shown) + " settings");
                const auto q = wv.lens.geo (wv.getLocalBounds().toFloat());
                if (q.close.getHeight() < 50.0f || q.wave.getHeight() < 24.0f) bad.add (who + "the close-up is too low");
            }
        setBounds (0, 0, 1747, 1000); cd.panel.srcTab = 0; resized();
        if (bad.isEmpty())
        {
            const auto now = juce::Time::getCurrentTime();
            auto ev = [&] (juce::Point<float> at, juce::Point<float> from, int clicks) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &wv, &wv, now, from, now, clicks, false); };
            auto pull = [&] (juce::Point<float> p, juce::Point<float> to) { wv.mouseDown (ev (p, p, 1)); if (to != p) wv.mouseDrag (ev (to, p, 1)); wv.mouseUp (ev (to, p, 1)); };
            auto twice = [&] (juce::Point<float> p) { wv.mouseDown (ev (p, p, 1)); wv.mouseUp (ev (p, p, 1)); wv.mouseDown (ev (p, p, 2)); wv.mouseDoubleClick (ev (p, p, 2)); wv.mouseUp (ev (p, p, 2)); };
            auto close = [&] (float v, float want, float by, const juce::String& what) { if (std::abs (v - want) > by) bad.add (what + " gives " + juce::String (v, 4) + " (want " + juce::String (want, 4) + ")"); };
            const auto all = wv.getLocalBounds().toFloat();
            const auto q = wv.lens.geo (all);
            if (cd.getComponentAt ((q.close.getCentre() + wv.getPosition().toFloat()).toInt()) != &wv) bad.add ("something else takes the clicks on the close-up");
            const juce::Point<float> s8 (q.ix + q.iw * 0.8f, q.strip.getCentreY()), s3 (q.ix + q.iw * 0.3f, q.strip.getCentreY());
            pull (s8, s8); close (in.grPos, 0.8f, 0.003f, "a click on the whole sound");
            pull (s8, s3); close (in.grPos, 0.3f, 0.003f, "a drag on the whole sound");
            if (! testSynth().canUndo()) bad.add ("a drag makes no undo step");
            testSynth().undo(); close (in.grPos, 0.8f, 0.003f, "undo of a drag"); testSynth().redo();
            { const juce::ScopedLock sl (song.lock); in.grPos = 0.5f; in.grSpray = 0.1f; }
            float a = 0.0f, b = 0.0f; wv.lens.range (in, wv.lensSrc(), a, b);
            if (! (a < 0.45f && b > 0.55f)) bad.add ("the close-up does not show the spray");
            const float y = q.wave.getCentreY();
            pull ({ wv.lens.closeX (q, a, b, 0.47f), y - 30.0f }, { wv.lens.closeX (q, a, b, 0.52f), y - 30.0f }); close (in.grPos, 0.52f, 0.002f, "a drag in the close-up");
            wv.lens.range (in, wv.lensSrc(), a, b);
            { juce::Point<float> p (wv.lens.gripX (q, in, a, b, true), y); pull (p, { wv.lens.closeX (q, a, b, in.grPos + 0.02f), y }); close (in.grSpray, 0.04f, 0.011f, "the right grip"); }
            close (in.grPos, 0.52f, 0.002f, "a grip moves Position: it");
            wv.lens.range (in, wv.lensSrc(), a, b);
            { juce::Point<float> p (wv.lens.gripX (q, in, a, b, false), y); pull (p, { wv.lens.closeX (q, a, b, in.grPos - 0.05f), y }); close (in.grSpray, 0.1f, 0.011f, "the left grip"); }
            wv.lens.range (in, wv.lensSrc(), a, b);
            { juce::Point<float> p (wv.lens.gripX (q, in, a, b, true), y); pull (p, { wv.lens.closeX (q, a, b, in.grPos), y }); close (in.grSpray, 0.0f, 0.001f, "a grip pushed to the line"); }
            wv.lens.range (in, wv.lensSrc(), a, b);
            { juce::Point<float> p (wv.lens.gripX (q, in, a, b, true), y); pull (p, { p.x + 80.0f, y }); if (in.grSpray < 0.005f) bad.add ("Spray cannot be pulled open from 0"); wv.lens.range (in, wv.lensSrc(), a, b); twice ({ wv.lens.gripX (q, in, a, b, true), y }); close (in.grSpray, Instrument().grSpray, 0.001f, "a double-click on a grip"); }
            wv.lens.range (in, wv.lensSrc(), a, b); const float was = b - a;
            for (int i = 0; i < 60; ++i) pull (q.plus.getCentre(), q.plus.getCentre());
            wv.lens.range (in, wv.lensSrc(), a, b); if (! (b - a < was * 0.2f && b - a > 0.0f)) bad.add ("the + button: " + juce::String (b - a, 5));
            for (int i = 0; i < 60; ++i) pull (q.minus.getCentre(), q.minus.getCentre());
            wv.lens.range (in, wv.lensSrc(), a, b); if (b - a < 0.999f || a != 0.0f) bad.add ("the - button does not show everything");
            pull (q.plus.getCentre(), q.plus.getCentre()); wv.lens.range (in, wv.lensSrc(), a, b); if (b - a > 0.999f) bad.add ("after many turns of - the + button does nothing");
            twice ({ q.ix + q.iw * 0.9f, q.wave.getY() + 4.0f }); close (in.grPos, Instrument().grPos, 0.001f, "a double-click in the close-up"); if (wv.lens.zoomStep != 0) bad.add ("the double-click keeps the zoom");
            // every corner of the settings can be drawn
            for (float pos : { 0.0f, 0.5f, 1.0f })
                for (float spray : { 0.0f, 0.4f, 1.0f })
                    for (float ms : { 5.0f, 80.0f, 1000.0f })
                        for (int src : { 0, 1, 4 })
                        {
                            { const juce::ScopedLock sl (song.lock); in.grPos = pos; in.grSpray = spray; in.grSize = ms; in.grSource = src; in.grDensity = ms > 500.0f ? 200.0f : 25.0f; in.grScan = pos; in.grRange = 0.4f; }
                            wv.lens.range (in, wv.lensSrc(), a, b);
                            if (! (a >= 0.0f && b <= 1.0001f && b > a && a <= pos + 1.0e-4f && b >= pos - 1.0e-4f)) bad.add ("the close-up at position " + juce::String (pos) + ": " + juce::String (a, 3) + " to " + juce::String (b, 3));
                            juce::ignoreUnused (wv.createComponentSnapshot (wv.getLocalBounds()));
                        }
        }
        { const juce::ScopedLock sl (song.lock); in.engine = 1; }
        setInstrument (selected); resized();
        if (cd.lensNow() || wv.lensOn() || ! cd.orbNow()) bad.add ("the wavetable engine has no round screen any more");
        { const juce::ScopedLock sl (song.lock); song.instruments[(size_t) selected] = keepIn; }
        cd.panel.srcTab = 0;
        sForceClassic = keepClassic; cfg.synthSkin = keepSkin; synfx::refreshSkin(); stageSel = keepStage; setInstrument (selected); resized();
        return bad.isEmpty() ? juce::String ("ok") : "FAIL " + bad.joinIntoString ("; ");
    }
    void testMouthHot (int part, int side) { if (! cards.empty()) { auto& v = cards[0]->view; v.mouthHot = part; v.mouthOver = part != 0; v.mouthSide = side; v.repaint(); } }   // (dev screenshots)
    void setStageTab (int t) { if (t >= 0 && stageSel >= 0 && stageSel < (int) cards.size()) { cards[(size_t) stageSel]->panel.srcTab = t; resized(); } }   // (dev screenshots: a tab inside that card)
    bool synthSelected() const { return selected >= 0 && selected < (int) song.instruments.size() && song.instruments[(size_t) selected].type == Instrument::Synth; }
    void undo()
    {
        if (synthSelected()) { synth.undo(); return; }   // a synth: its knobs have their own history
        if (undoStack.empty()) return;
        auto st = std::move (undoStack.back()); undoStack.pop_back();
        const int keep = selected; selected = st.inst;
        SampleState now; if (capture (now)) redoStack.push_back (std::move (now));
        selected = keep;
        restore (st);
    }
    void redo()
    {
        if (synthSelected()) { synth.redo(); return; }
        if (redoStack.empty()) return;
        auto st = std::move (redoStack.back()); redoStack.pop_back();
        const int keep = selected; selected = st.inst;
        SampleState now; if (capture (now)) undoStack.push_back (std::move (now));
        selected = keep;
        restore (st);
    }
    void clearHistory() { undoStack.clear(); redoStack.clear(); updateTools(); }

    // Sample menu operations (whole sample, or the selected range where it makes sense)
    void reverse() { withBuffer ([&] (juce::AudioBuffer<float>& b, int a, int e) { for (int c = 0; c < b.getNumChannels(); ++c) std::reverse (b.getWritePointer (c) + a, b.getWritePointer (c) + e); }); }
    void normalize()
    {
        withBuffer ([&] (juce::AudioBuffer<float>& b, int a, int e)   // (0.3.214: the selection, else the whole sample)
        {
            float peak = 0.0f;
            for (int c = 0; c < b.getNumChannels(); ++c) peak = juce::jmax (peak, b.getMagnitude (c, a, e - a));
            if (peak > 0.0001f) for (int c = 0; c < b.getNumChannels(); ++c) b.applyGain (c, a, e - a, 1.0f / peak);
        });
    }
    void fadeIn() { withBuffer ([&] (juce::AudioBuffer<float>& b, int a, int e) { for (int c = 0; c < b.getNumChannels(); ++c) b.applyGainRamp (c, a, e - a, 0.0f, 1.0f); }); }
    void fadeOut() { withBuffer ([&] (juce::AudioBuffer<float>& b, int a, int e) { for (int c = 0; c < b.getNumChannels(); ++c) b.applyGainRamp (c, a, e - a, 1.0f, 0.0f); }); }
    void crop()
    {
        if (! wave.hasSelection()) return;
        snapshot();
        editInst ([&] (Instrument& in)
        {
            const int a = wave.selStart(), n = wave.selEnd() - a;
            juce::AudioBuffer<float> nb (in.sample.getNumChannels(), n);
            for (int c = 0; c < nb.getNumChannels(); ++c) nb.copyFrom (c, 0, in.sample, c, a, n);
            in.sample = std::move (nb);
            in.sampleEdited = true;
            movePoints (in, [a, n] (int p) { return juce::jlimit (0, n, p - a); });
        });
        wave.clearSelection();
    }
    void deleteSel()
    {
        if (! wave.hasSelection()) return;
        snapshot();
        editInst ([&] (Instrument& in)
        {
            const int a = wave.selStart(), e = wave.selEnd(), len = in.sample.getNumSamples();
            juce::AudioBuffer<float> nb (in.sample.getNumChannels(), len - (e - a));
            for (int c = 0; c < nb.getNumChannels(); ++c)
            {
                nb.copyFrom (c, 0, in.sample, c, 0, a);
                nb.copyFrom (c, a, in.sample, c, e, len - e);
            }
            in.sample = std::move (nb);
            in.sampleEdited = true;
            movePoints (in, [a, e] (int p) { return p >= e ? p - (e - a) : p > a ? a : p; });
        });
        wave.clearSelection();
    }
    // The selection leaves this sample and becomes a new sampler instrument (the owner saves its WAV and adds it to the song).
    void cutToNew()
    {
        if (! wave.hasSelection() || ! onCutToNew) return;
        if ((int) song.instruments.size() >= kMaxInstruments) return;
        snapshot();
        Instrument piece;
        const int inst = selected;
        editInst ([&] (Instrument& in) { piece = in.cutRange (wave.selStart(), wave.selEnd()); });
        if (piece.type != Instrument::Sampler || piece.sample.getNumSamples() == 0) return;
        wave.clearSelection();
        refresh();
        onCutToNew (inst, std::move (piece));
    }

    void silence() { withBuffer ([&] (juce::AudioBuffer<float>& b, int a, int e) { for (int c = 0; c < b.getNumChannels(); ++c) b.clear (c, a, e - a); }); }
    void invert() { withBuffer ([&] (juce::AudioBuffer<float>& b, int a, int e) { for (int c = 0; c < b.getNumChannels(); ++c) juce::FloatVectorOperations::negate (b.getWritePointer (c) + a, b.getReadPointer (c) + a, e - a); }); }
    void amplify (float db) { withBuffer ([&] (juce::AudioBuffer<float>& b, int a, int e) { for (int c = 0; c < b.getNumChannels(); ++c) b.applyGain (c, a, e - a, juce::Decibels::decibelsToGain (db)); }); }
    void removeDc()
    {
        withBuffer ([&] (juce::AudioBuffer<float>& b, int, int)
        {
            for (int c = 0; c < b.getNumChannels(); ++c)
            {
                const int n = b.getNumSamples();
                double sum = 0.0; const auto* p = b.getReadPointer (c);
                for (int i = 0; i < n; ++i) sum += p[i];
                juce::FloatVectorOperations::add (b.getWritePointer (c), (float) -(sum / n), n);
            }
        }, false);
    }
    void toMono()
    {
        snapshot();
        editInst ([&] (Instrument& in)
        {
            if (in.type != Instrument::Sampler || in.sample.getNumChannels() < 2) return;
            auto* l = in.sample.getWritePointer (0); const auto* r = in.sample.getReadPointer (1);
            for (int i = 0; i < in.sample.getNumSamples(); ++i) l[i] = 0.5f * (l[i] + r[i]);
            in.sample.setSize (1, in.sample.getNumSamples(), true);
            in.sampleEdited = true;
        });
        wave.repaint();
    }
    // Cuts leading and trailing silence
    void trimSilence()
    {
        snapshot();
        editInst ([&] (Instrument& in)
        {
            if (in.type != Instrument::Sampler || in.sample.getNumSamples() == 0) return;
            const int len = in.sample.getNumSamples();
            const float thr = 0.002f;
            auto loud = [&] (int i) { for (int c = 0; c < in.sample.getNumChannels(); ++c) if (std::abs (in.sample.getSample (c, i)) > thr) return true; return false; };
            int a = 0, e = len;
            while (a < len && ! loud (a)) ++a;
            while (e > a && ! loud (e - 1)) --e;
            if (e <= a || (a == 0 && e == len)) return;
            juce::AudioBuffer<float> nb (in.sample.getNumChannels(), e - a);
            for (int c = 0; c < nb.getNumChannels(); ++c) nb.copyFrom (c, 0, in.sample, c, a, e - a);
            in.sample = std::move (nb);
            in.loopStart = in.loopEnd = 0;
            in.smpStart = juce::jlimit (0, e - a, in.smpStart - a);
            in.sampleEdited = true;
        });
        wave.clearSelection();
    }
    // Plays the sample (or the selection) faster / slower by resampling: ratio 2 = an octave up and half the length
    void resample (double ratio)
    {
        withBuffer ([&] (juce::AudioBuffer<float>& b, int a, int e)
        {
            const int n = e - a, nn = juce::jmax (1, (int) std::lround (n / ratio)), total = b.getNumSamples();
            juce::AudioBuffer<float> nb (b.getNumChannels(), total - n + nn);
            for (int c = 0; c < nb.getNumChannels(); ++c)
            {
                nb.copyFrom (c, 0, b, c, 0, a);
                nb.copyFrom (c, a + nn, b, c, e, total - e);
                const auto* src = b.getReadPointer (c) + a; auto* dst = nb.getWritePointer (c) + a;
                for (int i = 0; i < nn; ++i)
                {
                    const double pos = i * ratio; const int i0 = (int) pos, i1 = juce::jmin (n - 1, i0 + 1); const float f = (float) (pos - i0);
                    dst[i] = src[juce::jmin (n - 1, i0)] * (1.0f - f) + src[i1] * f;
                }
            }
            b = std::move (nb);
        });
        wave.clearSelection();
    }
    // Repeats the selection once more right after itself
    void repeatSel()
    {
        if (! wave.hasSelection()) return;
        snapshot();
        editInst ([&] (Instrument& in)
        {
            const int a = wave.selStart(), e = wave.selEnd(), n = e - a, len = in.sample.getNumSamples();
            juce::AudioBuffer<float> nb (in.sample.getNumChannels(), len + n);
            for (int c = 0; c < nb.getNumChannels(); ++c)
            {
                nb.copyFrom (c, 0, in.sample, c, 0, e);
                nb.copyFrom (c, e, in.sample, c, a, n);
                nb.copyFrom (c, e + n, in.sample, c, e, len - e);
            }
            in.sample = std::move (nb);
            in.sampleEdited = true;
        });
    }
    void loopFromSelection()
    {
        if (! wave.hasSelection()) return;
        snapshot();
        editInst ([&] (Instrument& in) { in.loopStart = wave.selStart(); in.loopEnd = wave.selEnd(); });
        wave.repaint();
    }
    void clearLoop() { snapshot(); editInst ([&] (Instrument& in) { in.loopStart = in.loopEnd = 0; }); wave.repaint(); }

    // ---- 0.3.214: copy, cut and paste of a range of the sample (one clipboard for all the sample instruments of the program)
    static juce::AudioBuffer<float>& clipBuffer() { static juce::AudioBuffer<float> b; return b; }
    static double& clipRate() { static double r = 44100.0; return r; }
    bool samplerShown() const { return selected >= 0 && selected < (int) song.instruments.size() && song.instruments[(size_t) selected].type == Instrument::Sampler; }
    void copySel()
    {
        if (! samplerShown() || ! wave.hasSelection()) return;
        {
            const juce::ScopedLock sl (song.lock);
            const auto& in = song.instruments[(size_t) selected];
            const int a = juce::jmax (0, wave.selStart()), n = juce::jmin (wave.selEnd(), in.sample.getNumSamples()) - a;
            if (n <= 0) return;
            auto& cb = clipBuffer();
            cb.setSize (in.sample.getNumChannels(), n);
            for (int c = 0; c < cb.getNumChannels(); ++c) cb.copyFrom (c, 0, in.sample, c, a, n);
            clipRate() = in.sampleRate;
        }
        updateTools();
    }
    void cutSel() { if (! samplerShown() || ! wave.hasSelection()) return; copySel(); deleteSel(); }
    // The clipboard goes over the selection, else in at the dashed line (the last click), else at the end; the loop and the slices after it move along.
    void pasteClip()
    {
        auto& cb = clipBuffer();
        if (! samplerShown() || cb.getNumSamples() == 0) return;
        snapshot();
        int at = 0, n = 0;
        editInst ([&] (Instrument& in)
        {
            const int len = in.sample.getNumSamples();
            if (len == 0 || in.sampleRate <= 0.0) in.sampleRate = clipRate();
            juce::AudioBuffer<float> src;   // the clipboard at the rate of this sample
            const double ratio = clipRate() / in.sampleRate;
            if (std::abs (ratio - 1.0) < 1.0e-6) src.makeCopyOf (cb);
            else
            {
                const int m = juce::jmax (1, (int) std::lround (cb.getNumSamples() / ratio)), last = cb.getNumSamples() - 1;
                src.setSize (cb.getNumChannels(), m);
                for (int c = 0; c < cb.getNumChannels(); ++c)
                {
                    const auto* r = cb.getReadPointer (c); auto* w = src.getWritePointer (c);
                    for (int i = 0; i < m; ++i) { const double p = i * ratio; const int i0 = juce::jmin (last, (int) p), i1 = juce::jmin (last, i0 + 1); const float f = (float) (p - i0); w[i] = r[i0] * (1.0f - f) + r[i1] * f; }
                }
            }
            const int chans = len == 0 ? src.getNumChannels() : in.sample.getNumChannels();
            n = src.getNumSamples();
            int a = len, e = len;
            if (wave.hasSelection()) { a = juce::jlimit (0, len, wave.selStart()); e = juce::jlimit (a, len, wave.selEnd()); }
            else if (wave.marker() >= 0) a = e = juce::jlimit (0, len, wave.marker());
            juce::AudioBuffer<float> nb (chans, len - (e - a) + n);
            for (int c = 0; c < chans; ++c)
            {
                if (a > 0) nb.copyFrom (c, 0, in.sample, c, 0, a);
                // the pasted part: channel by channel, a mono clipboard on every channel, a clipboard with more channels mixed down
                if (src.getNumChannels() == chans) nb.copyFrom (c, a, src, c, 0, n);
                else if (src.getNumChannels() == 1) nb.copyFrom (c, a, src, 0, 0, n);
                else { nb.clear (c, a, n); for (int k = 0; k < src.getNumChannels(); ++k) nb.addFrom (c, a, src, k, 0, n, 1.0f / (float) src.getNumChannels()); }
                if (len - e > 0) nb.copyFrom (c, a + n, in.sample, c, e, len - e);
            }
            const int delta = n - (e - a);
            auto shift = [&] (int p) { return p >= e ? p + delta : p > a ? a : p; };   // (what lay inside the replaced range goes to its start)
            if (in.loopEnd > in.loopStart)
            {
                in.loopStart = shift (in.loopStart); in.loopEnd = shift (in.loopEnd);
                if (in.loopEnd - in.loopStart < 2) in.loopStart = in.loopEnd = 0;
            }
            in.smpStart = shift (in.smpStart);
            auto moved = in.slices; moved.clear();
            for (int p : in.slices) { const int q = shift (p); if (std::find (moved.begin(), moved.end(), q) == moved.end()) moved.push_back (q); }
            in.slices = moved;
            in.sample = std::move (nb);
            in.sampleEdited = true;
            at = a;
        });
        if (overview != nullptr) overview->invalidate();
        wave.selectRange (at, at + n);
        refresh();
    }
    // Ctrl+X / C / V of the editor window (MainComponent::instrumentWindowKey): true when the sample editor took the key
    bool clipboardKey (const juce::String& id)
    {
        if (synthMode || ! samplerShown()) return false;
        if (id == "edit.copy") copySel(); else if (id == "edit.cut") cutSel(); else if (id == "edit.paste") pasteClip(); else return false;
        return true;
    }
    int testClipLength() const { return clipBuffer().getNumSamples(); }
    bool testSynthLeftovers() const   // (0.3.214 self-test: after a switch from a synth, nothing of the synth page shows on the sample page)
    {
        if (keys.isVisible()) return true;
        for (auto& b : flowBlocks) if (b != nullptr && b->isVisible()) return true;
        for (auto& m : macroSl) if (m.isVisible()) return true;
        return quick.isVisible();
    }
    bool testSelBarShown() const { return selBar != nullptr && selBar->isVisible(); }

    // ---- 0.3.216: the Envelope screen
    // the values of the dials as words: times in ms below a second, the gain in dB
    static juce::String timeText (double s) { return s < 1.0 ? juce::String (juce::roundToInt (s * 1000.0)) + " ms" : juce::String (s, 2) + " s"; }
    static double timeParse (const juce::String& t)   // "14 ms", "1.2 s"; a bare number above 10 is taken as ms
    {
        const double x = t.getDoubleValue();
        if (t.containsIgnoreCase ("ms")) return x * 0.001;
        if (t.containsIgnoreCase ("s")) return x;
        return x > 10.0 ? x * 0.001 : x;
    }
    static juce::String gainText (double v) { return v < 0.0001 ? juce::String ("-inf dB") : juce::String (20.0 * std::log10 (v), 1) + " dB"; }
    static double gainParse (const juce::String& t) { return t.containsIgnoreCase ("inf") ? 0.0 : juce::jlimit (0.0, 1.5, std::pow (10.0, t.getDoubleValue() / 20.0)); }
    // an edit that cuts or moves audio: the loop and the start point go along (f: old place -> new place)
    template <typename F> static void movePoints (Instrument& in, F&& f)
    {
        if (in.loopEnd > in.loopStart)
        {
            in.loopStart = f (in.loopStart); in.loopEnd = f (in.loopEnd);
            if (in.loopEnd - in.loopStart < 2) in.loopStart = in.loopEnd = 0;
        }
        in.smpStart = juce::jlimit (0, juce::jmax (0, in.sample.getNumSamples() - 2), f (in.smpStart));
    }
    bool testEnvShown() const { return envView != nullptr && envView->isVisible() && ! wave.isVisible() && ! loopView->isVisible() && attack.isVisible() && attack.getY() < envView->getBottom() && ! gain.isVisible(); }
    EnvNoteView& testEnvView() { return *envView; }
    juce::String testPitchFound() const { return pitchFound; }

    juce::String envSummary() const
    {
        if (! samplerShown()) return {};
        const auto& in = song.instruments[(size_t) selected];
        const juce::String dot (juce::CharPointer_UTF8 ("  \xc2\xb7  "));
        return "A " + timeText (in.attack) + dot + "D " + timeText (in.decay) + dot + "S " + juce::String (juce::roundToInt (in.sustain * 100.0f)) + " %" + dot + "R " + timeText (in.release);
    }
    // a point in the picture, a dial or a row moved: the other controls follow
    void envChanged()
    {
        if (selected < (int) song.instruments.size())
        {
            const auto& in = song.instruments[(size_t) selected];
            attack.setValue (in.attack, juce::dontSendNotification); decay.setValue (in.decay, juce::dontSendNotification);
            sustain.setValue (in.sustain, juce::dontSendNotification); release.setValue (in.release, juce::dontSendNotification);
            gain.setValue (in.gain, juce::dontSendNotification); rootNote.setValue (in.rootNote, juce::dontSendNotification);
        }
        refreshEnvUi();
        wave.repaint();
        repaint (envPanel); repaint (infoArea);
    }
    void refreshEnvUi()
    {
        if (envView == nullptr) return;
        const juce::ScopedValueSetter<bool> busy (refreshingEnv, true);
        const bool smp = samplerShown();
        const Instrument* in = smp ? &song.instruments[(size_t) selected] : nullptr;
        const int len = in != nullptr ? in->sample.getNumSamples() : 0;
        const bool plain = in != nullptr && len > 1 && in->slices.empty() && ! (in->zones && ! in->zones->empty());   // (slices and multisamples have their own start and tuning)
        envRootSl.setValue (in != nullptr ? in->rootNote : 60, juce::dontSendNotification);
        envFineSl.setValue (in != nullptr ? in->smpFine : 0.0f, juce::dontSendNotification);
        envStartSl.setRange (0.0, juce::jmax (1.0, (double) len - 2.0), 1.0);
        envStartSl.setValue (in != nullptr ? in->smpStart : 0, juce::dontSendNotification);
        envVelVolSl.setValue (in != nullptr ? in->smpVelVol : 1.0f, juce::dontSendNotification);
        envVelStartSl.setValue (in != nullptr ? in->smpVelStart : 0.0f, juce::dontSendNotification);
        envGainSl.setValue (in != nullptr ? in->gain : 0.5f, juce::dontSendNotification);
        envPanSl.setValue (in != nullptr && in->smpPanOn != 0 ? in->smpPan : 0.0f, juce::dontSendNotification);
        envVibSl.setValue (in != nullptr ? in->smpVibDepth : 0.0f, juce::dontSendNotification);
        envVibRateSl.setValue (in != nullptr ? in->smpVibRate : 5.0f, juce::dontSendNotification);
        envVibRiseSl.setValue (in != nullptr ? in->smpVibRise : 0.0f, juce::dontSendNotification);
        envVibRateSl.setEnabled (in != nullptr && in->smpVibDepth > 0.0f); envVibRiseSl.setEnabled (envVibRateSl.isEnabled());
        for (auto* sl : { &envRootSl, &envFineSl, &envStartSl, &envVelVolSl, &envVelStartSl, &envGainSl, &envPanSl, &envVibSl, &envVibRateSl, &envVibRiseSl }) sl->updateText();
        envVoiceSeg->setSelected (in != nullptr ? in->smpMono : 0);
        envChokeSeg->setSelected (in != nullptr ? in->chokeGroup : 0);
        envFineSl.setEnabled (plain); envStartSl.setEnabled (plain); envVelStartSl.setEnabled (plain);
        envFindBtn->setEnabled (plain && len > 512);
        envPlayBtn->setEnabled (smp && len > 1);
        envView->repaint();
    }
    // Find pitch: the pitch of the sample (detectPitchHz) becomes the root note, what it is off by the fine tuning (so the root key plays exactly in tune)
    void findPitch()
    {
        if (! samplerShown()) return;
        juce::AudioBuffer<float> copy; double sr = 44100.0; int from = 0;
        {
            const juce::ScopedLock sl (song.lock);
            const auto& in = song.instruments[(size_t) selected];
            copy = in.sample; sr = in.sampleRate; from = in.smpStart;
        }
        double hz = 0.0; float clarity = 0.0f;
        if (! detectPitchHz (copy, sr, from, hz, clarity))
        {
            pitchFound = "no clear pitch";
            if (onStatus) onStatus ("Find pitch: no clear pitch in this sample (a drum or noise?). Set the root note by hand.");
            repaint (envPanel);
            return;
        }
        const double midi = 69.0 + 12.0 * std::log2 (hz / 440.0);
        const int root = juce::jlimit (0, 119, (int) std::lround (midi));
        const int cents = juce::roundToInt ((midi - root) * 100.0);
        editInst ([&] (Instrument& in) { in.rootNote = root; in.smpFine = (float) juce::jlimit (-100, 100, -cents); });
        pitchFound = "found " + noteName (root) + " " + (cents >= 0 ? "+" : "") + juce::String (cents) + " ct";
        envChanged();
        if (onStatus) onStatus ("Find pitch: " + juce::String (hz, 1) + " Hz = " + noteName (root) + (cents >= 0 ? " +" : " ") + juce::String (cents) + " cents: root note " + noteName (root)
                                + ", fine tuning " + juce::String (-cents) + " ct" + (clarity < 0.85f ? " (not a clean tone: check it by ear)" : ""));
    }
    // Play the note: the root key, held as long as the picture holds it
    void playEnvNote()
    {
        if (! samplerShown() || envView == nullptr) return;
        const int track = song.numTracks - 1, inst = selected, root = song.instruments[(size_t) selected].rootNote;
        engine.previewNote (track, inst, root);
        juce::Component::SafePointer<SampleView> safe (this);
        juce::Timer::callAfterDelay (juce::jmax (20, (int) (envView->noteLen * 1000.0)), [safe, track, root] { if (safe != nullptr) safe->engine.previewOff (track, root); });
        envView->playFrom();
    }
    void layoutEnv (juce::Rectangle<int> a, bool show)
    {
        if (envView == nullptr) return;
        juce::Component* parts[] = { envView.get(), envVoiceSeg.get(), envChokeSeg.get(), &envRootSl, &envFineSl, &envStartSl, &envVelVolSl, &envVelStartSl, &envGainSl,
                                     &envPanSl, &envVibSl, &envVibRateSl, &envVibRiseSl, envFindBtn.get(), envPlayBtn.get() };
        for (auto* c : parts) c->setVisible (show);
        if (! show) { envPanel = {}; return; }
        a.removeFromBottom (8);
        const int pw = juce::jlimit (390, 520, a.getWidth() * 36 / 100);
        envPanel = a.removeFromRight (pw);
        a.removeFromRight (12);
        envView->setBounds (a);
        const auto p = envPanel.reduced (18, 0);
        int y = envPanel.getY() + 46;
        envDialY = y;
        const int dw = p.getWidth() / 4;
        juce::Slider* dials[4] = { &attack, &decay, &sustain, &release };
        for (int k = 0; k < 4; ++k) { dials[k]->setBounds (p.getX() + k * dw, y + 16, dw, 96); dials[k]->setVisible (true); }
        gain.setVisible (false);   // (the gain is a row of the panel)
        y += 120;
        envHairY = y; y += 10;
        envRowH = juce::jlimit (19, 36, (envPanel.getBottom() - y - 100) / kEnvRows);
        const int lw = 132, cw = p.getWidth() - lw;
        auto row = [&] (int k) { envRowY[k] = y; y += envRowH; const int rh = juce::jmin (28, envRowH - 1); return juce::Rectangle<int> (p.getX() + lw, envRowY[k] + (envRowH - rh) / 2, cw, rh); };
        {
            const auto r0 = row (0);
            envRootSl.setBounds (r0.getX(), r0.getY(), 112, r0.getHeight());
            const int fw = envFindBtn->preferredWidth();
            envFindBtn->setBounds (r0.getRight() - fw, r0.getY(), fw, r0.getHeight());
        }
        envFineSl.setBounds (row (1)); envStartSl.setBounds (row (2)); envVelVolSl.setBounds (row (3)); envVelStartSl.setBounds (row (4)); envGainSl.setBounds (row (5));
        envPanSl.setBounds (row (6)); envVibSl.setBounds (row (7)); envVibRateSl.setBounds (row (8)); envVibRiseSl.setBounds (row (9));
        envVoiceSeg->setBounds (row (10).withWidth (juce::jmin (cw, 170)));
        envChokeSeg->setBounds (row (11));
        for (auto* sl : { &envFineSl, &envStartSl, &envVelVolSl, &envVelStartSl, &envGainSl, &envPanSl, &envVibSl, &envVibRateSl, &envVibRiseSl })
        {
            sl->setColour (juce::Slider::textBoxTextColourId, synfx::ink());
            sl->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            sl->setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        }
        y += 10;
        envPlayY = y;
        const int bw = envPlayBtn->preferredWidth() + 12;
        envPlayBtn->setBounds (p.getX(), y, bw, 32);
        envHintY = y + 44;
    }
    void paintEnvPanel (juce::Graphics& g)
    {
        if (envPanel.isEmpty()) return;
        synfx::panel (g, envPanel.toFloat(), 0, 10.0f);
        const auto p = envPanel.reduced (18, 0);
        g.setColour (synfx::ink()); g.setFont (uiFont (15.0f, true));
        const juce::String title ("Envelope & play");
        const int tw = (int) juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), title) + 4;
        g.drawText (title, p.getX(), envPanel.getY() + 12, tw, 22, juce::Justification::centredLeft, false);
        g.setColour (synfx::muted()); g.setFont (uiFont (12.0f));
        g.drawText (envSummary(), p.getX() + tw + 12, envPanel.getY() + 12, p.getWidth() - tw - 12, 22, juce::Justification::centredLeft, true);
        g.setFont (uiFont (10.0f, true).withExtraKerningFactor (0.12f));
        static const char* dials[4] = { "ATTACK", "DECAY", "SUSTAIN", "RELEASE" };
        const int dw = p.getWidth() / 4;
        for (int k = 0; k < 4; ++k) g.drawText (dials[k], p.getX() + k * dw, envDialY, dw, 14, juce::Justification::centred, false);
        g.setColour (synfx::edge()); g.fillRect (p.getX(), envHairY, p.getWidth(), 1);
        g.setColour (synfx::muted()); g.setFont (uiFont (12.0f, true));
        static const char* rows[kEnvRows] = { "Root note", "Fine tune", "Start point", "Velocity: volume", "Velocity: start", "Gain", "Pan", "Vibrato", "Vibrato speed", "Vibrato rise", "Voices", "Choke group" };
        for (int k = 0; k < kEnvRows; ++k) g.drawText (rows[k], p.getX(), envRowY[k], 130, envRowH, juce::Justification::centredLeft, false);
        if (pitchFound.isNotEmpty())
        {
            g.setFont (uiFont (12.0f));
            const int x0 = envRootSl.getRight() + 10;
            g.drawText (pitchFound, x0, envRowY[0], juce::jmax (0, envFindBtn->getX() - x0 - 6), envRowH, juce::Justification::centredLeft, true);
        }
        g.setFont (uiFont (11.5f));
        g.drawFittedText ("Drag the points in the picture: the attack, the decay and sustain, the release. The dashed line (where the note is let go) only changes the picture. "
                          "The line on the sample bar is the start point.",
                          juce::Rectangle<int> (p.getX(), envHintY, p.getWidth(), juce::jmax (0, envPanel.getBottom() - envHintY - 8)), juce::Justification::topLeft, 3);
    }

    // ---- 0.3.217: the Slices screen
    static constexpr int kSliMax = 64;
    juce::String sliCountText() const
    {
        if (! samplerShown()) return "no sample";
        const auto& in = song.instruments[(size_t) selected];
        const int n = (int) in.slices.size();
        if (n == 0) return "no slices";
        static const char* how[4] = { " on transients", " on vocal sounds", " on the grid", " of equal length" };
        return juce::String (n) + (n == 1 ? " slice" : " slices") + (sliHow >= 0 && sliHow < 4 ? how[sliHow] : "");
    }
    juce::String sliViewSummary() const
    {
        const juce::String dot (juce::CharPointer_UTF8 ("  \xc2\xb7  "));
        return sliCountText() + dot + "drag a line to move it, double-click to add or wipe one";
    }
    juce::String sliSummary() const
    {
        if (! samplerShown()) return {};
        const auto& in = song.instruments[(size_t) selected];
        const int n = (int) in.slices.size();
        if (n == 0) return "none yet";
        const juce::String dot (juce::CharPointer_UTF8 ("  \xc2\xb7  "));
        return juce::String (n) + dot + noteName (in.rootNote) + juce::String (juce::CharPointer_UTF8 (" \xe2\x80\xa6 ")) + noteName (in.rootNote + n - 1);
    }
    // Slices the sample at once with the method and the settings of the panel (an undo step)
    void sliceNow()
    {
        if (! samplerShown() || refreshingSli) return;
        juce::AudioBuffer<float> copy; double sr = 44100.0, bpm = song.bpm; int root = 60; bool own = false;
        {
            const juce::ScopedLock sl (song.lock);
            const auto& in = song.instruments[(size_t) selected];
            if (in.zones && ! in.zones->empty()) { if (onStatus) onStatus ("A multisample has no slices: slice a single sample."); return; }
            copy = in.sample; sr = in.sampleRate > 0.0 ? in.sampleRate : 44100.0; root = in.rootNote;
            if (in.sampleBpm >= 20.0f) { bpm = in.sampleBpm; own = true; }
        }
        const int len = copy.getNumSamples();
        if (len < 2) return;
        const int cap = juce::jlimit (1, kSliMax, 120 - root);
        static const int maxN[4] = { 8, 16, 32, 64 }, gridDiv[4] = { 4, 8, 16, 32 }, eqN[4] = { 4, 8, 16, 32 };
        const float sens = (float) sliSensSl.getValue() / 100.0f;
        const double minS = sliMinSl.getValue() / 1000.0;
        const int m = juce::jlimit (0, 3, sliMethodSeg->selected());
        std::vector<int> v;
        if (m == 0) v = detectSlices (copy, sr, sens, juce::jmin (cap, maxN[juce::jlimit (0, 3, sliMaxSeg->selected())]), minS);
        else if (m == 1) { v = detectVocalSlices (copy, sr, sens, juce::jmin (cap, maxN[juce::jlimit (0, 3, sliMaxSeg->selected())])); dropShortSlices (v, (int) (minS * sr)); }
        else if (m == 2) v = gridSlices (len, sr, bpm, gridDiv[juce::jlimit (0, 3, sliGridSeg->selected())], cap);
        else v = equalSlices (len, juce::jmin (cap, eqN[juce::jlimit (0, 3, sliCountSeg->selected())]));
        snapshot();
        editInst ([&] (Instrument& in) { in.slices = v; });
        sliHow = m;
        sliceChanged();
        if (onStatus)
        {
            juce::String t = "Sliced: " + sliCountText();
            if (m == 2) { static const char* gn[4] = { "1/4", "1/8", "1/16", "1/32" }; t << ", a slice every " << gn[juce::jlimit (0, 3, sliGridSeg->selected())] << " note at " << juce::String (bpm, 1) << " BPM" << (own ? " (the tempo of the sample)" : " (the song tempo: give the sample its own tempo on the strip below if it differs)"); }
            onStatus (t + ", on the keys " + noteName (root) + " to " + noteName (root + (int) v.size() - 1));
        }
    }
    void clearSlices()
    {
        if (! samplerShown() || song.instruments[(size_t) selected].slices.empty()) return;
        snapshot();
        editInst ([&] (Instrument& in) { in.slices.clear(); });
        sliHow = -1;
        sliceChanged();
        if (onStatus) onStatus ("All slices wiped: the sample plays whole again (Undo brings them back)");
    }
    void sliceChanged()
    {
        wave.repaint();
        if (sliceView != nullptr) { sliceView->repaint(); slicePads->repaint(); }
        refreshSliUi();
        refreshEnvUi();
        repaint (sliPanel); repaint (infoArea);
        if (onSlicesEdited) onSlicesEdited();
    }
    void refreshSliUi()
    {
        if (sliceView == nullptr) return;
        const juce::ScopedValueSetter<bool> busy (refreshingSli, true);
        const Instrument* in = samplerShown() ? &song.instruments[(size_t) selected] : nullptr;
        const bool audio = in != nullptr && in->sample.getNumSamples() > 1 && ! (in->zones && ! in->zones->empty()), has = audio && ! in->slices.empty();
        sliRootSl.setValue (in != nullptr ? in->rootNote : 60, juce::dontSendNotification);
        sliFadeSl.setValue (in != nullptr ? in->sliceFade : 0.0f, juce::dontSendNotification);
        sliRootSl.updateText(); sliFadeSl.updateText(); sliSensSl.updateText(); sliMinSl.updateText();
        sliEachSeg->setSelected (in == nullptr ? 0 : in->sliceRunOn != 0 ? 1 : in->smpMono != 0 ? 2 : 0);
        const int m = sliMethodSeg->selected();
        const bool shown = ! sliPanel.isEmpty();
        sliMaxSeg->setVisible (shown && m <= 1); sliGridSeg->setVisible (shown && m == 2); sliCountSeg->setVisible (shown && m == 3);
        sliSensSl.setEnabled (audio && m <= 1); sliMinSl.setEnabled (audio && m <= 1);
        for (juce::Component* c : { (juce::Component*) sliMethodSeg.get(), (juce::Component*) sliMaxSeg.get(), (juce::Component*) sliGridSeg.get(), (juce::Component*) sliCountSeg.get(), (juce::Component*) &sliRootSl })
            c->setEnabled (audio);
        for (juce::Component* c : { (juce::Component*) sliEachSeg.get(), (juce::Component*) &sliFadeSl, (juce::Component*) sliPatternBtn.get(), (juce::Component*) sliInstBtn.get(),
                                    (juce::Component*) sliWriteBtn.get(), (juce::Component*) sliClearBtn.get() })
            c->setEnabled (has);
        sliceView->repaint(); slicePads->repaint();
    }
    void playSlice (int i)
    {
        if (! samplerShown()) return;
        stopSlice();
        sliNote = juce::jlimit (0, 119, song.instruments[(size_t) selected].rootNote + i);
        engine.previewNote (song.numTracks - 1, selected, sliNote);
    }
    void stopSlice() { if (sliNote >= 0) { engine.previewOff (song.numTracks - 1, sliNote); sliNote = -1; } }
    int litSlice() const   // the slice under the first play head (or the one a shot asks for)
    {
        if (sliForceLit >= 0) return sliForceLit;
        if (! samplerShown() || wave.headCount() == 0) return -1;
        return sliceAtPos (song.instruments[(size_t) selected].slices, wave.headAt (0));
    }
    void layoutSli (juce::Rectangle<int> a, bool show)
    {
        if (sliceView == nullptr) return;
        juce::Component* parts[] = { sliceView.get(), slicePads.get(), sliMethodSeg.get(), sliMaxSeg.get(), sliGridSeg.get(), sliCountSeg.get(), sliEachSeg.get(),
                                     &sliSensSl, &sliMinSl, &sliFadeSl, &sliRootSl, sliPatternBtn.get(), sliInstBtn.get(), sliWriteBtn.get(), sliClearBtn.get() };
        for (auto* c : parts) c->setVisible (show);
        if (! show) { sliPanel = {}; stopSlice(); return; }
        a.removeFromBottom (8);
        const int pw = juce::jlimit (390, 520, a.getWidth() * 36 / 100);
        sliPanel = a.removeFromRight (pw);
        a.removeFromRight (12);
        sliceView->setBounds (a.removeFromTop (a.getHeight() * 56 / 100));
        a.removeFromTop (10);
        slicePads->setBounds (a);
        const auto p = sliPanel.reduced (18, 0);
        const int lw = 112;
        int y = sliPanel.getY() + 46;
        auto row = [&] (juce::Component& c, int h) { c.setBounds (p.getX() + lw, y, p.getWidth() - lw, h); };
        sliRowY[0] = y; row (*sliMethodSeg, 30); y += 42;
        const int dw = p.getWidth() / 3;
        sliDialY = y;
        sliSensSl.setBounds (p.getX(), y + 16, dw, 96); sliMinSl.setBounds (p.getX() + dw, y + 16, dw, 96); sliFadeSl.setBounds (p.getX() + 2 * dw, y + 16, dw, 96);
        y += 118;
        sliHairY = y; y += 12;
        sliRowY[1] = y; row (*sliMaxSeg, 30); row (*sliGridSeg, 30); row (*sliCountSeg, 30); y += 40;
        sliRowY[2] = y; sliRootSl.setBounds (p.getX() + lw, y + 1, 112, 28); y += 40;
        sliRowY[3] = y; row (*sliEachSeg, 30); y += 48;
        const int bw = (p.getWidth() - 8) / 2;
        sliBtnY = y;
        sliPatternBtn->setBounds (p.getX(), y, bw, 32); sliInstBtn->setBounds (p.getX() + bw + 8, y, p.getWidth() - bw - 8, 32); y += 40;
        sliWriteBtn->setBounds (p.getX(), y, bw, 32); sliClearBtn->setBounds (p.getX() + bw + 8, y, p.getWidth() - bw - 8, 32); y += 46;
        sliHintY = y;
    }
    void paintSliPanel (juce::Graphics& g)
    {
        if (sliPanel.isEmpty()) return;
        synfx::panel (g, sliPanel.toFloat(), 0, 10.0f);
        const auto p = sliPanel.reduced (18, 0);
        g.setColour (synfx::ink()); g.setFont (uiFont (15.0f, true));
        g.drawText ("Slices", p.getX(), sliPanel.getY() + 12, 70, 22, juce::Justification::centredLeft, false);
        g.setColour (synfx::muted()); g.setFont (uiFont (12.0f));
        g.drawText (sliSummary(), p.getX() + 64, sliPanel.getY() + 12, p.getWidth() - 64, 22, juce::Justification::centredLeft, true);
        g.setFont (uiFont (12.0f, true));
        const int m = sliMethodSeg->selected();
        const char* rows[4] = { "Method", m <= 1 ? "At most" : m == 2 ? "Grid" : "Slices", "First key", "Each slice" };
        for (int k = 0; k < 4; ++k) g.drawText (rows[k], p.getX(), sliRowY[k], 108, 30, juce::Justification::centredLeft, false);
        {
            const int root = samplerShown() ? song.instruments[(size_t) selected].rootNote : 60;
            g.setFont (uiFont (12.0f));
            const int x0 = sliRootSl.getRight() + 12;
            g.drawText ("slice 1 = " + noteName (root) + ", slice 2 = " + noteName (root + 1) + juce::String (juce::CharPointer_UTF8 (" \xe2\x80\xa6")),
                        x0, sliRowY[2], juce::jmax (0, p.getRight() - x0), 30, juce::Justification::centredLeft, true);
        }
        g.setFont (uiFont (10.0f, true).withExtraKerningFactor (0.12f));
        static const char* dials[3] = { "SENSITIVITY", "MIN. LENGTH", "FADE" };
        const int dw = p.getWidth() / 3;
        for (int k = 0; k < 3; ++k)
        {
            g.setColour (k < 2 && m > 1 ? synfx::muted().withAlpha (0.5f) : synfx::muted());
            g.drawText (dials[k], p.getX() + k * dw, sliDialY, dw, 14, juce::Justification::centred, false);
        }
        g.setColour (synfx::edge()); g.fillRect (p.getX(), sliHairY, p.getWidth(), 1);
        g.setColour (synfx::muted()); g.setFont (uiFont (11.5f));
        juce::String hint = "Make pattern writes a new pattern that plays the break in its own order: a note per slice on its row (a note delay for what falls between two rows), "
                            "placed after the current pattern. Rearrange the notes for a new beat.";
        if (m == 2 && samplerShown() && song.instruments[(size_t) selected].sampleBpm < 20.0f)
            hint = "The grid uses the song tempo (" + juce::String (song.bpm, 0) + " BPM): give the sample its own tempo on the strip below (Detect) when it was played at another tempo. " + hint;
        g.drawFittedText (hint, juce::Rectangle<int> (p.getX(), sliHintY, p.getWidth(), juce::jmax (0, sliPanel.getBottom() - sliHintY - 8)), juce::Justification::topLeft, 4);
    }
    // (self-tests and screenshots)
    bool testSliceShown() const { return sliceView != nullptr && sliceView->isVisible() && slicePads->isVisible() && ! wave.isVisible(); }
    int testPadCount() const { return slicePads != nullptr ? slicePads->padCount() : 0; }
    void testSlice (int method, int option, float sensPct, double minMs)   // method 0 transients, 1 vocal, 2 grid, 3 equal; option: the index on the row under the dials
    {
        { const juce::ScopedValueSetter<bool> busy (refreshingSli, true);
          sliMethodSeg->setSelected (juce::jlimit (0, 3, method));
          for (auto* sg : { sliMaxSeg.get(), sliGridSeg.get(), sliCountSeg.get() }) if (option >= 0) sg->setSelected (juce::jlimit (0, 3, option));
          if (sensPct >= 0.0f) sliSensSl.setValue (sensPct, juce::dontSendNotification);
          if (minMs > 0.0) sliMinSl.setValue (minMs, juce::dontSendNotification); }
        refreshSliUi();
        sliceNow();
    }
    void testSliceEach (int i) { sliEachSeg->setSelected (i); if (sliEachSeg->onChange) sliEachSeg->onChange (i); }
    void testSliceFade (double ms) { sliFadeSl.setValue (ms, juce::sendNotificationSync); }
    void testLitSlice (int i) { sliForceLit = i; if (sliceView != nullptr) { sliceView->repaint(); slicePads->repaint(); } }
    std::function<void (int)> onMakePattern;                     // "Make pattern from the break" for sampler `inst`
    std::function<void (int)> onSlicesToInstruments;             // every slice of sampler `inst` becomes an instrument
    std::function<void (int, int, int)> onWriteSlices;           // inst, first key, count: the slices as notes at the cursor

    // ---- 0.3.215: the Loop screen
    double currentRate() const { return samplerShown() && song.instruments[(size_t) selected].sampleRate > 0.0 ? song.instruments[(size_t) selected].sampleRate : 44100.0; }
    int zeroNear (int p) { const bool keep = wave.snapZero; wave.snapZero = true; const int r = wave.snapPos (p); wave.snapZero = keep; return r; }
    void showScreen (int s) { sampScreen = juce::jlimit (0, 3, s); if (screenSeg != nullptr) screenSeg->setSelected (sampScreen); resized(); repaint(); }
    int screenShown() const { return sampScreen; }
    bool testLoopShown() const { return loopView != nullptr && loopView->isVisible() && ! wave.isVisible(); }

    // the length of the loop in words: "1 bar", "2 beats", "1.37 beats" (with a tempo), else seconds
    juce::String loopLengthText (const Instrument& in) const
    {
        const double rate = in.sampleRate > 0.0 ? in.sampleRate : 44100.0, secs = (in.loopEnd - in.loopStart) / rate;
        if (in.sampleBpm < 20.0f) return juce::String (secs, 3) + " s";
        const double beats = secs * in.sampleBpm / 60.0, r = std::round (beats * 4.0) / 4.0;
        if (std::abs (beats - r) > 0.01) return juce::String (beats, 2) + " beats";
        if (r >= 4.0 && std::fmod (r, 4.0) == 0.0) return juce::String ((int) (r / 4.0)) + (r == 4.0 ? " bar" : " bars");
        if (r == 2.0) return "1/2 bar";
        return (r == std::floor (r) ? juce::String ((int) r) : juce::String (r, 2)) + (r == 1.0 ? " beat" : " beats");
    }
    juce::String loopSummary() const
    {
        if (! samplerShown()) return {};
        const auto& in = song.instruments[(size_t) selected];
        if (in.loopEnd <= in.loopStart) return "no loop";
        const double rate = in.sampleRate > 0.0 ? in.sampleRate : 44100.0;
        static const char* modes[3] = { "forward", "ping-pong", "backward" };
        const juce::String dot (juce::CharPointer_UTF8 ("  \xc2\xb7  "));
        return juce::String (in.loopStart / rate, 3) + " - " + juce::String (in.loopEnd / rate, 3) + " s" + dot + loopLengthText (in) + dot + modes[juce::jlimit (0, 2, in.loopMode)]
               + (in.loopMode == 0 && in.loopXfade > 0.0f ? dot + "crossfade " + juce::String (in.loopXfade, in.loopXfade < 10.0f ? 1 : 0) + " ms" : juce::String())
               + (in.loopInRel ? dot + "keeps looping" : juce::String());
    }
    void loopChanged()
    {
        refreshLoopUi();
        if (loopView != nullptr) { loopView->repaint(); seamView->repaint(); }
        wave.repaint();
        if (overview != nullptr) { overview->repaint(); ruler->repaint(); }
        repaint (loopPanel); repaint (screenBar); repaint (infoArea);
    }
    void refreshLoopUi()
    {
        if (loopView == nullptr) return;
        const juce::ScopedValueSetter<bool> busy (refreshingLoop, true);
        const bool smp = samplerShown();
        const Instrument* in = smp ? &song.instruments[(size_t) selected] : nullptr;
        const int len = in != nullptr ? in->sample.getNumSamples() : 0;
        const bool looped = in != nullptr && in->loopEnd > in->loopStart && len > 1;
        loopStartSl.setRange (0.0, juce::jmax (2.0, (double) len), 1.0);
        loopEndSl.setRange (0.0, juce::jmax (2.0, (double) len), 1.0);
        loopStartSl.setValue (looped ? in->loopStart : 0, juce::dontSendNotification);
        loopEndSl.setValue (looped ? in->loopEnd : len, juce::dontSendNotification);
        loopXfSl.setValue (in != nullptr ? in->loopXfade : 0.0f, juce::dontSendNotification);
        loopStartSl.updateText(); loopEndSl.updateText(); loopXfSl.updateText();
        loopStartSl.setEnabled (looped); loopEndSl.setEnabled (looped);
        loopXfSl.setEnabled (looped && in->loopMode == 0);
        loopDirSeg->setSelected (in != nullptr ? in->loopMode : 0); loopDirSeg->setEnabled (looped);
        loopRelSeg->setSelected (in != nullptr && in->loopInRel ? 1 : 0); loopRelSeg->setEnabled (looped);
        int beatSel = -1;
        if (looped && in->sampleBpm >= 20.0f && in->sampleRate > 0.0)
        {
            static const double beatsOf[4] = { 1.0, 2.0, 4.0, 8.0 };
            const double beat = 60.0 / in->sampleBpm * in->sampleRate;
            for (int k = 0; k < 4; ++k) if (std::abs ((in->loopEnd - in->loopStart) - beatsOf[k] * beat) <= 2.0) beatSel = k;
        }
        loopBeatSeg->setSelected (beatSel); loopBeatSeg->setEnabled (looped && in->sampleBpm >= 20.0f);
        loopSelBtn->setEnabled (smp && wave.hasSelection());
        loopFindBtn->setEnabled (looped);
        loopClearBtn->setEnabled (looped);
    }
    // a loop of a number of beats (at the tempo of the sample) from where it starts now
    void setLoopBeats (double beats)
    {
        if (! samplerShown()) return;
        snapshot();
        editInst ([&] (Instrument& in)
        {
            const int len = in.sample.getNumSamples();
            if (in.sampleBpm < 20.0f || in.sampleRate <= 0.0 || len < 4) return;
            const int L = juce::jmin (len, (int) std::lround (beats * 60.0 / in.sampleBpm * in.sampleRate));
            int st = in.loopEnd > in.loopStart ? in.loopStart : 0;
            if (st + L > len) st = juce::jmax (0, len - L);
            in.loopStart = st; in.loopEnd = juce::jmin (len, st + L);
        });
        loopChanged();
    }
    // Find best loop: within 20 ms of the start and the end, the pair of points (rising zero crossings when there are some) where the wave around the
    // end looks most like the wave around the start, so the jump from one to the other is the softest
    void findBestLoop()
    {
        if (! samplerShown()) return;
        int bestS = -1, bestE = -1;
        {
            const juce::ScopedLock sl (song.lock);
            const auto& in = song.instruments[(size_t) selected];
            const int len = in.sample.getNumSamples(), nc = in.sample.getNumChannels();
            if (in.loopEnd <= in.loopStart || len < 64) return;
            const double rate = in.sampleRate > 0.0 ? in.sampleRate : 44100.0;
            const int R = juce::jmax (16, (int) (0.02 * rate)), W = juce::jlimit (32, 256, (int) (0.003 * rate));
            auto v = [&] (int i) { i = juce::jlimit (0, len - 1, i); float t = 0.0f; for (int c = 0; c < nc; ++c) t += in.sample.getSample (c, i); return t; };
            auto candidates = [&] (int centre, int lo, int hi)
            {
                std::vector<int> out;
                lo = juce::jmax (lo, centre - R); hi = juce::jmin (hi, centre + R);
                for (int i = juce::jmax (1, lo); i <= hi; ++i) if (v (i - 1) < 0.0f && v (i) >= 0.0f) out.push_back (i);
                if (out.empty()) for (int k = 0; k <= 64; ++k) out.push_back (lo + (int) ((juce::int64) (hi - lo) * k / 64));
                if (out.size() > 160) { std::vector<int> thin; for (size_t k = 0; k < 160; ++k) thin.push_back (out[k * out.size() / 160]); out.swap (thin); }
                std::sort (out.begin(), out.end(), [centre] (int a, int b) { return std::abs (a - centre) < std::abs (b - centre); });   // (equal costs: the one nearest to where it was)
                return out;
            };
            const auto ss = candidates (in.loopStart, 0, len - 2), es = candidates (in.loopEnd, 2, len);
            double best = 1.0e30;
            for (int e : es)
                for (int st : ss)
                {
                    if (e - st < 2 * W) continue;
                    double c = 0.0;
                    for (int k = -W; k < W; k += 2) { const float d = v (st + k) - v (e + k); c += (double) d * d * (1.0 - std::abs ((double) k) / (W + 1.0)); }
                    if (c < best - 1.0e-12) { best = c; bestS = st; bestE = e; }
                }
        }
        if (bestS < 0) return;
        snapshot();
        editInst ([&] (Instrument& in) { in.loopStart = bestS; in.loopEnd = bestE; });
        loopChanged();
    }
    void layoutLoop (juce::Rectangle<int> a, bool show)
    {
        if (loopView == nullptr) return;
        juce::Component* parts[] = { loopView.get(), seamView.get(), loopDirSeg.get(), loopBeatSeg.get(), loopRelSeg.get(), &loopStartSl, &loopEndSl, &loopXfSl,
                                     &loopSnapBtn, loopSelBtn.get(), loopFindBtn.get(), loopClearBtn.get() };
        for (auto* c : parts) c->setVisible (show);
        if (! show) { loopPanel = {}; return; }
        a.removeFromBottom (8);
        const int pw = juce::jlimit (390, 520, a.getWidth() * 36 / 100);
        loopPanel = a.removeFromRight (pw);
        a.removeFromRight (12);
        loopView->setBounds (a.removeFromTop (a.getHeight() * 45 / 100));
        a.removeFromTop (10);
        seamView->setBounds (a);
        const auto p = loopPanel.reduced (18, 0);
        const int lw = 112;
        int y = loopPanel.getY() + 48;
        auto row = [&] (juce::Component& c, int h) { c.setBounds (p.getX() + lw, y, p.getWidth() - lw, h); };
        loopRowY[0] = y; row (*loopDirSeg, 30); y += 44;
        const int dw = p.getWidth() / 3;
        loopDialY = y;
        loopStartSl.setBounds (p.getX(), y + 16, dw, 100); loopEndSl.setBounds (p.getX() + dw, y + 16, dw, 100); loopXfSl.setBounds (p.getX() + 2 * dw, y + 16, dw, 100);
        y += 126;
        loopHairY = y; y += 12;
        loopRowY[1] = y; row (*loopBeatSeg, 30); y += 40;
        loopRowY[2] = y; loopSnapBtn.setBounds (p.getX() + lw, y + 2, p.getWidth() - lw, 26); y += 38;
        loopRowY[3] = y; row (*loopRelSeg, 30); y += 44;
        loopHintY = y; y += 40;
        const int bw = (p.getWidth() - 12) / 3;
        loopSelBtn->setBounds (p.getX(), y, bw, 32); loopFindBtn->setBounds (p.getX() + bw + 6, y, bw, 32); loopClearBtn->setBounds (p.getX() + 2 * (bw + 6), y, p.getRight() - (p.getX() + 2 * (bw + 6)), 32);
        loopBtnY = y;
    }
    void paintLoopPanel (juce::Graphics& g)
    {
        if (loopPanel.isEmpty()) return;
        synfx::panel (g, loopPanel.toFloat(), 0, 10.0f);
        const auto p = loopPanel.reduced (18, 0);
        g.setColour (synfx::ink()); g.setFont (uiFont (15.0f, true));
        g.drawText ("Loop", p.getX(), loopPanel.getY() + 12, 60, 22, juce::Justification::centredLeft, false);
        g.setColour (synfx::muted()); g.setFont (uiFont (12.0f));
        g.drawText (loopSummary(), p.getX() + 52, loopPanel.getY() + 12, p.getWidth() - 52, 22, juce::Justification::centredLeft, true);
        g.setFont (uiFont (12.0f, true));
        static const char* rows[4] = { "Direction", "Length", "Zero crossings", "After the note" };
        for (int k = 0; k < 4; ++k) g.drawText (rows[k], p.getX(), loopRowY[k], 108, 30, juce::Justification::centredLeft, false);
        g.setFont (uiFont (10.0f, true).withExtraKerningFactor (0.12f));
        static const char* dials[3] = { "START", "END", "CROSSFADE" };
        const int dw = p.getWidth() / 3;
        for (int k = 0; k < 3; ++k) g.drawText (dials[k], p.getX() + k * dw, loopDialY, dw, 14, juce::Justification::centred, false);
        g.setColour (synfx::edge()); g.fillRect (p.getX(), loopHairY, p.getWidth(), 1);
        g.setColour (synfx::muted()); g.setFont (uiFont (11.5f));
        g.drawFittedText ("Fine moves: click the loop picture, then the arrow keys move the lit end one sample, with Shift ten, with Ctrl to the next zero crossing.",
                          juce::Rectangle<int> (p.getX(), loopHintY, p.getWidth(), 34), juce::Justification::topLeft, 2);
        g.drawFittedText ("Find best loop looks within 20 ms of the start and the end for the two points where the wave fits best: the softest seam. The crossfade works on forward loops.",
                          juce::Rectangle<int> (p.getX(), loopBtnY + 42, p.getWidth(), 34), juce::Justification::topLeft, 2);
    }

    // ---- the three menus of the toolbar
    static void menuItem (juce::PopupMenu& m, int id, const juce::String& text, const juce::String& sc = {}, bool enabled = true)
    {
        juce::PopupMenu::Item it (text);
        it.itemID = id; it.isEnabled = enabled;
        if (sc.isNotEmpty()) it.shortcutKeyDescription = Shortcuts::get().text (sc);
        m.addItem (std::move (it));
    }
    void showToolMenu (juce::PopupMenu& m, ToolPill* from, std::function<void (int)> run)
    {
        m.setLookAndFeel (&synSkin);
        juce::Component::SafePointer<SampleView> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (from), [safe, run] (int r) { if (safe != nullptr && r > 0) run (r); });
    }
    void gainMenu()
    {
        juce::PopupMenu m;
        menuItem (m, 1, "+6 dB"); menuItem (m, 2, "+3 dB", "samp.gainup"); menuItem (m, 3, "+1 dB");
        menuItem (m, 4, "-1 dB"); menuItem (m, 5, "-3 dB", "samp.gaindown"); menuItem (m, 6, "-6 dB");
        m.addSeparator();
        menuItem (m, 10, "Invert polarity", "samp.invert");
        showToolMenu (m, gainPill, [this] (int r)
        {
            static const float db[] = { 0.0f, 6.0f, 3.0f, 1.0f, -1.0f, -3.0f, -6.0f };
            if (r >= 1 && r <= 6) amplify (db[r]); else if (r == 10) invert();
        });
    }
    void moreMenu()
    {
        const bool sel = wave.hasSelection();
        bool stereo = false, looped = false;
        if (samplerShown()) { const auto& in = song.instruments[(size_t) selected]; stereo = in.sample.getNumChannels() > 1; looped = in.loopEnd > in.loopStart; }
        juce::PopupMenu m;
        menuItem (m, 1, "Remove DC offset", "samp.dc");
        menuItem (m, 2, "Mix to mono", "samp.mono", stereo);
        menuItem (m, 3, "Octave up (resample)", "samp.octup");
        menuItem (m, 4, "Octave down (resample)", "samp.octdown");
        m.addSeparator();
        menuItem (m, 5, "Repeat the selection", "samp.repeat", sel);
        if (! clipMode)
        {
            menuItem (m, 6, "Loop = selection", "samp.loopsel", sel);
            menuItem (m, 7, "Clear the loop", "samp.loopclear", looped);
        }
        m.addSeparator();
        menuItem (m, 8, "Select the whole sample", "samp.selectall");
        showToolMenu (m, morePill, [this] (int r)
        {
            if (r == 1) removeDc(); else if (r == 2) toMono(); else if (r == 3) resample (2.0); else if (r == 4) resample (0.5);
            else if (r == 5) repeatSel(); else if (r == 6) loopFromSelection(); else if (r == 7) clearLoop(); else if (r == 8) runShortcut ("samp.selectall");
        });
    }
    void makeMenu()
    {
        juce::PopupMenu m;
        menuItem (m, 1, "Slices on the keys...", "samp.slice");
        menuItem (m, 2, "Cut the selection to a new instrument", {}, wave.hasSelection() && (int) song.instruments.size() < kMaxInstruments);
        menuItem (m, 3, "A granular synth (the sample becomes its grain source)");
        showToolMenu (m, makePill, [this] (int r)
        {
            if (r == 1) showScreen (3);
            else if (r == 2) cutToNew();
            else if (r == 3) { const int i = selected; if (toGranular (i) && onConverted) onConverted (i); }
        });
    }

    // The selection bar floats over the middle of the selection, under the flags at the top of the waveform (hidden while the selection is dragged)
    void placeSelBar()
    {
        if (selBar == nullptr) return;
        const bool show = ! synthMode && wave.isVisible() && wave.sampleWithAudio() && wave.hasSelection() && ! wave.selDragging && wave.getWidth() > 200;
        const float x0 = show ? wave.xOfSample (wave.selStart()) : 0.0f, x1 = show ? wave.xOfSample (wave.selEnd()) : 0.0f;
        if (! show || x1 < 0.0f || x0 > (float) wave.getWidth()) { selBar->setVisible (false); return; }
        {
            const juce::ScopedLock sl (song.lock);
            const auto& in = song.instruments[(size_t) selected];
            loopPill->inkColour = synfx::modColour();
            for (auto& p : selBar->pills) p->setEnabled (true);
            selBar->pills.back()->setEnabled ((int) song.instruments.size() < kMaxInstruments && in.sample.getNumSamples() > 0);
        }
        const int bw = selBar->layoutWidth(), bh = 36;
        const auto wb = wave.getBounds();
        const int cx = wb.getX() + juce::roundToInt ((juce::jmax (0.0f, x0) + juce::jmin ((float) wave.getWidth(), x1)) * 0.5f);
        const int x = juce::jlimit (wb.getX() + 6, juce::jmax (wb.getX() + 6, wb.getRight() - 6 - bw), cx - bw / 2);
        selBar->setBounds (x, wb.getY() + 24, bw, bh);
        selBar->setVisible (true);
        selBar->toFront (false);
    }

    // The toolbar: the groups from the left, "Make into" and Undo / Redo at the right; a narrow window first drops the names of the groups at the left
    void layoutTools (juce::Rectangle<int> area)
    {
        const int gapP = 4, gapG = 18, capH = 15, pillH = juce::jmin (32, area.getHeight() - capH);
        for (auto& t : tools) t.b->compact = false;
        auto widthOf = [this, gapP, gapG] (int g0, int g1)
        {
            int total = 0, last = -1;
            for (auto& t : tools)
            {
                if (t.group < g0 || t.group > g1) continue;
                if (last >= 0) total += t.group != last ? gapG : gapP;
                last = t.group; total += t.b->preferredWidth();
            }
            return total;
        };
        for (int g = 0; g < 4 && widthOf (0, 5) + gapG > area.getWidth(); ++g)
            for (auto& t : tools) if (t.group == g) t.b->compact = true;
        for (auto& r : groupCap) r = {};
        auto place = [&] (int g0, int g1, int x)
        {
            int last = -1;
            for (auto& t : tools)
            {
                if (t.group < g0 || t.group > g1) continue;
                if (last >= 0) x += t.group != last ? gapG : gapP;
                const int pw = t.b->preferredWidth();
                t.b->setBounds (x, area.getY() + capH, pw, pillH);
                auto& cap = groupCap[t.group];
                cap = cap.isEmpty() ? juce::Rectangle<int> (x, area.getY(), pw, capH - 3) : cap.getUnion ({ x, area.getY(), pw, capH - 3 });
                last = t.group; x += pw;
            }
        };
        place (0, 3, area.getX());
        place (4, 5, area.getRight() - widthOf (4, 5));
    }

    // what the toolbar, the status line and the info panel of the sample page draw (the page itself draws them; the controls are children)
    void paintSamplePage (juce::Graphics& g)
    {
        static const char* caps[6] = { "EDIT", "LEVEL", "TIME & PITCH", "REPAIR", "MAKE INTO", "" };
        g.setColour (synfx::muted());
        g.setFont (uiFont (10.0f, true).withExtraKerningFactor (0.12f));
        for (int k = 0; k < 6; ++k)
            if (sampScreen == 0 && ! (k == 4 && clipMode) && ! groupCap[k].isEmpty() && caps[k][0] != 0) g.drawText (caps[k], groupCap[k].translated (2, 0).withWidth (juce::jmax (groupCap[k].getWidth(), 120)), juce::Justification::centredLeft, false);
        if (selected >= (int) song.instruments.size()) return;
        const auto& in = song.instruments[(size_t) selected];
        const int len = in.sample.getNumSamples();
        const bool smp = in.type == Instrument::Sampler && len > 0 && in.sampleRate > 0.0;
        const double rate = smp ? in.sampleRate : 44100.0;
        auto secs = [] (double v) { return juce::String (v, 3); };
        const juce::String dot (juce::CharPointer_UTF8 ("  \xc2\xb7  "));
        if (! screenBar.isEmpty())   // the bar of the screens: the name of the sample and what it is at the right
        {
            const auto tx = screenBar.withTrimmedLeft (clipMode ? 0 : 380);
            g.setColour (synfx::ink()); g.setFont (uiFont (15.0f, true));
            const float nw = juce::jmin ((float) tx.getWidth() * 0.4f, juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), in.name) + 4.0f);
            g.drawText (in.name, tx.getX() + 6, tx.getY() + 8, (int) nw, 28, juce::Justification::centredLeft, true);
            if (smp)
            {
                g.setColour (synfx::muted()); g.setFont (uiFont (12.5f));
                g.drawText ((in.source.isNotEmpty() ? juce::File (in.source).getFileName() + dot : juce::String()) + juce::String (rate / 1000.0, 1) + " kHz" + dot + (in.sample.getNumChannels() == 1 ? juce::String ("mono") : juce::String ("stereo")) + dot
                            + secs (len / rate) + " s" + (in.sampleBpm >= 20.0f ? dot + juce::String (in.sampleBpm, 1) + " BPM" : juce::String()) + (in.loopEnd > in.loopStart ? dot + "loop " + loopLengthText (in) : juce::String()),
                            tx.getX() + 6 + (int) nw + 16, tx.getY() + 8, tx.getWidth() - (int) nw - 22, 28, juce::Justification::centredLeft, true);
            }
        }
        if (sampScreen == 1) paintLoopPanel (g);
        if (sampScreen == 2) paintEnvPanel (g);
        if (sampScreen == 3) paintSliPanel (g);
        auto chans = [&] { const int c = in.sample.getNumChannels(); return c == 1 ? juce::String ("mono") : c == 2 ? juce::String ("stereo") : juce::String (c) + " channels"; };
        if (! statusArea.isEmpty() && smp)
        {
            auto st = statusArea.withTrimmedRight (snapBtn.getWidth() + 14);
            float x = (float) st.getX() + 2.0f;
            auto put = [&] (const juce::String& s, bool value)
            {
                g.setFont (uiFont (12.0f, value));
                g.setColour (value ? synfx::ink() : synfx::muted());
                const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), s);
                g.drawText (s, juce::Rectangle<float> (x, (float) st.getY(), tw + 2.0f, (float) st.getHeight()), juce::Justification::centredLeft, false);
                x += tw;
            };
            if (wave.hasSelection())
            {
                const double n = (wave.selEnd() - wave.selStart()) / rate;
                put ("Selection  ", false); put (secs (wave.selStart() / rate) + " - " + secs (wave.selEnd() / rate) + " s", true);
                put ("      Length  ", false); put (secs (n) + " s", true);
                if (in.sampleBpm >= 20.0f) { put ("  =  ", false); put (juce::String (n * in.sampleBpm / 60.0, 2) + " beats", true); }
            }
            else put (clipMode ? "Drag to select      wheel: zoom      shift + wheel: scroll" : "Drag to select      double-click: a slice marker      wheel: zoom      shift + wheel: scroll", false);
            double vs, vn;
            wave.viewOf (vs, vn);
            const juce::String right = juce::String (rate / 1000.0, 1) + " kHz" + dot + chans() + dot + secs (len / rate) + " s" + (vn < (double) len - 0.5 ? dot + "zoom x" + juce::String (len / vn, 1) : juce::String());
            g.setFont (uiFont (12.0f)); g.setColour (synfx::muted());
            const float rw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), right);
            if (x + 30.0f + rw < (float) st.getRight()) g.drawText (right, st, juce::Justification::centredRight, false);
        }
        if (infoArea.getWidth() >= 240 && infoArea.getHeight() >= 60)   // the info panel: what the sample is, its loop and its slices
        {
            synfx::panel (g, infoArea.toFloat(), 0, 8.0f);
            const juce::String rows[4][2] = {
                { "FILE", in.type != Instrument::Sampler ? juce::String ("-") : (in.source.isNotEmpty() ? juce::File (in.source).getFileName() : juce::String ("(recorded, not saved yet)")) + (in.sampleEdited ? dot + "edited" : juce::String()) },
                { "FORMAT", smp ? juce::String (rate / 1000.0, 1) + " kHz" + dot + chans() + dot + secs (len / rate) + " s" + dot + juce::String (len) + " samples" : juce::String ("no audio") },
                { "LOOP", smp && in.loopEnd > in.loopStart ? secs (in.loopStart / rate) + " - " + secs (in.loopEnd / rate) + " s   (" + secs ((in.loopEnd - in.loopStart) / rate) + " s)" : juce::String ("none  -  select a range, then Loop this") },
                { "SLICES", ! in.slices.empty() ? juce::String ((int) in.slices.size()) + "   (" + noteName (in.rootNote) + " ... " + noteName (in.rootNote + (int) in.slices.size() - 1) + ")" : juce::String ("none  -  double-click the waveform to add one") } };
            const int rh = juce::jmin (24, (infoArea.getHeight() - 12) / 4);
            for (int k = 0; k < 4; ++k)
            {
                const auto row = juce::Rectangle<int> (infoArea.getX() + 14, infoArea.getY() + 8 + k * rh, infoArea.getWidth() - 24, rh);
                g.setColour (synfx::muted()); g.setFont (uiFont (10.0f, true).withExtraKerningFactor (0.1f));
                g.drawText (rows[k][0], row.withWidth (64), juce::Justification::centredLeft, false);
                g.setColour (k >= 2 && rows[k][1].contains ("  -  ") ? synfx::muted() : synfx::ink()); g.setFont (uiFont (12.5f, k == 0));
                g.drawText (rows[k][1], row.withTrimmedLeft (70), juce::Justification::centredLeft, true);
            }
        }
    }

    // 0.3.242: the page of the Console 5 look (a chassis: raised bars with screws, a recessed work area) and of the Orbit Desk look (a warm wash with soft waves, pills)
    void paintLooks (juce::Graphics& g, int sk)
    {
        const auto acc = synfx::accent (0).b;
        const float W = (float) getWidth(), H = (float) getHeight();
        auto plateBar = [&] (juce::Rectangle<float> r, float rad, bool screws)
        {
            g.setColour (juce::Colours::black.withAlpha (0.12f)); g.fillRoundedRectangle (r.translated (0.0f, 1.5f), rad);
            g.setGradientFill (juce::ColourGradient (synfx::plate(), 0.0f, r.getY(), synfx::body().darker (0.04f), 0.0f, r.getBottom(), false));
            g.fillRoundedRectangle (r, rad);
            g.setColour (synfx::edge()); g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
            g.setColour (juce::Colours::white.withAlpha (0.85f)); g.drawLine (r.getX() + rad, r.getY() + 1.5f, r.getRight() - rad, r.getY() + 1.5f, 1.0f);
            if (screws) for (const auto p : { juce::Point<float> (r.getX() + 9.0f, r.getY() + 9.0f), juce::Point<float> (r.getRight() - 9.0f, r.getY() + 9.0f), juce::Point<float> (r.getX() + 9.0f, r.getBottom() - 9.0f), juce::Point<float> (r.getRight() - 9.0f, r.getBottom() - 9.0f) })
                synfx::screw (g, p, 3.5f);
        };
        if (sk == 5)   // the wash and the waves
        {
            g.setGradientFill (juce::ColourGradient (synfx::pal().washA, 0.0f, 0.0f, synfx::pal().washB, W, H, false));
            g.fillAll();
            for (int i = 0; i < 3; ++i)
            {
                juce::Path wv; const float y0 = H * (0.30f + 0.17f * (float) i), amp = 34.0f + 14.0f * (float) i;
                wv.startNewSubPath (0.0f, H);   // (0.3.264: from edge to edge; they began at 42 % of the width, with a hard vertical seam there)
                wv.lineTo (0.0f, y0 - amp * 0.3f); wv.cubicTo (W * 0.14f, y0 - amp * 0.8f, W * 0.28f, y0 + amp * 2.2f, W * 0.42f, y0 + amp);
                wv.cubicTo (W * 0.6f, y0 - amp, W * 0.78f, y0 + amp * 1.6f, W, y0 - amp * 0.4f);
                wv.lineTo (W, H); wv.closeSubPath();
                g.setColour (synfx::pal().hi.withAlpha (synfx::light() ? 0.10f : 0.05f)); g.fillPath (wv);
                g.setColour (synfx::pal().hi.withAlpha (synfx::light() ? 0.35f : 0.18f));
                juce::Path edge; edge.startNewSubPath (0.0f, y0 - amp * 0.3f); edge.cubicTo (W * 0.14f, y0 - amp * 0.8f, W * 0.28f, y0 + amp * 2.2f, W * 0.42f, y0 + amp); edge.cubicTo (W * 0.6f, y0 - amp, W * 0.78f, y0 + amp * 1.6f, W, y0 - amp * 0.4f);
                g.strokePath (edge, juce::PathStrokeType (1.0f));
            }
            g.setColour (synfx::pal().hi.withAlpha (synfx::light() ? 0.35f : 0.06f)); g.fillRect (0.0f, 0.0f, (float) rackPort.getRight() + 6.0f, H);   // (a lighter band behind the rack)
            g.setColour (synfx::pal().hi.withAlpha (synfx::light() ? 0.7f : 0.25f)); g.fillRect ((float) rackPort.getRight() + 6.0f, 0.0f, 1.0f, H);
        }
        else   // the chassis: the work area recessed, the rack and the stage bar on raised plates
        {
            g.setColour (synfx::page()); g.fillAll();
            if (! boardPort.getBounds().isEmpty())
            {
                const auto wa = boardPort.getBounds().toFloat().expanded (2.0f, 4.0f).withTrimmedRight (-4.0f);
                g.setColour (juce::Colour (0xffe4e3dd)); g.fillRoundedRectangle (wa, 8.0f);
                g.setColour (synfx::edge()); g.drawRoundedRectangle (wa.reduced (0.5f), 8.0f, 1.0f);
                g.setColour (juce::Colours::black.withAlpha (0.06f)); g.fillRect (wa.getX() + 8.0f, wa.getY() + 1.0f, wa.getWidth() - 16.0f, 2.0f);
            }
            plateBar (rackPort.getBounds().toFloat().reduced (4.0f, 2.0f).withTrimmedTop (-2.0f), 8.0f, false);
        }
        // the name plate over the rack
        if (! brandArea.isEmpty())
        {
            auto b = brandArea.toFloat().reduced (12.0f, 8.0f);
            if (sk == 4)
            {
                g.setColour (synfx::ink()); g.setFont (uiFont (25.0f, true).withExtraKerningFactor (0.06f).italicised());
                const float w1 = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), "CONSOLE ");
                g.drawText ("CONSOLE", b, juce::Justification::centredLeft, false);
                g.setColour (acc); g.drawText ("5", b.withTrimmedLeft (w1), juce::Justification::centredLeft, false);
                g.setColour (synfx::muted()); g.setFont (uiFont (10.5f, true).withExtraKerningFactor (0.25f));
                const float x2 = b.getX() + w1 + 26.0f;
                g.drawText ("TRACKER", juce::Rectangle<float> (x2, b.getCentreY() - 12.0f, 120.0f, 12.0f), juce::Justification::centredLeft, false);
                g.drawText ("SYNTH EDITOR", juce::Rectangle<float> (x2, b.getCentreY() + 1.0f, 120.0f, 12.0f), juce::Justification::centredLeft, false);
            }
            else
            {
                const auto c = juce::Point<float> (b.getX() + 13.0f, b.getCentreY());
                g.setColour (synfx::ink()); g.drawEllipse (c.x - 10.0f, c.y - 10.0f, 20.0f, 20.0f, 2.6f);
                juce::Path o; o.addCentredArc (c.x, c.y, 10.0f, 10.0f, 0.0f, 0.3f, 1.9f, true);
                g.setColour (acc); g.strokePath (o, juce::PathStrokeType (2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.fillEllipse (c.x + 7.0f, c.y - 13.0f, 6.0f, 6.0f);
                g.setColour (synfx::ink()); g.setFont (uiFont (23.0f, true));
                g.drawText ("Orbit Desk", b.withTrimmedLeft (34.0f), juce::Justification::centredLeft, false);
                const float w1 = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), "Orbit Desk");
                if (b.getWidth() > w1 + 34.0f + 90.0f)
                {
                    g.setColour (synfx::muted()); g.setFont (uiFont (10.5f, true).withExtraKerningFactor (0.25f));
                    g.drawText ("SYNTH EDITOR", b.withTrimmedLeft (34.0f + w1 + 12.0f), juce::Justification::centredLeft, false);
                }
            }
        }
        // the stage bar
        if (! tabBar.isEmpty() && ! flowBlocks.empty())
        {
            juce::Rectangle<int> voice, mods;
            for (int i = 0; i < (int) flowBlocks.size(); ++i)
                if (flowBlocks[(size_t) i]->isVisible()) (flowBlocks[(size_t) i]->mod ? mods : voice) = (flowBlocks[(size_t) i]->mod ? mods : voice).isEmpty() ? flowBlocks[(size_t) i]->getBounds() : (flowBlocks[(size_t) i]->mod ? mods : voice).getUnion (flowBlocks[(size_t) i]->getBounds());
            if (sk == 4)
            {
                plateBar (tabBar.toFloat().reduced (6.0f, 4.0f), 8.0f, true);
                if (! mods.isEmpty()) { g.setColour (synfx::edge()); g.fillRect ((float) mods.getX() - 14.0f, (float) tabBar.getY() + 14.0f, 1.0f, (float) tabBar.getHeight() - 28.0f); g.setColour (juce::Colours::white.withAlpha (0.8f)); g.fillRect ((float) mods.getX() - 13.0f, (float) tabBar.getY() + 14.0f, 1.0f, (float) tabBar.getHeight() - 28.0f); }
            }
            else
            {
                for (const auto& rr : { voice, mods })
                {
                    if (rr.isEmpty()) continue;
                    const auto p = rr.toFloat().reduced (-6.0f, 8.0f);
                    g.setColour (synfx::pal().hi.withAlpha (synfx::light() ? 0.45f : 0.07f)); g.fillRoundedRectangle (p, p.getHeight() * 0.5f);
                    g.setColour (synfx::light() ? synfx::pal().hi.withAlpha (0.9f) : synfx::pal().soft); g.drawRoundedRectangle (p, p.getHeight() * 0.5f, 1.0f);
                }
            }
            for (const auto& a : flowArrows)
            {
                const float cx = (float) a.getCentreX(), cy = (float) a.getCentreY();
                juce::Path p; p.startNewSubPath (cx - 3.0f, cy - 6.0f); p.lineTo (cx + 3.0f, cy); p.lineTo (cx - 3.0f, cy + 6.0f);
                g.setColour (sk == 4 ? synfx::ink().withAlpha (0.7f) : synfx::muted().withAlpha (0.7f));
                g.strokePath (p, juce::PathStrokeType (sk == 4 ? 2.2f : 1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            if (stageSel >= 0 && stageSel < (int) flowBlocks.size() && flowBlocks[(size_t) stageSel]->isVisible() && sk == 5)   // (Orbit: a little pointer under the chosen pill)
            {
                const auto b = flowBlocks[(size_t) stageSel]->getBounds();
                juce::Path p; const float cx = (float) b.getCentreX(), y = (float) b.getBottom() - 6.0f;
                p.addTriangle (cx - 6.0f, y - 1.0f, cx + 6.0f, y - 1.0f, cx, y + 5.0f);
                g.setColour (flowBlocks[(size_t) stageSel]->mod ? synfx::modColour() : acc); g.fillPath (p);
            }
        }
        // the bottom strip
        if (! footArea.isEmpty())
        {
            if (sk == 4)
            {
                plateBar (footArea.toFloat().reduced (4.0f, 4.0f), 8.0f, true);
                if (footSep > 0) { g.setColour (synfx::edge()); g.fillRect ((float) footSep, (float) footArea.getY() + 16.0f, 1.0f, (float) footArea.getHeight() - 32.0f); g.setColour (juce::Colours::white.withAlpha (0.8f)); g.fillRect ((float) footSep + 1.0f, (float) footArea.getY() + 16.0f, 1.0f, (float) footArea.getHeight() - 32.0f); }
                if (! keysFrame.isEmpty())
                {
                    const auto kf = keysFrame.toFloat();
                    g.setColour (juce::Colour (0xff2a2d31)); g.fillRoundedRectangle (kf, 5.0f);
                    g.setColour (juce::Colours::white.withAlpha (0.8f)); g.drawRoundedRectangle (kf.expanded (1.0f).translated (0.0f, 1.0f), 6.0f, 1.0f);
                }
            }
            else
            {
                g.setColour (juce::Colours::black.withAlpha (0.05f)); g.fillRoundedRectangle (keysFrame.toFloat().translated (0.0f, 3.0f), 10.0f);
            }
        }
    }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (synfx::page());   // (0.3.214: the sample page wears the look of the synth pages too)
        const int sk = synfx::skinKind();
        if (cardsOn() && sk >= 4 && synthMode) { paintLooks (g, sk); return; }
        if (cardsOn() && ! tabBar.isEmpty())
        {
            g.setColour (synfx::edge()); g.fillRect (tabBar.getX(), tabBar.getBottom() - 1, tabBar.getWidth(), 1);
            if (! flowLine.isEmpty())   // (0.3.209: the signal path: a line through the nodes of the voice, chevrons between them, a dashed line through the modulators)
            {
                g.setColour (synfx::pal().outline); g.fillRect ((float) flowLine.getX(), (float) flowLine.getY() - 1.0f, (float) flowLine.getWidth(), 2.0f);
                for (const auto& a : flowArrows)
                {
                    const float cx = (float) a.getCentreX(), cy = (float) a.getCentreY();
                    juce::Path p; p.startNewSubPath (cx - 3.0f, cy - 6.0f); p.lineTo (cx + 3.0f, cy); p.lineTo (cx - 3.0f, cy + 6.0f);
                    g.setColour (synfx::page()); g.fillRect (cx - 6.0f, cy - 8.0f, 12.0f, 16.0f);
                    g.setColour (synfx::pal().outline); g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                }
                g.setColour (synfx::muted()); g.setFont (uiFont (10.0f, true).withExtraKerningFactor (0.12f));
                g.drawText ("OUT", flowLine.getRight() + 16, flowLine.getY() - 7, 40, 14, juce::Justification::centredLeft, false);
            }
            if (! flowMod.isEmpty())
            {
                g.setColour (synfx::modColour().withAlpha (0.8f));
                for (int x = flowMod.getX(); x < flowMod.getRight(); x += 11) g.fillRect ((float) x, (float) flowMod.getY() - 1.0f, (float) juce::jmin (6, flowMod.getRight() - x), 2.0f);
                g.setFont (uiFont (10.0f, true).withExtraKerningFactor (0.12f));
                g.drawText ("MOD", flowMod.getX() - 62, flowMod.getY() - 7, 34, 14, juce::Justification::centredRight, false);   // (0.3.213: clear of the halo of a chosen node)
            }
            if (stageSel >= 0 && stageSel < (int) flowBlocks.size() && flowBlocks[(size_t) stageSel]->isVisible())   // (the chosen node points at the editor under it)
            {
                const auto b = flowBlocks[(size_t) stageSel]->getBounds();
                juce::Path p; const float cx = (float) b.getCentreX(), y = (float) tabBar.getBottom();
                p.addTriangle (cx - 7.0f, y - 0.5f, cx + 7.0f, y - 0.5f, cx, y - 7.0f);
                g.setColour (flowBlocks[(size_t) stageSel]->mod ? synfx::modColour() : synfx::accent (0).b); g.fillPath (p);
            }
        }
        if (! synthMode) paintSamplePage (g);
        g.setColour (synfx::muted());
        g.setFont (uiFont (11.0f, true));
        const char* labels[] = { "Attack", "Decay", "Sustain", "Release", "Gain" };
        for (int i = 0; ! synthMode && ! clipMode && sampScreen != 2 && i < 5; ++i)   // (on the Envelope screen the dials sit in its panel)
            g.drawText (labels[i], knobBounds (i).withHeight (12), juce::Justification::centred);
        if (clipMode)
        {
            g.setFont (uiFont (12.5f));
            g.drawText ("What you do here is in the song right away. Undo in the lane view takes all of it back.", clipText, juce::Justification::centredRight, true);
        }
        else if (selected < (int) song.instruments.size())
        {
            const auto& in = song.instruments[(size_t) selected];
            g.setColour (synthMode ? synfx::muted() : synfx::ink());
            g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
            const auto where = synthMode ? nameArea : juce::Rectangle<int> (8, getHeight() - 24, getWidth() - 16, 20);
            g.drawText (idxText (selected) + " - " + in.name + (in.type == Instrument::Sampler ? (in.source.isNotEmpty() ? "   [" + juce::File (in.source).getFileName() + "]" : juce::String()) : in.type == Instrument::Plugin ? "   [VST3 plug-in]" : in.type == Instrument::Hardware ? "   [MIDI out]" : "   [synth]"),
                        where, juce::Justification::centredLeft);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds();
        synthPort.setVisible (synthMode);
        auditionBtn.setLookAndFeel (&synSkin);
        synthPort.setLookAndFeel (&synSkin);
        rackPort.setVisible (synthMode);
        rackPort.setLookAndFeel (&synSkin);
        boardPort.setVisible (cardsOn()); boardPort.setLookAndFeel (&synSkin);
        wave.setVisible (! cardsOn()); wave.paused = cardsOn() || popout != nullptr;
        viewBtn.setVisible (false); viewBtn.setLookAndFeel (&synSkin);   // (0.3.247: one look, Orbit Desk in the colours of the theme: no button to choose it)
        { static const char* nm[6] = { "Look: Auto", "Look: Blue", "Look: Dark", "Look: Light", "Look: Console 5", "Look: Orbit Desk" }; viewBtn.setButtonText (nm[juce::jlimit (0, 5, Config::get().synthSkin)]); }
        for (auto& b : stageTab) { b.setVisible (false); b.setLookAndFeel (&synSkin); }
        for (auto* b : { &synth.undoButton(), &synth.redoButton() }) { b->setVisible (synthMode); b->setLookAndFeel (synthMode ? &synSkin : nullptr); }
        if (synthMode)
        {
            // the layer rack at the left (0.3.192); right of it the pictures, the panel and a strip with Undo, Redo and Audition
            auto left = r.removeFromLeft (juce::jlimit (176, 252, r.getWidth() / 6));
            const int sk = synfx::skinKind();
            const bool looks = cardsOn() && sk >= 4;   // 0.3.242: Console 5 / Orbit Desk: a name plate over the rack, their own bottom strip and stage bar
            brandArea = looks && sk == 4 ? left.removeFromTop (54) : juce::Rectangle<int>();   // (0.3.244: Orbit Desk shows no name plate)
            rackPort.setBounds (left);
            {
                const int h = rack.heightFor (left.getHeight());
                rack.setSize (left.getWidth() - (h > left.getHeight() ? 8 : 0), h);
                rack.setSynth (selected, synth.layerIndex());
            }
            auto strip = r.removeFromBottom (looks ? (sk == 5 ? (getHeight() < 780 ? 104 : 128) : (getHeight() < 780 ? 72 : 86)) : cardsOn() ? (getHeight() < 780 ? 48 : 62) : 32);
            const bool tall = strip.getHeight() >= 60;
            keys.setVisible (cardsOn());
            footArea = looks ? strip : juce::Rectangle<int>();
            auditionBtn.getProperties().set ("look45", looks ? 2 : 0); viewBtn.getProperties().set ("look45", looks ? 1 : 0);
            if (looks)   // the bottom strip of the two looks (see paintFoot)
            {
                const bool mac = synth.modelShown() != 4 && ! drumShown();
                for (auto& m : macroSl) { m.setLookAndFeel (&macroLook); m.setSliderStyle (sk == 4 ? juce::Slider::RotaryHorizontalVerticalDrag : juce::Slider::LinearHorizontal); m.setVisible (mac); }
                nameArea = {};
                if (sk == 4)   // Console 5: the play button, the look, a line, four metal knobs, then the keys in a recessed frame
                {
                    auto in = strip.reduced (14, 8);
                    auditionBtn.setBounds (in.removeFromLeft (170).withSizeKeepingCentre (170, 44));
                    in.removeFromLeft (12);
                    viewBtn.setBounds (in.removeFromLeft (150).withSizeKeepingCentre (150, 40));
                    in.removeFromLeft (20);
                    footSep = in.getX();
                    in.removeFromLeft (16);
                    for (int k = 0; k < 4; ++k) { macroCell[k] = mac ? in.removeFromLeft (60) : juce::Rectangle<int>(); macroSl[k].setBounds (macroCell[k]); }
                    in.removeFromLeft (mac ? 20 : 0);
                    keysFrame = in;
                    keys.setBounds (in.reduced (8, 6));
                }
                else   // Orbit Desk: a row of soft pills (play, look, the four macros), the keyboard under it across the page
                {
                    auto in = strip.reduced (12, 6);
                    auto row = in.removeFromTop (46);
                    auditionBtn.setBounds (row.removeFromLeft (168).reduced (0, 4));
                    row.removeFromLeft (10);
                    footSep = row.getX() - 8;
                    const int mw = mac ? (row.getWidth() - 3 * 12) / 4 : 0;
                    for (int k = 0; k < 4; ++k) { macroCell[k] = mac ? juce::Rectangle<int> (row.getX() + k * (mw + 12), row.getY() + 3, mw, row.getHeight() - 6) : juce::Rectangle<int>(); macroSl[k].setBounds (macroCell[k]); }
                    in.removeFromTop (6);
                    keysFrame = in;
                    keys.setBounds (in);
                }
            }
            else
                for (auto& m : macroSl) m.setSliderStyle (juce::Slider::LinearHorizontal);
            if (! cardsOn())
            {
                synth.undoButton().setBounds (strip.removeFromLeft (68).reduced (3, 4));
                synth.redoButton().setBounds (strip.removeFromLeft (68).reduced (3, 4));
                strip.removeFromLeft (10);
            }
            if (cardsOn() && ! looks)   // (the tall strip of the cards: the two buttons and the name at the left, the keys right of them)
            {
                auto buttons = strip.removeFromLeft (292);
                auto row = buttons.removeFromTop (tall ? 32 : 28);
                auditionBtn.setBounds (row.removeFromLeft (146).reduced (3, tall ? 4 : 2));
                viewBtn.setBounds (row.removeFromLeft (120).reduced (3, tall ? 4 : 2));
                nameArea = buttons.withTrimmedLeft (6).withHeight (tall ? 22 : 18);
                const bool mac = synth.modelShown() != 4 && ! drumShown();   // (the analog engine has no modulation page, so no macros; nor has the drum synth)
                auto macros = mac ? strip.removeFromLeft (252) : juce::Rectangle<int>();
                for (int k = 0; k < 4; ++k)
                {
                    macroCell[k] = mac ? juce::Rectangle<int> (macros.getX() + (k % 2) * 126, macros.getY() + 3 + (k / 2) * (tall ? 28 : 22), 122, tall ? 26 : 21) : juce::Rectangle<int>();
                    macroSl[k].setVisible (mac); macroSl[k].setLookAndFeel (&macroLook);
                    macroSl[k].setBounds (macroCell[k]);
                }
                keys.setBounds (strip.reduced (4, 4));
            }
            else if (! looks)
            {
                for (auto& m : macroSl) m.setVisible (false);
                auditionBtn.setBounds (strip.removeFromLeft (146).reduced (3, 4));
                viewBtn.setBounds (strip.removeFromLeft (120).reduced (3, 4));
                strip.removeFromLeft (10);
                nameArea = strip;
            }
            drumView.setVisible (cardsOn() && drumShown());
            if (cardsOn())   // (0.3.201) the cards: the preset bar on top, under it the stages (a grid, or tabs in a narrow page)
            {
                if (drumShown())   // 0.3.271: the drum synth has a page of its own in the place of the preset bar, the stages and the cards
                {
                    splitBar.setVisible (false); synthPort.setVisible (false); boardPort.setVisible (false); quick.setVisible (false);
                    for (auto& b : flowBlocks) if (b != nullptr) b->setVisible (false);
                    for (auto& c : cards) if (c != nullptr) c->setVisible (false);
                    tabBar = {}; flowArrows.clear(); flowMod = flowLine = {};
                    drumView.setInstrument (selected);
                    drumView.setBounds (r);
                    synth.undoButton().setBounds (r.getRight() - 226, r.getY() + 11, 100, 38); synth.redoButton().setBounds (r.getRight() - 118, r.getY() + 11, 100, 38);
                    synth.undoButton().toFront (false); synth.redoButton().toFront (false);
                    if (popout != nullptr) closePopout();
                }
                else
                {
                    ensureCards();
                    splitBar.setVisible (false);
                    synth.setHeaderOnly (true);
                    synthPort.setScrollBarsShown (false, false);
                    auto head = r.removeFromTop (synth.headerHeight());
                    synthPort.setBounds (head);
                    synth.undoButton().setBounds (head.getRight() - 150, head.getY() + 7, 68, 30); synth.redoButton().setBounds (head.getRight() - 78, head.getY() + 7, 68, 30);   // (as on the front panel: undo / redo at the top right)
                    synth.undoButton().toFront (false); synth.redoButton().toFront (false);
                    synth.setSize (head.getWidth(), head.getHeight());
                    synth.relayout();
                    {
                        tabBar = r.removeFromTop (looks ? (sk == 4 ? 66 : 58) : r.getHeight() < 560 ? 78 : 94);
                        layoutFlow (tabBar.reduced (10, 0), synth.modelShown() == 4);
                    }
                    {   // the quick strip stands between the cards and the keys, when the page is tall enough to spare the room
                        const bool room = r.getHeight() >= 620 && r.getWidth() >= 820;
                        quick.setVisible (room);
                        if (room) quick.setBounds (r.removeFromBottom (QuickStrip::kHeight).reduced (8, 0));
                    }
                    boardPort.setBounds (r);
                    boardW = r.getWidth() - 12; boardH = r.getHeight();
                    board.setSize (boardW, layoutCards (boardW, boardH));
                    wave.layer = synth.layerIndex();
                    if (popout != nullptr) { popout->setBounds (getLocalBounds()); popout->toFront (false); }
                }
                juce::Component* old[] = { &attack, &decay, &sustain, &release, &gain, &rootNote, &rootLabel, &waveCombo };
                for (auto* c : old) c->setVisible (false);
                for (auto& t : tools) t.b->setVisible (false);
            for (juce::Component* c : { (juce::Component*) overview.get(), (juce::Component*) ruler.get(), (juce::Component*) selBar.get(), (juce::Component*) &snapBtn, (juce::Component*) screenSeg.get() }) if (c != nullptr) c->setVisible (false);
            statusArea = infoArea = screenBar = {};
            layoutLoop ({}, false);
            layoutEnv ({}, false);
            layoutSli ({}, false);
                recordBtn.setVisible (false);
                keepBtn.setVisible (false); grainSl.setVisible (false);
                for (juce::Component* c : { (juce::Component*) &bpmSl, (juce::Component*) &bpmDetectBtn, (juce::Component*) &bpmDoubleBtn, (juce::Component*) &bpmHalfBtn, (juce::Component*) &bpmTripleBtn, (juce::Component*) &bpmThirdBtn, (juce::Component*) &bpmSongBtn, (juce::Component*) &syncBtn, (juce::Component*) &syncMode }) c->setVisible (false);
                return;
            }
            synth.setHeaderOnly (false);
            synthPort.setScrollBarsShown (true, true);
            // the picture (the waveform / envelope) is the same size for every engine and page (0.3.127): a fixed strip on top, the panel right under it
            // (a short panel, like the analog one, leaves the space at the bottom instead of making the picture huge)
            // (0.3.197) the picture takes the height the user dragged its lower edge to (else kSynthPicH) and, when the page below needs less, the rest, up to 600.
            // The page below is never drawn smaller than kMinZoom: when the window is too narrow or too low for that, the view scrolls (a bar at the right and / or at the bottom).
            constexpr int sbT = 12;
            const int picBase = picUser > 0 ? juce::jlimit (60, juce::jmax (60, r.getHeight() - 160), picUser) : kSynthPicH;
            const int w0 = r.getWidth(), minW = synth.minPanelWidth();
            const int avail = juce::jmax (120, r.getHeight() - picBase);
            bool vs = false, hs = false; int pw = juce::jmax (w0, minW), ph = 0;
            synth.setFill (picUser > 0);
            auto needW = [&] { return juce::jmax (synth.minPanelWidth(), picUser > 0 ? synth.fillWidth() : 0); };
            for (int pass = 0; pass < 3; ++pass)
            {
                const int vw = w0 - (vs ? sbT : 0);
                synth.setMaxHeight (avail - (hs ? sbT : 0));
                int mw = needW();
                const bool h2 = vw < mw;
                if (h2 != hs) { hs = h2; synth.setMaxHeight (avail - (hs ? sbT : 0)); mw = needW(); }
                pw = juce::jmax (vw, mw);
                ph = synth.requiredHeight (pw);
                const bool v = ph > avail - (hs ? sbT : 0) + 2;
                if (v == vs) break;
                vs = v;
            }
            vs = ph > avail - (hs ? sbT : 0) + 2;
            const int picH = vs || picUser > 0 ? picBase : juce::jmin (juce::jmax (600, picBase), picBase + (avail - (hs ? sbT : 0) - ph));
            picNow = picH;
            const int picTop = r.getY();
            wave.setBounds (r.removeFromTop (picH).reduced (6, 6));
            auto sb = r.removeFromTop (juce::jmin (ph + (hs ? sbT : 0), avail));
            synthPort.setBounds (sb);
            synth.setSize (pw, ph);
            splitBar.setBounds (sb.getX(), picTop + picH - 5, sb.getWidth(), 10);
            splitBar.setVisible (true); splitBar.toFront (false);
            synth.relayout();            synth.relayout();
            wave.layer = synth.layerIndex();
            if (popout != nullptr) { popout->setBounds (getLocalBounds()); popout->toFront (false); }
            juce::Component* old[] = { &attack, &decay, &sustain, &release, &gain, &rootNote, &rootLabel, &waveCombo };
            for (auto* c : old) c->setVisible (false);
            for (auto& t : tools) t.b->setVisible (false);
            for (juce::Component* c : { (juce::Component*) overview.get(), (juce::Component*) ruler.get(), (juce::Component*) selBar.get(), (juce::Component*) &snapBtn, (juce::Component*) screenSeg.get() }) if (c != nullptr) c->setVisible (false);
            statusArea = infoArea = screenBar = {};
            layoutLoop ({}, false);
            layoutEnv ({}, false);
            layoutSli ({}, false);
            recordBtn.setVisible (false);
            keepBtn.setVisible (false); grainSl.setVisible (false);
            for (juce::Component* c : { (juce::Component*) &bpmSl, (juce::Component*) &bpmDetectBtn, (juce::Component*) &bpmDoubleBtn, (juce::Component*) &bpmHalfBtn, (juce::Component*) &bpmTripleBtn, (juce::Component*) &bpmThirdBtn, (juce::Component*) &bpmSongBtn, (juce::Component*) &syncBtn, (juce::Component*) &syncMode }) c->setVisible (false);
            return;
        }
        closePopout();
        splitBar.setVisible (false);
        // 0.3.214: what only the synth page has goes away (the signal path, the keyboard and the macros of the cards stayed on top of the sample editor after a switch from a synth)
        keys.setVisible (false);
        for (auto& b : flowBlocks) if (b != nullptr) b->setVisible (false);
        for (auto& m : macroSl) m.setVisible (false);
        quick.setVisible (false);
        tabBar = {}; flowLine = flowMod = {}; flowArrows.clear();
        juce::Component* old[] = { &attack, &decay, &sustain, &release, &gain, &rootNote, &rootLabel };
        for (auto* c : old) c->setVisible (true);
        waveCombo.setVisible (false);   // (the oscillator shape belongs to the synth page)
        auto ctl = r.removeFromBottom (clipMode ? 56 : 178);
        {   // 0.3.214, the Edit screen: the toolbar, the overview, the ruler, the waveform, the status line
            auto top = r.reduced (10, 0);
            screenBar = top.removeFromTop (40);   // (0.3.215: the screens Edit / Loop, the name of the sample)
            screenSeg->setBounds (screenBar.getX(), screenBar.getY() + 8, 360, 28); screenSeg->setVisible (! clipMode); screenSeg->setSelected (sampScreen);
            const bool ed = sampScreen == 0;
            const auto loopArea = top.withTrimmedTop (4);
            layoutTools (top.removeFromTop (54));
            for (auto& t : tools) t.b->setVisible (ed && ! (clipMode && t.group == 4));
            top.removeFromTop (6);
            overview->setBounds (top.removeFromTop (30)); overview->setVisible (ed);
            top.removeFromTop (2);
            ruler->setBounds (top.removeFromTop (20)); ruler->setVisible (ed);
            statusArea = top.removeFromBottom (30);
            wave.setBounds (top); wave.setVisible (ed);
            snapBtn.setBounds (statusArea.getRight() - 190, statusArea.getY() + 4, 190, 22); snapBtn.setVisible (ed);
            if (! ed) statusArea = {};
            layoutLoop (loopArea, sampScreen == 1);
            refreshLoopUi();
            envArea = loopArea;
            const int ix = sampScreen == 2 ? 12 : 530;   // (the Envelope screen has the dials in its panel: the info panel takes their place)
            infoArea = { ix, ctl.getY() + 30, juce::jmax (0, ctl.getRight() - 170 - ix - 10), juce::jmax (0, ctl.getHeight() - 30 - 32) };
            viewBtn.setBounds (ctl.getRight() - 150, ctl.getY() + 2, 140, 22);
            // (the bar of the tempo and the box of the sync mode in the ink of the look: on the Light look their text was white on white)
            bpmSl.setColour (juce::Slider::textBoxTextColourId, synfx::ink());
            bpmSl.setColour (juce::Slider::trackColourId, synfx::accent (0).b.withAlpha (synfx::light() ? 0.28f : 0.4f));
            bpmSl.setColour (juce::Slider::textBoxOutlineColourId, synfx::edge());
            syncMode.setColour (juce::ComboBox::textColourId, synfx::ink());
        }
        if (clipMode)   // under the waveform: Play, the copies of the clip, a line of text
        {
            for (juce::Component* c : { (juce::Component*) &attack, (juce::Component*) &decay, (juce::Component*) &sustain, (juce::Component*) &release, (juce::Component*) &gain, (juce::Component*) &rootNote, (juce::Component*) &rootLabel,
                                        (juce::Component*) &bpmSl, (juce::Component*) &bpmDetectBtn, (juce::Component*) &bpmDoubleBtn, (juce::Component*) &bpmHalfBtn, (juce::Component*) &bpmTripleBtn, (juce::Component*) &bpmThirdBtn,
                                        (juce::Component*) &syncBtn, (juce::Component*) &syncMode, (juce::Component*) &bpmSongBtn, (juce::Component*) &recordBtn, (juce::Component*) &keepBtn, (juce::Component*) &grainSl, (juce::Component*) &viewBtn })
                c->setVisible (false);
            infoArea = {};
            auto row = ctl.reduced (10, 11);
            auditionBtn.setBounds (row.removeFromLeft (140)); auditionBtn.setVisible (true);
            row.removeFromLeft (16);
            allBtn.setVisible (clipCopies > 0);
            if (clipCopies > 0) allBtn.setBounds (row.removeFromLeft (330));
            clipText = row.withTrimmedLeft (12);
            layoutEnv (envArea, false); layoutSli (envArea, false);
            placeSelBar();
            return;
        }
        {   // tempo strip above the knobs
            auto st = juce::Rectangle<int> (8, ctl.getY() + 2, juce::jmin (520, ctl.getRight() - 170 - 8), 24);
            auto put = [&] (juce::Component& c, int w) { c.setBounds (st.removeFromLeft (w)); st.removeFromLeft (4); c.setVisible (true); };
            put (bpmSl, 100); put (bpmDetectBtn, 50); put (bpmDoubleBtn, 26); put (bpmHalfBtn, 26); put (bpmTripleBtn, 26); put (bpmThirdBtn, 26); put (syncBtn, 66); put (syncMode, 80); put (bpmSongBtn, 58);
        }
        waveCombo.setBounds (ctl.getRight() - 150, ctl.getY() + 2, 140, 22);
        rootLabel.setBounds (ctl.getRight() - 150, ctl.getY() + 27, 40, 22);
        rootNote.setBounds (ctl.getRight() - 106, ctl.getY() + 27, 96, 22);
        auditionBtn.setBounds (ctl.getRight() - 150, ctl.getY() + 52, 140, 24);
        recordBtn.setBounds (ctl.getRight() - 150, ctl.getY() + 79, 140, 24);
        keepBtn.setBounds (ctl.getRight() - 150, ctl.getY() + 106, 140, 20);
        grainSl.setBounds (ctl.getRight() - 150, ctl.getY() + 126, 142, 20);
        recordBtn.setVisible (true);
        keepBtn.setVisible (true); grainSl.setVisible (true);
        juce::Slider* knobs[] = { &attack, &decay, &sustain, &release, &gain };
        for (int i = 0; i < 5; ++i)
            knobs[i]->setBounds (knobBounds (i).withTrimmedTop (12));
        layoutEnv (envArea, sampScreen == 2);
        refreshEnvUi();
        layoutSli (envArea, sampScreen == 3);
        refreshSliUi();
        placeSelBar();
    }

private:
    juce::Rectangle<int> knobBounds (int i) const
    {
        return { 12 + i * 100, getHeight() - 150 + 6, 96, 112 };
    }

    // Granular engine: an audio file becomes the grain source of the selected synth (mono, at most 30 seconds, kept inside the song)
    void chooseGrainSample()
    {
        if (onChooseGrain) { onChooseGrain (selected); return; }   // the owner's sample browser (same folder, with pre-listening)
        grainChooser = std::make_unique<juce::FileChooser> ("Load a sample for the granular engine", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        const int inst = selected;
        grainChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, inst] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f.existsAsFile()) setGrainSample (inst, f);
        });
    }

public:
    // Wavetable engine: import an audio file as the "User table" of the selected synth (see SynthTables::framesFromAudio)
    void chooseWavetable()
    {
        grainChooser = std::make_unique<juce::FileChooser> ("Import a wavetable (audio file)", juce::File (Config::get().samplePath), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        const int inst = selected;
        grainChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, inst] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (! f.existsAsFile()) return;
            if (! setUserWavetable (inst, f))
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Import wavetable", "Could not read " + f.getFileName());
        });
    }

    bool setUserWavetable (int inst, const juce::File& f)
    {
        Instrument tmp;
        if (! tmp.loadSource (f.getFullPathName()) || tmp.sample.getNumSamples() < 64) return false;
        const int n = juce::jmin (tmp.sample.getNumSamples(), SynthTables::kSize * 1024), nc = tmp.sample.getNumChannels();
        std::vector<float> mono ((size_t) n);
        for (int i = 0; i < n; ++i) mono[(size_t) i] = nc > 1 ? 0.5f * (tmp.sample.getSample (0, i) + tmp.sample.getSample (1, i)) : tmp.sample.getSample (0, i);
        auto table = SynthTables::buildUser (f.getFileNameWithoutExtension(), SynthTables::framesFromAudio (mono.data(), n));
        {
            const juce::ScopedLock sl (song.lock);
            if (inst < 0 || inst >= (int) song.instruments.size() || song.instruments[(size_t) inst].type != Instrument::Synth) return false;
            auto& in = song.instruments[(size_t) inst];
            if (layers::isStack (in))   // (a layered synth: the shown layer gets the table, and becomes a wavetable layer if it was something else)
                layers::edit (in, inst == selected ? synth.layerIndex() : layers::first (in), [&table] (Instrument& s)
                {
                    if (s.engine != 1) layers::switchModel (s, 1);
                    s.wtUser = table; s.wtTable = SynthTables::kUser;
                });
            else { in.wtUser = table; in.wtTable = SynthTables::kUser; in.engine = 1; }
        }
        refresh();
        return true;
    }

    bool setGrainSample (int inst, const juce::File& f)
    {
        Instrument tmp;
        if (! tmp.loadSource (f.getFullPathName()) || tmp.sample.getNumSamples() < 64) return false;
        const int n = juce::jmin (tmp.sample.getNumSamples(), (int) (tmp.sampleRate * 30.0)), nc = tmp.sample.getNumChannels();
        juce::AudioBuffer<float> mono (1, n);
        mono.copyFrom (0, 0, tmp.sample, 0, 0, n);
        if (nc > 1) { mono.addFrom (0, 0, tmp.sample, 1, 0, n); mono.applyGain (0.5f); }
        int show = -1;
        {
            const juce::ScopedLock sl (song.lock);
            if (inst < 0 || inst >= (int) song.instruments.size() || song.instruments[(size_t) inst].type != Instrument::Synth) return false;
            auto& in = song.instruments[(size_t) inst];
            in.sample = mono; in.sampleRate = tmp.sampleRate; in.grSource = 0;
            if (layers::isStack (in))   // the layers share the sample: the shown layer cuts grains from it when it is granular, else the first granular one, else a new one
            {
                int k = inst == selected ? layers::valid (in, synth.layerIndex()) : layers::first (in);
                if (layers::sound (in, k).engine != 2)
                {
                    int g = -1;
                    for (int j = 0; j < layers::kMax; ++j) if (g < 0 && layers::used (in, j) && layers::sound (in, j).engine == 2) g = j;
                    if (g < 0) g = layers::add (in, defaultSynth (2));
                    if (g >= 0) k = g; else layers::edit (in, k, [] (Instrument& s) { layers::switchModel (s, 2); });
                }
                layers::edit (in, k, [] (Instrument& s) { s.grSource = 0; });
                in.lyMode[k] = 1;
                show = k;
            }
            else in.engine = 2;
        }
        refresh();
        if (show >= 0 && inst == selected) synth.selectLayer (show);
        return true;
    }

    // Sampler -> granular synth: the instrument's own sample becomes the grain source (mono, at most 30 seconds, kept inside the song).
    // The grains start at the beginning and travel through the sample at its original speed, so it first sounds close to the sample.
    bool toGranular (int inst)
    {
        {
            const juce::ScopedLock sl (song.lock);
            if (inst < 0 || inst >= (int) song.instruments.size()) return false;
            if (! song.instruments[(size_t) inst].toGranular()) return false;
        }
        undoStack.erase (std::remove_if (undoStack.begin(), undoStack.end(), [inst] (const SampleState& s) { return s.inst == inst; }), undoStack.end());
        redoStack.erase (std::remove_if (redoStack.begin(), redoStack.end(), [inst] (const SampleState& s) { return s.inst == inst; }), redoStack.end());
        wave.clearSelection();
        refresh();
        return true;
    }

    // Tempo strip: what the sync does right now, in the tooltip of the Sync button
    void refreshTempoUi()
    {
        if (selected >= (int) song.instruments.size()) return;
        const auto& in = song.instruments[(size_t) selected];
        const bool smp = in.type == Instrument::Sampler;
        for (juce::Component* c : { (juce::Component*) &bpmDetectBtn, (juce::Component*) &bpmDoubleBtn, (juce::Component*) &bpmHalfBtn, (juce::Component*) &bpmTripleBtn, (juce::Component*) &bpmThirdBtn, (juce::Component*) &bpmSl }) c->setEnabled (smp);
        syncBtn.setEnabled (smp && in.sampleBpm >= 20.0f);
        syncMode.setEnabled (smp && in.bpmSync);
        bpmSongBtn.setEnabled (smp && in.sampleBpm >= 20.0f);
        juce::String t = "Play this sample at the song tempo (speed factor = song BPM / sample BPM: a higher sample BPM plays slower, a lower one faster)";
        if (smp && in.sampleBpm >= 20.0f)
        {
            const double r = Instrument::tempoRatio (in.sampleBpm, song.bpm);
            t += juce::String ("\nNow: sample ") + juce::String (in.sampleBpm, 2) + " BPM, song " + juce::String (song.bpm, 2) + " BPM, speed x" + juce::String (r, 3) + (in.bpmSync ? "" : " (sync is off)");
        }
        syncBtn.setTooltip (t);
    }
    void detectTempo()
    {
        juce::AudioBuffer<float> copy; double sr = 44100.0;
        {
            const juce::ScopedLock sl (song.lock);
            if (selected >= (int) song.instruments.size() || song.instruments[(size_t) selected].type != Instrument::Sampler) return;
            copy = song.instruments[(size_t) selected].sample; sr = song.instruments[(size_t) selected].sampleRate;
        }
        const auto r = detectBpm (copy, sr);
        if (r.bpm < 20.0f) { if (onStatus) onStatus ("No tempo found: the sample is too short or has no clear beat. Type the BPM by hand."); return; }
        editInst ([&] (Instrument& in) { in.sampleBpm = r.bpm; });
        bpmSl.setValue (r.bpm, juce::dontSendNotification);
        refreshTempoUi();
        if (onStatus) onStatus ("Detected " + juce::String (r.bpm, 2) + " BPM" + (r.beats > 0 ? " (" + juce::String (r.beats) + " beats)" : juce::String()) + (r.confidence < 0.5f ? " - not sure, check it by ear" : ""));
    }
    void scaleTempo (float f)
    {
        editInst ([&] (Instrument& in) { if (in.sampleBpm >= 20.0f) in.sampleBpm = juce::jlimit (20.0f, 600.0f, in.sampleBpm * f); });
        refresh();
    }

private:
    template <typename F> void editInst (F&& f)
    {
        const juce::ScopedLock sl (song.lock);
        if (selected < (int) song.instruments.size()) f (song.instruments[(size_t) selected]);
    }

    template <typename F> void withBuffer (F&& f, bool useSelection = true)
    {
        if (selected >= (int) song.instruments.size()) return;
        {
            const juce::ScopedLock sl (song.lock);
            auto& in = song.instruments[(size_t) selected];
            if (in.type != Instrument::Sampler || in.sample.getNumSamples() == 0) return;
            int a = 0, e = in.sample.getNumSamples();
            if (useSelection && wave.hasSelection()) { a = wave.selStart(); e = wave.selEnd(); }
            snapshot();
            f (in.sample, a, e);
            in.sampleEdited = true;
        }
        wave.repaint();
    }

    Song& song;
    Engine& engine;
    int selected = 0;
public:
    static constexpr int kSynthPicH = 280;   // the height of the picture (waveform / envelope) above the synth panel: the same for every engine and page (twice as high since 0.3.133)
    static int synthPicHeight (int windowH) { return juce::jlimit (kSynthPicH, 460, windowH - 24 - 700); }   // 700 = what the tallest page needs below the picture
    int testPictureHeight() const { return synthMode ? wave.getHeight() + 12 : 0; }
    int testPanelTop() const { return synthMode ? synthPort.getY() : 0; }
    SynthPanel& testSynth() { return synth; }
    WaveDisplay& testWave() { return wave; }
private:
    WaveDisplay wave;
    // (0.3.197) the lower edge of the picture strip: drag it to give the pictures or the editing page more room, double-click for the automatic height
    struct PicSplit : juce::Component
    {
        std::function<void()> onStart; std::function<void (int)> onDragY; std::function<void()> onReset;
        PicSplit() { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
        void paint (juce::Graphics& g) override
        {
            g.setColour (juce::Colours::white.withAlpha (isMouseOverOrDragging() ? 0.55f : 0.22f));
            const float cx = (float) getWidth() * 0.5f, cy = (float) getHeight() * 0.5f;
            for (int i = -2; i <= 2; ++i) g.fillEllipse (cx + (float) i * 9.0f - 1.5f, cy - 1.5f, 3.0f, 3.0f);
        }
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }
        void mouseDown (const juce::MouseEvent&) override { if (onStart) onStart(); }
        void mouseDrag (const juce::MouseEvent& e) override { if (onDragY) onDragY (e.getDistanceFromDragStartY()); }
        void mouseDoubleClick (const juce::MouseEvent&) override { if (onReset) onReset(); }
    };
    PicSplit splitBar;
    int picUser = 0, picNow = kSynthPicH, picStart = 0;   // picUser: the height the user dragged the picture strip to (0 = automatic)
    synfx::SynLook synSkin;   // the buttons and the scroll bar of the synth page (before them: it must outlive them)
    DrumView drumView { song, engine };   // 0.3.271: the page of the drum synth (after synSkin: it uses it)
public:
    static inline bool sForceClassic = false;   // (the self-tests measure the classic page)
    bool cardsOn() const { return synthMode && ! sForceClassic; }   // 0.3.208: the cards are the only synth page (the old page stays only for the self-tests)
private:
    std::vector<std::unique_ptr<StageCard>> cards;   // (0.3.201) tiles 1 to 5
    juce::Component board;
    juce::Viewport boardPort;
    FlatTab stageTab[6]; juce::TextButton viewBtn; juce::Rectangle<int> tabBar;
    std::vector<std::unique_ptr<FlowBlock>> flowBlocks; std::vector<juce::Rectangle<int>> flowArrows; juce::Rectangle<int> flowMod, flowLine;
    int stageSel = 0, boardW = 0, boardH = 0;
    static constexpr int kGridMinW = 1000;   // a page narrower than this shows one stage at a time, with tabs
    SynthPanel synth;
    juce::Viewport synthPort;
    LayerRack rack;
    juce::Viewport rackPort;
    juce::Rectangle<int> nameArea;   // (the synth page: the instrument's name on the bottom strip)
    juce::Rectangle<int> brandArea, footArea, keysFrame;   // 0.3.242 (Console 5 / Orbit Desk): the name plate over the rack, the bottom strip, the frame of the keys
    int footSep = 0;                 // (x of the thin line between the buttons and the macros)
    std::unique_ptr<juce::FileChooser> grainChooser;
    bool synthMode = false;
    juce::Slider attack, decay, sustain, release, gain, rootNote;
    juce::Label rootLabel;
    juce::ComboBox waveCombo;
    juce::TextButton auditionBtn, recordBtn;
    bool clipMode = false; int clipCopies = 0;   // 0.3.266: see setClipMode
    std::function<void()> onClipPlay;
    juce::ToggleButton allBtn;
    juce::Rectangle<int> clipText;
    MiniKeys keys;
    QuickStrip quick;
    MacroLook macroLook;   // (before the sliders: it must outlive them)
    juce::Slider macroSl[4]; juce::Rectangle<int> macroCell[4];
    juce::ToggleButton keepBtn;
    juce::Slider grainSl;
    juce::Slider bpmSl;                       // tempo of the loop in the sample
    juce::TextButton bpmDetectBtn, bpmDoubleBtn, bpmHalfBtn, bpmTripleBtn, bpmThirdBtn, bpmSongBtn;
    juce::ToggleButton syncBtn;
    juce::ComboBox syncMode;
    struct ToolSlot { std::unique_ptr<ToolPill> b; juce::String tip, sc; int group = 0, kind = 0; bool needsSel = false; };   // kind: 1 undo, 2 redo, 3 paste
    std::vector<ToolSlot> tools;   // (0.3.214: the toolbar of the Edit screen; groups 0 edit, 1 level, 2 time & pitch, 3 repair, 4 make into, 5 undo / redo)
    ToolPill* gainPill = nullptr; ToolPill* morePill = nullptr; ToolPill* makePill = nullptr; ToolPill* loopPill = nullptr;
    juce::Rectangle<int> groupCap[6], statusArea, infoArea;
    std::unique_ptr<SampleOverview> overview;
    std::unique_ptr<SampleRuler> ruler;
    std::unique_ptr<SampleSelBar> selBar;
    juce::ToggleButton snapBtn;
    // 0.3.215: the screens (0 Edit, 1 Loop) and the Loop screen
    int sampScreen = 0;
    std::unique_ptr<SegRow> screenSeg, loopDirSeg, loopBeatSeg, loopRelSeg;
    std::unique_ptr<LoopView> loopView;
    std::unique_ptr<SeamView> seamView;
    juce::Slider loopStartSl, loopEndSl, loopXfSl;
    juce::ToggleButton loopSnapBtn;
    std::unique_ptr<ToolPill> loopSelBtn, loopFindBtn, loopClearBtn;
    juce::Rectangle<int> loopPanel, screenBar;
    int loopRowY[4] {}, loopDialY = 0, loopHairY = 0, loopHintY = 0, loopBtnY = 0;
    bool refreshingLoop = false;
    // 0.3.216: the Envelope screen
    EnvRowLook rowLook;   // (before the sliders: it must outlive them)
    std::unique_ptr<EnvNoteView> envView;
    std::unique_ptr<SegRow> envVoiceSeg, envChokeSeg;
    juce::Slider envRootSl, envFineSl, envStartSl, envVelVolSl, envVelStartSl, envGainSl, envPanSl, envVibSl, envVibRateSl, envVibRiseSl;
    static constexpr int kEnvRows = 12;
    std::unique_ptr<ToolPill> envFindBtn, envPlayBtn;
    juce::Rectangle<int> envPanel, envArea;
    int envRowY[kEnvRows] {}, envRowH = 36, envDialY = 0, envHairY = 0, envPlayY = 0, envHintY = 0;
    bool refreshingEnv = false;
    juce::String pitchFound;   // what Find pitch found (shown beside the root note)
    // 0.3.217: the Slices screen
    std::unique_ptr<SliceView> sliceView;
    std::unique_ptr<SlicePads> slicePads;
    std::unique_ptr<SegRow> sliMethodSeg, sliMaxSeg, sliGridSeg, sliCountSeg, sliEachSeg;
    juce::Slider sliSensSl, sliMinSl, sliFadeSl, sliRootSl;
    std::unique_ptr<ToolPill> sliPatternBtn, sliInstBtn, sliWriteBtn, sliClearBtn;
    juce::Rectangle<int> sliPanel;
    int sliRowY[4] {}, sliDialY = 0, sliHairY = 0, sliBtnY = 0, sliHintY = 0;
    int sliHow = -1;        // the method that made the slices (-1: moved or made by hand)
    int sliNote = -1;       // the key a click or a pad plays now
    int sliForceLit = -1;   // (screenshots: the slice shown as playing)
    bool refreshingSli = false;
    std::unique_ptr<juce::DialogWindow> fxWin, pitWin;
};
} // namespace tk
