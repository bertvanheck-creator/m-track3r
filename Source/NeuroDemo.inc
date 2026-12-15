// Included from Song.cpp: Song::initNeuroDemo, "Ferrofluid" (0.3.238): neurofunk, 174 BPM, F minor, 132 bars (3:02).
// All its sounds are samples made for it by tools/render_neuro_samples.py (assets/neuro; the OGG copies in assets/neuro/ogg are embedded in the program): layered drums, five resampled
// basses with one render per note, a sub, pad chords and effects. The drums go through the "Drums" group rack, the basses through the "Bass" rack.
// Two-bar drum grids (A, B, C) and six two-bar bass phrases (P1 .. P6) are combined into eight-bar parts.

// One sample of the demo as a zone (48 kHz, its two channels played apart when it has two)
static SampleZone neuroZone (const juce::String& file, int root, int keyLo, int keyHi)
{
    SampleZone z;
    z.name = file;
    z.root = root; z.keyLo = keyLo; z.keyHi = keyHi;
    z.sampleRate = 48000.0;
    int bytes = 0;
    std::unique_ptr<juce::AudioFormat> format;
    // (0.3.255: OGG, a quarter of the size; the drum hits are still WAV, their attacks stay exact)
    const char* data = NeuroData::getNamedResource ((file + "_ogg").toRawUTF8(), bytes);
    if (data != nullptr) format = std::make_unique<juce::OggVorbisAudioFormat>();
    else { data = NeuroData::getNamedResource ((file + "_wav").toRawUTF8(), bytes); format = std::make_unique<juce::WavAudioFormat>(); }
    if (data != nullptr)
    {
        std::unique_ptr<juce::AudioFormatReader> r (format->createReaderFor (new juce::MemoryInputStream (data, (size_t) bytes, false), true));
        if (r != nullptr)
        {
            z.sample.setSize ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&z.sample, 0, (int) r->lengthInSamples, 0, true, true);
        }
    }
    jassert (z.sample.getNumSamples() > 0);
    z.stereo = z.sample.getNumChannels() > 1;
    return z;
}

// dev (--neuro-ogg <folder>): packs assets/neuro/*.wav as OGG in the folder's "ogg" folder, which is what the program embeds (0.3.255: a smaller installer). Run it after tools/render_neuro_samples.py.
void packNeuroSamples (const juce::File& dir, int quality)
{
    dir.getChildFile ("ogg").createDirectory();
    juce::String log;
    juce::WavAudioFormat wav; juce::OggVorbisAudioFormat ogg;
    for (auto& f : dir.findChildFiles (juce::File::findFiles, false, "*.wav"))
    {
        const auto base = f.getFileNameWithoutExtension();
        if (base.startsWith ("kick") || base.startsWith ("snare") || base.startsWith ("hat") || base == "openhat" || base == "shaker") continue;   // (stay WAV)
        std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (f.createInputStream().release(), true));
        if (r == nullptr) { log << f.getFileName() << " not readable FAIL" << juce::newLine; continue; }
        const int n = (int) r->lengthInSamples, ch = (int) r->numChannels;
        juce::AudioBuffer<float> a (ch, n), b (ch, n);
        r->read (&a, 0, n, 0, true, true);
        auto out = dir.getChildFile ("ogg/" + f.getFileNameWithoutExtension() + ".ogg");
        out.deleteFile();
        {
            auto os = out.createOutputStream();
            std::unique_ptr<juce::AudioFormatWriter> w (ogg.createWriterFor (os.get(), r->sampleRate, (unsigned) ch, 16, {}, quality));
            if (w == nullptr) { log << f.getFileName() << " not writable FAIL" << juce::newLine; continue; }
            os.release();
            w->writeFromAudioSampleBuffer (a, 0, n);
        }
        std::unique_ptr<juce::AudioFormatReader> o (ogg.createReaderFor (out.createInputStream().release(), true));
        if (o == nullptr) { log << f.getFileName() << " OGG not readable FAIL" << juce::newLine; continue; }
        b.clear();
        o->read (&b, 0, juce::jmin (n, (int) o->lengthInSamples), 0, true, true);
        double sig = 0.0, err = 0.0;
        for (int c = 0; c < ch; ++c)
            for (int i = 0; i < n; ++i) { const double x = a.getSample (c, i), d = b.getSample (c, i) - x; sig += x * x; err += d * d; }
        log << f.getFileNameWithoutExtension() << " " << f.getSize() << " -> " << out.getSize() << ", length " << n << " / " << (int) o->lengthInSamples
            << ", " << juce::String (10.0 * std::log10 (juce::jmax (1.0e-20, sig) / juce::jmax (1.0e-20, err)), 1) << " dB" << juce::newLine;
    }
    dir.getChildFile ("ogg/log.txt").replaceWithText (log);
}

static Instrument neuroSampler (const juce::String& name, std::vector<SampleZone>&& zones, float attack, float release)
{
    Instrument in;
    in.type = Instrument::Sampler;
    in.name = name;
    in.gain = 1.0f;
    in.zones = std::make_shared<const std::vector<SampleZone>> (std::move (zones));
    in.attack = attack; in.decay = 0.1f; in.sustain = 1.0f; in.release = release;
    return in;
}

// A drum: three or four slightly different hits on keys 48 .. 51, a ghost hit on 52, the main hit on 60 (and above, for the pitched fills)
static Instrument neuroDrum (const juce::String& name, const juce::String& file)
{
    std::vector<SampleZone> z;
    z.push_back (neuroZone (file, 48, 0, 48));
    for (int v = 1; v < 4; ++v) z.push_back (neuroZone (file + juce::String (v), 48 + v, 48 + v, 48 + v));
    z.push_back (neuroZone (file + "_ghost", 52, 52, 52));
    z.push_back (neuroZone (file, 60, 53, 127));
    return neuroSampler (name, std::move (z), 0.0f, 0.3f);
}

// A bass: one render per note of the riffs, so the movement of its filters keeps its speed on every pitch
static Instrument neuroBass (const juce::String& name, const juce::String& file)
{
    const char* keys[] = { "F", "G", "Ab", "Bb", "C", "Db", "Eb" };
    const int note[] = { 41, 43, 44, 46, 48, 49, 51 };
    const int lo[] = { 0, 43, 44, 46, 48, 49, 51 };
    std::vector<SampleZone> z;
    for (int i = 0; i < 7; ++i) z.push_back (neuroZone (file + "_" + keys[i], note[i], lo[i], i < 6 ? lo[i + 1] - 1 : 127));
    return neuroSampler (name, std::move (z), 0.002f, 0.012f);
}

void Song::initNeuroDemo()
{
    initEmpty();
    title = "Ferrofluid";
    bpm = 174.0f; lpb = 4; ticks = 12; numTracks = 17; masterVol = 1.0f;   // a tick is 7.2 ms: E96 = 32nds, E93 = 64ths
    scaleRoot = 5;
    instruments.clear();

    enum { Kick, Snare, Hat, OHat, Ride, Shaker, Reese, Growl, Vowel, Comb, Screech, Sub, Pad, Riser, Impact, RevMetal, RevSnare, Shred, Gun, Tape,
           ReeseL, GrowlL, VowelL, CombL };   // (the long renders of the basses, for notes of three steps and more)
    auto one = [] (const juce::String& name, const char* file, float attack, float release)
    { std::vector<SampleZone> z; z.push_back (neuroZone (file, 60, 0, 127)); return neuroSampler (name, std::move (z), attack, release); };

    instruments.push_back (neuroDrum ("Kick", "kick"));
    instruments.push_back (neuroDrum ("Snare", "snare"));
    {
        std::vector<SampleZone> z;
        for (int v = 0; v < 4; ++v) z.push_back (neuroZone ("hat" + juce::String (v), 48 + v, v == 0 ? 0 : 48 + v, v == 3 ? 127 : 48 + v));
        instruments.push_back (neuroSampler ("Closed hat", std::move (z), 0.0f, 0.1f));
        instruments.back().chokeGroup = 1;
    }
    instruments.push_back (one ("Open hat", "openhat", 0.0f, 0.3f));
    instruments.back().chokeGroup = 1;
    instruments.push_back (one ("Ride", "ride", 0.0f, 0.5f));
    instruments.push_back (one ("Shaker", "shaker", 0.0f, 0.1f));
    instruments.push_back (neuroBass ("Reese", "reeses"));
    instruments.push_back (neuroBass ("FM growl", "growls"));
    instruments.push_back (neuroBass ("Talking bass", "vowels"));
    instruments.push_back (neuroBass ("Metal comb", "combs"));
    instruments.push_back (neuroBass ("Screech", "screechs"));
    {
        std::vector<SampleZone> z; z.push_back (neuroZone ("sub", 29, 0, 127));
        instruments.push_back (neuroSampler ("Sub", std::move (z), 0.003f, 0.014f));
    }
    {
        std::vector<SampleZone> z;
        for (int k = 0; k < 4; ++k) z.push_back (neuroZone ("pad" + juce::String (k), 60 + k, k == 0 ? 0 : 60 + k, k == 3 ? 127 : 60 + k));
        instruments.push_back (neuroSampler ("Pad chords", std::move (z), 0.0f, 0.65f));
    }
    instruments.push_back (one ("Riser", "riser", 0.01f, 0.05f));
    instruments.push_back (one ("Impact", "impact", 0.0f, 1.0f));
    instruments.push_back (one ("Reverse metal", "revmetal", 0.0f, 0.05f));
    instruments.push_back (one ("Reverse snare", "revsnare", 0.0f, 0.05f));
    instruments.push_back (one ("Glitch shredder", "glitch_shred", 0.0f, 0.02f));
    instruments.push_back (one ("Glitch machine gun", "glitch_gun", 0.0f, 0.02f));
    instruments.push_back (one ("Glitch tape stop", "glitch_tape", 0.0f, 0.02f));
    instruments.push_back (neuroBass ("Reese long", "reesel"));
    instruments.push_back (neuroBass ("FM growl long", "growll"));
    instruments.push_back (neuroBass ("Talking bass long", "vowell"));
    instruments.push_back (neuroBass ("Metal comb long", "combl"));

    //==============================================================================  tracks, mixer, effects
    enum { TKick, TSnare, TGhost, THat, TOpen, TRide, TShaker, TSub, TBass, TStab, TPadA, TPadB, TRiser, TImpact, TFx, TRev, TCtl };
    const char* names[] = { "Kick", "Snare", "Ghosts", "Hats", "Open hat", "Ride", "Shaker", "Sub", "Neuro", "Stab layer", "Pad", "Pad b", "Riser", "Impact", "Glitch", "Reverse", "Level" };
    for (int t = 0; t < numTracks; ++t) tracks[t].name = names[t];
    const int insts[] = { Kick, Snare, Snare, Hat, OHat, Ride, Shaker, Sub, Reese, Screech, Pad, Pad, Riser, Impact, Shred, RevMetal, -1 };
    for (int t = 0; t < numTracks; ++t) if (insts[t] >= 0) tracks[t].inst = insts[t];
    for (int t = 0; t < numTracks; ++t) tracks[t].vol = 0.8f;
    tracks[TBass].vol = 0.8f; tracks[TStab].vol = 0.8f; tracks[TSub].vol = 0.58f;   // the drums lead; the basses sit under them
    tracks[THat].pan = 0.12f; tracks[TOpen].pan = -0.12f; tracks[TShaker].pan = -0.2f; tracks[TRide].pan = 0.22f;

    // tone: presence for the basses, air for the snare and the metal
    auto eq = [this] (int t, float g0, float f0, float g1, float f1, float g2, float f2)
    { tracks[t].eqOn = true; tracks[t].eqGain[0] = g0; tracks[t].eqFreq[0] = f0; tracks[t].eqGain[1] = g1; tracks[t].eqFreq[1] = f1; tracks[t].eqGain[2] = g2; tracks[t].eqFreq[2] = f2; };
    eq (TBass, 1.0f, 150.0f, 7.0f, 2000.0f, 10.0f, 4200.0f);
    eq (TStab, 0.0f, 200.0f, 3.0f, 2400.0f, 4.0f, 5000.0f);
    eq (TSnare, 1.5f, 200.0f, 1.5f, 2800.0f, 0.0f, 7000.0f);
    for (int t : { THat, TOpen, TShaker, TRide }) eq (t, 0.0f, 300.0f, 3.0f, 5000.0f, 5.0f, 8500.0f);

    auto slot = [] (EffectSlot& e, int type, std::initializer_list<float> p) { resetSlot (e, type); int i = 0; for (float v : p) e.p[i++] = v; };
    // effect types: 1 filter {type, cutoff, reso}, 2 delay {beats, feedback, mix, pingpong}, 5 distort {drive, tone, mix, level},
    // 6 compress {thresh, ratio, attack, release, makeup}, 8 limiter {gain, ceiling, release}, 9 phaser {rate, depth, centre, feedback, stages, mix}

    // group racks: the drums and the basses are each glued and filtered as one
    racks[0].name = "Drums"; racks[0].group = true; racks[0].level = 1.0f;
    slot (racks[0].fx[0], 1, { 0.0f, 20000.0f, 0.7f });                      // low-pass: opens in the intro, closes in the outro (automated)
    slot (racks[0].fx[1], 6, { -10.0f, 2.5f, 12.0f, 45.0f, 1.0f });
    racks[1].name = "Bass"; racks[1].group = true; racks[1].level = 1.0f;
    slot (racks[1].fx[0], 1, { 0.0f, 20000.0f, 1.2f });                      // the mid bass low-pass of the builds (automated)
    slot (racks[1].fx[1], 6, { -14.0f, 2.0f, 8.0f, 60.0f, 5.0f });
    // sends: a short room for snare and hats, a long space for the effects
    racks[2].name = "Room"; racks[2].level = 0.6f;
    slot (racks[2].fx[0], 1, { 1.0f, 450.0f, 0.7f });
    slot (racks[2].fx[1], 13, { 2.0f, 0.35f, 9.0f, 7500.0f, 1.0f, 1.0f });
    racks[3].name = "Space"; racks[3].level = 0.6f;
    slot (racks[3].fx[0], 1, { 1.0f, 700.0f, 0.7f });
    slot (racks[3].fx[1], 13, { 1.0f, 1.8f, 21.0f, 5800.0f, 1.0f, 1.0f });

    for (int t : { TKick, TSnare, TGhost, THat, TOpen, TRide, TShaker }) tracks[t].send[0] = 1.0f;
    for (int t : { TBass, TStab }) tracks[t].send[1] = 1.0f;
    tracks[TSnare].send[2] = 0.14f; tracks[TGhost].send[2] = 0.14f; tracks[THat].send[2] = 0.07f; tracks[TShaker].send[2] = 0.07f;
    tracks[TBass].send[3] = 0.05f; tracks[TStab].send[3] = 0.15f; tracks[TFx].send[3] = 0.12f; tracks[TRev].send[3] = 0.2f; tracks[TImpact].send[3] = 0.1f;

    slot (tracks[TBass].fx[0], 9, { 2.9f, 0.7f, 900.0f, 0.3f, 4.0f, 0.0f });    // phaser: only in the second drop (automated mix)

    slot (masterFx[0], 1, { 1.0f, 25.0f, 0.7f });
    slot (masterFx[1], 6, { -10.0f, 1.5f, 25.0f, 90.0f, 0.0f });
    slot (masterFx[2], 8, { 8.0f, -0.8f, 65.0f });   // (the master fader stays at 1: it comes after the limiter)

    // sidechain: the kick and the snare make room for themselves in the sub, the basses and the pad
    mods.clear();
    auto duck = [this] (int src, int dst, float dB, float release)
    {
        const float base = tracks[dst].vol;
        ModRoute m; m.srcKind = 0; m.src = src; m.dstTrack = dst; m.param = 0;
        m.amount = valueToNorm (volumeDef(), base * juce::Decibels::decibelsToGain (-dB)) - valueToNorm (volumeDef(), base);
        m.release = release; m.attack = 0.001f; m.mode = 1; m.threshold = 0.3f;
        mods.push_back (m);
    };
    duck (TKick, TSub, 9.0f, 0.07f);  duck (TSnare, TSub, 4.0f, 0.07f);
    duck (TKick, TBass, 4.0f, 0.08f); duck (TSnare, TBass, 5.0f, 0.09f);
    duck (TKick, TPadA, 4.0f, 0.15f); duck (TKick, TPadB, 4.0f, 0.15f);

    //==============================================================================  the music
    const auto nc = [] (float hz) { return valueToNorm (effectDef (1).params[1], hz); };

    // ---- two-bar drum grids (32 steps): 'X' full, 'x' -3 dB, 'g' ghost
    struct Grid { const char *k, *s, *h, *o, *r; };   // kick, snare, closed hat, open hat, shaker
    static const Grid A { "X.........X.....X.........X.....", "....X.......X..g....X.......X...", "X.x.x...X.x.x..gX.x.x..gX.x.x...",
                          "......X.......x.......X.......x.", "..x...g...x...g...x...g...x...g." };
    static const Grid B { "X......x..X.....X..g.....X.....x", "....X......gX.......X.......X.g.", "X.xxx...X.x.x..gX.x.x...X.xxx..g",
                          "......X.......x.......x.......X.", "x.x...g.x.x...g.x.x...g.x.x...g." };
    static const Grid C { "X.........X.....X......xX.......", "....X.......X.g.....X...g.x.Xxgg", "X.x.x...X.xxx...X.xxx.xxxxxx....",
                          "......X.......x.................", "..x...g...x...g...x...x........." };

    // ---- six two-bar bass phrases: step (from 0), semitones above F1, length in steps, sound (R reese, G growl, V vowel, M comb, T screech)
    struct Bn { int step, semi, len; char s; };
    static const std::vector<Bn> P[7] = {
        { {0,0,4,'R'}, {6,0,2,'G'}, {8,0,2,'G'}, {10,3,2,'V'}, {13,0,2,'M'}, {15,10,1,'T'},
          {16,0,4,'R'}, {22,7,2,'G'}, {24,5,2,'V'}, {26,3,2,'M'}, {29,0,2,'G'}, {31,2,1,'T'} },
        { {0,0,3,'V'}, {3,0,1,'V'}, {6,3,2,'G'}, {8,0,3,'R'}, {13,7,2,'T'}, {15,5,1,'M'},
          {16,3,3,'V'}, {19,2,1,'T'}, {22,0,4,'G'}, {26,10,2,'M'}, {29,0,3,'R'} },
        { {0,0,2,'M'}, {3,0,1,'T'}, {6,3,1,'M'}, {7,2,1,'T'}, {8,0,4,'G'}, {13,10,2,'V'}, {15,7,1,'M'},
          {16,0,3,'R'}, {20,0,1,'G'}, {22,8,2,'M'}, {24,7,2,'V'}, {26,3,1,'T'}, {28,0,2,'G'}, {31,0,1,'M'} },
        { {0,0,4,'R'}, {4,0,6,'R'}, {10,3,2,'G'}, {13,2,1,'V'}, {14,0,2,'R'},
          {16,0,4,'R'}, {20,0,5,'G'}, {26,10,2,'M'}, {29,7,2,'V'}, {31,3,1,'T'} },
        { {0,0,2,'G'}, {2,0,3,'M'}, {5,3,1,'T'}, {6,0,2,'V'}, {8,7,3,'G'}, {13,5,2,'M'}, {15,3,1,'T'},
          {16,0,4,'R'}, {21,0,1,'T'}, {22,10,2,'V'}, {24,8,2,'G'}, {26,7,2,'M'}, {29,3,1,'T'}, {30,0,2,'G'} },
        { {0,0,3,'R'}, {6,0,2,'G'}, {8,3,2,'V'}, {10,5,2,'M'}, {13,7,2,'T'}, {15,10,1,'T'},
          {16,0,4,'G'}, {22,8,2,'V'}, {24,7,2,'M'}, {26,3,2,'G'}, {29,0,1,'T'} },
        // the hook of the second drop: groups of three steps against the beat
        { {0,0,2,'M'}, {3,0,2,'M'}, {6,3,2,'M'}, {9,0,3,'V'}, {13,7,2,'V'},
          {16,0,2,'G'}, {19,0,2,'G'}, {22,8,2,'G'}, {25,0,3,'R'}, {28,10,4,'R'} } };

    enum Kind { Atmos, IntroRhythm, Fore, Build1, Drop, Break, Recon, Build2, Outro, Tail };
    struct Part
    {
        const char* name; Kind kind;
        const char* drums;      // one letter per two bars
        int phrase[4];          // 1 .. 6, per two bars (0 = none)
        int fx = 0;             // the effect in the last beat: 0 none, 1 shredder, 2 machine gun, 3 tape stop
        int level = 0;          // drops: which variation (0 .. 3)
        bool second = false;    // second drop: phaser, a little hotter
    };
    static const Part parts[17] = {
        { "Atmosphere",      Atmos,       "....", { 0, 0, 0, 0 } },
        { "Intro rhythm",    IntroRhythm, "AAAA", { 0, 0, 0, 0 } },
        { "Foreshadow",      Fore,        "AAAA", { 4, 4, 2, 4 } },
        { "Build",           Build1,      "AAAA", { 4, 4, 2, 4 }, 3 },
        { "Drop 1a",         Drop,        "AABA", { 1, 1, 2, 6 }, 1, 0 },
        { "Drop 1b",         Drop,        "ABAC", { 2, 3, 1, 6 }, 2, 1 },
        { "Drop 1c",         Drop,        "AABA", { 4, 1, 3, 2 }, 0, 2 },
        { "Drop 1 turn",     Drop,        "BABC", { 3, 4, 2, 6 }, 3, 3 },
        { "Breakdown",       Break,       "....", { 0, 0, 0, 0 } },
        { "Reconstruction",  Recon,       "AAAA", { 4, 2, 4, 6 } },
        { "Build 2",         Build2,      "AAAA", { 4, 2, 4, 2 } },
        { "Drop 2a",         Drop,        "BABA", { 7, 7, 5, 6 }, 0, 0, true },
        { "Drop 2b",         Drop,        "ABBC", { 2, 5, 4, 6 }, 1, 1, true },
        { "Drop 2c",         Drop,        "AABA", { 7, 5, 7, 3 }, 0, 2, true },
        { "Final assault",   Drop,        "BABC", { 5, 3, 5, 6 }, 3, 3, true },
        { "Outro",           Outro,       "AAAA", { 4, 4, 0, 0 } },
        { "Tail",            Tail,        "..",   { 0, 0, 0, 0 } } };

    const int padMarks[4][2] = { { 5, 13 }, { 1, 3 }, { 3, 7 }, { 0, 2 } };   // Fm9, Dbmaj7, Ebsus2, C7(b9): root, chord type

    patterns.clear();
    for (int pi = 0; pi < 17; ++pi)
    {
        const Part& part = parts[pi];
        const Kind kind = part.kind;
        const int bars = kind == Tail ? 4 : 8;
        Pattern p (bars * 16);
        p.name = part.name;
        auto put = [&p] (int row, int tr, int note, int inst, int vol = kNone, char fx = 0, int fv = 0)
        {
            if (row < 0 || row >= p.numRows) return;
            auto& c = p.at (row, tr);
            c.note = note; c.inst = inst; c.vol = vol; c.fx = fx; c.fxVal = fv;
        };
        auto off = [&p] (int row, int tr) { if (row >= 0 && row < p.numRows && p.at (row, tr).note == kNone) p.at (row, tr).note = kNoteOff; };
        auto clear = [&p] (int row, int tr) { if (row >= 0 && row < p.numRows) p.at (row, tr) = Cell {}; };
        auto lane = [&p] (int track, int param, std::vector<std::pair<int, float>> pts)
        {
            AutoLane l; l.track = track; l.param = param;
            for (auto& pt : pts) l.points.push_back ({ (float) juce::jmin (pt.first, p.numRows - 1), pt.second, 0.0f });
            p.lanes.push_back (std::move (l));
        };

        const bool drop = kind == Drop;
        const bool hasPad = kind == Atmos || kind == IntroRhythm || kind == Fore || kind == Break || kind == Recon || kind == Tail || drop || kind == Build1 || kind == Build2;

        for (int bar = 0; bar < bars; ++bar)
        {
            const int b = bar * 16;
            if (bar % 2 == 0)
            {
                const int k = bar / 2;
                p.chords.push_back ({ b, padMarks[k % 4][0], padMarks[k % 4][1], -1 });
                if (hasPad)
                {
                    const int tr = k % 2 == 0 ? TPadA : TPadB;
                    const int vol = drop ? 0x30 : kind == Build1 || kind == Build2 ? 0x34 : kind == Fore || kind == Recon ? 0x40 : kind == Break ? 0x58 : 0x80;
                    put (b, tr, 60 + k % 4, Pad, vol);
                    off (b + 33, tr);
                }
            }
        }

        // ---------------- drums, two bars at a time
        for (int half = 0; half < bars / 2; ++half)
        {
            const char letter = part.drums[half];
            if (letter == '.') continue;
            const Grid& g = letter == 'A' ? A : letter == 'B' ? B : C;
            const int b = half * 32;
            for (int s = 0; s < 32; ++s)
            {
                const int row = b + s, bar = row / 16, inBar = row % 16;
                char k = g.k[s], sn = g.s[s], h = g.h[s], o = g.o[s], r = g.r[s];
                bool useRide = drop && (part.level >= 1 || part.second);

                if (kind == IntroRhythm) { if (bar < 4) k = '.'; sn = (bar >= 4 && inBar == 8) ? 'x' : '.'; o = '.'; if (bar < 4) h = inBar % 4 == 2 ? 'x' : '.'; }
                if (kind == Recon) { sn = inBar == 8 ? (bar >= 4 ? 'X' : 'x') : '.'; o = '.'; if (k != 'X') k = '.'; }
                if (kind == Build1 || kind == Build2) { if (bar >= 4) { k = '.'; o = '.'; r = '.'; sn = '.'; h = bar < 6 ? h : '.'; } }
                if (kind == Outro && bar >= 6) { sn = '.'; o = '.'; }
                if (drop && part.level == 0 && ! part.second && half < 2) useRide = false;

                const int mainVol = kind == Fore ? 0x52 : kind == IntroRhythm || kind == Recon || kind == Outro ? 0x68 : 0x80;
                auto scaled = [mainVol] (char c, int full) { return (c == 'X' ? full : full * 91 / 128) * mainVol / 128; };

                if (k == 'X') put (row, TKick, 60, Kick, mainVol);
                else if (k == 'x') put (row, TKick, 48 + (s % 4), Kick, 0x58 * mainVol / 128);
                else if (k == 'g') put (row, TKick, 52, Kick, 0x50 * mainVol / 128);

                if (sn == 'X') put (row, TSnare, 60, Snare, (row / 16) % 2 ? mainVol * 114 / 128 : mainVol);
                else if (sn == 'x') put (row, TSnare, 48 + (s % 4), Snare, scaled ('x', 128));
                else if (sn == 'g') put (row, TGhost, 52, Snare, (s % 3 == 0 ? 0x28 : 0x1a) * mainVol / 128, s % 2 ? 'E' : 0, s % 2 ? 0xD1 : 0);

                {
                    static const float hatGain[4] = { 1.0f, 0.63f, 0.79f, 0.45f };   // 0, -4, -2, -7 dB, going round
                    static const int hatLate[4] = { 1, 0, 1, 0 };                     // ticks of 7 ms
                    const int turn = (s / 2 + s % 2) % 4;
                    if (h == 'X' || h == 'x') put (row, THat, 48 + turn, Hat, juce::roundToInt ((float) scaled (h, 128) * hatGain[turn]), hatLate[turn] ? 'E' : 0, hatLate[turn] ? 0xD1 : 0);
                    else if (h == 'g') put (row, THat, 49, Hat, 0x24 * mainVol / 128, 'E', 0xD1);
                }
                if (o != '.') put (row, TOpen, 60, OHat, scaled (o, part.level == 2 && part.second ? 128 : 112));
                if (r != '.')
                {
                    const int v = r == 'x' ? 0x5c : 0x30;
                    put (row, TShaker, 60, Shaker, v * mainVol / 128 * (r == 'x' ? 128 : 110) / 128, 'E', 0xD1);
                }
                if (useRide && inBar % 2 == 0) put (row, TRide, 60, Ride, inBar % 4 == 0 ? 0x68 : 0x48);

                if (letter == 'C' && s >= 28)   // the fill climbs
                {
                    const int semis[] = { 0, 2, 5, 7 };
                    put (row, TSnare, 60 + semis[s - 28], Snare, 0x60 + (s - 28) * 10, s == 31 ? 'E' : 0, s == 31 ? 0x96 : 0);
                    clear (row, TGhost);
                }
            }
        }

        // ---------------- the basses and the sub
        for (int half = 0; half < bars / 2; ++half)
        {
            const int ph = part.phrase[half];
            if (ph == 0) continue;
            const int b = half * 32;
            const auto& notes = P[ph - 1];
            for (size_t i = 0; i < notes.size(); ++i)
            {
                const auto& n = notes[i];
                char sound = n.s;
                const bool opening = drop && part.level == 0 && ! part.second;
                if (opening && half < 2) { if (sound == 'V') sound = 'G'; if (sound == 'M') sound = 'R'; }   // the drop opens with the reese and the growl
                else if (opening && sound == 'M') sound = 'V';                                              // then the talking bass joins
                if (sound == 'T' && half != 3) sound = 'G';                                                 // screeches only at the turns
                const bool longNote = n.len >= 3;
                const int inst = sound == 'R' ? (longNote ? ReeseL : Reese) : sound == 'G' ? (longNote ? GrowlL : Growl)
                               : sound == 'V' ? (longNote ? VowelL : Vowel) : sound == 'M' ? (longNote ? CombL : Comb) : Screech;
                const int midVol = kind == Fore ? 0x38 : kind == Build1 || kind == Build2 ? 0x44 : kind == Recon ? 0x40 : part.second ? 0x80 : 0x78;
                const int first = b + n.step, last = b + n.step + n.len - 1;
                char fx = 0; int fv = 0;
                if (ph == 3 && n.step == 28) { fx = 'E'; fv = 0x93; }                        // phrase 3: a 64th stutter
                else if (n.step >= 16 && (i % 3) == 1 && n.len > 1) { fx = 'E'; fv = 0xD1; }  // some answers come a hair late
                put (first, TBass, 29 + n.semi + 12, inst, midVol, fx, fv);
                off (b + n.step + n.len, TBass);
                if (n.len >= 2 && p.numRows > last)
                {
                    auto& c = p.at (last, TBass);
                    if (c.fx == 0 && (i % 4) == 3) { c.fx = '2'; c.fxVal = 0x04; }            // the end of the note falls almost three semitones
                    else if (c.fx == 0 && n.len == 2) { c.fx = 'Q'; c.fxVal = 0x09; }          // short notes are cut at 7/8
                }
                const bool noSub = (kind == Recon && b + n.step < 64);
                if (! noSub) { put (first, TSub, 29 + n.semi, Sub, kind == Fore || kind == Build1 || kind == Build2 ? 0x30 : kind == Recon ? 0x38 : 0x80); off (b + n.step + n.len, TSub); }
                if (part.second && sound == 'G' && n.len >= 2) { put (first, TStab, 29 + n.semi + 12, Screech, 0x30); off (first + 1, TStab); }
            }
        }
        if (kind == Break)
        {
            for (int bar = 4; bar < 8; bar += 2) { put (bar * 16, TSub, 29, Sub, 0x38); off (bar * 16 + 22, TSub); }
            // far away, a reese that is only a memory (its bus filter is shut)
            for (int bar : { 2, 4, 6 }) { put (bar * 16, TBass, 41, ReeseL, 0x34); off (bar * 16 + 6, TBass); put (bar * 16 + 16, TBass, bar == 4 ? 44 : 49, VowelL, 0x2c); off (bar * 16 + 24, TBass); }
            for (int bar : { 1, 3, 5 }) put (bar * 16 + 6, TRev, 60, RevSnare, 0x50);
            put (112, TRev, 60, RevMetal, 0x60);
        }

        // ---------------- the last beat of a part: a glitch edit instead of drums and bass
        if (part.fx != 0)
        {
            const int from = p.numRows - 4;
            for (int row = from; row < p.numRows; ++row)
                for (int tr : { TKick, TSnare, TGhost, THat, TOpen, TRide, TShaker, TBass, TStab, TSub }) clear (row, tr);
            off (from, TBass); off (from, TStab); off (from, TSub);
            put (from, TFx, 60, part.fx == 1 ? Shred : part.fx == 2 ? Gun : Tape, 0x80);
        }
        if (drop && part.fx == 0)   // a beat without kick and bass before the next part
        {
            const int from = p.numRows - 4;
            for (int row = from; row < p.numRows; ++row) for (int tr : { TKick, TBass, TStab, TSub }) clear (row, tr);
            off (from, TBass); off (from, TStab); off (from, TSub);
        }

        // ---------------- builds: riser, a snare roll that doubles twice, then a hole
        if (kind == Build1 || kind == Build2)
        {
            put (0, TRiser, 60, Riser, kind == Build2 ? 0x80 : 0x70);
            for (int row = 64; row < 124; ++row)
            {
                const int every = row < 96 ? 2 : 1;
                if (row % every != 0) continue;
                const bool fast = row >= 112;
                put (row, TSnare, 60 + (row >= 112 ? (row - 112) / 3 : 0), Snare, 0x30 + (row - 64) * 0x48 / 60, fast ? 'E' : 0, fast ? 0x96 : 0);
            }
            for (int row = 124; row < 128; ++row)
                for (int tr : { TKick, TSnare, TGhost, THat, TOpen, TRide, TShaker, TBass, TStab, TSub, TFx }) clear (row, tr);
            off (124, TBass); off (124, TSub); off (127, TRiser);
            if (kind == Build1) put (124, TFx, 60, Tape, 0x80);
            else
            {
                for (int row = 120; row < 124; ++row) for (int tr : { TSnare, TSub, TBass, THat, TShaker }) clear (row, tr);
                off (120, TBass); off (120, TSub);
                put (124, TStab, 41, Screech, 0x70); off (126, TStab);
                put (96, TFx, 60, Gun, 0x70);
            }
        }

        // ---------------- accents
        if (kind == Atmos) { put (0, TRev, 60, RevMetal, 0x70); put (64, TRev, 60, RevMetal, 0x70); put (112, TImpact, 60, Impact, 0x30); }
        if (drop && part.level == 0) put (0, TImpact, 60, Impact, 0x80);
        else if (drop) put (0, TImpact, 60, Impact, 0x38);
        if (kind == Break) put (0, TImpact, 60, Impact, 0x60);
        if (kind == Fore) { put (60, TFx, 60, Shred, 0x38); put (124, TFx, 60, Gun, 0x40); }
        if (kind == Tail) put (0, TImpact, 60, Impact, 0x60);

        // ---------------- what is still held stops where its part stops
        if (! (kind == Break || kind == Fore || drop || kind == Build1 || kind == Build2 || kind == Recon || kind == Outro)) off (0, TBass);
        if (kind == Atmos || kind == IntroRhythm || kind == Tail) { off (0, TSub); off (0, TBass); }

        // ---------------- automation: the two bus filters, the phaser and the master level of the end
        {
            std::vector<std::pair<int, float>> dr { { 0, nc (20000.0f) } }, bs { { 0, nc (20000.0f) } };
            if (kind == IntroRhythm) dr = { { 0, nc (1800.0f) }, { 127, nc (9000.0f) } };
            if (kind == Outro) { dr = { { 0, nc (12000.0f) }, { 127, nc (900.0f) } }; bs = { { 0, nc (3500.0f) }, { 63, nc (180.0f) } }; }
            if (kind == Fore) bs = { { 0, nc (320.0f) }, { 28, nc (950.0f) }, { 32, nc (320.0f) }, { 60, nc (950.0f) }, { 64, nc (320.0f) }, { 92, nc (1200.0f) }, { 96, nc (400.0f) }, { 127, nc (950.0f) } };
            if (kind == Build1) bs = { { 0, nc (950.0f) }, { 123, nc (5000.0f) }, { 124, nc (20000.0f) } };
            if (kind == Break) bs = { { 0, nc (260.0f) }, { 64, nc (500.0f) }, { 127, nc (900.0f) } };
            if (kind == Recon) bs = { { 0, nc (900.0f) }, { 63, nc (1400.0f) }, { 127, nc (3000.0f) } };
            if (kind == Build2) bs = { { 0, nc (1400.0f) }, { 120, nc (7000.0f) }, { 124, nc (20000.0f) } };
            lane (rackAddr (0), fxParamId (0, 1), std::move (dr));
            lane (rackAddr (1), fxParamId (0, 1), std::move (bs));
            std::vector<std::pair<int, float>> ph { { 0, 0.0f } };
            if (part.second) ph = part.level == 1 ? std::vector<std::pair<int, float>> { { 0, 0.3f } } : std::vector<std::pair<int, float>> { { 0, 0.0f }, { 63, 0.0f }, { 64, 0.25f } };
            lane (TBass, fxParamId (0, 5), std::move (ph));
        }
        // the level of the whole song (the G command): full, and a fade over the tail
        const int partLevel = kind == Atmos || kind == Tail ? 64 : kind == IntroRhythm ? 52 : kind == Fore ? 38 : kind == Build1 || kind == Build2 ? 44
                            : kind == Break ? 36 : kind == Recon ? 42 : kind == Outro ? 46 : 64;
        put (0, TCtl, kNone, -1, kNone, 'G', partLevel);
        if (kind == Build1 || kind == Build2)
        {
            auto setLevel = [&p] (int row, int v) { auto& c = p.at (row, TCtl); c.fx = 'G'; c.fxVal = v; };
            setLevel (64, partLevel * 4 / 5);   // the last four bars step back: the drop lands harder
            setLevel (126, 0);                  // and 172 ms of nothing
        }
        {
            std::vector<std::pair<int, float>> low { { 0, nc (25.0f) } };
            if (kind == Build1 || kind == Build2) low = { { 0, nc (25.0f) }, { 95, nc (25.0f) }, { 96, nc (150.0f) }, { 127, nc (170.0f) } };
            lane (-1, fxParamId (0, 1), std::move (low));
        }
        if (kind == Tail) for (int row = 32; row < 64; ++row) { auto& c = p.at (row, TCtl); c.fx = 'G'; c.fxVal = juce::jmax (0, 64 - (row - 31) * 2); }

        patterns.push_back (std::move (p));
    }
    order.clear(); orderB.clear();
    for (int i = 0; i < 17; ++i) order.push_back (i);
}
