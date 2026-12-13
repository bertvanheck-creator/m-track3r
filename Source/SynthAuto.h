#pragma once
#include "SynthParams.h"
#include "LayerModel.h"
#include <map>

// Automation of the knobs of the built-in synth (0.3.205).
// A lane of such a parameter has track == kInstrumentTrack and param = pluginParamId (instrument, idx) with idx >= kSynAutoBase (a hosted plug-in has fewer than 5000 parameters).
// idx = kSynAutoBase + (VA key table ? kSynVaOff : 0) + key index of synKeys () / vaKeys (). The value 0..1 of the lane runs over the range of the key (logarithmic when it spans
// more than a factor 20 above zero, like a cutoff).
// 0.3.248: a layer of a stack is automated too. Its key carries the slot: key + (slot + 1) * kSynLayerStep (a key below kSynLayerStep: the instrument itself, as before).
// The engine writes such a lane into a copy of the layer's sound of its own (Engine::applyLayerAuto): the sounds of the slots are shared with the undo steps.
namespace tk
{
constexpr int kSynAutoBase = 5000, kSynVaOff = 2500, kSynLayerStep = 400;   // (6 x 400 < 2500: no layer, slots 0..4)

inline bool isSynAutoIdx (int idx) { return idx >= kSynAutoBase && idx < kSynAutoBase + 2 * kSynVaOff; }
inline bool isSynAutoParam (int track, int param)
{
    return track == kInstrumentTrack && param >= kPluginParamBase && isSynAutoIdx ((param - kPluginParamBase) % kPluginParamStride);
}
inline int synAutoParamId (int inst, bool va, int key, int layer = -1)
{
    return pluginParamId (inst, kSynAutoBase + (va ? kSynVaOff : 0) + (layer >= 0 && layer < layers::kMax ? (layer + 1) * kSynLayerStep : 0) + key);
}

struct SynAutoKey
{
    bool ok = false, va = false, isInt = false;
    int inst = 0, key = 0, layer = -1;   // layer: the slot of a stack (-1: the instrument itself)
    float lo = 0.0f, hi = 1.0f;
    juce::String name;
    ParamDef def {};
    void (*set) (Instrument&, float) = nullptr;
    float (*get) (const Instrument&) = nullptr;   // (only the analog table has getters)
};

inline SynAutoKey synAutoDecode (int param)
{
    SynAutoKey k;
    if (param < kPluginParamBase) return k;
    k.inst = (param - kPluginParamBase) / kPluginParamStride;
    int idx = (param - kPluginParamBase) % kPluginParamStride;
    if (! isSynAutoIdx (idx)) return k;
    idx -= kSynAutoBase;
    k.va = idx >= kSynVaOff;
    k.key = k.va ? idx - kSynVaOff : idx;
    if (k.key >= kSynLayerStep) { k.layer = k.key / kSynLayerStep - 1; k.key %= kSynLayerStep; if (k.layer >= layers::kMax) return k; }
    const char* nm = nullptr;
    if (k.va)
    {
        const auto& t = vaKeys();
        if (k.key >= (int) t.size()) return k;
        const auto& e = t[(size_t) k.key];
        k.lo = e.lo; k.hi = e.hi; k.isInt = e.isInt; k.set = e.set; k.get = e.get; nm = e.key;
    }
    else
    {
        const auto& t = synKeys();
        if (k.key >= (int) t.size()) return k;
        const auto& e = t[(size_t) k.key];
        k.lo = e.lo; k.hi = e.hi; k.isInt = e.isInt; k.set = e.set; nm = e.key;
    }
    k.name = nm;
    const float mid = (k.lo > 0.0f && k.hi / k.lo >= 20.0f) ? std::sqrt (k.lo * k.hi) : k.lo;
    k.def = ParamDef { "Synth", k.lo, k.hi, k.lo, mid, "" };
    k.ok = k.set != nullptr;
    return k;
}

inline float synAutoValue (const SynAutoKey& k, float norm)
{
    const float v = normToValue (k.def, juce::jlimit (0.0f, 1.0f, norm));
    return k.isInt ? (float) std::lround (v) : v;
}

// The key of the analog / wavetable ... tables that a control stands for, found by trying every key on a fresh instrument: the first one that changes what the control reads.
// (Used when the user right-clicks a dial; -1: the control is not a parameter that can be automated.) `preferVa`: look in the analog table first.
inline int synAutoFindKey (const std::function<float (const Instrument&)>& get, bool preferVa, bool& va)
{
    if (! get) return -1;
    static const Instrument base;
    const float b0 = get (base);
    auto tryTable = [&] (bool isVa) -> int
    {
        if (isVa)
        {
            const auto& t = vaKeys();
            for (size_t i = 0; i < t.size(); ++i)
            {
                Instrument a;
                t[i].set (a, t[i].hi == b0 ? t[i].lo : t[i].hi);
                if (std::abs (get (a) - b0) > 1.0e-6f) return (int) i;
            }
        }
        else
        {
            const auto& t = synKeys();
            for (size_t i = 0; i < t.size(); ++i)
            {
                Instrument a;
                t[i].set (a, t[i].hi == b0 ? t[i].lo : t[i].hi);
                if (std::abs (get (a) - b0) > 1.0e-6f) return (int) i;
            }
        }
        return -1;
    };
    int k = tryTable (preferVa);
    if (k >= 0) { va = preferVa; return k; }
    k = tryTable (! preferVa);
    if (k >= 0) { va = ! preferVa; return k; }
    return -1;
}
}
