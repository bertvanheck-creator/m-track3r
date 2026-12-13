#pragma once
#include "AnalogPresets.h"
#include "Effects.h"

// The generated factory presets of the synth (0.3.130): "key=value key=value ..." on top of the default synth of an engine, read by synApplyParams. The key table (SynthKeys.inc), the
// presets (SynthPresetData.inc) and the 100 further analog presets (AnalogPresetData2.inc) are written by tools/preset_gen/gen.py: edit the script, not the .inc files.
//
// Keys: the names of SynthKeys.inc (the member names of Instrument), then
//   fxN=type fxNpM=value    effect slot N (0..3) of the synth: the type of Effects.h (1 filter, 2 delay, 3 reverb, 4 chorus, 5 distort, 6 compress, 7 halftime, 8 limiter), parameter M in real units
//   mmNs= mmNd= mmNa= mmNv= matrix row N (0..15): source, destination (ModSys.h numbers), amount, "via" source
//   meNa/meNd/meNs/meNr     free envelope N (0..2): attack, decay, sustain, release
//   mlNshape/mlNrate/mlNphase/mlNfade/mlNsync/mlNmode   free LFO N (0..2)
//   macN=                   macro N (0..3)
//   @k                      from here on the keys are the sound of Layers layer k (0 wavetable, 1 granular, 2 additive, 3 classic, 4 analog VA: the keys of the analog engine, AnalogParams.h);
//                           lv= lt= lp= ls= set its level, tuning (semitones), balance and send; layers that do not appear are switched off
// The effects are always those of the instrument itself (the Layers host), whatever segment they are written in.
namespace tk
{
struct SynKey { const char* key; float lo, hi; bool isInt; void (*set) (Instrument&, float); float (*get) (const Instrument&); };

inline const std::vector<SynKey>& synKeys()
{
    using I = Instrument;
    static const std::vector<SynKey> t {
#include "SynthKeys.inc"
    };
    return t;
}
inline const SynKey* synFindKey (const std::string& key)
{
    static const std::unordered_map<std::string, const SynKey*> m = [] { std::unordered_map<std::string, const SynKey*> r; for (const auto& k : synKeys()) r[k.key] = &k; return r; }();
    const auto it = m.find (key);
    return it == m.end() ? nullptr : it->second;
}

struct SynRow { int engine; const char* bank; const char* name; const char* text; };
inline const std::vector<SynRow>& synRows()
{
    static const std::vector<SynRow> r {
#include "SynthPresetData.inc"
    };
    return r;
}

// "key=value ..." on top of `in`; returns false (and says which) when a key is unknown or, with `strict`, a value lies outside its range (it is kept inside the range either way)
inline bool synApplyParams (Instrument& in, const char* text, juce::String* problem = nullptr, bool strict = false)
{
    bool ok = true;
    auto bad = [&] (const juce::String& s) { ok = false; if (problem != nullptr) *problem << s << "; "; };
    Instrument* cur = &in;
    std::shared_ptr<Instrument> sound;
    int layer = -1; unsigned used = 0;
    auto finish = [&] { if (layer >= 0 && sound != nullptr) in.lySnd[(size_t) layer] = sound; };
    auto digit = [] (char c) { return c >= '0' && c <= '9'; };
    auto limit = [&] (const std::string& key, double v, double lo, double hi) -> float
    {
        if (strict && (v < lo - 1.0e-6 || v > hi + 1.0e-6)) bad (juce::String (key) + "=" + juce::String (v) + " is outside " + juce::String (lo) + ".." + juce::String (hi));
        return (float) juce::jlimit (lo, hi, v);
    };
    const char* c = text;
    while (*c != 0)
    {
        while (*c == ' ') ++c;
        if (*c == 0) break;
        const char* end = c; while (*end != 0 && *end != ' ') ++end;
        const char* eq = c; while (eq < end && *eq != '=') ++eq;
        const std::string key (c, (size_t) (eq - c));
        const double v = eq < end ? std::strtod (eq + 1, nullptr) : 0.0;
        c = end;
        if (key.empty()) continue;
        if (key[0] == '@')
        {
            finish();
            layer = juce::jlimit (0, Instrument::kLayers - 1, std::atoi (key.c_str() + 1));
            sound = std::make_shared<Instrument> (layerDefaultSound (Instrument::layerEngine (layer)));
            cur = sound.get(); in.lyMode[layer] = 1; used |= 1u << layer;
            continue;
        }
        if (layer >= 0 && key.size() == 2 && key[0] == 'l' && (key[1] == 'v' || key[1] == 't' || key[1] == 'p' || key[1] == 's'))
        {
            const size_t k = (size_t) layer;
            if (key[1] == 'v') in.lyLevel[k] = limit (key, v, 0.0, 1.0);
            else if (key[1] == 't') in.lyTune[k] = limit (key, v, -24.0, 24.0);
            else if (key[1] == 'p') in.lyPan[k] = limit (key, v, -1.0, 1.0);
            else in.lySend[k] = limit (key, v, 0.0, 1.0);
            continue;
        }
        const bool fx = key.size() >= 3 && key[0] == 'f' && key[1] == 'x' && digit (key[2]);
        if (fx)
        {
            const int s = key[2] - '0';
            if (s >= Instrument::kSynFx) { bad ("effect slot " + juce::String (s)); continue; }
            if (key.size() == 3)   // fxN=type: the effect with its default values
            {
                const int type = juce::jlimit (0, kNumEffects - 1, (int) std::lround (v));
                in.fxType[s] = type; in.fxBypass[s] = 0;
                if (type > 0) { const auto& d = effectDef (type); for (int k = 0; k < kMaxFxParams; ++k) in.fxP[s][k] = k < d.numParams ? d.params[k].def : 0.0f; }
            }
            else if (key[3] == 'p' && key.size() >= 5 && in.fxType[s] > 0)
            {
                const int k = std::atoi (key.c_str() + 4); const auto& d = effectDef (in.fxType[s]);
                if (k >= 0 && k < d.numParams) in.fxP[s][k] = limit (key, v, d.params[k].min, d.params[k].max); else bad (juce::String (key));
            }
            else bad (juce::String (key));
            continue;
        }
        if (key.size() >= 4 && key[0] == 'm' && key[1] == 'm' && digit (key[2]))   // mmNs / mmNd / mmNa / mmNv
        {
            const int r = key[2] - '0';
            if (r >= Instrument::kMods) { bad (juce::String (key)); continue; }
            const char w = key[3];
            if (w == 's') cur->mmSrc[r] = (int) limit (key, v, 0, modsys::SrcCount - 1);
            else if (w == 'v') cur->mmVia[r] = (int) limit (key, v, 0, modsys::SrcCount - 1);
            else if (w == 'd') { const int d = (int) std::lround (v); cur->mmDst[r] = modsys::validDst (d) ? d : (int) limit (key, v, 0, modsys::DstCount - 1); }   // (0.3.258: or the number of a key)
            else if (w == 'a') cur->mmAmt[r] = limit (key, v, -1.0, 1.0);
            else bad (juce::String (key));
            continue;
        }
        if (key.size() >= 4 && key[0] == 'm' && (key[1] == 'e' || key[1] == 'l') && digit (key[2]))   // free envelopes meNa/d/s/r, free LFOs mlN...
        {
            const int n = key[2] - '0'; const std::string w = key.substr (3);
            if (key[1] == 'e' && n < Instrument::kMEnv)
            {
                if (w == "a") cur->meA[n] = limit (key, v, 0.0, 5.0);
                else if (w == "d") cur->meD[n] = limit (key, v, 0.001, 5.0);
                else if (w == "s") cur->meS[n] = limit (key, v, 0.0, 1.0);
                else if (w == "r") cur->meR[n] = limit (key, v, 0.001, 8.0);
                else bad (juce::String (key));
            }
            else if (key[1] == 'l' && n < Instrument::kMLfo)
            {
                if (w == "shape") cur->mlShape[n] = (int) limit (key, v, 0, modsys::kShapes - 1);
                else if (w == "rate") cur->mlRate[n] = limit (key, v, 0.01, 40.0);
                else if (w == "phase") cur->mlPhase[n] = limit (key, v, 0.0, 1.0);
                else if (w == "fade") cur->mlFade[n] = limit (key, v, 0.0, 10.0);
                else if (w == "sync") cur->mlSync[n] = (int) limit (key, v, 0, 8);
                else if (w == "mode") cur->mlMode[n] = (int) limit (key, v, 0, 1);
                else bad (juce::String (key));
            }
            else bad (juce::String (key));
            continue;
        }
        if (key.size() == 4 && key.compare (0, 3, "mac") == 0 && digit (key[3]))
        {
            const int n = key[3] - '0';
            if (n < Instrument::kMacros) cur->macro[n] = limit (key, v, 0.0, 1.0); else bad (juce::String (key));
            continue;
        }
        if (layer == 4)   // the analog layer: the keys of the analog engine
        {
            const auto* k = vaFindKey (key.c_str());
            if (k == nullptr) { bad ("unknown analog key '" + juce::String (key) + "'"); continue; }
            k->set (*cur, limit (key, v, k->lo, k->hi));
            continue;
        }
        const auto* k = synFindKey (key);
        if (k == nullptr) { bad ("unknown key '" + juce::String (key) + "'"); continue; }
        k->set (*cur, limit (key, v, k->lo, k->hi));
    }
    finish();
    if (layer >= 0) for (int k = 0; k < Instrument::kLayers; ++k) if ((used & (1u << k)) == 0) { in.lyMode[k] = 0; in.lySnd[(size_t) k] = nullptr; }   // a layered preset has the layers it names, no others
    return ok;
}
}
