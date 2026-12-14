#pragma once
#include "Song.h"
#include "Stretch.h"
#include "Spectral.h"
#include "FxMath.h"
#include "HqDsp.h"
#include "AnalogSynth.h"

namespace tk
{
struct ParamDef
{
    const char* name;
    float min, max, def;
    float mid; // skew centre; <= min means linear
    const char* unit;
};

struct EffectDef
{
    const char* name;
    int numParams;
    ParamDef params[kMaxFxParams];
};

constexpr int kNumEffects = 16; // index 0 is "none"
constexpr int kFxHalftime = 7, kFxStretch = 14, kFxSpectral = 15;
// the loop lengths of the Halftime effect, in beats (a bar is four)
constexpr int kNumHalfLoops = 9;
inline float halfLoopBeats (int i) { return 0.125f * (float) (1 << juce::jlimit (0, kNumHalfLoops - 1, i)); }
inline const char* halfLoopName (int i) { static const char* n[] = { "1/32", "1/16", "1/8", "1/4", "1/2", "1", "2", "4", "8" }; return n[juce::jlimit (0, kNumHalfLoops - 1, i)]; }

struct ConvState;   // the convolution reverb (Effects.cpp)

// What the panel of a Halftime effect draws: per slice of the loop the loudest sample that came in and that went out, where in the loop the effect is now and
// which point of the loop it is reading from. Written by the audio thread, read by the window.
struct HalfScope
{
    static constexpr int kBins = 196;
    std::atomic<float> in[kBins] {}, out[kBins] {};
    std::atomic<float> phase { 0.0f }, source { 0.0f };
    std::atomic<juce::uint32> tick { 0 };   // counts the blocks that went through
};

// What the panel of any other effect draws (0.3.161). The recent sound in short slices (the loudest sample that came in and that went out, and what the effect
// did in that slice), the newest samples themselves (for spectra and wave shapes) and a few readings. Written by the audio thread, read by the window.
struct FxScope
{
    static constexpr int kHist = 256, kWave = 2048, kAux = 3, kMeters = 8;
    std::atomic<float> histIn[kHist] {}, histOut[kHist] {};
    std::atomic<float> aux[kAux][kHist] {};     // compressor / limiter: dB of reduction; gate: how far open (0..1); multiband: dB of reduction per band
    std::atomic<float> waveIn[kWave] {}, waveOut[kWave] {};
    std::atomic<float> meter[kMeters] {};       // chorus / phaser / flanger: [0] the oscillator; compressor, gate: [0] level dB, [1] reduction dB / gain;
                                                // multiband: [0..2] band level dB; stretch: [0] seconds behind, [1] window seconds, [2] frozen
                                                // spectral: [0] pitch Hz (0: none), [1..4] dB out of fundamental, harmonics, noise, generator, [5] how sure the
                                                // pitch is, [6] the automatic gain dB, [7] the latency in ms
    std::atomic<float> spec[4][spectral::kBands] {};   // spectral: dB per band of what comes in and of the three parts that go out
    std::atomic<juce::uint32> slices { 0 };     // slices started since the effect was made: the newest one is number slices - 1
    std::atomic<juce::uint32> samples { 0 };    // samples written into the waves
    std::atomic<juce::uint32> tick { 0 };       // blocks that went through
    std::atomic<float> sliceSecs { 0.0125f }, rate { 44100.0f };
};

// The impulse response of a space of the convolution reverb (left, right), as it is used: for the effect and for the picture of it
void convImpulse (int space, double seconds, double sampleRate, std::vector<float> (&h)[2]);
void convImpulse (const ImpulseFile& file, double seconds, double sampleRate, std::vector<float> (&h)[2]);

const EffectDef& effectDef (int type);
inline int oldParamCount (int type) { return type == 1 ? 3 : type == 2 ? 5 : type == 3 ? 4 : type == 6 ? 5 : type == 13 ? 6 : effectDef (type).numParams; }   // the settings an effect had before 0.3.264 (songs of then say nothing about the new ones)
void resetSlot (EffectSlot&, int type);

float normToValue (const ParamDef&, float norm);
float valueToNorm (const ParamDef&, float value);
juce::String valueText (const ParamDef&, float value);
bool isToggleParam (const ParamDef&);                 // an on / off switch (Solo, Power, Freeze)
stretch::Params stretchParams (const float* p);       // the settings of a Stretch effect

// Parameter addressing shared by the mixer, the engine and the automation editor.
// param 0 = volume, 1 = pan, fxParamId (slot, n) (Song.h) = effect parameter n of that slot.
// On the master (track -1) param 1 is the tempo (0.3.183; the master has no pan): automation and modulation move the song's tempo
// between half and twice the BPM of the song bar (the middle of a lane is the song's own tempo).
constexpr int kTempoParam = 1;
bool describeParam (const Song&, int track, int param, ParamDef& out, juce::String& label);
const ParamDef& volumeDef();
const ParamDef& panDef();
ParamDef tempoDef (float songBpm);

// Per-slot DSP. Holds the state (delay lines, filter memory, ...) for one effect instance.
class EffectProcessor
{
public:
    void prepare (double sampleRate);
    // hqSound: the sound of 0.3.264 (Song::hqSound): Distort oversampled, smooth Filter and Delay, the dense Reverb
    void setType (int t, bool hqSound = false);
    int getType() const { return type; }
    bool isHq() const { return hqOn; }
    void sync (int t, bool hqSound) { if (type != t || hqOn != hqSound) setType (t, hqSound); }
    void setImpulse (const ImpulseRef* i) { impulse = i; }   // the Convolver's own impulse response (the song keeps it alive while its lock is held)
    void setSide (const float* sl, const float* sr2) { sideL = sl; sideR = sr2; }   // Compress, Gate: what they listen to (null: their own sound)
    void setLive (bool b) { live = b; }   // plays in the app (heavy preparations go to another thread); false: an export, everything in step
    // p = effective parameter values for this chunk (real units)
    void process (const float* p, float* l, float* r, int n, double bpm);
    const HalfScope* halfScope() const { return hscope.get(); }
    const FxScope* fxScope() const { return shared.load (std::memory_order_acquire); }
    int latency() const { return type == kFxSpectral && spc != nullptr ? spc->latency() : latencyOf (type, sr, hqOn); }   // samples the sound comes out later
    // what the delay compensation counts for an effect (the Limiter and Distort: only in songs with the new sound, so old songs keep their timing)
    static int latencyOf (int type, double sampleRate, bool hqSound)
    {
        if (type == kFxSpectral) return spectral::latencyFor (sampleRate);
        if (! hqSound) return 0;
        return type == 8 ? juce::jmax (8, (int) (sampleRate * 0.002)) : type == 5 ? hq::DistCore::kDelay : 0;
    }
    void setNoteHint (float hz) { noteHint = hz; }   // the note that plays on the lane (Spectral, pitch from MIDI), 0 = none
    const spectral::Live* spectralState() const { return spc.get(); }   // (tests)

private:
    struct Biquad
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        float z1[2] = { 0, 0 }, z2[2] = { 0, 0 };
        float process (int ch, float x)
        {
            const float y = b0 * x + z1[ch];
            z1[ch] = b1 * x - a1 * y + z2[ch];
            z2[ch] = b2 * x - a2 * y;
            return y;
        }
    };
    struct Comb { std::vector<float> buf; int idx = 0; float store = 0.0f; };
    struct Allpass { std::vector<float> buf; int idx = 0; };

    void processFilter (const float*, float*, float*, int);
    void processFilterHq (const float*, float*, float*, int);
    void processReverbHq (const float*, float*, float*, int);
    void processDistHq (const float*, float*, float*, int);
    void processDelay (const float*, float*, float*, int, double bpm);
    void processReverb (const float*, float*, float*, int);
    void processChorus (const float*, float*, float*, int);
    void processDist (const float*, float*, float*, int);
    void processComp (const float*, float*, float*, int);
    void processHalftime (const float*, float*, float*, int, double bpm);
    void processLimit (const float*, float*, float*, int);
    void processPhaser (const float*, float*, float*, int);
    void processFlanger (const float*, float*, float*, int);
    void processGate (const float*, float*, float*, int);
    void processMultiband (const float*, float*, float*, int);
    void processConvolver (const float*, float*, float*, int);
    void processStretch (const float*, float*, float*, int);
    void processSpectral (const float*, float*, float*, int);
    void tap (const float* l, const float* r, int n, bool out);
    // what the effect did at sample i of this block, for the panel (the largest of the slice counts)
    void note (int i, int which, float v)
    {
        if (scope == nullptr) return;
        auto& a = scope->aux[which][(slice + (juce::uint32) ((fill + i) / sliceLen)) % FxScope::kHist];
        if (v > a.load (std::memory_order_relaxed)) a.store (v, std::memory_order_relaxed);
    }
    void meter (int which, float v) { if (scope != nullptr) scope->meter[which].store (v, std::memory_order_relaxed); }

    int type = 0;
    double sr = 44100.0;
    bool hqOn = false, live = false;
    const ImpulseRef* impulse = nullptr;
    const float *sideL = nullptr, *sideR = nullptr;

    // Filter with the new sound (or an analog model): the cutoff and resonance glide, so automation makes no steps
    va::SvfK fk; va::SvfS fs[2]; va::LadderK flk; va::LadderS fls[2];
    float fCut = -1.0f, fRes = 0.0f, fDrv = 0.0f; int fType = -1, fModel = -1, fCtl = 0;
    double sv1[2] {}, sv2[2] {};
    hq::Shaper fsh[2];
    // Delay with the new sound: a new time fades over from the old one; the tone filters in the feedback
    double dNow = -1.0, dOld = -1.0; float dFade = 1.0f;
    float dLp[2] {}, dHp[2] {};
    float preZ = 0.0f;
    std::unique_ptr<hq::DenseReverb> dense;
    std::unique_ptr<hq::DistCore> dist;
    std::vector<float> rvPre[2]; int rvW = 0;   // pre-delay of the old Reverb
    std::vector<float> dryBuf[2]; int dryW = 0;

    Biquad bq;
    float lastType = -1, lastCut = -1, lastQ = -1;

    std::vector<float> dl[2];
    int dw = 0;

    Comb combs[2][8];
    Allpass aps[2][4];

    std::vector<float> cl[2];
    int cw = 0;
    double lfo = 0.0;
    float cfb[2] = { 0, 0 };

    float toneZ[2] = { 0, 0 };
    float compEnv = 0.0f, compGain = 1.0f;

    // Halftime: the input is recorded and replayed slower within every loop (synced to the song position)
    std::vector<float> hb[2];
    juce::uint64 hw = 0;
    unsigned hmask = 0;
    double hr = 0.0, hr2 = 0.0, hphase = 0.0, hprev = 0.0;
    int hxf = 0, hxfLen = 1;
    bool hpend = false;
    float hlp[2] = { 0, 0 };
    float hloop = -1.0f, hpow = -1.0f;
    Biquad hbq[12];               // the crossovers that cut out the band that is slowed down
    float hLow = -1.0f, hHigh = -1.0f;
    std::unique_ptr<HalfScope> hscope;   // for the panel (made once, in prepare; apart, so an engine full of processors stays small)
    std::unique_ptr<FxScope> scope;      // ... of every other effect (made when a processor gets its first effect, then kept)
    std::atomic<FxScope*> shared { nullptr };
    juce::uint32 slice = 0, written = 0;   // the slice being filled, samples written
    int fill = 0, sliceLen = 551;
    int hbin = -1;
    float hbinIn = 0.0f, hbinOut = 0.0f;

    // Limiter: a short look-ahead; the gain follows the loudest upcoming sample so nothing passes the ceiling
    std::vector<float> lg;
    int lim = 0;
    float lgs = 1.0f;

    // Phaser: a chain of all-pass stages per side
    float phz[2][12] {}, phFb[2] {}, phA[2] {};
    // Gate
    float gateEnv = 0.0f, gateGain = 1.0f;
    int gateHold = 0;
    // Multiband compressor: the crossover filters and one envelope per band
    Biquad mbq[12];
    float mbEnv[3] {};
    double mbRate = 0.0;
    std::shared_ptr<ConvState> conv;
    std::shared_ptr<stretch::Live> st;
    std::shared_ptr<spectral::Live> spc;
    float noteHint = 0.0f;
};
} // namespace tk
