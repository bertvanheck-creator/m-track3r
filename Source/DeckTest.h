#pragma once
#include "WorkTest.h"
#include "SongMap.h"
#include "Perform.h"

// Self-test of the two decks (0.3.267). Run it alone with --test-decks FILE (it is also part of --test-features).
namespace tk
{
// An engine that plays for the user, as the main window has it: between the blocks the message thread makes the mixes.
struct DeckRun
{
    explicit DeckRun (Song& s, bool live = true) : song (s), e (std::make_unique<Engine> (s)) { e->prepareToPlay (256, 44100.0); e->setLive (live); e->endOnWrap = false; e->dcFilter = false; }
    // Plays `rows` rows; per row: what the engine says (both decks, how much of B), and the notes that started on the watched track
    struct Row { int a, ar, b, br; float x; std::vector<int> notes; };
    std::vector<Row> run (int rows, bool prepare = true)
    {
        std::vector<Row> out;
        juce::AudioBuffer<float> buf (2, 256);
        for (int guard = 0; (int) out.size() < rows && guard < 400000 && e->isPlaying(); ++guard)
        {
            if (prepare) e->prepareDecks();
            buf.clear(); e->getNextAudioBlock ({ &buf, 0, 256 });
            for (int i = 0; i < 256; ++i) audio.push_back (buf.getSample (0, i));
            const auto rowNow = (juce::int64) e->getRow() + 1000 * (e->getOrderPos() + 1000 * (e->getDeckPos (1) + 1000 * (juce::int64) e->getDeckRow (1)));
            if (rowNow != lastRow)
            {
                lastRow = rowNow;
                Row r { e->getDeckPos (0), e->getDeckRow (0), e->getDeckPos (1), e->getDeckRow (1), e->getDeckNow(), {} };
                for (; seen < e->trigLog.size(); ++seen) r.notes.push_back (e->trigLog[seen].note);
                out.push_back (std::move (r));
            }
        }
        return out;
    }
    void watch (int track) { e->tapTrack = track; }
    std::vector<float> audio;
    Song& song;
    std::unique_ptr<Engine> e;
    juce::int64 lastRow = -1; size_t seen = 0;
};

static juce::String ftDecks()
{
    juce::String log;
    auto line = [&log] (const juce::String& what, bool ok, const juce::String& detail = {}) { log << "decks: " << what << ": " << (ok ? "OK" : "FAIL") << (detail.isEmpty() ? juce::String() : " (" + detail + ")") << juce::newLine; };
    auto num = [] (double v, int d = 3) { return juce::String (v, d); };
    const auto same = [] (const Cell& x, const Cell& y) { return x.note == y.note && x.inst == y.inst && x.vol == y.vol && x.fx == y.fx && x.fxVal == y.fxVal; };

    // ---- the pattern morph the decks are made of
    {
        Pattern a (64), b (64);
        for (int r = 0; r < 64; ++r) for (int t = 0; t < kMaxTracks; ++t) { a.at (r, t).note = 30 + (r + t) % 30; b.at (r, t).note = 70 + (r * 3 + t) % 30; }
        const auto at0 = morphPatterns (a, b, 0.0f, 7), at1 = morphPatterns (a, b, 1.0f, 7), h1 = morphPatterns (a, b, 0.5f, 7), h2 = morphPatterns (a, b, 0.5f, 7), o = morphPatterns (a, b, 0.5f, 8);
        int d0 = 0, d1 = 0, dh = 0, other = 0, fromB = 0, back = 0;
        for (size_t i = 0; i < a.cells.size(); ++i)
        {
            d0 += same (at0.cells[i], a.cells[i]) ? 0 : 1; d1 += same (at1.cells[i], b.cells[i]) ? 0 : 1; dh += same (h1.cells[i], h2.cells[i]) ? 0 : 1;
            other += same (h1.cells[i], o.cells[i]) ? 0 : 1; fromB += h1.cells[i].note >= 70 ? 1 : 0;
        }
        std::vector<char> isB (a.cells.size(), 0);
        for (int k = 0; k <= 32; ++k)
        {
            const auto m = morphPatterns (a, b, (float) k / 32.0f, 7);
            for (size_t i = 0; i < m.cells.size(); ++i) { const bool nb = m.cells[i].note >= 70; if (isB[i] && ! nb) ++back; if (nb) isB[i] = 1; }
        }
        line ("at 0 the morph is pattern A, at 1 pattern B", d0 == 0 && d1 == 0, juce::String (d0) + " / " + juce::String (d1) + " cells differ");
        line ("the same place and seed give the same pattern, another seed another one", dh == 0 && other > 500, juce::String (other) + " cells differ with another seed");
        line ("half way about half of the cells are B", std::abs (fromB / (double) a.cells.size() - 0.5) < 0.04, num (fromB / (double) a.cells.size()));
        line ("a cell that became B never goes back on the way", back == 0, juce::String (back) + " went back");
    }

    // ---- a song with two decks: deck A plays low notes, deck B high ones, a different one in every pattern and row
    const auto decksSong = [] (Song& s, int rows = 32)
    {
        ftBase (s, rows, 2); s.bpm = 240.0f;   // a row = 1/16 s
        s.patterns.clear();
        for (int p = 0; p < 8; ++p)
        {
            s.patterns.emplace_back (rows);
            for (int r = 0; r < rows; ++r) s.patterns.back().at (r, 0) = { p < 4 ? 30 + p : 80 + p, 0, kNone, 0, 0 };
        }
        s.order = { 0, 1, 2, 3 }; s.orderB = { 4, 5, 6, 7 };
        s.instruments[0].sustain = 0.0f; s.instruments[0].decay = 0.02f;
    };
    const auto notesOf = [] (const std::vector<DeckRun::Row>& v) { juce::String t; for (auto& r : v) { for (int n : r.notes) t << n << " "; t << "|"; } return t; };
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp; decksSong (s);
        const auto json = juce::JSON::toString (s.toVar());
        auto qp = std::make_unique<Song>(); Song& q = *qp;
        const bool ok = q.fromVar (juce::JSON::parse (json));
        line ("deck B is saved with the song", ok && q.orderB == s.orderB && q.xfadeBars == s.xfadeBars && json.contains ("orderB"));
        s.orderB.clear();
        line ("a song without deck B has nothing of it in its file", ! juce::JSON::toString (s.toVar()).contains ("orderB") && ! juce::JSON::toString (s.toVar()).contains ("xfade"));
        auto v = juce::JSON::parse (json);
        v.getDynamicObject()->setProperty ("orderB", juce::JSON::parse ("[99, -5, 3, \"x\"]")); v.getDynamicObject()->setProperty ("xfadeBars", 1e9);
        const bool ok2 = q.fromVar (v); bool in = ! q.orderB.empty(); for (int o : q.orderB) in = in && o >= 0 && o < (int) q.patterns.size();
        line ("a damaged deck B is put right", ok2 && in && q.xfadeBars <= 64);
    }
    {
        // deck A on its own sounds exactly as the song without a deck B; so does deck B as a song of its own
        auto sp = std::make_unique<Song>(); Song& s = *sp; decksSong (s);
        auto pp = std::make_unique<Song>(); Song& p = *pp; decksSong (p); p.orderB.clear();
        auto bp = std::make_unique<Song>(); Song& b = *bp; decksSong (b); b.order = b.orderB; b.orderB.clear();
        s.patterns[1].at (7, 1).fx = p.patterns[1].at (7, 1).fx = 'D'; s.patterns[2].at (15, 1).fx = p.patterns[2].at (15, 1).fx = 'E'; s.patterns[2].at (15, 1).fxVal = p.patterns[2].at (15, 1).fxVal = 0x62;
        s.patterns[5].at (9, 1).fx = b.patterns[5].at (9, 1).fx = 'B'; s.patterns[5].at (9, 1).fxVal = b.patterns[5].at (9, 1).fxVal = 3;
        DeckRun x (s), y (p), z (s), w (b);
        x.e->play (0, 0); y.e->play (0, 0); z.e->deckFade (1.0f, 0); z.e->play (0, 0); w.e->play (0, 0);
        x.run (200); y.run (200); z.run (200); w.run (200);
        line ("with the fader at A the song is the same, sample by sample", x.audio == y.audio && ! x.audio.empty());
        line ("with the fader at B it is deck B, sample by sample (an order jump goes to a slot of deck B)", z.audio == w.audio && ! z.audio.empty() && z.audio != x.audio);
        DeckRun off (s, false), plain (p, false);
        off.e->deckFade (1.0f, 0); off.e->play (0, 0); plain.e->play (0, 0); off.run (60); plain.run (60);
        line ("an engine that renders a file plays deck A", off.audio == plain.audio);
    }
    {
        // a transition of 4 bars (16 rows each), started in the middle of a bar
        auto sp = std::make_unique<Song>(); Song& s = *sp; decksSong (s); s.hqSound = false;
        DeckRun d (s); d.watch (0); d.e->play (0, 0);
        auto a = d.run (6); d.e->deckFade (1.0f, 4);
        auto rest = d.run (32 * 4); a.insert (a.end(), rest.begin(), rest.end());
        bool onBar = true, right = true, amount = true; int mixed = 0, fromB = 0; juce::String where;
        for (size_t r = 0; r < a.size(); ++r)
        {
            const int bar = (int) r / 16;
            const float want = bar < 1 ? 0.0f : juce::jmin (1.0f, 0.2f * (float) bar);
            if (r > 0 && a[r].x != a[r - 1].x && r % 16 != 0) onBar = false;
            if (std::abs (a[r].x - want) > 0.001f) { amount = false; if (where.isEmpty()) where = "row " + juce::String ((int) r) + ": " + num (a[r].x); }
            const bool isB = morphThreshold ((unsigned) s.deckSeed, (int) r % 32, 0) < want;
            const int expect = (isB ? 84 : 30) + ((int) r / 32) % 4;
            if (a[r].notes.size() != 1 || a[r].notes[0] != expect) { right = false; if (where.isEmpty()) where = "row " + juce::String ((int) r) + ": " + notesOf ({ a[r] }) + " instead of " + juce::String (expect); }
            if (want > 0.0f && want < 1.0f) { ++mixed; fromB += isB ? 1 : 0; }
        }
        line ("the fader moves at bar lines only", onBar);
        line ("4 bars of mix, then deck B on its own", amount, where);
        line ("every note of the transition comes from the deck its cell belongs to", right && mixed == 64 && fromB > 10 && fromB < 54, where + (where.isEmpty() ? juce::String() : juce::String ("; ")) + juce::String (fromB) + " of " + juce::String (mixed) + " rows from B");
        line ("every mix was ready at its bar line", d.e->testDeckMisses() == 0, juce::String (d.e->testDeckMisses()));
        d.e->deckFade (0.0f, 1); auto back = d.run (64);
        line ("and back to deck A", back.back().x == 0.0f && back.back().notes.size() == 1 && back.back().notes[0] < 40, notesOf ({ back.back() }));
        d.e->deckFade (0.37f, 0); back = d.run (48);
        line ("the fader can stay half way", std::abs (back.back().x - 0.37f) < 1.0e-4f, num (back.back().x));
        d.e->deckFade (0.5f, 0); (void) d.run (20, false);   // nobody made the mix
        const auto miss = d.run (24, false);
        line ("without a mix that is ready the music goes on", miss.size() == 24 && ! miss.back().notes.empty() && d.e->testDeckMisses() > 0);
    }
    {
        // an edit of a pattern while its mix plays
        auto sp = std::make_unique<Song>(); Song& s = *sp; decksSong (s);
        DeckRun d (s); d.watch (0); d.e->loopPattern = true; d.e->deckFade (0.5f, 0); d.e->play (0, 0); d.run (40);
        { const juce::ScopedLock sl (s.lock); for (int r = 0; r < 32; ++r) { s.patterns[0].at (r, 0).note = 45; s.patterns[4].at (r, 0).note = 95; } }
        d.run (16); const auto v = d.run (32); bool ok = true; int n45 = 0, n95 = 0;
        for (auto& r : v) for (int n : r.notes) { ok = ok && (n == 45 || n == 95); n45 += n == 45 ? 1 : 0; n95 += n == 95 ? 1 : 0; }
        line ("an edit is heard in the mix that plays", ok && n45 > 4 && n95 > 4, juce::String (n45) + " / " + juce::String (n95));
    }
    {
        // places of the decks: next to each other, cued, swapped, round
        auto sp = std::make_unique<Song>(); Song& s = *sp; decksSong (s, 16); s.orderB = { 4, 5, 6 };
        DeckRun d (s); d.watch (0); d.e->play (2, 0); d.run (4);
        line ("a silent deck stands beside the one that plays", d.e->getDeckPos (0) == 2 && d.e->getDeckPos (1) == 2, juce::String (d.e->getDeckPos (1)));
        d.e->cueDeck (1, 1); d.run (20);
        line ("a cue waits for the deck to come in", d.e->getDeckPos (0) == 3 && d.e->getDeckPos (1) == 1 && d.e->getDeckCue (1) == 1);
        d.e->deckFade (1.0f, 0); auto v = d.run (30);
        bool seen5 = false; for (auto& r : v) for (int n : r.notes) seen5 = seen5 || n == 85;
        line ("and then the deck goes on from there", seen5 && d.e->getDeckCue (1) < 0);
        const auto before = v.back().notes; d.e->swapDecks(); v = d.run (6); const int n1 = v.back().notes.empty() ? -1 : v.back().notes[0];
        line ("the decks change places without a jump", s.order.size() == 3 && s.orderB.size() == 4 && d.e->getDeckNow() == 0.0f && d.e->getDeckTarget() == 0.0f && n1 >= 84, juce::String (n1));
        d.e->stop(); d.e->deckFade (1.0f, 0); d.e->swapDecks();
        line ("also while nothing plays", s.order.size() == 4 && d.e->getDeckTarget() == 0.0f);
        s.orderB.clear(); d.e->play (0, 0); v = d.run (5);
        line ("without deck B the song just plays", v.back().notes == std::vector<int> { 30 });
    }
    {
        // different lengths: stretched as the pattern morph does it, or each deck on its own rows
        auto sp = std::make_unique<Song>(); Song& s = *sp; decksSong (s, 64);
        for (int p = 4; p < 8; ++p) { s.patterns[(size_t) p].resize (32); for (int r = 0; r < 32; ++r) s.patterns[(size_t) p].at (r, 0).note = 60 + r; }
        for (int r = 0; r < 64; ++r) s.patterns[0].at (r, 0).note = r;
        s.order = { 0 }; s.orderB = { 4 };
        DeckMix m; decks::make (m, s, 0, 4, 0.5f, 0);
        const auto want = morphPatterns (s.patterns[0], s.patterns[4], 0.5f, 7); int diff = 0;
        for (int r = 0; r < m.pat.numRows; ++r) for (int t = 0; t < 2; ++t) diff += same (m.pat.at (r, t), want.at (r, t)) ? 0 : 1;
        line ("patterns of 64 and 32 rows: 48 rows half way, as the pattern morph makes them", m.pat.numRows == 48 && diff == 0, juce::String (m.pat.numRows));
        s.deckInTime = true; decks::make (m, s, 0, 4, 0.5f, 0); bool ok = m.pat.numRows == 64;
        for (int r = 0; r < m.pat.numRows; ++r) { const int n = m.pat.at (r, 0).note; ok = ok && n == (morphThreshold (7, r, 0) < 0.5f ? 60 + r % 32 : r); }
        line ("or each keeps its rows and the shorter one repeats", ok);
        DeckRun d (s); d.watch (0); d.e->play (0, 0); d.run (36); d.e->deckFade (1.0f, 0); const auto v = d.run (20);   // at row 48 deck B takes over: it is in its second round there
        line ("going over in the middle of the longer pattern stays on the beat", v.size() == 20 && v[12].notes == std::vector<int> { 60 + 16 }, notesOf ({ v[12] }));
    }
    {
        // the tempo of the deck it comes from stays until the end
        auto sp = std::make_unique<Song>(); Song& s = *sp; decksSong (s);
        s.patterns[0].at (0, 1).fx = 'F'; s.patterns[0].at (0, 1).fxVal = 0x80;
        for (int r = 0; r < 32; ++r) { s.patterns[4].at (r, 1).fx = 'F'; s.patterns[4].at (r, 1).fxVal = 0x40; }
        AutoLane ta; ta.track = -1; ta.param = kTempoParam; ta.points = { { 0.0f, 0.2f } }; AutoLane tb = ta; tb.points[0].value = 0.9f;
        s.patterns[0].lanes.push_back (ta); s.patterns[4].lanes.push_back (tb);
        bool a = true, b = true;
        for (float x : { 0.1f, 0.5f, 0.9f })
            for (int home = 0; home < 2; ++home)
            {
                DeckMix m; decks::make (m, s, 0, 4, x, home); int n80 = 0, n40 = 0; float lane = -1.0f;
                for (int r = 0; r < 32; ++r) for (int t = 0; t < 2; ++t) if (m.pat.at (r, t).fx == 'F') { n80 += m.pat.at (r, t).fxVal == 0x80 ? 1 : 0; n40 += m.pat.at (r, t).fxVal == 0x40 ? 1 : 0; }
                for (auto& l : m.pat.lanes) if (l.param == kTempoParam) lane = l.points[0].value;
                if (home == 0) a = a && n80 == 1 && n40 == 0 && std::abs (lane - 0.2f) < 1.0e-4f; else b = b && n80 == 0 && n40 == 32 && std::abs (lane - 0.9f) < 1.0e-4f;
            }
        line ("during the transition the song keeps the tempo of the deck it leaves", a && b);
    }
    {
        // a long note of deck A on a track that deck B does not use: it sounds through the transition and is let go at its end
        auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 32, 2); s.bpm = 240.0f; s.hqSound = false;
        Instrument in = defaultSynth (0); in.wave = Instrument::Sine; in.attack = 0; in.sustain = 1; in.release = 0.02f; in.gain = 0.5f; s.instruments[0] = in;
        s.patterns[0].at (0, 0) = { 48, 0, kNone, 0, 0 }; s.patterns.emplace_back (32); s.order = { 0, 0, 0, 0 }; s.orderB = { 1, 1, 1, 1 };
        const auto loud = [] (const std::vector<float>& v, size_t from) { double e = 0; for (size_t i = from; i < v.size(); ++i) e += v[i] * v[i]; return std::sqrt (e / (double) juce::jmax ((size_t) 1, v.size() - from)); };
        DeckRun d (s); d.e->play (0, 0); d.run (4); d.e->deckFade (1.0f, 0); d.run (13); const double in1 = loud (d.audio, 2000);
        d.run (2); d.audio.clear(); d.run (12); const double after = loud (d.audio, 0);
        line ("a long note of the deck that leaves is let go", in1 > 0.05 && after < 1.0e-4, num (in1) + " -> " + num (after, 6));
        // deck B holds a long note here as well: it is heard when it begins
        s.patterns[1].at (0, 0) = { 48, 0, kNone, 0, 0 };
        DeckRun e (s); e.e->play (0, 0); e.run (4); e.e->deckFade (1.0f, 0); e.run (14); e.audio.clear(); e.run (12);
        line ("the same note held by both decks goes on", loud (e.audio, 0) > 0.05, num (loud (e.audio, 0)));
    }
    {
        // audio clips: the clip of A fades out, the one of B comes in where it would be by now
        auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 64, 2); s.bpm = 120.0f; s.hqSound = false; s.tracks[0].vol = 0.8f;
        s.patterns[0].at (0, 0) = Cell {}; s.patterns.emplace_back (64); s.order = { 0 }; s.orderB = { 1 };
        juce::AudioBuffer<float> up (1, 44100 * 8), flat (1, 44100 * 8);
        for (int i = 0; i < up.getNumSamples(); ++i) { up.setSample (0, i, (float) i / (float) up.getNumSamples()); flat.setSample (0, i, -0.5f); }
        AudioClip ka; ka.src = ClipAudio::make ("flat", flat, 44100.0); ka.track = 1; ka.row = 0; ka.length = 8.0; AudioClip kb = ka; kb.src = ClipAudio::make ("ramp", up, 44100.0);
        s.patterns[0].clips.push_back (ka); s.patterns[1].clips.push_back (kb);
        DeckRun d (s); d.e->play (0, 0); d.run (8); const float a0 = d.audio[d.audio.size() - 100];
        d.e->deckFade (1.0f, 0); d.run (24);
        const double t = (double) (d.audio.size() - 100) / 44100.0; const float got = d.audio[d.audio.size() - 100], want = (float) (t / 8.0) * (a0 / -0.5f);
        line ("an audio clip of deck B comes in where it would be by now", a0 < -0.1f && std::abs (got - want) < 0.02f, num (got, 4) + ", expected " + num (want, 4));
        d.e->deckFade (0.0f, 0); d.run (16);
        line ("and the one of deck A comes back", std::abs (d.audio.back() - a0) < 0.01f, num (d.audio.back(), 4));
    }
    {
        // the performance grid: from a pad to a deck and back
        auto sp = std::make_unique<Song>(); Song& s = *sp; decksSong (s, 16);
        DeckRun d (s); d.watch (0); d.e->liveQuant = 2; d.e->playLive (2); d.run (5); d.e->playDeck (1); auto v = d.run (24); int at = -1;
        for (size_t i = 0; i < v.size() && at < 0; ++i) if (! v[i].notes.empty() && v[i].notes[0] >= 80) at = (int) i;
        line ("from a pad to deck B at the next bar", at == 11 && ! d.e->isLive() && d.e->getDeckNow() == 1.0f, "after " + juce::String (at) + " rows");
        d.e->stop(); d.e->playDeck (0); v = d.run (3);
        line ("a deck key starts the song", d.e->isPlaying() && v.back().notes == std::vector<int> { 30 });
    }
    {
        // Loop song off: the arrangement ends, but not when the other deck is about to take over
        auto sp = std::make_unique<Song>(); Song& s = *sp; decksSong (s, 16); s.order = { 0, 1 };
        DeckRun d (s); d.e->endOnWrap = true; d.e->play (0, 0); const auto n = d.run (80).size();
        DeckRun c (s); c.e->endOnWrap = true; c.e->play (0, 0); c.run (20); c.e->deckFade (1.0f, 2); const auto m = c.run (40).size();
        line ("with Loop song off the arrangement ends", n == 32 && ! d.e->isPlaying(), juce::String ((int) n));
        line ("but not while a transition is on its way", m == 40, juce::String ((int) m));
    }
    {
        // the Song map: two rows of blocks
        auto sp = std::make_unique<Song>(); Song& s = *sp; decksSong (s, 16); s.orderB.clear();
        auto ep = std::make_unique<Engine> (s); ep->setLive (true);
        SongMap sm (s, *ep); sm.setSize (1040, 660); int changes = 0; sm.onChanged = [&] { ++changes; };
        sm.makeDeckB (true); const bool copy = s.orderB == s.order;
        sm.dropBlock (0, 2, 1, 0); const bool copied = s.orderB == std::vector<int> { 2, 0, 1, 2, 3 } && s.order.size() == 4;
        sm.dropBlock (1, 0, 1, 3); const bool moved = s.orderB == std::vector<int> { 0, 1, 2, 2, 3 };
        line ("the Song map makes deck B, copies a block to it and moves one in it", copy && copied && moved && changes == 3);
        int bx = -1, by = -1;
        for (int y = 100; y < 300 && bx < 0; y += 4) for (int x = 120; x < 1000; x += 10) if (const auto h = sm.testBlockAt (x, y); h.first == 1 && h.second == 2) { bx = x; by = y; break; }
        workClick (sm, { bx, by });
        line ("a click on a block of deck B sets where it goes on", ep->getDeckCue (1) == 2, juce::String (bx) + ", " + juce::String (by));
        SongHistory h; h.reset (s); const auto o = s.orderB; s.orderB = { 1 }; for (int i = 0; i < 8; ++i) h.poll (s); const bool went = h.restore (s, 0);
        line ("the edit history brings deck B back", went && s.orderB == o);
    }
    return log;
}
} // namespace tk
