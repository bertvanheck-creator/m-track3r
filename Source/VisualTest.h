#pragma once
#include "VisualWindow.h"

// Developer checks of the Visual synth.
//   runVisualLogicTests()   no graphics: settings, song file, presets, and the driver that listens (part of --test-features)
//   VisualSelfTest          the drawing itself, on this computer's graphics card, and the windows (--test-visuals FOLDER: a report and pictures)
namespace tk
{
//==============================================================================
// The rig (0.3.223 - 0.3.228): macros, modulation, following the song, Vxx, mutate / morph, the live mode, own presets, the video encoder
inline juce::String runVisualRigTests()
{
    juce::String log;
    auto check = [&log] (const juce::String& what, bool ok, const juce::String& detail = {})
    {
        log << "visual synth: " << what << (ok ? " OK" : " FAIL") << (detail.isEmpty() ? juce::String() : "  (" + detail + ")") << "\n";
    };
    static std::array<float, VisualDriver::kSamples> silence {};
    // a song of three parts of 4 beats (16 rows at 4 rows per beat, 120 bpm): Intro, Verse, Chorus
    auto makeSong = [] (Song& song)
    {
        song.patterns.clear();
        const char* names[] = { "Intro", "Verse", "Chorus" };
        for (int i = 0; i < 3; ++i) { Pattern p; p.resize (16); p.section = names[i]; song.patterns.push_back (p); }
        song.order = { 0, 1, 2 };
        song.lpb = 4; song.bpm = 120.0f;
    };
    // one step of the brain at a beat of the song (or idle)
    auto stepAt = [] (VisualBrain& b, const VisualSettings& base, const VisualRig& rig, const VisSongMap& map, VisLiveState& live, double beat, bool playing, float dt,
                      std::array<float, kMaxTracks> tracks = {})
    {
        VisInputs in;
        in.l = silence.data(); in.r = silence.data();
        in.sampleRate = 44100.0; in.dt = dt; in.bpm = 120.0f; in.tracks = tracks;
        in.playing = playing;
        if (playing)
        {
            int o = 0;
            for (int i = 0; i < (int) map.orderStart.size(); ++i) if (map.orderStart[(size_t) i] <= beat + 1.0e-9) o = i;
            const double rows = (beat - map.orderStart[(size_t) o]) * map.lpb;
            in.order = o; in.row = (int) std::floor (rows); in.frac = rows - std::floor (rows);
        }
        b.step (base, rig, map, in, live);
    };
    const float dt = 1.0f / 60.0f;   // (120 bpm: a thirtieth of a beat per step)
    auto runTo = [&] (VisualBrain& b, const VisualSettings& base, const VisualRig& rig, const VisSongMap& map, VisLiveState& live, double from, double to)
    {
        for (double beat = from; beat <= to + 1.0e-9; beat += 1.0 / 30.0) stepAt (b, base, rig, map, live, beat, true, dt);
    };

    {   // the rig is saved with the song (and not at all while it is the default)
        Song a;
        const bool plain = ! a.toVar (false).hasProperty ("visualRig");
        a.visualRig.mode = 1;
        a.visualRig.macros[3].value = 0.8f;
        a.visualRig.macros[2].links.push_back ({ vpZoom, -0.4f });
        a.visualRig.routes.push_back ({ kVisSrcTrack + 5, vpGlow, 0.6f, 10.0f, 300.0f, 0 });
        a.visualRig.routes.push_back ({ kVisSrcBar, vpScene, 1.0f, 0.0f, 180.0f, 1 });
        a.visualRig.lfos[1] = { 3, 6 };
        VisSectionLook sl; sl.section = "Chorus"; sl.lookName = visPresetName (4); sl.look = visPreset (4, {}); sl.transition = 6; sl.length = 3; sl.early = false; sl.energy = 0.85f;
        a.visualRig.sections.push_back (sl);
        a.visualRig.vTransition = 2; a.visualRig.vLength = 4;
        a.visualRig.text = { true, "Night Drive", "M-Track3r", 2, 0 };
        a.visualRig.live.deckB = visPreset (7, {}); a.visualRig.live.nameB = visPresetName (7); a.visualRig.live.fader = 0.25f; a.visualRig.live.pads[3] = "Mine";
        Song b;
        const bool loaded = b.fromVar (juce::JSON::parse (juce::JSON::toString (a.toVar (false))));
        const bool same = VisualRig::JSON (a.visualRig.toVar()) == VisualRig::JSON (b.visualRig.toVar());
        check ("the rig (mode, macros, routes, LFOs, section looks, Vxx, text, live decks and pads) is saved with the song and comes back the same", plain && loaded && same && ! b.visualRig.isDefault());
    }
    {   // macros: the middle does nothing; a knob moves its settings by part of their range; the energy of a section overrides the first one
        VisualRig rig;
        VisualSettings s = visPreset (2, {});
        const bool middle = visApplyMacros (s, rig.macros) == s;
        rig.macros[4].value = 1.0f;   // Speed: speed +0.7, spin +0.2 of the range at the end
        const auto& sp = visParams()[(size_t) vpSpeed];
        s.set (vpSpeed, sp.lo + (sp.hi - sp.lo) * 0.3f);
        const auto m = visApplyMacros (s, rig.macros);
        const float want = juce::jlimit (sp.lo, sp.hi, s.get (vpSpeed) + 0.5f * 0.7f * (sp.hi - sp.lo));
        rig.macros[4].value = 0.5f;
        rig.macros[0].value = 1.0f;
        const bool energy = visApplyMacros (s, rig.macros, 0.5f) == s && ! (visApplyMacros (s, rig.macros) == s);
        check ("macros: the middle leaves the look, a knob at the end moves its settings, a section's energy overrides the Energy knob",
               middle && std::abs (m.get (vpSpeed) - want) < 1.0e-3f && energy, juce::String (m.get (vpSpeed), 3) + " vs " + juce::String (want, 3));
    }
    {   // a route that follows a track: up at once (attack 0), back at once (release 0)
        VisualBrain b; VisualRig rig; VisSongMap map; VisLiveState live;
        VisualSettings base = visPreset (1, {});
        const auto& zp = visParams()[(size_t) vpZoom];
        base.set (vpZoom, zp.lo + (zp.hi - zp.lo) * 0.3f);
        rig.routes.push_back ({ kVisSrcTrack + 2, vpZoom, 0.5f, 0.0f, 0.0f, 0 });
        std::array<float, kMaxTracks> loud {}; loud[2] = 1.0f;
        stepAt (b, base, rig, map, live, 0, false, dt, loud);
        const float up = b.modulated().get (vpZoom), level = b.routeLevel (0);
        stepAt (b, base, rig, map, live, 0, false, dt);
        const float down = b.modulated().get (vpZoom);
        const float want = juce::jmin (zp.hi, base.get (vpZoom) + 0.5f * (zp.hi - zp.lo));
        check ("modulation: a track at full level moves its setting by the amount, and lets it go again", std::abs (up - want) < 1.0e-3f && level > 0.99f && std::abs (down - base.get (vpZoom)) < 1.0e-3f,
               juce::String (up, 3) + " / " + juce::String (down, 3));
        // a route that steps the scene on every beat, round and round
        VisualBrain b2; VisualRig rig2;
        rig2.routes.push_back ({ kVisSrcBeat, vpScene, 1.0f, 0.0f, 180.0f, 1 });
        int pulses = 0;
        for (int i = 0; i < 60 * 8; ++i)   // 8 s idle at 120 bpm: 16 beats
        {
            stepAt (b2, base, rig2, map, live, 0, false, dt);
            if (b2.sourceValue (kVisSrcBeat) >= 0.999f) ++pulses;
        }
        const int want2 = ((base.choice (vpScene) + pulses) % kNumVisDrawnScenes + kNumVisDrawnScenes) % kNumVisDrawnScenes;
        check ("modulation: a stepping route moves the scene one on every beat and wraps round", pulses >= 15 && pulses <= 17 && b2.modulated().choice (vpScene) == want2,
               juce::String (pulses) + " beats, scene " + juce::String (b2.modulated().choice (vpScene)) + " want " + juce::String (want2));
        // the LFOs: a square of a bar is high in the first half
        VisualBrain b3; VisualRig rig3; rig3.lfos[0] = { 3, 4 };
        Song song; makeSong (song);
        const auto m3 = VisSongMap::build (song);
        stepAt (b3, base, rig3, m3, live, 1.0, true, dt);
        const float hi = b3.sourceValue (kVisSrcLfo1);
        stepAt (b3, base, rig3, m3, live, 1.0 + 1.0 / 30.0, true, dt);
        for (double x = 1.0 + 2.0 / 30.0; x < 3.0; x += 1.0 / 30.0) stepAt (b3, base, rig3, m3, live, x, true, dt);
        check ("modulation: the LFOs run with the song (a square of one bar)", hi > 0.99f && b3.sourceValue (kVisSrcLfo1) < 0.01f);
    }
    {   // follow the song: early and late transitions, the type, and the energy
        Song song; makeSong (song);
        const auto map = VisSongMap::build (song);
        VisualRig rig; rig.mode = 1;
        VisSectionLook in; in.section = "Intro"; in.look = visPreset (1, {}); in.energy = 0.1f;
        VisSectionLook ve; ve.section = "Verse"; ve.look = visPreset (3, {}); ve.transition = 1; ve.length = 1; ve.early = true; ve.energy = 0.5f;
        VisSectionLook ch; ch.section = "Chorus"; ch.look = visPreset (5, {}); ch.transition = 6; ch.length = 0; ch.early = false; ch.energy = 0.9f;
        rig.sections = { in, ve, ch };
        VisualSettings base;
        VisualBrain b; VisLiveState live;
        runTo (b, base, rig, map, live, 0.0, 1.0);
        auto look = [&] (const VisSectionLook& s) { auto l = s.look; l.set (vpQuality, base.get (vpQuality)); return l; };
        const bool intro = ! b.composite().hasB && b.modulated() == visApplyMacros (look (in), rig.macros, 0.1f);
        runTo (b, base, rig, map, live, 1.0 + 1.0 / 30.0, 3.0);   // the verse comes at beat 4 over 2 beats: half way at beat 3
        const auto c1 = b.composite();
        const bool early = c1.hasB && c1.type == 1 && std::abs (c1.mix - 0.5f) < 0.05f;
        runTo (b, base, rig, map, live, 3.0 + 1.0 / 30.0, 6.0);
        const bool verse = ! b.composite().hasB && b.block() == 1;
        runTo (b, base, rig, map, live, 6.0 + 1.0 / 30.0, 8.5);   // the chorus is late: from beat 8 for 1 beat
        const auto c2 = b.composite();
        const bool late = c2.hasB && c2.type == 6 && std::abs (c2.mix - 0.5f) < 0.05f;
        runTo (b, base, rig, map, live, 8.5 + 1.0 / 30.0, 10.0);
        const bool chorus = ! b.composite().hasB && b.modulated() == visApplyMacros (look (ch), rig.macros, 0.9f);
        check ("follow the song: a look per section, an early crossfade that lands on the beat, a late Shatter after it, the energy per section",
               intro && early && verse && late && chorus,
               juce::String ((int) intro) + juce::String ((int) early) + juce::String ((int) verse) + juce::String ((int) late) + juce::String ((int) chorus) + " mix " + juce::String (c1.mix, 2) + " / " + juce::String (c2.mix, 2));
    }
    {   // the pattern command Vxx: a preset on its row, with the transition of the rig
        Song song; makeSong (song);
        song.patterns[1].at (0, 3).fx = 'V'; song.patterns[1].at (0, 3).fxVal = 4;
        const auto map = VisSongMap::build (song);
        VisualRig rig; rig.vTransition = 4; rig.vLength = 1;
        VisualSettings base = visPreset (0, {});
        VisualBrain b; VisLiveState live;
        runTo (b, base, rig, map, live, 0.0, 3.9);
        juce::String name;
        const bool before = ! b.commandLook (name);
        runTo (b, base, rig, map, live, 3.9 + 1.0 / 30.0, 5.0);
        const auto c = b.composite();
        const bool now = b.commandLook (name) && name == visPresetName (4) && c.hasB && c.type == 4;
        runTo (b, base, rig, map, live, 5.0 + 1.0 / 30.0, 7.0);
        auto want = visPreset (4, base); 
        const bool after = ! b.composite().hasB && b.modulated() == visApplyMacros (want, rig.macros);
        check ("pattern command V04: preset 4 comes in on its row with a Glitch wipe of 2 beats and stays", before && now && after, juce::String ((int) before) + juce::String ((int) now) + juce::String ((int) after));
    }
    {   // 0.3.232: curves, the new lengths, and the new things of the rig in the song file
        bool ends = true, rising = true;
        for (int c = 0; c < kVisNumCurves; ++c)
        {
            ends = ends && visEase (0.0f, c, 16.0) == 0.0f && std::abs (visEase (1.0f, c, 16.0) - 1.0f) < 1.0e-5f;
            float last = 0.0f;
            for (int i = 1; i <= 200; ++i) { const float v = visEase ((float) i / 200.0f, c, 16.0); rising = rising && v >= last - 1.0e-5f; last = v; }
        }
        const bool shapes = visEase (0.25f, 1, 8) < 0.2f && visEase (0.5f, 2, 8) < 0.3f && visEase (0.5f, 3, 8) > 0.7f
                            && std::abs (visEase (0.30f, 4, 16) - visEase (0.31f, 4, 16)) < 1.0e-5f;   // (steps: flat between the beats)
        check ("transition curves start at 0, end at 1, never go back; smooth, speed up, slow down and beat steps have their shapes", ends && rising && shapes
               && visTransitionNames().size() == kVisNumTransitions && visLengthNames().size() == kVisNumLengths && visLengthBeats (6) == 64.0);
        Song a;
        VisSectionLook sl; sl.section = "Verse"; sl.look = visPreset (3, {}); sl.curve = 4; sl.length = 6; sl.transition = 12; sl.varEvery = 2; sl.evolve = 0.4f; sl.build = 2; sl.drop = 4;
        sl.variants.push_back ({ "One", visPreset (4, {}) });
        auto& r = a.visualRig;
        r.sections.push_back (sl);
        r.vCurve = 3; r.autoTransition = 8; r.autoLength = 5; r.autoCurve = 2; r.soft = 4; r.evolve = 0.25f; r.onBreak = 3; r.onReturn = 2; r.onFill = 1;
        r.lfos[2] = { 2, 9 };
        r.lanes.push_back ({ vpZoom, { { 0.0, 0.1f }, { 8.0, 0.9f } } });
        r.lanes.push_back ({ kVisLaneMacro + 2, { { 4.0, 0.5f } } });
        r.routes.push_back ({ kVisSrcDrift2, vpHue, 0.5f, 0.0f, 100.0f, 0 });
        Song b;
        const bool loaded = b.fromVar (juce::JSON::parse (juce::JSON::toString (a.toVar (false))));
        const bool same = VisualRig::JSON (r.toVar()) == VisualRig::JSON (b.visualRig.toVar()) && b.visualRig.lanes.size() == 2 && b.visualRig.routes.size() == 1;
        VisualRig old;
        old.fromVar (juce::JSON::parse ("{\"mode\":1,\"sections\":[{\"section\":\"A\",\"look\":{},\"transition\":1,\"length\":2}]}"));
        check ("curves, variations, evolve, build-up, drop, automation, reactions and the new LFOs are saved; an older song stays linear", loaded && same
               && old.sections.size() == 1 && old.sections[0].curve == 0 && old.sections[0].variants.empty() && old.lanes.empty() && old.soft == 2);
    }
    // a song of three parts of 16 beats
    auto longSong = [] (Song& song)
    {
        song.patterns.clear();
        const char* names[] = { "Intro", "Verse", "Chorus" };
        for (int i = 0; i < 3; ++i) { Pattern p; p.resize (64); p.section = names[i]; song.patterns.push_back (p); }
        song.order = { 0, 1, 2 };
        song.lpb = 4; song.bpm = 120.0f;
    };
    {   // "Change scene" with a real transition, and a changed list setting that fades over
        VisSongMap map; VisualRig rig; VisLiveState live;
        rig.autoTransition = 8; rig.autoLength = 2; rig.autoCurve = 0;
        VisualSettings base = visPreset (1, {}); base.set (vpAuto, 1);
        VisualBrain b;
        auto idleTo = [&] (double beats, double& at) { while (at < beats - 1.0e-6) { stepAt (b, base, rig, map, live, 0, false, dt); at += 1.0 / 30.0; } };
        double at = 0.0;
        idleTo (15.0, at);
        const bool before = ! b.composite().hasB && b.shownScene() == base.choice (vpScene);
        idleTo (18.0, at);
        const auto c = b.composite();
        const bool during = c.hasB && c.type == 8 && std::abs (c.mix - 0.5f) < 0.06f && c.a.settings.choice (vpScene) == base.choice (vpScene) && c.b.settings.choice (vpScene) == base.choice (vpScene) + 1;
        const int slotBefore = c.slotA;
        idleTo (21.0, at);
        const bool after = ! b.composite().hasB && b.shownScene() == base.choice (vpScene) + 1 && b.composite().slotA != slotBefore;
        check ("\"Change scene\" goes to the next scene with the chosen transition and length, and B stays without a jump", before && during && after,
               juce::String ((int) before) + juce::String ((int) during) + juce::String ((int) after) + " mix " + juce::String (c.mix, 2));
        VisualBrain s; VisualSettings plain = visPreset (1, {});
        for (int i = 0; i < 30; ++i) stepAt (s, plain, rig, map, live, 0, false, dt);
        auto changed = plain; changed.set (vpPalette, (float) ((plain.choice (vpPalette) + 3) % kNumVisPalettes));
        for (int i = 0; i < 15; ++i) stepAt (s, changed, rig, map, live, 0, false, dt);   // (half of the beat it takes)
        const auto m = s.composite();
        const bool fading = m.hasB && m.type == 1 && m.mix > 0.3f && m.mix < 0.7f && m.a.settings.choice (vpPalette) == plain.choice (vpPalette) && m.b.settings.choice (vpPalette) == changed.choice (vpPalette);
        for (int i = 0; i < 30; ++i) stepAt (s, changed, rig, map, live, 0, false, dt);
        const bool done = ! s.composite().hasB && s.composite().a.settings.choice (vpPalette) == changed.choice (vpPalette);
        auto slid = changed; slid.set (vpZoom, 2.0f);
        stepAt (s, slid, rig, map, live, 0, false, dt);
        const bool sliderAtOnce = ! s.composite().hasB;
        rig.soft = 0;
        stepAt (s, plain, rig, map, live, 0, false, dt);
        const bool off = ! s.composite().hasB;
        check ("a changed palette (or other list) fades over in a beat; a slider moves at once; \"Off\" jumps", fading && done && sliderAtOnce && off,
               juce::String ((int) fading) + juce::String ((int) done) + juce::String ((int) sliderAtOnce) + juce::String ((int) off) + " mix " + juce::String (m.mix, 2));
    }
    {   // "Change scene" in "Follow the song": counted per section, and no jump back when the section changes
        Song song; longSong (song);
        song.order = { 0, 0, 1 };   // an intro of 8 bars, then the verse
        const auto map = VisSongMap::build (song);
        VisualRig rig; rig.mode = 1; rig.autoTransition = 8; rig.autoLength = 2; rig.autoCurve = 0;
        VisSectionLook in; in.section = "Intro"; in.look = visPreset (1, {}); in.look.set (vpAuto, 1);
        VisSectionLook ve; ve.section = "Verse"; ve.look = visPreset (3, {}); ve.transition = 1; ve.length = 1;
        rig.sections = { in, ve };
        VisualSettings base; VisualBrain b; VisLiveState live;
        const int scene = in.look.choice (vpScene);
        runTo (b, base, rig, map, live, 0.0, 18.0);
        const auto c = b.composite();
        const bool turning = c.hasB && c.type == 8 && c.a.settings.choice (vpScene) == scene && c.b.settings.choice (vpScene) == scene + 1;
        runTo (b, base, rig, map, live, 18.0 + 1.0 / 30.0, 29.0);
        const bool next = ! b.composite().hasB && b.modulated().choice (vpScene) == scene + 1;
        runTo (b, base, rig, map, live, 29.0 + 1.0 / 30.0, 31.0);
        const auto d = b.composite();
        const bool leaving = d.hasB && d.a.settings.choice (vpScene) == scene + 1 && d.b.settings.choice (vpScene) == ve.look.choice (vpScene);
        check ("\"Change scene\" while following the song: a scene on after 4 bars, and the way into the next section starts from that scene",
               turning && next && leaving, juce::String ((int) turning) + juce::String ((int) next) + juce::String ((int) leaving));
    }
    {   // variations, evolve, automation, build-up and drop
        Song song; longSong (song);
        const auto map = VisSongMap::build (song);
        VisualRig rig; rig.mode = 1;
        VisSectionLook ve; ve.section = "Verse"; ve.look = visPreset (3, {}); ve.variants.push_back ({ "v", visPreset (5, {}) }); ve.varEvery = 0;
        VisSectionLook ch; ch.section = "Chorus"; ch.look = visPreset (6, {}); ch.transition = 0; ch.build = 1; ch.drop = 1;
        rig.sections = { ve, ch };
        VisualSettings base;
        VisualBrain b; VisLiveState live;
        runTo (b, base, rig, map, live, 0.0, 20.0);
        const bool first = ! b.composite().hasB && b.modulated().choice (vpScene) == ve.look.choice (vpScene);
        runTo (b, base, rig, map, live, 20.0 + 1.0 / 30.0, 21.5);   // (the variation comes at beat 16 + 8)
        runTo (b, base, rig, map, live, 21.5 + 1.0 / 30.0, 25.0);
        const bool changing = b.composite().hasB && b.composite().type == 1;
        runTo (b, base, rig, map, live, 25.0 + 1.0 / 30.0, 23.0 + 5.0);
        const bool second = ! b.composite().hasB && b.modulated().choice (vpScene) == visPreset (5, {}).choice (vpScene);
        check ("variations: the looks of a section take turns every 2 bars, fading over a bar", first && changing && second,
               juce::String ((int) first) + juce::String ((int) changing) + juce::String ((int) second));
        runTo (b, base, rig, map, live, 28.0 + 1.0 / 30.0, 31.9);
        const float built = b.modulated().get (vpZoom);
        runTo (b, base, rig, map, live, 31.9 + 1.0 / 30.0, 32.05);
        const float white = b.composite().white;
        const bool cut = ! b.composite().hasB;
        runTo (b, base, rig, map, live, 32.05 + 1.0 / 30.0, 37.0);
        const float calm = b.composite().white, zoomAfter = b.modulated().get (vpZoom);
        rig.sections[1].drop = 4;
        VisualBrain d; runTo (d, base, rig, map, live, 24.0, 31.5);
        const float black = d.composite().black;
        check ("build-up and drop: it zooms in before the section, hits with white on the first beat (a cut stays a cut), then calms down; \"black then flash\" goes dark first",
               built > ve.look.get (vpZoom) * 1.1f && white > 0.6f && cut && calm < 0.05f && std::abs (zoomAfter - ch.look.get (vpZoom)) < 1.0e-3f && black >= 1.0f,
               juce::String (built, 2) + " white " + juce::String (white, 2) + " black " + juce::String (black, 2));

        VisualRig w; w.mode = 0; w.evolve = 0.8f;
        VisualBrain e1, e2;
        const auto look = visPreset (1, {});
        runTo (e1, look, w, map, live, 0.0, 20.0); runTo (e2, look, w, map, live, 0.0, 20.0);
        const auto one = e1.modulated();
        runTo (e1, look, w, map, live, 20.0 + 1.0 / 30.0, 40.0);
        check ("evolve: the settings wander, the same way every time the song plays, and the lists stay",
               one != look && one == e2.modulated() && e1.modulated() != one && one.choice (vpScene) == look.choice (vpScene) && one.choice (vpPalette) == look.choice (vpPalette) && ! e1.composite().hasB);

        VisualRig au;
        au.lanes.push_back ({ vpZoom, { { 0.0, 0.0f }, { 8.0, 1.0f } } });
        au.lanes.push_back ({ kVisLaneMacro + 4, { { 0.0, 1.0f } } });
        VisualBrain l;
        runTo (l, look, au, map, live, 0.0, 4.0);
        const auto& zp = visParams()[(size_t) vpZoom];
        const auto& sp = visParams()[(size_t) vpSpeed];
        check ("automation: a curve over the song sets its setting (and can turn a macro)",
               std::abs (l.modulated().get (vpZoom) - (zp.lo + 0.5f * (zp.hi - zp.lo))) < 0.05f && l.modulated().get (vpSpeed) > juce::jmin (sp.hi, look.get (vpSpeed) + 0.3f * (sp.hi - sp.lo)),
               juce::String (l.modulated().get (vpZoom), 2) + ", speed " + juce::String (l.modulated().get (vpSpeed), 2));

        VisualRig lf; lf.lfos[2] = { 2, 4 };
        VisualBrain m;
        runTo (m, look, lf, map, live, 0.0, 1.0);
        const float saw = m.sourceValue (kVisSrcLfo3), drift = m.sourceValue (kVisSrcDrift1);
        runTo (m, look, lf, map, live, 1.0 + 1.0 / 30.0, 13.0);
        check ("LFO 3 and 4 and the two drifts run", std::abs (saw - 0.25f) < 0.02f && std::abs (m.sourceValue (kVisSrcDrift1) - drift) > 0.01f && drift >= 0.0f && drift <= 1.0f,
               juce::String (saw, 2) + ", drift " + juce::String (drift, 2) + " -> " + juce::String (m.sourceValue (kVisSrcDrift1), 2));
    }
    {   // the picture reacts to the music: the kick drops out and comes back; a fill
        Song song; longSong (song);
        song.order = { 0, 1, 2, 0, 1, 2 };
        const auto map = VisSongMap::build (song);
        VisualRig rig; rig.onBreak = 3; rig.onReturn = 1; rig.onFill = 1;
        const auto look = visPreset (1, {});
        VisualBrain b; VisLiveState live;
        static std::array<float, VisualDriver::kSamples> thump;
        for (int i = 0; i < VisualDriver::kSamples; ++i) thump[(size_t) i] = 0.8f * std::sin (juce::MathConstants<float>::twoPi * 60.0f * (float) i / 44100.0f);
        // `kicks`: a low thump at the start of every beat; `hits`: track onsets in every beat
        auto play = [&] (double from, double to, bool kicks, int hits)
        {
            for (double beat = from; beat < to - 1.0e-6; beat += 1.0 / 30.0)
            {
                const double inBeat = beat - std::floor (beat + 1.0e-6);
                const bool on = kicks && inBeat < 0.15;
                VisInputs in;
                in.l = on ? thump.data() : silence.data(); in.r = in.l;
                in.sampleRate = 44100.0; in.dt = dt; in.bpm = 120.0f; in.playing = true;
                int o = 0;
                for (int i = 0; i < (int) map.orderStart.size(); ++i) if (map.orderStart[(size_t) i] <= beat + 1.0e-9) o = i;
                const double rows = (beat - map.orderStart[(size_t) o]) * map.lpb;
                in.order = o; in.row = (int) std::floor (rows); in.frac = rows - std::floor (rows);
                if (hits > 0 && std::fmod (inBeat * hits, 1.0) < 0.35) in.tracks[1] = 0.8f;
                b.step (look, rig, map, in, live);
            }
        };
        play (0.0, 16.0, true, 1);
        const bool steady = ! b.kickBreak() && b.modulated().get (vpBright) >= look.get (vpBright) - 0.01f && b.modulated().get (vpGlitch) < 0.05f;
        play (16.0, 24.0, false, 1);
        const bool dark = b.kickBreak() && b.modulated().get (vpBright) < look.get (vpBright) * 0.65f;
        play (24.0, 24.1, true, 1);
        const float white = b.composite().white;
        play (24.1, 32.0, true, 1);
        const bool back = ! b.kickBreak() && b.modulated().get (vpBright) > look.get (vpBright) * 0.95f;
        float glitch = 0.0f;
        for (double x = 32.0; x < 36.0; x += 0.5) { play (x, x + 0.5, true, 4); glitch = juce::jmax (glitch, b.modulated().get (vpGlitch)); }
        check ("the picture hears the kick drop out (dim), come back (flash) and a fill (glitch)", steady && dark && white > 0.3f && back && glitch > 0.3f,
               juce::String ((int) steady) + juce::String ((int) dark) + juce::String ((int) back) + " white " + juce::String (white, 2) + " glitch " + juce::String (glitch, 2));
    }
    {   // mutate and morph
        juce::Random r (11);
        const auto a = visPreset (6, {});
        auto dist = [] (const VisualSettings& x, const VisualSettings& y)
        {
            float d = 0.0f;
            for (int i = 0; i < kNumVisParams; ++i)
                if (visModulatable (i)) { const auto& p = visParams()[(size_t) i]; d += std::abs (x.get (i) - y.get (i)) / juce::jmax (1.0e-6f, p.hi - p.lo); }
            return d;
        };
        float nearD = 0, farD = 0;
        bool inside = true;
        for (int n = 0; n < 50; ++n)
        {
            const auto m1 = visMutate (r, a, 0.1f), m2 = visMutate (r, a, 1.0f);
            nearD += dist (a, m1); farD += dist (a, m2);
            for (int i = 0; i < kNumVisParams; ++i) inside = inside && m2.get (i) >= visParams()[(size_t) i].lo && m2.get (i) <= visParams()[(size_t) i].hi;
        }
        const auto b = visPreset (9, {});
        const auto half = visLerp (a, b, 0.5f, a);
        const auto& zp = visParams()[(size_t) vpZoom];
        const bool mid = std::abs (half.get (vpZoom) - (a.get (vpZoom) + b.get (vpZoom)) * 0.5f) < 1.0e-4f * (zp.hi - zp.lo) + 1.0e-5f;
        const bool ends = visLerp (a, b, 0.0f, a) == a && visLerp (a, b, 1.0f, b) == b;
        {   // the morph (VisualMorph.h): every look between is inside the ranges, the scenes of both are in it, B with its own colours; kept, it can be morphed again
            juce::Random q (5);
            juce::StringArray wrong;
            for (int n = 0; n < 400; ++n)
            {
                const auto x = visRandom (q), y = n % 3 == 0 ? visOnlyScene (x, q.nextInt (kNumVisDrawnScenes)) : visRandom (q);
                const int blend = visMorphBlend (q.nextInt (visMorphNames().size()));
                if (visHybrid (x, y, 0.0f, blend) != x || visHybrid (x, y, 1.0f, blend) != y) wrong.add ("ends");
                for (float m : { 0.02f, 0.3f, 0.499f, 0.5f, 0.77f, 0.98f })
                {
                    const auto h = visHybrid (x, y, m, blend);
                    const auto lh = visLayers (h), lx = visFewerLayers (visLayers (x), 2), ly = visFewerLayers (visLayers (y), 2);   // (there is room for two of each)
                    bool hasB1 = false, hasA = false;
                    for (auto& l : lh) { hasB1 = hasB1 || (l.scene == ly[0].scene && l.palette == ly[0].palette); for (auto& o : lx) hasA = hasA || (l.scene == o.scene && l.palette == o.palette); }
                    if (! hasB1 || ! hasA || lh.size() > 3) wrong.add ("scenes at " + juce::String (m));
                    for (int i = 0; i < kNumVisParams; ++i) if (! (h.get (i) >= visParams()[(size_t) i].lo && h.get (i) <= visParams()[(size_t) i].hi)) wrong.add (visParams()[(size_t) i].key);
                    VisualSettings back; back.fromVar (juce::JSON::parse (juce::JSON::toString (h.toVar())));
                    for (int i = 0; i < kNumVisParams; ++i) if (std::abs (back.get (i) - h.get (i)) > 1.0e-4f) wrong.add (juce::String ("saved ") + visParams()[(size_t) i].key);
                    const auto again = visHybrid (h, x, 0.5f, blend);
                    if (visLayers (again).size() > 3) wrong.add ("again");
                }
            }
            wrong.removeDuplicates (false);
            check ("morph: 2400 looks between two random ones hold the scenes of both, stay inside the ranges and can be saved and morphed again", wrong.isEmpty(), wrong.joinIntoString (", ").substring (0, 200));
        }
        {   // what the first layers are: the one that is seen the least is left out
            VisualSettings s; s.set (vpScene, 1); s.set (vpLayer2, 1 + 2); s.set (vpMix, 0.1f); s.set (vpBlend, 1); s.set (vpLayer3, 1 + 3); s.set (vpMix3, 0.5f); s.set (vpBlend3, 25); s.set (vpPalette3, 1 + 9);
            const auto two = visFewerLayers (visLayers (s), 2);
            VisualSettings t; visPutLayers (t, two);
            check ("three scenes to two: the faintest one goes, the others keep their order, colours and mix", two.size() == 2 && two[0].scene == 1 && two[1].scene == 3 && two[1].palette == 9
                       && t.choice (vpLayer2) == 4 && t.choice (vpPalette2) == 10 && t.get (vpMix) == 0.5f && t.choice (vpLayer3) == 0);
        }
        check ("mutate: a little stays close, far goes far, all inside the ranges; morph: the sliders slide, the ends are A and B exactly",
               nearD * 3.0f < farD && inside && mid && ends, juce::String (nearD / 50.0f, 2) + " vs " + juce::String (farD / 50.0f, 2));
    }
    {   // the live mode: Space fades over a bar from the next beat; the holds; the pads
        VisSongMap map;
        VisualRig rig; rig.mode = 2;
        rig.live.deckA = visPreset (1, {}); rig.live.deckB = visPreset (2, {});
        VisualSettings base;
        VisualBrain b; VisLiveState live;
        stepAt (b, base, rig, map, live, 0, false, dt);
        const bool atA = ! b.isFading() && b.composite().mix < 0.001f;
        live.fadeRequest = true;
        float mixMid = -1.0f, done = -1.0f;
        for (int i = 0; i < 60 * 3 && done < 0.0f; ++i)   // a bar at 120 bpm is 2 s, plus the wait for the beat
        {
            stepAt (b, base, rig, map, live, 0, false, dt);
            if (i == 75) mixMid = b.composite().mix;
            float f; if (b.takeFaderDone (f)) done = f;
        }
        check ("live: Space fades from deck A to deck B over one bar", atA && mixMid > 0.1f && mixMid < 0.9f && done == 1.0f, "half way " + juce::String (mixMid, 2));
        live.holds = 1u << 1;
        stepAt (b, base, rig, map, live, 0, false, dt);
        const bool black = b.composite().black >= 1.0f;
        live.holds = (1u << 2) | (1u << 3) | (1u << 11);
        stepAt (b, base, rig, map, live, 0, false, dt);
        const auto c = b.composite();
        live.holds = 1u << 0;
        stepAt (b, base, rig, map, live, 0, false, dt);
        const bool strobe = b.composite().a.settings.get (vpStrobe) >= 1.0f;
        live.holds = 0;
        stepAt (b, base, rig, map, live, 0, false, dt);
        const bool off = b.composite().black == 0.0f && ! b.composite().frozen && b.composite().a.settings.get (vpStrobe) < 1.0f;
        check ("live: the hold effects (blackout, freeze, invert, black & white, strobe) are on while held and off again",
               black && c.frozen && c.a.step == 0.0f && c.invert >= 1.0f && c.mono >= 1.0f && strobe && off);
        int found = 0;
        for (int i = 0; i < kVisPads; ++i) { bool f = false; visLookByName (rig.live.pads[(size_t) i], base, &f); found += f ? 1 : 0; }
        check ("live: the 16 pads hold looks that exist", found == kVisPads, juce::String (found));
    }
    {   // the morph in the brain: one look all the way, and what is kept is exactly what was on the screen
        VisualRig rig; rig.soft = 2; VisSongMap map; VisLiveState live; VisualBrain b;
        VisualSettings base = visPreset (6, {});
        for (int id : { (int) vpMirrorX, (int) vpMirrorY, (int) vpKaleido, (int) vpTile, (int) vpInvert, (int) vpGrade }) base.set (id, visParams()[(size_t) id].def);
        base.set (vpLayer2, 0.0f); base.set (vpLayer3, 0.0f);
        for (int i = 0; i < 60; ++i) stepAt (b, base, rig, map, live, 0, false, dt);
        live.morphB = visOnlyScene (base, 20); live.morphOn = true; live.morphBlend = 26;
        bool oneLook = true, jump = false; float before = -1.0f;
        for (int i = 1; i <= 80; ++i)
        {
            live.morph = 0.01f * (float) i;
            stepAt (b, base, rig, map, live, 0, false, dt);
            oneLook = oneLook && ! b.composite().hasB && b.composite().a.settings.choice (vpLayer2) == 21 && b.composite().a.settings.choice (vpBlend) == 26;
            const float mix = b.composite().a.settings.get (vpMix);
            jump = jump || mix < before || mix > before + 0.02f + (before < 0.0f ? 1.0f : 0.0f); before = mix;
        }
        check ("morph: goes on without a seam, as one look with both scenes in it", oneLook && ! jump, "at 80 %: " + juce::String (before, 3));
        stepAt (b, base, rig, map, live, 0, false, dt);
        const auto was = b.composite().a;
        const int slot = b.composite().slotA;
        base = b.morphedLook(); live.morphOn = false; live.morph = 0.0f; b.forgetCommand();
        stepAt (b, base, rig, map, live, 0, false, dt);
        const auto is = b.composite().a;
        bool same = ! b.composite().hasB && b.composite().slotA == slot && is.settings == was.settings && std::abs (is.time - was.time) < 0.2f && is.time >= was.time;
        for (int i = 0; i < 60; ++i) { stepAt (b, base, rig, map, live, 0, false, dt); same = same && ! b.composite().hasB; }
        check ("\"Keep this mix\": the same picture goes on, without a fade or a jump", same);
        // from there on into a third scene, all the way; B is the look then
        live.morphB = visOnlyScene (base, 30); live.morphOn = true;
        int fades = 0;
        for (int i = 1; i <= 100; ++i) { live.morph = 0.01f * (float) i; stepAt (b, base, rig, map, live, 0, false, dt); fades += b.composite().hasB ? 1 : 0; }
        const auto end = b.composite().a.settings;
        base = live.morphB; live.morphOn = false; live.morph = 0.0f;
        stepAt (b, base, rig, map, live, 0, false, dt);
        check ("morph: a kept mix goes on into a third scene, and ends as that scene alone", end.choice (vpScene) == 30 && end.choice (vpLayer2) == 0 && b.composite().a.settings == end && ! b.composite().hasB && fades == 0,
               juce::String (fades) + " steps faded");
    }
    {   // Reset and "centre": a picture that has turned and slid away stands in the middle again
        VisualRig rig; VisSongMap map; VisLiveState live; VisualBrain b;
        VisualSettings base; base.set (vpScene, 6); base.set (vpDriftX, 0.8f); base.set (vpDriftY, -0.6f); base.set (vpSpin, 0.7f); base.set (vpHueCycle, 0.5f);
        rig.routes.push_back ({ kVisSrcBeat, vpPalette, 1.0f, 0.0f, 180.0f, 1 });
        auto away = [&] { const auto& f = b.composite().a; return std::abs (f.driftX) + std::abs (f.driftY) + std::abs (f.angle); };
        for (int i = 0; i < 400; ++i) stepAt (b, base, rig, map, live, 0, false, dt);
        const float off1 = away();
        base.set (vpDriftX, 0.0f); base.set (vpDriftY, 0.0f); base.set (vpSpin, 0.0f);   // (the sliders by hand at 0: the picture stays where it is)
        for (int i = 0; i < 60; ++i) stepAt (b, base, rig, map, live, 0, false, dt);
        const float off2 = away();
        VisualBrain c = b;
        auto keptBase = base; auto keptRig = rig;
        base = visResetLook (base, base.choice (vpScene)); rig.routes.clear();
        b.restart();
        bool faded = false;
        for (int i = 0; i < 60; ++i) { stepAt (b, base, rig, map, live, 0, false, dt); faded = faded || b.composite().hasB; }
        const auto r = b.composite().a;
        check ("Reset: the scene stands in the middle, upright and at the start of its movement, with everything back to normal", off1 > 1.0f && off2 > 0.5f && away() < 1.0e-4f && faded && ! b.composite().hasB
                   && r.settings.choice (vpScene) == 6 && r.settings.choice (vpPalette) == visParams()[vpPalette].def && r.time < 1.6f && r.hue < 0.03f,
               "was " + juce::String (off1, 2) + ", " + juce::String (off2, 2) + ", is " + juce::String (away(), 4) + ", time " + juce::String (r.time, 2) + ", hue " + juce::String (r.hue, 2));
        // once more when nothing in the settings differs any more: the same picture begins anew
        for (int i = 0; i < 200; ++i) stepAt (b, base, rig, map, live, 0, false, dt);
        const float late = b.composite().a.time;
        b.restart();
        for (int i = 0; i < 60; ++i) stepAt (b, base, rig, map, live, 0, false, dt);
        check ("Reset: also when every setting is normal already", late > 3.0f && b.composite().a.time < 1.6f && ! b.composite().hasB, juce::String (late, 2) + " -> " + juce::String (b.composite().a.time, 2));
        // only the middle: the rest of the look goes on, and the way back is a smooth one
        keptBase.set (vpRotate, 90.0f);
        keptRig.routes.clear();   // (no fade from one palette into the next while the angle is followed here)
        for (int i = 0; i < 90; ++i) stepAt (c, keptBase, keptRig, map, live, 0, false, dt);
        float lastX = c.composite().a.driftX, lastAngle = c.composite().a.angle, step = 0.0f;
        const float t0 = c.composite().a.time;
        c.centre (keptBase.get (vpRotate)); keptBase.set (vpRotate, 0.0f);
        for (int i = 0; i < 120; ++i)
        {
            stepAt (c, keptBase, keptRig, map, live, 0, false, dt);
            const auto& f = c.composite().a;
            auto turn = [] (float v, float period) { return std::abs (v - period * std::round (v / period)); };
            step = juce::jmax (step, turn (f.driftX - lastX, 2.0f), turn (f.angle - lastAngle, juce::MathConstants<float>::twoPi));
            lastX = f.driftX; lastAngle = f.angle;
        }
        // the same in the middle of a transition from a look with an angle of its own
        VisualBrain w; VisualSettings tilted; tilted.set (vpRotate, 60.0f); tilted.set (vpDriftX, 0.7f); VisualSettings next = visPreset (4, {}); next.set (vpRotate, -30.0f); next.set (vpSpin, 0.0f); next.set (vpDriftX, 0.0f); next.set (vpDriftY, 0.0f);
        for (int i = 0; i < 200; ++i) stepAt (w, tilted, VisualRig(), map, live, 0, false, dt);
        w.startTransition (tilted, 1, 8.0);
        for (int i = 0; i < 60; ++i) stepAt (w, next, VisualRig(), map, live, 0, false, dt);
        float angA = w.composite().a.angle, angB = w.composite().b.angle, jumpMid = 0.0f;
        const bool mid = w.composite().hasB;
        w.centre (next.get (vpRotate)); next.set (vpRotate, 0.0f);
        for (int i = 0; i < 110; ++i)
        {
            stepAt (w, next, VisualRig(), map, live, 0, false, dt);
            jumpMid = juce::jmax (jumpMid, std::abs (w.composite().a.angle - angA), std::abs (w.composite().b.angle - angB));
            angA = w.composite().a.angle; angB = w.composite().b.angle;
        }
        check ("... also during a transition, both pictures without a jump", mid && w.composite().hasB && jumpMid > 0.0f && jumpMid < 0.15f && std::abs (angA) < 1.0e-3f && std::abs (angB) < 1.0e-3f, "largest step " + juce::String (jumpMid, 3));
        check ("\"Only centre the scene\": glides to the middle and upright, and the scene goes on", c.isCentred() && std::abs (lastX) < 1.0e-3f && std::abs (lastAngle) < 1.0e-3f && step > 0.0f && step < 0.35f && c.composite().a.time > t0 + 1.0f,
               "largest step " + juce::String (step, 3));
        // a preset picked after a picture that slid away starts in the middle too
        VisualBrain d; VisualSettings slid; slid.set (vpDriftX, 0.9f); slid.set (vpSpin, 0.5f); slid.set (vpHueCycle, 0.8f);
        VisualRig plain;
        for (int i = 0; i < 300; ++i) stepAt (d, slid, plain, map, live, 0, false, dt);
        d.startTransition (slid, 1, 2.0);
        VisualSettings still; still.set (vpScene, 9); still.set (vpHueCycle, 0.0f);
        for (int i = 0; i < 90; ++i) stepAt (d, still, plain, map, live, 0, false, dt);
        check ("a preset that does not turn or slide comes in centred and in its own colours, whatever was there before", d.isCentred() && ! d.composite().hasB && d.composite().a.hue == 0.0f);
    }
    {   // the user's own presets: a file of their own, found by name and by V80
        const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mt3r-visual-presets-test.json");
        f.deleteFile();
        auto& up = VisUserPresets::get();
        up.setFileForTests (f);
        auto look = visPreset (12, {}); look.set (vpHue, 0.123f);
        up.add ("My look", look);
        up.setFileForTests (f);   // (read again from the file)
        VisualSettings got; juce::String name;
        const bool byCmd = visLookForCommand (0x80, VisualSettings {}, got, name) && name == "My look" && std::abs (got.get (vpHue) - 0.123f) < 1.0e-4f;
        bool found = false;
        visLookByName ("My look", VisualSettings {}, &found);
        up.remove ("My look");
        const bool gone = up.find ("My look") == nullptr && f.loadFileAsString().contains ("presets");
        up.setFileForTests (juce::File());
        f.deleteFile();
        check ("own presets: saved in their own file, found by name and by the command V80, removed again", byCmd && found && gone);
    }
    {   // the export's sizes and bit rates, and where the song was for a sample
        VisExportSettings s;
        bool sizes = true;
        const juce::Point<int> want[] = { { 1920, 1080 }, { 1080, 1920 }, { 1080, 1080 }, { 3840, 2160 } };
        for (int i = 0; i < 4; ++i) { s.format = i; sizes = sizes && s.size() == want[i]; }
        s.format = 0; s.fps = 60;
        s.quality = 0; const int small = s.videoKbps();
        s.quality = 2; const int best = s.videoKbps();
        s.format = 3; const int best4k = s.videoKbps();
        s.fps = 30; const int best4k30 = s.videoKbps();
        VisExportAudio a; a.lead = 100;
        a.blocks.resize (4); a.blocks[1].row = 7;
        const bool at = a.at (412).row == 7 && a.at (411).row == 0 && a.at (1 << 20).row == 0;
        check ("video export: the four formats, Small < Best, 4K more than 1080p, 30 fps less than 60, the song's place per sample",
               sizes && small < best && best4k > best && best4k30 < best4k && at, juce::String (small) + " / " + juce::String (best) + " / " + juce::String (best4k) + " kbit/s");
    }
    {   // the encoder: an MP4 that Windows reads back the right way up, with its sound and its length
        const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mt3r-video-test.mp4");
        f.deleteFile();
        VideoEncoder enc;
        VideoEncoder::Options o; o.width = 320; o.height = 180; o.fps = 30; o.videoKbps = 2000; o.audio = true; o.sampleRate = 48000;
        juce::String err;
        bool ok = enc.open (f, o, err);
        std::vector<juce::uint8> px ((size_t) (o.width * o.height * 4));
        // bottom row first: the lower half blue, the upper half red
        for (int y = 0; y < o.height; ++y)
            for (int x = 0; x < o.width; ++x)
            {
                auto* p = px.data() + (size_t) ((y * o.width + x) * 4);
                const bool lower = y < o.height / 2;
                p[0] = lower ? 230 : 20; p[1] = 20; p[2] = lower ? 20 : 230; p[3] = 255;   // B G R A
            }
        std::vector<float> l (1600), r (1600);
        for (int fr = 0; fr < 30 && ok; ++fr)
        {
            for (int i = 0; i < 1600; ++i) { const double t = (fr * 1600 + i) / 48000.0; l[(size_t) i] = r[(size_t) i] = (float) (0.3 * std::sin (6.2831853 * 440.0 * t)); }
            ok = enc.writeFrame (px.data(), fr) && enc.writeAudio (l.data(), r.data(), 1600, (juce::int64) fr * 1600);
        }
        ok = enc.close (err) && ok;
        int w = 0, h = 0; std::vector<juce::uint8> first; double seconds = 0; bool hasAudio = false;
        const bool read = ok && VideoEncoder::readBack (f, w, h, first, seconds, hasAudio, err);
        bool upright = false;
        if (read && w == o.width && h >= o.height && first.size() >= (size_t) (w * o.height * 4))
        {
            const auto* top = first.data() + (size_t) ((10 * w + w / 2) * 4);
            const auto* bottom = first.data() + (size_t) (((o.height - 10) * w + w / 2) * 4);
            upright = top[2] > 150 && top[0] < 100 && bottom[0] > 150 && bottom[2] < 100;
        }
        const auto kb = f.getSize() / 1024;
        f.deleteFile();
        check ("video export: the encoder writes an MP4 (H.264 + AAC) that reads back upright, 1 s long, with sound",
               read && upright && hasAudio && std::abs (seconds - 1.0) < 0.15,
               err.isNotEmpty() ? err : juce::String (w) + " x " + juce::String (h) + ", " + juce::String (seconds, 2) + " s, " + juce::String (kb) + " KB");
    }
    return log;
}

//==============================================================================
inline juce::String runVisualLogicTests()
{
    juce::String log;
    auto check = [&log] (const juce::String& what, bool ok, const juce::String& detail = {})
    {
        log << "visual synth: " << what << (ok ? " OK" : " FAIL") << (detail.isEmpty() ? juce::String() : "  (" + detail + ")") << "\n";
    };

    {   // the table
        juce::StringArray bad, keys;
        for (int i = 0; i < kNumVisParams; ++i)
        {
            const auto& p = visParams()[(size_t) i];
            keys.add (p.key);
            if (p.def < p.lo || p.def > p.hi) bad.add (juce::String (p.key) + " default outside range");
            if (p.choices != nullptr && visNumChoices (i) != juce::roundToInt (p.hi - p.lo) + 1) bad.add (juce::String (p.key) + " choices do not fit the range");
        }
        keys.removeDuplicates (false);
        if (keys.size() != kNumVisParams) bad.add ("a key twice");
        check (juce::String (kNumVisParams) + " settings, " + juce::String (kNumVisScenes) + " scenes", bad.isEmpty(), bad.joinIntoString (", "));
    }
    {   // random looks and presets
        juce::Random r (3);
        VisualSettings keep; keep.set (vpQuality, 0); keep.set (vpStrobe, 0.7f);
        bool inside = true, kept = true;
        std::set<int> scenes, filters;
        for (int n = 0; n < 2000; ++n)
        {
            const auto s = visRandom (r, keep);
            for (int i = 0; i < kNumVisParams; ++i) inside = inside && s.get (i) >= visParams()[(size_t) i].lo && s.get (i) <= visParams()[(size_t) i].hi;
            kept = kept && s.get (vpQuality) == 0.0f && s.get (vpStrobe) == 0.7f;
            scenes.insert (s.choice (vpScene));
            filters.insert (s.choice (vpFx1));
        }
        check ("random looks stay inside the ranges, reach every scene and filter and leave quality and strobe alone",
               inside && kept && (int) scenes.size() == kNumVisDrawnScenes && scenes.count (kVisCameraScene) == 0 && (int) filters.size() == kNumVisFilters + 1);
        {
            bool fine = true; std::set<int> seen; int most = 0;
            VisualSettings look = visPreset (6);
            for (int n = 0; n < 300; ++n)
            {
                const auto s = visRandomFilters (r, look);
                std::set<int> now; int used = 0;
                for (int slot = 0; slot < kNumVisFilterSlots; ++slot) if (const int t = s.choice (vpFx1 + slot * 3); t > 0) { now.insert (t); seen.insert (t); ++used; }
                most = juce::jmax (most, used);
                auto a = visNoFilters (s), b = visNoFilters (look);
                for (int slot = 0; slot < kNumVisFilterSlots; ++slot) for (int i : { vpFx1Amt + slot * 3, vpFx1Beat + slot * 3 }) { a.set (i, 0); b.set (i, 0); }
                fine = fine && used >= 1 && (int) now.size() == used && a == b;
            }
            check ("random filters: one to three different ones, the rest of the look stays", fine && most == 3 && (int) seen.size() == kNumVisFilters);
            auto s = visPreset (17);
            check ("\"Filters off\" empties all slots", s.choice (vpFx1) > 0 && visNoFilters (s).choice (vpFx1) == 0 && visNoFilters (s).choice (vpFx2) == 0 && visNoFilters (s).choice (vpFx3) == 0);
        }
        bool differ = true;
        for (int a = 0; a < kNumVisPresets; ++a)
            for (int b = a + 1; b < kNumVisPresets; ++b) differ = differ && visPreset (a) != visPreset (b);
        check ("the presets differ from each other, keep the quality and none strobes",
               differ && visPreset (3, keep).get (vpQuality) == 0.0f && [] { for (int a = 0; a < kNumVisPresets; ++a) if (visPreset (a).get (vpStrobe) > 0.0f) return false; return true; }());
    }
    {   // the song file
        auto a = std::make_unique<Song>(); auto b = std::make_unique<Song>();
        a->initEmpty(); b->initEmpty();
        juce::Random r (11);
        a->visual = visRandom (r);
        a->visual.set (vpStrobe, 0.25f); a->visual.set (vpBeatSync, 0);
        const auto text = juce::JSON::toString (a->metaToVar());
        b->applyMeta (juce::JSON::parse (text));
        bool same = true;
        for (int i = 0; i < kNumVisParams; ++i) same = same && std::abs (a->visual.get (i) - b->visual.get (i)) < 1.0e-5f;
        check ("the settings are saved in the song and come back", same);
        Song plain; plain.initEmpty();
        const auto pv = plain.metaToVar();
        b->applyMeta (pv);
        check ("an untouched visual synth writes nothing, and a song without it opens with the normal settings", ! pv.hasProperty ("visual") && b->visual.isDefault());
        VisualSettings junk;
        junk.fromVar (juce::JSON::parse (R"({"scene": 999, "zoom": -4, "trails": "x", "kaleido": 3.7, "nothing": 1})"));
        check ("wrong values from a file are pulled inside their range", junk.choice (vpScene) == kNumVisScenes - 1 && junk.get (vpZoom) == 0.25f
                                                                           && junk.get (vpTrails) == 0.0f && junk.get (vpKaleido) == 4.0f);
        b->visual.set (vpScene, 3); b->initEmpty();
        check ("a new song starts with the normal settings", b->visual.isDefault());
    }

    // ---- the driver
    constexpr int n = VisualDriver::kSamples;
    std::array<float, n> l {}, r {};
    auto sine = [&] (double hz, float amp, double t0)
    {
        for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = amp * (float) std::sin (6.283185307 * hz * (t0 + i / 44100.0));
    };
    auto run = [&] (VisualDriver& d, const VisualSettings& s, double hz, float amp, int frames, VisTransport tr = {})
    {
        for (int i = 0; i < frames; ++i) { sine (hz, amp, i / 60.0); d.advance (s, l.data(), r.data(), 44100.0, 1.0f / 60.0f, tr); }
    };
    const VisualSettings def;
    {
        VisualDriver d; run (d, def, 100.0, 0.0f, 30);
        const auto& f = d.frame();
        bool flat = true;
        for (int i = 0; i < kVisTexW; ++i) flat = flat && f.audio[(size_t) i] == 0 && std::abs ((int) f.audio[(size_t) (kVisTexW + i)] - 128) <= 1;
        check ("silence: empty spectrum, flat waveform, no beat", flat && f.bass == 0.0f && f.treble == 0.0f && f.beat == 0.0f);
        check ("time moves on in silence", f.time > 0.4f && f.time < 0.6f, juce::String (f.time, 3));
    }
    {
        auto loudest = [] (const VisFrame& f) { int at = 0; for (int i = 1; i < kVisTexW; ++i) if (f.audio[(size_t) i] > f.audio[(size_t) at]) at = i; return at; };
        VisualDriver low, high;
        run (low, def, 80.0, 0.5f, 40); run (high, def, 5000.0, 0.5f, 40);
        const double lowHz = VisualDriver::bandHz (loudest (low.frame())), highHz = VisualDriver::bandHz (loudest (high.frame()));
        check ("the spectrum peaks at the pitch that is played", lowHz > 55.0 && lowHz < 115.0 && highHz > 4500.0 && highHz < 5500.0,
               juce::String (lowHz, 0) + " Hz, " + juce::String (highHz, 0) + " Hz");
        check ("bass and treble follow the sound", low.frame().bass > low.frame().treble * 3.0f && high.frame().treble > high.frame().bass * 3.0f);
        int lo = 255, hi = 0;
        for (int i = 0; i < kVisTexW; ++i) { lo = juce::jmin (lo, (int) low.frame().audio[(size_t) (kVisTexW + i)]); hi = juce::jmax (hi, (int) low.frame().audio[(size_t) (kVisTexW + i)]); }
        check ("the waveform fills its height", lo < 40 && hi > 215, juce::String (lo) + " .. " + juce::String (hi));
        VisualSettings quiet; quiet.set (vpReact, 0.0f);
        VisualDriver none; run (none, quiet, 80.0, 0.5f, 40);
        check ("Reaction at 0: the picture does not follow the sound", none.frame().bass == 0.0f && none.frame().audio[(size_t) loudest (none.frame())] == 0);
        VisualSettings slow; slow.set (vpSmooth, 1.0f);
        VisualSettings fast; fast.set (vpSmooth, 0.0f);
        VisualDriver s1, s2; run (s1, slow, 80.0, 0.5f, 4); run (s2, fast, 80.0, 0.5f, 4);
        check ("more Smoothing follows more slowly", s1.frame().bass < s2.frame().bass * 0.85f, juce::String (s1.frame().bass, 3) + " < " + juce::String (s2.frame().bass, 3));
        const int row = low.frame().audio[(size_t) (kVisTexW * kVisHistRow + loudest (low.frame()))];
        check ("the earlier spectra fill up", row > 100 && low.frame().audio[(size_t) (kVisTexW * (kVisHistRow + 8) + loudest (low.frame()))] > 100, juce::String (row));
    }
    {   // beats: from the sound while stopped, from the song while it plays
        VisualSettings s;
        VisualDriver d;
        int beats = 0; float before = 0.0f;
        for (int i = 1; i <= 600; ++i)
        {
            visTestAudio (i / 60.0, l.data(), r.data(), n, 44100.0);
            d.advance (s, l.data(), r.data(), 44100.0, 1.0f / 60.0f, {});
            if (d.frame().beat > 0.75f && before <= 0.75f) ++beats;
            before = d.frame().beat;
        }
        check ("beats are heard in a stopped song (10 s with 21 kicks)", beats >= 17 && beats <= 24, juce::String (beats) + " found");
        VisualDriver t;
        VisTransport tr; tr.playing = true; tr.bpm = 120.0f;
        tr.beats = 8.0; run (t, s, 100.0, 0.0f, 1, tr); const float on = t.frame().beat;
        tr.beats = 8.6; run (t, s, 100.0, 0.0f, 1, tr); const float off = t.frame().beat;
        check ("while the song plays the beat comes from its position", on > 0.95f && off < 0.15f, juce::String (on, 2) + ", " + juce::String (off, 2));
        VisualSettings own; own.set (vpBeatSync, 0);
        VisualDriver u; tr.beats = 8.0; run (u, own, 100.0, 0.0f, 3, tr);
        check ("\"Beat from: the sound\" ignores the song position", u.frame().beat < 0.1f);
    }
    {   // movement
        VisualSettings s; s.set (vpSpeed, 0.0f); s.set (vpHueCycle, 0.0f);
        VisualDriver d; run (d, s, 100.0, 0.2f, 60);
        check ("speed 0 stands still", d.frame().time == 0.0f && d.frame().angle == 0.0f && d.frame().hue == 0.0f);
        s.set (vpSpeed, 2.0f); s.set (vpSpin, 0.5f); s.set (vpHueCycle, 0.8f); s.set (vpDriftX, 0.5f); s.set (vpDriftY, -0.5f); s.set (vpRotate, 90.0f);
        VisualDriver m; run (m, s, 100.0, 0.2f, 60);
        check ("speed, spin, rotate, hue cycle and drift move the picture", std::abs (m.frame().time - 2.0f) < 0.05f && std::abs (m.frame().angle - (1.5708f + 0.75f)) < 0.05f
                   && std::abs (m.frame().hue - 0.2f) < 0.02f && m.frame().driftX > 0.1f && m.frame().driftY < -0.1f);
    }
    {   // change of scene
        VisualSettings s; s.set (vpAuto, 1); s.set (vpScene, kNumVisDrawnScenes - 1); s.set (vpTrails, 0.1f);
        VisualDriver d; VisTransport tr; tr.bpm = 120.0f;
        run (d, s, 100.0, 0.0f, 470, tr); const int before = d.shownScene();
        run (d, s, 100.0, 0.0f, 12, tr);  const int after = d.shownScene(); const float trails = d.frame().settings.get (vpTrails);
        check ("\"Every 4 bars\" goes to the next scene after 8 s at 120 bpm (and round to the first)", before == kNumVisDrawnScenes - 1 && after == 0, juce::String (before) + " -> " + juce::String (after));
        check ("a change of scene fades over", trails > 0.5f, juce::String (trails, 2));
        run (d, s, 100.0, 0.0f, 180, tr);
        check ("the fade ends", d.frame().settings.get (vpTrails) == 0.1f);
        s.set (vpScene, 4); run (d, s, 100.0, 0.0f, 1, tr);
        check ("choosing a scene by hand shows that scene", d.shownScene() == 4);
    }
    {   // broken input
        VisualDriver d;
        for (int i = 0; i < n; ++i) { l[(size_t) i] = i % 3 == 0 ? std::numeric_limits<float>::quiet_NaN() : 1.0e30f; r[(size_t) i] = -std::numeric_limits<float>::infinity(); }
        for (int i = 0; i < 5; ++i) d.advance (def, l.data(), r.data(), 0.0, 5.0f, {});
        run (d, def, 100.0, 0.3f, 60);
        const auto& f = d.frame();
        check ("broken samples do not break the picture", std::isfinite (f.bass) && std::isfinite (f.beat) && std::isfinite (f.time) && f.bass > 0.05f);
    }
    log << runVisualRigTests();
    return log;
}

//==============================================================================
// Plays the song without the sound card, so that the checks make no sound (30 times a second)
struct VisualPump : juce::Timer
{
    explicit VisualPump (Engine& e) : engine (e) {}
    void timerCallback() override { juce::AudioSourceChannelInfo info (&buffer, 0, buffer.getNumSamples()); for (int i = 0; i < 3; ++i) { buffer.clear(); engine.getNextAudioBlock (info); } }
    Engine& engine;
    juce::AudioBuffer<float> buffer { 2, 490 };
};

//==============================================================================
// The picture of the manual: the window with a preset, the preview drawn by the graphics card and put into the snapshot of the window
inline void visualManualShot (VisualSynth& synth, juce::File file, std::function<void()> done)
{
    auto& song = synth.getDirector().getSong();
    visact::preset (song, 22);
    synth.showWindow();
    synth.getWindow()->setContentComponentSize (1180, 680);
    juce::Timer::callAfterDelay (1500, [&synth, file, done]
    {
        auto& panel = synth.getWindow()->getPanel();
        auto& view = panel.getView();
        panel.getControls().sync (true);
        auto once = std::make_shared<bool> (false);
        auto end = [done, once] { if (! *once) { *once = true; done(); } };
        view.capture ({ visTestFrame (visact::read (synth.getDirector().getSong())) }, view.getWidth(), view.getHeight(), 40, [&synth, file, end] (std::vector<juce::Image> v)
        {
            auto& p = synth.getWindow()->getPanel();
            if (! v.empty() && v[0].isValid())   // (without a picture the old one of the manual stays)
            {
                auto shot = p.createComponentSnapshot (p.getLocalBounds());
                { juce::Graphics g (shot); g.drawImageAt (v[0], p.getView().getX(), p.getView().getY()); }
                juce::PNGImageFormat png;
                juce::FileOutputStream out (file);
                if (out.openedOk()) { out.setPosition (0); out.truncate(); png.writeImageToStream (shot, out); }
            }
            end();
        });
        juce::Timer::callAfterDelay (20000, end);
    });
}

//==============================================================================
// The drawing, on the graphics card. Keeps itself alive until it has called `done`.
class VisualSelfTest : public std::enable_shared_from_this<VisualSelfTest>
{
public:
    // `pump` plays the song for the given number of seconds without a sound card (true), or stops it (false)
    VisualSelfTest (juce::File folder, std::function<VisualSynth&()> synth, std::function<void (bool)> play, std::function<void()> done)
        : dir (std::move (folder)), getSynth (std::move (synth)), playFn (std::move (play)), doneFn (std::move (done)) {}

    void start()
    {
        dir.createDirectory();
        log.clear();
        getSynth().showWindow();
        later (1200, [this] { if (film.isEmpty()) { director(); drawScenes(); } else drawFilm(); });
    }
    // (dev, --vis-film 20,21) only a strip of pictures of these scenes over a few seconds, one sheet per scene, then done: no full screen
    juce::Array<int> film;

    void drawFilm()
    {
        std::vector<VisFrame> frames;
        juce::StringArray titles;
        for (int sc : film)
            for (int i = 0; i < 16; ++i)
            {
                VisualSettings s; s.set (vpScene, (float) juce::jlimit (0, kNumVisScenes - 1, sc));
                for (int pr = kNumVisPresets - 1; pr > 0; --pr) if (visPreset (pr).choice (vpScene) == sc) { s = visPreset (pr); break; }   // (the scene's own preset, when it has one)
                const double t = 1.0 + i * 0.45;
                frames.push_back (visTestFrame (s, t, i == 15 ? 0.0f : 1.0f));
                titles.add (juce::String (t, 2) + " s" + (i == 15 ? "  (silence)" : ""));
            }
        capture (std::move (frames), kW, kH, 20, [this, titles] (std::vector<juce::Image> v)
        {
            for (int f = 0; f < film.size() && (int) v.size() >= (f + 1) * 16; ++f)
            {
                juce::StringArray part;
                for (int i = 0; i < 16; ++i) part.add (titles[f * 16 + i]);
                sheet ({ v.begin() + f * 16, v.begin() + (f + 1) * 16 }, part, 4, "film_" + juce::String (film[f]) + ".png");
            }
            check ("film drawn", (int) v.size() == 16 * film.size());
            finish();
        });
    }

private:
    static constexpr int kW = 480, kH = 270;

    void later (int ms, std::function<void()> f)
    {
        auto self = shared_from_this();
        juce::Timer::callAfterDelay (ms, [self, f] { f(); });
    }
    void check (const juce::String& what, bool ok, const juce::String& detail = {})
    {
        log << "visual drawing: " << what << (ok ? " OK" : " FAIL") << (detail.isEmpty() ? juce::String() : "  (" + detail + ")") << "\n";
        dir.getChildFile ("t_visuals.txt").replaceWithText (log);
    }
    // What the buttons do to the song: Reset, Undo, the morph that is kept, cancelled and finished
    void director()
    {
        auto& d = getSynth().getDirector();
        auto& song = d.getSong();
        const auto was = visact::read (song); const auto wasRig = visact::readRig (song);
        auto look = visPreset (9, was); look.set (vpDriftX, 0.4f); look.set (vpQuality, 1.0f);
        d.forgetSteps();
        visact::apply (song, look);
        visact::editRig (song, [] (VisualRig& r) { r.mode = 0; r.macros[1].value = 0.9f; r.macros[1].name = "Mine"; r.evolve = 0.4f; r.routes = { { kVisSrcBeat, vpZoom, 0.3f, 0.0f, 100.0f, 0 } };
                                                   VisLane l; l.target = vpGlow; l.points.push_back ({ 0.0, 0.2f }); l.points.push_back ({ 8.0, 0.8f }); r.lanes.clear(); r.lanes.push_back (l); r.text.title = "Title"; });
        const auto rigBefore = visact::readRig (song);
        d.resetScene();
        const auto now = visact::read (song); const auto rig = visact::readRig (song);
        check ("Reset: the same scene and quality, every setting normal, macros in the middle, no routes, no wandering; names, curves and text stay",
               now == visResetLook (look, look.choice (vpScene)) && now.get (vpQuality) == 1.0f && rig.macros[1].value == 0.5f && rig.macros[1].name == "Mine" && rig.routes.empty() && rig.evolve == 0.0f
                   && rig.lanes.size() == 1 && d.curvesOn() == 1 && rig.text.title == "Title");
        const bool back = d.stepBack();
        const auto rigBack = visact::readRig (song);
        check ("Undo brings back the look, the macros and the routes", back && visact::read (song) == look && VisualRig::JSON (rigBack.toVar()) == VisualRig::JSON (rigBefore.toVar()) && ! d.canStepBack());
        visact::editRig (song, [] (VisualRig& r) { r.routes.clear(); r.lanes.clear(); r.evolve = 0.0f; r.macros = VisualRig().macros; });
        d.setMorphScene (14); d.live.morphBlend = 30;
        d.setMorph (0.4f);
        const auto want = visHybrid (look, visOnlyScene (look, 14), 0.4f, 30);
        const bool kept = d.keepMorph() && visact::read (song) == want && ! d.live.morphOn;
        d.setMorph (0.7f); d.stopMorph();
        const bool cancelled = visact::read (song) == want && ! d.live.morphOn;
        d.setMorphScene (3); d.morphOver (0.0);
        const bool done = visact::read (song) == visOnlyScene (want, 3) && ! d.live.morphOn;
        const bool steps = d.stepBack() && visact::read (song) == want && d.stepBack() && visact::read (song) == look && ! d.canStepBack();
        check ("morph: keep, cancel, all the way, and back again step by step", kept && cancelled && done && steps, juce::String ((int) kept) + juce::String ((int) cancelled) + juce::String ((int) done) + juce::String ((int) steps));
        look.set (vpRotate, 45.0f); visact::apply (song, look);
        d.centreScene();
        auto mid = look; for (int id : { (int) vpRotate, (int) vpSpin, (int) vpDriftX, (int) vpDriftY }) mid.set (id, 0.0f);
        check ("\"Only centre the scene\" changes only turning and sliding", visact::read (song) == mid && d.stepBack() && visact::read (song) == look);
        visact::apply (song, was);
        visact::editRig (song, [&wasRig] (VisualRig& r) { r = wasRig; });
        d.forgetSteps();
        d.setMorphLook (visPreset (27), visPresetName (27)); d.live.morphBlend = kVisFirstMorph;
    }
    void capture (std::vector<VisFrame> frames, int w, int h, int times, std::function<void (std::vector<juce::Image>)> then)
    {
        auto self = shared_from_this();
        const int ticket = ++waiting;
        getSynth().getWindow()->getPanel().getView().capture (std::move (frames), w, h, times, [self, then, ticket] (std::vector<juce::Image> v)
        {
            if (ticket != self->waiting) return;
            ++self->waiting;
            then (std::move (v));
        });
        later (60000, [this, ticket]
        {
            if (ticket != waiting) return;
            check ("the graphics card answered", false, getSynth().getWindow()->getPanel().getView().getError());
            finish();
        });
    }
    static float difference (const juce::Image& a, const juce::Image& b)   // the mean difference of the colour values, 0..255
    {
        if (! a.isValid() || ! b.isValid() || a.getBounds() != b.getBounds()) return -1.0f;
        const juce::Image::BitmapData x (a, juce::Image::BitmapData::readOnly), y (b, juce::Image::BitmapData::readOnly);
        double sum = 0.0;
        for (int row = 0; row < a.getHeight(); ++row)
            for (int col = 0; col < a.getWidth(); ++col)
            {
                const auto p = x.getPixelColour (col, row), q = y.getPixelColour (col, row);
                sum += std::abs ((int) p.getRed() - (int) q.getRed()) + std::abs ((int) p.getGreen() - (int) q.getGreen()) + std::abs ((int) p.getBlue() - (int) q.getBlue());
            }
        return (float) (sum / (3.0 * a.getWidth() * a.getHeight()));
    }
    static void light (const juce::Image& a, float& mean, float& bright)   // mean brightness and the share of pixels that are clearly lit
    {
        mean = bright = 0.0f;
        if (! a.isValid()) return;
        const juce::Image::BitmapData x (a, juce::Image::BitmapData::readOnly);
        for (int row = 0; row < a.getHeight(); ++row)
            for (int col = 0; col < a.getWidth(); ++col)
            {
                const auto p = x.getPixelColour (col, row);
                const int m = juce::jmax (p.getRed(), p.getGreen(), p.getBlue());
                mean += (float) m; bright += m > 90 ? 1.0f : 0.0f;
            }
        mean /= (float) (a.getWidth() * a.getHeight()); bright /= (float) (a.getWidth() * a.getHeight());
    }
    void sheet (const std::vector<juce::Image>& pictures, const juce::StringArray& names, int columns, const juce::String& file)
    {
        const int rows = ((int) pictures.size() + columns - 1) / columns;
        juce::Image all (juce::Image::ARGB, columns * (kW + 4), rows * (kH + 22), true);
        {   // (the picture is only complete when the Graphics is gone)
            juce::Graphics g (all);
            g.fillAll (juce::Colour (0xff303030));
            for (int i = 0; i < (int) pictures.size(); ++i)
            {
                const int x = (i % columns) * (kW + 4), y = (i / columns) * (kH + 22);
                if (pictures[(size_t) i].isValid()) g.drawImageAt (pictures[(size_t) i], x, y + 18);
                g.setColour (juce::Colours::white); g.setFont (juce::FontOptions (14.0f));
                g.drawText (names[i], x + 4, y, kW, 18, juce::Justification::centredLeft);
            }
        }
        save (all, file);
    }
    void save (const juce::Image& image, const juce::String& file)
    {
        juce::PNGImageFormat png;
        const auto f = dir.getChildFile (file);
        f.deleteFile();
        juce::FileOutputStream out (f);
        if (out.openedOk()) png.writeImageToStream (image, out);
    }

    void drawScenes()
    {
        std::vector<VisFrame> frames;
        for (int i = 0; i < kNumVisDrawnScenes; ++i) { VisualSettings s; s.set (vpScene, (float) i); frames.push_back (visTestFrame (s)); }
        for (int i = 0; i < kNumVisDrawnScenes; ++i) { VisualSettings s; s.set (vpScene, (float) i); frames.push_back (visTestFrame (s, 2.9, 0.0f)); }   // silence
        for (int i = 0; i < kNumVisDrawnScenes; ++i) { VisualSettings s; s.set (vpScene, (float) i); frames.push_back (visTestFrame (s, 3.35)); }          // half a second later
        capture (std::move (frames), kW, kH, 20, [this] (std::vector<juce::Image> v)
        {
            const auto names = juce::StringArray::fromTokens (visParams()[vpScene].choices, "|", "");
            std::vector<juce::Image> first (v.begin(), v.begin() + juce::jmin ((int) v.size(), (int) kNumVisDrawnScenes));
            sheet (first, names, 4, "scenes.png");
            for (int i = 0; i < kNumVisDrawnScenes && (int) v.size() == 3 * kNumVisDrawnScenes; ++i)
            {
                float mean = 0, bright = 0; light (v[(size_t) i], mean, bright);
                const float sound = difference (v[(size_t) i], v[(size_t) (kNumVisDrawnScenes + i)]), moved = difference (v[(size_t) i], v[(size_t) (2 * kNumVisDrawnScenes + i)]);
                check ("scene " + names[i] + ": draws, follows the sound and moves", v[(size_t) i].isValid() && mean > 4.0f && mean < 235.0f && bright > 0.004f && sound > 1.0f && moved > 0.5f,
                       "light " + juce::String (mean, 1) + ", lit " + juce::String (bright * 100.0f, 1) + " %, sound " + juce::String (sound, 1) + ", time " + juce::String (moved, 1));
            }
            check ("all scenes were drawn", (int) v.size() == 3 * kNumVisDrawnScenes, getSynth().getWindow()->getPanel().getView().getError());
            float closest = 999.0f; juce::String pair;
            for (int a = 0; a < (int) first.size(); ++a)
                for (int b = a + 1; b < (int) first.size(); ++b)
                    if (const float d = difference (first[(size_t) a], first[(size_t) b]); d < closest) { closest = d; pair = names[a] + " / " + names[b]; }
            check ("no two scenes look the same", closest > 4.0f, "closest " + pair + ": " + juce::String (closest, 1));
            drawCamera();
        });
    }

    // the Camera scene, with a made-up picture in place of the webcam (no camera is opened by the checks)
    void drawCamera()
    {
        juce::Image made (juce::Image::RGB, 640, 360, true);
        {
            juce::Graphics g (made);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff203860), 0.0f, 0.0f, juce::Colour (0xffd08040), 640.0f, 360.0f, false));
            g.fillAll();
            g.setColour (juce::Colour (0xfff0d0b0)); g.fillEllipse (130.0f, 70.0f, 170.0f, 220.0f);
            g.setColour (juce::Colour (0xff101010)); g.fillEllipse (170.0f, 140.0f, 30.0f, 20.0f); g.fillEllipse (235.0f, 140.0f, 30.0f, 20.0f);
            g.setColour (juce::Colour (0xff30c060)); g.fillRect (430, 40, 90, 90);
            g.setColour (juce::Colours::white); g.setFont (juce::FontOptions (48.0f, juce::Font::bold)); g.drawText ("TEST", 360, 230, 220, 60, juce::Justification::centred);
        }
        auto frames = std::make_shared<std::vector<VisFrame>>();
        auto look = [] (int style, int mirror) { VisualSettings s; s.set (vpScene, (float) kVisCameraScene); s.set (vpTrails, 0.0f); s.set (vpPunch, 0.0f); s.set (vpFlash, 0.0f); s.set (vpCamStyle, (float) style); s.set (vpCamMirror, (float) mirror); return visTestFrame (s); };
        for (int style = 0; style < 6; ++style) frames->push_back (look (style, 0));
        frames->push_back (look (0, 1));
        VisCamera::get().setTestImage ({});
        capture ({ look (0, 0) }, kW, kH, 4, [this, frames, made] (std::vector<juce::Image> off)
        {
            VisCamera::get().setTestImage (made);
            capture (*frames, kW, kH, 4, [this, off] (std::vector<juce::Image> v)
            {
                VisCamera::get().setTestImage ({});
                if (v.size() != 7 || off.size() != 1) { check ("camera drawn", false, getSynth().getWindow()->getPanel().getView().getError()); drawSettings(); return; }
                const juce::StringArray names { "Natural", "Palette", "Black & white", "Outlines", "Silhouette", "Heat", "mirrored", "camera off" };
                juce::StringArray same;
                for (int a = 0; a < 6; ++a) for (int b = a + 1; b < 6; ++b) if (difference (v[(size_t) a], v[(size_t) b]) < 3.0f) same.add (names[a] + " / " + names[b]);
                float mean = 0, bright = 0; light (off[0], mean, bright);
                check ("camera: the picture is shown, every camera look differs, mirroring turns it", same.isEmpty() && difference (v[0], off[0]) > 10.0f && difference (v[0], v[6]) > 3.0f, same.joinIntoString (", "));
                check ("camera: off, a dim sign is drawn instead", off[0].isValid() && mean > 4.0f && mean < 60.0f, juce::String (mean, 1));
                auto shots = v; shots.push_back (off[0]);
                sheet (shots, names, 4, "camera.png");
                drawSettings();
            });
        });
    }

    void drawSettings()
    {
        // every setting changes the picture ("Change scene" is checked by the driver's own checks)
        struct Case { int id; VisualSettings base, changed; juce::String name; };
        auto cases = std::make_shared<std::vector<Case>>();
        for (int id = 0; id < kNumVisParams; ++id)
        {
            if (id == vpAuto) continue;
            const auto& p = visParams()[(size_t) id];
            VisualSettings base; base.set (vpScene, 1); base.set (vpTrails, 0.6f); base.set (vpPunch, 0.0f); base.set (vpFlash, 0.0f);
            if (id == vpMix || id == vpBlend) base.set (vpLayer2, 1 + 4);
            if (id == vpMask2) { base.set (vpLayer2, 1 + 4); base.set (vpMix, 0.8f); base.set (vpBlend, 1); }
            if (id == vpMix3 || id == vpBlend3 || id == vpMask3) { base.set (vpLayer3, 1 + 4); base.set (vpMix3, 0.8f); }
            if (id == vpBlend || id == vpBlend3) { base.set (vpMix, 0.55f); base.set (vpMix3, 0.55f); }
            if (id == vpPalette2) { base.set (vpLayer2, 1 + 4); base.set (vpMix, 0.8f); base.set (vpPalette, 3); }
            if (id == vpPalette3) { base.set (vpLayer3, 1 + 4); base.set (vpMix3, 0.8f); base.set (vpPalette, 3); }
            if (id >= vpKnobB1 && id <= vpKnobB4) { base.set (vpLayer2, 1 + 4); base.set (vpMix, 0.8f); base.set (vpBlend, 0); }
            if (id >= vpKnobC1 && id <= vpKnobC4) { base.set (vpLayer3, 1 + 4); base.set (vpMix3, 0.8f); }
            if (id == vpPunch || id == vpFlash || id == vpStrobe) base.set (id, 0.0f);
            if (id == vpBeatSync) base.set (vpPunch, 1.0f);
            if (id == vpCamStyle || id == vpCamMirror) continue;   // (checked by drawCamera)
            if (id == vpStreakShape) base.set (vpStreaks, 1.0f);
            if (id == vpFocusShape) base.set (vpFocus, 1.0f);
            if (id == vpDriftX || id == vpDriftY) base.set (vpScene, 0);
            const int slot = id >= vpFx1 && id <= vpFx3Beat ? (id - vpFx1) / 3 : -1;
            if (slot >= 0 && id != vpFx1 + slot * 3) base.set (vpFx1 + slot * 3, 9);   // (amount and "on the beat" need a filter in the slot)
            auto changed = base;
            float to = p.def > (p.lo + p.hi) * 0.5f ? p.lo : p.hi;
            if (id == vpScene) to = 4;
            else if (id == vpLayer2 || id == vpLayer3) to = 5;
            else if (id == vpHue) to = 0.4f;
            else if (id == vpRotate) to = 45;
            else if (id == vpTrails) to = 0.0f;
            else if (id == vpKaleido) to = 6;
            else if (id == vpTile) to = 3;
            else if (id == vpPunch || id == vpFlash || id == vpStrobe || id == vpSpin || id == vpDriftX || id == vpDriftY) to = 1.0f;
            changed.set (id, to);
            const auto name = slot >= 0 ? juce::String (p.group) + " " + p.name : juce::String (p.name);
            cases->push_back ({ id, base, changed, name });
            if (p.choices != nullptr && id != vpScene && id != vpLayer2 && id != vpLayer3)   // every choice of a list does something of its own
                for (int c = 0; c < visNumChoices (id); ++c)
                    if (c != changed.choice (id) && c != base.choice (id) && ! ((id == vpPalette2 || id == vpPalette3) && c == 1 + 3)) { auto other = base; other.set (id, (float) c); cases->push_back ({ id, base, other, name + " " + juce::String (c) }); }
        }
        std::vector<VisFrame> frames;
        for (auto& c : *cases)
        {
            auto a = visTestFrame (c.base), b = visTestFrame (c.changed);
            if (c.id == vpStrobe || c.id == vpFx1Beat || c.id == vpFx2Beat || c.id == vpFx3Beat) { a.beat = 0.2f; b.beat = 0.2f; }
            frames.push_back (a); frames.push_back (b);
        }
        capture (std::move (frames), kW, kH, 24, [this, cases] (std::vector<juce::Image> v)
        {
            juce::StringArray weak; int count = 0;
            for (size_t i = 0; i < cases->size() && 2 * i + 1 < v.size(); ++i)
            {
                const float d = difference (v[2 * i], v[2 * i + 1]);
                ++count;
                if (d < 0.4f) weak.add ((*cases)[i].name + " " + juce::String (d, 2));
                log << "    " << (*cases)[i].name << ": difference " << juce::String (d, 2) << "\n";
            }
            check ("every setting changes the picture (" + juce::String (count) + " cases)", count == (int) cases->size() && weak.isEmpty(), weak.joinIntoString (", "));
            drawKnobs();
        });
    }

    // the four settings of every scene: each one changes its scene, turned down or up from the middle
    void drawKnobs()
    {
        std::vector<VisFrame> frames;
        for (int scene = 0; scene < kNumVisDrawnScenes; ++scene)
        {
            VisualSettings s; s.set (vpScene, (float) scene); s.set (vpTrails, 0.0f); s.set (vpPunch, 0.0f); s.set (vpFlash, 0.0f);
            frames.push_back (visTestFrame (s));
            for (int k = 0; k < 4; ++k)
                for (float to : { 0.0f, 1.0f }) { auto c = s; c.set (vpKnobA1 + k, to); frames.push_back (visTestFrame (c)); }
        }
        capture (std::move (frames), kW, kH, 24, [this] (std::vector<juce::Image> v)
        {
            juce::StringArray weak;
            const bool all = (int) v.size() == kNumVisDrawnScenes * 9;
            for (int scene = 0; all && scene < kNumVisDrawnScenes; ++scene)
            {
                const auto& mid = v[(size_t) (scene * 9)];
                log << "    scene " << scene << ":";
                for (int k = 0; k < 4; ++k)
                {
                    const float lo = difference (mid, v[(size_t) (scene * 9 + 1 + k * 2)]), hi = difference (mid, v[(size_t) (scene * 9 + 2 + k * 2)]);
                    log << " " << visSceneKnobName (scene, k) << " " << juce::String (lo, 2) << "/" << juce::String (hi, 2) << ";";
                    if (juce::jmax (lo, hi) < 0.3f) weak.add (juce::String (scene) + " " + visSceneKnobName (scene, k) + " " + juce::String (juce::jmax (lo, hi), 2));
                }
                log << "\n";
            }
            check ("every scene has four settings of its own that change it", all && weak.isEmpty(), weak.joinIntoString (", "));
            // contact sheets: per scene a row of the middle and every setting turned down and up (five scenes a sheet)
            for (int first = 0; all && first < kNumVisDrawnScenes; first += 5)
            {
                std::vector<juce::Image> shots; juce::StringArray names;
                for (int scene = first; scene < juce::jmin (kNumVisDrawnScenes, first + 5); ++scene)
                    for (int i = 0; i < 9; ++i)
                    {
                        shots.push_back (v[(size_t) (scene * 9 + i)]);
                        names.add (i == 0 ? juce::StringArray::fromTokens (visParams()[vpScene].choices, "|", "")[scene] : juce::String (visSceneKnobName (scene, (i - 1) / 2)) + ((i - 1) % 2 == 0 ? " 0" : " 1"));
                    }
                sheet (shots, names, 9, "knobs_" + juce::String (first / 5) + ".png");
            }
            drawBlends();
        });
    }

    // every way to put a layer on the picture: on two pairs of scenes, also as the third layer on two others; a mix of 0 is the picture without it, and a
    // mix of 1 of the morphs is the layer alone. Then the reset, and a whole morph step by step.
    void drawBlends()
    {
        auto with = [] (int under, int over, int blend, float mix, int slot = 1)
        {
            VisualSettings s;
            s.set (vpTrails, 0.0f); s.set (vpPunch, 0.0f); s.set (vpFlash, 0.0f);
            s.set (vpScene, (float) under); s.set (vpPalette, 4); 
            if (slot == 2) { s.set (vpLayer2, 1 + 1); s.set (vpMix, 0.6f); s.set (vpBlend, 1); }
            s.set (slot == 1 ? vpLayer2 : vpLayer3, (float) (over + 1)); s.set (slot == 1 ? vpMix : vpMix3, mix); s.set (slot == 1 ? vpBlend : vpBlend3, (float) blend);
            s.set (slot == 1 ? vpPalette2 : vpPalette3, 1 + 6);
            auto f = visTestFrame (s); f.beat = 0.8f; return f;
        };
        auto plain = [] (int scene, int palette) { VisualSettings s; s.set (vpTrails, 0.0f); s.set (vpPunch, 0.0f); s.set (vpFlash, 0.0f); s.set (vpScene, (float) scene); s.set (vpPalette, (float) palette); auto f = visTestFrame (s); f.beat = 0.8f; return f; };
        std::vector<VisFrame> frames;
        for (auto pair : { std::pair<int, int> { 6, 7 }, std::pair<int, int> { 4, 36 } })
        {
            frames.push_back (plain (pair.first, 4)); frames.push_back (plain (pair.second, 6));
            for (int b = 0; b < kNumVisBlends; ++b) frames.push_back (with (pair.first, pair.second, b, 0.55f));
            for (int b = 0; b < kNumVisBlends; ++b) { frames.push_back (with (pair.first, pair.second, b, 0.002f)); frames.push_back (with (pair.first, pair.second, b, 1.0f)); }
        }
        const size_t third = frames.size();
        frames.push_back (with (6, 36, 0, 0.0f, 2));
        for (int b = 0; b < kNumVisBlends; ++b) frames.push_back (with (6, 36, b, 0.55f, 2));
        capture (std::move (frames), kW, kH, 6, [this, third] (std::vector<juce::Image> v)
        {
            const int n = kNumVisBlends, per = 2 + 3 * n;
            if ((int) v.size() != 2 * per + 1 + n) { check ("blends drawn", false, getSynth().getWindow()->getPanel().getView().getError()); drawTransitions(); return; }
            const auto names = juce::StringArray::fromTokens (TK_VIS_BLENDS, "|", "");
            juce::StringArray weak, dark, same, start, end;
            for (int p = 0; p < 2; ++p)
            {
                const auto* base = v.data() + p * per;
                std::vector<juce::Image> shots { base[0], base[1] }; juce::StringArray titles { "the scene", "the layer" };
                for (int b = 0; b < n; ++b)
                {
                    const auto& mid = base[2 + b]; const auto& lo = base[2 + n + 2 * b]; const auto& hi = base[3 + n + 2 * b];
                    float mean = 0, bright = 0; light (mid, mean, bright);
                    const float d = difference (mid, base[0]);
                    log << "    " << names[b] << (p == 0 ? " (fractal on horizon)" : " (mandala on plasma)") << ": from the scene " << juce::String (d, 2) << ", from the layer " << juce::String (difference (mid, base[1]), 2)
                        << ", at 0 " << juce::String (difference (lo, base[0]), 2) << ", at 1 " << juce::String (difference (hi, base[1]), 2) << ", light " << juce::String (mean, 1) << "\n";
                    if (d < 1.0f) weak.add (names[b] + " " + juce::String (d, 2));
                    if (! mid.isValid() || mean < 3.0f || mean > 245.0f) dark.add (names[b] + " " + juce::String (mean, 1));
                    if (difference (lo, base[0]) > 1.0f) start.add (names[b] + " " + juce::String (difference (lo, base[0]), 2));
                    if (visBlendMorphs (b) && difference (hi, base[1]) > 0.6f) end.add (names[b] + " " + juce::String (difference (hi, base[1]), 2));
                    if (p == 1) for (int c = 0; c < b; ++c) if (difference (mid, base[2 + c]) < 0.8f) same.add (names[b] + " / " + names[c]);
                    shots.push_back (mid); titles.add (names[b]);
                }
                sheet (shots, titles, 6, p == 0 ? "blends_horizon.png" : "blends_plasma.png");
            }
            check (juce::String (n) + " ways to put on a layer: each one changes the picture and leaves it visible", weak.isEmpty() && dark.isEmpty(), weak.joinIntoString (", ") + " / " + dark.joinIntoString (", "));
            check ("no two of them look the same", same.isEmpty(), same.joinIntoString (", "));
            check ("a mix of almost nothing is the scene without the layer", start.isEmpty(), start.joinIntoString (", "));
            check ("Crossfade and the ten morphs: a mix of 1 is the layer alone, in its own colours", end.isEmpty(), end.joinIntoString (", "));
            juce::StringArray weak3; std::vector<juce::Image> shots; juce::StringArray titles;
            for (int b = 0; b < n; ++b)
            {
                const float d = difference (v[third + 1 + (size_t) b], v[third]);
                if (d < 1.0f) weak3.add (names[b] + " " + juce::String (d, 2));
                shots.push_back (v[third + 1 + (size_t) b]); titles.add (names[b]);
            }
            sheet (shots, titles, 6, "blends_third.png");
            check ("all of them also work as the third layer, on a picture of two scenes", weak3.isEmpty(), weak3.joinIntoString (", "));
            drawMorph();
        });
    }

    // a morph between two whole looks, and into a scene: small steps stay small (nothing jumps but what has to switch half way), the ends are the looks
    void drawMorph()
    {
        auto a = visPreset (6), b = visPreset (13);   // (the synthwave horizon with its light, into the mandala of two scenes)
        for (auto* s : { &a, &b }) { s->set (vpTrails, 0.0f); s->set (vpSpin, 0.0f); s->set (vpPunch, 0.0f); s->set (vpFlash, 0.0f); }
        const auto only = visOnlyScene (a, 18);
        auto frames = std::make_shared<std::vector<VisFrame>>();
        const std::vector<float> at { 0.0f, 0.01f, 0.2f, 0.4f, 0.495f, 0.505f, 0.6f, 0.8f, 0.99f, 1.0f };
        const int ways = visMorphNames().size();
        for (int way = 0; way < ways; ++way)
            for (float m : at) { auto f = visTestFrame (visHybrid (a, way % 2 == 0 ? only : b, m, visMorphBlend (way))); f.beat = 0.5f; frames->push_back (f); }
        capture (*frames, kW, kH, 4, [this, at, ways] (std::vector<juce::Image> v)
        {
            if ((int) v.size() != ways * (int) at.size()) { check ("morphs drawn", false); drawTransitions(); return; }
            const auto names = visMorphNames();
            juce::StringArray bad, still; std::vector<juce::Image> shots; juce::StringArray titles;
            for (int way = 0; way < ways; ++way)
            {
                const auto* r = v.data() + way * (int) at.size();
                const float from = difference (r[0], r[1]), middle = difference (r[4], r[5]), to = difference (r[8], r[9]), whole = difference (r[0], r[9]);
                log << "    morph " << names[way] << (way % 2 == 0 ? " into a scene" : " into a preset") << ": start " << juce::String (from, 2) << ", middle " << juce::String (middle, 2) << ", end " << juce::String (to, 2)
                    << ", from A to B " << juce::String (whole, 1) << "\n";
                // (into the preset the kaleidoscope switches half way: there the app fades)
                if (from > 3.0f || to > 3.5f || (way % 2 == 0 && middle > 6.0f)) bad.add (names[way] + " " + juce::String (from, 1) + " / " + juce::String (middle, 1) + " / " + juce::String (to, 1));
                if (difference (r[3], r[0]) < 2.0f || difference (r[6], r[9]) < 2.0f) still.add (names[way]);
                for (int i : { 0, 2, 3, 6, 7, 9 }) { shots.push_back (r[i]); titles.add (names[way] + " " + juce::String (juce::roundToInt (at[(size_t) i] * 100.0f)) + " %"); }
            }
            sheet (shots, titles, 6, "morphs.png");
            check ("a morph starts as A, ends as B and does not jump on the way", bad.isEmpty(), bad.joinIntoString (", "));
            check ("every way to morph has its own pictures between A and B", still.isEmpty(), still.joinIntoString (", "));
            drawTransitions();
        });
    }

    // every transition: starts as A, ends as B, and has a middle of its own
    void drawTransitions()
    {
        auto composite = [] (int type, float mix, float beatPos)
        {
            VisComposite c;
            c.a = visTestFrame (visPreset (1, {}));
            c.b = visTestFrame (visPreset (12, {}));
            c.hasB = true; c.mix = mix; c.type = type; c.beatPos = beatPos;
            return c;
        };
        std::vector<VisComposite> list;
        list.push_back (composite (1, 0.0f, 0.0f));                       // A alone
        list.push_back (composite (1, 1.0f, 0.0f));                       // B alone
        for (int t = 1; t < kVisNumTransitions; ++t)
            for (float p : { 0.002f, 0.5f, 0.998f }) list.push_back (composite (t, p, t == 12 ? 0.4f : 0.1f));
        list.push_back (composite (12, 0.5f, 0.1f));                      // beat swap: the other half of the half beat
        getSynth().getWindow()->getPanel().getView().captureComposites (std::move (list), kW, kH, [this] (std::vector<juce::Image> v)
        {
            const int n = kVisNumTransitions - 1;
            if ((int) v.size() != 2 + 3 * n + 1) { check ("transitions drawn", false); drawFilters(); return; }
            const auto names = visTransitionNames();
            juce::StringArray wrongStart, wrongEnd, noMiddle, same;
            std::vector<juce::Image> middles; juce::StringArray titles;
            {
                for (int k = 0; k < n; ++k)
                {
                    const int t = k + 1;
                    const auto& start = v[(size_t) (2 + 3 * k)]; const auto& mid = v[(size_t) (3 + 3 * k)]; const auto& end = v[(size_t) (4 + 3 * k)];
                    if (difference (start, v[0]) > 2.5f) wrongStart.add (names[t] + " " + juce::String (difference (start, v[0]), 1));
                    if (difference (end, v[1]) > 3.0f) wrongEnd.add (names[t] + " " + juce::String (difference (end, v[1]), 1));
                    if (t != 12 && (difference (mid, v[0]) < 2.0f || difference (mid, v[1]) < 2.0f)) noMiddle.add (names[t]);
                    for (int j = 0; j < k; ++j) if (t != 12 && j + 1 != 12 && difference (mid, v[(size_t) (3 + 3 * j)]) < 1.0f) same.add (names[t] + " = " + names[j + 1]);
                    middles.push_back (mid); titles.add (names[t]);
                    log << "    " << names[t] << ": from A " << juce::String (difference (mid, v[0]), 2) << ", from B " << juce::String (difference (mid, v[1]), 2) << "\n";
                }
            }
            sheet (middles, titles, 4, "transitions.png");
            const auto& swapA = v[(size_t) (3 + 3 * 11)];   // (4/5 into the half beat: A)
            const auto& swapB = v[v.size() - 1];             // (1/5 into it: B)
            check ("every transition starts as look A and ends as look B", wrongStart.isEmpty() && wrongEnd.isEmpty(), wrongStart.joinIntoString (", ") + " / " + wrongEnd.joinIntoString (", "));
            check ("every transition has a middle of its own", noMiddle.isEmpty() && same.isEmpty(), noMiddle.joinIntoString (", ") + " " + same.joinIntoString (", "));
            check ("beat swap shows both in turn", difference (swapA, v[0]) < 3.0f && difference (swapB, v[1]) < 3.0f && difference (swapA, swapB) > 3.0f,
                   juce::String (difference (swapA, v[0]), 1) + " / " + juce::String (difference (swapB, v[1]), 1));
            drawFilters();
        });
    }

    void drawFilters()
    {
        auto with = [] (int scene, std::initializer_list<std::pair<int, float>> chain, float beat = 0.4f)
        {
            VisualSettings s; s.set (vpScene, (float) scene); s.set (vpTrails, 0.0f); s.set (vpPunch, 0.0f); s.set (vpFlash, 0.0f);
            int slot = 0;
            for (auto& c : chain) { s.set (vpFx1 + slot * 3, (float) c.first); s.set (vpFx1Amt + slot * 3, c.second); s.set (vpFx1Beat + slot * 3, 0.0f); ++slot; }
            auto f = visTestFrame (s); f.beat = beat; return f;
        };
        std::vector<VisFrame> frames;
        for (int scene : { 6, 7 })
        {
            frames.push_back (with (scene, {}));
            for (int i = 1; i <= kNumVisFilters; ++i) frames.push_back (with (scene, { { i, 0.7f } }));
        }
        const int per = kNumVisFilters + 1;
        // then: chains, the same two filters the other way round, and filters that must do nothing
        frames.push_back (with (7, { { 9, 0.6f }, { 13, 0.6f } }));
        frames.push_back (with (7, { { 13, 0.6f }, { 9, 0.6f } }));
        frames.push_back (with (6, { { 1, 0.8f }, { 5, 0.6f }, { 3, 0.6f } }));
        frames.push_back (with (7, { { 17, 0.0f }, { 9, 0.0f }, { 5, 0.0f } }));
        { auto f = with (7, { { 9, 1.0f } }, 0.0f); f.settings.set (vpFx1Beat, 1.0f); frames.push_back (f); }
        { auto f = with (7, { { 9, 0.7f } }); f.settings.set (vpFx1, 0); f.settings.set (vpFx2, 9); f.settings.set (vpFx2Amt, 0.7f); f.settings.set (vpFx2Beat, 0); frames.push_back (f); }
        { auto f = with (7, { { 9, 1.0f }, { 5, 1.0f }, { 13, 1.0f } }, 1.0f); frames.push_back (f); }
        // inverted, grainy and darkened in the corners, then crushed to two shades a colour: only if the filter comes after all of that are few colours left
        { auto f = with (4, { { 16, 1.0f } }, 0.0f); f.settings.set (vpInvert, 1); f.settings.set (vpGrain, 0.8f); f.settings.set (vpVignette, 0.8f); f.settings.set (vpGlow, 0.8f); frames.push_back (f); }
        capture (std::move (frames), kW, kH, 24, [this, per] (std::vector<juce::Image> v)
        {
            if ((int) v.size() != 2 * per + 8) { check ("filters drawn", false, getSynth().getWindow()->getPanel().getView().getError()); finish(); return; }
            const auto names = juce::StringArray::fromTokens (visParams()[vpFx1].choices, "|", "");
            juce::StringArray weak, dark, same;
            for (int i = 1; i < per; ++i)
                for (int base : { 0, per })
                {
                    const float d = difference (v[(size_t) base], v[(size_t) (base + i)]);
                    float mean = 0, bright = 0; light (v[(size_t) (base + i)], mean, bright);
                    log << "    " << names[i] << " on scene " << (base == 0 ? 6 : 7) << ": difference " << juce::String (d, 2) << ", light " << juce::String (mean, 1) << "\n";
                    if (d < 2.0f) weak.add (names[i] + " " + juce::String (d, 2));
                    if (! v[(size_t) (base + i)].isValid() || mean < 3.0f || bright < 0.003f || mean > 245.0f) dark.add (names[i] + " " + juce::String (mean, 1));
                }
            check ("every filter bends the picture", weak.isEmpty(), weak.joinIntoString (", "));
            check ("every filter leaves a visible picture", dark.isEmpty(), dark.joinIntoString (", "));
            for (int a = 1; a < per; ++a)
                for (int b = a + 1; b < per; ++b)
                    if (difference (v[(size_t) (per + a)], v[(size_t) (per + b)]) < 2.0f) same.add (names[a] + " / " + names[b]);
            check ("no two filters look the same", same.isEmpty(), same.joinIntoString (", "));
            const size_t k = (size_t) (2 * per);
            const auto& clean = v[(size_t) per];
            check ("two filters work one after the other, and the order matters", difference (v[k], v[k + 1]) > 2.0f && difference (v[k], v[(size_t) (per + 9)]) > 2.0f,
                   "swapped " + juce::String (difference (v[k], v[k + 1]), 1));
            check ("three filters at once", v[k + 2].isValid() && difference (v[k + 2], v[0]) > 4.0f);
            check ("filters at amount 0 change nothing", difference (v[k + 3], clean) < 0.05f, juce::String (difference (v[k + 3], clean), 3));
            check ("\"On the beat\" 1: nothing between the beats", difference (v[k + 4], clean) < 0.05f, juce::String (difference (v[k + 4], clean), 3));
            check ("a filter works the same in any slot", difference (v[k + 5], v[(size_t) (per + 9)]) < 2.5f && difference (v[k + 5], clean) > 2.0f,
                   juce::String (difference (v[k + 5], v[(size_t) (per + 9)]), 2));
            {
                std::set<juce::uint32> colours;
                if (v[k + 7].isValid())
                    for (int y = 0; y < v[k + 7].getHeight(); ++y)
                        for (int x = 0; x < v[k + 7].getWidth(); ++x) colours.insert (v[k + 7].getPixelAt (x, y).getARGB());
                check ("the filters come at the end of the chain (after grain, glow, inverting and dark corners)", ! colours.empty() && colours.size() <= 64, juce::String ((int) colours.size()) + " colours");
            }
            juce::StringArray titles; std::vector<juce::Image> shots;
            for (int base : { 0, per }) for (int i = 0; i < per; ++i) { titles.add (i == 0 ? juce::String ("no filter") : names[i]); shots.push_back (v[(size_t) (base + i)]); }
            sheet ({ shots.begin(), shots.begin() + per }, titles, 4, "filters_horizon.png");
            juce::StringArray second; for (int i = 0; i < per; ++i) second.add (titles[per + i]);
            sheet ({ shots.begin() + per, shots.end() }, second, 4, "filters_fractal.png");
            if (v[k + 6].isValid()) save (v[k + 6], "extreme.png");
            drawLight();
        });
    }

    // light, film and atmosphere (VisualPost.h): each on its own, over two scenes, next to the plain picture
    void drawLight()
    {
        struct Look { const char* name; std::vector<std::pair<int, float>> set; };
        static const std::vector<Look> looks { { "plain (all off)", {} }, { "Glow", { { vpGlow, 0.8f } } }, { "Light streaks: across", { { vpStreaks, 0.8f } } },
            { "Light streaks: star", { { vpStreaks, 0.8f }, { vpStreakShape, 2 } } }, { "Light rays", { { vpRays, 0.8f } } }, { "Film look", { { vpFilm, 1.0f }, { vpGlow, 0.35f } } },
            { "Grade: teal & orange", { { vpGrade, 1 } } }, { "Grade: violet night", { { vpGrade, 4 } } }, { "Grade: bleach", { { vpGrade, 5 } } },
            { "Mist", { { vpMist, 0.8f } } }, { "Particles", { { vpDust, 0.8f } } }, { "Soft focus", { { vpFocus, 0.8f } } } };
        std::vector<VisFrame> frames;
        for (int scene : { 0, 15 })
            for (const auto& l : looks)
            {
                VisualSettings s; s.set (vpScene, (float) scene); s.set (vpPalette, scene == 0 ? 0.0f : 1.0f); s.set (vpTrails, 0.0f); s.set (vpGlow, 0.0f); s.set (vpFilm, 0.0f);
                for (const auto& p : l.set) s.set (p.first, p.second);
                frames.push_back (visTestFrame (s));
            }
        capture (std::move (frames), kW, kH, 4, [this] (std::vector<juce::Image> v)
        {
            const int n = (int) looks.size();
            if ((int) v.size() != 2 * n) { check ("light and atmosphere drawn", false); drawPresets(); return; }
            juce::StringArray same, names;
            for (const auto& l : looks) names.add (l.name);
            for (int i = 1; i < n; ++i)
                if (difference (v[(size_t) i], v[0]) < 0.4f && difference (v[(size_t) (n + i)], v[(size_t) n]) < 0.4f) same.add (names[i]);
            check ("every kind of light and atmosphere is seen", same.isEmpty(), same.joinIntoString (", "));
            sheet ({ v.begin(), v.begin() + n }, names, 4, "light_tunnel.png");
            sheet ({ v.begin() + n, v.end() }, names, 4, "light_city.png");
            drawPresets();
        });
    }
    void drawPresets()
    {
        std::vector<VisFrame> frames;
        for (int i = 0; i < kNumVisPresets; ++i) frames.push_back (visTestFrame (visPreset (i)));
        juce::Random r (5);
        for (int i = 0; i < 16; ++i) frames.push_back (visTestFrame (visRandom (r)));
        capture (std::move (frames), kW, kH, 40, [this] (std::vector<juce::Image> v)
        {
            if ((int) v.size() != kNumVisPresets + 16) { check ("presets drawn", false); finish(); return; }
            juce::StringArray names, dark;
            for (int i = 0; i < kNumVisPresets; ++i)
            {
                names.add (visPresetName (i));
                float mean = 0, bright = 0; light (v[(size_t) i], mean, bright);
                if (mean < 4.0f || bright < 0.004f || mean > 240.0f) dark.add (names[i] + " " + juce::String (mean, 1));
            }
            check ("every preset gives a visible picture", dark.isEmpty(), dark.joinIntoString (", "));
            sheet ({ v.begin(), v.begin() + kNumVisPresets }, names, 4, "presets.png");
            juce::StringArray rn; int black = 0;
            for (int i = 0; i < 16; ++i)
            {
                rn.add ("random " + juce::String (i + 1));
                float mean = 0, bright = 0; light (v[(size_t) (kNumVisPresets + i)], mean, bright);
                if (mean < 3.0f) ++black;
            }
            check ("random looks are visible", black <= 1, juce::String (black) + " of 16 nearly black");
            sheet ({ v.begin() + kNumVisPresets, v.end() }, rn, 4, "random.png");
            checkEvolving();
        });
    }

    // The evolving scenes after about 1, 8 and 30 seconds: they must stay alive and keep changing
    void checkEvolving()
    {
        auto frames = std::make_shared<std::vector<VisFrame>>();
        juce::StringArray names = juce::StringArray::fromTokens (visParams()[vpScene].choices, "|", "");
        auto which = std::make_shared<std::vector<int>>();
        for (int i = 0; i < kNumVisScenes; ++i)
            if (vis::simInfo (i).step != nullptr) which->push_back (i);
        auto pictures = std::make_shared<std::vector<juce::Image>>();
        auto next = std::make_shared<std::function<void (size_t)>>();
        *next = [this, which, pictures, next, names] (size_t at)
        {
            static constexpr int lengths[] = { 60, 480, 1800 };
            if (at >= which->size() * 3)
            {
                juce::StringArray titles;
                for (size_t i = 0; i < which->size(); ++i)
                {
                    const auto name = names[(*which)[i]];
                    bool alive = true;
                    juce::String detail;
                    for (int k = 0; k < 3; ++k)
                    {
                        float mean = 0, bright = 0; light ((*pictures)[i * 3 + (size_t) k], mean, bright);
                        alive = alive && mean > 5.0f && mean < 220.0f && bright > 0.02f;
                        detail << "light " << juce::String (mean, 1) << " lit " << juce::String (bright * 100.0f, 0) << " %; ";
                        titles.add (name + " after " + juce::String (lengths[k] / 60) + " s");
                    }
                    const float d = difference ((*pictures)[i * 3 + 1], (*pictures)[i * 3 + 2]);
                    check (name + ": still alive after 30 s and still changing", alive && d > 3.0f, detail + "change " + juce::String (d, 1));
                }
                sheet (*pictures, titles, 3, "evolving.png");
                checkSizes();
                juce::MessageManager::callAsync ([next] { *next = nullptr; });   // (later: this function is the one that runs now; emptying it here freed it while it ran)
                return;
            }
            VisualSettings s; s.set (vpScene, (float) (*which)[at / 3]); s.set (vpTrails, 0.0f);
            capture ({ visTestFrame (s, 2.9 + 0.48 * (double) (at % 3)) }, kW, kH, lengths[at % 3], [pictures, next, at] (std::vector<juce::Image> v)
            {
                pictures->push_back (v.empty() ? juce::Image() : v[0]);
                const auto keep = next;
                if (*keep) (*keep) (at + 1);
            });
        };
        const auto run = *next;
        run (0);
    }

    // How long a 1920 x 1080 picture of each scene takes on this graphics card (reported; it fails only when one is far too slow)
    void checkSpeed (int scene = 0, std::shared_ptr<juce::StringArray> slow = std::make_shared<juce::StringArray>())
    {
        if (scene >= kNumVisScenes)
        {
            check ("every scene is fast enough at 1920 x 1080", slow->isEmpty(), slow->joinIntoString (", "));
            checkWindows();
            return;
        }
        VisualSettings s; s.set (vpScene, (float) scene);
        const auto f = visTestFrame (s);
        capture ({ f }, 1920, 1080, 2, [this, f, scene, slow] (std::vector<juce::Image>)   // (first once, so that the shader is built and an evolving scene is warm)
        {
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            capture ({ f, f, f }, 1920, 1080, 20, [this, scene, slow, t0] (std::vector<juce::Image> v)
            {
                const double ms = (juce::Time::getMillisecondCounterHiRes() - t0) / 60.0;
                const auto name = juce::StringArray::fromTokens (visParams()[vpScene].choices, "|", "")[scene];
                log << "    " << name << ": about " << juce::String (ms, 1) << " ms a frame\n";
                if (ms > 25.0 || v.empty() || ! v[0].isValid()) slow->add (name + " " + juce::String (ms, 1) + " ms");
                checkSpeed (scene + 1, slow);
            });
        });
    }

    void checkSizes()   // a large and a tiny picture, and the three qualities
    {
        VisualSettings s; s.set (vpScene, 7); s.set (vpLayer2, 1 + 12);
        s.set (vpFx1, 2); s.set (vpFx2, 14); s.set (vpFx3, 13);   // (the filters that read the most)
        s.set (vpStreaks, 0.6f); s.set (vpStreakShape, 2); s.set (vpRays, 0.5f); s.set (vpMist, 0.5f); s.set (vpDust, 0.6f); s.set (vpFocus, 0.6f); s.set (vpGrade, 1);   // (and all the light and atmosphere)
        auto f = visTestFrame (s);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        capture ({ f }, 1920, 1080, 60, [this, f, t0] (std::vector<juce::Image> big)
        {
            const double ms = (juce::Time::getMillisecondCounterHiRes() - t0) / 60.0;
            check ("a 1920 x 1080 picture", ! big.empty() && big[0].isValid(), "about " + juce::String (ms, 1) + " ms a frame for two heavy scenes, all light and atmosphere and three heavy filters at high quality");
            if (! big.empty() && big[0].isValid()) save (big[0], "large.png");
            capture ({ f }, 33, 21, 3, [this] (std::vector<juce::Image> tiny)
            {
                check ("a very small picture", ! tiny.empty() && tiny[0].isValid());
                checkSpeed();
            });
        });
    }

    void checkWindows()
    {
        playFn (true);
        before = getSynth().getWindow()->getPanel().getView().framesDrawn();
        later (2000, [this]
        {
            auto& panel = getSynth().getWindow()->getPanel();
            const int frames = panel.getView().framesDrawn() - before;
            check ("the preview draws by itself", frames > 30 && panel.getView().getError().isEmpty(), juce::String (frames) + " frames in 2 s");
            VisFrame f; getSynth().getDirector().copyFrame (f);
            check ("the picture hears the song that plays", f.level > 0.05f && f.bass + f.mid + f.treble > 0.05f, "level " + juce::String (f.level, 2) + ", bass " + juce::String (f.bass, 2));
            panelShot = panel.createComponentSnapshot (panel.getLocalBounds());
            capture ({ f }, panel.getView().getWidth(), panel.getView().getHeight(), 40, [this] (std::vector<juce::Image> now)
            {
                auto& p = getSynth().getWindow()->getPanel();
                if (! now.empty() && now[0].isValid()) { juce::Graphics g (panelShot); g.drawImageAt (now[0], p.getView().getX(), p.getView().getY()); }
                save (panelShot, "window.png");
                openFull();
            });
        });
    }
    void openFull()
    {
        getSynth().getWindow()->getPanel().fillScreens();
        getSynth().showFullScreen (0);
        later (1800, [this]
        {
            auto* stage = getSynth().getStage();
            const auto& screen = juce::Desktop::getInstance().getDisplays().displays.getReference (0);
            const bool there = stage != nullptr && stage->isOnDesktop() && stage->isShowing();
            check ("full screen: a window of its own", there && getSynth().getWindow() != nullptr && stage->getPeer() != getSynth().getWindow()->getPeer());
            if (! there) { finish(); return; }
            const auto b = stage->getScreenBounds();
            check ("full screen covers the whole screen", std::abs (b.getX() - screen.totalArea.getX()) <= 2 && std::abs (b.getY() - screen.totalArea.getY()) <= 2
                       && std::abs (b.getWidth() - screen.totalArea.getWidth()) <= 2 && std::abs (b.getHeight() - screen.totalArea.getHeight()) <= 2,
                   b.toString() + " on " + screen.totalArea.toString());
            check ("full screen draws", stage->getView().framesDrawn() > 20 && stage->getView().getError().isEmpty(), juce::String (stage->getView().framesDrawn()) + " frames");
            auto& song = getSynth().getDirector().getSong();
            auto scene = [&song] { return visact::read (song).choice (vpScene); };
            const int s0 = scene();
            stage->keyPressed (juce::KeyPress (juce::KeyPress::rightKey));
            const int s1 = scene();
            stage->keyPressed (juce::KeyPress (juce::KeyPress::leftKey)); stage->keyPressed (juce::KeyPress (juce::KeyPress::leftKey));
            const int s2 = scene();
            const float v0 = visact::read (song).get (vpSpeed);
            stage->keyPressed (juce::KeyPress (juce::KeyPress::upKey));
            const float v1 = visact::read (song).get (vpSpeed);
            const auto look = visact::read (song);
            stage->keyPressed (juce::KeyPress ('r', {}, 'r'));
            const bool random = visact::read (song) != look;
            stage->keyPressed (juce::KeyPress ('p', {}, 'p'));
            const bool preset = visact::read (song) == visPreset (1, visact::read (song));
            stage->keyPressed (juce::KeyPress ('f', {}, 'f'));
            const bool filtered = visact::read (song).choice (vpFx1) > 0;
            stage->keyPressed (juce::KeyPress ('x', {}, 'x'));
            const bool cleared = visact::read (song).choice (vpFx1) == 0 && visact::read (song).choice (vpFx2) == 0;
            check ("full screen keys: scene, speed, random, preset, filters",
                   s1 == (s0 + 1) % kNumVisDrawnScenes && s2 == (s0 + kNumVisDrawnScenes - 1) % kNumVisDrawnScenes && v1 > v0 + 0.05f && random && preset && filtered && cleared);
            stage->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
            later (500, [this]
            {
                check ("Esc closes the full screen", getSynth().getStage() == nullptr);
                auto& panel = getSynth().getWindow()->getPanel();
                auto& song2 = getSynth().getDirector().getSong();
                panel.getControls().sync (true);
                // the controls of the window change the song
                auto* zoom = dynamic_cast<juce::Slider*> (panel.getControls().control (vpZoom));
                auto* palette = dynamic_cast<juce::ComboBox*> (panel.getControls().control (vpPalette));
                if (zoom != nullptr) zoom->setValue (2.0, juce::sendNotificationSync);
                if (palette != nullptr) palette->setSelectedId (3, juce::sendNotificationSync);
                check ("the controls change the settings of the song", visact::read (song2).get (vpZoom) == 2.0f && visact::read (song2).choice (vpPalette) == 2);
                getSynth().getWindow()->closeButtonPressed();
                const int drawn = panel.getView().framesDrawn();
                later (600, [this, drawn]
                {
                    const int more = getSynth().getWindow()->getPanel().getView().framesDrawn() - drawn;
                    check ("a closed window stops drawing", more < 8, juce::String (more) + " frames after closing");
                    getSynth().showWindow();
                    later (900, [this, drawn]
                    {
                        auto& view = getSynth().getWindow()->getPanel().getView();
                        check ("and draws again when it is opened again", view.framesDrawn() > drawn + 15 && view.getError().isEmpty(), view.getError());
                        finish();
                    });
                });
            });
        });
    }
    void finish()
    {
        if (finished) return;
        finished = true;
        playFn (false);
        log << "done\n";
        dir.getChildFile ("t_visuals.txt").replaceWithText (log);
        if (doneFn) doneFn();
    }

    juce::File dir;
    std::function<VisualSynth&()> getSynth;
    std::function<void (bool)> playFn;
    std::function<void()> doneFn;
    juce::String log;
    juce::Image panelShot;
    int waiting = 0, before = 0;
    bool finished = false;
};
} // namespace tk
