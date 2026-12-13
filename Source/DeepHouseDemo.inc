// Included from Song.cpp: Song::initDeepHouseDemo, "Low Tide": a 122 BPM deep house song in A minor (10 sections of 8 bars, about two and three quarter minutes).
// Am9 | Dm9 | Fmaj9 | Em7. Four on the floor with a light swing (the off sixteenths of the hats and the shaker come a tick late, ED1), a round bass on the
// offbeats under the kick, organ-like chord stabs, a tremolo electric piano, string pads that breathe with the kick, and a mallet hook with echoes.

// An analog-engine voice written out as "key=value" pairs (see AnalogParams.h), at its own gain
static Instrument deepVoice (const char* name, float gain, const char* params, int oversample = 0)
{
    Instrument in = vaBase();
    vaApplyParams (in, params);
    in.name = name;
    in.gain = gain;
    in.overs = oversample;
    return in;
}

void Song::initDeepHouseDemo()
{
    initEmpty();
    title = "Low Tide";
    bpm = 122.0f; lpb = 4; ticks = 6; numTracks = 25; masterVol = 0.9f;
    scaleRoot = 9; scaleType = 1;   // A natural minor
    instruments.clear();

    enum { Kick, Clap, Snare, Hat, OHat, Shaker, Rim, Conga, Bass, Stab, Keys, Pad, Mallet, Noise, Crash, Riser };

    //==============================================================================  instruments
    {
        struct D { const char* name; const char* src; float gain; };
        const D drums[] = { { "Kick", "kick", 0.64f }, { "Clap", "clap", 0.76f }, { "Snare", "snare:lofi", 0.45f }, { "Hat", "hat", 0.32f },
                            { "Open hat", "ohat", 0.34f }, { "Shaker", "hat:acoustic", 0.3f }, { "Rim", "rim", 0.4f } };
        for (auto& d : drums)
        {
            Instrument in; in.name = d.name; in.gain = d.gain;
            in.loadSource (juce::String ("builtin:") + d.src);
            instruments.push_back (std::move (in));
        }
    }
    instruments[Kick].rootNote += 1;     // a little rounder and deeper
    instruments[Shaker].rootNote -= 5;   // higher and shorter: a shaker
    instruments.push_back (deepVoice ("Conga", 0.32f, "wave=0 mix2=0 flt=6 pe=5 pt=.025 noise=.08 nc=1 a=.001 d=.16 s=0 r=.08 drift=0 tol=0 width=0 avel=.6"));
    instruments.push_back (deepVoice ("Deep Bass", 0.29f,
        "wave=0 wave2=3 semi2=0 mix2=.22 pw2=.5 flt=0 cut=420 res=.22 fenv=.38 fdec=.14 fsus=.15 fkey=.3 a=.002 d=.28 s=.55 r=.09 drive=.18 drvm=0 chorus=0 drift=.04 tol=0 width=0 avel=.45", 1));
    instruments.push_back (deepVoice ("Organ Stab", 0.21f,
        "wave=3 pw=.5 wave2=2 semi2=12 mix2=.35 flt=0 cut=1500 res=.12 fenv=.35 fdec=.2 fsus=.3 fkey=.3 a=.002 d=.32 s=.35 r=.2 chorus=.35 width=1.25 avel=.5"));
    instruments.push_back (deepVoice ("Tide Piano", 0.19f,
        "wave=0 wave2=0 semi2=12 mix2=.12 fm=.22 fmenv=.5 flt=2 cut=4200 res=0 a=.003 d=1.4 s=.3 r=.45 l1s=0 l1t=2 l1r=4.6 l1d=.18 chorus=.45 drift=.05 width=1.3 avel=.6"));
    instruments.push_back (deepVoice ("Warm Strings", 0.085f,
        "wave=2 wave2=2 fine2=7 mix2=.5 uv=5 ud=12 us=1 flt=0 cut=1900 res=.1 fenv=.15 fatk=1.2 fdec=2 fsus=.7 fkey=.3 a=.7 d=1 s=.85 r=1.1 chorus=.5 drift=.12 width=1.6 avel=.3"));
    instruments.push_back (deepVoice ("Mallet", 0.4f,
        "wave=1 wave2=0 semi2=12 mix2=.4 flt=0 cut=2800 res=.15 fenv=.35 fdec=.18 fsus=.1 a=.001 d=.42 s=.05 r=.35 chorus=.25 width=1.2 avel=.5"));
    instruments.push_back (deepVoice ("Noise", 0.3f, "lvl1=0 mix2=0 noise=1 nc=0 flt=6 a=.02 d=.5 s=1 r=.08 chorus=.5 width=1.6"));
    for (auto [name, src, g] : { std::tuple { "Crash", "crash", 0.62f }, std::tuple { "Riser", "riser", 0.5f } })
    {
        Instrument in; in.name = name; in.gain = g; in.loadSource (juce::String ("builtin:") + src); instruments.push_back (std::move (in));
    }

    //==============================================================================  tracks, mixer, effects
    enum { TKick, TClap, TSnare, THat, TOHat, TShaker, TRim, TConga, TBass, TStab, TStab2, TStab3, TStab4, TKeys, TKeys2, TKeys3, TKeys4,
           TPad, TPad2, TPad3, TPad4, TMallet, TNoise, TCrash, TRiser };
    const char* names[] = { "Kick", "Clap", "Snare", "Hats", "Open hat", "Shaker", "Rim", "Conga", "Bass", "Stabs", "Stabs 2", "Stabs 3", "Stabs 4",
                            "Piano", "Piano 2", "Piano 3", "Piano 4", "Strings", "Strings 2", "Strings 3", "Strings 4", "Mallet", "Noise", "Crash", "Riser" };
    for (int t = 0; t < numTracks; ++t) tracks[t].name = names[t];
    for (int t : { TStab2, TStab3, TStab4, TKeys2, TKeys3, TKeys4, TPad2, TPad3, TPad4 }) tracks[t].joined = true;
    const int insts[] = { Kick, Clap, Snare, Hat, OHat, Shaker, Rim, Conga, Bass, Stab, -1, -1, -1, Keys, -1, -1, -1, Pad, -1, -1, -1, Mallet, Noise, Crash, Riser };
    for (int t = 0; t < numTracks; ++t) if (insts[t] >= 0) tracks[t].inst = insts[t];

    const float vols[] = { 0.76f, 0.66f, 0.55f, 0.74f, 0.66f, 0.62f, 0.7f, 0.66f, 0.74f, 0.64f, 0.64f, 0.64f, 0.64f, 0.66f, 0.66f, 0.66f, 0.66f,
                           0.66f, 0.66f, 0.66f, 0.66f, 0.72f, 0.55f, 0.55f, 0.62f };
    for (int t = 0; t < numTracks; ++t) tracks[t].vol = vols[t];
    tracks[THat].pan = 0.15f; tracks[TOHat].pan = -0.12f; tracks[TShaker].pan = -0.3f; tracks[TRim].pan = 0.3f; tracks[TConga].pan = -0.22f;
    tracks[TMallet].pan = 0.12f;

    auto eq = [this] (int t, float g0, float f0, float g1, float f1, float g2, float f2)
    { tracks[t].eqOn = true; tracks[t].eqGain[0] = g0; tracks[t].eqFreq[0] = f0; tracks[t].eqGain[1] = g1; tracks[t].eqFreq[1] = f1; tracks[t].eqGain[2] = g2; tracks[t].eqFreq[2] = f2; };
    eq (TKick, -1.0f, 60.0f, -3.0f, 320.0f, 0.5f, 4000.0f);
    eq (TBass, 0.5f, 70.0f, -2.5f, 280.0f, -6.0f, 2500.0f);
    eq (TClap, -8.0f, 220.0f, 0.5f, 1600.0f, 1.5f, 8000.0f);
    eq (TSnare, -8.0f, 220.0f, 0.0f, 1500.0f, 0.0f, 7000.0f);
    eq (THat, -12.0f, 500.0f, 0.0f, 3000.0f, 1.5f, 10000.0f);
    eq (TOHat, -12.0f, 500.0f, -1.0f, 3000.0f, 1.0f, 9500.0f);
    eq (TShaker, -12.0f, 600.0f, 0.0f, 4000.0f, 1.0f, 9000.0f);
    eq (TStab, -9.0f, 260.0f, 1.0f, 1200.0f, 1.0f, 5000.0f);
    eq (TKeys, -7.0f, 220.0f, 0.5f, 1500.0f, 1.5f, 5000.0f);
    eq (TPad, -9.0f, 280.0f, 0.0f, 1500.0f, -2.0f, 7000.0f);
    eq (TMallet, -8.0f, 320.0f, 1.0f, 2500.0f, 0.0f, 8000.0f);

    auto slot = [this] (int t, int s, int type, std::initializer_list<float> p)
    { EffectSlot& e = t < 0 ? masterFx[s] : tracks[t].fx[s]; resetSlot (e, type); int i = 0; for (float v : p) e.p[i++] = v; };
    // effect types: 1 filter {type, cutoff, reso}, 2 delay {beats, feedback, mix, pingpong}, 6 compress {thresh, ratio, attack, release, makeup},
    // 8 limiter {gain, ceiling, release}, 9 phaser {rate, depth, centre, feedback, stages, mix}, 13 convolver {space, length, predelay, tone, width, mix}
    slot (TBass, 0, 1, { 0.0f, 2400.0f, 0.75f });                 // the bass's low-pass: opened through the second intro (automated)
    slot (TStab, 0, 1, { 0.0f, 5200.0f, 0.8f });                  // the stabs' low-pass (automated in the grooves)
    slot (TKeys, 0, 9, { 0.25f, 0.55f, 900.0f, 0.35f, 6.0f, 0.35f });
    slot (TPad, 0, 1, { 0.0f, 3600.0f, 0.7f });
    slot (TMallet, 0, 2, { 0.75f, 0.36f, 0.2f, 1.0f });           // dotted eighths, ping-pong
    slot (TNoise, 0, 1, { 2.0f, 1200.0f, 1.4f });                 // band-pass, swept up in the break

    slot (-1, 0, 1, { 1.0f, 20.0f, 0.7f });                       // high-pass, swept at the end of the break
    slot (-1, 1, 6, { -15.0f, 1.8f, 30.0f, 180.0f, 1.5f });       // glue
    slot (-1, 2, 8, { 7.0f, -1.0f, 90.0f });                      // limiter

    racks[0].name = "Hall"; racks[0].level = 0.8f;
    resetSlot (racks[0].fx[0], 1); racks[0].fx[0].p[0] = 1.0f; racks[0].fx[0].p[1] = 300.0f; racks[0].fx[0].p[2] = 0.7f;
    resetSlot (racks[0].fx[1], 13); { auto& c = racks[0].fx[1].p; c[0] = 1.0f; c[1] = 2.6f; c[2] = 24.0f; c[3] = 6500.0f; c[4] = 1.0f; c[5] = 1.0f; }
    racks[1].name = "Echo"; racks[1].level = 0.55f;
    resetSlot (racks[1].fx[0], 1); racks[1].fx[0].p[0] = 1.0f; racks[1].fx[0].p[1] = 500.0f; racks[1].fx[0].p[2] = 0.7f;
    resetSlot (racks[1].fx[1], 2); racks[1].fx[1].p[0] = 0.75f; racks[1].fx[1].p[1] = 0.45f; racks[1].fx[1].p[2] = 1.0f; racks[1].fx[1].p[3] = 1.0f;
    tracks[TClap].send[0] = 0.22f; tracks[TSnare].send[0] = 0.15f; tracks[TStab].send[0] = 0.18f; tracks[TStab].send[1] = 0.16f;
    tracks[TKeys].send[0] = 0.26f; tracks[TPad].send[0] = 0.3f; tracks[TMallet].send[0] = 0.28f; tracks[TRim].send[1] = 0.32f;
    tracks[TConga].send[0] = 0.12f; tracks[TOHat].send[0] = 0.06f; tracks[TCrash].send[0] = 0.12f; tracks[TNoise].send[0] = 0.25f; tracks[TRiser].send[0] = 0.2f;

    // the kick makes the strings, the piano, the stabs and the bass breathe
    mods.clear();
    auto duck = [this] (int dst, float amount, float release)
    { ModRoute m; m.srcKind = 0; m.src = TKick; m.dstTrack = dst; m.param = 0; m.amount = amount; m.release = release; m.mode = 1; m.threshold = 0.7f; mods.push_back (m); };
    duck (TPad, -0.62f, 0.28f); duck (TKeys, -0.32f, 0.24f); duck (TStab, -0.38f, 0.22f); duck (TBass, -0.4f, 0.13f); duck (TMallet, -0.2f, 0.2f);

    //==============================================================================  the music
    const auto nc = [] (float hz) { return valueToNorm (effectDef (1).params[1], hz); };   // filter cutoff -> 0..1
    const auto vn = [] (float v) { return valueToNorm (volumeDef(), v); };                // track volume -> 0..1

    // Am9 | Dm9 | Fmaj9 | Em7, a bar each
    static const int bassRoot[4] = { 33, 38, 29, 28 };
    static const int chord[4][4] = { { 60, 64, 67, 71 }, { 60, 64, 65, 69 }, { 60, 64, 67, 69 }, { 59, 62, 64, 67 } };
    static const int padChord[4][4] = { { 57, 60, 64, 67 }, { 57, 60, 62, 65 }, { 57, 60, 64, 65 }, { 55, 59, 62, 64 } };
    static const int chordRoot[4] = { 9, 2, 5, 4 }, chordType[4] = { 13, 13, 12, 4 };

    struct Mn { int row, note, len, vol; };
    static const Mn hook[] = { { 0, 76, 2, 0x66 }, { 3, 79, 1, 0x58 }, { 6, 81, 3, 0x66 }, { 10, 79, 2, 0x5c }, { 13, 76, 3, 0x60 },
                               { 19, 74, 1, 0x56 }, { 22, 72, 2, 0x5c }, { 26, 74, 2, 0x5a }, { 28, 76, 4, 0x62 },
                               { 32, 76, 2, 0x66 }, { 35, 79, 1, 0x58 }, { 38, 81, 3, 0x66 }, { 42, 84, 2, 0x62 }, { 45, 83, 3, 0x60 },
                               { 51, 79, 1, 0x56 }, { 54, 76, 2, 0x5c }, { 58, 74, 2, 0x5a }, { 60, 76, 4, 0x62 } };
    // the bass: two bars, as steps over the bar's root (row, interval, length, velocity)
    static const Mn bassA[] = { { 2, 0, 2, 0x70 }, { 6, 0, 2, 0x66 }, { 9, 12, 1, 0x48 }, { 10, 0, 2, 0x6c }, { 14, 0, 1, 0x62 }, { 15, 7, 1, 0x50 } };
    static const Mn bassB[] = { { 2, 0, 2, 0x70 }, { 5, 0, 1, 0x4c }, { 6, 12, 2, 0x62 }, { 10, 0, 2, 0x6c }, { 13, 10, 1, 0x50 }, { 14, 0, 2, 0x66 } };
    // the stabs: two bars of rows (and lengths)
    static const int stabA[3][2] = { { 2, 2 }, { 7, 1 }, { 10, 2 } };
    static const int stabB[5][2] = { { 0, 1 }, { 3, 1 }, { 6, 2 }, { 11, 1 }, { 14, 2 } };

    struct Sec
    {
        const char* name = "";
        bool kick = false, clap = false, ohat = false, shaker = false, rim = false, conga = false, fill = false, crash = false;
        int hats = 0;          // 0 none, 1 off sixteenths only, 2 all sixteenths
        int bass = 0;          // 0 none, 1 the groove, 2 long soft notes (the break)
        bool stab = false, pad = false;
        int keys = 0;          // 0 none, 1 comping, 2 held chords (the break)
        int mallet = 0;        // 0 none, 1 the hook, 2 the hook an octave up as well, 3 soft (the break)
        bool build = false;    // the last two bars rise into the next section (noise, riser, clap roll, high-pass)
        bool fadeOut = false;
        float level = 0;       // 0 = full
        float bassFrom = 2400, bassTo = 2400, stabFrom = 5200, stabTo = 5200;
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

        for (int bar = 0; bar < 8; ++bar) p.chords.push_back ({ bar * 16, chordRoot[bar % 4], chordType[bar % 4], -1 });

        for (int bar = 0; bar < 8; ++bar)
        {
            const int b = bar * 16, ci = bar % 4;
            const bool last = bar == 7, building = o.build && bar >= 6;
            // ---- drums (the off sixteenths a tick late: the swing)
            if (o.kick && ! (o.build && last))
                for (int k = 0; k < 4; ++k) put (b + k * 4, TKick, 60, Kick, k == 0 ? 0x7e : 0x78);
            if (o.clap && ! building)
                for (int r : { 4, 12 }) { put (b + r, TClap, 60, Clap, 0x70); put (b + r, TSnare, 60, Snare, 0x3c); }
            if (o.clap && ! building && bar % 4 == 3) put (b + 15, TClap, 60, Clap, 0x34, 'E', 0xD1, 70);
            if (o.hats > 0)
                for (int s = 0; s < 16; ++s)
                {
                    const bool offSix = s % 2 == 1;
                    if (o.hats == 1 && ! offSix) continue;
                    if (s % 4 == 2 && o.ohat) continue;   // (the open hat's place)
                    const int v = s % 4 == 0 ? 0x2c : s % 4 == 2 ? 0x54 : s % 4 == 1 ? 0x40 : 0x36;
                    put (b + s, THat, 60, Hat, v, offSix ? 'E' : 0, offSix ? 0xD1 : 0, offSix && s % 4 == 3 ? 85 : 100);
                }
            if (o.ohat)
                for (int k = 0; k < 4; ++k) put (b + k * 4 + 2, TOHat, 60, OHat, 0x56 + (k % 2) * 6);
            if (o.shaker)
                for (int s = 0; s < 16; ++s)
                    put (b + s, TShaker, 60, Shaker, s % 4 == 2 ? 0x50 : s % 2 == 1 ? 0x38 : 0x2a, s % 2 == 1 ? 'E' : 0, s % 2 == 1 ? 0xD1 : 0);
            if (o.rim && ! building)
            {
                put (b + 7, TRim, 60, Rim, 0x48, 'E', 0xD1, 90);
                if (bar % 2 == 1) put (b + 13, TRim, 60, Rim, 0x40, 'E', 0xD1, 80);
            }
            if (o.conga && ! building)
            {
                static const int cg[4][2] = { { 3, 67 }, { 6, 62 }, { 11, 67 }, { 14, 64 } };
                for (auto& c : cg) if (! (bar % 2 == 0 && c[0] == 14)) put (b + c[0], TConga, c[1], Conga, c[0] == 6 ? 0x5c : 0x48, c[0] % 2 == 1 ? 'E' : 0, c[0] % 2 == 1 ? 0xD1 : 0);
            }
            if (o.fill && last)
            {
                int i = 0;
                for (int s : { 10, 11, 13, 14, 15 }) put (b + s, TSnare, 60, Snare, 0x40 + 0x0c * i++);
            }
            if (building)   // a clap roll that thickens into the next section
            {
                const int step = bar == 6 ? 2 : 1;
                for (int s = 0; s < 16; s += step) put (b + s, TClap, 60, Clap, juce::jmin (0x70, 0x26 + (s + (bar - 6) * 16) * 2));
            }

            // ---- the bass
            if (o.bass == 1 && ! (o.build && last))
            {
                const Mn* bl = bar % 2 == 0 ? bassA : bassB;
                const size_t n = bar % 2 == 0 ? std::size (bassA) : std::size (bassB);
                for (size_t i = 0; i < n; ++i)
                {
                    put (b + bl[i].row, TBass, bassRoot[ci] + bl[i].note, Bass, bl[i].vol);
                    off (b + bl[i].row + bl[i].len, TBass);
                }
            }
            if (o.bass == 2) { put (b, TBass, bassRoot[ci], Bass, 0x44); off (b + 14, TBass); }

            // ---- chords
            if (o.stab && ! building)
            {
                const bool a = bar % 2 == 0;
                const int n = a ? 3 : 5;
                for (int i = 0; i < n; ++i)
                {
                    const int r = a ? stabA[i][0] : stabB[i][0], len = a ? stabA[i][1] : stabB[i][1];
                    for (int c = 0; c < 4; ++c) { put (b + r, TStab + c, chord[ci][c], Stab, r == 2 || r == 0 ? 0x6a : 0x58); off (b + r + len, TStab + c); }
                }
            }
            if (o.keys == 1)   // comping: a long chord, an answer, and a push into the next bar
            {
                for (int c = 0; c < 4; ++c)
                {
                    put (b, TKeys + c, chord[ci][c], Keys, 0x5c); off (b + 6, TKeys + c);
                    put (b + 7, TKeys + c, chord[ci][c], Keys, 0x46); off (b + 9, TKeys + c);
                    put (b + 10, TKeys + c, chord[ci][c], Keys, 0x52); off (b + 15, TKeys + c);
                }
            }
            if (o.keys == 2)
                for (int c = 0; c < 4; ++c) put (b, TKeys + c, chord[ci][c], Keys, c == 3 ? 0x4c : 0x56);
            if (o.pad)
                for (int c = 0; c < 4; ++c)
                    if (bar == 0 || padChord[ci][c] != padChord[(bar - 1) % 4][c]) put (b, TPad + c, padChord[ci][c], Pad, c == 3 ? 0x50 : 0x5a);
        }

        // ---- the hook
        auto play = [&] (const Mn* m, size_t n, int at, int track, int inst, int up, float volScale)
        {
            for (size_t i = 0; i < n; ++i)
            {
                put (at + m[i].row, track, m[i].note + up, inst, juce::jlimit (1, 0x80, (int) ((float) m[i].vol * volScale)));
                off (at + m[i].row + m[i].len, track);
            }
        };
        if (o.mallet > 0)
        {
            const float s = o.mallet == 3 ? 0.7f : 1.0f;
            play (hook, std::size (hook), 0, TMallet, Mallet, 0, s);
            play (hook, std::size (hook), 64, TMallet, Mallet, o.mallet == 2 ? 12 : 0, o.mallet == 2 ? 0.85f : s);
        }

        // ---- the turns
        if (o.crash) put (0, TCrash, 60, Crash, 0x66);
        if (o.build)
        {
            put (96, TNoise, 60, Noise, 0x5a); put (127, TNoise, kNoteOff, kNone);
            put (95, TRiser, 60, Riser, 0x66);   // (3.6 s: it ends with the section)
        }

        // ---- what is still held stops where its part stops
        if (o.bass == 0) off (0, TBass);
        if (! o.stab) for (int c = 0; c < 4; ++c) off (0, TStab + c);
        if (o.keys == 0) for (int c = 0; c < 4; ++c) off (0, TKeys + c);
        if (! o.pad) for (int c = 0; c < 4; ++c) off (0, TPad + c);
        if (o.mallet == 0) off (0, TMallet);
        if (o.keys == 2) for (int c = 0; c < 4; ++c) off (127, TKeys + c);

        // ---- automation: filters only (the levels are written into the cells)
        auto lane = [&p] (int track, int param, std::initializer_list<std::pair<float, float>> pts)
        {
            AutoLane l; l.track = track; l.param = param;
            for (auto& q : pts) l.points.push_back ({ q.first, q.second, 0.0f });
            p.lanes.push_back (std::move (l));
        };
        if (o.bass == 1 && o.bassFrom != o.bassTo) lane (TBass, fxParamId (0, 1), { { 0, nc (o.bassFrom) }, { 128, nc (o.bassTo) } });
        if (o.stab && o.stabFrom != o.stabTo) lane (TStab, fxParamId (0, 1), { { 0, nc (o.stabFrom) }, { 128, nc (o.stabTo) } });
        if (o.build)
        {
            lane (TNoise, fxParamId (0, 1), { { 96, nc (400) }, { 127, nc (9000) } });
            lane (-1, fxParamId (0, 1), { { 0, nc (20) }, { 96, nc (40) }, { 120, nc (260) }, { 127, nc (600) } });
        }

        // ---- the level of the section: the global volume G in the first row of the kick track (on top of the master fader)
        auto command = [&p] (int row, int tr, char fx, int v) { auto& c = p.at (row, tr); c.fx = fx; c.fxVal = juce::jlimit (0, 0x40, v); };
        const auto global = [fullMaster] (float level) { return juce::roundToInt (64.0f * level / fullMaster); };
        command (0, TKick, 'G', o.fadeOut ? global (0.88f) : o.level > 0 ? global (o.level) : 0x40);
        if (o.fadeOut)
            for (int r = 64; r < 128; ++r)
                command (r, TKick, 'G', global (normToValue (volumeDef(), vn (0.88f) + (vn (0.0f) - vn (0.88f)) * (float) (r - 64) / 63.0f)));
        return p;
    };

    patterns.clear();
    { Sec s; s.name = "Intro"; s.kick = true; s.hats = 1; s.shaker = true; s.rim = true; s.level = 0.84f; patterns.push_back (make (s)); }
    { Sec s; s.name = "Intro 2"; s.kick = true; s.clap = true; s.hats = 2; s.ohat = true; s.shaker = true; s.rim = true; s.conga = true; s.bass = 1;
      s.bassFrom = 260; s.bassTo = 1600; s.level = 0.88f; patterns.push_back (make (s)); }
    { Sec s; s.name = "Groove"; s.kick = true; s.clap = true; s.hats = 2; s.ohat = true; s.shaker = true; s.rim = true; s.conga = true; s.bass = 1; s.stab = true;
      s.bassFrom = 1600; s.bassTo = 2400; s.stabFrom = 700; s.stabTo = 4200; s.level = 0.92f; patterns.push_back (make (s)); }
    { Sec s; s.name = "Groove b"; s.kick = true; s.clap = true; s.hats = 2; s.ohat = true; s.shaker = true; s.rim = true; s.conga = true; s.bass = 1; s.stab = true;
      s.pad = true; s.mallet = 1; s.fill = true; s.stabFrom = 4200; s.stabTo = 5200; s.level = 0.95f; patterns.push_back (make (s)); }
    { Sec s; s.name = "Break"; s.hats = 1; s.shaker = true; s.bass = 2; s.keys = 2; s.pad = true; s.mallet = 3; s.build = true; s.level = 0.86f; patterns.push_back (make (s)); }
    { Sec s; s.name = "Main"; s.kick = true; s.clap = true; s.hats = 2; s.ohat = true; s.shaker = true; s.rim = true; s.conga = true; s.bass = 1; s.stab = true;
      s.pad = true; s.mallet = 1; s.crash = true; patterns.push_back (make (s)); }
    { Sec s; s.name = "Main b"; s.kick = true; s.clap = true; s.hats = 2; s.ohat = true; s.shaker = true; s.rim = true; s.conga = true; s.bass = 1; s.stab = true;
      s.pad = true; s.keys = 1; s.mallet = 2; s.fill = true; patterns.push_back (make (s)); }
    { Sec s; s.name = "Deep"; s.kick = true; s.clap = true; s.hats = 2; s.shaker = true; s.rim = true; s.conga = true; s.bass = 1; s.keys = 1; s.level = 0.92f;
      s.bassFrom = 2400; s.bassTo = 900; patterns.push_back (make (s)); }
    { Sec s; s.name = "Main 2"; s.kick = true; s.clap = true; s.hats = 2; s.ohat = true; s.shaker = true; s.rim = true; s.conga = true; s.bass = 1; s.stab = true;
      s.pad = true; s.keys = 1; s.mallet = 2; s.crash = true; s.bassFrom = 900; s.bassTo = 2400; patterns.push_back (make (s)); }
    { Sec s; s.name = "Outro"; s.kick = true; s.hats = 2; s.shaker = true; s.rim = true; s.bass = 1; s.pad = true; s.fadeOut = true; s.bassFrom = 2400; s.bassTo = 500;
      patterns.push_back (make (s)); }
    order = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
}
