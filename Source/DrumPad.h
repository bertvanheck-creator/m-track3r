#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <vector>
#include <cstring>

// The drum synth (engine 8, 0.3.271): one instrument is a KIT of twelve pads. Every pad is a complete drum voice made of four sources and an output stage,
// nothing is a sample:
//   TONE   the body: an oscillator (sine .. square, with its own drive and FM), or a set of modes that ring like a struck membrane, bar or bell,
//          with a pitch envelope and a fast "punch" drop on top
//   NOISE  white / pink / brown / digital noise through a filter with its own envelope; several quick bursts make a clap
//   METAL  six square oscillators at inharmonic ratios (as in the analogue drum machines), optionally ring-modulated, through a filter
//   CLICK  a short transient: a tone burst, a noise burst, a mallet knock, a tick or a zap
//   SHAPE  transient shaper, drive, bit crush, a three-band EQ, low- and high-pass
// The pad of a note is the note in the octave (C = pad 1 .. B = pad 12, the order of the General MIDI drum map), so every octave plays the same kit.
namespace tk
{
struct DrumPad
{
    juce::String name { "Pad" };
    // play
    float level = 0.8f, pan = 0.0f, tune = 0.0f, keyTrack = 0.0f, length = 1.0f, gateRel = 0.08f;
    int choke = 0, gate = 0, poly = 0;
    float velLevel = 0.7f, velTone = 0.3f, velPitch = 0.0f, velDecay = 0.0f;
    float rndPitch = 0.0f, rndLevel = 0.0f, rndTone = 0.0f, rndDecay = 0.0f;
    // tone
    float tLvl = 1.0f;
    int tMode = 0, tWave = 0;
    float tFreq = 55.0f, tShape = 0.0f, tPhase = 0.0f;
    float tAtk = 0.0f, tHold = 0.0f, tDec = 0.4f, tCurve = 0.0f;
    float pAmt = 24.0f, pDec = 0.05f, pCurve = 0.0f, punch = 0.0f, punchT = 0.004f;
    float fmAmt = 0.0f, fmRatio = 1.5f, fmDec = 0.1f;
    float mPos = 0.3f, mDamp = 0.5f, mSpread = 1.0f, mHarm = 0.0f;
    // noise
    float nLvl = 0.0f;
    int nColor = 0, nFilt = 2;
    float nCut = 6000.0f, nRes = 0.2f, nFEnv = 0.0f, nFDec = 0.1f;
    float nAtk = 0.0f, nDec = 0.15f, nCurve = 0.0f;
    int nClap = 1;
    float nClapGap = 0.01f, nClapRnd = 0.3f, nWidth = 0.0f;
    // metal
    float xLvl = 0.0f;
    int xSet = 0, xFilt = 2;
    float xFreq = 205.0f, xSpread = 1.0f, xRing = 0.0f, xCut = 7000.0f, xRes = 0.3f;
    float xAtk = 0.0f, xDec = 0.15f, xCurve = 0.0f;
    // click
    float cLvl = 0.0f;
    int cType = 0;
    float cTone = 3000.0f, cLen = 0.002f;
    // shape (the output of the pad)
    float snap = 0.0f, body = 0.0f, drive = 0.0f, crush = 0.0f;
    int dType = 0;
    float eqLo = 0.0f, eqLoF = 100.0f, eqMid = 0.0f, eqMidF = 1000.0f, eqMidQ = 1.0f, eqHi = 0.0f, eqHiF = 6000.0f, lp = 20000.0f, hp = 20.0f;
};

namespace drum
{
constexpr int kPads = 12;
inline int padOf (int note) { return ((note % 12) + 12) % 12; }

enum Unit { Pct, Hz, Sec, Semi, Db, Cents, Oct, Choice, Ratio, Pan, Count, Times, Signed };

// One setting of a pad by name: for the song file, the editor, the presets, the generator and the self-test. Exactly one of f / i is set.
struct Key
{
    const char* key;       // in the song file
    const char* label;     // on the dial
    const char* section;   // PLAY, TONE, NOISE, METAL, CLICK, SHAPE
    float DrumPad::* f;
    int DrumPad::* i;
    float lo, hi;
    Unit unit;
    bool log;              // the dial moves in octaves (frequencies, times)
    const char* choices;   // Choice: the names, separated by '|'
    const char* tip;
};

inline float get (const DrumPad& p, const Key& k) { return k.f != nullptr ? p.*(k.f) : (float) (p.*(k.i)); }
inline void set (DrumPad& p, const Key& k, float v)
{
    v = juce::jlimit (k.lo, k.hi, std::isfinite (v) ? v : k.lo);
    if (k.f != nullptr) p.*(k.f) = v; else p.*(k.i) = (int) std::lround (v);
}

#define DK_F(key, label, sec, m, lo, hi, unit, lg, tip) Key { key, label, sec, &DrumPad::m, nullptr, (float) (lo), (float) (hi), unit, lg, nullptr, tip }
#define DK_I(key, label, sec, m, lo, hi, unit, ch, tip) Key { key, label, sec, nullptr, &DrumPad::m, (float) (lo), (float) (hi), unit, false, ch, tip }
inline const std::vector<Key>& keys()
{
    static const std::vector<Key> t {
        // PLAY
        DK_F ("lv", "Level", "PLAY", level, 0, 2, Pct, false, "How loud the pad is"),
        DK_F ("pn", "Pan", "PLAY", pan, -1, 1, Pan, false, "Where the pad stands, left to right"),
        DK_F ("tu", "Tune", "PLAY", tune, -24, 24, Semi, false, "Tunes the whole pad (tone, metal and click) in semitones"),
        DK_F ("kt", "Key follow", "PLAY", keyTrack, 0, 1, Pct, false, "0: every octave plays the pad at the same pitch. 1: the octave moves it (one octave up = an octave higher), for melodic toms and bells"),
        DK_F ("ln", "Length", "PLAY", length, 0.1, 4, Times, true, "Makes every decay of the pad longer or shorter at once"),
        DK_I ("ch", "Choke", "PLAY", choke, 0, 4, Choice, "Off|Group 1|Group 2|Group 3|Group 4", "A pad in a group stops the other pads of the same group (a closed hi-hat stops the open one)"),
        DK_I ("gt", "Note off", "PLAY", gate, 0, 1, Choice, "Ignored|Stops it", "Ignored: the hit always rings out, like a drum machine. Stops it: a note off (===) or a new note fades the pad out with Release"),
        DK_F ("gr", "Release", "PLAY", gateRel, 0.005, 2, Sec, true, "How fast the pad fades when a note off stops it"),
        DK_I ("pl", "Hits", "PLAY", poly, 0, 1, Choice, "One at a time|Overlap", "One at a time: a new hit of this pad stops the one before (a drum machine). Overlap: the hits ring on together"),
        DK_F ("vl", "Vel > level", "PLAY", velLevel, 0, 1, Pct, false, "How much the volume of the note changes the level"),
        DK_F ("vt", "Vel > tone", "PLAY", velTone, 0, 1, Pct, false, "Soft notes are darker and have less click"),
        DK_F ("vp", "Vel > pitch", "PLAY", velPitch, 0, 12, Semi, false, "Soft notes are lower (semitones at the softest)"),
        DK_F ("vd", "Vel > decay", "PLAY", velDecay, -1, 1, Signed, false, "Above 0 soft notes are shorter, below 0 they are longer"),
        DK_F ("rp", "Rnd pitch", "PLAY", rndPitch, 0, 100, Cents, false, "Every hit a little out of tune (cents): no two hits sound the same"),
        DK_F ("rl", "Rnd level", "PLAY", rndLevel, 0, 1, Pct, false, "Every hit a little louder or softer (up to 3 dB)"),
        DK_F ("rt", "Rnd tone", "PLAY", rndTone, 0, 1, Pct, false, "Every hit a little brighter or darker"),
        DK_F ("rd", "Rnd decay", "PLAY", rndDecay, 0, 1, Pct, false, "Every hit a little longer or shorter"),
        // TONE
        DK_F ("tl", "Level", "TONE", tLvl, 0, 1, Pct, false, "How loud the body is"),
        DK_I ("tm", "Model", "TONE", tMode, 0, 3, Choice, "Oscillator|Membrane|Bar|Bell", "Oscillator: one wave with a pitch drop (kicks, 808s, zaps). Membrane: the modes of a struck skin (toms, congas, snare bodies). Bar: a struck bar (wood blocks, claves, marimba). Bell: the partials of a bell"),
        DK_I ("tw", "Wave", "TONE", tWave, 0, 3, Choice, "Sine|Triangle|Saw|Square", "The wave of the oscillator"),
        DK_F ("tf", "Pitch", "TONE", tFreq, 20, 5000, Hz, true, "The frequency the body ends on"),
        DK_F ("ts", "Drive", "TONE", tShape, 0, 1, Pct, false, "Rounds the wave off into a square: a fuller, harder body"),
        DK_F ("tph", "Phase", "TONE", tPhase, 0, 1, Pct, false, "Where the wave starts: 0 = softly from zero, 0.25 = at its peak (a harder click)"),
        DK_F ("ta", "Attack", "TONE", tAtk, 0, 0.1, Sec, false, "Fade-in of the body"),
        DK_F ("th", "Hold", "TONE", tHold, 0, 1, Sec, false, "How long the body stays at full level before it decays"),
        DK_F ("td", "Decay", "TONE", tDec, 0.005, 10, Sec, true, "How long the body rings (to -60 dB)"),
        DK_F ("tc", "Curve", "TONE", tCurve, -1, 1, Signed, false, "The shape of the decay: below 0 it falls fast and leaves a soft tail, above 0 it stays loud and then stops"),
        DK_F ("pa", "Pitch env", "TONE", pAmt, -24, 96, Semi, false, "How far above Pitch the body starts (semitones): the drop you hear as the punch of a kick"),
        DK_F ("pd", "Pitch time", "TONE", pDec, 0.001, 2, Sec, true, "How fast the pitch falls"),
        DK_F ("pc", "Pitch curve", "TONE", pCurve, -1, 1, Signed, false, "Below 0 the pitch drops at once and then glides, above 0 it stays high and then falls"),
        DK_F ("pu", "Punch", "TONE", punch, 0, 48, Semi, false, "A second, very fast pitch drop at the very start (semitones): a tight snap on top of the body"),
        DK_F ("put", "Punch time", "TONE", punchT, 0.0005, 0.03, Sec, true, "How fast the punch drop is"),
        DK_F ("fa", "FM", "TONE", fmAmt, 0, 1, Pct, false, "A second sine bends the body: metallic, wooden or electronic colours (oscillator model)"),
        DK_F ("fr", "FM ratio", "TONE", fmRatio, 0.25, 16, Ratio, true, "The pitch of the FM sine against the body"),
        DK_F ("fd", "FM time", "TONE", fmDec, 0.002, 4, Sec, true, "How long the FM lasts"),
        DK_F ("mp", "Strike", "TONE", mPos, 0, 1, Pct, false, "Where the skin or bar is hit: 0 = the middle (round, few overtones), 1 = the edge (bright, many overtones)"),
        DK_F ("md", "Damping", "TONE", mDamp, 0, 1, Pct, false, "How much faster the high modes die than the low one: 0 = they all ring as long, 1 = only the low one rings on"),
        DK_F ("ms", "Spread", "TONE", mSpread, 0, 2, Times, false, "How far the modes stand from the low one: below 1 closer (a dull thud), above 1 wider (a brighter, clangy body)"),
        DK_F ("mh", "Harmonic", "TONE", mHarm, 0, 1, Pct, false, "Pulls the modes into a harmonic row: from a skin (0) to a tuned drum like a tabla (1)"),
        // NOISE
        DK_F ("nl", "Level", "NOISE", nLvl, 0, 1, Pct, false, "How loud the noise is"),
        DK_I ("nc", "Colour", "NOISE", nColor, 0, 3, Choice, "White|Pink|Brown|Digital", "White: bright. Pink: softer, fuller. Brown: dark rumble. Digital: one-bit noise, gritty like early drum machines"),
        DK_I ("nf", "Filter", "NOISE", nFilt, 0, 2, Choice, "Low-pass|Band-pass|High-pass", "The filter on the noise"),
        DK_F ("nfc", "Cutoff", "NOISE", nCut, 40, 20000, Hz, true, "Where the filter stands"),
        DK_F ("nr", "Reso", "NOISE", nRes, 0, 1, Pct, false, "Resonance: a whistling ring at the cutoff"),
        DK_F ("ne", "Filter env", "NOISE", nFEnv, -6, 6, Oct, false, "The filter starts this many octaves away and moves to Cutoff"),
        DK_F ("ned", "Env time", "NOISE", nFDec, 0.002, 4, Sec, true, "How fast the filter moves"),
        DK_F ("na", "Attack", "NOISE", nAtk, 0, 0.2, Sec, false, "Fade-in of the noise"),
        DK_F ("nd", "Decay", "NOISE", nDec, 0.005, 10, Sec, true, "How long the noise lasts (to -60 dB)"),
        DK_F ("ncu", "Curve", "NOISE", nCurve, -1, 1, Signed, false, "The shape of the decay"),
        DK_I ("ncl", "Bursts", "NOISE", nClap, 1, 8, Count, nullptr, "The noise starts this many times in a quick row: 3 or 4 is a hand clap"),
        DK_F ("ncg", "Burst gap", "NOISE", nClapGap, 0.002, 0.04, Sec, true, "Time between the bursts"),
        DK_F ("ncr", "Burst loose", "NOISE", nClapRnd, 0, 1, Pct, false, "The bursts come a little early or late: more hands"),
        DK_F ("nw", "Width", "NOISE", nWidth, 0, 1, Pct, false, "Different noise left and right: a wide, open sound"),
        // METAL
        DK_F ("xl", "Level", "METAL", xLvl, 0, 1, Pct, false, "How loud the metal is"),
        DK_I ("xs", "Set", "METAL", xSet, 0, 4, Choice, "808|Bright|Cowbell|Bell|Cluster", "The ratios of the oscillators. 808: the classic hi-hat and cymbal. Bright: a lighter set. Cowbell: two tones. Bell: wide, ringing. Cluster: close together, noisy"),
        DK_F ("xf", "Pitch", "METAL", xFreq, 40, 2000, Hz, true, "The lowest oscillator"),
        DK_F ("xsp", "Spread", "METAL", xSpread, 0.25, 2, Times, true, "How far the oscillators stand apart"),
        DK_F ("xr", "Ring", "METAL", xRing, 0, 1, Pct, false, "Multiplies the oscillators in pairs: harsher, bell-like"),
        DK_I ("xft", "Filter", "METAL", xFilt, 0, 2, Choice, "Low-pass|Band-pass|High-pass", "The filter on the metal"),
        DK_F ("xc", "Cutoff", "METAL", xCut, 200, 20000, Hz, true, "Where the filter stands"),
        DK_F ("xre", "Reso", "METAL", xRes, 0, 1, Pct, false, "Resonance of the filter"),
        DK_F ("xa", "Attack", "METAL", xAtk, 0, 0.2, Sec, false, "Fade-in of the metal"),
        DK_F ("xd", "Decay", "METAL", xDec, 0.005, 10, Sec, true, "How long the metal rings"),
        DK_F ("xcu", "Curve", "METAL", xCurve, -1, 1, Signed, false, "The shape of the decay"),
        // CLICK
        DK_F ("cl", "Level", "CLICK", cLvl, 0, 1, Pct, false, "How loud the click is"),
        DK_I ("ct", "Type", "CLICK", cType, 0, 4, Choice, "Pulse|Noise|Mallet|Tick|Zap", "Pulse: a short tone burst. Noise: a burst of noise. Mallet: a soft knock. Tick: a high, short ping. Zap: a fast falling sweep"),
        DK_F ("cto", "Tone", "CLICK", cTone, 100, 16000, Hz, true, "How high the click is"),
        DK_F ("cle", "Length", "CLICK", cLen, 0.0002, 0.05, Sec, true, "How long the click lasts"),
        // SHAPE
        DK_F ("sn", "Snap", "SHAPE", snap, -1, 1, Signed, false, "Transient shaper: more (above 0) or less (below 0) of the hit at the start"),
        DK_F ("bo", "Body", "SHAPE", body, -1, 1, Signed, false, "Transient shaper: more (above 0) or less (below 0) of the ring after the hit"),
        DK_F ("dr", "Drive", "SHAPE", drive, 0, 1, Pct, false, "Saturation of the whole pad"),
        DK_I ("dt", "Drive type", "SHAPE", dType, 0, 3, Choice, "Soft|Hard|Fold|Tape", "Soft: warm and round. Hard: clipped. Fold: the wave folds over, harsh. Tape: uneven, thick"),
        DK_F ("cr", "Crush", "SHAPE", crush, 0, 1, Pct, false, "Fewer bits and a lower sample rate: lo-fi grit"),
        DK_F ("el", "Low", "SHAPE", eqLo, -18, 18, Db, false, "Low shelf"),
        DK_F ("elf", "Low freq", "SHAPE", eqLoF, 20, 500, Hz, true, "Where the low shelf starts"),
        DK_F ("em", "Mid", "SHAPE", eqMid, -18, 18, Db, false, "A bell in the middle"),
        DK_F ("emf", "Mid freq", "SHAPE", eqMidF, 100, 10000, Hz, true, "Where the mid bell stands"),
        DK_F ("emq", "Mid Q", "SHAPE", eqMidQ, 0.3, 8, Times, true, "How narrow the mid bell is"),
        DK_F ("eh", "High", "SHAPE", eqHi, -18, 18, Db, false, "High shelf"),
        DK_F ("ehf", "High freq", "SHAPE", eqHiF, 1000, 18000, Hz, true, "Where the high shelf starts"),
        DK_F ("lp", "Low-pass", "SHAPE", lp, 100, 20000, Hz, true, "Takes away the highs"),
        DK_F ("hp", "High-pass", "SHAPE", hp, 20, 4000, Hz, true, "Takes away the lows"),
    };
    return t;
}
#undef DK_F
#undef DK_I

inline const Key* findKey (const char* key) { for (const auto& k : keys()) if (std::strcmp (k.key, key) == 0) return &k; return nullptr; }
inline const DrumPad& defaults() { static const DrumPad d; return d; }
inline juce::StringArray choiceNames (const Key& k) { return juce::StringArray::fromTokens (juce::String (k.choices != nullptr ? k.choices : ""), "|", ""); }

// Every setting back inside its range (a song file from a newer or damaged build)
inline void clamp (DrumPad& p) { for (const auto& k : keys()) set (p, k, get (p, k)); if (p.name.length() > 24) p.name = p.name.substring (0, 24); }

// The value as the dial shows it
inline juce::String text (const Key& k, float v)
{
    auto num = [] (float x, int dec) { return juce::String (x, dec); };
    switch (k.unit)
    {
        case Pct:    return juce::String (juce::roundToInt (v * 100.0f)) + " %";
        case Hz:     return v >= 1000.0f ? num (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz" : num (v, v < 100.0f ? 1 : 0) + " Hz";
        case Sec:    return v < 1.0f ? num (v * 1000.0f, v < 0.01f ? 1 : 0) + " ms" : num (v, 2) + " s";
        case Semi:   return (v > 0.0f ? "+" : "") + num (v, std::abs (v - std::round (v)) < 0.005f ? 0 : 2) + " st";
        case Db:     return (v > 0.0f ? "+" : "") + num (v, 1) + " dB";
        case Cents:  return num (v, 0) + " ct";
        case Oct:    return (v > 0.0f ? "+" : "") + num (v, 1) + " oct";
        case Choice: { const auto c = choiceNames (k); const int i = juce::jlimit (0, juce::jmax (0, c.size() - 1), (int) std::lround (v)); return c.size() > 0 ? c[i] : juce::String (i); }
        case Ratio:  return num (v, 2) + " x";
        case Pan:    return std::abs (v) < 0.005f ? juce::String ("C") : (v < 0.0f ? "L " : "R ") + juce::String (juce::roundToInt (std::abs (v) * 100.0f));
        case Count:  return juce::String ((int) std::lround (v));
        case Times:  return num (v, 2) + " x";
        case Signed: return (v > 0.0f ? "+" : "") + juce::String (juce::roundToInt (v * 100.0f));
    }
    return num (v, 2);
}

// 0..1 along the dial, and back (log settings move in octaves)
inline float toNorm (const Key& k, float v)
{
    v = juce::jlimit (k.lo, k.hi, v);
    if (k.log && k.lo > 0.0f) return std::log (v / k.lo) / std::log (k.hi / k.lo);
    return (v - k.lo) / (k.hi - k.lo);
}
inline float fromNorm (const Key& k, float n)
{
    n = juce::jlimit (0.0f, 1.0f, n);
    float v = k.log && k.lo > 0.0f ? k.lo * std::pow (k.hi / k.lo, n) : k.lo + (k.hi - k.lo) * n;
    if (k.i != nullptr) v = (float) std::lround (v);
    return v;
}

// A pad that only holds what differs from the defaults: for the song file (the name always)
inline juce::var toVar (const DrumPad& p)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("n", p.name);
    const auto& d = defaults();
    for (const auto& k : keys()) { const float v = get (p, k); if (v != get (d, k)) o->setProperty (k.key, (double) v); }
    return juce::var (o);
}
inline DrumPad fromVar (const juce::var& v)
{
    DrumPad p;
    if (auto* o = v.getDynamicObject())
    {
        if (o->hasProperty ("n")) p.name = o->getProperty ("n").toString();
        for (const auto& k : keys()) if (o->hasProperty (k.key)) set (p, k, (float) (double) o->getProperty (k.key));
    }
    clamp (p);
    return p;
}

// Two pads that sound the same
inline bool same (const DrumPad& a, const DrumPad& b) { for (const auto& k : keys()) if (get (a, k) != get (b, k)) return false; return a.name == b.name; }
} // namespace drum
} // namespace tk
