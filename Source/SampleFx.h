#pragma once
#include "Config.h"
#include "Engine.h"
#include "Stretch.h"
#include <array>
#include <cmath>
#include <functional>

namespace tk
{
// Offline effects for the sample editor: Delay, Reverb, Filters, Compressor, Distortion, Bitcrusher, Chorus and Stretch (as PaulXStretch does it).
// An effect renders the chosen range (or the whole sample) into a new buffer, which may be longer (delay / reverb tails).
namespace samplefx
{
struct Param { const char* name; double lo, hi, def, step; const char* unit; double mid; };
struct FxDef { const char* name; std::vector<Param> p; };
constexpr int kParams = 8;       // the most settings an effect has
constexpr int kStretch = 9;      // the place of Stretch in the list

inline const std::vector<FxDef>& defs()
{
    static const std::vector<FxDef> d {
        { "Delay",            { { "Time", 20, 1500, 320, 1, " ms", 300 }, { "Feedback", 0, 0.95, 0.4, 0.01, "", 0 }, { "Mix", 0, 1, 0.4, 0.01, "", 0 } } },
        { "Reverb",           { { "Room size", 0, 1, 0.6, 0.01, "", 0 }, { "Damping", 0, 1, 0.5, 0.01, "", 0 }, { "Mix", 0, 1, 0.35, 0.01, "", 0 } } },
        { "Low-pass filter",  { { "Cutoff", 40, 18000, 2500, 1, " Hz", 1000 }, { "Resonance", 0.4, 12, 0.8, 0.01, "", 2 }, { "Steepness", 1, 4, 2, 1, "x12 dB", 0 } } },
        { "High-pass filter", { { "Cutoff", 40, 18000, 300, 1, " Hz", 1000 }, { "Resonance", 0.4, 12, 0.8, 0.01, "", 2 }, { "Steepness", 1, 4, 2, 1, "x12 dB", 0 } } },
        { "Band-pass filter", { { "Centre", 40, 18000, 1200, 1, " Hz", 1000 }, { "Width (Q)", 0.4, 12, 2, 0.01, "", 2 }, { "Steepness", 1, 4, 1, 1, "x12 dB", 0 } } },
        { "Compressor",       { { "Threshold", -60, 0, -18, 0.1, " dB", 0 }, { "Ratio", 1, 20, 4, 0.1, ":1", 4 }, { "Attack", 0.1, 100, 8, 0.1, " ms", 10 },
                                { "Release", 10, 1000, 150, 1, " ms", 150 }, { "Make-up gain", 0, 24, 6, 0.1, " dB", 0 } } },
        { "Distortion",       { { "Drive", 0, 40, 12, 0.1, " dB", 0 }, { "Tone", 500, 20000, 9000, 1, " Hz", 4000 }, { "Mix", 0, 1, 1, 0.01, "", 0 } } },
        { "Bitcrusher",       { { "Bits", 2, 16, 8, 1, "", 0 }, { "Downsample", 1, 40, 4, 1, "x", 0 }, { "Mix", 0, 1, 1, 0.01, "", 0 } } },
        { "Chorus",           { { "Rate", 0.1, 5, 0.8, 0.01, " Hz", 0 }, { "Depth", 0.5, 12, 5, 0.1, " ms", 0 }, { "Mix", 0, 1, 0.5, 0.01, "", 0 } } },
        { "Stretch",          { { "Stretch", 1, 100, 8, 0.1, " x", 8 }, { "Window", 50, 1000, 250, 1, " ms", 250 }, { "Pitch", -24, 24, 0, 0.1, " st", 0 }, { "Spread", 0, 1, 0, 0.01, "", 0 },
                                { "Octave", 0, 1, 0, 0.01, "", 0 }, { "Low cut", 20, 2000, 20, 1, " Hz", 200 }, { "High cut", 500, 20000, 20000, 1, " Hz", 4000 }, { "Width", 0, 1, 1, 0.01, "", 0 } } },
    };
    return d;
}

// RBJ biquad, one per channel and pass
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set (int kind, double f, double q, double sr)
    {
        f = juce::jlimit (10.0, sr * 0.45, f);
        const double w = 2.0 * juce::MathConstants<double>::pi * f / sr, c = std::cos (w), al = std::sin (w) / (2.0 * juce::jmax (0.05, q));
        double a0 = 1.0 + al;
        if (kind == 0)      { b0 = (1 - c) / 2; b1 = 1 - c; b2 = b0; }
        else if (kind == 1) { b0 = (1 + c) / 2; b1 = -(1 + c); b2 = b0; }
        else                { b0 = al; b1 = 0; b2 = -al; }
        a1 = -2.0 * c / a0; a2 = (1.0 - al) / a0; b0 /= a0; b1 /= a0; b2 /= a0;
    }
    float run (float x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return (float) y; }
};

// Renders src (the range to process) with effect fx; the result may be longer than src.
inline juce::AudioBuffer<float> render (int fx, const std::array<float, kParams>& v, const juce::AudioBuffer<float>& src, double sr)
{
    const int nc = src.getNumChannels(), n = src.getNumSamples();
    auto make = [&] (int len) { juce::AudioBuffer<float> b (nc, len); b.clear(); return b; };
    juce::AudioBuffer<float> out;

    switch (fx)
    {
        case 0: // delay
        {
            const int d = juce::jmax (1, (int) (v[0] * 0.001 * sr));
            const float fb = juce::jlimit (0.0f, 0.95f, v[1]), mix = v[2];
            const int taps = fb < 0.02f ? 1 : juce::jmin (40, (int) std::ceil (std::log (0.001) / std::log ((double) fb)));
            const int tail = juce::jmin ((int) (6 * sr), d * taps), len = n + tail;
            out = make (len);
            std::vector<float> w ((size_t) len);
            for (int c = 0; c < nc; ++c)
            {
                const auto* x = src.getReadPointer (c); auto* o = out.getWritePointer (c);
                std::fill (w.begin(), w.end(), 0.0f);
                for (int i = 0; i < len; ++i)
                {
                    float wet = 0.0f;
                    if (i >= d) wet = (i - d < n ? x[i - d] : 0.0f) + fb * w[(size_t) (i - d)];
                    w[(size_t) i] = wet;
                    o[i] = (i < n ? x[i] : 0.0f) + mix * wet;
                }
            }
            break;
        }
        case 1: // reverb
        {
            const int len = n + (int) (sr * (0.4 + v[0] * 3.0));
            out = make (len);
            for (int c = 0; c < nc; ++c) out.copyFrom (c, 0, src, c, 0, n);
            juce::Reverb rv; rv.setSampleRate (sr);
            juce::Reverb::Parameters p; p.roomSize = v[0]; p.damping = v[1]; p.wetLevel = v[2] * 0.5f; p.dryLevel = 1.0f - v[2] * 0.5f; p.width = 1.0f; p.freezeMode = 0.0f;
            rv.setParameters (p);
            if (nc >= 2) rv.processStereo (out.getWritePointer (0), out.getWritePointer (1), len);
            else rv.processMono (out.getWritePointer (0), len);
            break;
        }
        case 2: case 3: case 4: // filters
        {
            out = make (n);
            const int passes = juce::jlimit (1, 4, (int) std::lround (v[2]));
            for (int c = 0; c < nc; ++c)
            {
                std::vector<Biquad> bq ((size_t) passes);
                for (auto& b : bq) b.set (fx - 2, v[0], v[1], sr);
                const auto* x = src.getReadPointer (c); auto* o = out.getWritePointer (c);
                for (int i = 0; i < n; ++i) { float s = x[i]; for (auto& b : bq) s = b.run (s); o[i] = s; }
            }
            break;
        }
        case 5: // compressor (stereo-linked peak detector)
        {
            out = make (n);
            const double thr = v[0], ratio = juce::jmax (1.0f, v[1]);
            const double at = std::exp (-1.0 / (juce::jmax (0.05f, v[2]) * 0.001 * sr)), rl = std::exp (-1.0 / (juce::jmax (1.0f, v[3]) * 0.001 * sr));
            const double makeup = v[4];
            double env = 0.0;
            for (int i = 0; i < n; ++i)
            {
                float lvl = 0.0f;
                for (int c = 0; c < nc; ++c) lvl = juce::jmax (lvl, std::abs (src.getSample (c, i)));
                env = lvl > env ? at * env + (1.0 - at) * lvl : rl * env + (1.0 - rl) * lvl;
                const double db = 20.0 * std::log10 (juce::jmax (env, 1.0e-6));
                const double over = db - thr, gr = over > 0.0 ? over * (1.0 - 1.0 / ratio) : 0.0;
                const float g = (float) std::pow (10.0, (makeup - gr) / 20.0);
                for (int c = 0; c < nc; ++c) out.setSample (c, i, src.getSample (c, i) * g);
            }
            break;
        }
        case 6: // distortion
        {
            out = make (n);
            const double g = std::pow (10.0, v[0] / 20.0), norm = 1.0 / std::tanh (juce::jmax (1.0, g));
            const double a = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * v[1] / sr);
            const float mix = v[2];
            for (int c = 0; c < nc; ++c)
            {
                double lp = 0.0;
                for (int i = 0; i < n; ++i)
                {
                    const float x = src.getSample (c, i);
                    const double y = std::tanh (g * x) * norm;
                    lp += a * (y - lp);
                    out.setSample (c, i, x * (1.0f - mix) + (float) lp * mix);
                }
            }
            break;
        }
        case 7: // bitcrusher
        {
            out = make (n);
            const float levels = (float) std::pow (2.0, juce::jlimit (2, 16, (int) std::lround (v[0])) - 1);
            const int k = juce::jmax (1, (int) std::lround (v[1]));
            const float mix = v[2];
            for (int c = 0; c < nc; ++c)
            {
                float held = 0.0f;
                for (int i = 0; i < n; ++i)
                {
                    const float x = src.getSample (c, i);
                    if (i % k == 0) held = std::round (x * levels) / levels;
                    out.setSample (c, i, x * (1.0f - mix) + held * mix);
                }
            }
            break;
        }
        case 8: // chorus
        {
            out = make (n);
            const double base = 0.015 * sr, depth = v[1] * 0.001 * sr, rate = v[0];
            const float mix = v[2];
            for (int c = 0; c < nc; ++c)
            {
                const auto* x = src.getReadPointer (c);
                for (int i = 0; i < n; ++i)
                {
                    const double ph = 2.0 * juce::MathConstants<double>::pi * (rate * i / sr + 0.25 * c);
                    const double pos = i - (base + depth * std::sin (ph));
                    float y = 0.0f;
                    if (pos >= 0.0) { const int i0 = (int) pos; const float f = (float) (pos - i0); y = x[i0] * (1.0f - f) + x[juce::jmin (n - 1, i0 + 1)] * f; }
                    out.setSample (c, i, x[i] * (1.0f - mix) + y * mix);
                }
            }
            break;
        }
        default: // stretch: at most ten minutes, as loud (peak) as what went in
        {
            stretch::Params p;
            p.stretch = v[0]; p.windowMs = v[1]; p.pitch = v[2]; p.spread = v[3]; p.octave = v[4]; p.lowCut = v[5]; p.highCut = v[6]; p.width = v[7];
            const auto done = stretch::render (src, sr, p, (int) (sr * 600.0));
            out = make (done.getNumSamples());
            for (int c = 0; c < nc; ++c) out.copyFrom (c, 0, done, juce::jmin (c, 1), 0, done.getNumSamples());
            const float was = src.getMagnitude (0, n), is = out.getMagnitude (0, out.getNumSamples());
            if (was > 1.0e-4f && is > 1.0e-4f) out.applyGain (was / is);
            break;
        }
    }
    // never clip: bring the result under full scale if an effect made it louder than that
    const float peak = out.getMagnitude (0, out.getNumSamples());
    if (peak > 0.999f) out.applyGain (0.999f / peak);
    return out;
}
} // namespace samplefx

// The effect window of the sample editor: pick an effect, set it, Preview (plays the result without changing the sample),
// then Apply: the sample is replaced and written as a WAV in the project's sample folder.
class SampleFxPanel : public juce::Component, private juce::Timer
{
public:
    std::function<void()> onApplied, onClose, onBeforeApply;
    std::function<juce::String (Instrument, juce::String)> onNewInstrument;   // (Stretch) add this as an instrument with that name: says what happened

    void select (int fx) { fxBox.setSelectedId (fx + 1, juce::sendNotificationSync); }
    void testNew() { newInstrument(); }
    void testApply() { apply(); }
    juce::Slider& testSlider (int i) { return sliders[(size_t) i]; }

    SampleFxPanel (Song& s, Engine& e, int inst, int a, int b, std::function<juce::File()> folderFn, juce::String where)
        : song (s), engine (e), instrument (inst), selA (a), selB (b), folder (std::move (folderFn)), whereText (where)
    {
        const auto th = Config::get().theme();
        for (auto& d : samplefx::defs()) fxBox.addItem (d.name, fxBox.getNumItems() + 1);
        fxBox.setSelectedId (1, juce::dontSendNotification);
        fxBox.onChange = [this] { stopPreview(); setupSliders(); };
        addAndMakeVisible (fxBox);
        for (int i = 0; i < samplefx::kParams; ++i)
        {
            auto& sl = sliders[(size_t) i];
            sl.setSliderStyle (juce::Slider::LinearHorizontal);
            sl.setTextBoxStyle (juce::Slider::TextBoxRight, false, 86, 20);
            sl.setWantsKeyboardFocus (false);
            sl.onValueChange = [this] { paramsChanged = true; };
            addAndMakeVisible (sl);
            labels[(size_t) i].setColour (juce::Label::textColourId, th.text);
            addAndMakeVisible (labels[(size_t) i]);
        }
        info.setColour (juce::Label::textColourId, th.textDim);
        info.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (info);
        previewBtn.setButtonText ("Preview");
        previewBtn.setTooltip ("Play the sample with the effect, without changing it. Press again to stop.");
        previewBtn.onClick = [this] { if (previewing) stopPreview(); else startPreview(); };
        applyBtn.setButtonText ("Apply and save");
        applyBtn.setTooltip ("Replace the sample with the processed one and save it as a WAV file in the project's sample folder");
        applyBtn.onClick = [this] { apply(); };
        closeBtn.setButtonText ("Close");
        closeBtn.onClick = [this] { stopPreview(); if (onClose) onClose(); };
        newBtn.setButtonText ("To new instrument");
        newBtn.setTooltip ("Stretch the range into a new sample instrument; this sample stays as it is");
        newBtn.onClick = [this] { newInstrument(); };
        for (auto* b : { &previewBtn, &applyBtn, &closeBtn }) { b->setWantsKeyboardFocus (false); addAndMakeVisible (b); }
        newBtn.setWantsKeyboardFocus (false);
        addChildComponent (newBtn);
        fxBox.setWantsKeyboardFocus (false);
        setupSliders();
        startTimerHz (20);
    }
    ~SampleFxPanel() override { stopTimer(); stopPreview(); }

    void paint (juce::Graphics& g) override { g.fillAll (Config::get().theme().card); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14, 12);
        fxBox.setBounds (r.removeFromTop (26));
        r.removeFromTop (8);
        for (int i = 0; i < shownRows(); ++i)
        {
            auto line = r.removeFromTop (30);
            labels[(size_t) i].setBounds (line.removeFromLeft (96));
            sliders[(size_t) i].setBounds (line);
        }
        r.removeFromTop (6);
        auto bottom = r.removeFromBottom (30);
        closeBtn.setBounds (bottom.removeFromRight (80));
        bottom.removeFromRight (8);
        applyBtn.setBounds (bottom.removeFromRight (130));
        bottom.removeFromRight (8);
        previewBtn.setBounds (bottom.removeFromRight (90));
        bottom.removeFromRight (8);
        newBtn.setBounds (bottom.removeFromRight (140));
        info.setBounds (r);
    }

private:
    int fxIndex() const { return juce::jmax (0, fxBox.getSelectedId() - 1); }
    bool isStretch() const { return fxIndex() == samplefx::kStretch; }
    int shownRows() const { return (int) samplefx::defs()[(size_t) fxIndex()].p.size(); }

    void setupSliders()
    {
        const auto& d = samplefx::defs()[(size_t) fxIndex()];
        for (int i = 0; i < samplefx::kParams; ++i)
        {
            const bool on = i < (int) d.p.size();
            sliders[(size_t) i].setVisible (on); labels[(size_t) i].setVisible (on);
            if (! on) continue;
            const auto& p = d.p[(size_t) i];
            auto& sl = sliders[(size_t) i];
            sl.setRange (p.lo, p.hi, p.step);
            sl.setSkewFactor (1.0);
            if (p.mid > p.lo && p.mid < p.hi) sl.setSkewFactorFromMidPoint (p.mid);
            sl.setTextValueSuffix (p.unit);
            sl.setNumDecimalPlacesToDisplay (p.step >= 1 ? 0 : p.step >= 0.1 ? 1 : 2);
            sl.setValue (p.def, juce::dontSendNotification);
            labels[(size_t) i].setText (p.name, juce::dontSendNotification);
        }
        newBtn.setVisible (isStretch());
        info.setText (whereText + (isStretch() ? "\nStretch makes a long, smooth cloud of the sound, as loud as the original and at most 10 minutes long." : ""), juce::dontSendNotification);
        setSize (520, 330 + juce::jmax (0, (int) d.p.size() - 5) * 30);
        resized();
        paramsChanged = true;
    }

    std::array<float, samplefx::kParams> values() const
    {
        std::array<float, samplefx::kParams> v {};
        for (int i = 0; i < samplefx::kParams; ++i) v[(size_t) i] = (float) sliders[(size_t) i].getValue();
        return v;
    }

    // The whole sample with the range replaced by its processed version; the loop / slice positions behind the range are shifted along.
    bool build (juce::AudioBuffer<float>& result, int& delta, int& a, int& e, bool rangeOnly = false) const
    {
        const juce::ScopedLock sl (song.lock);
        if (instrument >= (int) song.instruments.size()) return false;
        const auto& in = song.instruments[(size_t) instrument];
        if (in.type != Instrument::Sampler || in.sample.getNumSamples() == 0) return false;
        const int len = in.sample.getNumSamples(), nc = in.sample.getNumChannels();
        a = selB > selA ? juce::jlimit (0, len - 1, selA) : 0;
        e = selB > selA ? juce::jlimit (a + 1, len, selB) : len;
        juce::AudioBuffer<float> region (nc, e - a);
        for (int c = 0; c < nc; ++c) region.copyFrom (c, 0, in.sample, c, a, e - a);
        auto done = samplefx::render (fxIndex(), values(), region, in.sampleRate > 0 ? in.sampleRate : 44100.0);
        const int nl = done.getNumSamples();
        delta = nl - (e - a);
        if (rangeOnly) { result = std::move (done); return result.getNumSamples() > 0; }
        result.setSize (nc, len + delta);
        result.clear();
        for (int c = 0; c < nc; ++c)
        {
            result.copyFrom (c, 0, in.sample, c, 0, a);
            result.copyFrom (c, a, done, c, 0, nl);
            result.copyFrom (c, a + nl, in.sample, c, e, len - e);
        }
        return true;
    }

    void startPreview()
    {
        stopPreview();
        juce::AudioBuffer<float> res; int delta, a, e;
        if (isStretch()) juce::MouseCursor::showWaitCursor();
        const bool ok = build (res, delta, a, e, isStretch());   // (of a stretch only the stretched part is heard)
        if (isStretch()) juce::MouseCursor::hideWaitCursor();
        if (! ok) return;
        int note; double secs;
        {
            const juce::ScopedLock sl (song.lock);
            auto& in = song.instruments[(size_t) instrument];
            backup = in.sample; backLoopA = in.loopStart; backLoopB = in.loopEnd;
            note = in.rootNote;
            secs = res.getNumSamples() / juce::jmax (1.0, in.sampleRate) + in.release + 0.15;
            in.sample = std::move (res);
            in.loopStart = in.loopEnd = 0;
            backSlices = std::move (in.slices); in.slices.clear(); backSync = in.bpmSync; in.bpmSync = false;
        }
        previewing = true; previewNoteNum = note; previewTrack = juce::jmax (0, song.numTracks - 1);
        previewEnd = juce::Time::getMillisecondCounterHiRes() + secs * 1000.0;
        paramsChanged = false;
        engine.previewNote (previewTrack, instrument, note);
        previewBtn.setButtonText ("Stop");
    }

    void stopPreview()
    {
        if (! previewing) return;
        previewing = false;
        engine.previewOff (previewTrack, previewNoteNum);
        {
            const juce::ScopedLock sl (song.lock);
            if (instrument < (int) song.instruments.size())
            {
                auto& in = song.instruments[(size_t) instrument];
                in.sample = std::move (backup);
                in.loopStart = backLoopA; in.loopEnd = backLoopB;
                in.slices = std::move (backSlices); in.bpmSync = backSync;
            }
        }
        backup = {};
        previewBtn.setButtonText ("Preview");
    }

    void timerCallback() override
    {
        if (! isShowing()) { stopPreview(); return; }  // the window was closed
        if (previewing && juce::Time::getMillisecondCounterHiRes() > previewEnd) stopPreview();
    }

    juce::File targetFile (const Instrument& in) const
    {
        auto dir = folder ? folder() : juce::File();
        if (dir == juce::File()) return {};   // (no folder: the sound of an audio clip, which lives in the song itself)
        dir.createDirectory();
        auto clean = [] (juce::String s) { return juce::File::createLegalFileName (s.trim()); };
        const auto base = juce::String::formatted ("%02d ", instrument) + clean (in.name.isEmpty() ? juce::String ("sample") : in.name) + " - " + clean (samplefx::defs()[(size_t) fxIndex()].name);
        auto f = dir.getChildFile (base + ".wav");
        // never overwrite an existing file: the original (or an earlier result) stays untouched
        for (int n = 2; f.exists() && n < 1000; ++n)
            f = dir.getChildFile (base + " " + juce::String (n) + ".wav");
        return f;
    }

    // Stretch: the range, stretched, as an instrument of its own
    void newInstrument()
    {
        stopPreview();
        if (! isStretch() || onNewInstrument == nullptr) return;
        juce::AudioBuffer<float> res; int delta, a, e;
        juce::MouseCursor::showWaitCursor();
        const bool ok = build (res, delta, a, e, true);
        juce::MouseCursor::hideWaitCursor();
        if (! ok) return;
        Instrument piece;
        juce::String name;
        {
            const juce::ScopedLock sl (song.lock);
            if (instrument >= (int) song.instruments.size()) return;
            const auto& in = song.instruments[(size_t) instrument];
            piece.type = Instrument::Sampler;
            piece.sampleRate = in.sampleRate > 0 ? in.sampleRate : 44100.0;
            piece.rootNote = in.rootNote; piece.gain = in.gain;
            piece.attack = in.attack; piece.decay = in.decay; piece.sustain = in.sustain; piece.release = in.release;
            const float x = values()[0];
            name = "Stretch " + juce::String (x, x < 10.0f ? 1 : 0) + "x " + (in.name.isEmpty() ? juce::String ("sample") : in.name);
        }
        piece.sample = std::move (res);
        piece.sampleEdited = true;
        info.setText (onNewInstrument (std::move (piece), name), juce::dontSendNotification);
    }

    void apply()
    {
        stopPreview();
        juce::AudioBuffer<float> res; int delta, a, e;
        if (isStretch()) juce::MouseCursor::showWaitCursor();
        const bool ok = build (res, delta, a, e);
        if (isStretch()) juce::MouseCursor::hideWaitCursor();
        if (! ok) return;
        if (onBeforeApply) onBeforeApply();   // the sample editor stores the old state for Undo
        juce::File file; double rate;
        {
            const juce::ScopedLock sl (song.lock);
            file = targetFile (song.instruments[(size_t) instrument]);
            rate = song.instruments[(size_t) instrument].sampleRate;
        }
        bool saved = false;
        if (file != juce::File() && file.getParentDirectory().isDirectory())
        {
            if (file.exists()) saved = false;          // (cannot happen: targetFile picks a free name) never overwrite
            else if (auto fos = std::unique_ptr<juce::FileOutputStream> (file.createOutputStream()))
            {
                juce::WavAudioFormat wav;
                if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (fos.get(), rate > 0 ? rate : 44100.0, (unsigned) res.getNumChannels(), 24, {}, 0)))
                {
                    fos.release();   // the writer owns the stream now
                    saved = w->writeFromAudioSampleBuffer (res, 0, res.getNumSamples());
                }
            }
        }
        {
            const juce::ScopedLock sl (song.lock);
            auto& in = song.instruments[(size_t) instrument];
            if (isStretch())   // a loop or slices inside the stretched part mean nothing any more, nor does the tempo of the loop
            {
                if (in.loopEnd > a && in.loopStart < e) in.loopStart = in.loopEnd = 0;
                in.slices.erase (std::remove_if (in.slices.begin(), in.slices.end(), [a, e] (int x) { return x >= a && x < e; }), in.slices.end());
                in.sampleBpm = 0.0f; in.bpmSync = false;
            }
            auto shift = [&] (int& p) { if (p >= e) p = juce::jmax (0, p + delta); };
            if (delta != 0)
            {
                shift (in.loopStart); shift (in.loopEnd);
                for (auto& sp : in.slices) shift (sp);
                if (in.loopEnd > res.getNumSamples()) in.loopStart = in.loopEnd = 0;
            }
            in.sample = std::move (res);
            if (saved) in.source = file.getFullPathName();  // from now on the song loads this file, so the edit survives saving
            in.sampleEdited = ! saved;                      // (not saved as a file: keep the audio inside the song instead)
        }
        if (onApplied) onApplied();
        if (! saved && folder != nullptr)
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Sample effects",
                                                    "The effect was applied, but the WAV file could not be written to " + file.getParentDirectory().getFullPathName()
                                                    + ", so the change is only kept inside the song.");
        else if (saved)
            info.setText ("Saved " + file.getFileName() + " in " + file.getParentDirectory().getFullPathName(), juce::dontSendNotification);
        if (onClose) onClose();
    }

    Song& song;
    Engine& engine;
    int instrument, selA, selB;
    std::function<juce::File()> folder;
    juce::ComboBox fxBox;
    std::array<juce::Slider, samplefx::kParams> sliders;
    std::array<juce::Label, samplefx::kParams> labels;
    juce::Label info;
    juce::TextButton previewBtn, applyBtn, closeBtn, newBtn;
    juce::String whereText;
    std::vector<int> backSlices;
    bool backSync = false;
    bool previewing = false, paramsChanged = false;
    int previewNoteNum = 60, previewTrack = 0, backLoopA = 0, backLoopB = 0;
    double previewEnd = 0.0;
    juce::AudioBuffer<float> backup;
};
} // namespace tk
