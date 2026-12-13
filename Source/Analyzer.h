#pragma once
#include "Engine.h"
#include "Effects.h"
#include "Look.h"
#include <cmath>
#include <map>

namespace tk
{
// Small radix-2 FFT (2048 points) with a Hann window; gives band levels in dB (full scale sine = 0 dB).
class SpectrumFft
{
public:
    static constexpr int N = 2048, kBands = 40;
    static constexpr float kLo = 25.0f, kHi = 19000.0f;

    SpectrumFft()
    {
        for (int i = 0; i < N; ++i) win[i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) N);
        for (int i = 0; i < N / 2; ++i)
        {
            const float a = -2.0f * juce::MathConstants<float>::pi * (float) i / (float) N;
            tw[i] = { std::cos (a), std::sin (a) };
        }
        for (int i = 0; i < N; ++i) // bit reversal
        {
            int r = 0;
            for (int b = 0; b < 11; ++b) if (i & (1 << b)) r |= 1 << (10 - b);
            rev[i] = r;
        }
    }

    static float bandEdge (int b) { return table().edge[juce::jlimit (0, kBands, b)]; }
    static float bandCentre (int b) { return table().centre[juce::jlimit (0, kBands - 1, b)]; }

    // in: N samples. mag[N/2]: amplitude per bin. bands[kBands]: level of every log-spaced band in dB.
    void analyse (const float* in, double sampleRate, float* bandsDb)
    {
        for (int i = 0; i < N; ++i) { const auto j = rev[i]; re[j] = in[i] * win[i]; im[j] = 0.0f; }
        for (int len = 2; len <= N; len <<= 1)
        {
            const int half = len / 2, step = N / len;
            for (int s = 0; s < N; s += len)
                for (int k = 0; k < half; ++k)
                {
                    const float wr = tw[k * step].r, wi = tw[k * step].i;
                    const int a = s + k, b = a + half;
                    const float tr = re[b] * wr - im[b] * wi, ti = re[b] * wi + im[b] * wr;
                    re[b] = re[a] - tr; im[b] = im[a] - ti;
                    re[a] += tr; im[a] += ti;
                }
        }
        if (sampleRate != rangeRate)   // the bins of every band only depend on the sample rate
        {
            rangeRate = sampleRate;
            const float binHz = (float) sampleRate / (float) N;
            for (int b = 0; b < kBands; ++b)
            {
                k0[b] = juce::jmax (1, (int) std::floor (bandEdge (b) / binHz));
                k1[b] = juce::jmax (k0[b], juce::jmin (N / 2 - 1, (int) std::ceil (bandEdge (b + 1) / binHz)));
            }
        }
        const double scale = 0.5 / ((N * 0.25) * (N * 0.25)); // Hann: coherent gain 0.5, one-sided x2; sine power = amp^2 / 2
        for (int b = 0; b < kBands; ++b)
        {
            double p = 0.0;
            for (int k = k0[b]; k <= k1[b]; ++k) p += (double) re[k] * re[k] + (double) im[k] * im[k];
            bandsDb[b] = (float) (10.0 * std::log10 (p * scale + 1.0e-12));
        }
    }

private:
    struct C { float r, i; };
    struct Table
    {
        float edge[kBands + 1], centre[kBands];
        Table()
        {
            for (int b = 0; b <= kBands; ++b) edge[b] = kLo * std::pow (kHi / kLo, (float) b / (float) kBands);
            for (int b = 0; b < kBands; ++b) centre[b] = std::sqrt (edge[b] * edge[b + 1]);
        }
    };
    static const Table& table() { static const Table t; return t; }
    float win[N], re[N], im[N];
    C tw[N / 2];
    int rev[N], k0[kBands] = {}, k1[kBands] = {};
    double rangeRate = 0.0;
};

// Timestamped history of what the mix assistant heard: one entry per stretch of the song in which a problem was present.
// Positions are absolute rows in the song (rows of all earlier order entries + the row), so the window can show them as a time
// and as order / row, and can jump back to them.
struct MixLogEntry
{
    juce::String key, text;   // key: what the problem is, without the numbers that change while it lasts
    int severity = 1;
    int pos0 = 0, pos1 = 0;
    bool open = false;        // still being heard
    juce::String done;        // the fix that was applied for it, if any
    int fixLevel = 0;         // which "Undo fix" step takes that fix back (0: none)
    int misses = 0;
};
struct MixLog
{
    struct Seen { juce::String key, text; int severity; };
    static constexpr int kJoinRows = 8, kMissesToClose = 3, kMaxEntries = 400;
    std::vector<MixLogEntry> entries;   // sorted by where they start
    int lastPos = -1;

    void clear() { entries.clear(); lastPos = -1; }
    bool closeAll()
    {
        bool changed = false;
        for (auto& e : entries) if (e.open) { e.open = false; changed = true; }
        return changed;
    }
    // One analysis pass at song position `pos`. A new problem is back-dated by `backRows` (the analysis works on averages over a
    // second or two, so it notices things late). Returns true when the list changed.
    bool update (const std::vector<Seen>& seen, int pos, int backRows = 0)
    {
        bool changed = false;
        if (pos < lastPos) changed = closeAll();   // looped or jumped back: what was open ended there
        lastPos = pos;
        for (auto& e : entries) if (e.open) ++e.misses;
        for (const auto& s : seen)
        {
            MixLogEntry* hit = nullptr;
            for (auto& e : entries) if (e.open && e.key == s.key) { hit = &e; break; }
            if (hit == nullptr)   // the same problem at the same place on an earlier pass (or a moment ago): continue that entry
                for (auto& e : entries)
                    if (! e.open && e.key == s.key && pos >= e.pos0 - kJoinRows && pos <= e.pos1 + kJoinRows) { hit = &e; e.open = true; changed = true; break; }
            if (hit != nullptr)
            {
                hit->misses = 0;
                if (hit->text != s.text) { hit->text = s.text; changed = true; }
                hit->severity = juce::jmax (hit->severity, s.severity);
                if (pos > hit->pos1) { hit->pos1 = pos; changed = true; }
                if (pos < hit->pos0) { hit->pos0 = pos; changed = true; }
                continue;
            }
            MixLogEntry e;
            e.key = s.key; e.text = s.text; e.severity = s.severity; e.open = true;
            e.pos0 = juce::jmax (0, pos - juce::jmax (0, backRows)); e.pos1 = pos;
            auto at = std::upper_bound (entries.begin(), entries.end(), e, [] (const MixLogEntry& a, const MixLogEntry& b) { return a.pos0 < b.pos0; });
            entries.insert (at, std::move (e));
            changed = true;
        }
        for (auto& e : entries) if (e.open && e.misses >= kMissesToClose) { e.open = false; changed = true; }
        while ((int) entries.size() > kMaxEntries)
        {
            auto it = std::find_if (entries.begin(), entries.end(), [] (const MixLogEntry& e) { return ! e.open; });
            if (it == entries.end()) break;
            entries.erase (it);
        }
        return changed;
    }
};

// The small mix moves the assistant makes, and the tonal balance it measures against; free of the UI so they can be tested.
struct MixFix
{
    // Nudge one band of the track EQ (0 low shelf, 1 peak, 2 high shelf). A band that is not in use yet is first moved to `hz`
    // (and, for the peak, given the width `q`); a band the user already set up keeps its place and only changes its gain.
    static void eq (Track& tr, int band, float hz, float db, float q = 0.0f)
    {
        static const float lo[3] = { 30.0f, 100.0f, 2000.0f }, hi[3] = { 400.0f, 8000.0f, 18000.0f };
        if (std::abs (tr.eqGain[band]) < 0.05f)
        {
            tr.eqFreq[band] = juce::jlimit (lo[band], hi[band], hz);
            if (band == 1 && q > 0.0f && std::abs (tr.eqGain[1]) < 0.05f) tr.eqQ = juce::jlimit (0.2f, 8.0f, q);
        }
        tr.eqGain[band] = juce::jlimit (-12.0f, 12.0f, tr.eqGain[band] + db);
        tr.eqOn = true;
    }
    static void narrow (Song& s, float k) { for (int t = 0; t < s.numTracks; ++t) s.tracks[t].pan *= k; }
    // the mix leans to one side: pull the tracks panned to that side towards the centre
    static void unlean (Song& s, bool left, float k)
    {
        for (int t = 0; t < s.numTracks; ++t)
            if (left ? s.tracks[t].pan < 0.0f : s.tracks[t].pan > 0.0f) s.tracks[t].pan *= k;
    }
    // Tonal balance of a typical finished mix, in dB relative to its own average (long-term spectrum per band: full lows,
    // falling steadily towards the highs).
    static float reference (float hz)
    {
        static const float f[10] = { 31.0f, 63.0f, 125.0f, 250.0f, 500.0f, 1000.0f, 2000.0f, 4000.0f, 8000.0f, 16000.0f };
        static const float d[10] = { 3.0f, 6.0f, 5.0f, 2.0f, 0.0f, -1.5f, -4.0f, -7.0f, -11.0f, -18.0f };
        if (hz <= f[0]) return d[0] - 6.0f * std::log2 (f[0] / juce::jmax (10.0f, hz));
        for (int i = 1; i < 10; ++i)
            if (hz <= f[i]) return d[i - 1] + (d[i] - d[i - 1]) * std::log2 (hz / f[i - 1]);
        return d[9] - 12.0f * std::log2 (hz / f[9]);
    }
};

// Mix analyser: live spectrum of the master (and, optionally, one track) plus a mix assistant that spots tracks fighting for the
// same frequencies, an unbalanced master, or clipping, and offers one-click fixes (high-pass, sidechain duck, pan apart, ...).
class MixAnalyser : public juce::Component, private juce::Timer, private juce::ListBoxModel
{
public:
    std::function<void()> onChanged; // the song was changed by a suggestion (refresh the mixer)

    // The timeline outlives the window (it is created anew every time it opens); it belongs to one song.
    static MixLog& log() { static MixLog l; return l; }
    static void setSongId (const juce::String& id)
    {
        static juce::String current;
        if (id != current) { current = id; log().clear(); }
    }

    MixAnalyser (Song& s, Engine& e) : song (s), engine (e)
    {
        const auto th = Config::get().theme();
        timeline.setModel (this);
        timeline.setRowHeight (22);
        timeline.setColour (juce::ListBox::backgroundColourId, th.panel.withAlpha (0.6f));
        addAndMakeVisible (timeline);
        copyBtn.setButtonText ("Copy list");
        copyBtn.setTooltip ("Copy the timeline as text, for example to paste it into the song notes");
        copyBtn.onClick = [this] { juce::SystemClipboard::copyTextToClipboard (timelineAsText()); };
        addAndMakeVisible (copyBtn);
        clearBtn.setButtonText ("Clear");
        clearBtn.onClick = [this] { log().clear(); refreshTimeline(); };
        addAndMakeVisible (clearBtn);
        log().closeAll();
        autoBtn.setButtonText ("Auto-fix all");
        autoBtn.setTooltip ("Let the assistant carry out its own advice: applies the first (recommended) fix of every suggestion in the list");
        autoBtn.onClick = [this] { autoFixAll(); };
        autoBtn.setEnabled (false);
        addAndMakeVisible (autoBtn);
        undoBtn.setButtonText ("Undo fix");
        undoBtn.setTooltip ("Put the mix back as it was before the last fix");
        undoBtn.onClick = [this] { undoFix(); };
        undoBtn.setEnabled (false);
        addAndMakeVisible (undoBtn);
        overlayBox.onChange = [this] { overlay = overlayBox.getSelectedId() - 2; };
        addAndMakeVisible (overlayBox);
        overlayLbl.setText ("Compare with track:", juce::dontSendNotification);
        addAndMakeVisible (overlayLbl);
        for (auto& v : master) v = -120.0f;
        for (auto& v : peakHold) v = -120.0f;
        for (auto& v : avgSide) v = -120.0f;
        for (auto& tr : avg) for (auto& v : tr) v = -120.0f;
        rebuildOverlay();
        startTimerHz (30);
        setSize (920, 920);
    }
    ~MixAnalyser() override { log().closeAll(); }

    juce::String fixStatus() const { return status; }
    bool undoLastFix() { const bool can = ! undoStack.empty(); undoFix(); return can; }

    // Applies the recommended (first) fix of every suggestion in the list; returns how many were applied.
    // One press changes a track only once: a second suggestion about the same track waits until the first change has been
    // heard (it stays in the list, and usually goes away by itself).
    int autoFixAll()
    {
        std::vector<Finding> rest;
        juce::StringArray what;
        std::vector<int> touched;
        bool snapped = false; int waiting = 0;
        auto all = std::move (findings);
        findings.clear();
        for (auto& f : all)
        {
            if (f.buttons.empty()) { rest.push_back (std::move (f)); continue; }
            const MixState before = capture();
            f.buttons[0].run();
            bool clash = false;
            const auto now = changedSince (before);
            for (int t : now) clash = clash || std::find (touched.begin(), touched.end(), t) != touched.end();
            if (clash) { restore (before); ++waiting; rest.push_back (std::move (f)); continue; }
            touched.insert (touched.end(), now.begin(), now.end());
            if (! snapped) { pushUndo (MixState (before)); snapped = true; }
            noteFixed (f.key, f.buttons[0].label);
            what.add (f.buttons[0].label);
        }
        findings = std::move (rest);
        status = what.isEmpty() ? juce::String ("Nothing in the list can be fixed automatically right now.")
                                : "Done: " + what.joinIntoString (";  ") + (waiting > 0 ? "   (" + juce::String (waiting) + " more about the same tracks: listen first)" : juce::String());
        if (waiting > 0) notifyChanged();
        refreshTimeline();
        afterFix();
        return what.size();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        auto top = r.removeFromTop (26);
        overlayLbl.setBounds (top.removeFromLeft (130)); overlayBox.setBounds (top.removeFromLeft (230));
        r.removeFromTop (6);
        spectrum = r.removeFromTop (juce::jmax (180, r.getHeight() * 30 / 100));
        r.removeFromTop (8);
        stats = r.removeFromTop (50);
        r.removeFromTop (10);
        assistant = r.removeFromTop (juce::jmin (28 + kLiveRows * 50, r.getHeight() * 58 / 100));
        autoBtn.setBounds (assistant.getRight() - 110, assistant.getY(), 110, 22);
        undoBtn.setBounds (assistant.getRight() - 110 - 6 - 84, assistant.getY(), 84, 22);
        r.removeFromTop (8);
        timelineHead = r.removeFromTop (24);
        auto head = timelineHead;
        clearBtn.setBounds (head.removeFromRight (70));
        head.removeFromRight (6);
        copyBtn.setBounds (head.removeFromRight (90));
        r.removeFromTop (4);
        timeline.setBounds (r);
        for (int b = 0; b < kB; ++b) bandX[b] = xForFreq (SpectrumFft::bandCentre (b));
        layoutFindings();
    }

    void paint (juce::Graphics& g) override
    {
        const auto th = Config::get().theme();
        g.fillAll (th.card);
        drawSpectrum (g, th);
        drawStats (g, th);
        // assistant
        g.setColour (th.text);
        g.setFont (uiFont (14.0f, true));
        g.drawText ("Mix assistant", assistant.getX(), assistant.getY(), 110, 22, juce::Justification::centredLeft);
        g.setColour (th.textDim);
        g.setFont (uiFont (11.5f));
        g.drawText (status.isNotEmpty() ? status : juce::String ("the first button of a suggestion is the recommended fix"),
                    assistant.withHeight (22).withTrimmedLeft (114).withTrimmedRight (210), juce::Justification::centredLeft, true);
        g.setColour (th.text);
        g.setFont (uiFont (12.0f));
        if (findings.empty())
        {
            g.setColour (th.textDim);
            g.drawFittedText (engine.isPlaying() ? "Listening... no problems found in the last few seconds. Suggestions appear here when tracks fight for the same frequencies, the master is unbalanced or it clips."
                                                 : "Press play. The assistant listens to the mix while it plays and suggests fixes.",
                              assistant.withTrimmedTop (28), juce::Justification::topLeft, 3);
        }
        g.setColour (th.text);
        g.setFont (uiFont (14.0f, true));
        g.drawText ("Timeline", timelineHead.getX(), timelineHead.getY(), 80, timelineHead.getHeight(), juce::Justification::centredLeft);
        g.setColour (th.textDim);
        g.setFont (uiFont (11.5f));
        g.drawText (log().entries.empty() ? "everything the assistant hears while the song plays is kept here with its place in the song"
                                          : juce::String ((int) log().entries.size()) + " noted - where in the song each problem was heard. Double-click a row to play from there.",
                    timelineHead.withTrimmedLeft (84).withTrimmedRight (176), juce::Justification::centredLeft, true);
        g.setFont (uiFont (12.0f));
        for (size_t i = 0; i < findings.size() && (int) i < liveRows(); ++i)
        {
            const auto r = rowRect ((int) i);
            g.setColour (th.panel.withAlpha (0.6f));
            tk::sqFill (g, r.toFloat(), 8.0f);
            g.setColour (findings[i].severity > 1 ? th.danger : th.accent2);
            tk::sqFill (g, r.getX() + 4.0f, r.getY() + 6.0f, 3.0f, r.getHeight() - 12.0f, 1.5f);
            g.setColour (th.text);
            g.drawFittedText (findings[i].text, r.reduced (14, 4).withTrimmedRight (findings[i].buttons.size() * 150), juce::Justification::centredLeft, 3);
        }
    }

private:
    static constexpr int kB = SpectrumFft::kBands;
    struct Action { juce::String label; std::function<void()> run; };
    struct Finding { juce::String text; int severity = 1; std::vector<Action> buttons; juce::String key; };
    static constexpr int kLiveRows = 5;

    juce::Rectangle<int> rowRect (int i) const { return { assistant.getX(), assistant.getY() + 28 + i * 50, assistant.getWidth(), 46 }; }

    void rebuildOverlay()
    {
        overlayBox.clear (juce::dontSendNotification);
        overlayBox.addItem ("None", 1);
        for (int t = 0; t < song.numTracks; ++t)
            if (! song.tracks[t].joined) overlayBox.addItem (trackLabel (t), t + 2);
        overlayBox.setSelectedId (1, juce::dontSendNotification);
        overlay = -1;
    }

    juce::String trackLabel (int t) const
    {
        const auto& tr = song.tracks[t];
        return juce::String::formatted ("%02d ", t) + (tr.name.isNotEmpty() ? tr.name : juce::String ("Track"));
    }

    float xForFreq (float f) const
    {
        return (float) spectrum.getX() + (float) spectrum.getWidth() * std::log (f / 20.0f) / std::log (20000.0f / 20.0f);
    }
    float yForDb (float db) const { return (float) spectrum.getBottom() - (float) spectrum.getHeight() * juce::jlimit (0.0f, 1.0f, (db + 90.0f) / 90.0f); }

    void drawSpectrum (juce::Graphics& g, const Theme& th)
    {
        // the background, grid and axis labels never change while the window keeps its size: draw them once into an image
        {
            const float sc = juce::jlimit (1.0f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
            const juce::uint32 key = th.patBg.getARGB() ^ (th.grid.getARGB() * 31u) ^ (th.textDim.getARGB() * 131u);
            if (gridImg.isNull() || gridFor != spectrum || gridScale != sc || gridKey != key)
            {
                gridFor = spectrum; gridScale = sc; gridKey = key;
                gridImg = juce::Image (juce::Image::ARGB, juce::jmax (1, juce::roundToInt (spectrum.getWidth() * sc)), juce::jmax (1, juce::roundToInt (spectrum.getHeight() * sc)), true);
                juce::Graphics ig (gridImg);
                ig.addTransform (juce::AffineTransform::scale (sc));
                ig.setOrigin (-spectrum.getX(), -spectrum.getY());
                ig.setColour (th.patBg);
                tk::sqFill (ig, spectrum.toFloat(), 8.0f);
                ig.setFont (uiFont (10.0f));
                for (int db = -80; db <= -10; db += 10)
                {
                    ig.setColour (th.grid);
                    ig.drawHorizontalLine ((int) yForDb ((float) db), (float) spectrum.getX(), (float) spectrum.getRight());
                    ig.setColour (th.textDim);
                    ig.drawText (juce::String (db), spectrum.getX() + 3, (int) yForDb ((float) db) - 10, 30, 10, juce::Justification::left);
                }
                for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
                {
                    const int x = (int) xForFreq (f);
                    ig.setColour (th.grid);
                    ig.drawVerticalLine (x, (float) spectrum.getY(), (float) spectrum.getBottom());
                    ig.setColour (th.textDim);
                    ig.drawText (f >= 1000.0f ? juce::String (f / 1000.0f, 0) + "k" : juce::String ((int) f), x + 2, spectrum.getBottom() - 13, 34, 12, juce::Justification::left);
                }
            }
            g.drawImage (gridImg, spectrum.toFloat());
        }
        auto curve = [&] (const float* db, juce::Colour c, bool fill, float alpha)
        {
            juce::Path p;
            p.preallocateSpace (3 * kB + 12);
            p.startNewSubPath ((float) spectrum.getX(), (float) spectrum.getBottom());
            for (int b = 0; b < kB; ++b)
                p.lineTo (bandX[b], yForDb (db[b]));
            p.lineTo ((float) spectrum.getRight(), (float) spectrum.getBottom());
            p.closeSubPath();
            if (fill) { g.setColour (c.withAlpha (alpha)); g.fillPath (p); }
            g.setColour (c);
            g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved));
        };
        g.saveState();
        g.reduceClipRegion (spectrum);
        curve (master, th.accent2, true, 0.28f);
        if (overlay >= 0 && overlay < kMaxTracks) curve (live[overlay], th.accent, false, 0.0f);
        g.setColour (th.text.withAlpha (0.35f));
        for (int b = 0; b < kB; ++b) g.fillRect (bandX[b] - 1.0f, yForDb (peakHold[b]), 2.0f, 2.0f);
        const bool showRef = haveStats && refOffset > -150.0f;
        if (showRef)   // what the assistant measures the tone against: the balance of a typical finished mix, at this mix's level
        {
            juce::Path p;
            for (int i = 0; i <= 60; ++i)
            {
                const float f = 30.0f * std::pow (18000.0f / 30.0f, (float) i / 60.0f);
                const float x = xForFreq (f), y = yForDb (MixFix::reference (f) + refOffset);
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            g.setColour (th.patBg.contrasting().withAlpha (0.45f));
            g.strokePath (p, juce::PathStrokeType (1.0f));
        }
        g.restoreState();
        g.setColour (th.textDim);
        g.setFont (uiFont (11.0f));
        g.drawText ("Master" + juce::String (overlay >= 0 ? "  (filled)   vs   " + trackLabel (overlay) + "  (line)" : juce::String())
                        + juce::String (showRef ? "      thin line: balance of a typical finished mix" : ""),
                    spectrum.getX() + 36, spectrum.getY() + 4, 620, 14, juce::Justification::left);
    }

    void drawStats (juce::Graphics& g, const Theme& th)
    {
        struct Tile { juce::String label, value, sub; bool bad; };
        const bool on = haveStats;
        const float rmsDb = (float) (10.0 * std::log10 (msAvg + 1.0e-12));
        const float crest = (float) (20.0 * std::log10 (peakAvg + 1.0e-9)) - rmsDb;
        Tile tiles[6] = {
            { "Level (RMS)", on ? juce::String (rmsDb, 1) + " dB" : "-", on ? "peak " + juce::String (peakNowDb, 1) + " dB" : "", on && peakNowDb > -0.3f },
            { "Dynamics", on ? juce::String (crest, 1) + " dB" : "-", "crest factor", on && crest < 6.0f },
            { "Phase correlation", on ? juce::String (corrS, 2) : "-", corrS > 0.8f ? "mono-like" : corrS > 0.3f ? "stereo" : corrS > 0.0f ? "very wide" : "out of phase!", on && corrS < 0.0f },
            { "Stereo width", on ? juce::String (widthDb, 1) + " dB" : "-", "side vs mid", on && widthDb > -3.0f },
            { "Balance L/R", on ? juce::String (balS, 1) + " dB" : "-", balS > 0.5f ? "leans left" : balS < -0.5f ? "leans right" : "centred", on && std::abs (balS) > 2.5f },
            { "Spectral tilt", on ? juce::String (tiltS, 1) + " dB/oct" : "-", tiltS > -3.0f ? "bright" : tiltS < -6.0f ? "dark" : "balanced (~-4.5)", false } };
        const int w = stats.getWidth() / 6;
        for (int i = 0; i < 6; ++i)
        {
            auto r = juce::Rectangle<int> (stats.getX() + i * w, stats.getY(), w - 6, stats.getHeight());
            g.setColour (th.panel.withAlpha (0.6f));
            tk::sqFill (g, r.toFloat(), 8.0f);
            g.setColour (th.textDim);
            g.setFont (uiFont (10.5f));
            g.drawText (tiles[i].label, r.reduced (8, 3).removeFromTop (14), juce::Justification::centredLeft);
            g.setColour (tiles[i].bad ? th.danger : th.text);
            g.setFont (uiFont (15.0f, true));
            g.drawText (tiles[i].value, r.reduced (8, 0).withTrimmedTop (15).removeFromTop (20), juce::Justification::centredLeft);
            g.setColour (th.textDim);
            g.setFont (uiFont (10.0f));
            g.drawText (tiles[i].sub, r.reduced (8, 3).removeFromBottom (12), juce::Justification::centredLeft);
        }
    }

    void timerCallback() override
    {
        if (! isShowing()) return;
        const int nt = song.numTracks;
        // master
        {
            engine.copyMasterScopeLR (bufL, bufR, SpectrumFft::N);
            double sl = 0, sr2 = 0, slr = 0; float pk = 0.0f;
            for (int i = 0; i < SpectrumFft::N; ++i)
            {
                const float l = bufL[i], r = bufR[i];
                buf[i] = (l + r) * 0.5f; bufS[i] = (l - r) * 0.5f;
                sl += (double) l * l; sr2 += (double) r * r; slr += (double) l * r;
                pk = juce::jmax (pk, std::abs (l), std::abs (r));
            }
            silent = sl + sr2 < 1.0e-9;
            if (sl + sr2 > 1.0e-6 && engine.isPlaying())
            {
                const double ms = (sl + sr2) / (2.0 * SpectrumFft::N);
                if (! haveStats) { msAvg = ms; peakAvg = pk; haveStats = true; }
                msAvg += (ms - msAvg) * 0.04; peakAvg += (pk - peakAvg) * 0.04;
                peakNowDb = juce::jmax (20.0f * std::log10 (pk + 1.0e-9f), peakNowDb - 0.5f);
                const float c = (float) (slr / std::sqrt (sl * sr2 + 1.0e-12));
                corrS += (c - corrS) * 0.05f;
                balS += ((float) (10.0 * std::log10 ((sl + 1.0e-12) / (sr2 + 1.0e-12))) - balS) * 0.05f;
                if ((frame & 1) == 0)   // the side spectrum only feeds slow averages: every other tick is plenty
                {
                    fft.analyse (bufS, engine.getSampleRate(), tmpS);
                    for (int b = 0; b < kB; ++b) avgSide[b] += (tmpS[b] - avgSide[b]) * 0.04f;
                }
            }
            if (silent) { for (int b = 0; b < kB; ++b) tmp[b] = -120.0f; }   // what the FFT of silence gives, without running it
            else fft.analyse (buf, engine.getSampleRate(), tmp);
            for (int b = 0; b < kB; ++b)
            {
                master[b] = tmp[b] > master[b] ? tmp[b] : master[b] + (tmp[b] - master[b]) * 0.2f;
                peakHold[b] = juce::jmax (tmp[b], peakHold[b] - 0.6f);
                avgMaster[b] = haveAvg ? avgMaster[b] + (tmp[b] - avgMaster[b]) * 0.02f : tmp[b];
            }
            if (! silent) haveAvg = true;
        }
        // tracks
        // At most 4 track spectra per tick, taken in turn (plus the compared track, which is drawn and so stays at full rate):
        // the per-track data only feeds averages over seconds, and a 32-track song no longer costs 32 FFTs 30 times a second.
        const int n = juce::jmin (nt, kMaxTracks);
        int budget = 4;
        const int first = n > 0 ? turn % n : 0;
        for (int i = 0; i < n; ++i)
        {
            const int t = (first + i) % n;
            if (song.tracks[t].joined) continue;
            const bool active = engine.getTrackLevel (t) > 0.002f || (overlay == t);
            if (! active)
            {
                lastUpd[t] = frame;
                if (avg[t][0] <= -119.9f && avg[t][kB / 2] <= -119.9f && avg[t][kB - 1] <= -119.9f) heardT[t] = 0;   // faded out completely: start afresh next time
                if (live[t][0] > -119.9f || avg[t][0] > -119.9f || live[t][kB / 2] > -119.9f || avg[t][kB / 2] > -119.9f || live[t][kB - 1] > -119.9f || avg[t][kB - 1] > -119.9f || (frame & 15) == 0)
                    for (int b = 0; b < kB; ++b) { live[t][b] += (-120.0f - live[t][b]) * 0.3f; avg[t][b] += (-120.0f - avg[t][b]) * 0.004f; }
                continue;
            }
            if (overlay != t)
            {
                if (budget <= 0) continue;   // its turn comes in one of the next ticks
                --budget; turn = t + 1;
            }
            const int el = juce::jlimit (1, 30, frame - lastUpd[t]);   // ticks since this track was last analysed: keep the averaging time the same
            lastUpd[t] = frame;
            const float kLive = el == 1 ? 0.25f : 1.0f - std::pow (0.75f, (float) el), kAvg = el == 1 ? 0.02f : 1.0f - std::pow (0.98f, (float) el);
            const bool fresh = heardT[t] == 0;   // first sound of this track: start its averages at what it plays, not at silence
            heardT[t] = juce::jmin (100000, heardT[t] + el);
            engine.copyScope (t, buf, SpectrumFft::N);
            {
                double sum = 0, sq = 0;
                for (int j = 0; j < SpectrumFft::N; ++j) { sum += buf[j]; sq += (double) buf[j] * buf[j]; }
                dcS[t] += ((float) (sum / SpectrumFft::N) - dcS[t]) * kAvg;
                msS[t] += ((float) (sq / SpectrumFft::N) - msS[t]) * kAvg;
            }
            fft.analyse (buf, engine.getSampleRate(), tmp);
            for (int b = 0; b < kB; ++b)
            {
                live[t][b] = tmp[b] > live[t][b] ? tmp[b] : live[t][b] + (tmp[b] - live[t][b]) * kLive;
                avg[t][b] = fresh ? juce::jmax (tmp[b], -120.0f) : avg[t][b] + (juce::jmax (tmp[b], -120.0f) - avg[t][b]) * kAvg;
            }
        }
        const bool playingNow = engine.isPlaying();
        if (wasPlaying && ! playingNow && log().closeAll()) refreshTimeline();   // stopped: nothing is "now" any more
        wasPlaying = playingNow;
        if (++frame % 20 == 0 && playingNow) analyse();
        // repaint only while something on screen moves; the tiles are text and are fine at 10 Hz
        bool moving = ! silent;
        for (int b = 0; b < kB && ! moving; ++b)
            moving = master[b] > -119.5f || peakHold[b] > -119.5f || (overlay >= 0 && overlay < kMaxTracks && live[overlay][b] > -119.5f);
        if (moving || wasMoving)
        {
            repaint (spectrum);
            if (frame % 3 == 0 || ! moving) repaint (stats);
        }
        wasMoving = moving;
    }

    //==========================================================================
    void analyse()
    {
        std::vector<Finding> out;
        const int nt = song.numTracks;
        std::vector<int> active;
        // dB -> power once per band here, instead of a pow() in every check below
        auto toLin = [] (const float* db, float* out) { for (int b = 0; b < kB; ++b) out[b] = std::exp (db[b] * 0.23025851f); };
        toLin (avgMaster, linMaster); toLin (avgSide, linSide);
        for (int t = 0; t < nt && t < kMaxTracks; ++t)
        {
            if (song.tracks[t].joined) continue;
            toLin (avg[t], lin[t]);
            double p = 0.0;
            for (int b = 0; b < kB; ++b) p += lin[t][b];
            if (10.0 * std::log10 (p + 1.0e-12) > -45.0) active.push_back (t);
        }
        // what every sounding track is made of: its level and where its energy sits
        std::vector<double> lowShare ((size_t) nt, 0.0), subShare ((size_t) nt, 0.0), midShare ((size_t) nt, 0.0);
        std::vector<double> mudPow ((size_t) nt, 0.0), midPow ((size_t) nt, 0.0), hiPow ((size_t) nt, 0.0), lowPow ((size_t) nt, 0.0);
        std::vector<float> trackDb ((size_t) nt, -120.0f);
        std::vector<double> sub60 ((size_t) nt, 0.0);
        for (int t : active)
        {
            double all = 0, lo = 0, sub = 0, mid = 0;
            for (int b = 0; b < kB; ++b)
            {
                const double p = lin[t][b], f = SpectrumFft::bandCentre (b);
                if (f < 60.0) sub60[(size_t) t] += p;
                all += p; if (f < 150.0) lo += p; if (f < 35.0) sub += p; if (f >= 35.0 && f < 150.0) mid += p;
                if (f >= 200.0 && f < 600.0) mudPow[(size_t) t] += p;
                if (f >= 600.0 && f < 2500.0) midPow[(size_t) t] += p;
                if (f >= 2500.0 && f < 7000.0) hiPow[(size_t) t] += p;
            }
            lowPow[(size_t) t] = lo;
            lowShare[(size_t) t] = lo / (all + 1.0e-12); subShare[(size_t) t] = sub / (all + 1.0e-12); midShare[(size_t) t] = mid / (all + 1.0e-12);
            trackDb[(size_t) t] = (float) (10.0 * std::log10 (all + 1.0e-12));
        }
        auto bassy = [&] (int t) { return lowShare[(size_t) t] > 0.5; };
        auto strongest = [&] (const std::vector<double>& pw, bool skipBass)   // the track that puts most energy into a range
        {
            int who = -1; double best = 0.0;
            for (int t : active) if (! (skipBass && bassy (t)) && pw[(size_t) t] > best) { best = pw[(size_t) t]; who = t; }
            return who;
        };
        auto eqFix = [this] (int t, int band, float hz, float db, float q)
        {
            { const juce::ScopedLock sl (song.lock); MixFix::eq (song.tracks[t], band, hz, db, q); }
            notifyChanged();
        };

        // 1. masking: two tracks at similar level in the same bands
        struct Pair { int a, b, b0, b1; float score; };
        std::vector<Pair> pairs;
        for (size_t i = 0; i < active.size(); ++i)
            for (size_t j = i + 1; j < active.size(); ++j)
            {
                const int a = active[i], b = active[j];
                int bestStart = -1, bestEnd = -1, start = -1; float bestScore = 0.0f, score = 0.0f;
                for (int k = 0; k <= kB; ++k)
                {
                    bool hit = false;
                    if (k < kB)
                    {
                        const float ea = avg[a][k], eb = avg[b][k], lo = juce::jmin (ea, eb);
                        hit = lo > -52.0f && std::abs (ea - eb) < 7.0f;
                    }
                    if (hit) { if (start < 0) { start = k; score = 0.0f; } score += 1.0f + (juce::jmin (avg[a][k], avg[b][k]) + 52.0f) * 0.05f; }
                    else if (start >= 0)
                    {
                        if (k - start >= 3 && score > bestScore) { bestScore = score; bestStart = start; bestEnd = k - 1; }
                        start = -1;
                    }
                }
                if (bestStart >= 0) pairs.push_back ({ a, b, bestStart, bestEnd, bestScore });
            }
        std::sort (pairs.begin(), pairs.end(), [] (const Pair& x, const Pair& y) { return x.score > y.score; });
        for (size_t i = 0; i < pairs.size() && out.size() < 3; ++i)
        {
            const auto& p = pairs[i];
            const float f0 = SpectrumFft::bandEdge (p.b0), f1 = SpectrumFft::bandEdge (p.b1 + 1), fc = std::sqrt (f0 * f1);
            const int loud = trackDb[(size_t) p.a] >= trackDb[(size_t) p.b] ? p.a : p.b, quiet = loud == p.a ? p.b : p.a;
            Finding f;
            f.text = trackLabel (p.a) + " and " + trackLabel (p.b) + " fight around " + freqText (f0) + " - " + freqText (f1)
                     + " (both near " + juce::String (juce::roundToInt (juce::jmin (avg[p.a][(p.b0 + p.b1) / 2], avg[p.b][(p.b0 + p.b1) / 2]))) + " dB there).";
            const Action duck { "Sidechain: " + shortName (loud) + " ducks " + shortName (quiet), [this, loud, quiet] { addDuck (loud, quiet); } };
            if (f1 <= 700.0f)
            {
                // a fight in the lows: the track that does not live down there gives way; two bass sounds take turns (sidechain)
                const bool ba = bassy (p.a), bb = bassy (p.b);
                if (ba != bb)
                {
                    const int other = ba ? p.b : p.a;
                    f.buttons.push_back ({ "High-pass " + shortName (other) + " at " + freqText (juce::jmin (180.0f, f1 * 0.85f)), [this, other, f1] { addHighPass (other, juce::jmin (180.0f, f1 * 0.85f)); } });
                    f.buttons.push_back (duck);
                }
                else
                {
                    f.buttons.push_back (duck);
                    if (! ba) f.buttons.push_back ({ "High-pass " + shortName (quiet) + " at " + freqText (juce::jmin (180.0f, f1 * 0.85f)), [this, quiet, f1] { addHighPass (quiet, juce::jmin (180.0f, f1 * 0.85f)); } });
                }
            }
            else
            {
                // higher up: give each its own side, or carve a little room in the quieter one
                const bool apart = std::abs (song.tracks[p.a].pan - song.tracks[p.b].pan) >= 0.4f;
                const Action cut { "Cut " + freqText (fc) + " on " + shortName (quiet) + " by 3 dB", [eqFix, quiet, fc] { eqFix (quiet, 1, juce::jlimit (100.0f, 8000.0f, fc), -3.0f, 1.2f); } };
                const Action pan { "Pan them apart", [this, loud, quiet] { panApart (loud, quiet); } };
                if (apart || bassy (p.a) || bassy (p.b)) { f.buttons.push_back (cut); f.buttons.push_back (duck); }
                else { f.buttons.push_back (pan); f.buttons.push_back (cut); f.buttons.push_back (duck); }
            }
            f.key = "mask:" + juce::String (p.a) + ":" + juce::String (p.b);
            out.push_back (std::move (f));
        }

        // 2. tonal balance of the master, measured against the balance of a typical finished mix (the thin line in the spectrum)
        auto bandAvg = [&] (float f0, float f1)
        {
            double p = 0.0; int n = 0;
            for (int b = 0; b < kB; ++b) if (SpectrumFft::bandCentre (b) >= f0 && SpectrumFft::bandCentre (b) < f1) { p += linMaster[b]; ++n; }
            return n ? (float) (10.0 * std::log10 (p / n + 1.0e-12)) : -120.0f;
        };
        {
            double d = 0.0; int n = 0;
            for (int b = 0; b < kB; ++b)
            {
                const float f = SpectrumFft::bandCentre (b);
                if (f >= 100.0f && f < 8000.0f) { d += avgMaster[b] - MixFix::reference (f); ++n; }
            }
            refOffset = n ? (float) (d / n) : -200.0f;
        }
        auto dev = [&] (float f0, float f1)   // how far a range sits above (+) or below (-) the reference balance, in dB
        {
            double d = 0.0; int n = 0;
            for (int b = 0; b < kB; ++b)
            {
                const float f = SpectrumFft::bandCentre (b);
                if (f >= f0 && f < f1) { d += avgMaster[b] - MixFix::reference (f) - refOffset; ++n; }
            }
            return n ? (float) (d / n) : 0.0f;
        };
        const float sub = bandAvg (25, 60), low = bandAvg (60, 200), lowMid = bandAvg (200, 600), mid = bandAvg (600, 2500), hi = bandAvg (2500, 7000), air = bandAvg (7000, 19000);
        if (mid > -70.0f)
        {
            const float dSub = dev (30, 60), dBass = dev (60, 200), dMud = dev (200, 600), dPres = dev (2000, 5000), dHi = dev (2500, 7000), dAir = dev (7000, 16000);
            if (sub > -45.0f && ((sub > low + 3.0f) || dSub > 8.0f))
            {
                Finding f;
                f.text = "A lot of energy below 60 Hz (" + juce::String (juce::roundToInt (juce::jmax (sub - low, dSub))) + " dB more than usual). It eats headroom and is lost on small speakers.";
                // who puts it there? Tracks that have no business down there are high-passed; if it comes from the bass
                // instruments themselves, the one that carries most of it gets a gentle low shelf instead.
                std::vector<int> who;
                double total = 0, stray = 0;
                for (int t : active)
                {
                    total += sub60[(size_t) t];
                    if (! bassy (t) && sub60[(size_t) t] > 0.0) { stray += sub60[(size_t) t]; who.push_back (t); }
                }
                const int b = strongest (sub60, false);
                if (! who.empty() && stray > 0.25 * total)
                    f.buttons.push_back ({ "High-pass the non-bass tracks at 45 Hz", [this, who] { for (int t : who) addHighPass (t, 45.0f); } });
                else if (b >= 0)
                    f.buttons.push_back ({ "Low shelf -2 dB on " + shortName (b), [eqFix, b] { eqFix (b, 0, 60.0f, -2.0f, 0.0f); } });
                f.key = "sub";
                out.push_back (std::move (f));
            }
            else if (dBass < -7.0f && low > -70.0f)
            {
                Finding f;
                f.text = "The bass range (60 - 200 Hz) is thin: " + juce::String (juce::roundToInt (-dBass)) + " dB under the balance of a typical mix.";
                const int b = strongest (lowPow, false);
                if (b >= 0) f.buttons.push_back ({ "Low shelf +2 dB on " + shortName (b), [eqFix, b] { eqFix (b, 0, 110.0f, 2.0f, 0.0f); } });
                f.key = "thin";
                out.push_back (std::move (f));
            }
            if ((lowMid > low + 1.0f && lowMid > mid + 5.0f) || dMud > 6.0f)
            {
                Finding f;
                f.text = "The 200 - 600 Hz area is strong (" + juce::String (juce::roundToInt (juce::jmax (dMud, lowMid - mid - 3.0f))) + " dB over): the mix may sound muddy or boxy.";
                const int b = strongest (mudPow, true);
                if (b >= 0) f.buttons.push_back ({ "Cut 350 Hz on " + shortName (b) + " by 3 dB", [eqFix, b] { eqFix (b, 1, 350.0f, -3.0f, 0.9f); } });
                f.key = "mud";
                out.push_back (std::move (f));
            }
            const bool dull = (hi < mid - 22.0f && air < mid - 30.0f) || (dHi < -9.0f && dAir < -9.0f);
            if (dull)
            {
                Finding f;
                f.text = "Very little above 2.5 kHz (" + juce::String (juce::roundToInt (-dHi)) + " dB under a typical mix): it may sound dull.";
                int b = strongest (hiPow, true);
                if (b < 0) b = strongest (midPow, true);
                if (b >= 0) f.buttons.push_back ({ "High shelf +3 dB on " + shortName (b), [eqFix, b] { eqFix (b, 2, 5000.0f, 3.0f, 0.0f); } });
                f.key = "dull";
                out.push_back (std::move (f));
            }
            else if (dPres < -8.0f)
            {
                Finding f;
                f.text = "A dip around 2 - 5 kHz (" + juce::String (juce::roundToInt (-dPres)) + " dB under a typical mix): leads and vocals lack presence and clarity.";
                const int b = strongest (midPow, true);
                if (b >= 0) f.buttons.push_back ({ "Boost 3 kHz on " + shortName (b) + " by 2 dB", [eqFix, b] { eqFix (b, 1, 3000.0f, 2.0f, 0.8f); } });
                f.key = "presence";
                out.push_back (std::move (f));
            }
            if ((hi > mid + 3.0f && air > mid - 6.0f) || dHi > 7.0f)
            {
                Finding f;
                f.text = "Strong highs (" + juce::String (juce::roundToInt (juce::jmax (dHi, hi - mid))) + " dB over): the mix may sound harsh or thin.";
                const int b = strongest (hiPow, false);
                if (b >= 0) f.buttons.push_back ({ "High shelf -2 dB on " + shortName (b), [eqFix, b] { eqFix (b, 2, 4000.0f, -2.0f, 0.0f); } });
                f.key = "harsh";
                out.push_back (std::move (f));
            }
        }

        // 2b. deeper analysis: stereo, phase, dynamics, tilt, resonance, track balance, rumble
        {
            auto sumDb = [&] (const float* a, float f0, float f1)
            {
                double p = 0.0;
                for (int b = 0; b < kB; ++b) if (SpectrumFft::bandCentre (b) >= f0 && SpectrumFft::bandCentre (b) < f1) p += a[b];
                return (float) (10.0 * std::log10 (p + 1.0e-12));
            };
            widthDb = sumDb (linSide, 25, 19000) - sumDb (linMaster, 25, 19000);
            // spectral tilt: least squares of level against log2 (frequency), 80 Hz - 14 kHz
            {
                double sx = 0, sy = 0, sxx = 0, sxy = 0; int n = 0;
                for (int b = 0; b < kB; ++b)
                {
                    const float f = SpectrumFft::bandCentre (b);
                    if (f < 80.0f || f > 14000.0f || avgMaster[b] < -100.0f) continue;
                    const double x = std::log2 (f);
                    sx += x; sy += avgMaster[b]; sxx += x * x; sxy += x * avgMaster[b]; ++n;
                }
                if (n > 6) tiltS = (float) ((n * sxy - sx * sy) / (n * sxx - sx * sx + 1.0e-9));
            }
            const float rmsDb = (float) (10.0 * std::log10 (msAvg + 1.0e-12));
            const float crest = (float) (20.0 * std::log10 (peakAvg + 1.0e-9)) - rmsDb;
            if (haveStats)
            {
                const Action narrow { "Narrow the panning by a third", [this] { { const juce::ScopedLock sl (song.lock); MixFix::narrow (song, 0.67f); } notifyChanged(); } };
                if (corrS < 0.0f) out.push_back ({ "The left and right channels are out of phase (correlation " + juce::String (corrS, 2) + "): the mix will partly cancel out in mono. Check detuned/stereo-widened sounds and inverted samples.", 2, {}, "phase" });
                else if (corrS < 0.25f) out.push_back ({ "Very wide stereo image (correlation " + juce::String (corrS, 2) + "): the mix loses weight when summed to mono. Keep the important sounds closer to the centre.", 1, { narrow }, "wide" });
                if (std::abs (balS) > 2.5f)
                {
                    const bool left = balS > 0;
                    out.push_back ({ juce::String ("The master leans ") + (left ? "left" : "right") + " by " + juce::String (std::abs (balS), 1) + " dB.", 1,
                                     { { juce::String ("Pull the ") + (left ? "left" : "right") + " side in", [this, left] { { const juce::ScopedLock sl (song.lock); MixFix::unlean (song, left, 0.6f); } notifyChanged(); } } },
                                     left ? "lean:l" : "lean:r" });
                }
                if (crest < 6.0f && rmsDb > -20.0f) out.push_back ({ "Very little dynamic range (crest factor " + juce::String (crest, 1) + " dB): the mix is heavily compressed or limited. Ease off the compression or the master drive for punch.", 1, {}, "squashed" });
                else if (crest > 22.0f) out.push_back ({ "Very dynamic mix (crest factor " + juce::String (crest, 1) + " dB): a few peaks stick out. Compress or tame the loudest hits to be able to raise the overall level.", 1, {}, "peaky" });
                if (rmsDb < -30.0f && peakNowDb < -8.0f)
                    out.push_back ({ "The mix is quiet (RMS " + juce::String (rmsDb, 1) + " dB, peak " + juce::String (peakNowDb, 1) + " dB): there is plenty of headroom left.", 1,
                                     { { "Master volume +3 dB", [this] { { const juce::ScopedLock sl (song.lock); song.masterVol = juce::jmin (1.0f, song.masterVol * 1.41f); } notifyChanged(); } } }, "quiet" });
                else if (rmsDb > -9.0f)
                    out.push_back ({ "Very loud (RMS " + juce::String (rmsDb, 1) + " dB): little room for dynamics and a high risk of clipping on other systems.", 1,
                                     { { "Master volume -2 dB", [this] { { const juce::ScopedLock sl (song.lock); song.masterVol *= 0.794f; } notifyChanged(); } } }, "loud" });
                if (tiltS > -2.5f) out.push_back ({ "The overall spectrum is bright (tilt " + juce::String (tiltS, 1) + " dB/oct, a typical balanced mix is around -4.5): it can sound harsh or thin.", 1, {}, "bright" });
                else if (tiltS < -7.0f) out.push_back ({ "The overall spectrum is dark (tilt " + juce::String (tiltS, 1) + " dB/oct, a typical balanced mix is around -4.5): it may sound dull or boomy.", 1, {}, "dark" });
            }
            // low end that is not mono
            const float sideLow = sumDb (linSide, 25, 120), midLow = sumDb (linMaster, 25, 120);
            bool lowWide = false;
            if (midLow > -50.0f && sideLow > midLow - 9.0f)
            {
                lowWide = true;
                Finding f;
                f.text = "The low end below 120 Hz is wide (side " + juce::String (juce::roundToInt (sideLow - midLow)) + " dB relative to the centre). Bass and kick should be mono: it keeps them punchy on club systems and on vinyl.";
                f.buttons.push_back ({ "Centre the bass tracks", [this, active, lowShare]
                {
                    { const juce::ScopedLock sl (song.lock);
                      for (int t : active) if (lowShare[(size_t) t] > 0.5) song.tracks[t].pan = 0.0f; }
                    notifyChanged();
                } });
                f.key = "lowwide";
                out.push_back (std::move (f));
            }
            // a bass sound that sits off-centre
            if (! lowWide)
                for (int t : active)
                    if (bassy (t) && std::abs (song.tracks[t].pan) > 0.25f)
                    {
                        out.push_back ({ trackLabel (t) + " is mostly bass but is panned " + (song.tracks[t].pan < 0 ? "left" : "right") + ": low sounds work best in the centre.", 1,
                                         { { "Centre " + shortName (t), [this, t] { { const juce::ScopedLock sl (song.lock); song.tracks[t].pan = 0.0f; } notifyChanged(); } } }, "basspan:" + juce::String (t) });
                        break;
                    }
            // resonance: one band far above its neighbours
            {
                int best = -1; float bestExcess = 8.0f;
                for (int b = 3; b < kB - 3; ++b)
                {
                    const float nb = (avgMaster[b - 3] + avgMaster[b - 2] + avgMaster[b + 2] + avgMaster[b + 3]) * 0.25f;
                    if (avgMaster[b] > -55.0f && avgMaster[b] - nb > bestExcess) { bestExcess = avgMaster[b] - nb; best = b; }
                }
                if (best >= 0)
                {
                    int who = -1; float wl = -200.0f;
                    for (int t : active) if (avg[t][best] > wl) { wl = avg[t][best]; who = t; }
                    const float fr = SpectrumFft::bandCentre (best);
                    Finding f;
                    f.text = "A narrow peak sticks out around " + freqText (fr) + " (" + juce::String (juce::roundToInt (bestExcess)) + " dB above its surroundings)"
                             + (who >= 0 ? ", mostly from " + trackLabel (who) : juce::String()) + ". It can sound like a ringing resonance.";
                    if (who >= 0 && fr >= 100.0f && fr <= 8000.0f)
                        f.buttons.push_back ({ "Notch " + freqText (fr) + " on " + shortName (who) + " by 4 dB", [eqFix, who, fr] { eqFix (who, 1, fr, -4.0f, 4.0f); } });
                    f.key = "res:" + juce::String (best / 4);
                    out.push_back (std::move (f));
                }
            }
            // track balance
            std::vector<int> settled;   // a track that only just came in has no trustworthy average level yet
            for (int t : active) if (heardT[t] >= 150) settled.push_back (t);
            if (settled.size() >= 3)
            {
                std::vector<float> sorted;
                for (int t : settled) sorted.push_back (trackDb[(size_t) t]);
                std::sort (sorted.begin(), sorted.end());
                const float median = sorted[sorted.size() / 2], loudest = sorted.back();
                int dom = -1, buried = -1; float domEx = 9.0f, burDeficit = 24.0f;
                for (int t : settled)
                {
                    const float d = trackDb[(size_t) t];
                    if (d - median > domEx) { domEx = d - median; dom = t; }
                    if (loudest - d > burDeficit) { burDeficit = loudest - d; buried = t; }
                }
                auto scaleVol = [this] (int t, float k) { { const juce::ScopedLock sl (song.lock); song.tracks[t].vol = juce::jlimit (0.0f, 1.5f, song.tracks[t].vol * k); } notifyChanged(); };
                if (dom >= 0) out.push_back ({ trackLabel (dom) + " dominates the mix: it is " + juce::String (juce::roundToInt (domEx)) + " dB above the typical track.", 1,
                                               { { "Lower " + shortName (dom) + " by 3 dB", [scaleVol, dom] { scaleVol (dom, 0.708f); } } }, "dom:" + juce::String (dom) });
                if (buried >= 0) out.push_back ({ trackLabel (buried) + " is buried: " + juce::String (juce::roundToInt (burDeficit)) + " dB below the loudest track.", 1,
                                                  { { "Raise " + shortName (buried) + " by 3 dB", [scaleVol, buried] { scaleVol (buried, 1.41f); } } }, "buried:" + juce::String (buried) });
            }
            // sub rumble on tracks that are not bass
            int rumbles = 0;
            for (int t : active)
                if (rumbles < 2 && subShare[(size_t) t] > 0.10 && midShare[(size_t) t] < 0.5)
                {
                    ++rumbles;
                    out.push_back ({ trackLabel (t) + " has energy below 35 Hz that you can barely hear but that eats headroom (" + juce::String (juce::roundToInt (subShare[(size_t) t] * 100.0)) + "% of its power).", 1,
                                     { { "High-pass " + shortName (t) + " at 35 Hz", [this, t] { addHighPass (t, 35.0f); } } }, "rumble:" + juce::String (t) });
                }
            // DC offset: the waveform of a track is not centred around zero
            for (int t : active)
                if (! song.tracks[t].dcRemove && std::abs (dcS[t]) > 0.02f && std::abs (dcS[t]) > 0.3f * std::sqrt (juce::jmax (0.0f, msS[t])))
                {
                    out.push_back ({ trackLabel (t) + " has a DC offset (its waveform sits " + juce::String (juce::roundToInt (std::abs (dcS[t]) * 100.0f)) + "% off centre): it wastes headroom and can click.", 1,
                                     { { "Remove DC from " + shortName (t), [this, t] { { const juce::ScopedLock sl (song.lock); song.tracks[t].dcRemove = true; } notifyChanged(); } } }, "dc:" + juce::String (t) });
                    break;
                }
        }

        // 3. level
        if (engine.getMasterLevel() > 0.985f)
            out.push_back ({ "The master reaches full scale: it will clip (or the soft clipper will work hard). Lower the master volume.", 2,
                             { { "Master volume -2 dB", [this] { { const juce::ScopedLock sl (song.lock); song.masterVol *= 0.794f; } notifyChanged(); } } }, "clip" });

        // only what holds for two passes in a row counts (a single drum hit does not make a problem), and what was just fixed
        // stays away until the averages have caught up with the change
        ++passNo;
        {
            std::map<juce::String, int> now;
            std::vector<Finding> keep;
            for (auto& f : out)
            {
                f.key = keyOf (f.key, f.text);
                const auto was = streak.find (f.key);
                const int n = now[f.key] = (was != streak.end() ? was->second : 0) + 1;
                const auto cool = coolUntil.find (f.key);
                if (cool != coolUntil.end() && passNo < cool->second) continue;
                if (n >= 2 || f.severity > 1) keep.push_back (std::move (f));
            }
            streak.swap (now);
            out.swap (keep);
        }
        std::stable_sort (out.begin(), out.end(), [] (const Finding& x, const Finding& y)
                          { return x.severity != y.severity ? x.severity > y.severity : (! x.buttons.empty()) > (! y.buttons.empty()); });
        // everything that was heard goes on the timeline with its place in the song; the live list shows the top few
        {
            std::vector<MixLog::Seen> seen;
            for (const auto& f : out) seen.push_back ({ f.key, f.text, f.severity });
            if (log().update (seen, absRow (engine.getOrderPos(), engine.getRow()), juce::roundToInt (rowsPerSecond() * 1.7)))
                refreshTimeline();
        }
        if ((int) out.size() > kLiveRows) out.resize ((size_t) kLiveRows);

        juce::String sig;
        for (auto& f : out) sig << f.text;
        if (sig != signature)
        {
            signature = sig;
            findings = std::move (out);
            layoutFindings();
            repaint();
        }
    }

    static juce::String freqText (float f) { return f >= 1000.0f ? juce::String (f / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (f)) + " Hz"; }
    juce::String shortName (int t) const { const auto& n = song.tracks[t].name; return n.isNotEmpty() ? n : trackName (t); }

    void layoutFindings()
    {
        buttons.clear();
        for (size_t i = 0; i < findings.size() && (int) i < liveRows(); ++i)
        {
            auto r = rowRect ((int) i).reduced (6, 8);
            for (int k = (int) findings[i].buttons.size() - 1; k >= 0; --k)
            {
                auto b = std::make_unique<juce::TextButton> (findings[i].buttons[(size_t) k].label);
                // run it after this click has been handled: applying a fix rebuilds the buttons, this one included
                b->onClick = [safe = juce::Component::SafePointer<MixAnalyser> (this), key = findings[i].key, k]
                {
                    juce::MessageManager::callAsync ([safe, key, k] { if (safe != nullptr) safe->applyFix (key, k); });
                };
                b->setBounds (r.removeFromRight (146));
                r.removeFromRight (4);
                addAndMakeVisible (*b);
                buttons.push_back (std::move (b));
            }
        }
        bool any = false;
        for (const auto& f : findings) any = any || ! f.buttons.empty();
        autoBtn.setEnabled (any);
    }

    //==========================================================================
    // carrying out a fix
    struct MixState
    {
        struct T { float vol, pan; bool eqOn; float g[3], f[3], q; bool dc; EffectSlot fx[kNumFxSlots]; };
        std::vector<T> tracks;
        float masterVol = 0.8f;
        std::vector<ModRoute> mods;
    };
    static constexpr int kMaxUndo = 24;
    MixState capture() const
    {
        MixState st;
        const juce::ScopedLock sl (song.lock);
        st.masterVol = song.masterVol; st.mods = song.mods;
        st.tracks.resize ((size_t) song.numTracks);
        for (int t = 0; t < song.numTracks; ++t)
        {
            const auto& tr = song.tracks[t]; auto& d = st.tracks[(size_t) t];
            d.vol = tr.vol; d.pan = tr.pan; d.eqOn = tr.eqOn; d.q = tr.eqQ; d.dc = tr.dcRemove;
            for (int i = 0; i < 3; ++i) { d.g[i] = tr.eqGain[i]; d.f[i] = tr.eqFreq[i]; }
            for (int s = 0; s < kNumFxSlots; ++s) d.fx[s] = tr.fx[s];
        }
        return st;
    }
    void restore (const MixState& st)
    {
        const juce::ScopedLock sl (song.lock);
        song.masterVol = st.masterVol; song.mods = st.mods;
        for (int t = 0; t < song.numTracks && t < (int) st.tracks.size(); ++t)
        {
            auto& tr = song.tracks[t]; const auto& d = st.tracks[(size_t) t];
            tr.vol = d.vol; tr.pan = d.pan; tr.eqOn = d.eqOn; tr.eqQ = d.q; tr.dcRemove = d.dc;
            for (int i = 0; i < 3; ++i) { tr.eqGain[i] = d.g[i]; tr.eqFreq[i] = d.f[i]; }
            for (int s = 0; s < kNumFxSlots; ++s) tr.fx[s] = d.fx[s];
        }
    }
    // the tracks whose mix settings differ from `st`
    std::vector<int> changedSince (const MixState& st) const
    {
        std::vector<int> out;
        const juce::ScopedLock sl (song.lock);
        for (int t = 0; t < song.numTracks && t < (int) st.tracks.size(); ++t)
        {
            const auto& tr = song.tracks[t]; const auto& d = st.tracks[(size_t) t];
            bool same = tr.vol == d.vol && tr.pan == d.pan && tr.eqOn == d.eqOn && tr.eqQ == d.q && tr.dcRemove == d.dc;
            for (int i = 0; i < 3; ++i) same = same && tr.eqGain[i] == d.g[i] && tr.eqFreq[i] == d.f[i];
            for (int s = 0; s < kNumFxSlots; ++s)
            {
                same = same && tr.fx[s].type == d.fx[s].type && tr.fx[s].bypass == d.fx[s].bypass;
                for (int k = 0; k < kMaxFxParams; ++k) same = same && tr.fx[s].p[k] == d.fx[s].p[k];
            }
            if (! same) out.push_back (t);
        }
        return out;
    }
    void pushUndo (MixState&& st)
    {
        if ((int) undoStack.size() >= kMaxUndo)
        {
            undoStack.erase (undoStack.begin());
            for (auto& e : log().entries) e.fixLevel = juce::jmax (0, e.fixLevel - 1);
        }
        undoStack.push_back (std::move (st));
    }
    void undoFix()
    {
        if (undoStack.empty()) return;
        const int level = (int) undoStack.size();
        restore (undoStack.back());
        undoStack.pop_back();
        for (auto& e : log().entries) if (e.fixLevel == level) { e.done.clear(); e.fixLevel = 0; }
        coolUntil.clear();
        status = undoStack.empty() ? juce::String ("The fix was undone.") : "The last fix was undone (" + juce::String ((int) undoStack.size()) + " more can be).";
        notifyChanged();
        afterFix();
        refreshTimeline();
    }
    void noteFixed (const juce::String& key, const juce::String& label)
    {
        coolUntil[key] = passNo + 9;   // about six seconds: the averages need that long to show the change
        for (auto& e : log().entries) if (e.key == key && e.open) { e.done = label; e.fixLevel = (int) undoStack.size(); }
    }
    void applyFix (const juce::String& key, int k)
    {
        for (size_t i = 0; i < findings.size(); ++i)
            if (findings[i].key == key && k >= 0 && k < (int) findings[i].buttons.size())
            {
                const Action act = findings[i].buttons[(size_t) k];
                pushUndo (capture());
                act.run();
                noteFixed (key, act.label);
                status = "Done: " + act.label;
                findings.erase (findings.begin() + (int) i);
                break;
            }
        refreshTimeline();
        afterFix();
    }
    void afterFix()
    {
        signature = "?";   // the next pass lays the list out again
        undoBtn.setEnabled (! undoStack.empty());
        layoutFindings();
        repaint();
    }

    //==========================================================================
    // timeline: the log of what was heard where
    int rowsPerPatternAt (int ord) const
    {
        if (ord < 0 || ord >= (int) song.order.size()) return 64;
        const int p = song.order[(size_t) ord];
        return p >= 0 && p < (int) song.patterns.size() ? juce::jmax (1, song.patterns[(size_t) p].numRows) : 64;
    }
    int absRow (int ord, int row) const
    {
        int pos = 0;
        for (int o = 0; o < ord && o < (int) song.order.size(); ++o) pos += rowsPerPatternAt (o);
        return pos + juce::jmax (0, row);
    }
    void ordRowAt (int pos, int& ord, int& row) const
    {
        ord = 0; row = juce::jmax (0, pos);
        const int n = (int) song.order.size();
        while (ord < n - 1 && row >= rowsPerPatternAt (ord)) { row -= rowsPerPatternAt (ord); ++ord; }
        row = juce::jmin (row, rowsPerPatternAt (ord) - 1);
    }
    double rowsPerSecond() const { return juce::jmax (1.0, (double) song.bpm * song.lpb / 60.0); }
    juce::String timeText (int pos) const
    {
        const int secs = (int) (pos / rowsPerSecond());
        return juce::String (secs / 60).paddedLeft ('0', 2) + ":" + juce::String (secs % 60).paddedLeft ('0', 2);
    }
    static juce::String numText (int v) { return Config::get().hex ? juce::String::toHexString (v).toUpperCase().paddedLeft ('0', 2) : juce::String (v).paddedLeft ('0', 2); }
    juce::String placeText (int pos) const
    {
        int o, r; ordRowAt (pos, o, r);
        return "Ord " + numText (o) + "  Row " + numText (r);
    }
    juce::String spanText (const MixLogEntry& e) const { return timeText (e.pos0) + " - " + (e.open ? juce::String ("now") : timeText (e.pos1)); }

    int getNumRows() override { return (int) log().entries.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        const auto& es = log().entries;
        if (row < 0 || row >= (int) es.size()) return;
        const auto th = Config::get().theme();
        const auto& e = es[(size_t) row];
        if (selected) { g.setColour (th.accent.withAlpha (0.22f)); g.fillRect (0, 0, w, h); }
        g.setColour (e.severity > 1 ? th.danger : th.accent2);
        tk::sqFill (g, 4.0f, 4.0f, 3.0f, (float) h - 8.0f, 1.5f);
        g.setColour (th.text);
        g.setFont (uiFont (12.0f, true));
        g.drawText (spanText (e), 14, 0, 100, h, juce::Justification::centredLeft);
        g.setColour (th.textDim);
        g.setFont (uiFont (11.5f));
        g.drawText (placeText (e.pos0), 118, 0, 112, h, juce::Justification::centredLeft);
        g.setColour (th.text);
        g.setFont (uiFont (12.0f));
        g.drawText ((e.done.isNotEmpty() ? "[fixed: " + e.done + "]  " : juce::String()) + e.text, 232, 0, w - 238, h, juce::Justification::centredLeft, true);
    }
    juce::String getTooltipForRow (int row) override
    {
        const auto& es = log().entries;
        return row >= 0 && row < (int) es.size() ? es[(size_t) row].text : juce::String();
    }
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override
    {
        const auto& es = log().entries;
        if (row < 0 || row >= (int) es.size()) return;
        int o, r; ordRowAt (es[(size_t) row].pos0, o, r);
        log().closeAll();
        log().lastPos = -1;
        engine.play (o, r);
        refreshTimeline();
    }
    void refreshTimeline() { timeline.updateContent(); timeline.repaint(); repaint (timelineHead); }
    juce::String timelineAsText() const
    {
        juce::String s;
        for (const auto& e : log().entries)
            s << spanText (e) << "   " << placeText (e.pos0) << "   " << e.text << (e.done.isNotEmpty() ? "   [fixed: " + e.done + "]" : juce::String()) << "\r\n";
        return s;
    }
    // what the problem is, without the numbers that move while it lasts
    static juce::String keyOf (const juce::String& key, const juce::String& text) { return key.isNotEmpty() ? key : text.removeCharacters ("0123456789.-"); }
    int liveRows() const { return juce::jlimit (0, kLiveRows, (assistant.getHeight() - 28 + 4) / 50); }

    void notifyChanged() { if (onChanged) onChanged(); }

    void addDuck (int src, int dst)
    {
        {
            const juce::ScopedLock sl (song.lock);
            for (const auto& m : song.mods) if (m.srcKind == 0 && m.src == src && m.dstTrack == dst && m.param == 0) return;   // already ducking
            ModRoute r; r.srcKind = 0; r.src = src; r.dstTrack = dst; r.param = 0; r.amount = -0.5f; r.release = 0.15f;
            song.mods.push_back (r);
        }
        notifyChanged();
    }
    void addHighPass (int t, float hz)
    {
        const juce::ScopedLock sl (song.lock);
        auto& tr = song.tracks[t];
        for (int s = 0; s < kNumFxSlots; ++s)   // a high-pass that is already there is moved up instead of adding a second one
            if (tr.fx[s].type == 1 && tr.fx[s].p[0] == 1.0f)
            {
                tr.fx[s].p[1] = juce::jmax (tr.fx[s].p[1], juce::jlimit (20.0f, 20000.0f, hz));
                notifyChanged();
                return;
            }
        for (int s = 0; s < kNumFxSlots; ++s)
            if (tr.fx[s].type == 0)
            {
                resetSlot (tr.fx[s], 1);              // Filter
                tr.fx[s].p[0] = 1.0f;                 // type: highpass
                tr.fx[s].p[1] = juce::jlimit (20.0f, 20000.0f, hz);
                tr.fx[s].p[2] = 0.7f;
                notifyChanged();
                return;
            }
    }
    void panApart (int a, int b)
    {
        {
            const juce::ScopedLock sl (song.lock);
            song.tracks[a].pan = juce::jlimit (-1.0f, 1.0f, song.tracks[a].pan - 0.3f);
            song.tracks[b].pan = juce::jlimit (-1.0f, 1.0f, song.tracks[b].pan + 0.3f);
        }
        notifyChanged();
    }

    Song& song;
    Engine& engine;
    SpectrumFft fft;
    juce::ComboBox overlayBox;
    juce::Label overlayLbl;
    float buf[SpectrumFft::N], tmp[kB], bufL[SpectrumFft::N], bufR[SpectrumFft::N], bufS[SpectrumFft::N], tmpS[kB];
    float avgSide[kB];
    // master statistics (smoothed)
    double msAvg = 0.0, peakAvg = 0.0;
    float peakNowDb = -120.0f, corrS = 1.0f, balS = 0.0f, widthDb = -60.0f, tiltS = 0.0f;
    bool haveStats = false;
    float master[kB], peakHold[kB], avgMaster[kB] = {}, live[kMaxTracks][kB] = {}, avg[kMaxTracks][kB];
    float lin[kMaxTracks][kB] = {}, linMaster[kB] = {}, linSide[kB] = {}, bandX[kB] = {};
    int overlay = -1, frame = 0, turn = 0, lastUpd[kMaxTracks] = {};
    bool silent = true, wasMoving = true;
    juce::Image gridImg;
    juce::Rectangle<int> gridFor;
    float gridScale = 0.0f;
    juce::uint32 gridKey = 0;
    juce::Rectangle<int> spectrum, assistant, stats, timelineHead;
    juce::ListBox timeline;
    juce::TextButton copyBtn, clearBtn, autoBtn, undoBtn;
    bool wasPlaying = false, haveAvg = false;
    float dcS[kMaxTracks] = {}, msS[kMaxTracks] = {};   // per track: smoothed mean and mean square of the waveform (DC offset)
    float refOffset = -200.0f;                          // level of the reference balance curve against this mix
    int passNo = 0;
    int heardT[kMaxTracks] = {};                        // per track: ticks it has been analysed since it started sounding
    std::map<juce::String, int> streak, coolUntil;      // per problem: passes in a row it was heard / pass until which it stays hidden after a fix
    std::vector<MixState> undoStack;                    // the mix before each fix, newest last
    juce::String status;
    std::vector<Finding> findings;
    std::vector<std::unique_ptr<juce::TextButton>> buttons;
    juce::String signature;
};
}
