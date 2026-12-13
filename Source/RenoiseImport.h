#pragma once
// The Renoise (.xrns) importer (rewritten in 0.3.190). Included by Import.cpp only, after its helpers (setFx, commit).
#include <atomic>
#include <thread>
#include "RenoiseBake.h"
#include "RenoiseTracks.h"
#include <set>

namespace tk
{
namespace rns
{
inline int hexVal (const juce::String& s)   // two hex digits, -1 when it is something else
{
    if (s.length() != 2) return -1;
    int v = 0;
    for (int i = 0; i < 2; ++i)
    {
        const auto ch = s[i];
        int d;
        if (ch >= '0' && ch <= '9') d = ch - '0';
        else if (ch >= 'A' && ch <= 'F') d = ch - 'A' + 10;
        else if (ch >= 'a' && ch <= 'f') d = ch - 'a' + 10;
        else return -1;
        v = v * 16 + d;
    }
    return v;
}

inline int parseNote (const juce::String& s)   // Renoise note number (C-4 = 48), kNoteOff, or kNone
{
    if (s.isEmpty() || s.startsWith ("-") || s.startsWith (".")) return kNone;
    if (s.startsWithIgnoreCase ("OFF")) return kNoteOff;
    if (s.length() < 3) return kNone;
    static const char* names[] = { "C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-" };
    int semi = -1;
    for (int i = 0; i < 12; ++i)
        if (s[0] == (juce::juce_wchar) names[i][0] && s[1] == (juce::juce_wchar) names[i][1]) semi = i;
    if (semi < 0 || s[2] < '0' || s[2] > '9') return kNone;
    return (s[2] - '0') * 12 + semi;
}

inline const juce::XmlElement* findFirst (const juce::XmlElement* e, const char* tag)
{
    if (e == nullptr) return nullptr;
    if (e->hasTagName (tag)) return e;
    for (auto* c = e->getFirstChildElement(); c != nullptr; c = c->getNextElement())
        if (auto* r = findFirst (c, tag)) return r;
    return nullptr;
}

inline juce::String sub (const juce::XmlElement* e, const char* tag, const juce::String& def = {})
{
    if (e == nullptr) return def;
    if (auto* c = e->getChildByName (tag)) return c->getAllSubText().trim();
    return def;
}

inline int trailingNumber (const juce::String& s, const juce::String& key)
{
    const int i = s.indexOfIgnoreCase (key); // first hit: a sample / instrument NAME may itself contain "Sample" or "Instrument"
    if (i < 0) return -1;
    int j = i + key.length(), v = 0, n = 0;
    while (j < s.length() && s[j] >= '0' && s[j] <= '9') { v = v * 10 + (s[j] - '0'); ++j; ++n; }
    return n > 0 ? v : -1;
}

// One note column of a pattern line (or of a phrase line)
struct Col
{
    int note = kNone, inst = -1, vol = -1, pan = -1, delay = 0, sfxVal = 0;
    juce::String volCmd, panCmd, sfx;
    bool empty() const { return note == kNone && volCmd.isEmpty() && panCmd.isEmpty() && sfx.isEmpty() && vol < 0 && pan < 0; }
};

inline Col readColumn (const juce::XmlElement* nc)
{
    Col c;
    c.note = parseNote (sub (nc, "Note"));
    const int ins = hexVal (sub (nc, "Instrument"));
    if (ins >= 0 && ins < 255) c.inst = ins;
    auto column = [] (const juce::String& s, int& value, juce::String& cmd)
    {
        if (s.isEmpty() || s == "..") return;
        const int v = hexVal (s);
        if (v >= 0 && v <= 128) value = v;
        else if (s.length() == 2 && ! s.startsWith (".")) cmd = s.toUpperCase();
    };
    column (sub (nc, "Volume"), c.vol, c.volCmd);
    column (sub (nc, "Panning"), c.pan, c.panCmd);
    c.delay = juce::jmax (0, hexVal (sub (nc, "Delay")));
    const auto num = sub (nc, "EffectNumber"), val = sub (nc, "EffectValue");
    if (num.isNotEmpty() && num != "00" && num != "..") { c.sfx = num.toUpperCase(); c.sfxVal = juce::jmax (0, hexVal (val)); }
    return c;
}

inline int digit (juce::juce_wchar ch) { return ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : 0; }

// A command (effect column "0x" + value, or a column command letter + digit) as this program's effect
inline bool toFx (juce::juce_wchar letter, int val, bool fromColumn, char& fx, int& v)
{
    const int x = val >> 4, y = val & 15;
    switch (letter)
    {
        case 'A': if (fromColumn || val == 0) return false; fx = '0'; v = val; return true;
        case 'U': if (val == 0) return false; fx = '1'; v = fromColumn ? val * 16 : val; break;
        case 'D': if (val == 0) return false; fx = '2'; v = fromColumn ? val * 16 : val; break;
        case 'G': fx = '3'; v = fromColumn ? val * 16 + val : val; break;
        case 'V': if (fromColumn) return false; fx = '4'; v = val; return true;
        case 'T': if (fromColumn) return false; fx = '7'; v = val; return true;
        case 'I': if (val == 0) return false; fx = 'A'; v = juce::jlimit (1, 15, fromColumn ? val : (val + 2) / 4) << 4; return true;
        case 'O': if (val == 0) return false; fx = 'A'; v = juce::jlimit (1, 15, fromColumn ? val : (val + 2) / 4); return true;
        case 'S': if (fromColumn) return false; fx = '9'; v = val; return true;
        case 'P': if (fromColumn) return false; fx = '8'; v = val; return true;
        case 'Q': fx = 'E'; v = 0xD0 | juce::jmin (15, fromColumn ? val : y); return (v & 15) != 0;
        case 'R': fx = 'E'; v = 0x90 | (fromColumn ? val & 15 : y); return (v & 15) != 0;
        case 'C': if (! fromColumn && x != 0) return false; fx = 'E'; v = 0xC0 | (fromColumn ? val & 15 : y); return true;
        default: return false;
    }
    v = juce::jlimit (0, 255, v);
    return true;
}

//==============================================================================
// A note as it will stand in the song, before it has a column
struct Note
{
    double s = 0.0, e = 0.0;      // start and end, in rows of the song's timeline
    int src = 0, voice = 0;       // the note column of Renoise and the column of the phrase
    int inst = 0, note = 48;      // Renoise numbers
    int vol = 128;                // 0..128
    char fx = 0; int fxVal = 0;
    bool offAtEnd = false;        // ended by a note off (else by the next note, or the end of the song)
    bool reversed = false;
    int envPos = 0;               // "0Exx": where the faders and envelopes of the note start
    int pred = -1;                // legato: the note this one carries on from (same column, no new attack)
    int track = -1;               // output column
};

struct SrcEvent { double t; int col; Col c; int pos, row; bool reversed; };
struct SrcCmd { double t; int col; char fx; int v; };   // col -1: every column of the track

// Expands the notes of one track (with the phrases of its instruments)
struct Expander
{
    const std::vector<Instr>& insts;
    int lpb;
    std::vector<Note>& notes;
    std::vector<SrcCmd>& cmds;

    struct State
    {
        int inst = -1;
        const Phrase* ph = nullptr;
        double start = 0.0, step = 1.0;
        int next = 0, transpose = 0, vol = 128, pos = 0, row = 0;
        bool reversed = false;
        std::map<int, int> open;   // phrase column -> index of the sounding note
    };
    std::map<int, State> st;

    void close (State& s, int voice, double t, bool off)
    {
        auto it = s.open.find (voice);
        if (it == s.open.end()) return;
        auto& n = notes[(size_t) it->second];
        n.e = juce::jmax (n.s, t); n.offAtEnd = off;
        s.open.erase (it);
    }

    void flush (int col, State& s, double until)
    {
        if (s.ph == nullptr || s.ph->lines <= 0) return;
        while (true)
        {
            const double t = s.start + s.next * s.step;
            if (t >= until - 1.0e-6) return;
            if (! s.ph->loops && s.next >= s.ph->lines) return;
            const int li = s.next % s.ph->lines;
            ++s.next;
            if (li >= (int) s.ph->data.size()) continue;
            const auto& line = s.ph->data[(size_t) li];
            // "maybe" (Y): with 0Y00 on the line exactly one of the marked notes plays, else each one with its own chance. The choice is
            // fixed by where it happens, so a song imports the same way every time.
            juce::Random rnd ((juce::int64) (s.pos * 100003 + s.row * 211 + col * 31 + s.next * 7 + 1));
            bool exclusive = false;
            for (auto& f : line.fx) if (f.first == "0Y" && f.second == 0) exclusive = true;
            // (the mark can stand in the volume or in the panning column)
            auto chance = [] (const PNote& n) { return n.volCmd.startsWith ("Y") ? digit (n.volCmd[1]) : n.panCmd.startsWith ("Y") ? digit (n.panCmd[1]) : -1; };
            int pick = -1;
            if (exclusive)
            {
                int total = 0;
                for (auto& n : line.notes) total += juce::jmax (0, chance (n));
                if (total > 0)
                {
                    int r = rnd.nextInt (total);
                    for (int k = 0; k < (int) line.notes.size(); ++k)
                        if (chance (line.notes[(size_t) k]) >= 0) { r -= chance (line.notes[(size_t) k]); if (r < 0) { pick = k; break; } }
                }
            }
            for (int k = 0; k < (int) line.notes.size(); ++k)
            {
                const auto& n = line.notes[(size_t) k];
                if (chance (n) >= 0)
                {
                    if (exclusive ? k != pick : rnd.nextInt (15) >= chance (n)) continue;
                }
                const double nt = t + n.delay / 256.0 * s.step;
                if (nt >= until - 1.0e-6) continue;
                const bool glide = n.sfx == "0G" || n.volCmd.startsWith ("G");
                if (n.note == kNoteOff) { close (s, n.col, nt, true); continue; }
                if (n.note < 0) continue;
                int pred = -1;
                if (glide && s.open.count (n.col)) pred = s.open[n.col];
                close (s, n.col, nt, false);
                Note o;
                o.s = nt; o.e = nt; o.src = col; o.voice = n.col; o.inst = s.inst;
                o.note = juce::jlimit (0, 119, n.note + s.transpose);
                o.vol = n.vol >= 0 ? n.vol * s.vol / 128 : s.vol;
                o.reversed = s.reversed;
                o.pred = pred;
                for (auto& f : line.fx) if (f.first == "0E") o.envPos = f.second;
                if (n.sfx == "0E") o.envPos = n.sfxVal;
                if (pred >= 0) { o.fx = '3'; o.fxVal = n.sfx == "0G" ? n.sfxVal : digit (n.volCmd[1]) * 17; }
                else if (n.sfx.length() == 2 && n.sfx[0] == '0') { char f; int v; if (toFx (n.sfx[1], n.sfxVal, false, f, v)) { o.fx = f; o.fxVal = v; } }
                s.open[n.col] = (int) notes.size();
                notes.push_back (o);
            }
        }
    }

    void stop (State& s, double t, bool off)
    {
        while (! s.open.empty()) close (s, s.open.begin()->first, t, off);
        s.ph = nullptr;
    }

    void event (const SrcEvent& ev)
    {
        auto& s = st[ev.col];
        const auto& c = ev.c;
        flush (ev.col, s, ev.t);
        const bool glide = c.volCmd.startsWith ("G") || c.panCmd.startsWith ("G") || c.sfx == "0G";
        const int ins = c.inst >= 0 ? c.inst : s.inst;
        if (c.note == kNoteOff) { stop (s, ev.t, true); return; }
        if (c.note >= 0)
        {
            if (ins < 0 || ins >= (int) insts.size()) { stop (s, ev.t, false); return; }
            const auto& in = insts[(size_t) ins];
            const Phrase* ph = in.phrase >= 0 && in.phrase < (int) in.phrases.size() ? &in.phrases[(size_t) in.phrase] : nullptr;
            if (ph != nullptr && glide && s.ph == ph && s.inst == ins)   // a glide onto a running phrase: it goes on, in the new key
            {
                s.transpose = c.note - 48;
                if (c.vol >= 0) s.vol = c.vol;
                return;
            }
            int pred = -1;
            if (ph == nullptr && s.ph == nullptr && glide && s.inst == ins && s.open.count (0)) pred = s.open[0];
            stop (s, ev.t, false);
            s.inst = ins;
            if (ph != nullptr)
            {
                s.ph = ph; s.start = ev.t; s.step = (double) lpb / juce::jmax (1, ph->lpb); s.next = 0;
                s.transpose = c.note - 48; s.vol = c.vol >= 0 ? c.vol : 128; s.pos = ev.pos; s.row = ev.row; s.reversed = ev.reversed;
                return;
            }
            Note o;
            o.s = ev.t; o.e = ev.t; o.src = ev.col; o.inst = ins; o.note = c.note; o.vol = c.vol >= 0 ? c.vol : 128;
            o.reversed = ev.reversed; o.pred = pred;
            char f = 0; int v = 0;
            if (pred >= 0) { o.fx = '3'; o.fxVal = c.sfx == "0G" ? c.sfxVal : digit ((c.volCmd.startsWith ("G") ? c.volCmd : c.panCmd)[1]) * 17; }
            else if (c.sfx.length() == 2 && c.sfx[0] == '0' && toFx (c.sfx[1], c.sfxVal, false, f, v)) { o.fx = f; o.fxVal = v; }
            else if (c.volCmd.isNotEmpty() && c.volCmd[0] != 'G' && toFx (c.volCmd[0], digit (c.volCmd[1]), true, f, v)) { o.fx = f; o.fxVal = v; }
            else if (c.pan >= 0 && c.pan != 64) { o.fx = '8'; o.fxVal = juce::jmin (255, c.pan * 2); }
            s.open[0] = (int) notes.size();
            notes.push_back (o);
            return;
        }
        if (c.inst >= 0) s.inst = c.inst;
        // commands without a note act on what is sounding
        char f = 0; int v = 0;
        if (c.sfx.length() == 2 && c.sfx[0] == '0' && toFx (c.sfx[1], c.sfxVal, false, f, v)) cmds.push_back ({ ev.t, ev.col, f, v });
        else if (c.volCmd.isNotEmpty() && toFx (c.volCmd[0], digit (c.volCmd[1]), true, f, v)) cmds.push_back ({ ev.t, ev.col, f, v });
        else if (c.vol >= 0) cmds.push_back ({ ev.t, ev.col, 'C', juce::jmin (64, c.vol / 2) });
    }

    void finish (double end)
    {
        for (auto& p : st) { flush (p.first, p.second, end); stop (p.second, end, false); }
    }
};

//==============================================================================
// Does this instrument need rendering, or can it be an ordinary sampler instrument?
inline bool needsBake (const Instr& in, const std::vector<int>& playable)
{
    if (playable.size() != 1) return true;
    const auto& s = in.samples[(size_t) playable[0]];
    if (s.beatSync || ! s.keyToPitch || s.loop > 1 || s.finetune != 0 || std::abs (s.pan - 0.5f) > 0.01f || s.volume * in.volume > 2.0f) return true;
    if (s.audio.getNumChannels() > 1)   // a stereo sound: only a rendered zone plays its two sides apart
        for (int i = 0; i < s.audio.getNumSamples(); ++i)
            if (std::abs (s.audio.getSample (0, i) - s.audio.getSample (1, i)) > 0.002f) return true;
    if (s.chain >= 0 && s.chain < (int) in.chains.size())
        for (auto& d : in.chains[(size_t) s.chain].devs) if (d.active && d.type != "SampleMixer") return true;
    if (s.mod >= 0 && s.mod < (int) in.mods.size())
    {
        const auto& m = in.mods[(size_t) s.mod];
        if (m.filterType != 0) return true;
        for (auto& d : m.devs)
        {
            if (! d.active || d.type == "VelocityTracking" || d.type == "KeyTracking" || d.type == "Stepper") continue;
            if (d.type == "SampleMixer") { if (std::abs (d.num ("Volume", 1.0) - 1.0) > 0.01 || std::abs (d.num ("Pitch")) > 0.001) return true; continue; }
            if (d.type == "Lfo" && d.str ("Mode").equalsIgnoreCase ("Random")) continue;
            if (d.type == "Envelope" && d.pts.size() < 2) continue;
            return true;
        }
    }
    return false;
}

// The release of a note of this instrument: the release of its volume envelope, or the time its effects ring on
inline double releaseSec (const Instr& in, int note, double lineSec)
{
    double r = 0.012;
    for (const auto& s : in.samples)
    {
        if (! coversNote (s, note) || s.mod < 0 || s.mod >= (int) in.mods.size()) continue;
        for (const auto& d : in.mods[(size_t) s.mod].devs)
        {
            if (! d.active || d.str ("Target", "Volume") != "Volume") continue;
            if (d.type == "Ahdsr") r = juce::jmax (r, ahdsrSec (d.num ("Release")));
            // an envelope that does not end at silence only fades out slowly after the note off: a one-shot sound mostly rings out
            if (d.type == "Envelope" && ! d.pts.empty() && d.pts.back().second > 0.001 && s.loop == 0) r = juce::jmax (r, 1.5);
        }
    }
    return juce::jmin (6.0, juce::jmax (r, effectTail (in, lineSec) * 0.7));
}

inline int nnaOf (const Instr& in, int note)   // 0 cut, 1 note off, 2 continue: the longest living of the layers decides
{
    int r = 0;
    for (const auto& s : in.samples) if (coversNote (s, note)) r = juce::jmax (r, s.nna);
    return r;
}

// How long a one-shot of this note sounds at most (seconds); a looped one goes on as long as it is held
inline double naturalSec (const Instr& in, int note, double lineSec)
{
    double r = 0.05;
    for (const auto& s : in.samples)
    {
        if (! coversNote (s, note)) continue;
        double dur = 12.0;
        if (s.loop == 0)
        {
            if (s.beatSync) dur = s.syncLines * lineSec;
            else dur = s.audio.getNumSamples() / s.rate / std::pow (2.0, ((s.keyToPitch ? note - s.base : 0) + s.transpose + in.transpose) / 12.0);
        }
        else if (s.mod >= 0 && s.mod < (int) in.mods.size())
        {
            // a looped sample that a fader takes to silence ends with that fader
            double fade = 0.0; bool ends = false;
            for (const auto& d : in.mods[(size_t) s.mod].devs)
            {
                if (! d.active || d.type != "Fader" || d.str ("Target", "Volume") != "Volume") continue;
                if (d.str ("Operator", "*") == "*" && d.num ("To", 0.0) < 0.001) ends = true;
                fade = juce::jmax (fade, faderSec (d.num ("Delay")) + faderSec (d.num ("Duration")));
            }
            if (ends) dur = fade;
        }
        r = juce::jmax (r, juce::jmin (12.0, dur));
    }
    return r;
}
} // namespace rns

//==============================================================================
inline bool importRenoiseSong (const juce::File& file, Song& song, juce::String& err)
{
    using namespace rns;
    juce::ZipFile zip (file);
    const int xmlIdx = zip.getIndexOfFileName ("Song.xml");
    if (zip.getNumEntries() == 0 || xmlIdx < 0) { err = "Not a Renoise song (no Song.xml): " + file.getFileName(); return false; }

    std::unique_ptr<juce::InputStream> xs (zip.createStreamForEntry (xmlIdx));
    auto doc = xs != nullptr ? juce::XmlDocument::parse (xs->readEntireStreamAsString()) : nullptr;
    if (doc == nullptr || ! doc->hasTagName ("RenoiseSong")) { err = "Could not read the Renoise Song.xml"; return false; }

    auto* gsd = doc->getChildByName ("GlobalSongData");
    float bpm = sub (gsd, "BeatsPerMin", "125").getFloatValue();
    const int lpb = juce::jlimit (1, 32, sub (gsd, "LinesPerBeat", "4").getIntValue());
    const int ticks = juce::jlimit (1, 32, sub (gsd, "TicksPerLine", "6").getIntValue());
    juce::String title = sub (gsd, "SongName");
    if (title.isEmpty()) title = file.getFileNameWithoutExtension();
    if (bpm <= 0.0f) bpm = 125.0f;
    const float headroom = juce::jlimit (0.05f, 1.0f, sub (gsd, "GlobalTrackHeadroom", "0.501187").getFloatValue());
    const double lineSec = 60.0 / bpm / lpb;

    // ---- instruments
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::map<std::pair<int, int>, int> sampleEntry;   // (instrument, sample) -> entry of the archive
    for (int e = 0; e < zip.getNumEntries(); ++e)
    {
        const auto name = zip.getEntry (e)->filename;
        if (name.endsWithChar ('/') || ! name.containsIgnoreCase ("Instrument")) continue;
        const int i = trailingNumber (name.upToLastOccurrenceOf ("/", false, false).fromLastOccurrenceOf ("/", false, false), "Instrument");
        const int s = trailingNumber (name.fromLastOccurrenceOf ("/", false, false), "Sample");
        if (i >= 0 && s >= 0) sampleEntry[{ i, s }] = e;
    }

    std::vector<Instr> insts;
    if (auto* list = doc->getChildByName ("Instruments"))
        for (auto* ie = list->getFirstChildElement(); ie != nullptr; ie = ie->getNextElement())
        {
            if (! ie->hasTagName ("Instrument")) continue;
            const int idx = (int) insts.size();
            if (idx >= kMaxInstruments) break;
            Instr in;
            in.name = sub (ie, "Name", "Instrument " + juce::String (idx));
            auto* gp = ie->getChildByName ("GlobalProperties");
            in.volume = juce::jlimit (0.0f, 4.0f, sub (gp, "Volume", "1").getFloatValue());
            in.transpose = sub (gp, "Transpose", "0").getIntValue();
            in.mono = sub (gp, "Monophonic").equalsIgnoreCase ("true");
            auto* gen = ie->getChildByName ("SampleGenerator");
            const juce::XmlElement* samples = gen != nullptr ? gen->getChildByName ("Samples") : nullptr;
            if (samples == nullptr) samples = findFirst (ie, "Samples");
            int j = 0;
            if (samples != nullptr)
                for (auto* se = samples->getFirstChildElement(); se != nullptr; se = se->getNextElement())
                {
                    if (! se->hasTagName ("Sample")) continue;
                    const int si = j++;
                    Sample s;
                    s.name = sub (se, "Name").trim();
                    s.volume = juce::jlimit (0.0f, 8.0f, sub (se, "Volume", "1").getFloatValue());
                    s.pan = sub (se, "Panning", "0.5").getFloatValue();
                    s.transpose = sub (se, "Transpose", "0").getIntValue();
                    s.finetune = sub (se, "Finetune", "0").getIntValue();
                    const auto* m = findFirst (se, "Mapping");
                    s.base = sub (m, "BaseNote", sub (se, "BaseNote", "48")).getIntValue();
                    s.lo = sub (m, "NoteStart", "0").getIntValue(); s.hi = sub (m, "NoteEnd", "119").getIntValue();
                    s.vlo = sub (m, "VelocityStart", "0").getIntValue(); s.vhi = sub (m, "VelocityEnd", "127").getIntValue();
                    s.keyToPitch = ! sub (m, "MapKeyToPitch").equalsIgnoreCase ("false");
                    s.velToVol = ! sub (m, "MapVelocityToVolume").equalsIgnoreCase ("false");
                    const auto layer = sub (m, "Layer", "Note-On Layer");
                    s.noteOnLayer = layer.isEmpty() || layer.containsIgnoreCase ("Note-On");
                    const auto loop = sub (se, "LoopMode", "Off");
                    s.loop = loop.equalsIgnoreCase ("Forward") ? 1 : loop.equalsIgnoreCase ("Backward") ? 2 : loop.equalsIgnoreCase ("PingPong") ? 3 : 0;
                    s.ls = sub (se, "LoopStart", "0").getIntValue(); s.le = sub (se, "LoopEnd", "0").getIntValue();
                    s.mod = sub (se, "ModulationSetIndex", "-1").getIntValue();
                    s.chain = sub (se, "DeviceChainIndex", "-1").getIntValue();
                    const auto nna = sub (se, "NewNoteAction", "Cut");
                    s.nna = nna.equalsIgnoreCase ("NoteOff") ? 1 : (nna.equalsIgnoreCase ("None") || nna.equalsIgnoreCase ("Continue")) ? 2 : 0;
                    s.beatSync = sub (se, "BeatSyncIsActive").equalsIgnoreCase ("true"); s.syncLines = sub (se, "BeatSyncLines", "16").getIntValue();
                    s.alias = sub (se, "IsAlias").equalsIgnoreCase ("true");
                    if (auto* sm = se->getChildByName ("SliceMarkers"))
                        for (auto* mk = sm->getFirstChildElement(); mk != nullptr; mk = mk->getNextElement()) s.slices.push_back (sub (mk, "SamplePosition", "0").getIntValue());
                    auto found = sampleEntry.find ({ idx, si });
                    if (! s.alias && found != sampleEntry.end())
                    {
                        std::unique_ptr<juce::InputStream> in_ (zip.createStreamForEntry (found->second));
                        if (in_ != nullptr)
                        {
                            juce::MemoryBlock mb;
                            in_->readIntoMemoryBlock (mb);
                            std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (std::make_unique<juce::MemoryInputStream> (mb, true)));
                            if (rd != nullptr && rd->lengthInSamples > 0 && rd->lengthInSamples < (juce::int64) 44100 * 600)
                            {
                                s.audio.setSize ((int) juce::jmin (rd->numChannels, 2u), (int) rd->lengthInSamples);
                                rd->read (&s.audio, 0, s.audio.getNumSamples(), 0, true, true);
                                s.rate = rd->sampleRate > 0 ? rd->sampleRate : 44100.0;
                            }
                        }
                    }
                    in.samples.push_back (std::move (s));
                }
            if (gen != nullptr)
            {
                if (auto* ms = gen->getChildByName ("ModulationSets"))
                    for (auto* e = ms->getFirstChildElement(); e != nullptr; e = e->getNextElement())
                    {
                        ModSet set;
                        set.filterType = sub (e, "FilterType", "0").getIntValue();
                        set.bank = sub (e, "FilterBankVersion", "3").getIntValue();
                        if (auto* devs = e->getChildByName ("Devices"))
                            for (auto* d = devs->getFirstChildElement(); d != nullptr; d = d->getNextElement()) set.devs.push_back (readDev (*d));
                        in.mods.push_back (std::move (set));
                    }
                if (auto* cs = gen->getChildByName ("DeviceChains"))
                    for (auto* e = cs->getFirstChildElement(); e != nullptr; e = e->getNextElement())
                    {
                        Chain chain;
                        if (auto* devs = e->getChildByName ("Devices"))
                            for (auto* d = devs->getFirstChildElement(); d != nullptr; d = d->getNextElement()) chain.devs.push_back (readDev (*d));
                        in.chains.push_back (std::move (chain));
                    }
            }
            if (auto* pg = ie->getChildByName ("PhraseGenerator"))
            {
                if (auto* ps = findFirst (pg, "Phrases"))
                    for (auto* pe = ps->getFirstChildElement(); pe != nullptr; pe = pe->getNextElement())
                    {
                        Phrase ph;
                        ph.lpb = juce::jmax (1, sub (pe, "LinesPerBeat", "4").getIntValue());
                        ph.lines = juce::jlimit (1, 512, sub (pe, "NumberOfLines", "16").getIntValue());
                        ph.loops = ! sub (pe, "LoopMode").equalsIgnoreCase ("Off") && ! sub (pe, "IsLooping").equalsIgnoreCase ("false");
                        ph.data.resize ((size_t) ph.lines);
                        if (auto* lines = pe->getChildByName ("Lines"))
                            for (auto* le = lines->getFirstChildElement(); le != nullptr; le = le->getNextElement())
                            {
                                const int row = le->getIntAttribute ("index");
                                if (row < 0 || row >= ph.lines) continue;
                                auto& line = ph.data[(size_t) row];
                                if (auto* ncs = le->getChildByName ("NoteColumns"))
                                {
                                    int pos = 0;
                                    for (auto* nc = ncs->getFirstChildElement(); nc != nullptr; nc = nc->getNextElement(), ++pos)
                                    {
                                        const Col c = readColumn (nc);
                                        if (c.empty()) continue;
                                        PNote n;
                                        n.col = nc->hasAttribute ("index") ? nc->getIntAttribute ("index") : pos;
                                        n.note = c.note; n.vol = c.vol >= 0 ? c.vol : kNone; n.delay = c.delay; n.volCmd = c.volCmd; n.panCmd = c.panCmd; n.sfx = c.sfx; n.sfxVal = c.sfxVal;
                                        line.notes.push_back (n);
                                    }
                                }
                                if (auto* ecs = le->getChildByName ("EffectColumns"))
                                    for (auto* ec = ecs->getFirstChildElement(); ec != nullptr; ec = ec->getNextElement())
                                    {
                                        const auto num = sub (ec, "Number");
                                        if (num.isNotEmpty() && num != "00") line.fx.push_back ({ num.toUpperCase(), juce::jmax (0, hexVal (sub (ec, "Value"))) });
                                    }
                            }
                        in.phrases.push_back (std::move (ph));
                    }
                const auto mode = sub (pg, "PlaybackMode");
                if (mode.equalsIgnoreCase ("Selective")) in.phrase = sub (pg, "SelectedPhraseIndex", "-1").getIntValue();
            }
            insts.push_back (std::move (in));
        }

    // ---- tracks
    struct RTrack { int cols = 1, outCols = 1, first = 0, child = 0; juce::String name; bool mute = false; };
    std::vector<DevTrack> devTracks;   // every track of the song (groups and master too) with its devices
    std::vector<RTrack> rtracks;
    std::vector<int> childToTrack;
    if (auto* tr = doc->getChildByName ("Tracks"))
        for (auto* te = tr->getFirstChildElement(); te != nullptr; te = te->getNextElement())
        {
            childToTrack.push_back (-1);
            DevTrack dt;
            dt.name = sub (te, "Name");
            dt.level = sub (te, "GroupNestingLevel", "0").getIntValue();
            dt.group = te->hasTagName ("SequencerGroupTrack");
            dt.master = te->hasTagName ("SequencerMasterTrack");
            if (auto* fd = te->getChildByName ("FilterDevices"))
                if (auto* ds = fd->getChildByName ("Devices"))
                    for (auto* d = ds->getFirstChildElement(); d != nullptr; d = d->getNextElement()) dt.devs.push_back (readDev (*d));
            devTracks.push_back (std::move (dt));
            if (! te->hasTagName ("SequencerTrack")) continue;
            RTrack r;
            r.name = sub (te, "Name");
            r.child = (int) childToTrack.size() - 1;
            r.mute = sub (te, "State", "Active") != "Active";
            childToTrack.back() = (int) rtracks.size();
            rtracks.push_back (r);
        }
    const auto* pool = findFirst (doc.get(), "Patterns");
    if (pool == nullptr || rtracks.empty()) { err = "The Renoise song has no patterns or tracks"; return false; }

    // ---- patterns as they are written
    struct RPat { int rows = 64; juce::String name; std::vector<std::vector<SrcEvent>> ev; std::vector<std::vector<SrcCmd>> cmd; std::vector<std::vector<DevCmd>> dev; };
    std::vector<RPat> rpats;
    for (auto* pe = pool->getFirstChildElement(); pe != nullptr; pe = pe->getNextElement())
    {
        if (! pe->hasTagName ("Pattern")) continue;
        RPat p;
        p.rows = juce::jlimit (1, 512, sub (pe, "NumberOfLines", "64").getIntValue());
        p.name = sub (pe, "Name");
        p.ev.resize (rtracks.size()); p.cmd.resize (rtracks.size()); p.dev.resize (devTracks.size());
        if (auto* pts = pe->getChildByName ("Tracks"))
        {
            int ci = 0;
            for (auto* pt = pts->getFirstChildElement(); pt != nullptr; pt = pt->getNextElement(), ++ci)
            {
                if (ci >= (int) childToTrack.size()) continue;
                auto* lines = pt->getChildByName ("Lines");
                if (lines == nullptr) continue;
                // the commands for the devices of the track: effect "xy" = setting y of device x
                for (auto* le = lines->getFirstChildElement(); le != nullptr; le = le->getNextElement())
                {
                    const int row = le->getIntAttribute ("index");
                    if (row < 0 || row >= p.rows) continue;
                    if (auto* ecs = le->getChildByName ("EffectColumns"))
                        for (auto* ec = ecs->getFirstChildElement(); ec != nullptr; ec = ec->getNextElement())
                        {
                            const auto num = sub (ec, "Number").toUpperCase();
                            if (num.length() != 2 || num[0] == '0' || num[0] == '.' || digit (num[0]) <= 0) continue;
                            p.dev[(size_t) ci].push_back ({ (double) row, digit (num[0]), digit (num[1]), juce::jmax (0, hexVal (sub (ec, "Value"))) });
                        }
                }
                if (childToTrack[(size_t) ci] < 0) continue;
                const int ti = childToTrack[(size_t) ci];
                for (auto* le = lines->getFirstChildElement(); le != nullptr; le = le->getNextElement())
                {
                    const int row = le->getIntAttribute ("index");
                    if (row < 0 || row >= p.rows) continue;
                    bool backwards = false;
                    if (auto* ecs = le->getChildByName ("EffectColumns"))
                        for (auto* ec = ecs->getFirstChildElement(); ec != nullptr; ec = ec->getNextElement())
                        {
                            const auto num = sub (ec, "Number").toUpperCase();
                            if (num.length() != 2 || num[0] != '0' || num == "00") continue;
                            const int val = juce::jmax (0, hexVal (sub (ec, "Value")));
                            if (num[1] == 'B') { backwards = val == 0; continue; }
                            char f; int v;
                            if (toFx (num[1], val, false, f, v)) p.cmd[(size_t) ti].push_back ({ (double) row, -1, f, v });
                        }
                    if (auto* ncs = le->getChildByName ("NoteColumns"))
                    {
                        int pos = 0;
                        for (auto* nc = ncs->getFirstChildElement(); nc != nullptr; nc = nc->getNextElement(), ++pos)
                        {
                            const int col = nc->hasAttribute ("index") ? nc->getIntAttribute ("index") : pos;
                            if (col < 0 || col >= 12) continue;
                            const Col c = readColumn (nc);
                            if (c.empty() && c.inst < 0) continue;
                            rtracks[(size_t) ti].cols = juce::jmax (rtracks[(size_t) ti].cols, col + 1);
                            const bool rev = backwards || (c.sfx == "0B" && c.sfxVal == 0) || c.volCmd == "B0";
                            p.ev[(size_t) ti].push_back ({ row + c.delay / 256.0, col, c, 0, row, rev });
                        }
                    }
                }
            }
        }
        rpats.push_back (std::move (p));
    }

    std::vector<int> order;
    if (auto* seq = findFirst (doc.get(), "SequenceEntries"))
        for (auto* se = seq->getFirstChildElement(); se != nullptr; se = se->getNextElement())
            if (se->getChildByName ("Pattern")) order.push_back (juce::jlimit (0, juce::jmax (0, (int) rpats.size() - 1), sub (se, "Pattern", "0").getIntValue()));
    if (rpats.empty() || order.empty()) { err = "The Renoise song has no pattern sequence"; return false; }

    // The song as one timeline: the sequence, then the patterns the sequence does not use
    std::vector<int> timeline = order;
    {
        std::vector<char> used (rpats.size(), 0);
        for (int o : order) used[(size_t) o] = 1;
        for (int i = 0; i < (int) rpats.size(); ++i) if (! used[(size_t) i]) timeline.push_back (i);
    }
    std::vector<int> startRow;
    int totalRows = 0;
    for (int p : timeline) { startRow.push_back (totalRows); totalRows += rpats[(size_t) p].rows; }
    auto positionOf = [&] (int row) { int k = (int) (std::upper_bound (startRow.begin(), startRow.end(), row) - startRow.begin()) - 1; return juce::jlimit (0, (int) timeline.size() - 1, k); };

    // ---- expand the notes and give every note a column
    struct Placed { std::vector<Note> notes; std::vector<SrcCmd> cmds; };
    std::vector<Placed> placed (rtracks.size());
    int numTracks = 0;
    for (size_t ti = 0; ti < rtracks.size(); ++ti)
    {
        auto& rt = rtracks[ti];
        auto& pl = placed[ti];
        Expander ex { insts, lpb, pl.notes, pl.cmds, {} };
        for (size_t k = 0; k < timeline.size(); ++k)
        {
            const auto& p = rpats[(size_t) timeline[k]];
            if (k == order.size()) { ex.finish ((double) startRow[k]); ex.st.clear(); }
            for (auto ev : p.ev[ti]) { ev.t += startRow[k]; ev.pos = timeline[k]; ex.event (ev); }
            for (auto c : p.cmd[ti]) { c.t += startRow[k]; pl.cmds.push_back (c); }
        }
        ex.finish ((double) totalRows);

        std::vector<int> byStart (pl.notes.size());
        for (int i = 0; i < (int) byStart.size(); ++i) byStart[(size_t) i] = i;
        std::stable_sort (byStart.begin(), byStart.end(), [&] (int a, int b)
        {
            const auto& x = pl.notes[(size_t) a]; const auto& y = pl.notes[(size_t) b];
            if (std::abs (x.s - y.s) > 1.0e-6) return x.s < y.s;
            return x.src != y.src ? x.src < y.src : x.voice < y.voice;
        });
        const int base = juce::jlimit (1, 12, rt.cols);
        int cols = base;
        std::vector<double> freeAt (12, -1.0), startedAt (12, -1.0);
        std::map<int, int> lastCol;   // voice line -> the column of its last note
        for (int i : byStart)
        {
            auto& n = pl.notes[(size_t) i];
            const auto& in = insts[(size_t) n.inst];
            const int key = n.src * 64 + n.voice;
            const int row = (int) (n.s + 1.0e-6);
            int c = -1;
            auto usable = [&] (int x) { return freeAt[(size_t) x] <= n.s + 1.0e-6 && (int) (startedAt[(size_t) x] + 1.0e-6) != row; };
            if (n.pred >= 0 && pl.notes[(size_t) n.pred].track >= 0) c = pl.notes[(size_t) n.pred].track;
            if (c < 0 && lastCol.count (key) && usable (lastCol[key])) c = lastCol[key];
            if (c < 0 && n.voice == 0 && n.src < cols && usable (n.src)) c = n.src;
            for (int x = 0; x < cols && c < 0; ++x) if (usable (x)) c = x;
            if (c < 0 && cols < 12) c = cols++;
            if (c < 0) { c = 0; for (int x = 1; x < cols; ++x) if (freeAt[(size_t) x] < freeAt[(size_t) c]) c = x; }
            n.track = c;
            lastCol[key] = c;
            startedAt[(size_t) c] = n.s;
            // how long the column is taken: the note, and what rings on after it
            const int nna = nnaOf (in, n.note);
            const double natural = naturalSec (in, n.note, lineSec) / lineSec;
            double until = n.e;
            if (n.offAtEnd || nna == 1) until = n.e + juce::jmin (releaseSec (in, n.note, lineSec), 2.5) / lineSec;
            else if (nna == 2) until = juce::jmax (n.e, n.s + juce::jmin (natural, 3.0 / lineSec));
            freeAt[(size_t) c] = juce::jmin (until, juce::jmax (n.e, n.s + natural));
        }
        rt.outCols = cols;
        rt.first = numTracks;
        numTracks = juce::jmin (kMaxTracks, numTracks + cols);
    }

    // ---- build the instruments from what is played
    std::map<std::pair<int, bool>, int> slot;   // (Renoise instrument, backwards) -> instrument of the song
    std::vector<Instrument> instruments;
    std::vector<float> velExp;
    std::map<std::pair<int, bool>, std::map<int, double>> held;   // the notes that are played and the longest each one is held (seconds)
    std::map<std::pair<int, bool>, std::map<int, std::pair<double, int>>> envAt;   // ... and where their envelopes start ("0Exx"): sum, count
    for (auto& pl : placed)
        for (auto& n : pl.notes)
        {
            if (n.pred < 0) { auto& e = envAt[{ n.inst, n.reversed }][n.note]; e.first += n.envPos / 255.0; ++e.second; }
            auto& h = held[{ n.inst, n.reversed }][n.note];
            h = juce::jmax (h, (n.e - n.s) * lineSec);
            // a legato note carries on the sound that is there: that one has to last as long
            for (int p = n.pred, guard = 0; p >= 0 && guard < 64; p = pl.notes[(size_t) p].pred, ++guard)
            {
                const auto& q = pl.notes[(size_t) p];
                auto& hq = held[{ q.inst, q.reversed }][q.note];
                hq = juce::jmax (hq, (n.e - q.s) * lineSec);
            }
        }
    auto build = [&] (int ri, bool reversed)
    {
        auto& in = insts[(size_t) ri];
        Instrument out;
        out.name = in.name + (reversed ? " (backwards)" : "");
        out.type = Instrument::Sampler;
        out.attack = 0.0f; out.sustain = 1.0f; out.release = 0.012f;
        out.rootNote = 60;
        const float level = 1.0f;   // (Renoise's headroom is in the track faders, see applyTrackDevices)
        std::vector<int> playable;
        int sliced = -1;
        for (int i = 0; i < (int) in.samples.size(); ++i)
        {
            const auto& s = in.samples[(size_t) i];
            if (s.audio.getNumSamples() == 0 || s.alias || ! s.noteOnLayer) continue;
            if (! s.slices.empty() && sliced < 0) sliced = i;
            playable.push_back (i);
        }
        float vexp = 1.0f;
        if (! playable.empty())
        {
            const auto& s = in.samples[(size_t) playable[0]];
            vexp = (s.velToVol ? 1.0f : 0.0f) + (in.velTracking (s.mod) ? 1.0f : 0.0f);
        }
        if (sliced >= 0 && ! reversed)
        {
            auto& s = in.samples[(size_t) sliced];
            out.sample.makeCopyOf (s.audio);
            out.sampleRate = s.rate;
            out.gain = juce::jlimit (0.0f, 2.0f, level * s.volume * in.volume);
            for (int x : s.slices) out.slices.push_back (juce::jlimit (0, out.sample.getNumSamples() - 1, x));
            std::sort (out.slices.begin(), out.slices.end());
        }
        else if (! playable.empty() && ! reversed && ! needsBake (in, playable))
        {
            auto& s = in.samples[(size_t) playable[0]];
            out.sample.makeCopyOf (s.audio);
            out.sampleRate = s.rate;
            // playing note n sounds (n - base + transpose) semitones from the original pitch
            out.rootNote = juce::jlimit (0, 127, s.base + 12 - s.transpose - in.transpose);
            out.gain = juce::jlimit (0.0f, 2.0f, level * s.volume * in.volume);
            out.release = (float) releaseSec (in, s.base, lineSec);
            if (s.loop == 1 && s.le > s.ls) { out.loopStart = s.ls; out.loopEnd = juce::jmin (s.le, out.sample.getNumSamples()); }
        }
        else if (! playable.empty())
        {
            Instr source = in;
            if (reversed) for (auto& s : source.samples) if (s.audio.getNumSamples() > 0) { s.audio.reverse (0, s.audio.getNumSamples()); s.loop = 0; }
            // the notes to render: those the song plays, and for a kit every key range, so notes added later find their sound
            std::map<int, double> want = held[{ ri, reversed }];
            if (! reversed)
                for (int i : playable)
                {
                    const auto& s = in.samples[(size_t) i];
                    const int n = juce::jlimit (s.lo, juce::jmax (s.lo, s.hi), s.base);
                    bool have = false;
                    for (auto& w : want) if (w.first >= s.lo && w.first <= s.hi) have = true;
                    if (! have) want[n] = 0.5;
                }
            auto signature = [&] (int key) { juce::String r; for (int i : playable) if (key >= in.samples[(size_t) i].lo && key <= in.samples[(size_t) i].hi) r << i << ","; return r; };
            auto zones = std::make_shared<std::vector<SampleZone>>();
            std::vector<int> keys;
            for (auto& w : want) if (signature (w.first).isNotEmpty()) keys.push_back (w.first);
            double longestRelease = 0.012;
            for (int note : keys) longestRelease = juce::jmax (longestRelease, releaseSec (in, note, lineSec));
            // every note is rendered on its own, so they are shared out over the processor's cores
            std::vector<SampleZone> made (keys.size());
            auto renderZone = [&] (int index)
            {
                const int note = keys[(size_t) index];
                const double rel = releaseSec (in, note, lineSec);
                const double secs = juce::jlimit (0.1, 12.0, juce::jmin (juce::jmax (want.at (note), 0.25) + rel, naturalSec (in, note, lineSec) + effectTail (in, lineSec)) + 0.1);
                // (one rendered sound per note: it starts its envelopes where the notes of the song do on average)
                double env = 0.0;
                if (const auto at = envAt.find ({ ri, reversed }); at != envAt.end())
                    if (const auto it = at->second.find (note); it != at->second.end() && it->second.second > 0) env = it->second.first / it->second.second;
                auto audio = render (source, note, secs, bpm, lpb, env);
                const float peak = audio.getMagnitude (0, audio.getNumSamples());
                SampleZone z;
                z.name = noteName (note + 12);
                z.root = note + 12;
                z.sampleRate = kRate;
                z.gain = juce::jmax (peak, 1.0e-4f) / 0.9f;
                audio.applyGain (1.0f / z.gain);
                float diff = 0.0f;
                for (int i = 0; i < audio.getNumSamples(); ++i) diff = juce::jmax (diff, std::abs (audio.getSample (0, i) - audio.getSample (1, i)));
                if (diff < 1.0f / 20000.0f) audio.setSize (1, audio.getNumSamples(), true);
                z.stereo = audio.getNumChannels() > 1;
                z.sample = std::move (audio);
                // the keys this zone covers: up to half way to its neighbours, staying with the same samples
                int lo = note, hi = note;
                const auto sig = signature (note);
                auto nearest = [&] (int key) { int best = note; for (int o : keys) if (signature (o) == signature (key) && (signature (best) != signature (key) || std::abs (o - key) < std::abs (best - key))) best = o; return best; };
                while (lo > 0 && signature (lo - 1) == sig && nearest (lo - 1) == note) --lo;
                while (hi < 119 && signature (hi + 1) == sig && nearest (hi + 1) == note) ++hi;
                z.keyLo = lo + 12; z.keyHi = hi + 12;
                made[(size_t) index] = std::move (z);
            };
            {
                std::atomic<int> next { 0 };
                auto work = [&] { for (int k = next++; k < (int) keys.size(); k = next++) renderZone (k); };
                std::vector<std::thread> helpers;
                const int extra = juce::jmin ((int) keys.size(), juce::jlimit (1, 8, juce::SystemStats::getNumCpus())) - 1;
                for (int i = 0; i < extra; ++i) helpers.emplace_back (work);
                work();
                for (auto& h : helpers) h.join();
            }
            for (auto& z : made) zones->push_back (std::move (z));
            if (! zones->empty()) out.zones = zones;
            out.gain = juce::jlimit (0.0f, 2.0f, level);
            out.release = (float) longestRelease;
        }
        slot[{ ri, reversed }] = (int) instruments.size();
        instruments.push_back (std::move (out));
        velExp.push_back (vexp);
    };
    for (int i = 0; i < (int) insts.size(); ++i) build (i, false);   // (the instruments keep the numbers Renoise gives them)
    for (auto& h : held) if (h.first.second && (int) instruments.size() < kMaxInstruments) build (h.first.first, true);

    // ---- write the patterns, one grid per place in the timeline
    std::vector<Pattern> grid;
    for (int p : timeline) { Pattern g (rpats[(size_t) p].rows); g.name = rpats[(size_t) p].name; grid.push_back (std::move (g)); }
    auto cellAt = [&] (int row, int track) -> Cell& { const int k = positionOf (row); return grid[(size_t) k].at (row - startRow[(size_t) k], track); };
    auto split = [&] (double t, int& row, int& tick)
    {
        row = (int) (t + 1.0e-6);
        tick = juce::roundToInt ((t - row) * ticks);
        if (tick >= ticks) { ++row; tick = 0; }
        tick = juce::jlimit (0, 15, tick);
    };
    // Renoise slides the pitch by so much per line, this program by so much per tick (a glide of 0xF0 and up stays: it means "at once")
    auto perTick = [ticks] (char fx, int v)
    {
        if ((fx != '1' && fx != '2' && fx != '3') || v <= 0 || (fx == '3' && v >= 0xF0)) return v;
        return juce::jlimit (1, 255, juce::roundToInt ((double) v / ticks));
    };
    for (size_t ti = 0; ti < rtracks.size(); ++ti)
    {
        const auto& rt = rtracks[ti];
        auto& pl = placed[ti];
        std::vector<std::vector<int>> inCol (12);
        for (int i = 0; i < (int) pl.notes.size(); ++i) if (pl.notes[(size_t) i].track >= 0) inCol[(size_t) pl.notes[(size_t) i].track].push_back (i);
        for (int c = 0; c < rt.outCols; ++c)
        {
            const int track = rt.first + c;
            if (track >= numTracks) break;
            auto& list = inCol[(size_t) c];
            std::stable_sort (list.begin(), list.end(), [&] (int a, int b) { return pl.notes[(size_t) a].s < pl.notes[(size_t) b].s; });
            for (size_t k = 0; k < list.size(); ++k)
            {
                const auto& n = pl.notes[(size_t) list[k]];
                int row, tick;
                split (n.s, row, tick);
                if (row >= totalRows) continue;
                Cell& cell = cellAt (row, track);
                auto found = slot.find ({ n.inst, n.reversed });
                cell.note = juce::jlimit (0, 127, n.note + 12);
                cell.inst = found != slot.end() ? found->second : n.inst;
                const float ex = cell.inst >= 0 && cell.inst < (int) velExp.size() ? velExp[(size_t) cell.inst] : 1.0f;
                const int v = juce::jlimit (0, 128, juce::roundToInt (128.0 * std::pow (n.vol / 128.0, (double) ex)));
                cell.vol = v >= 128 ? kNone : v;
                cell.fx = 0; cell.fxVal = 0;
                if (tick > 0) fxc::setDelay (cell, tick);
                else if (n.fx != 0) { cell.fx = n.fx; cell.fxVal = perTick (n.fx, n.fxVal); }
                // where the note ends
                const bool release = n.offAtEnd || nnaOf (insts[(size_t) n.inst], n.note) == 1;
                if (! release) continue;
                int er, et;
                split (n.e, er, et);
                if (er >= totalRows || er <= row) continue;
                if (k + 1 < list.size()) { int nr, nt; split (pl.notes[(size_t) list[k + 1]].s, nr, nt); if (nr <= er) continue; }
                Cell& off = cellAt (er, track);
                if (off.note != kNone) continue;
                off.note = kNoteOff;
                if (et > 0 && off.fx == 0) fxc::setDelay (off, et);
            }
        }
        // commands: on every column of the track that is sounding on that row
        for (const auto& cmd : pl.cmds)
        {
            const int row = (int) (cmd.t + 1.0e-6);
            if (row >= totalRows) continue;
            for (const auto& n : pl.notes)
            {
                if (n.track < 0 || (cmd.col >= 0 && n.src != cmd.col)) continue;
                const int a = (int) (n.s + 1.0e-6), b = juce::jmax (a + 1, (int) std::ceil (n.e - 1.0e-6));
                if (row < a || row >= b || rt.first + n.track >= numTracks) continue;
                Cell& cell = cellAt (row, rt.first + n.track);
                if (cell.fx == 0) { cell.fx = cmd.fx; cell.fxVal = perTick (cmd.fx, cmd.v); }
            }
        }
    }

    std::vector<juce::String> names;
    for (const auto& rt : rtracks)
        for (int c = 0; c < rt.outCols && (int) names.size() < numTracks; ++c)
            names.push_back (rt.name.isEmpty() ? trackName ((int) names.size()) : (rt.outCols > 1 ? rt.name + " " + juce::String (c + 1) : rt.name));

    // The effects of the tracks are worked out on an empty song that has the tracks (faders, EQ and effects are copied over below)
    auto mix = std::make_unique<Song>();
    mix->initEmpty();
    mix->bpm = bpm;
    mix->numTracks = juce::jmax (1, numTracks);
    for (const auto& rt : rtracks)
        for (int c = 0; c < rt.outCols && rt.first + c < numTracks; ++c) mix->tracks[rt.first + c].joined = c > 0;
    {
        std::vector<int> childOfLeaf, leaderOfLeaf;
        for (const auto& rt : rtracks) { childOfLeaf.push_back (rt.child); leaderOfLeaf.push_back (rt.first); }
        std::vector<std::vector<double>> noteRows (devTracks.size());
        for (size_t ti = 0; ti < rtracks.size(); ++ti)
        {
            auto& r = noteRows[(size_t) rtracks[ti].child];
            for (const auto& n : placed[ti].notes) if (n.pred < 0) r.push_back (n.s);
            std::sort (r.begin(), r.end());
        }
        std::vector<std::vector<DevCmd>> devCmds (devTracks.size());
        for (size_t k = 0; k < timeline.size(); ++k)
        {
            const auto& p = rpats[(size_t) timeline[k]];
            for (size_t c = 0; c < p.dev.size(); ++c)
                for (auto cmd : p.dev[c]) { cmd.row += startRow[k]; devCmds[c].push_back (cmd); }
        }
        applyTrackDevices (*mix, devTracks, childOfLeaf, leaderOfLeaf, noteRows, devCmds, grid, startRow, totalRows, lpb, headroom);
    }

    // A pattern that comes out differently at another place of the sequence (a phrase that runs on into it) becomes a pattern of its own
    std::vector<Pattern> patterns (rpats.size());
    std::vector<char> have (rpats.size(), 0);
    std::map<int, std::vector<int>> copies;
    auto sameCells = [numTracks] (const Pattern& a, const Pattern& b)
    {
        for (int r = 0; r < a.numRows; ++r)
            for (int t = 0; t < numTracks; ++t)
            {
                const Cell& x = a.at (r, t); const Cell& y = b.at (r, t);
                if (x.note != y.note || x.inst != y.inst || x.vol != y.vol || x.fx != y.fx || x.fxVal != y.fxVal) return false;
            }
        if (a.lanes.size() != b.lanes.size()) return false;
        for (size_t i = 0; i < a.lanes.size(); ++i)
        {
            const auto& x = a.lanes[i]; const auto& y = b.lanes[i];
            if (x.track != y.track || x.param != y.param || x.points.size() != y.points.size()) return false;
            for (size_t k = 0; k < x.points.size(); ++k)
                if (std::abs (x.points[k].row - y.points[k].row) > 0.01f || std::abs (x.points[k].value - y.points[k].value) > 0.004f) return false;
        }
        return true;
    };
    std::vector<int> outOrder;
    for (size_t k = 0; k < timeline.size(); ++k)
    {
        const int p = timeline[k];
        int use = -1;
        if (! have[(size_t) p]) { have[(size_t) p] = 1; patterns[(size_t) p] = std::move (grid[k]); copies[p].push_back (p); use = p; }
        else
        {
            for (int c : copies[p]) if (use < 0 && sameCells (patterns[(size_t) c], grid[k])) use = c;
            if (use < 0) { use = (int) patterns.size(); copies[p].push_back (use); patterns.push_back (std::move (grid[k])); }
        }
        if (k < order.size()) outOrder.push_back (use);
    }

    song.initEmpty();   // (the effects, faders and racks of the song that was open do not belong to the imported one)
    commit (song, title, bpm, lpb, ticks, juce::jmax (1, numTracks), std::move (patterns), std::move (outOrder), std::move (instruments), names, {});
    song.masterVol = mix->masterVol;
    for (int s = 0; s < kNumFxSlots; ++s) song.masterFx[s] = mix->masterFx[s];
    for (const auto& rt : rtracks)
        for (int c = 0; c < rt.outCols && rt.first + c < numTracks; ++c)
        {
            auto& t = song.tracks[rt.first + c];
            const auto name = t.name;
            t = mix->tracks[rt.first + c];
            t.name = name;
            t.mute = rt.mute;
        }
    return true;
}
} // namespace tk
