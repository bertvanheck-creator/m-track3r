#pragma once
// Developer self-test of the session view's engine and song side (--test-session FILE; also part of --test-features): clips on their own loops,
// launch quantisation, stops, scenes, deactivated clips, the song file, column shifts, clip moves and the recording turned into slots.
#include "FeatureTest.h"
#include "Session.h"

namespace tk
{
struct SsRun { std::vector<float> out; juce::int64 voices = 0, endRow = 0; std::vector<Engine::SessEvt> log; int playingAtEnd0 = -9, playingAtEnd1 = -9; };

inline SsRun ssRun (Song& s, double secs, std::function<void (Engine&, double)> hook, bool record = true)
{
    auto eh = std::make_unique<Engine> (s);
    Engine& e = *eh;
    e.prepareToPlay (512, 44100.0);
    e.sessRecord = record;
    e.playSession();
    SsRun r;
    juce::AudioBuffer<float> buf (2, 512);
    for (double t = 0; t < secs; t += 512.0 / 44100.0)
    {
        if (hook) hook (e, t);
        buf.clear();
        juce::AudioSourceChannelInfo info (&buf, 0, 512);
        e.getNextAudioBlock (info);
        for (int i = 0; i < 512; ++i) r.out.push_back (0.5f * (buf.getSample (0, i) + buf.getSample (1, i)));
    }
    r.voices = e.getVoicesStarted();
    r.playingAtEnd0 = e.getClipPlaying (0); r.playingAtEnd1 = e.getClipPlaying (1);
    r.log = e.sessLog;
    e.stop();
    r.endRow = e.getSessionEndRow();
    return r;
}

// 240 bpm, 4 rows per beat: a row is 62.5 ms, a bar (16 rows) one second. Pattern 0: 16 rows, track 0 sounds every 4 rows. Pattern 1: 8 rows,
// track 1 sounds every 2 rows. Pattern 2: 16 rows, track 0 sounds on rows 0 and 8. Scene 0 = patterns 0 + 1, scene 1 = pattern 2 on track 0 only.
inline void ssSong (Song& s)
{
    ftBase (s, 16, 1);
    s.patterns.emplace_back (8); s.patterns.emplace_back (16);
    s.tracks[1].inst = 0;
    auto note = [] (Pattern& p, int row, int track) { p.at (row, track).note = 60; p.at (row, track).inst = 0; };
    for (int r : { 0, 4, 8, 12 }) note (s.patterns[0], r, 0);
    for (int r : { 0, 2, 4, 6 }) note (s.patterns[1], r, 1);
    for (int r : { 0, 8 }) note (s.patterns[2], r, 0);
    s.scenes.clear();
    Scene a; a.clip[0] = 0; a.clip[1] = 1; Scene b; b.clip[0] = 2;
    s.scenes.push_back (a); s.scenes.push_back (b);
    s.sessionQuant = 2;
}

inline juce::String runSessionTests()
{
    juce::String log = "---- session view\n";
    juce::StringArray bad;
    auto sp = std::make_unique<Song>();
    Song& s = *sp;

    // each clip loops on its own length
    {
        ssSong (s);
        const auto r0 = ssRun (s, 3.99, [] (Engine& e, double t) { if (t < 0.001) e.launchClip (0, 0); });
        const auto r1 = ssRun (s, 3.99, [] (Engine& e, double t) { if (t < 0.001) e.launchClip (1, 1); });
        const auto rb = ssRun (s, 3.99, [] (Engine& e, double t) { if (t < 0.001) { e.launchClip (0, 0); e.launchClip (1, 1); } });
        if (r0.voices != 16) bad.add ("16-row clip: " + juce::String (r0.voices) + " notes in 4 s (want 16)");
        if (r1.voices != 32) bad.add ("8-row clip: " + juce::String (r1.voices) + " notes in 4 s (want 32)");
        if (rb.voices != 48) bad.add ("both clips: " + juce::String (rb.voices) + " notes (want 48)");
        if (r0.playingAtEnd0 != 0 || r1.playingAtEnd1 != 1) bad.add ("getClipPlaying");
        log << "two clips loop on their own length (16 rows: 16 notes, 8 rows: 32, together 48 in 4 s)\n";
    }
    // quantise
    {
        ssSong (s);
        auto at = [] (const SsRun& r, int leader, int idx = 0) { int k = 0; for (auto& e : r.log) if (e.leader == leader && k++ == idx) return (int) e.row; return -99; };
        s.sessionQuant = 2;   // bar
        const auto a = ssRun (s, 2.4, [] (Engine& e, double t) { static bool d = false; if (t < 0.001) d = false; if (t < 0.001) e.launchClip (0, 0); if (! d && t >= 0.3) { d = true; e.launchClip (1, 1); } });
        s.sessionQuant = 0;   // next row
        const auto b = ssRun (s, 2.4, [] (Engine& e, double t) { static bool d = false; if (t < 0.001) d = false; if (t < 0.001) e.launchClip (0, 0); if (! d && t >= 0.3) { d = true; e.launchClip (1, 1); } });
        s.sessionQuant = 1;   // beat
        const auto c = ssRun (s, 2.4, [] (Engine& e, double t) { static bool d = false; if (t < 0.001) d = false; if (t < 0.001) e.launchClip (0, 0); if (! d && t >= 0.3) { d = true; e.launchClip (1, 1); } });
        s.sessionQuant = 5;   // end of the clip (the 16-row clip of track 0 is playing; a clip on track 1 starts at once, it has nothing playing)
        const auto d = ssRun (s, 2.4, [] (Engine& e, double t) { static bool x = false; if (t < 0.001) x = false; if (t < 0.001) e.launchClip (0, 0); if (! x && t >= 0.3) { x = true; e.launchClip (0, 2); } });
        if (at (a, 0) != 0 || at (a, 1) != 16) bad.add ("bar quantise: clip 2 started on row " + juce::String (at (a, 1)) + " (want 16)");
        if (at (b, 1) != 5) bad.add ("no quantise: started on row " + juce::String (at (b, 1)) + " (want 5)");
        if (at (c, 1) != 8) bad.add ("beat quantise: started on row " + juce::String (at (c, 1)) + " (want 8)");
        if (at (d, 0, 1) != 16) bad.add ("clip-end quantise: the next clip started on row " + juce::String (at (d, 0, 1)) + " (want 16)");
        log << "launch quantise: bar -> row 16, none -> row 5, beat -> row 8, end of clip -> row 16\n";
    }
    // stop, scene launch
    {
        ssSong (s); s.sessionQuant = 2;
        const auto a = ssRun (s, 3.0, [] (Engine& e, double t) { static bool d = false; if (t < 0.001) { d = false; e.launchClip (0, 0); } if (! d && t >= 1.2) { d = true; e.stopClip (0); } });
        const auto early = ssRun (s, 1.99, [] (Engine& e, double t) { static bool d = false; if (t < 0.001) { d = false; e.launchClip (0, 0); } if (! d && t >= 1.2) { d = true; e.stopClip (0); } });
        const bool stopRow = a.log.size() == 2 && a.log[1].row == 32 && a.log[1].pat == -1;
        if (! stopRow) bad.add ("stop: not logged on row 32");
        if (a.voices != early.voices) bad.add ("stop: notes went on after the stop (" + juce::String (a.voices) + " vs " + juce::String (early.voices) + ")");
        if (a.playingAtEnd0 != -1) bad.add ("stop: the track still shows a clip");
        const auto sc = ssRun (s, 3.2, [] (Engine& e, double t) { static bool d = false; if (t < 0.001) { d = false; e.launchScene (0); } if (! d && t >= 1.2) { d = true; e.launchScene (1); } });
        bool ok = sc.log.size() == 4;   // scene 0: two starts at row 0; scene 1: track 0 -> pattern 2, track 1 stops (it has no clip there), both on row 32
        int got = 0; for (auto& e : sc.log) if (e.row == 0 && ((e.leader == 0 && e.pat == 0) || (e.leader == 1 && e.pat == 1))) ++got; else if (e.row == 32 && ((e.leader == 0 && e.pat == 2) || (e.leader == 1 && e.pat == -1))) ++got;
        if (! ok || got != 4) bad.add ("scene launch: log " + juce::String ((int) sc.log.size()) + " events, " + juce::String (got) + " as expected");
        log << "stop waits for the bar; a scene starts its clips together and stops the tracks it has no clip for\n";
    }
    // the transport starts with the first launch; the screen does not follow a song position
    {
        ssSong (s);
        auto eh = std::make_unique<Engine> (s); Engine& e = *eh; e.prepareToPlay (512, 44100.0);
        const bool before = e.isPlaying();
        e.launchClip (0, 0);
        if (before || ! e.isPlaying() || ! e.sessionMode.load() || ! e.isLive()) bad.add ("the first launch does not start the transport in session mode");
        e.play (0, 0);
        if (e.sessionMode.load() || e.isLive()) bad.add ("playing the song does not leave session mode");
        e.launchClip (0, 0); e.stop();
        if (e.isPlaying() || e.sessionMode.load() || e.getClipPlaying (0) != -1) bad.add ("stop does not clear the session state");
        log << "the first launch starts the transport; Play leaves session mode; Stop clears it\n";
    }
    // deactivated clips, in the session player and in the song player
    {
        ssSong (s); s.patterns[0].off[0] = true;
        const auto a = ssRun (s, 2.0, [] (Engine& e, double t) { if (t < 0.001) e.launchClip (0, 0); });
        if (a.voices != 0 || ftRms (a.out, 0.0, 2.0) > 1e-6f) bad.add ("deactivated clip made sound in the session");
        s.order.assign (1, 0);
        const auto offSong = ftRender (s, 1.5);
        s.patterns[0].off.reset();
        const auto onSong = ftRender (s, 1.5);
        if (ftRms (offSong, 0.0, 1.5) > 1e-6f || ftRms (onSong, 0.0, 1.5) < 0.005f) bad.add ("deactivated clip in the song player: off " + juce::String (ftRms (offSong, 0.0, 1.5)) + ", on " + juce::String (ftRms (onSong, 0.0, 1.5)));
        log << "a deactivated clip is silent in both players, and plays again when activated\n";
    }
    // clips on joined columns, lanes of a clip
    {
        ssSong (s);
        s.patterns[1].off[1] = true; s.patterns[0].colour = 7;
        s.insertColumn (0);   // the old track 1 becomes lane 2
        if (s.scenes[0].clip[1] != -1 || s.scenes[0].clip[2] != 1 || s.scenes[0].clip[0] != 0) bad.add ("insertColumn: the scenes did not move with the lanes");
        if (s.patterns[1].off[1] || ! s.patterns[1].off[2]) bad.add ("insertColumn: the deactivated bit did not move");
        const auto a = ssRun (s, 3.99, [] (Engine& e, double t) { if (t < 0.001) e.launchClip (0, 0); });   // track 0 now has two columns; pattern 0 only has notes in column 0
        if (a.voices != 16) bad.add ("a clip with an extra column: " + juce::String (a.voices) + " notes (want 16)");
        s.removeColumn (0);
        if (s.scenes[0].clip[1] != 1 || s.scenes[0].clip[2] != -1 || ! s.patterns[1].off[1]) bad.add ("removeColumn: the scenes did not move back");
        log << "adding / removing a note column moves the clips and the deactivated bits with their tracks\n";
    }
    // the song file
    {
        ssSong (s); s.sessionQuant = 4; s.scenes[1].name = "Drop"; s.patterns[2].colour = 3; s.patterns[0].off[0] = true; s.patterns[0].off[5] = true;
        auto sp2 = std::make_unique<Song>();
        const bool ok = sp2->fromVar (s.toVar());
        bool same = ok && sp2->scenes.size() == 2 && sp2->sessionQuant == 4 && sp2->scenes[1].name == "Drop" && sp2->patterns[2].colour == 3 && sp2->patterns[0].colour == -1
                    && sp2->patterns[0].off[0] && sp2->patterns[0].off[5] && ! sp2->patterns[0].off[1];
        for (int sc = 0; same && sc < 2; ++sc) for (int t = 0; t < kMaxTracks; ++t) same = same && sp2->scenes[(size_t) sc].clip[(size_t) t] == s.scenes[(size_t) sc].clip[(size_t) t];
        if (! same) bad.add ("save / load lost scenes, quantise, colours or deactivated clips");
        auto sp3 = std::make_unique<Song>(); ssSong (*sp3); sp3->scenes.clear();
        auto sp4 = std::make_unique<Song>();
        if (! sp4->fromVar (sp3->toVar()) || ! sp4->scenes.empty()) bad.add ("a song without scenes loads with scenes");
        log << "scenes, quantise, clip colours and deactivated clips survive save and load (and an old song has no scenes)\n";
    }
    // scenes from the arrangement
    {
        ssSong (s); s.order = { 0, 1, 0, 2 };
        s.scenesFromArrangement();
        if (s.scenes.size() != 3 || s.scenes[0].clip[0] != 0 || s.scenes[1].clip[1] != 1 || s.scenes[2].clip[0] != 2 || s.scenes[0].clip[1] != -1) bad.add ("scenes from the arrangement");
        log << "scenes from the arrangement: one per different pattern, a clip where it has notes\n";
    }
    // moving, copying, creating, unique, capture
    {
        ssSong (s);
        const size_t np = s.patterns.size();
        const bool same = sessionMoveClip (s, 0, 0, 1, 0, true) && s.scenes[1].clip[0] == 0 && s.scenes[0].clip[0] == 0 && s.patterns.size() == np;   // same track: the reference is copied
        const bool mv = sessionMoveClip (s, 1, 0, 0, 0, false) && s.scenes[1].clip[0] == -1;
        const bool cross = sessionMoveClip (s, 0, 0, 1, 2, true);   // to track 2: the notes are copied into a new pattern
        const int cp = s.scenes[1].clip[2];
        const bool cells = cross && cp >= (int) np && s.patterns[(size_t) cp].at (4, 2).note == 60 && s.patterns[(size_t) cp].at (4, 0).note == kNone && s.patterns[0].at (4, 0).note == 60;
        const int nc = sessionCreateClip (s, 1, 3);
        const bool created = nc >= 0 && s.patterns[(size_t) nc].numRows == 16 && s.scenes[1].clip[3] == nc;
        const int uq = sessionMakeUnique (s, 0, 0);
        const bool unique = uq >= 0 && uq != 0 && s.scenes[0].clip[0] == uq && s.patterns[(size_t) uq].at (4, 0).note == 60;
        sessionCaptureScene (s, [] (int t) { return t == 0 ? 2 : t == 1 ? 1 : -1; }, 1);
        const bool cap = s.scenes.size() == 3 && s.scenes[1].clip[0] == 2 && s.scenes[1].clip[1] == 1 && s.scenes[1].clip[2] == -1;
        if (! same || ! mv || ! cells || ! created || ! unique || ! cap) bad.add (juce::String ("clip edits: same-track ") + (same ? "ok" : "bad") + ", move " + (mv ? "ok" : "bad") + ", cross-track " + (cells ? "ok" : "bad")
                                                                                 + ", create " + (created ? "ok" : "bad") + ", unique " + (unique ? "ok" : "bad") + ", capture " + (cap ? "ok" : "bad"));
        log << "clip edits: move / copy inside a track, copy to another track (new pattern), create, make unique, capture\n";
    }
    // the recording becomes slots, and they sound like the performance
    {
        ssSong (s); s.sessionQuant = 2; s.order.clear();
        auto script = [] (Engine& e, double t)
        {
            static int step = 0;
            if (t < 0.001) step = 0;
            if (step == 0 && t >= 0.0) { step = 1; e.launchScene (0); }
            if (step == 1 && t >= 1.3) { step = 2; e.launchScene (1); }      // row 32
            if (step == 2 && t >= 2.7) { step = 3; e.stopAllClips(); }       // row 48
        };
        const auto perf = ssRun (s, 3.95, script);
        const int added = sessionLogToArrangement (s, perf.log, perf.endRow);
        if (added < 1 || s.order.empty()) bad.add ("recording: nothing was added (" + juce::String (added) + ")");
        else
        {
            const auto arr = ftRender (s, 3.95);
            const size_t n = (size_t) (3.8 * 44100.0);
            double worst = 0.0;
            for (size_t i = 0; i < n && i < arr.size() && i < perf.out.size(); ++i) worst = juce::jmax (worst, (double) std::abs (arr[i] - perf.out[i]));
            const float rms = ftRms (perf.out, 0.0, 3.8);
            if (worst > 1.0e-4 || rms < 0.005f) bad.add ("recording: the slots do not sound like the performance (largest difference " + juce::String (worst, 6) + ", level " + juce::String (rms, 4) + ")");
            int len = 0; for (int pi : s.order) len += s.patterns[(size_t) pi].numRows;
            if (len != (int) perf.endRow - (int) perf.log.front().row) bad.add ("recording: " + juce::String (len) + " rows for a performance of " + juce::String ((int) perf.endRow) + " rows");
        }
        log << "a recorded performance becomes " << added << " slots that sound like it (largest difference below 1e-4)\n";
    }
    // the loop brace of the lane view: the song stays inside slots loopFrom..loopTo
    {
        ftBase (s, 16, 1);
        s.patterns.emplace_back (16); s.patterns.emplace_back (16);
        s.order = { 0, 1, 2 };
        auto eh = std::make_unique<Engine> (s); Engine& e = *eh;
        e.prepareToPlay (512, 44100.0);
        e.loopFrom = 1; e.loopTo = 1;
        e.play (0, 0);
        juce::AudioBuffer<float> buf (2, 512);
        int slotAtTwoSeconds = -1;
        bool left = false;
        for (double t = 0; t < 5.5; t += 512.0 / 44100.0)
        {
            buf.clear(); juce::AudioSourceChannelInfo info (&buf, 0, 512); e.getNextAudioBlock (info);
            if (t > 1.2 && e.getOrderPos() != 1) left = true;
            if (t > 2.0 && slotAtTwoSeconds < 0) slotAtTwoSeconds = e.getOrderPos();
        }
        if (! e.isPlaying() || left || slotAtTwoSeconds != 1) bad.add ("loop brace: slot " + juce::String (slotAtTwoSeconds) + ", still playing " + juce::String ((int) e.isPlaying()) + ", left the loop " + juce::String ((int) left));
        e.loopFrom = -1; e.loopTo = -1;
        log << "the loop brace keeps the song inside its slots (5 s after the start it is still on slot 1)\n";
    }
    log << (bad.isEmpty() ? "" : "  FAIL: " + bad.joinIntoString (" | ")) << "\n";
    return log;
}
}
