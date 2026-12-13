// Included from Song.cpp: Song::initHalfPastTwoDemo, "Half Past Two": a 122 BPM melodic house track in A minor (about 85 seconds).
// It shows most of the tracker: layered synths (unison, filters, LFO, pitch envelope), built-in drums, a looped single-cycle sample, a
// sliced drum kit, joined note columns for chords, the chord track, sidechain pumping and LFOs in the modulation matrix, two aux racks,
// insert effects, per-track EQ, automation lanes, probability / conditional triggers and the effect commands (Q cut, 8 pan, ED delay, E9 retrigger, 0 arpeggio, 2 slide).
void Song::initHalfPastTwoDemo()
{
    initEmpty();
    title = "Half Past Two";
    bpm = 122.0f; lpb = 4; ticks = 6; numTracks = 19;
    masterVol = 0.8f;   // the level of the loudest part (the outro); the other patterns turn it down with a G command, so the fader stays free
    instruments.clear();

    enum { Kick, Snare, Clap, Hat, OHat, Rim, SubB, Reese, Saws, Pluck, Lead, Pad, Riser, Impact, Chop, Glass };

    //==============================================================================  instruments
    {
        struct D { const char* name; const char* src; float gain; };
        const D drums[] = { { "Kick", "kick", 0.95f }, { "Snare", "snare", 0.7f }, { "Clap", "clap", 0.75f },
                            { "Hat", "hat", 0.5f }, { "Open hat", "ohat", 0.42f }, { "Rim", "rim", 0.55f } };
        for (auto& d : drums)
        {
            Instrument in; in.name = d.name; in.gain = d.gain;
            in.loadSource (juce::String ("builtin:") + d.src);
            instruments.push_back (std::move (in));
        }
    }
    instruments.push_back (demoVoice ("Dub Sub", "Sub", H_SUB));
    instruments.push_back (demoVoice ("Fat Saw Bass", "Low Saw", H_REESE));
    instruments.push_back (demoVoice ("Vintage Poly", "Wide Saws", H_SAWS));
    instruments.push_back (demoVoice ("Sequential Pluck", "Pluck", H_PLUCK));
    instruments.push_back (demoVoice ("Soft Lead", "Lead", H_LEAD));
    instruments.push_back (demoVoice ("Jupiter Strings", "Pad", H_PAD));
    instruments.push_back (demoVoice ("Riser", "Sweep", H_RISER));
    {
        Instrument i; i.name = "Boom"; i.wave = Instrument::Sine; i.attack = 0.001f; i.decay = 1.2f; i.sustain = 0.0f; i.release = 0.3f; i.gain = 0.6f;
        i.pitchEnv = 36.0f; i.pitchTime = 0.5f; i.noiseLevel = 0.15f;
        instruments.push_back (i);
    }
    {   // a sliced drum kit: kick | snare | hat | clap | rim | open hat in one sample, slice i plays on note 60 + i
        const char* parts[] = { "kick", "snare", "hat", "clap", "rim", "ohat" };
        std::vector<Instrument> src;
        int total = 0;
        for (auto* p : parts) { Instrument t; t.loadSource (juce::String ("builtin:") + p); total += t.sample.getNumSamples(); src.push_back (std::move (t)); }
        Instrument k; k.name = "Chop kit"; k.type = Instrument::Sampler; k.rootNote = 60; k.gain = 0.7f;
        k.attack = 0.0f; k.sustain = 1.0f; k.release = 0.02f;
        k.sampleRate = src[0].sampleRate;
        k.sample.setSize (2, total);
        k.sample.clear();
        int pos = 0;
        for (auto& t : src)
        {
            k.slices.push_back (pos);
            for (int c = 0; c < 2; ++c)
                k.sample.copyFrom (c, pos, t.sample, juce::jmin (c, t.sample.getNumChannels() - 1), 0, t.sample.getNumSamples());
            pos += t.sample.getNumSamples();
        }
        instruments.push_back (std::move (k));
    }
    instruments.push_back (demoVoice ("Glass Keys", "Bell loop", H_GLASS));

    instruments[Kick].rootNote += 3; instruments[Snare].rootNote += 2;   // a deeper kick and a fuller snare

    //==============================================================================  tracks, mixer, effects
    enum { TKick, TSnare, TClap, THat, TOHat, TPerc, TSub, TBass, TChord, TChord2, TChord3, TChord4, TPluck, TLead, TPad, TPad2, TPad3, TPad4, TFx };
    const char* names[] = { "Kick", "Snare", "Clap", "Hats", "Open hat", "Perc", "Sub", "Bass", "Chords", "Chords 2", "Chords 3", "Chords 4",
                            "Pluck", "Lead", "Pad", "Pad 2", "Pad 3", "Pad 4", "FX" };
    for (int t = 0; t < numTracks; ++t) tracks[t].name = names[t];
    for (int t : { TChord2, TChord3, TChord4, TPad2, TPad3, TPad4 }) tracks[t].joined = true;   // extra note columns: 4-note chords
    tracks[TKick].inst = Kick; tracks[TSnare].inst = Snare; tracks[TClap].inst = Clap; tracks[THat].inst = Hat; tracks[TOHat].inst = OHat;
    tracks[TPerc].inst = Rim; tracks[TSub].inst = SubB; tracks[TBass].inst = Reese; tracks[TChord].inst = Saws; tracks[TPluck].inst = Pluck;
    tracks[TLead].inst = Lead; tracks[TPad].inst = Pad; tracks[TFx].inst = Riser;

    tracks[TKick].vol = 0.8f; tracks[TSnare].vol = 0.6f; tracks[TClap].vol = 0.7f; tracks[THat].vol = 0.7f; tracks[TOHat].vol = 0.65f;
    tracks[TPerc].vol = 0.6f; tracks[TSub].vol = 0.5f; tracks[TBass].vol = 0.5f; tracks[TChord].vol = 0.5f; tracks[TPluck].vol = 0.6f;
    tracks[TLead].vol = 0.6f; tracks[TPad].vol = 0.45f; tracks[TFx].vol = 0.6f;
    tracks[THat].pan = -0.25f; tracks[TOHat].pan = 0.3f; tracks[TPerc].pan = 0.35f; tracks[TPluck].pan = -0.2f; tracks[TLead].pan = 0.1f;

    // per-track EQ
    auto eq = [this] (int t, float g0, float f0, float g1, float f1, float g2, float f2)
    { tracks[t].eqOn = true; tracks[t].eqGain[0] = g0; tracks[t].eqFreq[0] = f0; tracks[t].eqGain[1] = g1; tracks[t].eqFreq[1] = f1; tracks[t].eqGain[2] = g2; tracks[t].eqFreq[2] = f2; };
    eq (TKick, 2.0f, 70.0f, -2.0f, 320.0f, 0.0f, 6000.0f);
    eq (THat, -10.0f, 300.0f, 0.0f, 1000.0f, 2.0f, 8000.0f);
    eq (TChord, -5.0f, 180.0f, 0.0f, 1000.0f, 1.5f, 7000.0f);
    eq (TLead, -4.0f, 200.0f, 2.0f, 3000.0f, 1.5f, 9000.0f);

    resetSlot (tracks[TBass].fx[0], 5); tracks[TBass].fx[0].p[0] = 0.3f; tracks[TBass].fx[0].p[1] = 3500.0f; tracks[TBass].fx[0].p[2] = 0.45f; tracks[TBass].fx[0].p[3] = 0.9f;
    resetSlot (tracks[TBass].fx[1], 1); tracks[TBass].fx[1].p[0] = 0.0f; tracks[TBass].fx[1].p[1] = 800.0f; tracks[TBass].fx[1].p[2] = 2.2f;
    resetSlot (tracks[TBass].fx[2], 6); tracks[TBass].fx[2].p[0] = -14.0f; tracks[TBass].fx[2].p[1] = 4.0f; tracks[TBass].fx[2].p[2] = 5.0f; tracks[TBass].fx[2].p[3] = 90.0f; tracks[TBass].fx[2].p[4] = 3.0f;
    resetSlot (tracks[TChord].fx[0], 4); tracks[TChord].fx[0].p[0] = 0.35f; tracks[TChord].fx[0].p[1] = 4.0f; tracks[TChord].fx[0].p[2] = 14.0f; tracks[TChord].fx[0].p[4] = 0.35f;
    resetSlot (tracks[TChord].fx[1], 1); tracks[TChord].fx[1].p[0] = 0.0f; tracks[TChord].fx[1].p[1] = 2600.0f; tracks[TChord].fx[1].p[2] = 0.9f;
    resetSlot (tracks[TPluck].fx[0], 2); tracks[TPluck].fx[0].p[0] = 0.75f; tracks[TPluck].fx[0].p[1] = 0.42f; tracks[TPluck].fx[0].p[2] = 0.28f; tracks[TPluck].fx[0].p[3] = 1.0f;
    resetSlot (tracks[TLead].fx[0], 5); tracks[TLead].fx[0].p[0] = 0.22f; tracks[TLead].fx[0].p[1] = 6500.0f; tracks[TLead].fx[0].p[2] = 0.3f; tracks[TLead].fx[0].p[3] = 0.85f;
    resetSlot (tracks[TLead].fx[1], 4); tracks[TLead].fx[1].p[0] = 0.5f; tracks[TLead].fx[1].p[1] = 3.0f; tracks[TLead].fx[1].p[2] = 11.0f; tracks[TLead].fx[1].p[4] = 0.3f;
    resetSlot (tracks[TPad].fx[0], 1); tracks[TPad].fx[0].p[0] = 0.0f; tracks[TPad].fx[0].p[1] = 2800.0f; tracks[TPad].fx[0].p[2] = 0.8f;
    resetSlot (tracks[TPad].fx[1], 4); tracks[TPad].fx[1].p[0] = 0.22f; tracks[TPad].fx[1].p[1] = 6.0f; tracks[TPad].fx[1].p[2] = 18.0f; tracks[TPad].fx[1].p[4] = 0.5f;
    resetSlot (tracks[TFx].fx[0], 1); tracks[TFx].fx[0].p[0] = 2.0f; tracks[TFx].fx[0].p[1] = 300.0f; tracks[TFx].fx[0].p[2] = 3.0f;
    resetSlot (tracks[TFx].fx[1], 3); tracks[TFx].fx[1].p[0] = 0.9f; tracks[TFx].fx[1].p[1] = 0.5f; tracks[TFx].fx[1].p[2] = 0.35f;
    tracks[TPluck].chordMode = 1;   // pluck notes follow the chord track (they already are chord tones; try editing them)

    resetSlot (masterFx[0], 1); masterFx[0].p[0] = 1.0f; masterFx[0].p[1] = 20.0f; masterFx[0].p[2] = 0.7f;   // high-pass, swept in the builds
    resetSlot (masterFx[1], 6); masterFx[1].p[0] = -10.0f; masterFx[1].p[1] = 2.2f; masterFx[1].p[2] = 25.0f; masterFx[1].p[3] = 160.0f; masterFx[1].p[4] = 2.0f;
    resetSlot (masterFx[2], 7); masterFx[2].p[0] = 1.0f; masterFx[2].p[1] = 0.5f; masterFx[2].p[2] = 0.2f; masterFx[2].p[3] = 20000.0f; masterFx[2].p[4] = 0.0f; // half-time stutter, mix automated

    // aux racks: a hall reverb and a ping-pong echo
    racks[0].name = "Hall"; racks[0].level = 0.95f; resetSlot (racks[0].fx[0], 3);
    racks[0].fx[0].p[0] = 0.93f; racks[0].fx[0].p[1] = 0.55f; racks[0].fx[0].p[2] = 1.0f; racks[0].fx[0].p[3] = 1.0f;
    racks[1].name = "Echo"; racks[1].level = 0.7f; resetSlot (racks[1].fx[0], 2);
    racks[1].fx[0].p[0] = 0.75f; racks[1].fx[0].p[1] = 0.45f; racks[1].fx[0].p[2] = 1.0f; racks[1].fx[0].p[3] = 1.0f;
    tracks[TSnare].send[0] = 0.22f; tracks[TClap].send[0] = 0.3f; tracks[TChord].send[0] = 0.12f; tracks[TLead].send[0] = 0.34f; tracks[TLead].send[1] = 0.36f;
    tracks[TPad].send[0] = 0.5f; tracks[TPluck].send[0] = 0.22f; tracks[TSub].vol = 0.55f; tracks[TFx].send[0] = 0.3f; tracks[TPerc].send[1] = 0.25f;

    // modulation matrix: sidechain pumping from the kick, a slow LFO on the pad filter and a triangle LFO auto-panning the lead
    mods.clear();
    auto duck = [this] (int dst, float amount)
    { ModRoute m; m.srcKind = 0; m.src = TKick; m.dstTrack = dst; m.param = 0; m.amount = amount; m.release = 0.2f; m.mode = 1; mods.push_back (m); };
    duck (TBass, -0.8f); duck (TSub, -0.85f); duck (TChord, -0.5f); duck (TPad, -0.6f); duck (TPluck, -0.35f);
    lfos[0].shape = 0; lfos[0].beats = 16.0f;
    lfos[1].shape = 1; lfos[1].beats = 2.0f;
    { ModRoute m; m.srcKind = 1; m.dstTrack = TPad; m.param = fxParamId (0, 1); m.amount = 0.3f; mods.push_back (m); }
    { ModRoute m; m.srcKind = 2; m.dstTrack = TLead; m.param = 1; m.amount = 0.45f; mods.push_back (m); }

    //==============================================================================  patterns
    const auto nc = [] (float hz) { return valueToNorm (effectDef (1).params[1], hz); };   // filter cutoff -> 0..1
    const auto vn = [] (float v) { return valueToNorm (volumeDef(), v); };                // track volume -> 0..1

    static const int V0[4][4] = { { 57, 60, 64, 67 }, { 53, 57, 60, 64 }, { 55, 60, 64, 67 }, { 55, 59, 62, 69 } };   // Am7 | Fmaj7 | C | G(add9)
    static const int V1[4][4] = { { 57, 60, 64, 67 }, { 53, 57, 60, 64 }, { 50, 57, 60, 65 }, { 52, 56, 59, 62 } };   // Am7 | Fmaj7 | Dm7 | E7
    static const int R0[4] = { 45, 41, 48, 43 }, R1[4] = { 45, 41, 50, 52 };   // bass roots
    static const int S0[4] = { 33, 29, 36, 31 }, S1[4] = { 33, 29, 38, 28 };   // sub roots
    static const int markRoot0[4] = { 9, 5, 0, 7 }, markType0[4] = { 4, 3, 14, 14 };
    static const int markRoot1[4] = { 9, 5, 2, 4 }, markType1[4] = { 4, 3, 4, 2 };
    static const int arpFx[4] = { 0x37, 0x47, 0x37, 0x47 };

    struct Mn { int row, note, vol; };
    static const Mn hook[] = { { 0, 72, 0x6c }, { 2, 76, 0x70 }, { 4, 79, 0x78 }, { 7, 76, 0x68 }, { 10, 74, 0x6c }, { 12, 76, 0x74 }, { 15, kNoteOff, 0 },
                               { 16, 72, 0x6c }, { 18, 77, 0x70 }, { 20, 81, 0x78 }, { 23, 77, 0x68 }, { 26, 76, 0x6c }, { 28, 77, 0x74 }, { 31, kNoteOff, 0 },
                               { 32, 76, 0x70 }, { 35, 79, 0x70 }, { 38, 84, 0x7c }, { 42, 83, 0x6c }, { 44, 79, 0x70 }, { 46, 76, 0x68 }, { 47, kNoteOff, 0 },
                               { 48, 74, 0x70 }, { 51, 78, 0x6c }, { 54, 83, 0x7c }, { 58, 81, 0x70 }, { 60, 79, 0x78 }, { 63, kNoteOff, 0 } };
    static const Mn line3[] = { { 0, 76, 0x60 }, { 14, kNoteOff, 0 }, { 16, 84, 0x60 }, { 24, 81, 0x5c }, { 30, kNoteOff, 0 },
                                { 32, 86, 0x60 }, { 40, 84, 0x5c }, { 46, kNoteOff, 0 }, { 48, 80, 0x64 }, { 54, 83, 0x60 }, { 58, 88, 0x68 }, { 63, kNoteOff, 0 } };
    static const Mn chopHits[] = { { 0, 64, 0x60 }, { 2, 62, 0x40 }, { 3, 62, 0x38 }, { 5, 63, 0x50 }, { 8, 64, 0x60 },
                                   { 10, 62, 0x40 }, { 11, 62, 0x38 }, { 13, 65, 0x50 }, { 14, 62, 0x48 }, { 15, 62, 0x58 } };

    struct Sec
    {
        const char* name = "";
        int prog = 0;                                            // 0: Am F C G, 1: Am F Dm E
        unsigned kick = 0, clap = 0, hat = 0, ohat = 0, perc = 0, chop = 0, sub = 0, bass = 0, stab = 0, sus = 0, pluck = 0, pad = 0, glass = 0;   // one bit per bar
        int lead = 0;                                            // 1 hook, 2 hook an octave up with a closing slide, 3 breakdown line
        bool roll = false, fill = false, riser = false, impact = false, build = false, cutKick = false, fadeIn = false, fadeOut = false;
    };

    const float padFader = tracks[TPad].vol, fullMaster = masterVol;   // (copies: the builder below must not touch members)

    auto build = [&] (const Sec& o)
    {
        Pattern p (64);
        p.name = o.name;
        auto put = [&p] (int row, int tr, int note, int inst, int vol = kNone, char fx = 0, int fv = 0, int prob = 100, int cond = 0)
        {
            if (row < 0 || row >= p.numRows) return;
            auto& c = p.at (row, tr);
            c.note = note; c.inst = inst; c.vol = vol; c.fx = fx; c.fxVal = fv; c.prob = prob; c.cond = cond;
        };
        const int (*V)[4] = o.prog == 0 ? V0 : V1;
        const int* R = o.prog == 0 ? R0 : R1;
        const int* S = o.prog == 0 ? S0 : S1;
        for (int bar = 0; bar < 4; ++bar)
            p.chords.push_back ({ bar * 16, o.prog == 0 ? markRoot0[bar] : markRoot1[bar], o.prog == 0 ? markType0[bar] : markType1[bar], -1 });

        for (int bar = 0; bar < 4; ++bar)
        {
            const int b = bar * 16;
            const auto has = [bar] (unsigned m) { return ((m >> bar) & 1u) != 0; };
            const int* v = V[bar];

            // drums
            if (has (o.kick))
                for (int k = 0, last = (o.cutKick && bar == 3) ? 2 : 4; k < last; ++k) put (b + k * 4, TKick, 60, Kick);
            if (has (o.kick) && o.clap != 0 && bar == 3) put (b + 14, TKick, 60, Kick, 0x40, 0, 0, 80);   // a ghost kick before the turn
            if (has (o.clap))
                for (int r : { 4, 12 }) { put (b + r, TClap, 60, Clap, 0x78); put (b + r, TSnare, 60, Snare, 0x4c); }
            if (has (o.hat))
                for (int s = 0; s < 16; ++s)
                {
                    if (has (o.ohat) && s % 4 == 2) { put (b + s, TOHat, 60, OHat, 0x62); continue; }
                    if (s % 4 == 0) put (b + s, THat, 60, Hat, 0x48, 'Q', 0xA0);                                               // cut short
                    else if (s % 2 == 1) put (b + s, THat, 60, Hat, 0x2c + (s % 4 == 1 ? 0 : 0x0a), '8', s % 4 == 1 ? 0x58 : 0xA8, 70);   // ghost notes, panned, 70 % chance
                    else put (b + s, THat, 60, Hat, 0x50);
                }
            if (has (o.perc))
            {
                put (b + 3, TPerc, 60, Rim, 0x50, 'E', 0xD1);                  // a tick late
                put (b + 7, TPerc, 60, Rim, 0x38, 0, 0, 55);
                put (b + 11, TPerc, 60, Rim, 0x48, 0, 0, 70);
                put (b + 14, TPerc, 60, Rim, 0x40, 0, 0, 100, 12);              // only when the previous note played
            }
            if (has (o.chop))
                for (auto& h : chopHits) put (b + h.row, TPerc, h.note, Chop, h.vol);
            if (o.roll && bar == 2) for (int k = 0; k < 4; ++k) put (b + k * 4, TSnare, 60, Snare, 0x30 + k * 0x10);
            if (o.roll && bar == 3)
                for (int s = 0; s < 16; s += 2) put (b + s, TSnare, 60, Snare, juce::jmin (0x7f, 0x48 + s * 5), s >= 8 ? 'E' : 0, s >= 8 ? 0x93 : 0);   // roll: retrigger every 3 ticks
            if (o.fill && bar == 3)
            {
                int i = 0;
                for (int s : { 8, 10, 12, 13, 14, 15 }) put (b + s, TClap, 60, Clap, 0x50 + 0x0a * i++);
            }

            // low end
            if (has (o.sub)) { put (b, TSub, S[bar], SubB, 0x78); put (b + 15, TSub, kNoteOff, kNone); }
            if (has (o.bass))
            {
                static const int pat[4][5] = { { 2, 6, 10, 11, 14 }, { 2, 5, 10, 13, 14 }, { 2, 6, 9, 10, 14 }, { 2, 6, 10, 12, 14 } };
                for (int k = 0; k < 5; ++k)
                {
                    const int s2 = pat[bar][k];
                    const int n = R[bar] + ((k == 3 && bar % 2 == 0) || (k == 2 && bar == 3) ? 12 : 0);
                    put (b + s2, TBass, n, Reese, k == 0 ? 0x78 : 0x62 + (k % 2) * 8, k == 3 ? 'Q' : 0, k == 3 ? 0xA0 : 0);
                    if (k != 2 || bar != 0) put (b + s2 + (s2 == 14 ? 1 : 2), TBass, kNoteOff, kNone);
                }
            }

            // harmony: four joined note columns per chord
            if (has (o.stab))
            {
                int i = 0;
                for (int s : { 0, 3, 6, 10, 14 })
                {
                    for (int c = 0; c < 4; ++c) { put (b + s, TChord + c, v[c], Saws, i == 0 ? 0x72 : 0x58 + (i % 2) * 8); put (b + s + 1, TChord + c, kNoteOff, kNone); }
                    ++i;
                }
            }
            if (has (o.sus))
                for (int c = 0; c < 4; ++c) { put (b, TChord + c, v[c], Saws, c == 3 ? 0x58 : 0x68); put (b + 15, TChord + c, kNoteOff, kNone); }
            if (has (o.pad))
                for (int c = 0; c < 4; ++c) { put (b, TPad + c, v[c] - (c < 2 ? 12 : 0), Pad, 0x60); put (b + 15, TPad + c, kNoteOff, kNone); }

            // arps
            if (has (o.pluck))
            {
                static const int seq[6] = { 0, 1, 2, 3, 2, 1 };
                for (int s = 0; s < 16; ++s) put (b + s, TPluck, v[seq[s % 6]] + 12, Pluck, s % 3 == 0 ? 0x68 : 0x44, 0, 0, s % 3 == 0 ? 100 : 88);
            }
            if (has (o.glass))      // chip-style arpeggios with the A command (note, +x, +y semitones every tick)
                for (int s = 0; s < 16; s += 4) put (b + s, TPluck, v[0] + 12 + (s == 8 ? 12 : 0), Glass, 0x60 - (s % 8) * 4, '0', arpFx[bar]);
        }

        if (o.lead > 0)
        {
            const Mn* m = o.lead == 3 ? line3 : hook;
            const size_t n = o.lead == 3 ? std::size (line3) : std::size (hook);
            for (size_t i = 0; i < n; ++i)
            {
                if (m[i].note == kNoteOff) put (m[i].row, TLead, kNoteOff, kNone);
                else put (m[i].row, TLead, m[i].note + (o.lead == 2 ? 12 : 0), Lead, m[i].vol);
            }
            if (o.lead == 2) put (62, TLead, 91, Lead, 0x50, '2', 0x06);     // closing slide down
        }
        if (o.riser) { put (0, TFx, 60, Riser, 0x70); put (63, TFx, kNoteOff, kNone); }
        if (o.impact) put (0, TFx, 45, Impact, 0x78);

        // automation
        auto lane = [&p] (int track, int param, std::initializer_list<std::pair<float, float>> pts)
        {
            AutoLane l; l.track = track; l.param = param;
            for (auto& q : pts) l.points.push_back ({ q.first, q.second, 0.0f });
            p.lanes.push_back (std::move (l));
        };
        if (o.stab != 0 || o.bass != 0)
        {
            lane (TBass, fxParamId (1, 1), { { 0, nc (500) }, { 16, nc (1800) }, { 32, nc (700) }, { 48, nc (2400) }, { 64, nc (500) } });
            lane (TChord, fxParamId (1, 1), { { 0, nc (2600) }, { 8, nc (9000) }, { 32, nc (3200) }, { 40, nc (10000) }, { 64, nc (2600) } });
        }
        if (o.sus != 0) lane (TChord, fxParamId (1, 1), { { 0, nc (500) }, { 32, nc (4000) }, { 64, nc (12000) } });
        if (o.riser) lane (TFx, fxParamId (0, 1), { { 0, nc (300) }, { 40, nc (2500) }, { 64, nc (12000) } });
        if (o.build)
        {
            lane (-1, fxParamId (0, 1), { { 0, nc (20) }, { 40, nc (500) }, { 63, nc (2200) } });          // master high-pass sweep
            lane (-1, fxParamId (2, 4), { { 0, 0.0f }, { 56, 0.0f }, { 63, 1.0f } });                      // half-time stutter in the last beats
        }

        // Levels are effect commands, not volume curves: a playing volume curve would take its fader out of your hands.
        auto command = [&p] (int row, int tr, char fx, int v) { auto& c = p.at (row, tr); c.fx = fx; c.fxVal = juce::jlimit (0, 0x40, v); };
        const auto line = [&vn] (float from, float to, float k) { return normToValue (volumeDef(), vn (from) + (vn (to) - vn (from)) * juce::jlimit (0.0f, 1.0f, k)); };
        if (o.fadeIn)       // the pad swells in: C commands on its four note columns, following a line of track levels
            for (int r = 0; r < p.numRows; ++r)
            {
                const float level = line (0.05f, 0.5f, ((float) r + 0.5f) / 48.0f);
                for (int t = TPad; t <= TPad4; ++t)
                    if (p.at (r, t).note != kNoteOff) command (r, t, 'C', juce::roundToInt (48.0f * level / padFader));   // (48 = the pad's note volume, 60 hex)
            }
        // global volume (on top of the master fader): every pattern sets it, the outro starts at the full level and fades out
        const auto global = [fullMaster] (float level) { return juce::roundToInt (64.0f * level / fullMaster); };
        command (0, TKick, 'G', o.fadeOut ? 0x40 : global (0.66f));
        if (o.fadeOut)
            for (int r = 40; r < p.numRows; ++r) command (r, TKick, 'G', global (line (0.8f, 0.0f, ((float) r + 0.5f - 40.0f) / 23.0f)));
        return p;
    };

    patterns.clear();
    { Sec s; s.name = "Intro"; s.pad = 0xF; s.pluck = 0xC; s.hat = 0xC; s.fadeIn = true; patterns.push_back (build (s)); }
    { Sec s; s.name = "Groove in"; s.pad = 0xF; s.pluck = 0xF; s.hat = 0xF; s.perc = 0xC; s.kick = 0xC; s.sub = 0xC; patterns.push_back (build (s)); }
    { Sec s; s.name = "Lift"; s.kick = 0xF; s.cutKick = true; s.hat = 0xF; s.ohat = 0xC; s.pad = 0xF; s.pluck = 0xF; s.sub = 0xF; s.bass = 0xC;
      s.riser = true; s.roll = true; s.build = true; patterns.push_back (build (s)); }
    { Sec s; s.name = "Chorus 1"; s.kick = 0xF; s.clap = 0xF; s.hat = 0xF; s.ohat = 0xF; s.sub = 0xF; s.bass = 0xF; s.stab = 0xF; s.pluck = 0xF; s.pad = 0xF;
      s.impact = true; patterns.push_back (build (s)); }
    { Sec s; s.name = "Chorus 2"; s.kick = 0xF; s.clap = 0xF; s.hat = 0xF; s.ohat = 0xF; s.perc = 0xF; s.sub = 0xF; s.bass = 0xF; s.stab = 0xF; s.pluck = 0xF; s.pad = 0xF;
      s.lead = 1; patterns.push_back (build (s)); }
    { Sec s; s.name = "Middle"; s.prog = 1; s.sus = 0xF; s.pad = 0xF; s.glass = 0xF; s.lead = 3; s.riser = true; patterns.push_back (build (s)); }
    { Sec s; s.name = "Lift 2"; s.kick = 0xF; s.cutKick = true; s.clap = 0xF; s.hat = 0xF; s.ohat = 0x8; s.sub = 0xF; s.sus = 0xF; s.pluck = 0xF;
      s.riser = true; s.roll = true; s.build = true; patterns.push_back (build (s)); }
    { Sec s; s.name = "Chorus 3"; s.kick = 0xF; s.clap = 0xF; s.hat = 0xF; s.ohat = 0xF; s.perc = 0xF; s.sub = 0xF; s.bass = 0xF; s.stab = 0xF; s.pluck = 0xF; s.pad = 0xF;
      s.lead = 2; s.impact = true; patterns.push_back (build (s)); }
    { Sec s; s.name = "Chorus 4"; s.kick = 0xF; s.clap = 0xF; s.hat = 0xF; s.ohat = 0xF; s.chop = 0xC; s.perc = 0x3; s.sub = 0xF; s.bass = 0xF; s.stab = 0xF; s.pluck = 0xF; s.pad = 0xF;
      s.lead = 1; patterns.push_back (build (s)); }
    { Sec s; s.name = "Chorus 5"; s.kick = 0xF; s.clap = 0xF; s.hat = 0xF; s.ohat = 0xF; s.perc = 0xF; s.sub = 0xF; s.bass = 0xF; s.stab = 0xF; s.pluck = 0xF; s.pad = 0xF;
      s.lead = 2; s.fill = true; patterns.push_back (build (s)); }
    { Sec s; s.name = "Outro"; s.kick = 0x3; s.hat = 0x3; s.sub = 0x3; s.pad = 0xF; s.pluck = 0xF; s.fadeOut = true; patterns.push_back (build (s)); }
    order = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 };
}
