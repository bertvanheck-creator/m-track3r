#pragma once
#include "Song.h"
#include "VisualDriver.h"
#include "VisualMorph.h"

// The thinking part of the Visual synth (0.3.223): from the sound, the song position, the levels of the tracks and what the user does, it decides
// which look is shown, how the macros and the routes move it, and when one look goes over into another. Two drivers (VisualDriver) listen, one per
// look, so that a transition can show both. No graphics: the live pictures (VisualDirector) and the video export run the same brain.
namespace tk
{
// The song as the pictures see it: where each position of the order list starts (in beats), the sections, and the pattern commands Vxx
struct VisSongMap
{
    struct Block { juce::String name; int firstOrder = 0, lastOrder = 0; double start = 0, beats = 0; };
    struct VCmd { double beat; int value; };
    std::vector<double> orderStart, orderBeats;
    std::vector<int> orderBlock;
    std::vector<Block> blocks;
    std::vector<VCmd> vcmds;
    double total = 0;
    int lpb = 4;

    // The name a stretch of the song goes by: its section, else the name of the pattern, else "Pattern NN"
    static juce::String labelOf (const Song& s, int pattern)
    {
        if (pattern < 0 || pattern >= (int) s.patterns.size()) return "?";
        const auto& p = s.patterns[(size_t) pattern];
        if (p.section.trim().isNotEmpty()) return p.section.trim();
        if (p.name.trim().isNotEmpty()) return p.name.trim();
        return "Pattern " + juce::String (pattern).paddedLeft ('0', 2);
    }
    // (the caller holds the song's lock)
    static VisSongMap build (const Song& s)
    {
        VisSongMap m;
        m.lpb = juce::jmax (1, s.lpb);
        double at = 0.0;
        for (int i = 0; i < (int) s.order.size(); ++i)
        {
            const int pi = s.order[(size_t) i];
            const bool ok = pi >= 0 && pi < (int) s.patterns.size();
            const double beats = ok ? (double) s.patterns[(size_t) pi].numRows / m.lpb : 0.0;
            const auto label = labelOf (s, pi);
            if (m.blocks.empty() || m.blocks.back().name != label) m.blocks.push_back ({ label, i, i, at, 0.0 });
            m.blocks.back().lastOrder = i;
            m.blocks.back().beats += beats;
            m.orderStart.push_back (at);
            m.orderBeats.push_back (beats);
            m.orderBlock.push_back ((int) m.blocks.size() - 1);
            if (ok)
            {
                const auto& p = s.patterns[(size_t) pi];
                for (int row = 0; row < p.numRows; ++row)
                    for (int t = 0; t < juce::jmin (s.numTracks, kMaxTracks); ++t)
                        if (p.at (row, t).fx == 'V') { m.vcmds.push_back ({ at + (double) row / m.lpb, p.at (row, t).fxVal }); break; }
            }
            at += beats;
        }
        m.total = at;
        return m;
    }
    double beatOf (int order, int row, double frac) const
    {
        if (order < 0 || order >= (int) orderStart.size()) return 0.0;
        return orderStart[(size_t) order] + ((double) row + frac) / lpb;
    }
    int blockAt (double beat) const
    {
        int k = -1;
        for (int i = 0; i < (int) blocks.size(); ++i) { if (blocks[(size_t) i].start <= beat + 1.0e-9) k = i; else break; }
        return k;
    }
};

// The look a pattern command Vxx asks for: 00..22 (hex) the built-in presets, 80 and up the user's own presets in their order
inline bool visLookForCommand (int v, const VisualSettings& keep, VisualSettings& out, juce::String& name)
{
    if (v >= 0 && v < kNumVisPresets) { out = visPreset (v, keep); name = visPresetName (v); return true; }
    const auto& user = VisUserPresets::get().all();
    if (v >= 0x80 && v - 0x80 < (int) user.size()) { out = user[(size_t) (v - 0x80)].look; out.set (vpQuality, keep.get (vpQuality)); name = user[(size_t) (v - 0x80)].name; return true; }
    return false;
}

struct VisInputs
{
    const float* l = nullptr;
    const float* r = nullptr;                      // the newest VisualDriver::kSamples samples of the output
    double sampleRate = 44100.0;
    float dt = 1.0f / 60.0f;
    bool playing = false;
    int order = 0, row = 0;
    double frac = 0.0;
    float bpm = 125.0f;
    std::array<float, kMaxTracks> tracks {};       // peak level of every track (lane) now
};

// What the user does while the picture runs: the live mode, the browser (not kept with the song)
struct VisLiveState
{
    unsigned holds = 0;                            // the hold effects that are held (bit per effect)
    bool fadeRequest = false;                      // Space in the live mode: a fade of one bar to the other deck, from the next beat
    double tapBpm = 0.0;                           // the tapped tempo (when the song does not play)
    bool previewOn = false;                        // a look shown in the "B" picture only (the browser: the preset under the mouse)
    VisualSettings preview;
    bool morphOn = false;                          // the morph of the look into another one (VisualMorph.h)
    VisualSettings morphB;
    float morph = 0.0f;                            // 0 the look itself .. 1 the other one
    int morphBlend = kVisFirstMorph;               // the way it goes (TK_VIS_BLENDS)
    bool drawB = false;                            // the live page: deck B is drawn even while the fader is at A
};

// Everything the pictures need for one moment: one or two looks and how they are put together
struct VisComposite
{
    VisFrame a, b;
    bool hasB = false;
    float mix = 0.0f;                              // 0 only A .. 1 only B
    int type = 1;                                  // the transition (TK_VIS_TRANSITIONS)
    int slotA = 0;                                 // which of the two drawing chains holds look A (they swap when a transition is done, so nothing jumps)
    float beatPos = 0;                             // the beat inside its bar of 4 (for "Beat swap")
    float black = 0, invert = 0, mono = 0, white = 0;
    float textAlpha = 0;
    bool frozen = false;
};

class VisualBrain
{
public:
    VisualBrain() { reset(); }
    void reset()
    {
        drv[0].reset(); drv[1].reset();
        ai = 0;
        out = VisComposite {};
        idleBeat = 0.0; lastBeat = -1.0; wasPlaying = false; lastBlock = -2;
        beatEnv = barEnv = sectEnv = 0.0f; beatPulse = barPulse = sectPulse = false;
        ft = {}; vOn = false; vBlock = -1;
        fading = false; faderNow = 0.0f; faderDone = -1.0f;
        env.fill (0.0f); acc.fill (0.0f); lastSrc.fill (0.0f);
        trackVal.fill (0.0f);
        lfoVal.fill (0.0f); lfoRand.fill (0.5f); lfoCycle.fill (-1);
        keyA = keyB = lastKeyA = lastKeyB = 0; lastHasB = false;
        stutterOn = false; stutterSlot = -1;
        driftVal.fill (0.5f);
        autoOrigin = 0.0; autoScene = -1; cutNow = false; lastMode = -1;
        softOn = haveShown = false; softP = 0.0f; shownKey = shownId = softFromId = 0;
        kickBeat = 0.0; everKicked = breaking = fillFired = false;
        breakAmt = returnEnv = fillEnv = fillHue = 0.0f; barHits = barsSeen = 0; hitAvg = 0.0f; lastTrackVal.fill (0.0f);
        playSeconds = sinceSection = 0.0;
        modA = VisualSettings {};
        vName.clear();
        morphPhase = 0; epoch = 0; settleNext = freshB = centreNext = false;
    }

    // One step of `in.dt` seconds. `live` may be changed (a fade request is taken)
    void step (const VisualSettings& base, const VisualRig& rig, const VisSongMap& map, const VisInputs& in, VisLiveState& live)
    {
        const float dt = juce::jlimit (0.0f, 0.25f, in.dt);
        const bool playing = in.playing && ! map.orderStart.empty();
        const double songBpm = juce::jlimit (20.0, 999.0, (double) in.bpm);
        const double bpm = playing || live.tapBpm <= 0.0 ? songBpm : juce::jlimit (20.0, 999.0, live.tapBpm);
        bpmNow = bpm;

        // ---- where we are, and the pulses
        double beat;
        if (playing) beat = map.beatOf (in.order, in.row, in.frac);
        else beat = idleBeat + dt * bpm / 60.0;
        idleBeat = beat;
        const bool jumped = playing && (! wasPlaying || beat < lastBeat - 0.01 || beat > lastBeat + 8.0);
        if (jumped || (! playing && wasPlaying))
        {
            vOn = false; lastBlock = -2; playSeconds = 0.0; acc.fill (0.0f);
            autoOrigin = playing ? 0.0 : beat; softOn = haveShown = false;
            everKicked = breaking = fillFired = false; breakAmt = returnEnv = fillEnv = fillHue = 0.0f; barHits = barsSeen = 0; hitAvg = 0.0f;
        }
        const bool first = lastBeat < 0.0 || jumped || (! playing && wasPlaying);
        beatPulse = first ? beat - std::floor (beat) < 0.05 : std::floor (beat) != std::floor (lastBeat);
        barPulse = first ? beat / 4.0 - std::floor (beat / 4.0) < 0.0125 : std::floor (beat / 4.0) != std::floor (lastBeat / 4.0);
        const int block = playing ? map.blockAt (beat) : -1;
        sectPulse = playing && block >= 0 && block != lastBlock;
        sinceSection = sectPulse ? 0.0 : sinceSection + dt;
        playSeconds += dt;
        beatEnv = beatPulse ? 1.0f : beatEnv * std::exp (-dt / 0.15f);
        barEnv = barPulse ? 1.0f : barEnv * std::exp (-dt / 0.3f);
        sectEnv = sectPulse ? 1.0f : sectEnv * std::exp (-dt / 0.6f);
        currentBlock = block;
        songBeat = beat;

        // ---- the pattern command Vxx: changes the look on its row (in "Follow the song" until the next section)
        if (playing && ! first && rig.mode != 2)
            for (const auto& vc : map.vcmds)
                if (vc.beat > lastBeat + 1.0e-9 && vc.beat <= beat + 1.0e-9)
                {
                    VisualSettings look; juce::String name;
                    if (! visLookForCommand (vc.value, base, look, name)) continue;
                    startTransition (rawA, rig.vTransition, visLengthBeats (rig.vLength), rig.vCurve);
                    vLook = look; vName = name; vOn = true; vBlock = block;
                }
        if (vOn && rig.mode == 1 && block != vBlock) vOn = false;
        if (! playing && rig.mode != 2) vOn = false;
        lastBeat = beat; wasPlaying = playing; lastBlock = block;

        // ---- the LFOs
        for (int i = 0; i < kVisLfos; ++i)
        {
            const double cyc = beat / visLfoBeats (rig.lfos[(size_t) i].rate);
            const double f = cyc - std::floor (cyc);
            switch (rig.lfos[(size_t) i].shape)
            {
                case 1: lfoVal[(size_t) i] = (float) (1.0 - std::abs (f * 2.0 - 1.0)); break;
                case 2: lfoVal[(size_t) i] = (float) f; break;
                case 3: lfoVal[(size_t) i] = f < 0.5 ? 1.0f : 0.0f; break;
                case 4:
                    if ((int) std::floor (cyc) != lfoCycle[(size_t) i]) { lfoCycle[(size_t) i] = (int) std::floor (cyc); lfoRand[(size_t) i] = random.nextFloat(); }
                    lfoVal[(size_t) i] = lfoRand[(size_t) i];
                    break;
                default: lfoVal[(size_t) i] = (float) (0.5 + 0.5 * std::sin (f * juce::MathConstants<double>::twoPi)); break;
            }
        }
        driftVal[0] = visNoise (beat / 8.0, 1);
        driftVal[1] = visNoise (beat / 32.0, 2);
        for (int t = 0; t < kMaxTracks; ++t)
        {
            const float pk = in.tracks[(size_t) t];
            trackVal[(size_t) t] = juce::jlimit (0.0f, 1.0f, (20.0f * std::log10 (juce::jmax (1.0e-6f, pk)) + 42.0f) / 42.0f);
        }
        listen (playing, beat, dt);

        // ---- which looks
        Picked pk;
        VisualSettings& la = pk.la;
        VisualSettings& lb = pk.lb;
        bool& hasB = pk.hasB;
        juce::uint64 ageA = epoch;                  // (which reset look A is from: the same look from before a reset is another one)
        float& mix = pk.mix;
        float& energy = pk.energy;
        int& type = pk.type;
        const bool following = rig.mode == 1 && playing && block >= 0 && ! vOn && ! map.blocks.empty();
        freeNow = rig.mode != 2 && ! following;
        if (rig.mode == 2)
        {
            la = rig.live.deckA; lb = rig.live.deckB;
            la.set (vpQuality, base.get (vpQuality)); lb.set (vpQuality, base.get (vpQuality));
            if (live.fadeRequest)
            {
                live.fadeRequest = false;
                const float now = fading ? faderNow : rig.live.fader;   // (Space again during a fade turns it round from where it is)
                fadeFrom = now;
                fadeTo = now < 0.5f ? 1.0f : 0.0f;
                fadeStart = fading ? beat : std::ceil (beat - 1.0e-6);
                fading = true;
            }
            if (fading)
            {
                const double p = juce::jlimit (0.0, 1.0, (beat - fadeStart) / 4.0);
                faderNow = fadeFrom + (fadeTo - fadeFrom) * (float) p;
                if (p >= 1.0) { fading = false; faderDone = fadeTo; }
            }
            else faderNow = rig.live.fader;
            mix = faderNow;
            hasB = mix > 0.001f || live.drawB;
        }
        else if (following)
        {
            follow (base, rig, map, block, beat, pk);
            if (sectPulse) if (const auto* s = rig.sectionLook (map.blocks[(size_t) block].name); s != nullptr && s->transition == 0) cutNow = settleNext = true;
        }
        else
        {
            la = vOn ? vLook : base;
            pk.evA = pk.evB = rig.evolve;
            if (ft.on)
            {
                ft.p += dt * bpm / 60.0 / juce::jmax (0.25, ft.beats);
                if (ft.p >= 1.0) ft.on = false;
                else { lb = la; la = ft.from; hasB = true; mix = visEase ((float) ft.p, ft.curve, ft.beats); type = ft.type; ageA = ft.epoch; }
            }
        }
        if (rig.mode != 2) { fading = false; faderNow = rig.live.fader; }
        if (rig.mode != 2 && ! following) changeScenes (rig, beat, pk);   // ("Follow the song" counts per section, in follow)
        const auto idLookA = la, idLookB = lb;      // (the identity of the looks: before everything that moves them, the morph too)
        {   // the morph: one look that has something of both. Where it can go on without a seam it does, else the picture fades over what has to switch
            const float m = rig.mode != 2 && live.morphOn ? juce::jlimit (0.0f, 1.0f, live.morph) : 0.0f;
            const int phase = m <= 0.0f ? (morphPhase > 0 && la == morphTo ? 3 : 0) : m >= 1.0f ? 3 : m < 0.5f ? 1 : 2;
            if (phase != morphPhase)
            {
                const int from = juce::jmin (phase, morphPhase), to = juce::jmax (phase, morphPhase);
                const auto& a0 = morphPhase == 0 ? la : morphFrom;
                const auto& b0 = morphPhase == 0 ? live.morphB : morphTo;
                bool seamless = true;
                for (int p = from; p < to; ++p) seamless = seamless && visMorphSeamless (a0, b0, p);
                if (seamless) cutNow = true;
            }
            if (phase == 0 || (phase == 3 && m <= 0.0f)) morphPhase = 0;
            else morphPhase = phase;
            if (m > 0.0f)
            {
                morphFrom = la; morphTo = live.morphB;
                if (hasB) lb = visHybrid (lb, live.morphB, m, live.morphBlend);   // (a scene change goes on underneath)
                la = morphed = visHybrid (la, live.morphB, m, live.morphBlend);
            }
        }
        if (! hasB && live.previewOn) { lb = live.preview; lb.set (vpQuality, base.get (vpQuality)); hasB = true; mix = 0.0f; type = 1; }
        if (type == 0 && hasB && mix < 1.0f && rig.mode != 2) mix = 0.0f;   // (a cut: the old look up to the moment itself)
        rawA = la;                                  // (what a transition goes out from)

        // ---- what moves the looks by itself: the wandering, the automation lanes, build-up and drop, the reactions to the music
        wander (la, pk.evA, beat);
        if (hasB) wander (lb, pk.evB, beat);
        auto macros = rig.macros;
        float white = 0.0f, black = 0.0f;
        if (rig.mode != 2 && playing)
            for (const auto& lane : rig.lanes)
            {
                if (lane.points.empty()) continue;
                const float v = lane.at (beat);
                if (lane.target >= kVisLaneMacro)
                {
                    const int m = juce::jlimit (0, kVisMacros - 1, lane.target - kVisLaneMacro);
                    macros[(size_t) m].value = v;
                    if (m == 0) energy = v;
                }
                else if (visModulatable (lane.target))
                {
                    const auto& p = visParams()[(size_t) lane.target];
                    la.set (lane.target, p.lo + v * (p.hi - p.lo));
                    if (hasB) lb.set (lane.target, p.lo + v * (p.hi - p.lo));
                }
            }
        if (following) buildAndDrop (rig, map, block, beat, la, lb, hasB, white, black);
        react (rig, la, white);
        if (hasB) { float w = white; react (rig, lb, w); }

        // ---- macros, then the routes
        la = visApplyMacros (la, macros, energy);
        if (hasB) lb = visApplyMacros (lb, macros, energy);
        std::array<float, kNumVisParams> off {};
        std::array<bool, kNumVisParams> stepped {};
        for (int i = 0; i < (int) rig.routes.size() && i < kVisMaxRoutes; ++i)
        {
            const auto& r = rig.routes[(size_t) i];
            if (r.param < 0 || r.param >= kNumVisParams) continue;
            const auto& p = visParams()[(size_t) r.param];
            const float v = sourceValue (r.src);
            if (r.mode == 1)
            {
                const bool pulse = visSrcIsPulse (r.src) ? pulseOf (r.src) : (v >= 0.6f && lastSrc[(size_t) i] < 0.6f);
                lastSrc[(size_t) i] = v;
                if (pulse)
                {
                    acc[(size_t) i] += p.choices != nullptr || p.step >= 1.0f ? (r.amount >= 0.0f ? 1.0f : -1.0f) : r.amount * (p.hi - p.lo);
                    env[(size_t) i] = 1.0f;
                }
                else env[(size_t) i] *= std::exp (-dt / 0.25f);
                off[(size_t) r.param] += acc[(size_t) i];
                stepped[(size_t) r.param] = true;
            }
            else
            {
                const float up = r.attack <= 0.5f ? 1.0f : 1.0f - std::exp (-dt * 1000.0f / r.attack);
                const float down = r.release <= 0.5f ? 1.0f : 1.0f - std::exp (-dt * 1000.0f / r.release);
                float& e = env[(size_t) i];
                e += (v - e) * (v > e ? up : down);
                off[(size_t) r.param] += e * r.amount * (p.hi - p.lo);
            }
        }
        auto route = [&] (VisualSettings& s)
        {
            for (int id = 0; id < kNumVisParams; ++id)
            {
                if (off[(size_t) id] == 0.0f) continue;
                const auto& p = visParams()[(size_t) id];
                float v = s.get (id) + off[(size_t) id];
                const bool scenes = id == vpScene || id == vpLayer2 || id == vpLayer3;
                if (stepped[(size_t) id] && scenes && s.choice (id) == (id == vpScene ? kVisCameraScene : kVisCameraScene + 1)) v = s.get (id);   // (the camera stays)
                else if (stepped[(size_t) id])
                {
                    const bool whole = p.choices != nullptr || p.step >= 1.0f;
                    const float span = p.hi - p.lo + (whole ? 1.0f : 0.0f) - (scenes ? 1.0f : 0.0f);   // (stepping goes round the drawn scenes)
                    if (span > 0.0f) v = p.lo + (float) std::fmod (std::fmod (v - p.lo, span) + span, span);
                }
                s.set (id, v);
            }
        };
        route (la);
        if (hasB) route (lb);
        modA = la;

        // ---- a list setting that jumps (scene, palette, filter...) fades over instead: the look of before against the new one
        auto idOf = [] (const VisualSettings& raw, const VisualSettings& shown) { return hashOf (raw) ^ (listKeyOf (shown) * 0x9E3779B97F4A7C15ull); };
        const double softBeats = visSoftBeats (rig.soft);
        auto ida = idOf (idLookA, la) + ageA * 0xD6E8FEB86659FD93ull;
        auto idb = hasB ? idOf (idLookB, lb) + epoch * 0xD6E8FEB86659FD93ull : (juce::uint64) 0;
        const bool toB = hasB && mix > 0.0f;   // (a preview drawn at 0 is not where the picture goes)
        const VisualSettings dest = toB ? lb : la;
        const auto destKey = listKeyOf (dest);
        const auto destId = toB ? idb : ida;
        if (rig.mode != lastMode) { cutNow = true; lastMode = rig.mode; }
        if (rig.mode == 2) cutNow = true;   // (live: the crossfader does the fading)
        if (hasB || softBeats <= 0.0 || cutNow) softOn = false;
        if (! hasB && softBeats > 0.0 && ! cutNow && haveShown && destKey != shownKey)
        {
            softOn = true; softP = 0.0f; softFrom = shownLook; softFromId = shownId;
            drv[1 - ai] = drv[ai];   // (both pictures move alike, so only what changed is seen to change)
        }
        shownKey = destKey; shownLook = dest; shownId = destId; haveShown = true;
        cutNow = false;
        if (softOn)
        {
            softP += (float) (dt * bpm / 60.0 / softBeats);
            if (softP >= 1.0f) softOn = false;
            else { lb = la; la = softFrom; idb = ida; ida = softFromId; hasB = true; mix = visSmooth (softP); type = 1; }
        }

        // ---- the hold effects
        auto held = [&live] (int i) { return ((live.holds >> i) & 1u) != 0; };
        auto holdOn = [&] (VisualSettings& s)
        {
            if (held (0)) s.set (vpStrobe, 1.0f);
            if (held (6)) { s.set (vpPunch, 1.0f); s.set (vpZoom, s.get (vpZoom) * (1.0f + 0.6f * beatEnv)); }
            if (held (7)) { s.set (vpMirrorX, 1.0f); s.set (vpMirrorY, 1.0f); }
            if (held (8)) { s.set (vpGlitch, 1.0f); s.set (vpChroma, juce::jmax (0.7f, s.get (vpChroma))); }
            if (held (9)) { s.set (vpSpeed, s.get (vpSpeed) * 0.25f); s.set (vpSpin, s.get (vpSpin) * 0.25f); s.set (vpHueCycle, s.get (vpHueCycle) * 0.25f); }
            if (held (10) && s.get (vpKaleido) < 3.0f) s.set (vpKaleido, 8.0f);
        };
        if (live.holds != 0) { holdOn (la); if (hasB) holdOn (lb); }

        // ---- the drivers listen and move (the one of look B becomes the one of A when a transition is done)
        keyA = ida; keyB = hasB ? idb : 0;
        const bool swapped = lastHasB && keyA == lastKeyB && keyA != lastKeyA;
        if (swapped) ai = 1 - ai;
        // a look that comes in starts in the middle and upright, unless it slides or turns by itself (the picture of before may have slid away)
        if (hasB && ! softOn && keyB != lastKeyB && ! centreNext)
        {
            if (freshB) drv[1 - ai].setMotion ({});
            else drv[1 - ai].settle (lb);
        }
        if (settleNext || (hasB && mix >= 0.999f && ! swapped && keyA != lastKeyA)) drv[ai].settle (la);
        if (centreNext) { for (size_t i = 0; i < 2; ++i) drv[i].centre (fixedTurn[i]); centreNext = false; }
        freshB = settleNext = false;
        lastKeyA = keyA; lastKeyB = keyB; lastHasB = hasB;
        const bool frozen = held (2);
        if (held (4))
        {
            const int slot = (int) std::floor (beat * 2.0);
            if (! stutterOn) { stutterOn = true; snap[0] = drv[0].getMotion(); snap[1] = drv[1].getMotion(); stutterSlot = slot; }
            else if (slot != stutterSlot) { stutterSlot = slot; drv[0].setMotion (snap[0]); drv[1].setMotion (snap[1]); }
        }
        else stutterOn = false;
        VisTransport tr;
        tr.playing = playing || live.tapBpm > 0.0;
        tr.beats = beat;
        tr.bpm = (float) bpm;
        tr.autoScene = false;
        tr.sceneFade = softBeats <= 0.0 && ! hasB;
        if (! frozen)
        {
            drv[ai].advance (la, in.l, in.r, in.sampleRate, dt, tr);
            if (hasB) drv[1 - ai].advance (lb, in.l, in.r, in.sampleRate, dt, tr);
            out.a = drv[ai].frame();
            if (hasB) out.b = drv[1 - ai].frame();
        }
        else { out.a.step = 0.0f; out.b.step = 0.0f; }
        out.frozen = frozen;
        out.hasB = hasB; out.mix = mix; out.type = type; out.slotA = ai;
        out.beatPos = (float) (beat - 4.0 * std::floor (beat / 4.0));
        out.black = held (1) ? 1.0f : black;
        out.invert = held (3) ? 1.0f : 0.0f;
        out.mono = held (11) ? 1.0f : 0.0f;
        out.white = held (5) ? 0.15f + 0.75f * beatEnv : white;
        bassNow = out.a.bass; midNow = out.a.mid; highNow = out.a.treble; levelNow = out.a.level;

        // ---- the text
        float ta = 0.0f;
        if (rig.text.on && (rig.text.title.isNotEmpty() || rig.text.artist.isNotEmpty()))
        {
            auto window = [] (double t) { return (float) (juce::jlimit (0.0, 1.0, t / 0.5) * juce::jlimit (0.0, 1.0, (5.0 - t) / 0.8)); };
            if (rig.text.shown == 1) ta = 1.0f;
            else if (rig.text.shown == 0) ta = window (playSeconds);
            else ta = playing ? window (sinceSection) : 0.0f;
        }
        out.textAlpha = ta;
    }

    // A transition from `from` to whatever is shown next (a preset picked in the free mode, a Vxx command)
    void startTransition (const VisualSettings& from, int type, double beats, int curve = 1)
    {
        if (type == 0) { ft.on = false; cutNow = settleNext = true; return; }
        ft.on = true; ft.from = from; ft.type = type; ft.beats = beats; ft.p = 0.0; ft.curve = curve; ft.epoch = epoch;
    }
    // Reset: the look that comes next begins anew - in the middle, upright, at the start of its movement - and nothing of before works on it any more
    void restart (double beats = 1.0)
    {
        vOn = false;
        startTransition (modA, 1, beats);   // (as the macros and the routes had it: they are back to normal already)
        if (! freeNow) ft.on = false;       // (Follow the song or the live decks are on the screen)
        ++epoch;
        freshB = true;
        centreNext = false;
        acc.fill (0.0f); env.fill (0.0f);
        autoOrigin = songBeat; autoScene = -1;
        softOn = false; morphPhase = 0;
        breakAmt = returnEnv = fillEnv = fillHue = 0.0f;
    }
    // Only back to the middle and upright, in a smooth movement. `turned`: the fixed angle (degrees) the look had until now
    void centre (float turned)
    {
        fixedTurn.fill (juce::degreesToRadians (turned));
        if (softOn || ft.on) fixedTurn[(size_t) ai] = juce::degreesToRadians ((softOn ? softFrom : ft.from).get (vpRotate));   // (during a transition the picture of before has an angle of its own)
        for (auto* s : { &ft.from, &softFrom, &shownLook, &vLook }) for (int id : { (int) vpRotate, (int) vpSpin, (int) vpDriftX, (int) vpDriftY }) s->set (id, 0.0f);
        centreNext = true;
    }
    bool isCentred() const { return drv[ai].isCentred(); }
    void forgetCommand() { vOn = false; }                          // the look of a Vxx makes place for what the user does
    const VisualSettings& morphedLook() const { return morphed; }  // what the morph shows now
    bool isMorphShown() const { return morphPhase > 0; }

    const VisComposite& composite() const { return out; }
    const VisFrame& frame() const { return out.a; }
    int shownScene() const { return out.a.settings.choice (vpScene); }
    const VisualSettings& modulated() const { return modA; }   // look A after the macros and the routes (the light bands on the sliders)
    float routeLevel (int i) const { return i >= 0 && i < kVisMaxRoutes ? env[(size_t) i] : 0.0f; }
    float sourceValue (int src) const
    {
        switch (src)
        {
            case kVisSrcBass: return bassNow;
            case kVisSrcMid: return midNow;
            case kVisSrcHigh: return highNow;
            case kVisSrcLevel: return levelNow;
            case kVisSrcBeat: return beatEnv;
            case kVisSrcBar: return barEnv;
            case kVisSrcSection: return sectEnv;
            case kVisSrcLfo1: return lfoVal[0];
            case kVisSrcLfo2: return lfoVal[1];
            case kVisSrcLfo3: return lfoVal[2];
            case kVisSrcLfo4: return lfoVal[3];
            case kVisSrcDrift1: return driftVal[0];
            case kVisSrcDrift2: return driftVal[1];
            default: break;
        }
        return src >= 0 && src < kMaxTracks ? trackVal[(size_t) src] : 0.0f;
    }
    float fader() const { return faderNow; }
    bool isFading() const { return fading; }
    bool takeFaderDone (float& v) { if (faderDone < 0.0f) return false; v = faderDone; faderDone = -1.0f; return true; }
    double beatNow() const { return songBeat; }
    double bpm() const { return bpmNow; }
    int block() const { return currentBlock; }
    bool commandLook (juce::String& name) const { if (! vOn) return false; name = vName; return true; }
    bool inTransition() const { return out.hasB && out.mix > 0.0f && out.mix < 1.0f; }
    bool kickBreak() const { return breaking; }   // the kick has dropped out

private:
    struct Picked
    {
        VisualSettings la, lb;
        bool hasB = false;
        float mix = 0.0f, energy = -1.0f, evA = 0.0f, evB = 0.0f;   // (evA / evB: how far each look wanders)
        int type = 1;
    };

    // The looks of "Follow the song": the section's (its variants take turns), and the way from one section into the next
    void follow (const VisualSettings& base, const VisualRig& rig, const VisSongMap& map, int k, double beat, Picked& pk)
    {
        auto sectionOf = [&] (int i) { return rig.sectionLook (map.blocks[(size_t) i].name); };
        auto variantAt = [&] (const VisSectionLook* s, int step) -> const VisualSettings&
        {
            const int n = 1 + (int) s->variants.size(), v = ((step % n) + n) % n;
            return v == 0 ? s->look : s->variants[(size_t) (v - 1)].look;
        };
        auto stepOf = [&] (const VisSectionLook* s, int i, double at) { return s->variants.empty() ? 0 : juce::jmax (0, (int) std::floor ((at - map.blocks[(size_t) i].start) / visVarBeats (s->varEvery))); };
        auto plainOf = [&] (int i, double at) { const auto* s = sectionOf (i); auto l = s != nullptr ? variantAt (s, stepOf (s, i, at)) : base; l.set (vpQuality, base.get (vpQuality)); return l; };
        // ("Change scene" counts from the start of the section)
        auto lookOf = [&] (int i, double at) { const auto l = plainOf (i, at); return movedOn (l, scenesPassed (l, at - map.blocks[(size_t) i].start)); };
        auto energyOf = [&] (int i) { const auto* s = sectionOf (i); return s != nullptr ? s->energy : -1.0f; };
        auto evolveOf = [&] (int i) { const auto* s = sectionOf (i); return s != nullptr ? s->evolve : rig.evolve; };
        const auto& bl = map.blocks[(size_t) k];
        pk.la = lookOf (k, beat);
        pk.energy = energyOf (k);
        pk.evA = pk.evB = evolveOf (k);
        if (k + 1 < (int) map.blocks.size())
        {
            const auto* sn = sectionOf (k + 1);
            const int t = sn != nullptr ? sn->transition : 1;
            const bool early = sn == nullptr || sn->early;
            const double len = juce::jmin (visLengthBeats (sn != nullptr ? sn->length : 1), juce::jmax (1.0, bl.beats));
            const double startAt = map.blocks[(size_t) k + 1].start - len;
            if (early && t != 0 && beat >= startAt)
            {
                const auto next = lookOf (k + 1, map.blocks[(size_t) k + 1].start);
                if (next != pk.la)
                {
                    pk.lb = next; pk.hasB = true; pk.type = t;
                    pk.mix = visEase ((float) ((beat - startAt) / len), sn != nullptr ? sn->curve : 1, len);
                    pk.evB = evolveOf (k + 1);
                    const float e2 = energyOf (k + 1);
                    if (pk.energy >= 0.0f && e2 >= 0.0f) pk.energy += (e2 - pk.energy) * pk.mix;
                    return;
                }
            }
        }
        if (k > 0)
        {
            const auto* sn = sectionOf (k);
            if (sn != nullptr && ! sn->early && sn->transition != 0)
            {
                const double len = visLengthBeats (sn->length);
                if (beat < bl.start + len)
                {
                    const auto before = lookOf (k - 1, bl.start - 0.001);
                    if (before != pk.la)
                    {
                        pk.lb = pk.la; pk.la = before; pk.hasB = true; pk.type = sn->transition;
                        pk.mix = visEase ((float) ((beat - bl.start) / len), sn->curve, len);
                        pk.evA = evolveOf (k - 1);
                        const float e0 = energyOf (k - 1);
                        if (pk.energy >= 0.0f && e0 >= 0.0f) pk.energy = e0 + (pk.energy - e0) * pk.mix;
                        return;
                    }
                }
            }
        }
        // the next variant of this section fades in over a bar
        if (const auto* s = sectionOf (k); s != nullptr && ! s->variants.empty())
        {
            const double every = visVarBeats (s->varEvery), since = beat - bl.start;
            const int step = stepOf (s, k, beat);
            const double len = juce::jmin (4.0, every * 0.5), into = since - step * every;
            if (step > 0 && into < len)
            {
                auto before = variantAt (s, step - 1);
                before.set (vpQuality, base.get (vpQuality));
                pk.lb = pk.la; pk.la = before; pk.hasB = true; pk.type = 1;
                pk.mix = visSmooth ((float) (into / len));
                return;
            }
        }
        // the next scene of "Change scene" inside this section
        const auto plain = plainOf (k, beat);
        const int step = scenesPassed (plain, beat - bl.start);
        if (step <= 0) return;
        const double period = scenePeriod (plain), into = beat - bl.start - step * period, len = juce::jmin (visLengthBeats (rig.autoLength), period * 0.5);
        if (rig.autoTransition != 0 && into < len)
        {
            pk.lb = pk.la; pk.la = movedOn (plain, step - 1); pk.hasB = true; pk.type = rig.autoTransition;
            pk.mix = visEase ((float) juce::jmax (0.0, into / len), rig.autoCurve, len);
        }
        else if (rig.autoTransition == 0 && into < 0.25) cutNow = true;
    }
    // "Change scene" of a look: the beats between two scenes (0: never), how many went by, and the look that many scenes on
    static double scenePeriod (const VisualSettings& s) { static constexpr int bars[] = { 0, 4, 8, 16, 32 }; return bars[juce::jlimit (0, 4, s.choice (vpAuto))] * 4.0; }
    static int scenesPassed (const VisualSettings& s, double beats)
    {
        const double period = scenePeriod (s);
        return period > 0.0 ? juce::jmax (0, (int) std::floor (beats / period + 1.0e-9)) : 0;
    }
    static VisualSettings movedOn (VisualSettings s, int by) { if (s.choice (vpScene) != kVisCameraScene) s.set (vpScene, (float) ((s.choice (vpScene) + by) % kNumVisDrawnScenes)); return s; }   // (the camera stays)
    // "Change scene" of the rack: every so many bars the next scene, with the transition the rig has for it
    void changeScenes (const VisualRig& rig, double beat, Picked& pk)
    {
        const int chosen = pk.la.choice (vpScene);
        const double period = scenePeriod (pk.la);
        if (autoScene >= 0 && chosen != autoScene) autoOrigin = beat;   // (a scene picked by hand starts the count again)
        autoScene = period > 0.0 ? chosen : -1;
        if (period <= 0.0) { autoOrigin = wasPlaying ? 0.0 : beat; return; }
        if (pk.hasB) return;
        const double pos = juce::jmax (0.0, beat - autoOrigin);
        const int step = scenesPassed (pk.la, pos);
        if (step <= 0) return;
        const auto plain = pk.la;
        const double into = pos - step * period, len = juce::jmin (visLengthBeats (rig.autoLength), period * 0.5);
        if (rig.autoTransition != 0 && into < len)
        {
            pk.lb = movedOn (plain, step); pk.la = movedOn (plain, step - 1); pk.hasB = true; pk.type = rig.autoTransition;
            pk.mix = visEase ((float) juce::jmax (0.0, into / len), rig.autoCurve, len);
            pk.evB = pk.evA;
        }
        else
        {
            pk.la = movedOn (plain, step);
            if (rig.autoTransition == 0 && into < 0.25) cutNow = true;
        }
    }
    // The settings drift slowly round where the look has them (by the beat, so the video export does the same)
    static void wander (VisualSettings& s, float amount, double beat)
    {
        if (amount <= 0.001f) return;
        static const std::pair<int, float> moved[] = { { vpHue, 0.25f }, { vpZoom, 0.35f }, { vpWarp, 0.45f }, { vpTwist, 0.35f }, { vpSpeed, 0.6f }, { vpSpin, 0.15f }, { vpFisheye, 0.3f },
                                                        { vpTrails, 0.25f }, { vpEchoZoom, 0.3f }, { vpEchoRotate, 0.25f }, { vpGlow, 0.25f }, { vpDetail, 0.3f }, { vpMix, 0.3f },
                                                        { vpMist, 0.2f }, { vpStreaks, 0.15f } };
        int k = 0;
        for (const auto& [id, span] : moved)
        {
            const float n = visNoise (beat / 16.0 + 0.37 * k, 100 + k) * 2.0f - 1.0f;
            ++k;
            float v = s.get (id) + n * span * amount;
            if (id == vpHue) v -= std::floor (v);
            s.set (id, v);
        }
    }
    static void add (VisualSettings& s, int id, float by) { s.set (id, s.get (id) + by); }
    static void punchIn (VisualSettings& s, float e) { s.set (vpZoom, s.get (vpZoom) * (1.0f + 0.5f * e)); s.set (vpPunch, juce::jmax (s.get (vpPunch), e)); }
    static void burst (VisualSettings& s, float e) { s.set (vpGlitch, juce::jmax (s.get (vpGlitch), e)); s.set (vpChroma, juce::jmax (s.get (vpChroma), 0.8f * e)); }
    // The bars before a section wind up; its first beat hits
    void buildAndDrop (const VisualRig& rig, const VisSongMap& map, int k, double beat, VisualSettings& la, VisualSettings& lb, bool hasB, float& white, float& black) const
    {
        auto each = [&] (auto fn) { fn (la); if (hasB) fn (lb); };
        if (k + 1 < (int) map.blocks.size())
            if (const auto* sn = rig.sectionLook (map.blocks[(size_t) k + 1].name))
            {
                const double next = map.blocks[(size_t) k + 1].start, len = juce::jmin (visBuildBeats (sn->build), map.blocks[(size_t) k].beats);
                if (len > 0.0 && beat >= next - len)
                {
                    const float u = (float) juce::jlimit (0.0, 1.0, (beat - (next - len)) / len), u2 = u * u;
                    each ([u, u2] (VisualSettings& s)
                    {
                        s.set (vpZoom, s.get (vpZoom) * (1.0f + 0.3f * u2));
                        add (s, vpSpeed, 1.0f * u2); add (s, vpGlow, 0.3f * u); add (s, vpChroma, 0.4f * u2);
                        add (s, vpPunch, 0.3f * u); add (s, vpSpin, 0.15f * u2); add (s, vpBright, 0.12f * u2);
                    });
                }
                if (sn->drop == 4 && next - beat <= 1.0) black = 1.0f;   // (a beat of nothing before the hit)
            }
        const auto* s0 = k > 0 ? rig.sectionLook (map.blocks[(size_t) k].name) : nullptr;
        if (s0 == nullptr || s0->drop == 0) return;
        const double since = beat - map.blocks[(size_t) k].start;
        if (since >= 4.0) return;
        const float e = (float) std::exp (-since / 0.7);
        if (s0->drop == 1 || s0->drop == 4) white = juce::jmax (white, 0.85f * e);
        else if (s0->drop == 2) each ([e] (VisualSettings& s) { punchIn (s, e); });
        else if (s0->drop == 3) each ([e] (VisualSettings& s) { burst (s, e); });
    }
    // Hears the kick drop out and come back, and a bar with many more hits than usual (a fill)
    void listen (bool playing, double beat, float dt)
    {
        const bool kick = drv[ai].kicked();
        if (barPulse)
        {
            if (barHits > 0) { hitAvg = barsSeen == 0 ? (float) barHits : hitAvg * 0.7f + (float) barHits * 0.3f; ++barsSeen; }
            barHits = 0; fillFired = false;
        }
        for (int t = 0; t < kMaxTracks; ++t)
        {
            if (trackVal[(size_t) t] > lastTrackVal[(size_t) t] + 0.15f) ++barHits;
            lastTrackVal[(size_t) t] = trackVal[(size_t) t];
        }
        const float fade = std::exp (-dt / 0.35f);
        returnEnv *= fade; fillEnv *= fade;
        if (playing && ! fillFired && barsSeen >= 2 && (float) barHits > hitAvg * 1.5f + 3.0f) { fillFired = true; fillEnv = 1.0f; fillHue = std::fmod (fillHue + 0.33f, 1.0f); }
        if (playing && kick)
        {
            if (breaking) returnEnv = 1.0f;
            breaking = false; everKicked = true; kickBeat = beat;
        }
        else if (playing && everKicked && beat - kickBeat > 3.0) breaking = true;
        if (! playing) breaking = false;
        breakAmt += ((breaking ? 1.0f : 0.0f) - breakAmt) * (1.0f - std::exp (-dt / 0.4f));
        if (breakAmt < 0.001f) breakAmt = 0.0f;
    }
    void react (const VisualRig& rig, VisualSettings& s, float& white) const
    {
        const float a = breakAmt;
        if (a > 0.0f)
        {
            if (rig.onBreak == 1) { s.set (vpSpeed, s.get (vpSpeed) * (1.0f - 0.65f * a)); s.set (vpPunch, s.get (vpPunch) * (1.0f - a)); add (s, vpTrails, 0.25f * a); }
            else if (rig.onBreak == 2) s.set (vpSat, s.get (vpSat) * (1.0f - a));
            else if (rig.onBreak == 3) s.set (vpBright, s.get (vpBright) * (1.0f - 0.45f * a));
        }
        if (returnEnv > 0.01f)
        {
            if (rig.onReturn == 1) white = juce::jmax (white, 0.8f * returnEnv);
            else if (rig.onReturn == 2) punchIn (s, returnEnv);
            else if (rig.onReturn == 3) burst (s, returnEnv);
        }
        if (rig.onFill == 3 && fillHue > 0.0f) { const float h = s.get (vpHue) + fillHue; s.set (vpHue, h - std::floor (h)); }
        if (fillEnv > 0.01f)
        {
            if (rig.onFill == 1) burst (s, fillEnv);
            else if (rig.onFill == 2) punchIn (s, fillEnv);
        }
    }
    // The settings that cannot slide: when one of these changes, the picture has to fade
    static juce::uint64 listKeyOf (const VisualSettings& s)
    {
        juce::uint64 h = 1469598103934665603ull;
        for (int id : { (int) vpScene, (int) vpLayer2, (int) vpBlend, (int) vpPalette, (int) vpInvert, (int) vpMirrorX, (int) vpMirrorY, (int) vpKaleido, (int) vpTile,
                        (int) vpFx1, (int) vpFx2, (int) vpFx3, (int) vpMask2, (int) vpLayer3, (int) vpBlend3, (int) vpMask3,
                        (int) vpStreakShape, (int) vpGrade, (int) vpFocusShape, (int) vpCamStyle, (int) vpCamMirror, (int) vpPalette2, (int) vpPalette3 })
            h = (h ^ (juce::uint64) (s.choice (id) + 7)) * 1099511628211ull;
        return h;
    }
    bool pulseOf (int src) const { return src == kVisSrcBeat ? beatPulse : src == kVisSrcBar ? barPulse : src == kVisSrcSection ? sectPulse : false; }
    static juce::uint64 hashOf (const VisualSettings& s)
    {
        juce::uint64 h = 1469598103934665603ull;
        for (float f : s.v) { juce::uint32 b; std::memcpy (&b, &f, 4); h = (h ^ b) * 1099511628211ull; }
        return h;
    }

    VisualDriver drv[2];
    int ai = 0;
    VisComposite out;
    double idleBeat = 0, lastBeat = -1, songBeat = 0, bpmNow = 125;
    bool wasPlaying = false;
    int lastBlock = -2, currentBlock = -1;
    float beatEnv = 0, barEnv = 0, sectEnv = 0;
    bool beatPulse = false, barPulse = false, sectPulse = false;
    struct FreeTransition { bool on = false; VisualSettings from; int type = 1; double beats = 4, p = 0; int curve = 1; juce::uint64 epoch = 0; } ft;
    int morphPhase = 0;                            // 0 none, 1 the first half of the morph, 2 the second, 3 its end
    VisualSettings morphFrom, morphTo, morphed;
    juce::uint64 epoch = 0;                        // counts the resets
    bool settleNext = false, freshB = false, centreNext = false, freeNow = true;
    std::array<float, 2> fixedTurn {};   // per driver: the fixed angle that "centre" takes off
    std::array<float, kVisDrifts> driftVal {};
    double autoOrigin = 0, kickBeat = 0;
    int autoScene = -1, lastMode = -1, barHits = 0, barsSeen = 0;
    bool cutNow = false, softOn = false, haveShown = false, everKicked = false, breaking = false, fillFired = false;
    float softP = 0, breakAmt = 0, returnEnv = 0, fillEnv = 0, fillHue = 0, hitAvg = 0;
    VisualSettings softFrom, shownLook;
    juce::uint64 shownKey = 0, shownId = 0, softFromId = 0;
    std::array<float, kMaxTracks> lastTrackVal {};
    bool vOn = false;
    int vBlock = -1;
    VisualSettings vLook, rawA, modA;
    juce::String vName;
    bool fading = false;
    double fadeStart = 0;
    float fadeFrom = 0, fadeTo = 1, faderNow = 0, faderDone = -1;
    std::array<float, kVisMaxRoutes> env {}, acc {}, lastSrc {};
    std::array<float, kMaxTracks> trackVal {};
    std::array<float, kVisLfos> lfoVal {}, lfoRand {};
    std::array<int, kVisLfos> lfoCycle {};
    float bassNow = 0, midNow = 0, highNow = 0, levelNow = 0;
    juce::uint64 keyA = 0, keyB = 0, lastKeyA = 0, lastKeyB = 0;
    bool lastHasB = false;
    bool stutterOn = false;
    int stutterSlot = -1;
    VisualDriver::Motion snap[2];
    double playSeconds = 0, sinceSection = 0;
    juce::Random random { 11 };
};
} // namespace tk
