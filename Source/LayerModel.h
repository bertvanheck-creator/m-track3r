#pragma once
#include "AnalogPresets.h"

// The layers of a synth (0.3.192). A synth is either ONE sound (engine 0 - 4: the instrument itself holds it) or a stack of up to five (engine 5): every used slot of
// `lySnd` is a complete sound of any synth model (the same model may be used more than once), with its own switch, level, balance, tuning and effect send. The
// instrument itself then only holds what belongs to the whole synth: its name, the grain sample, the effects, how the notes are played and the master gain.
// A single synth becomes a stack when a layer is added (or its mix is changed) and a single synth again when one plain layer is left.
// Everything here changes an instrument in place: call it with the song locked when the engine may be playing it.
namespace tk
{
namespace layers
{
constexpr int kMax = Instrument::kLayers;
constexpr float kHostGain = 0.5f;   // (the engine plays a layer at 2 x the gain of the instrument: 0.5 leaves the layers as they are)

inline bool isStack (const Instrument& in) { return in.type == Instrument::Synth && in.engine == 5; }
inline bool used (const Instrument& in, int k) { return k >= 0 && k < kMax && in.lySnd[(size_t) k] != nullptr; }
inline int count (const Instrument& in) { if (! isStack (in)) return 1; int n = 0; for (int k = 0; k < kMax; ++k) n += used (in, k) ? 1 : 0; return n; }
inline int first (const Instrument& in) { for (int k = 0; k < kMax; ++k) if (used (in, k)) return k; return 0; }
inline int valid (const Instrument& in, int k) { return ! isStack (in) ? 0 : used (in, k) ? k : first (in); }   // k when that slot is used, else the first that is

// the place of slot k among the used ones (1 = the first): the number the rack shows
inline int ordinal (const Instrument& in, int k) { int n = 1; for (int j = 0; j < k && j < kMax; ++j) n += used (in, j) ? 1 : 0; return n; }
// every slot has its colour
inline juce::Colour colour (int k) { static const juce::uint32 c[kMax] = { 0xff62c6ff, 0xffffb264, 0xffe07df2, 0xff6be38f, 0xff48d3e8 }; return juce::Colour (c[juce::jlimit (0, kMax - 1, k)]); }
// 0.3.213: the same colour on a page (deeper on the light look, so a frame, a bar or a lit button in it reads on white)
inline juce::Colour colourOn (int k, bool lightPage) { const auto c = colour (k); return lightPage ? c.withMultipliedSaturation (1.15f).withMultipliedBrightness (0.72f) : c; }
// the models a sound can be (the number is its engine; 5 is a stack of layers, 6 the removed physical engine)
inline const char* modelName (int e) { static const char* n[] = { "Classic", "Wavetable", "Granular", "Additive", "VA Synth", "Layers", "Classic", "Vowel", "Drum Kit" }; return n[juce::jlimit (0, 8, e)]; }
constexpr int kModels = 6;   // how many models a sound can be chosen from
inline int modelEngine (int i) { static const int e[kModels] = { 0, 1, 2, 3, 4, 7 }; return e[juce::jlimit (0, kModels - 1, i)]; }
inline bool isModel (int e) { return (e >= 0 && e <= 4) || e == 7 || e == 8; }
inline bool isDrum (const Instrument& in) { return in.type == Instrument::Synth && in.engine == 8; }   // the drum synth (0.3.271): a model of a single synth, never a layer

// The sound of layer k (a single synth is its own, one layer)
inline const Instrument& sound (const Instrument& in, int k)
{
    if (! isStack (in)) return in;
    const auto& s = in.lySnd[(size_t) valid (in, k)];
    return s != nullptr ? *s : layerDefaultSound (4);   // (any model, 7 the vowel engine included)
}

// A copy of an instrument without its audio (the sample belongs to the instrument, not to a sound)
inline std::shared_ptr<Instrument> copyWithoutAudio (Instrument& in)
{
    juce::AudioBuffer<float> keep (std::move (in.sample));
    auto zones = std::move (in.zones);
    auto c = std::make_shared<Instrument> (in);
    in.sample = std::move (keep); in.zones = std::move (zones);
    return c;
}

// Changes the sound of layer k (a single synth: the instrument). A stack gets a new copy of that sound: the one that was there is never written to (undo steps share it).
template <typename F>
void edit (Instrument& in, int k, F&& change)
{
    if (! isStack (in)) { change (in); return; }
    auto c = std::make_shared<Instrument> (sound (in, k));
    change (*c);
    in.lySnd[(size_t) valid (in, k)] = std::move (c);
}

inline void resetMix (Instrument& in, int k) { in.lyMode[k] = 1; in.lyLevel[k] = 1.0f; in.lyPan[k] = 0.0f; in.lyTune[k] = 0.0f; in.lySend[k] = 1.0f; }

// A sound made ready to be a layer: no audio of its own, no effects (those belong to the whole synth)
inline std::shared_ptr<Instrument> asLayer (const Instrument& s)
{
    auto c = std::make_shared<Instrument> (s);
    c->sample.setSize (0, 0); c->zones.reset(); c->type = Instrument::Synth;
    for (int k = 0; k < Instrument::kSynFx; ++k) { c->fxType[k] = 0; c->fxBypass[k] = 0; }
    return c;
}

// One sound -> a stack of that one sound. It sounds the same.
inline void toStack (Instrument& in)
{
    if (isStack (in) || in.type != Instrument::Synth || in.engine == 8) return;   // (a drum kit is never stacked)
    std::shared_ptr<const Instrument> s = asLayer (*copyWithoutAudio (in));
    in.engine = 5; in.lyVer = 3; in.gain = kHostGain; in.engStash = {};
    for (int k = 0; k < kMax; ++k) { in.lySnd[(size_t) k] = nullptr; resetMix (in, k); }
    in.lySnd[0] = std::move (s);
}

// The slot a new layer goes to: the first free one behind the last used one, else any free one (-1: all five are used)
inline int freeSlot (const Instrument& in)
{
    if (! isStack (in)) return 1;
    int last = -1;
    for (int k = 0; k < kMax; ++k) if (used (in, k)) last = k;
    if (last + 1 < kMax) return last + 1;
    for (int k = 0; k < kMax; ++k) if (! used (in, k)) return k;
    return -1;
}

// Adds a layer with this sound (a single synth becomes a stack first). The slot, or -1 when the synth has five already.
inline int add (Instrument& in, const Instrument& snd)
{
    if (in.type != Instrument::Synth || in.engine == 8 || snd.engine == 8 || (isStack (in) && count (in) >= kMax)) return -1;
    std::shared_ptr<const Instrument> s = asLayer (snd);   // (first: `snd` may be the instrument itself)
    toStack (in);
    const int k = freeSlot (in);
    if (k < 0) return -1;
    resetMix (in, k);
    in.lySnd[(size_t) k] = std::move (s);
    return k;
}

// Takes a layer away (the last one stays)
inline bool remove (Instrument& in, int k)
{
    if (! isStack (in) || ! used (in, k) || count (in) <= 1) return false;
    in.lySnd[(size_t) k] = nullptr;
    resetMix (in, k);
    return true;
}

// A stack of one layer whose mix changes nothing: it can be a single synth again
inline bool plain (const Instrument& in)
{
    if (! isStack (in) || count (in) != 1) return false;
    const int k = first (in);
    return in.lyMode[k] != 0 && in.lyLevel[k] == 1.0f && in.lyPan[k] == 0.0f && in.lyTune[k] == 0.0f && in.lySend[k] == 1.0f && std::abs (in.gain - kHostGain) < 1.0e-6f;
}

inline bool collapse (Instrument& in)
{
    if (! plain (in)) return false;
    Instrument r = *in.lySnd[(size_t) first (in)];
    r.name = in.name; r.type = in.type; r.owner = in.owner; r.rootNote = in.rootNote; r.sampleRate = in.sampleRate; r.outTrack = in.outTrack;
    r.source = in.source; r.sampleEdited = in.sampleEdited; r.loopStart = in.loopStart; r.loopEnd = in.loopEnd; r.loopMode = in.loopMode; r.loopXfade = in.loopXfade; r.loopInRel = in.loopInRel; r.slices = in.slices;
    r.smpStart = in.smpStart; r.smpVelStart = in.smpVelStart; r.smpFine = in.smpFine; r.smpVelVol = in.smpVelVol; r.smpMono = in.smpMono; r.chokeGroup = in.chokeGroup; r.smpPanOn = in.smpPanOn; r.smpPan = in.smpPan; r.smpVibDepth = in.smpVibDepth; r.smpVibRate = in.smpVibRate; r.smpVibRise = in.smpVibRise; r.sliceRunOn = in.sliceRunOn; r.sliceFade = in.sliceFade;
    r.zonesPreset = in.zonesPreset; r.zonesSource = in.zonesSource; r.playMode = in.playMode; r.playVoices = in.playVoices; r.bendRange = in.bendRange; r.mpeOff = in.mpeOff; r.overs = in.overs;
    for (int s = 0; s < Instrument::kSynFx; ++s)
    {
        r.fxType[s] = in.fxType[s]; r.fxBypass[s] = in.fxBypass[s];
        for (int p = 0; p < kMaxFxParams; ++p) r.fxP[s][p] = in.fxP[s][p];
    }
    r.sample = std::move (in.sample); r.zones = std::move (in.zones);
    in = std::move (r);
    return true;
}

// Another synth model for a sound (a single synth or a layer). The sound of the model that is left is remembered (engStash) and comes back when that model is chosen
// again; a model that was never chosen starts with every control on its default. What is not a sound control stays.
inline void switchModel (Instrument& s, int to)
{
    to = isModel (to) ? to : juce::jlimit (0, 4, to);
    if (s.engine == to) return;
    auto stash = s.engStash;
    if (s.engine >= 0 && s.engine < (int) stash.size())
    {
        auto snap = copyWithoutAudio (s);
        snap->engStash = {};
        stash[(size_t) s.engine] = snap;
    }
    Instrument fresh = stash[(size_t) to] != nullptr ? Instrument (*stash[(size_t) to]) : defaultSynth (to);
    stash[(size_t) to] = nullptr;   // (the model that is chosen is the sound itself)
    fresh.engStash = stash;
    fresh.engine = to;
    fresh.owner = s.owner; fresh.sampleRate = s.sampleRate; fresh.rootNote = s.rootNote; fresh.wtUser = s.wtUser; fresh.outTrack = s.outTrack;
    fresh.sample = std::move (s.sample);
    if (s.name.isNotEmpty() && vaFindPreset (s.name) < 0) fresh.name = s.name;
    s = std::move (fresh);
}
} // namespace layers
} // namespace tk
