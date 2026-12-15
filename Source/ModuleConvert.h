#pragma once
// Classic modules (0.3.267): makes a song of a Module (ModuleLoad.h). Included by Import.cpp only, after its helpers (commit, makeSampler).
//
// The module is played through once, row by row, the way its own tracker would: what a command with 00 repeats, the volume a note without an instrument number keeps,
// the Amiga period a slide has reached. Next to that runs a small model of what this program will do with the cells written so far. A cell gets the command of the module
// where the two agree. Where they drift apart (two effects on one note and only one fits, a slide that counts in periods) the next free cell puts it right: a volume in the
// volume column, a fine slide, a pan. What cannot be said at all goes into the report.
#include "ModuleLoad.h"
#include "FxCmd.h"
#include <functional>
#include <map>

namespace tk
{
namespace modimp
{
// What a cell does to its channel and to the song, the same for every format. Slides are counted in the units of the effect column: 1/16 semitone, or a period of the Amiga.
struct Act
{
    char pitch = 0; int speed = 0;               // '1' up, '2' down, '3' to the note: per tick
    double fine = 0.0;                           // once, up (+) or down (-)
    bool vib = false, trem = false;
    int arp = 0, tremor = -1;
    double volSlide = 0.0, fineVol = 0.0;        // per tick, once: 1/64
    int setVol = -1, retrig = 0, retVol = 0; bool retR = false;
    int cut = -1, keyOff = -1, delay = -1, offset = -1, finetune = -99, envPos = -1;
    int setPan = -1; double panSlide = 0.0;      // 0 .. 255, per tick
    int gliss = -1, vibWave = -1, tremWave = -1, led = -1;
    int jump = -1, brk = -1, setSpeed = 0, setTempo = 0, gvol = -1, gslide = 0, loop = -1, patDelay = 0;
    int past = -1;                               // IT: what happens to the older notes of the channel (0 cut, 1 off, 2 fade)
    bool filter = false, anyGlobal = false;
};

struct Adsr { float a = 0.0f, d = 0.1f, s = 1.0f, r = 0.004f, peak = 1.0f, ca = 0.0f, cd = 0.0f, cr = 0.0f; bool rough = false, bent = false; };   // rough: it goes round; bent: its shape is only approached

inline float envValue (const Envelope& e, double tick)
{
    if (e.pts.empty()) return 1.0f;
    if (tick <= e.pts.front().first) return e.pts.front().second;
    for (size_t i = 1; i < e.pts.size(); ++i)
        if (tick < e.pts[i].first)
        {
            const double a = e.pts[i - 1].first, w = juce::jmax (1.0, e.pts[i].first - a);
            return e.pts[i - 1].second + (float) ((tick - a) / w) * (e.pts[i].second - e.pts[i - 1].second);
        }
    return e.pts.back().second;
}

// The bend of a slope (Instrument::envBend) that comes closest to a curve: want (0 .. 1) gives how much of its height is left at a part of its time.
// With room it may also take less time than the curve has: a long thin tail costs less than a wrong beginning.
inline float fitBend (const std::function<double (double)>& want, double* shorter = nullptr)
{
    constexpr int n = 48;
    double w[n]; for (int i = 0; i < n; ++i) w[i] = juce::jlimit (0.0, 1.0, want ((i + 0.5) / n));
    double best = 1.0e9, len = 1.0; float curve = 0.0f;
    for (double d = 1.0; d >= (shorter != nullptr ? 0.2 : 1.0); d -= 0.05)
        for (int c = 0; c <= 40; ++c)
        {
            const float b = (float) ((c & 1) ? -(c + 1) / 2 : c / 2) / 20.0f;          // (from straight outwards: the straightest of two that fit as well)
            double err = 0.0;
            for (int i = 0; i < n; ++i) { const double e = Instrument::envBend ((float) juce::jmax (0.0, 1.0 - (i + 0.5) / n / d), b) - w[i]; err += e * e; }
            if (err < best - 1.0e-6) { best = err; curve = b; len = d; }
        }
    if (shorter != nullptr) *shorter = len;
    return curve;
}

// A volume envelope of points, with its sustain point and the fade after the key is let go, as attack, decay, sustain and release with bent slopes
inline Adsr fitEnvelope (const Envelope& e, double fadeTicks, double tickSec, bool cutWithout)
{
    Adsr o;
    const auto fadeAt = [&] (double t) { return fadeTicks > 0.0 ? juce::jmax (0.0, 1.0 - t / fadeTicks) : 1.0; };
    const bool looped = e.on && e.loopA >= 0 && e.loopB > e.loopA;
    if (! e.on)
    {
        o.r = cutWithout ? 0.004f : fadeTicks > 0.0 ? (float) juce::jlimit (0.004, 30.0, fadeTicks * tickSec) : 30.0f;   // (no fade at all: the note rings on)
        return o;
    }
    const double last = e.pts.back().first;
    const double hold = e.sus >= 0 ? e.pts[(size_t) e.sus].first : looped ? e.pts[(size_t) e.loopA].first : last;
    double peak = 0.0, tp = 0.0;
    for (double t = 0.0; t <= hold; t += 0.5) { const double v = envValue (e, t); if (v > peak + 1.0e-6) { peak = v; tp = t; } }
    if (looped && e.sus < 0) for (double t = hold; t <= e.pts[(size_t) e.loopB].first; t += 0.5) { const double v = envValue (e, t); if (v > peak + 1.0e-6) { peak = v; tp = t; } }
    if (peak < 0.004) { o.peak = 0.0f; return o; }
    o.peak = (float) peak;
    if (envValue (e, 0.0) < 0.9 * peak && tp > 0.0) { o.a = (float) (tp * tickSec); o.ca = fitBend ([&] (double x) { return envValue (e, tp * (1.0 - x)) / peak; }); }   // (backwards: from the top down)
    double level = envValue (e, hold);
    if (looped && e.sus < 0)
    {
        double sum = 0.0, lo = 9.0, hi = 0.0; int n = 0;
        for (double t = e.pts[(size_t) e.loopA].first; t <= e.pts[(size_t) e.loopB].first; t += 0.5) { const double v = envValue (e, t); sum += v; lo = juce::jmin (lo, v); hi = juce::jmax (hi, v); ++n; }
        level = n > 0 ? sum / n : level;
        o.rough = hi - lo > 0.12;
    }
    o.s = (float) juce::jlimit (0.0, 1.0, level / peak);
    if (peak - level > 0.004 * peak)
    {
        double end = hold;                       // (from where on it stands still)
        while (end > tp + 0.5 && std::abs (envValue (e, end - 0.5) - level) < 0.02 * peak) end -= 0.5;
        if (end <= tp) end = tp + 0.5;
        double part = 1.0;
        o.cd = fitBend ([&] (double x) { return (envValue (e, tp + (end - tp) * x) - level) / (peak - level); }, level < 0.02 ? &part : nullptr);
        o.d = (float) ((end - tp) * part * tickSec);
    }
    if (! looped)                                // how far the two are apart on the way
    {
        double sum = 0.0, most = 0.0; int n = 0;
        for (double t = 0.0; t <= juce::jmax (hold, 1.0); t += 0.5, ++n)
        {
            const double sec = t * tickSec, v = sec < o.a ? Instrument::envBend ((float) (sec / o.a), o.ca)
                                                : sec - o.a < o.d && o.s < 1.0f ? o.s + (1.0 - o.s) * Instrument::envBend ((float) (1.0 - (sec - o.a) / o.d), o.cd) : (double) o.s;
            const double d = std::abs (v - envValue (e, t) / peak); sum += d; most = juce::jmax (most, d);
        }
        o.bent = most > 0.25 || sum / n > 0.08;
    }
    // let go: the envelope runs on from the sustain point while the note fades
    const double from = e.sus >= 0 ? hold : looped ? hold : last, base = juce::jmax (1.0e-4, (double) envValue (e, from));
    auto rest = [&] (double t) { return (looped && e.sus < 0 ? 1.0 : envValue (e, from + t) / base) * fadeAt (t); };
    const double far = 30.0 / tickSec;
    double end = 0.0;
    while (end < far && rest (end) > 0.02) end += 0.5;
    if (o.s <= 0.0f) o.r = 0.05f;
    else { o.r = (float) juce::jlimit (0.004, 30.0, end * tickSec); if (end < far) o.cr = fitBend ([&] (double x) { return rest (end * x); }); }
    return o;
}

class Converter
{
public:
    explicit Converter (Module& mod) : m (mod) {}

    bool run (Song& song, const juce::String& fileName)
    {
        prepare();
        colsOf.assign ((size_t) m.channels, 1);
        for (int c = 0; c < m.channels; ++c) if (mayOverlap (c)) colsOf[(size_t) c] = kMaxCols;
        if (std::any_of (colsOf.begin(), colsOf.end(), [] (int n) { return n > 1; }))   // how many notes of a channel really sound together: played once to count them
        {
            auto* rep = m.rep; ImportReport quiet; m.rep = &quiet;
            convert();
            m.rep = rep;
            colsOf = used;
            for (int sum = total(); sum > kMaxTracks; --sum)
            {
                const auto most = std::max_element (colsOf.begin(), colsOf.end());
                if (*most <= 1) break;
                --*most;
                m.miss ("Notes that ring on under the next one: no track left for all of them");
            }
        }
        convert();
        if (restartAt > 0) putRestart();
        write (song, fileName);
        return true;
    }

private:
    static constexpr int kMaxCols = 4;
    struct Out { int note = kNone, inst = kNone, vol = kNone; char fx = 0; int val = 0; };
    struct Col { bool on = false; int inst = 0, samp = -1, key = 60; double ends = 0.0, began = 0.0, rings = 0.0; int tone = 0, vibS = 0, vibD = 0; bool aim = false; };   // aim: a 3xx in this column has a note to go to
    struct Chan
    {
        int inst = 0, samp = -1, col = 0, key = 60, lastNote = 60, nna = -1; bool on = false;
        double vol = 64.0, cvol = 1.0, pan = 128.0, shift = 0.0, target = 0.0, p0 = 428.0; bool sliding = false;
        double eVol = 64.0, ePan = 128.0, eShift = 0.0;                                             // what the program will make of it
        int up = 0, down = 0, tone = 0, vibS = 0, vibD = 0, tremS = 0, tremD = 0, slide = 0, vslide = 0, off = 0, fUp = 0, fDown = 0, fvUp = 0, fvDown = 0, xUp = 0, xDown = 0;
        int retX = 0, retY = 0, tremor = 0, gsl = 0, psl = 0, arp = 0, csl = 0, sx = 0, macro = 0, tsl = 0;
        int cut = 127, res = 0;
        double cslide = 0.0;                                                                        // IT: the channel volume slides by this in this row
        Col cols[kMaxCols];
    };
    struct Global { char f; int v, c; bool pinned; };
    struct FilterPoint { int pat, row, c, cut, res; };
    struct Slot { int inst, samp; };

    Module& m;
    std::vector<int> colsOf, used, baseOf, ord, newPos;
    std::vector<Chan> ch;
    std::vector<std::vector<Out>> out;                 // per pattern: rows x every column of every channel
    std::vector<std::vector<char>> done, seen;         // rows that are written; places in the order list that have been played
    std::vector<Adsr> fits;
    std::vector<Slot> slots; std::map<std::pair<int, int>, int> slotOf;
    std::vector<char> ownPan, ownVol;                  // the channel moves its pan / volume itself: its place is not on the track
    std::vector<FilterPoint> filt; std::vector<char> filtSeen;
    int speed = 6, tempo = 125, steps = 0, restartAt = 0, loopRow[64] {}, loopCnt[64] {};
    double gv = 1.0, now = 0.0; bool usesGv = false;
    std::vector<Global> globals;

    int total() const { int n = 0; for (int x : colsOf) n += x; return n; }
    Out* cells (int pat, int row, int c) { return out[(size_t) pat].data() + (size_t) (row * total() + baseOf[(size_t) c]); }
    static juce::String at (int pat, int row, int c) { return "pattern " + juce::String (pat) + ", row " + juce::String (row) + ", channel " + juce::String (c + 1); }

    //==============================================================================
    void prepare()
    {
        if (! m.instMode)                              // samples are the instruments
        {
            m.insts.clear();
            for (int i = 0; i < (int) m.samples.size() && i < 255; ++i) { Instr in; in.name = m.samples[(size_t) i].name; for (auto& s : in.samp) s = i; m.insts.push_back (std::move (in)); }
        }
        if (m.pats.empty()) { Pat p; p.ev.resize ((size_t) (64 * m.channels)); m.pats.push_back (std::move (p)); }
        int empty = -1;
        for (size_t i = 0; i < m.order.size(); ++i)    // the order list without its "+++" marks; a jump to one lands behind it
        {
            newPos.push_back ((int) ord.size());
            int o = m.order[i];
            if (o == Module::kSkip) continue;
            if (o < 0 || o >= (int) m.pats.size())
            {
                if (empty < 0) { empty = (int) m.pats.size(); Pat p; p.ev.resize ((size_t) (64 * m.channels)); m.pats.push_back (std::move (p)); }
                o = empty;
            }
            ord.push_back (o);
        }
        if (ord.empty()) ord.push_back (0);
        if (m.afterEnd > 0) m.miss ("Positions behind the end mark of the order list (their patterns are in the pattern list)", juce::String (m.afterEnd) + " positions");

        // the speed and tempo the first row sets are the ones of the song
        for (int c = 0; c < m.channels; ++c)
        {
            int s = m.speed, t = m.tempo;
            speedOf (m.at (ord[0], 0, c), nullptr, s, t);
            m.speed = s; m.tempo = t;
        }
        const double tickSec = 2.5 / m.tempo;
        for (const auto& in : m.insts) fits.push_back (fitEnvelope (in.vol, in.fadeTicks, tickSec, m.fmt != FmtIt || ! m.instMode));

        for (int i = 0; i < (int) m.insts.size(); ++i) // every instrument keeps its place: the sample on its middle key
        {
            const auto& in = m.insts[(size_t) i];
            int s = in.samp[60];
            auto good = [&] (int x) { return x >= 0 && x < (int) m.samples.size() && m.samples[(size_t) x].hasData(); };
            for (int k = 0; k < 120 && ! good (s); ++k) s = in.samp[k];
            if (good (s)) slotFor (i, s);
        }

        ownPan.assign ((size_t) m.channels, 0); ownVol = ownPan;
        for (const auto& p : m.pats)
            for (size_t i = 0; i < p.ev.size(); ++i)
            {
                const auto& e = p.ev[i]; const size_t c = i % (size_t) m.channels;
                const int x = e.arg >> 4;
                if (e.volCmd == 'p' || e.volCmd == 'l' || e.volCmd == 'r') ownPan[c] = 1;
                if (m.fmt != FmtIt) { if (e.cmd == '8' || e.cmd == 'P' || (e.cmd == 'E' && x == 8)) ownPan[c] = 1; }
                else
                {
                    if (e.cmd == 'X' || e.cmd == 'P' || (e.cmd == 'S' && x == 8)) ownPan[c] = 1;
                    if (e.cmd == 'M' || e.cmd == 'N') ownVol[c] = 1;
                    if (e.cmd == 'V' || e.cmd == 'W') usesGv = true;
                    if (e.inst > 0 && e.inst <= m.insts.size() && e.note >= 0 && e.note < 120) { int s, k; resolve (e.inst, e.note, s, k); if (panOf (e.inst, s) >= 0) ownPan[c] = 1; }
                }
            }
    }

    bool mayOverlap (int c) const                      // a channel whose notes may ring on under the next one
    {
        if (m.fmt != FmtIt || ! m.instMode) return false;
        for (const auto& p : m.pats)
            for (int r = 0; r < p.rows; ++r)
            {
                const auto& e = p.ev[(size_t) (r * m.channels + c)];
                if (e.inst > 0 && e.inst <= m.insts.size() && m.insts[(size_t) e.inst - 1].nna != 0) return true;
                if (e.cmd == 'S' && e.arg >= 0x74 && e.arg <= 0x76) return true;
            }
        return false;
    }

    void resolve (int inst, int note, int& samp, int& key) const
    {
        samp = -1; key = note;
        if (inst < 1 || inst > (int) m.insts.size() || note < 0 || note > 119) return;
        const auto& in = m.insts[(size_t) inst - 1];
        samp = in.samp[note]; key = in.key[note];
        if (samp >= (int) m.samples.size()) samp = -1;
    }
    int panOf (int inst, int samp) const               // the pan a note brings along: 0 .. 255, -1 = none
    {
        if (samp >= 0 && samp < (int) m.samples.size() && m.samples[(size_t) samp].pan >= 0) return m.samples[(size_t) samp].pan;
        return inst >= 1 && inst <= (int) m.insts.size() ? m.insts[(size_t) inst - 1].panAt : -1;
    }
    int slotFor (int inst, int samp)                   // the instrument of the song that plays this sample of this instrument
    {
        if (const auto it = slotOf.find ({ inst, samp }); it != slotOf.end()) return it->second;
        if ((int) slots.size() >= kMaxInstruments) { m.miss ("Samples past the " + juce::String (kMaxInstruments) + " instruments a song can have"); return juce::jmax (0, (int) slots.size() - 1); }
        slots.push_back ({ inst, samp });
        return slotOf[{ inst, samp }] = (int) slots.size() - 1;
    }

    //==============================================================================
    // Speed and tempo count for the whole row they stand in, so they are read before anything else. k: the memory of the channel (may be null).
    void speedOf (const Event& e, Chan* k, int& sp, int& te) const
    {
        if (m.fmt != FmtIt)
        {
            if (e.cmd == 'F' && e.arg > 0) { if (e.arg < 32) sp = e.arg; else te = e.arg; }
            return;
        }
        if (e.cmd == 'A' && e.arg > 0) sp = juce::jmin (31, (int) e.arg);
        if (e.cmd == 'T')
        {
            int v = e.arg;
            if (k != nullptr) { if (v == 0) v = k->tsl; else if (v < 0x20) k->tsl = v; }
            if (v >= 0x20) te = v;
            else if (v > 0) te = juce::jlimit (32, 255, te + ((v & 0x10) ? 1 : -1) * (v & 15) * juce::jmax (1, sp - 1));
        }
    }

    void decodeFt (Chan& k, const Event& e, Act& a, const juce::String& where)
    {
        const bool mod = m.fmt == FmtMod;
        const int va = e.volArg;
        switch (e.volCmd)
        {
            case 'v': a.setVol = va; break;
            case 'u': a.volSlide += va; break;   case 'd': a.volSlide -= va; break;
            case 'a': a.fineVol += va; break;    case 'b': a.fineVol -= va; break;
            case 's': if (va) k.vibS = va; break;
            case 'h': if (va) k.vibD = va; a.vib = true; break;
            case 'p': a.setPan = va; break;
            case 'r': a.panSlide += va; break;   case 'l': a.panSlide -= va; break;
            case 'g': if (va) k.tone = va; a.pitch = '3'; a.speed = k.tone; break;
            default: break;
        }
        const int v = e.arg, x = v >> 4, y = v & 15;
        auto mem = [&] (int& s) { if (v != 0) s = v; return s; };
        auto slide = [&] (int s) { if (s >> 4) a.volSlide += s >> 4; else a.volSlide -= s & 15; };
        switch (e.cmd)
        {
            case '0': a.arp = v; break;
            case '1': case '2': { const int s = mod ? v : mem (e.cmd == '1' ? k.up : k.down); if (s) { a.pitch = e.cmd; a.speed = s; } break; }
            case '3': mem (k.tone); a.pitch = '3'; a.speed = k.tone; break;
            case '5': a.pitch = '3'; a.speed = k.tone; slide (mod ? v : mem (k.slide)); break;
            case '4': if (x) k.vibS = x; if (y) k.vibD = y; a.vib = true; break;
            case '6': a.vib = true; slide (mod ? v : mem (k.slide)); break;
            case '7': if (x) k.tremS = x; if (y) k.tremD = y; a.trem = true; break;
            case '8': a.setPan = v; break;
            case '9': a.offset = mem (k.off); break;
            case 'A': slide (mod ? v : mem (k.slide)); break;
            case 'B': a.jump = v; break;
            case 'C': a.setVol = juce::jmin (64, v); break;
            case 'D': a.brk = x * 10 + y; break;
            case 'F': if (v > 0 && v < 32) a.setSpeed = v; else if (v >= 32) a.setTempo = v; break;
            case 'G': a.gvol = juce::jmin (64, v); break;
            case 'H': a.gslide = mem (k.gsl); break;
            case 'K': a.keyOff = v; break;
            case 'L': a.envPos = v; break;
            case 'P': { const int s = mem (k.psl); if (s >> 4) a.panSlide += s >> 4; else a.panSlide -= s & 15; break; }
            case 'R': if (x) k.retX = x; if (y) k.retY = y; a.retrig = k.retY; a.retVol = k.retX; a.retR = true; break;
            case 'T': a.tremor = mem (k.tremor); break;
            case 'X':
                if (x == 1) { if (y) k.xUp = y; a.fine += k.xUp * 0.25; }
                else if (x == 2) { if (y) k.xDown = y; a.fine -= k.xDown * 0.25; }
                break;
            case 'E':
                switch (x)
                {
                    case 0x0: a.led = y; break;
                    case 0x1: if (y) k.fUp = y; else if (mod) break; a.fine += k.fUp; break;
                    case 0x2: if (y) k.fDown = y; else if (mod) break; a.fine -= k.fDown; break;
                    case 0x3: a.gliss = y; break;
                    case 0x4: a.vibWave = y; break;
                    case 0x5: a.finetune = y; break;
                    case 0x6: a.loop = y; break;
                    case 0x7: a.tremWave = y; break;
                    case 0x8: a.setPan = y * 17; break;
                    case 0x9: a.retrig = y; break;
                    case 0xA: if (y) k.fvUp = y; else if (mod) break; a.fineVol += k.fvUp; break;
                    case 0xB: if (y) k.fvDown = y; else if (mod) break; a.fineVol -= k.fvDown; break;
                    case 0xC: a.cut = y; break;
                    case 0xD: a.delay = y; break;
                    case 0xE: a.patDelay = y; break;
                    case 0xF: if (y) m.miss ("EFx (the loop played backwards bit by bit, \"funk repeat\")", where); break;
                    default: break;
                }
                break;
            default: if (e.cmd != 0) m.miss (juce::String ("The effect ") + juce::String::charToString ((juce::juce_wchar) e.cmd) + "xx, which " + (mod ? "ProTracker" : "FastTracker 2") + " does not know", where); break;
        }
    }

    void decodeIt (Chan& k, const Event& e, Act& a, const juce::String& where)
    {
        const int va = e.volArg;
        auto shared = [&] (int v) { if (v != 0) { k.up = v; if (! m.compatG) k.tone = v; } return k.up; };              // (E, F and, unless "compatible Gxx" is on, G share what 00 repeats)
        auto toneMem = [&] (int v) { if (v != 0) { k.tone = v; if (! m.compatG) k.up = v; } return k.tone; };
        auto pitch = [&] (int s, double dir)
        {
            if (s >= 0xF0) a.fine += dir * (s & 15);
            else if (s >= 0xE0) a.fine += dir * (s & 15) * 0.25;
            else if (s > 0) { a.pitch = dir > 0.0 ? '1' : '2'; a.speed = s; }
        };
        auto slide = [&] (int s, double& tick, double& once)                                                            // Dx0 up, D0y down, DxF and DFy once
        {
            const int x = s >> 4, y = s & 15;
            if (y == 0) tick += x; else if (x == 0) tick -= y; else if (y == 15) once += x; else if (x == 15) once -= y;
        };
        auto vmem = [&] { if (va) k.vslide = va; return k.vslide; };
        switch (e.volCmd)
        {
            case 'v': a.setVol = va; break;
            case 'u': a.volSlide += vmem(); break;  case 'd': a.volSlide -= vmem(); break;
            case 'a': a.fineVol += vmem(); break;   case 'b': a.fineVol -= vmem(); break;
            case 'e': case 'f': { const int s = shared (va); if (s > 0 && s < 0xE0) { a.pitch = e.volCmd == 'f' ? '1' : '2'; a.speed = s; } break; }
            case 'g': a.speed = toneMem (va); a.pitch = '3'; break;
            case 'h': if (va) k.vibD = va * 4; a.vib = true; break;
            case 'p': a.setPan = va; break;
            default: break;
        }
        const int v = e.arg, x = v >> 4, y = v & 15;
        auto mem = [&] (int& s) { if (v != 0) s = v; return s; };
        switch (e.cmd)
        {
            case 0: break;
            case 'A': if (v > 0) a.setSpeed = juce::jmin (31, v); if (v > 31) m.miss ("A speed of more than 31 ticks per row", where); break;
            case 'B': a.jump = v; break;
            case 'C': a.brk = v; break;
            case 'D': slide (mem (k.slide), a.volSlide, a.fineVol); break;
            case 'E': pitch (shared (v), -1.0); break;
            case 'F': pitch (shared (v), 1.0); break;
            case 'G': a.speed = toneMem (v); a.pitch = '3'; break;
            case 'H': if (x) k.vibS = x; if (y) k.vibD = y * 4; a.vib = true; break;
            case 'U': if (x) k.vibS = x; if (y) k.vibD = y; a.vib = true; break;
            case 'I':
            {
                const int s = mem (k.tremor), more = m.oldFx ? 1 : 0;
                a.tremor = (juce::jlimit (0, 15, juce::jmax (1, s >> 4) - 1 + more) << 4) | juce::jlimit (0, 15, juce::jmax (1, s & 15) - 1 + more);
                break;
            }
            case 'J': a.arp = mem (k.arp); break;
            case 'K': a.vib = true; slide (mem (k.slide), a.volSlide, a.fineVol); break;
            case 'L': a.pitch = '3'; a.speed = m.compatG ? k.tone : k.up; slide (mem (k.slide), a.volSlide, a.fineVol); break;
            case 'M': if (v <= 64) k.cvol = v / 64.0; break;
            case 'N': { double t = 0.0, f = 0.0; slide (mem (k.csl), t, f); k.cvol = juce::jlimit (0.0, 1.0, k.cvol + f / 64.0); k.cslide = t / 64.0; break; }
            case 'O': a.offset = mem (k.off); break;
            case 'P':
            {
                const int s = mem (k.psl), l = s >> 4, r = s & 15;                                                      // Px0 to the left, P0y to the right
                if (r == 0) a.panSlide -= l * 4; else if (l == 0) a.panSlide += r * 4;
                else if (r == 15) a.setPan = juce::jlimit (0, 255, juce::roundToInt (k.pan) - l * 4); else if (l == 15) a.setPan = juce::jlimit (0, 255, juce::roundToInt (k.pan) + r * 4);
                break;
            }
            case 'Q': { if (v) { k.retX = x; k.retY = y; } a.retrig = k.retY; a.retVol = k.retX; a.retR = true; break; }
            case 'R': if (x) k.tremS = x; if (y) k.tremD = y; a.trem = true; break;
            case 'S':
            {
                const int s = mem (k.sx), p = s & 15;
                switch (s >> 4)
                {
                    case 0x1: a.gliss = p; break;
                    case 0x3: a.vibWave = p > 2 ? 0 : p; break;
                    case 0x4: a.tremWave = p > 2 ? 0 : p; break;
                    case 0x5: break;
                    case 0x6: if (p) m.miss ("S6x (the row lasts x ticks longer)", where); break;
                    case 0x7:
                        if (p <= 2) a.past = p;
                        else if (p <= 6) k.nna = p - 3;
                        else m.miss ("S77 to S7C (envelopes switched on and off)", where);
                        break;
                    case 0x8: a.setPan = p * 17; break;
                    case 0x9: m.miss ("S91 (surround)", where); break;
                    case 0xA: if (p) m.miss ("SAx (a sample offset past 65280)", where); break;
                    case 0xB: a.loop = p; break;
                    case 0xC: a.cut = juce::jmax (1, p); break;
                    case 0xD: a.delay = juce::jmax (1, p); break;
                    case 0xE: a.patDelay = p; break;
                    case 0xF: k.macro = p; break;
                    default: m.miss ("The effect S" + juce::String::toHexString (s >> 4).toUpperCase() + "x", where); break;
                }
                break;
            }
            case 'T': a.setTempo = -1; break;                                                                           // (worked out by speedOf)
            case 'V': a.gvol = juce::jmin (128, v); break;
            case 'W': a.gslide = mem (k.gsl); break;
            case 'X': a.setPan = v; break;
            case 'Y': m.miss ("Yxx (panbrello)", where); break;
            case 'Z':
            {
                const int kind = v < 128 ? m.sfKind[k.macro] : m.zKind[v - 128], val = v < 128 ? v : m.zVal[v - 128];
                if (kind == 1) { k.cut = val; a.filter = true; }
                else if (kind == 2) { k.res = val; a.filter = true; }
                else m.miss ("Zxx that is not the cutoff or the resonance of the filter", where);
                break;
            }
            default: break;
        }
    }

    //==============================================================================
    double periodAt (const Chan& k, double shift) const { return k.p0 * std::exp2 (-shift / 12.0); }
    double moved (const Chan& k, double units) const   // where a slide of so many units brings the note: in semitones from the key it was struck at
    {
        if (m.linear) return k.shift + units / 16.0;
        const double lo = m.hardLimits ? juce::jmin (113.0, k.p0) : 14.0, hi = m.hardLimits ? juce::jmax (856.0, k.p0) : 6848.0;
        return 12.0 * std::log2 (k.p0 / juce::jlimit (lo, hi, periodAt (k, k.shift) - units));
    }
    int vibDepth (const Chan& k) const                 // in the steps of the effect column (1/8 semitone)
    {
        double d = k.vibD;
        if (m.fmt == FmtIt) d = k.vibD / 4.0 * (m.oldFx ? 1.0 : 0.5);
        else if (! m.linear) { const double p = periodAt (k, k.shift); d = 96.0 * std::log2 (p / juce::jmax (p * 0.25, p - 2.0 * k.vibD)); }
        return k.vibD == 0 ? 0 : juce::jlimit (1, 15, juce::roundToInt (d));
    }

    struct Fx { char f = 0; int v = 0; };
    // The command that moves the pitch by d semitones in this row: spread over its ticks, or at once when that comes closer
    Fx slideFx (double d, int ticks, bool once) const
    {
        const double per = ticks > 0 ? std::abs (d) * 16.0 / ticks : 0.0, whole = std::abs (d) * 16.0, fine = std::abs (d) * 64.0;
        const int rp = juce::roundToInt (per), rw = juce::roundToInt (whole), rf = juce::roundToInt (fine);
        const Fx spread { d > 0.0 ? '1' : '2', juce::jmin (255, rp) };
        if (! once && rp >= 1 && std::abs (per - rp) < 0.2 * per) return spread;
        if (rf == 0) return {};
        if (rf <= 15 && (rw == 0 || std::abs (whole - rw) > 0.1)) return { 'X', (d > 0.0 ? 0x10 : 0x20) | rf };
        if (rw <= 15) return { 'E', (d > 0.0 ? 0x10 : 0x20) | juce::jmax (1, rw) };
        if (rp >= 1) return spread;
        return { 'E', (d > 0.0 ? 0x10 : 0x20) | 15 };
    }

    static const char* nameOf (char f, int v)
    {
        switch (f)
        {
            case '0': return "an arpeggio";        case '3': case '5': return "a tone portamento"; case '4': case '6': return "a vibrato";
            case '7': return "a tremolo";          case '9': return "a sample offset";             case 'T': return "a tremor";
            case 'R': return "a retrigger";        case 'K': return "a key off";                   case 'L': return "an envelope position";
            case 'E':
                switch (v >> 4) { case 0x9: return "a retrigger"; case 0xC: return "a note cut"; case 0xD: return "a note delay"; case 0x5: return "a fine tuning"; default: return nullptr; }
            default: return nullptr;               // (volume, pan and slides: the next free cell makes up for them)
        }
    }

    //==============================================================================
    // One cell. fresh: nobody has written this row yet; otherwise the cells that are there are followed.
    void cell (int c, Event e, int pat, int row, bool fresh)
    {
        auto& k = ch[(size_t) c];
        Act a;
        const auto where = at (pat, row, c);
        k.cslide = 0.0;
        if (m.fmt == FmtIt) decodeIt (k, e, a, where); else decodeFt (k, e, a, where);
        const int n = juce::jmax (0, speed - 1);
        if (a.delay >= speed) { e.note = NoteNone; e.inst = 0; a.setVol = -1; }            // (so late that the row is over)
        auto* o = cells (pat, row, c);
        const bool live0 = k.on && now < k.cols[k.col].ends;

        // ---- which note
        if (e.inst > 0) k.inst = e.inst;
        int samp = -1, key = 60; bool starts = false, porta = false, silence = false;
        if (e.note >= 0)
        {
            resolve (k.inst, e.note, samp, key);
            const bool has = samp >= 0 && m.samples[(size_t) samp].hasData();
            if (a.pitch == '3' && k.on) porta = live0 && has;                               // (a sample that has run out does not come back by sliding)
            else if (has) starts = true;
            else silence = k.on;
            if (has) k.lastNote = e.note;
        }
        bool volSet = false;
        if (e.inst > 0 && e.note >= NoteNone)                                               // an instrument number brings the volume and the pan of its sample back
        {
            int s = samp, ky = 60;
            if (s < 0 || porta) resolve (k.inst, k.lastNote, s, ky);
            if (s >= 0) { k.vol = m.samples[(size_t) s].vol; volSet = true; }
            if (const int p = panOf (k.inst, s); p >= 0 && (m.fmt != FmtIt || starts)) k.pan = p;
        }
        if (a.setVol >= 0) { k.vol = a.setVol; volSet = true; }
        if (a.setPan >= 0) k.pan = a.setPan;
        if (a.past >= 0) pastNotes (c, k, o, a.past, fresh);

        if (starts)
        {
            k.col = column (c, k, o, samp, key, fresh);
            auto& q = k.cols[k.col];
            const auto& s = m.samples[(size_t) samp];
            const double hz = s.hz() * std::exp2 ((key - 60) / 12.0);
            q.on = true; q.inst = k.inst; q.samp = samp; q.key = key; q.began = now; q.rings = 0.0;
            q.ends = s.loopEnd > s.loopStart ? 1.0e18 : now + juce::jmax (0, s.buf.getNumSamples() - juce::jmax (0, a.offset) * 256) / hz + juce::jmax (0, a.delay) * 2.5 / tempo;
            k.on = true; k.samp = samp; k.key = key; k.shift = k.eShift = k.target = 0.0; k.sliding = false; k.nna = -1;
            k.p0 = 428.0 * 8363.0 / hz;
            if (a.finetune != -99)
            {
                const double cents = m.fmt == FmtMod ? (a.finetune < 8 ? a.finetune : a.finetune - 16) * 12.5 : (a.finetune - 8) * 12.5;
                const int steps8 = juce::jlimit (-8, 7, juce::roundToInt ((cents - s.cents) / 12.5));
                a.finetune = steps8 + 8;
                k.shift = steps8 / 8.0;
            }
            const auto& in = m.insts[(size_t) k.inst - 1];
            if (in.cutoff >= 0) { k.cut = in.cutoff; a.filter = true; }
            if (in.reso >= 0) { k.res = in.reso; a.filter = true; }
        }
        if (porta) { k.target = key - k.key; k.sliding = true; }
        const bool onItsWay = k.sliding;
        const bool live = starts || (live0 && k.on);
        auto& w = o[k.col];
        auto& q = k.cols[k.col];

        if (fresh)
        {
            if (starts) { w.note = key; w.inst = slotFor (k.inst - 1, samp); }
            else if (porta) { w.note = key; w.inst = slotFor (k.cols[k.col].inst - 1, k.samp); }
        }
        if (e.note == NoteOffEv || e.note == NoteFadeEv)
        {
            if (fresh) w.note = kNoteOff;
            letGo (k.cols[k.col]);
            k.on = false;
        }
        else if (e.note == NoteCutEv || silence)
        {
            if (fresh && k.on) w.vol = 0;
            k.on = false; q.on = false; q.rings = 0.0; k.eVol = 0.0;
        }

        // ---- where the pitch ends up in this row
        if (live && k.on)
        {
            if (a.fine != 0.0) k.shift = moved (k, a.fine);
            if (a.pitch == '1' || a.pitch == '2') k.shift = moved (k, (a.pitch == '1' ? 1.0 : -1.0) * a.speed * n);
            if (a.pitch == '3' && ! starts && k.sliding)
            {
                const double dir = k.target > k.shift ? 1.0 : -1.0, to = moved (k, dir * a.speed * n);
                if ((to - k.target) * dir >= -1.0e-6) { k.shift = k.target; k.sliding = false; } else k.shift = to;
            }
        }

        // ---- the command
        Fx take;
        if (fresh)
        {
            Fx wants[12]; int nw = 0;
            auto want = [&] (char f, int v) { if (nw < 12) wants[nw++] = { f, juce::jlimit (0, 255, v) }; };
            const auto volByte = [&] (double s) { return s > 0.0 ? juce::jmin (15, juce::roundToInt (s)) << 4 : juce::jmin (15, juce::roundToInt (-s)); };
            bool slid = a.volSlide == 0.0;
            if (live && k.on)
            {
                if (a.pitch == '3' && ! starts && (onItsWay || (q.aim && std::abs (k.shift - k.target) < 1.0e-6 && std::abs (k.shift - k.eShift) > 0.01)))
                {
                    const double need = std::abs (k.shift - k.eShift) * 16.0 / juce::jmax (1, n);
                    int sp = m.linear && std::abs (k.eShift - k.shift) <= a.speed * n / 16.0 + 0.01 ? a.speed                          // (the same units: as it is)
                             : k.sliding ? juce::roundToInt (need) : (int) std::ceil (need - 1.0e-6);
                    sp = juce::jlimit (1, 255, sp);
                    const bool near5 = q.tone == sp || (q.tone > 0 && (k.sliding ? std::abs (q.tone - sp) <= juce::jmax (1, sp * 3 / 10) : q.tone >= sp));   // (the speed it remembers will do: the next row makes up for the rest)
                    if (! slid && near5) { want ('5', volByte (a.volSlide)); slid = true; } else want ('3', sp);
                }
                if (starts && a.delay > 0) want ('E', 0xD0 | juce::jmin (15, a.delay));
                if (starts && a.offset > 0) want ('9', a.offset);
                if (a.cut >= 0 && a.cut < speed) want ('E', 0xC0 | juce::jmin (15, a.cut));
                if (a.keyOff >= 0 && a.keyOff < speed) want ('K', a.keyOff);
                if (a.retrig > 0 && a.retrig < speed) { if (a.retR) want ('R', (a.retVol << 4) | juce::jmin (15, a.retrig)); else want ('E', 0x90 | a.retrig); }
                else if (a.retrig > 0 && a.retR) m.miss ("A retrigger that is slower than the row", where);
                if (starts && a.finetune != -99 && a.finetune != 8) want ('E', 0x50 | a.finetune);
                if (a.arp > 0) want ('0', a.arp);
                if (a.pitch == '1' || a.pitch == '2' || a.fine != 0.0)
                {
                    const bool once = a.pitch != '1' && a.pitch != '2';
                    const double d = k.shift - k.eShift - (starts && a.finetune != -99 && nw > 0 && wants[0].f == 'E' && (wants[0].v >> 4) == 5 ? (a.finetune - 8) / 8.0 : 0.0);
                    if (n > 0 || once) if (const auto f = slideFx (d, n, once); f.f != 0) want (f.f, f.v);
                }
                if (a.vib && k.vibS > 0 && k.vibD > 0)
                {
                    const int d = vibDepth (k);
                    if (! slid && q.vibS == k.vibS && std::abs (q.vibD - d) <= juce::jmax (1, d / 3)) { want ('6', volByte (a.volSlide)); slid = true; } else want ('4', (juce::jmin (15, k.vibS) << 4) | d);
                }
                if (a.tremor >= 0) want ('T', a.tremor);
                if (a.trem && k.tremS > 0 && k.tremD > 0) want ('7', (juce::jmin (15, k.tremS) << 4) | juce::jmin (15, k.tremD));
                if (! slid && n > 0) want ('A', volByte (a.volSlide));
                if (a.fineVol != 0.0) want ('E', (a.fineVol > 0.0 ? 0xA0 : 0xB0) | juce::jmin (15, juce::roundToInt (std::abs (a.fineVol))));
                if (a.envPos >= 0) want ('L', a.envPos);
                if (a.panSlide != 0.0 && std::abs (a.panSlide) <= 15.0 && a.setPan < 0 && std::abs (k.pan - k.ePan) < 3.0) want ('P', a.panSlide > 0.0 ? (int) a.panSlide << 4 : (int) -a.panSlide);
            }
            if (a.setPan >= 0) want ('8', a.setPan);
            if (a.gliss >= 0) want ('E', 0x30 | a.gliss);
            if (a.vibWave >= 0) want ('E', 0x40 | a.vibWave);
            if (a.tremWave >= 0) want ('E', 0x70 | a.tremWave);
            if (a.led >= 0) want ('E', a.led);
            const bool global = a.jump >= 0 || a.brk >= 0 || a.setSpeed != 0 || a.setTempo != 0 || a.gvol >= 0 || a.gslide != 0 || a.loop >= 0 || a.patDelay != 0;
            if (nw == 0 && ! global)                                                        // nothing of its own: put right what earlier cells could not say
            {
                const double pan = engPanAtStart (k, starts);
                if (std::abs (k.pan - pan) > 2.0 && (live || steps == 0)) want ('8', juce::roundToInt (k.pan));
                else if (live && k.on && ! starts && std::abs (k.shift - k.eShift) >= 1.0 / 32.0) if (const auto f = slideFx (k.shift - k.eShift, n, true); f.f != 0) want (f.f, f.v);
            }
            if (nw > 0)
            {
                take = wants[0];
                w.fx = take.f; w.val = take.v;
                for (int i = 1; i < nw; ++i)
                    if (const auto* name = nameOf (wants[i].f, wants[i].v)) m.miss (juce::String ("Two effects on one note, where only one fits: left out ") + name, where);
            }
            // the volume at the start of the row
            const bool fineSaid = w.fx == 'E' && ((w.val >> 4) == 0xA || (w.val >> 4) == 0xB);
            const bool slideSaid = w.fx == 'A' || w.fx == '5' || w.fx == '6' || w.fx == 'R' || w.fx == 'K';   // (a slide that found no room: the row gets the volume it has halfway)
            const double v0 = juce::jlimit (0.0, 64.0, k.vol + (fineSaid ? 0.0 : a.fineVol) + (slideSaid ? 0.0 : a.volSlide * n * 0.5)) * k.cvol;
            if (live && k.on && w.vol == kNone && (starts ? a.setVol >= 0 || std::abs (v0 - 64.0) > 0.25 : volSet || std::abs (v0 - k.eVol) > 0.6)) w.vol = juce::jlimit (0, 128, juce::roundToInt (v0 * 2.0));
        }
        if (a.filter || (fresh && ! filtSeen[(size_t) (pat * m.channels + c)]))
            if (fresh) { filtSeen[(size_t) (pat * m.channels + c)] = 1; filt.push_back ({ pat, row, c, k.cut, k.res }); }

        follow (k, q, w, starts, live && k.on, n);

        // ---- and where the rest ends up
        k.vol = juce::jlimit (0.0, 64.0, k.vol + a.fineVol);
        k.vol = juce::jlimit (0.0, 64.0, k.vol + a.volSlide * n);
        if (a.retrig > 0 && a.retVol != 0) for (int t = a.retrig; t < speed; t += a.retrig) k.vol = retrigVol (k.vol, a.retVol);
        k.pan = juce::jlimit (0.0, 255.0, k.pan + a.panSlide * n);
        k.cvol = juce::jlimit (0.0, 1.0, k.cvol + k.cslide * n);
        if (a.cut >= 0 && a.cut < speed) { k.on = false; q.on = false; q.rings = 0.0; if (m.fmt != FmtIt) k.vol = 0.0; }   // (FastTracker: the channel itself is silent from here)
        if (a.keyOff >= 0 && a.keyOff < speed && k.on) { letGo (q); k.on = false; }

        // ---- what is said to the whole song
        auto say = [&] (char f, int v, bool pinned) { if (fresh) globals.push_back ({ f, juce::jlimit (0, 255, v), c, pinned }); };
        if (a.jump >= 0) { jump = a.jump < (int) newPos.size() ? newPos[(size_t) a.jump] : 0; if (jump >= (int) ord.size()) jump = 0; say ('B', jump, false); if (jump > 255) m.miss ("A jump past position 255", where); }
        if (a.brk >= 0)
        {
            int r = a.brk; if (m.fmt == FmtMod && r > 63) r = 0;
            if (r > 159) { m.miss ("A pattern break to a row past 159", where); r = 0; }
            brk = r; say ('D', ((r / 10) << 4) | (r % 10), false);
        }
        if (a.setSpeed != 0) say ('F', speed, false);
        if (a.setTempo != 0) say ('F', tempo, false);
        if (a.gvol >= 0) { gv = a.gvol / (m.fmt == FmtIt ? 128.0 : 64.0); say ('G', juce::roundToInt (gv * 64.0), false); }
        if (a.gslide != 0)
        {
            const int x = a.gslide >> 4, y = a.gslide & 15;
            if (m.fmt != FmtIt) { gv = juce::jlimit (0.0, 1.0, gv + (x != 0 ? x : -y) * n / 64.0); say ('H', a.gslide, false); }
            else
            {
                const double d = y == 0 ? x * n : x == 0 ? -y * n : y == 15 ? x : x == 15 ? -y : 0;
                gv = juce::jlimit (0.0, 1.0, gv + d / 128.0); say ('G', juce::roundToInt (gv * 64.0), false);
            }
        }
        if (a.loop >= 0)
        {
            say ('E', 0x60 | a.loop, true);
            if (a.loop == 0) loopRow[c & 63] = row;
            else if (loopCnt[c & 63] == 0) { loopCnt[c & 63] = a.loop; loopTo = loopRow[c & 63]; }
            else if (--loopCnt[c & 63] > 0) loopTo = loopRow[c & 63];
        }
        if (a.patDelay != 0) { say ('E', 0xE0 | a.patDelay, false); patDelay = juce::jmax (patDelay, a.patDelay); }
    }

    static double retrigVol (double v, int how)
    {
        switch (how)
        {
            case 1: v -= 1; break; case 2: v -= 2; break; case 3: v -= 4; break; case 4: v -= 8; break; case 5: v -= 16; break; case 6: v *= 2.0 / 3.0; break; case 7: v *= 0.5; break;
            case 9: v += 1; break; case 10: v += 2; break; case 11: v += 4; break; case 12: v += 8; break; case 13: v += 16; break; case 14: v *= 1.5; break; case 15: v *= 2.0; break;
            default: break;
        }
        return juce::jlimit (0.0, 64.0, v);
    }
    double engPanAtStart (const Chan& k, bool starts) const
    {
        if (! starts) return k.ePan;
        const int p = panOf (k.inst, k.samp);
        return p >= 0 ? p : k.ePan;
    }

    // What this program does with a cell it plays: volume, pitch, pan and what a command remembers
    void follow (Chan& k, Col& q, const Out& w, bool starts, bool live, int n)
    {
        const int x = w.val >> 4, y = w.val & 15;
        if (w.note >= 0) q.aim = ! starts;
        if (starts) { k.ePan = engPanAtStart (k, true); k.eShift = 0.0; k.eVol = w.vol >= 0 ? w.vol * 0.5 : 64.0; }
        else if (w.vol >= 0 && live) k.eVol = w.vol * 0.5;
        if (w.fx == '8') k.ePan = w.val;
        if (w.fx == '4') { if (x) q.vibS = x; if (y) q.vibD = y; }
        if (w.fx == '3' && w.val != 0) q.tone = w.val;
        if (! live) return;
        auto slide = [&] { k.eVol = juce::jlimit (0.0, 64.0, k.eVol + (x != 0 ? x : -y) * n); };
        switch (w.fx)
        {
            case '1': k.eShift += w.val / 16.0 * n; break;
            case '2': k.eShift -= w.val / 16.0 * n; break;
            case '3': case '5':
            {
                const double d = k.target - k.eShift, step = q.tone / 16.0 * n;
                if (q.aim) k.eShift = std::abs (d) <= step ? k.target : k.eShift + (d > 0.0 ? step : -step);
                if (w.fx == '5') slide();
                break;
            }
            case '6': case 'A': slide(); break;
            case 'P': k.ePan = juce::jlimit (0.0, 255.0, k.ePan + (x != 0 ? x : -y) * n); break;
            case 'R': if (y > 0) for (int t = y; t <= n; t += y) k.eVol = retrigVol (k.eVol, x); break;
            case 'X': k.eShift += (x == 1 ? 1.0 : -1.0) * y / 64.0; break;
            case 'E':
                if (x == 1) k.eShift += y / 16.0; else if (x == 2) k.eShift -= y / 16.0;
                else if (x == 5 && starts) k.eShift += (y - 8) / 8.0;
                else if (x == 0xA) k.eVol = juce::jmin (64.0, k.eVol + y); else if (x == 0xB) k.eVol = juce::jmax (0.0, k.eVol - y);
                break;
            default: break;
        }
    }

    //==============================================================================
    // Impulse Tracker: a new note does not have to end the old one. The old one stays in its note column and the new one goes into the next.
    void letGo (Col& q)
    {
        q.rings = now + (q.inst >= 1 && q.inst <= (int) fits.size() ? (double) fits[(size_t) q.inst - 1].r : 0.0);
        q.on = false;
    }
    bool rings (const Col& q) const { return (q.on || now < q.rings) && now < q.ends; }
    void end (Col& q, Out& cellOf, int how, bool fresh)          // how: 0 cut, 1 / 2 let go
    {
        if (! rings (q)) return;
        if (fresh && cellOf.note == kNone) { if (how == 0 && q.on) cellOf.vol = 0; else if (q.on) cellOf.note = kNoteOff; }
        if (how == 0) { q.on = false; q.rings = 0.0; } else if (q.on) letGo (q);
    }
    void pastNotes (int c, Chan& k, Out* o, int how, bool fresh)
    {
        for (int j = 0; j < colsOf[(size_t) c]; ++j) if (j != k.col) end (k.cols[j], o[j], how, fresh);
    }
    int column (int c, Chan& k, Out* o, int samp, int key, bool fresh)
    {
        const int nc = colsOf[(size_t) c];
        if (nc == 1) return 0;
        if (! fresh)                                             // (the column this note was given when the row was written)
        {
            for (int j = 0; j < nc; ++j) if (o[j].note == kNoteOff && j != k.col) letGo (k.cols[j]);
            for (int j = 0; j < nc; ++j) if (o[j].note >= 0 && o[j].fx != '3' && o[j].fx != '5') { if (j != k.col && o[k.col].note == kNoteOff) letGo (k.cols[k.col]); return j; }
            return k.col;
        }
        const auto& in = m.insts[(size_t) k.inst - 1];
        if (in.dct != 0)                                         // the same note (sample, instrument) again: the older one goes
            for (int j = 0; j < nc; ++j)
            {
                auto& q = k.cols[j];
                if (q.inst != k.inst || ! rings (q)) continue;
                if (in.dct == 3 || (in.dct == 2 && q.samp == samp) || (in.dct == 1 && q.key == key && q.samp == samp)) end (q, o[j], in.dca == 0 ? 0 : 1, true);
            }
        auto& cur = k.cols[k.col];
        const int nna = k.nna >= 0 ? k.nna : cur.inst >= 1 && cur.inst <= (int) m.insts.size() ? m.insts[(size_t) cur.inst - 1].nna : 0;
        if (nna == 0 || ! rings (cur)) { o[k.col] = {}; return k.col; }
        int to = -1;
        for (int j = 0; j < nc && to < 0; ++j) if (j != k.col && ! rings (k.cols[j])) to = j;
        for (int j = 0; j < nc && to < 0; ++j) if (j != k.col) to = j;
        for (int j = 0; j < nc; ++j) if (j != k.col && rings (k.cols[to]) && k.cols[j].began < k.cols[to].began) to = j;       // (all taken: the oldest)
        if (nna != 1) end (cur, o[k.col], 1, true);
        o[to] = {};
        used[(size_t) c] = juce::jmax (used[(size_t) c], to + 1);
        return to;
    }

    //==============================================================================
    int jump = -1, brk = -1, loopTo = -1, patDelay = 0;
    void playRow (int pat, int row)
    {
        const bool fresh = done[(size_t) pat][(size_t) row] == 0;
        done[(size_t) pat][(size_t) row] = 1;
        globals.clear(); patDelay = 0;
        for (int c = 0; c < m.channels; ++c) speedOf (m.at (pat, row, c), &ch[(size_t) c], speed, tempo);
        if (steps == 0 && usesGv && m.gvol < 0.999 && fresh) globals.push_back ({ 'G', juce::roundToInt (m.gvol * 64.0), 0, false });
        for (int c = 0; c < m.channels; ++c) cell (c, m.at (pat, row, c), pat, row, fresh);
        if (fresh)
            for (const auto& g : globals) place (g, pat, row);
        ++steps;
        now += speed * 2.5 / tempo * (1 + patDelay);
    }
    void place (const Global& g, int pat, int row)               // a command for the whole song may stand in any cell of its row
    {
        auto* o = cells (pat, row, g.c);
        auto put = [&] (Out& w) { w.fx = g.f; w.val = g.v; };
        if (o[0].fx == 0) { put (o[0]); return; }
        if (! g.pinned)
        {
            for (int j = 1; j < colsOf[(size_t) g.c]; ++j) if (o[j].fx == 0) { put (o[j]); return; }
            auto* all = out[(size_t) pat].data() + (size_t) (row * total());
            for (int t = 0; t < juce::jmin (kMaxTracks, total()); ++t) if (all[t].fx == 0) { put (all[t]); return; }
        }
        if (const auto* name = nameOf (o[0].fx, o[0].val)) m.miss (juce::String ("Two effects on one note, where only one fits: left out ") + name, at (pat, row, g.c));
        put (o[0]);
    }

    void reset()
    {
        ch.assign ((size_t) m.channels, {});
        for (int c = 0; c < m.channels; ++c)
        {
            if (ownPan[(size_t) c]) ch[(size_t) c].pan = juce::jlimit (0.0, 255.0, 128.0 + m.chanPan[c] * 128.0);
            if (ownVol[(size_t) c]) ch[(size_t) c].cvol = m.chanVol[c];
        }
        speed = m.speed; tempo = m.tempo; gv = m.gvol; now = 0.0;
        for (int c = 0; c < 64; ++c) loopRow[c] = loopCnt[c] = 0;
    }
    // Plays the order list from a place until it comes back to a row it has been at; true when it ran off the end of the list
    bool play (int o)
    {
        int r = 0, freeUntil = -1;
        while (steps < 200000)
        {
            const int pat = ord[(size_t) o], rows = m.pats[(size_t) pat].rows;
            if (r >= rows) r = 0;
            if (seen[(size_t) o][(size_t) r] && r > freeUntil) return false;
            seen[(size_t) o][(size_t) r] = 1;
            jump = brk = loopTo = -1;
            playRow (pat, r);
            if (jump >= 0 || brk >= 0)
            {
                o = jump >= 0 ? jump : o + 1; r = brk >= 0 ? brk : 0; freeUntil = -1;
                for (int c = 0; c < 64; ++c) loopRow[c] = loopCnt[c] = 0;
                if (o >= (int) ord.size()) return true;
                continue;
            }
            if (loopTo >= 0) { freeUntil = juce::jmax (freeUntil, r); r = loopTo; continue; }
            if (++r >= rows)
            {
                r = 0; freeUntil = -1; ++o;
                for (int c = 0; c < 64; ++c) loopRow[c] = loopCnt[c] = 0;
                if (o >= (int) ord.size()) return true;
            }
        }
        m.miss ("The order list goes round without an end: it was followed for 200 000 rows");
        return false;
    }
    void convert()
    {
        used.assign ((size_t) m.channels, 1);
        baseOf.assign ((size_t) m.channels, 0);
        for (int c = 1; c < m.channels; ++c) baseOf[(size_t) c] = baseOf[(size_t) c - 1] + colsOf[(size_t) c - 1];
        out.clear(); done.clear(); seen.clear(); filt.clear(); steps = 0;
        for (const auto& p : m.pats) { out.emplace_back ((size_t) (p.rows * total())); done.emplace_back ((size_t) p.rows, (char) 0); }
        for (int o : ord) seen.emplace_back ((size_t) m.pats[(size_t) o].rows, (char) 0);
        filtSeen.assign (m.pats.size() * (size_t) m.channels, 0);
        reset();
        const bool toTheEnd = play (0);
        restartAt = toTheEnd && m.restart > 0 && m.restart < (int) newPos.size() && newPos[(size_t) m.restart] < (int) ord.size() ? newPos[(size_t) m.restart] : 0;
        for (int o = 0; o < (int) ord.size(); ++o)               // parts the song itself never reaches
            if (std::none_of (seen[(size_t) o].begin(), seen[(size_t) o].end(), [] (char x) { return x != 0; })) { reset(); steps = juce::jmax (1, steps); play (o); }
        for (int p = 0; p < (int) m.pats.size(); ++p)            // rows and patterns that are not in the order list
        {
            if (std::none_of (done[(size_t) p].begin(), done[(size_t) p].end(), [] (char x) { return x == 0; })) continue;
            reset(); steps = juce::jmax (1, steps);
            for (int r = 0; r < m.pats[(size_t) p].rows; ++r) { jump = brk = loopTo = -1; playRow (p, r); }
        }
    }

    // The song starts over at another place than its first position: a jump on its last row (in a copy of the pattern when that also plays elsewhere)
    void putRestart()
    {
        const int last = ord.back();
        const int tc = juce::jmin (kMaxTracks, total()), rows = m.pats[(size_t) last].rows;
        auto room = [&] (const std::vector<Out>& cellsOf) { for (int t = 0; t < tc; ++t) if (cellsOf[(size_t) ((rows - 1) * total() + t)].fx == 0) return t; return -1; };
        const int t = room (out[(size_t) last]);
        if (t < 0 || restartAt > 255) { m.miss ("The place where the song starts over", "position " + juce::String (restartAt)); return; }
        int pat = last;
        if (std::count (ord.begin(), ord.end(), last) > 1)
        {
            pat = (int) m.pats.size();
            m.pats.push_back (Pat (m.pats[(size_t) last])); out.push_back (std::vector<Out> (out[(size_t) last]));
            const auto n = filt.size();
            for (size_t i = 0; i < n; ++i) if (filt[i].pat == last) { auto f = filt[i]; f.pat = pat; filt.push_back (f); }
            ord.back() = pat;
        }
        auto& w = out[(size_t) pat][(size_t) ((rows - 1) * total() + t)];
        w.fx = 'B'; w.val = restartAt;
    }

    //==============================================================================
    void fillInstrument (Instrument& in, const Slot& s, float level) const
    {
        const auto& mi = m.insts[(size_t) s.inst]; const auto& ms = m.samples[(size_t) s.samp];
        const auto& f = fits[(size_t) s.inst];
        const auto iname = mi.name.trim(), sname = ms.name.trim();
        const bool first = slotOf.at ({ s.inst, s.samp }) == firstSlot (s.inst);
        in.name = iname.isEmpty() && sname.isEmpty() ? (m.instMode ? "Instrument " : "Sample ") + juce::String (s.inst + 1)
                  : ! first && sname.isNotEmpty() && sname != iname ? (iname.isEmpty() ? sname : iname + " (" + sname + ")") : iname.isNotEmpty() ? iname : sname;
        juce::AudioBuffer<float> copy; copy.makeCopyOf (ms.buf);
        int root = 60 - ms.rel; double rate = ms.rate;
        while (root < 0) { root += 12; rate *= 2.0; }
        while (root > 119) { root -= 12; rate *= 0.5; }
        makeSampler (in, std::move (copy), rate, root, level * ms.gain * mi.gain * f.peak);
        in.smpFine = juce::jlimit (-100.0f, 100.0f, ms.cents);
        in.loopStart = ms.loopStart; in.loopEnd = ms.loopEnd; in.loopMode = ms.loopMode; in.loopInRel = ms.loopOut && ms.loopEnd > ms.loopStart;
        in.attack = f.a; in.decay = f.d; in.sustain = f.s; in.release = f.r; in.envCurveA = f.ca; in.envCurveD = f.cd; in.envCurveR = f.cr;
        if (const int p = panOf (s.inst + 1, s.samp); p >= 0) { in.smpPanOn = 1; in.smpPan = juce::jlimit (-1.0f, 1.0f, (float) (p - 128) / 128.0f); if (std::abs (in.smpPan) < 0.01f) in.smpPan = 0.0f; }
        if (ms.vibCents > 0.0f && ms.vibHz > 0.0f) { in.smpVibDepth = juce::jmin (200.0f, ms.vibCents); in.smpVibRate = juce::jlimit (0.05f, 50.0f, ms.vibHz); in.smpVibRise = (float) juce::jmin (20.0, ms.vibRise); }
    }
    int firstSlot (int inst) const { for (int i = 0; i < (int) slots.size(); ++i) if (slots[(size_t) i].inst == inst) return i; return -1; }

    void write (Song& song, const juce::String& fileName)
    {
        // samples of a kit that no note plays are kept too, as long as there is room
        for (int i = 0; i < (int) m.insts.size(); ++i)
            for (int k = 0; k < 120; ++k)
                if (const int s = m.insts[(size_t) i].samp[k]; s >= 0 && s < (int) m.samples.size() && m.samples[(size_t) s].hasData() && (int) slots.size() < kMaxInstruments - 16) slotFor (i, s);
        const float level = 0.5f * juce::jlimit (0.4f, 1.0f, std::sqrt (8.0f / (float) juce::jmax (8, m.channels)));
        std::vector<Instrument> instruments;
        for (const auto& s : slots) { Instrument in; fillInstrument (in, s, level); instruments.push_back (std::move (in)); }
        for (int i = 0; i < (int) m.insts.size(); ++i)
        {
            if (firstSlot (i) < 0) continue;
            const auto& in = m.insts[(size_t) i];
            const auto where = "instrument " + juce::String (i + 1);
            if (in.pan.on && in.pan.pts.size() > 1) m.miss ("Panning envelopes", where);
            if (in.pitch.on) m.miss (in.filterEnv ? "Filter envelopes" : "Pitch envelopes", where);
            if (fits[(size_t) i].rough) m.miss ("Volume envelopes that go round in a loop (the note stays at their average)", where);
            if (fits[(size_t) i].bent) m.miss ("Volume envelopes with more turns than attack, decay, sustain and release can follow (the nearest shape is used)", where);
            if (in.swing) m.miss ("Random volume, random pan and pan by key", where);
            if (m.samples[(size_t) slots[(size_t) firstSlot (i)].samp].vibOdd && m.samples[(size_t) slots[(size_t) firstSlot (i)].samp].vibCents > 0.0f) m.miss ("The waveform of an instrument's own vibrato (it is a sine here)", where);
        }
        if (m.surround) m.miss ("Surround channels (they play in the middle)");

        const int all = total(), tc = juce::jmin (kMaxTracks, all);
        if (all > kMaxTracks) m.miss ("Channels past the " + juce::String (kMaxTracks) + " tracks a song can have");
        std::vector<Pattern> patterns;
        for (size_t i = 0; i < m.pats.size(); ++i)
        {
            Pattern p (m.pats[i].rows);
            for (int r = 0; r < p.numRows; ++r)
                for (int t = 0; t < tc; ++t)
                {
                    const auto& w = out[i][(size_t) (r * all + t)];
                    auto& c = p.at (r, t);
                    c.note = w.note; c.inst = w.inst; c.vol = w.vol; c.fx = w.fx; c.fxVal = w.val;
                }
            patterns.push_back (std::move (p));
        }
        std::vector<char> filtered ((size_t) m.channels, 0);
        for (const auto& f : filt) if (f.cut < 127 || f.res > 0) filtered[(size_t) f.c] = 1;
        for (int c = 0; c < m.channels; ++c) if (filtered[(size_t) c] && baseOf[(size_t) c] < tc) filterLanes (patterns, c);

        // the tempo: as many rows per beat as makes the BPM the number the module shows
        const int lpb = 24 % m.speed == 0 ? 24 / m.speed : juce::jmax (1, juce::roundToInt (24.0 / m.speed));
        const float bpm = (float) (24.0 * m.tempo / (m.speed * lpb));
        std::vector<juce::String> names ((size_t) tc);
        std::vector<float> vols ((size_t) tc, 0.8f);
        for (int c = 0; c < m.channels && baseOf[(size_t) c] < tc; ++c)
        {
            if (all != m.channels) names[(size_t) baseOf[(size_t) c]] = "Channel " + juce::String (c + 1);
            if (! ownVol[(size_t) c]) vols[(size_t) baseOf[(size_t) c]] = 0.8f * m.chanVol[c];
        }
        const auto title = m.title.trim().isNotEmpty() ? m.title.trim() : fileName;
        song.initEmpty();   // (nothing of the song that was open stays behind)
        commit (song, title, bpm, lpb, m.speed, tc, std::move (patterns), std::vector<int> (ord), std::move (instruments), names, vols);
        song.trackerFx = m.fmt == FmtIt ? 2 : 1;
        song.masterVol = 0.8f * (float) (usesGv ? 1.0 : m.gvol);
        for (int c = 0; c < m.channels && baseOf[(size_t) c] < tc; ++c)
        {
            const int t = baseOf[(size_t) c];
            for (int j = 1; j < colsOf[(size_t) c] && t + j < tc; ++j) song.tracks[t + j].joined = true;
            if (! ownPan[(size_t) c]) song.tracks[t].pan = m.chanPan[c];
            song.tracks[t].mute = m.chanMute[c];
            if (filtered[(size_t) c]) { resetSlot (song.tracks[t].fx[0], 1); song.tracks[t].fx[0].p[0] = 0.0f; song.tracks[t].fx[0].p[1] = 20000.0f; song.tracks[t].fx[0].p[2] = 0.7f; }
        }
        juce::StringArray notes;
        notes.add (m.kind);
        if (m.title.trim().isNotEmpty() && m.title.trim() != fileName) notes.add ("File: " + fileName);
        if (m.message.trim().isNotEmpty()) { notes.add ({}); notes.add (m.message.trimEnd()); }
        song.notes = notes.joinIntoString ("\n");
    }

    // The filter of Impulse Tracker (Zxx, and the one an instrument sets): the cutoff and the resonance of a Filter effect on the track, a step for every change
    void filterLanes (std::vector<Pattern>& patterns, int c) const
    {
        const auto& def = effectDef (1);
        const auto hz = [] (int cut, int res) { return cut >= 127 && res == 0 ? 20000.0f : (float) (110.0 * std::exp2 (0.25 + cut / 24.0)); };
        const auto qOf = [] (int res) { return (float) juce::jlimit (0.7, 12.0, 0.7071 * std::pow (10.0, res * 24.0 / 128.0 / 20.0)); };
        for (int p = 0; p < (int) patterns.size(); ++p)
        {
            std::vector<FilterPoint> pts;
            for (const auto& f : filt) if (f.c == c && f.pat == p) pts.push_back (f);
            std::stable_sort (pts.begin(), pts.end(), [] (const FilterPoint& a, const FilterPoint& b) { return a.row < b.row; });
            if (std::none_of (pts.begin(), pts.end(), [] (const FilterPoint& f) { return f.cut < 127 || f.res > 0; })) continue;
            for (int which = 1; which <= 2; ++which)
            {
                AutoLane lane; lane.track = baseOf[(size_t) c]; lane.param = fxParamId (0, which);
                const auto val = [&] (const FilterPoint& f) { return valueToNorm (def.params[which], which == 1 ? hz (f.cut, f.res) : qOf (f.res)); };
                float last = val (pts.front());
                lane.points.push_back ({ 0.0f, last, 0.0f });
                for (size_t i = 1; i < pts.size(); ++i)
                {
                    const float v = val (pts[i]);
                    if (std::abs (v - last) < 1.0e-4f) continue;
                    lane.points.push_back ({ (float) pts[i].row - 0.02f, last, 0.0f });
                    lane.points.push_back ({ (float) pts[i].row, v, 0.0f });
                    last = v;
                }
                if (which == 2 && lane.points.size() == 1 && last <= valueToNorm (def.params[2], 0.71f)) continue;
                patterns[(size_t) p].lanes.push_back (std::move (lane));
            }
        }
    }
};
} // namespace modimp
} // namespace tk
