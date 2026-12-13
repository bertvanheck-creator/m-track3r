#pragma once
#include "AnalogPresets.h"
#include "Effects.h"
#include "SynthParams.h"

// The preset browser of the synth (0.3.126), for every engine but the analog one (which has its own 200 factory presets and the AN1x banks, see AnalogPresets.h):
// 200 factory presets per engine (0.3.130: the first ~8 of each are written out below, the rest are generated rows, see SynthParams.h), made from the default synth of the engine, each with a loudness gain made by --syn-gain-gen (SynthPresetGains.inc) so they are
// about equally loud, and the user's own presets (SAVE in the preset bar) kept in a JSON file. A preset replaces the sound controls; what is not a sound control
// (the owner, the grain sample, an imported wavetable, the root note) stays.
namespace tk
{
struct SynFactoryPreset { int engine; const char* bank; const char* name; std::function<void (Instrument&)> make; };

// slot `s` of the effects of the synth: the type with the default values of its parameters, the first of them replaced by `p`
inline void synFx (Instrument& in, int s, int type, std::initializer_list<float> p = {})
{
    in.fxType[s] = type; in.fxBypass[s] = 0;
    const auto& d = effectDef (type);
    int k = 0;
    for (; k < kMaxFxParams; ++k) in.fxP[s][k] = k < d.numParams ? d.params[k].def : 0.0f;
    k = 0;
    for (float v : p) { if (k < d.numParams) in.fxP[s][k] = juce::jlimit (d.params[k].min, d.params[k].max, v); ++k; }
}
enum SynFxType { FxFilter = 1, FxDelay, FxReverb, FxChorus, FxDistort, FxCompress, FxHalftime, FxLimiter };

// Layered presets: the default synth of layer number k (Instrument::layerEngine), shaped by `make`, becomes the sound of slot k, on with the given level and tuning
// (semitones). A layered preset has only the layers it names.
inline void synLayer (Instrument& host, int k, float level, float tune, const std::function<void (Instrument&)>& make)
{
    auto s = std::make_shared<Instrument> (layerDefaultSound (Instrument::layerEngine (k)));
    make (*s);
    host.lySnd[(size_t) k] = s;
    host.lyMode[k] = 1; host.lyLevel[k] = level; host.lyTune[k] = tune;
}

inline const std::vector<SynFactoryPreset>& synFactory()
{
    using I = Instrument;
    static const std::vector<SynFactoryPreset> list = [] {
        std::vector<SynFactoryPreset> v;
        auto add = [&v] (int e, const char* bank, const char* name, std::function<void (I&)> f) { v.push_back ({ e, bank, name, std::move (f) }); };

        // ---- Classic
        add (0, "Bass", "Fat Saw Bass", [] (I& i) { i.wave = I::Saw; i.wave2 = I::Square; i.mix2 = 0.5f; i.semi2 = -12.0f; i.subLevel = 0.35f; i.filtType = I::LowPass; i.cutoff = 650.0f; i.reso = 0.35f; i.fltEnv = 0.55f; i.fltDecay = 0.25f;
            i.attack = 0.003f; i.decay = 0.25f; i.sustain = 0.65f; i.release = 0.15f; i.drive = 0.2f; i.playMode = 1; i.glide = 0.04f; });
        add (0, "Bass", "Sub Rumble", [] (I& i) { i.wave = I::Sine; i.subLevel = 0.8f; i.subOct = 2; i.noiseLevel = 0.04f; i.filtType = I::LowPass; i.cutoff = 420.0f; i.reso = 0.15f; i.drive = 0.3f;
            i.attack = 0.005f; i.decay = 0.4f; i.sustain = 0.8f; i.release = 0.2f; i.playMode = 1; });
        add (0, "Lead", "Square Lead", [] (I& i) { i.wave = I::Square; i.pulseW = 0.45f; i.wave2 = I::Saw; i.mix2 = 0.4f; i.fine2 = 7.0f; i.uniVoices = 3; i.uniDetune = 14.0f; i.uniSpread = 0.6f;
            i.filtType = I::LowPass; i.cutoff = 3500.0f; i.reso = 0.25f; i.fltEnv = 0.3f; i.lfoShape = 0; i.lfoTarget = I::LfoPitch; i.lfoRate = 5.5f; i.lfoDepth = 0.08f; i.lfoFade = 0.6f;
            i.attack = 0.01f; i.decay = 0.2f; i.sustain = 0.8f; i.release = 0.25f; i.playMode = 2; i.glide = 0.08f; synFx (i, 0, FxDelay, { 0.75f, 0.35f, 0.22f, 0.0f }); });
        add (0, "Lead", "Hard Sync Lead", [] (I& i) { i.wave = I::Saw; i.wave2 = I::Saw; i.mix2 = 0.6f; i.semi2 = 7.0f; i.osc2Mode = 2; i.pitchEnv2 = 12.0f; i.pitchTime = 0.35f; i.filtType = I::LowPass; i.cutoff = 5000.0f; i.reso = 0.2f;
            i.attack = 0.002f; i.decay = 0.2f; i.sustain = 0.8f; i.release = 0.2f; i.playMode = 2; i.glide = 0.05f; });
        add (0, "Pad", "Soft Saw Pad", [] (I& i) { i.wave = I::Saw; i.uniVoices = 6; i.uniDetune = 22.0f; i.uniSpread = 0.9f; i.filtType = I::LowPass; i.cutoff = 2200.0f; i.reso = 0.15f;
            i.attack = 0.6f; i.decay = 0.5f; i.sustain = 0.8f; i.release = 1.2f; i.vaChorus = 0.6f; synFx (i, 0, FxReverb, { 0.7f, 0.45f, 0.28f, 1.0f }); });
        add (0, "Keys", "Electric Keys", [] (I& i) { i.wave = I::Sine; i.fmAmount = 0.35f; i.fmRatio = 2.0f; i.fmEnv = 0.6f; i.fltDecay = 0.5f; i.attack = 0.002f; i.decay = 0.8f; i.sustain = 0.3f; i.release = 0.4f; i.vaChorus = 0.35f; });
        add (0, "Pluck", "Pluck Pop", [] (I& i) { i.wave = I::Square; i.wave2 = I::Square; i.mix2 = 0.3f; i.semi2 = 12.0f; i.filtType = I::LowPass; i.cutoff = 1500.0f; i.reso = 0.25f; i.fltEnv = 0.7f; i.fltDecay = 0.18f;
            i.attack = 0.001f; i.decay = 0.22f; i.sustain = 0.0f; i.release = 0.15f; synFx (i, 0, FxDelay, { 0.5f, 0.3f, 0.18f, 0.0f }); });
        add (0, "FX", "Noise Sweep", [] (I& i) { i.wave = I::Noise; i.filtType = I::BandPass; i.cutoff = 800.0f; i.reso = 0.6f; i.fltEnv = 1.0f; i.fltDecay = 1.2f; i.attack = 0.6f; i.decay = 1.5f; i.sustain = 0.0f; i.release = 1.0f;
            synFx (i, 0, FxReverb, { 0.8f, 0.5f, 0.35f, 1.0f }); synFx (i, 1, FxDelay, { 1.0f, 0.4f, 0.2f, 1.0f }); });

        // ---- Wavetable
        add (1, "Pad", "Glass Pad", [] (I& i) { i.wtTable = 2; i.wtPos = 0.4f; i.wtEnv = 0.3f; i.wtEnvTime = 2.0f; i.uniVoices = 5; i.uniDetune = 18.0f; i.uniSpread = 0.8f; i.filtType = I::LowPass; i.cutoff = 6000.0f; i.reso = 0.1f;
            i.attack = 0.7f; i.decay = 0.5f; i.sustain = 0.85f; i.release = 1.5f; i.vaChorus = 0.5f; synFx (i, 0, FxReverb, { 0.75f, 0.4f, 0.3f, 1.0f }); });
        add (1, "Pad", "Organ Drone", [] (I& i) { i.wtTable = 6; i.wtPos = 0.5f; i.lfo2Target = 0; i.lfo2Depth = 0.25f; i.lfo2Rate = 0.2f; i.attack = 0.05f; i.decay = 0.3f; i.sustain = 1.0f; i.release = 0.4f; i.vaChorus = 0.4f; });
        add (1, "Lead", "Vowel Lead", [] (I& i) { i.wtTable = 3; i.wtPos = 0.5f; i.lfo2Shape = 0; i.lfo2Target = 0; i.lfo2Rate = 0.4f; i.lfo2Depth = 0.5f; i.uniVoices = 2; i.uniDetune = 10.0f;
            i.attack = 0.01f; i.decay = 0.2f; i.sustain = 0.8f; i.release = 0.3f; i.playMode = 2; i.glide = 0.06f; });
        add (1, "Lead", "Sync Saw", [] (I& i) { i.wtTable = 4; i.wtWarpMode = 2; i.wtWarp = 0.5f; i.wtPos = 0.3f; i.wtEnv = 0.6f; i.wtEnvTime = 0.4f; i.uniVoices = 3; i.uniDetune = 12.0f; i.filtType = I::LowPass; i.cutoff = 7000.0f;
            i.attack = 0.004f; i.decay = 0.25f; i.sustain = 0.75f; i.release = 0.25f; });
        add (1, "Bass", "Digital Bass", [] (I& i) { i.wtTable = 7; i.wtPos = 0.25f; i.wtEnv = 0.5f; i.wtEnvTime = 0.3f; i.subLevel = 0.5f; i.filtType = I::LowPass; i.cutoff = 900.0f; i.reso = 0.3f; i.drive = 0.25f;
            i.attack = 0.002f; i.decay = 0.3f; i.sustain = 0.7f; i.release = 0.15f; i.playMode = 1; });
        add (1, "Keys", "Bell Keys", [] (I& i) { i.wtTable = 8; i.wtPos = 0.6f; i.attack = 0.002f; i.decay = 1.2f; i.sustain = 0.1f; i.release = 0.8f; synFx (i, 0, FxReverb, { 0.6f, 0.4f, 0.22f, 1.0f }); });
        add (1, "Pluck", "Folded Pluck", [] (I& i) { i.wtTable = 5; i.wtPos = 0.3f; i.wtFold = 0.5f; i.wtEnv = 0.8f; i.wtEnvTime = 0.2f; i.attack = 0.001f; i.decay = 0.3f; i.sustain = 0.0f; i.release = 0.2f;
            synFx (i, 0, FxDelay, { 0.75f, 0.35f, 0.2f, 0.0f }); });
        add (1, "FX", "Metal Motion", [] (I& i) { i.wtTable = 11; i.wtPos = 0.2f; i.lfo2Target = 0; i.lfo2Rate = 0.25f; i.lfo2Depth = 0.7f; i.wtSpread = 0.6f; i.uniVoices = 4; i.uniDetune = 20.0f;
            i.attack = 0.3f; i.decay = 0.5f; i.sustain = 0.8f; i.release = 1.2f; synFx (i, 0, FxReverb, { 0.85f, 0.35f, 0.3f, 1.0f }); });

        // ---- Granular (the built-in textures: 1 Pad, 2 Voices, 3 Bells, 4 Noise)
        auto grain = [] (I& i, int k) {   // the recipes of the Presets button of the granular groups
            switch (k)
            {
                case 1: i.grSize = 250.0f; i.grDensity = 30.0f; i.grSpray = 0.35f; i.grSpread = 0.9f; i.grScan = 0.1f; i.grPitch = 0.05f; i.grTimeJit = 0.6f; i.grLayers = 2; i.grDetune = 14.0f; i.grTone = 0.7f; i.grWander = 0.3f; i.grWanderRate = 0.4f; break;
                case 2: i.grSize = 120.0f; i.grDensity = 45.0f; i.grHarmMode = 1; i.grHarm = 0.45f; i.grSpread = 1.0f; i.grSpray = 0.2f; i.grScan = 0.05f; i.grLayers = 2; i.grDetune = 8.0f; i.grTone = 0.9f; i.grReverse = 0.2f; i.grTimeJit = 0.5f; break;
                case 3: i.grScan = 0.0f; i.grSize = 400.0f; i.grDensity = 20.0f; i.grSpray = 0.03f; i.grTimeJit = 0.4f; i.grWander = 0.1f; i.grWanderRate = 0.3f; i.grTone = 0.8f; i.grSpread = 0.8f; break;
                case 4: i.grShape = 4; i.grSize = 25.0f; i.grDensity = 60.0f; i.grSpray = 0.8f; i.grReverse = 0.5f; i.grSizeJit = 0.8f; i.grTimeJit = 1.0f; i.grAmpJit = 0.6f; i.grPitch = 2.0f; i.grSpread = 1.0f; break;
                case 5: i.grShape = 2; i.grBend = -1.0f; i.grSize = 300.0f; i.grDensity = 12.0f; i.grScan = 0.6f; i.grSpray = 0.02f; break;
                case 6: i.grBend = 0.6f; i.grSize = 200.0f; i.grDensity = 35.0f; i.grScan = 0.3f; i.grPosEnv = 0.5f; i.grPosEnvTime = 2.0f; i.grTimeJit = 0.3f; break;
                case 7: i.grShape = 2; i.grSync = 3; i.grSize = 60.0f; i.grSpray = 0.1f; i.grScan = 0.25f; i.grSpread = 0.5f; break;
                case 9: i.grTone = 0.35f; i.grToneJit = 0.6f; i.grSize = 180.0f; i.grDensity = 22.0f; i.grSpray = 0.25f; i.grAmpJit = 0.5f; i.grTimeJit = 0.7f; i.grPitch = 0.15f; i.grScan = 0.4f; i.grWander = 0.2f; break;
                default: break;
            }
        };
        add (2, "Pad", "Cloud Pad", [grain] (I& i) { i.grSource = 1; grain (i, 1); i.attack = 0.8f; i.decay = 0.5f; i.sustain = 0.85f; i.release = 1.6f; synFx (i, 0, FxReverb, { 0.8f, 0.45f, 0.3f, 1.0f }); });
        add (2, "Pad", "Shimmer", [grain] (I& i) { i.grSource = 3; grain (i, 2); i.attack = 0.5f; i.decay = 0.5f; i.sustain = 0.85f; i.release = 1.5f; synFx (i, 0, FxReverb, { 0.8f, 0.3f, 0.35f, 1.0f }); });
        add (2, "Pad", "Frozen Voices", [grain] (I& i) { i.grSource = 2; grain (i, 3); i.attack = 0.9f; i.decay = 0.5f; i.sustain = 0.9f; i.release = 2.0f; });
        add (2, "Pad", "Dusty Texture", [grain] (I& i) { i.grSource = 1; grain (i, 9); i.attack = 0.4f; i.decay = 0.5f; i.sustain = 0.85f; i.release = 1.2f; });
        add (2, "Pluck", "Rhythm 16th", [grain] (I& i) { i.grSource = 2; grain (i, 7); i.attack = 0.004f; i.decay = 0.4f; i.sustain = 0.7f; i.release = 0.3f; });
        add (2, "FX", "Glitch Bits", [grain] (I& i) { i.grSource = 3; grain (i, 4); i.attack = 0.003f; i.decay = 0.3f; i.sustain = 0.6f; i.release = 0.2f; });
        add (2, "FX", "Tape Stop", [grain] (I& i) { i.grSource = 1; grain (i, 5); i.attack = 0.01f; i.decay = 0.6f; i.sustain = 0.7f; i.release = 0.6f; });
        add (2, "FX", "Riser", [grain] (I& i) { i.grSource = 4; grain (i, 6); i.attack = 0.5f; i.decay = 0.5f; i.sustain = 0.9f; i.release = 0.8f; synFx (i, 0, FxDelay, { 0.75f, 0.4f, 0.2f, 1.0f }); });

        // ---- Additive (the spectra: 0 smooth, 1 organ, 2 comb, 4 square, 6 vowel A, 10 vowel U, 11 bell)
        add (3, "Keys", "Organ Drawbars", [] (I& i) { i.adShape = 1; i.adPartials = 16; i.adBright = 0.6f; i.attack = 0.01f; i.decay = 0.2f; i.sustain = 1.0f; i.release = 0.15f; i.vaChorus = 0.3f; });
        add (3, "Keys", "Glass Bell", [] (I& i) { i.adShape = 11; i.adStretch = 0.4f; i.adPartials = 24; i.adDamp = 0.6f; i.attack = 0.002f; i.decay = 2.0f; i.sustain = 0.0f; i.release = 1.5f; synFx (i, 0, FxReverb, { 0.7f, 0.4f, 0.25f, 1.0f }); });
        add (3, "Pad", "Choir Aah", [] (I& i) { i.adShape = 6; i.adPartials = 48; i.adFat = 0.5f; i.adShimmer = 0.3f; i.attack = 0.5f; i.decay = 0.5f; i.sustain = 0.85f; i.release = 1.2f; synFx (i, 0, FxReverb, { 0.75f, 0.4f, 0.3f, 1.0f }); });
        add (3, "Pad", "Bloom Pad", [] (I& i) { i.adShape = 0; i.adBloom = 0.7f; i.adShapeB = 6; i.adMorph = 0.4f; i.adMorphEnv = 0.5f; i.adBrightTime = 1.5f; i.attack = 0.4f; i.decay = 0.5f; i.sustain = 0.85f; i.release = 1.5f; });
        add (3, "Lead", "Hollow Reed", [] (I& i) { i.adShape = 4; i.adOddEven = -0.8f; i.adBright = 0.5f; i.adPartials = 32; i.attack = 0.03f; i.decay = 0.2f; i.sustain = 0.9f; i.release = 0.25f; i.playMode = 2; i.glide = 0.05f; });
        add (3, "Lead", "Comb Lead", [] (I& i) { i.adShape = 2; i.adBright = 0.45f; i.adPartials = 40; i.adFat = 0.35f; i.attack = 0.01f; i.decay = 0.3f; i.sustain = 0.8f; i.release = 0.3f; i.vaChorus = 0.3f; });
        add (3, "Pluck", "Metal Strings", [] (I& i) { i.adShape = 0; i.adStretch = 0.5f; i.adDamp = 0.8f; i.adPartials = 32; i.attack = 0.001f; i.decay = 1.0f; i.sustain = 0.0f; i.release = 0.6f; });
        add (3, "FX", "Vowel Morph", [] (I& i) { i.adShape = 6; i.adShapeB = 10; i.adMorph = 0.5f; i.adMorphEnv = 0.6f; i.adBrightTime = 1.5f; i.adPartials = 40; i.attack = 0.1f; i.decay = 0.5f; i.sustain = 0.9f; i.release = 0.8f; });

        // ---- Layered presets (engine 5): synLayer makes layer k of the preset (its model: 0 wavetable, 1 granular, 2 additive, 3 classic, 4 analog VA) from the default synth
        //      of that model, shaped by the function, with its level and tuning.
        auto env = [] (I& s, float a, float d, float su, float r) { s.attack = a; s.decay = d; s.sustain = su; s.release = r; };
        add (5, "Lead", "Wave + Saw Stack", [env] (I& i) {
            synLayer (i, 0, 1.0f, 0.0f, [env] (I& s) { s.wtTable = 4; s.wtPos = 0.3f; s.uniVoices = 3; s.uniDetune = 12.0f; s.filtType = I::LowPass; s.cutoff = 5000.0f; env (s, 0.004f, 0.25f, 0.75f, 0.25f); });
            synLayer (i, 3, 0.7f, 0.1f, [env] (I& s) { s.wave = I::Saw; s.uniVoices = 3; s.uniDetune = 12.0f; s.filtType = I::LowPass; s.cutoff = 5000.0f; env (s, 0.004f, 0.25f, 0.75f, 0.25f); }); });
        add (5, "Lead", "Octave Stack", [env] (I& i) {
            i.playMode = 2;
            synLayer (i, 0, 1.0f, 0.0f, [env] (I& s) { s.wtTable = 0; s.wtPos = 0.5f; s.filtType = I::LowPass; s.cutoff = 4500.0f; s.reso = 0.2f; s.glide = 0.05f; env (s, 0.004f, 0.25f, 0.8f, 0.25f); });
            synLayer (i, 3, 0.5f, 12.0f, [env] (I& s) { s.wave = I::Square; s.filtType = I::LowPass; s.cutoff = 4500.0f; s.reso = 0.2f; s.glide = 0.05f; env (s, 0.004f, 0.25f, 0.8f, 0.25f); }); });
        add (5, "Lead", "Texture Lead", [env] (I& i) {
            synLayer (i, 0, 1.0f, 0.0f, [env] (I& s) { s.wtTable = 3; s.wtPos = 0.4f; env (s, 0.02f, 0.3f, 0.8f, 0.5f); });
            synLayer (i, 1, 0.35f, 0.0f, [env] (I& s) { s.grSource = 2; s.grSize = 120.0f; s.grDensity = 40.0f; s.grSpread = 0.9f; env (s, 0.02f, 0.3f, 0.8f, 0.5f); }); });
        add (5, "Lead", "Analog Wave Lead", [env] (I& i) {
            i.playMode = 2;
            synLayer (i, 0, 0.8f, 0.0f, [env] (I& s) { s.wtTable = 4; s.wtPos = 0.35f; s.filtType = I::LowPass; s.cutoff = 5500.0f; s.glide = 0.06f; env (s, 0.006f, 0.25f, 0.8f, 0.25f); });
            synLayer (i, 4, 0.7f, 0.07f, [env] (I& s) { s.wave = I::Saw; s.uniVoices = 3; s.uniDetune = 14.0f; s.vaFilt = 0; s.cutoff = 3200.0f; s.reso = 0.3f; s.fltEnv = 0.35f; s.glide = 0.06f; env (s, 0.006f, 0.25f, 0.8f, 0.25f); }); });
        add (5, "Bass", "Bass Layers", [env] (I& i) {
            i.playMode = 1;
            synLayer (i, 0, 1.0f, 0.0f, [env] (I& s) { s.wtTable = 7; s.wtPos = 0.2f; s.subLevel = 0.4f; s.filtType = I::LowPass; s.cutoff = 700.0f; s.reso = 0.3f; s.fltEnv = 0.4f; env (s, 0.003f, 0.3f, 0.7f, 0.15f); });
            synLayer (i, 3, 0.6f, -12.0f, [env] (I& s) { s.wave = I::Saw; s.filtType = I::LowPass; s.cutoff = 700.0f; s.reso = 0.3f; s.fltEnv = 0.4f; env (s, 0.003f, 0.3f, 0.7f, 0.15f); }); });
        add (5, "Pad", "Pad Trio", [env] (I& i) {
            synLayer (i, 0, 0.7f, 0.0f, [env] (I& s) { s.wtTable = 2; s.wtPos = 0.4f; s.filtType = I::LowPass; s.cutoff = 3000.0f; s.vaChorus = 0.4f; env (s, 0.7f, 0.5f, 0.85f, 1.5f); });
            synLayer (i, 1, 0.4f, 0.0f, [env] (I& s) { s.grSource = 1; s.grSize = 250.0f; s.grDensity = 30.0f; env (s, 0.7f, 0.5f, 0.85f, 1.5f); });
            synLayer (i, 2, 0.5f, 0.0f, [env] (I& s) { s.adShape = 6; s.adPartials = 32; s.vaChorus = 0.4f; env (s, 0.7f, 0.5f, 0.85f, 1.5f); });
            synFx (i, 0, FxReverb, { 0.75f, 0.4f, 0.28f, 1.0f }); });
        add (5, "Pad", "Analog Wave Pad", [env] (I& i) {
            synLayer (i, 0, 0.8f, 0.0f, [env] (I& s) { s.wtTable = 2; s.wtPos = 0.5f; s.filtType = I::LowPass; s.cutoff = 4000.0f; s.vaChorus = 0.3f; env (s, 0.5f, 0.5f, 0.85f, 1.2f); });
            synLayer (i, 4, 0.6f, -0.08f, [env] (I& s) { s.wave = I::Saw; s.uniVoices = 5; s.uniDetune = 18.0f; s.vaFilt = 0; s.cutoff = 2200.0f; s.reso = 0.25f; s.vaChorus = 0.4f; env (s, 0.5f, 0.5f, 0.85f, 1.2f); });
            synFx (i, 0, FxReverb, { 0.7f, 0.4f, 0.25f, 1.0f }); });
        add (5, "Pad", "Shimmer Bed", [env] (I& i) {
            i.lyMode[0] = 0;
            synLayer (i, 2, 1.0f, 0.0f, [env] (I& s) { s.adShape = 11; s.adPartials = 24; s.adStretch = 0.25f; env (s, 0.6f, 0.5f, 0.85f, 1.6f); });
            synLayer (i, 1, 0.6f, 0.0f, [env] (I& s) { s.grSource = 3; s.grSize = 200.0f; s.grDensity = 35.0f; s.grSpread = 1.0f; env (s, 0.6f, 0.5f, 0.85f, 1.6f); });
            synFx (i, 0, FxReverb, { 0.8f, 0.3f, 0.35f, 1.0f }); });
        add (5, "Keys", "Bell Pluck", [env] (I& i) {
            synLayer (i, 0, 1.0f, 0.0f, [env] (I& s) { s.wtTable = 8; s.wtPos = 0.6f; env (s, 0.002f, 1.2f, 0.0f, 0.8f); });
            synLayer (i, 2, 0.5f, 0.0f, [env] (I& s) { s.adShape = 11; s.adPartials = 20; s.adDamp = 0.6f; env (s, 0.002f, 1.2f, 0.0f, 0.8f); });
            synFx (i, 0, FxReverb, { 0.6f, 0.4f, 0.22f, 1.0f }); });
        add (5, "FX", "Dual Filter", [env] (I& i) {
            synLayer (i, 0, 1.0f, 0.0f, [env] (I& s) { s.wtTable = 11; s.wtPos = 0.3f; s.filtType = I::LowPass; s.cutoff = 1200.0f; s.reso = 0.4f; s.lfo2Target = 2; s.lfo2Rate = 0.3f; s.lfo2Depth = 0.5f; env (s, 0.3f, 0.5f, 0.8f, 1.0f); });
            synLayer (i, 3, 0.6f, 0.0f, [env] (I& s) { s.wave = I::Saw; s.filtType = I::HighPass; s.cutoff = 2500.0f; s.reso = 0.3f; s.lfo2Target = 2; s.lfo2Rate = 0.3f; s.lfo2Depth = 0.5f; env (s, 0.3f, 0.5f, 0.8f, 1.0f); }); });
        add (5, "FX", "Five Layers", [env] (I& i) {
            synLayer (i, 0, 0.5f, 0.0f, [env] (I& s) { s.wtTable = 5; s.wtPos = 0.5f; s.filtType = I::LowPass; s.cutoff = 3500.0f; env (s, 0.4f, 0.5f, 0.8f, 1.2f); });
            synLayer (i, 1, 0.4f, 0.0f, [env] (I& s) { s.grSource = 2; s.grSize = 180.0f; s.grDensity = 30.0f; s.grSpread = 1.0f; env (s, 0.4f, 0.5f, 0.8f, 1.2f); });
            synLayer (i, 2, 0.4f, 12.0f, [env] (I& s) { s.adShape = 5; s.adPartials = 24; env (s, 0.4f, 0.5f, 0.8f, 1.2f); });
            synLayer (i, 3, 0.4f, -12.0f, [env] (I& s) { s.wave = I::Triangle; s.filtType = I::LowPass; s.cutoff = 900.0f; env (s, 0.4f, 0.5f, 0.8f, 1.2f); });
            synLayer (i, 4, 0.5f, 0.05f, [env] (I& s) { s.wave = I::Saw; s.uniVoices = 3; s.uniDetune = 12.0f; s.vaFilt = 0; s.cutoff = 2400.0f; env (s, 0.4f, 0.5f, 0.8f, 1.2f); });
            synFx (i, 0, FxReverb, { 0.8f, 0.4f, 0.3f, 1.0f }); });

        // ---- the generated presets (0.3.130: 200 per engine in all, ten or more crazy ones each): text rows of SynthPresetData.inc, read by synApplyParams (SynthParams.h)
        for (const auto& r : synRows()) add (r.engine, r.bank, r.name, [t = r.text] (I& i) { synApplyParams (i, t); });
        // ---- HTX (0.3.144, rebuilt in 0.3.195): the famous "deep note" sound effect. Three chord layers of sixteen voices each start scattered between about 200 and 400 Hz, waver there and glide (Scatter,
        //      the Chord stack) into a just-intonation chord from D1 up to F#6, while a drawn LFO (once, 16 s) swells the level and opens the filter; a sine sub (D1 + D2) and a driven low saw layer
        //      arrive with the chord. Play ONE note, D2, and hold it for 15 seconds or more. Added after the generated presets so their loudness table keeps its numbers.
        add (5, "FX", "HTX", [env] (I& i) {
            i.playMode = 0;
            // LFO 3 drawn, played once over 9 seconds: the points are (seconds, value) pairs. Row 1 moves the level (value -1 = silent, 0 = as set), row 2 the filter.
            auto curve = [] (I& s, std::initializer_list<std::pair<float, float>> pts, float filter)
            {
                const std::vector<std::pair<float, float>> p (pts);
                for (int k = 0; k < modsys::kCurve; ++k)
                {
                    const float t = 9.0f * (float) k / (float) (modsys::kCurve - 1);
                    size_t j = 1; while (j + 1 < p.size() && p[j].first < t) ++j;
                    const float f = juce::jlimit (0.0f, 1.0f, (t - p[j - 1].first) / juce::jmax (0.01f, p[j].first - p[j - 1].first));
                    s.mlCurve[0][(size_t) k] = p[j - 1].second + f * (p[j].second - p[j - 1].second);
                }
                s.mlShape[0] = modsys::ShDrawn; s.mlRate[0] = 1.0f / 9.0f; s.mlSync[0] = 0; s.mlMode[0] = 1; s.mlPhase[0] = 0.0f; s.mlFade[0] = 0.0f;
                s.mmSrc[0] = modsys::SrcLfo3; s.mmDst[0] = modsys::DstLevel; s.mmAmt[0] = 1.0f;
                if (filter != 0.0f) { s.mmSrc[1] = modsys::SrcLfo3; s.mmDst[1] = modsys::DstCut1; s.mmAmt[1] = filter; }
            };
            auto layer = [&i] (int k, int engine, float level, float send, const std::function<void (I&)>& make)
            {
                auto s = std::make_shared<Instrument> (layerDefaultSound (engine));
                make (*s);
                i.lySnd[(size_t) k] = s; i.lyMode[k] = 1; i.lyLevel[k] = level; i.lyTune[k] = 0.0f; i.lySend[k] = send;
            };
            auto swell = [curve] (I& s) { curve (s, { { 0.0f, -0.35f }, { 2.5f, -0.3f }, { 4.5f, -0.15f }, { 6.2f, 0.08f }, { 7.5f, 0.3f }, { 9.0f, 0.34f } }, 0.9f); };
            auto bass = [curve] (I& s) { curve (s, { { 0.0f, -0.8f }, { 2.5f, -0.6f }, { 4.5f, -0.3f }, { 6.2f, 0.1f }, { 7.5f, 0.45f }, { 9.0f, 0.5f } }, 0.0f); };
            layer (0, 0, 1.0f, 0.0f, [env, bass] (I& s) { s.wave = I::Sine; s.octave = -1; s.wave2 = I::Sine; s.semi2 = 12.0f; s.mix2 = 0.45f; s.fatBody = 0.5f; s.drive = 0.28f; env (s, 0.15f, 1.0f, 1.0f, 4.0f); bass (s); });
            auto chordSaw = [env, swell] (I& s, float detune, float spread, float from, float gather, float cut)
            {
                s.wave = I::Saw; s.octave = -1; s.uniVoices = 16; s.uniStack = 4; s.uniDetune = detune; s.uniSpread = spread;
                s.uniScatter = 4.5f; s.uniScatterAt = from; s.uniGather = gather;
                s.filtType = I::LowPass; s.cutoff = cut; s.reso = 0.08f; s.fatWarm = 0.18f; env (s, 0.3f, 1.0f, 1.0f, 4.0f); swell (s);
            };
            layer (1, 0, 0.9f, 1.0f, [chordSaw] (I& s) { chordSaw (s, 12.0f, 0.85f, 35.0f, 6.5f, 4200.0f); });
            layer (2, 0, 0.84f, 1.0f, [chordSaw] (I& s) { chordSaw (s, 20.0f, 1.0f, 34.0f, 6.8f, 3600.0f); s.vaChorus = 0.25f; });
            layer (3, 1, 0.66f, 1.0f, [env, swell] (I& s) {
                s.wtTable = 0; s.wtPos = 0.66f; s.octave = -1; s.uniVoices = 16; s.uniStack = 4; s.uniDetune = 9.0f; s.uniSpread = 0.7f; s.wtPhaseRand = 1.0f;
                s.uniScatter = 4.0f; s.uniScatterAt = 36.0f; s.uniGather = 6.2f; s.filtType = I::LowPass; s.cutoff = 5500.0f; env (s, 0.3f, 1.0f, 1.0f, 4.0f); swell (s); });
            layer (4, 0, 0.85f, 0.3f, [env, bass] (I& s) {
                s.wave = I::Saw; s.octave = -1; s.uniVoices = 4; s.uniStack = 1; s.uniDetune = 6.0f; s.uniSpread = 0.35f;
                s.filtType = I::LowPass; s.fltSlope = 1; s.cutoff = 260.0f; s.reso = 0.1f; s.driveMode = 3; s.drive = 0.45f; s.fatBody = 0.55f; env (s, 0.2f, 1.0f, 1.0f, 4.0f); bass (s); });
            synFx (i, 0, FxReverb, { 0.86f, 0.45f, 0.2f, 1.0f });
            synFx (i, 1, FxLimiter, { 5.0f, -1.0f, 300.0f }); });   // (the sine sub goes past the effects, so the reverb does not blur it and the limiter does not duck the chord under it)
        return v;
    }();
    return list;
}

// loudness of every factory preset, made by --syn-gain-gen (index 0 is a dummy so the list is never empty)
inline const float kSynGains[] = {
    0.0f,
#include "SynthPresetGains.inc"
};

inline std::vector<int> synFactoryOf (int engine)   // the indexes (into synFactory()) of the presets of an engine, in order
{
    std::vector<int> r;
    const auto& f = synFactory();
    for (int i = 0; i < (int) f.size(); ++i) if (f[(size_t) i].engine == engine) r.push_back (i);
    return r;
}
inline int synFactoryIndex (int engine, const juce::String& name)
{
    const auto& f = synFactory();
    for (int i = 0; i < (int) f.size(); ++i) if (f[(size_t) i].engine == engine && name == f[(size_t) i].name) return i;
    return -1;
}
inline Instrument synFactoryInstrument (int idx, float gainOverride = -1.0f)
{
    const auto& f = synFactory()[(size_t) juce::jlimit (0, (int) synFactory().size() - 1, idx)];
    Instrument in = defaultSynth (f.engine);
    if (f.engine == 5) for (int k = 0; k < Instrument::kLayers; ++k) { in.lySnd[(size_t) k] = nullptr; in.lyMode[k] = 0; }   // (the preset brings its own layers)
    f.make (in);
    in.name = f.name;
    const size_t gi = (size_t) idx + 1;
    in.gain = gainOverride > 0.0f ? gainOverride : (gi < sizeof (kSynGains) / sizeof (kSynGains[0]) && kSynGains[gi] > 0.0f ? kSynGains[gi] : in.gain);
    return in;
}
// the instrument a preset leaves behind: `base` (the instrument that gets the preset) keeps what is not a sound control
inline void synApplyPreset (Instrument& base, Instrument preset)
{
    preset.owner = base.owner; preset.sampleRate = base.sampleRate; preset.rootNote = base.rootNote; preset.wtUser = base.wtUser; preset.sample = std::move (base.sample);
    if (preset.engine == 5) preset.engStash = {};   // (a layered preset is the whole synth)
    else preset.engStash = base.engStash;   // (the sounds of the other models are not part of a preset: they stay)
    base = std::move (preset);
}

// ---- the user's presets (SAVE in the preset bar): one JSON file
struct SynUserPreset { int engine = 0; juce::String name; juce::var data; };
inline std::vector<SynUserPreset>& synUser() { static std::vector<SynUserPreset> u; return u; }
inline juce::File& synUserFileOverride() { static juce::File f; return f; }   // (the self-test points this at a temporary file)
inline juce::File synUserFile()
{
    const auto& o = synUserFileOverride();
    return o != juce::File() ? o : juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("TrackerDAW").getChildFile ("synth_user_presets.json");
}
inline bool synUserSave()
{
    juce::Array<juce::var> arr;
    for (const auto& p : synUser())
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("engine", p.engine); o->setProperty ("name", p.name); o->setProperty ("data", p.data);
        arr.add (juce::var (o));
    }
    auto* root = new juce::DynamicObject();
    root->setProperty ("presets", arr);
    const auto f = synUserFile();
    f.getParentDirectory().createDirectory();
    return f.replaceWithText (juce::JSON::toString (juce::var (root), false));
}
inline void synUserLoad()
{
    synUser().clear();
    const auto v = juce::JSON::parse (synUserFile());
    if (auto* a = v["presets"].getArray())
        for (const auto& e : *a)
        {
            if (! e.isObject() || ! e["data"].isObject()) continue;
            SynUserPreset p; p.engine = juce::jlimit (0, 5, (int) e["engine"]); p.name = e["name"].toString().trim().substring (0, 40); p.data = e["data"];
            if (p.name.isEmpty() || p.engine == 4) continue;
            synUser().push_back (std::move (p));
        }
}
inline bool& synUserLoaded() { static bool l = false; return l; }
inline void synUserEnsureLoaded() { if (! synUserLoaded()) { synUserLoaded() = true; synUserLoad(); } }
inline std::vector<int> synUserOf (int engine) { std::vector<int> r; for (int i = 0; i < (int) synUser().size(); ++i) if (synUser()[(size_t) i].engine == engine) r.push_back (i); return r; }
// a preset of the same name and engine is replaced
inline void synUserAdd (const Instrument& in, const juce::String& name)
{
    SynUserPreset p; p.engine = in.engine; p.name = name.trim().substring (0, 40); p.data = Song::instrumentToVar (in, false);
    if (auto* d = p.data.getDynamicObject()) d->removeProperty ("stash");   // a preset is the sound as it plays, not the remembered sounds of the other models (a layered preset holds the sounds of its layers)
    if (p.name.isEmpty()) p.name = "My preset";
    for (auto& q : synUser()) if (q.engine == p.engine && q.name.equalsIgnoreCase (p.name)) { q = p; return; }
    synUser().push_back (std::move (p));
}
inline Instrument synUserInstrument (int idx) { auto in = Song::instrumentFromVar (synUser()[(size_t) juce::jlimit (0, (int) synUser().size() - 1, idx)].data); in.name = synUser()[(size_t) idx].name; return in; }
}
