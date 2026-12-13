#pragma once

// Scenes 23 and 24 of the Visual synth (0.3.186; since 0.3.187 they play 3D animations rendered in Blender, assets/visuals/make_*.py, and the
// drawn figures below are what a graphics card that cannot hold the frames gets): figures drawn with distance fields (GLSL 1.20, after kSceneHead of VisualShaders.h).
//   23 Six-finger hand: a hand with a thumb and five fingers, seen from the front, that closes into a fist and opens again; the fingers fold one
//      after the other (each has three joints that bend towards the viewer), a beat flicks them open, and every finger glows with its own band of the sound.
//   24 The eye: a big eye that slowly opens wide and closes again, and blinks in between; the pupil widens with the bass, the iris shimmers with the
//      sound, and the gaze wanders (a strong beat makes it jump).
namespace tk
{
namespace vis
{
// 23: Six-finger hand
inline const char* const kHand = R"GLSL(
// a rounded cone from a (radius ra) to b (radius rb)
float handCone (vec2 p, vec2 a, vec2 b, float ra, float rb)
{
    vec2 pa = p - a, ba = b - a;
    float h = clamp (dot (pa, ba) / max (dot (ba, ba), 1.0e-6), 0.0, 1.0);
    return length (pa - ba * h) - mix (ra, rb, h);
}
float handBox (vec2 p, vec2 b, float r) { vec2 q = abs (p) - b + r; return length (max (q, 0.0)) + min (max (q.x, q.y), 0.0) - r; }
// one part of the hand on top of what is drawn: a dark body lit at its rim, a neon edge and a little glow around it
void handPart (inout vec3 c, float d, vec3 tint, float lift)
{
    float cover = down (0.003, -0.003, d);
    vec3 body = tint * (0.08 + 0.2 * lift) + tint * exp (min (d, 0.0) * 22.0) * 0.32;
    c = mix (c, body, cover);
    c += tint * (exp (-abs (d) * 150.0) * 0.95 + exp (-max (d, 0.0) * 20.0) * 0.05);
}
// how far digit k (0 the thumb, 1..5 the fingers) is closed: they close one after the other and open again, a beat flicks them open
float handCurl (float k)
{
    float wave = 0.5 - 0.5 * cos (6.2831853 * (uTime * 0.17 - k * 0.04));
    float c = smoothstep (0.12, 0.88, wave);
    c += uBass * 0.06 * sin (uTime * 11.0 + k * 1.7);
    return clamp (c * (1.0 - 0.3 * uBeat), 0.0, 1.0);
}
vec2 handDir (float a) { return vec2 (sin (a), cos (a)); }

vec3 drawn (vec2 p)
{
    p = p * 0.8 + vec2 (0.0, -0.05);
    p /= 1.0 + uBass * 0.05;
    // the dark room behind it: a soft light, a ring that follows the sound, a few sparks
    vec2 q = p - vec2 (0.0, 0.12);
    float r = length (q), ang = atan (q.y, q.x) / 6.2831853 + 0.5;
    vec3 c = pal (0.62 + 0.08 * sin (uTime * 0.1)) * (0.04 + 0.08 * uLevel) * exp (-r * 1.4);
    float ring = abs (r - 0.98 - spec (abs (ang - 0.5) * 1.6) * 0.3);
    c += pal (ang + uTime * 0.03) * exp (-ring * 55.0) * (0.18 + uMid * 0.9);
    c += pal (0.9) * step (0.996, hash (floor (p * 85.0 + floor (uTime * 4.0)))) * (0.12 + uTreble * 1.2);

    vec3 skin = pal (0.08 + 0.04 * sin (uTime * 0.21));
    // the wrist, then the palm with its lines
    handPart (c, handCone (p, vec2 (0.0, -0.42), vec2 (0.0, -1.45), 0.2, 0.23), skin * 0.8, 0.0);
    vec2 pp = p - vec2 (0.0, -0.2);
    pp.x *= 1.0 - 0.18 * (pp.y + 0.25);                 // wider at the knuckles than at the wrist
    float palm = handBox (pp, vec2 (0.33, 0.27), 0.13);
    handPart (c, palm, skin, 0.2);
    float inside = down (0.0, -0.03, palm);
    c += skin * inside * 0.55 * (exp (-abs (length (p - vec2 (0.42, 0.02)) - 0.36) * 260.0) * step (p.x, 0.25)          // the heart line
                                 + exp (-abs (length (p - vec2 (-0.48, -0.42)) - 0.42) * 260.0) * step (-0.3, p.x)      // the life line
                                 + exp (-abs (length (p - vec2 (0.5, -0.5)) - 0.55) * 260.0) * 0.6 * step (p.y, -0.05));

    // the thumb: two joints, it swings in over the palm as it closes
    {
        float ct = handCurl (0.0);
        vec2 a = vec2 (-0.3, -0.25);
        float ang0 = -1.12 + 0.82 * ct;
        vec2 b = a + handDir (ang0) * 0.17 * cos (ct * 0.55);
        vec2 e = b + handDir (ang0 + 0.35 + 0.95 * ct) * 0.14 * cos (ct * 0.9);
        vec3 tint = pal (0.15) * (0.55 + 1.7 * spec (0.04));
        handPart (c, handCone (p, a, b, 0.065, 0.056), tint, sin (ct * 0.55));
        handPart (c, handCone (p, b, e, 0.056, 0.048), tint, sin (ct * 1.4));
        c += tint * exp (-length (p - e) * 70.0) * (0.15 + uTreble * 1.3);
    }
    // the five fingers: three joints each, bent towards the viewer (so a closing finger gets shorter and folds down over the palm)
    for (int i = 1; i <= 5; ++i)
    {
        float k = float (i), cf = handCurl (k), m = k - 3.0;
        float scale = 1.0 - 0.08 * abs (m) - (i == 5 ? 0.07 : 0.0);
        vec2 at = vec2 (-0.27 + (k - 1.0) * 0.135, 0.06 - 0.035 * m * m * 0.25);
        float ang = m * 0.12 * (1.0 + 0.7 * (1.0 - cf));   // spread wide when open
        vec3 tint = pal (0.15 + k * 0.12) * (0.55 + 1.7 * spec (0.04 + k * 0.09));
        float bend = 0.0;
        for (int j = 0; j < 3; ++j)
        {
            float fj = float (j);
            float len = (j == 0 ? 0.19 : j == 1 ? 0.135 : 0.11) * scale;
            bend += cf * (j == 0 ? 1.25 : j == 1 ? 1.55 : 1.25);   // closed: the tip folds down into the palm
            ang -= m * 0.03 * cf;                          // a closing hand draws its fingers together
            vec2 to = at + handDir (ang) * len * cos (bend);
            float ra = 0.05 - fj * 0.005, rb = ra - 0.005;
            handPart (c, handCone (p, at, to, ra, rb), tint, max (sin (bend), 0.0));
            c += tint * exp (-length (p - at) * 110.0) * (0.2 + 0.7 * sin (min (bend, 3.0) * 0.5)) * step (0.5, fj);   // the joints: knuckles stand out as they bend
            if (j == 2) c += tint * exp (-length (p - to) * 70.0) * (0.15 + uTreble * 1.3) * (1.0 - 0.6 * cf);
            at = to;
        }
    }
    return c;
}

// ---- the frames rendered in Blender (0.3.187): 120 frames of 640 x 360 in two sheets (0-65 and 66-119, 6 across, from the top left)
uniform sampler2D uFigA, uFigB;
uniform vec2 uFigSizeA, uFigSizeB;
uniform float uFigPos, uFigOk;
vec3 figTile (float n, vec2 fuv)
{
    fuv = clamp (fuv, vec2 (0.75 / 640.0, 0.75 / 360.0), vec2 (1.0 - 0.75 / 640.0, 1.0 - 0.75 / 360.0));
    float k = n < 65.5 ? n : n - 66.0;
    float col = mod (k, 6.0), row = floor (k / 6.0 + 0.001);
    vec2 px = vec2 ((col + fuv.x) * 640.0, (row + 1.0 - fuv.y) * 360.0);   // (pixels from the top left of the sheet; the texture starts at the bottom)
    if (n < 65.5) return texture2D (uFigA, vec2 (px.x / uFigSizeA.x, 1.0 - px.y / uFigSizeA.y)).rgb;
    return texture2D (uFigB, vec2 (px.x / uFigSizeB.x, 1.0 - px.y / uFigSizeB.y)).rgb;
}
vec3 figAt (vec2 fuv)   // the picture at the moment uFigPos, blended between the two frames round it
{
    float pos = mod (uFigPos, 120.0);
    float n0 = floor (pos), n1 = mod (n0 + 1.0, 120.0);
    return mix (figTile (n0, fuv), figTile (n1, fuv), pos - n0);
}
float figLum (vec2 fuv) { return dot (figAt (fuv), vec3 (0.299, 0.587, 0.114)); }
float figEdge (vec2 fuv)
{
    vec2 d = vec2 (1.5 / 640.0, 1.5 / 360.0);
    return abs (figLum (fuv + vec2 (d.x, 0.0)) - figLum (fuv - vec2 (d.x, 0.0))) + abs (figLum (fuv + vec2 (0.0, d.y)) - figLum (fuv - vec2 (0.0, d.y)));
}
// the rendered figure over a background `bg` that shows where the picture is dark. Detail 0.5 and below: the colours of the render; above it the
// palette takes over (all of it at 1). The music moves its light only a little (the finish adds glow and trails on top).
vec3 figure (vec2 p, vec3 bg, float boost)
{
    vec2 q = p / (1.0 + uBass * 0.05);
    vec2 fuv = vec2 (q.x / 1.7777778 * 0.5 + 0.5, q.y * 0.5 + 0.5);
    if (fuv.x <= 0.0 || fuv.x >= 1.0 || fuv.y <= 0.0 || fuv.y >= 1.0) return bg;
    vec3 t = figAt (fuv);
    float l = dot (t, vec3 (0.299, 0.587, 0.114));
    float e = figEdge (fuv);
    vec3 tint = pal (l * 0.8 + 0.15 + uTime * 0.01) * l * 1.2;
    t = mix (hueTurn (t, uHue), tint, smoothstep (0.5, 1.0, uDetail) * 0.9);
    t *= 0.85 + uBeat * 0.15 + uBass * boost;
    t += pal (0.3 + l + uTime * 0.02) * min (e * 3.0, 1.0) * (0.04 + uTreble * 0.45);
    return t + bg * down (0.12, 0.02, l);
}

vec3 scene (vec2 p)
{
    if (uFigOk < 0.5) return drawn (p);
    vec2 q = p - vec2 (0.0, 0.1);
    float r = length (q), ang = atan (q.y, q.x) / 6.2831853 + 0.5;
    vec3 bg = pal (0.62 + 0.08 * sin (uTime * 0.1)) * (0.04 + 0.1 * uLevel) * exp (-r * 1.2);
    float ring = abs (r - 1.05 - spec (abs (ang - 0.5) * 1.6) * 0.3);
    bg += pal (ang + uTime * 0.03) * exp (-ring * 50.0) * (0.15 + uMid * 0.9);
    bg += pal (0.9) * step (0.996, hash (floor (p * 85.0 + floor (uTime * 4.0)))) * (0.1 + uTreble * 1.2);
    return figure (p, bg, 0.1);
}
)GLSL";

// 24: The eye
inline const char* const kEye = R"GLSL(
// how far the eye is open (0 shut .. 1 wide): slowly open and closed again, a quick blink now and then, a little wider on a beat
float eyeOpen()
{
    float slow = 0.5 + 0.5 * sin (uTime * 0.42 - 1.2);
    float ph = fract (uTime * 0.21 + 0.37);
    float blink = 1.0 - smoothstep (0.9, 0.935, ph) * (1.0 - smoothstep (0.945, 0.985, ph));
    return clamp ((0.08 + 0.92 * smoothstep (0.0, 1.0, slow)) * blink + uBeat * 0.08, 0.0, 1.05);
}
float eyeLine (vec2 p, vec2 a, vec2 b)
{
    vec2 pa = p - a, ba = b - a;
    float h = clamp (dot (pa, ba) / max (dot (ba, ba), 1.0e-6), 0.0, 1.0);
    return length (pa - ba * h);
}

vec3 drawn (vec2 p)
{
    float W = 1.0, H = 0.56;
    float open = eyeOpen();
    float u = p.x / W, shape = max (1.0 - u * u, 0.0);
    float yU = H * open * pow (shape, 0.85) + 0.02 * shape;                 // the edge of the upper lid
    float yL = -H * 0.52 * (0.35 + 0.65 * open) * pow (shape, 0.95) + 0.02 * shape;   // the edge of the lower lid (it moves less)

    // the room: rings that run out from the eye, as wide as the sound
    float rr = length (p * vec2 (0.62, 1.0));
    vec3 c = pal (0.7 + 0.05 * sin (uTime * 0.13)) * (0.03 + 0.05 * uLevel) * exp (-rr * 1.2);
    float waves = 0.5 + 0.5 * sin (rr * 34.0 - uTime * 2.6);
    c += pal (rr * 0.35 + uTime * 0.02) * pow (waves, 6.0) * exp (-rr * 0.9) * (0.06 + uMid * 0.5 + spec (min (rr * 0.5, 1.0)) * 0.6);

    // the lids around the opening: skin with a crease above, a neon edge on both lids
    vec3 skin = pal (0.05) * 0.35;
    float lidZone = down (1.3, 0.8, length (vec2 (u * 0.92, p.y / (H * 1.75))));
    c = mix (c, skin * (0.6 + 0.4 * fbm (p * 3.0)), lidZone * 0.75);
    float crease = yU + 0.14 * shape + 0.06 * (1.0 - open) * shape;
    c += pal (0.12) * exp (-abs (p.y - crease) * 90.0) * 0.35 * shape;
    bool inside = abs (u) < 1.0 && p.y < yU && p.y > yL;
    if (inside)
    {
        // the white of the eye, shaded where the lids cover it, with fine veins towards the corners
        float edge = min (yU - p.y, p.y - yL);
        vec3 col = mix (vec3 (0.86, 0.84, 0.82), pal (0.95) * 0.9 + 0.1, 0.12);
        col *= (0.45 + 0.55 * smoothstep (0.0, 0.16, edge)) * (0.72 + 0.28 * (1.0 - u * u));
        float vein = smoothstep (0.6, 0.68, fbm (p * 7.0 + vec2 (3.1, 0.7))) * u * u;
        col = mix (col, vec3 (0.75, 0.12, 0.14), vein * 0.55);
        // where it looks: a slow wander, a jump on a strong beat
        float jump = floor (uTime * 0.5 + uBeat * 0.4);
        vec2 g = vec2 (0.3 * sin (uTime * 0.37) + 0.12 * sin (uTime * 1.13) + (hash (vec2 (jump, 1.0)) - 0.5) * 0.25 * uBeat,
                       0.07 * sin (uTime * 0.29) + (hash (vec2 (jump, 2.0)) - 0.5) * 0.08 * uBeat);
        g.y = clamp (g.y, yL + 0.1, yU - 0.05);
        float Ri = 0.34, d = length (p - g);
        if (d < Ri)
        {
            float a = atan (p.y - g.y, p.x - g.x);
            float fib = fbm (vec2 (a * 6.0 / 3.14159265 * 3.0, d * 12.0 - uTime * 0.25));
            vec3 iris = pal (0.5 + fib * 0.35 + spec (d / Ri) * 0.25) * (0.35 + 0.95 * fib);
            iris += pal (0.62) * exp (-abs (d - Ri * 0.55) * 40.0) * (0.15 + uBass * 0.9);            // the ring round the pupil
            iris *= 1.0 - 0.75 * smoothstep (Ri * 0.8, Ri, d);                                          // dark at its rim
            float Rp = Ri * clamp (0.3 + 0.28 * uBass + 0.12 * (1.0 - open), 0.25, 0.75);
            iris = mix (iris, vec3 (0.01), down (Rp + 0.01, Rp - 0.01, d));                              // the pupil
            col = mix (col, iris, down (Ri, Ri - 0.012, d));
        }
        col += vec3 (1.0) * exp (-length ((p - g - vec2 (-0.1, 0.11)) * vec2 (1.0, 1.4)) * 32.0) * 0.85;   // the light in it
        col += vec3 (1.0) * exp (-length (p - g - vec2 (0.12, -0.08)) * 70.0) * 0.35;
        col *= 0.4 + 0.6 * smoothstep (0.0, 0.1, yU - p.y);                                            // the shadow of the upper lid
        c = mix (c, col, smoothstep (0.0, 0.006, edge));
    }
    // the edges of the lids, and the lashes along the upper one
    float lids = exp (-abs (p.y - yU) * 140.0) + 0.7 * exp (-abs (p.y - yL) * 160.0);
    c += pal (0.3 + 0.1 * u) * lids * down (1.02, 0.96, abs (u)) * (0.7 + uMid * 0.6);
    float lash = 1.0e3;
    for (int j = 0; j < 26; ++j)
    {
        float t = -0.92 + 1.84 * float (j) / 25.0;
        float s = max (1.0 - t * t, 0.0);
        vec2 at = vec2 (t * W, H * open * pow (s, 0.85) + 0.02 * s);
        vec2 dir = normalize (vec2 (t * 0.75, 0.55 + 0.45 * open));
        float len = (0.07 + 0.08 * s) * (0.6 + 0.4 * open) * (0.75 + 0.5 * hash (vec2 (float (j), 7.0)));
        vec2 mid = at + dir * len * 0.55;
        vec2 tip = mid + normalize (dir + vec2 (t * 0.5, 0.9)) * len * 0.5;   // they curl upwards
        lash = min (lash, min (eyeLine (p, at, mid), eyeLine (p, mid, tip)));
    }
    c += pal (0.32) * exp (-lash * 260.0) * 0.8;
    return c;
}

// ---- the frames rendered in Blender (0.3.187): 120 frames of 640 x 360 in two sheets (0-65 and 66-119, 6 across, from the top left)
uniform sampler2D uFigA, uFigB;
uniform vec2 uFigSizeA, uFigSizeB;
uniform float uFigPos, uFigOk;
vec3 figTile (float n, vec2 fuv)
{
    fuv = clamp (fuv, vec2 (0.75 / 640.0, 0.75 / 360.0), vec2 (1.0 - 0.75 / 640.0, 1.0 - 0.75 / 360.0));
    float k = n < 65.5 ? n : n - 66.0;
    float col = mod (k, 6.0), row = floor (k / 6.0 + 0.001);
    vec2 px = vec2 ((col + fuv.x) * 640.0, (row + 1.0 - fuv.y) * 360.0);   // (pixels from the top left of the sheet; the texture starts at the bottom)
    if (n < 65.5) return texture2D (uFigA, vec2 (px.x / uFigSizeA.x, 1.0 - px.y / uFigSizeA.y)).rgb;
    return texture2D (uFigB, vec2 (px.x / uFigSizeB.x, 1.0 - px.y / uFigSizeB.y)).rgb;
}
vec3 figAt (vec2 fuv)   // the picture at the moment uFigPos, blended between the two frames round it
{
    float pos = mod (uFigPos, 120.0);
    float n0 = floor (pos), n1 = mod (n0 + 1.0, 120.0);
    return mix (figTile (n0, fuv), figTile (n1, fuv), pos - n0);
}
float figLum (vec2 fuv) { return dot (figAt (fuv), vec3 (0.299, 0.587, 0.114)); }
float figEdge (vec2 fuv)
{
    vec2 d = vec2 (1.5 / 640.0, 1.5 / 360.0);
    return abs (figLum (fuv + vec2 (d.x, 0.0)) - figLum (fuv - vec2 (d.x, 0.0))) + abs (figLum (fuv + vec2 (0.0, d.y)) - figLum (fuv - vec2 (0.0, d.y)));
}
// the rendered figure over a background `bg` that shows where the picture is dark. Detail 0.5 and below: the colours of the render; above it the
// palette takes over (all of it at 1). The music moves its light only a little (the finish adds glow and trails on top).
vec3 figure (vec2 p, vec3 bg, float boost)
{
    vec2 q = p / (1.0 + uBass * 0.05);
    vec2 fuv = vec2 (q.x / 1.7777778 * 0.5 + 0.5, q.y * 0.5 + 0.5);
    if (fuv.x <= 0.0 || fuv.x >= 1.0 || fuv.y <= 0.0 || fuv.y >= 1.0) return bg;
    vec3 t = figAt (fuv);
    float l = dot (t, vec3 (0.299, 0.587, 0.114));
    float e = figEdge (fuv);
    vec3 tint = pal (l * 0.8 + 0.15 + uTime * 0.01) * l * 1.2;
    t = mix (hueTurn (t, uHue), tint, smoothstep (0.5, 1.0, uDetail) * 0.9);
    t *= 0.85 + uBeat * 0.15 + uBass * boost;
    t += pal (0.3 + l + uTime * 0.02) * min (e * 3.0, 1.0) * (0.04 + uTreble * 0.45);
    return t + bg * down (0.12, 0.02, l);
}

vec3 scene (vec2 p)
{
    if (uFigOk < 0.5) return drawn (p);
    float rr = length (p * vec2 (0.62, 1.0));
    vec3 bg = pal (0.7 + 0.05 * sin (uTime * 0.13)) * (0.03 + 0.06 * uLevel) * exp (-rr * 1.1);
    float waves = 0.5 + 0.5 * sin (rr * 30.0 - uTime * 2.6);
    bg += pal (rr * 0.35 + uTime * 0.02) * pow (waves, 6.0) * exp (-rr * 0.8) * (0.05 + uMid * 0.5 + spec (min (rr * 0.5, 1.0)) * 0.6);
    return figure (p, bg, 0.12);
}
)GLSL";
} // namespace vis
} // namespace tk
