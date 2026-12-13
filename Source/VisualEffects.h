#pragma once

// 25 more filters of the Visual synth (0.3.229), numbers 34 to 58: cameras and screens, paint and print, lenses and glass, water, air and light,
// and a few that fold the picture into itself. The head of VisualFilters.h comes in front of each (tex, prev, hash, soft, fnoise, lum, turn, shape, down).
namespace tk
{
namespace vis
{
// 34: Thermal camera: a heat camera's colours, sensor noise, a crosshair and the scale
inline const char* const kThermal = R"GLSL(
vec3 heat (float t)
{
    t = clamp (t, 0.0, 1.0);
    vec3 c = mix (vec3 (0.0, 0.0, 0.08), vec3 (0.25, 0.0, 0.55), smoothstep (0.0, 0.2, t));
    c = mix (c, vec3 (0.85, 0.05, 0.35), smoothstep (0.2, 0.42, t));
    c = mix (c, vec3 (1.0, 0.45, 0.0), smoothstep (0.42, 0.65, t));
    c = mix (c, vec3 (1.0, 0.92, 0.2), smoothstep (0.65, 0.85, t));
    return mix (c, vec3 (1.0), smoothstep (0.85, 1.0, t));
}
vec3 distort (vec2 uv)
{
    vec2 e = vec2 (1.0 / 160.0) / shape();   // (a sensor of about 160 x 120: soft)
    float t = 0.0;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i)
            t += lum (tex (uv + vec2 (float (i), float (j)) * e));
    t = pow (t / 9.0, 0.8) * (0.9 + 0.25 * uBass);
    t += (hash (floor (uv * vec2 (213.0, 160.0)) + floor (uClock * 9.0) * 3.7) - 0.5) * 0.06;
    vec3 c = heat (t);
    vec2 p = (uv - 0.5) * shape();
    float hair = down (0.003, 0.0015, abs (p.x)) * step (abs (p.y), 0.035) + down (0.003, 0.0015, abs (p.y)) * step (abs (p.x), 0.035);
    c = mix (c, vec3 (1.0), min (hair, 1.0) * 0.85);
    if (uv.x > 0.962 && uv.x < 0.978 && uv.y > 0.2 && uv.y < 0.8) c = heat ((uv.y - 0.2) / 0.6);
    return mix (tex (uv), c, min (1.0, uAmt * 1.5));
}
)GLSL";

// 35: Night vision: amplified light in green phosphor, grain, bloom round bright things, a round eyepiece
inline const char* const kNightVision = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 p = (uv - 0.5) * shape();
    float l = lum (tex (uv));
    float bloom = 0.0;
    for (int i = 0; i < 8; ++i)
    {
        float a = float (i) * 0.785;
        bloom += lum (tex (uv + vec2 (cos (a), sin (a)) * 0.012 / shape()));
    }
    float v = pow (l, 0.6) * 1.35 + bloom / 8.0 * 0.6;
    v += (hash (floor (uv * uRes / max (1.0, uRes.y / 720.0)) + floor (uClock * 30.0) * 13.0) - 0.5) * 0.3;
    v *= 0.93 + 0.07 * sin (uv.y * uRes.y * 1.4);
    v *= 0.96 + 0.04 * sin (uClock * 53.0);
    vec3 g = vec3 (0.15, 1.0, 0.25) * v;
    g = mix (g, vec3 (0.85, 1.0, 0.85), smoothstep (0.9, 1.4, v));
    float r = length (p);
    g *= down (0.49, 0.43, r) * (1.0 - 0.6 * r);
    return mix (tex (uv), g, min (1.0, uAmt * 1.5));
}
)GLSL";

// 36: Teletext: the page of an old television text service: blocks of 2 x 3 in eight colours, with thin gaps
inline const char* const kTeletext = R"GLSL(
vec3 distort (vec2 uv)
{
    float cols = floor (mix (80.0, 40.0, uAmt));
    vec2 grid = vec2 (cols, floor (cols * 0.625));
    vec2 cell = floor (uv * grid);
    vec2 f = fract (uv * grid);
    vec2 sub = floor (f * vec2 (2.0, 3.0));
    vec3 avg = vec3 (0.0);
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 2; ++i)
            avg += tex ((cell + (vec2 (float (i), float (j)) + 0.5) / vec2 (2.0, 3.0)) / grid);
    avg /= 6.0;
    float top = max (avg.r, max (avg.g, avg.b));
    vec3 ink = step (vec3 (0.55), avg / max (top, 0.001));     // the nearest of the eight colours
    float on = lum (tex ((cell + (sub + 0.5) / vec2 (2.0, 3.0)) / grid));
    vec3 c = (on > 0.16 + 0.14 * hash (cell) && top > 0.12) ? ink : vec3 (0.0);
    vec2 gap = fract (f * vec2 (2.0, 3.0));
    c *= step (0.1, gap.x) * step (0.08, gap.y);
    // the header row blinks on the beat
    if (cell.y == grid.y - 1.0) c = mix (vec3 (0.0, 0.0, 1.0), vec3 (1.0, 1.0, 0.0), step (0.5, hash (vec2 (cell.x, 4.0))) * step (0.2, uBeat));
    return mix (tex (uv), c, min (1.0, uAmt * 2.0));
}
)GLSL";

// 37: Oil paint: a Kuwahara filter (every pixel takes the calmest of four corners round it), brush relief and canvas
inline const char* const kOilPaint = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 st = max (1.0, uRes.y / 540.0) * (1.0 + uAmt * 1.5) / uRes;
    vec3 best = tex (uv);
    float bestV = 1.0e9;
    for (int k = 0; k < 4; ++k)
    {
        vec2 dir = vec2 ((k == 0 || k == 2) ? -1.0 : 1.0, k < 2 ? -1.0 : 1.0);
        vec3 m = vec3 (0.0), s = vec3 (0.0);
        for (int j = 0; j < 4; ++j)
            for (int i = 0; i < 4; ++i)
            {
                vec3 c = tex (uv + dir * vec2 (float (i), float (j)) * st);
                m += c; s += c * c;
            }
        m /= 16.0;
        s = abs (s / 16.0 - m * m);
        float v = s.r + s.g + s.b;
        if (v < bestV) { bestV = v; best = m; }
    }
    vec2 e = st * 1.5;
    float relief = lum (tex (uv + e)) - lum (tex (uv - e));
    vec2 px = uv * uRes / max (1.0, uRes.y / 720.0);
    float canvas = 0.5 + 0.5 * sin (px.x * 1.3) * sin (px.y * 1.3);
    vec3 c = best * (0.96 + relief * 0.7) * (0.94 + 0.08 * canvas);
    c = mix (vec3 (lum (c)), c, 1.2);
    return mix (tex (uv), c, min (1.0, uAmt * 2.0));
}
)GLSL";

// 38: Pencil sketch: outlines and cross-hatching in graphite on paper, redrawn four times a second like a drawn film
inline const char* const kSketch = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 e = max (1.0, uRes.y / 720.0) / uRes;
    float gx = lum (tex (uv + vec2 (e.x, 0.0))) - lum (tex (uv - vec2 (e.x, 0.0)));
    float gy = lum (tex (uv + vec2 (0.0, e.y))) - lum (tex (uv - vec2 (0.0, e.y)));
    float edge = clamp (length (vec2 (gx, gy)) * 4.0, 0.0, 1.0);
    float l = lum (tex (uv));
    vec2 px = uv * uRes / max (1.0, uRes.y / 720.0);
    float redraw = floor (uClock * 4.0);
    vec2 w = px + vec2 (soft (px * 0.05 + redraw), soft (px * 0.05 + redraw + 7.0)) * 3.0;
    float h1 = 0.5 + 0.5 * sin ((w.x + w.y) * 0.9);
    float h2 = 0.5 + 0.5 * sin ((w.x - w.y) * 0.9);
    float shade = 1.0;
    shade -= down (0.25, 0.0, h1) * down (0.7, 0.25, l) * 0.6;
    shade -= down (0.2, 0.0, h2) * down (0.4, 0.1, l) * 0.6;
    shade -= edge * 0.85;
    vec3 paper = vec3 (0.96, 0.94, 0.88) * (0.95 + 0.05 * soft (px * 0.7));
    vec3 c = mix (vec3 (0.18, 0.18, 0.22), paper, clamp (shade, 0.0, 1.0));
    return mix (tex (uv), c, min (1.0, uAmt * 1.6));
}
)GLSL";

// 39: Stained glass: cells of coloured glass between lead, the light flickering through them on the beat
inline const char* const kStainedGlass = R"GLSL(
vec3 distort (vec2 uv)
{
    float n = mix (22.0, 9.0, uAmt);
    vec2 p = uv * shape() * n;
    vec2 i0 = floor (p);
    float d1 = 9.0, d2 = 9.0;
    vec2 best = vec2 (0.0);
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i)
        {
            vec2 id = i0 + vec2 (float (i), float (j));
            vec2 cc = id + 0.5 + (vec2 (hash (id), hash (id + 3.1)) - 0.5) * 0.8;
            float d = length (p - cc);
            if (d < d1) { d2 = d1; d1 = d; best = cc; }
            else if (d < d2) d2 = d;
        }
    vec3 glass = tex (best / (shape() * n));
    glass = mix (vec3 (lum (glass)), glass, 1.7);
    glass *= (0.8 + 0.4 * fnoise (p * 3.0)) * (0.85 + 0.6 * uBeat * hash (best));
    float lead = down (0.08, 0.04, d2 - d1);
    vec3 c = mix (max (glass, 0.0), vec3 (0.03), lead);
    return mix (tex (uv), c, min (1.0, uAmt * 2.0));
}
)GLSL";

// 40: Mosaic tiles: glazed square tiles in a few colours, with grout between them
inline const char* const kTiles = R"GLSL(
vec3 distort (vec2 uv)
{
    float n = mix (90.0, 28.0, uAmt);
    vec2 p = uv * shape() * n;
    vec2 id = floor (p), f = fract (p);
    vec3 col = tex ((id + 0.5) / (shape() * n));
    col = floor (col * 6.0 + 0.5) / 6.0 * (0.9 + 0.2 * hash (id));
    vec2 g = min (f, 1.0 - f);
    float m = min (g.x, g.y);
    vec3 c = col * (0.75 + 0.25 * smoothstep (0.0, 0.2, m));
    c += vec3 (0.25) * pow (max (0.0, 1.0 - length (f - vec2 (0.3, 0.7)) * 2.2), 3.0);
    c = mix (c, vec3 (0.37, 0.36, 0.34), down (0.09, 0.04, m));
    return mix (tex (uv), c, min (1.0, uAmt * 2.0));
}
)GLSL";

// 41: Pond ripples: drops fall on water over the picture; the rings bend it and catch the light
inline const char* const kRipples = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 p = (uv - 0.5) * shape();
    // the surface never lies quite still
    vec2 offs = (vec2 (fnoise (p * 3.0 + uClock * 0.3), fnoise (p * 3.0 + 9.0 - uClock * 0.25)) - 0.5) * 0.6;
    for (int k = 0; k < 7; ++k)
    {
        float period = 1.1 + float (k) * 0.31;
        float t = uClock / period + float (k) * 0.37;
        float n = floor (t);
        float age = fract (t) * period + 0.15;
        vec2 at = (vec2 (hash (vec2 (n, float (k))), hash (vec2 (float (k), n + 4.0))) - 0.5) * shape() * 0.9;
        vec2 d = p - at;
        float r = length (d);
        float front = age * 0.32;
        float wave = sin ((r - front) * 55.0) * exp (-abs (r - front) * 9.0) * exp (-age * 0.9);
        offs += d / (r + 0.001) * wave * 1.6;
    }
    offs *= 0.02 * uAmt * (1.0 + uBeat);
    vec3 c = tex (uv + offs / shape());
    c = mix (c, c * vec3 (0.85, 1.0, 1.05) + vec3 (0.0, 0.02, 0.04), min (1.0, uAmt * 1.2));
    return c + vec3 (0.6, 0.8, 1.0) * max (0.0, offs.x + offs.y) * 9.0;
}
)GLSL";

// 42: Heat haze: hot air rising in front of the picture, strongest low down
inline const char* const kHeatHaze = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 q = uv * vec2 (6.0, 3.0);
    float t = uClock * 1.6;
    vec2 off = vec2 (fnoise (q + vec2 (0.0, -t * 1.4)) - 0.5, fnoise (q * 1.3 + vec2 (3.0, -t * 1.8)) - 0.5);
    float strength = uAmt * (0.6 + 0.7 * (1.0 - uv.y)) * (0.8 + 0.4 * uBass);
    vec3 c = tex (uv + off * 0.035 * strength);
    return mix (c, c * vec3 (1.08, 1.0, 0.88), uAmt * 0.5);
}
)GLSL";

// 43: Frosted glass: every point scattered a little, with a wiped clear streak that wanders
inline const char* const kFrosted = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 px = uv * uRes;
    float r = (4.0 + uAmt * 22.0) * uRes.y / 720.0;
    vec3 c = vec3 (0.0);
    for (int i = 0; i < 12; ++i)
    {
        vec2 h = vec2 (hash (px + float (i) * 7.3), hash (px * 1.3 + float (i) * 3.1));
        c += tex (uv + (h - 0.5) * 2.0 * r / uRes);
    }
    c = c / 12.0 * 1.04 + 0.04;
    vec2 p = (uv - 0.5) * shape();
    float wipe = down (0.12, 0.05, abs (p.y - 0.15 * sin (p.x * 3.0 + uClock * 0.4)));
    return mix (tex (uv), mix (c, tex (uv), wipe * (1.0 - uAmt * 0.5)), min (1.0, uAmt * 3.0));
}
)GLSL";

// 44: Lens flare: bright lights throw coloured ghosts across the lens, a halo and a long blue streak
inline const char* const kLensFlare = R"GLSL(
vec3 bright (vec2 q) { vec3 c = tex (q); return c * max (0.0, lum (c) - 0.55) * 2.5; }
vec3 distort (vec2 uv)
{
    vec2 flip = vec2 (1.0) - uv;
    vec2 g = (vec2 (0.5) - flip) * 0.35;
    vec3 ghosts = vec3 (0.0);
    for (int i = 0; i < 5; ++i)
    {
        vec2 q = flip + g * float (i);
        float w = pow (max (0.0, 1.0 - length (vec2 (0.5) - q) / 0.707), 6.0);
        float h = float (i) * 1.7;
        ghosts += bright (q) * w * (vec3 (0.6) + 0.4 * vec3 (sin (h), sin (h + 2.0), sin (h + 4.0)));
    }
    vec2 hv = normalize (vec2 (0.5) - flip + 0.00001) * 0.45;
    vec3 halo = bright (flip + hv) * pow (max (0.0, 1.0 - length (vec2 (0.5) - (flip + hv)) / 0.707), 5.0) * vec3 (0.6, 0.8, 1.0);
    vec3 streak = vec3 (0.0);
    for (int i = -6; i <= 6; ++i) streak += bright (uv + vec2 (float (i) * 0.035, 0.0)) * (1.0 - abs (float (i)) / 7.0);
    streak *= vec3 (0.3, 0.55, 1.0) * 0.25;
    return tex (uv) + (ghosts * 0.8 + halo + streak) * uAmt * 1.6 * (1.0 + uBeat);
}
)GLSL";

// 45: Bokeh: out of focus, bright points open into discs of light; the focus snaps closer on the beat
inline const char* const kBokeh = R"GLSL(
vec3 distort (vec2 uv)
{
    float radius = uAmt * 0.035 * (1.0 - 0.6 * uBeat);
    vec3 acc = vec3 (0.0);
    float wsum = 0.0;
    for (int i = 0; i < 48; ++i)
    {
        float r = sqrt ((float (i) + 0.5) / 48.0);
        float a = float (i) * 2.39996;
        vec3 s = tex (uv + vec2 (cos (a), sin (a)) * r * radius / shape());
        float w = 1.0 + pow (lum (s), 4.0) * 14.0;
        acc += s * w;
        wsum += w;
    }
    return acc / wsum;
}
)GLSL";

// 46: Tilt-shift: only a band is sharp, the rest blurred, the colours of a toy: the world looks like a model
inline const char* const kTiltShift = R"GLSL(
vec3 distort (vec2 uv)
{
    float focus = 0.5 + 0.12 * sin (uClock * 0.2);
    float blur = smoothstep (0.06, 0.45, abs (uv.y - focus)) * uAmt * 0.014;
    vec3 acc = vec3 (0.0);
    for (int i = 0; i < 16; ++i)
    {
        float a = float (i) * 2.39996, r = sqrt ((float (i) + 0.5) / 16.0);
        acc += tex (uv + vec2 (cos (a), sin (a)) * r * blur / shape());
    }
    vec3 c = acc / 16.0;
    c = mix (vec3 (lum (c)), c, 1.0 + 0.7 * uAmt);
    return (c - 0.5) * (1.0 + 0.3 * uAmt) + 0.5;
}
)GLSL";

// 47: Light leaks: warm light that got into the camera drifts over the film
inline const char* const kLightLeaks = R"GLSL(
vec3 distort (vec2 uv)
{
    vec3 c = tex (uv);
    float t = uClock * 0.15;
    vec2 p = uv * shape();
    vec3 leak = vec3 (0.0);
    for (int k = 0; k < 3; ++k)
    {
        vec2 at = vec2 (soft (vec2 (t + float (k) * 3.0, 1.0)), soft (vec2 (2.0, t * 0.8 + float (k) * 5.0))) * shape() * 1.4 - 0.2;
        float d = length ((p - at) * vec2 (0.6, 1.0));
        vec3 tint = k == 0 ? vec3 (1.0, 0.35, 0.05) : (k == 1 ? vec3 (1.0, 0.1, 0.25) : vec3 (1.0, 0.75, 0.3));
        leak += tint * exp (-d * d * 3.0);
    }
    leak = min (leak * uAmt * (0.8 + 0.5 * uBeat), vec3 (1.0));
    c = vec3 (1.0) - (vec3 (1.0) - c) * (vec3 (1.0) - leak);
    return mix (c, c * vec3 (1.04, 0.98, 0.9), uAmt);
}
)GLSL";

// 48: Embossed metal: the picture pressed into brushed steel, lit by a lamp that circles
inline const char* const kEmboss = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 e = 1.5 * max (1.0, uRes.y / 720.0) / uRes;
    float hx = lum (tex (uv + vec2 (e.x, 0.0))) - lum (tex (uv - vec2 (e.x, 0.0)));
    float hy = lum (tex (uv + vec2 (0.0, e.y))) - lum (tex (uv - vec2 (0.0, e.y)));
    vec3 n = normalize (vec3 (-hx * 6.0, -hy * 6.0, 1.0));
    vec3 light = normalize (vec3 (cos (uClock * 0.7), sin (uClock * 0.7), 0.8));
    float diff = max (dot (n, light), 0.0);
    float spec = pow (max (dot (reflect (-light, n), vec3 (0.0, 0.0, 1.0)), 0.0), 24.0);
    float brushed = 0.92 + 0.08 * soft (vec2 (uv.x * 6.0, uv.y * uRes.y * 0.7));
    vec3 c = (vec3 (0.6, 0.62, 0.66) * (0.25 + 0.8 * diff) + spec * (0.8 + uBeat)) * (0.8 + 0.3 * lum (tex (uv))) * brushed;
    return mix (tex (uv), c, min (1.0, uAmt * 1.6));
}
)GLSL";

// 49: Risograph: printed in two inks (fluorescent pink and blue) on a grainy drum, the two layers slipping apart
inline const char* const kRiso = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 px = floor (uv * uRes / max (1.0, uRes.y / 720.0));
    float frame = floor (uClock * 2.0);
    vec2 slip = (vec2 (soft (vec2 (uClock * 0.7, 1.0)), soft (vec2 (2.0, uClock * 0.6))) - 0.5) * 0.012 * uAmt;
    vec3 a = tex (uv + slip), b = tex (uv - slip);
    float pink = clamp ((a.r - a.b * 0.4) * 1.2 + (1.0 - lum (a)) * 0.25, 0.0, 1.0);
    float blue = clamp ((1.0 - lum (b)) * 1.1 - b.r * 0.3 + b.b * 0.3, 0.0, 1.0);
    float pinkOn = step (hash (px * 0.7 + frame), pink * 0.95);
    float blueOn = step (hash (px * 0.9 + 17.0 + frame), blue * 0.95);
    vec3 c = vec3 (0.97, 0.95, 0.9);
    c *= mix (vec3 (1.0), vec3 (1.0, 0.28, 0.6), pinkOn);
    c *= mix (vec3 (1.0), vec3 (0.0, 0.47, 0.75), blueOn);
    return mix (tex (uv), c, min (1.0, uAmt * 1.8));
}
)GLSL";

// 50: Droste: the picture holds itself, which holds itself, and the camera zooms in for ever
inline const char* const kDroste = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 p = uv - 0.5;
    float scale = 0.62 - 0.12 * uAmt;
    p *= pow (scale, fract (uClock * 0.18 * (0.5 + uAmt)));
    float m = max (abs (p.x), abs (p.y)) * 2.0;
    float level = floor (log (max (m, 0.0001)) / log (scale));
    p /= pow (scale, level);
    vec3 c = tex (p + 0.5);
    float edge = max (abs (p.x), abs (p.y)) * 2.0;
    c = mix (c, vec3 (0.95), smoothstep (0.962, 0.982, edge));
    c *= 0.8 + 0.2 * down (1.0, 0.8, edge);
    return mix (tex (uv), c, min (1.0, uAmt * 2.0));
}
)GLSL";

// 51: Tiny planet: the picture wrapped round a point, its bottom edge in the middle, turning slowly
inline const char* const kTinyPlanet = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 p = (uv - 0.5) * shape();
    float a = atan (p.y, p.x) / 6.2831853 + 0.25 + uClock * 0.02;
    vec2 q = vec2 (abs (fract (a) * 2.0 - 1.0), clamp (length (p) * 1.9, 0.0, 1.0));
    return mix (tex (uv), tex (q), min (1.0, uAmt * 1.5));
}
)GLSL";

// 52: Whirlpool: the middle of the picture is twisted round, harder with the bass
inline const char* const kWhirlpool = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 p = (uv - 0.5) * shape();
    float r = length (p);
    float a = uAmt * (3.0 + 3.0 * uBass + 2.0 * uBeat) * exp (-r * 2.8) * (0.6 + 0.4 * sin (uClock * 0.5));
    return tex (turn (p, a) / shape() + 0.5);
}
)GLSL";

// 53: Interlace: every other line is a moment older and has not moved along yet, as on a television picture that was not deinterlaced
inline const char* const kInterlace = R"GLSL(
vec3 distort (vec2 uv)
{
    float lineH = max (1.0, floor (uRes.y / 360.0));
    float row = floor (uv.y * uRes.y / lineH);
    vec3 now = tex (uv);
    if (mod (row, 2.0) < 0.5) return now;
    float shift = (soft (vec2 (row * 0.05, uClock * 3.0)) - 0.5) * 0.03 * uAmt + uBeat * 0.012 * uAmt;
    vec3 older = mix (prev (uv + vec2 (shift, 0.0)), tex (uv + vec2 (shift * 2.0, 0.0)), 0.5);
    return mix (now, older, min (1.0, uAmt * 1.5));
}
)GLSL";

// 54: LED wall: the picture on a wall of round lights with dark gaps, a few dead ones
inline const char* const kLedWall = R"GLSL(
vec3 distort (vec2 uv)
{
    float n = mix (110.0, 40.0, uAmt);
    vec2 g = uv * shape() * n;
    vec2 id = floor (g), f = fract (g) - 0.5;
    vec3 c = floor (tex ((id + 0.5) / (shape() * n)) * 7.0 + 0.5) / 7.0;
    float d = length (f);
    float led = down (0.42, 0.32, d);
    vec3 col = c * (led * 1.25 + exp (-d * d * 9.0) * 0.35) + vec3 (0.02) * (1.0 - led);
    if (hash (id) > 0.997) col *= 0.08;
    return mix (tex (uv), col, min (1.0, uAmt * 2.0));
}
)GLSL";

// 55: Colour echo: red is now, green and blue lag behind, so everything that moves leaves coloured trails
inline const char* const kColourEcho = R"GLSL(
vec3 distort (vec2 uv)
{
    vec3 now = tex (uv);
    vec3 old = prev (uv + vec2 (0.004, 0.002) * uAmt);
    float keep = 0.55 + 0.4 * uAmt;
    vec3 c = vec3 (now.r, mix (now.g, old.g, keep * 0.85), mix (now.b, old.b, keep));
    return mix (now, c, min (1.0, uAmt * 2.0));
}
)GLSL";

// 56: Watercolour: flat washes of pigment on rough paper, dark where the paint dried at the edges
inline const char* const kWatercolour = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 px = uv * uRes / max (1.0, uRes.y / 720.0);
    vec2 warp = (vec2 (fnoise (px * 0.012), fnoise (px * 0.012 + 7.0)) - 0.5) * 0.02 * uAmt;
    vec3 c = vec3 (0.0);
    for (int i = 0; i < 8; ++i)
    {
        float a = float (i) * 0.785;
        c += tex (uv + warp + vec2 (cos (a), sin (a)) * 0.004 / shape());
    }
    c = floor (c / 8.0 * 5.0 + soft (px * 0.02)) / 5.0;
    float edge = abs (lum (tex (uv + warp + vec2 (0.003, 0.0))) - lum (tex (uv + warp - vec2 (0.003, 0.0))))
               + abs (lum (tex (uv + warp + vec2 (0.0, 0.003))) - lum (tex (uv + warp - vec2 (0.0, 0.003))));
    vec3 paper = vec3 (0.98, 0.96, 0.92) * (0.94 + 0.06 * fnoise (px * 0.3));
    vec3 wash = mix (vec3 (1.0), c * 1.1 + 0.05, 0.85);
    vec3 col = paper * wash * (1.0 - min (edge * 1.5, 0.6));
    return mix (tex (uv), col, min (1.0, uAmt * 1.8));
}
)GLSL";

// 57: Magnifier: a lens wanders over the picture and blows up what is under it; it swells on the beat
inline const char* const kMagnifier = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 p = (uv - 0.5) * shape();
    vec2 at = vec2 (sin (uClock * 0.37) * 0.45 * shape().x, cos (uClock * 0.29) * 0.22);
    float lens = 0.24 + 0.14 * uAmt + 0.04 * uBeat;
    vec2 d = p - at;
    float r = length (d);
    float k = min (r / lens, 1.0);
    vec2 q = at + d / (1.0 + uAmt * 2.5) * (1.0 + 0.8 * k * k);
    vec3 inside = tex (q / shape() + 0.5) * (1.0 - 0.35 * pow (k, 6.0));
    inside += vec3 (0.3) * pow (max (0.0, 1.0 - length (d / lens - vec2 (-0.35, 0.35)) * 2.5), 2.0);
    vec3 outside = tex (uv) * (1.0 - exp (-max (r - lens, 0.0) * 25.0) * 0.5);
    vec3 c = r < lens ? inside : outside;
    float rim = down (0.02, 0.008, abs (r - lens));
    c = mix (c, vec3 (0.12, 0.11, 0.1) + vec3 (0.6) * max (0.0, -d.x / lens), rim);
    return mix (tex (uv), c, min (1.0, uAmt * 3.0));
}
)GLSL";

// 58: Fog: banks of mist drift past, thicker low down, lit by the bright parts of the picture
inline const char* const kFog = R"GLSL(
vec3 distort (vec2 uv)
{
    vec3 c = tex (uv);
    vec2 p = uv * shape();
    float t = uClock * 0.08;
    float f1 = fnoise (p * 2.0 + vec2 (t * 2.0, 0.0));
    float f2 = fnoise (p * 4.5 + vec2 (-t * 3.0, t));
    float fog = clamp ((f1 * 0.7 + f2 * 0.3) * 1.3 - 0.2 + (1.0 - uv.y) * 0.3, 0.0, 1.0) * uAmt;
    vec3 glow = vec3 (0.0);
    for (int i = 0; i < 6; ++i)
    {
        float a = float (i) * 1.047;
        glow += tex (uv + vec2 (cos (a), sin (a)) * 0.06 / shape());
    }
    vec3 mist = vec3 (0.6, 0.65, 0.72) * 0.4 + glow / 6.0 * 0.8;
    return mix (c, mist, fog * 0.9);
}
)GLSL";
} // namespace vis
} // namespace tk
