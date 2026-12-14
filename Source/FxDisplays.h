// The pictures of the effect panels (FxPanel.h, which includes this file at its end). Every curve comes from the formulas the effects use (FxMath.h) and every
// history from the effect itself (FxScope), so a picture shows what is heard.
#pragma once

namespace tk
{
namespace fxview
{
using namespace fxui;
using R = juce::Rectangle<float>;

inline float peakDb (float v) { return 20.0f * std::log10 (juce::jmax (v, 1.0e-6f)); }
inline float yDb (float db, R r, float bottom, float top) { return r.getBottom() - r.getHeight() * juce::jlimit (0.0f, 1.0f, (db - bottom) / (top - bottom)); }
inline float dbAtY (float y, R r, float bottom, float top) { return bottom + (top - bottom) * juce::jlimit (0.0f, 1.0f, (r.getBottom() - y) / r.getHeight()); }
inline float logX (float f, R r) { return r.getX() + r.getWidth() * std::log (juce::jlimit (20.0f, 20000.0f, f) / 20.0f) / std::log (1000.0f); }
inline float hzAtX (float x, R r) { return 20.0f * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, (x - r.getX()) / r.getWidth())); }

inline void label (juce::Graphics& g, const juce::String& s, float x, float y, juce::Colour c, float size = 11.0f, bool bold = false, float w = 220.0f, juce::Justification j = juce::Justification::centredLeft)
{
    text (g, s, { j == juce::Justification::centredRight ? x - w : j == juce::Justification::centred ? x - w * 0.5f : x, y, w, 15.0f }, c, size, bold, j);
}
// a label that stays readable on top of a picture of the sound
inline void chip (juce::Graphics& g, const juce::String& s, float x, float y, juce::Colour c, float size = 10.0f, bool bold = true)
{
    const float w = juce::GlyphArrangement::getStringWidth (uiFont (size, bold), s) + 10.0f;
    g.setColour (card().withAlpha (0.82f)); g.fillRoundedRectangle (x - 4.0f, y, w + 2.0f, 15.0f, 4.0f);
    text (g, s, { x, y, w + 4.0f, 15.0f }, c, size, bold, juce::Justification::centredLeft);
}
inline void vline (juce::Graphics& g, float x, float y0, float y1, juce::Colour c, float w = 1.0f) { g.setColour (c); g.fillRect (x - w * 0.5f, y0, w, y1 - y0); }
inline void hline (juce::Graphics& g, float y, float x0, float x1, juce::Colour c, float w = 1.0f) { g.setColour (c); g.fillRect (x0, y - w * 0.5f, x1 - x0, w); }
inline void dashed (juce::Graphics& g, juce::Point<float> a, juce::Point<float> b, juce::Colour c, float w = 1.0f)
{
    g.setColour (c); const float d[2] = { 5.0f, 4.0f }; g.drawDashedLine ({ a, b }, d, 2, w);
}
inline void handle (juce::Graphics& g, juce::Point<float> at, juce::Colour c, bool hot, float rad)
{
    const R k (at.x - rad, at.y - rad, rad * 2.0f, rad * 2.0f);
    if (hot) { g.setColour (ink().withAlpha (0.2f)); g.fillEllipse (k.expanded (rad * 0.7f)); }
    g.setColour (ink()); g.fillEllipse (k);
    g.setColour (c); g.fillEllipse (k.reduced (rad * 0.5f));
}
inline bool near (juce::Point<float> a, juce::Point<float> b) { return a.getDistanceFrom (b) < 13.0f; }
inline void curve (juce::Graphics& g, const FxPanel& p, const juce::Path& line, R r, float fillAlpha, float width = 2.2f)
{
    if (fillAlpha > 0.0f)
    {
        juce::Path fill (line); fill.lineTo (r.getRight(), r.getBottom()); fill.lineTo (r.getX(), r.getBottom()); fill.closeSubPath();
        g.setGradientFill (p.across (r.getX(), r.getRight(), fillAlpha)); g.fillPath (fill);
    }
    g.setGradientFill (p.across (r.getX(), r.getRight())); g.strokePath (line, juce::PathStrokeType (width, juce::PathStrokeType::curved));
}
inline void freqGrid (juce::Graphics& g, R r, bool words = true)
{
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const bool big = f == 100.0f || f == 1000.0f || f == 10000.0f;
        vline (g, logX (f, r), r.getY(), r.getBottom(), edge().withAlpha (big ? 0.9f : 0.4f));
        if (big && words) label (g, f >= 1000.0f ? juce::String (juce::roundToInt (f / 1000.0f)) + "k" : juce::String (juce::roundToInt (f)), logX (f, r) + 3.0f, r.getBottom() - 15.0f, muted().withAlpha (0.8f), 10.0f);
    }
}
inline void dbGrid (juce::Graphics& g, R r, float bottom, float top, float step, bool onSound = false, bool words = true)
{
    for (float db = std::ceil (bottom / step) * step; db <= top; db += step)
    {
        const float y = yDb (db, r, bottom, top);
        hline (g, y, r.getX(), r.getRight(), edge().withAlpha (std::abs (db) < 0.1f ? 1.0f : 0.4f));
        if (words && db > bottom + 0.1f && db < top - 0.1f) onSound ? chip (g, juce::String (juce::roundToInt (db)), r.getX() + 3.0f, y - 8.0f, muted(), 9.5f, false) : label (g, juce::String (juce::roundToInt (db)), r.getX() + 2.0f, y - 14.0f, muted().withAlpha (0.75f), 10.0f);
    }
}
// the recent loudness: what comes in above the middle, what goes out below it (newest at the right)
inline void history (juce::Graphics& g, const FxPanel& p, const FxData& d, R r, bool words = true)
{
    const float mid = r.getCentreY(), half = r.getHeight() * 0.5f - 1.0f;
    constexpr int n = FxScope::kHist - 1;
    const float bw = r.getWidth() / (float) n;
    for (int a = 0; a < juce::jmin (n, d.count()); ++a)
    {
        const float x = r.getRight() - bw * (float) (a + 1), t = 1.0f - (float) a / (float) n;
        const float hi = std::sqrt (juce::jlimit (0.0f, 1.0f, d.in (a))) * half, ho = std::sqrt (juce::jlimit (0.0f, 1.0f, d.out (a))) * half;
        g.setColour (cool().withAlpha (0.8f)); g.fillRect (x, mid - 0.5f - hi, juce::jmax (1.0f, bw - 0.6f), hi);
        g.setColour (p.warm (t)); g.fillRect (x, mid + 0.5f, juce::jmax (1.0f, bw - 0.6f), ho);
    }
    hline (g, mid, r.getX(), r.getRight(), edge().brighter (0.25f));
    if (! words) return;
    chip (g, "IN", r.getX() + 3.0f, r.getY() - 1.0f, cool().brighter (0.4f));
    chip (g, "OUT", r.getX() + 3.0f, r.getBottom() - 14.0f, p.warm (0.15f));
}
// the recent level in dB as filled columns (aux of a slice: shift `add`)
template <typename F>
inline juce::Path historyLine (const FxData& d, R r, float bottom, float top, F value, bool closed)
{
    juce::Path path;
    constexpr int n = FxScope::kHist - 1;
    const int have = juce::jmin (n, d.count());
    if (have < 2) return path;
    for (int a = have - 1; a >= 0; --a)
    {
        const float x = r.getRight() - r.getWidth() * (float) a / (float) n, y = yDb (value (a), r, bottom, top);
        if (a == have - 1) { if (closed) { path.startNewSubPath (x, r.getBottom()); path.lineTo (x, y); } else path.startNewSubPath (x, y); }
        else path.lineTo (x, y);
    }
    if (closed) { path.lineTo (r.getRight(), r.getBottom()); path.closeSubPath(); }
    return path;
}
// reduction in dB hanging from the top of r (full height = `range` dB)
inline void hanging (juce::Graphics& g, const FxData& d, R r, int which, float range, juce::Colour c)
{
    constexpr int n = FxScope::kHist - 1;
    const float bw = r.getWidth() / (float) n;
    g.setColour (c);
    for (int a = 0; a < juce::jmin (n, d.count()); ++a)
    {
        const float h = r.getHeight() * juce::jlimit (0.0f, 1.0f, d.aux (which, a) / range);
        if (h > 0.3f) g.fillRect (r.getRight() - bw * (float) (a + 1), r.getY(), juce::jmax (1.0f, bw), h);
    }
}
inline float newest (const FxData& d, int which, int slices = 4) { float v = 0.0f; for (int a = 0; a < slices; ++a) v = juce::jmax (v, d.aux (which, a)); return v; }
// a vertical meter of reduction: it grows downwards
inline void reductionMeter (juce::Graphics& g, const FxPanel& p, R r, float db, float range)
{
    g.setColour (edge().withAlpha (0.55f)); g.fillRoundedRectangle (r, 4.0f);
    const float h = r.getHeight() * juce::jlimit (0.0f, 1.0f, db / range);
    if (h > 0.5f) { g.setColour (p.warm (0.75f)); g.fillRoundedRectangle (r.withHeight (h), 4.0f); }
    if (p.compact()) return;
    label (g, "GR", r.getCentreX(), r.getBottom() - 29.0f, muted(), 9.5f, true, r.getWidth() + 8.0f, juce::Justification::centred);
    label (g, db < 0.05f ? juce::String ("0") : "-" + (db < 9.95f ? juce::String (db, 1) : juce::String (juce::roundToInt (db))), r.getCentreX(), r.getBottom() - 16.0f, ink(), 10.5f, true, r.getWidth() + 14.0f, juce::Justification::centred);
}

// the spectrum of the newest samples, per column of a logarithmic frequency axis; falls back slowly
struct Spectrum
{
    static constexpr int N = FxScope::kWave, kCols = 150;
    float col[kCols];
    Spectrum() { std::fill (col, col + kCols, -120.0f); }
    void update (const FxData& d, bool output, float sr)
    {
        if (! d.live) { std::fill (col, col + kCols, -120.0f); return; }
        std::vector<std::complex<float>> a ((size_t) N);
        const auto end = d.s->samples.load (std::memory_order_relaxed);
        const auto* w = output ? d.s->waveOut : d.s->waveIn;
        for (int i = 0; i < N; ++i)
            a[(size_t) i] = w[(end - (juce::uint32) N + (juce::uint32) i) % (juce::uint32) N].load (std::memory_order_relaxed) * (0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) N));
        for (int i = 1, j = 0; i < N; ++i)
        {
            int bit = N >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap (a[(size_t) i], a[(size_t) j]);
        }
        for (int len = 2; len <= N; len <<= 1)
        {
            const auto step = std::polar (1.0f, -6.2831853f / (float) len);
            for (int i = 0; i < N; i += len)
            {
                std::complex<float> tw (1.0f, 0.0f);
                for (int k = 0; k < len / 2; ++k, tw *= step)
                {
                    const auto u = a[(size_t) (i + k)], v = a[(size_t) (i + k + len / 2)] * tw;
                    a[(size_t) (i + k)] = u + v; a[(size_t) (i + k + len / 2)] = u - v;
                }
            }
        }
        for (int c = 0; c < kCols; ++c)
        {
            const float f0 = 20.0f * std::pow (1000.0f, (float) c / kCols), f1 = 20.0f * std::pow (1000.0f, (float) (c + 1) / kCols);
            const float b0 = f0 * N / sr, b1 = f1 * N / sr;
            float m = 0.0f;
            if (b1 - b0 < 1.0f) { const int i = juce::jlimit (0, N / 2 - 2, (int) b0); const float t = b0 - (float) i; m = std::abs (a[(size_t) i]) * (1.0f - t) + std::abs (a[(size_t) i + 1]) * t; }
            else for (int i = (int) b0; i <= juce::jmin (N / 2 - 1, (int) b1); ++i) m = juce::jmax (m, std::abs (a[(size_t) i]));
            col[c] = juce::jmax (peakDb (m * 4.0f / (float) N), col[c] - 2.5f);
        }
    }
    juce::Path path (R r, bool closed) const
    {
        juce::Path p;
        for (int c = 0; c < kCols; ++c)
        {
            const float x = r.getX() + r.getWidth() * (float) c / (float) (kCols - 1), y = yDb (col[c], r, -78.0f, 0.0f);
            if (c == 0) { if (closed) { p.startNewSubPath (x, r.getBottom()); p.lineTo (x, y); } else p.startNewSubPath (x, y); }
            else p.lineTo (x, y);
        }
        if (closed) { p.lineTo (r.getRight(), r.getBottom()); p.closeSubPath(); }
        return p;
    }
};

//==============================================================================
struct FilterView : FxDisplay
{
    using FxDisplay::FxDisplay;
    static constexpr float kBot = -36.0f, kTop = 24.0f;
    Spectrum in, out;
    float startQ = 0.7f, startY = 0.0f;
    float gainDb (float f) const { const float sr = panel.sampleRate();
        if (panel.p (0) < 0.5f && std::lround (panel.p (3)) == 1) return (float) fxmath::toDb (fxmath::ladderGain (panel.p (1), panel.p (2), f, sr));   // (the transistor ladder)
        return (float) fxmath::toDb (fxmath::filterGain (fxmath::filterCoefs (std::round (panel.p (0)), panel.p (1), panel.p (2), sr), f, sr)); }
    juce::Point<float> knob() const { const auto r = plot(); return { logX (panel.p (1), r), yDb (gainDb (panel.p (1)), r, kBot, kTop) }; }
    void paint (juce::Graphics& g, const FxData& d) override
    {
        const auto r = plot();
        freqGrid (g, r, ! brief()); dbGrid (g, r, kBot, kTop, brief() ? 24.0f : 12.0f, false, ! brief());
        in.update (d, false, panel.sampleRate()); out.update (d, true, panel.sampleRate());
        if (d.live)
        {
            g.setColour (cool().withAlpha (0.38f)); g.fillPath (in.path (r, true));
            g.setColour (panel.warm (0.9f).withAlpha (0.5f)); g.strokePath (out.path (r, false), juce::PathStrokeType (1.2f));
            if (! brief())
            {
                label (g, "sound in", r.getX() + 24.0f, r.getY() + 1.0f, cool().brighter (0.4f), 10.5f, true, 60.0f);
                label (g, "sound out", r.getX() + 86.0f, r.getY() + 1.0f, panel.warm (0.9f), 10.5f, true, 70.0f);
            }
        }
        juce::Path line;
        for (int i = 0; i <= 300; ++i)
        {
            const float x = r.getX() + r.getWidth() * (float) i / 300.0f, y = yDb (gainDb (hzAtX (x, r)), r, kBot, kTop);
            if (i == 0) line.startNewSubPath (x, y); else line.lineTo (x, y);
        }
        curve (g, panel, line, r, 0.2f);
        const auto k = knob();
        vline (g, k.x, k.y, r.getBottom(), ink().withAlpha (0.25f));
        handle (g, k, panel.warm (0.5f), near (panel.mousePos(), k), panel.grip());
    }
    std::vector<int> paramsAt (juce::Point<float>) override { return { 1, 2 }; }
    void begin (juce::Point<float> at) override { startQ = panel.p (2); startY = at.y; }
    void drag (juce::Point<float> at, bool) override
    {
        const auto r = plot();
        panel.change (1, hzAtX (at.x, r));
        if (std::round (panel.p (0)) < 1.5f) panel.change (2, std::pow (10.0f, dbAtY (at.y, r, kBot, kTop) / 20.0f));   // low- and high-pass: the curve at the cutoff is the resonance
        else panel.change (2, startQ * std::pow (2.0f, (startY - at.y) / 40.0f));
    }
    void wheel (juce::Point<float>, int step) override { panel.change (2, normToValue (panel.def (2), panel.norm (2) + 0.04f * (float) step)); }
    juce::String tip (juce::Point<float>) override { return "Drag: left / right sets the cutoff, up / down the resonance (wheel too). While sound plays its spectrum is drawn: in (blue) and out."; }
    juce::String summary() override { return valueText (panel.def (0), panel.p (0)) + dot() + hz (panel.p (1)) + dot() + "Q " + juce::String (panel.p (2), 2); }
};

//==============================================================================
struct DelayView : FxDisplay
{
    using FxDisplay::FxDisplay;
    float dragSpan = 0.0f, startFb = 0.4f, startY = 0.0f;
    R taps() const  { const auto r = plot(); return r.withHeight (brief() ? r.getHeight() * 0.66f : 128.0f); }
    R strip() const { return plot().withTrimmedTop (brief() ? taps().getHeight() + 3.0f : 136.0f); }
    float lead() const  { return brief() ? 8.0f : 24.0f; }
    float room() const  { return taps().getWidth() - lead() - (brief() ? 6.0f : 12.0f); }
    float span() const { return dragSpan > 0.0f ? dragSpan : juce::jmax (2.0f, std::ceil (panel.p (0) * 6.0f)); }
    float xAt (float beat) const { return taps().getX() + lead() + room() * beat / span(); }
    void paint (juce::Graphics& g, const FxData& d) override
    {
        const auto r = taps();
        const float mid = r.getCentreY() + (brief() ? 0.0f : 6.0f), half = r.getHeight() * 0.5f - (brief() ? 2.0f : 12.0f), s = span();
        const float every = s > 12.0f ? 4.0f : 1.0f;
        for (float b = 0.0f; b <= s + 0.001f; b += every)
        {
            vline (g, xAt (b), r.getY() + (brief() ? 0.0f : 14.0f), r.getBottom(), edge().withAlpha (std::abs (std::fmod (b, 4.0f)) < 0.01f ? 1.0f : 0.5f));
            if (! brief() && b > 0.0f && b < s - 0.2f) label (g, juce::String (juce::roundToInt (b)) + (b < every + 0.5f ? " beat" : ""), xAt (b) + 3.0f, r.getBottom() - 13.0f, muted().withAlpha (0.75f), 10.0f, false, 50.0f);
        }
        hline (g, mid, r.getX(), r.getRight(), edge().brighter (0.25f));
        if (! brief())
        {
            label (g, "L", r.getX() + 2.0f, mid - half, muted(), 11.0f, true, 14.0f); label (g, "R", r.getX() + 2.0f, mid + half - 15.0f, muted(), 11.0f, true, 14.0f);
            label (g, "the echoes of one hit on the left side", r.getX() + 2.0f, r.getY() - 3.0f, muted(), 10.5f, false, 260.0f);
        }
        const float bar = brief() ? 3.5f : 6.0f;
        g.setColour (ink()); g.fillRoundedRectangle (xAt (0.0f) - bar * 0.5f, mid - half, bar, half - 1.0f, 2.0f);
        // what the effect does with that hit: every echo is `mix` of what goes round; the rest comes back `feedback` times as loud, crossing by ping-pong
        const float time = panel.p (0), fb = panel.p (1), mix = panel.p (2), ping = panel.p (3);
        float a[2] = { 1.0f, 0.0f };   // (a hit on one side stays one: Spread only moves what comes from the middle or the right)
        for (int k = 1; k < 200 && time * (float) k <= s + 0.001f; ++k)
        {
            const float x = xAt (time * (float) k), t = juce::jmin (1.0f, (float) (k - 1) / 7.0f);
            const float hl = std::sqrt (juce::jlimit (0.0f, 1.0f, mix * a[0])) * half, hr = std::sqrt (juce::jlimit (0.0f, 1.0f, mix * a[1])) * half;
            g.setColour (panel.warm (t));
            if (hl > 0.4f) g.fillRoundedRectangle (x - bar * 0.5f, mid - 1.0f - hl, bar, hl, 2.0f);
            if (hr > 0.4f) g.fillRoundedRectangle (x - bar * 0.5f, mid + 1.0f, bar, hr, 2.0f);
            const float na = fb * ((1.0f - ping) * a[0] + ping * a[1]), nb = fb * ((1.0f - ping) * a[1] + ping * a[0]);
            a[0] = na; a[1] = nb;
            if (mix * juce::jmax (a[0], a[1]) < 0.001f) break;
        }
        const juce::Point<float> first (xAt (time), mid - 1.0f - std::sqrt (juce::jlimit (0.0f, 1.0f, mix)) * half);
        handle (g, first, panel.warm (0.1f), near (panel.mousePos(), first), panel.grip());
        history (g, panel, d, strip(), ! brief());
    }
    std::vector<int> paramsAt (juce::Point<float> at) override { return taps().expanded (6.0f).contains (at) ? std::vector<int> { 0, 1 } : std::vector<int>(); }
    void begin (juce::Point<float> at) override { dragSpan = 0.0f; dragSpan = span(); startFb = panel.p (1); startY = at.y; }
    void drag (juce::Point<float> at, bool fine) override
    {
        if (dragSpan <= 0.0f) return;
        float beats = (at.x - taps().getX() - lead()) / room() * dragSpan;
        if (! fine) for (float n : { 0.25f, 1.0f / 3.0f, 0.5f, 2.0f / 3.0f, 0.75f, 1.0f, 1.5f, 2.0f, 3.0f, 4.0f }) if (std::abs (xAt (n) - at.x) < 5.0f) beats = n;
        panel.change (0, beats);
        panel.change (1, startFb + (startY - at.y) / 140.0f);
    }
    void wheel (juce::Point<float>, int step) override { panel.change (1, panel.p (1) + 0.04f * (float) step); }
    juce::String tip (juce::Point<float> at) override { return paramsAt (at).empty() ? juce::String ("The recent sound: in above the line, out below it.") : juce::String ("Drag the echoes: left / right sets the time (it snaps to note lengths; Shift: free), up / down the feedback."); }
    juce::String summary() override
    {
        const auto n = noteName (panel.p (0));
        return (n.isNotEmpty() ? n : juce::String (panel.p (0), 2) + " beat") + dot() + juce::String (juce::roundToInt (panel.p (0) * 60000.0f / panel.tempo())) + " ms" + dot() + "feedback " + juce::String (juce::roundToInt (panel.p (1) * 100.0f)) + " %";
    }
    bool wantsExample() const override { return true; }
};

//==============================================================================
struct ReverbView : FxDisplay
{
    using FxDisplay::FxDisplay;
    float dragAxis = 0.0f, startDamp = 0.4f, startY = 0.0f;
    R tail() const  { const auto r = plot(); return r.withHeight (brief() ? r.getHeight() * 0.66f : 138.0f); }
    R strip() const { return plot().withTrimmedTop (brief() ? tail().getHeight() + 3.0f : 144.0f); }
    float seconds (bool highs) const { return (float) fxmath::reverbSeconds (panel.p (0), panel.p (1), highs); }
    float axis() const
    {
        if (dragAxis > 0.0f) return dragAxis;
        const float want = seconds (false) * 1.1f;
        for (float a : { 1.0f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f, 12.0f }) if (want <= a) return a;
        return 16.0f;
    }
    juce::Point<float> endOf (bool highs) const { const auto r = tail(); return { r.getX() + r.getWidth() * juce::jmin (1.0f, seconds (highs) / axis()), r.getBottom() - 4.0f }; }
    void paint (juce::Graphics& g, const FxData& d) override
    {
        const auto r = tail();
        const float a = axis(), every = a > 8.0f ? 2.0f : a > 3.0f ? 1.0f : 0.5f;
        for (float s = every; s < a - 0.01f; s += every) { const float x = r.getX() + r.getWidth() * s / a; vline (g, x, r.getY(), r.getBottom(), edge().withAlpha (0.6f)); if (! brief()) label (g, juce::String (s, every < 1.0f ? 1 : 0) + " s", x + 3.0f, r.getY() - 2.0f, muted().withAlpha (0.8f), 10.0f, false, 40.0f); }
        hline (g, r.getBottom() - 4.0f, r.getX(), r.getRight(), edge());
        const juce::Point<float> top (r.getX(), r.getY() + (brief() ? 3.0f : 12.0f)), lo = endOf (false), hi = endOf (true);
        juce::Path low; low.addTriangle (top, lo, { r.getX(), r.getBottom() - 4.0f });
        g.setGradientFill (panel.across (r.getX(), juce::jmax (r.getX() + 40.0f, lo.x), 0.3f)); g.fillPath (low);
        juce::Path high; high.addTriangle (top, hi, { r.getX(), r.getBottom() - 4.0f });
        g.setColour (ink().withAlpha (0.13f)); g.fillPath (high);
        g.setGradientFill (panel.across (r.getX(), juce::jmax (r.getX() + 40.0f, lo.x))); g.drawLine ({ top, lo }, 2.4f);
        g.setColour (ink().withAlpha (0.75f)); g.drawLine ({ top, hi }, 1.4f);
        if (! brief()) label (g, "lows  " + juce::String (seconds (false), 1) + " s", juce::jmin (lo.x + 10.0f, r.getRight() - 90.0f), lo.y - 18.0f, panel.warm (0.8f), 11.5f, true, 90.0f);
        if (! brief()) label (g, "highs  " + juce::String (seconds (true), 1) + " s", juce::jmin (r.getX() + (hi.x - r.getX()) * 0.5f + 8.0f, r.getRight() - 90.0f), (top.y + hi.y) * 0.5f - 12.0f, ink().withAlpha (0.85f), 11.0f, false, 90.0f);
        // the width: how far the two sides of the room stand apart
        const juce::Point<float> c (r.getRight() - (brief() ? 17.0f : 46.0f), r.getY() + (brief() ? 34.0f : 62.0f));
        const float fanR = brief() ? 13.0f : 34.0f;
        const float spread = 0.12f + 1.25f * panel.p (3);
        juce::Path fan; fan.startNewSubPath (c); fan.addCentredArc (c.x, c.y, fanR, fanR, 0.0f, -spread, spread); fan.closeSubPath();
        g.setColour (panel.warm (0.5f).withAlpha (0.28f)); g.fillPath (fan); g.setColour (panel.warm (0.5f)); g.strokePath (fan, juce::PathStrokeType (1.4f));
        if (! brief()) label (g, "width", c.x, c.y + 4.0f, muted(), 10.0f, false, 60.0f, juce::Justification::centred);
        handle (g, lo, panel.warm (0.8f), near (panel.mousePos(), lo), panel.grip());
        history (g, panel, d, strip(), ! brief());
    }
    std::vector<int> paramsAt (juce::Point<float> at) override { return tail().expanded (6.0f).contains (at) ? std::vector<int> { 0, 1 } : std::vector<int>(); }
    void begin (juce::Point<float> at) override { dragAxis = 0.0f; dragAxis = axis(); startDamp = panel.p (1); startY = at.y; }
    void drag (juce::Point<float> at, bool) override
    {
        if (dragAxis <= 0.0f) return;
        const auto r = tail();
        const double want = juce::jmax (0.05f, (at.x - r.getX()) / r.getWidth() * dragAxis);
        const double mean = (1116 + 1188 + 1277 + 1356 + 1422 + 1491 + 1557 + 1617) / 8.0 / 44100.0;
        panel.change (0, (float) ((std::pow (10.0, -3.0 * mean / want) - 0.7) / 0.28));
        panel.change (1, startDamp + (at.y - startY) / 130.0f);
    }
    void wheel (juce::Point<float>, int step) override { panel.change (0, panel.p (0) + 0.04f * (float) step); }
    juce::String tip (juce::Point<float> at) override { return paramsAt (at).empty() ? juce::String ("The recent sound: in above the line, out below it.") : juce::String ("How the tail dies away (60 dB). Drag: left / right sets the size, down adds damping (the highs die sooner)."); }
    juce::String summary() override { return "tail " + juce::String (seconds (false), 1) + " s" + dot() + "highs " + juce::String (seconds (true), 1) + " s"; }
    bool wantsExample() const override { return true; }
};

//==============================================================================
// the oscillator of a chorus, phaser or flanger: where the effect has it while it plays, else running at its rate
inline double phaseOf (const FxPanel& p, const FxData& d, float rate) { if (d.live) return d.meter (0); const double x = p.clock() * rate; return x - std::floor (x); }

struct ChorusView : FxDisplay
{
    using FxDisplay::FxDisplay;
    float dragTop = 0.0f, start = 0.0f, startY = 0.0f;
    int which = 2;
    R area() const { return plot().withTrimmedRight (brief() ? 12.0f : 26.0f); }
    float margin() const { return brief() ? 6.0f : 20.0f; }
    float topMs() const { return dragTop > 0.0f ? dragTop : juce::jmax (6.0f, std::ceil ((panel.p (2) + panel.p (1)) * 1.25f)); }
    float y (double ms) const { const auto r = area(); return r.getBottom() - margin() * 0.4f - (r.getHeight() - margin()) * juce::jlimit (0.0f, 1.0f, (float) ms / topMs()); }
    void paint (juce::Graphics& g, const FxData& d) override
    {
        const auto r = area();
        const float t = topMs(), every = t > 24.0f ? 10.0f : t > 12.0f ? 5.0f : 2.0f;
        for (float ms = 0.0f; ms <= t; ms += every) { hline (g, y (ms), r.getX(), r.getRight(), edge().withAlpha (0.55f)); if (! brief()) label (g, juce::String (juce::roundToInt (ms)) + " ms", r.getX() + 2.0f, y (ms) - 14.0f, muted().withAlpha (0.75f), 10.0f, false, 48.0f); }
        const float rate = panel.p (0), depth = panel.p (1), base = panel.p (2);
        const double phase = phaseOf (panel, d, rate);
        const float now = r.getX() + r.getWidth() * 0.3f;   // (the curve runs past this line: two turns of the oscillator are in sight)
        for (int c = 1; c >= 0; --c)
        {
            juce::Path line;
            for (int i = 0; i <= 240; ++i)
            {
                const float x = r.getX() + r.getWidth() * (float) i / 240.0f;
                const double ph = phase + 2.0 * (x - now) / r.getWidth();
                const float yy = y (juce::jmax (0.0, fxmath::chorusDelayMs (base, depth, ph, c)));
                if (i == 0) line.startNewSubPath (x, yy); else line.lineTo (x, yy);
            }
            if (c == 0) curve (g, panel, line, r, 0.0f, 2.4f);
            else { g.setColour (cool().withAlpha (0.9f)); g.strokePath (line, juce::PathStrokeType (1.5f)); }
        }
        dashed (g, { r.getX(), y (base) }, { r.getRight(), y (base) }, ink().withAlpha (0.35f));
        vline (g, now, r.getY(), r.getBottom(), ink().withAlpha (0.6f), 1.5f);
        const double l = juce::jmax (0.0, fxmath::chorusDelayMs (base, depth, phase, 0)), rr = juce::jmax (0.0, fxmath::chorusDelayMs (base, depth, phase, 1));
        g.setColour (cool()); g.fillEllipse (now - 4.5f, y (rr) - 4.5f, 9.0f, 9.0f);
        g.setColour (panel.warm (0.3f)); g.fillEllipse (now - 5.5f, y (l) - 5.5f, 11.0f, 11.0f);
        if (! brief()) label (g, "L " + juce::String (l, 1) + " ms", now + 10.0f, r.getY() + 1.0f, panel.warm (0.3f), 11.5f, true, 80.0f);
        if (! brief()) label (g, "R " + juce::String (rr, 1) + " ms", now + 90.0f, r.getY() + 1.0f, cool().brighter (0.35f), 11.5f, true, 80.0f);
        handle (g, baseKnob(), panel.warm (0.2f), near (panel.mousePos(), baseKnob()), panel.grip());
        const float bx = depthKnob().x;
        vline (g, bx, y (base + depth), y (juce::jmax (0.0f, base - depth)), panel.warm (0.85f), 2.0f);
        handle (g, depthKnob(), panel.warm (0.85f), near (panel.mousePos(), depthKnob()), panel.grip());
    }
    juce::Point<float> baseKnob() const { return { area().getX() + (brief() ? 22.0f : 62.0f), y (panel.p (2)) }; }
    juce::Point<float> depthKnob() const { return { area().getRight() + (brief() ? 7.0f : 14.0f), y (panel.p (2) + panel.p (1)) }; }
    std::vector<int> paramsAt (juce::Point<float> at) override { return { at.x > area().getRight() - 10.0f ? 1 : 2 }; }
    void begin (juce::Point<float> at) override { dragTop = 0.0f; dragTop = topMs(); which = paramsAt (at)[0]; start = panel.p (which); startY = at.y; }
    void drag (juce::Point<float> at, bool) override { if (dragTop > 0.0f) panel.change (which, start + (startY - at.y) / (area().getHeight() - margin()) * dragTop); }
    void wheel (juce::Point<float>, int step) override { panel.change (0, normToValue (panel.def (0), panel.norm (0) + 0.04f * (float) step)); }
    juce::String tip (juce::Point<float>) override { return "The delay of the copy as it moves: left side in colour, right side in blue. Drag up / down for the delay, or at the right edge for the depth; wheel: rate."; }
    juce::String summary() override { return juce::String (panel.p (0), 2) + " Hz" + dot() + juce::String (panel.p (2), 1) + juce::String::fromUTF8 (" \xc2\xb1 ") + juce::String (panel.p (1), 1) + " ms"; }
    bool animates() const override { return true; }
};

//==============================================================================
struct PhaserView : FxDisplay
{
    using FxDisplay::FxDisplay;
    static constexpr float kBot = -30.0f, kTop = 24.0f;
    float startDepth = 0.8f, startY = 0.0f;
    void paint (juce::Graphics& g, const FxData& d) override
    {
        const auto r = plot();
        freqGrid (g, r, ! brief()); dbGrid (g, r, kBot, kTop, brief() ? 24.0f : 12.0f, false, ! brief());
        const float sr = panel.sampleRate(), depth = panel.p (1), centre = panel.p (2), fb = juce::jlimit (-0.9f, 0.9f, panel.p (3)), mix = panel.p (5);
        const int stages = fxmath::phaserStages (panel.p (4));
        const float x0 = logX ((float) fxmath::phaserSweepHz (centre, depth, -1.0, sr), r), x1 = logX ((float) fxmath::phaserSweepHz (centre, depth, 1.0, sr), r);
        g.setColour (panel.warm (0.5f).withAlpha (0.09f)); g.fillRect (x0, r.getY(), x1 - x0, r.getHeight());
        const double phase = phaseOf (panel, d, panel.p (0));
        for (int c = 1; c >= 0; --c)
        {
            const double f = fxmath::phaserSweepHz (centre, depth, std::sin (6.283185307179586 * (phase + c * 0.25)), sr);
            const float a = fxmath::phaserCoef (f, sr);
            juce::Path line;
            for (int i = 0; i <= 480; ++i)
            {
                const float x = r.getX() + r.getWidth() * (float) i / 480.0f;
                const float y = yDb ((float) fxmath::toDb (fxmath::phaserGain (a, stages, fb, mix, hzAtX (x, r), sr)), r, kBot, kTop);
                if (i == 0) line.startNewSubPath (x, y); else line.lineTo (x, y);
            }
            if (c == 0) curve (g, panel, line, r, 0.17f);
            else { g.setColour (cool().withAlpha (0.8f)); g.strokePath (line, juce::PathStrokeType (1.2f)); }
        }
        const float cx = logX (centre, r);
        dashed (g, { cx, r.getY() }, { cx, r.getBottom() }, ink().withAlpha (0.45f));
        handle (g, knob(), panel.warm (0.5f), near (panel.mousePos(), knob()), panel.grip());
        if (! brief()) label (g, "left", r.getX() + 24.0f, r.getY() + 1.0f, panel.warm (0.15f), 10.5f, true, 40.0f); if (! brief()) label (g, "right", r.getX() + 56.0f, r.getY() + 1.0f, cool().brighter (0.35f), 10.5f, true, 40.0f);
    }
    juce::Point<float> knob() const { const auto r = plot(); return { logX (panel.p (2), r), r.getY() + (brief() ? 7.0f : 14.0f) }; }
    std::vector<int> paramsAt (juce::Point<float>) override { return { 2, 1 }; }
    void begin (juce::Point<float> at) override { startDepth = panel.p (1); startY = at.y; }
    void drag (juce::Point<float> at, bool) override { panel.change (2, hzAtX (at.x, plot())); panel.change (1, startDepth + (startY - at.y) / 130.0f); }
    void wheel (juce::Point<float>, int step) override { panel.change (3, panel.p (3) + 0.05f * (float) step); }
    juce::String tip (juce::Point<float>) override { return "The notches as they sweep over the shaded range. Drag: left / right moves the centre, up / down the depth; wheel: feedback."; }
    juce::String summary() override
    {
        const float sr = panel.sampleRate();
        return juce::String (fxmath::phaserStages (panel.p (4))) + " stages" + dot() + "sweeps " + hz ((float) fxmath::phaserSweepHz (panel.p (2), panel.p (1), -1.0, sr)) + " to " + hz ((float) fxmath::phaserSweepHz (panel.p (2), panel.p (1), 1.0, sr));
    }
    bool animates() const override { return true; }
};

//==============================================================================
struct FlangerView : FxDisplay
{
    using FxDisplay::FxDisplay;
    static constexpr float kBot = -30.0f, kTop = 30.0f, kMaxHz = 10000.0f;
    float startDelay = 1.0f, startFb = 0.6f;
    juce::Point<float> from;
    void paint (juce::Graphics& g, const FxData& d) override
    {
        const auto r = plot();
        for (int k = 1; k < 10; ++k) { const float x = r.getX() + r.getWidth() * (float) k / 10.0f; vline (g, x, r.getY(), r.getBottom(), edge().withAlpha (0.5f)); if (k % 2 == 0 && ! brief()) label (g, juce::String (k) + "k", x + 3.0f, r.getBottom() - 15.0f, muted().withAlpha (0.8f), 10.0f, false, 30.0f); }
        dbGrid (g, r, kBot, kTop, brief() ? 24.0f : 12.0f, false, ! brief());
        const float sr = panel.sampleRate(), depth = panel.p (1), base = panel.p (2), fb = juce::jlimit (-0.95f, 0.95f, panel.p (3)), stereo = panel.p (4), mix = panel.p (5);
        const double phase = phaseOf (panel, d, panel.p (0));
        for (int c = 1; c >= 0; --c)
        {
            const double D = juce::jmax (1.0, fxmath::flangerDelayMs (base, depth, stereo, phase, c) * sr / 1000.0);
            juce::Path line;
            for (int i = 0; i <= 900; ++i)
            {
                const float x = r.getX() + r.getWidth() * (float) i / 900.0f;
                const float y = yDb ((float) fxmath::toDb (fxmath::combGain (D, fb, mix, kMaxHz * (float) i / 900.0f, sr)), r, kBot, kTop);
                if (i == 0) line.startNewSubPath (x, y); else line.lineTo (x, y);
            }
            if (c == 0) curve (g, panel, line, r, 0.17f, 1.8f);
            else { g.setColour (cool().withAlpha (0.7f)); g.strokePath (line, juce::PathStrokeType (1.0f)); }
        }
        const double ms = fxmath::flangerDelayMs (base, depth, stereo, phase, 0);
        if (! brief()) label (g, "left now " + juce::String (ms, 2) + " ms" + dot() + "teeth every " + hz ((float) (1000.0 / juce::jmax (0.05, ms))), r.getX() + 24.0f, r.getY() + 1.0f, ink().withAlpha (0.9f), 11.0f, true, 360.0f);
    }
    std::vector<int> paramsAt (juce::Point<float>) override { return { 2, 3 }; }
    void begin (juce::Point<float> at) override { startDelay = panel.p (2); startFb = panel.p (3); from = at; }
    void drag (juce::Point<float> at, bool) override { panel.change (2, startDelay * std::pow (2.0f, (from.x - at.x) / 150.0f)); panel.change (3, startFb + (from.y - at.y) / 100.0f); }
    void wheel (juce::Point<float>, int step) override { panel.change (1, panel.p (1) + 0.05f * (float) step); }
    juce::String tip (juce::Point<float>) override { return "The comb as it sweeps (0 to 10 kHz). Drag right to spread the teeth (a shorter delay), up / down for the feedback; wheel: depth."; }
    juce::String summary() override { return "delay " + juce::String (panel.p (2), 1) + " to " + juce::String (panel.p (2) + 6.0f * panel.p (1), 1) + " ms" + dot() + juce::String (panel.p (0), 2) + " Hz"; }
    bool animates() const override { return true; }
};

//==============================================================================
struct DistortView : FxDisplay
{
    using FxDisplay::FxDisplay;
    float startDrive = 0.5f, startY = 0.0f;
    R shapeArea() const { const auto r = plot(); return r.withWidth (brief() ? r.getHeight() : 190.0f); }
    R waveArea() const  { return plot().withTrimmedLeft (brief() ? shapeArea().getWidth() + 10.0f : 204.0f); }
    float top() const { return juce::jmax (1.0f, panel.p (3)) * 1.1f; }
    // what comes out for a sample (the tone filter aside)
    float outOf (float x) const { const float mix = panel.p (2); return x * (1.0f - mix) + fxmath::distortShape (x, panel.p (0)) * panel.p (3) * mix; }
    juce::Point<float> at (float x) const { const auto r = shapeArea(); return { r.getCentreX() + x * r.getWidth() * 0.5f, r.getCentreY() - juce::jlimit (-1.0f, 1.0f, outOf (x) / top()) * r.getHeight() * 0.5f }; }
    void paint (juce::Graphics& g, const FxData& d) override
    {
        const auto s = shapeArea();
        hline (g, s.getCentreY(), s.getX(), s.getRight(), edge()); vline (g, s.getCentreX(), s.getY(), s.getBottom(), edge());
        dashed (g, { s.getX(), s.getCentreY() + s.getHeight() * 0.5f / top() }, { s.getRight(), s.getCentreY() - s.getHeight() * 0.5f / top() }, muted().withAlpha (0.45f));
        juce::Path line;
        for (int i = 0; i <= 120; ++i) { const auto p = at (-1.0f + (float) i / 60.0f); if (i == 0) line.startNewSubPath (p); else line.lineTo (p); }
        g.setGradientFill (panel.across (s.getX(), s.getRight())); g.strokePath (line, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved));
        if (! brief()) label (g, "out", s.getCentreX() + 5.0f, s.getY() - 2.0f, muted(), 10.0f, false, 30.0f); if (! brief()) label (g, "in", s.getRight(), s.getCentreY() + 1.0f, muted(), 10.0f, false, 20.0f, juce::Justification::centredRight);
        const float peak = juce::jlimit (0.0f, 1.0f, juce::jmax (d.in (0), d.in (1)));
        if (d.live && peak > 0.002f) for (float side : { -1.0f, 1.0f }) { const auto p = at (side * peak); g.setColour (ink()); g.fillEllipse (p.x - 5.0f, p.y - 5.0f, 10.0f, 10.0f); }
        vline (g, s.getRight() + (brief() ? 5.0f : 7.0f), s.getY(), s.getBottom(), edge());
        const auto w = waveArea();
        hline (g, w.getCentreY(), w.getX(), w.getRight(), edge().withAlpha (0.8f));
        if (! brief()) label (g, "the wave: in (blue) and out" + dot() + "tone " + hz (panel.p (1)), w.getX() + 2.0f, w.getY() - 2.0f, muted(), 10.5f, false, 300.0f);
        if (d.s == nullptr) return;
        constexpr int N = FxScope::kWave, show = 1400;
        const auto end = d.s->samples.load (std::memory_order_relaxed);
        if (end < (juce::uint32) N) return;
        auto in = [&] (int i) { return d.s->waveIn[(end - (juce::uint32) N + (juce::uint32) i) % N].load (std::memory_order_relaxed); };
        int from = N - show;
        for (int i = N - show; i > 1; --i) if (in (i - 1) < 0.0f && in (i) >= 0.0f) { from = i; break; }   // (a rising zero holds the picture still)
        float big = 0.1f;
        for (int i = 0; i < show; ++i) big = juce::jmax (big, std::abs (in (from + i)), std::abs (d.s->waveOut[(end - (juce::uint32) N + (juce::uint32) (from + i)) % N].load (std::memory_order_relaxed)));
        for (int pass = 0; pass < 2; ++pass)
        {
            juce::Path p;
            for (int i = 0; i < show; i += 2)
            {
                const auto* wave = pass == 0 ? d.s->waveIn : d.s->waveOut;
                const float v = wave[(end - (juce::uint32) N + (juce::uint32) (from + i)) % N].load (std::memory_order_relaxed);
                const float x = w.getX() + w.getWidth() * (float) i / (float) show, y = w.getCentreY() - v / big * (w.getHeight() * 0.5f - (brief() ? 9.0f : 14.0f));
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            if (pass == 0) { g.setColour (cool()); g.strokePath (p, juce::PathStrokeType (1.4f)); }
            else { g.setGradientFill (panel.across (w.getX(), w.getRight())); g.strokePath (p, juce::PathStrokeType (1.8f)); }
        }
    }
    std::vector<int> paramsAt (juce::Point<float> p0) override { return shapeArea().expanded (6.0f).contains (p0) ? std::vector<int> { 0 } : std::vector<int>(); }
    void begin (juce::Point<float> p0) override { startDrive = panel.p (0); startY = p0.y; }
    void drag (juce::Point<float> p0, bool fine) override { panel.change (0, startDrive + (startY - p0.y) / (fine ? 700.0f : 150.0f)); }
    void wheel (juce::Point<float>, int step) override { panel.change (0, panel.p (0) + 0.04f * (float) step); }
    juce::String tip (juce::Point<float> p0) override { return paramsAt (p0).empty() ? juce::String ("The shape of the wave before and after.") : juce::String ("What comes out for every level that goes in. Drag up for more drive."); }
    juce::String summary() override { return "drive " + juce::String (juce::roundToInt (panel.p (0) * 100.0f)) + " %" + dot() + "tone " + hz (panel.p (1)); }
    bool wantsExample() const override { return true; }
};

//==============================================================================
struct CompressView : FxDisplay
{
    using FxDisplay::FxDisplay;
    static constexpr float kBot = -60.0f, kOutTop = 12.0f;
    int which = 0;
    R curveArea() const { const auto r = plot(); return r.withWidth (brief() ? r.getHeight() : 188.0f); }
    R histArea() const  { return plot().withTrimmedLeft (brief() ? curveArea().getWidth() + 10.0f : 202.0f).withTrimmedRight (brief() ? 11.0f : 40.0f); }
    R redArea() const   { const auto r = histArea(); return brief() ? r.withHeight (r.getHeight() * 0.28f).withTrimmedRight (44.0f) : r.withHeight (46.0f); }   // (compact: short of the tag)
    R levelArea() const { return histArea().withTrimmedTop (brief() ? redArea().getHeight() + 3.0f : 52.0f); }
    R meterArea() const { auto r = plot(); if (brief()) return r.removeFromRight (7.0f); return r.removeFromRight (26.0f).withTrimmedTop (18.0f); }
    float outDb (float in) const { const float cut = fxmath::compReductionDb (in, panel.p (0), panel.p (1), panel.p (5)) + panel.p (4), mix = panel.p (6);
        return in + (mix < 1.0f ? (float) fxmath::toDb (1.0f - mix + mix * std::pow (10.0f, cut / 20.0f)) : cut); }
    juce::Point<float> at (float in, float out) const { const auto r = curveArea(); return { r.getX() + r.getWidth() * (juce::jlimit (kBot, 0.0f, in) - kBot) / -kBot, yDb (out, r, kBot, kOutTop) }; }
    juce::Point<float> threshKnob() const { return at (panel.p (0), outDb (panel.p (0))); }
    juce::Point<float> ratioKnob() const { return at (0.0f, outDb (0.0f)); }
    void paint (juce::Graphics& g, const FxData& d) override
    {
        const auto c = curveArea();
        for (float db = -48.0f; db <= 0.0f; db += 12.0f) { hline (g, yDb (db, c, kBot, kOutTop), c.getX(), c.getRight(), edge().withAlpha (db == 0.0f ? 0.9f : 0.4f)); vline (g, at (db, 0.0f).x, c.getY(), c.getBottom(), edge().withAlpha (0.4f)); }
        dashed (g, at (kBot, kBot), at (0.0f, 0.0f), muted().withAlpha (0.5f));
        juce::Path line;
        for (int i = 0; i <= 120; ++i) { const float in = kBot + (float) i * 0.5f; const auto p = at (in, outDb (in)); if (i == 0) line.startNewSubPath (p); else line.lineTo (p); }
        g.setGradientFill (panel.across (c.getX(), c.getRight())); g.strokePath (line, juce::PathStrokeType (2.6f));
        if (! brief()) label (g, "out", c.getX() + 2.0f, c.getY() - 2.0f, muted(), 10.0f, false, 30.0f); if (! brief()) label (g, "in", c.getRight() - 2.0f, c.getBottom() - 14.0f, muted(), 10.0f, false, 20.0f, juce::Justification::centredRight);
        if (d.live && d.meter (0) > kBot) { const auto p = at (d.meter (0), outDb (d.meter (0))); g.setColour (ink().withAlpha (0.25f)); g.fillEllipse (p.x - 9.0f, p.y - 9.0f, 18.0f, 18.0f); g.setColour (ink()); g.fillEllipse (p.x - 4.0f, p.y - 4.0f, 8.0f, 8.0f); }
        handle (g, threshKnob(), panel.warm (0.2f), near (panel.mousePos(), threshKnob()), panel.grip());
        handle (g, ratioKnob(), panel.warm (0.9f), near (panel.mousePos(), ratioKnob()), panel.grip());
        vline (g, c.getRight() + (brief() ? 5.0f : 7.0f), c.getY(), c.getBottom(), edge());
        const auto red = redArea(), h = levelArea();
        g.setColour (edge().withAlpha (0.3f)); g.fillRoundedRectangle (red, 4.0f);
        hanging (g, d, red, 0, 18.0f, panel.warm (0.75f).withAlpha (0.85f));
        if (! brief()) chip (g, "taken off", red.getX() + 4.0f, red.getBottom() - 15.0f, ink().withAlpha (0.85f));
        g.setColour (cool().withAlpha (0.45f)); g.fillPath (historyLine (d, h, kBot, 0.0f, [&] (int a) { return peakDb (d.in (a)); }, true));
        g.setGradientFill (panel.across (h.getX(), h.getRight())); g.strokePath (historyLine (d, h, kBot, 0.0f, [&] (int a) { return peakDb (d.out (a)); }, false), juce::PathStrokeType (1.5f));
        const float ty = yDb (panel.p (0), h, kBot, 0.0f);
        dashed (g, { h.getX(), ty }, { h.getRight(), ty }, ink().withAlpha (0.8f), 1.3f);
        if (! brief()) chip (g, "threshold", h.getX() + 4.0f, juce::jlimit (h.getY(), h.getBottom() - 32.0f, ty - 7.0f), ink());
        if (! brief()) chip (g, "in (blue) and out", h.getX() + 4.0f, h.getBottom() - 15.0f, muted(), 10.0f, false);
        reductionMeter (g, panel, meterArea(), d.live ? d.meter (1) : newest (d, 0), 24.0f);
    }
    std::vector<int> paramsAt (juce::Point<float> p0) override
    {
        if (near (p0, ratioKnob()) || (curveArea().expanded (8.0f).contains (p0) && p0.x > curveArea().getRight() - (brief() ? 14.0f : 26.0f))) return { 1 };
        if (curveArea().expanded (8.0f).contains (p0) || histArea().contains (p0)) return { 0 };
        return {};
    }
    void begin (juce::Point<float> p0) override { const auto v = paramsAt (p0); which = v.empty() ? 0 : v[0]; fromCurve = p0.x < histArea().getX() - 6.0f; }
    void drag (juce::Point<float> p0, bool) override
    {
        const auto c = curveArea();
        if (which == 1)
        {
            const float t = panel.p (0);
            if (t > -0.5f) return;
            const float part = juce::jlimit (0.0f, 0.95f, (dbAtY (p0.y, c, kBot, kOutTop) - panel.p (4)) / t);   // out at 0 dB in = make-up + threshold * (1 - 1 / ratio)
            panel.change (1, 1.0f / (1.0f - part));
        }
        else panel.change (0, fromCurve ? kBot + (p0.x - c.getX()) / c.getWidth() * -kBot : dbAtY (p0.y, levelArea(), kBot, 0.0f));
    }
    void wheel (juce::Point<float>, int step) override { panel.change (0, panel.p (0) + (float) step); }
    juce::String tip (juce::Point<float> p0) override
    {
        const auto v = paramsAt (p0);
        return v.empty() ? juce::String ("How many dB the compressor is taking off now.") : v[0] == 1 ? juce::String ("Drag the end of the curve up / down for the ratio.")
                                                                                                   : juce::String ("Drag the knee (or the dashed line) for the threshold. The dot is the level now.");
    }
    juce::String summary() override { return juce::String (panel.p (0), 1) + " dB" + dot() + juce::String (panel.p (1), 1) + ":1" + dot() + "make-up " + juce::String (panel.p (4), 1) + " dB"; }
    bool wantsExample() const override { return true; }
    bool fromCurve = true;
};

//==============================================================================
struct LimiterView : FxDisplay
{
    using FxDisplay::FxDisplay;
    static constexpr float kBot = -36.0f, kTop = 12.0f;
    R histArea() const  { return plot().withTrimmedRight (brief() ? 11.0f : 40.0f); }
    R redArea() const   { const auto r = histArea(); return r.withHeight (brief() ? r.getHeight() * 0.28f : 42.0f).withTrimmedRight (brief() ? 44.0f : 48.0f); }
    R levelArea() const { return histArea().withTrimmedTop (brief() ? redArea().getHeight() + 3.0f : 48.0f); }
    R meterArea() const { auto r = plot(); if (brief()) return r.removeFromRight (7.0f); return r.removeFromRight (26.0f).withTrimmedTop (18.0f); }
    juce::Point<float> ceilKnob() const { const auto h = levelArea(); return { h.getRight() - (brief() ? 22.0f : 90.0f), yDb (juce::jmin (0.0f, panel.p (1)), h, kBot, kTop) }; }
    void paint (juce::Graphics& g, const FxData& d) override
    {
        const auto h = levelArea(), red = redArea();
        g.setColour (edge().withAlpha (0.3f)); g.fillRoundedRectangle (red, 4.0f);
        hanging (g, d, red, 0, 18.0f, ink().withAlpha (0.6f));
        if (! brief()) chip (g, "taken off", red.getX() + 4.0f, red.getBottom() - 15.0f, ink().withAlpha (0.85f));
        const float gain = panel.p (0), ceil = juce::jmin (0.0f, panel.p (1));
        g.setColour (cool().withAlpha (0.5f)); g.fillPath (historyLine (d, h, kBot, kTop, [&] (int a) { return peakDb (d.in (a)) + gain; }, true));
        g.setGradientFill (panel.across (h.getX(), h.getRight(), 0.75f)); g.fillPath (historyLine (d, h, kBot, kTop, [&] (int a) { return peakDb (d.out (a)); }, true));
        dbGrid (g, h, kBot, kTop, 12.0f, true, ! brief());
        const float cy = yDb (ceil, h, kBot, kTop);
        hline (g, cy, h.getX(), h.getRight(), ink(), 1.8f);
        if (! brief()) chip (g, "ceiling " + juce::String (ceil, 1) + " dB", h.getX() + 34.0f, cy - 17.0f, ink(), 11.0f);
        if (! brief()) chip (g, "what goes in with the gain (blue) and what comes out", h.getX() + 34.0f, h.getBottom() - 15.0f, ink().withAlpha (0.8f), 10.0f, false);
        handle (g, ceilKnob(), panel.warm (0.5f), near (panel.mousePos(), ceilKnob()), panel.grip());
        reductionMeter (g, panel, meterArea(), d.live ? d.meter (1) : newest (d, 0), 18.0f);
    }
    std::vector<int> paramsAt (juce::Point<float> p0) override { return levelArea().expanded (0.0f, 6.0f).contains (p0) ? std::vector<int> { 1 } : std::vector<int>(); }
    void drag (juce::Point<float> p0, bool) override { panel.change (1, dbAtY (p0.y, levelArea(), kBot, kTop)); }
    void wheel (juce::Point<float>, int step) override { panel.change (0, panel.p (0) + 0.5f * (float) step); }
    juce::String tip (juce::Point<float> p0) override { return paramsAt (p0).empty() ? juce::String ("How many dB the limiter is taking off now.") : juce::String ("Drag the ceiling up / down; wheel: gain."); }
    juce::String summary() override { return "ceiling " + juce::String (panel.p (1), 1) + " dB" + dot() + "gain " + juce::String (panel.p (0), 1) + " dB"; }
    bool wantsExample() const override { return true; }
};

//==============================================================================
struct GateView : FxDisplay
{
    using FxDisplay::FxDisplay;
    static constexpr float kBot = -80.0f, kTop = 0.0f;
    R histArea() const  { return plot().withTrimmedTop (brief() ? 0.0f : 22.0f).withTrimmedBottom (brief() ? 11.0f : 22.0f); }
    R openArea() const  { return plot().withTrimmedTop (plot().getHeight() - (brief() ? 8.0f : 16.0f)); }
    void paint (juce::Graphics& g, const FxData& d) override
    {
        const auto h = histArea();
        g.setColour (cool().withAlpha (0.45f)); g.fillPath (historyLine (d, h, kBot, kTop, [&] (int a) { return peakDb (d.in (a)); }, true));
        g.setGradientFill (panel.across (h.getX(), h.getRight(), 0.75f)); g.fillPath (historyLine (d, h, kBot, kTop, [&] (int a) { return peakDb (d.out (a)); }, true));
        dbGrid (g, h, kBot, kTop, 20.0f, true, ! brief());
        const float ty = yDb (panel.p (0), h, kBot, kTop);
        dashed (g, { h.getX(), ty }, { h.getRight(), ty }, ink(), 1.5f);
        if (! brief()) chip (g, "threshold " + juce::String (panel.p (0), 1) + " dB", h.getX() + 34.0f, juce::jmax (h.getY(), ty - 17.0f), ink(), 11.0f);
        const juce::Point<float> grab (h.getRight() - (brief() ? 22.0f : 90.0f), ty);
        handle (g, grab, panel.warm (0.5f), near (panel.mousePos(), grab), panel.grip());
        // when it was open
        const auto o = openArea();
        g.setColour (edge().withAlpha (0.55f)); g.fillRoundedRectangle (o, 4.0f);
        constexpr int n = FxScope::kHist - 1;
        const float bw = o.getWidth() / (float) n;
        for (int a = 0; a < juce::jmin (n, d.count()); ++a)
        {
            const float open = juce::jlimit (0.0f, 1.0f, d.aux (0, a));
            if (open > 0.02f) { g.setColour (panel.warm (1.0f - (float) a / (float) n).withAlpha (open)); g.fillRect (o.getRight() - bw * (float) (a + 1), o.getY(), juce::jmax (1.0f, bw), o.getHeight()); }
        }
        if (! brief()) chip (g, "when it was open", o.getX() + 6.0f, o.getY() + 0.5f, ink());
        const bool open = (d.live ? d.meter (1) : d.aux (0, 0)) > 0.5f;
        const R led (plot().getX(), plot().getY() - (brief() ? 2.0f : 3.0f), brief() ? 44.0f : 86.0f, brief() ? 12.0f : 18.0f);
        g.setColour (d.s != nullptr && open ? panel.warm (0.8f) : edge()); g.fillRoundedRectangle (led, led.getHeight() * 0.5f);
        if (brief()) { text (g, d.s == nullptr ? "-" : open ? "OPEN" : "CLOSED", led, d.s != nullptr && open ? dark() : ink(), 8.5f, true); return; }
        text (g, d.s == nullptr ? "-" : open ? "OPEN" : "CLOSED", led, d.s != nullptr && open ? dark() : ink(), 11.0f, true);
        label (g, "in (blue) and out: what stays under the line is turned down", led.getRight() + 12.0f, led.getY() + 1.5f, muted(), 10.5f, false, 330.0f);
    }
    std::vector<int> paramsAt (juce::Point<float> p0) override { return histArea().contains (p0) ? std::vector<int> { 0 } : std::vector<int>(); }
    void drag (juce::Point<float> p0, bool) override { panel.change (0, dbAtY (p0.y, histArea(), kBot, kTop)); }
    void wheel (juce::Point<float>, int step) override { panel.change (0, panel.p (0) + (float) step); }
    juce::String tip (juce::Point<float> p0) override { return paramsAt (p0).empty() ? juce::String ("When the gate was open.") : juce::String ("Drag the threshold: what stays under it is turned down."); }
    juce::String summary() override { return "opens at " + juce::String (panel.p (0), 1) + " dB" + dot() + "closed " + (panel.p (4) <= -79.5f ? juce::String ("silent") : juce::String (panel.p (4), 0) + " dB"); }
    bool wantsExample() const override { return true; }
};

//==============================================================================
struct MultiView : FxDisplay
{
    using FxDisplay::FxDisplay;
    static constexpr float kBot = -60.0f;
    int which = 0;
    R column (int b) const { const auto r = plot(); const float w = r.getWidth() / 3.0f; return { r.getX() + w * (float) b, r.getY(), w - (brief() ? 5.0f : 8.0f), r.getHeight() }; }
    float head() const { return brief() ? 12.0f : 22.0f; }
    float pad() const  { return brief() ? 5.0f : 9.0f; }
    R levelArea (int b) const { auto c = column (b).withTrimmedTop (head()); return c.removeFromLeft (brief() ? 9.0f : 30.0f); }
    R histArea (int b) const  { return column (b).withTrimmedTop (head()).withTrimmedLeft (brief() ? 13.0f : 38.0f).withTrimmedRight (brief() ? 13.0f : 36.0f); }
    R gainArea (int b) const  { auto c = column (b).withTrimmedTop (head()); return c.removeFromRight (brief() ? 10.0f : 24.0f); }
    juce::Point<float> gainKnob (int b) const { const auto r = gainArea (b); return { r.getCentreX(), yDb (panel.p (2 + b), r.reduced (0.0f, pad()), -12.0f, 12.0f) }; }
    void paint (juce::Graphics& g, const FxData& d) override
    {
        static const char* names[3] = { "LOW", "MID", "HIGH" };
        const juce::String ranges[3] = { "below " + hz ((float) fxmath::kMultiLowHz), hz ((float) fxmath::kMultiLowHz) + " to " + hz ((float) fxmath::kMultiHighHz), "above " + hz ((float) fxmath::kMultiHighHz) };
        for (int b = 0; b < 3; ++b)
        {
            const float t = (float) b / 2.0f;
            const auto c = column (b);
            if (b > 0) vline (g, c.getX() - 4.0f, c.getY(), c.getBottom(), edge());
            label (g, names[b], c.getX() + 2.0f, c.getY() - (brief() ? 3.0f : 0.0f), panel.warm (t), brief() ? 9.0f : 12.0f, true, 44.0f);
            if (! brief()) label (g, ranges[b], c.getX() + 42.0f, c.getY(), muted(), 10.5f, false, c.getWidth() - 90.0f);
            const auto l = levelArea (b);
            g.setColour (edge().withAlpha (0.55f)); g.fillRoundedRectangle (l, 4.0f);
            const float level = d.s != nullptr ? d.meter (b) : kBot;
            const float ly = yDb (level, l, kBot, 0.0f), ty = yDb (panel.p (0), l, kBot, 0.0f);
            g.setColour (cool()); g.fillRoundedRectangle (l.withTop (juce::jmax (ly, ty)), 3.0f);
            if (ly < ty) { g.setColour (panel.warm (t)); g.fillRect (l.getX(), ly, l.getWidth(), ty - ly); }   // what is over the threshold
            hline (g, ty, l.getX() - 3.0f, l.getRight() + 3.0f, ink(), 1.8f);
            const auto h = histArea (b);
            g.setColour (edge().withAlpha (0.25f)); g.fillRoundedRectangle (h, 4.0f);
            hanging (g, d, h, b, 24.0f, panel.warm (t).withAlpha (0.8f));
            const float cut = newest (d, b);
            if (! brief()) label (g, cut < 0.05f ? juce::String ("0 dB") : "-" + juce::String (cut, 1) + " dB", h.getCentreX(), h.getBottom() - 16.0f, ink(), 11.0f, true, h.getWidth(), juce::Justification::centred);
            const auto gn = gainArea (b);
            vline (g, gn.getCentreX(), gn.getY() + pad(), gn.getBottom() - pad(), edge(), brief() ? 2.5f : 4.0f);
            hline (g, gn.getCentreY(), gn.getX() + (brief() ? 1.0f : 4.0f), gn.getRight() - (brief() ? 1.0f : 4.0f), muted().withAlpha (0.6f));
            const auto k = gainKnob (b);
            vline (g, gn.getCentreX(), juce::jmin (k.y, gn.getCentreY()), juce::jmax (k.y, gn.getCentreY()), panel.warm (t), brief() ? 2.5f : 4.0f);
            handle (g, k, panel.warm (t), near (panel.mousePos(), k), panel.grip());
        }
    }
    std::vector<int> paramsAt (juce::Point<float> p0) override
    {
        for (int b = 0; b < 3; ++b)
        {
            if (gainArea (b).expanded (brief() ? 2.0f : 6.0f, 6.0f).contains (p0)) return { 2 + b };
            if (levelArea (b).expanded (brief() ? 2.0f : 5.0f, 6.0f).contains (p0)) return { 0 };
        }
        return {};
    }
    void begin (juce::Point<float> p0) override { const auto v = paramsAt (p0); which = v.empty() ? 0 : v[0]; }
    void drag (juce::Point<float> p0, bool) override
    {
        if (which >= 2) panel.change (which, dbAtY (p0.y, gainArea (which - 2).reduced (0.0f, pad()), -12.0f, 12.0f));
        else panel.change (0, dbAtY (p0.y, levelArea (0), kBot, 0.0f));
    }
    void wheel (juce::Point<float> p0, int step) override { const auto v = paramsAt (p0); panel.change (v.empty() ? 0 : v[0], panel.p (v.empty() ? 0 : v[0]) + (float) step); }
    juce::String tip (juce::Point<float> p0) override
    {
        const auto v = paramsAt (p0);
        return v.empty() ? juce::String ("The three bands: their level, what is taken off, and their gain.") : v[0] == 0 ? juce::String ("The level of the band; drag the line for the threshold (of all three).") : juce::String ("Drag up / down: the level of this band.");
    }
    juce::String summary() override { return juce::String (panel.p (0), 1) + " dB" + dot() + juce::String (panel.p (1), 1) + ":1" + dot() + "crossovers " + hz ((float) fxmath::kMultiLowHz) + " and " + hz ((float) fxmath::kMultiHighHz); }
    bool wantsExample() const override { return true; }
};

//==============================================================================
struct ConvView : FxDisplay
{
    using FxDisplay::FxDisplay;
    std::vector<float> ir[2];
    int space = -1, step = -1;
    juce::int64 shownFile = 0;
    float tone = -1.0f, width = -1.0f, dragAxis = 0.0f;
    int which = 1;
    R area() const { return plot(); }
    float pre() const { return panel.p (2) * 0.001f; }
    float length() const { return 0.1f * (float) juce::jlimit (2, 40, juce::roundToInt (panel.p (1) * 10.0f)); }
    float axis() const
    {
        if (dragAxis > 0.0f) return dragAxis;
        const float want = (pre() + length()) * 1.08f;
        for (float a : { 0.5f, 1.0f, 1.5f, 2.0f, 3.0f }) if (want <= a) return a;
        return 4.6f;
    }
    float xAt (float s) const { const auto r = area(); return r.getX() + r.getWidth() * s / axis(); }
    // the room as the effect makes it, with the tone filter and the width of its output
    void make()
    {
        const int sp = juce::jlimit (0, 4, juce::roundToInt (panel.p (0))), st = juce::roundToInt (length() * 10.0f);
        const float tn = panel.p (3), wd = panel.p (4);
        const ImpulseRef own = panel.p (6) > 0.5f && panel.impulse ? panel.impulse() : nullptr;
        const juce::int64 id = own != nullptr ? own->id : 0;
        if (sp == space && st == step && tn == tone && wd == width && id == shownFile) return;
        space = sp; step = st; tone = tn; width = wd; shownFile = id;
        if (own != nullptr) { convImpulse (*own, 0.1 * st, 44100.0, ir); for (auto& h : ir) h.resize ((size_t) (4410 * st), 0.0f); }   // (a short file: silence up to the length)
        else convImpulse (sp, 0.1 * st, 44100.0, ir);
        const float a = 1.0f - std::exp (-6.2831853f * juce::jmin (tn, 19845.0f) / 44100.0f);
        for (auto& h : ir) { float z = 0.0f; for (float& v : h) { z += a * (v - z); v = z; } }
        for (size_t i = 0; i < ir[0].size(); ++i)
        {
            const float mid = 0.5f * (ir[0][i] + ir[1][i]), side = 0.5f * (ir[0][i] - ir[1][i]) * wd;
            ir[0][i] = mid + side; ir[1][i] = mid - side;
        }
    }
    void paint (juce::Graphics& g, const FxData& d) override
    {
        make();
        const auto r = area();
        const float a = axis(), every = a > 2.5f ? 1.0f : a > 1.2f ? 0.5f : 0.25f, mid = r.getCentreY(), half = r.getHeight() * 0.5f - (brief() ? 2.0f : 16.0f);
        for (float s = every; s < a - 0.01f; s += every) { vline (g, xAt (s), r.getY(), r.getBottom(), edge().withAlpha (0.55f)); if (! brief()) label (g, juce::String (s, every < 0.5f ? 2 : 1) + " s", xAt (s) + 3.0f, r.getBottom() - 13.0f, muted().withAlpha (0.8f), 10.0f, false, 40.0f); }
        hline (g, mid, r.getX(), r.getRight(), edge().brighter (0.25f));
        g.setColour (ink()); g.fillRect (r.getX(), mid - half, 2.5f, half * 2.0f);   // the sound that goes in
        g.setColour (edge().withAlpha (0.5f)); g.fillRect (r.getX() + 2.5f, mid - half, juce::jmax (0.0f, xAt (pre()) - r.getX() - 2.5f), half * 2.0f);
        float big = 1.0e-6f; for (auto& h : ir) for (float v : h) big = juce::jmax (big, std::abs (v));
        const float x0 = xAt (pre()), x1 = xAt (pre() + length());
        for (float x = x0; x < juce::jmin (x1, r.getRight()); x += 2.0f)
        {
            const auto i0 = (size_t) ((double) ((x - x0) / (x1 - x0)) * (double) ir[0].size()), i1 = juce::jmin (ir[0].size(), (size_t) ((double) ((x + 2.0f - x0) / (x1 - x0)) * (double) ir[0].size()) + 1);
            float l = 0.0f, rr = 0.0f; for (size_t i = i0; i < i1; ++i) { l = juce::jmax (l, std::abs (ir[0][i])); rr = juce::jmax (rr, std::abs (ir[1][i])); }
            const float hl = std::sqrt (l / big) * half, hr = std::sqrt (rr / big) * half;
            g.setColour (panel.warm ((x - x0) / (x1 - x0))); g.fillRect (x, mid - 1.0f - hl, 1.5f, hl); g.setColour (panel.warm ((x - x0) / (x1 - x0)).withAlpha (0.65f)); g.fillRect (x, mid + 1.0f, 1.5f, hr);
        }
        if (! brief()) chip (g, "L", r.getX() + 10.0f, mid - half - 1.0f, ink()); if (! brief()) chip (g, "R", r.getX() + 10.0f, mid + half - 14.0f, ink());
        if (! brief()) label (g, "the answer of the room to one click" + dot() + "dark gap: pre-delay", r.getX() + 24.0f, r.getY() - 2.0f, muted(), 10.5f, false, 330.0f);
        vline (g, x0, r.getY() + (brief() ? 0.0f : 14.0f), r.getBottom() - (brief() ? 0.0f : 14.0f), ink().withAlpha (0.8f), brief() ? 1.0f : 1.5f);
        handle (g, preKnob(), panel.warm (0.05f), near (panel.mousePos(), preKnob()), panel.grip());
        handle (g, endKnob(), panel.warm (0.95f), near (panel.mousePos(), endKnob()), panel.grip());
        if (d.live)   // what comes out now
        {
            const float h = std::sqrt (juce::jlimit (0.0f, 1.0f, juce::jmax (d.out (0), d.out (1), d.out (2)))) * (half * 2.0f);
            g.setColour (edge()); g.fillRoundedRectangle (r.getRight() - 9.0f, mid - half, 7.0f, half * 2.0f, 3.0f);
            g.setColour (panel.warm (0.4f)); g.fillRoundedRectangle (r.getRight() - 9.0f, mid + half - h, 7.0f, h, 3.0f);
        }
    }
    juce::Point<float> preKnob() const { return { xAt (pre()), area().getCentreY() }; }
    juce::Point<float> endKnob() const { return { juce::jmin (area().getRight() - (brief() ? 6.0f : 18.0f), xAt (pre() + length())), area().getCentreY() }; }
    std::vector<int> paramsAt (juce::Point<float> p0) override { return { std::abs (p0.x - xAt (pre())) < 11.0f ? 2 : 1 }; }
    void begin (juce::Point<float> p0) override { dragAxis = 0.0f; dragAxis = axis(); which = paramsAt (p0)[0]; }
    void drag (juce::Point<float> p0, bool) override
    {
        if (dragAxis <= 0.0f) return;
        const float s = (p0.x - area().getX()) / area().getWidth() * dragAxis;
        if (which == 2) panel.change (2, s * 1000.0f); else panel.change (1, s - pre());
    }
    void wheel (juce::Point<float>, int step) override { panel.change (1, panel.p (1) + 0.1f * (float) step); }
    juce::String tip (juce::Point<float>) override { return "The room itself, as it answers a click: left above, right below. Drag the end of the tail for the length, the first handle for the pre-delay."; }
    juce::String summary() override { return valueText (panel.def (0), panel.p (0)) + dot() + juce::String (length(), 1) + " s after " + juce::String (juce::roundToInt (panel.p (2))) + " ms"; }
};

//==============================================================================
struct StretchView : FxDisplay
{
    using FxDisplay::FxDisplay;
    float dragSpan = 0.0f;
    R timeArea() const { const auto r = plot(); return r.withHeight (brief() ? r.getHeight() * 0.68f : 132.0f); }
    R outArea() const  { return plot().withTrimmedTop (brief() ? timeArea().getHeight() + 3.0f : 142.0f); }
    float span() const { return dragSpan > 0.0f ? dragSpan : juce::jlimit (6.0f, 31.0f, panel.p (6) * 1.35f); }
    float xAgo (float secs) const { const auto r = timeArea(); return r.getRight() - r.getWidth() * secs / span(); }
    void paint (juce::Graphics& g, const FxData& d) override
    {
        const auto r = timeArea(), o = outArea();
        const float s = span(), slice = d.s != nullptr ? juce::jmax (0.001f, d.s->sliceSecs.load (std::memory_order_relaxed)) : 0.125f, every = s > 16.0f ? 5.0f : s > 8.0f ? 2.0f : 1.0f;
        for (float a = every; a < s - 0.2f; a += every) { vline (g, xAgo (a), r.getY(), r.getBottom(), edge().withAlpha (0.5f)); if (! brief()) label (g, juce::String (juce::roundToInt (a)) + " s ago", xAgo (a) + 3.0f, r.getBottom() - 13.0f, muted().withAlpha (0.75f), 9.5f, false, 54.0f); }
        const bool frozen = d.s != nullptr && d.meter (2) > 0.5f ? true : panel.p (5) > 0.5f;
        const float catchUp = panel.p (6), cx = xAgo (catchUp);
        if (frozen) { g.setColour (panel.warm (0.5f).withAlpha (0.14f)); g.fillRect (juce::jmax (r.getX(), cx), r.getY(), r.getRight() - juce::jmax (r.getX(), cx), r.getHeight()); }
        const float base = r.getBottom() - (brief() ? 1.0f : 16.0f), high = r.getHeight() - (brief() ? 5.0f : 34.0f), bw = juce::jmax (1.0f, r.getWidth() * slice / s - 0.7f);
        for (int a = 0; a < d.count() && (float) a * slice < s; ++a)
        {
            const float x = xAgo ((float) (a + 1) * slice), h = std::sqrt (juce::jlimit (0.0f, 1.0f, d.in (a))) * high;
            g.setColour (cool().withAlpha (0.75f)); g.fillRect (x, base - h, bw, h);
        }
        hline (g, base, r.getX(), r.getRight(), edge().brighter (0.2f));
        const float lag = d.meter (0), win = d.meter (1);
        if (d.s != nullptr && win > 0.0f && lag > 0.0f)
        {
            const float x0 = juce::jmax (r.getX(), xAgo (lag)), x1 = juce::jmin (r.getRight(), juce::jmax (x0 + 5.0f, xAgo (juce::jmax (0.0f, lag - win))));
            const float down = brief() ? 1.0f : 16.0f;
            const R w (x0, r.getY() + down, x1 - x0, base - r.getY() - down);
            g.setGradientFill (panel.across (w.getX(), w.getRight(), 0.4f)); g.fillRoundedRectangle (w, 4.0f);
            g.setColour (panel.warm (0.5f)); g.drawRoundedRectangle (w, 4.0f, 1.6f);
            if (! brief()) chip (g, "reading here: " + juce::String (lag, 1) + " s behind", juce::jlimit (r.getX() + 4.0f, r.getRight() - 230.0f, x0 - 4.0f), r.getY() - 2.0f, ink(), 11.0f);
        }
        else if (! brief()) label (g, "what came in" + dot() + "the window shows where it is being stretched", r.getX() + 2.0f, r.getY() - 2.0f, muted(), 10.5f, false, 330.0f);
        if (catchUp < s) { dashed (g, { cx, r.getY() + (brief() ? 0.0f : 14.0f) }, { cx, r.getBottom() }, ink().withAlpha (0.75f), 1.3f); if (! brief()) chip (g, "catch up " + juce::String (catchUp, 1) + " s", cx + 7.0f, r.getY() + 16.0f, ink()); handle (g, knob(), panel.warm (0.2f), near (panel.mousePos(), knob()), panel.grip()); }
        if (frozen) { if (brief()) chip (g, "FROZEN", r.getCentreX() - 22.0f, r.getCentreY() - 7.0f, ink(), 9.0f); else chip (g, "FROZEN: the last seconds go round", r.getCentreX() - 105.0f, r.getY() + 36.0f, ink(), 12.0f); }
        // what comes out
        const float ow = juce::jmax (1.0f, o.getWidth() * slice / s - 0.7f);
        for (int a = 0; a < d.count() && (float) a * slice < s; ++a)
        {
            const float x = xAgo ((float) (a + 1) * slice), h = std::sqrt (juce::jlimit (0.0f, 1.0f, d.out (a))) * o.getHeight();
            g.setColour (panel.warm (1.0f - (float) a * slice / s)); g.fillRect (x, o.getBottom() - h, ow, h);
        }
        if (! brief()) chip (g, "OUT", o.getX() + 3.0f, o.getY() - 1.0f, panel.warm (0.15f));
    }
    juce::Point<float> knob() const { return { xAgo (panel.p (6)), timeArea().getCentreY() + (brief() ? 0.0f : 8.0f) }; }
    std::vector<int> paramsAt (juce::Point<float> p0) override { return timeArea().expanded (6.0f).contains (p0) ? std::vector<int> { 6 } : std::vector<int>(); }
    void begin (juce::Point<float>) override { dragSpan = 0.0f; dragSpan = span(); }
    void drag (juce::Point<float> p0, bool) override { if (dragSpan > 0.0f) panel.change (6, (timeArea().getRight() - p0.x) / timeArea().getWidth() * dragSpan); }
    void wheel (juce::Point<float>, int step) override { panel.change (0, normToValue (panel.def (0), panel.norm (0) + 0.03f * (float) step)); }
    juce::String tip (juce::Point<float> p0) override { return paramsAt (p0).empty() ? juce::String ("The stretched sound that comes out.") : juce::String ("What came in, newest at the right. Drag the dashed line for Catch up; wheel: stretch."); }
    juce::String summary() override { return juce::String (panel.p (0), panel.p (0) < 10.0f ? 1 : 0) + "x longer" + dot() + "window " + juce::String (juce::roundToInt (panel.p (1))) + " ms" + (panel.p (5) > 0.5f ? dot() + "frozen" : juce::String()); }
    bool wantsExample() const override { return true; }
};
//==============================================================================
// DividedTime in a compact panel (the mixer has a front panel of its own: HalftimeUi.h): one loop, in above the middle line and out below it, the fades on top
struct HalfView : FxDisplay
{
    using FxDisplay::FxDisplay;
    int which = 5;
    R fades() const { return plot().withHeight (brief() ? 20.0f : 36.0f); }
    R wave() const  { return plot().withTrimmedTop (brief() ? 22.0f : 40.0f); }
    float fadeAt (float ph) const
    {
        const float fi = panel.p (5), fo = panel.p (6);
        float a = 1.0f;
        if (fi > 0.0f && ph < fi) { const float x = ph / fi; a = x * x * (3.0f - 2.0f * x); }
        if (fo > 0.0f && 1.0f - ph < fo) { const float x = juce::jmax (0.0f, (1.0f - ph) / fo); a *= x * x * (3.0f - 2.0f * x); }
        return a;
    }
    juce::Point<float> fadePoint (int side) const
    {
        const auto s = fades().reduced (5.0f, 0.0f);
        const float v = panel.p (5 + side);
        return { side == 0 ? s.getX() + v * s.getWidth() : s.getRight() - v * s.getWidth(), s.getY() + 5.0f };
    }
    void paint (juce::Graphics& g, const FxData&) override
    {
        const auto w = wave(), s = fades();
        const float loop = juce::jmax (0.125f, panel.p (0)), mid = w.getCentreY(), half = w.getHeight() * 0.5f - 1.0f;
        const bool powered = panel.p (11) > 0.5f;
        const float step = loop <= 1.0f ? loop / 4.0f : loop <= 8.0f ? 1.0f : 4.0f;
        for (float b = step; b < loop - 0.001f; b += step) vline (g, w.getX() + w.getWidth() * b / loop, w.getY(), w.getBottom(), edge().withAlpha (std::abs (std::fmod (b + 0.001f, 4.0f)) < 0.01f ? 1.0f : 0.55f));
        // the sound: from the effect while it plays, else a drawn drum pattern with the settings worked out on it
        constexpr int N = HalfScope::kBins;
        float in[N] {}, out[N] {};
        float head = -1.0f, from = -1.0f;
        const HalfScope* sc = panel.halfScope ? panel.halfScope() : nullptr;
        if (panel.showsSound() && sc != nullptr)
        {
            for (int i = 0; i < N; ++i) { in[i] = sc->in[i].load (std::memory_order_relaxed); out[i] = sc->out[i].load (std::memory_order_relaxed); }
            head = sc->phase.load (std::memory_order_relaxed); from = sc->source.load (std::memory_order_relaxed);
        }
        else
        {
            auto demo = [loop] (float ph)
            {
                const float b = ph * loop;
                const float kick = std::exp (-std::fmod (b, 2.0f) * 3.2f), snare = 0.72f * std::exp (-std::fmod (b + 1.0f, 2.0f) * 4.5f), hat = 0.36f * std::exp (-std::fmod (b, 0.5f) * 13.0f);
                return juce::jmax (kick, snare, hat) * (0.8f + 0.2f * std::sin (b * 97.0f) * std::sin (b * 41.0f + ph * 300.0f));
            };
            const float speed = panel.p (1), ramp = panel.p (2);
            float src = 0.0f;
            for (int i = 0; i < N; ++i)
            {
                const float ph = ((float) i + 0.5f) / (float) N;
                const float sm = ramp > 0.0f ? juce::jmin (1.0f, ph / ramp) : 1.0f;
                const float amount = powered && panel.on() ? panel.p (4) * fadeAt (ph) : 0.0f;
                in[i] = demo (ph);
                out[i] = in[i] * (1.0f - amount) + demo (src) * amount;
                src += (1.0f - (1.0f - speed) * sm * sm * (3.0f - 2.0f * sm)) / (float) N;
            }
        }
        const int together = brief() ? 2 : 1;   // (a narrow picture: two bins in one bar)
        const float bw = w.getWidth() / (float) (N / together);
        for (int i = 0; i < N / together; ++i)
        {
            float a = 0.0f, b = 0.0f;
            for (int k = 0; k < together; ++k) { a = juce::jmax (a, in[i * together + k]); b = juce::jmax (b, out[i * together + k]); }
            const float x = w.getX() + bw * (float) i, t = (float) i / (float) (N / together - 1);
            const bool played = head < 0.0f || t <= head;
            const float hi = std::sqrt (juce::jlimit (0.0f, 1.0f, a)) * half, ho = std::sqrt (juce::jlimit (0.0f, 1.0f, b)) * half;
            g.setColour (cool().withAlpha (played ? 0.85f : 0.35f)); g.fillRect (x, mid - 0.5f - hi, juce::jmax (1.0f, bw - 0.6f), hi);
            g.setColour (panel.warm (t).withAlpha (played ? 1.0f : 0.4f)); g.fillRect (x, mid + 0.5f, juce::jmax (1.0f, bw - 0.6f), ho);
        }
        hline (g, mid, w.getX(), w.getRight(), edge().brighter (0.25f));
        if (head >= 0.0f)
        {
            vline (g, w.getX() + w.getWidth() * head, w.getY(), w.getBottom(), ink(), 1.4f);
            if (powered && from >= 0.0f) dashed (g, { w.getX() + w.getWidth() * from, w.getY() }, { w.getX() + w.getWidth() * from, mid }, panel.warm (from), 1.2f);
        }
        // how much of the effect there is along the loop, with a grip at the end of each fade
        const float top = s.getY() + 5.0f, low = s.getBottom();
        const auto inner = s.reduced (5.0f, 0.0f);
        juce::Path env; env.startNewSubPath (inner.getX(), low - (low - top) * fadeAt (0.0f));
        for (int i = 1; i <= 120; ++i) { const float t = (float) i / 120.0f; env.lineTo (inner.getX() + inner.getWidth() * t, low - (low - top) * fadeAt (t)); }
        juce::Path area (env); area.lineTo (inner.getRight(), low); area.lineTo (inner.getX(), low); area.closeSubPath();
        g.setGradientFill (panel.across (inner.getX(), inner.getRight(), 0.17f)); g.fillPath (area);
        g.setGradientFill (panel.across (inner.getX(), inner.getRight())); g.strokePath (env, juce::PathStrokeType (1.4f));
        for (int side = 0; side < 2; ++side) handle (g, fadePoint (side), panel.warm (side == 0 ? 0.1f : 0.9f), near (panel.mousePos(), fadePoint (side)), panel.grip());
    }
    std::vector<int> paramsAt (juce::Point<float> at) override
    {
        if (! fades().expanded (6.0f, 4.0f).contains (at)) return {};
        const float a = std::abs (at.x - fadePoint (0).x), b = std::abs (at.x - fadePoint (1).x);
        return { a < b || (a == b && at.x < fades().getCentreX()) ? 5 : 6 };
    }
    void begin (juce::Point<float> at) override { const auto v = paramsAt (at); which = v.empty() ? 5 : v[0]; }
    void drag (juce::Point<float> at, bool) override
    {
        const auto s = fades().reduced (5.0f, 0.0f);
        const float x = juce::jlimit (0.0f, 1.0f, (at.x - s.getX()) / s.getWidth());
        panel.change (which, which == 5 ? x : 1.0f - x);
    }
    void wheel (juce::Point<float>, int step) override { panel.change (0, halfLoopBeats (FxPanel::loopIndex (panel.p (0)) + step)); }
    juce::String tip (juce::Point<float> at) override { return paramsAt (at).empty() ? juce::String ("One loop: what comes in above the line, the slowed sound below it. Wheel: the length of the loop.") : juce::String ("Drag a grip: how gently the effect comes in or fades out in every loop."); }
    juce::String summary() override
    {
        const float f = 1.0f / juce::jmax (0.25f, panel.p (1));
        const int li = FxPanel::loopIndex (panel.p (0));
        return (std::abs (f - std::round (f)) < 0.01f ? juce::String (juce::roundToInt (f)) : juce::String (f, 1)) + "x slower" + dot() + "loop " + halfLoopName (li) + (li > 5 ? " bars" : " bar") + (panel.p (11) > 0.5f ? juce::String() : dot() + "power off");
    }
    bool drawsExample() const override { return true; }
};

//==============================================================================
// Spectral (0.3.260): the spectrum taken apart. The noise, the harmonics and the fundamental in their colours, what came in as a line over them, the
// harmonics of the pitch that was found as lines (drag one up or down: the fundamental, the odd or the even ones; anywhere else: the noise), and the
// partials the generator adds.
struct SpectralView : FxDisplay
{
    using FxDisplay::FxDisplay;
    static constexpr float kBot = -90.0f, kTop = 0.0f;
    float pitch = 0.0f;     // the pitch drawn last (Hz, 0 = none)
    int grabbed = -1;
    float startV = 0.0f, startY = 0.0f;
    juce::Colour col (int part) const { return panel.on() ? partColour (part) : panel.warm (0.4f); }
    float xOf (float band, R r) const { return logX (spectral::bandHz (band), r); }
    juce::Path line (const FxData& d, int c, R r, bool closed) const
    {
        juce::Path p;
        for (int b = 0; b < spectral::kBands; ++b)
        {
            const float x = xOf ((float) b + 0.5f, r), y = yDb (d.s->spec[c][b].load (std::memory_order_relaxed), r, kBot, kTop);
            if (b == 0) { if (closed) { p.startNewSubPath (r.getX(), r.getBottom()); p.lineTo (r.getX(), y); p.lineTo (x, y); } else p.startNewSubPath (r.getX(), y); }
            else p.lineTo (x, y);
        }
        if (closed) { p.lineTo (r.getRight(), r.getBottom()); p.closeSubPath(); }
        return p;
    }
    void paint (juce::Graphics& g, const FxData& d) override
    {
        using namespace spectral;
        const auto r = plot();
        freqGrid (g, r, ! brief()); dbGrid (g, r, kBot, kTop, brief() ? 45.0f : 15.0f, false, ! brief());
        pitch = d.s != nullptr ? d.meter (0) : 0.0f;
        if (d.s != nullptr)
        {
            for (int c : { 3, 2, 1 })   // noise, harmonics, fundamental
            {
                g.setColour (col (c - 1).withAlpha (0.42f)); g.fillPath (line (d, c, r, true));
                g.setColour (col (c - 1)); g.strokePath (line (d, c, r, false), juce::PathStrokeType (1.3f));
            }
            g.setColour (ink().withAlpha (0.45f)); g.strokePath (line (d, 0, r, false), juce::PathStrokeType (1.0f));
        }
        const bool genOn = panel.p (pGenOn) > 0.5f;
        if (pitch > 0.0f)
        {
            for (int m = 1; m * pitch < 20000.0f && m <= kMaxHarm; ++m)
            {
                const float x = logX (m * pitch, r);
                if (x > r.getRight() || (m > 1 && x - logX ((m - 1) * pitch, r) < 5.0f)) break;   // (where the lines would run together: no more)
                const bool hot = grabbed >= 0 ? grabbed == (m == 1 ? pFund : m % 2 == 1 ? pOdd : pEven) : std::abs (panel.mousePos().x - x) < 6.0f && r.contains (panel.mousePos());
                const juce::Colour c = m == 1 ? col (0) : col (1).withAlpha (m % 2 == 1 ? 0.75f : 0.45f);
                if (m % 2 == 0) dashed (g, { x, r.getY() + 16.0f }, { x, r.getBottom() }, c, hot ? 2.0f : 1.0f);
                else vline (g, x, r.getY() + 16.0f, r.getBottom(), c, hot ? 2.2f : (m == 1 ? 1.6f : 1.0f));
                if (m <= 9 && ! brief()) label (g, m == 1 ? juce::String ("F") : juce::String (m), x, r.getY() + 2.0f, c.withAlpha (1.0f), 10.0f, true, 20.0f, juce::Justification::centred);
            }
            if (genOn)   // the partials the generator adds: higher bars are louder
            {
                const int parts = juce::jlimit (1, 32, juce::roundToInt (panel.p (pGenParts)));
                float w[32]; partialWeights (panel.p (pGenOddEven), panel.p (pGenDecay), parts, w);
                const float amt = panel.p (pGenAmt);
                auto bar = [&] (float f, float a)
                {
                    if (a <= 0.001f || f < 20.0f || f > 20000.0f) return;
                    const float x = logX (f, r), h = (r.getHeight() - 20.0f) * juce::jlimit (0.0f, 1.0f, (20.0f * std::log10 (a) + 40.0f) / 40.0f);
                    g.setColour (col (3)); g.fillRoundedRectangle (x - 2.0f, r.getBottom() - h, 4.0f, h, 2.0f);
                };
                for (int i = 0; i < parts; ++i) bar ((float) (i + 2) * pitch, amt * w[i]);
                bar (pitch * 0.5f, panel.p (pGenSub));
                bar (pitch, panel.p (pGenFund));
            }
        }
        // what was found
        if (! brief())
        {
            const float x = r.getX() + 6.0f, y = r.getY() + 18.0f;
            const int mode = juce::roundToInt (panel.p (pPitch));
            juce::String what = pitch > 0.0f ? valueText (panel.def (pNote), 69.0f + 12.0f * std::log2 (pitch / 440.0f)) + "  " + hz (pitch) : juce::String ("no pitch");
            what = (mode == 1 ? "Manual: " : mode == 2 ? "MIDI: " : "Pitch: ") + what;
            if (d.s != nullptr && mode == 0 && pitch > 0.0f) what << "  (" << juce::roundToInt (d.meter (5) * 100.0f) << " % sure)";
            chip (g, what, x, y, ink(), 10.5f, true);
            float lx = x;
            const char* names[] = { "fundamental", "harmonics", "noise", "generator" };
            for (int k = 0; k < (genOn ? 4 : 3); ++k)
            {
                chip (g, names[k], lx, y + 18.0f, col (k), 10.0f, true);
                lx += juce::GlyphArrangement::getStringWidth (uiFont (10.0f, true), names[k]) + 18.0f;
            }
            if (d.s != nullptr && panel.p (pAuto) > 0.5f) chip (g, "auto " + juce::String (d.meter (6), 1) + " dB", lx, y + 18.0f, muted(), 10.0f, true);
        }
    }
    // the harmonic line nearest to a place (its number), 0 = none near
    int harmonicAt (juce::Point<float> at) const
    {
        if (pitch <= 0.0f) return 0;
        const auto r = plot();
        int best = 0; float dist = 9.0f;
        for (int m = 1; m * pitch < 20000.0f && m <= spectral::kMaxHarm; ++m) { const float dx = std::abs (logX (m * pitch, r) - at.x); if (dx < dist) { dist = dx; best = m; } }
        return best;
    }
    std::vector<int> paramsAt (juce::Point<float> at) override
    {
        const int m = harmonicAt (at);
        return { m == 0 ? spectral::pNoise : m == 1 ? spectral::pFund : m % 2 == 1 ? spectral::pOdd : spectral::pEven };
    }
    void begin (juce::Point<float> at) override { grabbed = paramsAt (at)[0]; startV = panel.p (grabbed); startY = at.y; }
    void drag (juce::Point<float> at, bool fine) override
    {
        if (grabbed < 0) return;
        panel.change (grabbed, startV + (startY - at.y) * (fine ? 0.1f : 0.4f));
    }
    void wheel (juce::Point<float> at, int step) override { const int k = paramsAt (at)[0]; panel.change (k, panel.p (k) + (float) step); }
    juce::String tip (juce::Point<float> at) override
    {
        const int m = harmonicAt (at);
        const juce::String what = m == 0 ? "the noise between the harmonics" : m == 1 ? "the fundamental" : m % 2 == 1 ? "the odd harmonics" : "the even harmonics";
        return "Drag up or down (or the wheel): " + what + ". The lines are the harmonics of the pitch that was found; F is the fundamental, dashed lines are the even ones.";
    }
    juce::String summary() override
    {
        using namespace spectral;
        auto db = [this] (int k) { return valueText (panel.def (k), panel.p (k)); };
        juce::String s = "Fund " + db (pFund) + dot() + "Harm " + db (pHarm) + dot() + "Noise " + db (pNoise);
        if (panel.p (pGenOn) > 0.5f) s << dot() << "Gen " << juce::roundToInt (panel.p (pGenAmt) * 100.0f) << " %";
        return s;
    }
    bool wantsExample() const override { return true; }
};

// an empty slot of a synth: the panel draws it
struct EmptyView : FxDisplay
{
    using FxDisplay::FxDisplay;
    void paint (juce::Graphics&, const FxData&) override {}
    bool wantsSound() const override { return false; }
};
} // namespace fxview

inline std::unique_ptr<FxDisplay> makeFxDisplay (int type, FxPanel& p)
{
    using namespace fxview;
    switch (type)
    {
        case 0:  return std::make_unique<EmptyView> (p);
        case kFxHalftime: return std::make_unique<HalfView> (p);
        case 1:  return std::make_unique<FilterView> (p);
        case 2:  return std::make_unique<DelayView> (p);
        case 3:  return std::make_unique<ReverbView> (p);
        case 4:  return std::make_unique<ChorusView> (p);
        case 5:  return std::make_unique<DistortView> (p);
        case 6:  return std::make_unique<CompressView> (p);
        case 8:  return std::make_unique<LimiterView> (p);
        case 9:  return std::make_unique<PhaserView> (p);
        case 10: return std::make_unique<FlangerView> (p);
        case 11: return std::make_unique<GateView> (p);
        case 12: return std::make_unique<MultiView> (p);
        case 13: return std::make_unique<ConvView> (p);
        case kFxSpectral: return std::make_unique<SpectralView> (p);
        default: return std::make_unique<StretchView> (p);
    }
}
} // namespace tk
