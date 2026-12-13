#pragma once
#include "Song.h"
#include <cmath>

namespace tk
{
// Chord vocabulary, parsing ("Am7", "F#m", "C/E", "Bbmaj7") and the note maths of the chord track.
struct ChordType { const char* name; std::vector<int> iv; };

inline const std::vector<ChordType>& chordTypes()
{
    static const std::vector<ChordType> t = {
        { "", { 0, 4, 7 } }, { "m", { 0, 3, 7 } }, { "7", { 0, 4, 7, 10 } }, { "maj7", { 0, 4, 7, 11 } }, { "m7", { 0, 3, 7, 10 } },
        { "dim", { 0, 3, 6 } }, { "aug", { 0, 4, 8 } }, { "sus2", { 0, 2, 7 } }, { "sus4", { 0, 5, 7 } }, { "6", { 0, 4, 7, 9 } },
        { "m6", { 0, 3, 7, 9 } }, { "9", { 0, 4, 7, 10, 14 } }, { "maj9", { 0, 4, 7, 11, 14 } }, { "m9", { 0, 3, 7, 10, 14 } },
        { "add9", { 0, 4, 7, 14 } }, { "m7b5", { 0, 3, 6, 10 } }, { "dim7", { 0, 3, 6, 9 } }, { "5", { 0, 7 } },
        { "7sus4", { 0, 5, 7, 10 } }, { "mmaj7", { 0, 3, 7, 11 } } };
    return t;
}

inline const char* pitchClassName (int pc)
{
    static const char* n[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return n[((pc % 12) + 12) % 12];
}

inline juce::String chordName (const ChordMark& m)
{
    const auto& ts = chordTypes();
    auto s = juce::String (pitchClassName (m.root)) + ts[(size_t) juce::jlimit (0, (int) ts.size() - 1, m.type)].name;
    if (m.bass >= 0 && m.bass % 12 != m.root % 12) s << "/" << pitchClassName (m.bass);
    return s;
}

inline bool parseChord (juce::String text, ChordMark& out)
{
    text = text.trim();
    if (text.isEmpty()) return false;
    static const int base[7] = { 9, 11, 0, 2, 4, 5, 7 }; // A..G
    auto readNote = [&] (const juce::String& s, int& pos, int& pc)
    {
        if (pos >= s.length()) return false;
        const auto ch = juce::CharacterFunctions::toUpperCase (s[pos]);
        if (ch < 'A' || ch > 'G') return false;
        pc = base[ch - 'A']; ++pos;
        if (pos < s.length() && (s[pos] == '#')) { ++pc; ++pos; }
        else if (pos < s.length() && s[pos] == 'b' && (pos + 1 >= s.length() || s[pos + 1] != 'b')) { --pc; ++pos; }
        pc = ((pc % 12) + 12) % 12;
        return true;
    };
    int pos = 0, root = 0;
    if (! readNote (text, pos, root)) return false;
    auto rest = text.substring (pos);
    int bass = -1;
    const int slash = rest.indexOfChar ('/');
    if (slash >= 0)
    {
        int bp = 0, bpc = 0;
        const auto bs = rest.substring (slash + 1);
        if (! readNote (bs, bp, bpc) || bp != bs.length()) return false;
        bass = bpc; rest = rest.substring (0, slash);
    }
    struct Alias { const char* a; const char* real; };
    static const Alias aliases[] = { { "maj", "" }, { "major", "" }, { "min", "m" }, { "minor", "m" }, { "-", "m" }, { "min7", "m7" }, { "-7", "m7" },
                                     { "M7", "maj7" }, { "maj", "" }, { "o", "dim" }, { "o7", "dim7" }, { "+", "aug" }, { "sus", "sus4" },
                                     { "min9", "m9" }, { "min6", "m6" }, { "m7-5", "m7b5" }, { "dom7", "7" } };
    for (auto& al : aliases) if (rest == al.a) { rest = al.real; break; }
    const auto& ts = chordTypes();
    for (int i = 0; i < (int) ts.size(); ++i)
        if (rest == ts[(size_t) i].name)
        {
            out.root = root; out.type = i; out.bass = bass;
            return true;
        }
    return false;
}

// Pitch classes of the chord as a 12 bit mask.
inline int chordMask (const ChordMark& m)
{
    int mask = 0;
    for (int iv : chordTypes()[(size_t) juce::jlimit (0, (int) chordTypes().size() - 1, m.type)].iv) mask |= 1 << ((m.root + iv) % 12);
    if (m.bass >= 0) mask |= 1 << (m.bass % 12);
    return mask;
}

// The chord sounding at a row (the last mark at or before it), or nullptr.
inline const ChordMark* chordAt (const Pattern& p, int row)
{
    const ChordMark* cur = nullptr;
    for (auto& m : p.chords) { if (m.row <= row) cur = &m; else break; }
    return cur;
}

inline int snapToChord (int note, const ChordMark& m)
{
    const int mask = chordMask (m);
    if (mask == 0) return note;
    for (int d = 0; d < 12; ++d)
    {
        const int up = note + d, down = note - d;
        if (up >= 0 && up < 128 && (mask >> (up % 12)) & 1) return up;
        if (down >= 0 && (mask >> (down % 12)) & 1) return down;
    }
    return note;
}

// The chord's bass note (its slash bass, else the root) nearest to the note.
inline int chordBassNear (int note, const ChordMark& m)
{
    const int pc = m.bass >= 0 ? m.bass % 12 : m.root % 12;
    int best = note, bd = 99;
    for (int n = juce::jmax (0, note - 6); n <= juce::jmin (127, note + 6); ++n)
        if (n % 12 == pc && std::abs (n - note) < bd) { bd = std::abs (n - note); best = n; }
    return best;
}

// Chord tones (MIDI notes) of a chord at or above `lowest`, ascending, covering `count` notes.
inline std::vector<int> chordNotesFrom (const ChordMark& m, int lowest, int count)
{
    std::vector<int> out;
    const auto& iv = chordTypes()[(size_t) juce::jlimit (0, (int) chordTypes().size() - 1, m.type)].iv;
    std::vector<int> pcs;
    for (int i : iv) pcs.push_back ((m.root + i) % 12);
    for (int n = lowest; n < 120 && (int) out.size() < count; ++n)
        for (int pc : pcs) if (n % 12 == pc) { out.push_back (n); break; }
    return out;
}

// Best matching chord for a pitch-class histogram (weights per pitch class); lowestPc (or -1) adds a bonus for the bass note.
inline bool detectChord (const float (&w)[12], int lowestPc, ChordMark& out)
{
    float total = 0.0f;
    for (float x : w) total += x;
    if (total <= 0.0f) return false;
    static const int allowed[] = { 0, 1, 2, 3, 4, 5, 16 }; // maj, m, 7, maj7, m7, dim, dim7
    float best = -1e9f;
    for (int root = 0; root < 12; ++root)
        for (int ti : allowed)
        {
            const auto& iv = chordTypes()[(size_t) ti].iv;
            int mask = 0;
            for (int i : iv) mask |= 1 << ((root + i) % 12);
            float in = 0.0f, outside = 0.0f;
            for (int pc = 0; pc < 12; ++pc) ((mask >> pc) & 1 ? in : outside) += w[pc];
            float score = in - 0.9f * outside - 0.04f * total * (float) (iv.size() - 3); // fewer notes preferred
            if (lowestPc == root) score += 0.15f * total;
            if (w[root] <= 0.0f) score -= 0.3f * total; // root should be present
            if (score > best) { best = score; out.root = root; out.type = ti; out.bass = -1; }
        }
    return best > 0.2f * total;
}
}
