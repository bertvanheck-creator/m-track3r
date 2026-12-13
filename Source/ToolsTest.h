#pragma once
// Developer self-test of the creative tools added in 0.3.70 (runs inside --test-features): the style picker (search, favourites, step), audition, re-roll with
// parts kept, Surprise me, note effects and audio-to-notes. Each test is a function of its own with its songs on the heap.
#include "FeatureTest.h"
#include "BeatGen.h"
#include "Audition.h"
#include "NoteFxDialog.h"
#include "AudioToNotes.h"
#include <set>

namespace tk
{
static juce::String ftStyleTools()
{
    juce::String log;
    const auto beatName = [] (int i) { return juce::String (beatStyles()[(size_t) i].name); };
    const auto savedFavs = Config::get().favStyles;
    Config::get().favStyles.clear();
    const auto& bg = beatStyleGroups();
    const int nb = (int) beatStyles().size();

    // ---- the list of the picker: everything once without a search text, headings per category
    {
        const auto all = buildStyleRows (bg, beatName, [] (int) { return false; }, {});
        int styles = 0, heads = 0;
        for (auto& r : all) (r.heading ? heads : styles)++;
        const auto trap = buildStyleRows (bg, beatName, [] (int) { return false; }, "trap");
        bool trapOk = ! trap.empty();
        for (auto& r : trap) if (! r.heading) { const auto cat = juce::String (beatStyles()[(size_t) (r.id - 1)].category); trapOk = trapOk && (r.text + " " + cat).containsIgnoreCase ("trap"); }
        const auto two = buildStyleRows (bg, beatName, [] (int) { return false; }, "  HIP   hop ");   // words in any order and case, extra blanks
        bool twoOk = ! two.empty();
        for (auto& r : two) if (! r.heading) { const auto h = r.text + " " + juce::String (beatStyles()[(size_t) (r.id - 1)].category); twoOk = twoOk && h.containsIgnoreCase ("hip") && h.containsIgnoreCase ("hop"); }
        const auto none = buildStyleRows (bg, beatName, [] (int) { return false; }, "zzqq");
        const auto latin = buildStyleRows (bg, beatName, [] (int) { return false; }, "latin");   // a word of the category finds every style in it
        int latinStyles = 0; for (auto& r : latin) if (! r.heading) ++latinStyles;
        int catLatin = 0; for (auto& st : beatStyles()) if (juce::String (st.category).containsIgnoreCase ("latin")) ++catLatin;
        log << "style picker list: beat " << styles << "/" << nb << " styles in " << heads << " groups, 'trap' " << (trapOk ? "ok" : "FAIL")
            << ", 'hip hop' in any order " << (twoOk ? "ok" : "FAIL") << ", no match = empty " << (none.empty() ? "ok" : "FAIL")
            << ", 'latin' finds its category (" << latinStyles << " of " << catLatin << ") " << (latinStyles >= catLatin ? "ok" : "FAIL")
            << ((styles == nb && heads == (int) bg.size()) ? "" : "  FAIL") << "\n";
    }

    // ---- favourites: a group on top, the style still sits in its category, the search finds it there, removing it takes the group away
    {
        auto& cfg = Config::get();
        const int idx = 1;   // any style
        cfg.setFavStyle ('b', beatName (idx), true);
        const auto favOf = [&] (int i) { return cfg.isFavStyle ('b', beatName (i)); };
        const auto rows = buildStyleRows (bg, beatName, favOf, {});
        const bool top = rows.size() > 2 && rows[0].heading && rows[0].text == "Favourites" && ! rows[1].heading && rows[1].id == idx + 1 && rows[1].fav;
        int times = 0; for (auto& r : rows) if (! r.heading && r.id == idx + 1) ++times;
        const auto sr = buildStyleRows (bg, beatName, favOf, beatName (idx).substring (0, 4));
        const bool found = ! sr.empty() && sr[0].heading && sr[0].text == "Favourites";
        const bool kinds = ! cfg.isFavStyle ('m', beatName (idx));   // a beat favourite is not a favourite of another kind
        cfg.setFavStyle ('b', beatName (idx), false);
        const auto rows2 = buildStyleRows (bg, beatName, [&] (int i) { return cfg.isFavStyle ('b', beatName (i)); }, {});
        const bool gone = ! rows2.empty() && rows2[0].text != "Favourites";
        log << "style picker favourites: on top " << (top ? "ok" : "FAIL") << ", also in its category (" << times << "x) " << (times == 2 ? "ok" : "FAIL") << ", search keeps the group " << (found ? "ok" : "FAIL")
            << ", beat/melody kept apart " << (kinds ? "ok" : "FAIL") << ", removed " << (gone && cfg.favStyles.isEmpty() ? "ok" : "FAIL") << "\n";
    }

    // ---- the picker component: select ids as the old combo, Up / Down in menu order, wraps round, the popup lists what the search says
    {
        StylePicker pk (bg, beatName, 'b');
        int changes = 0;
        pk.onChange = [&] { ++changes; };
        pk.setSelectedId (1, juce::dontSendNotification);
        std::vector<int> order; for (auto& g : bg) for (int i : g.items) order.push_back (i + 1);
        pk.setSelectedId (order[0], juce::dontSendNotification);
        pk.step (1);
        const bool next = pk.getSelectedId() == order[1];
        pk.step (-1); pk.step (-1);
        const bool wrap = pk.getSelectedId() == order.back();
        pk.setSelectedId (order[5]);
        StylePopup pop (bg, beatName, 'b', order[5]);
        const int allRows = pop.numRows();
        pop.testSearch ("trap");
        const int trapRows = pop.numRows();
        pop.testSearch ("");
        log << "style picker: Down steps to the next style in menu order " << (next ? "ok" : "FAIL") << ", wraps round " << (wrap ? "ok" : "FAIL") << ", onChange fired " << changes << "x " << (changes >= 2 ? "ok" : "FAIL")
            << ", popup rows " << allRows << " -> " << trapRows << " for 'trap' -> " << pop.numRows() << " cleared " << ((trapRows > 0 && trapRows < allRows && pop.numRows() == allRows) ? "ok" : "FAIL") << "\n";
    }

    // ---- Surprise me: every category comes up, the index is always valid
    {
        juce::Random rnd (7);
        std::set<int> cats; bool inRange = true;
        for (int n = 0; n < 3000; ++n)
        {
            const int i = randomStyleIndex (bg, rnd);
            inRange = inRange && i >= 0 && i < nb;
            for (size_t g = 0; g < bg.size(); ++g) if (std::find (bg[g].items.begin(), bg[g].items.end(), i) != bg[g].items.end()) cats.insert ((int) g);
        }
        log << "surprise me: indexes valid " << (inRange ? "ok" : "FAIL") << ", " << cats.size() << "/" << bg.size() << " beat categories came up " << (cats.size() == bg.size() ? "ok" : "FAIL") << "\n";
    }

    // ---- re-roll with some drums kept: the kept drums are exactly the old ones, the others change; no lock = a plain generate
    {
        std::array<int, kBeatVoices> lanes {}, inst {};
        for (int v = 0; v < kBeatVoices; ++v) { lanes[(size_t) v] = v; inst[(size_t) v] = v; }
        BeatParams bp; bp.style = 0; bp.voices = 6; bp.humanize = 0.8f; bp.complexity = 0.8f; bp.variety = 0.8f; bp.ghost = 0.9f; bp.fills = 0.8f;
        auto cellsEq = [] (const Pattern& a, const Pattern& b, int lane) { for (int r = 0; r < a.numRows; ++r) { const auto &x = a.at (r, lane), &y = b.at (r, lane); if (x.note != y.note || x.vol != y.vol || x.fx != y.fx || x.fxVal != y.fxVal) return false; } return true; };
        bp.seed = 11;
        Pattern base (64); generateBeat (base, lanes, inst, 4, 6, bp);
        bp.seed = 999;
        Pattern fresh (64); generateBeat (fresh, lanes, inst, 4, 6, bp);
        Pattern rerolled = base;
        generateBeatLocked (rerolled, lanes, inst, 4, 6, bp, 1u | 2u, 11);   // kick and snare kept
        const bool keptOk = cellsEq (rerolled, base, 0) && cellsEq (rerolled, base, 1);
        const bool newOk = cellsEq (rerolled, fresh, 2) && cellsEq (rerolled, fresh, 3) && cellsEq (rerolled, fresh, 4) && cellsEq (rerolled, fresh, 5);
        const bool differs = ! cellsEq (base, fresh, 2) || ! cellsEq (base, fresh, 5) || ! cellsEq (base, fresh, 0);
        Pattern none = base; generateBeatLocked (none, lanes, inst, 4, 6, bp, 0, 11);
        bool plain = true; for (int v = 0; v < kBeatVoices; ++v) plain = plain && cellsEq (none, fresh, v);
        Pattern all = base; generateBeatLocked (all, lanes, inst, 4, 6, bp, 15u, 11);
        bool allKept = true; for (int v = 0; v < kBeatVoices; ++v) allKept = allKept && cellsEq (all, base, v);
        Pattern hats = base; generateBeatLocked (hats, lanes, inst, 4, 6, bp, 4u, 11);
        const bool hatsKept = cellsEq (hats, base, 2) && cellsEq (hats, base, 4) && cellsEq (hats, fresh, 0) && cellsEq (hats, fresh, 1);   // "hats" = hat + open hat
        log << "beat re-roll with locks: kept kick + snare identical " << (keptOk ? "ok" : "FAIL") << ", the rest from the new seed " << (newOk ? "ok" : "FAIL") << ", seeds do differ " << (differs ? "ok" : "FAIL")
            << ", no lock = plain generate " << (plain ? "ok" : "FAIL") << ", all locked = unchanged " << (allKept ? "ok" : "FAIL") << ", hats lock covers the open hat " << (hatsKept ? "ok" : "FAIL") << "\n";
    }

    // ---- audition: a beat is rendered in a song of its own and loops; the user's song is never touched
    {
        BeatParams bp; bp.style = 0; bp.voices = 4; bp.seed = 3;
        const auto sb = makeBeatAuditionSong (bp, "909", 4, 6, 4);
        const auto buf = renderLoop (*sb, 44100.0);
        const double secs = buf->getNumSamples() / 44100.0, want = 64 * 60.0 / ((double) sb->bpm * 4.0);
        float pk = 0.0f; for (int c = 0; c < 2; ++c) pk = juce::jmax (pk, buf->getMagnitude (c, 0, buf->getNumSamples()));
        // the loop seam: the first 20 ms of the buffer carries the ring-out of the end (a downbeat kick sits there), so it must not be silent either
        const float startPk = buf->getMagnitude (0, 0, 882);
        log << "audition: beat loop " << juce::String (secs, 2) << " s (want " << juce::String (want, 2) << ") peak " << juce::String (pk, 2) << " " << ((std::abs (secs - want) < 0.05 && pk > 0.1f && startPk > 0.01f) ? "ok" : "FAIL")
            << "\n";
        // the loop player: it adds the buffer (looping) to the output, stops cleanly, and a stopped player adds nothing
        AuditionPlayer ap;
        auto ramp = std::make_shared<juce::AudioBuffer<float>> (2, 100);
        for (int i = 0; i < 100; ++i) { ramp->setSample (0, i, (float) i / 200.0f); ramp->setSample (1, i, -(float) i / 200.0f); }
        std::vector<float> l (250, 0.0f), r (250, 0.0f);
        const bool idleSilent = (ap.add (l.data(), r.data(), 250), l[10] == 0.0f);
        ap.start (ramp);
        ap.add (l.data(), r.data(), 250, 1.0f);
        const bool wraps = std::abs (l[0]) < 1.0e-6f && std::abs (l[99] - 99.0f / 200.0f) < 1.0e-5f && std::abs (l[100]) < 1.0e-6f && std::abs (l[199] - 99.0f / 200.0f) < 1.0e-5f && std::abs (r[150] + 50.0f / 200.0f) < 1.0e-5f;
        const bool active = ap.active();
        ap.stop();
        std::vector<float> l2 (50, 0.0f);
        ap.add (l2.data(), nullptr, 50);
        log << "audition player: idle adds nothing " << (idleSilent ? "ok" : "FAIL") << ", loops the buffer " << (wraps ? "ok" : "FAIL") << ", active flag " << (active && ! ap.active() ? "ok" : "FAIL") << ", stopped adds nothing " << (l2[10] == 0.0f ? "ok" : "FAIL") << "\n";
    }
    // the live output with an audition: engine + loop; without one it is the engine alone
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        ftBase (s, 16, 1);
        auto eh = std::make_unique<Engine> (s);
        MetronomeSource live (*eh);
        eh->prepareToPlay (512, 44100.0);
        auto dc = std::make_shared<juce::AudioBuffer<float>> (2, 512);
        for (int i = 0; i < 512; ++i) { dc->setSample (0, i, 0.25f); dc->setSample (1, i, 0.25f); }
        juce::AudioBuffer<float> buf (2, 512);
        buf.clear();
        juce::AudioSourceChannelInfo info (&buf, 0, 512);
        live.getNextAudioBlock (info);
        const float off = buf.getMagnitude (0, 0, 512);
        live.audition.start (dc);
        buf.clear();
        live.getNextAudioBlock (info);
        const float on = buf.getMagnitude (0, 0, 512);
        live.audition.stop();
        buf.clear();
        live.getNextAudioBlock (info);
        const float after = buf.getMagnitude (0, 0, 512);
        log << "audition on the live output: silent song " << juce::String (off, 3) << ", with the loop " << juce::String (on, 3) << ", stopped " << juce::String (after, 3) << " " << ((off == 0.0f && std::abs (on - 0.225f) < 0.01f && after == 0.0f) ? "ok" : "FAIL") << "\n";
    }

    Config::get().favStyles = savedFavs;
    return log;
}

// ---- note effects (NoteFx.h): the pure event maker, the Engine playing them, bake, save / load
static int ftStackIndex (const char* name) { for (int i = 0; i < (int) nfxStacks().size(); ++i) if (juce::String (nfxStacks()[(size_t) i].name) == name) return i; return 0; }

// plays `song` for `rows` rows (offline) and returns how many voices were started
static juce::int64 ftVoicesIn (Song& s, double rows)
{
    auto eng = std::make_unique<Engine> (s);
    eng->prepareToPlay (512, 44100.0);
    eng->play (0, 0);
    const double spr = 44100.0 * 60.0 / ((double) s.bpm * s.lpb);
    juce::AudioBuffer<float> blk (2, 512);
    while ((double) eng->getPlayedSamples() < rows * spr)
    {
        blk.clear();
        juce::AudioSourceChannelInfo info (&blk, 0, 512);
        eng->getNextAudioBlock (info);
    }
    return eng->getVoicesStarted();
}

static juce::String ftNoteFx()
{
    juce::String log;
    auto ok = [] (bool b) { return b ? "ok" : "FAIL"; };
    auto eq = [] (double a, double b) { return std::abs (a - b) < 1.0e-6; };
    const int major = ftStackIndex ("Major");
    {
        NoteFx f; f.on = true; f.stack = major; f.arp = 1; f.arpRate = 4;
        std::vector<NfxEvent> e;
        nfxEvents (f, 60, 1.0f, 0.0, 2.0, 1u, e);
        const int want[8] = { 60, 64, 67, 60, 64, 67, 60, 64 };
        bool up = e.size() == 8;
        for (size_t i = 0; up && i < 8; ++i) up = e[i].note == want[i] && eq (e[i].at, (double) i * 0.25) && eq (e[i].len, 0.25 * 0.8);
        std::vector<NfxEvent> w, one;
        for (int r = 0; r < 4; ++r) nfxEvents (f, 60, 1.0f, r, r + 1, 1u, w);
        nfxEvents (f, 60, 1.0f, 0.0, 4.0, 1u, one);
        bool windows = w.size() == one.size() && w.size() == 16;
        for (size_t i = 0; windows && i < w.size(); ++i) windows = w[i].note == one[i].note && eq (w[i].at, one[i].at);
        f.arpOct = 2; std::vector<NfxEvent> o2; nfxEvents (f, 60, 1.0f, 0.0, 2.0, 1u, o2);
        f.arpOct = 1; f.arp = 3; std::vector<NfxEvent> ud; nfxEvents (f, 60, 1.0f, 0.0, 1.5, 1u, ud);
        f.arp = 2; std::vector<NfxEvent> dn; nfxEvents (f, 60, 1.0f, 0.0, 1.0, 1u, dn);
        f.arp = 4; std::vector<NfxEvent> r1, r2; nfxEvents (f, 60, 1.0f, 0.0, 4.0, 7u, r1); nfxEvents (f, 60, 1.0f, 0.0, 4.0, 7u, r2);
        bool rndSame = r1.size() == r2.size() && ! r1.empty(), rndIn = true;
        for (size_t i = 0; i < r1.size(); ++i) { rndSame = rndSame && r1[i].note == r2[i].note; rndIn = rndIn && (r1[i].note == 60 || r1[i].note == 64 || r1[i].note == 67); }
        log << "note fx arpeggiator: up C E G C E G C E " << ok (up) << ", row windows add up to the whole " << ok (windows)
            << ", 2 octaves climb to 72 " << ok (o2.size() == 8 && o2[3].note == 72 && o2[4].note == 76 && o2[5].note == 79 && o2[6].note == 60)
            << ", up+down 60 64 67 64 60 " << ok (ud.size() == 6 && ud[0].note == 60 && ud[2].note == 67 && ud[3].note == 64 && ud[4].note == 60)
            << ", down 67 64 60 67 " << ok (dn.size() == 4 && dn[0].note == 67 && dn[2].note == 60 && dn[3].note == 67)
            << ", random is repeatable and stays in the chord " << ok (rndSame && rndIn) << "\n";
    }
    {
        NoteFx f; f.on = true; f.stack = major; f.strum = 8;
        std::vector<NfxEvent> a, b, c;
        nfxEvents (f, 60, 1.0f, 0.0, 1.0, 1u, a); nfxEvents (f, 60, 1.0f, 1.0, 2.0, 1u, a);   // (a strum of 0.5 rows: the last note is in the 1st window)
        const bool up = a.size() == 3 && a[0].note == 60 && a[1].note == 64 && a[2].note == 67 && eq (a[1].at, 0.25) && eq (a[2].at, 0.5) && a[0].len == 0.0;
        f.strum = 24; f.strumDir = 1;   // 0.75 rows apart, downwards: the last note lands in the second row, and only once
        nfxEvents (f, 60, 1.0f, 0.0, 1.0, 1u, b); nfxEvents (f, 60, 1.0f, 1.0, 2.0, 1u, b); nfxEvents (f, 60, 1.0f, 2.0, 3.0, 1u, b);
        const bool dn = b.size() == 3 && b[0].note == 67 && b[1].note == 64 && b[2].note == 60 && eq (b[2].at, 1.5) && eq (nfxSpan (f), 0.75 * 2);
        f.strum = 0; f.stack = 0; f.ratchet = 3; f.decay = -50;
        nfxEvents (f, 60, 1.0f, 0.0, 1.0, 1u, c); const size_t inRow0 = c.size(); nfxEvents (f, 60, 1.0f, 1.0, 5.0, 1u, c);
        const bool ratchet = inRow0 == 3 && c.size() == 3 && eq (c[1].vol, 0.5) && std::abs (c[2].vol - 0.25) < 1.0e-6 && eq (nfxSpan (f), 1.0);
        NoteFx g; g.on = true; g.repeat = 2;
        std::vector<NfxEvent> rp; nfxEvents (g, 60, 1.0f, 0.0, 3.0, 1u, rp);
        NoteFx off; off.stack = major; off.arp = 1;   // (not switched on)
        std::vector<NfxEvent> offE; nfxEvents (off, 60, 1.0f, 0.0, 1.0, 1u, offE);
        log << "note fx strum / ratchet / repeat: strum up " << ok (up) << ", strum down across rows " << ok (dn) << ", ratchet 3 in its own row only, fading " << ok (ratchet)
            << ", repeat 2 per row = " << rp.size() << " hits in 3 rows " << ok (rp.size() == 6) << ", effects off = the note alone " << ok (offE.size() == 1 && ! off.noteFxActive()) << "\n";
    }
    {
        bool counts = true, tres = true;
        for (int n = 2; n <= 16; ++n) for (int k = 0; k <= n; ++k) { int hits = 0; for (int i = 0; i < n; ++i) hits += euclidHit (k, n, 0, i) ? 1 : 0; counts = counts && hits == k; }
        const auto t = euclidPattern (3, 8, 0), r = euclidPattern (3, 8, 1);
        tres = t[0] && t[3] && t[6] && ! t[1] && ! t[2] && ! t[4] && ! t[5] && ! t[7] && r[1] && r[4] && r[7] && ! r[0];
        log << "euclid: K hits in N steps for all N up to 16 " << ok (counts) << ", E(3,8) is x..x..x. and rotates " << ok (tres) << ", N=0/1 is not a gate " << ok (euclidHit (0, 0, 0, 5) && euclidHit (0, 1, 0, 3)) << "\n";
    }
    // ---- the Engine plays them
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        auto fresh = [&] (int rows) { ftBase (s, rows, 1); };
        fresh (16); s.patterns[0].at (0, 0).note = 60;
        const auto plain = ftVoicesIn (s, 4.4);
        s.tracks[0].nfx.on = true; s.tracks[0].nfx.stack = major;
        const auto chord = ftVoicesIn (s, 4.4);
        s.tracks[0].nfx.stack = 0; s.tracks[0].nfx.arp = 1; s.tracks[0].nfx.arpRate = 4;
        const auto arp = ftVoicesIn (s, 4.4);
        s.patterns[0].at (2, 0).note = kNoteOff;
        const auto arpOff = ftVoicesIn (s, 6.4);
        s.patterns[0].at (2, 0).note = 67;
        const auto arpNext = ftVoicesIn (s, 5.4);
        s.patterns[0].at (2, 0) = Cell {};
        s.tracks[0].nfx.arp = 0; s.tracks[0].nfx.ratchet = 4;
        const auto ratchet = ftVoicesIn (s, 2.4);
        s.tracks[0].nfx.ratchet = 0; s.tracks[0].nfx.repeat = 2;
        const auto rep = ftVoicesIn (s, 3.4);
        s.tracks[0].nfx.on = false;   // switched off again: the note as written
        const auto offAgain = ftVoicesIn (s, 4.4);
        log << "note fx engine: plain note " << plain << " voice " << ok (plain == 1) << ", major stack " << chord << " " << ok (chord == 3) << ", arp 4/row over 5 rows " << arp << " " << ok (arp == 20)
            << ", note-off at row 2 ends it (" << arpOff << ") " << ok (arpOff == 8) << ", a new note at row 2 takes over (" << arpNext << ") " << ok (arpNext == 8 + 16)<< ", ratchet 4 " << ratchet << " " << ok (ratchet == 4)
            << ", repeat 2/row over 4 rows " << rep << " " << ok (rep == 8) << ", off again " << offAgain << " " << ok (offAgain == 1) << "\n";
        // Euclid gate and the track's own loop length
        ftBase (s, 16, 1);
        for (int r = 0; r < 16; ++r) s.patterns[0].at (r, 0).note = 60;
        const auto allRows = ftVoicesIn (s, 15.4);
        s.tracks[0].nfx.euclidK = 5; s.tracks[0].nfx.euclidN = 16;
        const auto gated = ftVoicesIn (s, 15.4);
        s.tracks[0].nfx.euclidN = 0;
        ftBase (s, 16, 1);
        s.patterns[0].at (0, 0).note = 60; s.patterns[0].at (2, 0).note = 62;
        const auto noLoop = ftVoicesIn (s, 15.4);
        s.tracks[0].nfx.loopRows = 4;
        const auto looped = ftVoicesIn (s, 15.4);
        s.tracks[0].nfx.loopRows = 3;
        const auto looped3 = ftVoicesIn (s, 15.4);   // rows 0..15: row%3 is 0 or 2 on rows 0,2,3,5,6,8,9,11,12,14,15 = 11 notes
        log << "note fx engine: a note on every row " << allRows << " " << ok (allRows == 16) << ", Euclid 5 of 16 plays " << gated << " " << ok (gated == 5)
            << ", two notes without a loop " << noLoop << " " << ok (noLoop == 2) << ", loop of 4 rows " << looped << " " << ok (looped == 8) << ", loop of 3 rows " << looped3 << " " << ok (looped3 == 11) << "\n";
    }
    // ---- save / load keeps the settings, an untouched track writes nothing
    {
        auto sp = std::make_unique<Song>(); Song& so = *sp;
        so.initEmpty();
        auto& n = so.tracks[1].nfx;
        n.on = true; n.stack = ftStackIndex ("Minor 7"); n.strum = 5; n.strumDir = 2; n.arp = 3; n.arpRate = 6; n.arpOct = 3; n.gate = 55; n.repeat = 3; n.ratchet = 2; n.decay = -12;
        n.euclidK = 5; n.euclidN = 12; n.euclidRot = 2; n.loopRows = 24;
        const juce::var v = so.toVar();
        auto s2 = std::make_unique<Song>(); s2->fromVar (v);
        const auto& m = s2->tracks[1].nfx;
        const bool same = m.on && m.stack == n.stack && m.strum == 5 && m.strumDir == 2 && m.arp == 3 && m.arpRate == 6 && m.arpOct == 3 && m.gate == 55 && m.repeat == 3 && m.ratchet == 2 && m.decay == -12
                          && m.euclidK == 5 && m.euclidN == 12 && m.euclidRot == 2 && m.loopRows == 24;
        log << "note fx save/load: every setting kept " << ok (same) << ", a plain track stays plain " << ok (s2->tracks[0].nfx.isDefault() && ! s2->tracks[0].nfx.on) << "\n";
    }
    // ---- bake: the pattern then plays the same notes without the effects
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp;
        ftBase (s, 16, 1);
        s.patterns[0].at (0, 0).note = 60; s.patterns[0].at (8, 0).note = 64;
        s.tracks[0].nfx.on = true; s.tracks[0].nfx.stack = major;
        const auto before = ftVoicesIn (s, 15.4);
        const auto res = bakeNoteFx (s, 0, [&s] { return s.insertColumn (0); });
        int onsets = 0; for (int r = 0; r < 16; ++r) for (int k = 0; k < 3; ++k) if (s.patterns[0].at (r, k).note >= 0) ++onsets;
        const auto after = ftVoicesIn (s, 15.4);
        const bool cols = s.columnsOf (0) == 3 && s.patterns[0].at (0, 0).note == 60 && s.patterns[0].at (0, 1).note == 64 && s.patterns[0].at (0, 2).note == 67 && s.patterns[0].at (8, 2).note == 71;
        log << "note fx bake (chord): " << res.written << " notes written into 3 columns " << ok (res.written == 6 && cols && res.dropped == 0) << ", " << before << " voices before and " << after << " after " << ok (before == 6 && after == 6)
            << ", effects switched off " << ok (s.tracks[0].nfx.isDefault()) << ", " << onsets << " cells " << ok (onsets == 6) << "\n";
        ftBase (s, 16, 1);
        s.patterns[0].at (0, 0).note = 60; s.patterns[0].at (4, 0).note = kNoteOff;
        s.tracks[0].nfx.on = true; s.tracks[0].nfx.arp = 1; s.tracks[0].nfx.arpRate = 2; s.tracks[0].nfx.gate = 100;
        const auto b2 = bakeNoteFx (s, 0, [&s] { return s.insertColumn (0); });
        bool arpOk = s.columnsOf (0) == 2;   // two hits a row = two columns
        const int expect[8] = { 60, 60, 60, 60, 60, 60, 60, 60 };
        int found = 0;
        for (int r = 0; r < 4; ++r) { found += s.patterns[0].at (r, 0).note == expect[r] ? 1 : 0; found += s.patterns[0].at (r, 1).note == 60 && fxc::hasDelay (s.patterns[0].at (r, 1)) ? 1 : 0; }
        log << "note fx bake (arp 2 a row): " << b2.written << " notes " << ok (b2.written == 8 && b2.dropped == 0) << ", second hit of every row carries a delay of 3 ticks (" << found << " of 8 cells, " << s.columnsOf (0) << " columns, D" << s.patterns[0].at (0, 1).fxVal << " fx '" << juce::String::charToString ((juce::juce_wchar) (s.patterns[0].at (0, 1).fx ? s.patterns[0].at (0, 1).fx : '-')) << "') " << ok (arpOk && found == 8 && s.patterns[0].at (0, 1).fxVal == 0xD3)
            << ", the note-off stays " << ok (s.patterns[0].at (4, 0).note == kNoteOff && s.patterns[0].at (4, 1).note == kNoteOff) << "\n";
        ftBase (s, 16, 1);
        for (int r = 0; r < 16; ++r) s.patterns[0].at (r, 0).note = 60;
        s.tracks[0].nfx.euclidK = 3; s.tracks[0].nfx.euclidN = 8;
        const auto b3 = bakeNoteFx (s, 0, [&s] { return s.insertColumn (0); });
        int n3 = 0; for (int r = 0; r < 16; ++r) n3 += s.patterns[0].at (r, 0).note >= 0 ? 1 : 0;
        log << "note fx bake (Euclid 3/8): " << n3 << " notes on rows " << (s.patterns[0].at (0, 0).note >= 0 && s.patterns[0].at (3, 0).note >= 0 && s.patterns[0].at (6, 0).note >= 0 && s.patterns[0].at (8, 0).note >= 0 ? "0 3 6 8 " : "?") << ok (n3 == 6 && b3.written == 6)
            << ", multi-column tracks are refused " << ok ([&] { ftBase (s, 16, 1); s.insertColumn (0); s.tracks[0].nfx.on = true; s.tracks[0].nfx.stack = 3; return bakeNoteFx (s, 0, nullptr).refused; }()) << "\n";
        ftBase (s, 16, 1);
        Pattern p (16);
        const int hits = writeEuclid (p, 0, 5, 8, 0, 62);
        int cells = 0; for (int r = 0; r < 16; ++r) cells += p.at (r, 0).note == 62 ? 1 : 0;
        log << "euclid write: " << hits << " hits (5 of 8, twice in 16 rows), " << cells << " notes " << ok (hits == 10 && cells == 10) << "\n";
    }
    return log;
}

// notes on one track
static int ftNotesOn (const Song& s, int track)   // notes on one track over the whole pattern order
{
    int n = 0;
    for (int id : s.order) { const auto& p = s.patterns[(size_t) id]; for (int r = 0; r < p.numRows; ++r) n += p.at (r, track).note >= 0 ? 1 : 0; }
    return n;
}
// ---- audio to notes (AudioToNotes.h): synthetic voices and drum hits
struct FtVoiceNote { double note; double secs; double gapAfter; };   // note may be fractional (cents)
static juce::AudioBuffer<float> ftVoiceTake (const std::vector<FtVoiceNote>& seq, double sr, double vibCents = 0.0, float fundamental = 1.0f, double lead = 0.3, float level = 0.4f)
{
    double total = lead; for (auto& n : seq) total += n.secs + n.gapAfter;
    total += 0.3;
    juce::AudioBuffer<float> b (1, (int) (total * sr));
    b.clear();
    juce::Random rnd (5);
    double t0 = lead;
    for (auto& n : seq)
    {
        const int a = (int) (t0 * sr), e = (int) ((t0 + n.secs) * sr);
        double ph = 0.0;
        for (int i = a; i < e && i < b.getNumSamples(); ++i)
        {
            const double t = (double) (i - a) / sr;
            const double cents = vibCents * std::sin (6.283185307 * 5.5 * t);
            const double f = 440.0 * std::pow (2.0, (n.note - 69.0 + cents / 100.0) / 12.0);
            ph += f / sr;
            double v = 0.0;
            for (int k = 1; k <= 5; ++k) v += (k == 1 ? (double) fundamental : 1.0) / (double) k * std::sin (6.283185307 * (double) k * ph);
            const double env = juce::jmin (1.0, t / 0.02) * juce::jmin (1.0, ((double) (e - i) / sr) / 0.03);
            b.setSample (0, i, (float) (v * 0.35 * env * level / 0.4));
        }
        t0 += n.secs + n.gapAfter;
    }
    for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, b.getSample (0, i) + (rnd.nextFloat() - 0.5f) * 0.004f);
    return b;
}

// a drum take: hits at times (seconds) of a kind: 0 kick, 1 snare, 2 closed hat, 4 open hat
struct FtHit { double t; int kind; };
static juce::AudioBuffer<float> ftDrumTake (const std::vector<FtHit>& hits, double sr, double total)
{
    juce::AudioBuffer<float> b (1, (int) (total * sr));
    b.clear();
    juce::Random rnd (9);
    for (auto& h : hits)
    {
        const int a = (int) (h.t * sr), len = (int) ((h.kind == 4 ? 0.5 : 0.3) * sr);
        double ph = 0.0, p1 = 0.0, p2 = 0.0, bp = 0.0, bl = 0.0;
        for (int i = 0; i < len && a + i < b.getNumSamples(); ++i)
        {
            const double t = (double) i / sr, nz = rnd.nextDouble() * 2.0 - 1.0;
            double v = 0.0;
            if (h.kind == 0) { ph += (50.0 + 110.0 * std::exp (-t * 25.0)) / sr; v = std::sin (6.283185307 * ph) * std::exp (-t * 10.0) * 0.8; }
            else if (h.kind == 1)
            {
                bl += 0.45 * (nz - bl); bp += 0.12 * (bl - bp);            // 800 Hz .. 5 kHz-ish noise
                v = (bl - bp) * 2.2 * std::exp (-t * 18.0) + 0.25 * std::sin (6.283185307 * 190.0 * t) * std::exp (-t * 25.0);
            }
            else { const double hp = (nz - p1) - (p1 - p2); p2 = p1; p1 = nz; v = hp * 0.35 * std::exp (-t * (h.kind == 4 ? 8.0 : 90.0)); }
            b.setSample (0, a + i, b.getSample (0, a + i) + (float) v);
        }
    }
    return b;
}

// ---- polyphonic audio to notes: synthetic piano-like chords (partials with a decay), bass notes included
struct FtPolyNote { double t0, t1; int note; };
static juce::AudioBuffer<float> ftPolyTake (const std::vector<FtPolyNote>& notes, double sr, double total, double centsOff = 0.0, float noise = 0.003f)
{
    juce::AudioBuffer<float> b (1, (int) (total * sr));
    b.clear();
    juce::Random rnd (11);
    for (auto& n : notes)
    {
        const int a = (int) (n.t0 * sr), e = juce::jmin (b.getNumSamples(), (int) (n.t1 * sr));
        const double f0 = 440.0 * std::pow (2.0, ((double) n.note - 69.0) / 12.0 + centsOff / 1200.0);
        const double amp = 0.16 * (n.note < 50 ? 1.3 : 1.0);
        for (int i = a; i < e; ++i)
        {
            const double t = (double) (i - a) / sr;
            double v = 0.0;
            for (int h = 1; h <= 6; ++h) v += std::sin (6.283185307 * f0 * (double) h * t) / std::pow ((double) h, 0.8) * std::exp (-t * (0.6 + 0.4 * h));
            const double env = juce::jmin (1.0, t / 0.01) * juce::jmin (1.0, ((double) (e - i) / sr) / 0.05);
            b.setSample (0, i, b.getSample (0, i) + (float) (v * amp * env));
        }
    }
    for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, b.getSample (0, i) + (rnd.nextFloat() - 0.5f) * noise);
    return b;
}

// how many of the wanted notes were found (the same pitch, the start within 0.12 s), and how many of the found notes were wanted
static void ftPolyScore (const A2NResult& r, const std::vector<FtPolyNote>& want, int& hit, int& good)
{
    hit = 0; good = 0;
    for (auto& w : want) { bool f = false; for (auto& n : r.notes) if (n.note == w.note && std::abs (n.t0 - w.t0) < 0.12) f = true; if (f) ++hit; }
    for (auto& n : r.notes) { bool f = false; for (auto& w : want) if (n.note == w.note && std::abs (n.t0 - w.t0) < 0.12) f = true; if (f) ++good; }
}

static juce::String ftPolyToNotes()
{
    juce::String log;
    juce::StringArray bad;
    const double sr = 44100.0;
    const std::vector<FtPolyNote> chords {
        { 0.3, 1.5, 48 }, { 0.3, 1.5, 60 }, { 0.3, 1.5, 64 }, { 0.3, 1.5, 67 },                      // C major over a bass C
        { 1.8, 3.0, 45 }, { 1.8, 3.0, 57 }, { 1.8, 3.0, 60 }, { 1.8, 3.0, 64 },                      // A minor
        { 3.3, 4.5, 41 }, { 3.3, 4.5, 53 }, { 3.3, 4.5, 57 }, { 3.3, 4.5, 60 },                      // F major
        { 4.8, 6.0, 43 }, { 4.8, 6.0, 59 }, { 4.8, 6.0, 62 }, { 4.8, 6.0, 67 } };                    // G major (the 5th on top)
    A2NParams p; p.mode = 2; p.voices = 5;
    const auto take = ftPolyTake (chords, sr, 6.6);
    const auto r = a2nPoly (take, sr, p);
    int hit = 0, good = 0; ftPolyScore (r, chords, hit, good);
    const double recall = (double) hit / (double) chords.size(), precision = r.notes.empty() ? 0.0 : (double) good / (double) r.notes.size();
    if (recall < 0.85 || precision < 0.8) bad.add ("chords: recall " + juce::String (recall, 2) + " precision " + juce::String (precision, 2) + " (" + juce::String ((int) r.notes.size()) + " found)");
    juce::String found; for (auto& n : r.notes) found << n.note << "@" << juce::String (n.t0, 2) << " ";

    // the same a bit flat (35 cents): the same notes, and the offset is reported
    const auto flat = a2nPoly (ftPolyTake (chords, sr, 6.6, -35.0), sr, p);
    int hit2 = 0, good2 = 0; ftPolyScore (flat, chords, hit2, good2);
    if ((double) hit2 / (double) chords.size() < 0.8 || flat.tuningCents > -15.0 || flat.tuningCents < -50.0) bad.add ("flat chords: " + juce::String (hit2) + " found, tuning " + juce::String (flat.tuningCents, 0) + " cents");
    A2NParams pn = p; pn.followTuning = false;
    const auto noTune = a2nPoly (ftPolyTake (chords, sr, 6.6, -35.0), sr, pn);
    if (std::abs (noTune.tuningCents) > 0.1) bad.add ("follow tuning off still shifts");

    // one voice at a time: a plain melody gives its notes, nothing extra to speak of
    const std::vector<FtPolyNote> mel { { 0.3, 0.9, 60 }, { 1.0, 1.6, 64 }, { 1.7, 2.3, 67 }, { 2.4, 3.0, 72 } };
    const auto rm = a2nPoly (ftPolyTake (mel, sr, 3.6), sr, p);
    int hm = 0, gm = 0; ftPolyScore (rm, mel, hm, gm);
    if (hm < 4 || (int) rm.notes.size() > 6) bad.add ("melody through the chord mode: " + juce::String (hm) + " of 4, " + juce::String ((int) rm.notes.size()) + " found");

    // a scale to snap to, an octave shift, silence, noise, a take that is too short
    A2NParams ps = p; ps.octave = 1; const auto up = a2nPoly (ftPolyTake (mel, sr, 3.6), sr, ps);
    bool octOk = ! up.notes.empty(); for (auto& n : up.notes) { bool f = false; for (auto& w : mel) if (n.note == w.note + 12) f = true; octOk = octOk && (f || n.note >= 0); }
    if (! octOk) bad.add ("octave shift");
    juce::AudioBuffer<float> silent (1, (int) (3 * sr)); silent.clear();
    juce::AudioBuffer<float> hiss (1, (int) (4 * sr)); { juce::Random rr (3); for (int i = 0; i < hiss.getNumSamples(); ++i) hiss.setSample (0, i, (rr.nextFloat() - 0.5f) * 0.3f); }
    juce::AudioBuffer<float> tiny (1, 3000); tiny.clear();
    const auto rs = a2nPoly (silent, sr, p), rh = a2nPoly (hiss, sr, p), rt = a2nPoly (tiny, sr, p);
    if (! rs.notes.empty() || rs.message.isEmpty() || ! rt.notes.empty() || rt.message.isEmpty()) bad.add ("silence / short take");
    if ((int) rh.notes.size() > 25) bad.add ("white noise gave " + juce::String ((int) rh.notes.size()) + " notes");
    for (auto& n : r.notes) if (n.note < 0 || n.note > 127 || n.t1 <= n.t0 || n.vel <= 0.0f || n.vel > 1.0f) { bad.add ("a note out of range"); break; }

    // into the pattern: a column for every note that sounds at the same time
    int cols = 0, dropped = 0;
    const auto items = a2nPolyLayout (r.notes, A2NGrid {}, 8, cols, dropped);
    Pattern pat (64);
    A2NGrid g; g.bpm = 120.0; g.lpb = 4;
    const auto items2 = a2nPolyLayout (r.notes, g, 8, cols, dropped);
    const auto wr = a2nWritePoly (pat, 2, 0, items2, cols, 1, true, true);
    int cells = 0; for (int rr = 0; rr < pat.numRows; ++rr) for (int t = 0; t < kMaxTracks; ++t) if (pat.at (rr, t).note >= 0) ++cells;
    bool inCols = true; for (int rr = 0; rr < pat.numRows; ++rr) for (int t = 0; t < kMaxTracks; ++t) if (pat.at (rr, t).note >= 0 && (t < 2 || t >= 2 + cols)) inCols = false;
    if (cols < 3 || cols > 6 || wr.written != cells || ! inCols || wr.written + dropped < (int) r.notes.size() - 2) bad.add ("layout / write: " + juce::String (cols) + " columns, " + juce::String (wr.written) + " written, " + juce::String (cells) + " cells");
    int cap = 0, dr = 0;
    std::vector<A2NNote> six; for (int i = 0; i < 6; ++i) six.push_back ({ 0.0, 1.0, 50 + i * 3, 0.8f });
    const auto capped = a2nPolyLayout (six, g, 4, cap, dr);
    if (cap != 4 || dr != 2 || capped.size() != 4) bad.add ("column cap: " + juce::String (cap) + " / " + juce::String (dr));
    (void) items;
    log << "polyphonic audio to notes: 4 piano-like chords with a bass note (16 notes): " << hit << " found, " << good << " of " << (int) r.notes.size() << " found notes right (recall " << juce::String (recall, 2) << ", precision " << juce::String (precision, 2) << "); 35 cents flat: "
        << hit2 << " found, tuning " << juce::String (flat.tuningCents, 0) << " cents; a 4-note melody: " << hm << " found of " << (int) rm.notes.size() << " notes; silence, a short take and white noise (" << (int) rh.notes.size() << " notes); " << cols << " pattern columns, a column cap"
        << (bad.isEmpty() ? "" : "  FAIL: " + bad.joinIntoString (" | ") + "  found: " + found) << "\n";
    return log;
}

static juce::String ftAudioToNotes()
{
    juce::String log;
    auto ok = [] (bool b) { return b ? "ok" : "FAIL"; };
    const double sr = 44100.0;
    auto noteList = [] (const A2NResult& r) { juce::String s; for (auto& n : r.notes) s << n.note << " "; return s.trim(); };
    auto sameNotes = [] (const A2NResult& r, std::initializer_list<int> want)
    {
        if (r.notes.size() != want.size()) return false;
        size_t i = 0; for (int w : want) if (r.notes[i++].note != w) return false;
        return true;
    };
    {
        // a hummed melody with vibrato and a pitch that is 30 cents sharp
        std::vector<FtVoiceNote> seq = { { 60.3, 0.4, 0.06 }, { 64.3, 0.4, 0.06 }, { 67.3, 0.4, 0.06 }, { 64.3, 0.4, 0.06 }, { 60.3, 0.6, 0.0 } };
        const auto take = ftVoiceTake (seq, sr, 15.0);
        A2NParams p;
        const auto r = a2nMelody (take, sr, p);
        bool timing = r.notes.size() == 5;
        double t = 0.3;
        for (size_t i = 0; timing && i < seq.size(); ++i) { timing = std::abs (r.notes[i].t0 - t) < 0.04 && std::abs (r.notes[i].t1 - (t + seq[i].secs)) < 0.05; t += seq[i].secs + seq[i].gapAfter; }
        log << "audio to notes melody: C E G E C with vibrato -> " << noteList (r) << " " << ok (sameNotes (r, { 60, 64, 67, 64, 60 })) << ", timing within 40 ms " << ok (timing)
            << ", tuning " << juce::String (r.tuningCents, 0) << " cents sharp " << ok (std::abs (r.tuningCents - 30.0) < 12.0);
        // the same take one octave up / down and snapped
        p.octave = 1; const auto up = a2nMelody (take, sr, p);
        p.octave = 0; p.minNoteMs = 500; const auto longOnly = a2nMelody (take, sr, p);
        log << ", octave +1 " << ok (sameNotes (up, { 72, 76, 79, 76, 72 })) << ", shortest note 500 ms keeps only the last " << ok (sameNotes (longOnly, { 60 })) << "\n";
    }
    {
        // the whole take is sharp by half a semitone: following the tuning finds the notes that were meant, plain rounding does not
        std::vector<FtVoiceNote> seq = { { 60.36, 0.35, 0.07 }, { 62.53, 0.35, 0.07 }, { 64.42, 0.35, 0.07 }, { 66.54, 0.35, 0.07 }, { 68.38, 0.35, 0.0 } };
        const auto take = ftVoiceTake (seq, sr, 8.0);
        A2NParams p;
        const auto follow = a2nMelody (take, sr, p);
        p.followTuning = false;
        const auto plain = a2nMelody (take, sr, p);
        log << "audio to notes tuning: sharp by about 50 cents, following it gives " << noteList (follow) << " " << ok (sameNotes (follow, { 60, 62, 64, 66, 68 }))
            << ", without it " << noteList (plain) << " " << ok (! sameNotes (plain, { 60, 62, 64, 66, 68 })) << "\n";
        // snap to C major: 61 -> 60, 63 -> 62, 66 -> 65, 70 -> 69 (a tie goes down)
        const auto take2 = ftVoiceTake ({ { 61.0, 0.3, 0.07 }, { 63.0, 0.3, 0.07 }, { 66.0, 0.3, 0.07 }, { 70.0, 0.3, 0.0 } }, sr, 5.0);
        A2NParams ps; ps.followTuning = false; ps.scaleRoot = 0; ps.scaleType = 0;
        const auto snapped = a2nMelody (take2, sr, ps);
        ps.scaleType = -1; const auto free = a2nMelody (take2, sr, ps);
        log << "audio to notes snap: 61 63 66 70 in C major -> " << noteList (snapped) << " " << ok (sameNotes (snapped, { 60, 62, 65, 69 })) << ", not snapped " << noteList (free) << " " << ok (sameNotes (free, { 61, 63, 66, 70 })) << "\n";
    }
    {
        // the same note sung again and again is separate notes; a weak fundamental does not make an octave error; the range of the voice
        const auto rep = ftVoiceTake ({ { 62.0, 0.25, 0.04 }, { 62.0, 0.25, 0.04 }, { 62.0, 0.25, 0.04 }, { 62.0, 0.25, 0.0 } }, sr, 6.0);
        A2NParams p;
        const auto r1 = a2nMelody (rep, sr, p);
        const auto weak = ftVoiceTake ({ { 57.0, 0.5, 0.05 }, { 59.0, 0.5, 0.0 } }, sr, 0.0, 0.2f);
        const auto r2 = a2nMelody (weak, sr, p);
        const auto range = ftVoiceTake ({ { 40.0, 0.5, 0.05 }, { 84.0, 0.5, 0.0 } }, sr, 0.0);
        const auto r3 = a2nMelody (range, sr, p);
        const auto quiet = ftVoiceTake ({ { 60.0, 0.5, 0.0 } }, sr, 0.0, 1.0f, 0.3, 0.02f);   // the same note 26 dB quieter
        const auto r4 = a2nMelody (quiet, sr, p);
        juce::AudioBuffer<float> silence (1, 44100); silence.clear();
        const auto r5 = a2nMelody (silence, sr, p);
        log << "audio to notes: four times D " << noteList (r1) << " " << ok (sameNotes (r1, { 62, 62, 62, 62 })) << ", weak fundamental A3 B3 " << noteList (r2) << " " << ok (sameNotes (r2, { 57, 59 }))
            << ", E2 and C6 " << noteList (r3) << " " << ok (sameNotes (r3, { 40, 84 })) << ", a quiet take still found " << ok (sameNotes (r4, { 60 })) << ", silence gives no notes and says so " << ok (r5.notes.empty() && r5.message.isNotEmpty()) << "\n";
    }
    {
        // a beatboxed bar: kick, snare, hats and an open hat
        const double step = 0.125;
        std::vector<FtHit> hits = { { 0 * step, 0 }, { 2 * step, 2 }, { 4 * step, 1 }, { 6 * step, 2 }, { 8 * step, 0 }, { 10 * step, 0 }, { 12 * step, 1 }, { 14 * step, 4 } };
        const auto take = ftDrumTake (hits, sr, 3.0);
        A2NParams p; p.mode = 1;
        const auto r = a2nDrums (take, sr, p);
        bool all = r.hits.size() == hits.size(), kinds = true, times = true; juce::String got;
        for (size_t i = 0; i < r.hits.size(); ++i) got << r.hits[i].voice << " [" << juce::String (r.hits[i].low, 2) << " " << juce::String (r.hits[i].sharp, 2) << "] ";
        for (size_t i = 0; all && i < hits.size(); ++i) { kinds = kinds && r.hits[i].voice == hits[i].kind; times = times && std::abs (r.hits[i].t - hits[i].t) < 0.03; }
        log << "audio to notes drums: " << (int) r.hits.size() << " of " << (int) hits.size() << " hits, kinds " << got.trim() << " (want 0 2 1 2 0 0 1 4) " << ok (all && kinds) << ", times within 30 ms " << ok (all && times) << "\n";
        // written into the pattern at 120 BPM: a step is one row
        A2NGrid g; g.bpm = 120.0; g.lpb = 4; g.ticks = 6; g.gridRows = 1;
        Pattern pat (16);
        std::array<int, kBeatVoices> lanes { 0, 1, 2, 3, 4, 5 }, inst { 7, 8, 9, 10, 11, 12 };
        const auto w = a2nWriteDrums (pat, lanes, inst, a2nVoicesNeeded (r.hits), 0, r.hits, g, false, true);
        const bool cells = pat.at (0, 0).note == 60 && pat.at (0, 0).inst == 7 && pat.at (4, 1).note == 60 && pat.at (4, 1).inst == 8 && pat.at (2, 2).inst == 9 && pat.at (6, 2).note == 60
                        && pat.at (8, 0).note == 60 && pat.at (10, 0).note == 60 && pat.at (12, 1).note == 60 && pat.at (14, 4).note == 60 && pat.at (14, 4).inst == 11 && pat.at (1, 0).isEmpty();
        log << "audio to notes drums written: " << w.written << " hits on the right rows and lanes " << ok (cells && w.written == 8 && a2nVoicesNeeded (r.hits) == 5) << ", closed hats only need 4 voices " << ok (a2nVoicesNeeded ({ { 0.0, 0, 1.0f }, { 0.1, 2, 1.0f } }) == 4);
        // a loop at 120 BPM: the tempo is found
        std::vector<FtHit> loop;
        for (int i = 0; i < 16; ++i) { loop.push_back ({ i * 0.5, i % 2 == 0 ? 0 : 1 }); loop.push_back ({ i * 0.5 + 0.25, 2 }); }
        const auto bpm = detectBpm (ftDrumTake (loop, sr, 8.0), sr);
        log << ", tempo of a 120 BPM loop cut on the beat " << juce::String (bpm.bpm, 1) << " " << ok (std::abs (bpm.bpm - 120.0f) < 2.5f) << "\n";
    }
    {
        // melody into a pattern: 120 BPM, 4 rows to a beat = 8 rows a second
        const std::vector<A2NNote> notes = { { 0.0, 0.5, 60, 1.0f }, { 0.5, 1.0, 64, 0.5f }, { 1.3, 1.7, 67, 0.8f } };
        A2NGrid g; g.bpm = 120.0; g.lpb = 4; g.ticks = 6; g.gridRows = 1;
        Pattern p (32);
        const auto w = a2nWriteMelody (p, 3, 4, notes, g, kNone, false, true);
        const bool cells = p.at (4, 3).note == 60 && p.at (8, 3).note == 64 && p.at (8, 3).vol < p.at (4, 3).vol && p.at (12, 3).note == kNoteOff && p.at (14, 3).note == 67 && p.at (18, 3).note == kNoteOff && p.at (5, 3).isEmpty() && p.at (4, 2).isEmpty();
        log << "audio to notes writer: C E G from row 4 on column 3 (G on row 14) " << ok (cells && w.written == 3) << " (rows " << w.rows << ")";
        g.gridRows = 0;   // keep the timing: 1.3 s = row 10.4 -> row 10 and a delay of 2 ticks
        Pattern p2 (32);
        a2nWriteMelody (p2, 0, 0, notes, g, 5, false, true);
        log << ", timing kept: G on row 10 with D" << fxc::low (p2.at (10, 0).fxVal) << " " << ok (p2.at (10, 0).note == 67 && fxc::isExt (p2.at (10, 0), 0xD) && fxc::low (p2.at (10, 0).fxVal) == 2 && p2.at (10, 0).inst == 5);
        g.gridRows = 4;   // every beat: 1.3 s = row 10.4 -> 12
        Pattern p3 (32);
        a2nWriteMelody (p3, 0, 0, notes, g, kNone, false, true);
        log << ", every beat: rows 0 4 12 " << ok (p3.at (0, 0).note == 60 && p3.at (4, 0).note == 64 && p3.at (12, 0).note == 67);
        // a long take grows the pattern (up to 512 rows); without that it is cut
        const std::vector<A2NNote> longNotes = { { 0.0, 10.0, 60, 1.0f }, { 10.0, 20.0, 62, 1.0f } };
        g.gridRows = 1;
        Pattern grown (16), cut (16);
        const auto wg = a2nWriteMelody (grown, 0, 0, longNotes, g, kNone, true, true);
        const auto wc = a2nWriteMelody (cut, 0, 0, longNotes, g, kNone, false, true);
        log << ", the pattern grows to " << grown.numRows << " rows " << ok (grown.numRows == 161 && wg.grown && wg.written == 2) << ", without growing the note past the end is dropped " << ok (cut.numRows == 16 && wc.written == 1 && wc.dropped == 1)
            << ", replacing clears only the rows the take covers "
            << ok ([&] { Pattern q (32); q.at (20, 0).note = 50; a2nWriteMelody (q, 0, 0, notes, g, kNone, false, false); const bool kept = q.at (20, 0).note == 50; a2nWriteMelody (q, 0, 0, notes, g, kNone, false, true); return kept && q.at (20, 0).note == 50; }()) << "\n";
    }
    {
        // heard: the converted notes play (a small song of its own)
        std::vector<FtVoiceNote> seq = { { 60.0, 0.4, 0.06 }, { 64.0, 0.4, 0.06 }, { 67.0, 0.4, 0.0 } };
        const auto r = a2nMelody (ftVoiceTake (seq, sr, 0.0), sr, A2NParams {});
        A2NGrid g; g.bpm = 120.0; g.lpb = 4; g.ticks = 6; g.gridRows = 1;
        const auto s = a2nAuditionSong (r, 0, g, r.notes.empty() ? 0.0 : r.notes[0].t0);
        const auto loop = renderLoop (*s, 44100.0);
        float peak = 0.0f; for (int i = 0; i < loop->getNumSamples(); ++i) peak = juce::jmax (peak, std::abs (loop->getSample (0, i)));
        log << "audio to notes audition: " << loop->getNumSamples() << " samples, peak " << juce::String (peak, 2) << " " << ok (peak > 0.05f && ftNotesOn (*s, 0) == 3) << "\n";
    }
    return log;
}

inline juce::String runToolsTests()
{
    juce::String log;
    log << ftStyleTools();
    log << ftNoteFx();
    log << ftAudioToNotes();
    log << ftPolyToNotes();
    return log;
}
}
