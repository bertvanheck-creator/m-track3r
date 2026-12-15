// (included by VisualSynth.h inside namespace tk)
// 0.3.223: the director feeds a VisualBrain; a view draws two looks at once through a VisualCompositor (transitions, the live decks, the text).

namespace vis
{
inline const char* const kComposeShader = R"GLSL(#version 120
varying vec2 vUv;
uniform sampler2D uA, uB, uText;
uniform vec2 uRes;
uniform float uMix, uType, uHasB, uBlack, uInvert, uMono, uWhite, uTextA, uHasText, uSeed, uBeatPos;

float hash (vec2 p) { return fract (sin (dot (p, vec2 (127.1, 311.7))) * 43758.5453); }
float noise (vec2 p)
{
    vec2 i = floor (p), f = fract (p);
    f = f * f * (3.0 - 2.0 * f);
    return mix (mix (hash (i), hash (i + vec2 (1.0, 0.0)), f.x), mix (hash (i + vec2 (0.0, 1.0)), hash (i + vec2 (1.0, 1.0)), f.x), f.y);
}
float fbm (vec2 p) { float v = 0.0, a = 0.5; for (int i = 0; i < 5; ++i) { v += a * noise (p); p *= 2.03; a *= 0.5; } return v; }
vec3 texA (vec2 uv) { return texture2D (uA, clamp (uv, 0.001, 0.999)).rgb; }
vec3 texB (vec2 uv) { return texture2D (uB, clamp (uv, 0.001, 0.999)).rgb; }

// the glass pieces of "Shatter": the piece a point belongs to (xy), its middle in picture coordinates (zw), and how near the crack is
vec4 piece (vec2 uv, out float border)
{
    vec2 asp = vec2 (uRes.x / uRes.y, 1.0);
    vec2 g = uv * asp * 5.0;
    vec2 cell = floor (g), f = fract (g);
    float best = 9.0, second = 9.0;
    vec2 id = vec2 (0.0), mid = vec2 (0.0);
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
        {
            vec2 o = vec2 (float (x), float (y));
            vec2 pt = o + vec2 (hash (cell + o), hash (cell + o + 17.0)) * 0.9 + 0.05;
            float d = length (pt - f);
            if (d < best) { second = best; best = d; id = cell + o; mid = (cell + pt) / 5.0 / asp; }
            else if (d < second) second = d;
        }
    border = second - best;
    return vec4 (id, mid);
}

vec3 transition (vec2 uv, float p, int t)
{
    if (t == 0) return p < 0.5 ? texA (uv) : texB (uv);
    if (t == 2)   // white flash: the light peaks in the middle, where the looks change
    {
        vec3 c = p < 0.5 ? texA (uv) : texB (uv);
        float w = 1.0 - abs (p * 2.0 - 1.0);
        return mix (c, vec3 (1.0), w * w * 0.95);
    }
    if (t == 3)   // zoom through: A rushes past, B comes from far away
    {
        vec2 d = uv - 0.5;
        float za = 1.0 + p * p * 5.0;
        vec3 a = vec3 (0.0);
        for (int i = 0; i < 6; ++i) a += texA (0.5 + d / (za * (1.0 + float (i) * 0.03 * p)));
        a = a / 6.0 * (1.0 + p * 1.2);
        float sb = mix (0.2, 1.0, smoothstep (0.25, 1.0, p));
        vec2 ub = 0.5 + d / sb;
        float inside = step (abs (ub.x - 0.5), 0.5) * step (abs (ub.y - 0.5), 0.5);
        return mix (a, texB (ub) * inside, smoothstep (0.3, 0.8, p));
    }
    if (t == 4)   // glitch wipe: B tears in from the left, band by band
    {
        float band = floor (uv.y * 28.0);
        float h = hash (vec2 (band, 7.0));
        float edge = p * 1.4 - 0.2 + (h - 0.5) * 0.35;
        float near = 1.0 - smoothstep (0.0, 0.08, abs (uv.x - edge));
        vec2 shift = vec2 ((hash (vec2 (band, floor (uSeed))) - 0.5) * 0.12 * near, 0.0);
        if (uv.x < edge)
            return vec3 (texB (uv + shift + vec2 (0.006 * near, 0.0)).r, texB (uv + shift).g, texB (uv + shift - vec2 (0.006 * near, 0.0)).b) + near * 0.15;
        return vec3 (texA (uv - shift + vec2 (0.008 * near, 0.0)).r, texA (uv - shift).g, texA (uv - shift - vec2 (0.008 * near, 0.0)).b);
    }
    if (t == 5)   // ink bleed: B spreads like ink in water, with a dark rim
    {
        vec2 q = uv * vec2 (uRes.x / uRes.y, 1.0) * 2.5;
        float n = fbm (q + fbm (q * 1.7) * 0.8);
        float thr = p * 1.3 - 0.15;
        float m = smoothstep (thr - 0.05, thr + 0.05, n);
        vec3 c = mix (texB (uv + (n - 0.5) * 0.02 * (1.0 - p)), texA (uv), m);
        float ink = 1.0 - abs (m * 2.0 - 1.0);
        return c * (1.0 - ink * 0.85);
    }
    if (t == 6)   // shatter: A cracks, its pieces shrink and fall away from B
    {
        float border;
        vec4 c = piece (uv, border);
        float delay = hash (c.xy + 3.1) * 0.5;
        float tc = clamp ((p - delay) / 0.5, 0.0, 1.0);
        float k = 1.0 - tc;
        if (k < 0.02) return texB (uv);
        vec2 drop = vec2 ((hash (c.xy + 9.0) - 0.5) * 0.06, -0.12) * tc * tc;
        vec2 src = c.zw + (uv - c.zw - drop) / k;
        float b2;
        vec4 c2 = piece (src, b2);
        if (distance (c2.xy, c.xy) > 0.01) return texB (uv);
        float crack = (1.0 - smoothstep (0.0, 0.05, b2)) * smoothstep (0.0, 0.1, p);
        return mix (texA (src) * (1.0 + tc * 0.5), vec3 (1.0), crack * 0.8);
    }
    if (t == 7)   // luma: the bright parts of B come first
    {
        vec3 b = texB (uv);
        float lum = dot (b, vec3 (0.2126, 0.7152, 0.0722));
        float m = smoothstep (-0.12, 0.12, lum - (1.0 - p * 1.24) - 0.0);
        return mix (texA (uv), b, max (m * smoothstep (0.0, 0.1, p), smoothstep (0.75, 1.0, p)));
    }
    if (t == 8)   // circle: B opens from the middle, with a bright rim
    {
        vec2 d = (uv - 0.5) * vec2 (uRes.x / uRes.y, 1.0);
        float full = length (vec2 (uRes.x / uRes.y, 1.0)) * 0.5;
        float r = p * (full + 0.06) - 0.03, l = length (d);
        float m = 1.0 - smoothstep (r - 0.03, r + 0.03, l);
        float rim = 1.0 - smoothstep (0.0, 0.03, abs (l - r));
        return mix (texA (uv), texB (uv), m) + rim * 0.25 * (1.0 - p);
    }
    if (t == 9)   // wipe: a soft slanted edge from left to right
    {
        float x = (uv.x + (uv.y - 0.5) * 0.35 + 0.18) / 1.36;
        float m = 1.0 - smoothstep (-0.08, 0.08, x - (p * 1.16 - 0.08));
        return mix (texA (uv), texB (uv), m);
    }
    if (t == 10)  // liquid morph: the two pictures flow into each other
    {
        vec2 q = uv * vec2 (uRes.x / uRes.y, 1.0) * 3.0;
        vec2 flow = vec2 (fbm (q + p * 1.5), fbm (q + 11.0 - p * 1.5)) - 0.5;
        float s = p * p * (3.0 - 2.0 * p);
        return mix (texA (uv + flow * 0.35 * s), texB (uv - flow * 0.35 * (1.0 - s)), s);
    }
    if (t == 11)  // pixel dissolve: A breaks into blocks that turn into B one by one
    {
        float grow = 1.0 - abs (p * 2.0 - 1.0);
        float cells = mix (220.0, 26.0, grow);
        vec2 grid = vec2 (cells * uRes.x / uRes.y, cells);
        vec2 q = grow > 0.04 ? (floor (uv * grid) + 0.5) / grid : uv;
        vec2 block = floor (uv * vec2 (26.0 * uRes.x / uRes.y, 26.0));
        float turn = hash (block + 5.0) * 0.7 + 0.15;
        return p > turn ? texB (q) : texA (q);
    }
    if (t == 12)  // beat swap: both take turns inside every half beat, B a little longer each time
        return fract (uBeatPos * 2.0) < p ? texB (uv) : texA (uv);
    return mix (texA (uv), texB (uv), p);   // crossfade
}

void main()
{
    vec2 uv = vUv;
    vec3 col = texA (uv);
    if (uHasB > 0.5 && uMix > 0.0005)
        col = uMix >= 0.9995 ? texB (uv) : transition (uv, uMix, int (uType + 0.5));
    if (uMono > 0.5) col = vec3 (dot (col, vec3 (0.299, 0.587, 0.114)));
    if (uInvert > 0.5) col = 1.0 - col;
    col = mix (col, vec3 (1.0), clamp (uWhite, 0.0, 1.0));
    col *= 1.0 - clamp (uBlack, 0.0, 1.0);
    if (uHasText > 0.5 && uTextA > 0.001)
    {
        vec4 t = texture2D (uText, uv);   // (premultiplied)
        col = col * (1.0 - t.a * uTextA) + t.rgb * uTextA;
    }
    gl_FragColor = vec4 (clamp (col, 0.0, 1.0), 1.0);
}
)GLSL";
} // namespace vis

//==============================================================================
// The title and the artist over the picture, as a picture of its own (transparent; w x h is the picture it goes over)
inline juce::Image visTextImage (const VisText& t, int w, int h)
{
    juce::Image img (juce::Image::ARGB, juce::jmax (2, w), juce::jmax (2, h), true);
    if (t.title.isEmpty() && t.artist.isEmpty()) return img;
    juce::Graphics g (img);
    const float W = (float) img.getWidth(), H = (float) img.getHeight();
    const float big = juce::jmin (H * 0.085f, W * 0.085f), small = big * 0.42f;
    const auto titleFont = juce::Font (juce::FontOptions (big, juce::Font::bold)).withExtraKerningFactor (0.06f);
    const auto artistFont = juce::Font (juce::FontOptions (small));
    const float gap = big * 0.25f;
    const float block = (t.title.isNotEmpty() ? big * 1.15f : 0.0f) + (t.artist.isNotEmpty() ? gap + small * 1.3f : 0.0f);
    const float y0 = t.place == 0 ? H * 0.09f : t.place == 2 ? H * 0.91f - block : (H - block) * 0.5f;
    auto line = [&] (const juce::String& text, const juce::Font& f, float y, float hgt, float alpha)
    {
        const auto r = juce::Rectangle<float> (W * 0.05f, y, W * 0.9f, hgt).toNearestInt();
        g.setFont (f);
        for (int k = 0; k < 8; ++k)   // a soft shadow, so the text reads on any picture
        {
            const float a = juce::MathConstants<float>::twoPi * (float) k / 8.0f, d = juce::jmax (2.0f, hgt * 0.06f);
            g.setColour (juce::Colours::black.withAlpha (0.16f));
            g.drawFittedText (text, r.translated (juce::roundToInt (std::cos (a) * d), juce::roundToInt (std::sin (a) * d + d * 0.6f)), juce::Justification::centred, 1, 0.6f);
        }
        g.setColour (juce::Colours::white.withAlpha (alpha));
        g.drawFittedText (text, r, juce::Justification::centred, 1, 0.6f);
    };
    float y = y0;
    if (t.title.isNotEmpty()) { line (t.title.toUpperCase(), titleFont, y, big * 1.15f, 1.0f); y += big * 1.15f + gap; }
    if (t.artist.isNotEmpty()) line (t.artist, artistFont, y, small * 1.3f, 0.88f);
    return img;
}

//==============================================================================
// One for all pictures, so that the preview, the live decks and the full screen show the same thing
class VisualDirector
{
public:
    VisualDirector (Song& s, Engine& e) : song (s), engine (e) {}

    Song& getSong() { return song; }
    Engine& getEngine() { return engine; }

    // Message thread, called by every view that is on screen: moves on by the time that passed (a second caller in the same moment does nothing)
    void update()
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        const double passed = lastMs > 0.0 ? (now - lastMs) / 1000.0 : 1.0 / 60.0;
        if (passed < 0.008) return;
        lastMs = now;
        // a morph that goes by itself (before the look is read: at its end the other look is the look)
        if (morphing && live.morphOn)
        {
            live.morph = juce::jmin (1.0f, live.morph + (float) (passed * brain.bpm() / 60.0 / juce::jmax (0.01, morphBeats)));
            if (live.morph >= 1.0f) finishMorph();
        }
        engine.copyMasterScopeLR (left.data(), right.data(), VisualDriver::kSamples);
        VisInputs in;
        VisualSettings base;
        {
            const juce::ScopedLock sl (song.lock);
            base = song.visual;
            rig = song.visualRig;
            in.bpm = song.bpm;
            Engine::PlayPos pp;
            if (engine.isPlaying() && engine.readPlayPos (pp)) { in.playing = true; in.order = pp.order; in.row = pp.row; in.frac = pp.frac; }
            if (++mapAge >= 30 || map.orderStart.size() != song.order.size()) { map = VisSongMap::build (song); mapAge = 0; }
        }
        for (int t = 0; t < kMaxTracks; ++t) in.tracks[(size_t) t] = engine.getTrackLevel (t);
        in.l = left.data(); in.r = right.data();
        in.sampleRate = engine.getSampleRate();
        in.dt = (float) passed;
        brain.step (base, rig, map, in, live);
        float f;
        if (brain.takeFaderDone (f)) { const juce::ScopedLock sl (song.lock); song.visualRig.live.fader = f; }
        const juce::ScopedLock sl (lock);
        if (rig.text != text) { text = rig.text; ++textSerial; }
        ready = brain.composite();
    }
    // Any thread
    void copyComposite (VisComposite& to) const { const juce::ScopedLock sl (lock); to = ready; }
    void copyFrame (VisFrame& to) const { const juce::ScopedLock sl (lock); to = ready.a; }
    int shownScene() const { const juce::ScopedLock sl (lock); return ready.a.settings.choice (vpScene); }
    VisText getText (int& serial) const { const juce::ScopedLock sl (lock); serial = textSerial; return text; }

    // Message thread
    VisLiveState live;
    const VisualBrain& getBrain() const { return brain; }
    const VisSongMap& getMap() const { return map; }
    const VisualRig& getRig() const { return rig; }   // (the copy of the last update)
    void startTransition (const VisualSettings& from, int type, double beats) { brain.startTransition (from, type, beats); }
    void rebuildMap() { const juce::ScopedLock sl (song.lock); map = VisSongMap::build (song); mapAge = 0; }

    // The morph of the look into another one (VisualMorph.h): into a look (a preset), or into one scene with the colours and settings the look has.
    // By hand (`setMorph`) or over a time in beats (`morphOver`); at the end the other one is the look. `keepMorph` makes what is shown now the look.
    void setMorphLook (const VisualSettings& b, const juce::String& name) { morphScene = -1; morphLook = b; morphName = name; if (live.morphOn) live.morphB = morphTarget(); }
    void setMorphScene (int scene) { morphScene = juce::jlimit (0, kNumVisScenes - 1, scene); morphName = juce::StringArray::fromTokens (visParams()[vpScene].choices, "|", "")[morphScene]; if (live.morphOn) live.morphB = morphTarget(); }
    int getMorphScene() const { return morphScene; }              // -1: a whole look
    const juce::String& getMorphName() const { return morphName; }
    VisualSettings morphTarget() const
    {
        const juce::ScopedLock sl (song.lock);
        auto t = morphScene >= 0 ? visOnlyScene (song.visual, morphScene) : morphLook;
        t.set (vpQuality, song.visual.get (vpQuality));
        return t;
    }
    void setMorph (float amount)
    {
        if (! live.morphOn) { live.morphB = morphTarget(); live.morphOn = true; brain.forgetCommand(); }
        live.morph = juce::jlimit (0.0f, 1.0f, amount);
        morphing = false;
    }
    void morphOver (double beats)
    {
        setMorph (live.morphOn ? live.morph : 0.0f);
        if (beats <= 0.0) { finishMorph(); return; }
        morphing = true; morphBeats = beats;
    }
    // What the morph shows now is the look from here on: the picture does not change. Returns false when there is nothing to keep
    bool keepMorph()
    {
        if (! live.morphOn || live.morph <= 0.0f) return false;
        if (live.morph >= 1.0f) { finishMorph(); return true; }
        remember();
        auto look = brain.morphedLook();
        if (! brain.isMorphShown()) { const juce::ScopedLock sl (song.lock); look = visHybrid (song.visual, live.morphB, live.morph, live.morphBlend); }   // (nothing was drawn yet)
        { const juce::ScopedLock sl (song.lock); look.set (vpQuality, song.visual.get (vpQuality)); song.visual = look; }
        endMorph();
        return true;
    }
    // The look as it is on the screen: the mix while a morph is on (what "Save as preset" keeps)
    VisualSettings lookNow() const
    {
        const juce::ScopedLock sl (song.lock);
        return live.morphOn && live.morph > 0.0f ? visHybrid (song.visual, live.morphB, live.morph, live.morphBlend) : song.visual;
    }
    // Back to the look itself
    void stopMorph()
    {
        if (live.morphOn && live.morph > 0.0f && brain.isMorphShown()) brain.startTransition (brain.morphedLook(), 1, 1.0);
        endMorph();
    }
    bool isMorphing() const { return morphing; }

    // ---- the step back: the look from before a preset, Random, Mutate, Reset or a morph (with the macros and the routes, when those were changed too)
    void remember (bool withMoves = false)
    {
        const juce::ScopedLock sl (song.lock);
        Step s { song.visual, withMoves, song.visualRig.macros, song.visualRig.routes, song.visualRig.evolve };
        if (! steps.empty() && ! withMoves && ! steps.back().moves && steps.back().look == s.look) return;
        steps.push_back (std::move (s));
        if (steps.size() > 40) steps.erase (steps.begin());
    }
    bool canStepBack() const { return ! steps.empty(); }
    void forgetSteps() { steps.clear(); }
    void newSong() { steps.clear(); endMorph(); }
    bool stepBack()
    {
        if (steps.empty()) return false;
        stopMorph();
        const auto s = steps.back();
        steps.pop_back();
        const juce::ScopedLock sl (song.lock);
        brain.forgetCommand();
        brain.startTransition (song.visual, 1, 1.0);
        const float q = song.visual.get (vpQuality);
        song.visual = s.look;
        song.visual.set (vpQuality, q);
        if (s.moves) { song.visualRig.macros = s.macros; song.visualRig.routes = s.routes; song.visualRig.evolve = s.evolve; }
        return true;
    }

    // Reset: the scene that is on the screen as it was made - every setting back to normal, the other layers, the filters, the macros, the routes, the
    // wandering, a morph and all movement of before gone - in the middle and upright. What stays: the picture quality, and what belongs to the song (the
    // sections, the curves, the text). `scene`: another scene than the one that is on.
    void resetScene (int scene = -1)
    {
        remember (true);
        endMorph();
        const bool moved = scenesMove();
        const int shown = shownScene();
        {
            const juce::ScopedLock sl (song.lock);
            song.visual = visResetLook (song.visual, scene >= 0 ? scene : moved ? shown : song.visual.choice (vpScene));
            for (auto& m : song.visualRig.macros) m.value = 0.5f;
            song.visualRig.routes.clear();
            song.visualRig.evolve = 0.0f;
        }
        brain.restart();
    }
    // Only back to the middle: upright, not sliding and not turning. Everything else stays
    void centreScene()
    {
        remember();
        const juce::ScopedLock sl (song.lock);
        auto& s = song.visual;
        brain.centre (s.get (vpRotate));
        for (int id : { (int) vpRotate, (int) vpSpin, (int) vpDriftX, (int) vpDriftY }) s.set (id, 0.0f);
    }
    // Curves of the Song page that move a setting or a macro while the song plays (Reset leaves them: they belong to the song)
    int curvesOn() const { const juce::ScopedLock sl (song.lock); int n = 0; for (auto& l : song.visualRig.lanes) n += l.points.empty() ? 0 : 1; return n; }

    // The live mode: the hold effects come from the keys, the mouse and a MIDI controller (0, 1, 2); tap tempo
    void setHolds (int from, unsigned bits) { holdsFrom[juce::jlimit (0, 2, from)] = bits; live.holds = holdsFrom[0] | holdsFrom[1] | holdsFrom[2]; }
    unsigned getHolds (int from) const { return holdsFrom[juce::jlimit (0, 2, from)]; }
    void tap()
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (! taps.empty() && now - taps.back() > 2000.0) taps.clear();
        taps.push_back (now);
        if (taps.size() > 5) taps.erase (taps.begin());
        if (taps.size() >= 2) live.tapBpm = juce::jlimit (40.0, 300.0, 60000.0 * (double) (taps.size() - 1) / (taps.back() - taps.front()));
    }
    // Loads the look of a pad into the deck that is not on the screen (deck B while the fader is at A, else deck A)
    void loadPad (int i)
    {
        if (i < 0 || i >= kVisPads) return;
        const juce::ScopedLock sl (song.lock);
        auto& lv = song.visualRig.live;
        bool found = false;
        const auto look = visLookByName (lv.pads[(size_t) i], song.visual, &found);
        if (! found) return;
        const bool toB = brain.fader() < 0.5f;
        (toB ? lv.deckB : lv.deckA) = look;
        (toB ? lv.nameB : lv.nameA) = lv.pads[(size_t) i];
    }
    void fade() { live.fadeRequest = true; }

private:
    struct Step { VisualSettings look; bool moves; std::array<VisMacro, kVisMacros> macros; std::vector<VisRoute> routes; float evolve; };
    void finishMorph()
    {
        remember();
        { const juce::ScopedLock sl (song.lock); const float q = song.visual.get (vpQuality); song.visual = live.morphB; song.visual.set (vpQuality, q); }
        endMorph();
    }
    void endMorph()
    {
        live.morphOn = false; live.morph = 0.0f; morphing = false;
    }
    // "Change scene", or a route that steps through the scenes: the scene on the screen is not the one in the settings
    bool scenesMove() const
    {
        const juce::ScopedLock sl (song.lock);
        if (song.visualRig.mode != 0) return false;
        for (auto& r : song.visualRig.routes) if (r.param == vpScene) return true;
        return song.visual.choice (vpAuto) > 0;
    }

    Song& song;
    Engine& engine;
    VisualBrain brain;
    VisualRig rig;
    VisSongMap map;
    int mapAge = 1000;
    std::array<float, VisualDriver::kSamples> left {}, right {};
    mutable juce::CriticalSection lock;
    VisComposite ready;
    VisText text;
    int textSerial = 0;
    double lastMs = 0.0;
    bool morphing = false;
    double morphBeats = 4.0;
    int morphScene = -1;
    VisualSettings morphLook = visPreset (27);
    juce::String morphName = visPresetName (27);
    std::vector<Step> steps;
    unsigned holdsFrom[3] {};
    std::vector<double> taps;
};

//==============================================================================
// Two drawing chains (one per look) and the shader that puts them together: the transitions, the hold effects that work on the whole picture,
// the text. Everything here runs on the OpenGL thread of one view.
class VisualCompositor
{
public:
    bool initialise (juce::OpenGLContext& c)
    {
        using namespace juce::gl;
        context = &c;
        progs.context = &c;
        error.clear();
        if (! r[0].initialise (c, progs) || ! r[1].initialise (c, progs) || ! spareR.initialise (c, progs)) { error = r[0].getError(); return false; }
        spareR.still = true;
        progs.compose = progs.compile (vis::kComposeShader);
        if (progs.compose == nullptr) { error = progs.error; return false; }
        const float corners[] = { -1.0f, -1.0f, 1.0f, -1.0f, -1.0f, 1.0f, 1.0f, 1.0f };
        glGenBuffers (1, &quad);
        glBindBuffer (GL_ARRAY_BUFFER, quad);
        glBufferData (GL_ARRAY_BUFFER, sizeof (corners), corners, GL_STATIC_DRAW);
        glBindBuffer (GL_ARRAY_BUFFER, 0);
        return true;
    }
    void release()
    {
        using namespace juce::gl;
        r[0].release(); r[1].release(); spareR.release();
        fa.release(); fb.release(); fo.release();
        if (quad != 0) glDeleteBuffers (1, &quad);
        if (textTex != 0) glDeleteTextures (1, &textTex);
        quad = textTex = 0; textW = textH = 0;
        progs.release();
    }
    juce::String getError() const
    {
        if (error.isNotEmpty()) return error;
        for (auto* x : { &r[0], &r[1] }) if (x->getError().isNotEmpty()) return x->getError();
        return {};
    }
    void clearTrails() { r[0].clearTrails(); r[1].clearTrails(); }
    VisualRenderer& spare() { return spareR; }
    void setOffline() { r[0].offline = r[1].offline = spareR.offline = true; }   // (video export)
    // A texture drawn into rectangle `r` (OpenGL pixels) of the frame buffer that is bound now
    void show (unsigned tex, juce::Rectangle<int> r) { blit (tex, r); }   // (pictures drawn on their own: thumbnails, the tests)

    // The text picture (empty: none). Its size is the size of the picture it goes over.
    void setText (const juce::Image& img)
    {
        using namespace juce::gl;
        if (! img.isValid() || img.getWidth() < 2) { textW = textH = 0; return; }
        const int w = img.getWidth(), h = img.getHeight();
        std::vector<juce::uint8> px ((size_t) (w * h * 4));
        {
            const juce::Image::BitmapData bits (img, juce::Image::BitmapData::readOnly);
            for (int y = 0; y < h; ++y)
            {
                auto* dst = px.data() + (size_t) ((h - 1 - y) * w * 4);   // (OpenGL counts the lines from the bottom)
                for (int x = 0; x < w; ++x)
                {
                    const auto* p = (const juce::PixelARGB*) bits.getPixelPointer (x, y);
                    dst[x * 4 + 0] = p->getRed(); dst[x * 4 + 1] = p->getGreen(); dst[x * 4 + 2] = p->getBlue(); dst[x * 4 + 3] = p->getAlpha();
                }
            }
        }
        if (textTex == 0) glGenTextures (1, &textTex);
        glBindTexture (GL_TEXTURE_2D, textTex);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei (GL_UNPACK_ALIGNMENT, 4);
        glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        glBindTexture (GL_TEXTURE_2D, 0);
        textW = w; textH = h;
    }

    // Draws into the frame buffer that is bound now. `what`: 0 the output, 1 look A alone, 2 look B alone (A when there is no B)
    bool draw (const VisComposite& c, int outW, int outH, int what = 0)
    {
        using namespace juce::gl;
        const int ia = c.slotA & 1, ib = 1 - ia;
        if (what == 1) return use (ia).draw (c.a, outW, outH);
        if (what == 2) return c.hasB ? use (ib).draw (c.b, outW, outH) : use (ia).draw (c.a, outW, outH);
        const bool needB = c.hasB && c.mix > 0.0005f;
        const bool text = c.textAlpha > 0.001f && textW > 0;
        if (! needB && c.black <= 0.0f && c.invert <= 0.0f && c.mono <= 0.0f && c.white <= 0.0f && ! text)
            return use (ia).draw (c.a, outW, outH);   // (the plain case: straight on the screen)
        const auto target = juce::OpenGLFrameBuffer::getCurrentFrameBufferTarget();
        if (! size (fa, outW, outH) || (needB && ! size (fb, outW, outH))) return false;
        fa.makeCurrentRenderingTarget();
        bool ok = c.mix < 0.9995f || ! needB ? use (ia).draw (c.a, outW, outH) : true;
        fa.releaseAsRenderingTarget();
        if (needB) { fb.makeCurrentRenderingTarget(); ok = use (ib).draw (c.b, outW, outH) && ok; fb.releaseAsRenderingTarget(); }
        glBindFramebuffer (GL_FRAMEBUFFER, target);
        compose (c, needB ? fb.getTextureID() : fa.getTextureID(), outW, outH, needB, text);
        return ok;
    }

    // The live page: deck A, the output and deck B side by side in one picture (rectangles in OpenGL pixels, from the bottom left)
    bool drawTiles (const VisComposite& c, juce::Rectangle<int> ta, juce::Rectangle<int> to, juce::Rectangle<int> tb, int fullW, int fullH)
    {
        using namespace juce::gl;
        const auto target = juce::OpenGLFrameBuffer::getCurrentFrameBufferTarget();
        const int w = juce::jmax (16, to.getWidth()), h = juce::jmax (16, to.getHeight());
        if (! size (fa, w, h) || ! size (fb, w, h) || ! size (fo, w, h)) return false;
        const int ia = c.slotA & 1, ib = 1 - ia;
        fa.makeCurrentRenderingTarget();
        bool ok = use (ia).draw (c.a, w, h);
        fa.releaseAsRenderingTarget();
        if (c.hasB) { fb.makeCurrentRenderingTarget(); ok = use (ib).draw (c.b, w, h) && ok; fb.releaseAsRenderingTarget(); }
        fo.makeCurrentRenderingTarget();
        const bool text = c.textAlpha > 0.001f && textW > 0;
        compose (c, c.hasB ? fb.getTextureID() : fa.getTextureID(), w, h, c.hasB && c.mix > 0.0005f, text);
        fo.releaseAsRenderingTarget();
        glBindFramebuffer (GL_FRAMEBUFFER, target);
        glViewport (0, 0, fullW, fullH);
        glClearColor (0, 0, 0, 1); glClear (GL_COLOR_BUFFER_BIT);
        blit (fa.getTextureID(), ta);
        blit (c.hasB ? fb.getTextureID() : fa.getTextureID(), tb);
        blit (fo.getTextureID(), to);
        glViewport (0, 0, fullW, fullH);
        return ok;
    }

private:
    VisualRenderer& use (int i)
    {
        // a chain that was not drawn for a while starts without its old trails (they are from another moment)
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (now - lastUse[i] > 400.0) r[i].clearTrails();
        lastUse[i] = now;
        return r[i];
    }
    bool size (juce::OpenGLFrameBuffer& b, int w, int h)
    {
        if (b.getWidth() == w && b.getHeight() == h) return true;
        if (b.initialise (*context, w, h)) return true;
        error = "The graphics driver could not make the picture buffers.";
        return false;
    }
    void quadDraw (juce::OpenGLShaderProgram& p)
    {
        using namespace juce::gl;
        glBindBuffer (GL_ARRAY_BUFFER, quad);
        const auto pos = glGetAttribLocation (p.getProgramID(), "pos");
        if (pos >= 0)
        {
            glEnableVertexAttribArray ((GLuint) pos);
            glVertexAttribPointer ((GLuint) pos, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
            glDrawArrays (GL_TRIANGLE_STRIP, 0, 4);
            glDisableVertexAttribArray ((GLuint) pos);
        }
        glBindBuffer (GL_ARRAY_BUFFER, 0);
    }
    static void bind (int unit, unsigned id)
    {
        using namespace juce::gl;
        glActiveTexture ((GLenum) ((int) GL_TEXTURE0 + unit));
        glBindTexture (GL_TEXTURE_2D, id);
        glActiveTexture (GL_TEXTURE0);
    }
    void compose (const VisComposite& c, unsigned texB, int w, int h, bool needB, bool text)
    {
        using namespace juce::gl;
        auto& p = *progs.compose;
        glDisable (GL_BLEND);
        glViewport (0, 0, w, h);
        p.use();
        bind (0, fa.getTextureID()); p.setUniform ("uA", 0);
        bind (2, texB); p.setUniform ("uB", 2);
        bind (3, text ? textTex : fa.getTextureID()); p.setUniform ("uText", 3);
        p.setUniform ("uRes", (float) w, (float) h);
        p.setUniform ("uMix", juce::jlimit (0.0f, 1.0f, c.mix));
        p.setUniform ("uType", (float) c.type);
        p.setUniform ("uHasB", needB ? 1.0f : 0.0f);
        p.setUniform ("uBlack", c.black);
        p.setUniform ("uInvert", c.invert);
        p.setUniform ("uMono", c.mono);
        p.setUniform ("uWhite", c.white);
        p.setUniform ("uTextA", c.textAlpha);
        p.setUniform ("uHasText", text ? 1.0f : 0.0f);
        p.setUniform ("uSeed", c.a.seed);
        p.setUniform ("uBeatPos", c.beatPos);
        quadDraw (p);
        glUseProgram (0);
        for (int unit = 3; unit >= 0; --unit) bind (unit, 0);
    }
    void blit (unsigned tex, juce::Rectangle<int> r)
    {
        using namespace juce::gl;
        if (r.isEmpty()) return;
        glViewport (r.getX(), r.getY(), r.getWidth(), r.getHeight());
        auto& p = *progs.copy;
        p.use();
        bind (0, tex); p.setUniform ("uTex", 0);
        quadDraw (p);
        glUseProgram (0);
        bind (0, 0);
    }

    juce::OpenGLContext* context = nullptr;
    VisPrograms progs;
    VisualRenderer r[2], spareR;
    double lastUse[2] {};
    juce::OpenGLFrameBuffer fa, fb, fo;
    unsigned quad = 0, textTex = 0;
    int textW = 0, textH = 0;
    juce::String error;
};

//==============================================================================
// The picture. A double click is passed on; with `hideIdleCursor` the mouse pointer goes away while the mouse rests.
class VisualView : public juce::Component, private juce::OpenGLRenderer, private juce::Timer
{
public:
    enum Show { Output = 0, DeckA, DeckB, Tiles };

    explicit VisualView (VisualDirector& d) : director (d)
    {
        setOpaque (true);
        context.setRenderer (this);
        context.setContinuousRepainting (true);
        context.setComponentPaintingEnabled (true);
        context.attachTo (*this);
        startTimerHz (60);
    }
    ~VisualView() override
    {
        stopTimer();
        context.detach();
    }

    std::function<void()> onDoubleClick, onTick;
    std::function<void (const juce::MouseEvent&)> onMouseUp, onPress, onDrag;
    bool hideIdleCursor = false;
    bool showText = true;               // the title / artist of the song's visual text

    void setShow (Show s) { show = (int) s; }
    // A text picture of its own (the video export's preview; the others make theirs from the song)
    void setTextImage (const juce::Image& img) { const juce::ScopedLock sl (lock); pendingText = img; textPending = true; }
    // The live page: where deck A, the output and deck B are (in this component)
    void setTiles (juce::Rectangle<int> a, juce::Rectangle<int> out, juce::Rectangle<int> b) { const juce::ScopedLock sl (lock); tileA = a; tileO = out; tileB = b; }

    // The video export: the frames come from `source` instead of the director, and `glWork` runs on the OpenGL thread before each picture
    std::function<bool (VisComposite&)> source;
    // (it gets the size of the view in OpenGL pixels and returns true when it drew the view itself)
    std::function<bool (VisualCompositor&, int, int)> glWork;
    std::function<void()> onGLClosing;   // (OpenGL thread)

    // The picture as it is on the screen after the next frame (OpenGL pixels, top row first), handed to `done` on the message thread (pictures for the manual)
    void grab (std::function<void (juce::Image)> done) { const juce::ScopedLock sl (lock); grabFn = std::move (done); }
    juce::String getError() const { const juce::ScopedLock sl (lock); return error; }
    int framesDrawn() const { return drawn.load(); }
    VisualDirector& getDirector() { return director; }

    // For the tests, the thumbnails and the manual: draws each frame in `frames` on its own (`times` times over, so that trails can build up) into a
    // picture of w x h and hands the pictures to `done` on the message thread. A frame that cannot be drawn gives an empty picture.
    void capture (std::vector<VisFrame> frames, int w, int h, int times, std::function<void (std::vector<juce::Image>)> done)
    {
        {
            const juce::ScopedLock sl (lock);
            jobs.push_back (std::make_unique<Job>());
            auto& job = *jobs.back();
            job.frames = std::move (frames); job.w = w; job.h = h; job.times = juce::jmax (1, times); job.done = std::move (done);
        }
        context.triggerRepaint();
    }

    // The same for two looks put together (the transitions)
    void captureComposites (std::vector<VisComposite> list, int w, int h, std::function<void (std::vector<juce::Image>)> done)
    {
        {
            const juce::ScopedLock sl (lock);
            jobs.push_back (std::make_unique<Job>());
            auto& job = *jobs.back();
            job.composites = std::move (list); job.w = w; job.h = h; job.done = std::move (done);
        }
        context.triggerRepaint();
    }

    void paint (juce::Graphics& g) override
    {
        // (the picture itself is drawn by OpenGL, underneath what is painted here)
        const auto e = getError();
        if (e.isEmpty()) return;
        g.fillAll (juce::Colours::black);
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (15.0f));
        g.drawFittedText ("The visual synth cannot draw here.\n\n" + e, getLocalBounds().reduced (20), juce::Justification::centred, 12);
    }
    void resized() override { compW = getWidth(); compH = getHeight(); textSeen = -1; }
    void mouseDoubleClick (const juce::MouseEvent&) override { if (onDoubleClick) onDoubleClick(); }
    void mouseMove (const juce::MouseEvent&) override { wake(); }
    void mouseDown (const juce::MouseEvent& e) override { wake(); if (onPress) onPress (e); }
    void mouseDrag (const juce::MouseEvent& e) override { wake(); if (onDrag) onDrag (e); }
    void mouseUp (const juce::MouseEvent& e) override { if (onMouseUp) onMouseUp (e); }

private:
    struct Job { std::vector<VisFrame> frames; std::vector<VisComposite> composites; int w = 0, h = 0, times = 1; std::function<void (std::vector<juce::Image>)> done; };

    void wake()
    {
        idleSince = juce::Time::getMillisecondCounter();
        if (cursorHidden) { cursorHidden = false; setMouseCursor (juce::MouseCursor::NormalCursor); }
    }
    void timerCallback() override
    {
        if (! isShowing()) return;
        if (source == nullptr) director.update();
        if (hideIdleCursor && ! cursorHidden && juce::Time::getMillisecondCounter() - idleSince > 2000) { cursorHidden = true; setMouseCursor (juce::MouseCursor::NoCursor); }
        if (getError() != paintedError) { paintedError = getError(); repaint(); }
        // the text picture, made again when the text or the size changes
        if (source == nullptr)
        {
            int serial = 0;
            const auto t = director.getText (serial);
            if (serial != textSeen && getWidth() > 2)
            {
                textSeen = serial;
                const auto r = show == Tiles ? tileOutput() : getLocalBounds();
                const float scale = juce::jmin (1.0f, 1080.0f / (float) juce::jmax (1, r.getHeight())) * (float) context.getRenderingScale();
                auto img = showText && t.on ? visTextImage (t, juce::roundToInt (r.getWidth() * scale), juce::roundToInt (r.getHeight() * scale)) : juce::Image();
                const juce::ScopedLock sl (lock);
                pendingText = img; textPending = true;
            }
        }
        if (onTick) onTick();
    }
    juce::Rectangle<int> tileOutput() const { const juce::ScopedLock sl (lock); return tileO; }

    void newOpenGLContextCreated() override
    {
        context.setSwapInterval (1);
        usable = comp.initialise (context);
        setError (usable ? juce::String() : comp.getError());
        textSeen = -1;
    }
    void openGLContextClosing() override { if (onGLClosing) onGLClosing(); comp.release(); usable = false; }
    void renderOpenGL() override
    {
        using namespace juce::gl;
        GLint viewport[4] = {};
        glGetIntegerv (GL_VIEWPORT, viewport);
        std::vector<std::unique_ptr<Job>> now;
        juce::Image text;
        bool newText = false;
        juce::Rectangle<int> a, o, b;
        {
            const juce::ScopedLock sl (lock);
            now.swap (jobs);
            if (textPending) { text = pendingText; newText = true; textPending = false; pendingText = {}; }
            a = tileA; o = tileO; b = tileB;
        }
        for (auto& j : now) runJob (*j);
        if (usable && newText) comp.setText (text);
        if (usable && glWork && glWork (comp, viewport[2], viewport[3])) { ++drawn; glViewport (0, 0, viewport[2], viewport[3]); grabNow (viewport[2], viewport[3]); return; }
        glViewport (0, 0, viewport[2], viewport[3]);
        juce::OpenGLHelpers::clear (juce::Colours::black);
        if (! usable) return;
        if (source != nullptr) { if (! source (frame)) return; }
        else
        {
            director.copyComposite (frame);
            // a frame drawn again (the screen is faster than the sound is read) must not fade the trails twice
            const double ms = juce::Time::getMillisecondCounterHiRes();
            const float step = lastDraw > 0.0 ? (float) juce::jlimit (0.0, 6.0, (ms - lastDraw) * 0.06) : 1.0f;
            lastDraw = ms;
            if (! frame.frozen) { frame.a.step = step; frame.b.step = step; }
        }
        bool ok;
        if (show == Tiles)
        {
            const float sc = (float) viewport[2] / (float) juce::jmax (1, compW.load());
            auto gl = [&] (juce::Rectangle<int> r) { return juce::Rectangle<int> (juce::roundToInt (r.getX() * sc), viewport[3] - juce::roundToInt (r.getBottom() * sc), juce::roundToInt (r.getWidth() * sc), juce::roundToInt (r.getHeight() * sc)); };
            ok = comp.drawTiles (frame, gl (a), gl (o), gl (b), viewport[2], viewport[3]);
        }
        else ok = comp.draw (frame, viewport[2], viewport[3], show.load());
        if (ok) ++drawn;
        else setError (comp.getError());
        glViewport (0, 0, viewport[2], viewport[3]);
        grabNow (viewport[2], viewport[3]);
    }
    void grabNow (int w, int h)
    {
        using namespace juce::gl;
        std::function<void (juce::Image)> fn;
        { const juce::ScopedLock sl (lock); fn.swap (grabFn); }
        if (fn == nullptr || w < 1 || h < 1) return;
        std::vector<juce::PixelARGB> px ((size_t) (w * h));
        glPixelStorei (GL_PACK_ALIGNMENT, 4);
        glReadPixels (0, 0, w, h, GL_BGRA, GL_UNSIGNED_BYTE, px.data());
        juce::Image img (juce::Image::ARGB, w, h, false);
        {
            juce::Image::BitmapData bits (img, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < h; ++y)
            {
                auto* row = (juce::PixelARGB*) bits.getLinePointer (y);
                std::memcpy (row, px.data() + (size_t) ((h - 1 - y) * w), (size_t) w * sizeof (juce::PixelARGB));
                for (int x = 0; x < w; ++x) row[x].setAlpha (255);
            }
        }
        juce::MessageManager::callAsync ([fn, img] { fn (img); });
    }
    void runJob (Job& j)
    {
        using namespace juce::gl;
        std::vector<juce::Image> pictures;
        juce::OpenGLFrameBuffer out;
        const bool ready = usable && out.initialise (context, j.w, j.h);
        auto& renderer = comp.spare();
        for (auto& f : j.frames)
        {
            juce::Image image;
            if (ready)
            {
                renderer.clearTrails();
                bool ok = true;
                for (int i = 0; i < j.times && ok; ++i)
                {
                    VisFrame step = f;
                    step.time = f.time - (float) (j.times - 1 - i) / 60.0f;
                    step.clock = f.clock - (float) (j.times - 1 - i) / 60.0f;
                    out.makeCurrentRenderingTarget();
                    ok = renderer.draw (step, j.w, j.h);
                }
                if (ok)
                {
                    std::vector<juce::PixelARGB> px ((size_t) (j.w * j.h));
                    out.readPixels (px.data(), { 0, 0, j.w, j.h }, juce::OpenGLFrameBuffer::RowOrder::fromBottomUp);   // (JUCE 8.0.17: the row order of the old readPixels)
                    image = juce::Image (juce::Image::ARGB, j.w, j.h, true);
                    juce::Image::BitmapData bits (image, juce::Image::BitmapData::writeOnly);
                    for (int y = 0; y < j.h; ++y)   // (OpenGL counts the lines from the bottom)
                        std::memcpy (bits.getLinePointer (y), px.data() + (size_t) ((j.h - 1 - y) * j.w), (size_t) j.w * sizeof (juce::PixelARGB));
                }
                else setError (renderer.getError());
                out.releaseAsRenderingTarget();
            }
            pictures.push_back (image);
        }
        for (auto& c : j.composites)
        {
            juce::Image image;
            if (ready)
            {
                comp.clearTrails();
                out.makeCurrentRenderingTarget();
                if (comp.draw (c, j.w, j.h))
                {
                    std::vector<juce::PixelARGB> px ((size_t) (j.w * j.h));
                    out.makeCurrentRenderingTarget();
                    out.readPixels (px.data(), { 0, 0, j.w, j.h }, juce::OpenGLFrameBuffer::RowOrder::fromBottomUp);   // (JUCE 8.0.17: the row order of the old readPixels)
                    image = juce::Image (juce::Image::ARGB, j.w, j.h, true);
                    juce::Image::BitmapData bits (image, juce::Image::BitmapData::writeOnly);
                    for (int y = 0; y < j.h; ++y)
                        std::memcpy (bits.getLinePointer (y), px.data() + (size_t) ((j.h - 1 - y) * j.w), (size_t) j.w * sizeof (juce::PixelARGB));
                }
                else setError (comp.getError());
                out.releaseAsRenderingTarget();
            }
            pictures.push_back (image);
        }
        out.release();
        juce::MessageManager::callAsync ([done = std::move (j.done), pictures] { if (done) done (pictures); });
    }
    void setError (const juce::String& e) { const juce::ScopedLock sl (lock); error = e; }

    VisualDirector& director;
    juce::OpenGLContext context;
    VisualCompositor comp;             // (OpenGL thread only)
    VisComposite frame;                // (OpenGL thread only)
    double lastDraw = 0.0;             // (OpenGL thread only)
    bool usable = false;               // (OpenGL thread only)
    std::atomic<int> drawn { 0 }, show { 0 }, compW { 1 }, compH { 1 };
    mutable juce::CriticalSection lock;
    juce::String error, paintedError;
    std::vector<std::unique_ptr<Job>> jobs;
    juce::Rectangle<int> tileA, tileO, tileB;
    std::function<void (juce::Image)> grabFn;
    juce::Image pendingText;
    bool textPending = false;
    int textSeen = -1;
    juce::uint32 idleSince = 0;
    bool cursorHidden = false;
};
