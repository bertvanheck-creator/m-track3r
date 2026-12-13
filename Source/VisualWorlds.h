#pragma once

// 20 more scenes of the Visual synth (0.3.230), numbers 23 to 42. Each paints with the head of VisualShaders.h in front (spec, hist, pal, hash, vnoise, fbm,
// turn, aspect, down) on coordinates from -1 (bottom) to 1 (top), x by the shape of the screen.
namespace tk
{
namespace vis
{
// 23: Kaleidoscope: glass beads tumbling between mirrors, swelling with the sound
inline const char* const kKaleido = R"GLSL(
vec3 scene (vec2 p)
{
    float n = floor (5.0 + uDetail * 7.0) * 2.0;
    float ts = kv (uKnob.y, 0.0, 1.0, 3.0);
    float r = length (p), a = atan (p.y, p.x) + uTime * 0.08 * ts;
    float slice = 6.2831853 / n;
    a = abs (mod (a, slice) - slice * 0.5);
    vec2 q = r * vec2 (cos (a), sin (a));
    q = turn (q, uTime * 0.15 * ts) * (1.3 - 0.25 * uBass) + vec2 (uTime * 0.12, uTime * 0.05) * kv (uKnob.z, 0.0, 1.0, 3.0);
    vec3 c = pal (r * 0.2 + uTime * 0.02 + 0.5) * 0.04;
    vec3 l = normalize (vec3 (-0.5, 0.65, 0.55));
    // three layers of cut gems, the nearer ones larger and brighter
    for (int i = 0; i < 3; ++i)
    {
        float fi = float (i);
        vec2 g = q * (4.0 - fi * 1.15) + fi * 7.1;
        vec2 id = floor (g), f = fract (g) - 0.5;
        vec2 jit = (vec2 (hash (id), hash (id + 1.7)) - 0.5) * 0.3;
        vec2 d = turn (f - jit, hash (id + 5.0) * 6.28 + uTime * (hash (id + 8.0) - 0.5));
        float sides = 4.0 + floor (hash (id + 2.0) * 4.0);
        float sec = 6.2831853 / sides;
        float face = floor (atan (d.y, d.x) / sec + 0.5);
        float fa = face * sec;
        float poly = dot (d, vec2 (cos (fa), sin (fa)));
        float rad = (0.13 + 0.27 * spec (hash (id + 3.3) * 0.6)) * kv (uKnob.x, 0.4, 1.0, 1.6);
        float gem = down (rad, rad - 0.015, poly);
        vec3 col = pal (hash (id) * 0.35 + fi * 0.18 + uTime * 0.02);
        // every facet has its own tilt, so each catches the light differently
        float inner = step (rad * 0.52, poly);
        vec3 nrm = normalize (vec3 (vec2 (cos (fa), sin (fa)) * inner * 0.9, 1.0 - inner * 0.35));
        float dif = max (dot (nrm, l), 0.0);
        float gloss = pow (max (dot (reflect (-l, nrm), vec3 (0.0, 0.0, 1.0)), 0.0), 18.0);
        float depth = 0.7 + fi * 0.3;
        vec3 stone = col * (0.18 + dif * 0.85 + (1.0 - inner) * 0.2 * (1.0 + dot (d, vec2 (-2.0, 2.0)))) * depth;
        stone += mix (col, vec3 (1.0), 0.6) * (gloss * 0.55 + exp (-abs (poly - rad) * 70.0) * 0.35 + exp (-abs (poly - rad * 0.52) * 110.0) * 0.22) * depth;
        c *= 1.0 - down (rad + 0.12, rad - 0.02, poly) * 0.35;
        c = mix (c, stone, gem * 0.94);
        c += col * exp (-max (poly - rad, 0.0) * 22.0) * (1.0 - gem) * 0.07 * depth;
        float glint = step (kv (uKnob.w, 1.01, 0.8, 0.15), hash (id + 9.0)) * pow (max (sin (uTime * 2.5 + hash (id) * 40.0), 0.0), kv (uKnob.w, 12.0, 12.0, 2.0));
        vec2 gp = f - jit - vec2 (-0.07, 0.08);
        c += vec3 (1.0) * glint * gem * (exp (-abs (gp.x) * 90.0 - abs (gp.y) * 14.0) + exp (-abs (gp.y) * 90.0 - abs (gp.x) * 14.0)) * (0.4 + uTreble) * kv (uKnob.w, 1.0, 1.0, 2.5);
    }
    c += pal (0.15) * exp (-r * 6.0) * (0.3 + uBeat * 0.6);
    return c * (1.0 - 0.35 * smoothstep (0.7, 1.9, r));
}
)GLSL";

// 24: Ridge lines: the last seconds of the spectrum as lines stacked into the distance, the nearer ones hiding the farther
inline const char* const kRidges = R"GLSL(
vec3 scene (vec2 p)
{
    float x = p.x / aspect();
    float n = floor (22.0 + uDetail * 24.0);
    float slide = fract (uTime * kv (uKnob.y, 0.0, 1.5, 5.0));
    vec3 haze = pal (0.55) * (0.055 + uBass * 0.06);
    vec3 c = mix (haze, pal (0.65) * 0.015, smoothstep (0.0, 1.0, p.y));
    vec2 sp = p - vec2 (0.0, 0.62);
    float sunR = length (sp) / kv (uKnob.z, 0.04, 1.0, 3.2);
    c += pal (0.15) * (down (0.13, 0.122, sunR) * 0.55 + exp (-sunR * 5.0) * 0.18) * (1.0 + uBeat * 0.3);
    c += pal (0.9) * stars (p, 30.0, 0.0) * smoothstep (0.3, 0.9, p.y) * (0.2 + uTreble);
    vec3 lines = vec3 (0.0);
    for (int i = 0; i < 48; ++i)
    {
        if (float (i) >= n) break;
        float age = (float (i) + slide) / n;
        float persp = 1.0 - age * 0.45;
        float y0 = -0.95 + (1.0 - pow (1.0 - age, 1.5)) * 1.45;
        float xx = x / persp;
        float env = exp (-xx * xx * 3.5);
        float h = (hist (abs (xx) * 0.55, age) * kv (uKnob.x, 0.08, 0.52, 1.0) + vnoise (vec2 (xx * 18.0, float (i) * 3.1)) * 0.016) * env * persp;
        float yl = y0 + h;
        vec3 col = pal (age * 0.4 + 0.1 + h * 0.6);
        float d = abs (p.y - yl);
        float edge = smoothstep (1.25, 0.7, abs (xx));
        lines += col * halo (d, 0.0038) * (1.0 - age * 0.72) * (0.55 + h * 2.6) * edge * kv (uKnob.w, 0.0, 1.0, 3.0);
        if (p.y < yl && abs (xx) < 1.25)
        {
            // the face of the ridge below its crest: lit near the top, fading into mist
            float below = yl - p.y;
            vec3 face = col * (exp (-below * 26.0) * (0.04 + h * 0.75) + 0.006);
            c = mix (face, haze, age * 0.6);
            break;
        }
    }
    return c + lines;
}
)GLSL";

// 25: Fireworks: rockets burst over the dark, as big as the band that lights them
inline const char* const kFireworks = R"GLSL(
vec3 scene (vec2 p)
{
    float hor = -0.72;
    vec2 q = p;
    float water = step (p.y, hor);
    if (water > 0.5) q = vec2 (p.x + sin (p.y * 90.0 + uTime * 3.0) * 0.012 * (hor - p.y) * 8.0, 2.0 * hor - p.y);
    vec3 c = mix (pal (0.65) * 0.1, pal (0.62) * 0.012, clamp (q.y * 0.6 + 0.4, 0.0, 1.0));
    c += pal (0.9) * stars (q, 26.0, 0.0) * (0.12 + uTreble * 0.3);
    float rays = floor (16.0 + uDetail * 20.0);
    for (int k = 0; k < 8; ++k)
    {
        float fk = float (k);
        float period = (1.9 + fk * 0.21) * kv (uKnob.y, 3.0, 1.0, 0.35);
        float t = uTime / period + fk * 0.29;
        float id = floor (t), age = fract (t) * period - 0.35;
        vec2 at = vec2 ((hash (vec2 (id, fk)) - 0.5) * aspect() * 1.5, 0.0 + hash (vec2 (fk, id + 2.0)) * 0.6);
        vec3 col = pal (hash (vec2 (id, fk + 9.0)));
        if (age < 0.0)
        {
            vec2 rocket = at - vec2 (0.0, -age * 2.2);
            vec2 dr = q - rocket;
            c += mix (col, vec3 (1.0, 0.85, 0.6), 0.6) * (exp (-length (dr) * 120.0) * 1.5 + exp (-abs (dr.x) * 300.0) * step (dr.y, 0.0) * exp (dr.y * 8.0) * 0.6);
            continue;
        }
        float size = (0.2 + 0.8 * spec (hash (vec2 (id, fk + 3.0)) * 0.45)) * kv (uKnob.x, 0.3, 1.0, 1.6);
        vec2 d = q - at;
        d.y += age * age * kv (uKnob.z, 0.0, 0.13, 0.6);
        float r = length (d);
        if (r > size + 0.7) continue;
        float a = atan (d.y, d.x);
        float flash = exp (-age * 9.0);
        c += col * (exp (-r * 5.0) * exp (-age * 2.6) * 0.3) + vec3 (1.0) * exp (-r * 22.0) * flash;
        // two shells, one inside the other, each spark a comet with a thinning tail
        for (int shell = 0; shell < 2; ++shell)
        {
            float fs = float (shell);
            float count = floor (rays * (1.0 - fs * 0.45));
            float sa = (floor (a / 6.2831853 * count + fs * 0.5) + 0.5 - fs * 0.5) / count * 6.2831853;
            float jit = hash (vec2 (sa * 13.0, id + fs));
            float rad = size * (1.0 - fs * 0.45) * (0.82 + 0.3 * jit) * (1.0 - exp (-age * 3.0));
            vec2 dir = vec2 (cos (sa), sin (sa));
            float along = dot (d, dir), side = abs (dot (d, vec2 (-dir.y, dir.x)));
            float behind = rad - along;
            float ahead = step (0.0, behind);
            behind = max (behind, 0.0);   // (a negative value would overflow the exp below into a NaN)
            float tail = ahead * exp (-behind * (9.0 + age * 5.0)) * exp (-side * side * (14000.0 + behind * 60000.0));
            float head = exp (-length (d - dir * rad) * 55.0);
            float twinkle = mix (1.0, step (0.45, fract (age * 9.0 + jit * 7.0)) * 1.6, smoothstep (0.7, 1.1, age));
            float fade = exp (-age * 1.1) * (0.5 + 1.1 * uLevel);
            vec3 sc = fs > 0.5 ? pal (hash (vec2 (id, fk + 9.0)) + 0.33) : col;
            c += mix (sc, vec3 (1.0), 0.45) * head * 2.0 * fade * twinkle + sc * tail * 1.5 * fade * twinkle;
        }
    }
    c += pal (0.1) * uBeat * 0.05;
    if (water > 0.5) c = c * (0.42 - (hor - p.y) * 0.5) + pal (0.65) * 0.012;
    // the skyline in front of it all
    float roof = hor + 0.012 + step (0.45, hash (vec2 (floor (p.x * 14.0), 2.0))) * hash (vec2 (floor (p.x * 14.0), 5.0)) * kv (uKnob.w, 0.0, 0.13, 0.45);
    if (p.y < roof && p.y >= hor)
    {
        float lit = step (0.84, hash (floor (p * vec2 (90.0, 60.0))));
        c = vec3 (0.008) + pal (0.12) * lit * 0.22;
    }
    return c;
}
)GLSL";

// 26: Aurora: curtains of light over a night sky, waving with the middle of the sound
inline const char* const kAurora = R"GLSL(
vec3 aurora (vec2 p)
{
    vec3 c = mix (pal (0.6) * 0.09, pal (0.65) * 0.012, clamp (p.y * 0.8, 0.0, 1.0));
    c += mix (pal (0.9), vec3 (1.0), 0.5) * starField (p, 34.0, uTime * 0.002, uKnob.z) * (0.35 + 0.7 * uTreble) * smoothstep (kv (uKnob.z, -0.1, -0.1, -0.6), 0.5, p.y) * kv (uKnob.z, 1.0, 1.0, 2.0);
    for (int i = 0; i < 5; ++i)
    {
        float fi = float (i);
        float x = p.x * (0.7 + fi * 0.22) + fi * 3.1;
        float fold = fbm (vec2 (x * 0.9 + uTime * 0.04, fi * 4.0));
        float base = -0.02 + fi * 0.11 + 0.16 * sin (x * 1.3 + uTime * kv (uKnob.y, 0.0, 0.3, 1.2) + fi) + 0.3 * (fold - 0.5);
        float dy = p.y - base;
        float band = spec (fract (x * 0.13) * 0.5 + 0.03);
        float curtain = exp (-max (dy, 0.0) * max (kv (uKnob.x, 9.0, 4.6, 2.4) - 2.2 * uMid - band * 1.4, 0.4)) * exp (-max (-dy, 0.0) * 55.0);
        float rays = vnoise (vec2 (x * 26.0 + fold * 14.0, uTime * 0.7));
        rays = 0.3 + 0.7 * rays * rays + 0.4 * vnoise (vec2 (x * 70.0, uTime * 1.4));
        float strength = 0.15 + 0.6 * band + 0.3 * uLevel;
        c += pal (0.3 + fi * 0.04 + dy * 0.45) * curtain * rays * strength * (1.0 - fi * 0.11);
        c += mix (pal (0.3 + fi * 0.04), vec3 (1.0), 0.35) * exp (-abs (dy) * 60.0) * strength * 0.28;
    }
    return c;
}
float auroraHill (float x, float k)
{
    return fbm (vec2 (x * (1.6 + k) + k * 9.0, 1.0));
}
vec3 scene (vec2 p)
{
    float shore = kv (uKnob.w, -0.95, -0.5, -0.12);
    vec3 c;
    if (p.y > shore) c = aurora (p);
    else
    {
        // the still lake mirrors the sky
        float depth = shore - p.y;
        vec2 m = vec2 (p.x + (vnoise (vec2 (p.x * 6.0, p.y * 70.0 + uTime * 1.5)) - 0.5) * (0.01 + depth * 0.12), 2.0 * shore - p.y);
        c = aurora (m) * (0.6 - depth * 0.45) + pal (0.65) * 0.01;
    }
    // two ridges with pine tops, seen against the light, and their mirror images
    float yy = p.y > shore ? p.y : 2.0 * shore - p.y;
    for (int k = 0; k < 2; ++k)
    {
        float fk = float (k);
        float pines = abs (fract (p.x * (22.0 - fk * 8.0)) - 0.5) * 0.05 * (0.4 + hash (vec2 (floor (p.x * (22.0 - fk * 8.0)), fk)));
        float top = shore + 0.2 - fk * 0.13 + 0.18 * (auroraHill (p.x, fk) - 0.5) - pines * (0.4 + fk);
        if (yy < top) c = (pal (0.6) * (0.04 - fk * 0.028) + c * 0.06);
    }
    c += pal (0.4) * exp (-abs (p.y - shore) * 90.0) * 0.08;
    return c;
}
)GLSL";

// 27: Ocean: a sea at night under the moon, the waves raised by the bass
inline const char* const kOcean = R"GLSL(
float sea (vec2 w)
{
    float t = uTime * kv (uKnob.y, 0.0, 1.0, 3.0);
    float h = sin (w.x * 1.3 + w.y * 2.0 - t * 1.6) * 0.4 + sin (-w.x * 2.1 + w.y * 3.3 - t * 2.3) * 0.22;
    h += (fbm (w * vec2 (1.6, 2.4) + vec2 (0.0, -t * 0.7)) - 0.5) * 1.4;
    h += (vnoise (w * vec2 (6.0, 9.0) + vec2 (t, -t * 1.7)) - 0.5) * 0.22;
    return h * (0.3 + 0.7 * uBass + 0.3 * uLevel) * kv (uKnob.x, 0.1, 1.0, 2.5);
}
vec3 oceanSky (vec2 p, vec2 moon)
{
    vec3 c = mix (pal (0.05) * 0.26 + pal (0.55) * 0.06, pal (0.65) * 0.025, smoothstep (0.0, 0.9, p.y));
    float m = length (p - moon), mr = 0.12 * kv (uKnob.z, 0.05, 1.0, 2.5);
    float disc = down (mr, mr * 0.933, m);
    float crater = fbm ((p - moon) * 26.0 * 0.12 / mr + 3.0);
    c += mix (pal (0.15), vec3 (1.0), 0.6) * disc * (0.5 + crater * 0.6) * (1.0 + uBeat * 0.2);
    c += pal (0.15) * (exp (-max (m - mr, 0.0) * 8.0) * 0.28 + exp (-m * 1.8) * 0.12) * (1.0 - disc) * (1.0 + uBeat * 0.4);
    c += pal (0.9) * stars (p, 30.0, 0.0) * (1.0 - disc) * (0.3 + uTreble);
    float cl = fbm (vec2 (p.x * 1.5 + uTime * 0.03, p.y * 5.0));
    float cloud = smoothstep (0.5, 0.8, cl) * smoothstep (0.95, 0.2, p.y);
    c = mix (c, pal (0.55) * 0.06 + pal (0.15) * exp (-m * 3.0) * 0.5, cloud * 0.75);
    return c;
}
vec3 scene (vec2 p)
{
    float hor = 0.05;
    vec2 moon = vec2 (0.35 * aspect(), 0.5);
    if (p.y > hor) return oceanSky (p, moon);
    float depth = hor - p.y + 0.002, z = 0.3 / depth;
    vec2 w = vec2 (p.x * z, z);
    float e = 0.02 + z * 0.006;
    float h = sea (w), hx = sea (w + vec2 (e, 0.0)), hz = sea (w + vec2 (0.0, e));
    float calm = exp (-z * 0.07);
    vec3 n = normalize (vec3 (-(hx - h) / e * 0.28 * calm, 1.0, -(hz - h) / e * 0.28 * calm));
    vec3 v = normalize (vec3 (-p.x * 0.8, depth + 0.12, -1.0));
    vec3 r = reflect (-v, n);
    float fres = 0.05 + 0.95 * pow (1.0 - max (dot (v, n), 0.0), 4.0);
    vec3 refl = oceanSky (vec2 (p.x + r.x * 0.5, hor + abs (r.y) * 0.7 + 0.01), moon);
    vec3 c = mix (pal (0.6) * (0.02 + max (h, 0.0) * 0.045), refl, clamp (fres, 0.0, 1.0));
    // the road of moonlight
    float road = exp (-abs (p.x - moon.x + r.x * 0.35) * (6.0 + depth * 2.0));
    float spark = pow (max (dot (n, normalize (vec3 (0.12, 1.0, 0.55))), 0.0), 60.0);
    c += mix (pal (0.15), vec3 (1.0), 0.4) * road * (spark * 0.7 + 0.08) * (0.55 + uLevel) * kv (uKnob.w, 0.0, 1.0, 3.0);
    return mix (c, pal (0.05) * 0.26 + pal (0.55) * 0.06, exp (-depth * 14.0) * 0.85);
}
)GLSL";

// 28: Sound blob: a turning drop of liquid that bulges where the spectrum is loud
inline const char* const kBlob = R"GLSL(
float blob (vec3 q)
{
    float ts = kv (uKnob.y, 0.0, 1.0, 3.0);
    q.xz = turn (q.xz, uTime * 0.4 * ts);
    q.yz = turn (q.yz, uTime * 0.27 * ts);
    vec3 n = normalize (q + 0.0001);
    float a = atan (n.z, n.x) / 6.2831853 + 0.5, b = acos (clamp (n.y, -1.0, 1.0)) / 3.1415927;
    float s = spec (abs (fract (a * 2.0) * 2.0 - 1.0) * 0.45 + b * 0.2);
    float bump = s * kv (uKnob.x, 0.0, 0.34, 0.8) * (0.5 + 0.5 * sin (b * 12.0 + uTime));
    float ripple = kv (uKnob.z, 0.0, 0.045, 0.16) * sin (q.x * 5.0 + uTime * 2.0) * sin (q.y * 4.0) * sin (q.z * 6.0 - uTime);
    return (length (q) - kv (uKnob.w, 0.35, 0.72, 1.1) - 0.1 * uBass - bump - ripple) * 0.55;
}
vec3 blobRoom (vec3 d)
{
    vec3 c = pal (0.65) * 0.04 + pal (0.12) * exp (-pow (abs (d.y - 0.55) * 3.0, 2.0)) * 0.7;
    c += pal (0.45) * exp (-pow (abs (d.x + 0.75) * 3.0, 2.0)) * 0.55;
    c += pal (0.3) * exp (-pow (abs (d.y + 0.65) * 4.0, 2.0)) * 0.3;
    return c;
}
vec3 scene (vec2 p)
{
    vec3 ro = vec3 (0.0, 0.0, 3.2), rd = normalize (vec3 (p, -1.9));
    float haze = fbm (p * 1.4 + vec2 (uTime * 0.05, 0.0));
    vec3 c = pal (0.65 + haze * 0.2) * (0.012 + 0.07 * haze * haze) + pal (0.7) * 0.05 * exp (-dot (p, p) * 0.6);
    c += pal (0.9) * stars (p, 18.0, uTime * 0.01) * (0.1 + uTreble * 0.4);
    float d = 1.5, best = 9.0;
    bool hit = false;
    for (int i = 0; i < 72; ++i)
    {
        float e = blob (ro + rd * d);
        best = min (best, e);
        if (e < 0.001) { hit = true; break; }
        d += e;
        if (d > 5.0) break;
    }
    if (hit)
    {
        vec3 q = ro + rd * d;
        vec2 k = vec2 (0.004, -0.004);
        vec3 n = normalize (k.xyy * blob (q + k.xyy) + k.yyx * blob (q + k.yyx) + k.yxy * blob (q + k.yxy) + k.xxx * blob (q + k.xxx));
        vec3 l = normalize (vec3 (-0.6, 0.7, 0.5));
        float facing = max (dot (n, -rd), 0.0);
        float dif = dot (n, l) * 0.5 + 0.5, fres = pow (1.0 - facing, 3.0);
        float sp = pow (max (dot (reflect (rd, n), l), 0.0), 60.0);
        // mother of pearl: the colour shifts with the angle you see it at
        vec3 pearl = pal (facing * 0.75 + n.y * 0.15 + uTime * 0.03);
        vec3 milk = mix (pearl, vec3 (0.9), 0.18);
        c = milk * (0.05 + 0.55 * dif * dif);
        c += blobRoom (reflect (rd, n)) * (0.25 + fres * 1.1);
        c += pal (facing * 0.75 + 0.45 + uTime * 0.03) * fres * (0.55 + uBeat * 0.5);
        float crease = clamp (blob (q + n * 0.18) / 0.1, 0.0, 1.0);
        c *= 0.4 + 0.6 * crease;
        c += vec3 (sp * 0.9);
    }
    else c += pal (0.4) * exp (-best * 12.0) * (0.15 + uLevel * 0.4);
    return c;
}
)GLSL";

// 29: Truchet maze: a pattern of quarter circles with light running along it; the tiles turn now and then
inline const char* const kTruchet = R"GLSL(
vec3 scene (vec2 p)
{
    float n = 2.5 + uDetail * 6.0;
    vec2 g = p * n + vec2 (0.0, uTime * kv (uKnob.w, 0.0, 0.3, 1.5));
    vec2 id = floor (g), f = fract (g) - 0.5;
    float flip = step (0.5, hash (id + floor (uTime * kv (uKnob.y, 0.0, 0.5, 3.0) + hash (id) * 3.0)));
    if (flip > 0.5) f.x = -f.x;
    vec2 c1 = f - vec2 (0.5), c2 = f + vec2 (0.5);
    float d1 = abs (length (c1) - 0.5), d2 = abs (length (c2) - 0.5);
    float d = min (d1, d2);
    vec2 cc = d1 < d2 ? c1 : c2;
    float w = kv (uKnob.x, 0.04, 0.13, 0.3) + 0.05 * uBass;
    float across = (length (cc) - 0.5) / w;
    float tube = down (1.0, 0.9, abs (across));
    // a round pipe: its normal from how far across it we are
    float up = sqrt (max (0.0, 1.0 - across * across));
    vec2 out2 = normalize (cc);
    if (flip > 0.5) out2.x = -out2.x;
    vec3 nrm = normalize (vec3 (out2 * across, up + 0.05));
    vec3 l = normalize (vec3 (-0.55, 0.65, 0.55));
    float dif = max (dot (nrm, l), 0.0);
    float gloss = pow (max (dot (reflect (-l, nrm), vec3 (0.0, 0.0, 1.0)), 0.0), 22.0);
    float along = atan (cc.y, cc.x);
    float pulse = pow (0.5 + 0.5 * sin (along * 4.0 - uTime * 4.0 + (id.x + id.y) * 1.7), 3.0);
    float s = spec (hash (id) * 0.7);
    vec3 col = pal (hash (id) * 0.18 + (id.x + id.y) * 0.025 + uTime * 0.03);
    vec3 under = pal (0.65) * (0.018 + 0.02 * vnoise (g * 6.0));
    under *= 1.0 - down (w + 0.16, w - 0.02, abs (length (cc + vec2 (0.06, -0.08)) - 0.5)) * 0.8;
    under += col * exp (-max (d - w, 0.0) * 16.0) * (0.03 + 0.12 * s + pulse * 0.07);
    vec3 pipe = col * (0.05 + 0.4 * dif) + vec3 (gloss) * 0.5 + pal (0.45) * pow (1.0 - up, 2.0) * 0.18;
    pipe += col * down (0.75, 0.0, abs (across)) * pulse * (0.15 + s * 1.5 + uBeat * 0.25) * kv (uKnob.z, 0.0, 1.0, 3.0);
    // a collar where two tiles meet
    float joint = down (0.07, 0.045, 0.5 - max (abs (f.x), abs (f.y)));
    pipe = mix (pipe, vec3 (0.05 + 0.4 * dif) + vec3 (gloss) * 0.4, joint * 0.7);
    return mix (under, pipe, tube) * (1.0 - 0.3 * smoothstep (0.8, 2.0, length (p)));
}
)GLSL";

// 30: Cells: living cells that drift and press against each other, their walls throbbing with the bass
inline const char* const kCells = R"GLSL(
vec3 scene (vec2 p)
{
    vec2 g = p * (2.2 + uDetail * 4.0) * kv (uKnob.x, 0.4, 1.0, 2.2);
    g += (vec2 (vnoise (g * 2.0 + uTime * 0.2), vnoise (g * 2.0 + 5.0 - uTime * 0.2)) - 0.5) * 0.28;   // (soft, uneven walls)
    vec2 i0 = floor (g);
    float d1 = 9.0, d2 = 9.0;
    vec2 near = vec2 (0.0), toward = vec2 (0.0);
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i)
        {
            vec2 id = i0 + vec2 (float (i), float (j));
            vec2 at = id + 0.5 + kv (uKnob.y, 0.0, 0.38, 0.5) * vec2 (sin (uTime * 0.6 + 6.2831853 * hash (id)), cos (uTime * 0.5 + 6.2831853 * hash (id + 2.0)));
            float d = length (g - at);
            if (d < d1) { d2 = d1; d1 = d; near = id; toward = g - at; }
            else if (d < d2) d2 = d;
        }
    float edge = d2 - d1;
    float s = spec (hash (near) * 0.6);
    vec3 col = pal (hash (near) * 0.3 + 0.2 + uTime * 0.01);
    // each cell is a dome of jelly
    float dome = smoothstep (0.02, 0.5, edge);
    vec2 dir = toward / max (d1, 0.001);
    vec3 n = normalize (vec3 (dir * (1.0 - dome) * 1.2, 0.35 + dome));
    vec3 l = normalize (vec3 (-0.5, 0.65, 0.55));
    float dif = max (dot (n, l), 0.0);
    float gloss = pow (max (dot (reflect (-l, n), vec3 (0.0, 0.0, 1.0)), 0.0), 30.0);
    float grains = vnoise (toward * 16.0 + hash (near) * 50.0 + uTime * 0.15);
    vec3 c = col * (0.025 + 0.2 * dif * dome + 0.12 * (1.0 - dome)) * (0.7 + s * 1.2);
    c += col * smoothstep (0.58, 0.85, grains) * dome * (0.08 + s * 0.25);
    // the nucleus with its own skin and light
    vec2 core = toward - dir * 0.0 - vec2 (sin (uTime + hash (near) * 6.0), cos (uTime * 0.8 + hash (near) * 9.0)) * 0.07;
    float cr = length (core);
    float size = (0.13 + 0.07 * s) * kv (uKnob.z, 0.2, 1.0, 2.2);
    vec3 nc = pal (hash (near) * 0.3 + 0.55);
    c = mix (c, nc * (0.18 + 0.55 * s + 0.3 * fbm (core * 18.0)), down (size, size - 0.03, cr) * 0.9);
    c += nc * (exp (-abs (cr - size) * 45.0) * 0.28 + exp (-cr * cr * 90.0) * (0.15 + s * 0.8));
    c += vec3 (gloss) * 0.35 * dome;
    // membranes: a bright thin wall with a soft double edge
    c += mix (pal (0.75), vec3 (1.0), 0.15) * exp (-edge * edge * 900.0) * (0.35 + uBass * 0.8) * kv (uKnob.w, 0.0, 1.0, 3.0);
    c += pal (0.75) * (exp (-edge * 12.0) * 0.14 + exp (-abs (edge - 0.12) * 40.0) * 0.1) * (1.0 + uBass);
    return c * (1.0 - 0.35 * smoothstep (0.7, 2.0, length (p)));
}
)GLSL";

// 31: Lightning: bolts strike through storm clouds, brighter when the music is loud
inline const char* const kLightning = R"GLSL(
float boltX (float y, float id, float k)
{
    return (fbm (vec2 (y * 3.0, id * 7.0 + k * 13.0)) - 0.5) * 0.9 + (vnoise (vec2 (y * 28.0, id + k * 5.0)) - 0.5) * 0.07
         + (vnoise (vec2 (y * 90.0, id * 3.0 + k)) - 0.5) * 0.022;
}
vec3 scene (vec2 p)
{
    float cloud = fbm (p * vec2 (1.4, 2.4) + vec2 (uTime * 0.05, 0.0));
    float cloud2 = fbm (p * vec2 (3.2, 4.5) + vec2 (-uTime * 0.09, cloud * 2.0));
    float dens = smoothstep (0.3, 0.85, cloud * 0.65 + cloud2 * 0.45) * smoothstep (-0.35, 0.5, p.y) * kv (uKnob.y, 0.0, 1.0, 2.5);
    vec3 c = pal (0.65) * (0.02 + 0.07 * smoothstep (-1.0, 0.6, p.y)) + pal (0.6) * dens * 0.08;
    float flash = 0.0;
    float land = -0.74 + 0.16 * (fbm (vec2 (p.x * 2.2, 3.0)) - 0.5);
    for (int k = 0; k < 3; ++k)
    {
        float fk = float (k);
        float t = uTime * kv (uKnob.x, 0.15, 0.9, 3.0) + fk * 0.37;
        float id = floor (t), age = fract (t);
        float on = exp (-age * 6.0) * (0.4 + uLevel + uBeat * 0.6) * (0.8 + 0.2 * step (0.5, fract (age * 11.0)));
        float x0 = (hash (vec2 (id, fk)) - 0.5) * aspect() * 1.4;
        float d = abs (p.x - x0 - boltX (p.y, id, fk));
        float taper = 0.55 + 0.45 * smoothstep (-0.9, 0.6, p.y);
        float bw = kv (uKnob.z, 0.3, 1.0, 4.0);
        float core = exp (-d * d / (0.000016 * taper * bw * bw)) * 1.5 + exp (-d * 75.0 / bw) * 0.5 + exp (-d * 9.0 / bw) * 0.13;
        // branches that leave the trunk, thinner the farther they get, and twigs on those
        for (int b = 0; b < 4; ++b)
        {
            float fb = float (b);
            float by = 0.5 - fb * 0.26 - hash (vec2 (id, fb + fk * 5.0)) * 0.12;
            float len = 0.18 + hash (vec2 (fb, id + 3.0)) * 0.35;
            float down1 = (by - p.y) / len;
            if (down1 < 0.0 || down1 > 1.0) continue;
            float lean = (hash (vec2 (id + fb, 8.0 + fk)) - 0.5) * 2.2;
            float bx = x0 + boltX (by, id, fk) + (by - p.y) * lean + (boltX (p.y + 2.0 + fb, id, fk + 3.0) - boltX (by + 2.0 + fb, id, fk + 3.0)) * 0.55;
            float bd = abs (p.x - bx);
            core += (exp (-bd * bd / (0.000006 * (1.1 - down1))) * 0.8 + exp (-bd * 40.0) * 0.12) * (1.0 - down1);
            float twig = abs (p.x - bx - (boltX (p.y * 2.3 + fb, id, fk + 7.0)) * 0.18 * down1);
            core += exp (-twig * twig / 0.000005) * 0.28 * (1.0 - down1) * down1;
        }
        vec3 light = mix (pal (0.6), vec3 (1.0), 0.45);
        c += light * core * on * step (land, p.y);
        // the flash lights the clouds from inside, strongest near the bolt
        float near = exp (-length ((p - vec2 (x0, 0.6)) * vec2 (1.0, 1.5)) * 2.0);
        c += light * near * dens * on * 0.75 + pal (0.6) * exp (-length (p - vec2 (x0 + boltX (land, id, fk), land)) * 7.0) * on * 0.5;
        flash += on;
    }
    c += pal (0.6) * flash * 0.045 * (0.5 + cloud);
    // rain, and the black land
    vec2 rp = vec2 ((p.x + p.y * 0.18) * 60.0, p.y * 3.0 + uTime * 9.0);
    c += pal (0.55) * step (kv (uKnob.w, 1.01, 0.9, 0.5), hash (floor (rp))) * down (0.25, 0.0, abs (fract (rp.x) - 0.5)) * (0.035 + flash * 0.07) * kv (uKnob.w, 1.0, 1.0, 3.0);
    if (p.y < land) c = pal (0.6) * (0.008 + flash * 0.012);
    c += pal (0.6) * exp (-abs (p.y - land) * 80.0) * flash * 0.1;
    return c;
}
)GLSL";

// 32: Bonfire: flames that leap with the loudness, and sparks rising from them
inline const char* const kBonfire = R"GLSL(
vec3 heat (float t)
{
    vec3 c = mix (vec3 (0.0), vec3 (0.5, 0.03, 0.0), smoothstep (0.0, 0.3, t));
    c = mix (c, vec3 (1.0, 0.34, 0.01), smoothstep (0.3, 0.6, t));
    c = mix (c, vec3 (1.0, 0.76, 0.2), smoothstep (0.6, 0.85, t));
    return mix (c, vec3 (1.0, 0.97, 0.85), smoothstep (0.85, 1.1, t));
}
vec3 scene (vec2 p)
{
    float y = p.y + 0.7;
    float height = (0.9 + 0.8 * uLevel + 0.4 * uBass) * kv (uKnob.x, 0.3, 1.0, 1.8);
    float flick = 0.85 + 0.15 * vnoise (vec2 (uTime * 7.0, 0.0));
    vec3 warm = hueTurn (vec3 (1.0, 0.45, 0.12), uHue);
    // night sky and pines behind
    vec3 c = hueTurn (vec3 (0.006, 0.012, 0.03), uHue) * (1.0 + p.y) + vec3 (0.7) * stars (p, 24.0, 0.0) * smoothstep (0.0, 0.6, p.y) * (0.25 + uTreble * 0.4);
    float tx = floor (p.x * 11.0);
    float tree = -0.28 + hash (vec2 (tx, 3.0)) * 0.42 - abs (fract (p.x * 11.0) - 0.5) * 1.1 + abs (fract (p.y * 17.0)) * 0.025;
    if (p.y < tree && abs (p.x) > 0.45) c = vec3 (0.003, 0.006, 0.006) + warm * 0.02 * flick * exp (-abs (p.x) * 1.0);
    // lit ground
    if (y < 0.0)
    {
        float z = 0.2 / (-y + 0.06);
        float stone = fbm (vec2 (p.x * z * 3.0, z * 5.0));
        c = warm * (0.025 + 0.2 * exp (-length (vec2 (p.x * 0.9, y * 2.6)) * 2.4) * (0.5 + uLevel)) * (0.35 + stone) * flick;
    }
    // three sheets of flame, from the dim wide one behind to the white core
    float fire = 0.0, ft = uTime * kv (uKnob.y, 0.15, 1.0, 2.5);
    vec3 flames = vec3 (0.0);
    for (int i = 0; i < 3; ++i)
    {
        float fi = float (i);
        float lick = fbm (vec2 (p.x * (3.0 + fi) + fi * 4.0, y * 1.7 - ft * (1.5 + fi * 0.5)));
        float x = p.x + (lick - 0.5) * 0.45 * smoothstep (0.0, 0.7, y) - kv (uKnob.w, -0.45, 0.0, 0.45) * max (y, 0.0);
        float n = fbm (vec2 (x * (4.5 + fi * 2.0), y * (2.6 + fi) - ft * (2.2 + fi * 0.7)));
        float body = 1.0 - length (vec2 (x * (1.5 + fi * 0.7 + max (y, 0.0) * 1.7), max (y, 0.0) / (height * (1.0 - fi * 0.2))));
        float f = clamp (body * 1.1 + (n - 0.55) * 1.35, 0.0, 1.0) * smoothstep (-0.04, 0.07, y);
        flames += heat (f * (0.8 + fi * 0.18)) * f * (0.45 + fi * 0.12);
        fire = max (fire, f);
    }
    c = c * (1.0 - fire * 0.8) + hueTurn (flames, uHue);
    c += warm * exp (-length (vec2 (p.x * 0.8, y - 0.15)) * 2.6) * (0.14 + 0.22 * uLevel) * flick;
    // embers that ride the hot air and fall behind
    for (int i = 0; i < 26; ++i)
    {
        float fi = float (i);
        float life = fract (uTime * (0.2 + hash (vec2 (fi, 1.0)) * 0.22) + hash (vec2 (fi, 2.0)));
        vec2 at = vec2 ((hash (vec2 (fi, 3.0)) - 0.5) * 0.45 + sin (life * 7.0 + fi) * 0.16 * life + (hash (vec2 (fi, 4.0)) - 0.5) * 0.5 * life, -0.55 + life * 1.8 - life * life * 0.35);
        vec2 d = (p - at) * vec2 (1.0, 0.55);
        c += mix (warm, vec3 (1.0, 0.8, 0.4), 0.5) * exp (-length (d) * kv (uKnob.z, 220.0, 220.0, 70.0)) * (1.0 - life) * (1.4 + uTreble * 2.0) * kv (uKnob.z, 0.0, 1.0, 3.0);
    }
    // logs with glowing cracks, in a ring of stones
    for (int i = 0; i < 2; ++i)
    {
        float dir = float (i) * 2.0 - 1.0;
        vec2 q = turn (vec2 (p.x, y + 0.01), 0.25 * dir);
        float log1 = down (0.055, 0.045, abs (q.y)) * down (0.47, 0.455, abs (q.x));
        float round1 = sqrt (max (0.0, 1.0 - q.y * q.y / 0.003));
        float crack = smoothstep (0.56, 0.78, fbm (vec2 (q.x * 22.0, q.y * 70.0 + dir * 4.0)));
        vec3 bark = vec3 (0.045, 0.022, 0.012) * round1 + warm * (crack * (0.35 + uBass * 0.9) * exp (-abs (q.x) * 4.0) + 0.1 * max (q.y * 18.0, 0.0));
        c = mix (c, bark, log1);
    }
    for (int i = 0; i < 9; ++i)
    {
        float fi = float (i) - 4.0;
        vec2 d = (p - vec2 (fi * 0.135, -0.79 - 0.02 * cos (fi * 0.7))) * vec2 (1.0, 1.7);
        float r = length (d) - 0.06 - 0.012 * hash (vec2 (fi, 7.0));
        c = mix (c, vec3 (0.03, 0.028, 0.03) + warm * max (d.y * 3.0 - abs (fi) * 0.012, 0.0) * 0.8 * flick, down (0.006, 0.0, r));
    }
    return c;
}
)GLSL";

// 33: Radar: a sweeping beam finds echoes as strong as the bands of the spectrum
inline const char* const kRadar = R"GLSL(
vec3 scene (vec2 p)
{
    float r = length (p), a = atan (p.y, p.x);
    float sweep = uTime * kv (uKnob.x, 0.0, 1.6, 5.0);
    float rel = mod (sweep - a, 6.2831853);
    float inside = down (0.93, 0.92, r);
    float rings = halo (abs (fract (r * 4.0 + 0.5) - 0.5) / 4.0, 0.0025) * 0.35 + halo (min (abs (p.x), abs (p.y)), 0.002) * 0.2;
    float beam = (exp (-rel * kv (uKnob.y, 6.0, 2.2, 0.6)) * 0.75 + exp (-rel * 0.55) * 0.16) * (0.2 + uLevel * 1.0);
    float lead = exp (-rel * r * 90.0) * (0.35 + uLevel * 0.5);
    // the land under the beam: coasts that show up as it passes and fade like phosphor
    float terrain = fbm (turn (p, 0.7) * 3.4 + 2.0);
    float coast = exp (-abs (terrain - 0.56) * 70.0) + smoothstep (0.58, 0.75, terrain) * 0.3 * vnoise (p * 90.0);
    float blips = 0.0;
    for (int i = 0; i < 16; ++i)
    {
        float fi = float (i);
        float era = floor (uTime * 0.1 + hash (vec2 (fi, 9.0)));
        float ba = hash (vec2 (fi, era)) * 6.2831853 - 3.1415927, br = 0.15 + 0.72 * hash (vec2 (era, fi + 1.0));
        float age = mod (sweep - ba, 6.2831853);
        float strength = (0.1 + spec (fi / 16.0 * 0.6) * 3.0) * kv (uKnob.w, 0.0, 1.0, 4.0);
        vec2 at = br * vec2 (cos (ba), sin (ba));
        float dd = length (p - at);
        blips += (exp (-dd * 60.0) * 1.5 + exp (-dd * 18.0) * 0.25) * exp (-age * 0.7) * strength;
        // an echo trail where the contact was on earlier turns
        for (int g = 1; g <= 3; ++g)
        {
            float old = float (g);
            float gd = length (p - at + vec2 (-sin (ba), cos (ba)) * 0.035 * old);
            blips += exp (-gd * 110.0) * exp (-age * 0.5) * strength * 0.35 / old;
        }
        blips += exp (-abs (dd - age * 0.11) * 130.0) * exp (-age * 2.4) * strength * 0.2;
    }
    vec3 green = pal (0.35);
    vec3 c = pal (0.62) * 0.02 + green * 0.045 * inside * (1.0 - r * r * 0.6);
    c += green * (rings * (0.5 + 0.8 * uLevel) + beam + lead + coast * (0.07 + exp (-rel * 0.9) * (0.2 + uBass * 0.4)) * kv (uKnob.z, 0.0, 1.0, 3.0) + blips) * inside;
    c += vec3 (1.0) * max (blips - 0.7, 0.0) * 0.35 * inside;
    // the bezel with its degree marks
    float bezel = step (0.93, r) * down (1.04, 1.03, r);
    float tick = down (0.006, 0.002, abs (fract (a / 6.2831853 * 72.0) - 0.5) * r * 0.0873) * step (0.95, r) * step (r, 0.98 + step (0.5, 1.0 - abs (fract (a / 6.2831853 * 12.0) - 0.5) * 2.0 - 0.38) * 0.03);
    c += bezel * (pal (0.6) * (0.045 + 0.1 * pow (max (dot (p / max (r, 0.001), vec2 (-0.55, 0.83)), 0.0), 3.0))) + green * tick * (0.4 + uLevel * 0.4);
    c += pal (0.4) * (halo (abs (r - 0.93), 0.003) * 0.55 + halo (abs (r - 1.035), 0.002) * 0.25);
    c += green * exp (-r * 14.0) * (0.2 + uBeat * 0.4);
    // glass
    c += vec3 (0.05) * exp (-length ((p - vec2 (-0.35, 0.45)) * vec2 (1.0, 1.6)) * 4.0) * inside;
    return c;
}
)GLSL";

// 34: Gyroscope: rings within rings, each turning about its own axis, thicker with their part of the sound
inline const char* const kGyro = R"GLSL(
float ringId;
float rings (vec3 q)
{
    float best = 9.0, ts = kv (uKnob.y, 0.0, 1.0, 3.0);
    ringId = 0.0;
    for (int k = 0; k < 4; ++k)
    {
        float fk = float (k);
        vec3 r = q;
        r.xy = turn (r.xy, uTime * ts * (0.3 + fk * 0.17) + fk);
        r.yz = turn (r.yz, uTime * ts * (0.23 + fk * 0.11) * (mod (fk, 2.0) < 0.5 ? 1.0 : -1.0) + fk * 0.7);
        float big = 0.95 - fk * 0.2, thin = (0.026 + 0.05 * spec (fk * 0.18 + 0.02)) * kv (uKnob.x, 0.35, 1.0, 2.2);
        vec2 sec = abs (vec2 (length (r.xz) - big, r.y)) - vec2 (thin, thin * 1.5);
        float d = length (max (sec, 0.0)) + min (max (sec.x, sec.y), 0.0) - 0.012;
        if (d < best) { best = d; ringId = fk; }
    }
    float core = length (q) - (0.1 + 0.08 * uBass) * kv (uKnob.z, 0.01, 1.0, 2.5);
    if (core < best) { best = core; ringId = 4.0; }
    return best;
}
vec3 gyroRoom (vec3 d)
{
    vec3 c = pal (0.65) * 0.05;
    c += pal (0.12) * exp (-pow (abs (d.y - 0.5) * 3.2, 2.0)) * 0.9;
    c += pal (0.5) * exp (-pow (abs (d.x - 0.8) * 4.0, 2.0)) * 0.7;
    c += pal (0.32) * exp (-pow (abs (d.y + 0.55) * 5.0, 2.0)) * 0.4;
    c += vec3 (1.0) * pow (max (dot (d, normalize (vec3 (-0.6, 0.55, 0.6))), 0.0), 30.0);
    return c;
}
vec3 scene (vec2 p)
{
    vec3 ro = vec3 (0.0, 0.0, 3.0), rd = normalize (vec3 (p, -1.8));
    float pr = length (p), pa = atan (p.y, p.x);
    float haze = fbm (p * 1.5 + vec2 (0.0, uTime * 0.04));
    vec3 c = pal (0.65) * (0.012 + 0.06 * haze * haze) + pal (0.6) * 0.05 * exp (-pr * pr);
    // a dial of light behind the machine
    float dial = step (0.7, abs (fract (pa / 6.2831853 * 90.0 + uTime * 0.2) - 0.5) * 2.0);
    c += pal (0.5) * (halo (abs (pr - 0.82), 0.0016) * 0.12 + dial * step (0.85, pr) * step (pr, 0.87 + 0.07 * spec (abs (pa) / 3.1415927 * 0.7) + kv (uKnob.w, 0.0, 0.0, 0.3)) * 0.22) * kv (uKnob.w, 0.0, 1.0, 3.0);
    float d = 1.0, aura = 0.0;
    bool hit = false;
    for (int i = 0; i < 72; ++i)
    {
        float e = rings (ro + rd * d);
        aura += exp (-e * 25.0);
        if (e < 0.001) { hit = true; break; }
        d += e;
        if (d > 5.0) break;
    }
    if (hit)
    {
        float id = ringId;
        vec3 q = ro + rd * d;
        vec2 k = vec2 (0.002, -0.002);
        vec3 n = normalize (k.xyy * rings (q + k.xyy) + k.yyx * rings (q + k.yyx) + k.yxy * rings (q + k.yxy) + k.xxx * rings (q + k.xxx));
        vec3 refl = reflect (rd, n);
        float fres = pow (1.0 - max (dot (n, -rd), 0.0), 3.0);
        vec3 metal = pal (id * 0.13 + 0.1);
        float occ = clamp (rings (q + n * 0.12) / 0.12, 0.0, 1.0);
        float brushed = 0.9 + 0.1 * vnoise (vec2 (length (q) * 220.0, id * 3.0));
        c = metal * (0.06 + 0.2 * max (dot (n, vec3 (-0.5, 0.65, 0.55)), 0.0)) + gyroRoom (refl) * mix (metal * 1.3, vec3 (1.0), fres) * (0.35 + 0.65 * occ) * brushed;
        c += metal * fres * 0.35;
        if (id > 3.5) c = mix (pal (0.0), vec3 (1.0), 0.4 + 0.4 * max (dot (n, -rd), 0.0)) * (0.8 + uBeat * 0.6 + uBass * 0.4);
    }
    return c + pal (0.3) * aura * (0.007 + 0.016 * uLevel) + pal (0.1) * exp (-pr * 6.0) * (0.06 + uBass * 0.18) * (hit ? 0.4 : 1.0);
}
)GLSL";

// 35: Moire: circles round three wandering points overlap into shimmering interference
inline const char* const kMoire = R"GLSL(
float moireField (vec2 p)
{
    float f = (24.0 + uDetail * 55.0 + uBass * 12.0) * kv (uKnob.x, 0.3, 1.0, 2.2);
    float t = uTime * kv (uKnob.y, 0.0, 1.0, 3.0);
    vec2 a = vec2 (sin (t * 0.31), cos (t * 0.23)) * 0.5;
    vec2 b = vec2 (cos (t * 0.27 + 1.0), sin (t * 0.19)) * 0.6;
    vec2 e = vec2 (sin (t * 0.17 + 2.0) * aspect() * 0.4, cos (t * 0.21 + 3.0) * 0.3);
    float v = sin (length (p - a) * f) * sin (length (p - b) * f);
    float w = sin (length (p - e) * f * 0.5 - uTime * 2.0);
    return v * 0.65 + w * (0.5 * spec (0.1) * kv (uKnob.w, 0.0, 1.0, 2.0) + kv (uKnob.w, 0.0, 0.0, 0.5));
}
vec3 scene (vec2 p)
{
    float m = moireField (p);
    float e = 0.006;
    vec2 grad = vec2 (moireField (p + vec2 (e, 0.0)) - m, moireField (p + vec2 (0.0, e)) - m) / e;
    // the interference as a surface of liquid: lit from a corner, iridescent by its slope
    vec3 n = normalize (vec3 (-grad * kv (uKnob.z, 0.0, 0.03, 0.1), 1.0));
    vec3 l = normalize (vec3 (-0.5, 0.65, 0.5));
    float dif = max (dot (n, l), 0.0);
    float gloss = pow (max (dot (reflect (-l, n), vec3 (0.0, 0.0, 1.0)), 0.0), 36.0);
    float tilt = 1.0 - n.z;
    vec3 col = pal (m * 0.2 + tilt * 1.1 + uTime * 0.02 + length (p) * 0.08);
    float power = 0.3 + 0.7 * uLevel + 0.3 * spec (0.3);
    vec3 c = col * (0.04 + dif * 0.55) * (0.35 + 0.65 * (0.5 + 0.5 * m)) * power * 1.35;
    c += pal (m * 0.2 + 0.45 + uTime * 0.02) * tilt * 0.9 * power;
    c += mix (col, vec3 (1.0), 0.7) * gloss * 0.8 * power;
    return c * (1.0 - 0.3 * smoothstep (0.7, 1.9, length (p))) + pal (0.2) * 0.02;
}
)GLSL";

// 36: Mandala: rings of petals that open and close with the sound and turn against each other
inline const char* const kMandala = R"GLSL(
vec3 scene (vec2 p)
{
    float r = length (p), a = atan (p.y, p.x);
    vec3 c = pal (0.7) * 0.03 + pal (0.6) * 0.05 * exp (-r * 1.6);
    c += pal (0.9) * stars (turn (p, uTime * 0.02), 20.0, 0.0) * (0.1 + uTreble * 0.5) * smoothstep (0.8, 1.2, r);
    // a fine lace of lines behind the flower
    float lace = abs (sin (a * 24.0 + r * 30.0 - uTime) * sin (a * 24.0 - r * 30.0 + uTime));
    c += pal (0.45) * smoothstep (0.8, 1.0, lace) * exp (-abs (r - 0.98) * kv (uKnob.z, 6.0, 6.0, 0.8)) * (0.06 + uMid * 0.14) * kv (uKnob.z, 0.0, 1.0, 5.0);
    vec2 radial = p / max (r, 0.001);
    // five crowns of petals, the outer one first so the inner ones lie on top
    for (int i = 4; i >= 0; --i)
    {
        float fi = float (i);
        float petals = floor (5.0 + uDetail * 6.0) + fi * 2.0;
        float rot = uTime * kv (uKnob.y, 0.0, 0.15, 0.6) * (mod (fi, 2.0) < 0.5 ? 1.0 : -1.0) + fi;
        float s = spec (fi * 0.15 + 0.03);
        float inner = 0.04 + fi * 0.165;
        float arc = (a + rot) * petals * 0.5;
        float shape = pow (abs (cos (arc)), 0.55);
        float edge = inner + 0.1 + (0.1 + 0.13 * s) * shape * kv (uKnob.x, 0.0, 1.0, 2.0);
        float inside = down (edge + 0.006, edge - 0.002, r);
        // shade the petal below: each crown casts a shadow outward
        c *= 1.0 - exp (-max (r - edge, 0.0) * 28.0) * step (edge, r) * 0.55;
        vec3 col = pal (fi * 0.09 + 0.1 + uTime * 0.01);
        float side = (fract (arc / 3.1415927 + 0.5) - 0.5) * 2.0;
        float k = clamp ((r - inner) / max (edge - inner, 0.001), 0.0, 1.0);
        // a curved enamel petal with a mid rib
        vec2 tang = vec2 (-radial.y, radial.x);
        vec3 n = normalize (vec3 (tang * side * 0.9 + radial * (k - 0.6) * 0.9, 1.0));
        vec3 l = normalize (vec3 (-0.5, 0.65, 0.55));
        float dif = max (dot (n, l), 0.0);
        float gloss = pow (max (dot (reflect (-l, n), vec3 (0.0, 0.0, 1.0)), 0.0), 20.0);
        vec3 petal = col * (0.04 + dif * 0.45) * (0.35 + k * 0.85 + s * 0.4) + vec3 (gloss) * 0.28;
        petal += col * exp (-abs (side) * 18.0) * 0.14 * k;
        c = mix (c, petal, inside);
        vec3 gold = mix (pal (fi * 0.09 + 0.35), vec3 (1.0, 0.85, 0.55), 0.3);
        c += gold * halo (abs (r - edge), 0.0035) * (0.35 + s * 0.7);
        c += gold * halo (abs (r - edge + 0.035), 0.0018) * inside * 0.18;
        float tipA = (floor ((a + rot) / 6.2831853 * petals) + 0.5) / petals * 6.2831853 - rot;
        float tipR = inner + 0.1 + (0.14 + 0.13 * s) * kv (uKnob.x, 0.0, 1.0, 2.0) + 0.025;
        c += mix (pal (fi * 0.09 + 0.6), vec3 (1.0), 0.3) * exp (-length (p - tipR * vec2 (cos (tipA), sin (tipA))) * 130.0) * (0.45 + uBeat);
    }
    // the jewel in the middle
    float jr = kv (uKnob.w, 0.3, 1.0, 2.5);
    float jewel = down ((0.07 + 0.02 * uBass) * jr, (0.062 + 0.02 * uBass) * jr, r);
    vec3 jn = normalize (vec3 (p * 12.0 / jr, 0.6));
    c = mix (c, pal (0.0) * (0.35 + max (dot (jn, normalize (vec3 (-0.5, 0.65, 0.55))), 0.0)), jewel);
    c += vec3 (1.0) * exp (-length (p - vec2 (-0.022, 0.025)) * 110.0) * 0.8;
    c += pal (0.0) * exp (-r * 14.0) * (0.18 + uBass * 0.6);
    return c;
}
)GLSL";

// 37: Nebula: glowing gas folded into itself, stirred by the bass, with stars that twinkle with the high notes
inline const char* const kNebula = R"GLSL(
vec3 scene (vec2 p)
{
    vec2 q = vec2 (fbm (p * 1.1 + uTime * 0.03), fbm (p * 1.1 + vec2 (5.2, 1.3) - uTime * 0.02));
    float v = fbm (p * 1.35 + q * kv (uKnob.x, 0.2, 2.1, 5.0) * (1.0 + 0.6 * uBass) + uTime * 0.02);
    float fine = fbm (p * 4.5 + q * 3.5 - uTime * 0.015);
    float dens = smoothstep (0.32, 0.88, v + (fine - 0.5) * 0.35 + kv (uKnob.y, -0.35, 0.0, 0.3));
    // light inside: two young stars light the gas round them
    vec2 s1 = vec2 (sin (uTime * 0.07) * aspect() * 0.5, 0.25);
    vec2 s2 = vec2 (-0.55 * aspect() * 0.6, -0.35 + 0.1 * cos (uTime * 0.09));
    float sl = kv (uKnob.z, 0.0, 1.0, 2.5);
    float l1 = exp (-length (p - s1) * 2.1) * sl, l2 = exp (-length (p - s2) * 2.6) * sl;
    vec3 c = pal (0.65) * 0.025;
    c += pal (0.9) * (stars (p, 28.0, uTime * 0.006) + 0.5 * stars (p + 4.0, 60.0, uTime * 0.003)) * (0.35 + 0.8 * uTreble);
    c = c * (1.0 - dens * 0.7);
    c += pal (v * 0.35 + q.x * 0.2) * dens * dens * (0.25 + 0.7 * uLevel);
    c += pal (0.12 + fine * 0.2) * dens * l1 * (0.7 + uBeat * 0.7);
    c += pal (0.55 + fine * 0.2) * smoothstep (0.35, 0.75, fine) * l2 * (0.55 + uMid * 0.6);
    // bright rims where a cloud edge faces a star
    float rim = exp (-abs (v + (fine - 0.5) * 0.35 - 0.55) * 28.0);
    c += mix (pal (0.2), vec3 (1.0), 0.25) * rim * (l1 + l2 * 0.6) * 0.5;
    // dark dust in front of it all
    float dust = smoothstep (0.5, 0.72, fbm (p * 2.4 + vec2 (q.y * 3.0, q.x * 2.0) + 11.0));
    c *= 1.0 - min (dust * kv (uKnob.w, 0.0, 0.8, 2.0), 1.0);
    vec2 d1 = p - s1;
    c += mix (pal (0.15), vec3 (1.0), 0.6) * (exp (-length (d1) * 45.0) * (1.1 + uBeat) + exp (-abs (d1.y) * 260.0 - abs (d1.x) * 11.0) * 0.5 + exp (-abs (d1.x) * 260.0 - abs (d1.y) * 11.0) * 0.5);
    c += mix (pal (0.5), vec3 (1.0), 0.6) * exp (-length (p - s2) * 60.0) * (0.8 + uBeat * 0.6);
    return c;
}
)GLSL";

// 38: Wire terrain: a flight low over hills drawn in lines, raised by the bass
inline const char* const kWireTerrain = R"GLSL(
float land (vec2 w)
{
    float h = vnoise (w * 0.22) * 2.2 + vnoise (w * 0.55 + 3.0) * 0.8 + vnoise (w * 1.3 + 7.0) * 0.25;
    return (h - 1.2) * (0.6 + 0.9 * uBass + 0.4 * uLevel) * kv (uKnob.x, 0.1, 1.0, 2.5) + abs (w.x - 0.5) * 0.12;
}
vec3 wireSky (vec2 p)
{
    vec3 c = mix (pal (0.45) * 0.24, pal (0.65) * 0.018, clamp (p.y * 1.3 + 0.1, 0.0, 1.0));
    vec2 sp = p - vec2 (0.0, 0.42);
    float r = length (sp);
    float disc = down (0.2, 0.19, r);
    c = mix (c, pal (0.05 + sp.y * 0.6) * (0.85 + sp.y), disc * step (-0.35, sin (sp.y * 90.0 - uTime * 2.0) + sp.y * 10.0));
    c += pal (0.05) * (exp (-max (r - 0.2, 0.0) * 8.0) * 0.22 + exp (-r * 1.8) * 0.1) * (1.0 - disc) * (1.0 + uBeat * 0.5);
    c += pal (0.9) * stars (p, 30.0, 0.0) * smoothstep (0.25, 0.8, p.y) * (1.0 - disc) * (0.3 + uTreble);
    return c;
}
vec3 scene (vec2 p)
{
    vec3 ro = vec3 (0.5, kv (uKnob.z, 1.1, 1.8, 4.0), uTime * kv (uKnob.y, 0.0, 2.5, 8.0));
    vec3 rd = normalize (vec3 (p.x, p.y - 0.28, 1.5));
    vec3 c = wireSky (p);
    vec3 fogColour = pal (0.45) * 0.2;
    float t = 0.5;
    bool hit = false;
    for (int i = 0; i < 90; ++i)
    {
        vec3 q = ro + rd * t;
        float e = q.y - land (q.xz);
        if (e < 0.01) { hit = true; break; }
        t += max (0.04, e * 0.45);
        if (t > 40.0) break;
    }
    if (hit)
    {
        vec3 q = ro + rd * t;
        vec2 g = abs (fract (q.xz) - 0.5);
        float w = 0.012 + t * 0.004;
        float dx = 0.5 - g.x, dz = 0.5 - g.y;
        float line = exp (-dx * dx / (w * w)) + exp (-dz * dz / (w * w));
        float soft1 = exp (-min (dx, dz) * 11.0);
        float h = land (q.xz);
        float eps = 0.12;
        vec3 n = normalize (vec3 (h - land (q.xz + vec2 (eps, 0.0)), eps, h - land (q.xz + vec2 (0.0, eps))));
        float dif = max (dot (n, normalize (vec3 (-0.35, 0.45, 0.8))), 0.0);
        float rim = pow (1.0 - max (dot (n, -rd), 0.0), 3.0);
        vec3 col = pal (0.3 + h * 0.1);
        c = pal (0.62) * (0.014 + 0.09 * dif) + pal (0.45) * rim * 0.12;
        c += col * (line * (0.55 + uLevel) + soft1 * 0.09) * kv (uKnob.w, 0.0, 1.0, 3.0);
        c = mix (c, fogColour, smoothstep (8.0, 38.0, t));
    }
    c += fogColour * exp (-abs (p.y - 0.27) * 16.0) * (0.2 + uBass * 0.2);
    return c;
}
)GLSL";

// 39: Bubbles: soap bubbles rise in shimmering colours, the bigger the louder their band
inline const char* const kBubbles = R"GLSL(
vec3 bubbleBack (vec2 p)
{
    vec3 c = mix (pal (0.55) * 0.13, pal (0.65) * 0.02, clamp (p.y * 0.5 + 0.5, 0.0, 1.0));
    // soft out-of-focus lights far behind
    for (int i = 0; i < 9; ++i)
    {
        float fi = float (i);
        vec2 at = vec2 ((hash (vec2 (fi, 11.0)) - 0.5) * aspect() * 2.0 + 0.1 * sin (uTime * 0.2 + fi), (hash (vec2 (fi, 12.0)) - 0.5) * 1.8);
        float rad = (0.08 + 0.12 * hash (vec2 (fi, 13.0))) * kv (uKnob.w, 1.0, 1.0, 2.2);
        c += pal (0.15 + hash (vec2 (fi, 14.0)) * 0.4) * down (rad, rad - 0.05, length (p - at)) * (0.03 + 0.07 * spec (hash (vec2 (fi, 15.0)) * 0.4)) * kv (uKnob.w, 0.0, 1.0, 5.0);
    }
    return c;
}
vec3 scene (vec2 p)
{
    vec3 c = bubbleBack (p);
    for (int i = 0; i < 18; ++i)
    {
        float fi = float (i);
        float speed = (0.1 + hash (vec2 (fi, 1.0)) * 0.18) * kv (uKnob.y, 0.0, 1.0, 3.5);
        vec2 at = vec2 ((hash (vec2 (fi, 2.0)) - 0.5) * aspect() * 1.8 + 0.06 * sin (uTime * 1.3 + fi), mod (uTime * speed + hash (vec2 (fi, 3.0)) * 2.8, 2.8) - 1.4);
        float rad = (0.06 + 0.13 * hash (vec2 (fi, 4.0)) * hash (vec2 (fi, 4.0)) + 0.13 * spec (hash (vec2 (fi, 5.0)) * 0.5)) * kv (uKnob.x, 0.35, 1.0, 2.0);
        vec2 d = p - at;
        d *= 1.0 + 0.04 * sin (atan (d.y, d.x) * 2.0 + uTime * 3.0 + fi);
        float r = length (d);
        if (r > rad + 0.02) continue;
        float k = min (r / rad, 1.0);
        float up = sqrt (max (0.0, 1.0 - k * k));
        vec2 dir = d / max (r, 0.001);
        float body = down (rad + 0.004, rad - 0.004, r);
        // soap film: colour bands that depend on the angle and swirl as the film drains
        float film = (1.0 - up) * 1.4 + fbm (dir * k * 2.0 + vec2 (fi, uTime * 0.25)) * 0.9 + d.y / rad * 0.15;
        vec3 sheen = pal (film + fi * 0.07);
        float fres = pow (1.0 - up, 1.6);
        vec3 through = bubbleBack (p - dir * k * k * rad * 0.7) * 1.15;
        vec3 bubble = through + sheen * (fres * 0.85 + 0.07) * kv (uKnob.z, 0.0, 1.0, 2.5);
        c = mix (c, bubble, body);
        c += sheen * exp (-abs (r - rad) * 130.0) * 0.55;
        // the window mirrored at the top left and again faintly at the bottom right
        vec2 w = d / rad - vec2 (-0.42, 0.45);
        c += vec3 (1.0) * exp (-dot (w * vec2 (1.0, 1.5), w * vec2 (1.0, 1.5)) * 30.0) * 0.75 * body;
        vec2 w2 = d / rad - vec2 (0.45, -0.5);
        c += sheen * exp (-dot (w2, w2) * 20.0) * 0.35 * body;
        c += mix (sheen, vec3 (1.0), 0.5) * smoothstep (0.72, 0.9, k) * body * pow (max (dot (dir, vec2 (-0.6, 0.8)), 0.0), 6.0) * 0.4;
    }
    return c;
}
)GLSL";

// 40: Circuit: traces on a board with pulses of current running along them, sent off by the beats
inline const char* const kCircuit = R"GLSL(
vec3 scene (vec2 p)
{
    // the board tilts away from us
    p /= 1.0 + kv (uKnob.x, 0.0, 0.2, 0.6) * p.y;
    float n = 4.0 + uDetail * 9.0;
    vec2 g = p * n + vec2 (uTime * kv (uKnob.y, 0.0, 0.15, 0.8), 0.0);
    vec2 id = floor (g), f = fract (g);
    float w = 0.065;
    float hOn = f.x >= 0.5 ? hash (id) : hash (id - vec2 (1.0, 0.0));
    float vOn = f.y >= 0.5 ? hash (id + 0.37) : hash (id - vec2 (0.0, 1.0) + 0.37);
    float h = step (0.45, hOn) * down (w, w - 0.03, abs (f.y - 0.5));
    float v = step (0.55, vOn) * down (w, w - 0.03, abs (f.x - 0.5));
    float any = max (step (0.45, hash (id)), max (step (0.45, hash (id - vec2 (1.0, 0.0))), max (step (0.55, hash (id + 0.37)), step (0.55, hash (id - vec2 (0.0, 1.0) + 0.37)))));
    float pad = any * down (0.17, 0.13, length (f - 0.5));
    float hole = down (0.065, 0.045, length (f - 0.5));
    float trace = max (max (h, v), pad);
    float sh = spec (hash (vec2 (id.y, 3.0)) * 0.6), sv = spec (hash (vec2 (id.x, 4.0)) * 0.6);
    float ph = exp (-fract (g.x * 0.2 - uTime * 0.9 - hash (vec2 (id.y, 1.0))) * 6.0) * step (0.45, hOn) * (0.3 + sh * 1.5);
    float pv = exp (-fract (g.y * 0.2 - uTime * 0.7 - hash (vec2 (id.x, 2.0))) * 6.0) * step (0.55, vOn) * (0.3 + sv * 1.5);
    float weave = vnoise (g * 14.0);
    vec3 c = pal (0.55) * (0.022 + 0.012 * weave + 0.012 * step (0.5, hash (floor (g * 3.0))));
    // raised copper: lit on its upper side, shadow below
    float bevelH = h * (f.y - 0.5) / w, bevelV = v * (0.5 - f.x) / w;
    vec3 copper = pal (0.12) * (0.2 + 0.16 * (bevelH + bevelV) + 0.04 * weave);
    c = mix (c, copper, trace);
    c += pal (0.1) * pad * down (0.04, 0.0, abs (length (f - 0.5) - 0.14)) * 0.35;
    c = mix (c, vec3 (0.008), hole * pad);
    // pulses of current and the light they throw on the board
    float nearH = exp (-abs (f.y - 0.5) * 9.0), nearV = exp (-abs (f.x - 0.5) * 9.0);
    c += pal (0.05) * (ph * (h + nearH * 0.18) + pv * (v + nearV * 0.18)) * 1.3 * kv (uKnob.z, 0.0, 1.0, 3.0);
    c += pal (0.1) * pad * uBeat * 0.3;
    // chips: black blocks with legs, a shine and a lamp
    vec2 big = floor (g / 5.0), chip = fract (g / 5.0) - 0.5;
    if (hash (big) > kv (uKnob.w, 1.01, 0.62, 0.0))
    {
        vec2 half1 = vec2 (0.2 + 0.06 * hash (big + 2.0), 0.2 + 0.06 * hash (big + 3.0));
        vec2 e = abs (chip) - half1;
        float box = max (e.x, e.y);
        float shadow = down (0.1, 0.0, max (abs (chip.x - 0.05) - half1.x, abs (chip.y + 0.06) - half1.y));
        c *= 1.0 - shadow * 0.6 * step (0.0, box);
        float legs = step (0.5, fract ((abs (e.x) < abs (e.y) ? chip.y : chip.x) * 28.0)) * step (0.0, box) * step (box, 0.045);
        c = mix (c, vec3 (0.2, 0.21, 0.24) * (1.0 + sh), legs);
        if (box < 0.0)
        {
            c = vec3 (0.022) + pal (0.6) * (0.025 * (chip.y / half1.y + 1.0) + 0.012 * vnoise (g * 30.0));
            c += vec3 (0.12) * down (0.012, 0.0, abs (box + 0.012)) * step (0.0, chip.y - chip.x);
            float s = spec (hash (big + 7.0) * 0.6);
            float die = max (abs (chip.x) - half1.x * 0.45, abs (chip.y) - half1.y * 0.45);
            c += pal (0.05 + hash (big) * 0.3) * (halo (abs (die), 0.006) * (0.08 + s * 0.8 + uBeat * 0.15) + step (die, 0.0) * step (0.55, hash (floor (g * 4.0) + floor (uTime * 4.0))) * s * 0.35);
        }
    }
    return c * (1.0 - 0.4 * smoothstep (0.7, 2.0, length (p)));
}
)GLSL";

// 41: DNA helix: two strands winding round each other, their rungs lit by the spectrum
inline const char* const kHelix = R"GLSL(
vec3 scene (vec2 p)
{
    p = turn (p, 0.35 * sin (uTime * 0.1));
    p.y += 0.08 * sin (p.x * 0.8 + uTime * 0.7);
    float wide = (0.4 + 0.08 * uBass) * kv (uKnob.x, 0.3, 1.0, 1.8);
    float freq = (2.4 + uDetail * 2.0) * kv (uKnob.z, 0.35, 1.0, 2.2);
    float haze = fbm (p * 1.6 + vec2 (uTime * 0.05, 0.0));
    vec3 c = pal (0.6 + haze * 0.2) * (0.012 + 0.08 * haze * haze) * (1.3 - min (abs (p.y), 1.0));
    c += pal (0.3) * (stars (p, 18.0, uTime * 0.03) * 0.7 + stars (p + 2.0, 40.0, uTime * 0.012) * 0.4) * (0.3 + uTreble);
    // a second strand far behind, out of focus
    float far1 = wide * 0.55 * sin (p.x * freq * 1.5 - uTime * 0.8);
    c += pal (0.45) * (exp (-abs (p.y - 0.55 - far1 * 0.5) * 22.0) + exp (-abs (p.y + 0.55 + far1 * 0.5) * 22.0)) * 0.055;
    float sp = uTime * kv (uKnob.y, 0.0, 1.4, 5.0);
    float ph = p.x * freq + sp;
    float y1 = wide * sin (ph), y2 = -y1, z1 = cos (ph), z2 = -z1;
    float stepA = kv (uKnob.w, 1.5, 0.52, 0.22);
    float k = floor (ph / stepA);
    float rx = ((k + 0.5) * stepA - sp) / freq;
    float ry = wide * sin ((k + 0.5) * stepA);
    float s = spec (fract (k * 0.137) * 0.7);
    // rungs: two half bars that meet in the middle, shaded as rods
    float rodW = 0.016 + 0.006 * s;
    float u = (p.x - rx) / rodW;
    float rung = down (1.0, 0.75, abs (u)) * step (abs (p.y), abs (ry));
    vec3 rungCol = pal (fract (k * 0.137) * 0.3 + (p.y * sign (ry) > 0.0 ? 0.05 : 0.42));
    vec3 rod = rungCol * (0.12 + 0.55 * sqrt (max (0.0, 1.0 - u * u))) * (0.45 + 1.4 * s) + vec3 (exp (-(u + 0.35) * (u + 0.35) * 14.0) * 0.2);
    rod *= 1.0 - 0.6 * exp (-abs (p.y) * 60.0);
    // the two strands as glossy tubes, the front one larger and brighter
    float slope1 = wide * freq * cos (ph);
    float norm = sqrt (1.0 + slope1 * slope1);
    float t1 = 0.05 + 0.016 * z1, t2 = 0.05 + 0.016 * z2;
    float u1 = (p.y - y1) / norm / t1, u2 = (p.y - y2) / norm / t2;
    float s1 = down (1.0, 0.85, abs (u1)), s2 = down (1.0, 0.85, abs (u2));
    float n1 = sqrt (max (0.0, 1.0 - u1 * u1)), n2 = sqrt (max (0.0, 1.0 - u2 * u2));
    vec3 c1 = pal (0.15) * (0.1 + 0.6 * n1) * (0.65 + 0.35 * z1) + vec3 (exp (-(u1 - 0.4) * (u1 - 0.4) * 18.0) * (0.25 + 0.2 * z1));
    vec3 c2 = pal (0.55) * (0.1 + 0.6 * n2) * (0.65 + 0.35 * z2) + vec3 (exp (-(u2 - 0.4) * (u2 - 0.4) * 18.0) * (0.25 + 0.2 * z2));
    float bead = 0.8 + 0.2 * smoothstep (-0.3, 0.3, sin (ph * 12.0));
    c1 *= bead; c2 *= bead;
    if (z1 < z2) { c = mix (c, c1, s1); c = mix (c, rod, rung); c = mix (c, c2, s2); }
    else         { c = mix (c, c2, s2); c = mix (c, rod, rung); c = mix (c, c1, s1); }
    c += pal (0.15) * exp (-abs (p.y - y1) / norm * 16.0) * (0.09 + 0.07 * z1) + pal (0.55) * exp (-abs (p.y - y2) / norm * 16.0) * (0.09 + 0.07 * z2);
    // joints light up where the rungs meet the strands
    c += mix (rungCol, vec3 (1.0), 0.5) * exp (-length (vec2 (p.x - rx, abs (p.y) - abs (ry))) * 60.0) * (0.2 + s * 1.2);
    return c * (1.0 + uBeat * 0.2);
}
)GLSL";

// 42: Spectrogram: the sound of the last seconds as a waterfall, low notes left, the newest at the top
inline const char* const kSpectrogram = R"GLSL(
vec3 scene (vec2 p)
{
    float x = clamp (p.x / aspect() * 0.5 + 0.5, 0.0, 1.0);
    float y = p.y * 0.5 + 0.5;
    float top = 0.74;
    vec3 c = pal (0.65) * 0.02 * (1.0 - abs (p.y) * 0.5);
    if (y < top)
    {
        // the history as a landscape seen at a slant: wide near the bottom, narrow far up
        float age = (top - y) / top;   // (the newest at the far edge)
        float depth = 1.0 - age;
        float wideness = 1.0 - kv (uKnob.y, 0.0, 0.38, 0.7) * depth;
        float xx = (x - 0.5) / wideness + 0.5;
        if (xx >= 0.0 && xx <= 1.0)
        {
            float fx = pow (xx, 1.4) * 0.92;
            float v = hist (fx, age);
            float v1 = hist (fx + 0.008, age), v2 = hist (fx, max (age - 0.015, 0.0));
            vec3 n = normalize (vec3 ((v - v1) * 5.0, (v - v2) * 5.0, 0.55));
            float lit = max (dot (n, normalize (vec3 (-0.5, 0.65, 0.55))), 0.0);
            vec3 col = pal (v * 0.55 + 0.08);
            c = col * pow (v, kv (uKnob.x, 0.5, 1.35, 3.0)) * (0.7 + lit * 1.2) + pal (0.6) * (0.012 + 0.03 * v);
            c += mix (col, vec3 (1.0), 0.6) * smoothstep (0.72, 1.0, v) * lit * 0.4;
            float iso = abs (fract (v * 8.0) - 0.5);
            c += col * exp (-iso * kv (uKnob.w, 30.0, 30.0, 12.0)) * v * kv (uKnob.w, 0.0, 0.16, 1.0);
            float gx = 0.5 - abs (fract (xx * 10.0) - 0.5), gy = 0.5 - abs (fract (age * 6.0 + uTime * 0.4) - 0.5);
            c += pal (0.6) * (exp (-gx * 90.0) + exp (-gy * 70.0)) * kv (uKnob.z, 0.0, 0.06, 0.45);
            c *= 1.0 - 0.3 * age;
        }
        float rim = min (abs (xx), abs (xx - 1.0)) * wideness * aspect();
        c += pal (0.5) * halo (rim, 0.003) * 0.25;
    }
    else
    {
        // the sound of this moment as a ridge of light standing on the far edge
        float xx = (x - 0.5) / (1.0 - kv (uKnob.y, 0.0, 0.38, 0.7)) + 0.5;
        if (xx >= 0.0 && xx <= 1.0)
        {
            float fx = pow (xx, 1.4) * 0.92;
            float h = spec (fx) * 0.22;
            float up = y - top;
            vec3 col = pal (spec (fx) * 0.55 + 0.08);
            float bar = down (0.38, 0.2, abs (fract (xx * 90.0) - 0.5));
            c += col * step (up, h) * bar * (0.2 + up / max (h, 0.01) * 0.7);
            c += mix (col, vec3 (1.0), 0.4) * halo (abs (up - h), 0.0025) * 0.7;
        }
        c += pal (0.9) * stars (p, 26.0, 0.0) * (0.15 + uTreble * 0.5) * smoothstep (0.55, 0.9, p.y);
    }
    c += pal (0.4) * exp (-abs (y - top) * 130.0) * (0.25 + uBeat * 0.35);
    return c;
}
)GLSL";
} // namespace vis
} // namespace tk
