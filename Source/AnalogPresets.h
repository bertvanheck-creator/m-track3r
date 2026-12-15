#pragma once
#include "AnalogParams.h"
#include "DrumKits.h"

// The 200 factory presets of the analog engine, and the init sound a new synth instrument starts with (0.3.72). Presets the user imports from AN1x banks (0.3.76) come after them.
// (0.3.75 also had 708 built-in presets from the WCOG AN1x banks; 0.3.77 took them out again: the same banks can be imported with IMPORT..., the old tables are kept in tools/an1x_import/archive_0.3.76.)
namespace tk
{
#include "AnalogPresetData.inc"

// loudness of every preset (index 200: the init sound), made by --va-gain-gen so a note of each one is about equally loud
inline const float kVaGains[201] = {
#include "AnalogGains.inc"
};

constexpr int kVaNumFactory = 200;
constexpr int kVaNumPresets = kVaNumFactory;   // the BUILT-IN presets: the factory ones. The user's own presets come after them (vaNumPresets()).
constexpr int kVaNumFactoryCategories = (int) (sizeof (kVaCategories) / sizeof (kVaCategories[0]));
constexpr int kVaFirstUserCategory = kVaNumFactoryCategories;

// The user's presets (0.3.76): AN1x banks the user imported from a file, one bank each, kept in a file of their own (see AnalogImport.h). They follow the built-in
// presets in the list, so the preset number of the first one is kVaNumPresets. Only the user interface touches this list; a preset copies its values into an instrument.
struct VaUserPreset { int bank = 0; std::string name, params; float gain = 0.3f; };
struct VaUserStore
{
    std::vector<std::string> banks;
    std::vector<VaUserPreset> presets;   // grouped by bank, in the order of the banks
};
inline VaUserStore& vaUser() { static VaUserStore s; return s; }
inline int vaNumPresets() { return kVaNumPresets + (int) vaUser().presets.size(); }

inline VaPresetDef vaPresetDef (int i)   // (the text pointers of a user preset stay valid until the list of user presets changes)
{
    i = juce::jlimit (0, vaNumPresets() - 1, i);
    if (i < kVaNumFactory) return kVaPresetDefs[i];
    const auto& u = vaUser().presets[(size_t) (i - kVaNumPresets)];
    return { kVaFirstUserCategory + u.bank, u.name.c_str(), u.params.c_str() };
}
inline float vaPresetGain (int i)
{
    i = juce::jlimit (0, vaNumPresets() - 1, i);
    if (i < kVaNumFactory) return kVaGains[i];
    return vaUser().presets[(size_t) (i - kVaNumPresets)].gain;
}

// what a preset starts from: the plain analog voice (one saw through the ladder filter, a little analogue life, nothing else)
inline Instrument vaBase()
{
    Instrument in;
    in.type = Instrument::Synth; in.engine = 4;
    in.wave = Instrument::Saw; in.wave2 = Instrument::Saw; in.lvl1 = 1.0f; in.mix2 = 0.0f;
    in.vaFilt = 0; in.cutoff = 6000.0f; in.reso = 0.2f; in.fltEnv = 0.0f; in.fltDecay = 0.3f; in.fltSus = 0.0f; in.fltRel = 0.3f;
    in.attack = 0.004f; in.decay = 0.3f; in.sustain = 0.8f; in.release = 0.2f;
    in.vaDrift = 0.25f; in.vaTol = 0.25f;
    return in;
}

// the default synth (0.3.119): every control on its default, so the sound is the plainest one there is: one saw through the ladder low-pass,
// no envelope on the filter, no second oscillator, no unison, no chorus, no drift. (Before 0.3.119 this was a decorated AN1x-style voice.)
// Only the loudness is not the knob default: it is calibrated, like the gain of every preset (AnalogGains.inc).
inline Instrument vaInit()
{
    Instrument in;
    in.type = Instrument::Synth; in.engine = 4;
    in.name = "Synth";
    in.gain = kVaGains[kVaNumFactory];
    return in;
}

// A synth instrument of the given engine (0 Classic, 1 Wavetable, 2 Granular, 3 Additive, 4 Analog VA, 5 Layers) with every control on its default: what
// switching the engine of a synth instrument gives (0.3.119). The Analog VA engine's default is the init voice above. A stack (5) starts with one layer, the
// default wavetable synth.
inline Instrument defaultSynth (int engine)
{
    if (engine == 4) return vaInit();
    Instrument in;
    in.type = Instrument::Synth; in.engine = engine == 5 || engine == 7 || engine == 8 ? engine : juce::jlimit (0, 3, engine);
    in.name = "Synth";
    if (in.engine == 8) { drum::applyKit (in.dPads, 0); in.name = "Drum Kit"; }   // (the drum synth starts as the 808 kit)
    if (in.engine == 5) { Instrument first; first.type = Instrument::Synth; first.engine = 1; first.name = "Synth"; in.lySnd[0] = std::make_shared<const Instrument> (first); }
    return in;
}

// The default synth of every model (0 Classic .. 4 Analog VA, 7 Vowel), made once.
inline const Instrument& layerDefaultSound (int engine)
{
    static const std::array<Instrument, 9> d = [] { std::array<Instrument, 9> a; for (int e = 0; e < 9; ++e) a[(size_t) e] = defaultSynth (e == 5 || e == 6 ? 0 : e); return a; }();
    return d[(size_t) juce::jlimit (0, 8, engine)];   // (7: the vowel engine, 8: the drum synth)
}

// "key=value key=value ..." on top of `in`; returns false (and says which) when a key is unknown or a value is outside its range
inline bool vaApplyParams (Instrument& in, const char* text, juce::String* problem = nullptr, bool strict = false)
{
    bool ok = true;
    const char* c = text;
    while (*c != 0)
    {
        while (*c == ' ') ++c;
        if (*c == 0) break;
        const char* eq = c; while (*eq != 0 && *eq != '=' && *eq != ' ') ++eq;
        const char* end = eq; while (*end != 0 && *end != ' ') ++end;
        const std::string key (c, (size_t) (eq - c));
        const float v = *eq == '=' ? std::strtof (eq + 1, nullptr) : 0.0f;
        const auto* k = vaFindKey (key.c_str());
        if (k == nullptr) { ok = false; if (problem != nullptr) *problem << "unknown key '" << key << "'; "; }
        else
        {
            if (strict && (v < k->lo || v > k->hi)) { ok = false; if (problem != nullptr) *problem << key << "=" << juce::String (v) << " is outside " << juce::String (k->lo) << ".." << juce::String (k->hi) << "; "; }
            k->set (in, juce::jlimit (k->lo, k->hi, v));
        }
        c = end;
    }
    return ok;
}

inline int vaFindPreset (const juce::String& name) { for (int i = 0; i < vaNumPresets(); ++i) if (name == vaPresetDef (i).name) return i; return -1; }
inline const char* vaPresetName (int i) { return vaPresetDef (i).name; }
inline int vaPresetCategory (int i) { return vaPresetDef (i).cat; }
inline int vaNumCategories() { return kVaFirstUserCategory + (int) vaUser().banks.size(); }
inline const char* vaCategoryName (int c)
{
    c = juce::jlimit (0, vaNumCategories() - 1, c);
    return c < kVaNumFactoryCategories ? kVaCategories[c] : vaUser().banks[(size_t) (c - kVaFirstUserCategory)].c_str();
}

// ---- the user's presets: add (a new bank per call), delete a preset, delete a whole bank
inline int vaUserAddBank (const juce::String& wanted)
{
    auto& u = vaUser();
    juce::String name = wanted.trim().substring (0, 26);
    if (name.isEmpty()) name = "USER";
    juce::String unique = name; int n = 2;
    for (;;)
    {
        bool taken = false;
        for (int c = 0; c < vaNumCategories(); ++c) if (unique.equalsIgnoreCase (vaCategoryName (c))) taken = true;
        if (! taken) break;
        unique = name.substring (0, 22) + " " + juce::String (n++);
    }
    u.banks.push_back (unique.toStdString());
    return (int) u.banks.size() - 1;
}
inline void vaUserAddPreset (int bank, const juce::String& name, const juce::String& params, float gain)
{
    auto& u = vaUser();
    if (bank < 0 || bank >= (int) u.banks.size()) return;
    VaUserPreset p; p.bank = bank; p.name = name.toStdString(); p.params = params.toStdString(); p.gain = juce::jlimit (0.02f, 1.5f, gain);
    size_t at = u.presets.size();   // behind the last preset of its bank (the banks stay grouped)
    for (size_t i = 0; i < u.presets.size(); ++i) if (u.presets[i].bank > bank) { at = i; break; }
    u.presets.insert (u.presets.begin() + (std::ptrdiff_t) at, p);
}
inline void vaUserDropEmptyBanks()
{
    auto& u = vaUser();
    for (int b = (int) u.banks.size() - 1; b >= 0; --b)
    {
        bool used = false; for (const auto& p : u.presets) if (p.bank == b) used = true;
        if (used) continue;
        u.banks.erase (u.banks.begin() + b);
        for (auto& p : u.presets) if (p.bank > b) --p.bank;
    }
}
inline bool vaUserRemovePreset (int index)   // a preset number (>= kVaNumPresets)
{
    auto& u = vaUser(); const int i = index - kVaNumPresets;
    if (i < 0 || i >= (int) u.presets.size()) return false;
    u.presets.erase (u.presets.begin() + i);
    vaUserDropEmptyBanks();
    return true;
}
inline int vaUserRemoveBank (int category)   // a bank number (>= kVaFirstUserCategory); returns how many presets went with it
{
    auto& u = vaUser(); const int b = category - kVaFirstUserCategory;
    if (b < 0 || b >= (int) u.banks.size()) return 0;
    int n = 0;
    for (size_t i = u.presets.size(); i-- > 0;) if (u.presets[i].bank == b) { u.presets.erase (u.presets.begin() + (std::ptrdiff_t) i); ++n; }
    vaUserDropEmptyBanks();   // the bank is empty now, so it goes
    return n;
}
inline int vaUserPresetsInBank (int category) { int n = 0; for (const auto& p : vaUser().presets) if (p.bank == category - kVaFirstUserCategory) ++n; return n; }
inline void vaUserClear() { vaUser().banks.clear(); vaUser().presets.clear(); }

// A preset as a complete instrument: every analog control from the base sound, then the preset's own settings on top. Name and loudness come with it.
inline Instrument vaPresetInstrument (int index)
{
    index = juce::jlimit (0, vaNumPresets() - 1, index);
    Instrument in = vaBase();
    vaApplyParams (in, vaPresetDef (index).params);
    in.name = vaPresetDef (index).name;
    in.gain = vaPresetGain (index);
    return in;
}

// Puts a preset into an existing instrument: the analog controls and the name change, everything else of the instrument stays (it is a synth with engine 4 afterwards)
inline void vaApplyPreset (Instrument& in, int index)
{
    const Instrument p = vaPresetInstrument (index);
    for (const auto& k : vaKeys()) k.set (in, k.get (p));
    in.envCurveA = p.envCurveA; in.envCurveD = p.envCurveD; in.envCurveR = p.envCurveR;
    in.type = Instrument::Synth; in.engine = 4;
    in.name = p.name;
}
}
