#pragma once
#include "VisualRig.h"

// Morphing one scene into another (0.3.268). Every point between look A and look B is a look of its own: the scenes of both lie on each other as layers,
// and one of the "morph" blends (kVisFirstMorph and up, or Crossfade) says how the one comes through the other. So what is on the screen can be kept as the
// scene at any moment, saved as a preset, changed by hand, and morphed again.
namespace tk
{
// One scene of a look with everything that is its own
struct VisLayer
{
    int scene = 0, palette = 0;
    std::array<float, 4> knob { 0.5f, 0.5f, 0.5f, 0.5f };
    float mix = 1.0f;
    int blend = 0, mask = 0;
    bool sameKind (const VisLayer& o) const { return scene == o.scene && palette == o.palette && blend == o.blend && mask == o.mask; }
};

// The scenes of a look that are seen: the first one and the layers that are on
inline std::vector<VisLayer> visLayers (const VisualSettings& s)
{
    std::vector<VisLayer> v;
    for (int k = 0; k < 3; ++k)
    {
        const int scene = visLayerScene (s, k);
        const float mix = k == 0 ? 1.0f : s.get (k == 1 ? vpMix : vpMix3);
        if (scene < 0 || mix <= 0.001f) continue;
        VisLayer l;
        l.scene = scene; l.mix = mix;
        const int own = k == 0 ? 0 : s.choice (k == 1 ? vpPalette2 : vpPalette3);
        l.palette = own > 0 ? own - 1 : s.choice (vpPalette);
        if (k > 0) { l.blend = s.choice (k == 1 ? vpBlend : vpBlend3); l.mask = s.choice (k == 1 ? vpMask2 : vpMask3); }
        for (int i = 0; i < 4; ++i) l.knob[(size_t) i] = s.get (vpKnobA1 + k * 4 + i);
        v.push_back (l);
    }
    return v;
}
// Puts (at most three) scenes in a look; the layers that are not used are off, with their settings back to normal
inline void visPutLayers (VisualSettings& s, const std::vector<VisLayer>& v)
{
    for (int k = 0; k < 3; ++k)
    {
        const bool on = k < (int) v.size();
        visResetKnobs (s, k);
        if (k > 0)
            for (int id : k == 1 ? std::array<int, 5> { vpLayer2, vpMix, vpBlend, vpMask2, vpPalette2 } : std::array<int, 5> { vpLayer3, vpMix3, vpBlend3, vpMask3, vpPalette3 }) s.set (id, visParams()[(size_t) id].def);
        if (! on) continue;
        const auto& l = v[(size_t) k];
        for (int i = 0; i < 4; ++i) s.set (vpKnobA1 + k * 4 + i, l.knob[(size_t) i]);
        if (k == 0) { s.set (vpScene, (float) l.scene); s.set (vpPalette, (float) l.palette); continue; }
        s.set (k == 1 ? vpLayer2 : vpLayer3, (float) (l.scene + 1));
        s.set (k == 1 ? vpMix : vpMix3, l.mix);
        s.set (k == 1 ? vpBlend : vpBlend3, (float) l.blend);
        s.set (k == 1 ? vpMask2 : vpMask3, (float) l.mask);
        s.set (k == 1 ? vpPalette2 : vpPalette3, l.palette == v[0].palette ? 0.0f : (float) (l.palette + 1));
    }
}
// At most `most` scenes: the ones that are seen the least go first (a layer that covers what is under it takes from that)
inline std::vector<VisLayer> visFewerLayers (std::vector<VisLayer> v, int most)
{
    while ((int) v.size() > juce::jmax (1, most))
    {
        float left = 1.0f, least = 1.0e9f;
        int drop = 0;
        for (int i = (int) v.size() - 1; i >= 0; --i)
        {
            const auto& l = v[(size_t) i];
            const bool covers = visBlendMorphs (l.blend) && l.mask == 0;
            const float seen = i == 0 ? left : l.mix * left;
            if (seen < least) { least = seen; drop = i; }
            if (i > 0 && covers) left *= 1.0f - l.mix;
        }
        v.erase (v.begin() + drop);
        v[0].mix = 1.0f; v[0].blend = 0; v[0].mask = 0;   // (the first one lies on nothing)
    }
    return v;
}

// The look at `m` between A (0) and B (1), the scene of B coming through in the way `blend`. The sliders slide, colours stay with their scene, the filters
// of A go out in the first half and those of B come in in the second; what can only switch (mirrors, kaleidoscope, the colour grade...) does so half way.
inline VisualSettings visHybrid (const VisualSettings& a, const VisualSettings& b, float m, int blend)
{
    if (m <= 0.0f) return a;
    if (m >= 1.0f) return b;
    const bool late = m >= 0.5f;
    const auto& near1 = late ? b : a;
    auto s = visLerp (a, b, m, near1);
    for (int id : { (int) vpKaleido, (int) vpTile }) s.set (id, near1.get (id));   // (counted: not through all the numbers between)
    for (int id : { (int) vpQuality, (int) vpAuto }) s.set (id, a.get (id));
    { float d = b.get (vpHue) - a.get (vpHue); d -= std::round (d); const float h = a.get (vpHue) + d * m; s.set (vpHue, h - std::floor (h)); }   // (the short way round the colour wheel)

    for (int slot = 0; slot < kNumVisFilterSlots; ++slot)
    {
        const int type = vpFx1 + slot * 3, amount = vpFx1Amt + slot * 3, beat = vpFx1Beat + slot * 3;
        const int ta = a.choice (type), tb = b.choice (type);
        if (ta == tb) { s.set (type, (float) ta); continue; }
        const bool useB = ta == 0 || (tb > 0 && late);
        const float in = ta == 0 ? m : tb == 0 ? 1.0f - m : late ? m * 2.0f - 1.0f : 1.0f - m * 2.0f;
        s.set (type, (float) (useB ? tb : ta));
        s.set (amount, (useB ? b : a).get (amount) * in);
        s.set (beat, (useB ? b : a).get (beat));
    }

    const auto la = visFewerLayers (visLayers (a), 2), lb = visFewerLayers (visLayers (b), 2);
    auto between = [m] (const VisLayer& x, const VisLayer& y)
    {
        auto l = x;
        l.mix = x.mix + (y.mix - x.mix) * m;
        for (size_t i = 0; i < 4; ++i) l.knob[i] = x.knob[i] + (y.knob[i] - x.knob[i]) * m;
        return l;
    };
    auto faded = [] (VisLayer l, float by) { l.mix *= by; return l; };
    auto over = lb[0];
    over.mix = m; over.blend = blend; over.mask = 0;
    const bool twoA = la.size() > 1, twoB = lb.size() > 1, shared = twoA && twoB && la[1].sameKind (lb[1]);
    std::vector<VisLayer> out;
    if (la[0].scene == lb[0].scene && la[0].palette == lb[0].palette)   // (the same scene in both: it only changes its settings)
    {
        out.push_back (between (la[0], lb[0]));
        if (shared) out.push_back (between (la[1], lb[1]));
        else { if (twoA) out.push_back (faded (la[1], 1.0f - m)); if (twoB) out.push_back (faded (lb[1], m)); }
    }
    else if (shared)         out = { la[0], over, between (la[1], lb[1]) };
    else if (twoA && twoB)   { if (late) out = { la[0], over, faded (lb[1], m * 2.0f - 1.0f) }; else out = { la[0], faded (la[1], 1.0f - m * 2.0f), over }; }
    else if (twoB)           out = { la[0], over, faded (lb[1], m) };
    else if (twoA)           out = { la[0], la[1], over };
    else                     out = { la[0], over };
    visPutLayers (s, out);
    return s;
}

// Whether the picture goes on without a seam from A into the morph (0), past the middle (1) and from the morph into B (2). Where it does not, something has
// to switch there, and the picture fades over it.
inline bool visMorphSeamless (const VisualSettings& a, const VisualSettings& b, int where)
{
    if (where == 0) return (int) visLayers (a).size() <= 2;
    if (where == 2) return (int) visLayers (b).size() <= 2;
    for (int id : { (int) vpInvert, (int) vpMirrorX, (int) vpMirrorY, (int) vpKaleido, (int) vpTile, (int) vpStreakShape, (int) vpGrade, (int) vpFocusShape, (int) vpCamStyle, (int) vpCamMirror })
        if (a.choice (id) != b.choice (id)) return false;
    return true;
}

// The look that has only this scene, as it was made, in the colours and with the settings of `now`
inline VisualSettings visOnlyScene (const VisualSettings& now, int scene)
{
    auto s = now;
    VisLayer l;
    l.scene = juce::jlimit (0, kNumVisScenes - 1, scene);
    l.palette = now.choice (vpPalette);
    visPutLayers (s, { l });
    return s;
}

// Everything back to normal; the scene itself and the picture quality stay
inline VisualSettings visResetLook (const VisualSettings& now, int scene)
{
    VisualSettings s;
    s.set (vpScene, (float) scene);
    s.set (vpQuality, now.get (vpQuality));
    return s;
}

inline juce::StringArray visMorphNames()   // the ways to morph, in the order of `visMorphBlend`
{
    const auto all = juce::StringArray::fromTokens (TK_VIS_BLENDS, "|", "");
    juce::StringArray n;
    n.add (all[0]);
    for (int i = kVisFirstMorph; i < kNumVisBlends; ++i) n.add (all[i]);
    return n;
}
inline int visMorphBlend (int i) { return i <= 0 ? 0 : juce::jmin (kNumVisBlends - 1, kVisFirstMorph + i - 1); }
inline int visMorphIndex (int blend) { return blend < kVisFirstMorph ? 0 : blend - kVisFirstMorph + 1; }
} // namespace tk
