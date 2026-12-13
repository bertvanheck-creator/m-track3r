#pragma once
#include "TrackerGrid.h"
#include "Chords.h"
#include <cmath>

namespace tk
{
// Microtonal mode (0.3.78), in two ways:
//   1. a TUNING for the whole song (Song::tuning): 24 / 19 / 31 ... steps to the octave, just intonation, maqam, slendro, Bohlen-Pierce or a Scala .scl file.
//      Every note number of the pattern is a step of that tuning, so a keyboard, a MIDI keyboard and the pattern play the scale.
//   2. MICROTONAL RIFFS: short runs, trills and approach notes in the steps between the notes that are already in the pattern.

// ---------------------------------------------------------------- tunings
struct TuningDef { const char* name; int steps; double period; std::vector<double> cents; };   // cents empty: equal steps

inline double ratioCents (double r) { return 1200.0 * std::log2 (r); }

inline const std::vector<TuningDef>& tuningPresets()
{
    auto ratios = [] (std::initializer_list<double> r) { std::vector<double> v; for (double x : r) v.push_back (ratioCents (x)); return v; };
    static const std::vector<TuningDef> t = {
        { "12 equal steps (standard)", 12, 1200.0, {} },
        { "24 equal steps (quarter tones)", 24, 1200.0, {} },
        { "19 equal steps", 19, 1200.0, {} },
        { "31 equal steps", 31, 1200.0, {} },
        { "22 equal steps (about the 22 shrutis)", 22, 1200.0, {} },
        { "17 equal steps", 17, 1200.0, {} },
        { "53 equal steps (Turkish commas)", 53, 1200.0, {} },
        { "5 equal steps (slendro)", 5, 1200.0, {} },
        { "7 equal steps (Thai / Malay)", 7, 1200.0, {} },
        { "Equal steps: choose the number...", 12, 1200.0, {} },
        { "Just intonation (5-limit, 12 notes)", 12, 1200.0, ratios ({ 1.0, 16.0 / 15, 9.0 / 8, 6.0 / 5, 5.0 / 4, 4.0 / 3, 45.0 / 32, 3.0 / 2, 8.0 / 5, 5.0 / 3, 9.0 / 5, 15.0 / 8 }) },
        { "Pythagorean (12 notes)", 12, 1200.0, ratios ({ 1.0, 256.0 / 243, 9.0 / 8, 32.0 / 27, 81.0 / 64, 4.0 / 3, 729.0 / 512, 3.0 / 2, 128.0 / 81, 27.0 / 16, 16.0 / 9, 243.0 / 128 }) },
        { "Overtone scale (harmonics 8 to 15)", 8, 1200.0, ratios ({ 1.0, 9.0 / 8, 10.0 / 8, 11.0 / 8, 12.0 / 8, 13.0 / 8, 14.0 / 8, 15.0 / 8 }) },
        { "Gamelan pelog (7 notes)", 7, 1200.0, { 0.0, 120.0, 270.0, 540.0, 670.0, 785.0, 950.0 } },
        { "Bohlen-Pierce (13 steps to the tritave)", 13, 1901.955, {} },
    };
    return t;
}

inline Tuning tuningFromDef (const TuningDef& d, int equalSteps = 0)
{
    Tuning t;
    t.steps = juce::jlimit (1, Tuning::kMaxSteps, equalSteps > 0 ? equalSteps : d.steps);
    t.period = d.period;
    t.label = d.name;
    if (equalSteps > 0) t.label = std::to_string (t.steps) + " equal steps";
    if ((int) d.cents.size() == d.steps && equalSteps <= 0)
    {
        t.custom = true;
        for (int i = 0; i < t.steps; ++i) t.list[i] = d.cents[(size_t) i];
        t.list[0] = 0.0;
    }
    return t;
}

// A Scala (.scl) scale file: comment lines start with '!', then a description, the number of notes, and that many pitches
// (cents when they contain a '.', else a ratio such as 3/2); the last one is the period (2/1 for an octave).
inline bool parseScala (const juce::String& text, Tuning& out, juce::String& why)
{
    juce::StringArray lines; lines.addLines (text);
    std::vector<juce::String> body;
    for (auto l : lines) { l = l.trim(); if (! l.startsWith ("!")) body.push_back (l); }
    if (body.size() < 2) { why = "this is not a Scala file (no note count)"; return false; }
    const juce::String desc = body[0];
    const int n = body[1].getIntValue();
    if (n < 1 || n > Tuning::kMaxSteps) { why = "the scale has " + juce::String (n) + " notes; 1 to " + juce::String (Tuning::kMaxSteps) + " are possible"; return false; }
    if ((int) body.size() < 2 + n) { why = "the file ends before the " + juce::String (n) + " notes"; return false; }
    std::vector<double> c;
    for (int i = 0; i < n; ++i)
    {
        auto tok = body[(size_t) (2 + i)].upToFirstOccurrenceOf (" ", false, false).upToFirstOccurrenceOf ("\t", false, false);
        double v = 0.0;
        if (tok.containsChar ('.')) v = tok.getDoubleValue();
        else if (tok.containsChar ('/')) { const double a = tok.upToFirstOccurrenceOf ("/", false, false).getDoubleValue(), b = tok.fromFirstOccurrenceOf ("/", false, false).getDoubleValue(); if (a <= 0 || b <= 0) { why = "bad ratio " + tok; return false; } v = ratioCents (a / b); }
        else { const double a = tok.getDoubleValue(); if (a <= 0) { why = "bad ratio " + tok; return false; } v = ratioCents (a); }
        if (v <= 0.0 || v > 4800.0) { why = "pitch " + tok + " is out of range"; return false; }
        c.push_back (v);
    }
    Tuning t;
    t.steps = n; t.period = c.back(); t.custom = true;
    t.list[0] = 0.0;
    for (int i = 1; i < n; ++i) t.list[i] = c[(size_t) (i - 1)];
    t.label = (desc.isEmpty() ? juce::String ("Scala scale") : desc).substring (0, 60).toStdString();
    out = t;
    return true;
}

// Switches the song to another tuning. With `convert` every note of every pattern (and the root note of the sample instruments) goes to the step that
// sounds nearest to what it sounded before, so the music stays; a note that would leave 0..127 moves a whole period. Returns how many notes moved.
inline int tuningApply (Song& song, const Tuning& nt, bool convert)
{
    const juce::ScopedLock sl (song.lock);
    const Tuning old = song.tuning;
    int moved = 0;
    auto conv = [&] (int n)
    {
        int m = nt.nearestStep (old.cents (n));
        bool shifted = false;
        while (m < 0) { m += nt.steps; shifted = true; }
        while (m > 127) { m -= nt.steps; shifted = true; }
        if (shifted) ++moved;
        return m;
    };
    if (convert)
    {
        for (auto& p : song.patterns)
            for (int r = 0; r < p.numRows; ++r)
                for (int t = 0; t < kMaxTracks; ++t)
                {
                    auto& c = p.at (r, t);
                    if (c.note >= 0 && c.note <= 127) c.note = conv (c.note);
                }
        for (auto& in : song.instruments)
            if (in.type != Instrument::Synth && in.rootNote >= 0 && in.rootNote <= 127) in.rootNote = conv (in.rootNote);
    }
    song.tuning = nt;
    return moved;
}

inline juce::String tuningDescribe (const Tuning& t)
{
    juce::String s = juce::String (t.label) + ": " + juce::String (t.steps) + " steps to " + (std::abs (t.period - 1200.0) < 0.01 ? juce::String ("the octave") : juce::String (t.period, 1) + " cents");
    s << ".  Steps in cents:";
    for (int i = 0; i < t.steps; ++i) s << " " << juce::String (t.custom ? t.list[i] : i * t.period / t.steps, 0);
    return s;
}

// ---------------------------------------------------------------- riffs between the notes
struct RiffParams
{
    int t0 = 0, t1 = 0;          // tracks
    int r0 = 0, r1 = -1;         // rows (r1 < 0: the whole pattern)
    int style = 0;               // 0 slide, 1 enclosure, 2 trill, 3 scatter
    int density = 60;            // % of the gaps between two notes that get a riff
    int maxNotes = 3;            // most notes of one riff
    int reach = 3;               // how far, in steps, a riff may leave the notes
    int volume = 70;             // % of the volume of the note before it
    unsigned seed = 1;
};

inline const char* riffStyleName (int i) { static const char* n[] = { "Slide between the two notes", "Enclosure (circle the next note)", "Trill after a note", "Scatter (random steps)" }; return n[juce::jlimit (0, 3, i)]; }

// A step that is not a 12-tone semitone: more than 20 cents from every multiple of 100 above middle C. (A tuning with none, such as 12 equal steps, counts them all.)
inline bool riffIsMicro (const Tuning& t, int note)
{
    const double c = std::fmod (std::abs (t.cents (note)), 100.0);
    return juce::jmin (c, 100.0 - c) > 20.0;
}

inline int riffSnap (const Tuning& t, int n, bool micro)
{
    n = juce::jlimit (0, 127, n);
    if (! micro || riffIsMicro (t, n)) return n;
    for (int d = 1; d <= 6; ++d)
    {
        if (n + d <= 127 && riffIsMicro (t, n + d)) return n + d;
        if (n - d >= 0 && riffIsMicro (t, n - d)) return n - d;
    }
    return n;
}

// Puts short riffs into the empty rows between two notes of every track. Returns the number of notes written (0: nothing fitted).
inline int microRiffs (Pattern& p, const Tuning& tu, const RiffParams& rp)
{
    unsigned rng = rp.seed * 2654435761u + 12345u; if (rng == 0) rng = 1;
    auto rnd = [&rng] (int n) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return n <= 1 ? 0 : (int) (rng % (unsigned) n); };
    bool micro = false;
    for (int i = 0; i < tu.steps && ! micro; ++i) micro = riffIsMicro (tu, tu.ref + i);
    const int r0 = juce::jmax (0, rp.r0), r1 = rp.r1 < 0 ? p.numRows - 1 : juce::jmin (p.numRows - 1, rp.r1);
    int written = 0;
    for (int t = rp.t0; t <= rp.t1 && t < kMaxTracks; ++t)
    {
        std::vector<int> ev;   // rows of the notes of this track
        for (int r = r0; r <= r1; ++r) { const auto& c = p.at (r, t); if (c.note >= 0 && c.note <= 127) ev.push_back (r); }
        for (size_t i = 0; i + 1 < ev.size(); ++i)
        {
            const int ra = ev[i], rb = ev[i + 1];
            const Cell A = p.at (ra, t), B = p.at (rb, t);
            int free = 0; while (rb - 1 - free > ra && p.at (rb - 1 - free, t).isEmpty()) ++free;   // empty rows just before the next note
            int freeAfter = 0; while (ra + 1 + freeAfter < rb && p.at (ra + 1 + freeAfter, t).isEmpty()) ++freeAfter;
            if (rb - ra < 2 || juce::jmax (free, freeAfter) < 1 || rnd (100) >= rp.density) continue;
            const int want = 1 + rnd (juce::jmax (1, rp.maxNotes));
            const int a = A.note, b = B.note, reach = juce::jmax (1, rp.reach);
            const int baseVol = A.vol >= 0 ? A.vol : 128;
            const int vol = juce::jlimit (1, 128, baseVol * rp.volume / 100);
            std::vector<int> pitches; int startRow = ra + 1;
            int m = 0;
            switch (rp.style)
            {
                case 0: // slide: from the first note towards the second, through the in-between steps (right before the second)
                {
                    m = juce::jmin (want, free);
                    for (int j = 1; j <= m; ++j)
                    {
                        int n = (int) std::lround (a + (double) (b - a) * j / (m + 1));
                        if (b == a) n = a + (rnd (2) ? 1 : -1) * j;
                        n = riffSnap (tu, n, micro);
                        if ((n == a || n == b) && micro) n = riffSnap (tu, n + (b >= a ? 1 : -1), micro);
                        pitches.push_back (n);
                    }
                    startRow = rb - m; break;
                }
                case 1: // enclosure: above and below the next note, closer each time
                {
                    m = juce::jmin (want, free);
                    int sign = rnd (2) ? 1 : -1;
                    for (int j = m; j >= 1; --j)
                    {
                        const int dist = juce::jmin (j, reach);
                        int n = riffSnap (tu, b + sign * dist, micro);
                        if (n == b) n = riffSnap (tu, b + sign * (dist + 1), micro);
                        pitches.push_back (n); sign = -sign;
                    }
                    startRow = rb - m; break;
                }
                case 2: // trill: right after the first note, between it and a step beside it
                {
                    m = juce::jmin (want + 1, freeAfter);
                    const int dir = rnd (2) ? 1 : -1, off = 1 + rnd (reach);
                    const int side = riffSnap (tu, a + dir * off, micro);
                    for (int j = 0; j < m; ++j) pitches.push_back (j % 2 == 0 ? side : a);
                    startRow = ra + 1; break;
                }
                default: // scatter: random steps around the two notes, right after the first one
                {
                    m = juce::jmin (want, freeAfter);
                    const int lo = juce::jmin (a, b) - reach, hi = juce::jmax (a, b) + reach;
                    for (int j = 0; j < m; ++j) pitches.push_back (riffSnap (tu, lo + rnd (hi - lo + 1), micro));
                    startRow = ra + 1; break;
                }
            }
            for (int j = 0; j < (int) pitches.size(); ++j)
            {
                auto& c = p.at (startRow + j, t);
                if (! c.isEmpty()) break;
                c.note = juce::jlimit (0, 127, pitches[(size_t) j]); c.inst = A.inst; c.vol = vol; c.fx = 0; c.fxVal = 0; c.prob = 100; c.cond = 0;
                ++written;
            }
        }
    }
    return written;
}

// ---------------------------------------------------------------- the dialogs
class TuningDialog : public juce::Component
{
public:
    std::function<void()> onChanged;
    std::function<void (const juce::String&)> status;

    TuningDialog (Song& s, TrackerGrid& g) : song (s), grid (g)
    {
        auto lab = [this] (juce::Label& l, const juce::String& t) { l.setText (t, juce::dontSendNotification); addAndMakeVisible (l); };
        lab (presetL, "Tuning:"); lab (nowL, {}); lab (readL, {}); lab (infoL, {});
        for (int i = 0; i < (int) tuningPresets().size(); ++i) presetBox.addItem (tuningPresets()[(size_t) i].name, i + 1);
        presetBox.onChange = [this] { choose(); };
        stepsSl.setSliderStyle (juce::Slider::LinearHorizontal); stepsSl.setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 20);
        stepsSl.setRange (2, Tuning::kMaxSteps, 1); stepsSl.setValue (12, juce::dontSendNotification);
        stepsSl.onValueChange = [this] { choose(); };
        convertTgl.setButtonText ("Keep the music: move the notes of the song to the steps that sound the same");
        convertTgl.setToggleState (true, juce::dontSendNotification);
        applyBtn.setButtonText ("Use this tuning"); applyBtn.onClick = [this] { apply(); };
        sclBtn.setButtonText ("Load .scl..."); sclBtn.onClick = [this] { loadScala(); };
        writeBtn.setButtonText ("Write the scale into the pattern"); writeBtn.onClick = [this] { writeScale(); };
        for (auto* c : std::initializer_list<juce::Component*> { &presetBox, &stepsSl, &convertTgl, &applyBtn, &sclBtn, &writeBtn }) addAndMakeVisible (c);
        readL.setJustificationType (juce::Justification::topLeft); infoL.setJustificationType (juce::Justification::topLeft); nowL.setJustificationType (juce::Justification::topLeft);
        pending = song.tuning;
        presetBox.setSelectedId (1, juce::dontSendNotification);
        for (int i = 0; i < (int) tuningPresets().size(); ++i) if (juce::String (tuningPresets()[(size_t) i].name) == juce::String (song.tuning.label)) presetBox.setSelectedId (i + 1, juce::dontSendNotification);
        showTexts();
        infoL.setText ("Every note number of the song becomes a step of this tuning, so the keyboard keys (and a MIDI keyboard) play one step each, in the order of the scale. "
                       "Sampler instruments follow it too. The chord, arpeggio and effect intervals, the piano-roll scale and plug-in / MIDI instruments still count 12-tone semitones.", juce::dontSendNotification);
        setSize (560, 420);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        auto row = r.removeFromTop (26); presetL.setBounds (row.removeFromLeft (70)); presetBox.setBounds (row); r.removeFromTop (6);
        stepsSl.setBounds (r.removeFromTop (24).withTrimmedLeft (70)); r.removeFromTop (4);
        nowL.setBounds (r.removeFromTop (34)); r.removeFromTop (4);
        readL.setBounds (r.removeFromTop (80)); r.removeFromTop (4);
        convertTgl.setBounds (r.removeFromTop (24)); r.removeFromTop (8);
        auto b = r.removeFromTop (30);
        applyBtn.setBounds (b.removeFromLeft (150)); b.removeFromLeft (8); sclBtn.setBounds (b.removeFromLeft (110)); b.removeFromLeft (8); writeBtn.setBounds (b.removeFromLeft (220));
        r.removeFromTop (8);
        infoL.setBounds (r);
    }

private:
    void showTexts()
    {
        nowL.setText ("In use now: " + tuningDescribe (song.tuning).upToFirstOccurrenceOf ("  Steps", false, false), juce::dontSendNotification);
        readL.setText ("Chosen: " + tuningDescribe (pending), juce::dontSendNotification);
        stepsSl.setEnabled (presetBox.getSelectedId() == equalId());
    }
    static int equalId() { for (int i = 0; i < (int) tuningPresets().size(); ++i) if (juce::String (tuningPresets()[(size_t) i].name).startsWith ("Equal steps")) return i + 1; return 0; }
    void choose()
    {
        const int id = presetBox.getSelectedId();
        if (id < 1) return;
        const auto& d = tuningPresets()[(size_t) id - 1];
        pending = id == equalId() ? tuningFromDef (d, (int) stepsSl.getValue()) : tuningFromDef (d);
        showTexts();
    }
    void apply()
    {
        const int moved = tuningApply (song, pending, convertTgl.getToggleState());
        showTexts();
        const auto msg = "Tuning: " + juce::String (pending.label) + (moved > 0 ? " (" + juce::String (moved) + " notes moved a whole period to stay in range)" : juce::String());
        infoL.setText (msg + ". The note column now shows the step and the period (for example 134 = step 13 in period 4); middle C is step 0 of period 4.", juce::dontSendNotification);
        if (status) status (msg);
        if (onChanged) onChanged();
    }
    void loadScala()
    {
        chooser = std::make_unique<juce::FileChooser> ("Load a Scala scale", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.scl", true);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe = juce::Component::SafePointer<TuningDialog> (this)] (const juce::FileChooser& fc)
        {
            if (safe == nullptr || fc.getResult() == juce::File()) return;
            const auto f = fc.getResult();
            Tuning t; juce::String why;
            if (f.getSize() > 1024 * 256 || ! parseScala (f.loadFileAsString(), t, why)) { safe->infoL.setText ("Could not use " + f.getFileName() + ": " + (why.isEmpty() ? juce::String ("not a Scala file") : why), juce::dontSendNotification); return; }
            safe->pending = t; safe->presetBox.setSelectedId (0, juce::dontSendNotification); safe->presetBox.setText ("Scala file: " + f.getFileNameWithoutExtension(), juce::dontSendNotification); safe->showTexts();
        });
    }
    // an upward run of the chosen scale (one period and the note on top), one note per row, from the cursor
    void writeScale()
    {
        const Tuning tu = song.tuning;
        const int n = tu.steps + 1;
        int placed = 0;
        grid.edit ([&] (Pattern& p)
        {
            const int t = juce::jlimit (0, song.numTracks - 1, grid.cursorTrack);
            const int lowest = juce::jlimit (0, 127 - tu.steps, tu.ref);
            for (int i = 0; i < n && grid.cursorRow + i < p.numRows; ++i)
            {
                auto& c = p.at (grid.cursorRow + i, t);
                c = Cell {}; c.note = lowest + i; c.inst = grid.currentInst; c.vol = 110; ++placed;
            }
        });
        infoL.setText (placed > 0 ? "Wrote " + juce::String (placed) + " notes of the tuning in use (" + juce::String (song.tuning.label) + "), one per row from the cursor, starting at middle C. Press \"Use this tuning\" first to hear another one."
                                  : juce::String ("Nothing written."), juce::dontSendNotification);
    }

    Song& song;
    TrackerGrid& grid;
    Tuning pending;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Label presetL, nowL, readL, infoL;
    juce::ComboBox presetBox;
    juce::Slider stepsSl;
    juce::ToggleButton convertTgl;
    juce::TextButton applyBtn, sclBtn, writeBtn;
};

class RiffDialog : public juce::Component
{
public:
    std::function<void()> onChanged;
    std::function<void (const juce::String&)> status;

    RiffDialog (Song& s, TrackerGrid& g) : song (s), grid (g)
    {
        auto lab = [this] (juce::Label& l, const juce::String& t) { l.setText (t, juce::dontSendNotification); addAndMakeVisible (l); };
        lab (styleL, "Riff style:"); lab (scopeL, "Tracks:"); lab (densL, "Gaps filled:"); lab (maxL, "Notes per riff:"); lab (reachL, "Reach (steps):"); lab (volL, "Volume:"); lab (infoL, {});
        for (int i = 0; i < 4; ++i) styleBox.addItem (riffStyleName (i), i + 1);
        styleBox.setSelectedId (1, juce::dontSendNotification);
        scopeBox.addItem ("The cursor track (all its columns)", 1); scopeBox.addItem ("All tracks", 2); scopeBox.setSelectedId (1, juce::dontSendNotification);
        auto sl = [this] (juce::Slider& x, double lo, double hi, double v, const char* suffix) { x.setSliderStyle (juce::Slider::LinearHorizontal); x.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 20); x.setRange (lo, hi, 1.0); x.setValue (v, juce::dontSendNotification); x.setTextValueSuffix (suffix); addAndMakeVisible (x); };
        sl (dens, 5, 100, 60, " %"); sl (maxN, 1, 4, 3, ""); sl (reach, 1, 12, 3, ""); sl (vol, 10, 100, 70, " %");
        selTgl.setButtonText ("Only inside the selected rows (when there is a selection)"); selTgl.setToggleState (true, juce::dontSendNotification);
        goBtn.setButtonText ("Add microtonal riffs"); goBtn.onClick = [this] { run(); };
        for (auto* c : std::initializer_list<juce::Component*> { &styleBox, &scopeBox, &selTgl, &goBtn }) addAndMakeVisible (c);
        infoL.setJustificationType (juce::Justification::topLeft);
        infoL.setText ("Fills the empty rows between two notes you already placed with short slides, trills and approach notes on the in-between steps of the tuning "
                       "(with the standard tuning the song first changes to quarter tones, keeping every note where it sounds). Every press writes a new variation; Ctrl+Z takes the last one back.", juce::dontSendNotification);
        setSize (520, 390);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        auto line = [&] (juce::Label& l, juce::Component& c) { auto row = r.removeFromTop (26); l.setBounds (row.removeFromLeft (110)); c.setBounds (row); r.removeFromTop (6); };
        line (styleL, styleBox); line (scopeL, scopeBox); line (densL, dens); line (maxL, maxN); line (reachL, reach); line (volL, vol);
        selTgl.setBounds (r.removeFromTop (24)); r.removeFromTop (8);
        goBtn.setBounds (r.removeFromBottom (32).removeFromRight (190)); r.removeFromBottom (6);
        infoL.setBounds (r);
    }

private:
    void run()
    {
        juce::String pre;
        if (song.tuning.standard())
        {
            const int moved = tuningApply (song, tuningFromDef (tuningPresets()[1]), true);
            pre = "Tuning changed to 24 equal steps (quarter tones)" + juce::String (moved > 0 ? ", " + juce::String (moved) + " notes moved a period" : "") + ". ";
        }
        RiffParams rp;
        rp.style = styleBox.getSelectedId() - 1; rp.density = (int) dens.getValue(); rp.maxNotes = (int) maxN.getValue(); rp.reach = (int) reach.getValue(); rp.volume = (int) vol.getValue();
        if (scopeBox.getSelectedId() == 1) { const int lead = song.leaderOf (juce::jlimit (0, song.numTracks - 1, grid.cursorTrack)); rp.t0 = lead; rp.t1 = lead + song.columnsOf (lead) - 1; }
        else { rp.t0 = 0; rp.t1 = song.numTracks - 1; }
        int r0, r1, t0, t1;
        if (selTgl.getToggleState() && grid.getSelection (r0, r1, t0, t1)) { rp.r0 = r0; rp.r1 = r1; if (scopeBox.getSelectedId() == 1) { rp.t0 = juce::jmax (rp.t0, t0); rp.t1 = juce::jmin (rp.t1, t1); } }
        rp.seed = (unsigned) juce::Random::getSystemRandom().nextInt();
        int n = 0;
        const Tuning tu = song.tuning;
        grid.edit ([&] (Pattern& p) { n = microRiffs (p, tu, rp); });
        const auto msg = pre + (n > 0 ? "Added " + juce::String (n) + " microtonal notes." : juce::String ("No room: there must be an empty row between two notes."));
        infoL.setText (msg + " Press again for another variation, Ctrl+Z to go back.", juce::dontSendNotification);
        if (status) status (msg);
        if (onChanged) onChanged();
    }

    Song& song;
    TrackerGrid& grid;
    juce::Label styleL, scopeL, densL, maxL, reachL, volL, infoL;
    juce::ComboBox styleBox, scopeBox;
    juce::Slider dens, maxN, reach, vol;
    juce::ToggleButton selTgl;
    juce::TextButton goBtn;
};
}
