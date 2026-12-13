#pragma once

// The destructive filters of the Visual synth (0.3.170): they do not only bend the picture, they break it down. Filters 19 and up; the head of
// VisualFilters.h comes in front of each. Several of them eat their own earlier output (`prev`), so that the damage piles up.
namespace tk
{
namespace vis
{
// 19: Pixel explosion: the picture bursts into splinters that tumble towards the camera and fall
inline const char* const kExplode = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 p = (uv - 0.5) * shape();
    float burst = uAmt * (0.25 + 0.75 * max (uBeat, 0.5 + 0.5 * sin (uClock * 2.2)));
    float size = mix (0.012, 0.05, uAmt);
    float flying = min (1.0, burst * 3.0);
    vec2 base = floor (p / (1.0 + burst * 1.3) / size);
    vec3 c = tex (uv) * (1.0 - min (1.0, burst * 2.2)) * 0.8;
    float front = 0.0;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i)
        {
            vec2 id = base + vec2 (float (i), float (j));
            float depth = hash (id + 4.0);
            vec2 home = (id + 0.5) * size;
            vec2 at = home * (1.0 + burst * (0.5 + depth * 1.6)) + (vec2 (hash (id), hash (id + 9.0)) - 0.5) * burst * 0.09;
            at.y -= burst * burst * depth * 0.18;
            vec2 local = turn (p - at, (hash (id + 2.0) - 0.5) * burst * 9.0) / (1.0 + burst * depth * 1.8);
            float face = cos ((hash (id + 6.0) - 0.5) * burst * 15.0 + uClock * (hash (id + 8.0) - 0.5) * 7.0 * burst);
            local.x /= max (abs (face), 0.18);
            float splinter = max (abs (local.x), abs (local.y)) + abs (local.x + local.y * (hash (id + 1.0) - 0.5) * 2.4) * 0.45 * flying;
            if (splinter < size * (0.5 + 0.12 * flying) && depth > front)
            {
                front = depth;
                float light1 = mix (1.0, 0.25 + 0.95 * abs (face) + depth * 0.35, flying);
                c = tex ((home + local) / shape() + 0.5) * light1 + vec3 (pow (abs (face), 14.0) * 0.22 * flying * hash (id + 3.0));
            }
        }
    return c;
}
)GLSL";

// 20: Disintegrate: the picture crumbles to dust that blows away
inline const char* const kDust = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 p = uv * shape();
    float n = soft (p * 5.0 + vec2 (-uClock * 0.35, floor (uClock * 0.25) * 7.0)) * 0.7 + soft (p * 19.0 - uClock) * 0.3;
    float gone = smoothstep (n - 0.12, n + 0.05, uAmt * (0.75 + uBeat * 0.3));
    vec3 now = tex (uv);
    if (gone < 0.01) return now;
    vec2 grain = floor (uv * uRes / 2.0);
    vec2 wind = vec2 (-0.016 - 0.03 * hash (grain + uTick), 0.012 + (soft (p * 8.0 + uClock) - 0.5) * 0.05) * (0.4 + uAmt);   // blown sideways, falling
    vec3 dust = prev (uv + wind) * (0.9 + 0.12 * hash (grain.yx + uTick));
    vec3 seed = now * step (0.86 - uAmt * 0.12, hash (grain + floor (uClock * 24.0))) * 1.5;
    return mix (now, max (dust - 0.012, seed), gone);
}
)GLSL";

// 21: Film burn: the film catches in the projector: it blisters, turns brown and burns through to the white of the lamp
inline const char* const kAcid = R"GLSL(
float burning (vec2 p, vec2 start, float radius, float cycle)
{
    return length (p - start) + (fnoise (p * 4.0 + cycle * 7.0) - 0.5) * 0.45 + (fnoise (p * 15.0 - cycle) - 0.5) * 0.11 - radius;
}
vec3 distort (vec2 uv)
{
    float cycle = floor (uClock * 0.28), age = fract (uClock * 0.28);
    vec2 p = uv * shape();
    float radius = uAmt * (0.14 + age * 0.45 + uBeat * 0.05);
    float e = burning (p, vec2 (0.15 + 0.7 * hash (vec2 (cycle, 1.0)), 0.15 + 0.7 * hash (vec2 (cycle, 2.0))) * shape(), radius, cycle);
    e = min (e, burning (p, vec2 (hash (vec2 (cycle, 3.0)), hash (vec2 (cycle, 4.0))) * shape(), radius * 0.6, cycle + 3.0));
    float close = exp (-abs (e) * 11.0);
    vec2 warp = (vec2 (fnoise (p * 9.0 + uClock * 0.7), fnoise (p * 9.0 - uClock * 0.7 + 9.0)) - 0.5) * close * 0.07 * uAmt;
    vec3 film = tex (uv + warp);
    film = mix (film, film * vec3 (0.55, 0.26, 0.08) + vec3 (0.12, 0.04, 0.0), down (0.24, 0.05, e) * min (1.0, uAmt * 2.0));
    // blisters in the hot film
    vec2 cell = p * 34.0 + cycle, id = floor (cell), f = fract (cell) - 0.5 - (vec2 (hash (id), hash (id + 3.0)) - 0.5) * 0.5;
    float size = hash (id + 5.0) * 0.45 * down (0.2, 0.02, e) * step (0.0, e);
    if (size > 0.08)
    {
        float bubble = down (size, size - 0.07, length (f));
        float shine = down (size * 0.55, 0.0, length (f + vec2 (0.12, -0.12) * size * 2.0));
        film += vec3 (0.85, 0.5, 0.18) * bubble * (0.2 + 0.8 * shine) * 0.65;
    }
    film *= 1.0 - down (0.045, 0.0, e) * 0.7 * step (0.0, e);                       // the charred rim
    film += vec3 (1.0, 0.42, 0.05) * exp (-abs (e) * 52.0) * min (1.0, uAmt * 2.5);
    if (e < 0.0) film = mix (vec3 (1.0, 0.6, 0.16), vec3 (0.98, 0.93, 0.82), smoothstep (0.0, 0.1, -e)) * (0.92 + 0.08 * fnoise (p * 7.0 + uClock * 2.0));
    float leak = pow (soft (vec2 (uv.x * 1.6 + uClock * 0.35, uv.y * 0.9 - uClock * 0.2)), 2.0) * smoothstep (0.2, 1.0, abs (uv.x - 0.5) * 2.0);
    film += vec3 (1.0, 0.3, 0.04) * leak * uAmt * 0.75;
    film *= 1.0 + (hash (vec2 (uTick, 2.0)) - 0.5) * 0.18 * uAmt;
    float scratch = step (abs (uv.x - hash (vec2 (uTick, 8.0))), 0.0014) * step (hash (vec2 (uTick, 9.0)), uAmt * 0.8);
    film = mix (film, vec3 (0.85, 0.8, 0.68), scratch * 0.55);
    return film;
}
)GLSL";

// 22: Data bending: the picture read back as a damaged raw file: wrong line lengths, shifted bytes
inline const char* const kBend = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 size = floor (uRes / 2.0);
    vec2 px = floor (uv * size);
    float spell = floor (uClock * 2.0);
    float chunk = floor (uv.y * (3.0 + floor (hash (vec2 (spell, 3.0)) * 9.0)));
    float bad = step (hash (vec2 (chunk, spell)), uAmt * 0.95);
    if (bad < 0.5) return tex (uv);
    float wrong = floor ((hash (vec2 (chunk, spell + 1.0)) - 0.5) * size.x * 0.12 * uAmt) + floor (uBeat * uAmt * 7.0);
    float at = px.y * (size.x + wrong) + px.x + floor (hash (vec2 (chunk, spell + 2.0)) * size.x * 3.0);
    float gap = floor (1.0 + hash (vec2 (chunk, spell + 4.0)) * size.x * 0.09 * uAmt);
    vec3 c;
    for (int k = 0; k < 3; ++k)
    {
        float i = at + float (k) * gap;
        vec2 q = (vec2 (mod (i, size.x), mod (floor (i / size.x), size.y)) + 0.5) / size;
        vec3 s = tex (q);
        c[k] = k == 0 ? s.r : k == 1 ? s.g : s.b;
    }
    float kind = hash (vec2 (chunk, spell + 6.0));
    if (kind < 0.25) c = fract (c * (1.5 + uAmt * 3.0));
    else if (kind < 0.4) c = c.brg;
    else if (kind < 0.5) c = abs (c - tex (uv).gbr);
    return c;
}
)GLSL";

// 23: JPEG rot: real over-compression (every block turned into a few cosine waves and rounded off coarsely), in a file that is also broken
inline const char* const kJpeg = R"GLSL(
float wave1 (float k, float x) { return k < 0.5 ? 0.5 : cos (3.1415927 * k * (x + 0.5) / 4.0) * 0.7071068; }
vec3 distort (vec2 uv)
{
    float mb = max (8.0, floor ((8.0 + uAmt * 16.0) * uRes.y / 720.0));
    vec2 px = uv * uRes, id = floor (px / mb), size = ceil (uRes / mb);
    float spell = floor (uClock * 2.5);
    float from = floor (hash (vec2 (id.y, spell + 1.0)) * size.x);
    bool lost = hash (vec2 (id.y, spell)) < uAmt * 0.3 && id.x >= from;
    vec2 src = id;
    if (lost) src.x = mod (id.x + floor ((hash (vec2 (id.y, spell + 2.0)) - 0.5) * 24.0), size.x);
    vec2 at = fract (px / mb) * 4.0 - 0.5;
    vec3 s[16];
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) s[y * 4 + x] = tex ((src + (vec2 (float (x), float (y)) + 0.5) / 4.0) * mb / uRes);
    float rough = 0.015 + uAmt * uAmt * 0.42;
    vec3 sum = vec3 (0.0);
    for (int v = 0; v < 4; ++v)
        for (int u = 0; u < 4; ++u)
        {
            vec3 k = vec3 (0.0);
            for (int y = 0; y < 4; ++y)
                for (int x = 0; x < 4; ++x) k += s[y * 4 + x] * wave1 (float (u), float (x)) * wave1 (float (v), float (y));
            float coarse = rough * (1.0 + float (u + v) * 1.1);
            vec3 q = toYiq (k);
            q.x = floor (q.x / coarse + 0.5) * coarse;
            q.yz = floor (q.yz / (coarse * 2.2) + 0.5) * coarse * 2.2;
            sum += toRgb (q) * wave1 (float (u), at.x) * wave1 (float (v), at.y);
        }
    // the colour is stored at half the size
    vec2 big = floor (src / 2.0) * 2.0;
    vec3 shared1 = (tex ((big + 0.5) * mb / uRes) + tex ((big + 1.5) * mb / uRes) + tex ((big + vec2 (1.5, 0.5)) * mb / uRes) + tex ((big + vec2 (0.5, 1.5)) * mb / uRes)) * 0.25;
    vec3 q = toYiq (sum);
    q.yz = mix (q.yz, floor (toYiq (shared1).yz / (rough * 0.5) + 0.5) * rough * 0.5, uAmt * 0.8);
    if (lost) q += vec3 ((hash (vec2 (id.y, spell + 5.0)) - 0.5) * 0.7, (vec2 (hash (vec2 (id.y, 1.0 + spell)), hash (vec2 (id.y, 2.0 + spell))) - 0.5) * 0.6) * uAmt;
    return mix (tex (uv), toRgb (q), min (1.0, uAmt * 1.6));
}
)GLSL";

// 24: Slit scan: only a travelling band is up to date, the rest is stretched out of older moments
inline const char* const kSlit = R"GLSL(
vec3 distort (vec2 uv)
{
    float band = fract (uClock * 0.55);
    float away = abs (uv.y - band);
    float fresh = 1.0 - smoothstep (0.01, 0.03 + (1.0 - uAmt) * 0.4, away);
    vec2 pull = vec2 (sin (uv.y * 37.0 + uClock * 3.0) * 0.012 + sin (uv.y * 7.0 - uClock) * 0.025 * (1.0 + uBeat), sign (uv.y - band) * -0.006) * uAmt;
    vec3 old = prev (uv + pull);
    vec3 now = tex (uv + vec2 (sin (uv.y * 11.0 + uClock * 4.0) * 0.14 * uAmt, 0.0));
    return mix (mix (old, now, (1.0 - uAmt) * 0.5 + 0.02), now, fresh);
}
)GLSL";

// 25: Flow rot: the picture is dragged round along its own outlines until it is paint
inline const char* const kRot = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 e = vec2 (4.0) / uRes;
    vec2 slope = vec2 (lum (prev (uv + vec2 (e.x, 0.0))) - lum (prev (uv - vec2 (e.x, 0.0))),
                       lum (prev (uv + vec2 (0.0, e.y))) - lum (prev (uv - vec2 (0.0, e.y))));
    vec2 swirl = vec2 (sin (uv.y * 14.0 + uClock * 1.3) + sin (uv.y * 41.0 - uClock), cos (uv.x * 17.0 - uClock * 1.1) + sin (uv.x * 33.0 + uClock));
    vec2 drag = (vec2 (-slope.y, slope.x) * 0.085 + swirl * 0.0045) * uAmt * (0.7 + uBeat * 0.9);
    vec3 old = prev (uv + drag / shape());
    old += (old - prev (uv + drag / shape() + e)) * 0.12 * uAmt;
    vec3 now = tex (uv);
    float fresh = clamp (0.03 + pow (1.0 - uAmt, 2.0) * 0.8, 0.0, 1.0);
    return max (mix (old, now, fresh), now * 0.5);
}
)GLSL";

// 26: Bit rot: a damaged picture file: from some byte on, bits are flipped, bytes shifted or pieces repeated, line after line
inline const char* const kBitRot = R"GLSL(
vec3 distort (vec2 uv)
{
    float unit = max (1.0, floor (uRes.y / 360.0 + 0.5));
    vec2 size = floor (uRes / unit);
    vec2 px = floor (vec2 (uv.x, 1.0 - uv.y) * uRes / unit);
    float spell = floor (uClock * 3.0);
    float index = px.y * size.x + px.x, total = size.x * size.y;
    vec3 c = tex (uv);
    for (int i = 0; i < 7; ++i)
    {
        float k = float (i);
        if (hash (vec2 (k, spell)) > uAmt * 0.95 + uBeat * 0.1) continue;
        float start = floor (hash (vec2 (k + 1.0, spell)) * total);
        float len = size.x * (3.0 + hash (vec2 (k + 2.0, spell)) * 60.0 * uAmt);
        float d = index - start;
        if (d < 0.0 || d > len) continue;
        float kind = hash (vec2 (k + 3.0, spell));
        if (kind < 0.25)
        {
            float every = 2.0 + floor (hash (vec2 (k + 4.0, spell)) * 11.0);
            if (mod (d, every) < 1.0) c = fract (c + 0.5);                                  // the highest bit flipped, every so many pixels
        }
        else if (kind < 0.55)
        {
            float moved = floor (hash (vec2 (k + 5.0, spell)) * size.x);                    // bytes gone missing: all that follows is shifted
            vec2 q = vec2 (fract (uv.x + moved / size.x), uv.y);
            c = hash (vec2 (k + 6.0, spell)) < 0.5 ? tex (q).gbr : vec3 (tex (q).r, tex (q + vec2 (0.013, 0.0)).g, tex (q).b);
        }
        else if (kind < 0.75) { if (hash (vec2 (k + 7.0, spell)) < 0.5) c.r = fract (c.r * 2.0 + 0.25); else c.b = fract (c.b + 0.5 + d / len); }
        else if (kind < 0.92)
        {
            float chunk = 17.0 + floor (hash (vec2 (k + 8.0, spell)) * 180.0);              // the same piece over and over
            float again = start + mod (d, chunk);
            vec2 q = (vec2 (mod (again, size.x), floor (again / size.x)) + 0.5) / size;
            c = tex (vec2 (q.x, 1.0 - q.y));
        }
        else c = mix (c, vec3 (hash (vec2 (d, k)), hash (vec2 (d, k + 1.0)), hash (vec2 (d, k + 2.0))), 0.75);   // rubbish
    }
    return c;
}
)GLSL";

// 27: Collapse: the picture breaks into bricks that fall and pile up
inline const char* const kCollapse = R"GLSL(
vec3 distort (vec2 uv)
{
    float columns = floor (mix (48.0, 16.0, uAmt));
    float x = floor (uv.x * columns);
    float turnNo = floor (uClock * 0.6 + hash (vec2 (x, 3.0)));
    float age = fract (uClock * 0.6 + hash (vec2 (x, 3.0)));
    float drop = age * age * age * uAmt * (0.45 + 0.7 * hash (vec2 (x, turnNo))) + uBeat * uAmt * 0.07 * hash (vec2 (x, 8.0));
    float rows = columns / shape().x;
    float y = uv.y + drop;
    float brick = floor (y * rows);
    float loose = hash (vec2 (x, brick) + turnNo);
    vec2 q = vec2 (uv.x, y + (loose - 0.5) * drop * 0.35);
    vec2 inside = fract (vec2 (uv.x * columns, y * rows));
    vec3 c = tex (q);
    c *= 1.0 - step (0.9, max (inside.x, inside.y)) * min (1.0, drop * 9.0);
    c *= 1.0 + (loose - 0.5) * drop * 1.6;
    if (y > 1.0) c = prev (uv + vec2 (0.0, 0.025)) * 0.86;
    float pile = uAmt * 0.22 * (0.4 + hash (vec2 (x, turnNo + 5.0))) * age;
    if (uv.y < pile)
    {
        vec2 junk = floor (vec2 (uv.x * columns * 3.0, uv.y * rows * 3.0));
        c = tex (vec2 (hash (junk + turnNo), hash (junk.yx + turnNo))) * (0.55 + 0.7 * hash (junk));
    }
    return c;
}
)GLSL";

// 28: Video feedback: a camera pointed at its own screen: the picture winds into itself and blooms
inline const char* const kInferno = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 p = (uv - 0.5) * shape();
    p = turn (p, uAmt * (0.09 + 0.05 * sin (uClock * 0.37)) + uBeat * uAmt * 0.03) / (1.0 + uAmt * 0.075);
    vec2 q = p / shape() + 0.5 + vec2 (sin (uClock * 0.53), cos (uClock * 0.41)) * 0.007 * uAmt;
    vec2 e = vec2 (1.6) / uRes;
    vec3 old = vec3 (0.0);
    if (q.x > 0.0 && q.x < 1.0 && q.y > 0.0 && q.y < 1.0)
    {
        old = (prev (q) * 2.0 + prev (q + e) + prev (q - e) + prev (q + vec2 (e.x, -e.y)) + prev (q + vec2 (-e.x, e.y))) / 6.0;   // the lens is a little soft
        old += (old - prev (q + e * 3.0)) * 0.2;                                                                                  // the camera sharpens
        old = mix (old, old.brg, 0.035 * uAmt) * vec3 (1.03, 0.99, 0.97) * (0.85 + uAmt * 0.14);
        old = max (old, 0.0);
        old = old / (1.0 + max (old - 0.75, 0.0) * 0.8);
    }
    vec3 c = max (tex (uv) * (1.0 - uAmt * 0.12), old - 0.02);
    return c + (hash (floor (uv * uRes) + uTick) - 0.5) * 0.03 * uAmt;
}
)GLSL";

// 29: CRT screen: a picture tube with curved glass, scan lines, a phosphor mask and afterglow (it does not flash: that is filter 33)
inline const char* const kTube = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 p = uv * 2.0 - 1.0;
    p *= 1.0 + uAmt * vec2 (0.055 * p.y * p.y, 0.095 * p.x * p.x);
    float glass = down (0.085, 0.055, length (max (abs (p) - 0.92, 0.0))) * step (abs (p.x), 1.0) * step (abs (p.y), 1.0);
    vec2 q = p * 0.5 + 0.5;
    vec3 c = vec3 (0.0);
    if (q.y >= 0.0 && q.y <= 1.0)
    {
        vec2 soften = vec2 (1.2 / uRes.x, 0.0);
        c = vec3 (tex (q + vec2 (0.0028 * uAmt, 0.0)).r, tex (q).g, tex (q - vec2 (0.0028 * uAmt, 0.0)).b) * 0.6 + (tex (q - soften) + tex (q + soften)) * 0.2;
        float lines = min (uRes.y / 3.0, 270.0);
        float d = abs (fract (q.y * lines) - 0.5) * 2.0;
        float wide = 0.5 + 0.55 * lum (c);                                    // the beam is wider where it is brighter
        c *= mix (1.0, exp (-d * d / (wide * wide) * 1.7) * 1.7, uAmt * 0.85);
        vec3 halo = vec3 (0.0);
        for (int i = 0; i < 8; ++i) halo += tex (q + vec2 (cos (float (i) * 0.785), sin (float (i) * 0.785)) * 0.014 / shape());
        c += halo * 0.05 * uAmt;
    }
    float cell = max (1.0, floor (uRes.y / 720.0 + 0.5));
    vec2 g = floor (gl_FragCoord.xy / cell);
    float stripe = mod (g.x, 3.0);
    vec3 mask = stripe < 0.5 ? vec3 (1.5, 0.65, 0.65) : stripe < 1.5 ? vec3 (0.65, 1.5, 0.65) : vec3 (0.65, 0.65, 1.5);
    float gap = mod (g.y + step (3.0, mod (g.x, 6.0)) * 2.0, 4.0) < 0.5 ? 0.6 : 1.1;
    c *= mix (vec3 (1.0), mask * gap, uAmt * 0.75);
    c = max (c, prev (uv) * vec3 (0.5, 0.66, 0.46) * uAmt);                    // the phosphor glows on
    c *= 1.0 - uAmt * 0.3 * dot (p * p, p * p);
    c += vec3 (0.035, 0.042, 0.05) * uAmt * exp (-dot (uv - vec2 (0.24, 0.8), uv - vec2 (0.24, 0.8)) * 22.0);   // the room reflected in the glass
    return c * mix (1.0, glass, min (1.0, uAmt * 1.5));
}
)GLSL";

// 30: Quadtree crush: flat blocks, small only where the picture is busy
inline const char* const kQuad = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 p = uv * shape();
    float size = 0.17;
    float limit = 0.004 + uAmt * uAmt * 0.16;
    float spell = floor (uClock * 5.0);
    for (int i = 0; i < 6; ++i)
    {
        vec2 id = floor (p / size);
        vec2 a = (id + 0.22) * size / shape(), b = (id + 0.78) * size / shape();
        float l1 = lum (tex (a)), l2 = lum (tex (vec2 (b.x, a.y))), l3 = lum (tex (vec2 (a.x, b.y))), l4 = lum (tex (b));
        float l5 = lum (tex ((a + b) * 0.5));
        float busy = max (l1, max (l2, max (l3, max (l4, l5)))) - min (l1, min (l2, min (l3, min (l4, l5))));
        float chance = hash (id + float (i) * 7.0 + spell);
        if (i == 4 || (busy < limit && chance > 0.2 + uBeat * 0.4) || chance < uAmt * 0.05) break;
        size *= 0.5;
    }
    vec2 id = floor (p / size), inside = fract (p / size);
    vec3 c = (tex ((id + 0.3) * size / shape()) + tex ((id + 0.7) * size / shape())) * 0.5;
    float odd = hash (id * 1.37 + spell);
    if (odd < uAmt * 0.07) c = vec3 (1.0) - c.brg;
    c = mix (c, floor (c * 4.0 + 0.5) / 4.0 * 1.15, uAmt * 0.7);
    vec2 line = min (inside, 1.0 - inside) * size * uRes.y;
    c = mix (c, vec3 (odd < 0.5 ? 0.0 : 1.0) * (0.35 + lum (c)), (1.0 - step (1.0 + uAmt, min (line.x, line.y))) * min (1.0, uAmt * 1.6));
    return c;
}
)GLSL";

// 31: Infection: bright cells copy themselves over their neighbours and mutate
inline const char* const kInfect = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 block = floor (uv * uRes / (3.0 + floor (uAmt * 5.0)));
    float roll = hash (block + uTick * 0.61);
    float angle = floor (hash (block * 1.7 + floor (uClock * 6.0)) * 4.0) * 1.5707963;
    vec2 step1 = vec2 (cos (angle), sin (angle)) * (0.006 + 0.05 * uAmt * hash (block + 5.0)) / shape();
    vec3 now = tex (uv), mine = prev (uv), other = prev (uv + step1);
    if (lum (other) > lum (mine) * 0.8 && roll < uAmt * (0.75 + uBeat * 0.25))
    {
        if (hash (block + floor (uClock * 3.0)) < 0.08 * uAmt) other = other.gbr * 1.12;
        return other * 0.99 - 0.004;
    }
    return mix (mine, now, clamp (0.05 + pow (1.0 - uAmt, 2.0), 0.0, 1.0));
}
)GLSL";

// 32: Glyph storm: the picture is retyped in broken characters that rain down
inline const char* const kGlyphs = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 size = max (vec2 (6.0, 9.0), floor (vec2 (7.0, 11.0) * (0.6 + uAmt) * uRes.y / 720.0));
    vec2 id = floor (uv * uRes / size), inside = fract (uv * uRes / size);
    vec2 middle = (id + 0.5) * size / uRes;
    float rows = uRes.y / size.y;
    float speed = 5.0 + hash (vec2 (id.x, 1.0)) * 18.0;
    float head = fract ((id.y + uClock * speed) / (rows * (0.5 + hash (vec2 (id.x, 2.0)))) + hash (vec2 (id.x, 3.0)));
    float rain = pow (1.0 - head, 5.0) * step (hash (vec2 (id.x, floor (uClock))), 0.25 + uAmt * 0.6);
    vec3 c = tex (middle);
    float bright = clamp (max (c.r, max (c.g, c.b)) + rain * 0.8, 0.0, 1.0);
    float letter = floor (hash (id + floor (uClock * 8.0 * hash (id + 4.0)) * 0.17) * 64.0 + floor (bright * 6.0) * 64.0);
    vec2 dotAt = floor (inside * vec2 (5.0, 7.0));
    float on = step (hash (dotAt + letter * 0.37), 0.12 + bright * 0.62) * step (dotAt.x, 3.5) * step (dotAt.y, 5.5);
    vec3 ink = c / max (0.25, max (c.r, max (c.g, c.b))) * (bright * 1.35 + uBeat * 0.15);
    ink = mix (ink, vec3 (0.35, 1.0, 0.45) * bright, rain * 0.75);
    vec3 typed = ink * on + c * 0.12 + vec3 (0.8, 1.0, 0.85) * on * step (head, 0.05) * rain;
    return mix (tex (uv), typed, min (1.0, uAmt * 2.2));
}
)GLSL";
// 33: Screen flash: the screen flares up on the beats and now and then collapses to a bright line, like a tube losing its power
inline const char* const kFlash = R"GLSL(
vec3 distort (vec2 uv)
{
    vec2 p = uv * 2.0 - 1.0;
    float turnNo = floor (uClock * 1.1);
    float dying = step (hash (vec2 (turnNo, 5.0)), uAmt * 0.45) * pow (sin (fract (uClock * 1.1) * 3.1415927), 8.0);
    float kick = uBeat * uBeat * uAmt;
    float squeeze = clamp (dying * uAmt * 1.2 + kick * 0.12, 0.0, 0.97);
    vec2 q = vec2 (p.x * (1.0 - squeeze * 0.3), p.y / (1.0 - squeeze)) * 0.5 + 0.5;
    vec3 c = vec3 (0.0);
    if (q.y >= 0.0 && q.y <= 1.0)
    {
        vec3 halo = vec3 (0.0);
        for (int i = 0; i < 8; ++i) halo += tex (q + vec2 (cos (float (i) * 0.785), sin (float (i) * 0.785)) * 0.018 / shape());
        c = tex (q) * (1.0 + squeeze * 2.0 + uBeat * uAmt * 0.9) + halo * 0.07 * (squeeze + uBeat * uAmt);
    }
    c += vec3 (0.75, 0.85, 1.0) * exp (-abs (p.y) * mix (160.0, 55.0, squeeze)) * squeeze * squeeze * 1.1;
    return c + vec3 (0.8, 0.88, 1.0) * kick * 0.4;
}
)GLSL";

} // namespace vis
} // namespace tk
