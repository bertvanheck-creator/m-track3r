#pragma once
#include "InstrumentUi.h"
#include "SynthSkin.h"

// 0.3.264: the settings you reach for most, always at hand under the cards of a synth: the filter (cutoff, resonance, envelope depth) and the
// loudness envelope (attack, decay, sustain, release) of the layer that is shown. They are the same settings as on the FILTER and ENVELOPES pages.
namespace tk
{
class QuickStrip : public juce::Component
{
public:
    static constexpr int kCount = 7, kHeight = 54;
    std::function<void()> onBegin;                              // before a drag (one undo step)
    std::function<void (const std::function<void (Instrument&)>&)> onEdit;

    QuickStrip()
    {
        struct D { const char* n; double lo, hi, st, mid, def; const char* tip; };
        static const D d[kCount] = {
            { "Cutoff", 20, 20000, 1, 1000, 8000, "Cutoff of the filter. Turn it while the filter is off and a low-pass filter is switched on." },
            { "Resonance", 0, 1, 0.01, 0, 0.2, "Resonance of the filter" },
            { "Filter env", -1, 1, 0.01, 0, 0.0, "How far the filter envelope opens (right) or closes (left) the filter" },
            { "Attack", 0, 2, 0.001, 0.1, 0.005, "Attack: how long the sound takes to reach its full level" },
            { "Decay", 0.001, 2, 0.001, 0.2, 0.15, "Decay: how long it takes to fall to the sustain level" },
            { "Sustain", 0, 1, 0.01, 0, 0.7, "Sustain: the level while the note is held" },
            { "Release", 0.002, 4, 0.001, 0.3, 0.15, "Release: how long the sound rings after the note stops" } };
        for (int i = 0; i < kCount; ++i)
        {
            auto& s = sl[i];
            s.setSliderStyle (juce::Slider::LinearHorizontal); s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            s.setRange (d[i].lo, d[i].hi, d[i].st); if (d[i].mid > 0) s.setSkewFactorFromMidPoint (d[i].mid);
            s.setName (d[i].n); s.setTitle (d[i].n); s.setTooltip (d[i].tip); s.setDoubleClickReturnValue (true, d[i].def);
            s.setWantsKeyboardFocus (false); s.setLookAndFeel (&look);
            s.textFromValueFunction = [i] (double v) { return text (i, v); };
            s.onDragStart = [this] { if (onBegin) onBegin(); };
            s.onValueChange = [this, i] { const float v = (float) sl[i].getValue(); if (onEdit) onEdit ([i, v] (Instrument& in) { put (in, i, v); }); };
            addAndMakeVisible (s);
        }
    }
    ~QuickStrip() override { for (auto& s : sl) s.setLookAndFeel (nullptr); }

    static bool filterOff (const Instrument& in) { return in.engine == 4 ? in.vaFilt == 6 : in.filtType == Instrument::FilterOff; }
    static void put (Instrument& in, int i, float v)
    {
        if (i < 3 && filterOff (in)) { if (in.engine == 4) in.vaFilt = 0; else in.filtType = Instrument::LowPass; }
        switch (i) { case 0: in.cutoff = v; break; case 1: in.reso = v; break; case 2: in.fltEnv = v; break; case 3: in.attack = v; break;
                     case 4: in.decay = v; break; case 5: in.sustain = v; break; default: in.release = v; }
    }
    static float get (const Instrument& in, int i)
    {
        switch (i) { case 0: return in.cutoff; case 1: return in.reso; case 2: return in.fltEnv; case 3: return in.attack; case 4: return in.decay; case 5: return in.sustain; default: return in.release; }
    }
    void sync (const Instrument& in)
    {
        const bool off = filterOff (in);
        for (int i = 0; i < kCount; ++i)
        {
            if (! sl[i].isMouseButtonDown()) sl[i].setValue (get (in, i), juce::dontSendNotification);
            if (i < 3 && sl[i].getProperties().set ("off", off)) sl[i].repaint();
        }
        if (off != isOff) { isOff = off; repaint(); }
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (4, 3);
        const int gap = 10, w = (r.getWidth() - gap) / kCount;
        boxF = r.removeFromLeft (w * 3); r.removeFromLeft (gap); boxA = r;
        auto lay = [this] (juce::Rectangle<int> b, int first, int n) { b = b.reduced (12, 3); const int cw = b.getWidth() / n; for (int i = 0; i < n; ++i) sl[first + i].setBounds (b.removeFromLeft (cw).reduced (6, 0)); };
        lay (boxF, 0, 3); lay (boxA, 3, 4);
    }
    void paint (juce::Graphics& g) override
    {
        for (const auto& b : { boxF, boxA })
        {
            const auto r = b.toFloat().reduced (0.5f);
            g.setColour (synfx::body()); g.fillRoundedRectangle (r, 12.0f);
            g.setColour (synfx::edge()); g.drawRoundedRectangle (r, 12.0f, 1.0f);
        }
    }
    juce::Slider sl[kCount];

private:
    static juce::String text (int i, double v)
    {
        if (i == 0) return v >= 1000.0 ? juce::String (v / 1000.0, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
        if (i == 1 || i == 5) return juce::String (juce::roundToInt (v * 100.0)) + " %";
        if (i == 2) return (v > 0.004 ? "+" : "") + juce::String (juce::roundToInt (v * 100.0)) + " %";
        return v < 1.0 ? juce::String (juce::roundToInt (v * 1000.0)) + " ms" : juce::String (v, 2) + " s";
    }
    struct Look : juce::LookAndFeel_V4
    {
        juce::Slider::SliderLayout getSliderLayout (juce::Slider& s) override { juce::Slider::SliderLayout l; l.sliderBounds = s.getLocalBounds().reduced (6, 0); return l; }
        int getSliderThumbRadius (juce::Slider&) override { return 0; }
        void drawLinearSlider (juce::Graphics& g, int x, int, int w, int h, float, float, float, juce::Slider::SliderStyle, juce::Slider& s) override
        {
            const bool off = (bool) s.getProperties()["off"], hot = s.isMouseOverOrDragging();
            const auto acc = off ? synfx::muted() : synfx::accent (0).b;
            const float p = (float) s.valueToProportionOfLength (s.getValue()), z = s.getMinimum() < 0.0 ? 0.5f : 0.0f, cy = (float) h - 11.0f, tx = (float) x + (float) w * p;
            auto top = juce::Rectangle<float> ((float) x - 5.0f, 2.0f, (float) w + 10.0f, 18.0f);
            g.setFont (uiFont (12.5f, true));
            const auto val = off && s.getName() == "Cutoff" ? juce::String ("filter off") : s.getTextFromValue (s.getValue());
            g.setColour (off ? synfx::muted() : synfx::ink()); g.drawText (val, top, juce::Justification::centredRight, false);
            g.setColour (hot ? synfx::ink() : synfx::muted());
            g.drawText (s.getName(), top.withTrimmedRight (juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), val) + 4.0f), juce::Justification::centredLeft, true);
            g.setColour (synfx::edge()); g.fillRoundedRectangle ((float) x, cy - 2.0f, (float) w, 4.0f, 2.0f);
            const float a = juce::jmin (p, z), b = juce::jmax (p, z);
            g.setColour (acc.withAlpha (off ? 0.5f : 1.0f)); g.fillRoundedRectangle ((float) x + (float) w * a, cy - 2.0f, (float) w * (b - a), 4.0f, 2.0f);
            const float tr = hot ? 7.5f : 6.5f;
            g.setColour (synfx::page()); g.fillEllipse (tx - tr, cy - tr, tr * 2.0f, tr * 2.0f);
            g.setColour (acc); g.drawEllipse (tx - tr + 1.25f, cy - tr + 1.25f, (tr - 1.25f) * 2.0f, (tr - 1.25f) * 2.0f, 2.5f);
        }
    } look;
    juce::Rectangle<int> boxF, boxA;
    bool isOff = false;
};
}
