// Included from Song.cpp: Song::initVictoryDemo, "Bitcrushed Victory": a 150 BPM chip anthem in E minor, 96 bars (about two and a half minutes).
// 0.3.260: rewritten as a plain chiptune song: every melody is written over its chords (a verse in i - VI - III - VII, a lift that climbs to B,
// a hook that comes back three times), the brass sings a third under the lead, the choir holds one "aah" per chord, the bass jumps octaves,
// a crushed square arpeggio and a glitter of tracker arpeggios (0xy) run under it all. Every voice is built in (no samples).
// The song also brings a full Visual synth show: a look per section, routes from the tracks, macro lanes over the song and the title over the start.

static Instrument victoryVoice (const char* name, float gain, const char* params, float crush = 0.0f, float crushRate = 0.0f)
{
    Instrument in = vaBase();
    vaApplyParams (in, params);
    in.name = name;
    in.gain = gain;
    in.crush = crush;
    in.crushRate = crushRate;
    return in;
}

namespace
{
// a chord: the mark (root, type of Chords.h, slash bass), the bass note, and the three notes of the keys
struct VicChord { int root, type, bass, k0, k1, k2, slash; };
enum VicCh { vEm, vC, vD, vG, vAm, vFhd, vB, vAcs, vCm, vAm7, vBm, vBm7, vFsm7, vGb, vCe, vDe, vDfs, vNumCh };
const VicChord kVicCh[vNumCh] = {
    { 4, 1, 28, 64, 67, 71, -1 },    // Em
    { 0, 3, 36, 60, 64, 71, -1 },    // Cmaj7
    { 2, 0, 38, 62, 66, 69, -1 },    // D
    { 7, 0, 31, 62, 67, 71, -1 },    // G
    { 9, 1, 33, 60, 64, 69, -1 },    // Am
    { 6, 15, 30, 60, 66, 69, -1 },   // F#m7b5
    { 11, 0, 35, 63, 66, 71, -1 },   // B
    { 9, 0, 37, 61, 64, 69, 1 },     // A/C#
    { 0, 1, 36, 60, 63, 67, -1 },    // Cm (borrowed)
    { 9, 4, 33, 60, 64, 67, -1 },    // Am7
    { 11, 1, 35, 62, 66, 71, -1 },   // Bm
    { 11, 4, 35, 62, 66, 69, -1 },   // Bm7
    { 6, 4, 30, 61, 64, 69, -1 },    // F#m7
    { 7, 0, 35, 62, 67, 71, 11 },    // G/B
    { 0, 3, 40, 60, 64, 71, 4 },     // Cmaj7/E (over the pedal of the breakdown)
    { 2, 0, 40, 62, 66, 69, 4 },     // D/E
    { 2, 0, 30, 62, 66, 69, 6 },     // D/F#
};
struct VicNote { int row, note, len, vol; };

const VicNote kVicVerseA[] = { { 0, 76, 2, 0x6c }, { 2, 79, 2, 0x5c }, { 4, 83, 4, 0x64 }, { 8, 81, 2, 0x6c }, { 10, 79, 2, 0x5c }, { 12, 78, 4, 0x64 }, { 16, 76, 2, 0x6c }, { 18, 79, 2, 0x5c },
    { 20, 84, 4, 0x64 }, { 24, 83, 4, 0x6c }, { 28, 79, 4, 0x64 }, { 32, 74, 2, 0x6c }, { 34, 79, 2, 0x5c }, { 36, 83, 4, 0x64 }, { 40, 81, 2, 0x6c }, { 42, 79, 2, 0x5c }, { 44, 74, 4, 0x64 },
    { 48, 78, 4, 0x6c }, { 52, 81, 4, 0x64 }, { 56, 86, 4, 0x6c }, { 60, 81, 4, 0x64 }, { 64, 76, 2, 0x6c }, { 66, 79, 2, 0x5c }, { 68, 83, 4, 0x64 }, { 72, 81, 2, 0x6c }, { 74, 79, 2, 0x5c },
    { 76, 78, 4, 0x64 }, { 80, 76, 2, 0x6c }, { 82, 79, 2, 0x5c }, { 84, 84, 4, 0x64 }, { 88, 88, 4, 0x6c }, { 92, 84, 4, 0x64 }, { 96, 83, 2, 0x6c }, { 98, 86, 2, 0x5c }, { 100, 91, 4, 0x64 },
    { 104, 90, 2, 0x6c }, { 106, 88, 2, 0x5c }, { 108, 86, 4, 0x64 }, { 112, 81, 4, 0x6c }, { 116, 78, 4, 0x64 }, { 120, 74, 4, 0x6c } };
const VicNote kVicVerseB[] = { { 0, 84, 4, 0x6c }, { 4, 83, 2, 0x64 }, { 6, 81, 2, 0x5c }, { 8, 76, 4, 0x6c }, { 12, 81, 4, 0x64 }, { 16, 79, 4, 0x6c }, { 20, 78, 2, 0x64 }, { 22, 76, 2, 0x5c },
    { 24, 71, 8, 0x70 }, { 32, 76, 2, 0x6c }, { 34, 79, 2, 0x5c }, { 36, 84, 4, 0x64 }, { 40, 83, 2, 0x6c }, { 42, 81, 2, 0x5c }, { 44, 79, 4, 0x64 }, { 48, 78, 4, 0x6c }, { 52, 79, 2, 0x64 },
    { 54, 81, 2, 0x5c }, { 56, 74, 8, 0x70 }, { 64, 84, 4, 0x6c }, { 68, 83, 2, 0x64 }, { 70, 81, 2, 0x5c }, { 72, 88, 4, 0x6c }, { 76, 84, 4, 0x64 }, { 80, 83, 4, 0x6c }, { 84, 79, 2, 0x64 },
    { 86, 76, 2, 0x5c }, { 88, 79, 4, 0x6c }, { 92, 83, 4, 0x64 }, { 96, 84, 4, 0x6c }, { 100, 83, 2, 0x64 }, { 102, 84, 2, 0x5c }, { 104, 88, 4, 0x6c }, { 108, 86, 2, 0x64 }, { 110, 84, 2, 0x5c },
    { 112, 83, 8, 0x70 }, { 120, 81, 4, 0x6c }, { 124, 78, 4, 0x64 } };
const VicNote kVicLift[] = { { 0, 79, 6, 0x6c }, { 6, 76, 2, 0x5c }, { 8, 79, 6, 0x6c }, { 14, 81, 2, 0x5c }, { 16, 81, 6, 0x6c }, { 22, 78, 2, 0x5c }, { 24, 81, 6, 0x6c }, { 30, 83, 2, 0x5c },
    { 32, 83, 12, 0x70 }, { 44, 79, 2, 0x64 }, { 46, 81, 2, 0x5c }, { 48, 83, 4, 0x6c }, { 52, 88, 4, 0x64 }, { 56, 86, 4, 0x6c }, { 60, 83, 4, 0x64 }, { 64, 84, 6, 0x6c }, { 70, 83, 2, 0x5c },
    { 72, 84, 6, 0x6c }, { 78, 86, 2, 0x5c }, { 80, 86, 6, 0x6c }, { 86, 84, 2, 0x5c }, { 88, 86, 6, 0x6c }, { 94, 88, 2, 0x5c }, { 96, 87, 8, 0x70 }, { 104, 83, 8, 0x70 }, { 112, 90, 16, 0x70 } };
const VicNote kVicChorus[] = { { 0, 83, 4, 0x6c }, { 4, 81, 2, 0x64 }, { 6, 79, 2, 0x5c }, { 8, 76, 4, 0x6c }, { 12, 79, 2, 0x64 }, { 14, 83, 2, 0x5c }, { 16, 84, 6, 0x6c }, { 22, 83, 2, 0x5c },
    { 24, 79, 4, 0x6c }, { 28, 76, 4, 0x64 }, { 32, 86, 4, 0x6c }, { 36, 84, 2, 0x64 }, { 38, 83, 2, 0x5c }, { 40, 79, 4, 0x6c }, { 44, 83, 4, 0x64 }, { 48, 81, 6, 0x6c }, { 54, 78, 2, 0x5c },
    { 56, 74, 4, 0x6c }, { 60, 78, 2, 0x64 }, { 62, 81, 2, 0x5c }, { 64, 83, 4, 0x6c }, { 68, 81, 2, 0x64 }, { 70, 79, 2, 0x5c }, { 72, 76, 4, 0x6c }, { 76, 79, 2, 0x64 }, { 78, 83, 2, 0x5c },
    { 80, 84, 4, 0x6c }, { 84, 88, 4, 0x64 }, { 88, 86, 2, 0x6c }, { 90, 84, 2, 0x5c }, { 92, 83, 2, 0x64 }, { 94, 79, 2, 0x5c }, { 96, 81, 4, 0x6c }, { 100, 86, 4, 0x64 }, { 104, 84, 2, 0x6c },
    { 106, 83, 2, 0x5c }, { 108, 81, 2, 0x64 }, { 110, 78, 2, 0x5c }, { 112, 83, 6, 0x6c }, { 118, 81, 2, 0x5c }, { 120, 78, 4, 0x6c }, { 124, 75, 4, 0x64 } };
const VicNote kVicClimb[] = { { 0, 76, 8, 0x70 }, { 8, 79, 8, 0x70 }, { 16, 78, 8, 0x70 }, { 24, 81, 8, 0x70 }, { 32, 79, 8, 0x70 }, { 40, 83, 8, 0x70 }, { 48, 83, 8, 0x70 }, { 56, 86, 8, 0x70 },
    { 64, 84, 8, 0x70 }, { 72, 88, 8, 0x70 }, { 80, 87, 8, 0x70 }, { 88, 90, 8, 0x70 }, { 96, 88, 8, 0x70 }, { 104, 91, 8, 0x70 }, { 112, 90, 12, 0x70 } };
const VicNote kVicBreak[] = { { 0, 79, 12, 0x70 }, { 12, 76, 4, 0x64 }, { 16, 74, 12, 0x70 }, { 28, 79, 4, 0x64 }, { 32, 78, 12, 0x70 }, { 44, 81, 4, 0x64 }, { 48, 83, 16, 0x70 }, { 64, 84, 8, 0x70 },
    { 72, 83, 8, 0x70 }, { 80, 83, 8, 0x70 }, { 88, 86, 8, 0x70 }, { 96, 81, 8, 0x70 }, { 104, 78, 8, 0x70 }, { 112, 78, 8, 0x70 }, { 120, 75, 8, 0x70 } };
const VicNote kVicCoda[] = { { 0, 79, 4, 0x6c }, { 4, 84, 4, 0x64 }, { 8, 88, 4, 0x6c }, { 12, 84, 4, 0x64 }, { 16, 78, 4, 0x6c }, { 20, 81, 4, 0x64 }, { 24, 86, 4, 0x6c }, { 28, 81, 4, 0x64 },
    { 32, 87, 4, 0x6c }, { 36, 83, 4, 0x64 }, { 40, 78, 4, 0x6c }, { 44, 75, 4, 0x64 }, { 48, 76, 4, 0x6c }, { 52, 79, 4, 0x64 }, { 56, 83, 4, 0x6c }, { 60, 88, 4, 0x64 } };
const VicNote kVicOutro[] = { { 0, 88, 4, 0x6c }, { 4, 86, 4, 0x64 }, { 8, 84, 4, 0x6c }, { 12, 83, 4, 0x64 }, { 16, 81, 4, 0x6c }, { 20, 83, 4, 0x64 }, { 24, 84, 4, 0x6c }, { 28, 86, 4, 0x64 },
    { 32, 88, 16, 0x70 } };
const int kVicDrop[8][16] = {
    { 76, 76, 79, 76, 83, 76, 79, 76, 81, 79, 76, 74, 76, 0, 71, 74 },
    { 76, 76, 79, 76, 84, 76, 79, 76, 83, 79, 76, 74, 72, 0, 71, 72 },
    { 74, 74, 79, 74, 83, 74, 79, 74, 86, 83, 79, 78, 79, 0, 74, 79 },
    { 74, 74, 78, 74, 81, 74, 78, 74, 86, 81, 78, 76, 74, 0, 81, 78 },
    { 76, 76, 79, 76, 83, 76, 79, 76, 81, 79, 76, 74, 76, 0, 71, 74 },
    { 76, 76, 79, 76, 84, 76, 79, 76, 83, 79, 76, 74, 72, 0, 71, 72 },
    { 74, 74, 78, 74, 81, 74, 78, 74, 86, 81, 78, 76, 74, 0, 81, 78 },
    { 75, 75, 78, 75, 83, 75, 78, 75, 81, 78, 75, 71, 75, 78, 81, 83 } };
}

void Song::initVictoryDemo()
{
    initEmpty();
    title = "Bitcrushed Victory";
    bpm = 150.0f; lpb = 4; ticks = 6; numTracks = 20; masterVol = 0.9f;
    scaleRoot = 4; scaleType = 1;   // E natural minor (the B chord borrows D# from the harmonic minor, the C minor of the climb is borrowed too)
    instruments.clear();

    enum { Kick, Snare, Clap, Hat, OHat, Shaker, Bass, Lead, Arp, Keys, Glitter, Choir, Brass, Flute, Riser, Impact, Crash };

    //==============================================================================  instruments
    {
        struct D { const char* name; const char* src; float gain; };
        const D drums[] = { { "Kick", "kick:909", 0.72f }, { "Snare", "snare:909", 1.15f }, { "Clap", "clap", 0.9f },
                            { "Hat", "hat:909", 0.62f }, { "Open hat", "ohat:909", 0.42f }, { "Shaker", "hat:lofi", 0.52f } };
        for (auto& d : drums)
        {
            Instrument in; in.name = d.name; in.gain = d.gain;
            in.loadSource (juce::String ("builtin:") + d.src);
            instruments.push_back (std::move (in));
        }
    }
    instruments[Shaker].rootNote -= 7;   // higher and shorter: a shaker more than a hat
    instruments.push_back (victoryVoice ("Crushed Bass", 0.13f,
        "wave=2 wave2=3 fine2=7 mix2=.35 sub=.2 subw=0 subo=1 flt=0 cut=1100 res=.2 fenv=.45 fdec=.18 fsus=.25 fkey=.35 a=.001 d=.3 s=.85 r=.07 drive=.35 drvm=1 chorus=0 drift=0 width=0 avel=.3",
        0.22f));
    instruments.push_back (victoryVoice ("Victory Lead", 0.24f,   // a square with a thin pulse a little out of tune, a vibrato that comes in late
        "wave=3 pw=.5 wave2=3 pw2=.25 fine2=-7 mix2=.4 flt=0 cut=5200 res=.12 fenv=.25 fdec=.2 fsus=.55 fkey=.5 a=.002 d=.25 s=.8 r=.1 drive=.1 chorus=.15 width=1.1 avel=.4 l1s=0 l1t=0 l1r=5.5 l1d=.05 lfade=.45",
        0.4f, 0.3f));
    instruments.push_back (victoryVoice ("Bit Arp", 0.2f,
        "wave=3 pw=.25 wave2=3 semi2=12 mix2=.25 flt=2 cut=6000 res=.1 fenv=.25 fdec=.12 fsus=.3 fkey=.4 a=.001 d=.16 s=.35 r=.08 chorus=.1 width=1.1 avel=.5",
        0.5f, 0.35f));
    instruments.push_back (victoryVoice ("Chip Keys", 0.18f,
        "wave=3 pw=.5 wave2=2 semi2=12 mix2=.3 flt=0 cut=3600 res=.12 fenv=.35 fdec=.2 fsus=.3 fkey=.4 a=.002 d=.35 s=.45 r=.15 chorus=.35 width=1.3 avel=.45",
        0.3f, 0.15f));
    instruments.push_back (victoryVoice ("Bit Glitter", 0.2f,
        "wave=3 pw=.25 mix2=0 noise=.05 nc=2 flt=3 cut=500 res=.1 a=.001 d=.12 s=.6 r=.1 chorus=.3 width=1.5 avel=.3",
        0.75f, 0.45f));
    {   // the choir: the vowel engine, "ah" that closes to "oh" on every note
        Instrument in = defaultSynth (7);
        in.name = "Victory Choir";
        in.vwX = 0.5f; in.vwY = 0.9f; in.vwRound = 0.15f;      // ah
        in.vwXB = 0.85f; in.vwYB = 0.45f; in.vwRoundB = 0.9f;  // oh
        in.vwMotion = 1; in.vwRate = 2.5f; in.vwMorph = 0.6f;
        in.vwVib = 0.2f; in.vwVibRate = 5.5f; in.vwBreath = 0.22f; in.vwTension = 0.65f;
        in.attack = 0.015f; in.decay = 0.3f; in.sustain = 0.8f; in.release = 0.18f;
        in.crush = 0.2f; in.crushRate = 0.1f;
        in.gain *= 0.45f;   // (in the original the voices sit far back in the mix)
        instruments.push_back (std::move (in));
    }
    {
        const int b = vaFindPreset ("Fat Brass");
        Instrument in = b >= 0 ? vaPresetInstrument (b) : vaBase();
        in.name = "Victory Brass"; in.crush = 0.2f; in.gain *= 0.32f;
        instruments.push_back (std::move (in));
    }
    instruments.push_back (victoryVoice ("Pixel Flute", 0.17f,
        "wave=1 mix2=0 noise=.06 nc=1 flt=2 cut=3800 res=.1 a=.04 d=.4 s=.85 r=.25 l1s=0 l1t=0 l1r=5.4 l1d=.06 lfade=.35 chorus=.15 width=1.1 avel=.4",
        0.15f));
    for (auto [name, src, g] : { std::tuple { "Riser", "riser", 0.5f }, std::tuple { "Impact", "impact", 0.6f }, std::tuple { "Crash", "crash", 0.62f } })
    {
        Instrument in; in.name = name; in.gain = g; in.loadSource (juce::String ("builtin:") + src); instruments.push_back (std::move (in));
    }

    //==============================================================================  tracks, mixer, effects
    enum { TKick, TSnare, TClap, THat, TOHat, TShaker, TBass, TLead, TArp, TKeys, TKeys2, TKeys3, TGlitter, TChoir, TBrass, TBrass2, TFlute, TRiser, TImpact, TCrash };
    const char* names[] = { "Kick", "Snare", "Clap", "Hats", "Open hat", "Shaker", "Bass", "Lead", "Arp", "Keys", "Keys 2", "Keys 3", "Glitter", "Choir", "Brass", "Brass 2", "Flute", "Riser", "Impact", "Crash" };
    for (int t = 0; t < numTracks; ++t) tracks[t].name = names[t];
    for (int t : { TKeys2, TKeys3 }) tracks[t].joined = true;
    const int insts[] = { Kick, Snare, Clap, Hat, OHat, Shaker, Bass, Lead, Arp, Keys, -1, -1, Glitter, Choir, Brass, Brass, Flute, Riser, Impact, Crash };
    for (int t = 0; t < numTracks; ++t) if (insts[t] >= 0) tracks[t].inst = insts[t];

    const float vols[] = { 0.62f, 0.74f, 0.62f, 0.55f, 0.5f, 0.42f, 0.42f, 0.64f, 0.52f, 0.5f, 0.5f, 0.5f, 0.3f, 0.45f, 0.45f, 0.4f, 0.55f, 0.55f, 0.62f, 0.52f };
    for (int t = 0; t < numTracks; ++t) tracks[t].vol = vols[t];
    tracks[THat].pan = 0.15f; tracks[TOHat].pan = -0.15f; tracks[TShaker].pan = -0.3f; tracks[TArp].pan = -0.12f; tracks[TKeys].pan = 0.1f;
    tracks[TGlitter].pan = 0.25f; tracks[TBrass].pan = -0.2f; tracks[TBrass2].pan = 0.22f; tracks[TFlute].pan = 0.12f;

    auto eq = [this] (int t, float g0, float f0, float g1, float f1, float g2, float f2)
    { tracks[t].eqOn = true; tracks[t].eqGain[0] = g0; tracks[t].eqFreq[0] = f0; tracks[t].eqGain[1] = g1; tracks[t].eqFreq[1] = f1; tracks[t].eqGain[2] = g2; tracks[t].eqFreq[2] = f2; };
    eq (TKick, 0.0f, 55.0f, -3.0f, 320.0f, 2.0f, 4000.0f);
    eq (TBass, 1.0f, 60.0f, -1.5f, 380.0f, -2.0f, 4000.0f);
    eq (TSnare, -8.0f, 180.0f, 1.0f, 2000.0f, 2.0f, 8000.0f);
    eq (TClap, -8.0f, 250.0f, 0.0f, 1500.0f, 2.0f, 8000.0f);
    eq (THat, -12.0f, 500.0f, 0.0f, 3000.0f, 2.0f, 10000.0f);
    eq (TOHat, -12.0f, 500.0f, -1.0f, 3000.0f, 1.5f, 9500.0f);
    eq (TShaker, -12.0f, 800.0f, 0.0f, 4000.0f, 2.0f, 10000.0f);
    eq (TLead, -8.0f, 250.0f, 1.0f, 2200.0f, 0.5f, 7000.0f);
    eq (TArp, -9.0f, 300.0f, 0.0f, 2000.0f, 0.0f, 7000.0f);
    eq (TKeys, -9.0f, 260.0f, -1.0f, 1200.0f, 0.0f, 6000.0f);
    eq (TGlitter, -12.0f, 900.0f, 0.0f, 4000.0f, 1.0f, 9000.0f);
    eq (TChoir, -8.0f, 250.0f, 1.5f, 2500.0f, 0.0f, 8000.0f);
    eq (TBrass, -6.0f, 200.0f, 1.0f, 1500.0f, 0.0f, 6000.0f);
    eq (TFlute, -8.0f, 350.0f, 1.0f, 2500.0f, 0.0f, 8000.0f);

    auto slot = [this] (int t, int s, int type, std::initializer_list<float> p)
    { EffectSlot& e = t < 0 ? masterFx[s] : tracks[t].fx[s]; resetSlot (e, type); int i = 0; for (float v : p) e.p[i++] = v; };
    // effect types: 1 filter {type, cutoff, reso}, 2 delay {beats, feedback, mix, pingpong}, 4 chorus {rate, depth, delay, feedback, mix},
    // 5 distort {drive, tone, mix, level}, 6 compress {thresh, ratio, attack, release, makeup}, 8 limiter {gain, ceiling, release}, 13 convolver
    slot (TBass, 0, 5, { 0.25f, 4200.0f, 0.45f, 0.92f });        // grit, so the bass speaks on small speakers too
    slot (TLead, 0, 2, { 0.75f, 0.3f, 0.16f, 1.0f });             // dotted eighths, ping-pong
    slot (TArp, 0, 1, { 0.0f, 9000.0f, 0.8f });                   // the low-pass that opens the intro and closes the breakdown (automated)
    slot (TArp, 1, 2, { 0.5f, 0.22f, 0.12f, 1.0f });
    slot (TKeys, 0, 4, { 0.6f, 3.0f, 12.0f, 0.0f, 0.35f });
    slot (TChoir, 0, 4, { 0.4f, 4.0f, 14.0f, 0.0f, 0.45f });      // a crowd more than one voice
    slot (TChoir, 1, 2, { 0.75f, 0.28f, 0.14f, 1.0f });
    slot (TBrass, 0, 6, { -18.0f, 3.0f, 10.0f, 120.0f, 2.0f });
    slot (TFlute, 0, 2, { 0.5f, 0.3f, 0.14f, 1.0f });
    slot (TRiser, 0, 1, { 1.0f, 250.0f, 0.7f });

    slot (-1, 0, 1, { 1.0f, 20.0f, 0.7f });                       // high-pass, swept before the drops
    slot (-1, 1, 6, { -14.0f, 2.0f, 20.0f, 150.0f, 1.5f });       // glue
    slot (-1, 2, 8, { 4.0f, -1.0f, 80.0f });                      // limiter

    racks[0].name = "Hall"; racks[0].level = 0.75f;
    resetSlot (racks[0].fx[0], 1); racks[0].fx[0].p[0] = 1.0f; racks[0].fx[0].p[1] = 350.0f; racks[0].fx[0].p[2] = 0.7f;
    resetSlot (racks[0].fx[1], 13); { auto& c = racks[0].fx[1].p; c[0] = 2.0f; c[1] = 2.2f; c[2] = 20.0f; c[3] = 7500.0f; c[4] = 1.0f; c[5] = 1.0f; }
    racks[1].name = "Echo"; racks[1].level = 0.55f;
    resetSlot (racks[1].fx[0], 1); racks[1].fx[0].p[0] = 1.0f; racks[1].fx[0].p[1] = 500.0f; racks[1].fx[0].p[2] = 0.7f;
    resetSlot (racks[1].fx[1], 2); racks[1].fx[1].p[0] = 0.75f; racks[1].fx[1].p[1] = 0.4f; racks[1].fx[1].p[2] = 1.0f; racks[1].fx[1].p[3] = 1.0f;
    tracks[TLead].send[0] = 0.2f; tracks[TLead].send[1] = 0.1f; tracks[TChoir].send[0] = 0.35f; tracks[TChoir].send[1] = 0.15f;
    tracks[TBrass].send[0] = 0.3f; tracks[TBrass2].send[0] = 0.3f; tracks[TFlute].send[0] = 0.3f; tracks[TFlute].send[1] = 0.15f;
    tracks[TKeys].send[0] = 0.2f; tracks[TArp].send[1] = 0.12f; tracks[TGlitter].send[1] = 0.25f;
    tracks[TSnare].send[0] = 0.12f; tracks[TClap].send[0] = 0.18f; tracks[TRiser].send[0] = 0.25f; tracks[TCrash].send[0] = 0.1f;

    // the kick pumps the bass, the keys, the arpeggio and the glitter (the side-chain of every chip anthem)
    mods.clear();
    for (auto [t, a] : { std::pair { TBass, -0.42f }, std::pair { TKeys, -0.35f }, std::pair { TArp, -0.1f }, std::pair { TGlitter, -0.14f } })
    { ModRoute m; m.srcKind = 0; m.src = TKick; m.dstTrack = t; m.param = 0; m.amount = a; m.release = 0.11f; m.mode = 1; m.threshold = 0.5f; mods.push_back (m); }


    //==============================================================================  the music
    const auto nc = [] (float hz) { return valueToNorm (effectDef (1).params[1], hz); };   // filter cutoff -> 0..1
    const float fullMaster = masterVol;

    // what writes one section: the cells, the chords, the lanes
    struct W
    {
        Pattern& p;
        std::vector<std::pair<int, int>> ch;   // (row, chord), sorted

        void put (int row, int tr, int note, int inst, int vol = kNone, char fx = 0, int fv = 0, int prob = 100)
        {
            if (row < 0 || row >= p.numRows) return;
            auto& c = p.at (row, tr);
            c.note = note; c.inst = inst; c.vol = vol; c.fx = fx; c.fxVal = fv; c.prob = prob;
        }
        void off (int row, int tr) { if (row >= 0 && row < p.numRows && p.at (row, tr).note == kNone) p.at (row, tr).note = kNoteOff; }
        void fxAt (int row, int tr, char fx, int v) { if (row >= 0 && row < p.numRows) { auto& c = p.at (row, tr); c.fx = fx; c.fxVal = v; } }
        int chordId (int row) const { int c = ch.front().second; for (auto& e : ch) if (e.first <= row) c = e.second; return c; }
        const VicChord& chord (int row) const { return kVicCh[chordId (row)]; }
        void marks() { for (auto& e : ch) { const auto& c = kVicCh[e.second]; p.chords.push_back ({ e.first, c.root, c.type, c.slash }); } }
        // a melody; `from`..`to` picks a part of it (rows of the melody), `at` is where row 0 of the melody lands
        void play (const VicNote* m, size_t n, int at, int tr, int inst, int up = 0, float vs = 1.0f, int from = 0, int to = 1 << 20)
        {
            for (size_t i = 0; i < n; ++i)
            {
                if (m[i].row < from || m[i].row >= to) continue;
                put (at + m[i].row, tr, m[i].note + up, inst, juce::jlimit (1, 0x80, (int) ((float) m[i].vol * vs)));
                off (at + m[i].row + m[i].len, tr);
            }
        }
        // the second voice of the chip anthems: under every note of the melody the nearest note of the chord a third or more below it
        int harm (int row, int note) const
        {
            const auto& c = chord (row);
            const int pcs[4] = { c.root % 12, c.k0 % 12, c.k1 % 12, c.k2 % 12 };
            for (int n = note - 3; n > note - 10; --n) for (int pc : pcs) if (n % 12 == pc) return n;
            return note - 12;
        }
        void playHarm (const VicNote* m, size_t n, int at, int tr, int inst, float vs = 1.0f, int from = 0, int to = 1 << 20)
        {
            for (size_t i = 0; i < n; ++i)
            {
                if (m[i].row < from || m[i].row >= to) continue;
                put (at + m[i].row, tr, harm (at + m[i].row, m[i].note), inst, juce::jlimit (1, 0x80, (int) ((float) m[i].vol * vs)));
                off (at + m[i].row + m[i].len, tr);
            }
        }
        // ---- drums
        void kick4 (int bar, int vol = 0x7c) { for (int s : { 0, 4, 8, 12 }) put (bar * 16 + s, TKick, 60, Kick, s == 0 ? vol : vol - 6); }
        void back (int bar) { for (int s : { 4, 12 }) { put (bar * 16 + s, TSnare, 60, Snare, 0x70); put (bar * 16 + s, TClap, 60, Clap, 0x5c); } }
        void hats (int bar) { for (int s : { 2, 6, 10, 14 }) put (bar * 16 + s, THat, 60, Hat, s == 14 ? 0x54 : 0x4c); }
        void ohats (int bar) { for (int s : { 2, 6, 10, 14 }) put (bar * 16 + s, TOHat, 60, OHat, 0x48); }
        void shaker (int bar, int vol = 0x44) { for (int s = 0; s < 16; ++s) put (bar * 16 + s, TShaker, 60, Shaker, s % 2 == 1 ? vol : vol - 0x14); }
        void roll (int bar, int from, int step = 1)   // a snare run that grows, retriggered at the end
        {
            for (int s = from; s < 16; s += step)
                put (bar * 16 + s, TSnare, 60, Snare, 0x30 + (0x48 * (s - from)) / juce::jmax (1, 15 - from), s >= 14 ? 'E' : 0, s >= 14 ? 0x93 : 0);
        }
        // ---- bass
        void bassRoll (int bar)   // the low root on the one, then off-beat pairs an octave up (the kick sits in the holes)
        {
            const int b = bar * 16;
            put (b, TBass, chord (b).bass, Bass, 0x78); off (b + 1, TBass);
            for (int s : { 2, 3, 6, 7, 10, 11, 14, 15 }) put (b + s, TBass, chord (b + s).bass + 12, Bass, s % 2 == 0 ? 0x70 : 0x5c);
            for (int s : { 4, 8, 12 }) off (b + s, TBass);
        }
        void bassOct (int bar, bool pickup)   // octaves in sixteenths; every other bar the fifth leads into the next
        {
            const int b = bar * 16;
            for (int s = 0; s < 16; ++s)
            {
                int n = chord (b + s).bass + (s % 2 == 1 ? 12 : 0);
                if (pickup && s == 14) n = chord (b + s).bass + 7;
                if (pickup && s == 15) n = chord (b + s).bass + 19;
                put (b + s, TBass, n, Bass, s % 4 == 0 ? 0x7a : s % 2 == 0 ? 0x6a : 0x5e);
            }
        }
        void bassEighths (int bar)
        {
            const int b = bar * 16;
            for (int s = 0; s < 16; s += 2) put (b + s, TBass, chord (b + s).bass + (s % 4 == 2 ? 12 : 0), Bass, s % 4 == 0 ? 0x76 : 0x66);
        }
        void bassLong (int bar, int vol = 0x58) { const int b = bar * 16; put (b, TBass, chord (b).bass, Bass, vol); put (b + 8, TBass, chord (b + 8).bass, Bass, vol - 8); off (b + 14, TBass); }
        void bassPedal (int bar, int note, int vol, int grow = 0)
        {
            for (int s = 0; s < 16; ++s) put (bar * 16 + s, TBass, note, Bass, juce::jlimit (1, 0x80, vol + grow * s / 15 - (s % 2 == 1 ? 8 : 0)));
        }
        // ---- keys: chord stabs on the off-beat eighths, or the chord held
        void stabs (int bar, int vol = 0x50)
        {
            const int b = bar * 16;
            for (int s : { 2, 6, 10, 14 })
            {
                const auto& c = chord (b + s);
                int k = 0;
                for (int n : { c.k0, c.k1, c.k2 }) { put (b + s, TKeys + k, n, Keys, vol); off (b + s + 2, TKeys + k); ++k; }
            }
        }
        void hold (int row, int vol = 0x48)
        {
            const auto& c = chord (row);
            int k = 0;
            for (int n : { c.k0, c.k1, c.k2 }) { put (row, TKeys + k, n, Keys, vol); ++k; }
        }
        void holdChanges (int from, int to, int vol = 0x48) { for (auto& e : ch) if (e.first >= from && e.first < to) hold (e.first, vol); }
        void keysOff (int row) { for (int k = 0; k < 3; ++k) off (row, TKeys + k); }
        // ---- the arpeggio synth: six steps over sixteen, the figure turns against the beat, only notes of the chord
        void arp16 (int bar, int vol = 0x54)
        {
            const int b = bar * 16;
            for (int s = 0; s < 16; ++s)
            {
                const auto& c = chord (b + s);
                const int seq[6] = { c.k0 + 12, c.k1 + 12, c.k2 + 12, c.k0 + 24, c.k2 + 12, c.k1 + 12 };
                put (b + s, TArp, seq[(bar * 16 + s) % 6], Arp, s % 4 == 0 ? vol + 8 : s % 2 == 0 ? vol : vol - 10);
            }
        }
        void line16 (int bar, const int* n, int tr, int inst, int vol)
        {
            for (int s = 0; s < 16; ++s) { if (n[s] > 0) put (bar * 16 + s, tr, n[s], inst, s % 4 == 0 ? vol + 6 : s % 2 == 0 ? vol : vol - 8); else off (bar * 16 + s, tr); }
        }
        // ---- the glitter: the root high up, a tracker arpeggio (0xy) through the chord on every row
        void glitter (int bar, int vol = 0x44)
        {
            const int b = bar * 16;
            for (int s = 0; s < 16; ++s)
            {
                const auto& c = chord (b + s);
                const int arp = c.type == 1 || c.type == 4 ? 0x37 : c.type == 15 ? 0x36 : 0x47;
                if (s == 0 || chordId (b + s) != chordId (b + s - 1)) put (b + s, TGlitter, 84 + c.root, Glitter, vol, '0', arp);
                else fxAt (b + s, TGlitter, '0', arp);
            }
        }
        // ---- the choir: one long "aah" per chord, always the note of the chord nearest the one before
        void pad (int from, int to, int vol)
        {
            int prev = -1;
            for (auto& e : ch)
            {
                if (e.first < from || e.first >= to) continue;
                const auto& c = kVicCh[e.second];
                int best = 67, bd = 99;
                for (int n = 64; n <= 76; ++n)
                    for (int k : { c.k0, c.k1, c.k2 })
                        if (n % 12 == k % 12 && std::abs (n - (prev < 0 ? 69 : prev)) < bd) { bd = std::abs (n - (prev < 0 ? 69 : prev)); best = n; }
                if (best != prev) put (e.first, TChoir, best, Choir, vol);
                prev = best;
            }
            off (to, TChoir);
        }
        // ---- brass stabs: the top two notes of the chord an octave up on the given rows
        void brassHits (int bar, std::initializer_list<int> steps, int vol = 0x5c)
        {
            for (int s : steps)
            {
                const int r = bar * 16 + s; const auto& c = chord (r);
                put (r, TBrass, c.k2 + 12, Brass, vol); off (r + 2, TBrass);
                put (r, TBrass2, c.k1 + 12, Brass, vol - 8); off (r + 2, TBrass2);
            }
        }
        void hit (int row, bool impact = true) { put (row, TCrash, 60, Crash, 0x6c); if (impact) put (row, TImpact, 60, Impact, 0x70); }
        void level (int row, int v) { fxAt (row, TKick, 'G', juce::jlimit (0, 0x40, v)); }
        void lane (int track, int param, std::initializer_list<std::pair<float, float>> pts)
        {
            AutoLane l; l.track = track; l.param = param;
            for (auto& q : pts) l.points.push_back ({ q.first, q.second, 0.0f });
            p.lanes.push_back (std::move (l));
        }
    };
    const auto global = [fullMaster] (float level) { return juce::roundToInt (64.0f * level / fullMaster); };
    const auto everyBar = [] (std::initializer_list<int> chords)   // one chord per bar
    {
        std::vector<std::pair<int, int>> v; int r = 0;
        for (int c : chords) { v.push_back ({ r, c }); r += 16; }
        return v;
    };

    patterns.clear();
    auto section = [this] (const char* name, const char* part, int bars) -> Pattern&
    {
        patterns.emplace_back (bars * 16);
        auto& p = patterns.back();
        p.name = name; p.section = part;
        return p;
    };

    //------------------------------------------------------------------------------  Intro (8 bars): the arpeggio opens up, then the beat and a first taste of the hook
    {
        W w { section ("Intro", "Intro", 8), everyBar ({ vEm, vC, vG, vD, vEm, vC, vG, vD }) };
        w.marks();
        w.put (0, TImpact, 60, Impact, 0x60);
        for (int bar = 0; bar < 8; ++bar) w.arp16 (bar, bar < 4 ? 0x4c : 0x44);
        for (int bar = 0; bar < 4; ++bar) w.bassLong (bar, 0x50);
        w.holdChanges (0, 128, 0x3a);
        w.roll (3, 8, 2); w.put (32, TRiser, 60, Riser, 0x58);
        w.hit (64);
        for (int bar = 4; bar < 8; ++bar) { w.kick4 (bar, 0x74); w.hats (bar); w.bassEighths (bar); if (bar >= 6) w.back (bar); }
        w.play (kVicChorus, std::size (kVicChorus), 64, TLead, Lead, 0, 0.82f, 0, 64);
        w.roll (7, 12);
        w.lane (TArp, fxParamId (0, 1), { { 0, nc (900) }, { 64, nc (5000) }, { 128, nc (9000) } });
        w.lane (-1, fxParamId (0, 1), { { 0, nc (20) }, { 128, nc (20) } });
        w.level (0, global (0.8f));
    }
    //------------------------------------------------------------------------------  Groove (8 bars): the verse, i - VI - III - VII
    {
        W w { section ("Groove", "Groove", 8), everyBar ({ vEm, vC, vG, vD, vEm, vC, vG, vD }) };
        w.marks();
        w.hit (0);
        for (int bar = 0; bar < 8; ++bar)
        {
            w.kick4 (bar); w.back (bar); w.hats (bar); w.bassRoll (bar); w.stabs (bar, 0x46);
            if (bar >= 4) { w.shaker (bar, 0x38); w.arp16 (bar, 0x3c); }
        }
        w.play (kVicVerseA, std::size (kVicVerseA), 0, TLead, Lead, 0, 0.9f);
        w.put (126, TSnare, 60, Snare, 0x48); w.put (127, TSnare, 60, Snare, 0x58);
        w.keysOff (0);
        w.lane (TArp, fxParamId (0, 1), { { 0, nc (6000) }, { 128, nc (6000) } });
        w.level (0, 0x40);
    }
    //------------------------------------------------------------------------------  Groove b (8 bars): the second half of the verse, it turns to B at the end
    {
        W w { section ("Groove b", "Groove", 8), everyBar ({ vAm, vEm, vC, vD, vAm, vEm, vC, vB }) };
        w.marks();
        for (int bar = 0; bar < 8; ++bar)
        {
            w.kick4 (bar); w.back (bar); w.hats (bar); w.shaker (bar, 0x3c); w.bassRoll (bar); w.stabs (bar); w.arp16 (bar, 0x44);
            if (bar >= 4) w.put (bar * 16 + 14, TOHat, 60, OHat, 0x44);
        }
        w.play (kVicVerseB, std::size (kVicVerseB), 0, TLead, Lead, 0, 0.9f);
        w.pad (64, 128, 0x30);
        w.roll (7, 12);
        w.lane (TArp, fxParamId (0, 1), { { 0, nc (6000) }, { 128, nc (8000) } });
        w.level (0, 0x40);
    }
    //------------------------------------------------------------------------------  Lift (8 bars): half time, the melody climbs, B over a snare roll
    {
        W w { section ("Lift", "Lift", 8), everyBar ({ vC, vD, vEm, vEm, vAm, vD, vB, vB }) };
        w.marks();
        for (int bar = 0; bar < 6; ++bar)
        {
            w.put (bar * 16, TKick, 60, Kick, 0x7a); w.put (bar * 16 + 10, TKick, 60, Kick, 0x66);
            w.put (bar * 16 + 8, TSnare, 60, Snare, 0x6c); w.put (bar * 16 + 8, TClap, 60, Clap, 0x5c);
            w.hats (bar); w.bassEighths (bar); w.arp16 (bar, 0x4a);
        }
        w.holdChanges (0, 96, 0x40); w.hold (96, 0x48);
        w.play (kVicLift, std::size (kVicLift), 0, TLead, Lead);
        w.playHarm (kVicLift, std::size (kVicLift), 0, TBrass, Brass, 0.7f, 64, 128);
        w.pad (0, 128, 0x34);
        // bars 7 and 8: the floor goes, the bass and the arpeggio pulse on B, the snare rolls in eighths, then sixteenths
        w.kick4 (6, 0x70); w.roll (6, 0, 2); w.roll (7, 0);
        w.bassPedal (6, 35, 0x50, 0x10); w.bassPedal (7, 35, 0x58, 0x20);
        w.arp16 (6, 0x50); w.arp16 (7, 0x56);
        w.put (80, TRiser, 60, Riser, 0x68);
        w.lane (TArp, fxParamId (0, 1), { { 0, nc (7000) }, { 128, nc (9000) } });
        w.lane (-1, fxParamId (0, 1), { { 0, nc (20) }, { 112, nc (20) }, { 127, nc (700) } });
        w.level (0, 0x40);
    }
    //------------------------------------------------------------------------------  Anthem (8 bars, played twice): the hook, the brass a third under it, the choir behind
    const std::vector<std::pair<int, int>> anthemChords = { { 0, vEm }, { 16, vC }, { 32, vG }, { 48, vD }, { 64, vEm }, { 80, vC }, { 96, vAm }, { 104, vD }, { 112, vB } };
    {
        W w { section ("Anthem", "Anthem", 8), anthemChords };
        w.marks();
        w.hit (0); w.hit (64, false);
        for (int bar = 0; bar < 8; ++bar) { w.kick4 (bar); w.back (bar); w.hats (bar); w.shaker (bar); w.bassOct (bar, bar % 2 == 1); w.stabs (bar); w.arp16 (bar, 0x44); w.glitter (bar, 0x30); }
        w.play (kVicChorus, std::size (kVicChorus), 0, TLead, Lead);
        w.playHarm (kVicChorus, std::size (kVicChorus), 0, TBrass, Brass, 0.72f);
        w.pad (0, 128, 0x38);
        w.roll (7, 12);
        w.lane (TArp, fxParamId (0, 1), { { 0, nc (9000) }, { 128, nc (9000) } });
        w.lane (-1, fxParamId (0, 1), { { 0, nc (20) }, { 128, nc (20) } });
        w.level (0, 0x40);
    }
    //------------------------------------------------------------------------------  Drop (8 bars): the lead hammers a riff in sixteenths, the bass jumps octaves, brass hits
    {
        W w { section ("Drop", "Drop", 8), everyBar ({ vEm, vC, vG, vD, vEm, vC, vD, vB }) };
        w.marks();
        w.hit (0); w.hit (64, false);
        for (int bar = 0; bar < 8; ++bar)
        {
            w.kick4 (bar, 0x80); w.back (bar); w.ohats (bar); w.shaker (bar, 0x4c); w.bassOct (bar, bar % 2 == 1);
            w.glitter (bar, 0x3c); w.line16 (bar, kVicDrop[bar], TLead, Lead, 0x62);
            w.brassHits (bar, bar % 2 == 0 ? std::initializer_list<int> { 0, 6 } : std::initializer_list<int> { 0, 10, 12 });
        }
        w.roll (7, 12);
        w.lane (-1, fxParamId (0, 1), { { 0, nc (20) }, { 128, nc (20) } });
        w.level (0, 0x40);
    }
    //------------------------------------------------------------------------------  Breakdown (8 bars): the flute alone over the chords, then the beat creeps back
    {
        W w { section ("Breakdown", "Breakdown", 8), everyBar ({ vC, vG, vD, vEm, vAm, vG, vD, vB }) };
        w.marks();
        w.holdChanges (0, 128, 0x44);
        for (int bar = 0; bar < 8; ++bar) { w.arp16 (bar, 0x40); w.shaker (bar, bar < 4 ? 0x30 : 0x3c); }
        for (int bar = 0; bar < 4; ++bar) w.bassLong (bar, 0x4c);
        for (int bar = 4; bar < 8; ++bar) { w.kick4 (bar, 0x58 + (bar - 4) * 8); w.hats (bar); w.bassEighths (bar); }
        w.play (kVicBreak, std::size (kVicBreak), 0, TFlute, Flute, 0, 1.0f, 0, 64);
        w.play (kVicBreak, std::size (kVicBreak), 0, TLead, Lead, 0, 0.82f, 64, 128);
        w.playHarm (kVicBreak, std::size (kVicBreak), 0, TFlute, Flute, 0.85f, 64, 128);
        w.pad (0, 128, 0x30);
        w.roll (7, 0, 2); w.put (96, TRiser, 60, Riser, 0x68);
        w.off (0, TLead); w.off (0, TGlitter); w.off (0, TBrass); w.off (0, TBrass2);
        w.lane (TArp, fxParamId (0, 1), { { 0, nc (1800) }, { 64, nc (2600) }, { 128, nc (9000) } });
        w.lane (-1, fxParamId (0, 1), { { 0, nc (20) }, { 128, nc (20) } });
        w.level (0, global (0.62f));   // quieter for four bars, back up as the beat returns
        for (int r = 56; r <= 64; r += 2) w.level (r, global (0.62f + 0.28f * (float) (r - 56) / 8.0f));
    }
    //------------------------------------------------------------------------------  Climb (8 bars): it rises in thirds, the brass under it, the snare rolls into the last anthem
    {
        W w { section ("Climb", "Climb", 8), everyBar ({ vEm, vD, vG, vG, vC, vB, vEm, vB }) };
        w.marks();
        for (int bar = 0; bar < 7; ++bar)
        {
            w.kick4 (bar); w.hats (bar); w.stabs (bar); w.arp16 (bar, 0x4c);
            if (bar < 6) w.back (bar);
            if (bar >= 4) w.ohats (bar);
            if (bar < 6) w.bassEighths (bar); else w.bassOct (bar, false);
        }
        w.roll (6, 0, 2); w.roll (7, 0);
        w.bassPedal (7, 35, 0x58, 0x20); w.arp16 (7, 0x56); w.hold (112, 0x4c);
        w.play (kVicClimb, std::size (kVicClimb), 0, TLead, Lead);
        w.play (kVicClimb, std::size (kVicClimb), 0, TBrass, Brass, -12, 0.75f);
        w.playHarm (kVicClimb, std::size (kVicClimb), 0, TBrass2, Brass, 0.65f);
        w.pad (0, 128, 0x38);
        w.put (96, TRiser, 60, Riser, 0x70);
        w.lane (-1, fxParamId (0, 1), { { 0, nc (20) }, { 112, nc (20) }, { 127, nc (800) } });
        w.level (0, 0x40);
    }
    //------------------------------------------------------------------------------  Final anthem (8 bars, played twice): the hook with everything, the long notes flutter
    {
        W w { section ("Final anthem", "Final anthem", 8), anthemChords };
        w.marks();
        w.hit (0); w.hit (64, false);
        for (int bar = 0; bar < 8; ++bar) { w.kick4 (bar, 0x80); w.back (bar); w.hats (bar); w.ohats (bar); w.shaker (bar, 0x4c); w.bassOct (bar, bar % 2 == 1); w.stabs (bar, 0x54); w.arp16 (bar, 0x48); w.glitter (bar, 0x3c); }
        w.play (kVicChorus, std::size (kVicChorus), 0, TLead, Lead);
        for (auto& n : kVicChorus) if (n.len >= 6) for (int r = 1; r < n.len; ++r) w.fxAt (n.row + r, TLead, '0', 0x0c);   // the long notes flutter an octave
        w.playHarm (kVicChorus, std::size (kVicChorus), 0, TBrass, Brass, 0.8f);
        w.play (kVicChorus, std::size (kVicChorus), 0, TBrass2, Brass, -12, 0.62f);
        w.pad (0, 128, 0x40);
        w.roll (7, 12);
        w.lane (TArp, fxParamId (0, 1), { { 0, nc (9000) }, { 128, nc (9000) } });
        w.lane (-1, fxParamId (0, 1), { { 0, nc (20) }, { 128, nc (20) } });
        w.level (0, 0x40);
    }
    //------------------------------------------------------------------------------  Coda (4 bars): C - D - B - Em, the lead spells the chords out
    {
        W w { section ("Coda", "Coda", 4), everyBar ({ vC, vD, vB, vEm }) };
        w.marks();
        w.hit (0);
        for (int bar = 0; bar < 4; ++bar) { w.kick4 (bar); w.back (bar); w.hats (bar); w.shaker (bar, 0x40); w.bassOct (bar, false); w.stabs (bar); w.arp16 (bar, 0x48); w.glitter (bar, 0x38); }
        w.play (kVicCoda, std::size (kVicCoda), 0, TLead, Lead);
        w.playHarm (kVicCoda, std::size (kVicCoda), 0, TBrass, Brass, 0.75f);
        w.pad (0, 64, 0x3c);
        w.put (62, TKick, 60, Kick, 0x6c); w.put (63, TKick, 60, Kick, 0x74);
        w.off (0, TBrass2);
        w.level (0, 0x40);
    }
    //------------------------------------------------------------------------------  Outro (4 bars): a last line down to E, the chord rings out
    {
        W w { section ("Outro", "Outro", 4), { { 0, vC }, { 16, vD }, { 32, vEm } } };
        w.marks();
        for (int bar = 0; bar < 2; ++bar) { w.put (bar * 16, TKick, 60, Kick, 0x76); w.put (bar * 16 + 8, TKick, 60, Kick, 0x6c); w.put (bar * 16 + 8, TSnare, 60, Snare, 0x5c); w.hats (bar); w.arp16 (bar, 0x44 - bar * 8); }
        w.put (0, TBass, 36, Bass, 0x70); w.put (16, TBass, 38, Bass, 0x70); w.put (32, TBass, 28, Bass, 0x6c); w.off (60, TBass); w.off (32, TArp);
        w.holdChanges (0, 64, 0x48); w.keysOff (62);
        w.play (kVicOutro, std::size (kVicOutro), 0, TLead, Lead);
        w.playHarm (kVicOutro, std::size (kVicOutro), 0, TBrass, Brass, 0.7f);
        w.put (32, TKick, 60, Kick, 0x7c); w.hit (32);
        w.pad (0, 62, 0x3c);
        w.off (0, TGlitter); w.off (0, TBrass2);
        // it rings out: the global volume falls over the last bar
        w.level (0, 0x40);
        for (int r = 48; r < 64; ++r) w.level (r, global (0.9f * (1.0f - (float) (r - 47) / 16.0f)));
    }
    order = { 0, 1, 2, 3, 4, 4, 5, 6, 7, 8, 8, 9, 10 };

    //==============================================================================  the Visual synth: a show that follows the song
    // The show tells a little story: an old games console boots up, drives through a neon arcade at night, lifts off, wins in fireworks, crashes into a
    // storm of crushed bits, wakes up in a watercolour dawn, climbs through a vortex, wins again in every colour, and ends on "game over" in big pixels.
    // Every section has three layers and up to three filters, and looks that take turns while it plays; every part of the band moves something of its own.
    visual = visPreset (15);   // "Retro pixels": the look of the free mode
    visual.set (vpPixel, 0.3f); visual.set (vpScanlines, 0.35f);
    auto& r = visualRig;
    r.reset();
    r.mode = 1;                                                        // follow the song: a look per section
    r.text.on = true; r.text.title = title; r.text.artist = "M-Track3r demo song"; r.text.shown = 0; r.text.place = 1;
    r.soft = 2; r.evolve = 0.1f;
    r.onBreak = 1; r.onReturn = 1; r.onFill = 3;                       // calm down when the kick stops, a flash when it comes back, a colour jump on the fills
    r.autoTransition = 4; r.vTransition = 4;
    r.lfos[2] = { 1, 6 };                                              // a triangle over 4 bars
    r.lfos[3] = { 4, 1 };                                              // a random step on every half beat
    r.macros[5].name = "Crush";
    r.macros[5].links = { { vpPosterize, 0.5f }, { vpScanlines, 0.4f }, { vpGlitch, 0.3f }, { vpChroma, 0.2f } };
    // what the band does to the picture (amount of the range, attack and release in ms, 1 = a step on every hit)
    r.routes = {
        { kVisSrcTrack + TKick, vpZoom, 0.1f, 0.0f, 150.0f, 0 },       // the kick pushes the picture
        { kVisSrcTrack + TKick, vpFisheye, 0.12f, 0.0f, 160.0f, 0 },   // ... and bulges it
        { kVisSrcTrack + TSnare, vpChroma, 0.4f, 0.0f, 140.0f, 0 },    // the snare splits the colours
        { kVisSrcTrack + TSnare, vpGlitch, 0.12f, 0.0f, 90.0f, 0 },
        { kVisSrcTrack + THat, vpGrain, 0.25f, 0.0f, 60.0f, 0 },
        { kVisSrcTrack + TBass, vpWarp, 0.12f, 0.0f, 250.0f, 0 },
        { kVisSrcTrack + TLead, vpGlow, 0.2f, 5.0f, 220.0f, 0 },       // the hook lights it up
        { kVisSrcTrack + TLead, vpEchoHue, 0.35f, 10.0f, 400.0f, 0 },  // ... and colours the trails behind it
        { kVisSrcTrack + TArp, vpDetail, 0.12f, 0.0f, 80.0f, 0 },      // the arpeggio makes the scene finer on every note
        { kVisSrcTrack + TGlitter, vpPosterize, 0.18f, 0.0f, 100.0f, 0 },
        { kVisSrcTrack + TChoir, vpRays, 0.3f, 40.0f, 600.0f, 0 },     // the choir sends rays out
        { kVisSrcTrack + TChoir, vpMist, 0.25f, 200.0f, 1200.0f, 0 },
        { kVisSrcTrack + TBrass, vpStreaks, 0.35f, 10.0f, 300.0f, 0 },
        { kVisSrcTrack + TFlute, vpDust, 0.6f, 50.0f, 900.0f, 0 },     // the flute fills the air with motes of light
        { kVisSrcTrack + TRiser, vpTwist, 0.45f, 1500.0f, 300.0f, 0 }, // the riser winds the picture up
        { kVisSrcTrack + TImpact, vpBright, 0.25f, 0.0f, 400.0f, 0 },
        { kVisSrcTrack + TCrash, vpEdges, 0.45f, 0.0f, 700.0f, 0 },    // the crashes draw the picture in outlines for a moment
        { kVisSrcLfo3, vpHue, 0.05f, 0.0f, 180.0f, 0 },
        { kVisSrcLfo4, vpEchoRotate, 0.08f, 0.0f, 120.0f, 0 },
        { kVisSrcDrift1, vpDriftX, 0.12f, 0.0f, 180.0f, 0 },
        { kVisSrcDrift2, vpSpin, 0.08f, 0.0f, 180.0f, 0 },
    };
    // a look from the plain settings
    const auto look = [] (std::initializer_list<std::pair<int, float>> set)
    {
        VisualSettings s;
        for (auto& q : set) s.set (q.first, q.second);
        return s;
    };
    const auto addLook = [&r] (const char* section, const char* lookName, const VisualSettings& l, int transition, int length, float energy, int drop, int build) -> VisSectionLook&
    {
        VisSectionLook s; s.section = section; s.lookName = lookName; s.look = l;
        s.transition = transition; s.length = length; s.energy = energy; s.drop = drop; s.build = build; s.curve = 1;
        r.sections.push_back (s);
        return r.sections.back();
    };
    const auto variant = [] (VisSectionLook& s, const char* name, std::initializer_list<std::pair<int, float>> set, int every)
    {
        VisVariant v; v.name = name; v.look = s.look;
        for (auto& q : set) v.look.set (q.first, q.second);
        s.variants.push_back (v); s.varEvery = every;
    };
    // scenes: 0 tunnel, 2 spectrum bars, 3 oscilloscope, 5 star flight, 6 neon horizon, 9 hex pulse, 10 vortex, 12 mountains, 15 spectrum city, 16 gyroid cave,
    // 18 galaxy, 25 fireworks, 26 aurora, 27 ocean, 29 truchet maze, 30 cells, 31 lightning, 36 mandala, 38 wire terrain, 39 bubbles, 40 circuit, 42 spectrogram
    // palettes: 0 aurora, 1 neon, 2 fire, 3 ocean, 4 sunset, 5 toxic, 6 ice, 7 candy, 8 monochrome, 9 gold, 10 vapor, 11 rainbow
    // filters: 1 datamosh, 3 RGB shred, 14 zoom blur, 16 bit crush, 19 pixel explosion, 26 bit rot, 27 collapse, 29 CRT screen, 32 glyph storm, 33 screen flash,
    // 36 teletext, 39 stained glass, 44 lens flare, 45 bokeh, 47 light leaks, 50 Droste, 51 tiny planet, 52 whirlpool, 53 interlace, 54 LED wall, 56 watercolour
    // blends: 0 crossfade, 1 add, 2 multiply, 3 difference, 4 screen; masks: 0 everywhere, 1 middle, 2 edges, 3 left / right, 4 bands, 5 dark, 6 bright
    // transitions: 0 cut, 1 crossfade, 2 white flash, 3 zoom through, 4 glitch wipe, 5 ink bleed, 6 shatter, 7 luma, 8 circle, 9 wipe, 10 liquid morph, 11 pixel dissolve
    // lengths: 0 1 beat, 1 2 beats, 2 1 bar, 3 2 bars; drops: 1 white flash, 2 zoom punch, 3 glitch burst, 4 black then flash; builds: 1 2 bars, 2 4 bars; every: 0 2 bars, 1 4 bars
    {   // the console boots: a scope and a spectrogram on a CRT, then the synthwave road when the beat starts
        auto& s = addLook ("Intro", "Power on", look ({ { vpScene, 3 }, { vpLayer2, 1 + 42 }, { vpBlend, 1 }, { vpMix, 0.55f }, { vpMask2, 4 }, { vpPalette, 5 },
                                                        { vpScanlines, 0.55f }, { vpFx1, 29 }, { vpFx1Amt, 0.8f }, { vpFx1Beat, 0.0f }, { vpFx2, 36 }, { vpFx2Amt, 0.25f }, { vpFx2Beat, 0.6f },
                                                        { vpGlow, 0.5f }, { vpTrails, 0.5f }, { vpSpeed, 0.7f }, { vpFilm, 0.2f } }), 1, 2, 0.3f, 0, 0);
        variant (s, "Synthwave road", { { vpScene, 6 }, { vpLayer2, 1 + 2 }, { vpBlend, 4 }, { vpMix, 0.4f }, { vpMask2, 5 }, { vpPalette, 10 }, { vpFx2, 0 },
                                        { vpFx1Amt, 0.45f }, { vpScanlines, 0.35f }, { vpStreaks, 0.3f }, { vpSpeed, 1.0f } }, 1);
    }
    {   // a neon arcade at night: the city of the spectrum, circuits in its shadows, a maze round the edges
        auto& s = addLook ("Groove", "Night arcade", look ({ { vpScene, 15 }, { vpPalette, 1 }, { vpLayer2, 1 + 40 }, { vpBlend, 4 }, { vpMix, 0.45f }, { vpMask2, 5 },
                                                             { vpLayer3, 1 + 29 }, { vpBlend3, 1 }, { vpMix3, 0.25f }, { vpMask3, 2 },
                                                             { vpFx1, 54 }, { vpFx1Amt, 0.3f }, { vpFx1Beat, 0.2f }, { vpFx2, 16 }, { vpFx2Amt, 0.3f }, { vpFx2Beat, 0.7f },
                                                             { vpGrade, 4 }, { vpGlow, 0.45f }, { vpStreaks, 0.25f }, { vpSpeed, 0.9f } }), 4, 2, 0.55f, 2, 0);
        variant (s, "Circuit board", { { vpScene, 40 }, { vpPalette, 5 }, { vpLayer2, 1 + 30 }, { vpBlend, 1 }, { vpMix, 0.35f }, { vpMask2, 4 }, { vpGrade, 0 } }, 1);
        variant (s, "Wire drive", { { vpScene, 38 }, { vpPalette, 10 }, { vpLayer2, 1 + 6 }, { vpBlend, 4 }, { vpMix, 0.5f }, { vpMask2, 6 }, { vpFx1, 53 }, { vpSpeed, 1.3f } }, 1);
        variant (s, "Hex arcade", { { vpScene, 9 }, { vpPalette, 7 }, { vpLayer2, 1 + 2 }, { vpBlend, 1 }, { vpMix, 0.4f }, { vpMask2, 4 }, { vpTile, 2 }, { vpFx1, 18 }, { vpFx1Amt, 0.25f } }, 1);
    }
    {   // lift-off: stars rush past over a wire floor, then the tunnel of hyperspace
        auto& s = addLook ("Lift", "Lift-off", look ({ { vpScene, 5 }, { vpPalette, 6 }, { vpLayer2, 1 + 38 }, { vpBlend, 1 }, { vpMix, 0.45f }, { vpMask2, 4 },
                                                       { vpFx1, 14 }, { vpFx1Amt, 0.35f }, { vpFx1Beat, 0.8f }, { vpFx2, 44 }, { vpFx2Amt, 0.4f }, { vpFx2Beat, 0.2f },
                                                       { vpRays, 0.45f }, { vpSpeed, 1.6f }, { vpTrails, 0.55f }, { vpEchoZoom, 0.4f }, { vpGrade, 3 } }), 3, 2, 0.65f, 2, 0);
        variant (s, "Hyperspace", { { vpScene, 0 }, { vpPalette, 1 }, { vpLayer2, 1 + 5 }, { vpMask2, 1 }, { vpFx1, 50 }, { vpFx1Amt, 0.3f }, { vpSpeed, 2.0f } }, 1);
    }
    {   // victory: fireworks in gold through a mandala, light streaks like stars, a flash on every downbeat
        auto& s = addLook ("Anthem", "Victory fireworks", look ({ { vpScene, 25 }, { vpPalette, 9 }, { vpLayer2, 1 + 36 }, { vpBlend, 0 }, { vpMix, 0.4f }, { vpMask2, 1 },
                                                                  { vpLayer3, 1 + 15 }, { vpBlend3, 0 }, { vpMix3, 0.3f }, { vpMask3, 4 },
                                                                  { vpFx1, 44 }, { vpFx1Amt, 0.25f }, { vpFx1Beat, 0.3f }, { vpFx2, 47 }, { vpFx2Amt, 0.25f }, { vpFx2Beat, 0.3f },
                                                                  { vpBright, 0.8f }, { vpContrast, 1.2f }, { vpFlash, 0.08f }, { vpTrails, 0.25f },
                                                                  { vpGlow, 0.3f }, { vpStreaks, 0.3f }, { vpStreakShape, 2 }, { vpRays, 0.12f }, { vpGrade, 2 } }), 2, 0, 0.85f, 1, 1);
        variant (s, "Gold mandala", { { vpScene, 36 }, { vpLayer2, 1 + 25 }, { vpMask2, 0 }, { vpMix, 0.5f } }, 1);
        variant (s, "Stained glass hero", { { vpScene, 18 }, { vpPalette, 7 }, { vpFx1, 39 }, { vpFx1Amt, 0.45f }, { vpFx1Beat, 0.0f } }, 1);
        variant (s, "Confetti city", { { vpScene, 15 }, { vpPalette, 1 }, { vpLayer2, 1 + 25 }, { vpBlend, 0 }, { vpMix, 0.45f }, { vpMask2, 0 }, { vpLayer3, 0 }, { vpBright, 0.75f } }, 1);
    }
    {   // the crash: a tunnel and a maze cancel each other out, lightning, the picture crushed to bits, and every two bars a new kind of broken
        auto& s = addLook ("Drop", "Bit storm", look ({ { vpScene, 0 }, { vpPalette, 5 }, { vpLayer2, 1 + 29 }, { vpBlend, 3 }, { vpMix, 0.5f }, { vpMask2, 0 },
                                                        { vpLayer3, 1 + 31 }, { vpBlend3, 1 }, { vpMix3, 0.5f }, { vpMask3, 0 },
                                                        { vpFx1, 16 }, { vpFx1Amt, 0.5f }, { vpFx1Beat, 0.7f }, { vpFx2, 3 }, { vpFx2Amt, 0.4f }, { vpFx2Beat, 0.9f },
                                                        { vpFx3, 32 }, { vpFx3Amt, 0.3f }, { vpFx3Beat, 1.0f },
                                                        { vpGlitch, 0.35f }, { vpChroma, 0.5f }, { vpPosterize, 0.35f }, { vpSpeed, 1.5f } }), 0, 0, 1.0f, 3, 1);
        variant (s, "Hex glyphs", { { vpScene, 9 }, { vpPalette, 1 }, { vpLayer2, 1 + 2 }, { vpFx1, 30 } }, 0);
        variant (s, "Datamosh vortex", { { vpScene, 10 }, { vpPalette, 2 }, { vpFx1, 1 }, { vpFx1Amt, 0.55f } }, 0);
        variant (s, "Pixel explosion", { { vpScene, 0 }, { vpPalette, 7 }, { vpInvert, 1 }, { vpFx1, 19 }, { vpFx1Amt, 0.5f }, { vpFx1Beat, 1.0f } }, 0);
    }
    {   // after the storm: a dawn in watercolour, the aurora over the sea, mist and motes of light (the flute)
        auto& s = addLook ("Breakdown", "Watercolour dawn", look ({ { vpScene, 26 }, { vpPalette, 0 }, { vpLayer2, 1 + 27 }, { vpBlend, 4 }, { vpMix, 0.5f }, { vpMask2, 5 },
                                                                    { vpFx1, 45 }, { vpFx1Amt, 0.4f }, { vpFx1Beat, 0.0f }, { vpFx2, 56 }, { vpFx2Amt, 0.22f }, { vpFx2Beat, 0.0f },
                                                                    { vpMist, 0.45f }, { vpDust, 0.5f }, { vpFocus, 0.3f }, { vpSpeed, 0.5f }, { vpTrails, 0.65f },
                                                                    { vpFilm, 0.5f }, { vpGrade, 3 }, { vpPunch, 0.1f }, { vpFlash, 0.0f } }), 5, 2, 0.25f, 0, 0);
        s.evolve = 0.4f;
        variant (s, "Sunrise bubbles", { { vpPalette, 4 }, { vpLayer2, 1 + 39 }, { vpMask2, 6 }, { vpGrade, 2 }, { vpPunch, 0.3f }, { vpSpeed, 0.8f } }, 1);
    }
    {   // the climb: down a burning vortex into a cave of light, the picture keeps falling into itself (Droste)
        auto& s = addLook ("Climb", "Into the vortex", look ({ { vpScene, 10 }, { vpPalette, 2 }, { vpLayer2, 1 + 16 }, { vpBlend, 1 }, { vpMix, 0.4f }, { vpMask2, 1 },
                                                               { vpFx1, 52 }, { vpFx1Amt, 0.35f }, { vpFx1Beat, 0.3f }, { vpFx2, 50 }, { vpFx2Amt, 0.3f }, { vpFx2Beat, 0.6f },
                                                               { vpFx3, 14 }, { vpFx3Amt, 0.3f }, { vpFx3Beat, 0.8f },
                                                               { vpTwist, 0.25f }, { vpRays, 0.4f }, { vpStreaks, 0.3f }, { vpSpeed, 1.4f } }), 3, 2, 0.75f, 2, 0);
        s.evolve = 0.25f;
        variant (s, "Hot core", { { vpScene, 0 }, { vpPalette, 4 }, { vpLayer3, 1 + 31 }, { vpBlend3, 1 }, { vpMix3, 0.4f } }, 0);
        variant (s, "Candy spiral", { { vpScene, 10 }, { vpPalette, 7 }, { vpLayer2, 1 + 21 }, { vpTwist, 0.45f } }, 0);
        variant (s, "Storm eye", { { vpScene, 16 }, { vpPalette, 11 }, { vpLayer2, 1 + 31 }, { vpMix, 0.5f }, { vpFx2Amt, 0.45f } }, 0);
    }
    {   // the last anthem: everything in rainbow, a mandala of fireworks on a galaxy, and once the whole world as a tiny planet
        auto& s = addLook ("Final anthem", "Rainbow triumph", look ({ { vpScene, 36 }, { vpPalette, 11 }, { vpLayer2, 1 + 25 }, { vpBlend, 0 }, { vpMix, 0.45f }, { vpMask2, 0 },
                                                                      { vpLayer3, 1 + 18 }, { vpBlend3, 0 }, { vpMix3, 0.3f }, { vpMask3, 2 },
                                                                      { vpFx1, 47 }, { vpFx1Amt, 0.25f }, { vpFx1Beat, 0.3f }, { vpFx2, 44 }, { vpFx2Amt, 0.25f }, { vpFx2Beat, 0.3f },
                                                                      { vpBright, 0.8f }, { vpContrast, 1.2f }, { vpFlash, 0.08f }, { vpTrails, 0.25f },
                                                                      { vpGlow, 0.35f }, { vpStreaks, 0.35f }, { vpStreakShape, 2 }, { vpRays, 0.15f } }), 2, 0, 1.0f, 4, 2);
        variant (s, "Gold city", { { vpScene, 15 }, { vpPalette, 9 }, { vpLayer3, 0 } }, 1);
        variant (s, "Tiny planet", { { vpScene, 38 }, { vpPalette, 11 }, { vpFx1, 51 }, { vpFx1Amt, 0.75f }, { vpFx1Beat, 0.0f }, { vpLayer2, 1 + 25 } }, 1);
        variant (s, "Confetti", { { vpScene, 25 }, { vpPalette, 7 }, { vpLayer2, 1 + 18 }, { vpMix, 0.4f }, { vpBright, 0.65f }, { vpFx1Amt, 0.15f } }, 1);
    }
    addLook ("Coda", "Sunset lap", look ({ { vpScene, 6 }, { vpPalette, 4 }, { vpLayer2, 1 + 12 }, { vpBlend, 4 }, { vpMix, 0.4f }, { vpMask2, 5 },
                                           { vpFx1, 47 }, { vpFx1Amt, 0.5f }, { vpFx1Beat, 0.2f }, { vpFx2, 53 }, { vpFx2Amt, 0.2f }, { vpFx2Beat, 0.5f },
                                           { vpFilm, 0.45f }, { vpGrade, 2 }, { vpStreaks, 0.35f } }), 1, 2, 0.6f, 0, 0);
    // game over: the city in black and white on a dying screen, eaten by bit rot, and the pixels grow until it is gone
    addLook ("Outro", "Game over", look ({ { vpScene, 15 }, { vpPalette, 8 }, { vpSat, 0.4f }, { vpFx1, 29 }, { vpFx1Amt, 0.8f }, { vpFx1Beat, 0.0f },
                                           { vpFx2, 26 }, { vpFx2Amt, 0.45f }, { vpFx2Beat, 0.0f }, { vpFx3, 27 }, { vpFx3Amt, 0.35f }, { vpFx3Beat, 0.0f },
                                           { vpPosterize, 0.55f }, { vpScanlines, 0.6f }, { vpSpeed, 0.5f } }), 11, 2, 0.2f, 0, 0);
    // lanes over the whole song (beats; the sections start at 0 Intro, 32 Groove, 96 Lift, 128 Anthem, 192 Drop, 224 Breakdown, 256 Climb, 288 Final anthem,
    // 352 Coda, 368 Outro, the end at 384): the pixels of the boot and of the end, the kaleidoscope of the anthems, and five macros
    const auto vlane = [&r] (int target, std::initializer_list<std::pair<double, float>> pts)
    {
        VisLane l; l.target = target;
        for (auto& q : pts) l.points.push_back ({ q.first, q.second });
        r.lanes.push_back (l);
    };
    vlane (vpPixel, { { 0, 0.6f }, { 16, 0.4f }, { 30, 0.2f }, { 32, 0.12f }, { 96, 0.08f }, { 128, 0.05f }, { 192, 0.2f }, { 224, 0.0f }, { 256, 0.03f },
                      { 288, 0.05f }, { 352, 0.12f }, { 368, 0.15f }, { 376, 0.35f }, { 384, 0.9f } });
    vlane (vpKaleido, { { 0, 0.0f }, { 127.9, 0.0f }, { 128, 6.0f / 16.0f }, { 191.9, 6.0f / 16.0f }, { 192, 0.0f }, { 287.9, 0.0f }, { 288, 8.0f / 16.0f },
                        { 351.9, 12.0f / 16.0f }, { 352, 0.0f } });
    vlane (kVisLaneMacro + 1, { { 0, 0.3f }, { 96, 0.35f }, { 128, 0.45f }, { 188, 0.6f }, { 192, 0.85f }, { 223, 0.85f }, { 224, 0.3f }, { 256, 0.45f }, { 286, 0.7f }, { 288, 0.8f }, { 352, 0.55f }, { 368, 0.4f }, { 384, 0.2f } });
    vlane (kVisLaneMacro + 3, { { 0, 0.5f }, { 224, 0.5f }, { 228, 0.8f }, { 252, 0.75f }, { 256, 0.55f }, { 384, 0.6f } });
    vlane (kVisLaneMacro + 4, { { 0, 0.45f }, { 96, 0.55f }, { 128, 0.6f }, { 192, 0.7f }, { 224, 0.3f }, { 256, 0.5f }, { 286, 0.95f }, { 288, 0.65f }, { 352, 0.5f }, { 368, 0.35f }, { 384, 0.2f } });
    vlane (kVisLaneMacro + 5, { { 0, 0.7f }, { 32, 0.5f }, { 96, 0.4f }, { 188, 0.6f }, { 192, 0.8f }, { 224, 0.35f }, { 288, 0.5f }, { 368, 0.6f }, { 384, 0.95f } });
    vlane (kVisLaneMacro + 6, { { 0, 0.4f }, { 120, 0.45f }, { 128, 0.6f }, { 192, 0.55f }, { 224, 0.5f }, { 288, 0.62f }, { 384, 0.5f } });
}
