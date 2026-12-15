#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <cmath>

// The settings of the Visual synth (0.3.169): the picture on the master output. Only data: the drawing is in VisualSynth.h.
// Every setting is one number in a table, so the window, the song file, the presets and the tests all walk the same list.
namespace tk
{
enum VisParamId
{
    vpScene, vpLayer2, vpMix, vpBlend, vpAuto,
    vpPalette, vpHue, vpHueCycle, vpSat, vpBright, vpContrast, vpPosterize, vpInvert,
    vpSpeed, vpZoom, vpRotate, vpSpin, vpDriftX, vpDriftY,
    vpDetail, vpWarp, vpMirrorX, vpMirrorY, vpKaleido, vpTile, vpPixel, vpTwist, vpFisheye,
    vpTrails, vpEchoZoom, vpEchoRotate, vpEchoHue,
    vpGlow, vpChroma, vpScanlines, vpGrain, vpVignette, vpGlitch, vpEdges,
    vpFx1, vpFx1Amt, vpFx1Beat, vpFx2, vpFx2Amt, vpFx2Beat, vpFx3, vpFx3Amt, vpFx3Beat,   // the filters at the end of the chain: three slots of three
    vpReact, vpSmooth, vpPunch, vpFlash, vpStrobe, vpBeatSync, vpQuality,
    vpMask2, vpLayer3, vpMix3, vpBlend3, vpMask3,   // (0.3.232: a third layer, and where the layers are seen)
    vpStreaks, vpStreakShape, vpRays, vpFilm, vpGrade, vpMist, vpDust, vpFocus, vpFocusShape,   // (0.3.233: light, film and atmosphere: VisualPost.h)
    vpCamStyle, vpCamMirror,   // (0.3.234: how the live camera is drawn: the Camera scene)
    vpKnobA1, vpKnobA2, vpKnobA3, vpKnobA4, vpKnobB1, vpKnobB2, vpKnobB3, vpKnobB4, vpKnobC1, vpKnobC2, vpKnobC3, vpKnobC4,   // (0.3.260: four settings of its own per scene, per layer)
    vpPalette2, vpPalette3,   // (0.3.268: the second and third layer in colours of their own)
    kNumVisParams
};

constexpr int kNumVisScenes = 44, kNumVisPalettes = 12;   // (0.3.189: the hand, the eye and the glass hand of 0.3.186-188 are gone again)
constexpr int kNumVisFilters = 58, kNumVisFilterSlots = 3;
// The scenes that are drawn by the synth itself are 0 .. kNumVisDrawnScenes - 1. After them comes the live camera: it is listed first, but nothing
// that picks scenes by itself (Random, Change scene, stepping) ever lands on it.
constexpr int kNumVisDrawnScenes = 43, kVisCameraScene = 43;

struct VisParam
{
    const char* key;       // the name in the song file
    const char* name;      // the label in the window
    const char* group;     // the caption it stands under
    float lo, hi, def;
    const char* choices;   // "A|B|C" for a drop-down list (the value is the number of the choice); null for a slider
    float step;            // slider step
    const char* tip;
};

#define TK_VIS_FILTERS "Off|Datamosh|Pixel sort|RGB shred|Sync tearing|Block corruption|VHS tape|Signal loss|Rolling picture|Under water|Rain on glass|Shockwave|Black hole|Cracked glass|Zoom blur|Fractal fold|Bit crush|Overdrive|Print halftone|Pixel explosion|Disintegrate|Film burn|Data bending|JPEG rot|Slit scan|Flow rot|Bit rot|Collapse|Video feedback|CRT screen|Quadtree crush|Infection|Glyph storm|Screen flash|Thermal camera|Night vision|Teletext|Oil paint|Pencil sketch|Stained glass|Mosaic tiles|Pond ripples|Heat haze|Frosted glass|Lens flare|Bokeh|Tilt-shift|Light leaks|Embossed metal|Risograph|Droste|Tiny planet|Whirlpool|Interlace|LED wall|Colour echo|Watercolour|Magnifier|Fog"
#define TK_VIS_SLOT(key, group, amount) \
        { "fx" key,         "Filter",      group, 0, kNumVisFilters, 0, TK_VIS_FILTERS, 1, "A distortion or glitch effect on the finished picture, after everything else. The filters work one after the other" }, \
        { "fx" key "Amount", "Amount",     group, 0, 1, amount, nullptr, 0.01f, "How hard the filter hits (0 is off)" }, \
        { "fx" key "Beat",   "On the beat", group, 0, 1, 0.3f, nullptr, 0.01f, "0: the filter is always there. 1: it only strikes on the beats" }

// How a layer is put on what is under it. The first five are from before 0.3.268 (their numbers stay). From kVisFirstMorph on a mix of 0 is the picture
// under it and a mix of 1 is the layer alone, as with Crossfade: those are the ways to morph one scene into another (VisualMorph.h).
#define TK_VIS_BLENDS "Crossfade|Add|Multiply|Difference|Screen|Overlay|Soft light|Dodge|Burn|Lighten|Darken|Exclusion|Subtract|Solarize|Tint|Relight|Hue turn|Negative|Channel split|Bitwise|Push|Glass|Relief|Outlines|Stencil|Melt|Liquid|Dissolve|Bright first|Weave|Cells|Ripples|Swirl|Blocks|Pulse"
constexpr int kNumVisBlends = 35, kVisFirstMorph = 25;
inline bool visBlendMorphs (int blend) { return blend == 0 || blend >= kVisFirstMorph; }
#define TK_VIS_PALETTES "Aurora|Neon|Fire|Ocean|Sunset|Toxic|Ice|Candy|Monochrome|Gold|Vapor|Rainbow"
#define TK_VIS_MASKS "Everywhere|Middle|Edges|Left / right|Bands|Dark parts|Bright parts"
#define TK_VIS_SCENES "Tunnel|Spectrum ring|Spectrum bars|Oscilloscope|Plasma|Star flight|Neon horizon|Fractal|Liquid orbs|Hex pulse|Vortex|Lissajous|Mountains|Mandelbulb|Fractal temple|Spectrum city|Gyroid cave|Liquid metal|Galaxy|Ink marble|Coral growth|Spiral waves|Smoke flow|Kaleidoscope|Ridge lines|Fireworks|Aurora|Ocean|Sound blob|Truchet maze|Cells|Lightning|Bonfire|Radar|Gyroscope|Moire|Mandala|Nebula|Wire terrain|Bubbles|Circuit|DNA helix|Spectrogram|Camera"

inline const std::array<VisParam, kNumVisParams>& visParams()
{
    static const std::array<VisParam, kNumVisParams> p
    { {
        { "scene",      "Scene",           "Scene",    0, kNumVisScenes - 1, 0, TK_VIS_SCENES, 1, "The picture that is drawn" },
        { "layer2",     "Second layer",    "Scene",    0, kNumVisScenes, 0, "Off|" TK_VIS_SCENES, 1, "A second scene on top of the first" },
        { "mix",        "Layer mix",       "Scene",    0, 1, 0.5f, nullptr, 0.01f, "How much of the second layer is seen" },
        { "blend",      "Layer blend",     "Scene",    0, kNumVisBlends - 1, 4, TK_VIS_BLENDS, 1, "How the second layer is put on the first" },
        { "auto",       "Change scene",    "Scene",    0, 4, 0, "Never|Every 4 bars|Every 8 bars|Every 16 bars|Every 32 bars", 1, "Go to the next scene by itself, counted in bars of the song" },

        { "palette",    "Palette",         "Colour",   0, kNumVisPalettes - 1, 0, TK_VIS_PALETTES, 1, "The colours the scene is painted with" },
        { "hue",        "Hue shift",       "Colour",   0, 1, 0, nullptr, 0.005f, "Turns all colours round the colour wheel" },
        { "hueCycle",   "Hue cycle",       "Colour",   0, 1, 0.05f, nullptr, 0.005f, "How fast the colours keep turning by themselves" },
        { "saturation", "Saturation",      "Colour",   0, 2, 1, nullptr, 0.01f, "0 is black and white, 1 is normal" },
        { "brightness", "Brightness",      "Colour",   0, 2, 1, nullptr, 0.01f, "" },
        { "contrast",   "Contrast",        "Colour",   0.5f, 2, 1, nullptr, 0.01f, "" },
        { "posterize",  "Posterize",       "Colour",   0, 1, 0, nullptr, 0.01f, "Fewer shades of colour, in flat steps" },
        { "invert",     "Invert",          "Colour",   0, 1, 0, "Off|On", 1, "The negative of the picture" },

        { "speed",      "Speed",           "Motion",   0, 3, 1, nullptr, 0.01f, "How fast the scene moves (0 stands still)" },
        { "zoom",       "Zoom",            "Motion",   0.25f, 4, 1, nullptr, 0.01f, "" },
        { "rotate",     "Rotate",          "Motion",   -180, 180, 0, nullptr, 1, "A fixed angle in degrees" },
        { "spin",       "Spin",            "Motion",   -1, 1, 0, nullptr, 0.01f, "Keeps turning: to the left below 0, to the right above 0" },
        { "driftX",     "Drift sideways",  "Motion",   -1, 1, 0, nullptr, 0.01f, "Keeps sliding left or right" },
        { "driftY",     "Drift up / down", "Motion",   -1, 1, 0, nullptr, 0.01f, "Keeps sliding down or up" },

        { "detail",     "Detail",          "Shape",    0, 1, 0.5f, nullptr, 0.01f, "How fine the scene is: more rings, bars, stars or cells" },
        { "warp",       "Warp",            "Shape",    0, 1, 0, nullptr, 0.01f, "Bends the picture in slow waves" },
        { "mirrorX",    "Mirror left / right", "Shape", 0, 1, 0, "Off|On", 1, "" },
        { "mirrorY",    "Mirror top / bottom", "Shape", 0, 1, 0, "Off|On", 1, "" },
        { "kaleido",    "Kaleidoscope",    "Shape",    0, 16, 0, nullptr, 1, "The number of mirrored slices (0 and 1 are off)" },
        { "tile",       "Tiles",           "Shape",    1, 6, 1, nullptr, 1, "Repeats the picture across the screen" },
        { "pixelate",   "Pixelate",        "Shape",    0, 1, 0, nullptr, 0.01f, "Big square pixels" },
        { "twist",      "Twist",           "Shape",    -1, 1, 0, nullptr, 0.01f, "Winds the picture up from the middle" },
        { "fisheye",    "Fisheye",         "Shape",    -1, 1, 0, nullptr, 0.01f, "Bulges the middle out (above 0) or pinches it (below 0)" },

        { "trails",     "Trails",          "Echo",     0, 0.98f, 0.35f, nullptr, 0.01f, "How long the earlier pictures stay behind" },
        { "echoZoom",   "Echo zoom",       "Echo",     -1, 1, 0.15f, nullptr, 0.01f, "The trails fly outwards (above 0) or fall inwards (below 0)" },
        { "echoRotate", "Echo turn",       "Echo",     -1, 1, 0, nullptr, 0.01f, "The trails turn behind the picture" },
        { "echoHue",    "Echo colour",     "Echo",     0, 1, 0, nullptr, 0.01f, "The trails change colour as they fade" },

        { "glow",       "Glow",            "Finish",   0, 1, 0.35f, nullptr, 0.01f, "A wide, soft light that spreads from the bright parts (bloom)" },
        { "chroma",     "Colour split",    "Finish",   0, 1, 0, nullptr, 0.01f, "Pulls red and blue apart towards the edges" },
        { "scanlines",  "Scan lines",      "Finish",   0, 1, 0, nullptr, 0.01f, "The lines of an old screen" },
        { "grain",      "Film grain",      "Finish",   0, 1, 0, nullptr, 0.01f, "" },
        { "vignette",   "Dark corners",    "Finish",   0, 1, 0.3f, nullptr, 0.01f, "" },
        { "glitch",     "Glitch",          "Finish",   0, 1, 0, nullptr, 0.01f, "Torn lines and blocks, more of them on loud beats" },
        { "edges",      "Outlines",        "Finish",   0, 1, 0, nullptr, 0.01f, "Draws only the outlines" },

        TK_VIS_SLOT ("1", "End of chain: filter 1", 0.6f),
        TK_VIS_SLOT ("2", "End of chain: filter 2", 0.6f),
        TK_VIS_SLOT ("3", "End of chain: filter 3", 0.6f),

        { "react",      "Reaction",        "Sound",    0, 2, 1, nullptr, 0.01f, "How strongly the picture follows the sound" },
        { "smooth",     "Smoothing",       "Sound",    0, 1, 0.5f, nullptr, 0.01f, "Higher: the picture follows the sound more slowly" },
        { "punch",      "Beat zoom",       "Sound",    0, 1, 0.4f, nullptr, 0.01f, "The picture jumps forward on every beat" },
        { "flash",      "Beat flash",      "Sound",    0, 1, 0.15f, nullptr, 0.01f, "The picture lights up on every beat" },
        { "strobe",     "Strobe",          "Sound",    0, 1, 0, nullptr, 0.01f, "Dark between the beats, bright on them. Flashing light can trigger seizures in some people" },
        { "beatSync",   "Beat from",       "Sound",    0, 1, 1, "The sound|The song tempo", 1, "Where the beats come from while the song plays (when it is stopped they always come from the sound)" },
        { "quality",    "Picture quality", "Sound",    0, 2, 2, "Low (faster)|Medium|High", 1, "Lower it when the picture stutters on a large screen" },

        { "mask2",      "Layer where",     "Scene",    0, 6, 0, TK_VIS_MASKS, 1, "The part of the picture the second layer is seen in" },
        { "layer3",     "Third layer",     "Scene",    0, kNumVisScenes, 0, "Off|" TK_VIS_SCENES, 1, "A third scene on top of the other two" },
        { "mix3",       "Third mix",       "Scene",    0, 1, 0.5f, nullptr, 0.01f, "How much of the third layer is seen" },
        { "blend3",     "Third blend",     "Scene",    0, kNumVisBlends - 1, 1, TK_VIS_BLENDS, 1, "How the third layer is put on the others" },
        { "mask3",      "Third where",     "Scene",    0, 6, 0, TK_VIS_MASKS, 1, "The part of the picture the third layer is seen in" },

        { "streaks",    "Light streaks",   "Finish",   0, 1, 0, nullptr, 0.01f, "Long streaks of light from the bright parts, as through a film lens" },
        { "streakShape","Streak shape",    "Finish",   0, 2, 0, "Across|Cross|Star", 1, "Which way the streaks go" },
        { "rays",       "Light rays",      "Finish",   0, 1, 0, nullptr, 0.01f, "Shafts of light that shine outwards from the middle" },
        { "film",       "Film look",       "Finish",   0, 1, 0.3f, nullptr, 0.01f, "Soft highlights, a red halo round the lights, deeper tones, cool shadows and warm lights. 0 is the plain picture" },
        { "grade",      "Colour grade",    "Finish",   0, 5, 0, "Off|Teal & orange|Warm|Cold|Violet night|Bleach", 1, "A colour treatment for the whole picture, as in a film" },
        { "mist",       "Mist",            "Atmosphere", 0, 1, 0, nullptr, 0.01f, "Mist that drifts through the picture and takes on its light" },
        { "dust",       "Particles",       "Atmosphere", 0, 1, 0, nullptr, 0.01f, "Floating motes of light in three depths, in front of the scene" },
        { "focus",      "Soft focus",      "Atmosphere", 0, 1, 0, nullptr, 0.01f, "Depth of field: away from the sharp part the picture goes out of focus" },
        { "focusShape", "Sharp where",     "Atmosphere", 0, 3, 0, "Middle|Level band|Bottom|Top", 1, "The part that stays sharp" },

        { "camStyle",   "Camera look",     "Camera",   0, 5, 0, "Natural|Palette|Black & white|Outlines|Silhouette|Heat", 1, "How the picture of the camera is drawn" },
        { "camMirror",  "Camera mirrored", "Camera",   0, 1, 1, "Off|On", 1, "Mirrored, as you see yourself in a mirror" },
#define TK_VIS_KNOB(key, name, group) { key, name, group, 0, 1, 0.5f, nullptr, 0.01f, "A setting of the scene itself: what it does depends on the scene (the middle is how the scene was made)" }
        TK_VIS_KNOB ("knobA1", "Scene A 1", "Scene settings"), TK_VIS_KNOB ("knobA2", "Scene A 2", "Scene settings"), TK_VIS_KNOB ("knobA3", "Scene A 3", "Scene settings"), TK_VIS_KNOB ("knobA4", "Scene A 4", "Scene settings"),
        TK_VIS_KNOB ("knobB1", "Scene B 1", "Scene settings"), TK_VIS_KNOB ("knobB2", "Scene B 2", "Scene settings"), TK_VIS_KNOB ("knobB3", "Scene B 3", "Scene settings"), TK_VIS_KNOB ("knobB4", "Scene B 4", "Scene settings"),
        TK_VIS_KNOB ("knobC1", "Scene C 1", "Scene settings"), TK_VIS_KNOB ("knobC2", "Scene C 2", "Scene settings"), TK_VIS_KNOB ("knobC3", "Scene C 3", "Scene settings"), TK_VIS_KNOB ("knobC4", "Scene C 4", "Scene settings"),
#undef TK_VIS_KNOB
        { "palette2",   "Layer palette",   "Scene",    0, kNumVisPalettes, 0, "As scene A|" TK_VIS_PALETTES, 1, "The colours of the second layer: those of the first scene, or colours of its own" },
        { "palette3",   "Third palette",   "Scene",    0, kNumVisPalettes, 0, "As scene A|" TK_VIS_PALETTES, 1, "The colours of the third layer: those of the first scene, or colours of its own" },
    } };
    return p;
}

// What every way to put a layer on the picture does, and the groups they are listed in
inline const char* visBlendTip (int blend)
{
    static const char* const t[kNumVisBlends] = {
        "fades from the picture to the layer", "the light of both together", "the layer darkens the picture, its bright parts lift it", "what differs between the two: colours turn round", "both at once, softer than Add",
        "dark parts get darker and bright parts brighter, in the shape of the layer", "a gentle Overlay", "the layer burns holes of light into the picture", "the dark parts of the layer eat into the picture",
        "the brighter of the two, colour by colour", "the darker of the two, colour by colour", "a softer Difference", "the layer is taken away from the picture", "where both are bright the light folds over into dark rings",
        "the picture in the colours of the layer", "the light of the layer in the colours of the picture", "the light of the layer turns the colours of the picture round", "the picture is a negative wherever the layer is bright",
        "red from the picture, blue from the layer, green from both", "the two pictures crossed bit by bit: hard digital patterns",
        "the colours of the layer push the picture aside", "the picture seen through glass in the shape of the layer", "the layer pressed into the picture as a relief", "only the outlines of the layer, glowing", "the layer is seen through the bright parts of the picture",
        "both melt: the brighter part flows over the other", "they flow into each other as two liquids", "the layer eats through in glowing spots", "the brightest parts of the layer come through first", "woven through each other like cloth",
        "a mosaic of cells that turn over one by one", "rings from the middle, by turns the one and the other", "twisted into each other in a spiral", "blocks that turn over one by one", "on every beat the layer jumps through" };
    return t[blend >= 0 && blend < kNumVisBlends ? blend : 0];
}
inline const char* visBlendGroupAt (int blend)   // the caption above this one in the list, or null
{
    return blend == 0 ? "Simple" : blend == 5 ? "Light" : blend == 14 ? "Colour" : blend == 20 ? "The layer bends the picture" : blend == kVisFirstMorph ? "Morph: mix 0 is the scene, 1 the layer" : nullptr;
}

inline int visNumChoices (int id)
{
    const auto* c = visParams()[(size_t) id].choices;
    return c == nullptr ? 0 : juce::StringArray::fromTokens (c, "|", "").size();
}

struct VisualSettings
{
    std::array<float, kNumVisParams> v {};
    VisualSettings() { reset(); }
    void reset() { for (int i = 0; i < kNumVisParams; ++i) v[(size_t) i] = visParams()[(size_t) i].def; }

    float get (int id) const { return v[(size_t) id]; }
    int choice (int id) const { return juce::roundToInt (v[(size_t) id]); }
    // Keeps the value inside its range (and a whole number where the setting is a list or counts something)
    void set (int id, float value)
    {
        const auto& p = visParams()[(size_t) id];
        if (! std::isfinite (value)) value = p.def;
        value = juce::jlimit (p.lo, p.hi, value);
        if (p.choices != nullptr || p.step >= 1.0f) value = std::round (value);
        v[(size_t) id] = value;
    }
    bool operator== (const VisualSettings& o) const { return v == o.v; }
    bool operator!= (const VisualSettings& o) const { return v != o.v; }
    bool isDefault() const { return *this == VisualSettings {}; }

    // Only what differs from the default is written
    juce::var toVar() const
    {
        auto* o = new juce::DynamicObject();
        for (int i = 0; i < kNumVisParams; ++i)
            if (v[(size_t) i] != visParams()[(size_t) i].def) o->setProperty (visParams()[(size_t) i].key, v[(size_t) i]);
        return juce::var (o);
    }
    void fromVar (const juce::var& src)
    {
        reset();
        if (src.getDynamicObject() == nullptr) return;
        for (int i = 0; i < kNumVisParams; ++i)
            if (src.hasProperty (visParams()[(size_t) i].key)) set (i, (float) (double) src[visParams()[(size_t) i].key]);
    }
};

//==============================================================================
// The four settings of its own that every scene has (0.3.260), per layer: vpKnobA1..A4 for scene A, B1..B4 for the second layer, C1..C4 for the third.
// The middle (0.5) is the scene as it was made.
inline const char* visSceneKnobName (int scene, int k)
{
    static const char* const n[kNumVisScenes][4] = {
        { "Bend", "Lamps", "Ring glow", "Light at the end" },   // 0
        { "Radius", "Bar height", "Bar width", "Stars" },   // 1
        { "Floor", "Bar height", "Bar width", "Reflection" },   // 2
        { "Height", "Spacing", "Afterglow", "Grid" },   // 3
        { "Swirl", "Relief", "Gloss", "Contour lines" },   // 4
        { "Gas clouds", "Stars", "Streaks", "Star size" },   // 5
        { "Horizon", "Sun size", "Road speed", "Mountains" },   // 6
        { "Shape", "Turn speed", "Coast glow", "Colour bands" },   // 7
        { "Orb size", "Orbit width", "Orbit speed", "Shine" },   // 8
        { "Tilt", "Wave speed", "Gap glow", "Ring wave" },   // 9
        { "Twist", "Spin speed", "Core light", "Sparks" },   // 10
        { "Size", "Turn speed", "Echo line", "Outer ring" },   // 11
        { "Peak height", "Moon size", "Aurora", "Ridge light" },   // 12
        { "Shape", "Orbit speed", "Inner glow", "Aura" },   // 13
        { "Hall twist", "Flight speed", "Light rings", "Edge lines" },   // 14
        { "Tower height", "Flight speed", "Camera height", "Lit windows" },   // 15
        { "Cave width", "Flight speed", "Vein glow", "Lamp" },   // 16
        { "Drop size", "Melt", "Ripples", "Flow speed" },   // 17
        { "Tilt", "Spin speed", "Arm winding", "Core" },   // 18
        { "Folding", "Flow speed", "Gold veins", "Relief" },   // 19
        { "Growth", "Eraser", "Relief", "Edge light" },   // 20
        { "Wave size", "Bite", "Relief", "Edge light" },   // 21
        { "Swirl", "Smoke lasts", "Puff size", "Shadow" },   // 22
        { "Gem size", "Turn speed", "Drift", "Glints" },   // 23
        { "Ridge height", "Speed", "Sun size", "Line glow" },   // 24
        { "Burst size", "Pace", "Gravity", "Skyline" },   // 25
        { "Curtain height", "Wave speed", "Stars", "Shore" },   // 26
        { "Wave height", "Wave speed", "Moon size", "Moonlight" },   // 27
        { "Bulge", "Turn speed", "Ripples", "Size" },   // 28
        { "Pipe width", "Flip rate", "Pulses", "Scroll" },   // 29
        { "Cell size", "Drift", "Nucleus", "Walls" },   // 30
        { "Strike rate", "Clouds", "Bolt width", "Rain" },   // 31
        { "Flame height", "Flicker speed", "Sparks", "Wind" },   // 32
        { "Sweep speed", "Afterglow", "Land", "Echoes" },   // 33
        { "Ring thickness", "Turn speed", "Core", "Dial" },   // 34
        { "Ring density", "Wander speed", "Relief", "Third ripple" },   // 35
        { "Petal length", "Turn speed", "Lace", "Jewel" },   // 36
        { "Folding", "Gas", "Star light", "Dust" },   // 37
        { "Hill height", "Flight speed", "Camera height", "Grid lines" },   // 38
        { "Bubble size", "Rise speed", "Colour film", "Back lights" },   // 39
        { "Tilt", "Scroll speed", "Current", "Chips" },   // 40
        { "Width", "Spin speed", "Twist", "Rungs" },   // 41
        { "Contrast", "Slant", "Grid", "Contour lines" },   // 42
        { "Colour split", "Outlines", "Contrast", "Sound wobble" },   // 43
    };
    if (scene < 0 || scene >= kNumVisScenes || k < 0 || k > 3) return "";
    return n[scene][k];
}
inline bool visIsKnob (int id)    { return id >= vpKnobA1 && id <= vpKnobC4; }
inline int visKnobLayer (int id)  { return visIsKnob (id) ? (id - vpKnobA1) / 4 : -1; }
// The scene a layer shows (-1: the layer is off)
inline int visLayerScene (const VisualSettings& s, int layer)
{
    return layer <= 0 ? s.choice (vpScene) : s.choice (layer == 1 ? vpLayer2 : vpLayer3) - 1;
}
// The name of a setting as the user sees it: a setting of a scene is called after what it does in the scene shown now
inline juce::String visParamName (int id, const VisualSettings& s)
{
    if (! visIsKnob (id)) return visParams()[(size_t) id].name;
    const int layer = visKnobLayer (id), scene = visLayerScene (s, layer);
    const juce::String which = layer == 0 ? "A" : layer == 1 ? "B" : "C";
    return scene < 0 ? juce::String (visParams()[(size_t) id].name) : "Scene " + which + ": " + visSceneKnobName (scene, (id - vpKnobA1) % 4);
}
// Picking another scene for a layer puts its own settings back in the middle (they would mean something else in the new scene)
inline void visResetKnobs (VisualSettings& s, int layer)
{
    for (int k = 0; k < 4; ++k) s.set (vpKnobA1 + layer * 4 + k, 0.5f);
}

//==============================================================================
constexpr int kNumVisPresets = 35;
inline const char* visPresetName (int i)
{
    static const char* n[kNumVisPresets] = { "Aurora tunnel", "Spectrum halo", "Equalizer wall", "Club oscilloscope", "Plasma dream", "Warp speed", "Synthwave horizon", "Fractal bloom",
                                             "Lava lamp", "Beehive", "Black hole", "Laser figures", "Night mountains", "Mandala", "Broken television", "Retro pixels",
                                             "Meltdown", "Corrupted file", "Shattered glass", "Event horizon", "Pirate tape", "Acid overdrive",
                                             "Mandelbulb orbit", "Temple flight", "Neon metropolis", "Cave of light", "Mercury", "Spiral galaxy", "Poured ink", "Coral reef", "Chemical spirals", "Smoke signals",
                                             "Total collapse", "Digital decay", "Acid bath" };
    return n[juce::jlimit (0, kNumVisPresets - 1, i)];
}

// Preset `i` as a full set of settings (the picture quality of `keep` stays: it belongs to the computer, not to the look)
inline VisualSettings visPreset (int i, const VisualSettings& keep = {})
{
    VisualSettings s;
    auto on = [&s] (std::initializer_list<std::pair<int, float>> l) { for (auto& p : l) s.set (p.first, p.second); };
    auto filter = [&s] (int slot, int type, float amount, float beat) { s.set (vpFx1 + slot * 3, (float) type); s.set (vpFx1Amt + slot * 3, amount); s.set (vpFx1Beat + slot * 3, beat); };
    switch (i)
    {
        case 1:  on ({ { vpScene, 1 }, { vpPalette, 1 }, { vpTrails, 0.55f }, { vpEchoZoom, 0.35f }, { vpGlow, 0.6f }, { vpSpin, 0.08f } }); break;
        case 2:  on ({ { vpScene, 2 }, { vpPalette, 11 }, { vpHueCycle, 0.02f }, { vpTrails, 0.6f }, { vpEchoZoom, 0.0f }, { vpMirrorX, 1 }, { vpGlow, 0.45f }, { vpPunch, 0.15f } }); break;
        case 3:  on ({ { vpScene, 3 }, { vpPalette, 5 }, { vpTrails, 0.75f }, { vpEchoZoom, -0.15f }, { vpGlow, 0.7f }, { vpScanlines, 0.35f }, { vpChroma, 0.25f }, { vpDetail, 0.6f } }); break;
        case 4:  on ({ { vpScene, 4 }, { vpPalette, 10 }, { vpSpeed, 0.7f }, { vpWarp, 0.45f }, { vpTrails, 0.2f }, { vpGlow, 0.25f }, { vpHueCycle, 0.1f } }); break;
        case 5:  on ({ { vpScene, 5 }, { vpPalette, 6 }, { vpSpeed, 1.6f }, { vpTrails, 0.7f }, { vpEchoZoom, 0.6f }, { vpDetail, 0.75f }, { vpGlow, 0.5f }, { vpPunch, 0.6f } }); break;
        case 6:  on ({ { vpScene, 6 }, { vpPalette, 4 }, { vpHueCycle, 0.0f }, { vpTrails, 0.15f }, { vpEchoZoom, 0.0f }, { vpGlow, 0.55f }, { vpScanlines, 0.25f }, { vpVignette, 0.45f } }); break;
        case 7:  on ({ { vpScene, 7 }, { vpPalette, 7 }, { vpSpeed, 0.5f }, { vpTrails, 0.5f }, { vpEchoRotate, 0.2f }, { vpGlow, 0.45f }, { vpDetail, 0.65f } }); break;
        case 8:  on ({ { vpScene, 8 }, { vpPalette, 2 }, { vpSpeed, 0.6f }, { vpTrails, 0.45f }, { vpEchoZoom, 0.05f }, { vpGlow, 0.5f }, { vpWarp, 0.2f }, { vpHueCycle, 0.0f } }); break;
        case 9:  on ({ { vpScene, 9 }, { vpPalette, 9 }, { vpHueCycle, 0.0f }, { vpTrails, 0.3f }, { vpGlow, 0.4f }, { vpDetail, 0.55f }, { vpFisheye, 0.35f } }); break;
        case 10: on ({ { vpScene, 10 }, { vpPalette, 3 }, { vpTrails, 0.7f }, { vpEchoZoom, -0.45f }, { vpEchoRotate, 0.35f }, { vpTwist, 0.35f }, { vpGlow, 0.5f }, { vpVignette, 0.55f } }); break;
        case 11: on ({ { vpScene, 11 }, { vpPalette, 1 }, { vpTrails, 0.82f }, { vpEchoZoom, 0.1f }, { vpEchoRotate, 0.12f }, { vpEchoHue, 0.2f }, { vpGlow, 0.75f }, { vpPunch, 0.2f } }); break;
        case 12: on ({ { vpScene, 12 }, { vpPalette, 0 }, { vpTrails, 0.0f }, { vpEchoZoom, 0.0f }, { vpGlow, 0.35f }, { vpSpeed, 0.8f }, { vpDetail, 0.6f }, { vpPunch, 0.1f }, { vpFlash, 0.05f } }); break;
        case 13: on ({ { vpScene, 7 }, { vpLayer2, 1 + 1 }, { vpMix, 0.5f }, { vpBlend, 1 }, { vpPalette, 11 }, { vpKaleido, 8 }, { vpSpin, 0.12f }, { vpTrails, 0.45f }, { vpGlow, 0.45f } }); break;
        case 14: on ({ { vpScene, 3 }, { vpLayer2, 1 + 4 }, { vpMix, 0.4f }, { vpBlend, 3 }, { vpPalette, 5 }, { vpGlitch, 0.75f }, { vpChroma, 0.6f }, { vpScanlines, 0.7f }, { vpGrain, 0.5f }, { vpTrails, 0.4f } }); break;
        case 15: on ({ { vpScene, 2 }, { vpLayer2, 1 + 5 }, { vpMix, 0.6f }, { vpBlend, 1 }, { vpPalette, 10 }, { vpPixel, 0.55f }, { vpPosterize, 0.6f }, { vpScanlines, 0.3f }, { vpTrails, 0.3f } }); break;
        case 16: on ({ { vpScene, 7 }, { vpPalette, 2 }, { vpTrails, 0.4f }, { vpGlow, 0.45f } });                               filter (0, 24, 0.55f, 0.2f); filter (1, 21, 0.38f, 0.3f);  break;
        case 17: on ({ { vpScene, 2 }, { vpPalette, 1 }, { vpTrails, 0.3f }, { vpGlow, 0.3f } });                                filter (0, 1, 0.7f, 0.0f);  filter (1, 5, 0.45f, 0.5f); filter (2, 3, 0.4f, 0.5f); break;
        case 18: on ({ { vpScene, 1 }, { vpPalette, 6 }, { vpTrails, 0.45f }, { vpGlow, 0.55f } });                              filter (0, 11, 0.7f, 0.0f); filter (1, 13, 0.55f, 0.5f); break;
        case 19: on ({ { vpScene, 4 }, { vpPalette, 3 }, { vpTrails, 0.3f }, { vpDetail, 0.65f }, { vpContrast, 1.35f } });     filter (0, 12, 0.75f, 0.2f); filter (1, 14, 0.35f, 0.5f); break;
        case 20: on ({ { vpScene, 6 }, { vpPalette, 10 }, { vpHueCycle, 0.0f }, { vpTrails, 0.15f }, { vpScanlines, 0.45f } });  filter (0, 6, 0.7f, 0.0f);  filter (1, 8, 0.3f, 0.6f);  filter (2, 7, 0.2f, 0.7f); break;
        case 21: on ({ { vpScene, 10 }, { vpPalette, 11 }, { vpHueCycle, 0.2f }, { vpTrails, 0.3f }, { vpGlow, 0.25f } });       filter (0, 15, 0.6f, 0.2f); filter (1, 17, 0.5f, 0.4f); break;
        // the 3D and evolving scenes: little echo, so that their detail stays sharp
        case 22: on ({ { vpScene, 13 }, { vpPalette, 4 }, { vpSpeed, 0.8f }, { vpTrails, 0.0f }, { vpGlow, 0.4f }, { vpPunch, 0.2f }, { vpDetail, 0.65f } }); break;
        case 23: on ({ { vpScene, 14 }, { vpPalette, 10 }, { vpTrails, 0.15f }, { vpGlow, 0.25f }, { vpPunch, 0.15f }, { vpVignette, 0.45f }, { vpDetail, 0.65f }, { vpChroma, 0.15f } }); break;
        case 24: on ({ { vpScene, 15 }, { vpPalette, 1 }, { vpHueCycle, 0.02f }, { vpTrails, 0.0f }, { vpGlow, 0.55f }, { vpPunch, 0.1f }, { vpDetail, 0.7f } }); break;
        case 25: on ({ { vpScene, 16 }, { vpPalette, 0 }, { vpTrails, 0.15f }, { vpGlow, 0.45f }, { vpVignette, 0.5f }, { vpPunch, 0.15f } }); break;
        case 26: on ({ { vpScene, 17 }, { vpPalette, 11 }, { vpSpeed, 0.8f }, { vpTrails, 0.0f }, { vpGlow, 0.45f }, { vpPunch, 0.2f }, { vpContrast, 1.1f } }); break;
        case 27: on ({ { vpScene, 18 }, { vpPalette, 10 }, { vpTrails, 0.25f }, { vpGlow, 0.6f }, { vpDetail, 0.55f }, { vpPunch, 0.15f }, { vpEchoZoom, 0.0f } }); break;
        case 28: on ({ { vpScene, 19 }, { vpPalette, 7 }, { vpSpeed, 0.8f }, { vpTrails, 0.0f }, { vpGlow, 0.2f }, { vpPunch, 0.1f }, { vpFlash, 0.05f } }); break;
        case 29: on ({ { vpScene, 20 }, { vpPalette, 2 }, { vpTrails, 0.0f }, { vpGlow, 0.45f }, { vpPunch, 0.15f }, { vpHueCycle, 0.03f } }); break;
        case 30: on ({ { vpScene, 21 }, { vpPalette, 4 }, { vpTrails, 0.0f }, { vpGlow, 0.3f }, { vpPunch, 0.2f } }); break;
        case 31: on ({ { vpScene, 22 }, { vpPalette, 1 }, { vpTrails, 0.0f }, { vpGlow, 0.5f }, { vpPunch, 0.1f }, { vpHueCycle, 0.08f } }); break;
        // destruction
        case 32: on ({ { vpScene, 15 }, { vpPalette, 2 }, { vpTrails, 0.0f }, { vpGlow, 0.5f }, { vpBright, 1.3f } });           filter (0, 27, 0.45f, 0.2f);  filter (1, 19, 0.35f, 0.85f); break;
        case 33: on ({ { vpScene, 19 }, { vpPalette, 5 }, { vpTrails, 0.1f }, { vpGlow, 0.25f } });                              filter (0, 31, 0.6f, 0.2f);   filter (1, 23, 0.35f, 0.35f); filter (2, 26, 0.18f, 0.9f); break;
        case 34: on ({ { vpScene, 13 }, { vpPalette, 5 }, { vpTrails, 0.1f }, { vpGlow, 0.45f }, { vpDetail, 0.6f } });          filter (0, 25, 0.55f, 0.2f);  filter (1, 21, 0.4f, 0.25f); break;
        default: break;   // 0: the defaults
    }
    // (0.3.233) light and atmosphere, where they suit the look
    switch (i)
    {
        case 0:  on ({ { vpMist, 0.25f }, { vpDust, 0.12f } }); break;
        case 1:  on ({ { vpRays, 0.3f } }); break;
        case 2:  on ({ { vpFilm, 0.45f } }); break;
        case 5:  on ({ { vpStreaks, 0.35f }, { vpStreakShape, 2 } }); break;
        case 6:  on ({ { vpStreaks, 0.45f }, { vpMist, 0.3f }, { vpFilm, 0.5f } }); break;
        case 8:  on ({ { vpDust, 0.12f }, { vpRays, 0.15f } }); break;
        case 9:  on ({ { vpFocus, 0.4f } }); break;
        case 10: on ({ { vpRays, 0.4f }, { vpMist, 0.2f } }); break;
        case 12: on ({ { vpMist, 0.45f }, { vpDust, 0.3f } }); break;
        case 22: on ({ { vpStreaks, 0.25f }, { vpFilm, 0.45f } }); break;
        case 23: on ({ { vpMist, 0.2f }, { vpRays, 0.2f } }); break;
        case 24: on ({ { vpFocus, 0.45f }, { vpFocusShape, 1 }, { vpStreaks, 0.35f } }); break;
        case 25: on ({ { vpMist, 0.35f }, { vpDust, 0.45f } }); break;
        case 27: on ({ { vpStreaks, 0.18f }, { vpStreakShape, 2 }, { vpDust, 0.15f } }); break;
        case 31: on ({ { vpMist, 0.3f }, { vpDust, 0.2f } }); break;
        default: break;
    }
    s.set (vpQuality, keep.get (vpQuality));
    return s;
}

// A random look. What belongs to the viewer (quality, strobe, where the beat comes from, scene changing) stays; the ranges keep the picture visible.
inline VisualSettings visRandom (juce::Random& r, const VisualSettings& keep = {})
{
    VisualSettings s = keep;
    auto range = [&] (int id, float lo, float hi) { s.set (id, lo + r.nextFloat() * (hi - lo)); };
    auto pick = [&] (int id) { s.set (id, (float) r.nextInt (visNumChoices (id))); };
    auto maybe = [&] (int id, float chance, float lo, float hi) { if (r.nextFloat() < chance) range (id, lo, hi); else s.set (id, visParams()[(size_t) id].def); };
    s.set (vpScene, (float) r.nextInt (kNumVisDrawnScenes));
    for (int slot = 0; slot < kNumVisFilterSlots; ++slot)
    {
        const bool used = r.nextFloat() < (slot == 0 ? 0.35f : slot == 1 ? 0.12f : 0.0f);
        s.set (vpFx1 + slot * 3, used ? (float) (1 + r.nextInt (kNumVisFilters)) : 0.0f);
        range (vpFx1Amt + slot * 3, 0.25f, 0.75f);
        range (vpFx1Beat + slot * 3, 0.0f, 0.8f);
    }
    s.set (vpLayer2, r.nextFloat() < 0.3f ? (float) (1 + r.nextInt (kNumVisDrawnScenes)) : 0.0f);
    range (vpMix, 0.25f, 0.75f);
    auto pickBlend = [&] (int id)
    {
        int b = r.nextInt (kNumVisBlends);
        if (b == 8 || b == 10 || b == 12) b = 4;   // (Burn, Darken and Subtract of two dark scenes leave little to see)
        s.set (id, (float) b);
    };
    pickBlend (vpBlend);
    s.set (vpMask2, r.nextFloat() < 0.25f ? (float) (1 + r.nextInt (6)) : 0.0f);
    s.set (vpLayer3, s.choice (vpLayer2) > 0 && r.nextFloat() < 0.2f ? (float) (1 + r.nextInt (kNumVisDrawnScenes)) : 0.0f);
    range (vpMix3, 0.2f, 0.6f);
    pickBlend (vpBlend3);
    s.set (vpMask3, r.nextFloat() < 0.5f ? (float) (1 + r.nextInt (6)) : 0.0f);
    pick (vpPalette);
    range (vpHue, 0, 1);
    maybe (vpHueCycle, 0.5f, 0.0f, 0.25f);
    range (vpSat, 0.8f, 1.5f);
    s.set (vpBright, 1.0f);
    range (vpContrast, 0.9f, 1.3f);
    maybe (vpPosterize, 0.1f, 0.3f, 0.8f);
    s.set (vpInvert, r.nextFloat() < 0.04f ? 1.0f : 0.0f);
    range (vpSpeed, 0.4f, 1.8f);
    range (vpZoom, 0.7f, 1.4f);
    s.set (vpRotate, 0.0f);
    maybe (vpSpin, 0.4f, -0.3f, 0.3f);
    maybe (vpDriftX, 0.1f, -0.2f, 0.2f);
    maybe (vpDriftY, 0.1f, -0.2f, 0.2f);
    range (vpDetail, 0.2f, 0.85f);
    maybe (vpWarp, 0.35f, 0.1f, 0.7f);
    s.set (vpMirrorX, r.nextFloat() < 0.2f ? 1.0f : 0.0f);
    s.set (vpMirrorY, r.nextFloat() < 0.1f ? 1.0f : 0.0f);
    s.set (vpKaleido, r.nextFloat() < 0.25f ? (float) (3 + r.nextInt (10)) : 0.0f);
    s.set (vpTile, r.nextFloat() < 0.1f ? (float) (2 + r.nextInt (2)) : 1.0f);
    maybe (vpPixel, 0.08f, 0.2f, 0.7f);
    maybe (vpTwist, 0.25f, -0.6f, 0.6f);
    maybe (vpFisheye, 0.25f, -0.5f, 0.6f);
    range (vpTrails, 0.0f, 0.8f);
    range (vpEchoZoom, -0.4f, 0.5f);
    maybe (vpEchoRotate, 0.4f, -0.4f, 0.4f);
    maybe (vpEchoHue, 0.3f, 0.05f, 0.5f);
    range (vpGlow, 0.15f, 0.7f);
    maybe (vpChroma, 0.3f, 0.1f, 0.6f);
    maybe (vpScanlines, 0.2f, 0.2f, 0.7f);
    maybe (vpGrain, 0.15f, 0.1f, 0.5f);
    range (vpVignette, 0.1f, 0.6f);
    maybe (vpGlitch, 0.1f, 0.2f, 0.7f);
    maybe (vpEdges, 0.08f, 0.4f, 0.9f);
    maybe (vpStreaks, 0.25f, 0.2f, 0.6f);
    pick (vpStreakShape);
    maybe (vpRays, 0.15f, 0.15f, 0.5f);
    range (vpFilm, 0.15f, 0.6f);
    s.set (vpGrade, r.nextFloat() < 0.2f ? (float) (1 + r.nextInt (5)) : 0.0f);
    maybe (vpMist, 0.2f, 0.15f, 0.55f);
    maybe (vpDust, 0.2f, 0.15f, 0.6f);
    maybe (vpFocus, 0.12f, 0.25f, 0.65f);
    pick (vpFocusShape);
    for (int layer = 0; layer < 3; ++layer) visResetKnobs (s, layer);
    for (int k = 0; k < 4; ++k) maybe (vpKnobA1 + k, 0.45f, 0.2f, 0.8f);   // (the scene's own settings, now and then a little off the middle)
    for (int id : { (int) vpPalette2, (int) vpPalette3 }) s.set (id, r.nextFloat() < 0.5f ? (float) (1 + r.nextInt (kNumVisPalettes)) : 0.0f);
    return s;
}

// One to three random filters on top of the look that is there
inline VisualSettings visRandomFilters (juce::Random& r, VisualSettings s)
{
    const int used = 1 + (r.nextFloat() < 0.5f ? 1 : 0) + (r.nextFloat() < 0.15f ? 1 : 0);
    std::array<bool, kNumVisFilters + 1> taken {};
    for (int slot = 0; slot < kNumVisFilterSlots; ++slot)
    {
        int type = 0;
        if (slot < used) { do type = 1 + r.nextInt (kNumVisFilters); while (taken[(size_t) type]); taken[(size_t) type] = true; }
        s.set (vpFx1 + slot * 3, (float) type);
        s.set (vpFx1Amt + slot * 3, 0.35f + r.nextFloat() * 0.5f);
        s.set (vpFx1Beat + slot * 3, r.nextFloat() * 0.8f);
    }
    return s;
}
inline VisualSettings visNoFilters (VisualSettings s) { for (int slot = 0; slot < kNumVisFilterSlots; ++slot) s.set (vpFx1 + slot * 3, 0.0f); return s; }
} // namespace tk
