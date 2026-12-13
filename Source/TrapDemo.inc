// Included from Song.cpp: Song::initTrapDemo, "Glass Crown": a 140 BPM trap song in C minor (11 sections of 8 bars, about two and a half minutes).
// Half-time feel: the snare and clap land on the third beat of every bar, a long 808 follows the kick and slides (tone portamento, 3xx) into
// some of its notes, the hats run in eighths and sixteenths with rolls (retrigger, Rxy), and a glassy FM bell carries the hook over a dark pad.

// An analog-engine voice written out as "key=value" pairs (see AnalogParams.h), at its own gain
static Instrument trapVoice (const char* name, float gain, const char* params, int oversample = 0)
{
    Instrument in = vaBase();
    vaApplyParams (in, params);
    in.name = name;
    in.gain = gain;
    in.overs = oversample;
    return in;
}

void Song::initTrapDemo()
{
    initEmpty();
    title = "Glass Crown";
    bpm = 140.0f; lpb = 4; ticks = 6; numTracks = 17; masterVol = 0.9f;
    scaleRoot = 0; scaleType = 1;   // C natural minor (the G chord borrows B from the harmonic minor)
    instruments.clear();

    enum { Kick, Snare, Clap, Hat, OHat, Rim, B808, Bell, Pad, Flute, Keys, Riser, Impact, Crash };

    //==============================================================================  instruments
    {
        struct D { const char* name; const char* src; float gain; };
        const D drums[] = { { "Kick", "kick:hard", 0.98f }, { "Snare", "snare:808", 1.45f }, { "Clap", "clap", 1.0f },
                            { "Hat", "hat:808", 0.5f }, { "Open hat", "ohat:808", 0.34f }, { "Rim", "rim", 1.4f } };
        for (auto& d : drums)
        {
            Instrument in; in.name = d.name; in.gain = d.gain;
            in.loadSource (juce::String ("builtin:") + d.src);
            instruments.push_back (std::move (in));
        }
    }
    instruments[Kick].rootNote += 2;    // a little lower and longer than the raw hard kick: a punch above the 808
    instruments[Snare].rootNote -= 1;   // a touch higher: it cracks
    instruments.push_back (trapVoice ("808", 0.26f,
        "wave=0 mix2=0 flt=6 pe=7 pt=.035 a=.001 d=2.4 s=.42 r=.16 drive=.55 drvm=3 chorus=0 drift=0 tol=0 width=0 avel=.2", 1));
    instruments.push_back (trapVoice ("Glass Bell", 0.3f,
        "wave=0 wave2=0 semi2=24 mix2=0 fm=.3 fmenv=.6 flt=2 cut=7500 res=0 a=.001 d=1.7 s=0 r=1.1 chorus=.22 drift=.04 width=1.3 avel=.5"));
    instruments.push_back (trapVoice ("Dark Pad", 0.13f,
        "wave=2 wave2=2 fine2=9 mix2=.5 uv=4 ud=14 us=1 flt=0 cut=820 res=.12 fenv=.22 fatk=1.6 fdec=2 fsus=.6 fkey=.3 a=.9 d=1.2 s=.85 r=1.4 chorus=.55 drift=.15 width=1.6 avel=.3"));
    instruments.push_back (trapVoice ("Night Flute", 0.17f,
        "wave=1 mix2=0 noise=.07 nc=1 flt=2 cut=3400 res=.1 a=.05 d=.4 s=.85 r=.25 l1s=0 l1t=0 l1r=5.2 l1d=.06 lfade=.35 chorus=.15 width=1.1 avel=.4"));
    instruments.push_back (trapVoice ("Dark Keys", 0.4f,
        "wave=3 pw=.32 wave2=2 semi2=12 mix2=.25 flt=0 cut=950 res=.22 fenv=.5 fdec=.22 fsus=.05 fkey=.4 a=.002 d=.45 s=.1 r=.3 chorus=.3 width=1.2 avel=.5"));
    for (auto [name, src, g] : { std::tuple { "Riser", "riser", 0.55f }, std::tuple { "Impact", "impact", 0.6f }, std::tuple { "Crash", "crash", 0.7f } })
    {
        Instrument in; in.name = name; in.gain = g; in.loadSource (juce::String ("builtin:") + src); instruments.push_back (std::move (in));
    }

    //==============================================================================  tracks, mixer, effects
    enum { TKick, TSnare, TClap, THat, TOHat, TPerc, T808, TBell, TPad, TPad2, TPad3, TPad4, TFlute, TKeys, TRiser, TImpact, TCrash };
    const char* names[] = { "Kick", "Snare", "Clap", "Hats", "Open hat", "Perc", "808", "Bell", "Pad", "Pad 2", "Pad 3", "Pad 4", "Flute", "Keys", "Riser", "Impact", "Crash" };
    for (int t = 0; t < numTracks; ++t) tracks[t].name = names[t];
    for (int t : { TPad2, TPad3, TPad4 }) tracks[t].joined = true;
    const int insts[] = { Kick, Snare, Clap, Hat, OHat, Rim, B808, Bell, Pad, -1, -1, -1, Flute, Keys, Riser, Impact, Crash };
    for (int t = 0; t < numTracks; ++t) if (insts[t] >= 0) tracks[t].inst = insts[t];

    const float vols[] = { 0.72f, 0.88f, 0.7f, 0.78f, 0.62f, 0.85f, 0.8f, 0.6f, 0.7f, 0.7f, 0.7f, 0.7f, 0.62f, 0.66f, 0.7f, 0.72f, 0.6f };
    for (int t = 0; t < numTracks; ++t) tracks[t].vol = vols[t];
    tracks[THat].pan = 0.12f; tracks[TOHat].pan = -0.2f; tracks[TPerc].pan = -0.32f; tracks[TKeys].pan = 0.18f; tracks[TFlute].pan = -0.1f;

    auto eq = [this] (int t, float g0, float f0, float g1, float f1, float g2, float f2)
    { tracks[t].eqOn = true; tracks[t].eqGain[0] = g0; tracks[t].eqFreq[0] = f0; tracks[t].eqGain[1] = g1; tracks[t].eqFreq[1] = f1; tracks[t].eqGain[2] = g2; tracks[t].eqFreq[2] = f2; };
    eq (TKick, -4.0f, 50.0f, -2.5f, 330.0f, 2.5f, 4500.0f);     // the 808 owns the sub; the kick is the knock above it
    eq (T808, 1.0f, 55.0f, -2.0f, 320.0f, -4.0f, 3500.0f);
    eq (TSnare, -8.0f, 200.0f, 1.0f, 1800.0f, 2.0f, 7500.0f);
    eq (TClap, -8.0f, 250.0f, 0.0f, 1500.0f, 2.0f, 8000.0f);
    eq (THat, -12.0f, 500.0f, 0.0f, 3000.0f, 2.5f, 10000.0f);
    eq (TOHat, -12.0f, 500.0f, -1.0f, 3000.0f, 1.5f, 9500.0f);
    eq (TBell, -9.0f, 300.0f, 1.5f, 2800.0f, 1.0f, 9000.0f);
    eq (TPad, -8.0f, 260.0f, 0.0f, 1200.0f, -3.0f, 6000.0f);
    eq (TFlute, -8.0f, 350.0f, 1.0f, 2500.0f, 0.0f, 8000.0f);
    eq (TKeys, -8.0f, 280.0f, 0.0f, 1500.0f, 1.0f, 6000.0f);

    auto slot = [this] (int t, int s, int type, std::initializer_list<float> p)
    { EffectSlot& e = t < 0 ? masterFx[s] : tracks[t].fx[s]; resetSlot (e, type); int i = 0; for (float v : p) e.p[i++] = v; };
    // effect types: 1 filter {type, cutoff, reso}, 2 delay {beats, feedback, mix, pingpong}, 4 chorus {rate, depth, delay, feedback, mix},
    // 5 distort {drive, tone, mix, level}, 6 compress {thresh, ratio, attack, release, makeup}, 8 limiter {gain, ceiling, release},
    // 12 multiband {thresh, ratio, low, mid, high, release}, 13 convolver {space, length, predelay, tone, width, mix}
    slot (T808, 0, 5, { 0.22f, 5500.0f, 0.3f, 0.95f });          // grit, so the 808 is heard on small speakers too
    slot (TBell, 0, 2, { 0.75f, 0.3f, 0.16f, 1.0f });             // dotted eighths, ping-pong
    slot (TPad, 0, 1, { 0.0f, 2600.0f, 0.7f });                   // the low-pass that opens through the intro (automated)
    slot (TFlute, 0, 2, { 0.5f, 0.32f, 0.14f, 1.0f });
    slot (TKeys, 0, 1, { 0.0f, 5000.0f, 0.7f });
    slot (TRiser, 0, 1, { 1.0f, 250.0f, 0.7f });

    slot (-1, 0, 1, { 1.0f, 20.0f, 0.7f });                       // high-pass, swept before the hooks
    slot (-1, 1, 6, { -14.0f, 2.0f, 25.0f, 160.0f, 1.5f });       // glue
    slot (-1, 2, 8, { 5.5f, -1.0f, 80.0f });                      // limiter

    racks[0].name = "Plate"; racks[0].level = 0.8f;
    resetSlot (racks[0].fx[0], 1); racks[0].fx[0].p[0] = 1.0f; racks[0].fx[0].p[1] = 320.0f; racks[0].fx[0].p[2] = 0.7f;
    resetSlot (racks[0].fx[1], 13); { auto& c = racks[0].fx[1].p; c[0] = 2.0f; c[1] = 2.4f; c[2] = 28.0f; c[3] = 7000.0f; c[4] = 1.0f; c[5] = 1.0f; }
    racks[1].name = "Echo"; racks[1].level = 0.6f;
    resetSlot (racks[1].fx[0], 1); racks[1].fx[0].p[0] = 1.0f; racks[1].fx[0].p[1] = 450.0f; racks[1].fx[0].p[2] = 0.7f;
    resetSlot (racks[1].fx[1], 2); racks[1].fx[1].p[0] = 0.5f; racks[1].fx[1].p[1] = 0.42f; racks[1].fx[1].p[2] = 1.0f; racks[1].fx[1].p[3] = 1.0f;
    tracks[TBell].send[0] = 0.3f; tracks[TBell].send[1] = 0.12f; tracks[TFlute].send[0] = 0.28f; tracks[TFlute].send[1] = 0.18f;
    tracks[TPad].send[0] = 0.32f; tracks[TSnare].send[0] = 0.12f; tracks[TClap].send[0] = 0.2f; tracks[TKeys].send[0] = 0.22f; tracks[TKeys].send[1] = 0.12f;
    tracks[TPerc].send[1] = 0.3f; tracks[TOHat].send[0] = 0.08f; tracks[TRiser].send[0] = 0.25f; tracks[TCrash].send[0] = 0.12f;

    // the kick ducks the 808 a little: their attacks do not pile up
    mods.clear();
    { ModRoute m; m.srcKind = 0; m.src = TKick; m.dstTrack = T808; m.param = 0; m.amount = -0.35f; m.release = 0.09f; m.mode = 1; m.threshold = 0.5f; mods.push_back (m); }

    //==============================================================================  the music
    const auto nc = [] (float hz) { return valueToNorm (effectDef (1).params[1], hz); };   // filter cutoff -> 0..1
    const auto vn = [] (float v) { return valueToNorm (volumeDef(), v); };                // track volume -> 0..1

    // Cm | Ab | Fm | G, a bar each
    static const int root808[4] = { 36, 32, 29, 31 };
    static const int chord[4][4] = { { 55, 60, 63, 67 }, { 56, 60, 63, 68 }, { 56, 60, 65, 68 }, { 55, 59, 62, 67 } };
    static const int chordRoot[4] = { 0, 8, 5, 7 }, chordType[4] = { 1, 0, 1, 0 };

    struct Mn { int row, note, len, vol; };
    // the hook on the bell, four bars twice (the second time it ends higher)
    static const Mn hookA[] = { { 0, 79, 2, 0x70 }, { 2, 75, 2, 0x5c }, { 4, 72, 2, 0x60 }, { 6, 75, 1, 0x58 }, { 7, 79, 3, 0x6c }, { 10, 80, 2, 0x66 }, { 12, 79, 4, 0x64 },
                                { 16, 75, 2, 0x6c }, { 18, 72, 2, 0x5a }, { 20, 68, 2, 0x5e }, { 22, 72, 1, 0x56 }, { 23, 75, 3, 0x6a }, { 26, 77, 2, 0x64 }, { 28, 75, 4, 0x62 },
                                { 32, 72, 2, 0x6c }, { 34, 68, 2, 0x5a }, { 36, 65, 2, 0x5e }, { 38, 68, 1, 0x56 }, { 39, 72, 3, 0x6a }, { 42, 75, 2, 0x64 }, { 44, 74, 2, 0x5c }, { 46, 72, 2, 0x5a },
                                { 48, 71, 3, 0x6c }, { 51, 74, 3, 0x62 }, { 54, 79, 2, 0x6a }, { 56, 77, 2, 0x60 }, { 58, 75, 2, 0x5c }, { 60, 74, 4, 0x64 } };
    static const Mn hookB[] = { { 0, 79, 2, 0x70 }, { 2, 75, 2, 0x5c }, { 4, 72, 2, 0x60 }, { 6, 75, 1, 0x58 }, { 7, 79, 3, 0x6c }, { 10, 80, 2, 0x66 }, { 12, 79, 4, 0x64 },
                                { 16, 75, 2, 0x6c }, { 18, 72, 2, 0x5a }, { 20, 68, 2, 0x5e }, { 22, 72, 1, 0x56 }, { 23, 75, 3, 0x6a }, { 26, 77, 2, 0x64 }, { 28, 75, 4, 0x62 },
                                { 32, 80, 2, 0x6e }, { 34, 79, 2, 0x5e }, { 36, 77, 2, 0x60 }, { 38, 75, 1, 0x58 }, { 39, 77, 3, 0x6a }, { 42, 80, 2, 0x66 }, { 44, 79, 4, 0x62 },
                                { 48, 74, 2, 0x6c }, { 50, 71, 2, 0x5c }, { 52, 74, 2, 0x60 }, { 54, 77, 2, 0x66 }, { 56, 75, 2, 0x5e }, { 58, 74, 2, 0x5a }, { 60, 71, 4, 0x64 } };
    // the bell's answers in the verses (the second and fourth bar of every four)
    static const Mn answer[] = { { 20, 79, 1, 0x50 }, { 22, 75, 1, 0x48 }, { 24, 72, 2, 0x50 }, { 27, 75, 3, 0x4c },
                                 { 52, 74, 1, 0x50 }, { 54, 71, 1, 0x48 }, { 56, 67, 2, 0x50 }, { 59, 71, 3, 0x4c } };
    // the flute: long notes above the hook, eight bars
    static const Mn flute[] = { { 0, 87, 8, 0x5c }, { 8, 86, 4, 0x54 }, { 12, 84, 4, 0x56 }, { 16, 84, 12, 0x5a }, { 28, 82, 4, 0x50 },
                                { 32, 80, 8, 0x58 }, { 40, 84, 8, 0x5a }, { 48, 83, 12, 0x5c }, { 60, 86, 4, 0x54 },
                                { 64, 87, 6, 0x5c }, { 70, 89, 2, 0x56 }, { 72, 87, 8, 0x58 }, { 80, 84, 12, 0x5a }, { 92, 82, 4, 0x50 },
                                { 96, 84, 8, 0x58 }, { 104, 80, 8, 0x54 }, { 112, 83, 8, 0x5a }, { 120, 79, 8, 0x50 } };
    // the bridge flute: slower, lower
    static const Mn fluteLow[] = { { 0, 75, 14, 0x50 }, { 16, 72, 14, 0x4c }, { 32, 77, 14, 0x50 }, { 48, 74, 6, 0x4c }, { 54, 71, 8, 0x48 },
                                   { 64, 79, 14, 0x52 }, { 80, 80, 14, 0x50 }, { 96, 77, 12, 0x4e }, { 108, 75, 4, 0x48 }, { 112, 74, 12, 0x4c } };

    // the 808 per bar of the four-bar loop: rows and notes over the bar's root; slide = tone portamento into the note (no new attack)
    struct B { int row, up; bool slide; };
    static const std::vector<B> hook808[4] = { { { 0, 0, false }, { 7, 0, false }, { 10, 0, false }, { 14, 12, true } },
                                               { { 0, 0, false }, { 6, 0, false }, { 11, 0, false }, { 14, 7, false } },
                                               { { 0, 0, false }, { 7, 0, false }, { 10, 0, false }, { 13, 12, true }, { 15, 0, true } },
                                               { { 0, 0, false }, { 3, 0, false }, { 10, 0, false }, { 12, 7, false }, { 14, 12, true } } };
    static const std::vector<B> verse808[4] = { { { 0, 0, false }, { 10, 0, false } },
                                                { { 0, 0, false }, { 10, 0, false }, { 14, 12, true } },
                                                { { 0, 0, false }, { 6, 0, false }, { 10, 0, false } },
                                                { { 0, 0, false }, { 10, 0, false }, { 13, 7, false }, { 14, 12, true } } };
    static const std::vector<int> hookKick[4] = { { 0, 7, 10 }, { 0, 6, 11, 14 }, { 0, 7, 10, 13 }, { 0, 3, 10 } };
    static const std::vector<int> verseKick[4] = { { 0, 10 }, { 0, 10, 14 }, { 0, 6, 10 }, { 0, 10, 13 } };

    struct Sec
    {
        const char* name = "";
        bool drums = false, b808 = false, pad = true, keys = false, perc = false, ohat = false, fill = false, impact = false, riser = false;
        int style = 0;        // the beat: 1 hook (kick follows the 808), 2 verse (sparser)
        int hats = 0;         // 0 none, 1 eighths, 2 trap rolls, 3 busier rolls
        int bell = 0;         // 0 none, 1 hook, 2 verse answers, 3 intro (hook, soft)
        int fluteMode = 0;    // 1 above the hook, 2 the slow bridge line
        bool stopEnd = false; // the last two beats go quiet before the next section (but the pad and the bell)
        bool fadeOut = false;
        float level = 0;      // 0 = full
        float padFrom = 2600, padTo = 2600;   // the pad's low-pass over the section
    };

    const float fullMaster = masterVol;
    auto make = [&] (const Sec& o)
    {
        Pattern p (128);
        p.name = o.name;
        auto put = [&p] (int row, int tr, int note, int inst, int vol = kNone, char fx = 0, int fv = 0, int prob = 100)
        {
            if (row < 0 || row >= p.numRows) return;
            auto& c = p.at (row, tr);
            c.note = note; c.inst = inst; c.vol = vol; c.fx = fx; c.fxVal = fv; c.prob = prob;
        };
        auto off = [&p] (int row, int tr) { if (row >= 0 && row < p.numRows && p.at (row, tr).note == kNone) p.at (row, tr).note = kNoteOff; };
        auto quietRow = [&o] (int row) { return o.stopEnd && row >= 120; };

        for (int bar = 0; bar < 8; ++bar) p.chords.push_back ({ bar * 16, chordRoot[bar % 4], chordType[bar % 4], -1 });

        for (int bar = 0; bar < 8; ++bar)
        {
            const int b = bar * 16, ci = bar % 4;
            const bool last = bar == 7;
            // ---- drums
            if (o.drums)
            {
                const auto& kicks = o.style == 1 ? hookKick[ci] : verseKick[ci];
                for (int r : kicks) if (! quietRow (b + r)) put (b + r, TKick, 60, Kick, r == 0 ? 0x80 : 0x74);
                if (! quietRow (b + 8))
                {
                    put (b + 8, TSnare, 60, Snare, 0x7a);
                    put (b + 8, TClap, 60, Clap, 0x6a);
                }
                if (ci == 3 && ! last) put (b + 15, TSnare, 60, Snare, 0x30, 0, 0, 80);   // a ghost note into the next four bars
                if (o.fill && last)                                                    // a snare run into the next section
                {
                    int i = 0;
                    for (int s : { 11, 12, 13, 14, 15 }) put (b + s, TSnare, 60, Snare, 0x40 + 0x0e * i++, s >= 14 ? 'R' : 0, s >= 14 ? 0x03 : 0);
                }
            }
            if (o.hats > 0)
            {
                for (int s = 0; s < 16; ++s)
                {
                    const int row = b + s;
                    if (quietRow (row)) continue;
                    const bool eighth = s % 2 == 0;
                    int vol = eighth ? (s % 4 == 0 ? 0x5e : 0x50) : 0x3c;
                    char fx = 0; int fv = 0; int note = 60;
                    bool on = eighth;
                    if (o.hats >= 2)
                    {
                        switch (ci)
                        {
                            case 0: if (s == 13) on = true; if (s == 14 || s == 15) { on = true; fx = 'R'; fv = 0x03; } break;                  // 32nds at the end
                            case 1: if (s == 10 || s == 11) { on = true; fx = 'R'; fv = 0x02; vol = 0x44; } break;                              // a triplet flutter
                            case 2: if (s >= 8) on = true; break;                                                                               // sixteenths in the second half
                            default:                                                                                                            // a roll that climbs
                                if (s >= 12) { on = true; fx = 'R'; fv = 0x92; note = 60 + (s - 12) * 2; vol = 0x30 + (s - 12) * 6; }
                                break;
                        }
                        if (o.hats == 3 && ! on && (s == 5 || s == 9)) on = true;
                    }
                    if (on) put (row, THat, note, Hat, vol, fx, fv);
                }
            }
            if (o.ohat && (ci == 1 || ci == 3) && ! quietRow (b + 6)) put (b + 6, TOHat, 60, OHat, 0x50);
            if (o.perc)
            {
                if (! quietRow (b + 3)) put (b + 3, TPerc, 67, Rim, 0x46);
                if (ci % 2 == 1 && ! quietRow (b + 13)) put (b + 13, TPerc, 64, Rim, 0x3c);
            }

            // ---- the 808
            if (o.b808)
            {
                const auto& line = o.style == 1 ? hook808[ci] : verse808[ci];
                for (auto& n : line)
                {
                    const int row = b + n.row;
                    if (quietRow (row)) { off (row, T808); continue; }
                    // a slide: the note glides from the one that sounds within this row (speed: 1/16 semitone per tick)
                    put (row, T808, root808[ci] + n.up, B808, 0x78, n.slide ? '3' : 0, n.slide ? 0x30 : 0);
                }
                if (o.stopEnd && last) off (120, T808);
            }

            // ---- the pad: the chord of the bar, held into the next one (a note the next chord shares simply goes on sounding)
            if (o.pad)
                for (int c = 0; c < 4; ++c)
                    if (bar == 0 || chord[ci][c] != chord[(bar - 1) % 4][c]) put (b, TPad + c, chord[ci][c], Pad, c == 3 ? 0x50 : 0x5c);

            // ---- the keys: a dark figure on the chord
            if (o.keys)
            {
                static const int fig[5][2] = { { 0, 0 }, { 3, 2 }, { 6, 1 }, { 10, 3 }, { 12, 2 } };
                for (auto& f : fig)
                    if (! quietRow (b + f[0])) { put (b + f[0], TKeys, chord[ci][f[1]] + 12, Keys, f[0] == 0 ? 0x60 : 0x48); }
            }
        }

        // ---- the melodies
        auto play = [&] (const Mn* m, size_t n, int at, int track, int inst, int up, float volScale)
        {
            for (size_t i = 0; i < n; ++i)
            {
                put (at + m[i].row, track, m[i].note + up, inst, juce::jlimit (1, 0x80, (int) ((float) m[i].vol * volScale)));
                off (at + m[i].row + m[i].len, track);
            }
        };
        if (o.bell == 1 || o.bell == 3)
        {
            const float s = o.bell == 3 ? 0.75f : 1.0f;
            play (hookA, std::size (hookA), 0, TBell, Bell, 0, s);
            play (hookB, std::size (hookB), 64, TBell, Bell, 0, s);
        }
        if (o.bell == 2) { play (answer, std::size (answer), 0, TBell, Bell, 0, 1.0f); play (answer, std::size (answer), 64, TBell, Bell, 0, 1.0f); }
        if (o.fluteMode == 1) play (flute, std::size (flute), 0, TFlute, Flute, 0, 1.0f);
        if (o.fluteMode == 2) play (fluteLow, std::size (fluteLow), 0, TFlute, Flute, 0, 1.0f);

        // ---- the turns
        if (o.impact) { put (0, TImpact, 60, Impact, 0x78); put (0, TCrash, 60, Crash, 0x6c); }
        if (o.riser) put (94, TRiser, 60, Riser, 0x70);   // (3.6 s: it ends with the section)

        // ---- what is still held stops where its part stops
        if (! o.b808) off (0, T808);
        if (o.bell == 0) off (0, TBell);
        if (o.fluteMode == 0) off (0, TFlute);
        if (! o.pad) for (int c = 0; c < 4; ++c) off (0, TPad + c);
        if (! o.keys) off (0, TKeys);

        // ---- automation: the pad's filter; before a hook the floor drops away (master high-pass)
        auto lane = [&p] (int track, int param, std::initializer_list<std::pair<float, float>> pts)
        {
            AutoLane l; l.track = track; l.param = param;
            for (auto& q : pts) l.points.push_back ({ q.first, q.second, 0.0f });
            p.lanes.push_back (std::move (l));
        };
        if (o.pad && o.padFrom != o.padTo) lane (TPad, fxParamId (0, 1), { { 0, nc (o.padFrom) }, { 128, nc (o.padTo) } });
        if (o.riser) lane (-1, fxParamId (0, 1), { { 0, nc (20) }, { 96, nc (60) }, { 118, nc (380) }, { 127, nc (900) } });

        // ---- the level of the section: the global volume G in the first row of the kick track (on top of the master fader)
        auto command = [&p] (int row, int tr, char fx, int v) { auto& c = p.at (row, tr); c.fx = fx; c.fxVal = juce::jlimit (0, 0x40, v); };
        const auto global = [fullMaster] (float level) { return juce::roundToInt (64.0f * level / fullMaster); };
        command (0, TKick, 'G', o.fadeOut ? global (0.86f) : o.level > 0 ? global (o.level) : 0x40);
        if (o.fadeOut)
            for (int r = 48; r < 128; ++r)
                command (r, TKick, 'G', global (normToValue (volumeDef(), vn (0.86f) + (vn (0.0f) - vn (0.86f)) * (float) (r - 48) / 79.0f)));
        return p;
    };

    patterns.clear();
    { Sec s; s.name = "Intro"; s.bell = 3; s.padFrom = 500; s.padTo = 2600; s.riser = true; s.level = 0.8f; patterns.push_back (make (s)); }
    { Sec s; s.name = "Hook"; s.drums = true; s.style = 1; s.b808 = true; s.hats = 2; s.bell = 1; s.impact = true; patterns.push_back (make (s)); }
    { Sec s; s.name = "Hook b"; s.drums = true; s.style = 1; s.b808 = true; s.hats = 2; s.ohat = true; s.perc = true; s.bell = 1; s.fluteMode = 1; s.fill = true; patterns.push_back (make (s)); }
    { Sec s; s.name = "Verse"; s.drums = true; s.style = 2; s.b808 = true; s.hats = 2; s.keys = true; s.perc = true; s.level = 0.92f; s.padFrom = 2600; s.padTo = 1400; patterns.push_back (make (s)); }
    { Sec s; s.name = "Verse b"; s.drums = true; s.style = 2; s.b808 = true; s.hats = 3; s.ohat = true; s.keys = true; s.perc = true; s.bell = 2; s.stopEnd = true; s.level = 0.92f; s.padFrom = 1400; s.padTo = 2600; patterns.push_back (make (s)); }
    { Sec s; s.name = "Hook 2"; s.drums = true; s.style = 1; s.b808 = true; s.hats = 2; s.ohat = true; s.bell = 1; s.fluteMode = 1; s.impact = true; patterns.push_back (make (s)); }
    { Sec s; s.name = "Hook 2 b"; s.drums = true; s.style = 1; s.b808 = true; s.hats = 3; s.ohat = true; s.perc = true; s.keys = true; s.bell = 1; s.fluteMode = 1; s.fill = true; patterns.push_back (make (s)); }
    { Sec s; s.name = "Bridge"; s.hats = 1; s.keys = true; s.bell = 2; s.fluteMode = 2; s.riser = true; s.level = 0.84f; s.padFrom = 1600; s.padTo = 3200; patterns.push_back (make (s)); }
    { Sec s; s.name = "Final hook"; s.drums = true; s.style = 1; s.b808 = true; s.hats = 3; s.ohat = true; s.perc = true; s.bell = 1; s.fluteMode = 1; s.impact = true; patterns.push_back (make (s)); }
    { Sec s; s.name = "Final hook b"; s.drums = true; s.style = 1; s.b808 = true; s.hats = 3; s.ohat = true; s.perc = true; s.keys = true; s.bell = 1; s.fluteMode = 1; s.stopEnd = true; patterns.push_back (make (s)); }
    { Sec s; s.name = "Outro"; s.bell = 3; s.padFrom = 2600; s.padTo = 600; s.fadeOut = true; patterns.push_back (make (s)); }
    order = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 };
}
