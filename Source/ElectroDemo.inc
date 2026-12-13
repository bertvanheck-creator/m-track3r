// Included from Song.cpp: Song::initElectroDemo, "Voltage Roll": a 128 BPM electro house track in F minor (13 sections of 8 bars, a little over three minutes).
// The heart is a rolling bass: the kick takes the first 16th of every beat, the bass rolls through the other three, and a sidechain pumps it.

// An analog-engine voice written out as "key=value" pairs (see AnalogParams.h), at its own gain
static Instrument electroVoice (const char* name, float gain, const char* params, int oversample = 0)
{
    Instrument in = vaBase();
    vaApplyParams (in, params);
    in.name = name;
    in.gain = gain;
    in.overs = oversample;
    return in;
}

void Song::initElectroDemo()
{
    initEmpty();
    title = "Voltage Roll";
    bpm = 128.0f; lpb = 4; ticks = 6; numTracks = 24; masterVol = 0.97f;
    instruments.clear();

    enum { Kick, Clap, Snare, Hat, OHat, Rim, SubB, RollB, Growl, Stab, Lead, High, Pluck, Pad, Noise, Riser, Impact, Crash, SoftSub };

    //==============================================================================  instruments
    {
        struct D { const char* name; const char* src; float gain; };
        const D drums[] = { { "Kick", "kick:hard", 0.95f }, { "Clap", "clap", 0.75f }, { "Snare", "snare", 0.7f },
                            { "Hat", "hat", 0.5f }, { "Open hat", "ohat", 0.45f }, { "Rim", "rim", 0.5f } };
        for (auto& d : drums)
        {
            Instrument in; in.name = d.name; in.gain = d.gain;
            in.loadSource (juce::String ("builtin:") + d.src);
            instruments.push_back (std::move (in));
        }
    }
    instruments[Kick].rootNote += 3;   // lower and a little longer: weight under the bass
    instruments[Clap].rootNote += 1;

    const char* subSound = "wave=0 mix2=0 flt=6 a=.006 d=.2 s=1 r=.04 drive=.2 drvm=3 chorus=0 drift=0 tol=0 width=0 avel=.25";
    instruments.push_back (electroVoice ("Sub", 0.34f, subSound));
    instruments.push_back (electroVoice ("Rolling Bass", 0.3f,
        "wave=2 wave2=3 semi2=-12 mix2=.5 pw2=.5 flt=0 cut=470 res=.36 fenv=.66 fdec=.11 fsus=.06 fkey=.3 fvel=.4 fdrv=.35 a=.0015 d=.13 s=.6 r=.03 drive=.35 chorus=0 drift=.05 tol=0 width=0 avel=.55", 1));
    instruments.push_back (electroVoice ("Electro Growl", 0.24f,
        "wave=2 wave2=3 mix2=.75 fine2=15 uv=3 ud=17 us=.8 flt=0 cut=760 res=.5 fenv=.58 fdec=.17 fsus=.28 fkey=.35 a=.003 d=.2 s=.8 r=.045 glide=.045 drive=.62 drvm=1 fm=.1 fmenv=.45 chorus=.18 drift=.08 width=1.2", 1));
    instruments.push_back (electroVoice ("Saw Stabs", 0.4f,
        "wave=2 mix2=0 uv=7 ud=21 us=.9 flt=2 cut=1900 res=.15 fenv=.45 fdec=.22 fsus=.3 a=.003 d=.25 s=.55 r=.16 chorus=.35 width=1.45"));
    instruments.push_back (electroVoice ("Electro Lead", 0.22f,
        "wave=2 wave2=3 mix2=.75 fine2=11 pw2=.35 uv=5 ud=15 us=.65 flt=0 cut=2500 res=.3 fenv=.45 fdec=.2 fsus=.42 fkey=.55 a=.003 d=.22 s=.78 r=.08 glide=.035 drive=.35 chorus=.22 width=1.2", 1));
    instruments.push_back (electroVoice ("High Lead", 0.14f,
        "wave=3 pw=.24 wave2=2 semi2=12 fine2=8 mix2=.45 uv=3 ud=12 us=1 flt=2 cut=5600 res=.15 fenv=.22 fdec=.2 fsus=.6 a=.003 d=.2 s=.6 r=.12 chorus=.45 width=1.55"));
    instruments.push_back (electroVoice ("Glass Pluck", 0.22f,
        "wave=2 wave2=3 semi2=12 mix2=.4 uv=3 ud=9 us=.7 flt=0 cut=620 res=.32 fenv=.66 fdec=.15 fsus=0 fkey=.4 a=.001 d=.24 s=0 r=.16 chorus=.25 width=1.2"));
    instruments.push_back (electroVoice ("Wide Pad", 0.15f,
        "wave=2 mix2=0 uv=7 ud=22 us=1 flt=2 cut=1900 res=.1 fenv=.14 fatk=1.2 fdec=1.5 fsus=.7 a=.35 d=.8 s=.85 r=.65 chorus=.5 width=1.5"));
    instruments.push_back (electroVoice ("White Noise", 0.38f,
        "lvl1=0 mix2=0 noise=1 nc=0 flt=6 a=.02 d=.5 s=1 r=.08 chorus=.5 width=1.6"));
    instruments.push_back (electroVoice ("Pitch Riser", 0.55f,
        "wave=2 uv=5 ud=30 us=1 flt=0 cut=500 res=.4 fenv=.85 fatk=4 fsus=1 pe=-24 pt=9 a=3.5 d=.5 s=1 r=.08 chorus=.4 width=1.4"));
    {
        Instrument in; in.name = "Impact"; in.gain = 0.65f; in.loadSource ("builtin:impact"); instruments.push_back (std::move (in));
    }
    {
        Instrument in; in.name = "Crash"; in.gain = 0.9f; in.loadSource ("builtin:crash"); instruments.push_back (std::move (in));
    }
    instruments.push_back (electroVoice ("Soft Sub", 0.103f, subSound));   // the same sub, far back: for the breaks, where no kick ducks it

    //==============================================================================  tracks, mixer, effects
    enum { TKick, TClap, TSnare, THat, TOHat, TPerc, TSub, TRoll, TGrowl, TStab, TStab2, TStab3, TStab4, TLead, THigh, TPluck,
           TPad, TPad2, TPad3, TPad4, TNoise, TRiser, TImpact, TCrash };
    const char* names[] = { "Kick", "Clap", "Snare", "Hats", "Open hat", "Perc", "Sub", "Rolling bass", "Growl", "Stabs", "Stabs 2", "Stabs 3", "Stabs 4",
                            "Lead", "High lead", "Pluck", "Pad", "Pad 2", "Pad 3", "Pad 4", "Noise", "Riser", "Impact", "Crash" };
    for (int t = 0; t < numTracks; ++t) tracks[t].name = names[t];
    for (int t : { TStab2, TStab3, TStab4, TPad2, TPad3, TPad4 }) tracks[t].joined = true;
    const int insts[] = { Kick, Clap, Snare, Hat, OHat, Rim, SubB, RollB, Growl, Stab, -1, -1, -1, Lead, High, Pluck, Pad, -1, -1, -1, Noise, Riser, Impact, Crash };
    for (int t = 0; t < numTracks; ++t) if (insts[t] >= 0) tracks[t].inst = insts[t];

    const float vols[] = { 0.71f, 1.25f, 0.65f, 1.02f, 0.86f, 1.2f, 0.43f, 0.56f, 0.66f, 0.68f, 0.68f, 0.68f, 0.68f, 0.53f, 0.66f, 1.1f, 0.62f, 0.62f, 0.62f, 0.62f, 0.58f, 0.8f, 0.85f, 0.8f };
    for (int t = 0; t < numTracks; ++t) tracks[t].vol = vols[t];
    tracks[THat].pan = -0.2f; tracks[TOHat].pan = 0.22f; tracks[TPerc].pan = 0.38f; tracks[TPluck].pan = -0.16f; tracks[THigh].pan = 0.1f;

    auto eq = [this] (int t, float g0, float f0, float g1, float f1, float g2, float f2)
    { tracks[t].eqOn = true; tracks[t].eqGain[0] = g0; tracks[t].eqFreq[0] = f0; tracks[t].eqGain[1] = g1; tracks[t].eqFreq[1] = f1; tracks[t].eqGain[2] = g2; tracks[t].eqFreq[2] = f2; };
    eq (TKick, 0.5f, 70.0f, -3.5f, 330.0f, 2.0f, 4500.0f);
    eq (TClap, -6.0f, 220.0f, 1.0f, 1800.0f, 2.0f, 8000.0f);
    eq (TSnare, -6.0f, 180.0f, 0.0f, 1500.0f, 1.5f, 7000.0f);
    eq (THat, -12.0f, 400.0f, 0.0f, 2000.0f, 3.0f, 9000.0f);
    eq (TOHat, -12.0f, 400.0f, -1.0f, 3000.0f, 2.0f, 9500.0f);
    eq (TSub, 0.0f, 60.0f, -3.0f, 220.0f, -12.0f, 700.0f);
    eq (TRoll, -7.0f, 95.0f, 2.5f, 900.0f, 3.0f, 3200.0f);
    eq (TLead, -8.0f, 260.0f, 1.5f, 2600.0f, 1.5f, 8500.0f);
    eq (THigh, -12.0f, 500.0f, 0.0f, 2500.0f, 2.0f, 9000.0f);
    eq (TPluck, -8.0f, 300.0f, 0.0f, 1500.0f, 2.0f, 7000.0f);

    auto slot = [this] (int t, int s, int type, std::initializer_list<float> p)
    { EffectSlot& e = t < 0 ? masterFx[s] : tracks[t].fx[s]; resetSlot (e, type); int i = 0; for (float v : p) e.p[i++] = v; };
    // effect types: 1 filter {type, cutoff, reso}, 2 delay {beats, feedback, mix, pingpong}, 3 reverb {size, damping, mix, width},
    // 4 chorus {rate, depth, delay, feedback, mix}, 5 distort {drive, tone, mix, level}, 6 compress {thresh, ratio, attack, release, makeup}, 8 limiter {gain, ceiling, release}
    slot (TRoll, 0, 5, { 0.34f, 7500.0f, 0.6f, 0.75f });
    slot (TRoll, 1, 1, { 0.0f, 9000.0f, 0.9f });                      // the low-pass that opens through the intro (automated)
    slot (TGrowl, 0, 1, { 1.0f, 170.0f, 0.8f });                      // high-pass: the low end belongs to the sub and the roll
    slot (TGrowl, 1, 5, { 0.4f, 6500.0f, 0.6f, 0.7f });
    slot (TGrowl, 2, 6, { -18.0f, 3.5f, 5.0f, 100.0f, 2.0f });
    slot (TStab, 0, 1, { 1.0f, 240.0f, 0.7f });
    slot (TLead, 0, 5, { 0.18f, 9000.0f, 0.5f, 0.85f });
    slot (TLead, 1, 2, { 0.75f, 0.32f, 0.16f, 1.0f });
    slot (TLead, 2, 6, { -18.0f, 2.5f, 8.0f, 110.0f, 2.0f });
    slot (THigh, 0, 2, { 0.75f, 0.35f, 0.2f, 1.0f });
    slot (TPluck, 0, 1, { 0.0f, 12000.0f, 0.7f });
    slot (TPluck, 1, 2, { 0.75f, 0.45f, 0.28f, 1.0f });
    slot (TPad, 0, 1, { 0.0f, 3200.0f, 0.8f });
    slot (TPad, 1, 4, { 0.22f, 5.0f, 18.0f, 0.0f, 0.45f });
    slot (TNoise, 0, 1, { 2.0f, 1200.0f, 1.4f });                     // band-pass: swept for risers and falls
    slot (TRiser, 0, 1, { 1.0f, 300.0f, 0.8f });

    slot (-1, 0, 1, { 1.0f, 20.0f, 0.7f });                           // high-pass, swept in the builds
    slot (-1, 1, 6, { -12.0f, 2.0f, 30.0f, 140.0f, 2.0f });           // glue
    slot (-1, 2, 8, { 5.0f, -0.9f, 90.0f });                          // limiter

    racks[0].name = "Hall"; racks[0].level = 0.85f;
    resetSlot (racks[0].fx[0], 1); racks[0].fx[0].p[0] = 1.0f; racks[0].fx[0].p[1] = 350.0f; racks[0].fx[0].p[2] = 0.7f;
    resetSlot (racks[0].fx[1], 3); racks[0].fx[1].p[0] = 0.86f; racks[0].fx[1].p[1] = 0.5f; racks[0].fx[1].p[2] = 1.0f; racks[0].fx[1].p[3] = 1.0f;
    racks[1].name = "Echo"; racks[1].level = 0.65f;
    resetSlot (racks[1].fx[0], 1); racks[1].fx[0].p[0] = 1.0f; racks[1].fx[0].p[1] = 500.0f; racks[1].fx[0].p[2] = 0.7f;
    resetSlot (racks[1].fx[1], 2); racks[1].fx[1].p[0] = 0.75f; racks[1].fx[1].p[1] = 0.45f; racks[1].fx[1].p[2] = 1.0f; racks[1].fx[1].p[3] = 1.0f;
    tracks[TClap].send[0] = 0.2f; tracks[TSnare].send[0] = 0.18f; tracks[TStab].send[0] = 0.2f; tracks[TLead].send[0] = 0.16f; tracks[THigh].send[0] = 0.25f;
    tracks[TPluck].send[0] = 0.25f; tracks[TPluck].send[1] = 0.2f; tracks[TPad].send[0] = 0.4f; tracks[TPerc].send[1] = 0.18f; tracks[TRiser].send[0] = 0.25f;
    tracks[TCrash].send[0] = 0.15f;

    // sidechain: every kick ducks the low end hard and the rest a little (the pumping that makes the bass roll)
    mods.clear();
    auto duck = [this] (int dst, float amount, float release)
    { ModRoute m; m.srcKind = 0; m.src = TKick; m.dstTrack = dst; m.param = 0; m.amount = amount; m.release = release; m.mode = 1; m.threshold = 0.7f; mods.push_back (m); };   // (only the hit of the kick: its low tail must not set the pump off again)
    duck (TSub, -0.92f, 0.2f); duck (TRoll, -0.82f, 0.22f); duck (TGrowl, -0.65f, 0.2f); duck (TStab, -0.6f, 0.26f);
    duck (TPad, -0.7f, 0.3f); duck (TLead, -0.3f, 0.18f); duck (THigh, -0.35f, 0.2f); duck (TPluck, -0.35f, 0.2f); duck (TNoise, -0.4f, 0.22f);

    //==============================================================================  the music
    const auto nc = [] (float hz) { return valueToNorm (effectDef (1).params[1], hz); };   // filter cutoff -> 0..1
    const auto vn = [] (float v) { return valueToNorm (volumeDef(), v); };                // track volume -> 0..1

    // the main loop: Fm | Fm | Db | Eb (a bar each); the breakdown: Fm | Db | Ab | Eb (two bars each)
    static const int dRoll[4] = { 41, 41, 37, 39 }, dSub[4] = { 29, 29, 37, 39 };
    static const int dChord[4][4] = { { 56, 60, 65, 68 }, { 56, 60, 65, 68 }, { 56, 61, 65, 68 }, { 55, 58, 63, 67 } };
    static const int dRootPc[4] = { 5, 5, 1, 3 }, dType[4] = { 1, 1, 0, 0 };
    static const int bRoll[4] = { 41, 37, 44, 39 }, bSub[4] = { 29, 37, 32, 39 };
    static const int bChord[4][4] = { { 53, 56, 60, 65 }, { 49, 53, 56, 61 }, { 51, 56, 60, 63 }, { 51, 55, 58, 63 } };
    static const int bRootPc[4] = { 5, 1, 8, 3 }, bType[4] = { 1, 0, 0, 0 };

    struct Mn { int row, note, len, vol; };
    // the hook, four bars (it comes twice in a section; the second time it climbs)
    static const Mn hookA[] = { { 0, 77, 2, 0x7c }, { 3, 77, 2, 0x6c }, { 6, 80, 3, 0x76 }, { 10, 77, 1, 0x6c }, { 12, 75, 2, 0x70 }, { 14, 72, 1, 0x66 },
                                { 16, 77, 2, 0x7c }, { 19, 77, 2, 0x6c }, { 22, 84, 3, 0x7c }, { 26, 82, 2, 0x70 }, { 28, 80, 3, 0x72 },
                                { 32, 77, 2, 0x7c }, { 35, 77, 2, 0x6c }, { 38, 80, 3, 0x76 }, { 42, 77, 1, 0x6c }, { 44, 80, 2, 0x70 }, { 46, 82, 2, 0x74 },
                                { 48, 79, 2, 0x7c }, { 51, 79, 2, 0x6c }, { 54, 82, 2, 0x76 }, { 56, 84, 3, 0x7c }, { 59, 82, 2, 0x70 }, { 62, 79, 2, 0x6c } };
    static const Mn hookB[] = { { 0, 89, 2, 0x7c }, { 3, 89, 2, 0x6a }, { 6, 87, 3, 0x76 }, { 10, 84, 1, 0x6c }, { 12, 82, 2, 0x70 }, { 14, 80, 1, 0x66 },
                                { 16, 84, 2, 0x7c }, { 19, 84, 2, 0x6a }, { 22, 87, 3, 0x7a }, { 26, 84, 2, 0x70 }, { 28, 80, 3, 0x72 },
                                { 32, 85, 2, 0x7c }, { 35, 85, 2, 0x6a }, { 38, 84, 3, 0x76 }, { 42, 80, 1, 0x6c }, { 44, 77, 2, 0x70 }, { 46, 80, 2, 0x74 },
                                { 48, 82, 2, 0x7c }, { 51, 82, 2, 0x6a }, { 54, 84, 2, 0x76 }, { 56, 87, 2, 0x7c }, { 58, 86, 1, 0x60 }, { 59, 87, 4, 0x7c } };
    // the breakdown tune, eight bars
    static const Mn tune[] = { { 0, 72, 6, 0x60 }, { 6, 75, 2, 0x58 }, { 8, 77, 14, 0x68 }, { 24, 75, 6, 0x5c }, { 30, 72, 2, 0x50 },
                               { 32, 73, 6, 0x60 }, { 38, 75, 2, 0x58 }, { 40, 77, 14, 0x68 }, { 56, 80, 6, 0x60 }, { 62, 77, 2, 0x52 },
                               { 64, 75, 6, 0x62 }, { 70, 80, 2, 0x5c }, { 72, 84, 14, 0x70 }, { 88, 82, 4, 0x62 }, { 92, 80, 4, 0x5c },
                               { 96, 79, 6, 0x66 }, { 102, 80, 2, 0x5c }, { 104, 82, 12, 0x70 }, { 116, 84, 6, 0x68 }, { 122, 87, 6, 0x6c } };
    // the growl answers the hook in the second and fourth bar of every four
    static const Mn growlA[] = { { 18, 53, 1, 0x70 }, { 21, 53, 1, 0x60 }, { 24, 56, 2, 0x78 }, { 27, 51, 1, 0x64 }, { 30, 53, 2, 0x70 },
                                 { 50, 51, 1, 0x70 }, { 53, 51, 1, 0x60 }, { 56, 55, 2, 0x78 }, { 59, 58, 1, 0x68 }, { 61, 63, 2, 0x74 } };
    static const Mn growlB[] = { { 2, 53, 1, 0x66 }, { 10, 65, 1, 0x58 }, { 18, 53, 1, 0x70 }, { 22, 60, 2, 0x70 }, { 26, 56, 1, 0x6c }, { 30, 51, 2, 0x70 },
                                 { 34, 49, 1, 0x66 }, { 42, 61, 1, 0x58 }, { 50, 51, 1, 0x70 }, { 53, 63, 1, 0x64 }, { 56, 58, 1, 0x70 }, { 58, 55, 1, 0x70 },
                                 { 60, 51, 1, 0x74 }, { 62, 63, 2, 0x78 } };

    struct Sec
    {
        const char* name = "";
        bool brk = false;                                    // the breakdown chords
        unsigned kick = 0, clap = 0, hat = 0, ohat = 0, perc = 0, sub = 0, roll = 0, growl = 0, stab = 0, pad = 0, pluck = 0;   // one bit per bar (8 bars)
        int lead = 0, high = 0;                              // lead: 1 hook, 2 hook then climbing hook, 3 breakdown tune, 4 hook teaser; high: 1 doubles the lead an octave up
        int growlPart = 0;                                   // 1 or 2
        bool build = false, impact = false, fill = false, fadeOut = false;
        float rollFrom = 9000, rollTo = 9000;                // the roll's low-pass over the section
        float level = 0;                                     // the level of this section (0 = full): the way up to a drop stays a little under it
    };

    const float noiseFader = tracks[TNoise].vol, riserFader = tracks[TRiser].vol, fullMaster = masterVol;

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
        auto off = [&p] (int row, int tr) { if (row >= 0 && row < p.numRows && p.at (row, tr).note == Cell {}.note) p.at (row, tr).note = kNoteOff; };

        for (int bar = 0; bar < 8; ++bar)
            p.chords.push_back ({ bar * 16, o.brk ? bRootPc[bar / 2] : dRootPc[bar % 4], o.brk ? bType[bar / 2] : dType[bar % 4], -1 });

        for (int bar = 0; bar < 8; ++bar)
        {
            const int b = bar * 16;
            const auto has = [bar] (unsigned m) { return ((m >> bar) & 1u) != 0; };
            const int ci = o.brk ? bar / 2 : bar % 4;
            const int rr = o.brk ? bRoll[ci] : dRoll[ci], sr = o.brk ? bSub[ci] : dSub[ci];
            const int* ch = o.brk ? bChord[ci] : dChord[ci];
            const bool lastBar = bar == 7;
            const bool stopBeat = o.build && lastBar;   // the last beat of a build is silent but for the roll-in

            // ---- drums
            if (has (o.kick))
                for (int k = 0; k < 4; ++k)
                    if (! (stopBeat && k >= 2)) put (b + k * 4, TKick, 60, Kick, k == 0 ? 0x80 : 0x7a);
            if (has (o.clap) && ! stopBeat)
                for (int r : { 4, 12 }) put (b + r, TClap, 60, Clap, 0x78);
            if (has (o.clap) && bar % 4 == 3 && ! o.build) put (b + 15, TClap, 60, Clap, 0x38, 0, 0, 70);
            if (has (o.hat) && ! stopBeat)
                for (int s = 0; s < 16; ++s)
                {
                    if (has (o.ohat) && s % 4 == 2) continue;
                    const int v = s % 4 == 2 ? 0x66 : s % 2 == 0 ? 0x34 : s % 4 == 1 ? 0x28 : 0x42;
                    put (b + s, THat, 60, Hat, v, s % 4 == 0 ? 'Q' : 0, s % 4 == 0 ? 0x90 : 0, s % 2 == 1 ? 88 : 100);
                }
            if (has (o.ohat) && ! stopBeat)
                for (int k = 0; k < 4; ++k) put (b + k * 4 + 2, TOHat, 60, OHat, 0x64 + (k % 2) * 8);
            if (has (o.perc) && ! stopBeat)
            {
                put (b + 3, TPerc, 60, Rim, 0x44);
                put (b + 7, TPerc, 60, Rim, 0x30, 0, 0, 60);
                put (b + 9, TPerc, 60, Rim, 0x48);
                put (b + 14, TPerc, 60, Rim, 0x38, 0, 0, 75);
            }
            if (o.fill && lastBar)
            {
                int i = 0;
                for (int s : { 10, 11, 13, 14, 15 }) put (b + s, TSnare, 60, Snare, 0x48 + 0x0c * i++);
            }
            if (o.build)   // the snare roll: quarters, then eighths, sixteenths, and thirty-seconds into the gap
            {
                const int step = bar < 2 ? 0 : bar < 4 ? 4 : bar < 6 ? 2 : 1;
                if (step > 0)
                    for (int s = 0; s < 16; s += step)
                    {
                        if (lastBar && s >= 14) break;
                        const int v = juce::jmin (0x7a, 0x24 + (b + s) * 2 / 3);
                        put (b + s, TSnare, 60, Snare, v, lastBar && s >= 8 ? 'E' : 0, lastBar && s >= 8 ? 0x93 : 0);
                    }
            }

            // ---- the low end: kick on the beat, bass on the three 16ths after it
            if (has (o.roll))
                for (int k = 0; k < 4; ++k)
                {
                    if (stopBeat && k >= 2) { off (b + k * 4, TRoll); continue; }
                    const int at = b + k * 4;
                    int n1 = rr, n2 = rr, n3 = rr;
                    if (k == 3) n2 = rr + 12;                                              // an octave jump in the last beat of the bar
                    if (bar % 2 == 1 && k == 3) { n2 = rr + 10; n3 = rr + 12; }
                    if (bar % 4 == 3 && k == 2) n3 = rr + 7;
                    if (bar == 7 && k == 3) { n1 = rr + 3; n2 = rr + 7; n3 = rr + 10; }       // a run up into the next section
                    put (at, TRoll, kNoteOff, kNone);
                    put (at + 1, TRoll, n1, RollB, 0x4e);
                    put (at + 2, TRoll, n2, RollB, 0x6c);
                    put (at + 3, TRoll, n3, RollB, 0x7e);
                }
            if (has (o.sub))
                for (int k = 0; k < 4; ++k)
                {
                    put (b + k * 4, TSub, kNoteOff, kNone);
                    if (! (stopBeat && k >= 2)) put (b + k * 4 + 1, TSub, sr, SubB, 0x74);
                }

            if (o.brk && ! o.build && o.sub == 0 && bar % 2 == 0)   // the breaks: one long, soft sub note under every chord
                put (b, TSub, sr, SoftSub, 0x40);

            // ---- chords
            if (has (o.stab) && ! stopBeat)
                for (int s : { 2, 6, 11, 14 })
                {
                    if (s == 11 && bar % 2 == 0) continue;
                    for (int c = 0; c < 4; ++c) { put (b + s, TStab + c, ch[c], Stab, s == 2 ? 0x70 : 0x5c); put (b + s + 1, TStab + c, kNoteOff, kNone, kNone, 0, 0); }
                }
            if (has (o.pad))
            {
                const bool start = o.brk ? bar % 2 == 0 : true;
                if (start)
                    for (int c = 0; c < 4; ++c) put (b, TPad + c, ch[c], Pad, c == 3 ? 0x58 : 0x66);
            }
            else if (bar > 0 && (o.pad & (1u << (bar - 1))) != 0)
                for (int c = 0; c < 4; ++c) put (b, TPad + c, kNoteOff, kNone);

            if (has (o.pluck) && ! stopBeat)
            {
                static const int seq[8] = { 0, 2, 1, 3, 2, 0, 3, 1 };
                for (int s = 0; s < 16; ++s)
                {
                    if (! o.brk && ! (s % 4 == 3 || s % 8 == 6)) continue;           // in the drops only a few answering notes
                    const int idx = seq[s % 8];
                    put (b + s, TPluck, ch[idx] + 12, Pluck, s % 4 == 0 ? 0x64 : 0x40 + (s % 3) * 8);
                }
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
        if (o.lead == 1 || o.lead == 2)
        {
            play (hookA, std::size (hookA), 0, TLead, Lead, 0, 1.0f);
            if (o.lead == 1) play (hookA, std::size (hookA), 64, TLead, Lead, 0, 1.0f);
            else play (hookB, std::size (hookB), 64, TLead, Lead, -12, 1.0f);
        }
        if (o.lead == 3) play (tune, std::size (tune), 0, TLead, Lead, 0, 0.4f);
        if (o.lead == 4)   // the build: the hook's first bar, again and again, higher at the end
            for (int bar = 4; bar < 7; ++bar)
                for (size_t i = 0; i < 6; ++i)
                {
                    put (bar * 16 + hookA[i].row, TLead, hookA[i].note + (bar == 6 ? 12 : 0), Lead, 0x38 + (bar - 4) * 0x14);
                    off (bar * 16 + hookA[i].row + hookA[i].len, TLead);
                }
        if (o.high == 1)
        {
            play (hookA, std::size (hookA), 0, THigh, High, 12, 0.8f);
            play (hookB, std::size (hookB), 64, THigh, High, 0, 0.85f);
        }
        if (o.growlPart > 0)
        {
            const Mn* g = o.growlPart == 1 ? growlA : growlB;
            const size_t n = o.growlPart == 1 ? std::size (growlA) : std::size (growlB);
            play (g, n, 0, TGrowl, Growl, 0, 1.0f);
            play (g, n, 64, TGrowl, Growl, 0, 1.0f);
        }

        // ---- the turns: crash, impact and a falling noise on the first beat of a drop; noise and a rising tone through a build
        if (o.impact)
        {
            put (0, TImpact, 60, Impact, 0x7c); put (0, TCrash, 60, Crash, 0x74);
            put (0, TNoise, 60, Noise, 0x53); put (30, TNoise, kNoteOff, kNone);
        }
        if (o.build)
        {
            put (0, TNoise, 60, Noise, 0x70); put (124, TNoise, kNoteOff, kNone);
            put (64, TRiser, 53, Riser, 0x70); put (124, TRiser, kNoteOff, kNone);
        }

        // ---- the notes that are still held stop where their part stops
        for (int bar = 0; bar < 8; ++bar)
        {
            if (((o.roll >> bar) & 1u) == 0) off (bar * 16, TRoll);
            if (((o.sub >> bar) & 1u) == 0 && ! (o.brk && ! o.build)) off (bar * 16, TSub);
        }
        if (o.lead == 0) off (0, TLead);
        if (o.high == 0) off (0, THigh);
        if (o.growlPart == 0) off (0, TGrowl);
        if ((o.pad & 1u) == 0) for (int c = 0; c < 4; ++c) off (0, TPad + c);
        if (! o.impact && ! o.build) { off (0, TNoise); off (0, TRiser); }

        // ---- automation
        auto lane = [&p] (int track, int param, std::initializer_list<std::pair<float, float>> pts)
        {
            AutoLane l; l.track = track; l.param = param;
            for (auto& q : pts) l.points.push_back ({ q.first, q.second, 0.0f });
            p.lanes.push_back (std::move (l));
        };
        if (o.roll != 0) lane (TRoll, fxParamId (1, 1), { { 0, nc (o.rollFrom) }, { 128, nc (o.rollTo) } });
        if (o.build)
        {
            lane (-1, fxParamId (0, 1), { { 0, nc (20) }, { 64, nc (90) }, { 112, nc (420) }, { 123, nc (900) } });   // the floor drops away
            lane (TNoise, fxParamId (0, 1), { { 0, nc (350) }, { 96, nc (3200) }, { 124, nc (11000) } });
            lane (TRiser, fxParamId (0, 1), { { 64, nc (200) }, { 124, nc (2500) } });
        }
        if (o.impact) lane (TNoise, fxParamId (0, 1), { { 0, nc (9000) }, { 30, nc (400) }, { 128, nc (400) } });
        if (o.brk && ! o.build)
        {
            lane (TPad, fxParamId (0, 1), { { 0, nc (900) }, { 64, nc (2600) }, { 128, nc (6000) } });
            lane (TPluck, fxParamId (0, 1), { { 0, nc (1200) }, { 96, nc (9000) }, { 128, nc (14000) } });
        }

        // ---- loudness moves are written into the cells, never as volume lanes: a volume lane takes over its fader, and every fader of this song
        // (the master too) has to stay in the hands of whoever opens it
        auto command = [&p] (int row, int tr, char fx, int v) { auto& c = p.at (row, tr); c.fx = fx; c.fxVal = juce::jlimit (0, 0x40, v); };
        // a swell: C commands that follow a line of track levels (drawn like a volume lane), for a note of velocity 0x70 on a fader at 'fader'
        auto swell = [&] (int track, float fader, std::initializer_list<std::pair<int, float>> pts)
        {
            for (auto a = pts.begin(), b = a + 1; b != pts.end(); ++a, ++b)
                for (int r = a->first; r <= b->first; ++r)
                {
                    const float k = (float) (r - a->first) / (float) (b->first - a->first);
                    const float level = normToValue (volumeDef(), vn (a->second) + (vn (b->second) - vn (a->second)) * k);
                    if (p.at (r, track).note != kNoteOff) command (r, track, 'C', juce::roundToInt (56.0f * level / fader));
                }
        };
        if (o.build)
        {
            swell (TNoise, noiseFader, { { 0, 0.05f }, { 96, 0.36f }, { 124, 0.58f } });
            swell (TRiser, riserFader, { { 64, 0.05f }, { 124, 0.8f } });
        }
        // the level of the section: the global volume command G (it works on top of the master fader), in the first row of the kick track
        const auto global = [fullMaster] (float level) { return juce::roundToInt (64.0f * level / fullMaster); };
        command (0, TKick, 'G', o.fadeOut ? global (0.84f) : o.level > 0 ? global (o.level) : 0x40);
        if (o.fadeOut)
            for (int r = 64; r < 128; ++r)
                command (r, TKick, 'G', global (normToValue (volumeDef(), vn (0.84f) + (vn (0.0f) - vn (0.84f)) * (float) (r - 64) / 63.0f)));
        return p;
    };

    patterns.clear();
    { Sec s; s.name = "Intro"; s.kick = 0xff; s.hat = 0xfc; s.perc = 0xf0; s.roll = 0xf0; s.sub = 0; s.rollFrom = 180; s.rollTo = 620; s.level = 0.82f; patterns.push_back (make (s)); }
    { Sec s; s.name = "Roll in"; s.kick = 0xff; s.clap = 0xff; s.hat = 0xff; s.ohat = 0xf0; s.perc = 0xff; s.roll = 0xff; s.sub = 0xff; s.rollFrom = 600; s.rollTo = 3200; s.level = 0.85f; patterns.push_back (make (s)); }
    { Sec s; s.name = "Groove"; s.kick = 0xff; s.clap = 0xff; s.hat = 0xff; s.ohat = 0xff; s.perc = 0xff; s.roll = 0xff; s.sub = 0xff; s.stab = 0xf0; s.pluck = 0xff;
      s.growlPart = 1; s.impact = true; s.rollFrom = 3200; s.rollTo = 7000; s.level = 0.87f; patterns.push_back (make (s)); }
    { Sec s; s.name = "Break"; s.brk = true; s.pad = 0xff; s.pluck = 0xff; s.perc = 0xc0; patterns.push_back (make (s)); }
    { Sec s; s.name = "Build"; s.kick = 0xff; s.hat = 0xf0; s.roll = 0xf0; s.pad = 0x0f; s.pluck = 0x0f; s.lead = 4; s.build = true; s.rollFrom = 300; s.rollTo = 6000; patterns.push_back (make (s)); }
    { Sec s; s.name = "Drop 1"; s.kick = 0xff; s.clap = 0xff; s.hat = 0xff; s.ohat = 0xff; s.roll = 0xff; s.sub = 0xff; s.lead = 1; s.growlPart = 1; s.impact = true;
      s.rollFrom = 8000; s.rollTo = 11000; patterns.push_back (make (s)); }
    { Sec s; s.name = "Drop 1 b"; s.kick = 0xff; s.clap = 0xff; s.hat = 0xff; s.ohat = 0xff; s.perc = 0xff; s.roll = 0xff; s.sub = 0xff; s.stab = 0xff; s.lead = 2; s.growlPart = 2;
      s.fill = true; s.rollFrom = 11000; s.rollTo = 9000; patterns.push_back (make (s)); }
    { Sec s; s.name = "Breakdown"; s.brk = true; s.pad = 0xff; s.pluck = 0xf0; s.lead = 3; patterns.push_back (make (s)); }
    { Sec s; s.name = "Build 2"; s.kick = 0xff; s.clap = 0x0f; s.hat = 0xff; s.roll = 0xf0; s.pad = 0xff; s.pluck = 0xff; s.lead = 4; s.build = true; s.rollFrom = 250; s.rollTo = 8000; patterns.push_back (make (s)); }
    { Sec s; s.name = "Drop 2"; s.kick = 0xff; s.clap = 0xff; s.hat = 0xff; s.ohat = 0xff; s.perc = 0xff; s.roll = 0xff; s.sub = 0xff; s.stab = 0xff; s.lead = 1; s.high = 1; s.growlPart = 1;
      s.impact = true; s.rollFrom = 9000; s.rollTo = 12000; patterns.push_back (make (s)); }
    { Sec s; s.name = "Drop 2 b"; s.kick = 0xff; s.clap = 0xff; s.hat = 0xff; s.ohat = 0xff; s.perc = 0xff; s.roll = 0xff; s.sub = 0xff; s.stab = 0xff; s.pluck = 0xff; s.lead = 2; s.high = 1; s.growlPart = 2;
      s.fill = true; s.rollFrom = 12000; s.rollTo = 12000; patterns.push_back (make (s)); }
    { Sec s; s.name = "Roll out"; s.kick = 0xff; s.clap = 0xff; s.hat = 0xff; s.ohat = 0x0f; s.perc = 0xff; s.roll = 0xff; s.sub = 0xff; s.growlPart = 1; s.impact = true;
      s.rollFrom = 8000; s.rollTo = 1500; s.level = 0.9f; patterns.push_back (make (s)); }
    { Sec s; s.name = "Outro"; s.kick = 0xff; s.hat = 0x3f; s.perc = 0x0f; s.roll = 0x0f; s.rollFrom = 1500; s.rollTo = 160; s.fadeOut = true; patterns.push_back (make (s)); }
    order = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 };
}
