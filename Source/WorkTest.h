#pragma once
#include "HqTest.h"
#include "ClipEditor.h"
#include "Coop.h"

// Self-test of what came with 0.3.266: several blocks at once in the lane view, the sample editor on an audio clip, a wiped note or clip that stops at once, ...
// Run it alone with --test-work FILE (it is also part of --test-features).
namespace tk
{
struct WorkRun   // a song that plays in small steps, so that it can be edited meanwhile
{
    explicit WorkRun (Song& s, int order = 0, int row = 0) : e (std::make_unique<Engine> (s)) { e->prepareToPlay (512, 44100.0); e->play (order, row); }
    std::vector<float> run (double secs)
    {
        std::vector<float> out;
        juce::AudioBuffer<float> buf (2, 256);
        while ((double) out.size() < secs * 44100.0)
        {
            buf.clear(); e->getNextAudioBlock ({ &buf, 0, 256 });
            for (int i = 0; i < 256; ++i) out.push_back (buf.getSample (0, i));
        }
        return out;
    }
    std::unique_ptr<Engine> e;
};

static juce::MouseEvent workMouse (juce::Component& c, juce::Point<int> p, juce::Point<int> down, int mods, int clicks = 1, bool dragged = false)
{
    const auto tm = juce::Time::getCurrentTime();
    return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), p.toFloat(), juce::ModifierKeys (mods), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, tm, down.toFloat(), tm, clicks, dragged);
}
static void workClick (juce::Component& c, juce::Point<int> p, int mods = juce::ModifierKeys::leftButtonModifier, int clicks = 1)
{
    c.mouseDown (workMouse (c, p, p, mods, clicks));
    if (clicks == 2) c.mouseDoubleClick (workMouse (c, p, p, mods, clicks));
    c.mouseUp (workMouse (c, p, p, mods, clicks));
}
static void workDrag (juce::Component& c, juce::Point<int> a, juce::Point<int> b, int mods = juce::ModifierKeys::leftButtonModifier)
{
    c.mouseDown (workMouse (c, a, a, mods));
    for (int i = 1; i <= 8; ++i) c.mouseDrag (workMouse (c, a + (b - a) * i / 8, a, mods, 1, true));
    c.mouseUp (workMouse (c, b, a, mods, 1, true));
}

static juce::String ftWorkLanes()
{
    juce::String log;
    auto line = [&log] (const juce::String& what, bool ok, const juce::String& detail = {}) { log << "work: " << what << ": " << (ok ? "OK" : "FAIL") << (detail.isEmpty() ? juce::String() : " (" + detail + ")") << juce::newLine; };
    auto num = [] (double v, int d = 3) { return juce::String (v, d); };
    constexpr int L = juce::ModifierKeys::leftButtonModifier, Sh = L | juce::ModifierKeys::shiftModifier, Ct = L | juce::ModifierKeys::ctrlModifier;

    // ---- a note that is wiped while it sounds is let go
    auto held = [] (Song& s)
    {
        ftBase (s, 64, 2); s.bpm = 120.0f;   // a row = 1/8 s
        Instrument in = defaultSynth (0); in.wave = Instrument::Sine; in.attack = 0; in.sustain = 1; in.release = 0.02f; in.gain = 0.5f; s.instruments[0] = in;
        s.patterns[0].at (0, 0) = { 48, 0, kNone, 0, 0 };
    };
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp; held (s);
        WorkRun r (s); r.run (1.0); const double on = hqRms (r.run (0.5), 0, 20000);
        { const juce::ScopedLock sl (s.lock); s.patterns[0].at (0, 0) = Cell {}; }
        r.run (0.3); const double off = hqRms (r.run (0.5), 0, 20000);
        line ("a note that is wiped while it sounds stops", on > 0.02 && off < 1.0e-5, "level " + num (on) + " -> " + num (off, 6));
    }
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp; held (s);
        WorkRun r (s); r.run (1.0);
        { const juce::ScopedLock sl (s.lock); s.patterns[0].off.set (0); }
        r.run (0.3); const double off = hqRms (r.run (0.5), 0, 20000);
        line ("a block that is deactivated falls silent at once", off < 1.0e-5, num (off, 6));
        auto sp2 = std::make_unique<Song>(); Song& s2 = *sp2; held (s2);
        WorkRun r2 (s2); r2.run (1.0);
        { const juce::ScopedLock sl (s2.lock); s2.patterns[0].at (40, 0) = { 60, 0, kNone, 0, 0 }; s2.patterns[0].at (2, 1) = { 60, 0, kNone, 0, 0 }; }
        r2.run (0.3); const double on = hqRms (r2.run (0.5), 0, 20000);
        line ("edits elsewhere leave a sounding note alone", on > 0.02, num (on));
    }
    // ---- an audio clip that is wiped, moved or added while the song plays
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 64, 2); s.bpm = 120.0f;
        auto src = hqRamp (10.0, 44100.0); AudioClip k; k.row = 0; k.src = src; k.length = 8.0; k.from = 2.0;
        s.patterns[0].clips.push_back (k);
        WorkRun r (s); r.run (1.0); const double on = hqRms (r.run (0.5), 0, 20000);
        { const juce::ScopedLock sl (s.lock); s.patterns[0].clips[0].gain = 0.25f; } r.e->clipsEdited();
        r.run (0.3); const double soft = hqRms (r.run (0.2), 0, 8000);
        { const juce::ScopedLock sl (s.lock); s.patterns[0].clips.clear(); } r.e->clipsEdited();
        r.run (0.3); const double off = hqRms (r.run (0.5), 0, 20000);
        line ("an audio clip that is wiped while it plays stops, a new level is heard at once", on > 0.01 && soft > on * 0.2 && soft < on * 0.45 && off < 1.0e-5, "level " + num (on, 4) + ", at a quarter " + num (soft, 4) + ", wiped " + num (off, 6));
        { const juce::ScopedLock sl (s.lock); s.patterns[0].clips.push_back (k); } r.e->clipsEdited();
        r.run (0.3); const auto v = r.run (0.2); const double t = (double) (r.e->getPlayedSamples() - (juce::int64) v.size()) / 44100.0;
        double xy = 0, xx = 0, yy = 0; for (size_t i = 0; i < 4000; ++i) { const double q = 2.0 + t + (double) i / 44100.0, y = 0.05 * q * std::sin (juce::MathConstants<double>::twoPi * 300.0 * q); xy += v[i] * y; xx += (double) v[i] * v[i]; yy += y * y; }
        line ("one that is put under the play line starts at the right place", xx > 0 && xy / std::sqrt (xx * yy) > 0.999, "fit " + num (xx > 0 ? xy / std::sqrt (xx * yy) : 0.0, 5));
    }
    // ---- several blocks at once, with the mouse
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 32, 1); s.numTracks = 4;
        s.patterns.clear(); for (int i = 0; i < 5; ++i) s.patterns.emplace_back (32);
        s.order = { 0, 1, 2, 3, 4 };
        for (int p = 0; p < 2; ++p) for (int t = 0; t < 2; ++t) s.patterns[(size_t) p].at (p * 2 + t, t) = { 48 + p * 10 + t, 0, kNone, 0, 0 };
        auto e = std::make_unique<Engine> (s); TrackerGrid grid (s, *e); LaneView v (s, *e, grid); v.setSize (1300, 400); v.refresh();
        auto at = [&] (int slot, int lane, double row = 12.0) { return v.testPlace (slot, lane, row); };
        auto note = [&] (int p, int r, int t) { return s.patterns[(size_t) p].at (r, t).note; };
        auto n = [&] { int c = 0; for (auto& p : s.patterns) for (auto& cell : p.cells) if (cell.note >= 0) ++c; return c; };
        workClick (v, at (0, 0)); const int one = v.numSelected();
        workClick (v, at (1, 1), Sh); const int four = v.numSelected();
        workClick (v, at (1, 1), Ct); const int three = v.numSelected();
        workClick (v, at (1, 1), Ct); const int again = v.numSelected();
        workClick (v, at (2, 3)); const int single = v.numSelected();
        line ("blocks: click, Shift + click, Ctrl + click", one == 1 && four == 4 && three == 3 && again == 4 && single == 1, juce::String (one) + " " + juce::String (four) + " " + juce::String (three) + " " + juce::String (again) + " " + juce::String (single));
        workDrag (v, at (2, 3), at (0, 0, 20.0)); const int box = v.numSelected();
        workDrag (v, at (0, 0, 20.0), at (1, 1), Sh); const int box2 = v.numSelected();
        line ("a drag from an empty block, or with Shift, draws a box", box == 12 && box2 == 4 && n() == 4, juce::String (box) + " and " + juce::String (box2) + " blocks, " + juce::String (n()) + " notes");
        const int d0 = v.testUndoDepth();
        workDrag (v, at (0, 0), at (2, 2));                // the four blocks, two slots on and two tracks down
        const bool moved = note (2, 0, 2) == 48 && note (2, 1, 3) == 49 && note (3, 2, 2) == 58 && note (3, 3, 3) == 59 && n() == 4 && v.numSelected() == 4 && v.testUndoDepth() == d0 + 1;
        v.undo(); const bool back = note (0, 0, 0) == 48 && note (0, 1, 1) == 49 && note (1, 2, 0) == 58 && note (1, 3, 1) == 59 && n() == 4;
        v.redo(); const bool fwd = note (3, 3, 3) == 59 && n() == 4; v.undo();
        line ("several blocks move together, one undo step", moved && back && fwd, juce::String ((int) moved) + juce::String ((int) back) + juce::String ((int) fwd));
        v.testSelectMany ({ { 0, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 } });
        workDrag (v, at (1, 0), at (4, 3));                // further than it goes: the selection stays inside the song (3 slots, 2 tracks)
        line ("the selection stops at the edge of the song", note (3, 0, 2) == 48 && note (4, 3, 3) == 59 && n() == 4, juce::String (note (3, 0, 2)) + " " + juce::String (note (4, 3, 3)));
        v.undo();
        v.testSelectMany ({ { 0, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 } }); v.copy(); v.testSelect (3, 1); v.paste();
        const bool pasted = note (3, 0, 1) == 48 && note (3, 1, 2) == 49 && note (4, 2, 1) == 58 && note (4, 3, 2) == 59 && n() == 8;
        v.undo(); v.testSelectMany ({ { 0, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 } });
        v.keyPressed (juce::KeyPress ('d', juce::ModifierKeys::ctrlModifier, 0));
        const bool twice = note (2, 0, 0) == 48 && note (3, 3, 1) == 59 && n() == 8;
        v.undo(); v.testSelect (0, 0); v.copy(); v.testSelectMany ({ { 2, 2 }, { 3, 2 }, { 4, 3 } }); v.paste();
        const bool fill = note (2, 0, 2) == 48 && note (3, 0, 2) == 48 && note (4, 0, 3) == 48 && n() == 7;
        v.undo(); v.testSelectMany ({ { 0, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 } }); v.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)); const bool wiped = n() == 0; v.undo();
        line ("several blocks: copy and paste, Ctrl + D, one into many, delete", pasted && twice && fill && wiped && n() == 4, juce::String ((int) pasted) + juce::String ((int) twice) + juce::String ((int) fill) + juce::String ((int) wiped));
        v.testSelectMany ({ { 0, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 } });
        v.keyPressed (juce::KeyPress (juce::KeyPress::rightKey, juce::ModifierKeys::altModifier, 0)); const bool nudge = note (0, 1, 0) == 48 && note (1, 4, 1) == 59; v.undo();
        v.testSelectMany ({ { 0, 0 }, { 1, 1 } }); v.toggleBlocksOff(); const bool off = s.patterns[0].off[0] && s.patterns[1].off[1] && s.patterns[0].off.count() == 1; v.toggleBlocksOff(); const bool on = s.patterns[0].off.none() && s.patterns[1].off.none();
        line ("several blocks: nudge, deactivate and activate", nudge && off && on, juce::String ((int) nudge) + juce::String ((int) off) + juce::String ((int) on));
        v.keyPressed (juce::KeyPress ('a', juce::ModifierKeys::ctrlModifier, 0)); const int all = v.numSelected(); v.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
        line ("Ctrl + A picks all, Escape lets go", all == 20 && v.numSelected() == 1, juce::String (all) + " -> " + juce::String (v.numSelected()));
        while (v.canUndo()) v.undo();
        workDrag (v, at (0, 0), at (2, 2), Ct); const bool cp = note (2, 0, 2) == 48 && note (0, 0, 0) == 48 && n() == 5;
        line ("Ctrl + drag of one block still copies it", cp, juce::String (n()) + " notes");
    }
    // ---- the sample editor on a clip
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 64, 1); s.bpm = 120.0f; s.patterns.emplace_back (64); s.order = { 0, 1 };
        auto e = std::make_unique<Engine> (s); e->prepareToPlay (512, 44100.0); MetronomeSource live (*e);
        TrackerGrid grid (s, *e); LaneView v (s, *e, grid); v.setSize (1200, 500); v.refresh();
        auto src = hqRamp (6.0, 44100.0);
        AudioClip k; k.track = 0; k.row = 0; k.src = src; k.from = 1.0; k.length = 2.0; k.gain = 0.7f;
        s.patterns[0].clips.push_back (k); { auto c = k; c.row = 8; s.patterns[1].clips.push_back (c); } { auto c = k; c.row = 32; c.from = 3.0; s.patterns[1].clips.push_back (c); }
        bool asked = false; v.onEditClip = [&] { asked = true; };
        const auto r = v.testAudioRect (0, 0, 0); const juce::Point<int> mid ((int) r.getCentreX(), (int) r.getCentreY());
        workClick (v, mid); workClick (v, mid, L, 2);
        line ("a double-click on an audio clip asks for the sample editor", asked);
        ClipEditor ed (v, *e, live, {});
        const bool opened = ed.open (nullptr);
        const int len = opened ? ed.testSong().instruments[0].sample.getNumSamples() : 0;
        line ("it opens on the piece that is heard", opened && len == 88200 && std::abs (ed.testSong().instruments[0].sample.getSample (0, 5000) - src->audio.getSample (0, 49100)) < 1.0e-7f && ed.testLink().spots.size() == 2, juce::String (len) + " samples, " + juce::String ((int) ed.testLink().spots.size() - 1) + " other clip with the same sound");
        auto& sv = ed.testView(); const int d0 = v.testUndoDepth();
        sv.reverse(); ed.testSend();
        const auto& c0 = s.patterns[0].clips[0]; const auto& c1 = s.patterns[1].clips[0];
        const bool rev = c0.src != src && c0.from == 0.0 && std::abs (c0.length - 2.0) < 1.0e-9 && c0.gain == 0.7f && std::abs (c0.src->audio.getSample (0, 0) - src->audio.getSample (0, 44100 + 88199)) < 1.0e-7f;
        line ("an edit comes back into the clip, the other clips keep their sound", rev && c1.row == 8 && c1.from == 1.0 && c1.length == 2.0 && c1.gain == 0.7f && c1.fadeIn == k.fadeIn && c1.fadeOut == k.fadeOut && c1.src == src, juce::String ((int) rev));
        sv.trimSilence(); sv.resample (2.0); ed.testSend();
        const bool shorter = std::abs (c0.length - c0.src->seconds()) < 1.0e-9 && c0.length < 1.1 && c0.length > 0.8;
        line ("a shorter sound makes a shorter clip, all of it one undo step", shorter && v.testUndoDepth() == d0 + 1, num (c0.length) + " s, " + juce::String (v.testUndoDepth() - d0) + " step");
        ed.testLink().all = true; ed.testSend(); const bool both = c1.src == c0.src && s.patterns[1].clips[1].src == src;
        ed.testLink().all = false; ed.testSend(); const bool only = c1.src == src && c1.from == 1.0 && c1.length == 2.0 && c0.src != src;
        line ("the other clips with this sound follow when asked, and get theirs back", both && only, juce::String ((int) both) + juce::String ((int) only));
        while (sv.undoStack.size() > 0) sv.undo();
        ed.testSend();
        line ("undoing every edit gives the first clip back, trimming and all", c0.same (k), num (c0.from) + " " + num (c0.length));
        sv.reverse(); ed.testSend(); while (v.testUndoDepth() > 0) v.undo();
        line ("undo in the lane view takes the edits back", c0.same (k) && s.patterns[1].clips[0].src == src);
        // the preview is heard next to the song, and only on the live output
        ed.testSong().instruments[0].gain = 1.0f;
        sv.testAudition().onClick();
        juce::AudioBuffer<float> b (2, 4096); double pk = 0; for (int i = 0; i < 4; ++i) { live.getNextAudioBlock ({ &b, 0, 4096 }); pk = juce::jmax (pk, (double) b.getMagnitude (0, 4096)); }
        sv.testAudition().onClick(); for (int i = 0; i < 4; ++i) live.getNextAudioBlock ({ &b, 0, 4096 });
        line ("Play plays the clip on the live output, Stop stops it", pk > 0.02 && b.getMagnitude (0, 4096) < 1.0e-5f, "peak " + num (pk) + ", after Stop " + num (b.getMagnitude (0, 4096), 6));
    }
    return log;
}

// a song in which everything that can point at a track does
static void workRichSong (Song& s)
{
    s.initHalfPastTwoDemo();
    s.mods.push_back ({ 0, 2, 5, 0, -0.7f, 0.15f }); s.mods.push_back ({ 1, 0, 3, 1, 0.4f, 0.1f }); s.mods.push_back ({ 0, 1, -1, 0, -0.3f, 0.2f }); s.mods.push_back ({ 0, 7, 2, 0, -0.3f, 0.2f });
    s.tracks[4].mixOut = 2; s.tracks[6].mixOut = 5;
    s.tracks[3].fx[2].type = 6; hqDefaults (s.tracks[3].fx[2]); s.tracks[3].fx[2].side = 1; s.masterFx[3].type = 6; hqDefaults (s.masterFx[3]); s.masterFx[3].side = 5;
    s.instruments[2].outTrack = 3; s.instruments[4].outTrack = kOutMaster;
    s.visualRig.routes.push_back ({ kVisSrcTrack + 4, vpGlow, 0.6f, 10.0f, 300.0f, 0 }); s.visualRig.routes.push_back ({ kVisSrcTrack + 1, vpZoom, 0.2f, 10.0f, 300.0f, 0 });
    auto src = hqRamp (1.0, 44100.0);
    for (int p = 0; p < 3; ++p) { AudioClip k; k.track = p * 3 + 1; k.row = p * 4; k.src = src; k.length = 1.0; s.patterns[(size_t) p].clips.push_back (k); k.track = 4; s.patterns[(size_t) p].clips.push_back (k); }
    s.patterns[1].off.set (3); s.patterns[2].off.set (0);
    for (int t : { 0, 3, 5 }) { AutoLane l; l.track = t; l.param = 0; l.points = { { 0.0f, 0.4f, 0.0f }, { 20.0f, 0.8f, 0.0f } }; s.patterns[1].lanes.push_back (l); }
    s.scenes.clear(); s.scenesFromArrangement();
    s.insertColumn (5); s.tracks[8].name = "My track";
}
static juce::String ftWorkTracks()
{
    juce::String log;
    auto line = [&log] (const juce::String& what, bool ok, const juce::String& detail = {}) { log << "work: " << what << ": " << (ok ? "OK" : "FAIL") << (detail.isEmpty() ? juce::String() : " (" + detail + ")") << juce::newLine; };
    auto num = [] (double v, int d = 3) { return juce::String (v, d); };
    auto text = [] (const Song& s) { return juce::JSON::toString (s.toVar (false)); };
    // ---- any chain of operations can be taken back, and brought again, exactly
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp; workRichSong (s);
        juce::Random rnd (77); int ops = 0, badBack = 0, badAgain = 0, changed = 0, insane = 0; juce::String why;
        for (int chain = 0; chain < 25; ++chain)
        {
            std::vector<TrackStep> steps; std::vector<juce::String> before; before.push_back (text (s));
            for (int i = 0; i < 12; ++i)
            {
                const int t = rnd.nextInt (s.numTracks), kind = rnd.nextInt (6);
                std::vector<int> from;
                if (kind == 0) from = trackedit::insertAt (s, s.leaderOf (t)); else if (kind == 1) from = trackedit::duplicate (s, t); else if (kind == 2) from = trackedit::remove (s, t);
                else if (kind == 3) from = trackedit::moveTo (s, t, rnd.nextInt (s.numTracks + 1)); else if (kind == 4) from = trackedit::moveBy (s, t, rnd.nextBool() ? 1 : -1);
                else { const int l = s.leaderOf (t); from = trackedit::all (s); if (s.columnsOf (l) < 8) from.insert (from.begin() + l + s.columnsOf (l), kNewColumn); }
                const TrackRemap r (from, s.numTracks);
                if (! r.ok()) continue;
                ++ops; steps.push_back (trackedit::run (s, from));
                const auto now = text (s); changed += now != before.back() ? 1 : 0;
                if (s.tracks[0].joined) ++insane;
                for (auto& p : s.patterns) if (p.cells.size() != (size_t) p.numRows * kMaxTracks) ++insane;
                before.push_back (now);
            }
            std::vector<TrackStep> redo;
            for (size_t i = steps.size(); i-- > 0;) { redo.push_back (trackedit::reverse (s, steps[i])); if (text (s) != before[i]) { ++badBack; if (why.isEmpty()) why = "chain " + juce::String (chain) + " step " + juce::String ((int) i); } }
            for (size_t i = redo.size(); i-- > 0;) { const auto u = trackedit::reverse (s, redo[i]); if (text (s) != before[before.size() - 1 - i]) ++badAgain; juce::ignoreUnused (u); }
            if (chain % 4 == 3) { s.initEmpty(); workRichSong (s); }
        }
        line ("tracks: every insert, duplicate, move, delete and note column goes back exactly", badBack == 0 && badAgain == 0 && insane == 0 && changed > ops / 2, juce::String (ops) + " operations, " + juce::String (changed) + " changed the song, " + juce::String (badBack) + " / " + juce::String (badAgain) + " wrong back / again " + why);
    }
    // ---- who points where
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp; workRichSong (s);
        const int a = 1, n0 = s.numTracks; const auto name = s.tracks[2].name; const int cols5 = s.columnsOf (5);
        const auto st = trackedit::run (s, trackedit::moveTo (s, a, n0));   // track 1 goes to the end
        const int e = s.numTracks - 1; bool ok = s.numTracks == n0 && s.tracks[1].name == name && s.columnsOf (4) == cols5;
        ok = ok && s.tracks[3].mixOut == 1 && s.tracks[2].fx[2].side == e && s.masterFx[3].side == 4 && s.instruments[2].outTrack == 2 && s.instruments[4].outTrack == kOutMaster;
        ok = ok && s.mods[s.mods.size() - 4].src == 1 && s.mods[s.mods.size() - 4].dstTrack == 4 && s.mods[s.mods.size() - 2].src == e && s.mods[s.mods.size() - 2].dstTrack == -1;
        ok = ok && s.visualRig.routes.back().src == kVisSrcTrack + e && s.patterns[0].clips[0].track == e && s.patterns[0].clips[1].track == 3 && s.patterns[1].off[2] && ! s.patterns[1].off[3];
        line ("tracks: what points at a track follows it (mixer channel, side chain, routes, instruments, clips, automation)", ok);
        auto s2p = std::make_unique<Song>(); Song& d = *s2p; workRichSong (d); const size_t m0 = d.mods.size(), v0 = d.visualRig.routes.size();
        trackedit::run (d, trackedit::remove (d, 1));
        line ("tracks: what points at a deleted track lets go", d.tracks[2].fx[2].side == -1 && d.mods.size() == m0 - 1 && d.visualRig.routes.size() == v0 - 1 && d.patterns[0].clips.size() == 1, juce::String ((int) d.mods.size()));
        const int lanes0 = (int) d.patterns[1].lanes.size(); trackedit::run (d, trackedit::duplicate (d, 4));
        line ("tracks: a duplicate has the notes, the automation, the effects and the name of its track", d.tracks[4].name + " copy" == d.tracks[4 + d.columnsOf (4)].name && (int) d.patterns[1].lanes.size() > lanes0 && d.tracks[4].vol == d.tracks[4 + d.columnsOf (4)].vol, d.tracks[4 + d.columnsOf (4)].name);
    }
    // ---- the sound: the order of the tracks makes no difference, a duplicate doubles its track
    {
        auto make = [] (Song& s)
        {
            ftBase (s, 64, 1); s.bpm = 120.0f; s.masterVol = 0.4f; s.numTracks = 6;
            Instrument in = defaultSynth (0); in.wave = Instrument::Sine; in.attack = 0; in.sustain = 1; in.release = 0.05f; in.gain = 0.2f; in.detuneRand = 0.0f; s.instruments[0] = in;
            for (int t = 0; t < 5; ++t) { s.tracks[t].inst = 0; s.tracks[t].pan = -0.8f + 0.4f * t; s.tracks[t].vol = 0.5f + 0.1f * t; for (int i = 0; i < 4; ++i) s.patterns[0].at (i * 8 + t, t) = { 48 + t * 5 + i, 0, kNone, 0, 0 }; }
            s.tracks[2].fx[0].type = 1; hqDefaults (s.tracks[2].fx[0]); s.tracks[2].fx[0].p[0] = 1; s.tracks[2].fx[0].p[1] = 600;
        };
        auto sp = std::make_unique<Song>(); Song& s = *sp; make (s); std::vector<float> r0, r1, r2;
        const auto l0 = hqStereo (s, 4.0, r0);
        trackedit::run (s, trackedit::moveTo (s, 2, 0)); trackedit::run (s, trackedit::moveTo (s, 4, 1)); trackedit::run (s, trackedit::insertAt (s, 3));
        const auto l1 = hqStereo (s, 4.0, r1);
        line ("tracks: another order sounds the same", hqDiff (l0, l1, 0, 170000) < 2.0e-5 && hqDiff (r0, r1, 0, 170000) < 2.0e-5 && hqPeak (l0) > 0.02, "largest difference " + num (hqDiff (l0, l1, 0, 170000), 7) + ", peak " + num (hqPeak (l0)));
        for (int t = 0; t < s.numTracks; ++t) s.tracks[t].mute = t != 0;
        const auto one = hqStereo (s, 4.0, r1); trackedit::run (s, trackedit::duplicate (s, 0)); const auto two = hqStereo (s, 4.0, r2);
        double w = 0; for (size_t i = 0; i < 170000; ++i) w = juce::jmax (w, (double) std::abs (two[i] - 2.0f * one[i]));
        line ("tracks: a duplicate plays along with its track", w < 2.0e-5 && hqPeak (one) > 0.01, "largest difference from twice as loud " + num (w, 7));
    }
    // ---- while the song plays: a held note and a clip go on with their track; those of a deleted track stop
    {
        auto sp = std::make_unique<Song>(); Song& s = *sp; ftBase (s, 128, 1); s.bpm = 120.0f; s.numTracks = 5; s.masterVol = 0.5f;
        Instrument in = defaultSynth (0); in.wave = Instrument::Sine; in.attack = 0; in.sustain = 1; in.release = 0.02f; in.gain = 0.5f; s.instruments[0] = in; s.tracks[1].inst = 0;
        s.patterns[0].at (0, 1) = { 48, 0, kNone, 0, 0 };
        AudioClip k; k.track = 3; k.src = hqRamp (10.0, 44100.0); k.length = 9.0; s.patterns[0].clips.push_back (k);
        WorkRun r (s); r.run (1.0); std::vector<std::unique_ptr<juce::AudioPluginInstance>> gone;
        auto op = [&] (const std::vector<int>& f) { return trackedit::run (s, f, [&] (const TrackRemap& m) { r.e->remapTracks (m, gone); }); };
        const double v0 = hqRms (r.run (0.4), 0, 17000);
        op (trackedit::moveTo (s, 1, 5)); const auto moved = r.run (0.4); const double v1 = hqRms (moved, 600, 17000);
        double jump = 0; for (size_t i = 1; i < moved.size(); ++i) jump = juce::jmax (jump, (double) std::abs (moved[i] - moved[i - 1]));
        line ("tracks: a note and a clip that sound go on when their track is moved", v0 > 0.05 && std::abs (v1 / v0 - 1.0) < 0.1 && r.e->isPlaying(), "level " + num (v0) + " -> " + num (v1) + ", largest step " + num (jump));
        op (trackedit::remove (s, 4)); r.run (0.3); const double clipOnly = hqRms (r.run (0.3), 0, 12000);
        op (trackedit::remove (s, 2)); r.run (0.3); const double none = hqRms (r.run (0.3), 0, 12000);
        line ("tracks: what sounds on a deleted track stops", clipOnly > 0.01 && clipOnly < v0 * 0.8 && none < 1.0e-5, num (clipOnly) + " " + num (none, 6));
        auto* fake = new HqFakePlugin (false); r.e->setFxPlugin (0, 1, std::unique_ptr<juce::AudioPluginInstance> (fake)); s.tracks[0].fx[1].type = kPluginFx;
        op (trackedit::moveTo (s, 0, 3)); const bool there = r.e->getFxPlugin (2, 1) == fake && r.e->getFxPlugin (0, 1) == nullptr; gone.clear();
        op (trackedit::remove (s, 2)); const bool out = gone.size() == 1 && gone[0].get() == fake && r.e->getFxPlugin (2, 1) == nullptr;
        line ("tracks: a hosted effect moves with its track and goes with it", there && out, juce::String ((int) there) + juce::String ((int) out));
    }
    // ---- co-op: the other side does the same operation, with the plug-ins of its own
    {
        auto ap = std::make_unique<Song>(), bp = std::make_unique<Song>(); Song& A = *ap; Song& B = *bp; workRichSong (A); A.fromVar (juce::JSON::parse (juce::JSON::toString (A.toVar()))); B.fromVar (juce::JSON::parse (juce::JSON::toString (A.toVar())));
        B.tracks[2].fx[5].type = kPluginFx; B.tracks[2].fx[5].plugin.name = "Mine";
        CoopSession a (A), b (B); int got = 0;
        b.onTrackOp = [&] (const std::vector<int>& f) { if (! TrackRemap (f, B.numTracks).ok()) return false; trackedit::run (B, f); ++got; return true; };
        a.testKnown(); b.testKnown();
        const auto f1 = trackedit::moveTo (A, 2, 0); trackedit::run (A, f1); a.testTrackOp (f1);
        const auto f2 = trackedit::insertAt (A, 4); trackedit::run (A, f2); a.testTrackOp (f2); A.patterns[0].at (3, 4).note = 55; A.tracks[4].name = "New one";
        const auto patch = juce::JSON::parse (juce::JSON::toString (a.testPatch())); b.testApply (patch);
        const bool mine = B.tracks[0].fx[5].type == kPluginFx && B.tracks[0].fx[5].plugin.name == "Mine" && B.tracks[2].fx[5].type != kPluginFx;
        B.tracks[0].fx[5] = EffectSlot {}; 
        bool same = B.numTracks == A.numTracks; for (size_t p = 0; p < A.patterns.size() && same; ++p) same = juce::JSON::toString (Song::patternToVar (A.patterns[p])) == juce::JSON::toString (Song::patternToVar (B.patterns[p]));
        same = same && B.tracks[4].name == "New one" && B.patterns[0].at (3, 4).note == 55;
        line ("co-op: tracks that a player moves arrive with the plug-ins of the others in place", got == 2 && mine && same, juce::String (got) + " operations, " + juce::String ((int) mine) + juce::String ((int) same));
    }
    return log;
}

// the pitch of a sound over time: the spread of its zero-crossing periods (cents), from sample `from` on
static double workWobble (const std::vector<float>& x, int from, int to)
{
    std::vector<double> f; double last = -1;
    for (int i = from + 1; i < juce::jmin (to, (int) x.size()); ++i)
        if (x[(size_t) i - 1] <= 0.0f && x[(size_t) i] > 0.0f)
        {
            const double at = i - 1 + (double) -x[(size_t) i - 1] / juce::jmax (1.0e-9, (double) (x[(size_t) i] - x[(size_t) i - 1]));
            if (last > 0) f.push_back (1.0 / (at - last)); last = at;
        }
    if (f.size() < 8) return -1.0;
    return 1200.0 * std::log2 (*std::max_element (f.begin(), f.end()) / *std::min_element (f.begin(), f.end()));
}
static juce::String ftWorkMidi()
{
    juce::String log;
    auto line = [&log] (const juce::String& what, bool ok, const juce::String& detail = {}) { log << "work: " << what << ": " << (ok ? "OK" : "FAIL") << (detail.isEmpty() ? juce::String() : " (" + detail + ")") << juce::newLine; };
    auto num = [] (double v, int d = 2) { return juce::String (v, d); };
    auto base = [] (Song& s, int engine)
    {
        ftBase (s, 64, 1); s.bpm = 120.0f; s.numTracks = 3; s.masterVol = 0.5f;
        Instrument in = defaultSynth (0); in.engine = engine; in.wave = Instrument::Sine; in.attack = 0; in.sustain = 1; in.release = 0.05f; in.gain = 0.5f; in.detuneRand = 0.0f; s.instruments[0] = in; s.tracks[1].inst = 0;
        s.patterns[0].at (0, 1) = { 57, 0, kNone, 0, 0 };
    };
    auto wheel = [] (Song& s, float v) { AutoLane l; l.track = 1; l.param = kWheelLane; l.points = { { 0.0f, v, 0.0f }, { 64.0f, v, 0.0f } }; s.patterns[0].lanes.push_back (l); };
    for (int engine : { 0, 4 })
    {
        auto p0 = std::make_unique<Song>(), p1 = std::make_unique<Song>(), p2 = std::make_unique<Song>(); std::vector<float> r;
        base (*p0, engine); base (*p1, engine); wheel (*p1, 1.0f); base (*p2, engine); wheel (*p2, 0.0f);
        const auto a = hqStereo (*p0, 2.0, r), b = hqStereo (*p1, 2.0, r), c = hqStereo (*p2, 2.0, r);
        const double w0 = workWobble (a, 22050, 80000), w1 = workWobble (b, 22050, 80000);
        line (engine == 4 ? "mod wheel: vibrato in the analog synth, and nothing when it is down" : "mod wheel: vibrato of up to half a semitone each way, and nothing when it is down",
              w0 >= 0 && w0 < 3.0 && w1 > 70.0 && w1 < 130.0 && hqDiff (a, c, 0, 80000) == 0.0, num (w0) + " -> " + num (w1) + " cents");
        auto pm = std::make_unique<Song>(), pn = std::make_unique<Song>();   // with a row in the matrix the wheel does that, and no vibrato
        for (auto* s : { pm.get(), pn.get() })
        {
            base (*s, engine); auto& in = s->instruments[0]; in.mmSrc[0] = modsys::SrcWheel; in.mmAmt[0] = -1.0f;
            bool va = engine == 4; int key = synAutoFindKey ([] (const Instrument& i) { return i.sustain; }, va, va);
            in.mmDst[0] = engine == 4 ? modsys::kDstVa + key : (int) modsys::DstLevel;
        }
        wheel (*pm, 1.0f);
        const auto m = hqStereo (*pm, 2.0, r), n = hqStereo (*pn, 2.0, r); const double wm = workWobble (m, 22050, 80000), q = hqRms (m, 22050, 80000) / juce::jmax (1.0e-9, hqRms (n, 22050, 80000));
        line (engine == 4 ? "mod wheel: as a source in the matrix of the analog synth" : "mod wheel: as a source in the modulation matrix", q < 0.8 && wm < 8.0, "level x" + num (q) + ", wobble " + num (wm) + " cents");
    }
    {   // a plug-in gets the wheel of the lane, and the controllers of the keyboard; the pedal comes up in the one that heard it go down
        auto sp = std::make_unique<Song>(); Song& s = *sp; base (s, 0); s.instruments[0].type = Instrument::Plugin; s.instruments.push_back (s.instruments[0]);
        AutoLane l; l.track = 1; l.param = kWheelLane; l.points = { { 0.0f, 0.0f, 0.0f }, { 8.0f, 1.0f, 0.0f }, { 64.0f, 1.0f, 0.0f } }; s.patterns[0].lanes.push_back (l);
        WorkRun r (s); auto* f0 = new HqFakePlugin (true); auto* f1 = new HqFakePlugin (true);
        r.e->setInstrumentPlugin (0, std::unique_ptr<juce::AudioPluginInstance> (f0)); r.e->setInstrumentPlugin (1, std::unique_ptr<juce::AudioPluginInstance> (f1)); r.e->play (0, 0); r.run (1.5);
        int ones = 0, last = -1; bool chanOk = true; for (auto& m : f0->got) if (m.isControllerOfType (1)) { ++ones; last = m.getControllerValue(); chanOk = chanOk && m.getChannel() == 2; }
        line ("mod wheel: the lane reaches a plug-in as CC 1 on the channel of the track", ones > 10 && last == 127 && chanOk, juce::String (ones) + " messages");
        r.e->stop(); f0->got.clear(); f1->got.clear();
        r.e->liveController (1, 0, 0xB0, 64, 127); r.e->liveController (1, 0, 0xB0, 11, 90); r.e->liveController (1, 0, 0xD0, 0, 55); r.run (0.05);
        r.e->liveController (1, 1, 0xB0, 64, 0); r.run (0.05);
        auto has = [] (HqFakePlugin* f, int cc, int v) { for (auto& m : f->got) if (m.isControllerOfType (cc) && m.getControllerValue() == v) return true; return false; };
        bool press = false; for (auto& m : f0->got) press = press || (m.isChannelPressure() && m.getChannelPressureValue() == 55);
        line ("keyboard: pedal, expression and pressure reach the plug-in, and the pedal comes up where it went down", has (f0, 64, 127) && has (f0, 11, 90) && press && has (f0, 64, 0) && has (f1, 64, 0) && ! has (f1, 64, 127));
    }
    {   // what was learned is in the file, and follows the tracks
        auto sp = std::make_unique<Song>(); Song& s = *sp; workRichSong (s);
        s.midiMap = { { 1, 21, false, 2, 0 }, { 3, 36, true, 4, kLearnMute }, { 1, 22, false, kInstrumentTrack, synAutoParamId (1, false, 3) }, { 1, 23, false, -1, 0 } };
        auto q = std::make_unique<Song>(); q->fromVar (juce::JSON::parse (juce::JSON::toString (s.toVar())));
        bool ok = q->midiMap.size() == 4 && q->midiMap[1].chan == 3 && q->midiMap[1].note && q->midiMap[1].num == 36 && q->midiMap[1].param == kLearnMute && q->midiMap[2].track == kInstrumentTrack;
        const auto st = trackedit::run (s, trackedit::moveTo (s, 2, 0)); ok = ok && s.midiMap[0].track == 0 && s.midiMap[1].track == 4 && s.midiMap[3].track == -1;
        const auto del = trackedit::run (s, trackedit::remove (s, 0)); ok = ok && s.midiMap.size() == 3; trackedit::reverse (s, del); ok = ok && s.midiMap.size() == 4 && s.midiMap[0].track == 0 && s.midiMap[0].num == 21;
        s.initEmpty(); line ("MIDI learn: kept in the song, and it follows the tracks", ok && s.midiMap.empty());
    }
    return log;
}

static juce::String ftWorkClips()
{
    juce::String log;
    auto line = [&log] (const juce::String& what, bool ok, const juce::String& detail = {}) { log << "work: " << what << ": " << (ok ? "OK" : "FAIL") << (detail.isEmpty() ? juce::String() : " (" + detail + ")") << juce::newLine; };
    auto num = [] (double v, int d = 2) { return juce::String (v, d); };
    auto tone = [] (double secs, double rate, double hz, float lvl = 0.4f) { juce::AudioBuffer<float> b (2, (int) (secs * rate)); for (int i = 0; i < b.getNumSamples(); ++i) { const float x = lvl * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / rate); b.setSample (0, i, x); b.setSample (1, i, -x); } return ClipAudio::make ("tone", std::move (b), rate); };
    // a loop of decaying noise bursts, one on every beat of `bpm`
    auto beats = [] (double bpm, int n, double rate) { juce::AudioBuffer<float> b (2, (int) (n * 60.0 / bpm * rate)); b.clear(); juce::Random q (4); for (int k = 0; k < n; ++k) { const int at = (int) (k * 60.0 / bpm * rate); for (int i = 0; i < (int) (0.12 * rate) && at + i < b.getNumSamples(); ++i) { const float x = (q.nextFloat() - 0.5f) * (float) std::exp (-i / (0.02 * rate)); b.setSample (0, at + i, x); b.setSample (1, at + i, x); } } return ClipAudio::make ("beats", std::move (b), rate); };
    auto song = [] (std::shared_ptr<const ClipAudio> a, float bpm, float own, int mode) { auto sp = std::make_unique<Song>(); ftBase (*sp, 64, 1); sp->bpm = bpm; sp->numTracks = 4; sp->masterVol = 1.0f; AudioClip k; k.track = 2; k.src = a; k.length = a->seconds(); k.bpm = own; k.mode = mode; sp->patterns[0].clips.push_back (k); return sp; };
    auto freq = [] (const std::vector<float>& x, int a, int b) { int n = 0; double first = -1, last = -1; for (int i = a + 1; i < juce::jmin (b, (int) x.size()); ++i) if (x[(size_t) i - 1] <= 0.0f && x[(size_t) i] > 0.0f) { const double at = i - 1 + (double) -x[(size_t) i - 1] / (x[(size_t) i] - x[(size_t) i - 1]); if (first < 0) first = at; last = at; ++n; } return n > 1 ? (n - 1) * 44100.0 / (last - first) : 0.0; };
    auto onsets = [] (const std::vector<float>& x) { std::vector<double> on; int quiet = 100000; for (size_t i = 0; i < x.size(); ++i) { if (std::abs (x[i]) < 0.03f) ++quiet; else { if (quiet > 5000) on.push_back ((double) i / 44100.0); quiet = 0; } } return on; };
    std::vector<float> r;
    {   // at its own tempo: exactly the sound itself, bit for bit
        const auto a = tone (4.0, 48000.0, 440.0); auto s0 = song (a, 120.0f, 0.0f, 0), s1 = song (a, 120.0f, 120.0f, 0);
        const auto x = hqStereo (*s0, 4.5, r), y = hqStereo (*s1, 4.5, r);
        line ("clips: one that follows the tempo plays the sound itself as long as the tempo is its own", hqDiff (x, y, 0, x.size()) == 0.0 && hqRms (x, 44100, 88200) > 0.1);
    }
    for (double rate : { 44100.0, 48000.0 }) for (float bpm : { 100.0f, 150.0f })
    {
        const auto a = tone (4.0, rate, 440.0);
        auto s = song (a, bpm, 120.0f, 0), t = song (a, bpm, 120.0f, 2), v = song (a, bpm, 120.0f, 1); const double len = 4.0 * 120.0 / bpm;
        const auto x = hqStereo (*s, 6.0, r), y = hqStereo (*t, 6.0, r), z = hqStereo (*v, 6.0, r);
        const auto ends = [] (const std::vector<float>& q) { size_t i = q.size(); while (i > 0 && std::abs (q[i - 1]) < 0.002f) --i; return (double) i / 44100.0; };
        double lo = 1.0e9, hi = 0.0; for (int i = 8820; i < (int) (len * 44100.0) - 8820; i += 2205) { const double e = hqRms (x, (size_t) i, (size_t) i + 2205); lo = juce::jmin (lo, e); hi = juce::jmax (hi, e); }
        const double f0 = freq (x, 22050, 88200), f1 = freq (y, 22050, 88200), f2 = freq (z, 22050, 88200);
        line ("clips: " + num (bpm, 0) + " BPM for a sound of 120 (" + num (rate, 0) + " Hz): the pitch stays, the length follows, the level is even; or the pitch moves with it",
              std::abs (f0 - 440.0) < 2.0 && std::abs (f1 - 440.0) < 2.0 && std::abs (f2 - 440.0 * bpm / 120.0) < 0.5 && std::abs (ends (x) - len) < 0.03 && std::abs (ends (z) - len) < 0.03 && lo > hi * 0.9,
              num (f0) + " / " + num (f1) + " / " + num (f2) + " Hz, " + num (ends (x), 3) + " of " + num (len, 3) + " s, level " + num (lo / hi));
    }
    for (float bpm : { 92.0f, 140.0f })   // the hits of a loop fall on the beats of the song, sharp, each one once
    {
        const auto a = beats (120.0, 8, 44100.0); auto s = song (a, bpm, 120.0f, 3); const auto x = hqStereo (*s, 6.0, r); const auto on = onsets (x);
        double worst = 0.0; for (size_t i = 0; i < on.size(); ++i) worst = juce::jmax (worst, std::abs (on[i] - (double) i * 60.0 / bpm) * 1000.0);
        float pk0 = 0, pk1 = 0; for (int i = 0; i < 4410; ++i) { pk0 = juce::jmax (pk0, std::abs (a->audio.getSample (0, 22050 + i))); const size_t at = (size_t) (60.0 / bpm * 44100.0) - 200 + (size_t) i; pk1 = juce::jmax (pk1, std::abs (x[at])); }
        line ("clips: the hits of a loop fall on the beats at " + num (bpm, 0) + " BPM", on.size() == 8 && worst < 4.0 && pk1 > pk0 * 0.75f, juce::String ((int) on.size()) + " hits, at most " + num (worst) + " ms off, peak x" + num (pk1 / pk0));
    }
    {   // a tempo that moves during the song: the last beat is still on the row it belongs to
        const auto a = beats (120.0, 16, 44100.0); auto s = song (a, 120.0f, 120.0f, 0);
        AutoLane l; l.track = -1; l.param = kTempoParam; { const auto td = tempoDef (120.0f); l.points = { { 0.0f, valueToNorm (td, 120.0f), 0.0f }, { 32.0f, valueToNorm (td, 160.0f), 0.0f }, { 64.0f, valueToNorm (td, 90.0f), 0.0f } }; } s->patterns[0].lanes.push_back (l);
        s->tracks[1].inst = 0; { Instrument in; in.type = Instrument::Synth; in.wave = Instrument::Square; in.attack = 0; in.decay = 0.02f; in.sustain = 0; in.release = 0.01f; in.gain = 0.4f; s->instruments[0] = in; }
        auto click = std::make_unique<Song>(); click->fromVar (juce::JSON::parse (juce::JSON::toString (s->toVar()))); click->patterns[0].clips.clear(); for (int b = 0; b < 16; ++b) click->patterns[0].at (b * 4, 1) = { 72, 0, kNone, 0, 0 };
        const auto x = hqStereo (*s, 12.0, r), y = hqStereo (*click, 12.0, r); const auto on = onsets (x), want = onsets (y);
        double worst = on.size() == want.size() ? 0.0 : 999.0; for (size_t i = 0; i < juce::jmin (on.size(), want.size()); ++i) worst = juce::jmax (worst, std::abs (on[i] - want[i]) * 1000.0);
        line ("clips: a tempo that moves during the song is followed", on.size() == 16 && worst < 6.0, juce::String ((int) on.size()) + " / " + juce::String ((int) want.size()) + " hits, at most " + num (worst) + " ms off");
    }
    {   // playing from the middle, other block sizes
        const auto a = tone (8.0, 44100.0, 330.0); auto s = song (a, 100.0f, 120.0f, 0);
        const auto x = hqStereo (*s, 5.0, r, 512), y = hqStereo (*s, 5.0, r, 64); WorkRun w (*s, 0, 32); const auto z = w.run (4.7);
        size_t end = z.size(); while (end > 0 && std::abs (z[end - 1]) < 0.002f) --end;
        const double left = 8.0 * 120.0 / 100.0 - 32 * 60.0 / (100.0 * 4);
        line ("clips: the same in blocks of any size, and right from the middle", hqDiff (x, y, 0, x.size()) < 1.0e-4 && std::abs (freq (z, 22050, 88200) - 330.0) < 2.0 && std::abs ((double) end / 44100.0 - juce::jmin (4.7, left)) < 0.05, num (hqDiff (x, y, 0, x.size()), 6));
    }
    {   // crossfades
        auto two = [&] (bool cross, float f, bool same, float fo)
        {
            const auto a = tone (6.0, 44100.0, 300.0, 0.3f), b = tone (6.0, 44100.0, 467.0, 0.3f); auto s = song (a, 120.0f, 0.0f, 0);
            auto& c = s->patterns[0].clips; c[0].length = 2.0; c[0].fadeOut = fo; AudioClip k = c[0]; k.row = 16; k.src = same ? a : b; k.from = same ? 2.0 : 0.5; k.length = 2.0; k.fadeIn = f; k.cross = cross; k.fadeOut = 0.01f; c.push_back (k); return s;
        };
        auto s = two (true, 0.4f, false, 0.0f); const auto x = hqStereo (*s, 4.0, r); double lo = 9, hi = 0;
        for (int i = 80000; i < 110000; i += 2205) { const double e = hqRms (x, (size_t) i, (size_t) i + 2205); lo = juce::jmin (lo, e); hi = juce::jmax (hi, e); }
        const double mid = hqRms (x, 88200 + 8820 - 1000, 88200 + 8820 + 1000);
        auto p = two (true, 0.4f, true, 0.0f); auto whole = song (tone (6.0, 44100.0, 300.0, 0.3f), 120.0f, 0.0f, 0); whole->patterns[0].clips[0].length = 4.0; const auto y = hqStereo (*p, 4.2, r), z = hqStereo (*whole, 4.2, r);
        auto n = two (false, 0.4f, false, 0.0f); const auto v = hqStereo (*n, 4.0, r); const double dip = hqRms (v, 88200 + 600, 88200 + 1600);
        line ("clips: a crossfade keeps the level, also of two halves of one sound (and without it there is a hole)", lo > hi * 0.9 && mid > hi * 0.9 && hqDiff (y, z, 0, 88200 + 40000) < 2.0e-4 && dip < 0.05, num (lo / hi) + ", halves " + num (hqDiff (y, z, 0, 88200 + 40000), 6) + ", without " + num (dip, 3));
        WorkRun w (*s); w.run (2.1); w.e->stop(); const auto tail = w.run (0.2); WorkRun w2 (*n); w2.run (1.9); w2.e->stop(); const auto t2 = w2.run (0.2); line ("clips: stopping during a crossfade is quick", hqRms (tail, 1000, 8000) < 4.0 * hqRms (t2, 1000, 8000) + 1.0e-5, num (hqRms (tail, 1000, 8000), 6) + ", an ordinary stop " + num (hqRms (t2, 1000, 8000), 6));
    }
    {   // in the file
        auto s = song (tone (1.0, 44100.0, 300.0), 120.0f, 98.5f, 3); s->patterns[0].clips[0].cross = true; auto q = std::make_unique<Song>(); q->fromVar (juce::JSON::parse (juce::JSON::toString (s->toVar())));
        auto o = song (tone (1.0, 44100.0, 300.0), 120.0f, 0.0f, 0); const auto txt = juce::JSON::toString (Song::patternToVar (o->patterns[0]));
        line ("clips: kept in the song", q->patterns[0].clips.size() == 1 && q->patterns[0].clips[0].same (s->patterns[0].clips[0]) && ! txt.contains ("\"bpm\"") && ! txt.contains ("\"how\"") && clipHash (s->patterns[0].clips[0]) != clipHash (o->patterns[0].clips[0]));
    }
    {   // the lanes: lengths in rows, splitting, following
        auto sp = song (tone (8.0, 44100.0, 300.0), 120.0f, 0.0f, 0); Song& s = *sp; auto eng = std::make_unique<Engine> (s); TrackerGrid grid (s, *eng); LaneView lv (s, *eng, grid); lv.setSize (1200, 400); lv.refresh(); lv.testPickAudio (0, 0);
        const float w0 = lv.testAudioRect (0, 2, 0).getWidth(); lv.testTempo (120.0f); s.bpm = 60.0f; const float w1 = lv.testAudioRect (0, 2, 0).getWidth(); s.patterns[0].clips[0].bpm = 0.0f; const float w2 = lv.testAudioRect (0, 2, 0).getWidth(); s.patterns[0].clips[0].bpm = 120.0f;
        const bool split = lv.testSplitAudio (16.0) && s.patterns[0].clips.size() == 2 && std::abs (s.patterns[0].clips[0].length - 2.0) < 1.0e-9 && s.patterns[0].clips[1].from == 2.0 && s.patterns[0].clips[1].bpm == 120.0f;
        lv.testPickAudio (0, 1); const bool cr = lv.testCross (true, 0.2f) && s.patterns[0].clips[1].cross && s.patterns[0].clips[1].fadeIn == 0.2f && s.patterns[0].clips[0].fadeOut == 0.0f;
        lv.testCross (false, 0.0f); const bool off = ! s.patterns[0].clips[1].cross && s.patterns[0].clips[0].fadeOut > 0.0f; lv.testPickAudio (0, 0); const bool none = ! lv.testCross (true, 0.2f);
        lv.testTempo (0.0f, 32); const bool rows = std::abs (s.patterns[0].clips[0].length / s.secondsPerRow (s.patterns[0].clips[0]) - 32.0) < 1.0e-4;
        line ("clips: in the lanes the length in rows stays, a split and a crossfade know the tempo of the clip", std::abs (w1 - w0) < 1.0f && std::abs (w2 - w0 * 0.5f) < 1.0f && split && cr && off && none && rows, num (w0, 0) + " " + num (w1, 0) + " " + num (w2, 0) + " " + juce::String ((int) split) + juce::String ((int) cr) + juce::String ((int) off) + juce::String ((int) none) + juce::String ((int) rows));
    }
    return log;
}

static juce::String ftWorkRecord()
{
    juce::String log;
    auto line = [&log] (const juce::String& what, bool ok, const juce::String& detail = {}) { log << "work: " << what << ": " << (ok ? "OK" : "FAIL") << (detail.isEmpty() ? juce::String() : " (" + detail + ")") << juce::newLine; };
    auto num = [] (double v, int d = 2) { return juce::String (v, d); };
    // a song with a different sound on every beat; the "microphone" hears what the song plays, `late` samples later
    auto song = [] { auto sp = std::make_unique<Song>(); ftBase (*sp, 16, 1); sp->bpm = 125.0f; sp->numTracks = 4; sp->masterVol = 1.0f; Instrument in = defaultSynth (0); in.wave = Instrument::Saw; in.attack = 0; in.decay = 0.2f; in.sustain = 0.1f; in.release = 0.05f; in.gain = 0.5f; sp->instruments[0] = in; sp->tracks[0].inst = 0; for (int b = 0; b < 4; ++b) sp->patterns[0].at (b * 4, 0) = { 57 + b * 3, 0, kNone, 0, 0 }; return sp; };
    struct Rig
    {
        Song& s; std::unique_ptr<Engine> e; MetronomeSource click; TakeRecorder rec; std::vector<float> tape, heard; int late; int block;
        Rig (Song& sg, int lateBy, int blk) : s (sg), e (std::make_unique<Engine> (sg)), click (*e), late (lateBy), block (blk)
        {
            e->prepareToPlay (block, 44100.0); click.volume = 0.5f;
            rec.song.play = [this] (int bars, bool rep) { e->stop(); e->loopPattern = rep; e->muteClips = 2; e->playCounted (0, 0, bars); };
            rec.song.stop = [this] { e->stop(); e->loopPattern = false; e->muteClips = -1; };
            rec.song.played = [this] { return e->isPlaying() ? e->samplesPlayed() : (juce::int64) 0; };
            rec.song.rounds = [this] { return e->roundStarts(); };
            rec.song.row = [] (bool) { return 0; };
            tape.assign ((size_t) late, 0.0f);
        }
        void run (double secs)
        {
            juce::AudioBuffer<float> b (2, block), in (2, block), o (2, block);
            for (int at = 0; at < (int) (secs * 44100.0); at += block)
            {
                b.clear(); click.getNextAudioBlock ({ &b, 0, block });
                for (int i = 0; i < block; ++i) tape.push_back (b.getSample (0, i));
                const size_t from = tape.size() - (size_t) block - (size_t) late;
                for (int i = 0; i < block; ++i) { in.setSample (0, i, tape[from + (size_t) i]); in.setSample (1, i, -tape[from + (size_t) i]); }
                o.clear(); rec.process (in.getArrayOfReadPointers(), 2, o.getArrayOfWritePointers(), 2, block, 44100.0, 2);
                for (int i = 0; i < block; ++i) heard.push_back (o.getSample (0, i));
                if ((at / block) % 7 == 0) rec.drain();
            }
        }
    };
    std::vector<float> r;
    auto ref = song(); const auto plain = hqStereo (*ref, 4.0, r, 441);
    const auto fits = [&] (const RecTake& t, double secs, double at = 0.0) { double worst = 0.0; const int l0 = (int) std::llround (t.lead * 44100.0), a = (int) std::llround (at * 44100.0); for (int i = 0; i < (int) (secs * 44100.0); ++i) { const int k = l0 + a + i; if (k >= (int) t.ch[0].size()) return 9.0; worst = juce::jmax (worst, (double) std::abs (t.ch[0][(size_t) k] - plain[(size_t) (a + i)])); } return worst; };
    for (int bars : { 0, 1, 2 })
    {
        auto s = song(); Rig g (*s, 700, 441); g.rec.start (44100.0, 2, true, bars, false); g.run (0.3); const bool wait = g.rec.waiting() == (bars > 0); const double before = g.rec.seconds(); g.run (bars * 1.92 + 1.7);
        const int n = g.rec.stop (700); const double want = bars * 1.92 + 700.0 / 44100.0;
        line ("recording: " + juce::String (bars) + " bars are counted, then the song starts to the sample, and the take lies right on it", n == 1 && wait && (bars == 0 || before == 0.0) && std::abs (g.rec.takes[0].lead - want) < 20.0 / 44100.0 && fits (g.rec.takes[0], 1.0, 0.45) < 1.0e-4, "starts at " + num (g.rec.takes.empty() ? 0.0 : g.rec.takes[0].lead, 4) + " s (" + num (want, 4) + "), off by " + num (g.rec.takes.empty() ? 9.0 : fits (g.rec.takes[0], 1.0, 0.45), 6));
        if (bars == 1)
        {   // four clicks, the first one higher; they are heard with the metronome off
            std::vector<double> on; int quiet = 9999; for (int i = 700; i < 700 + (int) (1.90 * 44100.0); ++i) { if (std::abs (g.tape[(size_t) i]) < 0.02f) ++quiet; else { if (quiet > 4000) on.push_back ((i - 700) / 44100.0); quiet = 0; } }
            line ("recording: the count is the metronome, also when that is off", on.size() == 4 && std::abs (on[1] - 0.48) < 0.002 && std::abs (on[3] - 1.44) < 0.002, juce::String ((int) on.size()) + " clicks");
        }
    }
    {   // stopped during the count: nothing is kept, nothing plays on
        auto s = song(); Rig g (*s, 0, 256); g.rec.start (44100.0, 1, true, 2, false); g.run (1.0); const int n = g.rec.stop (0); const size_t at = g.tape.size(); g.run (4.0); float pk = 0; for (size_t i = at + 4410; i < g.tape.size(); ++i) pk = juce::jmax (pk, std::abs (g.tape[i]));
        line ("recording: stopped during the count nothing is kept", n == 0 && g.rec.takes.empty() && ! g.e->isPlaying() && ! g.e->isCounting() && pk < 0.001f);
    }
    auto s = song(); Rig g (*s, 500, 480);   // the pattern goes round: 1.92 s
    g.rec.start (44100.0, 1, true, 1, true); g.run (1.92 * 4 + 1.3); const int n = g.rec.stop (500); const auto& tk = g.rec.takes;
    const bool rounds = n == 4 && tk.size() == 4 && std::abs (tk[0].length - 1.92) < 1.0e-3 && std::abs (tk[2].length - 1.92) < 1.0e-3 && tk[3].length > 1.2 && tk[3].length < 1.4 && tk[3].name == "Take 4" && tk[1].row == 0;
    double off = 0.0; if (rounds) for (int q = 0; q < 4; ++q) { const int l0 = (int) std::llround (tk[(size_t) q].lead * 44100.0); for (int i = 0; i < 30000; ++i) off = juce::jmax (off, (double) std::abs (tk[(size_t) q].ch[0][(size_t) (l0 + i)] - (q == 0 ? plain[(size_t) i] : tk[1].ch[0][(size_t) ((int) std::llround (tk[1].lead * 44100.0) + i)]))); }
    line ("recording: a pattern that repeats gives a take for every round, all in the same place", rounds && off < 2.0e-3, juce::String (n) + " takes, off by " + num (off, 5));
    {   // monitoring and listening to a take
        g.heard.clear(); g.run (0.2); const double quiet = hqRms (g.heard, 0, g.heard.size()); g.heard.clear(); g.rec.hear (0); g.run (0.5); const auto h = g.heard; double d = 0; const int l0 = (int) std::llround (tk[0].lead * 44100.0); for (int i = 0; i < 20000; ++i) d = juce::jmax (d, (double) std::abs (h[(size_t) i] - tk[0].ch[0][(size_t) (l0 + i)]));
        g.run (2.0); const bool ended = g.rec.hearing() < 0; g.e->play (0, 0); g.run (0.1); g.heard.clear(); g.rec.monitor = true; const size_t t0 = g.tape.size(); g.run (0.4); double m = 0; for (size_t i = 1000; i < g.heard.size(); ++i) m = juce::jmax (m, (double) std::abs (g.heard[i] - 0.7f * g.tape[t0 + i - 500])); g.e->stop();
        line ("recording: you hear yourself only when you ask for it, and a take plays on its own", quiet == 0.0 && d < 1.0e-5 && ended && m < 1.0e-5, num (quiet, 6) + " " + num (d, 6) + " " + num (m, 6));
        g.rec.monitor = false; g.rec.remove (1); line ("recording: a take can be thrown away", tk.size() == 3 && tk[1].name == "Take 3" && g.rec.chosen == 2);
    }
    {   // on the track: the takes go along, another one plays in the same place, also in a part that was cut off
        auto q = song(); q->tracks[2].vol = 1.0f; auto e = std::make_unique<Engine> (*q); TrackerGrid grid (*q, *e); LaneView lv (*q, *e, grid); lv.setSize (1200, 400); lv.refresh();
        auto level = [] (float v, double lead) { juce::AudioBuffer<float> b (1, (int) ((lead + 1.92) * 44100.0)); for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, i < (int) (lead * 44100.0) ? 0.0f : v * (float) std::sin (i * 0.05)); return ClipAudio::make ("Take", std::move (b), 44100.0); };
        lv.addTakes ({ { level (0.1f, 0.30), 0.30 }, { level (0.2f, 0.05), 0.05 }, { level (0.4f, 1.00), 1.00 } }, 1, 0.0, 2, 0, 4, 125.0f);
        auto& cl = q->patterns[0].clips; const bool put = cl.size() == 1 && cl[0].numTakes() == 3 && cl[0].take == 1 && cl[0].row == 4 && cl[0].from == 0.05 && cl[0].bpm == 125.0f;
        lv.testPickAudio (0, 0); lv.testSplitAudio (8.0); const bool two = cl.size() == 2 && cl[1].numTakes() == 3; lv.testPickAudio (0, 1); lv.testTake (2); const bool sw = cl[1].take == 2 && cl[1].row == 8 && std::abs (cl[1].from - 1.48) < 1.0e-6 && cl[0].take == 1 && cl[0].src->id == (*cl[0].takes)[1].src->id;
        auto back = std::make_unique<Song>(); back->fromVar (juce::JSON::parse (juce::JSON::toString (q->toVar()))); const bool file = back->patterns[0].clips.size() == 2 && back->patterns[0].clips[1].same (cl[1]) && back->patterns[0].clips[0].numTakes() == 3 && (*back->patterns[0].clips[0].takes)[0].src->audio.getNumSamples() > 44100;
        lv.testTake (-1); const bool only = cl[1].numTakes() == 1 && cl[0].numTakes() == 3; lv.undo(); const bool un = cl[1].numTakes() == 3 && cl[1].take == 2;
        lv.addTakes ({ { level (0.3f, 0.2), 0.2 } }, 0, 0.0, 2, 0, 8, 125.0f); const AudioClip* k = nullptr; for (auto& c : cl) if (c.row == 8) k = &c;
        const bool merged = k != nullptr && k->numTakes() == 4 && k->take == 3 && std::abs ((*k->takes)[1].lead - 0.53) < 1.0e-6 && std::abs ((*k->takes)[2].lead - 1.48) < 1.0e-6;
        line ("takes: they go along onto the track, a part can have another one, and recording again adds to them", put && two && sw && file && only && un && merged, juce::String ((int) put) + juce::String ((int) two) + juce::String ((int) sw) + juce::String ((int) file) + juce::String ((int) only) + juce::String ((int) un) + juce::String ((int) merged));
        {   // a damaged (or made-up) file: nothing is read past the end, what is left is used
            auto v = juce::JSON::parse (juce::JSON::toString (q->toVar())); bool sane = true; int n = 0;
            for (const char* bad : { "[[1],[2]]", "[1,2,3]", "[null,\"x\",{}]", "[[]]", "{}", "[[1e30,1e300],[\"a\",\"b\"]]" })
            {
                for (auto& p : *v["patterns"].getArray()) if (auto* ca = p["clips"].getArray()) for (auto& c : *ca) if (auto* o = c.getDynamicObject()) { o->setProperty ("takes", juce::JSON::parse (bad)); ++n; }
                auto b = std::make_unique<Song>(); b->fromVar (v); for (auto& p : b->patterns) for (auto& c : p.clips) sane = sane && c.takes == nullptr && c.src != nullptr;
            }
            v.getDynamicObject()->setProperty ("midiMap", juce::JSON::parse ("[[1],5,null,[1,2,0,9999,0],[99,2,0,1,0],[1,700,0,1,0],[1,21,0,2,0]]"));
            auto b = std::make_unique<Song>(); b->fromVar (v);
            line ("a damaged file: broken takes and broken MIDI controls are left out", sane && n > 0 && b->midiMap.size() == 1, juce::String (n) + " clips, " + juce::String ((int) b->midiMap.size()) + " controls");
        }
    }
    return log;
}

static juce::String ftWork()
{
    return ftWorkLanes() + ftWorkTracks() + ftWorkMidi() + ftWorkClips() + ftWorkRecord();
}
}
