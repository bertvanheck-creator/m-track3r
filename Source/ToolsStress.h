#pragma once
// Stress tests of the creative tools (runs inside --test-features, after ToolsTest.h): random settings must never give a broken song, a broken
// pattern or a crash, the note effects must agree with themselves however the time is cut into rows, and the converters are tried on voices and
// drum kits that are less tidy than the synthetic ones of ToolsTest.h.
#include "ToolsTest.h"
#include "PitchEdit.h"

namespace tk
{
// everything the order and the patterns hold, as one number (the undo of an edit must give the same number back)
static juce::int64 ftFullHash (const Song& s)
{
    juce::int64 h = 1469598103934665603LL;
    auto mix = [&h] (juce::int64 v) { h = (h ^ v) * 1099511628211LL; h ^= (h >> 29); };
    mix ((juce::int64) s.order.size()); for (int id : s.order) mix (id);
    mix ((juce::int64) s.patterns.size());
    for (const auto& p : s.patterns)
    {
        mix (p.numRows); mix ((juce::int64) p.cells.size()); mix (p.name.hashCode64()); mix (p.section.hashCode64()); mix (p.sectionColour);
        for (const auto& c : p.cells) { mix ((juce::int64) c.note * 131 + c.inst * 17 + c.vol); mix ((juce::int64) c.fx * 1000 + c.fxVal); mix ((juce::int64) c.prob * 7 + c.cond); }
        for (const auto& m : p.chords) { mix (m.row); mix (m.root * 100 + m.type); mix (m.bass); }
        for (const auto& l : p.lanes) { mix (l.track * 100 + l.param); for (const auto& a : l.points) { mix ((juce::int64) std::lround (a.row * 100.0f)); mix ((juce::int64) std::lround (a.value * 1000.0f)); mix ((juce::int64) std::lround (a.curve * 1000.0f)); } }
    }
    return h;
}

// a pattern is well-formed: its size, its cells, its chord marks and its automation points all lie inside it (ticks > 0: delays stay inside a row)
static juce::String ftPatternProblems (const Pattern& p, int ticks)
{
    if (p.numRows < 1 || p.numRows > 512) return "rows " + juce::String (p.numRows);
    if (p.cells.size() != (size_t) p.numRows * (size_t) kMaxTracks) return "cell count";
    int last = -1;
    for (const auto& m : p.chords) { if (m.row < 0 || m.row >= p.numRows) return "chord row " + juce::String (m.row); if (m.row < last) return "chord order"; last = m.row; }
    for (const auto& l : p.lanes)
    {
        float prev = -1.0f;
        for (const auto& a : l.points)
        {
            if (a.row < 0.0f || a.row > (float) p.numRows) return "automation row " + juce::String (a.row, 2) + " of " + juce::String (p.numRows);
            if (a.row < prev) return "automation order";
            prev = a.row;
        }
    }
    for (const auto& c : p.cells)
    {
        if (c.note > 127) return "note " + juce::String (c.note);
        if (ticks > 0 && fxc::isExt (c, 0xD) && fxc::low (c.fxVal) >= ticks) return "delay " + juce::String (fxc::low (c.fxVal));
    }
    return {};
}

// plays the first rows of a song offline: the peak of the output, or -1 when a sample is not a number
static double ftRenderPeak (Song& s, double rows, double* clipFrac = nullptr)
{
    auto eng = std::make_unique<Engine> (s);
    eng->prepareToPlay (512, 44100.0);
    eng->play (0, 0);
    const double spr = 44100.0 * 60.0 / ((double) s.bpm * s.lpb);
    juce::AudioBuffer<float> blk (2, 512);
    double peak = 0.0, clipped = 0.0, all = 0.0;
    while ((double) eng->getPlayedSamples() < rows * spr)
    {
        blk.clear();
        juce::AudioSourceChannelInfo info (&blk, 0, 512);
        eng->getNextAudioBlock (info);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 512; ++i) { const float v = blk.getSample (c, i); if (! std::isfinite (v)) return -1.0; peak = juce::jmax (peak, (double) std::abs (v)); if (std::abs (v) >= 0.995f) ++clipped; ++all; }
    }
    if (clipFrac != nullptr) *clipFrac = all > 0.0 ? clipped / all : 0.0;
    return peak;
}

//==============================================================================
static juce::String ftStressNoteFx()
{
    juce::String log;
    auto ok = [] (bool b) { return b ? "ok" : "FAIL"; };
    juce::Random rnd (31);
    int cut = 0, spanBad = 0, rangeBad = 0;
    juce::String why;
    auto key = [] (const NfxEvent& e) { return juce::String (std::lround (e.at * 1000.0)) + ":" + juce::String (e.note) + ":" + juce::String (std::lround (e.vol * 1000.0f)); };
    for (int it = 0; it < 500; ++it)
    {
        NoteFx f; f.on = true;
        f.stack = rnd.nextInt ((int) nfxStacks().size()); f.strum = rnd.nextInt (17); f.strumDir = rnd.nextInt (4);
        f.arp = rnd.nextInt (3) == 0 ? 1 + rnd.nextInt (4) : 0; f.arpRate = 1 + rnd.nextInt (16); f.arpOct = 1 + rnd.nextInt (4);
        f.gate = 5 + rnd.nextInt (96); f.repeat = rnd.nextInt (4) == 0 ? 1 + rnd.nextInt (16) : 0; f.ratchet = rnd.nextBool() ? 0 : 2 + rnd.nextInt (7); f.decay = -50 + rnd.nextInt (81);
        const int note = rnd.nextInt (128); const float vol = 0.1f + 0.9f * rnd.nextFloat(); const unsigned seed = (unsigned) rnd.nextInt (1 << 20);
        const int N = 1 + rnd.nextInt (6);
        std::vector<NfxEvent> whole, parts;
        nfxEvents (f, note, vol, 0.0, (double) N, seed, whole);
        for (int r = 0; r < N; ++r) nfxEvents (f, note, vol, (double) r, (double) r + 1.0, seed, parts);
        juce::StringArray a, b;
        for (auto& e : whole) a.add (key (e));
        for (auto& e : parts) b.add (key (e));
        a.sort (false); b.sort (false);
        if (a != b) { ++cut; if (why.length() < 200) why << " [cut " << it << " " << a.size() << " vs " << b.size() << "]"; }
        for (auto& e : whole) if (e.note < 0 || e.note > 127 || e.at < 0.0 || e.at >= (double) N || e.vol <= 0.0f || e.vol > 1.0f || e.len < 0.0) { ++rangeBad; break; }
        // the way the engine runs a held note: row after row until the note's span is over; nothing may be left out
        if (! (f.arp > 0 || f.repeat > 0))
        {
            std::vector<NfxEvent> live, all;
            double age = 0.0;
            for (int k = 0; k < 40; ++k)
            {
                nfxEvents (f, note, vol, age, age + 1.0, seed, live);
                age += 1.0;
                if (age >= nfxSpan (f) + 1.0e-6) break;
            }
            nfxEvents (f, note, vol, 0.0, 40.0, seed, all);
            if (live.size() != all.size()) { ++spanBad; if (why.length() < 400) why << " [span " << it << " " << live.size() << " of " << all.size() << "]"; }
        }
    }
    log << "stress note effects: 500 random settings: " << cut << " where one big window and row-by-row windows disagree " << ok (cut == 0) << ", " << spanBad << " where the held-note span loses events " << ok (spanBad == 0)
        << ", " << rangeBad << " events out of range " << ok (rangeBad == 0) << why << "\n";

    // Bake: random settings over random patterns keep every other track's notes (the chord columns are inserted, the rest moves over) and stay well-formed
    {
        int baked = 0, broken = 0, lost = 0, refusedN = 0; juce::String bw;
        for (int it = 0; it < 60; ++it)
        {
            auto s = std::make_unique<Song>();
            s->initEmpty();
            s->numTracks = 6;
            s->patterns[0] = Pattern (16 + rnd.nextInt (48));
            if (rnd.nextBool()) s->patterns.push_back (Pattern (8 + rnd.nextInt (40)));
            if (s->patterns.size() > 1) s->order.push_back (1);
            const int lead = rnd.nextInt (3);
            for (auto& p : s->patterns)
                for (int r = 0; r < p.numRows; ++r)
                    for (int t = 0; t < 6; ++t)
                        if (rnd.nextInt (5) == 0) { p.at (r, t).note = 36 + rnd.nextInt (48); p.at (r, t).inst = 0; }
            int others = 0;
            for (auto& p : s->patterns) for (int r = 0; r < p.numRows; ++r) for (int t = 0; t < 6; ++t) if (t != lead && p.at (r, t).note >= 0) ++others;
            auto& nf = s->tracks[lead].nfx;
            nf.on = true; nf.stack = rnd.nextInt ((int) nfxStacks().size()); nf.strum = rnd.nextInt (9); nf.strumDir = rnd.nextInt (4);
            nf.arp = rnd.nextInt (3) == 0 ? 1 + rnd.nextInt (4) : 0; nf.arpRate = 1 + rnd.nextInt (8); nf.arpOct = 1 + rnd.nextInt (3); nf.gate = 20 + rnd.nextInt (80);
            nf.repeat = rnd.nextInt (5) == 0 ? 1 + rnd.nextInt (4) : 0; nf.ratchet = rnd.nextBool() ? 0 : 2 + rnd.nextInt (3);
            if (rnd.nextInt (3) == 0) { nf.euclidN = 3 + rnd.nextInt (13); nf.euclidK = 1 + rnd.nextInt (nf.euclidN); nf.euclidRot = rnd.nextInt (nf.euclidN); }
            if (rnd.nextInt (4) == 0) nf.loopRows = 3 + rnd.nextInt (10);
            const auto res = bakeNoteFx (*s, lead, [&s, lead] { return s->insertColumn (lead); });
            if (res.refused) { ++refusedN; continue; }
            ++baked;
            int after = 0; juce::String prob;
            for (auto& p : s->patterns)
            {
                if (prob.isEmpty()) prob = ftPatternProblems (p, s->ticks);
                for (int r = 0; r < p.numRows; ++r) for (int t = 0; t < s->numTracks; ++t) if ((t < lead || t >= lead + s->columnsOf (lead)) && p.at (r, t).note >= 0) ++after;
            }
            if (prob.isNotEmpty()) { ++broken; bw << " [" << prob << "]"; }
            if (after != others) { ++lost; bw << " [other tracks " << others << " -> " << after << "]"; }
        }
        log << "stress bake: " << baked << " random bakes (" << refusedN << " refused): " << broken << " not well-formed " << ok (broken == 0) << ", " << lost << " lost notes of the other tracks " << ok (lost == 0) << bw << "\n";
    }
    return log;
}

//==============================================================================
static juce::String ftStressWriters()
{
    juce::String log;
    auto ok = [] (bool b) { return b ? "ok" : "FAIL"; };
    juce::Random rnd (404);
    static const int lpbs[] = { 1, 2, 3, 4, 8 }, tickss[] = { 1, 3, 6, 12 };
    int bad = 0; juce::String why;
    for (int it = 0; it < 400; ++it)
    {
        A2NGrid g; g.bpm = 60.0 + rnd.nextInt (140); g.lpb = lpbs[rnd.nextInt (5)]; g.ticks = tickss[rnd.nextInt (4)];
        const int gm = rnd.nextInt (4); g.gridRows = gm == 0 ? 0 : gm == 1 ? 1 : gm == 2 ? 2 : g.lpb;
        const int rows = 1 + rnd.nextInt (80), row0 = rnd.nextInt (rows + 8);
        const bool grow = rnd.nextBool(), clear = rnd.nextBool();
        const int n = rnd.nextInt (30);
        const bool melody = rnd.nextBool();
        Pattern p (rows);
        const int col = rnd.nextInt (8);
        for (int r = 0; r < rows; ++r) p.at (r, col + 1).note = 99;   // a neighbour that must stay as it is
        A2NWriteResult w;
        int count = 0;
        if (melody)
        {
            std::vector<A2NNote> notes;
            double t = 0.0;
            for (int i = 0; i < n; ++i) { A2NNote nn; nn.t0 = t + rnd.nextFloat() * 0.4; nn.t1 = nn.t0 + 0.02 + rnd.nextFloat() * 0.8; nn.note = rnd.nextInt (128); nn.vel = rnd.nextFloat(); t = nn.t0 + rnd.nextFloat() * 0.5; notes.push_back (nn); }
            count = (int) notes.size();
            w = a2nWriteMelody (p, col, row0, notes, g, rnd.nextBool() ? kNone : rnd.nextInt (12), grow, clear);
        }
        else
        {
            std::vector<A2NHit> hits;
            for (int i = 0; i < n; ++i) { A2NHit h; h.t = rnd.nextFloat() * 12.0f; h.voice = rnd.nextInt (8) - 1; h.vel = rnd.nextFloat(); hits.push_back (h); }
            std::sort (hits.begin(), hits.end(), [] (const A2NHit& a, const A2NHit& b) { return a.t < b.t; });
            count = (int) hits.size();
            std::array<int, kBeatVoices> lanes { 0, 1, 2, 3, 4, 5 }, inst { 0, 1, 2, 3, 4, 5 };
            const int voices = 4 + rnd.nextInt (3);
            w = a2nWriteDrums (p, lanes, inst, voices, row0, hits, g, grow, clear);
        }
        juce::String prob = ftPatternProblems (p, g.ticks);
        if (prob.isEmpty() && w.written + w.dropped != count) prob = "written " + juce::String (w.written) + " + dropped " + juce::String (w.dropped) + " of " + juce::String (count);
        if (prob.isEmpty() && ! grow && p.numRows != rows) prob = "grew without being asked";
        if (prob.isEmpty() && grow && p.numRows < rows) prob = "got shorter";
        if (prob.isEmpty() && melody) for (int r = 0; r < juce::jmin (rows, p.numRows); ++r) if (p.at (r, col + 1).note != 99) { prob = "touched the next column"; break; }
        if (prob.isNotEmpty()) { ++bad; if (why.length() < 300) why << " [" << (melody ? "melody" : "drums") << " " << prob << "]"; }
    }
    log << "stress converters' writers: 400 random takes into patterns of 1..80 rows (any start row, grid, growing or not): " << bad << " problems " << ok (bad == 0) << why << "\n";
    return log;
}

//==============================================================================
// A voice that is less tidy than a sum of sines: a sawtooth through two formants, breath noise, a slow drift of the pitch, vibrato that grows in,
// a glide of 60 ms between notes that follow each other, and the whole take a little flat or sharp.
struct FtBiquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void bandpass (double f, double q, double sr)
    {
        const double w = 6.283185307179586 * f / sr, al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
        b0 = al / a0; b1 = 0.0; b2 = -al / a0; a1 = -2.0 * std::cos (w) / a0; a2 = (1.0 - al) / a0;
    }
    double run (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
};

static juce::AudioBuffer<float> ftRealVoice (const std::vector<FtVoiceNote>& seq, double sr, int seed, double offsetCents, double formantMix = 1.0, double breath = 0.03)
{
    juce::Random rnd (seed);
    double total = 0.4; for (auto& n : seq) total += n.secs + n.gapAfter;
    total += 0.3;
    juce::AudioBuffer<float> b (1, (int) (total * sr));
    b.clear();
    FtBiquad f1, f2; f1.bandpass (700.0, 4.0, sr); f2.bandpass (1250.0, 6.0, sr);
    double t0 = 0.4, ph = 0.0, vibPh = rnd.nextDouble() * 6.28;
    double prevPitch = -1.0, prevGap = 1.0;
    for (size_t k = 0; k < seq.size(); ++k)
    {
        const auto& n = seq[k];
        const int a = (int) (t0 * sr), e = (int) ((t0 + n.secs) * sr);
        const double base = n.note + offsetCents / 100.0;
        for (int i = a; i < e && i < b.getNumSamples(); ++i)
        {
            const double t = (double) (i - a) / sr;
            double pitch = base;
            if (prevPitch > 0.0 && prevGap < 0.02) { double w = juce::jmin (1.0, t / 0.06); w = w * w * (3.0 - 2.0 * w); pitch = prevPitch + (base - prevPitch) * w; }
            vibPh += 6.283185307 * 5.5 / sr;
            const double cents = std::sin (vibPh) * 35.0 * juce::jmin (1.0, t / 0.3) + 12.0 * std::sin (6.283185307 * 0.7 * ((double) i / sr));
            const double f = 440.0 * std::pow (2.0, (pitch - 69.0 + cents / 100.0) / 12.0);
            ph += f / sr; ph -= std::floor (ph);
            const double saw = 2.0 * ph - 1.0;
            const double voiced = 0.35 * saw + formantMix * (f1.run (saw) * 0.9 + f2.run (saw) * 0.7);
            const double env = juce::jmin (1.0, t / 0.03) * juce::jmin (1.0, ((double) (e - i) / sr) / 0.06) * (1.0 + 0.06 * std::sin (6.283185307 * 6.0 * t));
            b.setSample (0, i, (float) ((voiced + (rnd.nextDouble() * 2.0 - 1.0) * breath) * env * 0.5));
        }
        prevPitch = base; prevGap = n.gapAfter;
        t0 += n.secs + n.gapAfter;
    }
    for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, b.getSample (0, i) + (rnd.nextFloat() - 0.5f) * 0.006f);
    return b;
}

static juce::String ftRealisticVoices()
{
    juce::String log;
    auto ok = [] (bool b) { return b ? "ok" : "FAIL"; };
    const double sr = 44100.0;
    juce::Random rnd (606);
    int expected = 0, matched = 0, extras = 0, takes = 0;
    juce::String detail;
    for (int tk = 0; tk < 8; ++tk)
    {
        std::vector<FtVoiceNote> seq;
        int note = 58 + rnd.nextInt (12);
        for (int i = 0; i < 8; ++i)
        {
            const int step = rnd.nextInt (11) - 5;
            const int next = juce::jlimit (50, 79, note + step);
            if (i > 0 && next == note) seq.back().gapAfter = juce::jmax (seq.back().gapAfter, 0.08);   // (the same note again needs a gap, else it is one long note)
            note = next;
            static const double gaps[4] = { 0.0, 0.05, 0.12, 0.25 };
            seq.push_back ({ (double) note, 0.25 + rnd.nextDouble() * 0.45, gaps[rnd.nextInt (4)] });
        }
        const double off = (rnd.nextDouble() - 0.5) * 80.0;   // up to 40 cents flat or sharp
        const auto take = ftRealVoice (seq, sr, 100 + tk, off, tk % 2 == 0 ? 1.0 : 0.4, tk >= 5 ? 0.12 : 0.03);
        A2NParams p;
        const auto r = a2nMelody (take, sr, p);
        // where each expected note lies in time
        double t = 0.4; std::vector<char> used (r.notes.size(), 0);
        int m = 0;
        for (auto& n : seq)
        {
            const double a = t, e = t + n.secs;
            for (size_t j = 0; j < r.notes.size(); ++j)
            {
                if (used[j] || r.notes[j].note != (int) n.note) continue;
                const double ov = juce::jmin (e, r.notes[j].t1) - juce::jmax (a, r.notes[j].t0);
                if (ov > 0.4 * (e - a)) { used[j] = 1; ++m; break; }
            }
            t += n.secs + n.gapAfter;
        }
        int ex = 0; for (char u : used) if (! u) ++ex;
        expected += (int) seq.size(); matched += m; extras += ex; ++takes;
        if (m < (int) seq.size() || ex > 0)
        {
            detail << " [take " << tk << " off " << juce::String (off, 0) << "c: " << m << "/" << (int) seq.size() << ", " << ex << " extra; want";
            for (auto& n : seq) detail << " " << (int) n.note;
            detail << " got"; for (auto& nn : r.notes) detail << " " << nn.note << "@" << juce::String (nn.t0, 2) << "-" << juce::String (nn.t1, 2);
            detail << " want times"; { double tt = 0.4; for (auto& n : seq) { detail << " " << juce::String (tt, 2) << "-" << juce::String (tt + n.secs, 2); tt += n.secs + n.gapAfter; } }
            detail << "]";
        }
    }
    log << "realistic voices: " << takes << " takes with formants, breath, vibrato, glides and a drifting pitch: " << matched << " of " << expected << " notes found, " << extras << " extra " << ok (matched >= expected * 92 / 100 && extras <= 4) << detail << "\n";

    // a whistle: a pure tone, high
    {
        juce::String wd; int wExp = 0, wHit = 0;
        for (int tk = 0; tk < 3; ++tk)
        {
            std::vector<FtVoiceNote> seq;
            const int base = tk == 0 ? 76 : tk == 1 ? 84 : 91;
            for (int i = 0; i < 5; ++i) seq.push_back ({ (double) (base + (i * 2) % 7), 0.35, 0.08 });
            juce::AudioBuffer<float> b (1, (int) (sr * (0.4 + 5 * 0.43 + 0.3))); b.clear();
            double ph = 0.0, t0 = 0.4;
            for (auto& n : seq)
            {
                const int a = (int) (t0 * sr), e = (int) ((t0 + n.secs) * sr);
                for (int i = a; i < e; ++i)
                {
                    const double t = (double) (i - a) / sr;
                    ph += 440.0 * std::pow (2.0, (n.note - 69.0 + 0.2 * std::sin (6.283 * 5.0 * t)) / 12.0) / sr;
                    b.setSample (0, i, (float) (std::sin (6.283185307 * ph) * 0.3 * juce::jmin (1.0, t / 0.03) * juce::jmin (1.0, ((double) (e - i) / sr) / 0.04)));
                }
                t0 += n.secs + n.gapAfter;
            }
            A2NParams p;
            const auto r = a2nMelody (b, sr, p);
            int h = 0; size_t j = 0;
            for (auto& n : seq) { ++wExp; if (j < r.notes.size() && r.notes[j].note == (int) n.note) { ++h; ++wHit; } ++j; }
            wd << " [whistle from " << base << ": " << h << "/5, got"; for (auto& nn : r.notes) wd << " " << nn.note; wd << "]";
        }
        log << "realistic whistles: pure tones between " << 76 << " and " << 97 << ": " << wHit << " of " << wExp << " notes " << ok (wHit >= wExp * 85 / 100) << wd << "\n";
    }
    return log;
}

//==============================================================================
// The converter listens to the drum kits of the app itself: every kick, snare and hat of every kit (909, 808, acoustic, lofi, hard)
static juce::String ftKitDrums()
{
    juce::String log;
    auto ok = [] (bool b) { return b ? "ok" : "FAIL"; };
    const double sr = 44100.0;
    static const int want[] = { 0, 2, 1, 2, 0, 1, 2, 0, 1, 4, 2, 1 };
    const int n = (int) (sizeof (want) / sizeof (want[0]));
    int total = 0, right = 0, found = 0; juce::String detail;
    for (int k = 0; k < 5; ++k)
    {
        juce::AudioBuffer<float> take (1, (int) (sr * (0.4 + 0.5 * (n + 1))));
        take.clear();
        for (int i = 0; i < n; ++i)
        {
            const auto in = beatKitInstrument (want[i], beatKits()[k]);
            const int a = (int) ((0.4 + 0.5 * i) * sr);
            const double ratio = in.sampleRate > 0.0 ? in.sampleRate / sr : 1.0;
            const int len = (int) ((double) in.sample.getNumSamples() / ratio);
            for (int j = 0; j < len && a + j < take.getNumSamples(); ++j)
            {
                const double pos = (double) j * ratio; const int i0 = juce::jmin (in.sample.getNumSamples() - 1, (int) pos);
                take.setSample (0, a + j, take.getSample (0, a + j) + in.sample.getSample (0, i0) * 0.9f);
            }
        }
        A2NParams p; p.mode = 1;
        const auto r = a2nDrums (take, sr, p);
        juce::String got;
        for (size_t i = 0; i < r.hits.size(); ++i) { got << r.hits[i].voice << "@" << juce::String (r.hits[i].t, 2); if (r.hits[i].voice == 1) got << "(low " << juce::String (r.hits[i].low, 2) << " rise " << juce::String (r.hits[i].rise, 2) << ")"; got << " "; }
        int rk = 0;
        for (int i = 0; i < n; ++i)
        {
            ++total;
            if ((size_t) i < r.hits.size() && std::abs (r.hits[(size_t) i].t - (0.4 + 0.5 * i)) < 0.04)
            {
                ++found;
                const int v = r.hits[(size_t) i].voice;
                if (v == want[i] || (want[i] == 4 && v == 2)) { ++right; ++rk; }
            }
        }
        detail << " [" << beatKits()[k] << ": " << rk << "/" << n << " got " << got.trim() << "]";
    }
    log << "kit drums: kick / snare / hat / open hat of the five kits: " << found << " of " << total << " hits found, " << right << " told apart correctly " << ok (found >= total * 95 / 100 && right >= total * 85 / 100) << " (want 0 2 1 2 0 1 2 0 1 4 2 1)" << detail << "\n";
    return log;
}

//==============================================================================
// A beat from the generator, played with the style's own kit and converted back: the loops people will feed the converter
static juce::String ftLoopRoundTrip (float sensitivity = 0.5f)
{
    juce::String log;
    auto ok = [] (bool b) { return b ? "ok" : "FAIL"; };
    const double sr = 44100.0;
    int groups = 0, found = 0, single = 0, singleRight = 0, layered = 0, layeredFound = 0, extra = 0, hits = 0, styles = 0;
    int totK[8] = {}, fndK[8] = {}, rgtK[8] = {}, missClose = 0, missSoft = 0, missOther = 0, wrongTo[8][8] = {};
    juce::String bad, missList, wrongList, extraList;
    for (int bs = 0; bs < (int) beatStyles().size(); bs += 3)
    {
        auto s = std::make_unique<Song>();
        s->initEmpty(); s->instruments.clear(); s->numTracks = 6;
        s->bpm = (float) beatStyles()[(size_t) bs].bpm; s->lpb = 4; s->ticks = 6;
        for (int v = 0; v < kBeatVoices; ++v) { s->instruments.push_back (beatKitInstrument (v, styleKit (bs))); s->tracks[v].inst = v; }
        Pattern p (32);
        std::array<int, kBeatVoices> lanes { 0, 1, 2, 3, 4, 5 }, inst { 0, 1, 2, 3, 4, 5 };
        BeatParams b; b.bpm = s->bpm; b.style = bs; b.kit = 0; b.voices = kBeatVoices; b.seed = 7u + (unsigned) bs; b.humanize = 0.0f;
        generateBeat (p, lanes, inst, 4, 6, b);
        s->patterns[0] = p; s->order = { 0 };
        const int scale = beatTimeScale (bs, s->bpm);
        if (scale != 1) continue;
        const double spr = 60.0 / ((double) s->bpm * 4.0);
        // what was written: the onsets in time, and which kinds of drum start there
        struct Onset { double t; int mask; int vol; };
        std::vector<Onset> ons;
        static const int kindOf[kBeatVoices] = { 0, 1, 2, 1, 4, 1 };
        for (int r = 0; r < p.numRows; ++r)
            for (int v = 0; v < kBeatVoices; ++v)
            {
                const auto& c = p.at (r, v);
                if (c.note < 0) continue;
                const double t = ((double) r + (fxc::isExt (c, 0xD) ? (double) fxc::low (c.fxVal) / 6.0 : 0.0)) * spr;
                const int vol = c.vol < 0 ? 128 : (int) c.vol;
                bool merged = false;
                for (auto& o : ons) if (std::abs (o.t - t) < 0.03) { o.mask |= 1 << kindOf[v]; o.vol = juce::jmax (o.vol, vol); merged = true; break; }
                if (! merged) ons.push_back ({ t, 1 << kindOf[v], vol });
            }
        if (ons.size() < 4) continue;
        // render the song once, with a tail
        auto eng = std::make_unique<Engine> (*s);
        eng->prepareToPlay (512, sr);
        eng->play (0, 0);
        const int total = (int) (sr * (32.0 * spr + 1.0));
        juce::AudioBuffer<float> take (1, total);
        juce::AudioBuffer<float> blk (2, 512);
        for (int pos = 0; pos < total; pos += 512)
        {
            blk.clear();
            juce::AudioSourceChannelInfo info (&blk, 0, 512);
            eng->getNextAudioBlock (info);
            for (int i = 0; i < 512 && pos + i < total; ++i) take.setSample (0, pos + i, 0.5f * (blk.getSample (0, i) + blk.getSample (1, i)));
        }
        A2NParams pr; pr.mode = 1; pr.sens = sensitivity;
        const auto r = a2nDrums (take, sr, pr);
        ++styles;
        std::vector<char> used (r.hits.size(), 0);
        for (auto& o : ons)
        {
            ++groups;
            const bool lay = (o.mask & (o.mask - 1)) != 0;
            if (lay) ++layered; else ++single;
            int best = -1; double bd = 0.04;
            for (size_t j = 0; j < r.hits.size(); ++j) { const double d = std::abs (r.hits[j].t - o.t); if (d < bd) { bd = d; best = (int) j; } }
            const int kd = o.mask == 1 ? 0 : o.mask == 2 ? 1 : o.mask == 4 ? 2 : o.mask == 16 ? 4 : 7;
            if (! lay) ++totK[kd];
            if (best < 0)
            {
                bool close = false; for (auto& o2 : ons) if (&o2 != &o && std::abs (o2.t - o.t) < 0.075) close = true;
                if (close) ++missClose; else if (o.vol < 60) ++missSoft; else ++missOther;
                if (missList.length() < 600) missList << " " << kd << "@" << juce::String (o.t, 2) << "v" << o.vol << (close ? "c" : "");
                continue;
            }
            used[(size_t) best] = 1; ++found;
            const int v = r.hits[(size_t) best].voice;
            if (! lay) ++fndK[kd];
            if (lay) ++layeredFound;
            else if ((o.mask & (1 << v)) != 0 || (o.mask == 16 && v == 2) || (o.mask == 4 && v == 4)) { ++singleRight; ++rgtK[kd]; }
            else { ++wrongTo[kd][juce::jmin (7, v)]; if (wrongList.length() < 500) wrongList << " [" << beatStyles()[(size_t) bs].name << " " << kd << "->" << v << " low " << juce::String (r.hits[(size_t) best].low, 2) << " sharp " << juce::String (r.hits[(size_t) best].sharp, 2) << " rise " << juce::String (r.hits[(size_t) best].rise, 2) << "]"; }
        }
        int ex = 0; for (size_t j = 0; j < used.size(); ++j) if (! used[j]) { ++ex; if (extraList.length() < 500) extraList << " [" << beatStyles()[(size_t) bs].name << " " << juce::String (r.hits[j].t, 2) << " voice " << r.hits[j].voice << " low " << juce::String (r.hits[j].low, 2) << " sharp " << juce::String (r.hits[j].sharp, 2) << " rise " << juce::String (r.hits[j].rise, 2) << "]"; }
        extra += ex; hits += (int) r.hits.size();
        if (ex > 3) bad << " [" << beatStyles()[(size_t) bs].name << ": " << ex << " extra hits]";
    }
    log << "loop round trip: " << styles << " generated beats played with their kits and converted back: " << found << " of " << groups << " onsets found (" << juce::String (100.0 * found / juce::jmax (1, groups), 0) << " %), "
        << singleRight << " of " << single << " single drums told apart (" << juce::String (100.0 * singleRight / juce::jmax (1, single), 0) << " %), " << layeredFound << " of " << layered << " layered onsets found, "
        << extra << " extra hits of " << hits << " " << ok (found >= groups * 90 / 100 && singleRight >= single * 85 / 100) << bad << "\n";
    static const char* kn[8] = { "kick", "snare", "hat", "-", "open hat", "-", "-", "other" };
    log << "  loop round trip detail (single drums only):";
    for (int k : { 0, 1, 2, 4 }) log << " " << kn[k] << " " << fndK[k] << "/" << totK[k] << " found, " << rgtK[k] << " right;";
    log << " missed: " << missClose << " within 75 ms of another hit, " << missSoft << " soft (velocity under 60), " << missOther << " other; mistaken for:";
    for (int k : { 0, 1, 2, 4 }) for (int v : { 0, 1, 2, 4 }) if (wrongTo[k][v] > 0) log << " " << kn[k] << "->" << kn[v] << " " << wrongTo[k][v];
    log << "\n  missed list (kind@time vVelocity, c = close to another):" << missList << "\n";
    log << "  wrong: " << wrongList << "\n  extra: " << extraList << "\n";
    return log;
}

// A drum loop of a beat style, played with that style's own kit (mono): for the dialog snapshots of the flag --shot-dialogs
static juce::AudioBuffer<float> ftBeatTake (int bs, double sr)
{
    auto s = std::make_unique<Song>();
    s->initEmpty(); s->instruments.clear(); s->numTracks = 6;
    s->bpm = (float) beatStyles()[(size_t) bs].bpm; s->lpb = 4; s->ticks = 6;
    for (int v = 0; v < kBeatVoices; ++v) { s->instruments.push_back (beatKitInstrument (v, styleKit (bs))); s->tracks[v].inst = v; }
    Pattern p (32);
    std::array<int, kBeatVoices> lanes { 0, 1, 2, 3, 4, 5 }, inst { 0, 1, 2, 3, 4, 5 };
    BeatParams b; b.bpm = s->bpm; b.style = bs; b.kit = 0; b.voices = kBeatVoices; b.seed = 7u + (unsigned) bs; b.humanize = 0.0f;
    generateBeat (p, lanes, inst, 4, 6, b);
    s->patterns[0] = p; s->order = { 0 };
    const double spr = 60.0 / ((double) s->bpm * 4.0);
    auto eng = std::make_unique<Engine> (*s);
    eng->prepareToPlay (512, sr);
    eng->play (0, 0);
    const int total = (int) (sr * (32.0 * spr + 1.0));
    juce::AudioBuffer<float> take (1, total), blk (2, 512);
    for (int pos = 0; pos < total; pos += 512)
    {
        blk.clear();
        juce::AudioSourceChannelInfo info (&blk, 0, 512);
        eng->getNextAudioBlock (info);
        for (int i = 0; i < 512 && pos + i < total; ++i) take.setSample (0, pos + i, 0.5f * (blk.getSample (0, i) + blk.getSample (1, i)));
    }
    return take;
}

// ---- pitch editor: the note finder with its clean-up against the plain finder, and the quality of the edit itself
static juce::String ftPitchEditQuality()
{
    juce::String log;
    const double sr = 44100.0;
    auto score = [] (const std::vector<PedNote>& found, const std::vector<FtPolyNote>& want, double& e0, double& e1, int& hit, int& good)
    {
        hit = 0; good = 0; e0 = e1 = 0.0;
        for (auto& w : want)
        {
            double best = 1.0e9; const PedNote* bn = nullptr;
            for (auto& n : found) if ((int) std::lround (n.src) == w.note && std::abs (n.t0 - w.t0) < 0.12 && std::abs (n.t0 - w.t0) < best) { best = std::abs (n.t0 - w.t0); bn = &n; }
            if (bn) { ++hit; e0 += best; e1 += std::abs (bn->t1 - w.t1); }
        }
        if (hit > 0) { e0 /= hit; e1 /= hit; }
        for (auto& n : found) { bool f = false; for (auto& w : want) if ((int) std::lround (n.src) == w.note && std::abs (n.t0 - w.t0) < 0.12) f = true; if (f) ++good; }
    };
    auto line = [&] (const juce::String& what, const std::vector<PedNote>& found, const std::vector<FtPolyNote>& want)
    {
        double e0, e1; int hit, good; score (found, want, e0, e1, hit, good);
        log << "  " << what << ": " << (int) found.size() << " found, " << hit << "/" << (int) want.size() << " wanted, " << good << " right, start " << juce::String (e0 * 1000.0, 0) << " ms, end " << juce::String (e1 * 1000.0, 0) << " ms off\n";
    };
    const std::vector<FtPolyNote> chords {
        { 0.3, 1.5, 48 }, { 0.3, 1.5, 60 }, { 0.3, 1.5, 64 }, { 0.3, 1.5, 67 }, { 1.8, 3.0, 45 }, { 1.8, 3.0, 57 }, { 1.8, 3.0, 60 }, { 1.8, 3.0, 64 },
        { 3.3, 4.5, 41 }, { 3.3, 4.5, 53 }, { 3.3, 4.5, 57 }, { 3.3, 4.5, 60 }, { 4.8, 6.0, 43 }, { 4.8, 6.0, 59 }, { 4.8, 6.0, 62 }, { 4.8, 6.0, 67 } };
    juce::String m;
    const auto take = ftPolyTake (chords, sr, 6.6);
    const auto rawC = ped::detect (take, sr, 0.5f, 0, m, false), refC = ped::detect (take, sr, 0.5f, 0, m, true);
    log << "pitch editor finder, piano chords:\n"; line ("plain finder", rawC, chords); line ("with clean-up", refC, chords);
    double e0, e1; int hit, good; score (refC, chords, e0, e1, hit, good);
    double r0, r1; int rh, rg; score (rawC, chords, r0, r1, rh, rg);
    const bool chOk = hit >= (int) chords.size() * 85 / 100 && good >= (int) refC.size() * 8 / 10 && hit >= rh && e1 <= r1 + 0.02;
    log << "  chords " << (chOk ? "ok" : "FAIL") << "\n";

    // a long note stays one note, a note that is struck again becomes two
    const std::vector<FtPolyNote> longN { { 0.3, 3.2, 57 }, { 0.3, 3.2, 64 } };
    const auto lg = ped::detect (ftPolyTake (longN, sr, 3.6), sr, 0.5f, 0, m, true);
    int c57 = 0; for (auto& n : lg) if ((int) std::lround (n.src) == 57) ++c57;
    const std::vector<FtPolyNote> again { { 0.3, 1.2, 60 }, { 1.3, 2.2, 60 }, { 0.3, 2.2, 67 } };
    const auto ag = ped::detect (ftPolyTake (again, sr, 2.6), sr, 0.5f, 0, m, true);
    int c60 = 0; for (auto& n : ag) if ((int) std::lround (n.src) == 60) ++c60;
    log << "  long note: " << c57 << " piece(s) of the A3 " << (c57 == 1 ? "ok" : "FAIL") << "; struck again: " << c60 << " C4 note(s) " << (c60 == 2 ? "ok" : "FAIL") << "\n";

    // sung lines
    {
        juce::Random rnd (404); int tot = 0, hitR = 0, hitF = 0, nR = 0, nF = 0; double sumR = 0.0, sumF = 0.0;
        std::vector<double> errR, errF;   // cents between the pitch of a found note and the pitch that was sung (the vibrato has no mean)
        auto centsErr = [] (const std::vector<PedNote>& found, const std::vector<FtPolyNote>& want, std::vector<double>& out)
        {
            for (auto& w : want)
            {
                const PedNote* bn = nullptr; double best = 1.0e9;
                for (auto& n : found) if ((int) std::lround (n.src) == w.note && std::abs (n.t0 - w.t0) < 0.12 && std::abs (n.t0 - w.t0) < best) { best = std::abs (n.t0 - w.t0); bn = &n; }
                if (bn) out.push_back (std::abs (bn->src - (double) w.note) * 100.0);
            }
        };
        for (int tk = 0; tk < 4; ++tk)
        {
            std::vector<FtVoiceNote> seq; int note = 58 + rnd.nextInt (10);
            for (int i = 0; i < 7; ++i)
            {
                const int nx = juce::jlimit (50, 79, note + rnd.nextInt (9) - 4);
                if (nx == note && ! seq.empty()) seq.back().gapAfter = 0.1;
                note = nx; seq.push_back ({ (double) note, 0.3 + rnd.nextDouble() * 0.4, rnd.nextInt (2) ? 0.1 : 0.0 });
            }
            const auto v = ftRealVoice (seq, sr, 300 + tk, 0.0);
            std::vector<FtPolyNote> want; double t = 0.4; for (auto& n : seq) { want.push_back ({ t, t + n.secs, (int) n.note }); t += n.secs + n.gapAfter; }
            const auto a = ped::detect (v, sr, 0.5f, 1, m, false), b = ped::detect (v, sr, 0.5f, 1, m, true);
            double x0, x1; int h1, g1; score (a, want, x0, x1, h1, g1); hitR += h1; nR += (int) a.size(); sumR += x1 * h1;
            score (b, want, x0, x1, h1, g1); hitF += h1; nF += (int) b.size(); sumF += x1 * h1;
            centsErr (a, want, errR); centsErr (b, want, errF);
            tot += (int) want.size();
        }
        log << "  sung lines: plain " << hitR << "/" << tot << " right in " << nR << " notes, ends " << juce::String (hitR ? sumR / hitR * 1000.0 : 0.0, 0) << " ms off; with clean-up " << hitF << "/" << tot << " in " << nF << " notes, ends " << juce::String (hitF ? sumF / hitF * 1000.0 : 0.0, 0) << " ms off "
            << (hitF >= hitR && nF <= nR + 2 ? "ok" : "FAIL") << "\n";
        auto stats = [] (std::vector<double> v) { std::sort (v.begin(), v.end()); double m = 0.0; for (double x : v) m += x; return std::make_pair (v.empty() ? 0.0 : m / (double) v.size(), v.empty() ? 0.0 : v[(size_t) ((double) v.size() * 0.9)]); };
        const auto sR = stats (errR), sF = stats (errF);
        log << "  sung pitch in cents off the sung pitch: plain finder mean " << juce::String (sR.first, 1) << " (90 % under " << juce::String (sR.second, 0) << "), with clean-up mean " << juce::String (sF.first, 1) << " (90 % under " << juce::String (sF.second, 0) << ") "
            << (sF.first <= 14.0 && sF.second <= 30.0 ? "ok" : "FAIL") << "\n";
    }

    // the edit: formants, phase, stereo
    auto flatNote = [] (double t0, double t1, double midi) { PedNote p; p.t0 = t0; p.t1 = t1; p.src = p.dst = midi; const int c = (int) std::ceil ((t1 - t0) / p.step) + 1; p.curve.assign ((size_t) c, (float) midi); p.env.assign ((size_t) c, 0.8f); return p; };
    auto peakAt = [&] (const juce::AudioBuffer<float>& b, int ch, double hz)
    {
        const int M = 32768, st = (int) (1.0 * sr);
        std::vector<std::complex<float>> a ((size_t) M);
        for (int i = 0; i < M; ++i) a[(size_t) i] = { b.getSample (ch, st + i) * (0.5f - 0.5f * std::cos (6.2831853f * (float) i / (float) M)), 0.0f };
        a2nFft (a);
        const int lo = (int) std::floor (hz * 0.97 * M / sr), hi = (int) std::ceil (hz * 1.03 * M / sr);
        float best = 0.0f; for (int k = lo; k <= hi; ++k) best = juce::jmax (best, std::abs (a[(size_t) k]));
        return (double) best;
    };
    {
        juce::AudioBuffer<float> v (1, (int) (3.0 * sr)); v.clear();
        for (int i = (int) (0.2 * sr); i < (int) (2.8 * sr); ++i)
        {
            float s = 0.0f;
            for (int h = 1; h <= 22; ++h) { const double f = 200.0 * h, d = (f - 1000.0) / 150.0; s += (float) (std::sin (6.283185307 * f * (double) i / sr) / (1.0 + d * d)); }
            v.setSample (0, i, 0.1f * s);
        }
        auto n = flatNote (0.2, 2.8, ped::midiOf (200.0)); n.dst = n.src + 5.0;
        const auto on = ped::render (v, sr, { n }, true), off = ped::render (v, sr, { n }, false);
        const double f1 = 200.0 * std::pow (2.0, 5.0 / 12.0);
        auto ratioDb = [&] (const juce::AudioBuffer<float>& b) { return 20.0 * std::log10 (peakAt (b, 0, f1 * 4.0) / peakAt (b, 0, f1)); };
        const double dOn = ratioDb (on), dOff = ratioDb (off), want = 20.0 * std::log10 ((1.0 / (1.0 + std::pow ((f1 * 4.0 - 1000.0) / 150.0, 2.0))) / (1.0 / (1.0 + std::pow ((f1 - 1000.0) / 150.0, 2.0))));
        log << "  formants kept (a note moved up 5 semitones): 4th / 1st partial " << juce::String (dOn, 1) << " dB with, " << juce::String (dOff, 1) << " dB without keeping the timbre, the original timbre says " << juce::String (want, 1) << " dB "
            << (std::abs (dOn - want) < 4.0 && std::abs (dOn - want) + 2.0 < std::abs (dOff - want) ? "ok" : "FAIL") << "\n";
    }
    {
        // phase: a sawtooth stays peaky (the partials keep their phase relation); stereo: a second channel at half level stays at half level
        const int len = (int) (3.0 * sr);
        juce::AudioBuffer<float> v (2, len); v.clear();
        double ph = 0.0;
        for (int i = (int) (0.2 * sr); i < (int) (2.8 * sr); ++i)
        {
            ph += 233.0 / sr; ph -= std::floor (ph);
            const float s = (float) (2.0 * ph - 1.0) * 0.3f;
            v.setSample (0, i, s); v.setSample (1, i, 0.5f * s);
        }
        auto n = flatNote (0.2, 2.8, ped::midiOf (233.0)); n.dst = n.src + 3.0;
        const auto o = ped::render (v, sr, { n }, true);
        auto crest = [&] (const juce::AudioBuffer<float>& b, int ch) { double pk = 0.0, e = 0.0; int c = 0; for (int i = (int) (1.0 * sr); i < (int) (2.0 * sr); ++i, ++c) { const double x = b.getSample (ch, i); pk = juce::jmax (pk, std::abs (x)); e += x * x; } return pk / std::sqrt (e / c + 1.0e-12); };
        double l = 0.0, r = 0.0, lr = 0.0; for (int i = (int) (1.0 * sr); i < (int) (2.0 * sr); ++i) { const double a = o.getSample (0, i), b2 = o.getSample (1, i); l += a * a; r += b2 * b2; lr += a * b2; }
        const double cin = crest (v, 0), cout = crest (o, 0), lev = 10.0 * std::log10 (r / l), corr = lr / std::sqrt (l * r);
        log << "  moved sawtooth: crest factor " << juce::String (cin, 2) << " -> " << juce::String (cout, 2) << " " << (cout > 0.8 * cin ? "ok" : "FAIL") << "; stereo: right channel " << juce::String (lev, 1) << " dB (-6.0 wanted), correlation " << juce::String (corr, 3) << " " << (std::abs (lev + 6.02) < 0.6 && corr > 0.98 ? "ok" : "FAIL") << "\n";
    }
    return log;
}

// ---- pitch editor finder on harder takes: random chords of 2-4 notes anywhere in the range, noise, out of tune
static juce::String ftPitchEditHard()
{
    juce::String log;
    const double sr = 44100.0;
    juce::Random rnd (77); double curOff = 0.0; int curTk = 0;
    struct Tot { int want = 0, hit = 0, found = 0, good = 0, harm = 0, other = 0; double endErr = 0.0; int ends = 0; juce::String missed, ghosts; } raw, ref;
    auto add = [&] (Tot& t, const std::vector<PedNote>& f, const std::vector<FtPolyNote>& w)
    {
        t.want += (int) w.size(); t.found += (int) f.size();
        for (auto& x : w)
        {
            const PedNote* b = nullptr; double bd = 1.0e9;
            for (auto& n : f) if ((int) std::lround (n.src) == x.note && std::abs (n.t0 - x.t0) < 0.15 && std::abs (n.t0 - x.t0) < bd) { bd = std::abs (n.t0 - x.t0); b = &n; }
            if (b) { ++t.hit; t.endErr += std::abs (b->t1 - x.t1); ++t.ends; }
            else t.missed << x.note << "@" << juce::String (x.t0, 1) << " ";
        }
        for (auto& n : f)
        {
            bool ok = false; for (auto& x : w) if ((int) std::lround (n.src) == x.note && std::abs (n.t0 - x.t0) < 0.15) ok = true;
            if (ok) { ++t.good; continue; }
            bool harm = false;
            for (auto& x : w) if (x.t0 < n.t1 && x.t1 > n.t0) { const int d = std::abs ((int) std::lround (n.src) - x.note); if (d == 12 || d == 19 || d == 24 || d == 7 || d == 5) harm = true; }
            (harm ? t.harm : t.other)++;
            t.ghosts << "[t" << curTk << " off " << juce::String (curOff, 0) << "] " << juce::String (n.src, 2) << "@" << juce::String (n.t0, 1) << "-" << juce::String (n.t1, 1) << " ";
        }
    };
    juce::String m;
    for (int tk = 0; tk < 24; ++tk)
    {
        std::vector<FtPolyNote> w; double t = 0.3;
        for (int c = 0; c < 3; ++c)
        {
            const double dur = 0.9 + rnd.nextDouble() * 0.6;
            std::vector<int> used; const int nn = 2 + rnd.nextInt (3);
            for (int guard = 0; (int) used.size() < nn && guard < 100; ++guard)
            {
                const int n = 40 + rnd.nextInt (37);
                bool ok = true; for (int u : used) if (std::abs (u - n) < 3) ok = false;
                if (ok) used.push_back (n);
            }
            for (int n : used) w.push_back ({ t, t + dur, n });
            t += dur + 0.15;
        }
        curOff = (rnd.nextDouble() - 0.5) * 50.0; curTk = tk;
        const auto take = ftPolyTake (w, sr, t + 0.3, curOff, 0.003f + rnd.nextFloat() * 0.02f);
        add (raw, ped::detect (take, sr, 0.5f, 0, m, false), w);
        add (ref, ped::detect (take, sr, 0.5f, 0, m, true), w);
    }
    auto line = [&] (const char* what, const Tot& t)
    {
        log << "  " << what << ": " << t.hit << "/" << t.want << " found (" << juce::String (100.0 * t.hit / juce::jmax (1, t.want), 0) << " %), " << t.good << "/" << t.found << " right (" << juce::String (100.0 * t.good / juce::jmax (1, t.found), 0)
            << " %), mistakes: " << t.harm << " overtone / octave ghosts, " << t.other << " others, ends " << juce::String (t.ends ? t.endErr / t.ends * 1000.0 : 0.0, 0) << " ms off\n";
    };
    log << "pitch editor finder, 24 random takes of chords (2-4 notes, noise, out of tune):\n";
    line ("plain finder", raw); line ("pitch editor ", ref);
    log << "  missed by the editor: " << ref.missed << juce::newLine << "  ghosts of the editor: " << ref.ghosts << juce::newLine;
    log << "  hard takes " << (ref.hit * 100 >= ref.want * 93 && ref.good * 100 >= ref.found * 93 ? "ok" : "FAIL") << "\n";
    return log;
}

// ---- vocal slicer on synthetic sung / rapped phrases with known boundaries: syllables with formants, vibrato, tremolo, fricatives, plosives, nasals,
// final consonants (no boundary), notes that move inside a vowel (a boundary) and legato joins
struct FtSylTruth { double t; int kind; };   // 0 vowel after silence, 1 fricative, 2 plosive burst, 3 nasal, 4 note change inside the sound
static juce::AudioBuffer<float> ftSungPhrase (int seed, double sr, std::vector<FtSylTruth>& truth, int hard = 0, int syllables = 14)   // hard 1: wide vibrato, swells, diphthongs, more noise; 2: and a room echo
{
    juce::Random rnd (seed);
    truth.clear();
    std::vector<float> y;
    auto now = [&] { return (double) y.size() / sr; };
    auto sil = [&] (double secs) { y.resize (y.size() + (size_t) (secs * sr), 0.0f); };
    auto scaled = [&] (std::vector<float>& v, double rms)
    {
        double e = 0.0; for (float x : v) e += (double) x * x;
        const double g = rms / std::sqrt (e / (double) juce::jmax<size_t> (1, v.size()) + 1.0e-12);
        for (auto& x : v) x = (float) (x * g);
    };
    auto env = [&] (std::vector<float>& v, double att, double rel, double trem)
    {
        const int n = (int) v.size();
        for (int i = 0; i < n; ++i)
        {
            const double t = (double) i / sr, tail = (double) (n - i) / sr;
            double e = juce::jmin (1.0, t / att) * juce::jmin (1.0, tail / rel);
            e = e * e * (3.0 - 2.0 * e);
            v[(size_t) i] = (float) (v[(size_t) i] * e * (1.0 + trem * std::sin (6.283185307 * 5.3 * t + 1.0)));
        }
    };
    double ph = 0.0, vibPh = rnd.nextDouble() * 6.28, lp1 = 0.0, lp2 = 0.0, prevW = 0.0;
    FtBiquad f1, f2, g1, g2;
    const double vibDepth = hard ? 40.0 + rnd.nextDouble() * 20.0 : 25.0, vibRate = hard ? 4.8 + rnd.nextDouble() * 1.8 : 5.5, trem = hard ? 0.3 : 0.15;
    static const double vow[5][2] = { { 730, 1090 }, { 270, 2290 }, { 300, 870 }, { 530, 1840 }, { 570, 840 } };
    // a voiced sound of secs seconds: the note (MIDI) steps by 'step' semitones in the middle (a 40 ms glide), nasal = dull and quiet
    auto voiced = [&] (double secs, double note, double step, int vi, bool nasal, double rms, double att, double rel, int vi2 = -1, double swell = 0.0)
    {
        f1.bandpass (vow[vi][0], 4.5, sr); f2.bandpass (vow[vi][1], 6.0, sr);
        if (vi2 >= 0) { g1.bandpass (vow[vi2][0], 4.5, sr); g2.bandpass (vow[vi2][1], 6.0, sr); }
        const int n = (int) (secs * sr);
        std::vector<float> v ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            const double t = (double) i / sr;
            double pitch = note;
            if (step != 0.0) { double w = juce::jlimit (0.0, 1.0, (t - (secs * 0.5 - 0.02)) / 0.04); w = w * w * (3.0 - 2.0 * w); pitch += step * w; }
            vibPh += 6.283185307 * vibRate / sr;
            const double cents = std::sin (vibPh) * vibDepth * juce::jmin (1.0, t / 0.15) + 8.0 * std::sin (6.283185307 * 0.9 * t + 2.0);
            ph += 440.0 * std::pow (2.0, (pitch - 69.0 + cents / 100.0) / 12.0) / sr; ph -= std::floor (ph);
            const double saw = 2.0 * ph - 1.0;
            if (nasal) { lp1 += 0.07 * (saw - lp1); lp2 += 0.07 * (lp1 - lp2); v[(size_t) i] = (float) lp2; }
            else
            {
                double x = 0.3 * saw + f1.run (saw) * 0.9 + f2.run (saw) * 0.7;
                if (vi2 >= 0)   // a diphthong: one vowel slides into the other over the middle of the sound
                {
                    double w = juce::jlimit (0.0, 1.0, (t / secs - 0.3) / 0.4); w = w * w * (3.0 - 2.0 * w);
                    x = x * (1.0 - w) + (0.3 * saw + g1.run (saw) * 0.9 + g2.run (saw) * 0.7) * w;
                }
                if (swell != 0.0) x *= 1.0 + swell * (t / secs - 0.5);
                v[(size_t) i] = (float) x;
            }
        }
        scaled (v, rms); env (v, att, rel, nasal ? 0.0 : trem);
        y.insert (y.end(), v.begin(), v.end());
    };
    auto hiss = [&] (double secs, double rms, double att, double rel)
    {
        std::vector<float> v ((size_t) (secs * sr));
        for (auto& x : v) { const double w = rnd.nextDouble() - 0.5; x = (float) (w - prevW); prevW = w; }
        scaled (v, rms); env (v, att, rel, 0.0);
        y.insert (y.end(), v.begin(), v.end());
    };
    sil (0.15 + rnd.nextDouble() * 0.1);
    int note = 55 + rnd.nextInt (12);
    bool legato = false;
    for (int s = 0; s < syllables; ++s)
    {
        const bool last = s == syllables - 1;
        int cons = legato ? (rnd.nextInt (3) == 0 ? 3 : (rnd.nextInt (2) ? 1 : 2)) : rnd.nextInt (4);
        const bool joinPitch = legato && rnd.nextInt (5) == 0;   // a legato join without any consonant: only the note moves
        const int nx = juce::jlimit (50, 76, note + (joinPitch ? (rnd.nextInt (2) ? 1 : -1) * (3 + rnd.nextInt (3)) : rnd.nextInt (7) - 3));
        if (joinPitch) cons = 0;
        const int vi = rnd.nextInt (5);
        if (cons == 1) { truth.push_back ({ now(), 1 }); hiss (0.08 + rnd.nextDouble() * 0.07, 0.07, 0.01, 0.012); }
        else if (cons == 2)
        {
            if (legato) sil (0.045 + rnd.nextDouble() * 0.03);
            truth.push_back ({ now(), 2 }); hiss (0.014, 0.12, 0.002, 0.008); hiss (0.02, 0.03, 0.004, 0.008);
        }
        else if (cons == 3) { truth.push_back ({ now(), 3 }); voiced (0.05 + rnd.nextDouble() * 0.04, nx, 0.0, vi, true, 0.03, 0.012, 0.012); }
        else if (joinPitch) truth.push_back ({ now() + 0.0, 4 });   // placeholder, replaced below once the glide is known
        const double dur = 0.14 + rnd.nextDouble() * 0.3;
        const bool melisma = ! joinPitch && dur > 0.27 && rnd.nextInt (3) == 0;
        const double step = melisma ? (rnd.nextInt (2) ? 1.0 : -1.0) * (2.0 + rnd.nextInt (4)) : 0.0;
        const double tStart = now();
        if (cons == 0 && ! joinPitch) truth.push_back ({ tStart, 0 });
        if (joinPitch)
        {   // the vowel before this one glides into this one: the boundary is the middle of that glide, which is the join itself
            truth.back().t = tStart; truth.back().kind = 4;
        }
        const int vi2 = hard && rnd.nextInt (3) == 0 ? (vi + 1 + rnd.nextInt (4)) % 5 : -1;
        const double swell = hard ? (rnd.nextInt (3) - 1) * 0.7 : 0.0;
        voiced (dur, nx, step, vi, false, 0.12, legato && cons == 0 ? 0.04 : 0.012, 0.03, vi2, swell);
        if (melisma) truth.push_back ({ tStart + dur * 0.5, 4 });
        note = juce::jlimit (50, 76, (int) std::lround (nx + step));
        legato = ! last && rnd.nextInt (10) < 4;
        if (! legato) { if (rnd.nextInt (10) < 3) hiss (0.05 + rnd.nextDouble() * 0.06, 0.05, 0.006, 0.02); sil (last ? 0.3 : 0.07 + rnd.nextDouble() * 0.22); }
    }
    if (hard == 2)   // a small room: two feedback echoes smear every sound into the silence after it
    {
        const size_t d1 = (size_t) (0.045 * sr), d2 = (size_t) (0.083 * sr);
        for (size_t i = d1; i < y.size(); ++i) y[i] += 0.2f * y[i - d1] + (i >= d2 ? 0.12f * y[i - d2] : 0.0f);
    }
    juce::AudioBuffer<float> b (1, (int) y.size());
    for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, y[(size_t) i] + (rnd.nextFloat() - 0.5f) * (hard ? 0.0012f : 0.001f));
    return b;
}

static juce::String ftVocalSliceQuality()
{
    juce::String log;
    const double sr = 44100.0;
    const double tol = 0.04;
    auto score = [&] (float sens, int takes, int hard, juce::String* detail, juce::String* extra, int& want, int& hit, int& cuts, int& good)
    {
        want = hit = cuts = good = 0;
        for (int tk = 0; tk < takes; ++tk)
        {
            std::vector<FtSylTruth> truth;
            const auto b = ftSungPhrase (500 + tk + hard * 100, sr, truth, hard);
            std::vector<int> kinds;
            auto v = detectVocalSlices (b, sr, sens, 64, &kinds);
            if (! v.empty()) { v.erase (v.begin()); kinds.erase (kinds.begin()); }   // the cut at 0 is not a boundary
            std::vector<char> used (v.size(), 0);
            want += (int) truth.size(); cuts += (int) v.size();
            for (auto& w : truth)
            {
                int bi = -1; double bd = tol;
                for (size_t i = 0; i < v.size(); ++i) if (! used[i] && std::abs (v[i] / sr - w.t) < bd) { bd = std::abs (v[i] / sr - w.t); bi = (int) i; }
                if (bi >= 0) { used[(size_t) bi] = 1; ++hit; ++good; }
                else if (detail != nullptr) *detail << " " << juce::String (tk) << ":" << juce::String (w.t, 2) << "/" << w.kind;
            }
            if (extra != nullptr)
                for (size_t i = 0; i < v.size(); ++i) if (! used[i]) *extra << " " << juce::String (tk) << ":" << juce::String (v[i] / sr, 2) << "/" << kinds[i];
        }
    };
    int want, hit, cuts, good;
    juce::String miss;
    juce::String extra;
    score (0.55f, 8, 0, &miss, &extra, want, hit, cuts, good);
    log << "vocal slicer on 8 synthetic sung phrases (boundaries: syllable starts and note changes), sensitivity 55: " << hit << "/" << want << " found (" << (int) std::lround (hit * 100.0 / juce::jmax (1, want)) << " %), "
        << good << " of " << cuts << " cuts right (" << (int) std::lround (good * 100.0 / juce::jmax (1, cuts)) << " %)\n";
    log << "  missed (take:time/kind):" << miss << "\n  extra cuts (take:time/kind of cut: 1 out of silence, 2 consonant, 3 vowel, 4 dip, 5 bright, 6 note, 7 attack):" << extra << "\n";
    int w2, h2, c2, g2, w3, h3, c3, g3;
    score (0.25f, 3, 0, nullptr, nullptr, w2, h2, c2, g2); score (0.85f, 3, 0, nullptr, nullptr, w3, h3, c3, g3);
    log << "  fewer / more sensitive on 3 phrases: " << c2 << " / " << c3 << " cuts (" << h2 << " / " << h3 << " of " << w2 << " found) " << (c2 <= c3 ? "ok" : "FAIL") << "\n";
    int wh, hh, ch, gh, ww, hw, cw, gw; juce::String missH, extraH, missW, extraW;
    score (0.55f, 8, 1, &missH, &extraH, wh, hh, ch, gh);
    log << "  harder phrases (wide vibrato, swells, diphthongs, more noise): " << hh << "/" << wh << " found (" << (int) std::lround (hh * 100.0 / juce::jmax (1, wh)) << " %), " << gh << " of " << ch << " cuts right (" << (int) std::lround (gh * 100.0 / juce::jmax (1, ch)) << " %)\n"
        << "    missed:" << missH << "\n    extra:" << extraH << "\n";
    score (0.55f, 8, 2, &missW, &extraW, ww, hw, cw, gw);
    log << "  the same in a room (echo fills the gaps; not graded hard): " << hw << "/" << ww << " found (" << (int) std::lround (hw * 100.0 / juce::jmax (1, ww)) << " %), " << gw << " of " << cw << " cuts right (" << (int) std::lround (gw * 100.0 / juce::jmax (1, cw)) << " %)\n";
    log << "  vocal slicing quality " << (hit * 100 >= want * 85 && good * 100 >= cuts * 80 && hh * 100 >= wh * 80 && gh * 100 >= ch * 75 && hw * 100 >= ww * 60 && gw * 100 >= cw * 50 ? "ok" : "FAIL") << "\n";
    return log;
}

inline juce::String runStressTests()
{
    juce::String log;
    log << ftVocalSliceQuality();
    log << ftPitchEditHard();
    log << ftPitchEditQuality();
    log << ftStressNoteFx();
    log << ftStressWriters();
    log << ftRealisticVoices();
    log << ftKitDrums();
    log << ftLoopRoundTrip();
    return log;
}
}
