#pragma once
#include "VisualGenerative.h"
#include "VisualWorlds.h"

// The shaders of the Visual synth (GLSL 1.20, which every OpenGL 2.1 graphics card runs). Three steps make one picture:
//   1. a scene shader draws one layer (the common head bends the screen coordinates, the scene paints on them),
//   2. the mix shader puts the second layer on the first and lays the result over the fading picture of the frame before (the trails),
//   3. the finish shader adds glow, colour changes and the other finishing touches,
//   4. the filters that are on bend or break that finished picture (VisualFilters.h, VisualDestroy.h), at the very end of the chain.
namespace tk
{
namespace vis
{
inline const char* const kVertex = R"GLSL(#version 120
attribute vec2 pos;
varying vec2 vUv;
void main() { vUv = pos * 0.5 + 0.5; gl_Position = vec4 (pos, 0.0, 1.0); }
)GLSL";

inline const char* const kSceneHead = R"GLSL(#version 120
varying vec2 vUv;
uniform vec2 uRes;
uniform float uTime, uBeat, uBass, uMid, uTreble, uLevel;
uniform float uDetail, uWarp, uZoom, uAngle, uKaleido, uTile, uPixel, uTwist, uFisheye, uPunch, uHue;
uniform vec2 uDrift, uMirror;
uniform vec3 uPalA, uPalB, uPalC, uPalD;
uniform vec4 uKnob;   // the four settings of the scene itself, 0..1, 0.5 is the scene as it was made (0.3.260)
uniform sampler2D uAudio, uState;
uniform vec2 uStateRes;

// rows of the sound picture: 0 spectrum, 1 waveform, 2 left, 3 right, 8..63 earlier spectra (newest first)
float sound (float x, float row) { return texture2D (uAudio, vec2 (clamp (x, 0.0, 1.0) * (255.0 / 256.0) + 0.5 / 256.0, (row + 0.5) / 64.0)).r; }
float spec (float x)  { return sound (x, 0.0); }
float wave (float x)  { return sound (x, 1.0) * 2.0 - 1.0; }
float waveL (float x) { return sound (x, 2.0) * 2.0 - 1.0; }
float waveR (float x) { return sound (x, 3.0) * 2.0 - 1.0; }
float hist (float x, float age) { return sound (x, 8.0 + clamp (age, 0.0, 1.0) * 55.0); }
float hash (vec2 p) { return fract (sin (dot (p, vec2 (127.1, 311.7))) * 43758.5453); }
// a knob 0..1 to a value: lo at 0, mid at 0.5 (the scene as it was made), hi at 1
float kv (float k, float lo, float mid, float hi) { return k < 0.5 ? mix (lo, mid, k * 2.0) : mix (mid, hi, k * 2.0 - 1.0); }
vec3 hueTurn (vec3 c, float h)
{
    float a = h * 6.2831853;
    vec3 k = vec3 (0.57735);
    return c * cos (a) + cross (k, c) * sin (a) + k * dot (k, c) * (1.0 - cos (a));
}
vec3 pal (float t) { return clamp (hueTurn (clamp (uPalA + uPalB * cos (6.2831853 * (uPalC * t + uPalD)), 0.0, 1.0), uHue), 0.0, 1.0); }
vec2 turn (vec2 p, float a) { float s = sin (a), c = cos (a); return vec2 (c * p.x - s * p.y, s * p.x + c * p.y); }
float aspect() { return uRes.x / uRes.y; }
// 1 below lo, 0 above hi (smoothstep itself is only defined from low to high)
float down (float hi, float lo, float x) { return 1.0 - smoothstep (lo, hi, x); }
float vnoise (vec2 p)
{
    vec2 i = floor (p), f = fract (p);
    f = f * f * (3.0 - 2.0 * f);
    return mix (mix (hash (i), hash (i + vec2 (1.0, 0.0)), f.x), mix (hash (i + vec2 (0.0, 1.0)), hash (i + vec2 (1.0, 1.0)), f.x), f.y);
}
float fbm (vec2 p)
{
    float sum = 0.0, amp = 0.5;
    for (int i = 0; i < 5; ++i) { sum += amp * vnoise (p); p = vec2 (1.6 * p.x - 1.2 * p.y, 1.2 * p.x + 1.6 * p.y) + 3.7; amp *= 0.5; }
    return sum / 0.97;
}
// where on the state of an evolving scene a screen point lies (one height of it fills the height of the screen; it repeats sideways)
vec2 grid (vec2 p) { return vec2 (p.x * 0.28125 + 0.5, p.y * 0.5 + 0.5); }

// a line or point of light at distance d: a sharp core, a soft halo and a faint wide glow
float halo (float d, float w) { return exp (-d * d / (w * w)) + 0.28 * exp (-d / (w * 3.5)) + 0.05 * exp (-d / (w * 14.0)); }
// a field of small round stars, n per unit of height, that twinkle
float stars (vec2 p, float n, float slide)
{
    vec2 q = p * n + vec2 (slide * n, 0.0);
    vec2 id = floor (q);
    float h = hash (id);
    if (h < 0.93) return 0.0;
    vec2 f = fract (q) - 0.5 - (vec2 (hash (id + 2.7), hash (id + 8.1)) - 0.5) * 0.6;
    float size = 0.05 + 0.09 * hash (id + 4.4);
    return exp (-dot (f, f) / (size * size)) * (0.65 + 0.35 * sin (uTime * (1.0 + 3.0 * hash (id + 6.0)) + h * 90.0));
}
// the same, with a setting k of the scene: none at 0, as made at 0.5, many more and larger at 1
float starField (vec2 p, float n, float slide, float k)
{
    vec2 q = p * n + vec2 (slide * n, 0.0);
    vec2 id = floor (q);
    float h = hash (id);
    if (h < kv (k, 1.01, 0.93, 0.6)) return 0.0;
    vec2 f = fract (q) - 0.5 - (vec2 (hash (id + 2.7), hash (id + 8.1)) - 0.5) * 0.6;
    float size = (0.05 + 0.09 * hash (id + 4.4)) * kv (k, 1.0, 1.0, 1.5);
    return exp (-dot (f, f) / (size * size)) * (0.65 + 0.35 * sin (uTime * (1.0 + 3.0 * hash (id + 6.0)) + h * 90.0));
}

// the screen coordinates the scene paints on: y from -1 (bottom) to 1 (top), x by the shape of the screen
vec2 place (vec2 frag)
{
    if (uPixel > 0.001)
    {
        float block = 1.0 + uPixel * uPixel * uRes.y / 18.0;
        frag = (floor ((frag - uRes * 0.5) / block) + 0.5) * block + uRes * 0.5;
    }
    vec2 q = frag / uRes;
    q = vec2 (1.0) - abs (mod (q + uDrift, 2.0) - vec2 (1.0));
    if (uTile > 1.5) q = fract (q * uTile);
    vec2 p = (q * 2.0 - 1.0) * vec2 (aspect(), 1.0);
    if (uMirror.x > 0.5) p.x = abs (p.x) * 2.0 - aspect();
    if (uMirror.y > 0.5) p.y = abs (p.y) * 2.0 - 1.0;
    float r = min (length (p), 2.0);
    p *= 1.0 + uFisheye * (r * r * 0.4 - 0.5);
    p /= uZoom * (1.0 + uPunch * uBeat * 0.22);
    p = turn (p, uAngle + uTwist * 4.0 * exp (-length (p) * 1.3));
    if (uKaleido > 1.5)
    {
        float len = length (p), slice = 6.2831853 / uKaleido;
        float a = abs (mod (atan (p.y, p.x), slice) - slice * 0.5);
        p = len * vec2 (cos (a), sin (a));
    }
    if (uWarp > 0.001) p += uWarp * 0.22 * vec2 (sin (p.y * 3.1 + uTime), cos (p.x * 2.7 + uTime * 1.3));
    return p;
}
)GLSL";

inline const char* const kSceneTail = R"GLSL(
// bright parts roll off softly instead of clipping, and a breath of noise keeps dark gradients free of bands
void main()
{
    vec3 c = max (scene (place (gl_FragCoord.xy)), 0.0);
    c = mix (c, 0.78 + 0.22 * (1.0 - exp (-max (c - 0.78, 0.0) / 0.22)), step (0.78, c));
    float grain = fract (sin (dot (gl_FragCoord.xy, vec2 (12.9898, 78.233))) * 43758.5453) - 0.5;
    gl_FragColor = vec4 (clamp (c + grain / 255.0 * step (0.002, c), 0.0, 1.0), 1.0);
}
)GLSL";

// 0: Tunnel
inline const char* const kTunnel = R"GLSL(
vec3 scene (vec2 p)
{
    // the far end wanders a little, so the tunnel bends
    p += vec2 (sin (uTime * 0.23), cos (uTime * 0.31)) * kv (uKnob.x, 0.0, 0.14, 0.5) * exp (-length (p) * 1.2);
    float r = length (p) + 0.001, a = atan (p.y, p.x) / 6.2831853;
    float depth = 0.35 / r;
    float z = depth + uTime * 0.5;
    float n = floor (3.0 + uDetail * 13.0);
    float s = spec (abs (a * 2.0) * 0.7);
    float fog = exp (-depth * 0.55);
    // armour plates between the rings, each with a bevel that catches the light
    vec2 cell = vec2 (a * n + z * 0.15, z * 2.0);
    vec2 id = floor (cell), f = fract (cell) - 0.5;
    id.x = mod (id.x, n);
    float h = hash (id);
    float edge = 0.5 - max (abs (f.x), abs (f.y));
    float lamp = step (kv (uKnob.y, 1.01, 0.86, 0.35), h) * (0.35 + 1.5 * s);
    float bevel = smoothstep (0.0, 0.12, edge);
    vec3 base = pal (0.55 + floor (z * 2.0) * 0.012);
    float lit = 0.55 + 0.45 * dot (normalize (vec2 (cos (a * 6.2831853), sin (a * 6.2831853))), vec2 (-0.5, 0.86));
    vec3 c = base * (0.035 + 0.11 * h) * lit * bevel;
    c += pal (z * 0.1 + 0.15) * lamp * smoothstep (0.12, 0.2, edge) * (0.55 + 0.45 * sin (uTime * 2.0 + h * 30.0));
    // the glowing joints: the rings strong, the long seams thin
    float ring = 0.5 - abs (f.y), seam = 0.5 - abs (f.x);
    c += pal (z * 0.12 + s * 0.2) * (halo (ring, 0.018 + 0.03 * uBass) * (0.4 + 1.2 * s) + halo (seam, 0.012) * 0.35) * kv (uKnob.z, 0.0, 1.0, 3.0);
    c *= fog;
    // light at the far end
    c += pal (0.15 + uTime * 0.02) * (exp (-r * 9.0) * (0.55 + uBass * 0.9 + uBeat * 0.3) + exp (-r * 2.8) * 0.07) * kv (uKnob.w, 0.0, 1.0, 3.5);
    // dust flying past
    vec2 q = vec2 (a * 60.0, depth * 5.0 + uTime * 7.0);
    float dust = step (0.97, hash (floor (q))) * down (0.4, 0.0, abs (fract (q.x) - 0.5));
    c += pal (0.3) * dust * smoothstep (0.15, 0.9, r) * (0.1 + uTreble * 0.8) * fog;
    return c;
}
)GLSL";

// 1: Spectrum ring
inline const char* const kRing = R"GLSL(
vec3 scene (vec2 p)
{
    float r = length (p), a = atan (p.x, p.y) / 3.1415927;
    float n = floor (24.0 + uDetail * 104.0);
    float idx = floor (abs (a) * n), f = (idx + 0.5) / n;
    float v = spec (f * 0.85);
    float base = kv (uKnob.x, 0.12, 0.36, 0.62) + uBass * 0.1;
    float top = base + 0.02 + v * kv (uKnob.y, 0.15, 0.62, 1.2);
    float across = abs (fract (abs (a) * n) - 0.5);
    float k = clamp ((r - base) / max (top - base, 0.001), 0.0, 1.0);
    float width = (0.36 - 0.17 * k) * kv (uKnob.z, 0.25, 1.0, 1.35);
    float gap = down (width + 0.1, width - 0.06, across);
    float bar = smoothstep (base - 0.006, base, r) * down (top + 0.006, top, r) * gap;
    vec3 col = pal (f * 0.5 + uTime * 0.03);
    vec3 c = col * bar * (0.2 + 0.9 * k * k + v * 0.35);
    c += vec3 (1.0) * bar * exp (-across * across * 60.0) * 0.16;
    // a bright bead on the tip of every fibre, with a halo
    vec2 tip = vec2 (across / n * 3.1415927 * top, r - top - 0.008);
    float d = length (tip);
    c += mix (pal (f * 0.5 + 0.18), vec3 (1.0), 0.35) * halo (d, 0.008) * (0.25 + v);
    // soft rays thrown outward
    c += col * v * v * exp (-max (r - top, 0.0) * 4.0) * step (top, r) * 0.22;
    c += pal (0.7 + uTime * 0.02) * halo (abs (r - base + 0.012), 0.006) * (0.5 + uBeat * 0.6);
    c += pal (0.3) * halo (abs (r - base * (0.72 + 0.2 * wave (abs (a)))), 0.007) * 0.8;
    // the core and the air around it
    c += pal (0.12) * exp (-r * r * 38.0) * (0.12 + uBass * 0.8);
    c += pal (0.6) * (0.02 + uBass * 0.04) * exp (-r * 1.4);
    c += pal (0.2) * starField (p, 22.0, uTime * 0.01, uKnob.w) * (0.12 + uTreble * 0.5) * smoothstep (kv (uKnob.w, 0.6, 0.6, 0.15), 1.1, r) * kv (uKnob.w, 1.0, 1.0, 2.5);
    // two faint rings that run out on the beat
    c += pal (0.45) * halo (abs (r - base - (1.0 - uBeat) * 0.8), 0.004) * uBeat * 0.35;
    return c;
}
)GLSL";

// 2: Spectrum bars
inline const char* const kBars = R"GLSL(
vec3 scene (vec2 p)
{
    float x = p.x / aspect() * 0.5 + 0.5;
    x = 1.0 - abs (mod (x, 2.0) - 1.0);
    float y = p.y * 0.5 + 0.5;
    float n = floor (16.0 + uDetail * 80.0);
    float i = floor (x * n), f = (i + 0.5) / n;
    float v = spec (f * 0.9) * kv (uKnob.y, 0.25, 0.82, 1.4);
    float u = fract (x * n) - 0.5;
    float floorY = kv (uKnob.x, 0.0, 0.2, 0.55);
    float h = y - floorY;
    float mirror = step (h, 0.0);
    float hh = abs (h) * (1.0 + mirror * 1.6);
    float bw = kv (uKnob.z, 0.3, 1.0, 1.2);
    float inBar = down (0.41 * bw, 0.36 * bw, abs (u)) * down (v + 0.004, v, hh);
    vec3 col = pal (f * 0.3 + 0.05 + hh * 0.35);
    // a round glass column: dark flanks, a bright streak, lit from inside near the top
    float side = sqrt (max (0.0, 1.0 - u * u / 0.17));
    float rise = hh / max (v, 0.02);
    vec3 glassy = col * (0.16 + 0.75 * rise * rise) * (0.45 + 0.65 * side);
    glassy += vec3 (1.0) * exp (-(u + 0.2) * (u + 0.2) * 300.0) * 0.22;
    glassy += col * exp ((min (abs (u) / 0.38, 1.0) - 1.0) * 14.0) * 0.22;
    float ledge = step (0.12, fract (hh * 26.0));
    vec3 bars = glassy * inBar * (0.72 + 0.28 * ledge);
    // the cap and its halo
    float d = length (vec2 (max (abs (u) - 0.36, 0.0) / n * 2.0 * aspect(), (hh - v - 0.016) * 2.0));
    bars += mix (col, vec3 (1.0), 0.5) * halo (d, 0.006) * 0.8;
    bars += col * exp (-abs (hh - v) * 14.0) * exp (-u * u * 9.0) * v * 0.18;
    vec3 c = bars;
    if (h < 0.0)
    {
        // a wet floor: the mirror image ripples and fades, lines run toward the viewer
        float depth = -h;
        c = bars * (0.45 - depth * 1.9) * kv (uKnob.w, 0.0, 1.0, 1.8) * (0.85 + 0.15 * sin (y * 240.0 + sin (x * 30.0 + uTime * 2.0) * 2.0));
        c = max (c, 0.0);
        float z = 0.06 / (depth + 0.008);
        c += pal (0.6) * exp (-abs (fract (z + uTime * 0.6) - 0.5) * 26.0) * depth * (0.35 + uBass);
        c += col * v * exp (-depth * 12.0) * 0.1;
    }
    else
    {
        c += pal (0.65) * (0.015 + 0.05 * uBass) * exp (-h * 2.5);
        c += pal (f * 0.3 + 0.4) * v * v * exp (-h * 3.0) * 0.07;
    }
    c += pal (0.5) * halo (abs (h), 0.004) * (0.3 + uBass * 0.5);
    return c;
}
)GLSL";

// 3: Oscilloscope
inline const char* const kScope = R"GLSL(
vec3 scene (vec2 p)
{
    float x = p.x / aspect() * 0.5 + 0.5;
    x = 1.0 - abs (mod (x, 2.0) - 1.0);
    vec3 c = pal (0.62) * 0.025 * exp (-dot (p, p) * 0.5);
    float lines = floor (1.0 + uDetail * 5.0);
    for (int k = 0; k < 6; ++k)
    {
        if (float (k) >= lines) break;
        float fk = float (k) - (lines - 1.0) * 0.5;
        float amp = (0.55 - abs (fk) * 0.07) * (0.7 + uBass * 0.6) * kv (uKnob.x, 0.15, 1.0, 1.9);
        float gap = kv (uKnob.y, 0.04, 0.27, 0.5);
        float u = fract (x * 0.92 + float (k) * 0.017);
        vec3 col = pal (float (k) * 0.09 + x * 0.22 + uTime * 0.02);
        float w = 1.0 - abs (fk) * 0.17;
        // the phosphor remembers: earlier traces, dimmer and a little to the side
        float prevY = 0.0;
        for (int g = 3; g >= 0; --g)
        {
            float lag = float (g);
            float uu = fract (u - lag * 0.012);
            float y = fk * gap + wave (uu) * amp * (1.0 - lag * 0.1) + lag * 0.018 * sin (uTime + x * 6.0);
            float slope = (wave (uu + 0.004) - wave (uu - 0.004)) * amp / (0.016 * aspect());
            float d = abs (p.y - y) / sqrt (1.0 + slope * slope);
            if (g > 0) c += col * halo (d, 0.0045) * 0.16 * kv (uKnob.z, 0.0, 1.0, 3.5) / lag * w;
            else
            {
                c += (col * (halo (d, 0.0065) + 0.0016 / (d + 0.006)) + vec3 (1.0) * exp (-d * d * 90000.0) * 0.45) * w;
                prevY = y;
            }
        }
        // light falling from the trace toward the axis
        float axis = fk * gap;
        float between = step (min (axis, prevY), p.y) * step (p.y, max (axis, prevY));
        c += col * between * 0.05 * w * (0.4 + abs (p.y - axis) / max (abs (prevY - axis), 0.01));
    }
    vec2 g = abs (fract (p * 4.0) - 0.5);
    float grid = kv (uKnob.w, 0.0, 1.0, 6.0);
    c += pal (0.6) * smoothstep (kv (uKnob.w, 0.485, 0.485, 0.44), 0.5, max (g.x, g.y)) * 0.055 * grid * exp (-dot (p, p) * 0.45);
    vec2 tick = abs (fract (p * 20.0) - 0.5);
    c += pal (0.6) * (step (abs (p.y), 0.015) * smoothstep (0.4, 0.5, tick.x) + step (abs (p.x), 0.015) * smoothstep (0.4, 0.5, tick.y)) * 0.1 * grid;
    return c;
}
)GLSL";

// 4: Plasma
inline const char* const kPlasma = R"GLSL(
float plasmaField (vec2 p)
{
    float k = 1.3 + uDetail * 4.0, t = uTime;
    p += kv (uKnob.x, 0.0, 0.35, 1.3) * vec2 (sin (p.y * 1.7 + t * 0.4), cos (p.x * 1.4 - t * 0.33));
    float v = sin (p.x * k + t) + sin (p.y * k * 1.3 - t * 0.7) + sin ((p.x + p.y) * k * 0.7 + t * 0.5)
            + sin (length (p + 0.5 * vec2 (sin (t * 0.33), cos (t * 0.5))) * k * 1.7 - t * 1.2 - uBass * 3.0);
    return v * 0.25;
}
vec3 scene (vec2 p)
{
    float v = plasmaField (p);
    float e = 0.012;
    vec2 grad = vec2 (plasmaField (p + vec2 (e, 0.0)) - v, plasmaField (p + vec2 (0.0, e)) - v) / e;
    vec3 n = normalize (vec3 (-grad * kv (uKnob.y, 0.0, 0.42, 1.6), 1.0));
    vec3 l = normalize (vec3 (-0.5, 0.65, 0.55));
    float dif = max (dot (n, l), 0.0);
    float gloss = pow (max (dot (reflect (-l, n), vec3 (0.0, 0.0, 1.0)), 0.0), 28.0);
    float rim = pow (1.0 - n.z, 1.5);
    float s = spec (abs (v) * 0.8);
    vec3 base = pal (v * 0.45 + uTime * 0.03 + s * 0.15);
    vec3 c = base * (0.07 + dif * 0.62 + (v * 0.5 + 0.5) * 0.18) * (0.7 + s * 0.6);
    c += pal (v * 0.45 + 0.35 + uTime * 0.03) * rim * (0.25 + uBeat * 0.4);
    c += vec3 (gloss) * (0.5 + uTreble * 0.6) * kv (uKnob.z, 0.0, 1.0, 3.0);
    // fine lines of equal height, shining where the sound is
    float iso = abs (fract (v * 5.0 - uTime * 0.2) - 0.5);
    c += pal (v + 0.2) * exp (-iso * 24.0) * (0.04 + s * s * 0.6) * kv (uKnob.w, 0.0, 1.0, 5.0);
    return c * (0.7 + 0.3 * smoothstep (-0.7, 0.4, v));
}
)GLSL";

// 5: Star flight
inline const char* const kStars = R"GLSL(
vec3 scene (vec2 p)
{
    vec2 drift = vec2 (sin (uTime * 0.13), cos (uTime * 0.17)) * 0.2;
    vec2 q0 = p - drift;
    float r = length (q0);
    // a band of coloured gas far behind
    float gas = fbm (turn (q0, uTime * 0.015) * 1.4 + 3.0);
    float gas2 = fbm (turn (q0, -uTime * 0.01) * 2.8 + gas * 2.0);
    vec3 c = pal (0.62 + gas2 * 0.25) * smoothstep (0.42, 0.9, gas * 0.6 + gas2 * 0.55) * (0.14 + uMid * 0.18) * exp (-abs (q0.y * 0.8 + q0.x * 0.25) * 0.8) * kv (uKnob.x, 0.0, 1.0, 3.5);
    float layers = floor (3.0 + uDetail * 7.0);
    float stretch = (0.012 + 0.11 * uBass * uBass + 0.03 * uBeat) * kv (uKnob.z, 0.0, 1.0, 3.5);
    for (int i = 0; i < 10; ++i)
    {
        if (float (i) >= layers) break;
        float z = fract (float (i) / layers - uTime * 0.15);
        vec2 q = q0 * (z * 11.0 + 0.4) + float (i) * 17.31;
        vec2 id = floor (q), f = fract (q) - 0.5;
        float h = hash (id);
        if (h < kv (uKnob.y, 0.93, 0.52, 0.1)) continue;
        vec2 off = (vec2 (hash (id + 1.3), hash (id + 7.7)) - 0.5) * 0.5;
        vec2 d = f - off;
        // stars stretch into streaks away from the middle
        vec2 dir = q0 / max (r, 0.001);
        float along = dot (d, dir), side = dot (d, vec2 (-dir.y, dir.x));
        float len = 1.0 + stretch * 40.0 * (1.0 - z) * min (r, 1.0);
        float dd = length (vec2 (along / len, side));
        float s = spec (h * 0.7);
        float near = down (1.0, 0.65, z) * smoothstep (0.0, 0.12, z);
        vec3 col = mix (pal (h * 0.5 + 0.1 + uTime * 0.02), vec3 (1.0), 0.25 + 0.5 * step (0.9, h));
        float star = halo (dd, (0.018 + 0.03 * s) * kv (uKnob.w, 0.35, 1.0, 2.6)) * (0.4 + s * 1.2);
        // the brightest ones get a cross of light
        star += step (0.93, h) * exp (-min (abs (d.x), abs (d.y)) * 70.0) * exp (-dd * 9.0) * 0.5 * (1.0 + uTreble);
        c += col * star * near * down (0.5, 0.2, length (d));
    }
    c += pal (0.6) * uBass * 0.2 * exp (-r * 2.8) + pal (0.2) * exp (-r * 14.0) * (0.15 + uBeat * 0.4);
    return c;
}
)GLSL";

// 6: Neon horizon
inline const char* const kHorizon = R"GLSL(
vec3 scene (vec2 p)
{
    float hor = kv (uKnob.x, -0.55, -0.08, 0.3);
    vec3 c = vec3 (0.0);
    vec2 sunAt = vec2 (0.0, hor + 0.42);
    float rad = kv (uKnob.y, 0.0, 0.34, 0.62) + uBass * 0.07;
    if (p.y < hor)
    {
        float depth = hor - p.y, z = 0.24 / depth;
        float gx = p.x * z * (2.0 + uDetail * 4.0), gz = z * (1.5 + uDetail * 2.5) + uTime * kv (uKnob.z, 0.0, 1.6, 5.0);
        float lx = 0.5 - abs (fract (gx) - 0.5), lz = 0.5 - abs (fract (gz) - 0.5);
        float lines = halo (lx, 0.03 * (1.0 + z * 0.6)) + halo (lz, 0.035 * (1.0 + z * 0.8));
        c = pal (0.15 + depth * 0.3) * lines * clamp (depth * 2.2, 0.0, 1.0) * (0.4 + uBeat * 0.4 + uBass * 0.3);
        // the sun in the glossy ground
        float wob = sin (z * 9.0 + uTime * 2.0) * 0.035 * depth + (vnoise (vec2 (p.x * 8.0, z * 6.0 + uTime * 3.0)) - 0.5) * 0.05;
        float streak = exp (-abs (p.x + wob) * (5.0 + depth * 3.0)) * (0.55 + 0.45 * step (0.35, vnoise (vec2 (p.x * 6.0, p.y * 70.0 + uTime * 4.0))));
        c += pal (0.55) * streak * (0.28 + uLevel * 0.2) * exp (-depth * 1.4);
        c = mix (c, pal (0.45) * 0.17, exp (-depth * 9.0));
    }
    else
    {
        float up = p.y - hor;
        c = mix (pal (0.45) * 0.2, pal (0.7) * 0.035, smoothstep (0.0, 0.75, up));
        c += pal (0.9) * stars (p, 34.0, 0.0) * smoothstep (0.15, 0.7, up) * (0.3 + uTreble);
        vec2 sp = p - sunAt;
        float r = length (sp);
        float sun = down (rad, rad - 0.01, r);
        float band = sp.y > 0.06 ? 1.0 : smoothstep (-0.25, 0.25, sin (sp.y * 75.0 - uTime * 3.0) + sp.y * 5.0 + 0.5);
        vec3 sunCol = pal (0.5 + sp.y * 0.55) * (1.05 + sp.y * 0.7);
        c = mix (c, sunCol, sun * band);
        c += pal (0.5) * (exp (-max (r - rad, 0.0) * 7.0) * 0.28 + exp (-r * 1.8) * 0.12) * (1.0 - sun * band);
        // thin clouds crossing in front of it
        float cloud = smoothstep (0.5, 0.8, fbm (vec2 (p.x * 1.6 + uTime * 0.03, p.y * 11.0)));
        c = mix (c, pal (0.65) * 0.09 + pal (0.5) * exp (-r * 2.5) * 0.25, cloud * smoothstep (0.5, 0.05, up) * 0.75);
        // three ranges of mountains made of the spectrum, hazier the farther
        float mx = clamp (abs (p.x) / aspect(), 0.0, 1.0);
        for (int k = 2; k >= 0; --k)
        {
            float fk = float (k);
            float jag = (vnoise (vec2 (p.x * (7.0 - fk * 1.6) + fk * 13.0, fk)) - 0.5) * 0.07 + (vnoise (vec2 (p.x * 22.0, fk + 4.0)) - 0.5) * 0.018;
            float ridge = hor + 0.012 + fk * 0.035 + spec (mx * 0.8 + fk * 0.04) * (0.46 - fk * 0.1) * kv (uKnob.w, 0.0, 1.0, 2.2) * (0.2 + mx) + jag * smoothstep (0.05, 0.4, mx);
            vec3 body = mix (pal (0.65) * 0.025, pal (0.45) * 0.16, fk * 0.4 + exp (-up * 14.0) * 0.3);
            if (p.y < ridge) c = body;
            c += pal (0.8 - fk * 0.1) * halo (abs (p.y - ridge), 0.004) * (0.75 - fk * 0.28);
        }
    }
    c += pal (0.3) * (exp (-abs (p.y - hor) * 60.0) * 0.55 + exp (-abs (p.y - hor) * 10.0) * 0.12) * (1.0 + uBeat * 0.3);
    return c;
}
)GLSL";

// 7: Fractal (a Julia set that turns with the music)
inline const char* const kFractal = R"GLSL(
vec3 scene (vec2 p)
{
    vec2 z = p * 1.25;
    float t = uTime * kv (uKnob.y, 0.0, 0.14, 0.7) + 2.1;
    vec2 k = kv (uKnob.x, 0.64, 0.7885, 0.86) * vec2 (cos (t + uBass * 0.35), sin (t + uMid * 0.2));
    float n = floor (24.0 + uDetail * 72.0), it = 0.0;
    vec2 dz = vec2 (1.0, 0.0);
    float trap = 9.0;
    for (int i = 0; i < 96; ++i)
    {
        if (float (i) >= n) break;
        dz = 2.0 * vec2 (z.x * dz.x - z.y * dz.y, z.x * dz.y + z.y * dz.x);
        z = vec2 (z.x * z.x - z.y * z.y, 2.0 * z.x * z.y) + k;
        trap = min (trap, abs (length (z) - 0.7));
        if (dot (z, z) > 64.0) break;
        it += 1.0;
    }
    float inside = step (n - 0.5, it);
    float r2 = max (dot (z, z), 4.0);
    float m = clamp ((it - log2 (max (1.0, log2 (r2)))) / n * 2.2, 0.0, 1.0);
    float dist = 0.5 * sqrt (r2) * log (r2) / max (length (dz), 0.0001);
    float s = spec (m * 0.7);
    // the slope of the outside, for light from the upper left
    vec2 u = vec2 (z.x * dz.x + z.y * dz.y, z.y * dz.x - z.x * dz.y) / max (dot (dz, dz), 0.0001);
    u = normalize (u + vec2 (0.00001));
    float lit = clamp ((dot (u, vec2 (-0.55, 0.83)) + 1.4) / 2.4, 0.0, 1.0);
    vec3 base = pal (m * kv (uKnob.w, 0.15, 1.1, 4.5) + uTime * 0.04);
    vec3 c = base * pow (m, 0.5) * (0.12 + lit * lit * 1.05) * (0.7 + s * 1.1);
    // a crisp luminous coast with a halo around it
    c += pal (0.2 + m * 0.4) * (exp (-dist * 260.0) * 0.8 + exp (-dist * 22.0) * 0.12) * (0.85 + uTreble * 0.5) * kv (uKnob.z, 0.0, 1.0, 3.0);
    c *= 1.0 - inside;
    // inside: dark glass with veins
    c += inside * (pal (0.7) * 0.035 + pal (0.35 + trap) * exp (-trap * 16.0) * (0.28 + uBass * 0.5 + uBeat * 0.15));
    c += pal (0.65) * 0.025 * exp (-dot (p, p) * 0.4);
    c += pal (0.9) * stars (p, 28.0, uTime * 0.008) * (0.1 + uTreble * 0.4) * smoothstep (0.03, 0.3, dist);
    return c;
}
)GLSL";

// 8: Liquid orbs
inline const char* const kOrbs = R"GLSL(
vec3 orbBack (vec2 p)
{
    float a = fbm (p * 1.3 + vec2 (uTime * 0.04, 0.0));
    vec3 c = pal (0.62 + a * 0.2) * (0.015 + 0.08 * a * a) * (1.0 + uBass);
    c += pal (0.2) * stars (p, 11.0, uTime * 0.015) * (0.2 + uTreble * 0.6);
    return c;
}
vec3 scene (vec2 p)
{
    float n = floor (4.0 + uDetail * 10.0), field = 0.0;
    vec3 colour = vec3 (0.0);
    vec2 grad = vec2 (0.0);
    for (int i = 0; i < 14; ++i)
    {
        float k = float (i);
        if (k >= n) break;
        float s = spec (k / n * 0.65 + 0.02);
        float tt = uTime * kv (uKnob.z, 0.0, 1.0, 3.0);
        vec2 at = vec2 (sin (tt * (0.31 + 0.07 * k) + k * 2.4) * (0.35 + 0.1 * mod (k, 5.0)) * aspect() * 0.75,
                        cos (tt * (0.27 + 0.05 * k) + k * 1.7) * 0.66) * kv (uKnob.y, 0.15, 1.0, 1.5);
        float rad = (0.06 + s * 0.16) * kv (uKnob.x, 0.4, 1.0, 2.0);
        vec2 d = p - at;
        float q = dot (d, d) + 0.0015;
        float f = rad * rad / q;
        field += f;
        grad += -2.0 * d * f / q;
        colour += pal (k / n * 0.7) * f;
    }
    colour /= max (field, 0.001);
    float body = smoothstep (0.93, 1.07, field);
    // treat the field as a dome of glass
    float height = sqrt (clamp (1.0 - 1.0 / max (field, 1.0), 0.0, 1.0));
    vec2 slope = grad / max (length (grad), 0.0001);
    vec3 n3 = normalize (vec3 (-slope * (1.0 - height), height * 0.9 + 0.08));
    vec3 l = normalize (vec3 (-0.5, 0.65, 0.55));
    float dif = max (dot (n3, l), 0.0);
    float gloss = pow (max (dot (reflect (-l, n3), vec3 (0.0, 0.0, 1.0)), 0.0), 40.0);
    float fres = pow (1.0 - n3.z, 2.0);
    vec3 inside = orbBack (p - n3.xy * 0.35) * 1.6 + colour * (0.1 + 0.55 * dif + 0.35 * pow (max (dot (n3, -l), 0.0), 2.0));
    inside += (mix (colour, vec3 (1.0), 0.4) * fres * (0.75 + uBeat * 0.5) + vec3 (gloss) * 0.85) * kv (uKnob.w, 0.0, 1.0, 2.5);
    vec3 outside = orbBack (p) + colour * (min (field, 1.0) * min (field, 1.0) * 0.28);
    return mix (outside, inside, body);
}
)GLSL";

// 9: Hex pulse
inline const char* const kHex = R"GLSL(
vec3 scene (vec2 p)
{
    float k = 3.0 + uDetail * 9.0;
    // seen at a slant, as a floor that tilts away
    p /= 1.0 + kv (uKnob.x, 0.0, 0.16, 0.6) * p.y;
    vec2 q = p * k, cell = vec2 (1.0, 1.7320508);
    vec2 a = mod (q, cell) - cell * 0.5, b = mod (q - cell * 0.5, cell) - cell * 0.5;
    vec2 g = dot (a, a) < dot (b, b) ? a : b;
    vec2 id = floor ((q - g) * 4.0 + 0.5) / 4.0;
    float edgeDist = max (abs (g.x), dot (abs (g), vec2 (0.5, 0.8660254)));
    float rad = length (id) / k;
    float v = spec (clamp (rad * 0.5 + hash (id) * 0.1, 0.0, 1.0) * 0.85);
    float front = 0.5 + 0.5 * sin (rad * 9.0 - uTime * kv (uKnob.y, 0.0, 3.0, 10.0));
    float on = smoothstep (0.2, 0.85, v * (0.55 + 0.65 * front));
    // which of the six sides we are nearest, for the bevel
    float ang = floor (atan (g.y, g.x) / 1.0471976 + 0.5) * 1.0471976;
    vec2 face = vec2 (cos (ang), sin (ang));
    float bevel = smoothstep (0.30, 0.44, edgeDist);
    float lit = dot (face, vec2 (-0.5, 0.866));
    float tile = down (0.47, 0.445, edgeDist);
    vec3 col = pal (rad * 0.35 + hash (id) * 0.08 + uTime * 0.03);
    vec3 c = col * tile * (0.05 + 0.035 * hash (id + 4.0));
    c += col * tile * bevel * max (lit, 0.0) * (0.2 + on * 0.6);
    c *= 1.0 - tile * bevel * max (-lit, 0.0) * 0.7;
    c += col * tile * (1.0 - bevel) * on * (0.35 + v) * (1.25 - edgeDist * 1.6);
    c += mix (col, vec3 (1.0), 0.4) * on * v * exp (-dot (g, g) * 22.0) * 0.5 * tile;
    // the gaps leak light
    float gapGlow = exp (-abs (edgeDist - 0.485) * 38.0);
    c += col * gapGlow * (0.08 + on * 0.55 + uBeat * 0.2) * kv (uKnob.z, 0.0, 1.0, 3.0);
    c += pal (0.15) * exp (-abs (rad - fract (uTime * 0.45) * 2.2) * 7.0) * 0.2 * tile * (0.3 + uBass) * kv (uKnob.w, 0.0, 1.0, 4.0);
    return c * (1.0 - 0.25 * smoothstep (0.7, 2.0, length (p)));
}
)GLSL";

// 10: Vortex
inline const char* const kVortex = R"GLSL(
vec3 scene (vec2 p)
{
    float r = length (p) + 0.001, a = atan (p.y, p.x);
    float arms = floor (2.0 + uDetail * 8.0);
    float s = spec (clamp (r * 0.55, 0.0, 1.0) * 0.8);
    float lr = log (r);
    float gas = fbm (vec2 (cos (a + lr * 2.0 - uTime * 0.6), sin (a + lr * 2.0 - uTime * 0.6)) * 2.2 + lr * 1.5);
    vec3 c = vec3 (0.0);
    // three layers of ribbons, each farther one dimmer and turning slower
    for (int k = 2; k >= 0; --k)
    {
        float fk = float (k);
        float phase = a * arms + lr * (kv (uKnob.x, 0.0, 6.0, 16.0) + uBass * 2.0 - fk * 1.2) - uTime * (2.0 - fk * 0.45) * kv (uKnob.y, 0.0, 1.0, 3.0) + fk * 2.1 + (gas - 0.5) * (1.2 + fk);
        float sn = sin (phase);
        float ribbon = pow (0.5 + 0.5 * sn, 4.0);
        float edge = pow (0.5 + 0.5 * sin (phase + 0.55), 30.0);
        float shade = 0.55 + 0.45 * cos (phase);
        vec3 col = pal (r * 0.3 - uTime * 0.05 + fk * 0.1);
        float w = 1.0 / (1.0 + fk * 1.1);
        c = c * (1.0 - ribbon * 0.45 * w) + col * ribbon * shade * (0.14 + s * 1.0) * w;
        c += mix (col, vec3 (1.0), 0.3) * edge * (0.08 + s * 0.45) * w;
    }
    c *= smoothstep (0.02, 0.3, r) * (0.55 + gas * 0.9);
    c += pal (0.15) * (exp (-r * 11.0) * (0.55 + uBass) + exp (-r * 3.0) * 0.1) * kv (uKnob.z, 0.0, 1.0, 3.0);
    c += pal (0.3) * exp (-abs (r - 0.13 - uBass * 0.05) * 45.0) * (0.25 + uBeat * 0.5);
    vec2 sp = vec2 ((a + lr * 3.0 - uTime * 0.7) * 14.0, lr * 14.0 + uTime * 3.0);
    c += pal (0.4) * step (kv (uKnob.w, 1.01, 0.975, 0.8), hash (floor (sp))) * down (0.45, 0.05, length (fract (sp) - 0.5)) * (0.25 + uTreble) * smoothstep (0.1, 0.5, r) * kv (uKnob.w, 1.0, 1.0, 2.0);
    return c * exp (-max (r - 1.2, 0.0) * 1.2);
}
)GLSL";

// 11: Lissajous figures (left against a slightly later right, so that a mono signal draws figures too)
inline const char* const kLissajous = R"GLSL(
vec3 scene (vec2 p)
{
    float n = floor (40.0 + uDetail * 80.0);
    float size = kv (uKnob.x, 0.25, 0.72, 1.3) + uBass * 0.25;
    vec2 q = turn (p, -uTime * kv (uKnob.y, 0.0, 0.2, 1.0));
    vec2 before = vec2 (0.0), beforeB = vec2 (0.0);
    vec3 c = pal (0.65) * 0.02 * exp (-dot (p, p) * 0.6);
    for (int i = 0; i <= 120; ++i)
    {
        float k = float (i);
        if (k > n) break;
        float f = k / n;
        vec2 raw = vec2 (waveL (f * 0.8), waveR (f * 0.8 + 0.13));
        vec2 at = raw * size;
        vec2 atB = turn (raw, 0.09 + 0.05 * sin (uTime * 0.7)) * size * 0.9;
        if (i > 0)
        {
            vec2 pa = q - before, ba = at - before;
            float h = clamp (dot (pa, ba) / max (dot (ba, ba), 0.00001), 0.0, 1.0);
            float d = length (pa - ba * h);
            vec2 pb = q - beforeB, bb = atB - beforeB;
            float hb = clamp (dot (pb, bb) / max (dot (bb, bb), 0.00001), 0.0, 1.0);
            float db = length (pb - bb * hb);
            float thick = 0.6 + 0.6 * sin (f * 9.0 + uTime * 2.0) * 0.5 + uBeat * 0.3;
            vec3 col = pal (f * 0.45 + uTime * 0.05);
            c += col * (exp (-d * d / (0.00005 * thick)) * 0.55 + 0.0004 / (d + 0.005));
            c += vec3 (1.0) * exp (-d * d * 80000.0) * 0.16;
            c += pal (f * 0.45 + 0.3 + uTime * 0.05) * exp (-db * kv (uKnob.z, 150.0, 150.0, 45.0)) * 0.12 * kv (uKnob.z, 0.0, 1.0, 6.0);
        }
        before = at;
        beforeB = atB;
    }
    float r = length (p), a = atan (p.y, p.x);
    float bin = floor (a / 6.2831853 * 90.0);
    float s = spec (abs (bin) / 45.0 * 0.8);
    float tick = down (0.3, 0.15, abs (fract (a / 6.2831853 * 90.0) - 0.5)) * step (0.93, r) * step (r, 0.945 + s * 0.12);
    c += pal (0.55) * (halo (abs (r - 0.92), 0.004) * (0.18 + uBeat * 0.35) + tick * (0.15 + s * 0.8)) * kv (uKnob.w, 0.0, 1.0, 3.0);
    c += pal (0.9) * stars (p, 20.0, uTime * 0.01) * (0.08 + uTreble * 0.35) * smoothstep (1.0, 1.4, r);
    return c;
}
)GLSL";

// 12: Mountains made of the sound of the last seconds
inline const char* const kMountains = R"GLSL(
vec3 scene (vec2 p)
{
    vec3 c = vec3 (0.0);
    float rows = floor (14.0 + uDetail * 30.0);
    float covered = 0.0;
    vec2 moonAt = vec2 (aspect() * 0.45, 0.66);
    vec3 haze = pal (0.55) * (0.07 + uBass * 0.06);
    for (int i = 0; i < 44; ++i)
    {
        float k = float (i);
        if (k >= rows || covered > 0.5) break;
        float f = k / rows;
        float near = 1.0 / (1.0 + f * 1.5);
        float x = p.x / (aspect() * near * 1.2) * 0.5 + 0.5;
        if (x < 0.0 || x > 1.0) continue;
        float side = abs (x - 0.5) * 2.0;
        float h = hist (side * 0.8, f) * kv (uKnob.x, 0.08, 0.72, 1.3) * near * down (1.0, 0.75, side);
        h += (vnoise (vec2 (x * 38.0, k * 7.3)) - 0.5) * 0.025 * near * down (1.0, 0.7, side);
        float y = -0.86 + (1.0 - near) * 1.85 + h;
        float fade = down (1.0, 0.85, side);
        float d = abs (p.y - y);
        vec3 col = pal (f * 0.45 + h * 0.4 + uTime * 0.02);
        c += col * halo (d, 0.0028) * fade * (1.0 - f * 0.65) * kv (uKnob.w, 0.0, 1.0, 3.0);
        if (p.y < y)
        {
            // the face of the ridge: snow light near the crest, mist in the valley behind
            float below = y - p.y;
            vec3 face = col * (exp (-below * 22.0) * 0.2 * (1.0 - f * 0.5) + 0.012);
            face += col * smoothstep (0.6, 0.9, vnoise (vec2 (x * 60.0 + below * 40.0, below * 25.0 + k))) * exp (-below * 14.0) * 0.07;
            face = mix (face, haze, clamp (f * 0.65 + below * 0.5 * f, 0.0, 0.8));
            c += face * fade + haze * (1.0 - fade);
            covered = 1.0;
        }
    }
    if (covered < 0.5)
    {
        float up = clamp (p.y * 0.8, 0.0, 1.0);
        c += mix (haze, pal (0.65) * 0.02, up);
        float md = length (p - moonAt);
        float mr = 0.15 * kv (uKnob.y, 0.05, 1.0, 2.2);
        float disc = down (mr, mr * 0.947, md);
        float crater = fbm ((p - moonAt) * 22.0 / max (mr / 0.15, 0.05) + 5.0);
        c += mix (pal (0.8), vec3 (1.0), 0.35) * disc * (0.35 + crater * 0.55) * (1.0 + uBeat * 0.2);
        c += pal (0.8) * (exp (-max (md - mr, 0.0) * 9.0) * 0.22 + exp (-md * 2.2) * 0.09) * (1.0 - disc) * (1.0 + uBeat * 0.4);
        c += pal (0.9) * stars (p, 26.0, 0.0) * (0.2 + uTreble) * smoothstep (0.1, 0.6, p.y) * (1.0 - disc);
        float aur = fbm (vec2 (p.x * 1.4 + uTime * 0.05, p.y * 0.6));
        c += pal (0.35) * exp (-abs (p.y - 0.45 - (aur - 0.5) * 0.7) * 6.0) * (0.04 + uMid * 0.14) * kv (uKnob.z, 0.0, 1.0, 5.0);
    }
    return c;
}
)GLSL";

// 43: Camera: the live picture of the webcam (0.3.234). uCamOn: 1 a picture, 0 the camera is off (a sign says so), -1 left black (video export)
inline const char* const kCamera = R"GLSL(
uniform sampler2D uCam;
uniform float uCamOn, uCamAspect, uCamStyle, uCamMirror;
float luma (vec2 uv) { return dot (texture2D (uCam, uv).rgb, vec3 (0.299, 0.587, 0.114)); }
vec3 scene (vec2 p)
{
    if (uCamOn < -0.5) return vec3 (0.0);
    if (uCamOn < 0.5)
    {
        // a drawing of a camera
        vec2 q = abs (p) - vec2 (0.34, 0.22);
        float body = abs (length (max (q, 0.0)) + min (max (q.x, q.y), 0.0) - 0.05) - 0.012;
        float lens = abs (length (p) - 0.12) - 0.012;
        float line = down (0.012, 0.0, min (body, lens));
        float dash = down (0.012, 0.0, abs (p.y - p.x * 0.7) - 0.01) * step (abs (p.x), 0.46);
        return vec3 (0.03, 0.04, 0.05) + vec3 (0.45, 0.5, 0.55) * max (line, dash) * (0.75 + 0.25 * sin (uTime * 2.0));
    }
    // fill the screen with the camera, keeping its shape
    vec2 uv = p / vec2 (aspect(), 1.0) * 0.5 + 0.5;
    float k = aspect() / uCamAspect;
    if (k > 1.0) uv.y = (uv.y - 0.5) / k + 0.5; else uv.x = (uv.x - 0.5) * k + 0.5;
    uv = 1.0 - abs (mod (uv, 2.0) - 1.0);
    if (uCamMirror > 0.5) uv.x = 1.0 - uv.x;
    uv.x += wave (uv.y) * (max (uDetail - 0.5, 0.0) * 0.09 + kv (uKnob.w, 0.0, 0.0, 0.12));          // Detail above the middle: the sound bends the lines
    float split = uBass * 0.004 * kv (uKnob.x, 0.0, 1.0, 8.0);
    vec3 col = vec3 (texture2D (uCam, uv + vec2 (split, 0.0)).r, texture2D (uCam, uv).g, texture2D (uCam, uv - vec2 (split, 0.0)).b);
    float l = dot (col, vec3 (0.299, 0.587, 0.114));
    vec2 px = vec2 (1.6 / 640.0, 1.6 / (640.0 / uCamAspect));
    float gx = luma (uv + vec2 (px.x, 0.0)) - luma (uv - vec2 (px.x, 0.0));
    float gy = luma (uv + vec2 (0.0, px.y)) - luma (uv - vec2 (0.0, px.y));
    float edge = clamp (length (vec2 (gx, gy)) * 4.0, 0.0, 1.0);
    vec3 c = col;
    if (uCamStyle > 4.5)
    {
        c = mix (vec3 (0.0, 0.0, 0.05), vec3 (0.15, 0.0, 0.55), smoothstep (0.0, 0.25, l));
        c = mix (c, vec3 (0.9, 0.05, 0.2), smoothstep (0.25, 0.5, l));
        c = mix (c, vec3 (1.0, 0.7, 0.0), smoothstep (0.5, 0.75, l));
        c = mix (c, vec3 (1.0, 1.0, 0.85), smoothstep (0.75, 1.0, l));
    }
    else if (uCamStyle > 3.5) c = pal (0.55 + uv.y * 0.35 + uTime * 0.02) * smoothstep (0.36, 0.52, l) * (0.8 + uBeat * 0.4) + vec3 (edge * 0.5);
    else if (uCamStyle > 2.5) c = pal (uv.y * 0.6 + uTime * 0.05) * edge * (1.7 + uBeat * 0.8);
    else if (uCamStyle > 1.5) c = vec3 (smoothstep (0.03, 0.97, l));
    else if (uCamStyle > 0.5) c = pal (l * 0.85 + uTime * 0.02) * (0.08 + l * 1.15) + vec3 (edge * 0.15);
    c += vec3 (edge) * kv (uKnob.y, 0.0, 0.0, 1.2);
    c = max ((c - 0.5) * kv (uKnob.z, 0.4, 1.0, 2.2) + 0.5, 0.0);
    return c * (0.92 + uLevel * 0.2);
}
)GLSL";

inline const char* sceneSource (int scene)
{
    static const char* const s[] = { kTunnel, kRing, kBars, kScope, kPlasma, kStars, kHorizon, kFractal, kOrbs, kHex, kVortex, kLissajous, kMountains,
                                     kBulb, kTemple, kCity, kCave, kMetal, kGalaxy, kInk, kCoral, kWaves, kSmoke,
                                     kKaleido, kRidges, kFireworks, kAurora, kOcean, kBlob, kTruchet, kCells, kLightning, kBonfire,
                                     kRadar, kGyro, kMoire, kMandala, kNebula, kWireTerrain, kBubbles, kCircuit, kHelix, kSpectrogram, kCamera };
    return s[scene >= 0 && scene < (int) (sizeof (s) / sizeof (s[0])) ? scene : 0];
}

inline const char* const kMixShader = R"GLSL(#version 120
varying vec2 vUv;
uniform sampler2D uA, uB, uC, uPrev;
uniform vec2 uRes;
uniform float uHasB, uMix, uBlend, uMask, uHasC, uMix3, uBlend3, uMask3, uDecay, uEchoZoom, uEchoTurn, uEchoHue, uFade;
uniform float uClock, uBeat;
vec3 hueTurn (vec3 c, float h)
{
    float a = h * 6.2831853;
    vec3 k = vec3 (0.57735);
    return c * cos (a) + cross (k, c) * sin (a) + k * dot (k, c) * (1.0 - cos (a));
}
float lumOf (vec3 c) { return dot (c, vec3 (0.2126, 0.7152, 0.0722)); }
float topOf (vec3 c) { return max (c.r, max (c.g, c.b)); }
// the colour of c with the light l (its hue stays, also when it would go past white)
vec3 withLight (vec3 c, float l)
{
    c += l - lumOf (c);
    float y = lumOf (c), lo = min (c.r, min (c.g, c.b)), hi = topOf (c);
    if (lo < 0.0) c = y + (c - y) * y / max (y - lo, 0.0001);
    if (hi > 1.0) c = y + (c - y) * (1.0 - y) / max (hi - y, 0.0001);
    return c;
}
vec3 crossBits (vec3 a, vec3 b)
{
    vec3 r = vec3 (0.0);
    float w = 0.5;
    for (int i = 0; i < 5; ++i)
    {
        vec3 x = step (vec3 (w), a), y = step (vec3 (w), b);
        a -= x * w; b -= y * w;
        r += abs (x - y) * w;
        w *= 0.5;
    }
    return r;
}
// the ways that look at one point of both pictures (TK_VIS_BLENDS 0..19)
vec3 blend (vec3 a, vec3 b, float m, float how)
{
    vec3 r;
    if (how < 0.5)      r = mix (a, b, m);
    else if (how < 1.5) r = a + b * m * 1.5;
    else if (how < 2.5) r = mix (a, a * b * 2.0, m);
    else if (how < 3.5) r = mix (a, abs (a - b), m);
    else if (how < 4.5) r = mix (a, 1.0 - (1.0 - a) * (1.0 - b), min (m * 1.5, 1.0));
    else if (how < 5.5) r = mix (a, mix (2.0 * a * b, 1.0 - 2.0 * (1.0 - a) * (1.0 - b), step (vec3 (0.5), a)), m);
    else if (how < 6.5) r = mix (a, (1.0 - 2.0 * b) * a * a + 2.0 * b * a + b * 0.12, m);
    else if (how < 7.5) r = mix (a, a / max (1.0 - b * 0.96, 0.04), m);
    else if (how < 8.5) r = mix (a, 1.0 - (1.0 - a) / (0.35 + 0.65 * b), m);
    else if (how < 9.5) r = mix (a, max (a, b), m);
    else if (how < 10.5) r = mix (a, min (a, b), m);
    else if (how < 11.5) r = mix (a, a + b - 2.0 * a * b, m);
    else if (how < 12.5) r = a - b * m;
    else if (how < 13.5) r = mix (a, 0.5 - 0.5 * cos (3.1415927 * (a + b)), m);
    else if (how < 14.5) r = mix (a, withLight (b, lumOf (a)), m * smoothstep (0.03, 0.22, topOf (b)));
    else if (how < 15.5)
    {
        vec3 colour = mix (vec3 (1.0), a / max (topOf (a), 0.001), smoothstep (0.0, 0.15, topOf (a)));
        r = mix (a, colour * topOf (b) * 1.1, m);
    }
    else if (how < 16.5) r = hueTurn (a, topOf (b) * m);
    else if (how < 17.5) r = mix (a, 1.0 - a, smoothstep (0.12, 0.5, topOf (b)) * m);
    else if (how < 18.5) r = mix (a, vec3 (topOf (a), (topOf (a) + topOf (b)) * 0.4, topOf (b)), m);
    else                r = mix (a, crossBits (a, b), m);
    return clamp (r, 0.0, 1.0);
}
// a place outside the picture is the picture mirrored at its edge
vec2 inside (vec2 uv) { return 1.0 - abs (1.0 - mod (uv, 2.0)); }
float hash (vec2 p) { return fract (sin (dot (p, vec2 (127.1, 311.7))) * 43758.5453); }
float noise (vec2 p)
{
    vec2 i = floor (p), f = fract (p);
    f = f * f * (3.0 - 2.0 * f);
    return mix (mix (hash (i), hash (i + vec2 (1.0, 0.0)), f.x), mix (hash (i + vec2 (0.0, 1.0)), hash (i + vec2 (1.0, 1.0)), f.x), f.y);
}
float fbm (vec2 p) { return noise (p) * 0.55 + noise (p * 2.13 + 7.3) * 0.3 + noise (p * 4.41 + 19.1) * 0.15; }
vec2 turned (vec2 p, float a) { float s = sin (a), c = cos (a); return vec2 (c * p.x - s * p.y, s * p.x + c * p.y); }
// where a layer is seen (TK_VIS_MASKS): 1 there, 0 not
float where (float mask, vec3 under, vec2 uv)
{
    if (mask < 0.5) return 1.0;
    vec2 d = (uv - 0.5) * vec2 (uRes.x / uRes.y, 1.0);
    if (mask < 1.5) return 1.0 - smoothstep (0.22, 0.46, length (d));
    if (mask < 2.5) return smoothstep (0.22, 0.46, length (d));
    if (mask < 3.5) return smoothstep (0.4, 0.6, uv.x);
    if (mask < 4.5) return smoothstep (-0.25, 0.25, sin (uv.y * 31.4159265));
    float lum = dot (under, vec3 (0.2126, 0.7152, 0.0722));
    if (mask < 5.5) return 1.0 - smoothstep (0.08, 0.35, lum);
    return smoothstep (0.15, 0.45, lum);
}
vec3 sceneA (vec2 uv) { return texture2D (uA, uv).rgb; }
)GLSL";

// One layer on what is under it, as a function of the place (so that a layer can bend what is under it, also when that is made of two scenes).
// The text is put in the shader twice: NAME withB over UNDER sceneA with TOP uB, and withC over withB with uC. (GLSL 1.20 knows no function as an argument.)
// The clock goes round in 600 seconds: everything that moves by it makes a whole number of turns in that time.
inline const char* const kMixLayer = R"GLSL(
vec3 NAME (vec2 uv, float mixed, float how, float mask)
{
    vec3 a = UNDER (uv), b = texture2D (TOP, uv).rgb;
    float m = mixed * where (mask, a, uv);
    if (how < 19.5) return blend (a, b, m, how);
    vec2 shape = vec2 (uRes.x / uRes.y, 1.0);
    if (how < 24.5)
    {
        // the slope of the light of the layer
        vec2 e = vec2 (0.0045) / shape;
        vec2 g = vec2 (lumOf (texture2D (TOP, uv + vec2 (e.x, 0.0)).rgb) - lumOf (texture2D (TOP, uv - vec2 (e.x, 0.0)).rgb),
                       lumOf (texture2D (TOP, uv + vec2 (0.0, e.y)).rgb) - lumOf (texture2D (TOP, uv - vec2 (0.0, e.y)).rgb));
        float steep = length (g);
        if (how < 20.5)   // push: every colour of the layer pushes another way
            return UNDER (inside (uv + ((b.rg - b.gb) * 0.16 + g * 0.12) * m));
        if (how < 21.5)   // glass: refraction with a little colour at the edges, and a glint
        {
            vec2 off = -g * 0.3 * m;
            vec3 c = vec3 (UNDER (inside (uv + off * 0.8)).r, UNDER (inside (uv + off)).g, UNDER (inside (uv + off * 1.2)).b);
            vec3 n = normalize (vec3 (-g * 5.0, 1.0));
            float glint = pow (max (dot (n, vec3 (-0.42, 0.55, 0.722)), 0.0), 22.0) * smoothstep (0.02, 0.12, steep);
            return clamp (c * (1.0 - 0.45 * m * (1.0 - n.z)) + (0.5 + 0.5 * b) * glint * 0.9 * m, 0.0, 1.0);
        }
        if (how < 22.5)   // relief: lit from the top left
        {
            float lit = dot (g, vec2 (0.6, -0.8));
            return clamp (a * (1.0 + clamp (lit * 7.0, -0.9, 2.0) * m) + max (lit, 0.0) * 0.9 * m * (0.25 + a), 0.0, 1.0);
        }
        if (how < 23.5)   // outlines: the picture dims a little behind them
        {
            float line = smoothstep (0.03, 0.22, steep);
            return clamp (a * (1.0 - 0.35 * m) + b / max (topOf (b), 0.15) * line * m, 0.0, 1.0);
        }
        return clamp (mix (a, b * 1.3, smoothstep (0.08, 0.4, topOf (a)) * m), 0.0, 1.0);   // stencil
    }

    // the morphs: 0 is what is under it, 1 the layer, and every point between is a picture of its own
    if (m <= 0.0005) return a;
    if (m >= 0.9995) return b;
    vec2 p = (uv - 0.5) * shape;
    float bell = 4.0 * m * (1.0 - m), s = m * m * (3.0 - 2.0 * m), slow = uClock * 0.0837758;
    vec3 r;
    if (how < 25.5)   // melt: both sag in drips, the brighter one lies on top
    {
        float drip = noise (vec2 (p.x * 6.0 + 3.0, 1.5 + sin (slow))) * 0.6 + noise (vec2 (p.x * 17.0, 8.0)) * 0.4;
        vec3 c = UNDER (inside (uv + vec2 (0.0, drip * 0.34 * m)));
        vec3 d = texture2D (TOP, inside (uv - vec2 (0.0, drip * 0.34 * (1.0 - m)))).rgb;
        float w = smoothstep (-0.16, 0.16, lumOf (d) - lumOf (c) + (m * 2.0 - 1.0) * 1.16);
        r = mix (c, d, w) + max (c, d) * 2.0 * w * (1.0 - w) * bell;
    }
    else if (how < 26.5)   // liquid
    {
        vec2 q = p * 2.6 + 4.0, orbit = 1.6 * vec2 (cos (slow), sin (slow));
        vec2 flow = vec2 (fbm (q + orbit), fbm (q + 11.0 - orbit)) - 0.5;
        float w = smoothstep (-0.09, 0.09, fbm (q * 0.9 + flow * 1.8 + 7.0) - 0.5 + (s * 2.0 - 1.0) * 0.59);
        vec3 c = UNDER (inside (uv + flow * 0.32 * s)), d = texture2D (TOP, inside (uv - flow * 0.32 * (1.0 - s))).rgb;
        r = mix (c, d, w) * (1.0 - 0.5 * bell * w * (1.0 - w)) + (c + d) * pow (4.0 * w * (1.0 - w), 4.0) * 0.45 * bell;
    }
    else if (how < 27.5)   // dissolve: spots that grow, with a glowing rim
    {
        float n = fbm (p * 6.0 + 3.0 + 0.5 * vec2 (cos (slow), sin (slow))) * 0.8 + hash (floor (uv * vec2 (shape.x * 270.0, 270.0))) * 0.2;
        n = clamp ((n - 0.2) / 0.6, 0.0, 1.0);
        float edge = m * 1.2 - 0.1;
        float w = 1.0 - smoothstep (edge - 0.03, edge + 0.03, n), rim = 1.0 - smoothstep (0.0, 0.08, abs (n - edge));
        r = mix (a, b, w) + (0.12 + max (a, b)) * rim * 0.8 * bell;
    }
    else if (how < 28.5)   // the bright parts first
    {
        float w = smoothstep (-0.14, 0.14, topOf (b) - (1.0 - m * 1.28)) * smoothstep (0.0, 0.08, m);
        r = mix (a, b, max (w, smoothstep (0.8, 1.0, m)));
    }
    else if (how < 29.5)   // weave: bands that go over and under each other
    {
        vec2 g = p * 9.0, f = fract (g);
        float odd = mod (floor (g.x) + floor (g.y), 2.0);
        float d = abs ((odd > 0.5 ? f.x : f.y) - 0.5) * 2.0, along = abs ((odd > 0.5 ? f.y : f.x) - 0.5) * 2.0;
        float x = m * 1.1 - 0.05;
        float w = 1.0 - smoothstep (x - 0.05, x + 0.05, d);
        r = mix (a, b, w) * (1.0 - bell * (0.5 * (1.0 - smoothstep (0.0, 0.2, abs (d - x))) + 0.35 * along * along));
    }
    else if (how < 30.5)   // cells: a mosaic whose pieces turn over one by one
    {
        vec2 q = p * 5.0, cell = floor (q), best = cell, at = q;
        float d1 = 9.0, d2 = 9.0;
        for (int j = -1; j <= 1; ++j)
            for (int i = -1; i <= 1; ++i)
            {
                vec2 c = cell + vec2 (float (i), float (j));
                vec2 o = c + 0.5 + 0.38 * sin (6.2831853 * vec2 (hash (c), hash (c + 3.7)) + uClock * 0.2094395);
                float d = distance (q, o);
                if (d < d1) { d2 = d1; d1 = d; best = c; at = o; }
                else if (d < d2) d2 = d;
            }
        float h = hash (best + 1.3) * 0.75;
        float w = smoothstep (h, h + 0.25, m);
        vec2 from = mix (uv, at / 5.0 / shape + 0.5, 3.0 * w * (1.0 - w));
        float seam = smoothstep (0.0, 0.09, d2 - d1);
        r = mix (UNDER (inside (from)), texture2D (TOP, inside (from)).rgb, smoothstep (0.35, 0.65, w)) * mix (1.0, 0.2 + 0.8 * seam, min (1.0, bell * 1.5));
    }
    else if (how < 31.5)   // ripples: rings from the middle, by turns the one and the other
    {
        float d = length (p), wave = d * 34.0 - uClock * 1.2566371;
        vec2 off = p / max (d, 0.001) * cos (wave) * 0.014 * bell / shape;
        float w = smoothstep (-0.2, 0.2, 0.5 + 0.5 * sin (wave) - 1.2 + m * 1.4);
        r = mix (UNDER (inside (uv + off)), texture2D (TOP, inside (uv - off)).rgb, w);
    }
    else if (how < 32.5)   // swirl: twisted into each other in a spiral
    {
        float d = length (p), pull = 5.0 * exp (-d * 2.2);
        float arm = abs (p.x) + abs (p.y) < 0.0001 ? 0.0 : atan (p.y, p.x);
        float w = smoothstep (-0.25, 0.25, 0.5 * sin (arm * 3.0 + d * 9.0 - uClock * 0.6283185) + (m * 2.0 - 1.0) * 0.75);
        r = mix (UNDER (inside (turned (p, s * pull) / shape + 0.5)), texture2D (TOP, inside (turned (p, (s - 1.0) * pull) / shape + 0.5)).rgb, w);
    }
    else if (how < 33.5)   // blocks: each one becomes a single colour as it turns over
    {
        vec2 g = vec2 (floor (18.0 * shape.x + 0.5), 18.0), cell = floor (uv * g);
        float h = hash (cell + 9.1) * 0.86 + 0.07;
        vec2 from = mix (uv, (cell + 0.5) / g, 1.0 - smoothstep (0.02, 0.14, abs (m - h)));
        r = m > h ? texture2D (TOP, from).rgb : UNDER (from);
    }
    else   // pulse: the layer jumps through on the beats
    {
        float hit = uBeat * bell;
        vec2 from = 0.5 + (uv - 0.5) * (1.0 - 0.09 * hit);
        r = mix (UNDER (from), texture2D (TOP, from).rgb, clamp (m + hit * 0.8, 0.0, 1.0));
    }
    return clamp (r, 0.0, 1.0);
}
)GLSL";

inline const char* const kMixTail = R"GLSL(
void main()
{
    vec3 a = withC (vUv);
    vec2 shape = vec2 (uRes.x / uRes.y, 1.0);
    vec2 q = (vUv - 0.5) * shape;
    float s = sin (uEchoTurn), c = cos (uEchoTurn);
    q = vec2 (c * q.x - s * q.y, s * q.x + c * q.y) * (1.0 - uEchoZoom);
    q = q / shape + 0.5;
    vec3 old = vec3 (0.0);
    if (q.x >= 0.0 && q.x <= 1.0 && q.y >= 0.0 && q.y <= 1.0) old = texture2D (uPrev, q).rgb;
    old = clamp (hueTurn (old, uEchoHue), 0.0, 1.0) * uDecay - vec3 (uFade);
    gl_FragColor = vec4 (max (a, max (old, vec3 (0.0))), 1.0);
}
)GLSL";
inline juce::String mixShader()
{
    auto layer = [] (const char* name, const char* under, const char* top)
    {
        return juce::String (kMixLayer).replace ("NAME", name).replace ("UNDER", under).replace ("TOP", top);
    };
    return juce::String (kMixShader)
         + layer ("layerB", "sceneA", "uB") + "vec3 withB (vec2 uv) { return uHasB > 0.5 ? layerB (uv, uMix, uBlend, uMask) : sceneA (uv); }\n"
         + layer ("layerC", "withB", "uC")  + "vec3 withC (vec2 uv) { return uHasC > 0.5 ? layerC (uv, uMix3, uBlend3, uMask3) : withB (uv); }\n"
         + kMixTail;
}

inline const char* const kFinishShader = R"GLSL(#version 120
varying vec2 vUv;
uniform sampler2D uTex, uBloom, uWide, uStreak, uRayTex, uSoft;
uniform vec2 uRes;
uniform float uGlow, uChroma, uScan, uGrain, uVignette, uGlitch, uEdges, uSat, uBright, uContrast, uPoster, uInvert, uFlash, uGate, uBeat, uSeed;
uniform float uStreaks, uRays, uFilm, uGrade, uMist, uDust, uFocus, uFocusShape, uClock;
float hash (vec2 p) { return fract (sin (dot (p, vec2 (127.1, 311.7))) * 43758.5453); }
float noise (vec2 p)
{
    vec2 i = floor (p), f = fract (p);
    f = f * f * (3.0 - 2.0 * f);
    return mix (mix (hash (i), hash (i + vec2 (1.0, 0.0)), f.x), mix (hash (i + vec2 (0.0, 1.0)), hash (i + vec2 (1.0, 1.0)), f.x), f.y);
}
float fbm (vec2 p) { return noise (p) * 0.55 + noise (p * 2.13 + 7.3) * 0.3 + noise (p * 4.41 + 19.1) * 0.15; }
vec3 at (vec2 uv) { return texture2D (uTex, clamp (uv, 0.0, 1.0)).rgb; }
// light on top of light: never past white
vec3 shine (vec3 base, vec3 light) { return base + clamp (light, 0.0, 1.0) * clamp (1.0 - base, 0.0, 1.0); }

// glow of the picture's own colour: added, and when that is past white all three come down together, so that orange does not turn yellow
vec3 lift (vec3 base, vec3 light)
{
    vec3 c = max (base, 0.0) + light;
    return c / max (1.0, max (c.r, max (c.g, c.b)));
}

// motes of dust in three depths: the near ones large and out of focus, the far ones small and sharp
float motes (vec2 p, float layer)
{
    float cells = layer < 0.5 ? 4.0 : layer < 1.5 ? 10.0 : 21.0;
    p *= 1.0 - uBeat * 0.025 * (3.0 - layer);
    p = mat2 (0.866, 0.5, -0.5, 0.866) * p * cells + vec2 (sin (uClock * 0.11 + layer * 2.0) * 0.6, -uClock * (0.16 - layer * 0.03)) + layer * 17.7;
    vec2 cell = floor (p), f = fract (p);
    float h = hash (cell + layer * 31.0);
    if (h > uDust * (layer < 0.5 ? 0.22 : 0.45)) return 0.0;
    float k = hash (cell + 5.7), m = hash (cell + 11.3);
    vec2 pos = (layer < 0.5 ? vec2 (0.3 + 0.4 * k, 0.3 + 0.4 * m) : vec2 (0.16 + 0.68 * k, 0.16 + 0.68 * m)) + 0.04 * vec2 (sin (uClock * (0.5 + k) + m * 20.0), cos (uClock * (0.4 + m) + k * 20.0));
    float d = length (f - pos);
    float twinkle = 0.65 + 0.35 * sin (uClock * (0.8 + k * 3.0) + m * 40.0);
    if (layer < 0.5) return (1.0 - smoothstep (0.05, 0.22, d)) * 0.13 * twinkle;
    float r = (layer < 1.5 ? 0.05 : 0.062) * (0.45 + 1.1 * fract (h * 37.0));
    return exp (-d * d / (r * r)) * (layer < 1.5 ? 0.6 : 0.35) * twinkle;
}

vec3 grade (vec3 col, float g)
{
    float lum = dot (col, vec3 (0.2126, 0.7152, 0.0722));
    if (g < 1.5) return mix (col, col * mix (vec3 (0.45, 1.05, 1.35), vec3 (1.4, 1.0, 0.55), smoothstep (0.08, 0.7, lum)), 0.85);   // teal and orange
    if (g < 2.5) return pow (col, vec3 (0.8, 1.0, 1.3)) * vec3 (1.08, 0.99, 0.84) + vec3 (0.02, 0.008, 0.0);                       // warm
    if (g < 3.5) return pow (col, vec3 (1.3, 1.0, 0.8)) * vec3 (0.84, 0.99, 1.1) + vec3 (0.0, 0.008, 0.025);                       // cold
    if (g < 4.5) return mix (col, vec3 (lum) * vec3 (0.8, 0.5, 1.45) + col * 0.3 + vec3 (0.025, 0.0, 0.06), 0.7);                   // violet night
    vec3 l = vec3 (lum);                                                                                                           // bleach: silver kept in the film
    vec3 o = mix (2.0 * col * l, 1.0 - 2.0 * (1.0 - col) * (1.0 - l), step (0.5, lum));
    return mix (mix (col, o, 0.85), vec3 (lum), 0.3);
}

void main()
{
    vec2 uv = vUv;
    if (uGlitch > 0.001)
    {
        float amount = uGlitch * (0.35 + uBeat * 0.9);
        float row = floor (uv.y * 28.0);
        if (hash (vec2 (row, uSeed)) < amount * 0.3) uv.x += (hash (vec2 (uSeed + 3.0, row)) - 0.5) * 0.25 * amount;
        vec2 block = floor (uv * vec2 (9.0, 7.0));
        if (hash (block + uSeed) < amount * 0.07) uv += (vec2 (hash (block + uSeed * 2.0), hash (block + 3.1 + uSeed)) - 0.5) * 0.14;
    }
    float aspect = uRes.x / uRes.y;
    vec3 col = at (uv);
    if (uChroma > 0.001 || uGlitch > 0.001)
    {
        vec2 off = (vUv - 0.5) * uChroma * 0.045 + vec2 (uGlitch * uBeat * 0.012, 0.0);
        col.r = at (uv + off).r;
        col.b = at (uv - off).b;
    }
    vec2 px = vec2 (1.0) / uRes;
    if (uEdges > 0.001)
    {
        vec2 e = px * max (1.0, uRes.y / 500.0);
        vec3 edge = abs (at (uv + vec2 (e.x, 0.0)) - at (uv - vec2 (e.x, 0.0))) + abs (at (uv + vec2 (0.0, e.y)) - at (uv - vec2 (0.0, e.y)));
        col = mix (col, clamp (edge * 1.8, 0.0, 1.0), uEdges);
    }
    // depth of field: away from where it is sharp the picture goes out of focus
    if (uFocus > 0.001)
    {
        float far;
        if (uFocusShape < 0.5) far = smoothstep (0.1, 0.55, length ((vUv - 0.5) * vec2 (aspect * 0.8, 1.0)));
        else if (uFocusShape < 1.5) far = smoothstep (0.06, 0.34, abs (vUv.y - 0.5));
        else if (uFocusShape < 2.5) far = smoothstep (0.18, 0.78, vUv.y);
        else far = smoothstep (0.18, 0.78, 1.0 - vUv.y);
        col = mix (col, texture2D (uSoft, clamp (uv, 0.0, 1.0)).rgb, clamp (far * uFocus * 1.6, 0.0, 1.0));
    }
    // mist that drifts through, lit by what is behind it
    if (uMist > 0.001 || uDust > 0.001)
    {
        vec3 around = texture2D (uWide, clamp (uv, 0.0, 1.0)).rgb;
        if (uMist > 0.001)
        {
            vec2 p = vec2 (vUv.x * aspect, vUv.y) * 2.1;
            float n = fbm (p + vec2 (uClock * 0.045, -uClock * 0.012) + fbm (p * 1.6 - uClock * 0.03) * 1.1);
            float thick = smoothstep (0.22, 0.74, n) * (1.2 - vUv.y * 0.55) * uMist;
            vec3 fog = min (around * 2.2, 1.0) * 0.85 + vec3 (0.075, 0.095, 0.16);
            col = mix (col, fog + col * 0.3, clamp (thick * 0.8, 0.0, 0.85));
            col = shine (col, around * uMist * 0.45);
        }
        if (uDust > 0.001)
        {
            vec2 p = (vUv - 0.5) * vec2 (aspect, 1.0);
            float m = motes (p, 0.0) + motes (p, 1.0) + motes (p, 2.0);
            float top = max (around.r, max (around.g, around.b));
            vec3 tint = mix (vec3 (1.0, 0.88, 0.7), around / max (top, 0.001), clamp (top * 4.0, 0.0, 0.75));
            col = shine (col, tint * m * (0.75 + top * 0.8 + uBeat * 0.35));
        }
    }
    if (uGlow > 0.001) col = lift (col, texture2D (uBloom, clamp (uv, 0.0, 1.0)).rgb * uGlow * 2.4);
    if (uStreaks > 0.001) col = shine (col, texture2D (uStreak, clamp (uv, 0.0, 1.0)).rgb * uStreaks * 3.4);
    if (uRays > 0.001) col = shine (col, texture2D (uRayTex, clamp (uv, 0.0, 1.0)).rgb * uRays * 2.6);
    float lum = dot (col, vec3 (0.2126, 0.7152, 0.0722));
    col = mix (vec3 (lum), col, uSat);
    col *= uBright;
    col = (col - 0.5) * uContrast + 0.5;
    // the film look: a red halo round the lights, soft highlights, deeper tones, cool shadows and warm lights
    if (uFilm > 0.001)
    {
        vec3 glow = texture2D (uBloom, clamp (uv, 0.0, 1.0)).rgb;
        float halo = max (dot (glow, vec3 (0.4, 0.4, 0.2)) - 0.02, 0.0);
        col = max (col, 0.0);
        col = shine (col, vec3 (1.0, 0.18, 0.1) * halo * uFilm * 0.35);
        col *= 1.0 + uFilm * 0.14;
        float top = max (col.r, max (col.g, col.b));
        vec3 soft = top > 0.8 ? col * ((0.8 + 0.2 * (1.0 - exp (-(top - 0.8) / 0.2))) / top) : col;   // (all three by the same, so that the colour stays)
        col = mix (min (col, 1.0), soft, min (1.0, uFilm * 2.0));
        col = mix (col, col * col * (3.0 - 2.0 * col), uFilm * 0.22 * smoothstep (0.2, 0.55, dot (col, vec3 (0.333))));   // (the darks stay open)
        float l2 = dot (col, vec3 (0.2126, 0.7152, 0.0722));
        col += vec3 (-0.003, 0.0, 0.022) * uFilm * (1.0 - l2) * smoothstep (0.0, 0.12, l2);
        col = mix (vec3 (dot (col, vec3 (0.2126, 0.7152, 0.0722))), col, 1.0 + uFilm * 0.2);
    }
    col = clamp (col, 0.0, 1.0);
    if (uGrade > 0.5) col = clamp (grade (col, uGrade), 0.0, 1.0);
    if (uPoster > 0.001)
    {
        float levels = floor (mix (14.0, 2.0, uPoster));
        col = floor (col * levels + 0.5) / levels;
    }
    if (uInvert > 0.5) col = 1.0 - col;
    col += uFlash * (0.12 + col * 0.8);
    col *= uGate;
    if (uScan > 0.001) col *= 1.0 - uScan * 0.55 * (0.5 - 0.5 * cos (gl_FragCoord.y * 2.0943951));
    if (uGrain > 0.001) col += (hash (gl_FragCoord.xy * 0.71 + uSeed * 13.0) - 0.5) * uGrain * 0.35;
    if (uVignette > 0.001) col *= 1.0 - uVignette * smoothstep (0.28, 0.82, length (vUv - 0.5) * 1.15);
    if (uPoster < 0.001) col += (hash (gl_FragCoord.xy * 1.37 + 7.0) - 0.5) / 255.0 * step (0.004, max (col.r, max (col.g, col.b)));   // (no bands in slow gradients)
    gl_FragColor = vec4 (clamp (col, 0.0, 1.0), 1.0);
}
)GLSL";

inline const char* const kCopyShader = R"GLSL(#version 120
varying vec2 vUv;
uniform sampler2D uTex;
void main() { gl_FragColor = vec4 (texture2D (uTex, vUv).rgb, 1.0); }
)GLSL";

// The twelve palettes: colour (t) = a + b * cos (2 pi (c t + d))
struct Palette { float a[3], b[3], c[3], d[3]; };
inline const Palette& palette (int i)
{
    static const Palette p[] = {
        { { 0.20f, 0.60f, 0.55f }, { 0.25f, 0.40f, 0.40f }, { 1.0f, 1.0f, 1.0f }, { 0.65f, 0.20f, 0.00f } },   // Aurora
        { { 0.55f, 0.35f, 0.65f }, { 0.50f, 0.45f, 0.40f }, { 1.0f, 1.0f, 1.0f }, { 0.00f, 0.50f, 0.30f } },   // Neon
        { { 0.65f, 0.30f, 0.05f }, { 0.40f, 0.35f, 0.10f }, { 1.0f, 1.0f, 1.0f }, { 0.00f, 0.08f, 0.20f } },   // Fire
        { { 0.05f, 0.40f, 0.65f }, { 0.10f, 0.35f, 0.35f }, { 1.0f, 1.0f, 1.0f }, { 0.00f, 0.00f, 0.15f } },   // Ocean
        { { 0.70f, 0.30f, 0.40f }, { 0.35f, 0.30f, 0.35f }, { 1.0f, 1.0f, 1.0f }, { 0.00f, 0.15f, 0.55f } },   // Sunset
        { { 0.35f, 0.70f, 0.15f }, { 0.30f, 0.35f, 0.15f }, { 1.0f, 1.0f, 1.0f }, { 0.10f, 0.00f, 0.50f } },   // Toxic
        { { 0.65f, 0.80f, 0.95f }, { 0.30f, 0.22f, 0.10f }, { 1.0f, 1.0f, 1.0f }, { 0.50f, 0.52f, 0.55f } },   // Ice
        { { 0.80f, 0.55f, 0.70f }, { 0.25f, 0.35f, 0.30f }, { 1.0f, 1.0f, 1.0f }, { 0.00f, 0.33f, 0.60f } },   // Candy
        { { 0.65f, 0.65f, 0.65f }, { 0.35f, 0.35f, 0.35f }, { 1.0f, 1.0f, 1.0f }, { 0.00f, 0.00f, 0.00f } },   // Monochrome
        { { 0.75f, 0.55f, 0.18f }, { 0.28f, 0.28f, 0.15f }, { 1.0f, 1.0f, 1.0f }, { 0.00f, 0.03f, 0.08f } },   // Gold
        { { 0.55f, 0.50f, 0.80f }, { 0.45f, 0.35f, 0.20f }, { 1.0f, 1.0f, 1.0f }, { 0.90f, 0.45f, 0.30f } },   // Vapor
        { { 0.50f, 0.50f, 0.50f }, { 0.50f, 0.50f, 0.50f }, { 1.0f, 1.0f, 1.0f }, { 0.00f, 0.33f, 0.67f } },   // Rainbow
    };
    return p[i >= 0 && i < (int) (sizeof (p) / sizeof (p[0])) ? i : 0];
}
} // namespace vis
} // namespace tk
