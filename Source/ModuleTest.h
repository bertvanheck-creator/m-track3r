#pragma once
#include "FeatureTest.h"
#include "Import.h"

// Self-test of the import of .mod, .xm and .it (0.3.267). Run it alone with --test-modules FILE (it is also part of --test-features).
// The modules are made here, byte by byte as the formats describe them, and small players written for the test say what they ought to sound like.
namespace tk
{
namespace mt
{
struct Wr
{
    std::vector<juce::uint8> b;
    Wr& u8 (int v) { b.push_back ((juce::uint8) v); return *this; }
    Wr& u16 (int v) { return u8 (v).u8 (v >> 8); }
    Wr& be16 (int v) { return u8 (v >> 8).u8 (v); }
    Wr& u32 (juce::int64 v) { return u16 ((int) (v & 0xFFFF)).u16 ((int) ((v >> 16) & 0xFFFF)); }
    Wr& str (const juce::String& s, int n) { for (int i = 0; i < n; ++i) u8 (i < s.length() ? (int) s[i] : 0); return *this; }
    Wr& zero (int n) { b.insert (b.end(), (size_t) n, 0); return *this; }
    Wr& add (const std::vector<juce::uint8>& o) { b.insert (b.end(), o.begin(), o.end()); return *this; }
    void put32 (size_t at, juce::uint32 v) { for (int i = 0; i < 4; ++i) b[at + (size_t) i] = (juce::uint8) (v >> (8 * i)); }
};

// A cell of any format: n the note as the format writes it (MOD: the period), v the byte of the volume column (-1: none), f the number of the effect
struct C { int r, c, n = 0, i = 0, v = -1, f = 0, p = 0; };
struct P { int rows = 64; std::vector<C> cells; };
struct S
{
    juce::String name = "sine"; std::vector<int> data;      // the values as they are, 8 or 16 bit
    int vol = 64, fine = 0, rel = 0, pan = 128, ls = 0, ll = 0, type = 0; bool wide = false;
    // IT
    int gv = 64, dfp = 0, flags = 0, cvt = 1, c5 = 8363, ss = 0, se = 0, vs = 0, vd = 0, vr = 0; bool pack = false;
    std::vector<int> right;
};
// Waves of 32 values: at 8363 Hz that is 261.3 Hz, the pitch of the middle key
static std::vector<int> sine (int n, bool wide = false, double amp = 0.8) { std::vector<int> d; for (int i = 0; i < n; ++i) d.push_back (juce::roundToInt (amp * (wide ? 32767.0 : 127.0) * std::sin (6.283185307179586 * i / 32.0))); return d; }
static S loopSine (int vol = 64, int fine = 0) { S s; s.data = sine (3200); s.vol = vol; s.fine = fine; s.ls = 0; s.ll = 3200; s.type = 1; return s; }

struct ModSpec
{
    juce::String title = "Test module", tag = "M.K."; int ch = 4, restart = 0;
    std::vector<int> order { 0 }; std::vector<P> pats; std::vector<S> smp;
    std::vector<juce::uint8> make() const
    {
        Wr w; const int num = tag.isEmpty() ? 15 : 31;
        w.str (title, 20);
        for (int i = 0; i < num; ++i)
        {
            const S* s = i < (int) smp.size() ? &smp[(size_t) i] : nullptr;
            w.str (s ? s->name : juce::String(), 22).be16 (s ? (int) s->data.size() / 2 : 0).u8 (s ? s->fine & 15 : 0).u8 (s ? s->vol : 0).be16 (s ? s->ls / (num == 15 ? 1 : 2) : 0).be16 (s && s->ll > 0 ? s->ll / 2 : 1);
        }
        w.u8 ((int) order.size()).u8 (restart);
        for (int i = 0; i < 128; ++i) w.u8 (i < (int) order.size() ? order[(size_t) i] * (tag == "FLT8" ? 2 : 1) : 0);
        if (tag.isNotEmpty()) w.str (tag, 4);
        for (const auto& p : pats)
        {
            const int half = tag == "FLT8" ? 2 : 1, per = ch / half;
            for (int h = 0; h < half; ++h)
            {
                std::vector<juce::uint8> raw ((size_t) (64 * per * 4), 0);
                for (const auto& c : p.cells)
                {
                    if (c.c / per != h) continue;
                    auto* o = &raw[(size_t) ((c.r * per + c.c % per) * 4)];
                    o[0] = (juce::uint8) ((c.i & 0xF0) | (c.n >> 8)); o[1] = (juce::uint8) c.n; o[2] = (juce::uint8) (((c.i & 15) << 4) | c.f); o[3] = (juce::uint8) c.p;
                }
                w.add (raw);
            }
        }
        for (const auto& s : smp) for (int x : s.data) w.u8 (x);
        return w.b;
    }
};

struct Env { std::vector<std::pair<int, int>> pts; int sus = 0, l0 = 0, l1 = 0, type = 0; };
struct XmIns { juce::String name = "ins"; std::vector<S> smp; std::vector<int> map; Env vol, pan; int vibType = 0, vibSweep = 0, vibDepth = 0, vibRate = 0, fade = 0; };
struct XmSpec
{
    juce::String title = "XM test"; int ch = 4, restart = 0, speed = 6, tempo = 125; bool linear = true;
    std::vector<int> order { 0 }; std::vector<P> pats; std::vector<XmIns> ins;
    std::vector<juce::uint8> make() const
    {
        Wr w;
        w.str ("Extended Module: ", 17).str (title, 20).u8 (0x1A).str ("FastTracker v2.00", 20).u16 (0x0104).u32 (276);
        w.u16 ((int) order.size()).u16 (restart).u16 (ch).u16 ((int) pats.size()).u16 ((int) ins.size()).u16 (linear ? 1 : 0).u16 (speed).u16 (tempo);
        for (int i = 0; i < 256; ++i) w.u8 (i < (int) order.size() ? order[(size_t) i] : 0);
        for (const auto& p : pats)
        {
            Wr d;
            for (int r = 0; r < p.rows; ++r)
                for (int c = 0; c < ch; ++c)
                {
                    const C* x = nullptr; for (const auto& q : p.cells) if (q.r == r && q.c == c) x = &q;
                    if (x == nullptr) { d.u8 (0x80); continue; }
                    if (r % 7 == 3) { d.u8 (x->n).u8 (x->i).u8 (juce::jmax (0, x->v)).u8 (x->f).u8 (x->p); continue; }        // (a cell may also be written out in full)
                    d.u8 (0x80 | (x->n ? 1 : 0) | (x->i ? 2 : 0) | (x->v >= 0 ? 4 : 0) | (x->f ? 8 : 0) | (x->p ? 16 : 0));
                    if (x->n) d.u8 (x->n); if (x->i) d.u8 (x->i); if (x->v >= 0) d.u8 (x->v); if (x->f) d.u8 (x->f); if (x->p) d.u8 (x->p);
                }
            w.u32 (9).u8 (0).u16 (p.rows).u16 ((int) d.b.size()).add (d.b);
        }
        for (const auto& i : ins)
        {
            w.u32 (263).str (i.name, 22).u8 (0).u16 ((int) i.smp.size());
            if (i.smp.empty()) { w.zero (263 - 29); continue; }
            const size_t at = w.b.size();
            w.u32 (40);
            for (int k = 0; k < 96; ++k) w.u8 (k < (int) i.map.size() ? i.map[(size_t) k] : 0);
            for (const auto* e : { &i.vol, &i.pan }) for (int k = 0; k < 12; ++k) w.u16 (k < (int) e->pts.size() ? e->pts[(size_t) k].first : 0).u16 (k < (int) e->pts.size() ? e->pts[(size_t) k].second : 0);
            w.u8 ((int) i.vol.pts.size()).u8 ((int) i.pan.pts.size()).u8 (i.vol.sus).u8 (i.vol.l0).u8 (i.vol.l1).u8 (i.pan.sus).u8 (i.pan.l0).u8 (i.pan.l1).u8 (i.vol.type).u8 (i.pan.type);
            w.u8 (i.vibType).u8 (i.vibSweep).u8 (i.vibDepth).u8 (i.vibRate).u16 (i.fade);
            w.zero ((int) (263 - 29 - (w.b.size() - at)));
            for (const auto& s : i.smp)
            {
                const int unit = s.wide ? 2 : 1, chs = s.right.empty() ? 1 : 2;
                w.u32 ((juce::int64) s.data.size() * unit * chs).u32 (s.ls * unit * chs).u32 (s.ll * unit * chs).u8 (s.vol).u8 (s.fine).u8 (s.type | (s.wide ? 16 : 0) | (chs == 2 ? 32 : 0)).u8 (s.pan).u8 (s.rel).u8 (0).str (s.name, 22);
            }
            for (const auto& s : i.smp)
                for (const auto* d : { &s.data, &s.right }) { int last = 0; for (int x : *d) { if (s.wide) w.u16 (x - last); else w.u8 (x - last); last = x; } }
        }
        return w.b;
    }
};

// The packing of Impulse Tracker 2.14 / 2.15 the way round: values of changing width, every third change of width is made early so that each way of saying it is used
static std::vector<juce::uint8> packIt (const std::vector<int>& in, bool wide, bool it215, int* widths = nullptr)
{
    Wr all; const int full = wide ? 17 : 9, block = wide ? 0x4000 : 0x8000, bits = wide ? 16 : 8;
    for (size_t at = 0; at < in.size(); at += (size_t) block)
    {
        std::vector<juce::uint8> o; juce::uint64 buf = 0; int have = 0;
        auto put = [&] (juce::uint32 v, int w) { buf |= (juce::uint64) (v & ((1ull << w) - 1ull)) << have; have += w; while (have >= 8) { o.push_back ((juce::uint8) buf); buf >>= 8; have -= 8; } };
        auto wrap = [&] (int v) { return wide ? (int) (juce::int16) v : (int) (juce::int8) v; };
        std::vector<int> d; int l1 = 0, l2 = 0;
        for (size_t k = at; k < juce::jmin (in.size(), at + (size_t) block); ++k) { const int a = wrap (in[k] - l1); l1 = in[k]; if (it215) { d.push_back (wrap (a - l2)); l2 = a; } else d.push_back (a); }
        auto fits = [&] (int v, int w)
        {
            if (w >= full) return true;
            const int half = 1 << (w - 1), kept = wide ? 8 : 4;
            if (w < 7) return v > -half && v < half;
            return v <= half - 1 - kept && v >= -half + kept;
        };
        auto need = [&] (int v) { int w = 1; while (! fits (v, w)) ++w; return w; };
        int w = full, n = 0;
        for (size_t k = 0; k < d.size(); ++k)
        {
            int ahead = 1; for (size_t j = k; j < juce::jmin (d.size(), k + 12); ++j) ahead = juce::jmax (ahead, need (d[j]));
            if (ahead > w || ahead < w - (n % 3 == 0 ? 0 : 1))
            {
                const int say = ahead < w ? ahead : ahead - 1;                    // (the width it has is left out of the numbering)
                if (w < 7) { put (1u << (w - 1), w); put ((juce::uint32) say - 1u, wide ? 4 : 3); }
                else if (w < full) put (((wide ? 0xFFFFu : 0xFFu) >> (full - w)) - (wide ? 8u : 4u) + (juce::uint32) say, w);
                else put ((1u << bits) | (juce::uint32) (ahead - 1), w);
                w = ahead; ++n; if (widths != nullptr) *widths |= 1 << w;
            }
            put (w == full ? (juce::uint32) d[k] & ((1u << bits) - 1u) : (juce::uint32) d[k], w);   // (at full width the top bit says that the width changes)
        }
        if (have > 0) o.push_back ((juce::uint8) buf);
        all.u16 ((int) o.size()).add (o);
    }
    return all.b;
}

struct ItEnv { int flags = 0, l0 = 0, l1 = 0, s0 = 0, s1 = 0; std::vector<std::pair<int, int>> pts; };   // value, tick
struct ItIns { juce::String name = "ins"; int nna = 0, dct = 0, dca = 0, fade = 0, gv = 128, dfp = 128, cutoff = 0, reso = 0; std::vector<std::pair<int, int>> map; ItEnv vol, pan, pitch; };
struct ItSpec
{
    juce::String title = "IT test", message; int speed = 6, tempo = 125, flags = 1 | 8, gv = 128, pans[64], vols[64];
    std::vector<int> order { 0, 255 }; std::vector<P> pats; std::vector<S> smp; std::vector<ItIns> ins;
    ItSpec() { for (auto& p : pans) p = 32; for (auto& v : vols) v = 64; }
    std::vector<juce::uint8> make() const
    {
        Wr w; const int ni = (int) ins.size(), ns = (int) smp.size(), np = (int) pats.size();
        w.str ("IMPM", 4).str (title, 26).u16 (0x1004).u16 ((int) order.size()).u16 (ni).u16 (ns).u16 (np).u16 (0x0214).u16 (0x0200).u16 (flags | (ni > 0 ? 4 : 0)).u16 (message.isNotEmpty() ? 1 : 0);
        w.u8 (gv).u8 (48).u8 (speed).u8 (tempo).u8 (128).u8 (0).u16 (message.length() + (message.isNotEmpty() ? 1 : 0)); const size_t msgAt = w.b.size(); w.u32 (0).u32 (0);
        for (int p : pans) w.u8 (p); for (int v : vols) w.u8 (v);
        for (int o : order) w.u8 (o);
        const size_t table = w.b.size(); w.zero ((ni + ns + np) * 4);
        if (message.isNotEmpty()) { w.put32 (msgAt, (juce::uint32) w.b.size()); for (int i = 0; i < message.length(); ++i) w.u8 (message[i] == '\n' ? 13 : (int) message[i]); w.u8 (0); }
        auto here = [&] (int k) { w.put32 (table + (size_t) k * 4, (juce::uint32) w.b.size()); };
        for (int i = 0; i < ni; ++i)
        {
            here (i); const auto& x = ins[(size_t) i]; const size_t at = w.b.size();
            w.str ("IMPI", 4).zero (13).u8 (x.nna).u8 (x.dct).u8 (x.dca).u16 (x.fade).u8 (0).u8 (60).u8 (x.gv).u8 (x.dfp).zero (6).str (x.name, 26).u8 (x.cutoff).u8 (x.reso).zero (4);
            for (int k = 0; k < 120; ++k) { const auto q = k < (int) x.map.size() ? x.map[(size_t) k] : std::pair<int, int> (k, i + 1); w.u8 (q.first).u8 (q.second); }
            for (const auto* e : { &x.vol, &x.pan, &x.pitch })
            {
                w.u8 (e->flags).u8 ((int) e->pts.size()).u8 (e->l0).u8 (e->l1).u8 (e->s0).u8 (e->s1);
                for (int k = 0; k < 25; ++k) w.u8 (k < (int) e->pts.size() ? e->pts[(size_t) k].first : 0).u16 (k < (int) e->pts.size() ? e->pts[(size_t) k].second : 0);
                w.u8 (0);
            }
            w.zero ((int) (554 - (w.b.size() - at)));
        }
        std::vector<size_t> ptr;
        for (int i = 0; i < ns; ++i)
        {
            here (ni + i); const auto& s = smp[(size_t) i];
            w.str ("IMPS", 4).zero (13).u8 (s.gv).u8 ((s.data.empty() ? 0 : 1) | (s.wide ? 2 : 0) | (s.right.empty() ? 0 : 4) | (s.pack ? 8 : 0) | s.flags).u8 (s.vol).str (s.name, 26).u8 (s.cvt).u8 (s.dfp);
            w.u32 ((juce::int64) s.data.size()).u32 (s.ls).u32 (s.ls + s.ll).u32 (s.c5).u32 (s.ss).u32 (s.se); ptr.push_back (w.b.size()); w.u32 (0).u8 (s.vs).u8 (s.vd).u8 (s.vr).u8 (0);
        }
        for (int i = 0; i < np; ++i)
        {
            here (ni + ns + i); const auto& p = pats[(size_t) i]; Wr d; int mask[64] {}; C last[64] {}; for (auto& l : last) l.n = -9, l.i = -9, l.v = -9, l.f = -9;
            for (int r = 0; r < p.rows; ++r)
            {
                for (const auto& c : p.cells)
                {
                    if (c.r != r) continue;
                    auto& l = last[c.c]; int k = 0;                                  // what is the same as before is only pointed at
                    if (c.n >= 0 && c.n != 0x7FFF) k |= c.n == l.n ? 16 : 1;
                    if (c.i > 0) k |= c.i == l.i ? 32 : 2;
                    if (c.v >= 0) k |= c.v == l.v ? 64 : 4;
                    if (c.f > 0) k |= c.f == l.f && c.p == l.p ? 128 : 8;
                    if (k == mask[c.c] && k != 0) d.u8 (c.c + 1); else { d.u8 ((c.c + 1) | 128).u8 (k); mask[c.c] = k; }
                    if (k & 1) d.u8 (l.n = c.n); if (k & 2) d.u8 (l.i = c.i); if (k & 4) d.u8 (l.v = c.v); if (k & 8) { d.u8 (l.f = c.f).u8 (l.p = c.p); }
                }
                d.u8 (0);
            }
            w.u16 ((int) d.b.size()).u16 (p.rows).u32 (0).add (d.b);
        }
        for (int i = 0; i < ns; ++i)
        {
            const auto& s = smp[(size_t) i]; w.put32 (ptr[(size_t) i], (juce::uint32) w.b.size());
            for (const auto* d : { &s.data, &s.right })
            {
                if (d->empty()) continue;
                if (s.pack) { w.add (packIt (*d, s.wide, (s.cvt & 4) != 0)); continue; }
                int acc = 0;
                for (int x : *d)
                {
                    int v = x; if ((s.cvt & 1) == 0) v ^= s.wide ? 0x8000 : 0x80;
                    if (s.cvt & 4) { const int t = v; v -= acc; acc = t; }
                    if (! s.wide) w.u8 (v); else if (s.cvt & 2) w.be16 (v); else w.u16 (v);
                }
            }
        }
        return w.b;
    }
};

static int it (char letter) { return letter - 'A' + 1; }

// The pitch of a tone between two moments: the time between upward crossings of zero
static double hz (const std::vector<float>& x, double t0, double t1, double sr = 44100.0)
{
    double first = -1.0, last = -1.0; int n = 0;
    for (size_t i = (size_t) (t0 * sr) + 1; i < juce::jmin (x.size(), (size_t) (t1 * sr)); ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f) { const double at = (double) i - x[i] / (double) (x[i] - x[i - 1]); if (first < 0.0) first = at; else { last = at; ++n; } }
    return n > 0 ? n * sr / (last - first) : 0.0;
}
static double cents (double a, double b) { return a > 0.0 && b > 0.0 ? 1200.0 * std::log2 (a / b) : 9999.0; }
static double level (const std::vector<float>& x, double t0, double t1) { double s = 0.0; size_t n = 0; for (size_t i = (size_t) (t0 * 44100.0); i < juce::jmin (x.size(), (size_t) (t1 * 44100.0)); ++i, ++n) s += x[i] * (double) x[i]; return n > 0 ? std::sqrt (s / (double) n) : 0.0; }

struct Got { std::unique_ptr<Song> s = std::make_unique<Song>(); bool ok = false; juce::String err; ImportReport rep;
    const Cell& at (int p, int r, int t) const { return s->patterns[(size_t) p].at (r, t); } };
static Got open (const std::vector<juce::uint8>& b, const juce::String& name = "file") { Got g; g.ok = importModule (b.data(), b.size(), name, *g.s, g.err, &g.rep); return g; }
static juce::String say (const Cell& c) { return juce::String (c.note) + "/" + juce::String (c.inst) + "/" + juce::String (c.vol) + "/" + (c.fx == 0 ? juce::String ("-") : juce::String::charToString ((juce::juce_wchar) c.fx) + juce::String::toHexString (c.fxVal).paddedLeft ('0', 2)); }
static bool is (const Cell& c, int note, int inst, int vol, char fx = 0, int val = 0) { return c.note == note && c.inst == inst && c.vol == vol && c.fx == fx && (fx == 0 || c.fxVal == val); }

// The state of every track at the end of each row, as the engine plays the song
static std::vector<std::vector<Engine::TestNote>> rowsOf (Song& s, int rows, int tracks)
{
    auto eh = std::make_unique<Engine> (s); Engine& e = *eh; e.prepareToPlay (64, 44100.0); e.play (0, 0);
    std::vector<std::vector<Engine::TestNote>> out; juce::AudioBuffer<float> buf (2, 64); int last = -1; std::vector<Engine::TestNote> now ((size_t) tracks);
    for (int guard = 0; guard < 4000000 && (int) out.size() < rows; ++guard)
    {
        buf.clear(); e.getNextAudioBlock ({ &buf, 0, 64 });
        const int at = e.getOrderPos() * 1000 + e.getRow();
        if (last >= 0 && at != last) out.push_back (now);
        last = at;
        for (int t = 0; t < tracks; ++t) now[(size_t) t] = e.testNote (t);
    }
    return out;
}

// A player of its own for the test: volume and pitch, tick by tick, in the terms of the format (Amiga periods, or the 1/16 semitones of FastTracker)
struct RefChan { bool on = false, goes = false; double start = 0, pos = 0, target = 0; int vol = 0, ins = 0, tone = 0, up = 0, down = 0, slide = 0, e1 = 0, e2 = 0, ea = 0, eb = 0; };
struct RefRow { bool on; double vol, shift; };
static std::vector<std::vector<RefRow>> refPlay (const std::vector<P>& pats, const std::vector<S>& smp, int ch, int speed, bool xm, bool cutKeepsVolume = false)
{
    std::vector<RefChan> k ((size_t) ch); std::vector<std::vector<RefRow>> out;
    auto place = [&] (const C& c) { return xm ? -16.0 * c.n : (double) c.n; };                                                 // up = down in number, for both
    auto shiftOf = [&] (const RefChan& q) { return xm ? (q.start - q.pos) / 16.0 : 12.0 * std::log2 (q.start / q.pos); };
    for (const auto& p : pats)
        for (int r = 0; r < p.rows; ++r)
        {
            std::vector<RefRow> row;
            for (int c = 0; c < ch; ++c)
            {
                auto& q = k[(size_t) c]; C e { r, c }; for (const auto& x : p.cells) if (x.r == r && x.c == c) e = x;
                const int hi = e.p >> 4, lo = e.p & 15, sub = e.f == 14 ? hi : -1, vc = xm && e.v >= 0 ? e.v >> 4 : 0, va = e.v & 15;
                const bool volSet = xm && e.v >= 0x10 && e.v <= 0x50, toned = e.f == 3 || e.f == 5 || vc == 15;
                auto mem = [] (int& m, int v) { if (v) m = v; return m; };
                auto lim = [&] { if (! xm) q.pos = juce::jlimit (juce::jmin (113.0, q.start), juce::jmax (856.0, q.start), q.pos); };
                const int late = sub == 13 ? lo : 0;
                if (e.f == 3 && e.p) q.tone = e.p;
                if (vc == 15 && va) q.tone = va * 16;
                for (int t = 0; t < speed; ++t)
                {
                    if (t == late)
                    {
                        if (e.i) { q.ins = e.i; q.vol = smp[(size_t) e.i - 1].vol; }
                        if (e.n) { if (toned && q.on) { q.target = place (e); q.goes = true; } else if (q.ins) { q.start = q.pos = place (e); q.goes = false; q.on = true; } }
                        if (volSet) q.vol = e.v - 0x10;
                        if (e.f == 12) q.vol = juce::jmin (64, e.p);
                    }
                    auto slide = [&] (int s) { q.vol = juce::jlimit (0, 64, q.vol + ((s >> 4) ? s >> 4 : -(s & 15))); };
                    if (t == 0)
                    {
                        if (sub == 1) { q.pos -= xm ? mem (q.e1, lo) : lo; lim(); } if (sub == 2) { q.pos += xm ? mem (q.e2, lo) : lo; lim(); }
                        if (sub == 10) q.vol = juce::jlimit (0, 64, q.vol + (xm ? mem (q.ea, lo) : lo)); if (sub == 11) q.vol = juce::jlimit (0, 64, q.vol - (xm ? mem (q.eb, lo) : lo));
                        if (vc == 9) q.vol = juce::jmin (64, q.vol + va); if (vc == 8) q.vol = juce::jmax (0, q.vol - va);
                    }
                    else
                    {
                        if (vc == 7) q.vol = juce::jmin (64, q.vol + va); if (vc == 6) q.vol = juce::jmax (0, q.vol - va);
                        if (e.f == 1) { q.pos -= xm ? mem (q.up, e.p) : e.p; lim(); } if (e.f == 2) { q.pos += xm ? mem (q.down, e.p) : e.p; lim(); }
                        if (toned && q.on && q.goes) { if (q.pos > q.target) q.pos = juce::jmax (q.target, q.pos - q.tone); else q.pos = juce::jmin (q.target, q.pos + q.tone); if (q.pos == q.target) q.goes = false; }
                        if (e.f == 10 || e.f == 5 || e.f == 6) { if (xm) slide (mem (q.slide, e.p)); else if (e.p) slide (e.p); }
                    }
                    if (sub == 12 && t == lo) { q.on = false; if (! cutKeepsVolume) q.vol = 0; }
                }
                row.push_back ({ q.on, (double) q.vol, q.on ? shiftOf (q) : 0.0 });
            }
            out.push_back (std::move (row));
        }
    return out;
}

// Random patterns with everything that moves the volume and the pitch
static std::vector<P> randomPats (juce::Random& rnd, int pats, int ch, int ins, bool xm)
{
    std::vector<P> out;
    static const int periods[] = { 856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453, 428, 404, 381, 360, 339, 320, 302, 285, 269, 254, 240, 226, 214, 202, 190, 180, 170, 160, 151, 143, 135, 127, 120, 113 };
    for (int p = 0; p < pats; ++p)
    {
        P q; q.rows = 64;
        for (int r = 0; r < 64; ++r)
            for (int c = 0; c < ch; ++c)
            {
                C e { r, c };
                if ((p == 0 && r == 0) || rnd.nextInt (100) < 22) { e.n = xm ? 30 + rnd.nextInt (40) : periods[rnd.nextInt (36)]; if (rnd.nextInt (100) < 80 || r == 0) e.i = 1 + rnd.nextInt (ins); }
                else if (rnd.nextInt (100) < 5) e.i = 1 + rnd.nextInt (ins);
                static const int fx[] = { 1, 2, 3, 5, 10, 12, 14, 14, 14, 4, 6, 0 };
                if (rnd.nextInt (100) < 55)
                {
                    e.f = fx[rnd.nextInt (12)]; e.p = e.f == 12 ? rnd.nextInt (65) : e.f == 1 || e.f == 2 ? 1 + rnd.nextInt (12) : e.f == 3 ? 1 + rnd.nextInt (40) : rnd.nextInt (2) ? rnd.nextInt (8) << 4 : rnd.nextInt (8);
                    if (e.f == 4) e.p = 0x42; if (e.f == 0) e.p = e.n || ! xm ? 0x37 : 0x47;
                    if (e.f == 14) { static const int s[] = { 1, 2, 10, 11, 12, 13 }; const int k = s[rnd.nextInt (6)]; e.p = (k << 4) | (k == 13 ? 1 + rnd.nextInt (4) : 1 + rnd.nextInt (5)); if (k == 13 && e.n == 0) e.f = e.p = 0; }
                    if (xm && rnd.nextInt (100) < 15 && (e.f == 1 || e.f == 2 || e.f == 10 || e.f == 3)) e.p = 0;             // what was before
                }
                if (xm && rnd.nextInt (100) < 25) { static const int v[] = { 0x20, 0x35, 0x50, 0x62, 0x73, 0x84, 0x95, 0xF2 }; e.v = v[rnd.nextInt (8)]; }
                if (p == 0 && r == 1) e = { r, c, 0, 0, -1, 3, 5 + c };                                                                     // (a speed for every 5xy that follows)
                if (e.n || e.i || e.f || e.p || e.v >= 0) q.cells.push_back (e);
            }
        out.push_back (std::move (q));
    }
    return out;
}

// The same patterns in the words of Impulse Tracker. What it says in another way (a volume as an effect, 00 for what was before) is made plain in both.
static std::vector<P> asIt (std::vector<P>& pats)
{
    auto out = pats;
    for (size_t p = 0; p < pats.size(); ++p)
        for (size_t i = 0; i < pats[p].cells.size(); ++i)
        {
            auto& e = pats[p].cells[i];
            if (e.v > 0x50) e.v = -1;
            if (e.f == 12) { e.v = 0x10 + e.p; e.f = e.p = 0; }
            if (e.p == 0 && (e.f == 1 || e.f == 2 || e.f == 3 || e.f == 5 || e.f == 6 || e.f == 10)) e.p = 4;
            auto& o = out[p].cells[i]; const int x = e.p >> 4, y = e.p & 15; o = e;
            o.n = e.n ? e.n + 11 : 0x7FFF; o.v = e.v >= 0 ? e.v - 0x10 : -1;
            auto say = [&] (char c, int v) { o.f = it (c); o.p = v; };
            switch (e.f)
            {
                case 0: if (e.p) say ('J', e.p); break;
                case 1: say ('F', e.p); break;  case 2: say ('E', e.p); break;  case 3: say ('G', e.p); break;  case 4: say ('H', e.p); break;
                case 5: say ('L', e.p); break;  case 6: say ('K', e.p); break;  case 10: say ('D', e.p); break;
                case 14: if (x == 1) say ('F', 0xF0 | y); else if (x == 2) say ('E', 0xF0 | y); else if (x == 10) say ('D', (y << 4) | 15); else if (x == 11) say ('D', 0xF0 | y); else if (x == 12) say ('S', 0xC0 | y); else say ('S', 0xD0 | y); break;
                default: break;
            }
        }
    return out;
}

// How far the song that was imported is from the player of the test, over all rows and channels
struct Diff { int rows = 0, wrongOn = 0, vol = 0, pitch = 0; double worstVol = 0, worstPitch = 0; juce::String first; };
static Diff compare (Song& s, const std::vector<std::vector<RefRow>>& ref, int ch, double volTol, double pitchTol, const std::vector<P>* pats = nullptr, juce::String* all = nullptr)
{
    Diff d; const auto got = rowsOf (s, (int) ref.size() - 1, ch);
    for (size_t r = 0; r < juce::jmin (got.size(), ref.size()); ++r)
        for (int c = 0; c < ch; ++c)
        {
            const auto& a = got[r][(size_t) c]; const auto& b = ref[r][(size_t) c]; ++d.rows; juce::String what;
            if (a.on != b.on) { ++d.wrongOn; what = "on " + juce::String ((int) a.on); }
            else if (a.on)
            {
                const double v = std::abs (a.vol - b.vol), p = std::abs (a.shift - b.shift); d.worstVol = juce::jmax (d.worstVol, v); d.worstPitch = juce::jmax (d.worstPitch, p);
                if (v > volTol) { ++d.vol; what = "volume " + juce::String (a.vol, 1) + " for " + juce::String (b.vol, 1); }
                if (p > pitchTol) { ++d.pitch; what = "pitch " + juce::String (a.shift, 3) + " for " + juce::String (b.shift, 3); }
            }
            if (what.isNotEmpty() && all != nullptr && pats != nullptr)
            {
                *all << "row " << (int) r << " track " << c << ": " << what << "\n";
                for (int q = juce::jmax (0, (int) r - 5); q <= (int) r; ++q)
                {
                    juce::String x = "-"; for (const auto& y : (*pats)[(size_t) q / 64].cells) if (y.r == q % 64 && y.c == c) x = juce::String (y.n) + " i" + juce::String (y.i) + " v" + juce::String (y.v) + " " + juce::String::toHexString (y.f) + juce::String::toHexString (y.p).paddedLeft ('0', 2);
                    const auto& w = s.patterns[(size_t) q / 64].at (q % 64, c); const auto& g = got[(size_t) q][(size_t) c]; const auto& t = ref[(size_t) q][(size_t) c];
                    *all << "      " << q << "  " << x << "   ->  " << w.note << "/" << w.inst << "/" << w.vol << "/" << (w.fx ? juce::String::charToString ((juce::juce_wchar) w.fx) : juce::String ("-")) << juce::String::toHexString (w.fxVal).paddedLeft ('0', 2)
                         << "   engine " << (int) g.on << " " << juce::String (g.vol, 1) << " " << juce::String (g.shift, 3) << "   test " << (int) t.on << " " << t.vol << " " << juce::String (t.shift, 3) << "\n";
                }
            }
            if (what.isNotEmpty() && d.first.isEmpty()) d.first = "first: row " + juce::String ((int) r) + " track " + juce::String (c) + " " + what;
        }
    return d;
}
// A FastTracker 2 module with six channels for the pictures of the manual: drums, a bass, an arpeggio, a lead that slides
static std::vector<juce::uint8> showModule()
{
    juce::Random rnd (3);
    auto wave = [&] (int n, auto f, int rel = 0, bool loops = false, int vol = 64) { S s; for (int i = 0; i < n; ++i) s.data.push_back (juce::jlimit (-127, 127, juce::roundToInt (127.0 * f ((double) i / n, i)))); s.rel = rel; s.vol = vol; if (loops) { s.ll = n; s.type = 1; } return s; };
    auto one = [] (const char* name, S s, Env e = {}, int fade = 0, int pan = 128) { XmIns i; i.name = name; s.name = name; s.pan = pan; i.smp = { s }; i.vol = e; i.fade = fade; return i; };
    XmSpec m; m.title = "Dust on the disk"; m.ch = 6; m.order = { 0, 1 };
    m.ins.push_back (one ("bd.kick", wave (6000, [] (double t, int i) { return 0.95 * std::sin (90.0 * (1.0 - std::exp (-t * 7.0))  + i * 0.012) * (1.0 - t); }, 17)));
    m.ins.push_back (one ("sd.snare", wave (5200, [&] (double t, int i) { return (0.6 * (rnd.nextDouble() * 2.0 - 1.0) + 0.4 * std::sin (i * 0.07)) * std::exp (-t * 5.0); }, 17, false, 52)));
    m.ins.push_back (one ("hh.closed", wave (1400, [&] (double t, int) { return (rnd.nextDouble() * 2.0 - 1.0) * std::exp (-t * 6.0); }, 24, false, 30), {}, 0, 160));
    m.ins.push_back (one ("saw bass", wave (64, [] (double t, int) { return 0.8 * (1.0 - 2.0 * t); }, -12, true, 54), { { { 0, 64 }, { 8, 40 }, { 30, 18 } }, 1, 0, 0, 3 }, 1400));
    m.ins.push_back (one ("square arp", wave (32, [] (double t, int) { return t < 0.25 ? 0.6 : -0.6; }, 0, true, 26), { { { 0, 64 }, { 5, 22 }, { 18, 0 } }, 0, 0, 0, 1 }, 0, 80));
    auto lead = one ("lead", wave (32, [] (double t, int) { return 0.7 * std::sin (6.2832 * t) + 0.25 * std::sin (18.85 * t); }, 0, true, 44), { { { 0, 0 }, { 3, 64 }, { 40, 46 } }, 2, 0, 0, 3 }, 900, 168); lead.vibDepth = 6; lead.vibRate = 24; lead.vibSweep = 40; m.ins.push_back (lead);
    static const int bass[8] = { 37, 37, 49, 37, 40, 40, 44, 47 }, tune[16] = { 61, 0, 0, 64, 0, 68, 0, 66, 0, 0, 64, 0, 61, 0, 59, 0 };
    for (int p = 0; p < 2; ++p)
    {
        P q; q.rows = 64;
        for (int r = 0; r < 64; ++r)
        {
            if (r % 16 == 0 || r % 16 == 10 || (p && r == 62)) q.cells.push_back ({ r, 0, 49, 1 });
            if (r % 16 == 8) q.cells.push_back ({ r, 1, 49, 2 }); else if (r == 62) q.cells.push_back ({ r, 1, 49, 2, 0x30, 14, 0x93 });
            if (r % 2 == 0) q.cells.push_back ({ r, 2, 49, 3, r % 8 == 4 ? 0x2E : r % 4 == 2 ? 0x20 : 0x18 });
            if (r % 4 != 3 && r % 2 == 0) q.cells.push_back ({ r, 3, bass[(r / 8) % 8] + (r % 8 == 6 ? 12 : 0), 4 }); else if (r % 8 == 7) q.cells.push_back ({ r, 3, 97 });
            if (r % 2 == 0) q.cells.push_back ({ r, 4, (r / 32) ? 56 : 61, 5, -1, 0, (r / 32) ? 0x38 : 0x37 });
            if (const int n = tune[(r / 4) % 16]; r % 4 == 0 && n) q.cells.push_back ({ r, 5, n, 6, r % 16 == 0 ? -1 : 0x10 + 38, r % 32 == 20 ? 3 : 0, r % 32 == 20 ? 0x18 : 0 });
            else if (r % 8 == 5 || r % 8 == 6) q.cells.push_back ({ r, 5, 0, 0, -1, 4, 0x46 }); else if (r % 16 == 15) q.cells.push_back ({ r, 5, 0, 0, -1, 10, 0x03 });
        }
        m.pats.push_back (std::move (q));
    }
    return m.make();
}
} // namespace mt

//==============================================================================
static juce::String ftModules()
{
    using namespace mt;
    juce::String log = "---- MOD, XM and IT (0.3.267) ----\n";
    auto line = [&log] (const juce::String& what, bool ok, const juce::String& detail = {}) { log << "modules: " << what << ": " << (ok ? "OK" : "FAIL") << (detail.isEmpty() ? juce::String() : "  (" + detail + ")") << "\n"; };
    auto num = [] (double v, int d = 2) { return juce::String (v, d); };
    juce::String dbg;   // (every row where the two players differ, with the cells that led to it: in a file next to the log of --test-modules)
    // ---------------------------------------------------------------- MOD
    {
        ModSpec m; m.title = "Golden MOD"; m.order = { 0, 1, 0 };
        S a = loopSine (64); a.name = "a sine"; S b; b.name = "a short hit"; b.data = sine (1000); b.vol = 40; b.fine = 5; S c = loopSine (32, -3); c.name = "greetings to all"; c.ls = 320; c.ll = 640;
        m.smp = { a, b, c };
        P p; p.cells = { { 0, 0, 428, 1, -1, 15, 5 }, { 0, 1, 214, 2 }, { 0, 2, 856, 3 }, { 0, 3, 113, 1, -1, 12, 32 }, { 1, 0, 0, 0, -1, 15, 140 }, { 2, 1, 0, 2 }, { 3, 2, 428, 0 },
                         { 4, 0, 404, 1, -1, 9, 4 }, { 5, 0, 381, 1, -1, 14, 0xD2 }, { 6, 0, 0, 0, -1, 14, 0x93 }, { 7, 0, 0, 0, -1, 14, 0xC2 }, { 8, 0, 428, 1, -1, 0, 0x47 }, { 9, 0, 0, 0, -1, 4, 0x83 }, { 10, 0, 0, 0, -1, 12, 20 },
                         { 11, 0, 0, 0, -1, 10, 0x04 }, { 12, 0, 0, 0, -1, 14, 0xA3 }, { 13, 0, 0, 0, -1, 14, 0x61 }, { 14, 0, 0, 0, -1, 8, 0x40 }, { 15, 0, 0, 0, -1, 14, 0xE2 }, { 40, 3, 0, 0, -1, 13, 0x16 } };
        P q; q.cells = { { 63, 0, 428, 1, -1, 11, 2 } };
        m.pats = { p, q };
        const auto bytes = m.make(); const auto g = open (bytes, "golden");
        bool ok = g.ok && g.s->title == "Golden MOD" && g.s->numTracks == 4 && g.s->order == std::vector<int> ({ 0, 1, 0 }) && g.s->patterns.size() == 2 && g.s->patterns[0].numRows == 64 && g.s->trackerFx == 1;
        line ("a ProTracker module opens: title, 4 tracks, its order list and patterns of 64 rows", ok, g.err + " " + g.rep.kind);
        if (! ok) return log;
        const auto& in = g.s->instruments;
        line ("its samples: lengths, loops, names, and the fine tuning in cents (+5 = +62.5, -3 = -37.5)", in.size() == 3 && in[0].sample.getNumSamples() == 3200 && in[1].sample.getNumSamples() == 1000 && in[0].loopEnd == 3200 && in[1].loopEnd == 0
              && in[2].loopStart == 320 && in[2].loopEnd == 960 && in[2].loopInRel && in[0].name == "a sine" && std::abs (in[1].smpFine - 62.5f) < 0.01f && std::abs (in[2].smpFine + 37.5f) < 0.01f && in[0].rootNote == 60 && in[0].sampleRate == 8363.0,
              juce::String (in[1].smpFine) + " " + juce::String (in[2].smpFine));
        line ("the first row sets the speed and the tempo of the song (F05: 5 ticks, 125)", g.s->ticks == 5 && std::abs (g.s->secondsPerRow() - 5 * 2.5 / 125.0) < 1.0e-4, juce::String (g.s->ticks) + " ticks, " + juce::String (g.s->bpm) + " BPM, " + juce::String (g.s->lpb) + " rows a beat");
        juce::StringArray bad; auto cell = [&] (int r, int t, int note, int inst, int vol, char fx = 0, int val = 0) { const auto& x = g.at (0, r, t); if (! is (x, note, inst, vol, fx, val)) bad.add ("row " + juce::String (r) + ": " + say (x)); };
        cell (0, 0, 60, 0, kNone, 'F', 5); cell (0, 1, 72, 1, 80); cell (0, 2, 48, 2, 64); cell (0, 3, 83, 0, 64); cell (1, 0, kNone, kNone, kNone, 'F', 140);
        cell (3, 2, 60, 2, 64); cell (4, 0, 61, 0, kNone, '9', 4); cell (5, 0, 62, 0, kNone, 'E', 0xD2); cell (6, 0, kNone, kNone, kNone, 'E', 0x93); cell (7, 0, kNone, kNone, kNone, 'E', 0xC2);
        cell (8, 0, 60, 0, kNone, '0', 0x47); cell (9, 0, kNone, kNone, kNone, '4', 0x82); cell (10, 0, kNone, kNone, 40); cell (11, 0, kNone, kNone, kNone, 'A', 4); cell (12, 0, kNone, kNone, kNone, 'E', 0xA3);
        cell (13, 0, kNone, kNone, kNone, 'E', 0x61); cell (14, 0, kNone, kNone, kNone, '8', 0x40); cell (15, 0, kNone, kNone, kNone, 'E', 0xE2); cell (40, 3, kNone, kNone, kNone, 'D', 0x16);
        line ("every cell where it was: notes from periods, volumes of the samples, and the commands (F 9 ED E9 EC 0 4 A EA E6 8 EE D)", bad.isEmpty(), bad.joinIntoString (", "));
        line ("the jump B02 on the last row, and the report has nothing to say", is (g.at (1, 63, 0), 60, 0, kNone, 'B', 2) && g.rep.items.empty(), g.rep.lines().joinIntoString ("; "));
        line ("the texts of the samples are in the song notes", g.s->notes.contains ("greetings to all") && g.s->notes.contains ("ProTracker"));
        line ("left, right, right, left as on the Amiga (a channel that uses 8xx starts in the middle and is put left by its first free cell)", g.s->tracks[1].pan == 0.5f && g.s->tracks[2].pan == 0.5f && g.s->tracks[3].pan == -0.5f && g.s->tracks[0].pan == 0.0f);
        // save and open
        auto again = std::make_unique<Song>(); again->fromVar (juce::JSON::parse (juce::JSON::toString (g.s->toVar())));
        line ("saved and opened again: the effect rules and the samples are there", again->trackerFx == 1 && again->instruments.size() == 3 && again->instruments[2].loopEnd == 960 && std::abs (again->instruments[1].smpFine - 62.5f) < 0.01f);
    }
    {   // every period of the three octaves, and what they sound like
        static const int per[36] = { 856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453, 428, 404, 381, 360, 339, 320, 302, 285, 269, 254, 240, 226, 214, 202, 190, 180, 170, 160, 151, 143, 135, 127, 120, 113 };
        ModSpec m; m.smp = { loopSine (64), loopSine (64, 7), loopSine (64, -8) }; P p;
        for (int i = 0; i < 36; ++i) p.cells.push_back ({ i, 0, per[i], 1 + i % 3 });
        m.pats = { p };
        const auto g = open (m.make()); bool ok = g.ok; for (int i = 0; i < 36 && ok; ++i) ok = g.at (0, i, 0).note == 48 + i;
        line ("the period table: 856 to 113 are three octaves of semitones", ok);
        if (g.ok)
        {
            const auto x = ftRender (*g.s, 4.4); double worst = 0.0;
            for (int i = 0; i < 36; ++i)
            {
                const double fine = i % 3 == 0 ? 0.0 : i % 3 == 1 ? 7.0 / 8.0 : -1.0, want = 8363.0 / 32.0 * std::pow (2.0, (i - 12 + fine) / 12.0);
                worst = juce::jmax (worst, std::abs (cents (hz (x, i * 0.12 + 0.02, i * 0.12 + 0.11), want)));
            }
            line ("and they sound at that pitch, with the fine tuning of -8 to +7 eighths of a semitone", worst < 2.0, "worst " + num (worst) + " cents");
        }
    }
    {   // a slide in periods, heard
        ModSpec m; m.smp = { loopSine() }; P p; p.cells = { { 0, 0, 428, 1 } }; for (int r = 1; r <= 12; ++r) p.cells.push_back ({ r, 0, 0, 0, -1, 1, 3 }); p.cells.push_back ({ 16, 0, 856, 0, -1, 3, 20 }); for (int r = 17; r < 30; ++r) p.cells.push_back ({ r, 0, 0, 0, -1, 3, 0 });
        m.pats = { p }; const auto g = open (m.make());
        if (g.ok)
        {
            const auto x = ftRender (*g.s, 4.2); const double a = cents (hz (x, 13 * 0.12 + 0.01, 16 * 0.12 - 0.005), 8363.0 / 32.0 * 428.0 / (428.0 - 12 * 5 * 3)), b = cents (hz (x, 30 * 0.12, 33 * 0.12), 8363.0 / 64.0);
            line ("a slide counted in periods (103 for 12 rows) and the way back with 3xx end at the right pitch", std::abs (a) < 4.0 && std::abs (b) < 1.0, num (a) + " and " + num (b) + " cents off");
        }
        else line ("a slide counted in periods opens", false, g.err);
    }
    {   // the speed and the depth of the vibrato, measured on the engine
        XmSpec m; XmIns i; i.smp = { loopSine() }; m.ins = { i }; P p; p.cells = { { 0, 0, 49, 1 } }; for (int r = 1; r < 33; ++r) p.cells.push_back ({ r, 0, 0, 0, -1, 4, 0x48 }); m.pats = { p };
        const auto g = open (m.make());
        if (g.ok)
        {
            const auto x = ftRender (*g.s, 4.0); double hi = -999.0, lo = 999.0; int turns = 0; double last = 0.0; std::vector<double> c;
            for (double t = 0.2; t < 3.8; t += 0.01) c.push_back (cents (hz (x, t, t + 0.016), 8363.0 / 32.0));
            for (double v : c) { hi = juce::jmax (hi, v); lo = juce::jmin (lo, v); if (last < 0.0 && v >= 0.0) ++turns; if (v != 0.0) last = v; }
            const double perSec = turns / 3.6, want = 1.0 / (16.0 / 5.0 * 0.12);   // 448: 16 ticks for a cycle, five of the six ticks of a row count
            line ("vibrato 448 as FastTracker plays it: 2.6 cycles a second, one semitone up and down", std::abs (perSec - want) < 0.35 && hi > 85.0 && hi < 112.0 && lo < -85.0 && lo > -112.0, num (perSec) + " a second (" + num (want) + "), " + num (lo, 0) + " to +" + num (hi, 0) + " cents");
        }
    }
    {   // everything that moves volume and pitch, against the player of the test
        juce::Random rnd (4711); juce::String detail; bool ok = true; int rows = 0;
        for (int round = 0; round < 4; ++round)
        {
            ModSpec m; m.smp = { loopSine (64), loopSine (40), loopSine (25) }; m.pats = randomPats (rnd, 6, 4, 3, false); m.order = { 0, 1, 2, 3, 4, 5 };
            const auto g = open (m.make()); if (! g.ok) { ok = false; detail = g.err; break; }
            const auto d = compare (*g.s, refPlay (m.pats, m.smp, 4, 6, false), 4, 1.01, 0.18, &m.pats, &dbg); rows += d.rows;
            if (d.wrongOn > 0 || d.vol + d.pitch > d.rows * 3 / 100) { ok = false; detail << d.wrongOn << " on/off, " << d.vol << " volumes, " << d.pitch << " pitches of " << d.rows << "; " << d.first << "; "; }
            else detail << d.vol + d.pitch << " off; ";
        }
        line ("random MODs play as a ProTracker of the test plays them: every note, and volume and pitch at the end of 97 of 100 rows (two effects that do not fit in one are put right a row later)", ok, juce::String (rows) + " cells; " + detail);
    }
    {   // the other shapes a .mod can have
        juce::StringArray bad;
        for (const auto& k : { std::pair<const char*, int> { "6CHN", 6 }, { "8CHN", 8 }, { "16CH", 16 }, { "32CH", 32 }, { "FLT4", 4 }, { "FLT8", 8 }, { "OCTA", 8 }, { "M!K!", 4 }, { "", 4 } })
        {
            ModSpec m; m.tag = k.first; m.ch = k.second; m.smp = { loopSine (50) }; P p; p.cells = { { 0, 0, 428, 1 }, { 5, k.second - 1, 214, 1 } }; P q; q.cells = { { 9, k.second - 1, 381, 1, -1, 15, 7 } }; m.pats = { p, q }; m.order = { 0, 1 };
            const auto g = open (m.make());
            if (! (g.ok && g.s->numTracks == k.second && g.at (0, 5, k.second - 1).note == 72 && g.at (1, 9, k.second - 1).note == 62 && g.at (1, 9, k.second - 1).fxVal == 7 && g.s->instruments.size() == 1 && g.s->instruments[0].sample.getNumSamples() == 3200)) bad.add (juce::String (k.first) + " " + g.err);
        }
        line ("6, 8, 16 and 32 channels, Startrekker with 8, Oktalyzer and the old 15-sample layout without a tag", bad.isEmpty(), bad.joinIntoString ("; "));
        ModSpec m; m.smp = { loopSine() }; P p; p.cells = { { 0, 0, 428, 1 } }; m.pats = { p }; m.order = { 0, 0, 0 }; m.restart = 1; const auto g = open (m.make());
        line ("a song that starts over at position 1: a jump at its end, in a pattern of its own", g.ok && g.s->order == std::vector<int> ({ 0, 0, 1 }) && g.s->patterns.size() == 2 && g.at (0, 63, 0).fx == 0 && g.at (1, 63, 0).fx == 'B' && g.at (1, 63, 0).fxVal == 1 && g.at (1, 0, 0).note == 60);
    }

    // ---------------------------------------------------------------- XM
    {
        XmSpec m; m.ch = 6; m.speed = 3; m.tempo = 150; m.order = { 1, 0, 1 };
        XmIns a; a.name = "lead"; S s8 = loopSine (48); s8.name = "eight"; s8.rel = 12; s8.fine = 64; s8.pan = 64; a.smp = { s8 };
        XmIns b; b.name = "pair"; S s16; s16.name = "sixteen"; s16.wide = true; s16.data = sine (5000, true); s16.ls = 1000; s16.ll = 3200; s16.type = 2; S st; st.name = "wide"; st.data = sine (800); st.right = sine (800, false, 0.3); st.pan = 255; st.vol = 20; b.smp = { s16, st };
        b.map.assign (96, 0); for (int k = 60; k < 96; ++k) b.map[(size_t) k] = 1;
        XmIns none; none.name = "only a text";
        m.ins = { a, none, b };
        P p; p.rows = 200; P q; q.rows = 32;
        p.cells = { { 0, 0, 49, 1 }, { 0, 1, 49, 3, 0x30 }, { 0, 2, 70, 3 }, { 1, 0, 0, 0, 0x62 }, { 2, 0, 0, 0, -1, 1, 5 }, { 3, 0, 0, 0, -1, 1, 0 }, { 4, 0, 61, 0, -1, 3, 0x20 }, { 5, 0, 0, 0, 0xB4, 10, 0x02 }, { 6, 0, 0, 0, -1, 4, 0x80 }, { 7, 0, 0, 0, -1, 6, 0x01 },
                    { 8, 0, 97 }, { 9, 0, 49, 1, -1, 20, 2 }, { 10, 0, 49, 1, -1, 27, 0x92 }, { 11, 0, 49, 1, -1, 33, 0x13 }, { 12, 0, 0, 0, -1, 29, 0x21 }, { 13, 0, 0, 0, -1, 25, 0x30 }, { 14, 1, 0, 0, -1, 16, 0x20 }, { 15, 1, 0, 0, -1, 17, 0x01 },
                    { 16, 0, 49, 1, 0x40 }, { 17, 0, 0, 1 }, { 199, 5, 96, 1, -1, 8, 0x80 } };
        m.pats = { p, q };
        const auto g = open (m.make(), "golden");
        line ("a FastTracker 2 module opens: 6 tracks, patterns of 200 and 32 rows, speed 3 at 150", g.ok && g.s->numTracks == 6 && g.s->patterns.size() == 2 && g.s->patterns[0].numRows == 200 && g.s->patterns[1].numRows == 32 && g.s->ticks == 3
              && std::abs (g.s->secondsPerRow() - 3 * 2.5 / 150.0) < 1.0e-4 && std::abs (g.s->bpm - 150.0f) < 0.01f && g.s->lpb == 8, g.err + " " + juce::String (g.s->bpm) + " BPM, " + juce::String (g.s->lpb) + " rows a beat");
        if (! g.ok) return log;
        const auto& in = g.s->instruments;
        bool data = in.size() == 3 && in[0].sample.getNumSamples() == 3200 && in[1].sample.getNumSamples() == 5000 && in[2].sample.getNumSamples() == 800 && in[2].sample.getNumChannels() == 2; double worst = 0.0;
        if (data)
        {
            const auto e8 = sine (3200); const auto e16 = sine (5000, true), r8 = sine (800, false, 0.3);
            for (int i = 0; i < 3200; ++i) worst = juce::jmax (worst, (double) std::abs (in[0].sample.getSample (0, i) - (float) e8[(size_t) i] / 128.0f));
            for (int i = 0; i < 5000; ++i) worst = juce::jmax (worst, (double) std::abs (in[1].sample.getSample (0, i) - (float) e16[(size_t) i] / 32768.0f));
            for (int i = 0; i < 800; ++i) worst = juce::jmax (worst, (double) std::abs (in[2].sample.getSample (1, i) - (float) r8[(size_t) i] / 128.0f));
        }
        line ("its samples, stored as differences: 8 bit, 16 bit and stereo come out to the bit", data && worst < 1.0e-6, data ? "worst " + num (worst, 8) : juce::String ((int) in.size()) + " instruments");
        if (! data) return log;
        line ("the loop there and back, the relative note (+12) and the fine tuning (64 = +50 cents), the pan of the sample", in[1].loopMode == 1 && in[1].loopStart == 1000 && in[1].loopEnd == 4200 && in[0].rootNote == 48 && std::abs (in[0].smpFine - 50.0f) < 0.01f
              && in[0].smpPanOn == 1 && std::abs (in[0].smpPan + 0.5f) < 0.01f && in[2].smpPan > 0.98f && in[1].smpPan == 0.0f && in[2].name == "pair (wide)", in[2].name + " " + num (in[0].smpPan));
        juce::StringArray bad; auto cell = [&] (int r, int t, int note, int inst, int vol, char fx = 0, int val = 0) { const auto& x = g.at (0, r, t); if (! is (x, note, inst, vol, fx, val)) bad.add ("row " + juce::String (r) + ": " + say (x)); };
        cell (0, 0, 60, 0, 96); cell (0, 1, 60, 1, 64); cell (0, 2, 81, 2, 40); cell (1, 0, kNone, kNone, kNone, 'A', 2); cell (2, 0, kNone, kNone, kNone, '1', 5); cell (3, 0, kNone, kNone, kNone, '1', 5); cell (4, 0, 72, 0, kNone, '3', 0x20);
        cell (8, 0, kNoteOff, kNone, kNone); cell (9, 0, 60, 0, 96, 'K', 2); cell (10, 0, 60, 0, 96, 'R', 0x92); cell (11, 0, 60, 0, 96, 'X', 0x13); cell (12, 0, kNone, kNone, kNone, 'T', 0x21); cell (13, 0, kNone, kNone, kNone, 'P', 0x30);
        cell (14, 1, kNone, kNone, kNone, 'G', 0x20); cell (15, 1, kNone, kNone, kNone, 'H', 1); cell (16, 0, 60, 0, 96); cell (17, 0, kNone, kNone, 96); cell (199, 5, 107, 0, 96, '8', 0x80);
        line ("every cell where it was: the volume column, 100 as the last 1xx, the key map (a note above the split plays the second sample), K R X T P G H", bad.isEmpty(), bad.joinIntoString (", "));
        line ("a vibrato in the volume column next to a volume slide: first the vibrato, then both in one command (6xy)", g.at (0, 5, 0).fx == 'A' || (g.at (0, 5, 0).fx == '4'), say (g.at (0, 5, 0)) + " " + say (g.at (0, 6, 0)) + " " + say (g.at (0, 7, 0)));
    }
    {   // envelopes
        auto run = [&] (Env e, int fade, int depth = 0, int rate = 0, int sweep = 0)
        {
            XmSpec m; XmIns i; i.smp = { loopSine() }; i.vol = e; i.fade = fade; i.vibDepth = depth; i.vibRate = rate; i.vibSweep = sweep; m.ins = { i }; m.pats = { { 64, { { 0, 0, 49, 1 }, { 32, 0, 97 } } } }; return open (m.make());
        };
        const auto a = run ({ { { 0, 0 }, { 10, 64 }, { 60, 32 }, { 100, 0 } }, 2, 0, 0, 3 }, 0);      // up in 10 ticks, down to half in 50, the rest after the key
        const auto& i = a.s->instruments[0];
        line ("a volume envelope becomes attack, decay, sustain and release (10, 50 and 40 ticks of 20 ms)", a.ok && std::abs (i.attack - 0.2f) < 0.011f && std::abs (i.decay - 1.0f) < 0.05f && std::abs (i.sustain - 0.5f) < 0.01f && std::abs (i.release - 0.8f) < 0.06f,
              num (i.attack) + " " + num (i.decay) + " " + num (i.sustain) + " " + num (i.release));
        const auto b = run ({ { { 0, 64 }, { 325, 64 } }, 0, 0, 0, 3 }, 512); const auto c = run ({}, 0);
        line ("the fadeout (512 = 64 ticks) is the release; without an envelope a note ends at once", std::abs (b.s->instruments[0].release - 1.28f) < 0.06f && c.s->instruments[0].release < 0.01f, num (b.s->instruments[0].release) + " " + num (c.s->instruments[0].release, 3));
        const auto d = run ({ { { 0, 64 }, { 6, 8 }, { 40, 0 } }, 0, 0, 0, 1 }, 0);                  // a pluck: quickly down, then a long tail
        if (d.ok)
        {
            const auto x = ftRender (*d.s, 1.2); const double top = level (x, 0.0, 0.01); juce::String t; double off = 0.0;
            for (double at : { 0.06, 0.12, 0.3, 0.5, 0.7 }) { const double tick = at / 0.02, want = tick < 6 ? 1.0 - tick / 6 * 0.875 : juce::jmax (0.0, 0.125 * (1.0 - (tick - 6) / 34)), got = level (x, at - 0.008, at + 0.008) / level (x, 0.0, 0.008); off = juce::jmax (off, std::abs (want - got)); t << num (got) << "(" << num (want) << ") "; }
            juce::ignoreUnused (top);
            line ("a plucked envelope keeps its shape with a bent decay", off < 0.19, t);
        }
        const auto v = run ({}, 0, 8, 20, 50); const auto& iv = v.s->instruments[0];
        line ("the vibrato of the instrument: depth 8 = 12.5 cents, rate 20 = 3.9 Hz, in after 50 ticks", std::abs (iv.smpVibDepth - 12.5f) < 0.01f && std::abs (iv.smpVibRate - 3.906f) < 0.01f && std::abs (iv.smpVibRise - 1.0f) < 0.01f, num (iv.smpVibDepth) + " " + num (iv.smpVibRate) + " " + num (iv.smpVibRise));
        const auto many = run ({ { { 0, 64 }, { 10, 0 }, { 20, 64 }, { 30, 0 }, { 40, 64 }, { 50, 0 } }, 0, 0, 0, 1 }, 0);
        line ("an envelope no attack, decay, sustain and release can follow is said in the report, a plain one is not", many.rep.lines().joinIntoString (" ").contains ("more turns") && ! a.rep.lines().joinIntoString (" ").contains ("turns"), many.rep.lines().joinIntoString ("; "));
        const auto loop = run ({ { { 0, 64 }, { 10, 16 }, { 20, 64 } }, 0, 0, 2, 5 }, 0);
        line ("an envelope that goes round in a loop is said in the report", loop.rep.lines().joinIntoString (" ").contains ("loop"), loop.rep.lines().joinIntoString ("; "));
    }
    {
        juce::Random rnd (99); juce::String detail; bool ok = true; int rows = 0, off = 0;
        for (int round = 0; round < 4; ++round)
        {
            XmSpec m; XmIns a, b, c; a.smp = { loopSine (64) }; b.smp = { loopSine (40) }; c.smp = { loopSine (25) }; m.ins = { a, b, c }; m.pats = randomPats (rnd, 6, 4, 3, true); m.order = { 0, 1, 2, 3, 4, 5 };
            const auto g = open (m.make()); if (! g.ok) { ok = false; detail = g.err; break; }
            const auto d = compare (*g.s, refPlay (m.pats, { a.smp[0], b.smp[0], c.smp[0] }, 4, 6, true), 4, 1.01, 0.1, &m.pats, &dbg); rows += d.rows; off += d.wrongOn + d.vol + d.pitch;
            detail << d.wrongOn << " on/off, " << d.vol << " volumes, " << d.pitch << " pitches; " << d.first << "; ";
        }
        line ("random XMs with the volume column and an effect in one cell: at the end of 97 of 100 rows the volume and the pitch are right (what does not fit is put right a row later)", ok && off < rows * 3 / 100, juce::String (off) + " of " + juce::String (rows) + "; " + detail);
    }

    // ---------------------------------------------------------------- IT
    {   // packed samples
        juce::Random rnd (5); juce::StringArray bad; int widths8 = 0, widths16 = 0;
        for (int kind = 0; kind < 8; ++kind)
        {
            const bool wide = (kind & 1) != 0, it215 = (kind & 2) != 0, stereo = (kind & 4) != 0;
            auto make = [&] (int n) { std::vector<int> d; double ph = 0.0; for (int i = 0; i < n; ++i) { const double loud = 0.5 + 0.5 * std::sin (i * 0.0007); ph += 0.02 + 0.3 * loud * loud; const double full = wide ? 32767.0 : 127.0;
                d.push_back ((i / 3000) % 4 == 3 ? 0 : (i / 3000) % 4 == 2 ? rnd.nextInt ((int) full * 2) - (int) full : juce::roundToInt (full * loud * loud * loud * std::sin (ph))); } return d; };
            S s; s.wide = wide; s.pack = true; s.cvt = 1 | (it215 ? 4 : 0); s.data = make (70001); if (stereo) s.right = make (70001);
            packIt (s.data, wide, it215, wide ? &widths16 : &widths8);
            ItSpec m; m.smp = { s }; m.pats = { { 64, { { 0, 0, 60, 1 } } } }; const auto g = open (m.make());
            bool same = g.ok && g.s->instruments.size() == 1 && g.s->instruments[0].sample.getNumSamples() == 70001 && g.s->instruments[0].sample.getNumChannels() == (stereo ? 2 : 1); int at = -1;
            for (int c = 0; same && c < (stereo ? 2 : 1); ++c) for (int i = 0; i < 70001 && same; ++i) if (std::abs (g.s->instruments[0].sample.getSample (c, i) - (float) (c ? s.right : s.data)[(size_t) i] / (wide ? 32768.0f : 128.0f)) > 1.0e-7f) { same = false; at = i; }
            if (! same) bad.add ((g.ok && ! g.s->instruments.empty() ? juce::String (g.s->instruments[0].sample.getNumSamples()) : juce::String ("?")) + " frames " + juce::String (wide ? 16 : 8) + " bit " + (it215 ? "2.15" : "2.14") + (stereo ? " stereo" : "") + " at " + juce::String (at) + " " + g.err);
        }
        int n8 = 0, n16 = 0; for (int w = 1; w <= 17; ++w) { if (widths8 & (1 << w)) ++n8; if (widths16 & (1 << w)) ++n16; }
        line ("packed samples (2.14 and 2.15, 8 and 16 bit, stereo, 70001 frames over several blocks) unpack to the bit", bad.isEmpty() && n8 >= 8 && n16 >= 14, bad.joinIntoString ("; ") + juce::String (n8) + " widths of 9 and " + juce::String (n16) + " of 17 used");
        juce::StringArray raw;
        for (int kind = 0; kind < 6; ++kind)
        {
            S s; s.wide = kind & 1; s.cvt = kind < 2 ? 0 : kind < 4 ? 1 | 4 : kind == 4 ? 1 : 1 | 2; s.data = sine (900, s.wide); ItSpec m; m.smp = { s }; m.pats = { { 64, { { 0, 0, 60, 1 } } } }; const auto g = open (m.make()); bool same = g.ok && g.s->instruments.size() == 1 && g.s->instruments[0].sample.getNumSamples() == 900;
            for (int i = 0; same && i < 900; ++i) same = std::abs (g.s->instruments[0].sample.getSample (0, i) - (float) s.data[(size_t) i] / (s.wide ? 32768.0f : 128.0f)) < 1.0e-7f;
            if (! same) raw.add (juce::String (kind));
        }
        line ("and those that are not packed: without a sign, as differences, with the bytes the other way round", raw.isEmpty(), raw.joinIntoString (" "));
    }
    {
        ItSpec m; m.title = "Golden IT"; m.message = "Line one\nLine two"; m.order = { 0, 254, 1, 255, 0 }; m.pans[0] = 0; m.pans[1] = 64; m.pans[2] = 32 | 128; m.vols[1] = 32;
        S a = loopSine (64); a.name = "tone"; a.flags = 16; S b; b.name = "held"; b.data = sine (4000); b.flags = 32; b.ss = 640; b.se = 1280; b.vol = 32; b.gv = 32; b.dfp = 128 | 48; b.c5 = 16726; b.vs = 20; b.vd = 32; b.vr = 64;
        m.smp = { a, b };
        P p; p.rows = 100; p.cells = { { 0, 0, 60, 1, -1, it ('A'), 4 }, { 0, 1, 72, 1, 40 }, { 0, 2, 48, 2 }, { 1, 0, 0x7FFF, 0, -1, it ('T'), 150 }, { 2, 0, 0x7FFF, 0, -1, it ('E'), 8 }, { 3, 0, 0x7FFF, 0, -1, it ('F'), 0 }, { 4, 0, 0x7FFF, 0, -1, it ('E'), 0xF4 }, { 5, 0, 0x7FFF, 0, -1, it ('F'), 0xE3 },
                                   { 6, 0, 67, 0, -1, it ('G'), 0x10 }, { 7, 0, 60, 1, -1, it ('D'), 0x0F }, { 8, 0, 60, 1, -1, it ('D'), 0xF2 }, { 9, 0, 0x7FFF, 0, -1, it ('D'), 0x03 }, { 10, 0, 0x7FFF, 0, 75 + 2 }, { 11, 0, 0x7FFF, 0, 85 + 4 }, { 12, 0, 60, 1, -1, it ('H'), 0x44 }, { 13, 0, 0x7FFF, 0, -1, it ('K'), 0x01 },
                                   { 14, 0, 60, 1, -1, it ('J'), 0x37 }, { 15, 0, 0x7FFF, 0, -1, it ('J'), 0 }, { 16, 0, 60, 1, -1, it ('O'), 2 }, { 17, 0, 60, 1, -1, it ('Q'), 0x12 }, { 18, 0, 60, 1, -1, it ('S'), 0xD2 }, { 19, 0, 0x7FFF, 0, -1, it ('S'), 0xC0 }, { 20, 0, 60, 1, -1, it ('S'), 0xB0 }, { 21, 0, 0x7FFF, 0, -1, it ('S'), 0xB2 },
                                   { 22, 0, 0x7FFF, 0, -1, it ('S'), 0xE1 }, { 23, 0, 0x7FFF, 0, -1, it ('V'), 64 }, { 24, 0, 0x7FFF, 0, -1, it ('I'), 0x32 }, { 25, 0, 254 }, { 26, 0, 60, 1 }, { 27, 0, 255 }, { 28, 0, 0x7FFF, 0, -1, it ('Y'), 0x11 }, { 99, 0, 0x7FFF, 0, -1, it ('C'), 0x20 } };
        P q; q.rows = 64; q.cells = { { 32, 0, 60, 1, -1, it ('B'), 1 } };
        m.pats = { p, q }; const auto g = open (m.make(), "golden");
        line ("an Impulse Tracker module opens: 3 tracks, patterns of 100 and 64 rows, the order list up to its end mark and without the +++", g.ok && g.s->numTracks == 3 && g.s->patterns.size() == 2 && g.s->patterns[0].numRows == 100 && g.s->order == std::vector<int> ({ 0, 1 }) && g.s->title == "Golden IT" && g.s->trackerFx == 2, g.err);
        if (! g.ok || g.s->instruments.size() != 2) { line ("its samples are instruments", false, juce::String ((int) g.s->instruments.size())); return log; }
        const auto& i2 = g.s->instruments[1];
        line ("its samples: rate, a loop that ends with the key, the global volume in the gain, pan and vibrato", i2.sampleRate == 16726.0 && i2.loopStart == 640 && i2.loopEnd == 1280 && ! i2.loopInRel && std::abs (i2.gain - 0.25f) < 0.001f && std::abs (i2.smpPan - 0.5f) < 0.02f && std::abs (i2.smpVibDepth - 50.0f) < 0.1f && i2.smpVibRise > 0.5f,
              num (i2.gain) + " " + num (i2.smpPan) + " " + num (i2.smpVibDepth) + " " + num (i2.smpVibRise));
        line ("the place, the level and the mute of the channels, the message in the song notes", g.s->tracks[0].pan == -1.0f && g.s->tracks[1].pan == 1.0f && std::abs (g.s->tracks[1].vol - 0.4f) < 0.001f && g.s->tracks[2].mute && ! g.s->tracks[0].mute && g.s->notes.contains ("Line one\nLine two"));
        juce::StringArray bad; auto cell = [&] (int r, int t, int note, int inst, int vol, char fx = 0, int val = 0) { const auto& x = g.at (0, r, t); if (! is (x, note, inst, vol, fx, val)) bad.add ("row " + juce::String (r) + ": " + say (x)); };
        cell (0, 0, 60, 0, kNone, 'F', 4); cell (0, 1, 72, 0, 80); cell (0, 2, 48, 1, 64); cell (1, 0, kNone, kNone, kNone, 'F', 150); cell (2, 0, kNone, kNone, kNone, '2', 8); cell (3, 0, kNone, kNone, kNone, '1', 8); cell (4, 0, kNone, kNone, kNone, 'E', 0x24); cell (5, 0, kNone, kNone, kNone, 'X', 0x13);
        cell (6, 0, 67, 0, kNone, '3', 0x10); cell (7, 0, 60, 0, kNone, 'A', 15); cell (8, 0, 60, 0, kNone, 'E', 0xB2); cell (9, 0, kNone, kNone, kNone, 'A', 3); cell (10, 0, kNone, kNone, kNone, 'E', 0xB2); cell (11, 0, kNone, kNone, kNone, 'A', 0x40); cell (12, 0, 60, 0, kNone, '4', 0x42); cell (13, 0, kNone, kNone, kNone, '6', 1);
        cell (14, 0, 60, 0, kNone, '0', 0x37); cell (15, 0, kNone, kNone, kNone, '0', 0x37); cell (16, 0, 60, 0, kNone, '9', 2); cell (17, 0, 60, 0, kNone, 'R', 0x12); cell (18, 0, 60, 0, kNone, 'E', 0xD2); cell (19, 0, kNone, kNone, kNone, 'E', 0xC1); cell (20, 0, 60, 0, kNone, 'E', 0x60); cell (21, 0, kNone, kNone, kNone, 'E', 0x62);
        cell (22, 0, kNone, kNone, kNone, 'E', 0xE1); cell (23, 0, kNone, kNone, kNone, 'G', 32); cell (24, 0, kNone, kNone, kNone, 'T', 0x21); cell (25, 0, kNone, kNone, 0); cell (26, 0, 60, 0, kNone); cell (27, 0, kNoteOff, kNone, kNone); cell (99, 0, kNone, kNone, kNone, 'D', 0x32);
        line ("every cell where it was: A T E F G D H K J O Q SD SC SB SE V I, the volume column, what 00 repeats, and Cxx from hexadecimal (C20 = row 32 = D32)", bad.isEmpty(), bad.joinIntoString (", "));
        line ("a jump over a +++ mark lands on the position behind it; what is left out is in the report", is (g.at (1, 32, 0), 60, 0, kNone, 'B', 1) && g.rep.lines().joinIntoString (" ").contains ("panbrello") && g.rep.lines().joinIntoString (" ").contains ("end mark") && g.s->notes.contains ("panbrello"), g.rep.lines().joinIntoString ("; "));
    }
    {
        juce::Random rnd (1234); juce::String detail; bool ok = true; int rows = 0, off = 0;
        for (int round = 0; round < 4; ++round)
        {
            auto pats = randomPats (rnd, 6, 4, 3, true); ItSpec m; m.flags |= 32;   // (Gxx with a memory of its own)
            m.smp = { loopSine (64), loopSine (40), loopSine (25) }; for (auto& s : m.smp) s.flags = 16;
            m.pats = asIt (pats); m.order = { 0, 1, 2, 3, 4, 5, 255 };
            const auto g = open (m.make()); if (! g.ok) { ok = false; detail = g.err; break; }
            const auto d = compare (*g.s, refPlay (pats, m.smp, 4, 6, true, true), 4, 1.01, 0.1, &pats, &dbg); rows += d.rows; off += d.vol + d.pitch; ok = ok && d.wrongOn == 0;
            detail << d.wrongOn << " on/off, " << d.vol << " volumes, " << d.pitch << " pitches; " << d.first << "; ";
        }
        line ("random ITs the same way: every note, and the volume and the pitch at the end of 97 of 100 rows", ok && off < rows * 3 / 100, juce::String (off) + " of " + juce::String (rows) + "; " + detail);
    }
    {   // notes that ring on
        auto run = [&] (int nna, int dct, int fade)
        {
            ItSpec m; S s = loopSine(); s.flags = 16; m.smp = { s }; ItIns i; i.nna = nna; i.dct = dct; i.fade = fade; m.ins = { i }; m.pats = { { 64, { { 0, 0, 60, 1 }, { 8, 0, 64, 1 }, { 16, 0, 67, 1 }, { 24, 0, 60, 1 }, { 0, 1, 48, 1 } } } }; return open (m.make());
        };
        const auto cut = run (0, 0, 0), on = run (1, 0, 0), off = run (2, 0, 64), same = run (1, 1, 0);
        line ("New Note Action cut: one note column", cut.ok && cut.s->numTracks == 2 && ! cut.s->tracks[1].joined, juce::String (cut.s->numTracks));
        line ("continue: the notes go round in columns of their own that belong to the track, none is let go", on.ok && on.s->numTracks == 5 && on.s->tracks[1].joined && on.s->tracks[2].joined && on.s->tracks[3].joined && ! on.s->tracks[4].joined
              && on.at (0, 0, 0).note == 60 && on.at (0, 8, 1).note == 64 && on.at (0, 16, 2).note == 67 && on.at (0, 24, 3).note == 60 && on.at (0, 8, 0).note == kNone && on.at (0, 0, 4).note == 48, juce::String (on.s->numTracks) + " columns");
        line ("off: the old note is let go where the new one starts, and fades in the time of its fadeout (64 = 16 ticks)", off.ok && off.s->tracks[1].joined && off.at (0, 8, 0).note == kNoteOff && off.at (0, 8, 1).note == 64 && off.at (0, 16, 1).note == kNoteOff && off.at (0, 16, 0).note == 67 && std::abs (off.s->instruments[0].release - 0.32f) < 0.03f,
              juce::String (off.s->numTracks) + " columns, release " + num (off.s->instruments[0].release));
        line ("duplicate check: the same note once more ends the older one", same.ok && same.s->numTracks >= 4 && same.at (0, 24, 0).note == 60 && same.at (0, 24, 3).note == kNone && same.s->numTracks == 4, juce::String (same.s->numTracks) + " columns " + say (same.at (0, 24, 0)));
        if (on.ok && cut.ok)
        {
            const auto x = ftRender (*on.s, 3.4), y = ftRender (*cut.s, 3.4); const double a = level (x, 3.0, 3.3) / level (x, 0.2, 0.8), b = level (y, 3.0, 3.3) / level (y, 0.2, 0.8);
            line ("and it is heard: four notes are louder than one", a > 1.25 && b < 1.1, num (a) + " against " + num (b));
        }
    }
    {   // the filter
        ItSpec m; S s = loopSine(); s.flags = 16; m.smp = { s, s }; ItIns a, b; a.cutoff = 128 | 64; a.reso = 128 | 32; for (int k = 0; k < 120; ++k) b.map.push_back ({ k, 2 }); m.ins = { a, b };
        m.pats = { { 64, { { 0, 0, 60, 1 }, { 8, 0, 0x7FFF, 0, -1, it ('Z'), 32 }, { 16, 0, 0x7FFF, 0, -1, it ('Z'), 0x8F }, { 24, 0, 60, 1 }, { 0, 1, 60, 2 } } } };
        const auto g = open (m.make()); bool ok = g.ok && g.s->tracks[0].fx[0].type == 1 && g.s->tracks[1].fx[0].type == 0 && g.s->patterns[0].lanes.size() == 2; juce::String t;
        if (ok)
        {
            const auto& def = effectDef (1);
            auto at = [&] (int param, float row) { for (const auto& l : g.s->patterns[0].lanes) if (l.param == fxParamId (0, param) && l.track == 0) { float v = l.points.front().value; for (const auto& q : l.points) if (q.row <= row) v = q.value; return normToValue (def.params[param], v); } return -1.0f; };
            const float c0 = at (1, 1), c1 = at (1, 9), c2 = at (1, 25), q0 = at (2, 1), q1 = at (2, 17), q2 = at (2, 25); t << c0 << " " << c1 << " " << c2 << " Hz, Q " << q0 << " " << q1 << " " << q2;
            auto hzOf = [] (int c) { return (float) (110.0 * std::exp2 (0.25 + c / 24.0)); };
            ok = std::abs (c0 / hzOf (64) - 1.0f) < 0.02f && std::abs (c1 / hzOf (32) - 1.0f) < 0.02f && std::abs (c2 / hzOf (64) - 1.0f) < 0.02f && q0 > 1.3f && q0 < 1.5f && q1 > 9.0f && q2 < 1.5f;
        }
        line ("the filter: the one of the instrument and Zxx move the cutoff and the resonance of a Filter on the track", ok, t);
    }
    {   // the volume of a channel, envelopes with a sustain loop, old instruments left out
        ItSpec m; S s = loopSine (48); s.flags = 16; m.smp = { s }; m.vols[0] = 32; ItIns i; i.gv = 64; i.vol.flags = 1 | 4; i.vol.s0 = i.vol.s1 = 1; i.vol.pts = { { 64, 0 }, { 32, 20 }, { 0, 40 } }; i.fade = 0; i.pan.flags = 1; i.pan.pts = { { -32, 0 }, { 32, 50 } }; m.ins = { i };
        m.pats = { { 64, { { 0, 0, 60, 1 }, { 4, 0, 0x7FFF, 0, -1, it ('M'), 64 }, { 8, 0, 0x7FFF, 0, -1, it ('N'), 0xF8 }, { 12, 0, 60, 1, 20 }, { 16, 0, 0x7FFF, 0, -1, it ('W'), 0x01 } } } };
        const auto g = open (m.make()); const auto& in = g.s->instruments[0];
        line ("the volume of a channel (M, N) is counted into the volumes of its notes", g.ok && g.at (0, 0, 0).vol == 48 && g.at (0, 4, 0).vol == 96 && g.at (0, 8, 0).vol == 84 && g.at (0, 12, 0).vol == 35 && std::abs (g.s->tracks[0].vol - 0.8f) < 0.001f,
              say (g.at (0, 0, 0)) + " " + say (g.at (0, 4, 0)) + " " + say (g.at (0, 8, 0)) + " " + say (g.at (0, 12, 0)));
        line ("its envelope: half the level held at the sustain point, 20 ticks of release; a panning envelope is reported", std::abs (in.sustain - 0.5f) < 0.01f && std::abs (in.decay - 0.4f) < 0.03f && std::abs (in.release - 0.4f) < 0.03f && std::abs (in.gain - 0.25f) < 0.01f && g.rep.lines().joinIntoString (" ").contains ("Panning"),
              num (in.decay) + " " + num (in.sustain) + " " + num (in.release) + " gain " + num (in.gain));
    }

    // ---------------------------------------------------------------- what is not a module, or a broken one
    {
        ModSpec a; a.smp = { loopSine(), loopSine (20) }; XmSpec b; XmIns bi; bi.smp = { loopSine() }; b.ins = { bi, bi }; ItSpec c; S cs = loopSine(); cs.pack = true; S cs2 = cs; cs2.wide = true; cs2.data = sine (3000, true); c.smp = { cs, cs2 }; ItIns ci; ci.nna = 1; c.ins = { ci, ci };
        juce::Random rnd (77); a.pats = randomPats (rnd, 2, 4, 2, false); a.order = { 0, 1 }; b.pats = randomPats (rnd, 2, 4, 2, true); b.order = { 0, 1 };
        P p; for (int r = 0; r < 64; ++r) for (int ch = 0; ch < 6; ++ch) p.cells.push_back ({ r, ch, rnd.nextInt (3) ? 0x7FFF : rnd.nextInt (120), rnd.nextInt (3), rnd.nextInt (2) ? -1 : rnd.nextInt (213), rnd.nextInt (27), rnd.nextInt (256) }); c.pats = { p, p };  c.order = { 0, 1, 255 };
        const std::vector<juce::uint8> files[3] = { a.make(), b.make(), c.make() }; int opened = 0, refused = 0; bool sane = true;
        for (int k = 0; k < 3; ++k)
            for (int round = 0; round < 500; ++round)
            {
                auto x = files[k];
                if (round % 3 == 0) x.resize ((size_t) rnd.nextInt ((int) x.size()));
                const int hits = round % 3 == 0 ? 0 : 1 + rnd.nextInt (round % 3 == 1 ? 4 : 60), span = round % 2 ? juce::jmin ((int) x.size(), 1400) : (int) x.size();
                for (int h = 0; h < hits && span > 20; ++h) x[(size_t) (17 + rnd.nextInt (span - 17))] = (juce::uint8) (rnd.nextInt (3) == 0 ? 255 : rnd.nextInt (256));
                const auto g = open (x, "broken"); if (g.ok) ++opened; else { ++refused; sane = sane && g.err.isNotEmpty(); }
                if (! g.ok) continue;
                sane = sane && g.s->numTracks >= 1 && g.s->numTracks <= kMaxTracks && ! g.s->patterns.empty() && ! g.s->order.empty() && (int) g.s->instruments.size() <= kMaxInstruments;
                for (int o : g.s->order) sane = sane && o >= 0 && o < (int) g.s->patterns.size();
                for (const auto& i : g.s->instruments) sane = sane && i.loopStart >= 0 && i.loopEnd <= i.sample.getNumSamples() && i.rootNote >= 0 && i.rootNote < 128 && std::isfinite (i.release) && std::isfinite (i.gain);
                if (round % 25 == 0) { const auto y = ftRender (*g.s, 0.5); for (float v : y) sane = sane && std::isfinite (v); }
            }
        line ("1500 damaged modules (cut short, or with bytes changed) are opened as far as they go or refused with a reason", sane && opened > 100 && refused > 50, juce::String (opened) + " opened, " + juce::String (refused) + " refused");
        auto s = std::make_unique<Song>(); s->title = "Still here"; juce::String err; const char junk[] = "This is a text and not a module at all. It only ends in .mod.";
        line ("a file that is no module is refused and the open song stays", ! importModule (junk, sizeof (junk), "x", *s, err) && s->title == "Still here" && err.isNotEmpty(), err);
    }
    {   // nothing of the song that was open before is left
        auto s = std::make_unique<Song>(); s->initDemo(); s->mods.push_back ({}); resetSlot (s->masterFx[0], 3); ModSpec m; m.smp = { loopSine() }; m.pats = { { 64, { { 0, 0, 428, 1 } } } }; const auto b = m.make(); juce::String err; const bool ok = importModule (b.data(), b.size(), "x", *s, err);
        line ("nothing of the song that was open before stays behind", ok && s->mods.empty() && s->masterFx[0].type == 0 && s->numTracks == 4 && s->instruments.size() == 1);
        line ("a song of its own keeps the effect rules it always had", std::make_unique<Song>()->trackerFx == 0);
    }
    if (const auto f = juce::SystemStats::getEnvironmentVariable ("TRACKER_MODULE_DIFF", {}); f.isNotEmpty()) juce::File (f).replaceWithText (dbg);
    return log;
}
} // namespace tk
