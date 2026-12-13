#pragma once
#include "VisualSettings.h"
#include <vector>
#include <functional>
#include <algorithm>

// What the Visual synth keeps with a song on top of the 55 settings of the look (0.3.223 - 0.3.227):
//   macros       eight knobs that each move several settings at once
//   routes       a sound (a track, a band of the mix, the beat, an LFO) moves a setting
//   sections     a look per song section and the transition into it (the picture follows the song)
//   text         title and artist over the picture
//   live         the two decks, the crossfader and the pads of the live (VJ) mode
// Only data and small pure helpers: the moving parts are in VisualBrain.h.
namespace tk
{
// " · " (written as UTF-8 bytes: a plain char string is not read as UTF-8)
inline juce::String visDot() { return juce::String::fromUTF8 (" \xc2\xb7 "); }
constexpr int kVisMacros = 8, kVisLfos = 4, kVisDrifts = 2, kVisMaxRoutes = 32, kVisPads = 16, kVisHolds = 12;
constexpr int kVisMaxVariants = 3, kVisMaxLanes = 8, kVisMaxLanePoints = 256, kVisLaneMacro = 1000;   // (a lane target of 1000 + n is macro n)

// ---- the sources of the routes: a track (its number), or one of these
enum VisSource
{
    kVisSrcTrack = 0,                 // + the track number (0..127)
    kVisSrcBass = 1000, kVisSrcMid, kVisSrcHigh, kVisSrcLevel,
    kVisSrcBeat, kVisSrcBar, kVisSrcSection,
    kVisSrcLfo1, kVisSrcLfo2,
    kVisSrcLfo3, kVisSrcLfo4,         // (0.3.232; the LFOs follow each other)
    kVisSrcDrift1, kVisSrcDrift2,     // slow smooth random movement
    kVisSrcEnd
};
inline bool visSrcIsPulse (int src) { return src == kVisSrcBeat || src == kVisSrcBar || src == kVisSrcSection; }
inline juce::String visSrcName (int src, const std::function<juce::String (int)>& trackName = {})
{
    switch (src)
    {
        case kVisSrcBass: return "Low (bass)";
        case kVisSrcMid: return "Mid";
        case kVisSrcHigh: return "High";
        case kVisSrcLevel: return "Loudness";
        case kVisSrcBeat: return "Every beat";
        case kVisSrcBar: return "Every bar";
        case kVisSrcSection: return "New section";
        case kVisSrcLfo1: return "LFO 1";
        case kVisSrcLfo2: return "LFO 2";
        case kVisSrcLfo3: return "LFO 3";
        case kVisSrcLfo4: return "LFO 4";
        case kVisSrcDrift1: return "Drift (2 bars)";
        case kVisSrcDrift2: return "Drift (8 bars)";
        default: break;
    }
    if (src >= kVisSrcTrack && src < kVisSrcTrack + 128) return trackName ? trackName (src) : "Track " + juce::String (src + 1).paddedLeft ('0', 2);
    return "?";
}

// What a setting can be moved by (a macro or a route): the sliders; the scene and the palette only step (a route in "steps")
inline bool visModulatable (int id) { return id >= 0 && id < kNumVisParams && visParams()[(size_t) id].choices == nullptr; }
inline bool visSteppable (int id) { return visModulatable (id) || id == vpScene || id == vpPalette || id == vpLayer2; }

#define TK_VIS_TRANSITIONS "Cut|Crossfade|White flash|Zoom through|Glitch wipe|Ink bleed|Shatter|Luma|Circle|Wipe|Liquid morph|Pixel dissolve|Beat swap"
#define TK_VIS_LENGTHS "1 beat|2 beats|1 bar|2 bars|4 bars|8 bars|16 bars"
constexpr int kVisNumTransitions = 13, kVisNumLengths = 7;
inline double visLengthBeats (int i) { static const double b[] = { 1, 2, 4, 8, 16, 32, 64 }; return b[juce::jlimit (0, kVisNumLengths - 1, i)]; }

// ---- how a transition moves from 0 to 1
#define TK_VIS_CURVES "Linear|Smooth|Speed up|Slow down|Beat steps"
constexpr int kVisNumCurves = 5;
inline float visSmooth (float p) { return p * p * (3.0f - 2.0f * p); }
// `p` 0..1 of a transition that lasts `beats`
inline float visEase (float p, int curve, double beats)
{
    p = juce::jlimit (0.0f, 1.0f, p);
    switch (curve)
    {
        case 1: return visSmooth (p);
        case 2: return p * p;
        case 3: return 1.0f - (1.0f - p) * (1.0f - p);
        case 4:
        {
            if (p >= 1.0f) return 1.0f;
            const float steps = juce::jmax (4.0f, (float) std::round (beats));   // (a step on every beat; short ones in quarters)
            const float x = p * steps, k = std::floor (x);
            return (k + visSmooth (juce::jmin (1.0f, (x - k) * 4.0f))) / steps;
        }
        default: return p;
    }
}

// Smooth random movement 0..1 that depends only on the beat (the same in the export as on the screen)
inline float visNoise (double x, int seed)
{
    auto value = [seed] (juce::int64 n)
    {
        juce::uint64 h = (juce::uint64) n * 0x9E3779B97F4A7C15ull + (juce::uint64) seed * 0xBF58476D1CE4E5B9ull;
        h ^= h >> 31; h *= 0x94D049BB133111EBull; h ^= h >> 29;
        return (float) (h & 0xffffffu) / (float) 0xffffffu;
    };
    const double f = std::floor (x);
    const auto n = (juce::int64) f;
    const float a = value (n), b = value (n + 1);
    return a + (b - a) * visSmooth ((float) (x - f));
}

// ---- the other choices of 0.3.232
#define TK_VIS_SOFT "Off|1/2 beat|1 beat|2 beats|1 bar"                      // how fast a changed list setting (scene, palette, filter...) fades in
inline double visSoftBeats (int i) { static const double b[] = { 0, 0.5, 1, 2, 4 }; return b[juce::jlimit (0, 4, i)]; }
#define TK_VIS_VAR_EVERY "2 bars|4 bars|8 bars|16 bars"
inline double visVarBeats (int i) { static const double b[] = { 8, 16, 32, 64 }; return b[juce::jlimit (0, 3, i)]; }
#define TK_VIS_BUILD "Off|2 bars|4 bars|8 bars"
inline double visBuildBeats (int i) { static const double b[] = { 0, 8, 16, 32 }; return b[juce::jlimit (0, 3, i)]; }
#define TK_VIS_DROPS "Nothing|White flash|Zoom punch|Glitch burst|Black then flash"
#define TK_VIS_ON_BREAK "Nothing|Calm down|Black & white|Dim"                 // the kick drops out
#define TK_VIS_ON_RETURN "Nothing|White flash|Zoom punch|Glitch burst"        // the kick comes back
#define TK_VIS_ON_FILL "Nothing|Glitch burst|Zoom punch|Colour jump"          // a bar with many more hits than usual
inline juce::StringArray visTransitionNames() { return juce::StringArray::fromTokens (TK_VIS_TRANSITIONS, "|", ""); }
inline juce::StringArray visLengthNames() { return juce::StringArray::fromTokens (TK_VIS_LENGTHS, "|", ""); }

#define TK_VIS_LFO_SHAPES "Sine|Triangle|Saw|Square|Random"
#define TK_VIS_LFO_RATES "1/4 beat|1/2 beat|1 beat|2 beats|1 bar|2 bars|4 bars|8 bars|16 bars|32 bars|64 bars"
constexpr int kVisNumLfoRates = 11;
inline double visLfoBeats (int i) { static const double b[] = { 0.25, 0.5, 1, 2, 4, 8, 16, 32, 64, 128, 256 }; return b[juce::jlimit (0, kVisNumLfoRates - 1, i)]; }

// The hold effects of the live mode, in the order of their keys 1 2 3 4 5 6 7 8 9 0 - =
inline const juce::StringArray& visHoldNames()
{
    static const juce::StringArray n { "Strobe", "Blackout", "Freeze", "Invert", "Stutter 1/8", "White flash", "Zoom punch", "Mirror", "Glitch burst", "Slow motion", "Kaleido", "Black & white" };
    return n;
}
inline const char* visHoldKeys() { return "1234567890-="; }
inline const char* visPadKeys() { return "QWERTYUIASDFGHJK"; }

//==============================================================================
struct VisMacroLink { int param = vpSpeed; float amount = 0.5f; };   // amount -1..1: the part of the setting's range it moves when the knob goes from the middle to the end
struct VisMacro
{
    juce::String name;
    float value = 0.5f;               // 0..1, the middle does nothing
    std::vector<VisMacroLink> links;
};
struct VisRoute
{
    int src = kVisSrcBass, param = vpZoom;
    float amount = 0.3f;              // -1..1 of the setting's range
    float attack = 0.0f, release = 180.0f;   // ms
    int mode = 0;                     // 0 follows the source, 1 steps on every pulse
};
struct VisLfo { int shape = 0, rate = 4; };
struct VisVariant { juce::String name; VisualSettings look; };
struct VisSectionLook
{
    juce::String section;             // the name of the song part (or of the pattern, where it has no section)
    juce::String lookName;            // the preset it was made from (for the label)
    VisualSettings look;
    int transition = 1, length = 1;   // the way into this section
    bool early = true;                // true: the transition starts before the section and lands on its first beat
    float energy = 0.5f;              // the Energy macro while the section plays
    int curve = 1;                    // how the transition moves (TK_VIS_CURVES)
    std::vector<VisVariant> variants; // more looks that take turns with `look` while the section plays
    int varEvery = 1;                 // TK_VIS_VAR_EVERY
    float evolve = 0.0f;              // 0..1: how far the settings wander by themselves
    int build = 0;                    // the build-up before this section (TK_VIS_BUILD)
    int drop = 0;                     // what happens on its first beat (TK_VIS_DROPS)
};
// A curve over the song: points (beat, value 0..1 of the range of the setting) with straight lines between them
struct VisPoint { double beat = 0.0; float value = 0.5f; };
struct VisLane
{
    int target = vpZoom;              // a setting, or kVisLaneMacro + n
    std::vector<VisPoint> points;     // sorted by beat
    float at (double beat) const
    {
        if (points.empty()) return 0.5f;
        if (beat <= points.front().beat) return points.front().value;
        for (size_t i = 1; i < points.size(); ++i)
            if (beat < points[i].beat)
            {
                const auto& a = points[i - 1]; const auto& b = points[i];
                return a.value + (b.value - a.value) * (float) ((beat - a.beat) / juce::jmax (1.0e-9, b.beat - a.beat));
            }
        return points.back().value;
    }
    void sort() { std::stable_sort (points.begin(), points.end(), [] (const VisPoint& a, const VisPoint& b) { return a.beat < b.beat; }); }
};
inline bool visLaneTargetOk (int t) { return (t >= kVisLaneMacro && t < kVisLaneMacro + kVisMacros) || visModulatable (t); }
struct VisText
{
    bool on = false;
    juce::String title, artist;
    int shown = 0;                    // 0 the first 5 seconds, 1 the whole time, 2 at every new section
    int place = 1;                    // 0 top, 1 middle, 2 bottom
    bool operator== (const VisText& o) const { return on == o.on && title == o.title && artist == o.artist && shown == o.shown && place == o.place; }
    bool operator!= (const VisText& o) const { return ! (*this == o); }
};
#define TK_VIS_TEXT_SHOWN "The first 5 seconds|The whole time|At every new section"
#define TK_VIS_TEXT_PLACE "Top|Middle|Bottom"

inline const std::array<const char*, kVisPads>& visDefaultPads()
{
    static const std::array<const char*, kVisPads> p { "Synthwave horizon", "Acid overdrive", "Neon metropolis", "Spiral galaxy", "Warp speed", "Mandala", "Chemical spirals", "Equalizer wall",
                                                        "Mandelbulb orbit", "Spectrum halo", "Meltdown", "Digital decay", "Black hole", "Coral reef", "Temple flight", "Lava lamp" };
    return p;
}

struct VisLive
{
    VisualSettings deckA, deckB;
    juce::String nameA, nameB;
    float fader = 0.0f;               // 0 deck A .. 1 deck B
    std::array<juce::String, kVisPads> pads;
    VisLive() { for (int i = 0; i < kVisPads; ++i) pads[(size_t) i] = visDefaultPads()[(size_t) i]; }
};

#define TK_VIS_MODES "Free|Follow the song|Live"

//==============================================================================
inline void visDefaultMacros (std::array<VisMacro, kVisMacros>& m)
{
    auto set = [&m] (int i, const char* name, std::initializer_list<VisMacroLink> l) { m[(size_t) i].name = name; m[(size_t) i].value = 0.5f; m[(size_t) i].links = l; };
    set (0, "Energy", { { vpSpeed, 0.35f }, { vpPunch, 0.6f }, { vpGlow, 0.4f }, { vpTrails, -0.3f }, { vpFlash, 0.3f } });
    set (1, "Chaos",  { { vpWarp, 0.6f }, { vpTwist, 0.4f }, { vpGlitch, 0.35f }, { vpChroma, 0.4f } });
    set (2, "Colour", { { vpHue, 0.8f }, { vpSat, 0.3f }, { vpHueCycle, 0.15f } });
    set (3, "Depth",  { { vpEchoZoom, 0.6f }, { vpFisheye, 0.4f }, { vpZoom, -0.15f }, { vpVignette, 0.3f } });
    set (4, "Speed",  { { vpSpeed, 0.7f }, { vpSpin, 0.2f } });
    set (5, "Glitch", { { vpGlitch, 0.8f }, { vpChroma, 0.5f }, { vpFx1Amt, 0.5f } });
    set (6, "Glow",   { { vpGlow, 0.8f }, { vpBright, 0.15f }, { vpTrails, 0.3f } });
    set (7, "Warp",   { { vpWarp, 0.8f }, { vpTwist, 0.5f }, { vpFisheye, 0.3f } });
}

// A look with the macros turned: each knob moves its settings from where the look has them
inline VisualSettings visApplyMacros (VisualSettings s, const std::array<VisMacro, kVisMacros>& m, float energy = -1.0f)
{
    for (int i = 0; i < kVisMacros; ++i)
    {
        const float d = (i == 0 && energy >= 0.0f ? energy : m[(size_t) i].value) - 0.5f;
        if (std::abs (d) < 1.0e-4f) continue;
        for (const auto& l : m[(size_t) i].links)
        {
            if (! visModulatable (l.param)) continue;
            const auto& p = visParams()[(size_t) l.param];
            s.set (l.param, s.get (l.param) + d * l.amount * (p.hi - p.lo));
        }
    }
    return s;
}

//==============================================================================
struct VisualRig
{
    int mode = 0;                                  // 0 free, 1 follow the song, 2 live
    std::array<VisMacro, kVisMacros> macros;
    std::vector<VisRoute> routes;
    std::array<VisLfo, kVisLfos> lfos;
    std::vector<VisSectionLook> sections;
    int vTransition = 1, vLength = 1;              // how the pattern command Vxx changes the look
    VisText text;
    VisLive live;
    int vCurve = 1;                                            // the curve of the Vxx transition
    int autoTransition = 1, autoLength = 2, autoCurve = 1;     // "Change scene" of the rack goes over like this
    int soft = 2;                                              // a changed list setting fades over (TK_VIS_SOFT)
    float evolve = 0.0f;                                       // the wandering of the free look
    std::vector<VisLane> lanes;                                // automation over the song
    int onBreak = 0, onReturn = 0, onFill = 0;                 // the picture reacts to the music

    VisualRig() { reset(); }
    void reset()
    {
        mode = 0;
        visDefaultMacros (macros);
        routes.clear();
        lfos[0] = { 0, 4 }; lfos[1] = { 4, 0 }; lfos[2] = { 1, 6 }; lfos[3] = { 0, 8 };
        vCurve = 1; autoTransition = 1; autoLength = 2; autoCurve = 1; soft = 2; evolve = 0.0f;
        lanes.clear(); onBreak = onReturn = onFill = 0;
        sections.clear();
        vTransition = 1; vLength = 1;
        text = {};
        live = {};
    }
    bool isDefault() const { return JSON (toVar()) == JSON (VisualRig().toVar()); }
    static juce::String JSON (const juce::var& v) { return juce::JSON::toString (v, true); }

    VisSectionLook* sectionLook (const juce::String& name) { for (auto& s : sections) if (s.section == name) return &s; return nullptr; }
    const VisSectionLook* sectionLook (const juce::String& name) const { for (auto& s : sections) if (s.section == name) return &s; return nullptr; }

    juce::var toVar() const
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("mode", mode);
        juce::Array<juce::var> ms;
        for (auto& m : macros)
        {
            auto* mo = new juce::DynamicObject();
            mo->setProperty ("name", m.name);
            mo->setProperty ("value", m.value);
            juce::Array<juce::var> ls;
            for (auto& l : m.links) { juce::Array<juce::var> pair; pair.add (visParams()[(size_t) l.param].key); pair.add (l.amount); ls.add (pair); }
            mo->setProperty ("links", ls);
            ms.add (juce::var (mo));
        }
        o->setProperty ("macros", ms);
        juce::Array<juce::var> rs;
        for (auto& r : routes)
        {
            auto* ro = new juce::DynamicObject();
            ro->setProperty ("src", r.src); ro->setProperty ("param", visParams()[(size_t) r.param].key); ro->setProperty ("amount", r.amount);
            ro->setProperty ("attack", r.attack); ro->setProperty ("release", r.release); ro->setProperty ("mode", r.mode);
            rs.add (juce::var (ro));
        }
        o->setProperty ("routes", rs);
        juce::Array<juce::var> lf;
        for (auto& l : lfos) { juce::Array<juce::var> pair; pair.add (l.shape); pair.add (l.rate); lf.add (pair); }
        o->setProperty ("lfos", lf);
        juce::Array<juce::var> ss;
        for (auto& s : sections)
        {
            auto* so = new juce::DynamicObject();
            so->setProperty ("section", s.section); so->setProperty ("lookName", s.lookName); so->setProperty ("look", s.look.toVar());
            so->setProperty ("transition", s.transition); so->setProperty ("length", s.length); so->setProperty ("early", s.early); so->setProperty ("energy", s.energy);
            so->setProperty ("curve", s.curve); so->setProperty ("varEvery", s.varEvery); so->setProperty ("evolve", s.evolve); so->setProperty ("build", s.build); so->setProperty ("drop", s.drop);
            juce::Array<juce::var> va;
            for (auto& v : s.variants) { auto* vo = new juce::DynamicObject(); vo->setProperty ("name", v.name); vo->setProperty ("look", v.look.toVar()); va.add (juce::var (vo)); }
            so->setProperty ("variants", va);
            ss.add (juce::var (so));
        }
        o->setProperty ("sections", ss);
        o->setProperty ("vTransition", vTransition); o->setProperty ("vLength", vLength);
        o->setProperty ("vCurve", vCurve); o->setProperty ("autoTransition", autoTransition); o->setProperty ("autoLength", autoLength); o->setProperty ("autoCurve", autoCurve);
        o->setProperty ("soft", soft); o->setProperty ("evolve", evolve);
        o->setProperty ("onBreak", onBreak); o->setProperty ("onReturn", onReturn); o->setProperty ("onFill", onFill);
        juce::Array<juce::var> la;
        for (auto& l : lanes)
        {
            auto* lo = new juce::DynamicObject();
            lo->setProperty ("target", l.target >= kVisLaneMacro ? juce::var ("macro" + juce::String (l.target - kVisLaneMacro)) : juce::var (juce::String (visParams()[(size_t) l.target].key)));
            juce::Array<juce::var> pts;
            for (auto& p : l.points) { juce::Array<juce::var> pair; pair.add (p.beat); pair.add (p.value); pts.add (pair); }
            lo->setProperty ("points", pts);
            la.add (juce::var (lo));
        }
        o->setProperty ("lanes", la);
        auto* t = new juce::DynamicObject();
        t->setProperty ("on", text.on); t->setProperty ("title", text.title); t->setProperty ("artist", text.artist); t->setProperty ("shown", text.shown); t->setProperty ("place", text.place);
        o->setProperty ("text", juce::var (t));
        auto* lv = new juce::DynamicObject();
        lv->setProperty ("deckA", live.deckA.toVar()); lv->setProperty ("deckB", live.deckB.toVar());
        lv->setProperty ("nameA", live.nameA); lv->setProperty ("nameB", live.nameB); lv->setProperty ("fader", live.fader);
        juce::Array<juce::var> pads; for (auto& p : live.pads) pads.add (p);
        lv->setProperty ("pads", pads);
        o->setProperty ("live", juce::var (lv));
        return juce::var (o);
    }

    void fromVar (const juce::var& v)
    {
        reset();
        if (v.getDynamicObject() == nullptr) return;
        auto paramOf = [] (const juce::var& key) { for (int i = 0; i < kNumVisParams; ++i) if (key.toString() == visParams()[(size_t) i].key) return i; return -1; };
        mode = juce::jlimit (0, 2, (int) v.getProperty ("mode", 0));
        if (auto* ms = v["macros"].getArray())
            for (int i = 0; i < juce::jmin (kVisMacros, ms->size()); ++i)
            {
                const auto& mv = (*ms)[i];
                auto& m = macros[(size_t) i];
                if (mv.hasProperty ("name")) m.name = mv["name"].toString().substring (0, 24);
                m.value = juce::jlimit (0.0f, 1.0f, (float) (double) mv.getProperty ("value", 0.5));
                if (auto* ls = mv["links"].getArray())
                {
                    m.links.clear();
                    for (auto& l : *ls)
                        if (auto* pair = l.getArray(); pair != nullptr && pair->size() >= 2)
                            if (const int p = paramOf ((*pair)[0]); visModulatable (p)) m.links.push_back ({ p, juce::jlimit (-1.0f, 1.0f, (float) (double) (*pair)[1]) });
                }
            }
        if (auto* rs = v["routes"].getArray())
            for (auto& rv : *rs)
            {
                VisRoute r;
                r.src = (int) rv.getProperty ("src", (int) kVisSrcBass);
                r.param = paramOf (rv["param"]);
                r.amount = juce::jlimit (-1.0f, 1.0f, (float) (double) rv.getProperty ("amount", 0.3));
                r.attack = juce::jlimit (0.0f, 2000.0f, (float) (double) rv.getProperty ("attack", 0.0));
                r.release = juce::jlimit (0.0f, 4000.0f, (float) (double) rv.getProperty ("release", 180.0));
                r.mode = juce::jlimit (0, 1, (int) rv.getProperty ("mode", 0));
                const bool srcOk = (r.src >= 0 && r.src < 128) || (r.src >= kVisSrcBass && r.src < kVisSrcEnd);
                if (srcOk && (r.mode == 1 ? visSteppable (r.param) : visModulatable (r.param)) && (int) routes.size() < kVisMaxRoutes) routes.push_back (r);
            }
        if (auto* lf = v["lfos"].getArray())
            for (int i = 0; i < juce::jmin (kVisLfos, lf->size()); ++i)
                if (auto* pair = (*lf)[i].getArray(); pair != nullptr && pair->size() >= 2) lfos[(size_t) i] = { juce::jlimit (0, 4, (int) (*pair)[0]), juce::jlimit (0, kVisNumLfoRates - 1, (int) (*pair)[1]) };
        if (auto* ss = v["sections"].getArray())
            for (auto& sv : *ss)
            {
                VisSectionLook s;
                s.section = sv["section"].toString();
                s.lookName = sv["lookName"].toString();
                s.look.fromVar (sv["look"]);
                s.transition = juce::jlimit (0, kVisNumTransitions - 1, (int) sv.getProperty ("transition", 1));
                s.length = juce::jlimit (0, kVisNumLengths - 1, (int) sv.getProperty ("length", 1));
                s.early = (bool) sv.getProperty ("early", true);
                s.energy = juce::jlimit (0.0f, 1.0f, (float) (double) sv.getProperty ("energy", 0.5));
                s.curve = juce::jlimit (0, kVisNumCurves - 1, (int) sv.getProperty ("curve", 0));   // (an older song moves as it did: linear)
                s.varEvery = juce::jlimit (0, 3, (int) sv.getProperty ("varEvery", 1));
                s.evolve = juce::jlimit (0.0f, 1.0f, (float) (double) sv.getProperty ("evolve", 0.0));
                s.build = juce::jlimit (0, 3, (int) sv.getProperty ("build", 0));
                s.drop = juce::jlimit (0, 4, (int) sv.getProperty ("drop", 0));
                if (auto* va = sv["variants"].getArray())
                    for (auto& vv : *va)
                        if ((int) s.variants.size() < kVisMaxVariants) { VisVariant var; var.name = vv["name"].toString(); var.look.fromVar (vv["look"]); s.variants.push_back (var); }
                if (sectionLook (s.section) == nullptr) sections.push_back (s);
            }
        vTransition = juce::jlimit (0, kVisNumTransitions - 1, (int) v.getProperty ("vTransition", 1));
        vLength = juce::jlimit (0, kVisNumLengths - 1, (int) v.getProperty ("vLength", 1));
        vCurve = juce::jlimit (0, kVisNumCurves - 1, (int) v.getProperty ("vCurve", 1));
        autoTransition = juce::jlimit (0, kVisNumTransitions - 1, (int) v.getProperty ("autoTransition", 1));
        autoLength = juce::jlimit (0, kVisNumLengths - 1, (int) v.getProperty ("autoLength", 2));
        autoCurve = juce::jlimit (0, kVisNumCurves - 1, (int) v.getProperty ("autoCurve", 1));
        soft = juce::jlimit (0, 4, (int) v.getProperty ("soft", 2));
        evolve = juce::jlimit (0.0f, 1.0f, (float) (double) v.getProperty ("evolve", 0.0));
        onBreak = juce::jlimit (0, 3, (int) v.getProperty ("onBreak", 0));
        onReturn = juce::jlimit (0, 3, (int) v.getProperty ("onReturn", 0));
        onFill = juce::jlimit (0, 3, (int) v.getProperty ("onFill", 0));
        if (auto* la = v["lanes"].getArray())
            for (auto& lv : *la)
            {
                VisLane l;
                const auto t = lv["target"].toString();
                l.target = t.startsWith ("macro") ? kVisLaneMacro + t.substring (5).getIntValue() : paramOf (lv["target"]);
                if (! visLaneTargetOk (l.target) || (int) lanes.size() >= kVisMaxLanes) continue;
                if (auto* pts = lv["points"].getArray())
                    for (auto& p : *pts)
                        if (auto* pair = p.getArray(); pair != nullptr && pair->size() >= 2 && (int) l.points.size() < kVisMaxLanePoints)
                            l.points.push_back ({ juce::jmax (0.0, (double) (*pair)[0]), juce::jlimit (0.0f, 1.0f, (float) (double) (*pair)[1]) });
                l.sort();
                lanes.push_back (l);
            }
        if (const auto& t = v["text"]; t.getDynamicObject() != nullptr)
        {
            text.on = (bool) t.getProperty ("on", false);
            text.title = t["title"].toString(); text.artist = t["artist"].toString();
            text.shown = juce::jlimit (0, 2, (int) t.getProperty ("shown", 0));
            text.place = juce::jlimit (0, 2, (int) t.getProperty ("place", 1));
        }
        if (const auto& lv = v["live"]; lv.getDynamicObject() != nullptr)
        {
            live.deckA.fromVar (lv["deckA"]); live.deckB.fromVar (lv["deckB"]);
            live.nameA = lv["nameA"].toString(); live.nameB = lv["nameB"].toString();
            live.fader = juce::jlimit (0.0f, 1.0f, (float) (double) lv.getProperty ("fader", 0.0));
            if (auto* pads = lv["pads"].getArray())
                for (int i = 0; i < juce::jmin (kVisPads, pads->size()); ++i) live.pads[(size_t) i] = (*pads)[i].toString();
        }
    }
};

//==============================================================================
// Mutate: the same look, slightly changed. `far` 0..1: how far the settings may move; past the middle the palette may change too, and the scene near the end.
inline VisualSettings visMutate (juce::Random& r, VisualSettings s, float far)
{
    far = juce::jlimit (0.02f, 1.0f, far);
    static const int moved[] = { vpHue, vpHueCycle, vpSat, vpContrast, vpSpeed, vpZoom, vpSpin, vpDetail, vpWarp, vpTwist, vpFisheye,
                                 vpTrails, vpEchoZoom, vpEchoRotate, vpEchoHue, vpGlow, vpChroma, vpVignette, vpPunch, vpMix,
                                 vpStreaks, vpRays, vpFilm, vpMist, vpDust, vpKnobA1, vpKnobA2, vpKnobA3, vpKnobA4 };
    for (int id : moved)
    {
        if (r.nextFloat() > 0.35f + far * 0.5f) continue;
        const auto& p = visParams()[(size_t) id];
        float v = s.get (id) + (r.nextFloat() * 2.0f - 1.0f) * far * 0.35f * (p.hi - p.lo);
        if (id == vpHue) v = v - std::floor (v);
        s.set (id, v);
    }
    if (r.nextFloat() < far * 0.8f - 0.2f) s.set (vpPalette, (float) r.nextInt (kNumVisPalettes));
    if (r.nextFloat() < far * 0.6f - 0.35f) s.set (vpKaleido, r.nextBool() ? 0.0f : (float) (3 + r.nextInt (8)));
    if (far > 0.85f && r.nextFloat() < 0.3f) { s.set (vpLayer2, r.nextBool() ? 0.0f : (float) (1 + r.nextInt (kNumVisDrawnScenes))); visResetKnobs (s, 1); }
    s.set (vpBright, juce::jlimit (0.85f, 1.3f, s.get (vpBright)));   // (never towards black)
    return s;
}

// Between two looks: the sliders slide, the lists come from `choices` (the picture itself is crossfaded by the compositor)
inline VisualSettings visLerp (const VisualSettings& a, const VisualSettings& b, float t, const VisualSettings& choices)
{
    VisualSettings s = choices;
    if (t >= 1.0f && choices == b) return b;   // (exactly B at the end: the picture of B goes on from there without a jump)
    for (int i = 0; i < kNumVisParams; ++i)
        if (visModulatable (i)) s.set (i, a.get (i) + (b.get (i) - a.get (i)) * t);
    return s;
}

//==============================================================================
// The looks to choose from: the built-in presets, with moods and kinds for the browser, and the user's own (a file next to the configuration)
#define TK_VIS_MOODS "Calm|Club|Retro|Glitch|Psychedelic"
#define TK_VIS_KINDS "Spectrum & scope|3D worlds|Evolving|Lights only (black)"
inline const char* visPresetTags (int i)
{
    // m: moods (C calm, L club, R retro, G glitch, P psychedelic), k: kinds (S spectrum, D 3D, E evolving, B lights on black)
    static const char* t[kNumVisPresets] = {
        "CP|D", "L|SB", "LR|S", "L|SB", "CP|", "L|DB", "RC|D", "P|", "CR|B", "L|", "P|D", "L|SB", "C|D", "P|", "GR|S", "R|S",
        "GP|", "G|S", "G|S", "GP|", "GR|D", "PL|", "CP|D", "C|D", "LR|DS", "C|D", "C|D", "C|EB", "CP|E", "P|E", "P|E", "C|E",
        "G|D", "G|E", "GP|D" };
    return t[juce::jlimit (0, kNumVisPresets - 1, i)];
}
inline bool visPresetHas (int i, int mood, int kind)
{
    const juce::String tags (visPresetTags (i));
    const auto moods = tags.upToFirstOccurrenceOf ("|", false, false), kinds = tags.fromFirstOccurrenceOf ("|", false, false);
    if (mood >= 0 && ! moods.containsChar (juce::String ("CLRGP")[mood])) return false;
    if (kind >= 0 && ! kinds.containsChar (juce::String ("SDEB")[kind])) return false;
    return true;
}

struct VisUserPreset { juce::String name; VisualSettings look; };
class VisUserPresets
{
public:
    static VisUserPresets& get() { static VisUserPresets p; return p; }
    static juce::File file() { return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("M-Track3r").getChildFile ("visual-presets.json"); }
    const std::vector<VisUserPreset>& all() { load(); return list; }
    void add (const juce::String& name, const VisualSettings& look)
    {
        load();
        for (auto& p : list) if (p.name == name) { p.look = look; save(); return; }
        list.push_back ({ name, look });
        save();
    }
    void remove (const juce::String& name)
    {
        load();
        list.erase (std::remove_if (list.begin(), list.end(), [&] (const VisUserPreset& p) { return p.name == name; }), list.end());
        save();
    }
    const VisUserPreset* find (const juce::String& name) { load(); for (auto& p : list) if (p.name == name) return &p; return nullptr; }
    void setFileForTests (const juce::File& f) { override = f; loaded = false; }

private:
    juce::File where() const { return override != juce::File() ? override : file(); }
    void load()
    {
        if (loaded) return;
        loaded = true;
        list.clear();
        const auto v = juce::JSON::parse (where().loadFileAsString());
        if (auto* a = v["presets"].getArray())
            for (auto& p : *a)
                if (p["name"].toString().isNotEmpty()) { VisUserPreset u; u.name = p["name"].toString(); u.look.fromVar (p["look"]); list.push_back (u); }
    }
    void save() const
    {
        auto* o = new juce::DynamicObject();
        juce::Array<juce::var> a;
        for (auto& p : list) { auto* po = new juce::DynamicObject(); po->setProperty ("name", p.name); po->setProperty ("look", p.look.toVar()); a.add (juce::var (po)); }
        o->setProperty ("presets", a);
        where().getParentDirectory().createDirectory();
        where().replaceWithText (juce::JSON::toString (juce::var (o)));
    }
    std::vector<VisUserPreset> list;
    bool loaded = false;
    juce::File override;
};

// A look by name: a built-in preset or one of the user's own (`found` says whether there was one)
inline VisualSettings visLookByName (const juce::String& name, const VisualSettings& keep, bool* found = nullptr)
{
    for (int i = 0; i < kNumVisPresets; ++i)
        if (name == visPresetName (i)) { if (found) *found = true; return visPreset (i, keep); }
    if (auto* u = VisUserPresets::get().find (name)) { if (found) *found = true; auto s = u->look; s.set (vpQuality, keep.get (vpQuality)); return s; }
    if (found) *found = false;
    return keep;
}
} // namespace tk
