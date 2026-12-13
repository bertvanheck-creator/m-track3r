// Included from Song.cpp: Song::initFunkDemo, a 104 BPM funk jam in E minor / A minor.
void Song::initFunkDemo()
{
    initEmpty();
    title = "Demo - Funk jam";
    bpm = 104.0f;
    instruments.clear();

    enum { Kick, Snare, Hat, OHat, Clap, FunkBass, SubBass, Clav, Keys, Lead };
    for (auto* d : { "kick", "snare", "hat", "ohat", "clap" })
    {
        Instrument in;
        in.name = juce::String (d).substring (0, 1).toUpperCase() + juce::String (d).substring (1);
        in.gain = 0.85f;
        in.loadSource ("builtin:" + juce::String (d));
        instruments.push_back (std::move (in));
    }
    instruments[Kick].rootNote += 2;   // a deeper, rounder kick
    instruments[OHat].name = "Open Hat";
    instruments[Hat].gain = 0.6f;
    instruments[OHat].gain = 0.5f;
    instruments[Clap].gain = 0.7f;

    instruments.push_back (demoVoice ("Rubber Bass", "Funk Bass", F_FBASS));
    instruments.push_back (demoVoice ("Moog Sub", "Sub Bass", F_SUB));
    instruments.push_back (demoVoice ("Clav", "Clav", F_CLAV));
    instruments.push_back (demoVoice ("E-Piano Tine", "Keys", F_KEYS));
    instruments.push_back (demoVoice ("Sax Lead", "Lead", F_LEAD));

    enum { TKick, TSnare, THat, TClap, TBass, TSub, TClavL, TClavR, TKeysL, TKeysR, TLead };
    const char* names[] = { "Kick", "Snare", "Hats", "Clap", "Bass", "Sub", "Clav L", "Clav R", "Keys L", "Keys R", "Lead" };
    for (int t = 0; t < 11; ++t) tracks[t].name = names[t];

    resetSlot (tracks[TBass].fx[0], 1); tracks[TBass].fx[0].p[1] = 700.0f; tracks[TBass].fx[0].p[2] = 4.0f;   // resonant filter, automated
    resetSlot (tracks[TBass].fx[1], 5); tracks[TBass].fx[1].p[0] = 0.4f; tracks[TBass].fx[1].p[2] = 0.55f;    // grit
    resetSlot (tracks[TBass].fx[2], 6); tracks[TBass].fx[2].p[0] = -14.0f; tracks[TBass].fx[2].p[1] = 4.0f;   // glue
    resetSlot (tracks[TSnare].fx[0], 3); tracks[TSnare].fx[0].p[2] = 0.2f;
    resetSlot (tracks[TClap].fx[0], 3); tracks[TClap].fx[0].p[2] = 0.3f;
    for (int t : { TClavL, TClavR })
    {
        resetSlot (tracks[t].fx[0], 2);
        tracks[t].fx[0].p[0] = 0.75f; tracks[t].fx[0].p[1] = 0.3f; tracks[t].fx[0].p[2] = 0.2f; tracks[t].fx[0].p[3] = 1.0f;
    }
    for (int t : { TKeysL, TKeysR })
    {
        resetSlot (tracks[t].fx[0], 4); tracks[t].fx[0].p[4] = 0.45f;
        resetSlot (tracks[t].fx[1], 3); tracks[t].fx[1].p[0] = 0.8f; tracks[t].fx[1].p[2] = 0.4f;
    }
    resetSlot (tracks[TLead].fx[0], 2);
    tracks[TLead].fx[0].p[0] = 0.75f; tracks[TLead].fx[0].p[1] = 0.4f; tracks[TLead].fx[0].p[2] = 0.3f; tracks[TLead].fx[0].p[3] = 1.0f;
    resetSlot (tracks[TLead].fx[1], 3); tracks[TLead].fx[1].p[0] = 0.85f; tracks[TLead].fx[1].p[1] = 0.5f; tracks[TLead].fx[1].p[2] = 0.38f;   // a long, warm tail
    resetSlot (masterFx[0], 6);
    masterFx[0].p[0] = -9.0f; masterFx[0].p[1] = 3.0f;

    tracks[THat].pan = -0.2f;
    tracks[TClavL].pan = -0.45f; tracks[TClavR].pan = 0.45f;
    tracks[TKeysL].pan = -0.6f;  tracks[TKeysR].pan = 0.6f;
    tracks[TLead].pan = 0.15f;
    tracks[TKick].vol = 0.9f; tracks[TSub].vol = 0.7f;
    tracks[TKeysL].vol = 0.55f; tracks[TKeysR].vol = 0.55f;
    tracks[TClavL].vol = 0.7f; tracks[TClavR].vol = 0.7f;

    struct Opt { bool clap = false, bass = true, clav = true, keys = true, lead = false, brk = false; int bassFromBar = 0; };

    auto build = [] (const char* name, const int (&roots)[4], const int (&thirds)[4], const Opt& o, const std::vector<float>& cutoff)
    {
        Pattern p (64);
        p.name = name;
        auto put = [&p] (int row, int tr, int note, int inst, int vol = kNone)
        {
            if (row < p.numRows) p.at (row, tr) = { note, inst, vol, 0, 0 };
        };
        static const int hatVol[] = { 0x78, 0x30, 0x58, 0x30 };

        for (int bar = 0; bar < 4; ++bar)
        {
            const int b = bar * 16, r = roots[bar], t = thirds[bar];
            const bool odd = bar % 2 == 1, last = bar == 3;

            // drums
            if (o.brk)
            {
                if (bar < 2) { put (b, TKick, 36, Kick); put (b + 8, TKick, 36, Kick, 0x70); }
                if (bar == 2) put (b, TKick, 36, Kick);
                if (bar >= 2)
                    for (int s = bar == 2 ? 8 : 0; s < 16; s += 2)
                        put (b + s, TSnare, 38, Snare, juce::jlimit (0x20, 0x7F, 0x20 + ((bar - 2) * 16 + s) * 3));
                if (last) put (b + 15, TKick, 36, Kick);
            }
            else
            {
                const std::vector<int> kicks = odd ? std::vector<int> { 0, 3, 8, 11 } : std::vector<int> { 0, 6, 10 };
                for (int k : kicks) put (b + k, TKick, 36, Kick, k == 3 || k == 11 ? 0x60 : kNone);
                if (last) put (b + 14, TKick, 36, Kick, 0x70);
                put (b + 4, TSnare, 38, Snare);
                put (b + 12, TSnare, 38, Snare);
                for (int g : { 7, 9, 15 }) if (! (last && g == 15)) put (b + g, TSnare, 38, Snare, 0x22);
                if (last) for (int s = 13; s < 16; ++s) put (b + s, TSnare, 38, Snare, 0x40 + (s - 13) * 0x1c);

                for (int s = 0; s < 16; ++s)
                {
                    if (s == 14 || (odd && s == 10)) { put (b + s, THat, 60, OHat, 0x60); continue; }
                    put (b + s, THat, 60, Hat, hatVol[s % 4] + ((bar + s) % 5 == 0 ? -0x10 : 0));
                }
                if (o.clap) { put (b + 4, TClap, 60, Clap, 0x70); put (b + 12, TClap, 60, Clap, 0x78); }
            }

            // bass: octave-popping funk line with ghost notes and a chromatic approach into the next bar
            if (o.bass && bar >= o.bassFromBar && ! o.brk)
            {
                struct N { int step, off, vol; };
                static const N line[] = { { 0, 0, 128 }, { 2, 12, 0x70 }, { 3, 0, 0x4c }, { 4, kNoteOff, 0 }, { 6, 7, 0x78 }, { 7, kNoteOff, 0 },
                                          { 8, 0, 0x7c }, { 10, 12, 0x70 }, { 11, 10, 0x68 }, { 12, kNoteOff, 0 }, { 14, 7, 0x70 } };
                for (auto& n : line)
                {
                    if (n.off == kNoteOff) { put (b + n.step, TBass, kNoteOff, kNone); continue; }
                    put (b + n.step, TBass, r + n.off + (odd && n.step == 11 ? -3 : 0), FunkBass, n.vol);
                }
                put (b + 15, TBass, roots[(bar + 1) % 4] - 1 + 12, FunkBass, 0x5c);
                put (b, TSub, r, SubBass); put (b + 7, TSub, kNoteOff, kNone);
                put (b + 8, TSub, r, SubBass, 0x70); put (b + 13, TSub, kNoteOff, kNone);
            }

            // clav stabs, a different rhythm every other bar
            if (o.clav)
            {
                static const int rhythmA[] = { 2, 3, 6, 10, 11, 14 };
                static const int rhythmB[] = { 2, 5, 6, 9, 13, 14 };
                static const int vols[] = { 0x70, 0x40, 0x64, 0x70, 0x40, 0x60 };
                for (int i = 0; i < 6; ++i)
                {
                    const int row = b + (odd ? rhythmB[i] : rhythmA[i]);
                    put (row, TClavL, r + 24 + t, Clav, vols[i]);
                    put (row, TClavR, r + 34, Clav, vols[i]);
                }
            }
            if (o.keys)
            {
                put (b, TKeysL, r + 22, Keys, 0x58);
                put (b, TKeysR, r + 26 + (t == 4 ? 1 : 0), Keys, 0x50);
                put (b + 8, TKeysR, r + 31, Keys, 0x44);
            }
        }

        if (o.lead)
        {
            struct L { int row, note, vol; };
            static const L mel[] = { { 0, 83, 0x78 }, { 3, 81, 0x60 }, { 6, 79, 0x70 }, { 8, 76, 0x70 }, { 12, kNoteOff, 0 },
                                     { 16, 79, 0x70 }, { 18, 81, 0x68 }, { 19, 83, 0x78 }, { 22, 86, 0x7c }, { 26, 83, 0x68 }, { 30, 81, 0x60 },
                                     { 32, 88, 0x78 }, { 35, 86, 0x60 }, { 38, 83, 0x70 }, { 40, 81, 0x70 }, { 43, 79, 0x60 }, { 46, 76, 0x70 }, { 48, kNoteOff, 0 },
                                     { 50, 76, 0x60 }, { 52, 79, 0x70 }, { 54, 81, 0x70 }, { 56, 83, 0x7c }, { 59, 81, 0x60 }, { 62, 79, 0x70 } };
            for (auto& m : mel)
            {
                if (m.note == kNoteOff) put (m.row, TLead, kNoteOff, kNone);
                else put (m.row, TLead, m.note, Lead, m.vol);
            }
        }

        AutoLane lane;
        lane.track = TBass;
        lane.param = fxParamId (0, 1); // bass filter cutoff
        for (size_t i = 0; i < cutoff.size(); ++i)
            lane.points.push_back ({ 64.0f * (float) i / (float) (cutoff.size() - 1), cutoff[i] });
        p.lanes.push_back (lane);
        return p;
    };

    Opt intro; intro.bassFromBar = 2; intro.keys = false;
    Opt grooveA;
    Opt grooveB; grooveB.clap = true; grooveB.lead = true;
    Opt brk; brk.brk = true;

    const int rootsI[4] = { 40, 40, 40, 40 }, thirdsI[4] = { 3, 3, 3, 3 };
    const int rootsA[4] = { 40, 40, 45, 43 }, thirdsA[4] = { 3, 3, 4, 4 };  // Em7 | Em7 | A7 | G
    const int rootsB[4] = { 45, 45, 40, 47 }, thirdsB[4] = { 3, 3, 3, 4 };  // Am7 | Am7 | Em7 | B7

    patterns.clear();
    patterns.push_back (build ("Intro", rootsI, thirdsI, intro, { 0.15f, 0.3f, 0.45f, 0.6f, 0.7f }));
    patterns.push_back (build ("Groove A", rootsA, thirdsA, grooveA, { 0.3f, 0.75f, 0.35f, 0.8f, 0.3f }));
    patterns.push_back (build ("Groove B", rootsB, thirdsB, grooveB, { 0.4f, 0.85f, 0.45f, 0.9f, 0.4f }));
    patterns.push_back (build ("Break", rootsA, thirdsA, brk, { 0.3f, 0.3f, 0.5f, 0.7f, 0.9f }));
    order = { 0, 1, 1, 2, 1, 2, 3, 2, 2 };
}

