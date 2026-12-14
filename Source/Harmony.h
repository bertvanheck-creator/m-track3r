#pragma once
#include "Evolve.h"

namespace tk
{
// Chord triads / sevenths built on the degrees of a scale.
inline ChordMark chordOnDegree (int scaleIdx, int keyRoot, int degree, bool sevenths)
{
    const auto& sc = melodyScales()[(size_t) juce::jlimit (0, (int) melodyScales().size() - 1, scaleIdx)].notes;
    ChordMark m;
    const int n = (int) sc.size();
    if (n < 5) { m.root = keyRoot % 12; return m; }
    const int r = sc[(size_t) (degree % n)];
    m.root = (keyRoot + r) % 12;
    auto iv = [&] (int steps) { return ((sc[(size_t) ((degree + steps) % n)] - r) % 12 + 12) % 12; };
    std::vector<int> want { 0, iv (2), iv (4) };
    if (sevenths) want.push_back (iv (6));
    const auto& ts = chordTypes();
    for (int i = 0; i < (int) ts.size(); ++i)
    {
        if (ts[(size_t) i].iv.size() != want.size()) continue;
        bool same = true;
        for (size_t k = 0; k < want.size(); ++k) same &= (ts[(size_t) i].iv[k] % 12) == want[k];
        if (same) { m.type = i; return m; }
    }
    m.type = want[1] == 3 ? 1 : 0;
    return m;
}

// Detects a chord for every window of `window` rows from the notes of a pattern (all tracks) and merges repeats.
inline std::vector<ChordMark> detectChords (const Pattern& p, int numTracks, int window)
{
    std::vector<ChordMark> out;
    window = juce::jmax (1, window);
    for (int r0 = 0; r0 < p.numRows; r0 += window)
    {
        float w[12] = {};
        int lowest = 999;
        for (int r = r0; r < juce::jmin (p.numRows, r0 + window); ++r)
            for (int t = 0; t < numTracks; ++t)
            {
                const auto& c = p.at (r, t);
                if (c.note < 0) continue;
                w[c.note % 12] += (c.vol >= 0 ? (float) c.vol / 128.0f : 1.0f) * (r == r0 ? 1.6f : 1.0f);
                lowest = juce::jmin (lowest, c.note);
            }
        ChordMark m;
        m.row = r0;
        if (detectChord (w, lowest < 999 ? lowest % 12 : -1, m))
            if (out.empty() || out.back().root != m.root || out.back().type != m.type) out.push_back (m);
    }
    return out;
}

enum ChordStyle { CsBassBeat, CsBassOct, CsArpUp, CsArpUpDown, CsStabs, CsHeld, CsNumStyles };
inline const char* chordStyleName (int s)
{
    static const char* n[CsNumStyles] = { "Bass: root on every beat", "Bass: root and octave (off-beat bounce)", "Arpeggio up (16ths)", "Arpeggio up and down (8ths)",
                                          "Stabs: chord on the beat (needs columns)", "Held chords (needs columns)" };
    return n[juce::jlimit (0, (int) CsNumStyles - 1, s)];
}
inline int chordStyleVoices (int s) { return s == CsStabs || s == CsHeld ? 4 : 1; }

// Plays the chord track on a lane (and the columns after it): replaces what was there. Returns the number of notes.
inline int generateFromChords (Pattern& p, int lane, int voices, int style, int octave, int inst, int lpb)
{
    if (p.chords.empty()) return 0;
    for (int r = 0; r < p.numRows; ++r) for (int v = 0; v < voices; ++v) p.at (r, lane + v) = Cell {};
    const int low = 12 * (octave + 1);
    int count = 0;
    auto put = [&] (int r, int v, int note, int vol)
    {
        if (r < 0 || r >= p.numRows) return;
        Cell c; c.note = note; c.inst = inst; c.vol = vol;
        p.at (r, lane + v) = c; ++count;
    };
    for (size_t i = 0; i < p.chords.size(); ++i)
    {
        const auto& m = p.chords[i];
        const int end = i + 1 < p.chords.size() ? p.chords[i + 1].row : p.numRows;
        const int rootNote = [&] { const int pc = m.bass >= 0 ? m.bass : m.root; int n = low + pc; return n > low + 11 ? n - 12 : n; }();
        const auto notes = chordNotesFrom (m, low, 4);
        if (notes.empty()) continue;
        switch (style)
        {
            case CsBassBeat:
                for (int r = m.row; r < end; r += lpb) put (r, 0, rootNote, r == m.row ? 124 : 104);
                break;
            case CsBassOct:
                for (int r = m.row; r < end; r += lpb)
                {
                    put (r, 0, rootNote, r == m.row ? 124 : 108);
                    if (r + lpb / 2 < end) put (r + juce::jmax (1, lpb / 2), 0, rootNote + 12, 90);
                }
                break;
            case CsArpUp:
                for (int r = m.row, k = 0; r < end; ++r, ++k) put (r, 0, notes[(size_t) k % notes.size()] + 12, r % lpb == 0 ? 112 : 92);
                break;
            case CsArpUpDown:
            {
                std::vector<int> seq = notes;
                for (int k = (int) notes.size() - 2; k >= 1; --k) seq.push_back (notes[(size_t) k]);
                const int step = juce::jmax (1, lpb / 2);
                for (int r = m.row, k = 0; r < end; r += step, ++k) put (r, 0, seq[(size_t) k % seq.size()] + 12, r % lpb == 0 ? 112 : 92);
                break;
            }
            case CsStabs:
                for (int hit : { 0, lpb * 3 / 2, lpb * 3 })
                    if (m.row + hit < end)
                        for (int v = 0; v < juce::jmin (voices, (int) notes.size()); ++v) put (m.row + hit, v, notes[(size_t) v] + 12, hit == 0 ? 112 : 96);
                break;
            case CsHeld:
                for (int v = 0; v < juce::jmin (voices, (int) notes.size()); ++v)
                {
                    put (m.row, v, notes[(size_t) v] + 12, 100);
                    if (end - 1 > m.row && end - 1 < p.numRows) { Cell off; off.note = kNoteOff; p.at (end - 1, lane + v) = off; }
                }
                break;
            default: break;
        }
    }
    return count;
}

// Rewrites the notes of the lanes so they follow the chord track (mode 1 = nearest chord tone, 2 = chord bass).
inline int bakeChordMode (Pattern& p, int lane0, int lane1, int mode)
{
    int n = 0;
    for (int r = 0; r < p.numRows; ++r)
        if (const auto* cm = chordAt (p, r))
            for (int t = lane0; t <= lane1; ++t)
            {
                auto& c = p.at (r, t);
                if (c.note < 0) continue;
                const int nn = mode == 1 ? snapToChord (c.note, *cm) : chordBassNear (c.note, *cm);
                if (nn != c.note) { c.note = nn; ++n; }
            }
    return n;
}

//==============================================================================
class ChordDialog : public juce::Component
{
public:
    std::function<void (int lane, int voices)> ensureColumns;
    std::function<void()> onChanged;

    ChordDialog (Song& s, TrackerGrid& g) : song (s), grid (g)
    {
        auto setup = [this] (juce::Label& l, const juce::String& t) { l.setText (t, juce::dontSendNotification); addAndMakeVisible (l); };
        setup (listL, "Chords of this pattern  (one per line: row  chord, e.g.  0  Am7 / 16  F / 32  C/E):");
        setup (keyL, "Fill with a progression:"); setup (perL, "Chord length:");
        setup (styleL, "Play the chords on the cursor track as:"); setup (octL, "Octave:");
        setup (followL, "Cursor track follows the chords:"); setup (msgL, {});
        chords.setMultiLine (true, false); chords.setReturnKeyStartsNewLine (true);
        chords.setFont (monoFont (14.0f));
        addAndMakeVisible (chords);
        for (int i = 0; i < 12; ++i) keyBox.addItem (pitchClassName (i), i + 1);
        keyBox.setSelectedId (1, juce::dontSendNotification);
        modeBox.addItem ("Major", 1); modeBox.addItem ("Natural minor", 2); modeBox.addItem ("Dorian", 3); modeBox.addItem ("Mixolydian", 4);
        modeBox.setSelectedId (1, juce::dontSendNotification);
        for (int i = 0; i < (int) melodyProgressions().size(); ++i) progBox.addItem (melodyProgressions()[(size_t) i].name, i + 1);
        progBox.setSelectedId (1, juce::dontSendNotification);
        perBox.addItem ("2 beats", 1); perBox.addItem ("1 bar", 2); perBox.addItem ("2 bars", 3);
        perBox.setSelectedId (2, juce::dontSendNotification);
        sevTgl.setButtonText ("7ths");
        for (int i = 0; i < CsNumStyles; ++i) styleBox.addItem (chordStyleName (i), i + 1);
        styleBox.setSelectedId (1, juce::dontSendNotification);
        for (int o = 1; o <= 6; ++o) octBox.addItem (juce::String (o), o);
        octBox.setSelectedId (2, juce::dontSendNotification);
        followBox.addItem ("Off (notes play as written)", 1); followBox.addItem ("Snap to the nearest chord tone", 2); followBox.addItem ("Play the chord bass note", 3);
        followBox.onChange = [this] { setFollow(); };
        reloadBtn.setButtonText ("Reload"); applyBtn.setButtonText ("Apply chords"); detectBtn.setButtonText ("Detect from the notes");
        fillBtn.setButtonText ("Fill"); genBtn.setButtonText ("Write notes"); bakeBtn.setButtonText ("Bake into the notes"); clearBtn.setButtonText ("Remove chords");
        for (auto* c : std::initializer_list<juce::Component*> { &keyBox, &modeBox, &progBox, &perBox, &sevTgl, &styleBox, &octBox, &followBox, &reloadBtn, &applyBtn, &detectBtn, &fillBtn, &genBtn, &bakeBtn, &clearBtn })
            addAndMakeVisible (c);
        reloadBtn.onClick = [this] { reload(); };
        applyBtn.onClick = [this] { apply(); };
        clearBtn.onClick = [this] { chords.setText ({}); apply(); };
        detectBtn.onClick = [this] { detect(); };
        fillBtn.onClick = [this] { fill(); };
        genBtn.onClick = [this] { write(); };
        bakeBtn.onClick = [this] { bake(); };
        msgL.setJustificationType (juce::Justification::topLeft);
        reload();
        syncFollow();
        setSize (580, 640);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        listL.setBounds (r.removeFromTop (20));
        chords.setBounds (r.removeFromTop (130)); r.removeFromTop (6);
        {
            auto row = r.removeFromTop (28);
            reloadBtn.setBounds (row.removeFromLeft (80)); row.removeFromLeft (6);
            applyBtn.setBounds (row.removeFromLeft (120)); row.removeFromLeft (6);
            detectBtn.setBounds (row.removeFromLeft (170)); row.removeFromLeft (6);
            clearBtn.setBounds (row.removeFromLeft (130));
            r.removeFromTop (14);
        }
        keyL.setBounds (r.removeFromTop (20));
        {
            auto row = r.removeFromTop (28);
            keyBox.setBounds (row.removeFromLeft (64)); row.removeFromLeft (6);
            modeBox.setBounds (row.removeFromLeft (130)); row.removeFromLeft (6);
            progBox.setBounds (row.removeFromLeft (210)); row.removeFromLeft (6);
            sevTgl.setBounds (row.removeFromLeft (70));
            r.removeFromTop (6);
        }
        {
            auto row = r.removeFromTop (28);
            perL.setBounds (row.removeFromLeft (100)); perBox.setBounds (row.removeFromLeft (110)); row.removeFromLeft (10);
            fillBtn.setBounds (row.removeFromLeft (80));
            r.removeFromTop (14);
        }
        styleL.setBounds (r.removeFromTop (20));
        {
            auto row = r.removeFromTop (28);
            styleBox.setBounds (row.removeFromLeft (290)); row.removeFromLeft (6);
            octL.setBounds (row.removeFromLeft (52)); octBox.setBounds (row.removeFromLeft (54)); row.removeFromLeft (8);
            genBtn.setBounds (row.removeFromLeft (110));
            r.removeFromTop (14);
        }
        followL.setBounds (r.removeFromTop (20));
        {
            auto row = r.removeFromTop (28);
            followBox.setBounds (row.removeFromLeft (290)); row.removeFromLeft (6);
            bakeBtn.setBounds (row.removeFromLeft (150));
            r.removeFromTop (10);
        }
        msgL.setBounds (r);
    }

private:
    Pattern* pattern()
    {
        if (song.order.empty()) return nullptr;
        return &song.patterns[(size_t) song.order[(size_t) juce::jlimit (0, (int) song.order.size() - 1, grid.orderIndex)]];
    }

    void say (const juce::String& s) { msgL.setText (s, juce::dontSendNotification); }

    void reload()
    {
        juce::String t;
        if (auto* p = pattern()) for (auto& m : p->chords) t << juce::String (m.row) << "  " << chordName (m) << "\n";
        chords.setText (t);
        say (t.isEmpty() ? "This pattern has no chords yet. Type some, fill a progression or detect them from the notes." : "");
    }

    void showMarks (const std::vector<ChordMark>& v)
    {
        juce::String t;
        for (auto& m : v) t << juce::String (m.row) << "  " << chordName (m) << "\n";
        chords.setText (t);
    }

    bool parseText (std::vector<ChordMark>& out, int numRows)
    {
        auto lines = juce::StringArray::fromLines (chords.getText());
        int ln = 0;
        for (auto& line : lines)
        {
            ++ln;
            line = line.trim();
            if (line.isEmpty()) continue;
            auto toks = juce::StringArray::fromTokens (line, " \t,;", "");
            toks.removeEmptyStrings();
            if (toks.size() < 2 || ! toks[0].containsOnly ("0123456789")) { say ("Line " + juce::String (ln) + ": expected a row number and a chord, like  16  Fm7"); return false; }
            ChordMark m;
            if (! parseChord (toks[1], m)) { say ("Line " + juce::String (ln) + ": cannot read the chord \"" + toks[1] + "\". Try C, Am, F#m7, Bbmaj7, Dsus4, G7, C/E."); return false; }
            m.row = toks[0].getIntValue();
            if (m.row >= numRows) { say ("Line " + juce::String (ln) + ": the pattern has only " + juce::String (numRows) + " rows (0 - " + juce::String (numRows - 1) + ")."); return false; }
            out.push_back (m);
        }
        std::stable_sort (out.begin(), out.end(), [] (const ChordMark& a, const ChordMark& b) { return a.row < b.row; });
        return true;
    }

    void apply()
    {
        auto* p = pattern();
        if (p == nullptr) return;
        std::vector<ChordMark> v;
        if (! parseText (v, p->numRows)) return;
        { const juce::ScopedLock sl (song.lock); p->chords = v; }
        say (v.empty() ? "Chords removed." : juce::String ((int) v.size()) + " chords set. Now play them on a track, or make a track follow them.");
        if (onChanged) onChanged();
    }

    void detect()
    {
        auto* p = pattern();
        if (p == nullptr) return;
        const int lpb = juce::jmax (1, song.lpb);
        const int window = perBox.getSelectedId() == 1 ? lpb * 2 : perBox.getSelectedId() == 2 ? song.rowsPerBar() : song.rowsPerBar() * 2;
        const auto v = detectChords (*p, song.numTracks, window);
        showMarks (v);
        say (v.empty() ? "No clear chords found: the pattern has too few notes." : "Detected " + juce::String ((int) v.size()) + " chords (one per " + perBox.getText() + "). Check them and press Apply chords.");
    }

    void fill()
    {
        auto* p = pattern();
        if (p == nullptr) return;
        const int lpb = juce::jmax (1, song.lpb);
        const int len = perBox.getSelectedId() == 1 ? lpb * 2 : perBox.getSelectedId() == 2 ? song.rowsPerBar() : song.rowsPerBar() * 2;
        static const int scaleIdx[] = { 0, 1, 2, 5 };
        const int sc = scaleIdx[juce::jlimit (0, 3, modeBox.getSelectedId() - 1)];
        const auto& prog = melodyProgressions()[(size_t) juce::jmax (0, progBox.getSelectedId() - 1)];
        std::vector<ChordMark> v;
        for (int r = 0, i = 0; r < p->numRows; r += len, ++i)
        {
            auto m = chordOnDegree (sc, keyBox.getSelectedId() - 1, prog.deg[(size_t) (i % 4)], sevTgl.getToggleState());
            m.row = r; v.push_back (m);
        }
        showMarks (v);
        say ("Progression filled in. Press Apply chords to use it.");
    }

    void write()
    {
        auto* p = pattern();
        if (p == nullptr) return;
        if (p->chords.empty()) { say ("Apply some chords first."); return; }
        const int style = styleBox.getSelectedId() - 1, lane = juce::jlimit (0, song.numTracks - 1, grid.cursorTrack);
        int voices = chordStyleVoices (style);
        if (voices > 1 && ensureColumns) ensureColumns (lane, voices);
        const int leader = song.leaderOf (lane);
        voices = juce::jmin (voices, leader + song.columnsOf (leader) - lane);
        int inst = song.tracks[(size_t) leader].inst;
        if (inst < 0 || inst >= (int) song.instruments.size()) inst = juce::jmax (0, grid.currentInst);
        const int oct = octBox.getSelectedId() + (style >= CsArpUp ? 1 : 0), lpb = juce::jmax (1, song.lpb);
        int n = 0;
        grid.edit ([&] (Pattern& pp) { n = generateFromChords (pp, lane, voices, style, oct, inst, lpb); });
        say ("Wrote " + juce::String (n) + " notes on track " + juce::String (lane) + ". Ctrl+Z undoes it.");
    }

    void bake()
    {
        auto* p = pattern();
        if (p == nullptr || p->chords.empty()) { say ("Apply some chords first."); return; }
        const int mode = followBox.getSelectedId() - 1;
        if (mode == 0) { say ("Choose \"Snap to the nearest chord tone\" or \"Play the chord bass note\" first."); return; }
        const int lead = song.leaderOf (juce::jlimit (0, song.numTracks - 1, grid.cursorTrack));
        int n = 0;
        grid.edit ([&] (Pattern& pp) { n = bakeChordMode (pp, lead, lead + song.columnsOf (lead) - 1, mode); });
        say ("Changed " + juce::String (n) + " notes to fit the chords.");
    }

    void setFollow()
    {
        const int lead = song.leaderOf (juce::jlimit (0, song.numTracks - 1, grid.cursorTrack));
        { const juce::ScopedLock sl (song.lock); song.tracks[lead].chordMode = followBox.getSelectedId() - 1; }
        say (song.tracks[lead].chordMode == 0 ? trackTitle (song, lead) + " plays its notes as written."
                                              : trackTitle (song, lead) + " now follows the chords while playing: your notes stay as written, but they are bent to the chord that sounds.");
    }

    void syncFollow()
    {
        const int lead = song.leaderOf (juce::jlimit (0, song.numTracks - 1, grid.cursorTrack));
        followBox.setSelectedId (song.tracks[lead].chordMode + 1, juce::dontSendNotification);
    }

    Song& song;
    TrackerGrid& grid;
    juce::Label listL, keyL, perL, styleL, octL, followL, msgL;
    juce::TextEditor chords;
    juce::ComboBox keyBox, modeBox, progBox, perBox, styleBox, octBox, followBox;
    juce::ToggleButton sevTgl;
    juce::TextButton reloadBtn, applyBtn, detectBtn, fillBtn, genBtn, bakeBtn, clearBtn;
};
}
