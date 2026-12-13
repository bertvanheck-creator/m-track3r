#pragma once
#include "VisualDestroy.h"
#include "VisualEffects.h"

// The distortion and glitch filters of the Visual synth. Each one is a shader of its own that takes the picture as it is and hands on a bent or broken one;
// up to three of them are put one after the other, at the very end of the chain (on the finished picture). They imitate the real thing where there is one:
// tape, broadcast and codec faults, water, rain, glass, gravity, film, print and picture tubes. `prev (uv)` is what came out of the filters one frame ago
// (for the ones that smear or drip).
namespace tk
{
namespace vis
{
inline const char* const kFilterHead = R"GLSL(#version 120
varying vec2 vUv;
uniform sampler2D uTex, uPrev;
uniform vec2 uRes;
uniform float uAmt, uClock, uTick, uBeat, uBass;
float hash (vec2 p) { vec3 q = fract (vec3 (p.xyx) * 0.1031); q += dot (q, q.yzx + 33.33); return fract ((q.x + q.y) * q.z); }
vec2 folded (vec2 q) { return vec2 (1.0) - abs (mod (q, 2.0) - vec2 (1.0)); }   // outside the picture it is mirrored back in
vec3 tex (vec2 q) { return texture2D (uTex, folded (q)).rgb; }
vec3 prev (vec2 q) { return texture2D (uPrev, folded (q)).rgb; }
float lum (vec3 c) { return dot (c, vec3 (0.2126, 0.7152, 0.0722)); }
vec2 turn (vec2 p, float a) { float s = sin (a), c = cos (a); return vec2 (c * p.x - s * p.y, s * p.x + c * p.y); }
vec2 shape() { return vec2 (uRes.x / uRes.y, 1.0); }
float down (float hi, float lo, float x) { return 1.0 - smoothstep (lo, hi, x); }   // 1 below lo, 0 above hi
float soft (vec2 p)   // smooth noise, 0..1
{
    vec2 i = floor (p), f = fract (p);
    f = f * f * (3.0 - 2.0 * f);
    return mix (mix (hash (i), hash (i + vec2 (1.0, 0.0)), f.x), mix (hash (i + vec2 (0.0, 1.0)), hash (i + vec2 (1.0, 1.0)), f.x), f.y);
}
float fnoise (vec2 p) { return soft (p) * 0.55 + soft (p * 2.3 + 5.0) * 0.28 + soft (p * 5.7 + 11.0) * 0.17; }
// brightness and two colour differences, as analogue television and JPEG see a colour
vec3 toYiq (vec3 c) { return vec3 (dot (c, vec3 (0.299, 0.587, 0.114)), dot (c, vec3 (0.596, -0.274, -0.322)), dot (c, vec3 (0.211, -0.523, 0.312))); }
vec3 toRgb (vec3 y) { return vec3 (dot (y, vec3 (1.0, 0.956, 0.621)), dot (y, vec3 (1.0, -0.272, -0.647)), dot (y, vec3 (1.0, -1.106, 1.703))); }
)GLSL";

inline const char* const kFilterTail = R"GLSL(
void main() { gl_FragColor = vec4 (clamp (distort (vUv), 0.0, 1.0), 1.0); }
)GLSL";

// 1: Datamosh: a video stream that has lost its key frames: blocks of the old picture are carried along by the movement of the new one
inline const char* const kDatamosh = R"GLSL(
vec3 distort (vec2 uv)
{
    float mb = max (6.0, floor (16.0 * uRes.y / 720.0));
    vec2 id = floor (uv * uRes / mb);
    vec2 mid = (id + 0.5) * mb / uRes;
    vec3 now = tex (uv);
    if (hash (id + floor (uClock * 5.0) * 1.7) > 0.2 + uAmt * 0.78) return now;   // (a block that did get through)
    // the motion vector of this block, estimated from how the picture changed
    vec2 e = vec2 (3.0) / uRes;
    vec2 flow = vec2 (0.0);
    float weight = 0.0;
    for (int j = 0; j < 4; ++j)
        for (int i = 0; i < 4; ++i)
        {
            vec2 q = mid + (vec2 (float (i), float (j)) - 1.5) * mb * 0.3 / uRes;
            vec2 g = vec2 (lum (tex (q + vec2 (e.x, 0.0))) - lum (tex (q - vec2 (e.x, 0.0))), lum (tex (q + vec2 (0.0, e.y))) - lum (tex (q - vec2 (0.0, e.y))));
            flow += g * (lum (tex (q)) - lum (prev (q)));
            weight += dot (g, g);
        }
    flow = clamp (flow / (weight + 0.03), -1.0, 1.0);
    float spell = floor (uClock * 1.4);
    vec2 drift = vec2 (soft (id * 0.11 + spell * 3.1), soft (id.yx * 0.11 + spell * 5.7 + 9.0)) - 0.5;
    vec2 move = floor ((flow * 3.5 + drift * (1.8 + uBeat * 3.5)) * uAmt * mb * 0.45 + 0.5) / uRes;
    vec3 moved = prev (uv + move);
    vec3 rest = floor ((tex (mid) - prev (mid + move)) * 5.0 + 0.5) / 5.0;   // what is left of the difference arrives in coarse steps
    return mix (moved + rest * (1.0 - uAmt) * 0.7, now, (1.0 - uAmt) * 0.12 + 0.008);
}
)GLSL";

// 2: Pixel sort: stretches of each column are put in order of brightness
inline const char* const kPixelSort = R"GLSL(
vec3 distort (vec2 uv)
{
    float wide = max (1.0, floor (uRes.y / 540.0 + 0.5));
    float column = floor (uv.x * uRes.x / wide);
    float x = (column + 0.5) * wide / uRes.x;
    float span = (0.04 + uAmt * uAmt * 0.55) * (0.5 + hash (vec2 (column, 2.0)));
    float offset = hash (vec2 (column, floor (uClock * 1.5))) * 7.0;
    float part = floor (uv.y / span + offset);
    float y0 = clamp ((part - offset) * span, 0.0, 1.0), y1 = clamp ((part + 1.0 - offset) * span, 0.0, 1.0);
    vec3 own = tex (uv);
    if (hash (vec2 (column * 1.31, part)) > 0.25 + uAmt * 0.75) return own;
    vec3 c[16];
    float k[16];
    float top = 0.0;
    for (int i = 0; i < 16; ++i)
    {
        c[i] = tex (vec2 (x, mix (y0, y1, (float (i) + 0.5) / 16.0)));
        k[i] = lum (c[i]) + float (i) * 0.00001;
        top = max (top, k[i]);
    }
    if (top < 0.45 - uAmt * 0.4 - uBeat * 0.05) return own;
    float at = clamp ((uv.y - y0) / max (y1 - y0, 0.0001) * 16.0 - 0.5, 0.0, 15.0);
    float below = floor (at);
    vec3 a = own, b = own;
    bool haveB = false;
    for (int i = 0; i < 16; ++i)
    {
        float rank = -1.0;
        for (int j = 0; j < 16; ++j) rank += step (k[j], k[i]);
        if (abs (rank - below) < 0.5) a = c[i];
        if (abs (rank - below - 1.0) < 0.5) { b = c[i]; haveB = true; }
    }
    return haveB ? mix (a, b, fract (at)) : a;
}
)GLSL";

// 3: RGB shred: the colour channels of an unsteady analogue signal drift apart, line by line
inline const char* const kRgbShred = R"GLSL(
vec3 distort (vec2 uv)
{
    float line = floor (uv.y * 360.0);
    float quick = soft (vec2 (line * 0.23, uClock * 17.0)) - 0.5;
    float slow = soft (vec2 (uv.y * 5.0, uClock * 2.2)) - 0.5;
    float surge = pow (soft (vec2 (uClock * 2.7, 3.0)), 3.0) + uBeat * 0.6;
    float shift = uAmt * (0.007 + 0.032 * surge) + slow * uAmt * 0.016;
    float jit = quick * uAmt * 0.016 * (0.4 + surge);
    vec2 trail = vec2 (uAmt * 0.004, 0.0);
    vec2 r = uv + vec2 (shift + jit, uAmt * 0.003), b = uv - vec2 (shift * 1.35 - jit, uAmt * 0.003);
    return vec3 ((tex (r).r * 2.0 + tex (r - trail).r + tex (r - trail * 2.0).r) * 0.25,
                 tex (uv + vec2 (jit * 0.35, 0.0)).g,
                 (tex (b).b * 2.0 + tex (b - trail).b + tex (b - trail * 2.0).b) * 0.25);
}
)GLSL";

// 4: Sync tearing: the horizontal hold fails: lines are pushed sideways and swing back, with the black between two lines showing
inline const char* const kSlices = R"GLSL(
vec3 distort (vec2 uv)
{
    float fromTop = 1.0 - uv.y;
    float shift = 0.0;
    float spell = floor (uClock * 3.5);
    for (int i = 0; i < 4; ++i)
    {
        float k = float (i);
        float since = fromTop - hash (vec2 (k, spell));   // (the lines are drawn from the top: after a fault they swing back in)
        if (since > 0.0 && hash (vec2 (k + 7.0, spell)) < 0.25 + uAmt * 0.75)
        {
            float push = (hash (vec2 (k + 3.0, spell)) - 0.5) * uAmt * (0.45 + uBeat * 0.35);
            shift += push * exp (-since * mix (4.0, 18.0, hash (vec2 (k + 5.0, spell)))) * (1.0 + 0.22 * sin (since * 160.0));
        }
    }
    shift += uAmt * 0.07 * exp (-fromTop * 11.0) * sin (uClock * 7.0 + fromTop * 40.0);   // the flag waving at the top
    shift += (soft (vec2 (fromTop * 160.0, uClock * 25.0)) - 0.5) * uAmt * 0.008;
    float x = mod (uv.x + shift, 1.14);
    if (x > 1.0) return abs (x - 1.07) < 0.028 ? vec3 (0.0) : vec3 (0.02) + vec3 (0.09) * hash (floor (uv * uRes) + uTick);
    return vec3 (tex (vec2 (x + shift * 0.06, uv.y)).r, tex (vec2 (x, uv.y)).g, tex (vec2 (x - shift * 0.04, uv.y)).b);
}
)GLSL";

// 5: Block corruption: a damaged video file: rows of blocks can no longer be decoded and the player fills them in as best it can
inline const char* const kBlocks = R"GLSL(
vec3 distort (vec2 uv)
{
    float mb = max (8.0, floor (24.0 * uRes.y / 720.0));
    vec2 px = vec2 (uv.x, 1.0 - uv.y) * uRes;   // (rows are sent from the top)
    vec2 id = floor (px / mb), size = ceil (uRes / mb);
    float spell = floor (uClock * 2.0 + hash (vec2 (id.y, 5.0)));
    float group = floor (id.y / (1.0 + floor (hash (vec2 (spell, 2.0)) * 4.0)));
    float from = floor (pow (hash (vec2 (group, spell + 3.0)), 1.7) * size.x);
    if (hash (vec2 (group, spell)) < uAmt * (0.75 + uBeat * 0.25) && id.x >= from)
    {
        float kind = hash (vec2 (group, spell + 9.0));
        vec2 move = floor ((vec2 (hash (vec2 (group, spell + 4.0)), hash (vec2 (group, spell + 6.0))) - 0.5) * vec2 (140.0, 40.0) * uAmt) / uRes;
        if (kind < 0.28) return tex (vec2 ((from * mb - 1.0) / uRes.x, uv.y));   // the last good column, smeared along
        if (kind < 0.58) return prev (uv + move);                               // an older picture in the wrong place
        vec3 flat1 = vec3 (0.0);
        for (int i = 0; i < 4; ++i)
        {
            vec2 at = (id + vec2 (mod (float (i), 2.0), floor (float (i) / 2.0)) * 0.5 + 0.25) * mb / uRes;
            flat1 += tex (vec2 (at.x, 1.0 - at.y) + move) * 0.25;
        }
        if (kind < 0.78) return flat1 + (id.x - from) * (hash (vec2 (group, spell + 11.0)) - 0.5) * 0.035 + 0.025;   // only the average colour is left
        float y = lum (tex (uv + move));
        return vec3 (y * 0.15, 0.2 + y * 0.75, y * 0.1);                         // lost colour data: the green of a decoder that reads zeros
    }
    if (hash (id + spell * 1.3) < uAmt * 0.07) return tex (uv + floor ((vec2 (hash (id), hash (id + 7.0)) - 0.5) * 7.0) * mb / uRes);
    return tex (uv);
}
)GLSL";

// 6: VHS tape: soft brightness, smeared and delayed colour, unsteady lines, a tracking band, drop-outs and the switching noise at the bottom
inline const char* const kVhs = R"GLSL(
vec3 distort (vec2 uv)
{
    float line = floor (uv.y * 480.0);
    float frame1 = mod (floor (uClock * 30.0), 101.0);
    float shift = (soft (vec2 (line * 0.7, uClock * 33.0)) - 0.5) * 0.006 * uAmt + (soft (vec2 (uv.y * 7.0, uClock * 1.9)) - 0.5) * 0.014 * uAmt;
    float d = (uv.y - fract (uClock * 0.13 + 0.3)) * 11.0;
    float band = exp (-d * d) * uAmt;
    shift += band * (soft (vec2 (line * 1.9, uClock * 60.0)) - 0.5) * 0.09;
    float foot = down (0.05, 0.0, uv.y) * uAmt;
    shift += foot * (0.05 + (hash (vec2 (line, frame1)) - 0.5) * 0.12);
    vec2 q = uv + vec2 (shift, (hash (vec2 (frame1, 1.0)) - 0.5) * 0.003 * uAmt);
    float one = 0.0006 + 0.0019 * uAmt;
    float y = 0.0;
    for (int i = -2; i <= 2; ++i) y += toYiq (tex (q + vec2 (float (i) * one, 0.0))).x * (3.0 - abs (float (i)));
    y /= 9.0;
    vec2 colour = vec2 (0.0);
    for (int i = 0; i < 7; ++i) colour += toYiq (tex (q - vec2 (uAmt * (0.004 + float (i) * 0.0047), 0.0))).yz;
    colour /= 7.0;
    y += (y - toYiq (tex (q - vec2 (one * 5.0, 0.0))).x) * 0.4 * uAmt;   // the halo of the player's sharpening
    float px = uv.x * uRes.x * 480.0 / uRes.y;
    y += (soft (vec2 (px * 0.55, line + frame1 * 17.3)) - 0.5) * (0.095 * uAmt + band * 0.45 + foot * 0.5);
    colour += (vec2 (soft (vec2 (px * 0.09, line * 0.5 + frame1 * 5.1)), soft (vec2 (px * 0.09 + 40.0, line * 0.5 - frame1 * 3.7))) - 0.5) * 0.18 * uAmt;
    if (hash (vec2 (line, frame1 * 0.73)) < 0.006 * uAmt + band * 0.22 + foot * 0.3)   // a drop-out: a short white streak
    {
        float t = uv.x - hash (vec2 (frame1, line * 1.7));
        if (t > 0.0) y += exp (-t * 45.0) * (0.45 + 0.55 * soft (vec2 (px * 0.8, frame1)));
    }
    y = y * (1.0 - 0.08 * uAmt) + 0.05 * uAmt;
    return toRgb (vec3 (y, colour * (1.0 - 0.1 * uAmt)));
}
)GLSL";

// 7: Signal loss: a weak broadcast: snow, ghost images, fading colour, a hum bar and moments in which the picture lets go
inline const char* const kSignalLoss = R"GLSL(
vec3 distort (vec2 uv)
{
    float weak = clamp (uAmt * (0.6 + 0.7 * soft (vec2 (uClock * 1.8, 3.0))), 0.0, 1.0);
    float gone = smoothstep (0.68, 0.9, soft (vec2 (uClock * 3.1, 11.0))) * uAmt;
    float line = floor (uv.y * 480.0);
    float sway = sin (uv.y * 9.0 + uClock * 5.0) * 0.004 * weak + (hash (vec2 (line, uTick)) - 0.5) * (0.005 * weak + 0.09 * gone)
               + gone * 0.2 * sin (uv.y * 2.5 + uClock * 13.0);
    vec2 q = uv + vec2 (sway, 0.0);
    vec3 c = tex (q) * (1.0 - 0.3 * weak) + tex (q - vec2 (0.024, 0.0)) * 0.32 * weak + tex (q - vec2 (0.052, 0.003)) * 0.16 * weak;
    c = mix (c, vec3 (lum (c)), weak * 0.75);
    vec2 grain = vec2 (uv.x * uRes.x * 0.55, uv.y * uRes.y) * 480.0 / uRes.y;
    float moment = mod (floor (uClock * 60.0), 97.0);
    float snow = clamp ((soft (grain + vec2 (hash (vec2 (moment, 3.0)) * 917.0, moment * 13.7)) - 0.5) * 1.9 + 0.45, 0.0, 1.0);
    c = mix (c, vec3 (snow), clamp (weak * weak * 0.32 + gone * 0.7 + weak * 0.07, 0.0, 1.0));
    c *= 1.0 - (0.5 + 0.5 * sin ((uv.y + uClock * 0.37) * 6.2831853)) * 0.28 * weak;
    if (hash (vec2 (line, uTick + 3.0)) > 1.0 - weak * 0.02) c += 0.4 * step (0.6, soft (vec2 (uv.x * 140.0, line)));
    return c;
}
)GLSL";

// 8: Rolling picture: the vertical hold slips: the picture rolls, with the black bar between two pictures
inline const char* const kRoll = R"GLSL(
vec3 distort (vec2 uv)
{
    float offset = mod (uClock * (0.12 + uAmt * 0.75) + 0.13 * uAmt * sin (uClock * 2.7) + 0.012 * uAmt * sin (uClock * 29.0), 1.1);
    float y = mod (uv.y + offset, 1.1);
    float x = uv.x + uAmt * 0.08 * exp (-abs (1.0 - y) * 7.0) * sin (uClock * 4.3);
    if (y > 1.0)
    {
        float t = (y - 1.0) / 0.1;
        float pulses = step (0.3, t) * step (t, 0.7) * step (0.14, fract (uv.x * 7.0 + 0.25));
        return vec3 (0.07 - 0.06 * pulses) + vec3 (0.07) * hash (floor (uv * uRes / 2.0) + uTick) + tex (vec2 (x, t)) * 0.06;
    }
    float soften = uAmt * 0.005;
    vec3 c = (tex (vec2 (x, y)) * 2.0 + tex (vec2 (x, y + soften)) + tex (vec2 (x, y - soften))) * 0.25;
    c *= 1.0 - uAmt * 0.1 * mod (floor (uv.y * 480.0) + floor (uClock * 30.0), 2.0);
    return c * (1.0 - uAmt * 0.35 * exp (-(1.0 - y) * 14.0));
}
)GLSL";

// 9: Under water: seen through moving water: it bends the picture, gathers light on the wave tops and swallows the red
inline const char* const kMelt = R"GLSL(
float surface (vec2 p)
{
    return sin (p.x * 7.0 + uClock * 1.7 + sin (p.y * 3.0 + uClock) * 1.5) + sin (p.y * 9.0 - uClock * 2.1 + sin (p.x * 4.0) * 1.3) * 0.8
         + soft (p * 6.0 + uClock * 0.9) * 1.6 + soft (p * 13.0 - uClock * 1.3) * 0.7;
}
float net (vec2 p)   // 0 on the borders between wandering cells
{
    vec2 i = floor (p), f = fract (p);
    float a = 8.0, b = 8.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
        {
            vec2 g = vec2 (float (x), float (y));
            vec2 o = vec2 (hash (i + g), hash (i + g + 19.0));
            o = 0.5 + 0.42 * sin (uClock * 1.2 + 6.2831853 * o);
            float d = length (g + o - f);
            if (d < a) { b = a; a = d; } else if (d < b) b = d;
        }
    return b - a;
}
vec3 distort (vec2 uv)
{
    vec2 p = uv * shape() * 1.6;
    float h = surface (p);
    vec2 slope = vec2 (surface (p + vec2 (0.01, 0.0)) - h, surface (p + vec2 (0.0, 0.01)) - h) * 100.0;
    vec2 bend = slope * 0.0026 * uAmt * (1.0 + uBeat * 0.5);
    vec3 c = vec3 (tex (uv + bend * 1.12).r, tex (uv + bend).g, tex (uv + bend * 0.88).b);
    c *= mix (vec3 (1.0), vec3 (0.5, 0.88, 1.05), uAmt);
    float gathered = pow (1.0 - clamp (net (p * 3.4 + slope * 0.09), 0.0, 1.0), 7.0) * (0.35 + 0.9 * soft (p * 2.1 + uClock * 0.4));
    c += vec3 (0.3, 0.7, 0.75) * gathered * uAmt * (0.08 + 0.24 * smoothstep (0.2, 1.0, uv.y));
    return c + vec3 (0.0, 0.035, 0.07) * uAmt;
}
)GLSL";

// 10: Rain on glass: drops that cling, run and leave a clear track on a misted pane
inline const char* const kDrip = R"GLSL(
// one sheet of drops: xy how the drop bends the light, z inside a drop, w the track it wiped clear
vec4 drops (vec2 uv, float cells, float pace, float seed)
{
    vec2 p = vec2 (uv.x * shape().x * cells, uv.y * cells * 0.5);
    float column = floor (p.x);
    p.y += uClock * pace * (0.5 + hash (vec2 (column, seed))) + hash (vec2 (column, seed + 3.0)) * 9.0;
    vec2 id = floor (p), f = fract (p) - 0.5;
    if (hash (id + seed) > 0.2 + uAmt * 0.75) return vec4 (0.0);
    float x = (hash (id + seed + 1.0) - 0.5) * 0.4 + sin (f.y * 11.0 + hash (id) * 6.0) * 0.04;
    float t = fract (uClock * pace * 0.9 + hash (id + seed + 2.0));
    float y = 0.3 - 0.6 * smoothstep (0.25, 0.95, t);   // it waits, then runs
    vec2 d = vec2 (f.x - x, (f.y - y) * 2.0);
    d.y *= d.y > 0.0 ? 0.75 : 1.2;
    float r = 0.17 + 0.13 * hash (id + seed + 4.0);
    float inside = down (r, r * 0.82, length (d));
    float above = smoothstep (y, y + 0.08, f.y) * down (0.5, 0.3, f.y);
    float track = down (r * 0.75, r * 0.3, abs (f.x - x)) * above;
    vec2 bead = vec2 (f.x - x, (fract (f.y * 6.0) - 0.5) * 0.33);
    float small = down (r * 0.34, r * 0.22, length (bead)) * above;
    vec2 normal = inside > small ? d / r : bead / (r * 0.34);
    float any = max (inside, small);
    return vec4 (normal * step (0.01, any), any, track);
}
vec3 distort (vec2 uv)
{
    vec2 wobble = vec2 (soft (uv * 19.0), soft (uv * 19.0 + 31.0)) - 0.5;
    vec4 a = drops (uv + wobble * 0.006, 6.0, 0.16 + uAmt * 0.3 + uBeat * 0.02, 1.0);
    vec4 b = drops (uv + wobble * 0.004 + vec2 (0.37, 0.11), 12.0, 0.1 + uAmt * 0.18, 7.0);
    vec4 drop = a.z >= b.z ? a : b;
    float track = max (a.w, b.w);
    // tiny drops that sit still
    vec2 g = uv * shape() * 46.0, gid = floor (g), gf = fract (g) - 0.5 - (vec2 (hash (gid), hash (gid + 5.0)) - 0.5) * 0.5;
    float fine = down (0.24, 0.14, length (gf)) * step (hash (gid + 9.0), uAmt * 0.4) * (1.0 - track);
    if (fine > drop.z) drop = vec4 (gf * 4.5, fine, track);
    float r = uAmt * 0.016;
    vec3 mist = tex (uv);
    for (int i = 0; i < 10; ++i)
    {
        float an = float (i) * 2.399963, far1 = r * sqrt ((float (i) + 0.6) / 10.0);
        mist += tex (uv + vec2 (cos (an), sin (an)) * far1 / shape());
    }
    mist = mist / 11.0 * (1.0 - 0.14 * uAmt) + 0.045 * uAmt;
    vec3 c = mix (mist, tex (uv), track * 0.85);
    if (drop.z > 0.001)
    {
        vec2 n = clamp (drop.xy, -1.0, 1.0);
        vec3 normal = normalize (vec3 (n, sqrt (max (0.05, 1.0 - dot (n, n)))));
        vec3 far2 = tex (uv - n * 0.17 / shape());
        vec3 through = max (tex (uv - n * 0.07 / shape()) * 1.15, far2 * 0.9) + mist * 0.25 + vec3 (0.03, 0.04, 0.055);
        through *= 1.0 - 0.45 * smoothstep (0.6, 1.0, length (n)) * step (0.0, n.y);
        through += vec3 (pow (max (dot (normal, normalize (vec3 (-0.4, 0.65, 0.65))), 0.0), 40.0)) * 0.75;
        through += (vec3 (0.16, 0.19, 0.23) + mist * 0.5) * smoothstep (0.35, 0.95, -n.y) * smoothstep (1.1, 0.8, length (n));
        c = mix (c, through, drop.z * min (1.0, uAmt * 2.0));
    }
    return c;
}
)GLSL";

// 11: Shockwave: pressure waves that bend the light as they pass, on the beat
inline const char* const kShockwave = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 p = (uv - 0.5) * shape();
    p += vec2 (sin (uClock * 71.0), cos (uClock * 57.0)) * uBeat * uBeat * uAmt * 0.012;   // the camera is shaken
    float r = length (p) + 0.0001;
    vec2 dir = p / r;
    float push = 0.0, bright = 0.0;
    for (int i = 0; i < 3; ++i)
    {
        float age = i == 0 ? 1.0 - uBeat : fract (uClock * 0.75 + float (i) * 0.5);
        float strength = (1.0 - age * 0.7) * (i == 0 ? 1.0 : 0.75);
        float x = (r - age * 1.2) * 17.0;
        push += -x * exp (-x * x) * 2.3 * strength;
        bright += exp (-(x - 0.6) * (x - 0.6) * 3.5) * strength;
    }
    push *= uAmt * 0.12;
    vec3 c = vec3 (tex ((p - dir * push * 1.14) / shape() + 0.5).r, tex ((p - dir * push) / shape() + 0.5).g, tex ((p - dir * push * 0.86) / shape() + 0.5).b);
    c *= 1.0 + clamp (push * 7.0, -0.35, 0.6);   // pressed air gathers the light
    return c + vec3 (0.7, 0.8, 0.95) * bright * uAmt * 0.2;
}
)GLSL";

// 12: Black hole: gravity bends the light round a shadow, with its thin ring of light and a glowing disk of gas
inline const char* const kBlackHole = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 centre = vec2 (0.5) + vec2 (sin (uClock * 0.31), cos (uClock * 0.23)) * 0.04;
    vec2 p = (uv - centre) * shape();
    float r = length (p) + 0.00001;
    float hole = uAmt * 0.14 * (1.0 + uBeat * 0.12) + 0.0001;
    float ring = hole * 2.1;
    vec2 from = p * (1.0 - ring * ring / (r * r));                      // the bending of a point mass
    from = turn (from, uAmt * 1.3 * exp (-r / (hole * 2.5)));            // space dragged round
    vec3 c = vec3 (tex (centre + from * 1.018 / shape()).r, tex (centre + from / shape()).g, tex (centre + from * 0.982 / shape()).b);
    c *= 1.0 + exp (-abs (r - ring) / (hole * 0.6)) * 0.6 * uAmt;
    c *= smoothstep (hole * 0.96, hole * 1.12, r);
    c += vec3 (1.0, 0.82, 0.55) * exp (-abs (r - hole * 1.17) / (hole * 0.06)) * uAmt * 0.85;
    // the disk, seen almost from the side; its far half is lifted over the shadow
    vec2 t = turn (p, -0.16);
    vec2 wide = vec2 (t.x, t.y * 4.0);
    float far1 = length (wide);
    vec2 swirl = turn (wide, uClock * 1.6 + 3.0 * hole / (far1 + 0.01)) / hole;
    float gas = soft (swirl * 2.3) * 0.75 + soft (swirl * 6.5) * 0.55 + 0.15;
    float disk = smoothstep (hole * 1.35, hole * 2.0, far1) * exp (-max (far1 - hole * 2.3, 0.0) / (hole * 1.4));
    if (t.y > 0.0) disk *= smoothstep (hole * 1.0, hole * 1.15, r);
    float arch = exp (-abs (r - hole * 1.5) / (hole * 0.2)) * smoothstep (-0.1, 0.6, t.y / r);
    float side = 1.0 - 0.65 * t.x / (abs (t.x) + hole * 1.5);            // the side coming towards us is brighter
    vec3 hot = mix (vec3 (1.0, 0.4, 0.07), vec3 (1.0, 0.9, 0.7), exp (-max (far1 - hole * 1.5, 0.0) / hole));
    return c + hot * (disk + arch * 0.75) * gas * side * min (1.0, uAmt * 1.5);
}
)GLSL";

// 13: Cracked glass: a pane struck in two places: cracks that run out and ring round, every piece bending the picture its own way
inline const char* const kShatter = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 p = uv * shape();
    vec2 off = vec2 (0.0);
    float crack = 0.0, glint = 0.0, shade = 0.0, powder = 0.0;
    float spell = floor (uClock * 0.22);
    float one = 1.3 / uRes.y;
    for (int h = 0; h < 2; ++h)
    {
        float fh = float (h);
        vec2 hit = vec2 (0.2 + 0.6 * hash (vec2 (spell, fh)), 0.2 + 0.6 * hash (vec2 (fh + 3.0, spell))) * shape();
        vec2 d = p - hit;
        float r = length (d) + 0.0001;
        float reach = uAmt * (h == 0 ? 1.35 : 0.8) * (1.0 + uBeat * 0.15);
        if (r > reach) continue;
        float spokes = 13.0;
        float a = (atan (d.y, d.x) / 6.2831853 + 0.5) * spokes;
        float near1 = 9.0, piece = 0.0, best = -100.0;
        for (int j = -1; j <= 2; ++j)
        {
            float k = floor (a) + float (j);
            float name = mod (k, spokes) + fh * 31.0 + spell * 7.0;
            float at = k + (hash (vec2 (name, 1.0)) - 0.5) * 0.6 + (soft (vec2 (r * 13.0, name * 3.1)) - 0.5) * 0.45;
            near1 = min (near1, abs (a - at) / spokes * 6.2831853 * r);
            if (at <= a && at > best) { best = at; piece = mod (k, spokes); }
        }
        float rings = log (r / 0.025) / log (1.6) + hash (vec2 (piece + fh * 13.0, spell)) * 0.85;
        float ring = floor (rings);
        float across = abs (fract (rings + 0.5) - 0.5) * r * 0.47;
        float edge = floor (rings + 0.5);
        if (hash (vec2 (piece + edge * 17.0, fh + spell + 2.0)) > 0.52 && r > 0.03) near1 = min (near1, across);
        float fade = 1.0 - smoothstep (reach * 0.65, reach, r);
        float catches = 0.12 + 0.88 * smoothstep (0.2, 0.8, soft (p * 11.0 + fh * 5.0 + spell));   // a crack only shines where the light catches it
        crack = max (crack, down (one * 1.25, one * 0.25, near1) * fade * catches);
        glint = max (glint, exp (-near1 / (one * 4.0)) * fade * catches * catches);
        vec2 name2 = vec2 (piece + fh * 17.0, ring + spell * 3.0);
        off += (vec2 (hash (name2), hash (name2 + 5.0)) - 0.5) * 0.065 * uAmt * fade;
        shade += (hash (name2 + 9.0) - 0.5) * 0.45 * uAmt * fade;
        powder = max (powder, exp (-r * 48.0));
    }
    vec3 c = vec3 (tex (uv + off * 1.1 / shape()).r, tex (uv + off / shape()).g, tex (uv + off * 0.9 / shape()).b);
    c *= 1.0 + shade;
    float sparkle = 0.5 + 0.5 * soft (p * 130.0);
    c += vec3 (0.2, 0.25, 0.28) * glint * 0.7;
    c *= 1.0 - 0.35 * down (one * 3.5, one * 1.5, abs (glint - 0.5) * one * 4.0) * step (0.05, glint);   // the dark side of the break
    c = mix (c, vec3 (0.82, 0.9, 0.94) * (0.35 + 0.75 * sparkle), crack * 0.9);
    return mix (c, vec3 (0.85) * (0.35 + 0.8 * soft (p * 260.0)), clamp (powder * 1.3, 0.0, 1.0));
}
)GLSL";

// 14: Zoom blur: the camera lunges forward while the shutter is open
inline const char* const kZoomBlur = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 d = uv - 0.5;
    float reach = uAmt * (0.4 + uBeat * 0.4);
    float jitter = hash (floor (uv * uRes) + uTick);
    vec3 sum = vec3 (0.0);
    float weights = 0.0;
    for (int i = 0; i < 24; ++i)
    {
        float f = (float (i) + jitter) / 24.0, w = 1.0 - f * 0.55;
        float k = 1.0 - f * reach;
        sum += vec3 (tex (0.5 + d * (k - f * 0.012 * uAmt)).r, tex (0.5 + d * k).g, tex (0.5 + d * (k + f * 0.012 * uAmt)).b) * w;
        weights += w;
    }
    return sum / weights * (1.0 + uAmt * 0.6) * (1.0 - uAmt * 0.5 * dot (d, d));
}
)GLSL";

// 15: Fractal fold: the picture is folded into itself again and again
inline const char* const kFold = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 p = (uv - 0.5) * shape();
    float folds = 1.0 + floor (uAmt * 4.0);
    for (int i = 0; i < 5; ++i)
    {
        if (float (i) >= folds) break;
        p = abs (p) - vec2 (0.3, 0.2) * (0.5 + 0.5 * uAmt);
        p = turn (p, uAmt * (0.4 + 0.35 * sin (uClock * 0.4 + float (i))) + uBeat * uAmt * 0.15);
        p *= 1.0 + 0.22 * uAmt;
    }
    return mix (tex (uv), tex (p / shape() + 0.5), min (1.0, uAmt * 2.0));
}
)GLSL";

// 16: Bit crush: the screen of an old machine: big pixels, few colours and an ordered dither
inline const char* const kBitCrush = R"GLSL(
float order2 (vec2 a) { a = floor (a); return fract (a.x / 2.0 + a.y * a.y * 0.75); }
vec3 distort (vec2 uv)
{
    float block = max (1.0, floor ((1.0 + uAmt * uAmt * 14.0 * (0.8 + uBeat * 0.4)) * uRes.y / 720.0));
    vec2 cell = floor (uv * uRes / block);
    vec2 q = (cell + 0.5) * block / uRes;
    float levels = max (1.0, floor (mix (12.0, 1.0, uAmt)));
    float dither = order2 (cell * 0.5) * 0.25 + order2 (cell);
    return floor (tex (q) * levels + dither * min (1.0, uAmt * 1.5) + 0.5 * (1.0 - min (1.0, uAmt * 1.5))) / levels;
}
)GLSL";

// 17: Overdrive: an overloaded video signal: burnt-out lights that bloom, smear to the right and leave dark rims
inline const char* const kOverdrive = R"GLSL(
vec3 distort (vec2 uv)
{
    float gain = 1.0 + uAmt * 3.2 * (0.75 + uBeat * 0.5);
    vec3 own = tex (uv);
    vec3 c = own * gain;
    vec3 tail = vec3 (0.0);
    for (int i = 1; i <= 14; ++i)
    {
        float f = float (i) / 14.0;
        tail += max (tex (uv - vec2 (f * 0.1 * uAmt, 0.0)) * gain - 0.8, 0.0) * (1.0 - f);
    }
    c += tail * 0.2;
    float column = 0.0;
    for (int i = -6; i <= 6; ++i) column += max (lum (tex (uv + vec2 (0.0, float (i) * 0.035))) * gain - 1.1, 0.0);
    c += vec3 (0.8, 0.7, 1.0) * column * 0.045 * uAmt;
    c -= max (lum (tex (uv - vec2 (0.012, 0.0))) - lum (own), 0.0) * 0.9 * uAmt;
    c = max (c, 0.0);
    c = c / (1.0 + max (c - 0.7, 0.0) * 0.85);
    float l = lum (c);
    c = mix (vec3 (l), c, 1.0 + uAmt * 0.45);
    return mix (c, vec3 (l * 1.12), smoothstep (0.7, 1.25, l) * 0.75);
}
)GLSL";

// 18: Print halftone: printed in four inks on paper, every ink with its own screen of dots
inline const char* const kDots = R"GLSL(
float ink (vec2 px, float angle, float size, int which)
{
    vec2 q = turn (px, angle) / size;
    vec3 c = pow (tex (turn ((floor (q) + 0.5) * size, -angle) / uRes), vec3 (0.55));
    float k = 1.0 - max (c.r, max (c.g, c.b));
    float own = which == 0 ? c.r : which == 1 ? c.g : c.b;
    float cover = which == 3 ? k : (1.0 - own - k) / (1.0 - k + 0.001);
    float r = sqrt (clamp (cover, 0.0, 1.0)) * 0.76;
    return down (r + 0.09, r - 0.09, length (fract (q) - 0.5));
}
vec3 distort (vec2 uv)
{
    vec2 px = uv * uRes;
    float size = max (3.0, (4.0 + uAmt * 8.0) * uRes.y / 720.0);
    vec3 paper = vec3 (0.95, 0.92, 0.84) * (0.93 + 0.1 * soft (px * 0.45));
    vec3 c = paper;
    c *= mix (vec3 (1.0), vec3 (0.02, 0.64, 0.9), ink (px + vec2 (1.5, 0.0) * uAmt, 0.26, size, 0));
    c *= mix (vec3 (1.0), vec3 (0.9, 0.06, 0.5), ink (px - vec2 (0.0, 1.5) * uAmt, 1.31, size, 1));
    c *= mix (vec3 (1.0), vec3 (1.0, 0.9, 0.06), ink (px, 0.0, size, 2));
    c *= mix (vec3 (1.0), vec3 (0.13, 0.12, 0.13), ink (px, 0.785, size, 3) * (0.86 + 0.1 * soft (px * 0.21)));
    return mix (tex (uv), c, min (1.0, uAmt * 1.6));
}
)GLSL";

inline const char* filterSource (int filter)   // 1 .. 58
{
    static const char* const s[] = { kDatamosh, kPixelSort, kRgbShred, kSlices, kBlocks, kVhs, kSignalLoss, kRoll, kMelt, kDrip, kShockwave, kBlackHole, kShatter, kZoomBlur, kFold, kBitCrush, kOverdrive, kDots,
                                     kExplode, kDust, kAcid, kBend, kJpeg, kSlit, kRot, kBitRot, kCollapse, kInferno, kTube, kQuad, kInfect, kGlyphs, kFlash,
                                           kThermal, kNightVision, kTeletext, kOilPaint, kSketch, kStainedGlass, kTiles, kRipples, kHeatHaze, kFrosted, kLensFlare, kBokeh, kTiltShift,
                                           kLightLeaks, kEmboss, kRiso, kDroste, kTinyPlanet, kWhirlpool, kInterlace, kLedWall, kColourEcho, kWatercolour, kMagnifier, kFog };
    return s[filter >= 1 && filter <= (int) (sizeof (s) / sizeof (s[0])) ? filter - 1 : 0];
}
} // namespace vis
} // namespace tk
