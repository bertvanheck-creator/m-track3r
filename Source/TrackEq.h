#pragma once
#include "Song.h"
#include "Config.h"
#include "Look.h"
#include "FloatWin.h"
#include <complex>

namespace tk
{
// ---- Basic 3-band track EQ: low shelf, peaking mid, high shelf (RBJ cookbook biquads) ----------------------------------------------
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;

    static Biquad make (int kind, double f, double gainDb, double q, double sr) // kind: 0 low shelf, 1 peak, 2 high shelf
    {
        Biquad r;
        const double A = std::pow (10.0, gainDb / 40.0), w0 = 2.0 * juce::MathConstants<double>::pi * juce::jlimit (10.0, sr * 0.45, f) / sr;
        const double cs = std::cos (w0), sn = std::sin (w0);
        double b0, b1, b2, a0, a1, a2;
        if (kind == 1)
        {
            const double al = sn / (2.0 * juce::jmax (0.1, q));
            b0 = 1 + al * A; b1 = -2 * cs; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * cs; a2 = 1 - al / A;
        }
        else
        {
            const double al = sn / 2.0 * std::sqrt (2.0), t = 2.0 * std::sqrt (A) * al;
            if (kind == 0)
            {
                b0 = A * ((A + 1) - (A - 1) * cs + t); b1 = 2 * A * ((A - 1) - (A + 1) * cs); b2 = A * ((A + 1) - (A - 1) * cs - t);
                a0 = (A + 1) + (A - 1) * cs + t; a1 = -2 * ((A - 1) + (A + 1) * cs); a2 = (A + 1) + (A - 1) * cs - t;
            }
            else
            {
                b0 = A * ((A + 1) + (A - 1) * cs + t); b1 = -2 * A * ((A - 1) + (A + 1) * cs); b2 = A * ((A + 1) + (A - 1) * cs - t);
                a0 = (A + 1) - (A - 1) * cs + t; a1 = 2 * ((A - 1) - (A + 1) * cs); a2 = (A + 1) - (A - 1) * cs - t;
            }
        }
        r.b0 = b0 / a0; r.b1 = b1 / a0; r.b2 = b2 / a0; r.a1 = a1 / a0; r.a2 = a2 / a0;
        return r;
    }

    double magnitudeDb (double f, double sr) const
    {
        const double w = 2.0 * juce::MathConstants<double>::pi * f / sr;
        const std::complex<double> z1 = std::polar (1.0, -w), z2 = std::polar (1.0, -2.0 * w);
        const auto num = b0 + b1 * z1 + b2 * z2, den = 1.0 + a1 * z1 + a2 * z2;
        return 20.0 * std::log10 (juce::jmax (1.0e-9, std::abs (num) / juce::jmax (1.0e-9, std::abs (den))));
    }
};

// Audio-thread state of one track's EQ.
struct TrackEqState
{
    Biquad bq[3];
    double z[3][2][2] {};
    float key[7] { 1e9f, 0, 0, 0, 0, 0, 0 };
    bool live[3] {};

    void reset() { for (auto& a : z) for (auto& b : a) b[0] = b[1] = 0.0; key[0] = 1e9f; }
    bool silent() const { for (auto& a : z) for (auto& b : a) if (b[0] != 0.0 || b[1] != 0.0) return false; return true; }   // no filter memory: silence in gives silence out

    void process (const Track& tr, double sr, float* l, float* r, int n)
    {
        const float k[7] = { tr.eqGain[0], tr.eqGain[1], tr.eqGain[2], tr.eqFreq[0], tr.eqFreq[1], tr.eqFreq[2], tr.eqQ };
        bool changed = false;
        for (int i = 0; i < 7; ++i) changed |= k[i] != key[i];
        if (changed)
        {
            for (int b = 0; b < 3; ++b)
            {
                const bool on = std::abs (tr.eqGain[b]) > 0.05f;
                if (on) bq[b] = Biquad::make (b, tr.eqFreq[b], tr.eqGain[b], tr.eqQ, sr);
                else for (auto& c : z[b]) c[0] = c[1] = 0.0;
                live[b] = on;
            }
            for (int i = 0; i < 7; ++i) key[i] = k[i];
        }
        float* ch[2] = { l, r };
        for (int b = 0; b < 3; ++b)
        {
            if (! live[b]) continue;
            const auto& q = bq[b];
            for (int c = 0; c < 2; ++c)
            {
                double z1 = z[b][c][0], z2 = z[b][c][1];
                float* d = ch[c];
                for (int i = 0; i < n; ++i)
                {
                    const double x = d[i], y = q.b0 * x + z1;
                    z1 = q.b1 * x - q.a1 * y + z2;
                    z2 = q.b2 * x - q.a2 * y;
                    d[i] = (float) y;
                }
                if (std::abs (z1) < 1.0e-60 && std::abs (z2) < 1.0e-60) z1 = z2 = 0.0;   // rung out: lets the engine skip a silent lane
                z[b][c][0] = z1; z[b][c][1] = z2;
            }
        }
    }
};

// ---- The floating editor: response curve with three draggable nodes ----------------------------------------------------------------
class TrackEqPanel : public juce::Component
{
public:
    TrackEqPanel (Song& s, int leaderTrack) : song (s), leader (leaderTrack)
    {
        onBtn.setClickingTogglesState (true);
        onBtn.onClick = [this] { edit ([&] (Track& t) { t.eqOn = onBtn.getToggleState(); }); };
        resetBtn.onClick = [this] { edit ([&] (Track& t) { const Track d; for (int i = 0; i < 3; ++i) { t.eqGain[i] = d.eqGain[i]; t.eqFreq[i] = d.eqFreq[i]; } t.eqQ = d.eqQ; }); };
        posBox.addItem ("After the effects", 1);
        for (int i = 0; i < kNumFxSlots; ++i) posBox.addItem ("Before effect " + juce::String (i + 1), i + 2);
        posBox.setTooltip ("Where the EQ sits among the effects of the track. It matters before a compressor or distortion.");
        posBox.onChange = [this] { const int p = posBox.getSelectedId() - 2; if (posBox.getSelectedId() > 0) edit ([&] (Track& t) { t.eqPos = p; }); };
        for (auto* b : std::initializer_list<juce::Component*> { &onBtn, &resetBtn, &posBox }) { b->setWantsKeyboardFocus (false); addAndMakeVisible (b); }
        refresh();
    }

    int getLeader() const { return leader; }
    void refresh()
    {
        onBtn.setToggleState (song.tracks[leader].eqOn, juce::dontSendNotification);
        posBox.setSelectedId (juce::jlimit (-1, kNumFxSlots - 1, song.tracks[leader].eqPos) + 2, juce::dontSendNotification);
        repaint();
    }
    std::function<void()> onChanged;

    void resized() override
    {
        auto top = getLocalBounds().removeFromTop (topH).reduced (12, 6);
        onBtn.setBounds (top.removeFromLeft (84));
        top.removeFromLeft (8);
        resetBtn.setBounds (top.removeFromLeft (70));
        posBox.setBounds (top.removeFromRight (150));
    }

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        g.fillAll (th.card);
        const auto& tr = song.tracks[leader];
        const auto gr = graph();
        g.setColour (th.field); tk::sqFill (g, gr, 8.0f);
        g.setColour (th.border); tk::sqDraw (g, gr.reduced (0.5f), 8.0f, 1.0f);
        g.saveState();
        g.reduceClipRegion (gr.toNearestInt());
        g.setFont (uiFont (10.0f));
        for (int db = -18; db <= 18; db += 6)
        {
            const float y = yOf ((float) db);
            g.setColour (db == 0 ? th.textDim.withAlpha (0.55f) : th.grid);
            g.drawHorizontalLine ((int) y, gr.getX(), gr.getRight());
            g.setColour (th.textDim);
            g.drawText (juce::String (db > 0 ? "+" : "") + juce::String (db), (int) gr.getX() + 4, (int) y - 12, 30, 12, juce::Justification::centredLeft);
        }
        for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
        {
            const float x = xOf ((float) f);
            g.setColour (th.grid); g.drawVerticalLine ((int) x, gr.getY(), gr.getBottom());
            g.setColour (th.textDim);
            g.drawText (f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f), (int) x - 16, (int) gr.getBottom() - 14, 32, 12, juce::Justification::centred);
        }
        // combined response
        const double sr = 44100.0;
        Biquad bq[3];
        for (int b = 0; b < 3; ++b) bq[b] = Biquad::make (b, tr.eqFreq[b], tr.eqGain[b], tr.eqQ, sr);
        juce::Path curve;
        const int w = (int) gr.getWidth();
        for (int px = 0; px <= w; px += 2)
        {
            const double f = fOf (gr.getX() + (float) px);
            double db = 0.0;
            for (int b = 0; b < 3; ++b) db += bq[b].magnitudeDb (f, sr);
            const float y = yOf ((float) juce::jlimit (-24.0, 24.0, db));
            if (px == 0) curve.startNewSubPath (gr.getX(), y); else curve.lineTo (gr.getX() + (float) px, y);
        }
        const float y0 = yOf (0.0f);
        juce::Path fill (curve);
        fill.lineTo (gr.getRight(), y0); fill.lineTo (gr.getX(), y0); fill.closeSubPath();
        const auto lineCol = tr.eqOn ? th.accent2 : th.textDim;
        g.setColour (lineCol.withAlpha (tr.eqOn ? 0.18f : 0.08f)); g.fillPath (fill);
        g.setColour (lineCol); g.strokePath (curve, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.restoreState();
        // nodes
        static const char* names[3] = { "LOW", "MID", "HIGH" };
        const juce::Colour cols[3] = { th.cInst, th.accent, th.cFx };
        for (int b = 0; b < 3; ++b)
        {
            const auto p = nodePos (tr, b);
            const bool act = b == drag || (drag < 0 && b == hover);
            g.setColour (cols[b].withAlpha (act ? 0.35f : 0.18f)); g.fillEllipse (p.x - 13, p.y - 13, 26, 26);
            g.setColour (cols[b]); g.fillEllipse (p.x - 6.5f, p.y - 6.5f, 13, 13);
            g.setColour (th.card); g.fillEllipse (p.x - 2.5f, p.y - 2.5f, 5, 5);
            g.setFont (uiFont (11.0f, true));
            g.setColour (act ? th.text : th.textDim);
            juce::String txt = juce::String (names[b]) + "  " + hz (tr.eqFreq[b]) + "  " + (tr.eqGain[b] >= 0 ? "+" : "") + juce::String (tr.eqGain[b], 1) + " dB";
            if (b == 1) txt << "  Q " << juce::String (tr.eqQ, 2);
            g.drawText (txt, juce::Rectangle<float> (p.x - 90, p.y > gr.getY() + 34 ? p.y - 30 : p.y + 14, 180, 14), juce::Justification::centred);
        }
        g.setFont (uiFont (11.0f));
        g.setColour (th.textDim);
        g.drawText ("Drag a dot: left/right = frequency, up/down = gain.   Wheel on the MID dot = width (Q).   Double-click a dot = flat.",
                    getLocalBounds().removeFromBottom (22).toFloat(), juce::Justification::centred);
    }

    void mouseMove (const juce::MouseEvent& e) override { const int h = hit (e.position); if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        drag = hit (e.position);
        if (drag >= 0 && ! song.tracks[leader].eqOn) { edit ([&] (Track& t) { t.eqOn = true; }); onBtn.setToggleState (true, juce::dontSendNotification); }
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override { drag = -1; repaint(); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (drag < 0) return;
        const auto gr = graph();
        const int b = drag;
        const float fine = e.mods.isShiftDown() ? 0.2f : 1.0f;
        static const float lo[3] = { 30.0f, 100.0f, 2000.0f }, hi[3] = { 400.0f, 8000.0f, 18000.0f };
        edit ([&] (Track& t)
        {
            const auto cur = nodePos (t, b);
            const float x = fine < 1.0f ? cur.x + (e.position.x - cur.x) * fine : e.position.x, y = fine < 1.0f ? cur.y + (e.position.y - cur.y) * fine : e.position.y;
            t.eqFreq[b] = juce::jlimit (lo[b], hi[b], (float) fOf (juce::jlimit (gr.getX(), gr.getRight(), x)));
            t.eqGain[b] = juce::jlimit (-18.0f, 18.0f, std::round (dbOf (juce::jlimit (gr.getY(), gr.getBottom(), y)) * 10.0f) / 10.0f);
            t.eqOn = true;
        });
        onBtn.setToggleState (true, juce::dontSendNotification);
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const int b = hit (e.position);
        if (b >= 0) edit ([&] (Track& t) { t.eqGain[b] = 0.0f; });
    }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const int b = hit (e.position);
        if (b == 1 || (b < 0 && hover == 1)) edit ([&] (Track& t) { t.eqQ = juce::jlimit (0.2f, 8.0f, t.eqQ * std::pow (1.15f, w.deltaY * 4.0f)); });
    }

private:
    static constexpr int topH = 40;
    juce::Rectangle<float> graph() const { return getLocalBounds().toFloat().withTrimmedTop ((float) topH).withTrimmedBottom (26.0f).reduced (12.0f, 4.0f); }
    float xOf (float f) const { const auto g = graph(); return g.getX() + g.getWidth() * (std::log10 (f) - std::log10 (20.0f)) / (std::log10 (20000.0f) - std::log10 (20.0f)); }
    double fOf (float x) const { const auto g = graph(); return std::pow (10.0, std::log10 (20.0) + (double) ((x - g.getX()) / g.getWidth()) * (std::log10 (20000.0) - std::log10 (20.0))); }
    float yOf (float db) const { const auto g = graph(); return g.getCentreY() - db / 24.0f * (g.getHeight() * 0.5f); }
    float dbOf (float y) const { const auto g = graph(); return (g.getCentreY() - y) / (g.getHeight() * 0.5f) * 24.0f; }
    juce::Point<float> nodePos (const Track& t, int b) const { return { xOf (t.eqFreq[b]), yOf (juce::jlimit (-24.0f, 24.0f, t.eqGain[b])) }; }
    int hit (juce::Point<float> p) const
    {
        const auto& t = song.tracks[leader];
        int best = -1; float bd = 16.0f;
        for (int b = 0; b < 3; ++b) { const float d = nodePos (t, b).getDistanceFrom (p); if (d < bd) { bd = d; best = b; } }
        return best;
    }
    static juce::String hz (float f) { return f >= 1000.0f ? juce::String (f / 1000.0f, 2) + " kHz" : juce::String ((int) std::lround (f)) + " Hz"; }
    template <typename F> void edit (F&& f)
    {
        { const juce::ScopedLock sl (song.lock); f (song.tracks[leader]); }
        repaint();
        if (onChanged) onChanged();
    }

    Song& song;
    int leader, hover = -1, drag = -1;
    juce::ToggleButton onBtn { "EQ on" };
    juce::TextButton resetBtn { "Reset" };
    juce::ComboBox posBox;
};

class TrackEqWindow : public juce::DocumentWindow
{
public:
    TrackEqWindow (Song& s, int leader, std::function<void (TrackEqWindow*)> onClose, std::function<void()> onChanged)
        : juce::DocumentWindow ("EQ - " + (s.tracks[leader].name.isNotEmpty() ? s.tracks[leader].name : trackName (leader)),
                                Config::get().theme().card, juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton),
          closeFn (std::move (onClose))
    {
        setUsingNativeTitleBar (true);
        panel = new TrackEqPanel (s, leader);
        panel->onChanged = std::move (onChanged);
        setContentOwned (panel, false);
        setResizable (true, true);
        setResizeLimits (440, 280, 2000, 1200);
        floatwin::makeFullScreenAble (*this, true);   // maximise button + F11
        setAlwaysOnTop (true); // floats above the main window like a tool palette
        centreWithSize (620, 360);
        setVisible (true);
    }
    int getLeader() const { return panel->getLeader(); }
    TrackEqPanel* getPanel() { return panel; }
    void closeButtonPressed() override { if (closeFn) closeFn (this); }
private:
    TrackEqPanel* panel = nullptr;
    std::function<void (TrackEqWindow*)> closeFn;
};
} // namespace tk
