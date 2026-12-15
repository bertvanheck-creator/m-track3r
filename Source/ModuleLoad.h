#pragma once
// Classic modules (0.3.267): reads a ProTracker .mod, a FastTracker 2 .xm or an Impulse Tracker .it into one form, `Module`. ModuleConvert.h makes a song of it.
// Every read is checked against the size of the file: a damaged or hostile module gives an error or a shorter song, never a read outside it.
#include "Import.h"
#include <cmath>
#include <vector>

namespace tk
{
namespace modimp
{
enum Format { FmtMod, FmtXm, FmtIt };
enum { NoteNone = -1, NoteOffEv = -2, NoteCutEv = -3, NoteFadeEv = -4 };

// The notes are numbered 0 .. 119, 60 = the key that plays a sample at its own rate (C-4 here and in FastTracker, C-5 in Impulse Tracker).
// volCmd, the volume column: v set, u / d slide up / down, a / b fine up / down, s vibrato speed, h vibrato (depth), p pan, r / l pan slide right / left,
// g tone portamento, e / f pitch down / up. cmd, the effect: the sign of the format itself ('0' .. 'Z' in MOD and XM, 'A' .. 'Z' in IT).
struct Event
{
    juce::int16 note = NoteNone;
    juce::uint8 inst = 0;              // 1 ..; 0 = none
    char volCmd = 0; juce::uint8 volArg = 0;
    char cmd = 0; juce::uint8 arg = 0;
    bool empty() const { return note == NoteNone && inst == 0 && volCmd == 0 && cmd == 0; }
};

struct Sample
{
    juce::String name;
    juce::AudioBuffer<float> buf;
    double rate = 8363.0;              // what key 60 plays, before rel and cents
    int rel = 0; float cents = 0.0f;   // semitones and cents on top
    int vol = 64;                      // 0 .. 64
    float gain = 1.0f;                 // the global volume of the sample
    int pan = -1;                      // 0 .. 255, -1 = none of its own
    int loopStart = 0, loopEnd = 0, loopMode = 0; bool loopOut = true;   // loopOut: the loop goes on after the key is let go
    float vibCents = 0.0f, vibHz = 0.0f; double vibRise = 0.0; bool vibOdd = false;   // vibOdd: not a sine
    bool hasData() const { return buf.getNumSamples() > 1; }
    double hz() const { return rate * std::exp2 ((rel + cents / 100.0) / 12.0); }
};

struct Envelope
{
    bool on = false;
    std::vector<std::pair<int, float>> pts;   // tick, 0 .. 1
    int sus = -1;                              // the point where it waits for the key (the last one of a sustain loop)
    int loopA = -1, loopB = -1;
    bool susLoop = false;
};

struct Instr
{
    juce::String name;
    int samp[120], key[120];                   // which sample a key plays (-1 none), and at which key
    Envelope vol, pan, pitch;
    double fadeTicks = 0.0;                    // the ticks a let go note takes to fade (0: it does not)
    int nna = 0, dct = 0, dca = 0;             // 0 cut, 1 continue, 2 off, 3 fade; duplicate check 0 off, 1 note, 2 sample, 3 instrument; its action 0 cut, 1 off, 2 fade
    float gain = 1.0f;
    int panAt = -1;                            // 0 .. 255
    int cutoff = -1, reso = -1;                // 0 .. 127, -1 = leaves the filter of the channel
    bool filterEnv = false, swing = false;
    Instr() { for (int k = 0; k < 120; ++k) { samp[k] = -1; key[k] = k; } }
};

struct Pat { int rows = 64; std::vector<Event> ev; juce::String name; };

struct Module
{
    Format fmt = FmtMod;
    juce::String title, message, kind;
    int channels = 4, speed = 6, tempo = 125, restart = 0;
    double gvol = 1.0;
    bool linear = false;                       // slides in semitones (else in Amiga periods)
    bool oldFx = false, compatG = false, instMode = false, hardLimits = false;   // hardLimits: the three octaves of ProTracker
    std::vector<Pat> pats;
    std::vector<int> order;                    // pattern numbers (kSkip: a "+++" mark)
    static constexpr int kSkip = -2;
    int afterEnd = 0;                          // positions behind the first end mark (other songs in the same file)
    std::vector<Sample> samples;
    std::vector<Instr> insts;
    float chanPan[64] {}, chanVol[64]; bool chanMute[64] {}; bool surround = false;
    juce::uint8 sfKind[16] {}, zKind[128] {}, zVal[128] {};   // what the macros of IT do: 0 something else, 1 cutoff, 2 resonance
    ImportReport* rep = nullptr;

    Module() { for (auto& v : chanVol) v = 1.0f; }
    Event& at (int p, int r, int c) { return pats[(size_t) p].ev[(size_t) (r * channels + c)]; }
    void miss (const juce::String& what, const juce::String& where = {}) { if (rep != nullptr) rep->miss (what, where); }
};

// Bytes of the file, little endian unless it says so. Past the end: 0, and `bad`.
struct Bytes
{
    const juce::uint8* d = nullptr; size_t n = 0, pos = 0; bool bad = false;
    Bytes (const void* p, size_t len) : d (static_cast<const juce::uint8*> (p)), n (len) {}
    size_t left() const { return pos < n ? n - pos : 0; }
    void seek (size_t p) { if (p > n) { bad = true; p = n; } pos = p; }
    void skip (size_t k) { seek (k > left() ? n + 1 : pos + k); }
    int u8() { if (pos >= n) { bad = true; return 0; } return d[pos++]; }
    int s8() { return (int) (juce::int8) u8(); }
    int u16() { const int a = u8(); return a | (u8() << 8); }
    int u16be() { const int a = u8(); return (a << 8) | u8(); }
    juce::uint32 u32() { const auto a = (juce::uint32) u16(); return a | ((juce::uint32) u16() << 16); }
    juce::String str (size_t k)                // up to the first 0; no control characters (the texts of modules often hold line art)
    {
        juce::String s; bool done = false;
        for (size_t i = 0; i < k; ++i)
        {
            const int c = u8();
            if (c == 0) done = true;
            if (! done) s += juce::String::charToString ((juce::juce_wchar) (c < 32 ? ' ' : c));
        }
        return s.trimEnd();
    }
    bool is (size_t at, const char* tag) const { const size_t k = std::strlen (tag); return at + k <= n && std::memcmp (d + at, tag, k) == 0; }
};

constexpr int kMaxFrames = 1 << 26;            // (64 million: more than any module holds)

//==============================================================================
// ProTracker and its family
inline int noteOfPeriod (int period) { return period <= 0 ? NoteNone : juce::jlimit (0, 119, juce::roundToInt (12.0 * std::log2 (428.0 / period)) + 60); }

// What the four bytes at 1080 say: the channels (0 = no known tag: the old 15-instrument layout, if it is one at all)
inline int modChannels (const Bytes& b, bool& flt8)
{
    flt8 = false;
    if (b.n < 1084) return 0;
    const auto* t = b.d + 1080;
    auto tag = [&] (const char* s) { return std::memcmp (t, s, 4) == 0; };
    if (tag ("M.K.") || tag ("M!K!") || tag ("M&K!") || tag ("N.T.") || tag ("FLT4") || tag ("EXO4") || tag ("4CHN")) return 4;
    if (tag ("FLT8") || tag ("EXO8")) { flt8 = true; return 8; }
    if (tag ("OCTA") || tag ("OKTA") || tag ("CD81")) return 8;
    auto digit = [] (int c) { return c >= '0' && c <= '9'; };
    if (digit (t[0]) && std::memcmp (t + 1, "CHN", 3) == 0) return t[0] - '0';
    if (digit (t[0]) && digit (t[1]) && t[2] == 'C' && (t[3] == 'H' || t[3] == 'N')) return (t[0] - '0') * 10 + (t[1] - '0');
    if (std::memcmp (t, "TDZ", 3) == 0 && digit (t[3])) return t[3] - '0';
    return 0;
}

inline bool loadMod (Bytes b, Module& m, juce::String& err)
{
    bool flt8 = false;
    int ch = modChannels (b, flt8);
    const bool old15 = ch == 0;
    const int numSmp = old15 ? 15 : 31;
    if (b.n < (size_t) (old15 ? 600 : 1084)) { err = "not a module, or cut short"; return false; }
    if (old15)                                 // the layout of Soundtracker has no tag: believe it only when the header makes sense
    {
        ch = 4;
        size_t total = 0; bool ok = b.d[470] >= 1 && b.d[470] <= 128;
        for (int i = 0; i < 15 && ok; ++i)
        {
            const auto* h = b.d + 20 + i * 30;
            ok = h[25] <= 64 && h[24] < 16;
            total += (size_t) ((h[22] << 8) | h[23]) * 2;
        }
        int top = 0;
        for (int i = 0; i < 128 && ok; ++i) { ok = b.d[472 + i] < 64; top = juce::jmax (top, (int) b.d[472 + i]); }
        if (! ok || total == 0 || 600 + (size_t) (top + 1) * 1024 > b.n) { err = "not a module this version knows (no ProTracker, FastTracker or compatible tag)"; return false; }
    }
    if (ch < 1 || ch > 64) { err = "a module with " + juce::String (ch) + " channels"; return false; }
    m.fmt = FmtMod; m.kind = old15 ? "Soundtracker module" : ch == 4 ? "ProTracker module" : "MOD, " + juce::String (ch) + " channels";
    m.channels = ch; m.hardLimits = ch == 4;

    m.title = b.str (20);
    struct Head { int len, ls, ll; };
    std::vector<Head> heads;
    juce::StringArray texts;
    for (int i = 0; i < numSmp; ++i)
    {
        Sample s;
        s.name = b.str (22);
        texts.add (s.name);
        Head h;
        h.len = b.u16be() * 2;
        const int ft = b.u8() & 15;
        s.cents = (float) (ft < 8 ? ft : ft - 16) * 12.5f;      // eighths of a semitone
        s.vol = juce::jmin (64, b.u8());
        h.ls = b.u16be() * (old15 ? 1 : 2);                     // (Soundtracker counts the start of a loop in bytes)
        h.ll = b.u16be() * 2;
        if (h.ls + h.ll > h.len && h.ls / 2 + h.ll <= h.len) h.ls /= 2;
        heads.push_back (h);
        m.samples.push_back (std::move (s));
    }
    const int songLen = juce::jlimit (1, 128, b.u8());
    const int restart = b.u8();
    m.restart = restart < songLen && restart != 127 && restart != 120 ? restart : 0;
    int table[128], top = 0;
    for (auto& o : table) { o = b.u8(); top = juce::jmax (top, o & 127); }
    if (! old15) b.skip (4);
    for (int i = 0; i < songLen; ++i) m.order.push_back (flt8 ? table[i] / 2 : table[i]);

    int numPats = top + 1;
    const int chans = flt8 ? 4 : ch;                            // (the eight channels of Startrekker are two patterns of four)
    const size_t patBytes = (size_t) chans * 4 * 64;
    if (! old15)                                                // a few files list patterns they do not hold
    {
        while (numPats > 1 && b.pos + (size_t) numPats * patBytes > b.n) --numPats;
    }
    if (b.left() < patBytes) { err = "cut short: no pattern data"; return false; }
    if (flt8) numPats = (numPats + 1) / 2;
    for (int p = 0; p < numPats; ++p)
    {
        Pat pat; pat.rows = 64; pat.ev.resize ((size_t) (64 * ch));
        for (int half = 0; half < (flt8 ? 2 : 1); ++half)
            for (int r = 0; r < 64; ++r)
                for (int c = 0; c < chans; ++c)
                {
                    if (b.left() < 4) { b.skip (b.left()); continue; }
                    const int b0 = b.u8(), b1 = b.u8(), b2 = b.u8(), b3 = b.u8();
                    auto& e = pat.ev[(size_t) (r * ch + c + half * 4)];
                    e.note = (juce::int16) noteOfPeriod (((b0 & 15) << 8) | b1);
                    e.inst = (juce::uint8) ((b0 & 0xF0) | (b2 >> 4));
                    const int fx = b2 & 15;
                    if (fx != 0 || b3 != 0) { e.cmd = fx < 10 ? (char) ('0' + fx) : (char) ('A' + fx - 10); e.arg = (juce::uint8) b3; }
                }
        m.pats.push_back (std::move (pat));
    }
    for (int i = 0; i < numSmp; ++i)
    {
        auto& s = m.samples[(size_t) i];
        const auto& h = heads[(size_t) i];
        if (h.len <= 2) continue;
        if (b.is (b.pos, "ADPCM") && b.left() >= (size_t) (5 + 16 + (h.len + 1) / 2))   // (the packed samples of ModPlug)
        {
            b.skip (5);
            int tab[16]; for (auto& t : tab) t = b.s8();
            s.buf.setSize (1, h.len); int acc = 0;
            for (int k = 0; k < h.len; k += 2)
            {
                const int x = b.u8();
                acc = (juce::int8) (acc + tab[x & 15]); s.buf.setSample (0, k, acc / 128.0f);
                if (k + 1 < h.len) { acc = (juce::int8) (acc + tab[x >> 4]); s.buf.setSample (0, k + 1, acc / 128.0f); }
            }
        }
        else
        {
            const int n = (int) juce::jmin ((size_t) h.len, b.left());
            if (n < h.len) m.miss ("Samples that are cut short in the file", "sample " + juce::String (i + 1));
            if (n < 2) continue;
            s.buf.setSize (1, n);
            for (int k = 0; k < n; ++k) s.buf.setSample (0, k, (float) b.s8() / 128.0f);
        }
        if (h.ll > 2 && h.ls < s.buf.getNumSamples()) { s.loopStart = h.ls; s.loopEnd = juce::jmin (s.buf.getNumSamples(), h.ls + h.ll); }
    }
    for (int c = 0; c < ch && c < 64; ++c) m.chanPan[c] = (c & 3) == 0 || (c & 3) == 3 ? -0.5f : 0.5f;   // left right right left, as the Amiga, at half the width
    while (! texts.isEmpty() && texts[texts.size() - 1].trim().isEmpty()) texts.remove (texts.size() - 1);
    m.message = texts.joinIntoString ("\n");
    return true;
}

//==============================================================================
// FastTracker 2
inline bool loadXm (Bytes b, Module& m, juce::String& err)
{
    if (! b.is (0, "Extended Module: ")) { err = "not a FastTracker 2 module"; return false; }
    b.seek (17);
    m.title = b.str (20);
    b.skip (1);
    const auto tracker = b.str (20);
    const int version = b.u16();
    if (version < 0x0104) { err = "a FastTracker 2 module of the early version " + juce::String (version >> 8) + "." + juce::String::toHexString (version & 255).paddedLeft ('0', 2) + "; save it again in a newer tracker"; return false; }
    const size_t headAt = b.pos;
    const auto headLen = b.u32();
    const int songLen = b.u16();
    m.restart = b.u16();
    const int ch = b.u16(), numPats = b.u16(), numIns = b.u16(), flags = b.u16();
    const int sp = b.u16();
    m.speed = sp == 0 ? 6 : juce::jmin (31, sp);
    m.tempo = juce::jlimit (32, 255, b.u16());
    if (b.bad || ch < 1 || ch > 64 || numPats > 256 || numIns > 255) { err = "damaged: its header makes no sense"; return false; }
    m.fmt = FmtXm; m.kind = "FastTracker 2 module" + (tracker.isNotEmpty() && ! tracker.startsWithIgnoreCase ("FastTracker v2") ? " (" + tracker + ")" : juce::String());
    m.channels = ch; m.linear = (flags & 1) != 0; m.instMode = true;
    for (int i = 0; i < juce::jmin (256, songLen); ++i) m.order.push_back (b.u8());
    b.seek (headAt + headLen);

    for (int p = 0; p < numPats && ! b.bad; ++p)
    {
        const size_t at = b.pos;
        const auto hl = b.u32();
        b.skip (1);
        const int rows = b.u16(), size = b.u16();
        b.seek (at + hl);
        Pat pat; pat.rows = juce::jlimit (1, 256, rows == 0 ? 64 : rows); pat.ev.resize ((size_t) (pat.rows * ch));
        Bytes d (b.d + b.pos, juce::jmin (b.left(), (size_t) size));
        for (int r = 0; r < pat.rows && d.left() > 0; ++r)
            for (int c = 0; c < ch && d.left() > 0; ++c)
            {
                int v[5] {};
                const int k = d.u8();
                if (k & 0x80) { for (int q = 0; q < 5; ++q) if (k & (1 << q)) v[q] = d.u8(); }
                else { v[0] = k; for (int q = 1; q < 5; ++q) v[q] = d.u8(); }
                auto& e = pat.ev[(size_t) (r * ch + c)];
                if (v[0] == 97) e.note = NoteOffEv; else if (v[0] >= 1 && v[0] <= 96) e.note = (juce::int16) (v[0] + 11);
                e.inst = (juce::uint8) v[1];
                const int vx = v[2] >> 4, vy = v[2] & 15;
                auto vol = [&] (char cmd, int a) { e.volCmd = cmd; e.volArg = (juce::uint8) a; };
                if (v[2] >= 0x10 && v[2] <= 0x50) vol ('v', v[2] - 0x10);
                else switch (vx)
                {
                    case 6: vol ('d', vy); break;  case 7: vol ('u', vy); break;  case 8: vol ('b', vy); break;  case 9: vol ('a', vy); break;
                    case 10: vol ('s', vy); break; case 11: vol ('h', vy); break; case 12: vol ('p', vy * 16); break;
                    case 13: vol ('l', vy); break; case 14: vol ('r', vy); break; case 15: vol ('g', vy * 16); break;
                    default: break;
                }
                if ((v[3] != 0 || v[4] != 0) && v[3] < 36) { e.cmd = v[3] < 10 ? (char) ('0' + v[3]) : (char) ('A' + v[3] - 10); e.arg = (juce::uint8) v[4]; }
            }
        if (size > 0) b.skip ((size_t) size);
        m.pats.push_back (std::move (pat));
    }
    if (b.bad) { err = "cut short: its patterns are not complete"; return false; }

    juce::StringArray texts;
    for (int i = 0; i < numIns && b.left() > 4; ++i)
    {
        const size_t at = b.pos;
        const auto size = b.u32();
        Instr in;
        in.name = b.str (22);
        texts.add (in.name);
        b.skip (1);
        const int ns = b.u16();
        struct Head { juce::uint32 len; juce::uint32 ls, ll; int type, adpcm; };
        std::vector<Head> heads;
        const int first = (int) m.samples.size();
        float vibC = 0.0f, vibHz = 0.0f; double vibRise = 0.0; bool vibOdd = false;
        const double tickSec = 2.5 / m.tempo;
        if (ns > 0)
        {
            const auto headSize = b.u32();
            for (int k = 0; k < 96; ++k) { const int s = b.u8(); if (s < ns && k + 12 < 120) in.samp[k + 12] = first + s; }
            auto points = [&] (Envelope& e) { for (int k = 0; k < 12; ++k) { const int x = b.u16(), y = b.u16(); e.pts.push_back ({ x, (float) juce::jmin (64, y) / 64.0f }); } };
            points (in.vol); points (in.pan);
            const int nv = b.u8(), np = b.u8(), vs = b.u8(), vl0 = b.u8(), vl1 = b.u8(), ps = b.u8(), pl0 = b.u8(), pl1 = b.u8(), vt = b.u8(), pt = b.u8();
            auto finish = [] (Envelope& e, int count, int sus, int l0, int l1, int type)
            {
                e.pts.resize ((size_t) juce::jlimit (0, 12, count));
                e.on = (type & 1) != 0 && ! e.pts.empty();
                if ((type & 2) && sus < (int) e.pts.size()) e.sus = sus;
                if ((type & 4) && l0 < l1 && l1 < (int) e.pts.size()) { e.loopA = l0; e.loopB = l1; }
            };
            finish (in.vol, nv, vs, vl0, vl1, vt); finish (in.pan, np, ps, pl0, pl1, pt);
            const int wave = b.u8(), sweep = b.u8(), depth = b.u8() & 15, rate = b.u8() & 63;
            vibOdd = wave != 0;
            vibC = (float) depth / 64.0f * 100.0f; vibHz = (float) (rate / 256.0 / tickSec); vibRise = sweep * tickSec;
            if (depth == 0 || rate == 0) vibC = 0.0f;
            const int fade = b.u16();
            in.fadeTicks = fade > 0 ? 32768.0 / fade : 0.0;
            b.seek (at + size);
            for (int s = 0; s < ns && ! b.bad; ++s)
            {
                const size_t sat = b.pos;
                Head h;
                h.len = b.u32(); h.ls = b.u32(); h.ll = b.u32();
                Sample x;
                x.vol = juce::jmin (64, b.u8());
                x.cents = (float) b.s8() * 100.0f / 128.0f;
                h.type = b.u8();
                x.pan = b.u8();
                x.rel = b.s8();
                h.adpcm = b.u8();
                x.name = b.str (22);
                x.vibCents = vibC; x.vibHz = vibHz; x.vibRise = vibRise; x.vibOdd = vibOdd;
                heads.push_back (h);
                m.samples.push_back (std::move (x));
                if (headSize > 40) b.seek (sat + headSize);
            }
            if (b.bad) { err = "cut short: its instruments are not complete"; return false; }
            for (int s = 0; s < (int) heads.size(); ++s)
            {
                const auto& h = heads[(size_t) s];
                auto& x = m.samples[(size_t) (first + s)];
                const bool wide = (h.type & 16) != 0, stereo = (h.type & 32) != 0;
                if (h.adpcm == 0xAD && ! wide && ! stereo)
                {
                    int tab[16]; for (auto& t : tab) t = b.s8();
                    const int n = (int) juce::jmin ((size_t) juce::jmin (h.len, (juce::uint32) kMaxFrames), b.left() * 2);
                    x.buf.setSize (1, juce::jmax (0, n)); int acc = 0, cur = 0;
                    for (int k = 0; k < n; ++k) { if ((k & 1) == 0) cur = b.u8(); acc = (juce::int8) (acc + tab[(k & 1) ? cur >> 4 : cur & 15]); x.buf.setSample (0, k, acc / 128.0f); }
                }
                else
                {
                    const size_t bytes = juce::jmin ((size_t) h.len, b.left());
                    if (bytes < h.len) m.miss ("Samples that are cut short in the file", "instrument " + juce::String (i + 1));
                    const int nc = stereo ? 2 : 1, n = (int) juce::jmin ((size_t) kMaxFrames, bytes / (size_t) (wide ? 2 : 1) / (size_t) nc);
                    Bytes d (b.d + b.pos, bytes);
                    if (n > 0) x.buf.setSize (nc, n);
                    for (int c = 0; c < nc && n > 0; ++c)          // every value is stored as the difference with the one before
                    {
                        int acc = 0;
                        auto* o = x.buf.getWritePointer (c);
                        if (wide) for (int k = 0; k < n; ++k) { acc = (juce::int16) (acc + d.u16()); o[k] = (float) acc / 32768.0f; }
                        else for (int k = 0; k < n; ++k) { acc = (juce::int8) (acc + d.u8()); o[k] = (float) acc / 128.0f; }
                    }
                    b.skip (bytes);
                }
                const int unit = (wide ? 2 : 1) * (stereo ? 2 : 1), n = x.buf.getNumSamples();
                const auto ls = (juce::int64) h.ls / unit, le = ls + (juce::int64) h.ll / unit;
                if ((h.type & 3) != 0 && le > ls && ls < n) { x.loopStart = (int) ls; x.loopEnd = (int) juce::jmin ((juce::int64) n, le); x.loopMode = (h.type & 2) ? 1 : 0; }
            }
        }
        else b.seek (at + juce::jmax ((juce::uint32) 29, size));
        m.insts.push_back (std::move (in));
    }
    while (! texts.isEmpty() && texts[texts.size() - 1].trim().isEmpty()) texts.remove (texts.size() - 1);
    m.message = texts.joinIntoString ("\n");
    return true;
}

//==============================================================================
// Impulse Tracker: packed samples. Blocks of at most 32768 bytes of sound; inside a block the width of the next value changes as the sound needs it, and every value is the
// difference with the one before (IT 2.15: the difference of the difference).
struct BitReader
{
    const juce::uint8* d; size_t n; size_t at = 0; juce::uint32 buf = 0; int have = 0; bool dry = false;
    juce::uint32 get (int w)
    {
        while (have < w) { juce::uint32 x = 0; if (at < n) x = d[at++]; else dry = true; buf |= x << have; have += 8; }
        const juce::uint32 r = buf & ((1u << w) - 1u);
        buf >>= w; have -= w;
        return r;
    }
};

// Unpacks one channel of `frames` values; returns how many came out. `b` is left behind the last block it read.
inline int unpackIt (Bytes& b, std::vector<float>& out, int frames, bool wide, bool it215)
{
    const int full = wide ? 17 : 9, block = wide ? 0x4000 : 0x8000, bits = wide ? 16 : 8;
    out.clear();
    while ((int) out.size() < frames && b.left() >= 2)
    {
        const size_t len = juce::jmin ((size_t) b.u16(), b.left());
        BitReader r { b.d + b.pos, len };
        b.skip (len);
        const int want = juce::jmin (block, frames - (int) out.size());
        int width = full, d1 = 0, d2 = 0;
        for (int k = 0; k < want && ! r.dry;)
        {
            if (width < 1 || width > full) return (int) out.size();          // (damaged)
            juce::uint32 v = r.get (width);
            if (width < 7)                                                   // method A: one value is kept to say that the width changes
            {
                if (v == 1u << (width - 1)) { const int w = (int) r.get (wide ? 4 : 3) + 1; width = w < width ? w : w + 1; continue; }
            }
            else if (width < full)                                           // method B: a range of values is kept for it
            {
                const juce::uint32 border = ((wide ? 0xFFFFu : 0xFFu) >> (full - width)) - (wide ? 8u : 4u);
                if (v > border && v <= border + (wide ? 16u : 8u)) { const int w = (int) (v - border); width = w < width ? w : w + 1; continue; }
            }
            else if (v & (1u << bits)) { width = (int) ((v + 1) & 0xFF); continue; }   // method C: the top bit says it
            int x;
            if (width < bits) { const int sh = 32 - width; x = (int) (v << sh) >> sh; }
            else x = wide ? (int) (juce::int16) v : (int) (juce::int8) v;
            d1 += x; d2 += d1;
            const int y = it215 ? d2 : d1;
            out.push_back (wide ? (float) (juce::int16) y / 32768.0f : (float) (juce::int8) y / 128.0f);
            ++k;
        }
        if (r.dry) break;
    }
    return (int) out.size();
}

inline bool loadIt (Bytes b, Module& m, juce::String& err)
{
    if (! b.is (0, "IMPM") || b.n < 192) { err = "not an Impulse Tracker module"; return false; }
    b.seek (4);
    m.title = b.str (26);
    b.skip (2);                                                              // the highlight of the pattern editor
    const int ordNum = b.u16(), insNum = b.u16(), smpNum = b.u16(), patNum = b.u16(), cwt = b.u16(), cmwt = b.u16(), flags = b.u16(), special = b.u16();
    juce::ignoreUnused (cwt);
    m.gvol = juce::jmin (128, b.u8()) / 128.0;
    b.skip (1);
    m.speed = juce::jlimit (1, 31, b.u8()); m.tempo = juce::jlimit (32, 255, b.u8());
    const float sep = (float) juce::jmin (128, b.u8()) / 128.0f;
    b.skip (1);
    const int msgLen = b.u16(); const auto msgAt = b.u32();
    b.skip (4);
    int pan[64], cvol[64], used = 0;
    for (auto& p : pan) p = b.u8();
    for (auto& v : cvol) v = b.u8();
    if (ordNum > 1024 || insNum > 255 || smpNum > 4000 || patNum > 1024) { err = "damaged: its header makes no sense"; return false; }
    m.fmt = FmtIt; m.kind = "Impulse Tracker module";
    m.linear = (flags & 8) != 0; m.oldFx = (flags & 16) != 0; m.compatG = (flags & 32) != 0; m.instMode = (flags & 4) != 0;
    bool ended = false;
    for (int i = 0; i < ordNum; ++i)
    {
        const int o = b.u8();
        if (o == 255) ended = true;
        else if (ended) ++m.afterEnd;
        else m.order.push_back (o == 254 ? Module::kSkip : o);
    }
    std::vector<juce::uint32> insAt, smpAt, patAt;
    for (int i = 0; i < insNum; ++i) insAt.push_back (b.u32());
    for (int i = 0; i < smpNum; ++i) smpAt.push_back (b.u32());
    for (int i = 0; i < patNum; ++i) patAt.push_back (b.u32());
    if (b.bad) { err = "cut short: its header is not complete"; return false; }

    // the macros: what Zxx does (by default Z00-Z7F the cutoff, Z80-Z8F the resonance)
    m.sfKind[0] = 1;
    for (int i = 0; i < 16; ++i) { m.zKind[i] = 2; m.zVal[i] = (juce::uint8) (i * 8); }
    if ((flags & 0x80) != 0 || (special & 8) != 0)
    {
        if (special & 2) { const int edits = b.u16(); b.skip ((size_t) edits * 8); }
        if (b.left() >= 4896)
        {
            b.skip (9 * 32);
            auto kindOf = [] (const juce::String& s, int& val)
            {
                const auto t = s.removeCharacters (" ");
                if (! t.startsWith ("F0F0") || t.length() < 7) return 0;
                val = t.substring (6, 8).getHexValue32();
                const auto what = t.substring (4, 6);
                return what == "00" ? 1 : what == "01" ? 2 : 0;
            };
            int v = 0;
            for (int i = 0; i < 16; ++i) { const auto s = b.str (32); m.sfKind[i] = (juce::uint8) (s.contains ("z") ? kindOf (s, v) : 0); }
            for (int i = 0; i < 128; ++i) { const auto s = b.str (32); v = 0; const int k = kindOf (s, v); m.zKind[i] = (juce::uint8) k; m.zVal[i] = (juce::uint8) (k != 0 ? juce::jmin (127, v) : 0); }
        }
        b.bad = false;
    }

    const double tickSec = 2.5 / m.tempo;
    for (int i = 0; i < smpNum; ++i)
    {
        Sample s;
        b.bad = false; b.seek (smpAt[(size_t) i]);
        if (smpAt[(size_t) i] == 0 || ! b.is (b.pos, "IMPS") || b.left() < 80) { m.samples.push_back (std::move (s)); continue; }
        b.skip (17);
        s.gain = (float) juce::jmin (64, b.u8()) / 64.0f;
        const int fl = b.u8();
        s.vol = juce::jmin (64, b.u8());
        s.name = b.str (26);
        const int cvt = b.u8(), dfp = b.u8();
        if (dfp & 128) s.pan = juce::jmin (64, dfp & 127) * 255 / 64;
        const auto len = b.u32(), ls = b.u32(), le = b.u32(), c5 = b.u32(), ss = b.u32(), se = b.u32(), at = b.u32();
        const int vs = b.u8(), vd = juce::jmin (64, b.u8()), vr = b.u8(), vt = b.u8();
        s.rate = juce::jlimit (100.0, 384000.0, c5 == 0 ? 8363.0 : (double) c5);
        if (vs > 0 && vd > 0)
        {
            s.vibCents = (float) vd / 64.0f * 100.0f; s.vibHz = (float) (vs / 256.0 / tickSec); s.vibRise = vr > 0 ? vd * 256.0 / vr * tickSec : 0.0; s.vibOdd = vt != 0;
        }
        const bool wide = (fl & 2) != 0, stereo = (fl & 4) != 0;
        if ((fl & 1) != 0 && len > 1 && at > 0 && at < b.n)
        {
            b.seek (at);
            const int nc = stereo ? 2 : 1, n = (int) juce::jmin (len, (juce::uint32) kMaxFrames);
            if (fl & 8)
            {
                std::vector<float> ch[2]; int got = n;
                for (int c = 0; c < nc; ++c) got = juce::jmin (got, unpackIt (b, ch[c], n, wide, (cvt & 4) != 0));
                if (got < n) m.miss ("Samples that are cut short in the file", "sample " + juce::String (i + 1));
                if (got > 1) { s.buf.setSize (nc, got); for (int c = 0; c < nc; ++c) s.buf.copyFrom (c, 0, ch[c].data(), got); }
            }
            else
            {
                const int got = (int) juce::jmin ((size_t) n, b.left() / (size_t) (wide ? 2 : 1) / (size_t) nc);
                if (got < n) m.miss ("Samples that are cut short in the file", "sample " + juce::String (i + 1));
                if (got > 1)
                {
                    s.buf.setSize (nc, got);
                    const bool sign = (cvt & 1) != 0, big = (cvt & 2) != 0, delta = (cvt & 4) != 0;
                    for (int c = 0; c < nc; ++c)
                    {
                        auto* o = s.buf.getWritePointer (c); int acc = 0;
                        for (int k = 0; k < got; ++k)
                        {
                            int v = wide ? (big ? b.u16be() : b.u16()) : b.u8();
                            if (delta) v = acc = (acc + v) & (wide ? 0xFFFF : 0xFF);
                            if (! sign) v ^= wide ? 0x8000 : 0x80;
                            o[k] = wide ? (float) (juce::int16) v / 32768.0f : (float) (juce::int8) v / 128.0f;
                        }
                    }
                }
            }
            const int got = s.buf.getNumSamples();
            auto loop = [&] (juce::uint32 a, juce::uint32 e, bool pp) { if (e > a && (int) juce::jmin (a, (juce::uint32) kMaxFrames) < got) { s.loopStart = (int) a; s.loopEnd = (int) juce::jmin (e, (juce::uint32) got); s.loopMode = pp ? 1 : 0; return true; } return false; };
            const bool normal = (fl & 16) != 0 && loop (ls, le, (fl & 64) != 0);
            if ((fl & 32) != 0 && loop (ss, se, (fl & 128) != 0)) { s.loopOut = false; if (normal) m.miss ("Samples with a second loop after the key is let go (the sample plays to its end instead)", "sample " + juce::String (i + 1)); }
        }
        m.samples.push_back (std::move (s));
    }
    juce::StringArray texts;
    if (m.instMode)
        for (int i = 0; i < insNum; ++i)
        {
            Instr in;
            b.bad = false; b.seek (insAt[(size_t) i]);
            if (insAt[(size_t) i] == 0 || ! b.is (b.pos, "IMPI") || b.left() < 550) { m.insts.push_back (in); texts.add ({}); continue; }
            const size_t at = b.pos;
            b.skip (17);
            const bool old = cmwt < 0x200;
            int oFlags = 0, oLs = 0, oLe = 0, oSs = 0, oSe = 0;
            if (old)
            {
                oFlags = b.u8(); oLs = b.u8(); oLe = b.u8(); oSs = b.u8(); oSe = b.u8(); b.skip (2);
                const int fade = b.u16(); in.fadeTicks = fade > 0 ? 512.0 / fade : 0.0;
                in.nna = b.u8() & 3; if (b.u8() & 1) { in.dct = 1; in.dca = 0; }
                b.skip (4);
            }
            else
            {
                in.nna = b.u8() & 3; in.dct = b.u8() & 3; in.dca = juce::jmin (2, b.u8());
                const int fade = b.u16(); in.fadeTicks = fade > 0 ? 1024.0 / fade : 0.0;
                const int pps = b.s8(); b.skip (1);
                in.gain = (float) juce::jmin (128, b.u8()) / 128.0f;
                const int dfp = b.u8(); if (! (dfp & 128)) in.panAt = juce::jmin (64, dfp) * 255 / 64;
                const int rv = b.u8(), rp = b.u8(); in.swing = rv > 0 || rp > 0 || pps != 0;
                b.skip (4);
            }
            in.name = b.str (26);
            texts.add (in.name);
            if (old) b.skip (6);
            else { const int ifc = b.u8(), ifr = b.u8(); if (ifc & 128) in.cutoff = ifc & 127; if (ifr & 128) in.reso = ifr & 127; b.skip (4); }
            b.seek (at + 64);
            for (int k = 0; k < 120; ++k) { const int key = b.u8(), s = b.u8(); in.key[k] = juce::jlimit (0, 119, key); if (s >= 1 && s <= smpNum) in.samp[k] = s - 1; }
            if (old)
            {
                b.seek (at + 504);
                if (oFlags & 1)
                {
                    for (int k = 0; k < 25; ++k) { const int t = b.u8(), v = b.u8(); if (t == 255) break; in.vol.pts.push_back ({ t, (float) juce::jmin (64, v) / 64.0f }); }
                    in.vol.on = ! in.vol.pts.empty();
                    const int n = (int) in.vol.pts.size();
                    if ((oFlags & 2) && oLe < n && oLs <= oLe) { in.vol.loopA = oLs; in.vol.loopB = oLe; }
                    if ((oFlags & 4) && oSe < n) { in.vol.sus = oSe; in.vol.susLoop = oSs != oSe; }
                }
            }
            else
                for (int which = 0; which < 3; ++which)
                {
                    b.seek (at + 304 + (size_t) which * 82);
                    Envelope e;
                    const int ef = b.u8(), num = juce::jmin (25, b.u8()), lb = b.u8(), le = b.u8(), sb = b.u8(), se = b.u8();
                    for (int k = 0; k < num; ++k) { const int v = b.s8(), t = b.u16(); e.pts.push_back ({ t, which == 0 ? (float) juce::jlimit (0, 64, v) / 64.0f : (float) juce::jlimit (0, 64, v + 32) / 64.0f }); }
                    e.on = (ef & 1) != 0 && ! e.pts.empty();
                    if ((ef & 2) && le < num && lb <= le) { e.loopA = lb; e.loopB = le; }
                    if ((ef & 4) && se < num) { e.sus = se; e.susLoop = sb != se; }
                    if (which == 2) in.filterEnv = (ef & 128) != 0;
                    (which == 0 ? in.vol : which == 1 ? in.pan : in.pitch) = std::move (e);
                }
            m.insts.push_back (std::move (in));
        }

    // patterns: only the channels that hold something, every value that repeats left out
    m.channels = 64;
    static const int portaTable[10] = { 0, 1, 4, 8, 16, 32, 64, 96, 128, 255 };
    for (int p = 0; p < patNum; ++p)
    {
        Pat pat;
        b.bad = false; b.seek (patAt[(size_t) p]);
        if (patAt[(size_t) p] == 0 || b.left() < 8) { pat.ev.resize (64 * 64); m.pats.push_back (std::move (pat)); continue; }
        const int size = b.u16(), rows = b.u16(); b.skip (4);
        if (rows > 512) m.miss ("Rows past the 512 a pattern can have here", "pattern " + juce::String (p));
        pat.rows = juce::jlimit (1, 512, rows == 0 ? 64 : rows); pat.ev.resize ((size_t) pat.rows * 64);
        Bytes d (b.d + b.pos, juce::jmin (b.left(), (size_t) size));
        int mask[64] {}, ln[64], li[64] {}, lv[64], lc[64] {}, la[64] {};
        for (int c = 0; c < 64; ++c) { ln[c] = 253; lv[c] = 255; }
        for (int r = 0; r < pat.rows && d.left() > 0;)
        {
            const int cv = d.u8();
            if (cv == 0) { ++r; continue; }
            const int c = (cv - 1) & 63;
            if (cv & 128) mask[c] = d.u8();
            const int k = mask[c];
            if (k & 1) ln[c] = d.u8();
            if (k & 2) li[c] = d.u8();
            if (k & 4) lv[c] = d.u8();
            if (k & 8) { lc[c] = d.u8(); la[c] = d.u8(); }
            auto& e = pat.ev[(size_t) (r * 64 + c)];
            used = juce::jmax (used, c + 1);
            if (k & 0x11) e.note = (juce::int16) (ln[c] < 120 ? ln[c] : ln[c] == 255 ? NoteOffEv : ln[c] == 254 ? NoteCutEv : ln[c] == 253 ? NoteNone : NoteFadeEv);
            if (k & 0x22) e.inst = (juce::uint8) li[c];
            if (k & 0x44)
            {
                const int v = lv[c];
                auto vol = [&] (char cmd, int a) { e.volCmd = cmd; e.volArg = (juce::uint8) a; };
                if (v <= 64) vol ('v', v); else if (v <= 74) vol ('a', v - 65); else if (v <= 84) vol ('b', v - 75); else if (v <= 94) vol ('u', v - 85); else if (v <= 104) vol ('d', v - 95);
                else if (v <= 114) vol ('e', (v - 105) * 4); else if (v <= 124) vol ('f', (v - 115) * 4); else if (v >= 128 && v <= 192) vol ('p', (v - 128) * 255 / 64);
                else if (v >= 193 && v <= 202) vol ('g', portaTable[v - 193]); else if (v >= 203 && v <= 212) vol ('h', v - 203);
            }
            if ((k & 0x88) && lc[c] >= 1 && lc[c] <= 26) { e.cmd = (char) ('A' + lc[c] - 1); e.arg = (juce::uint8) la[c]; }
        }
        m.pats.push_back (std::move (pat));
    }
    used = juce::jmax (1, used);
    for (auto& p : m.pats)                                                   // back to the channels that are used
    {
        std::vector<Event> ev; ev.reserve ((size_t) (p.rows * used));
        for (int r = 0; r < p.rows; ++r) for (int c = 0; c < used; ++c) ev.push_back (p.ev[(size_t) (r * 64 + c)]);
        p.ev = std::move (ev);
    }
    m.channels = used;
    for (int c = 0; c < 64; ++c)
    {
        const int p = pan[c] & 127;
        m.chanMute[c] = (pan[c] & 128) != 0;
        if (p == 100) { if (c < used) m.surround = true; } else m.chanPan[c] = ((float) juce::jmin (64, p) - 32.0f) / 32.0f * sep;
        m.chanVol[c] = (float) juce::jmin (64, cvol[c]) / 64.0f;
    }
    if ((special & 1) != 0 && msgLen > 0 && msgAt > 0 && msgAt < b.n)
    {
        b.bad = false; b.seek (msgAt);
        for (int k = 0; k < msgLen && b.left() > 0; ++k) { const int c = b.u8(); if (c == 0) break; m.message += c == 13 || c == 10 ? juce::String ("\n") : juce::String::charToString ((juce::juce_wchar) (c < 32 ? ' ' : c)); }
    }
    if (m.message.trim().isEmpty())
    {
        if (texts.isEmpty()) for (const auto& s : m.samples) texts.add (s.name);
        while (! texts.isEmpty() && texts[texts.size() - 1].trim().isEmpty()) texts.remove (texts.size() - 1);
        m.message = texts.joinIntoString ("\n");
    }
    return true;
}
} // namespace modimp
} // namespace tk
