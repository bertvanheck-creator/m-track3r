#pragma once

// The generative scenes of the Visual synth (0.3.170).
//   Raymarched (3D, drawn anew every frame): Mandelbulb, Fractal temple, Spectrum city, Gyroid cave, Liquid metal, Galaxy; and Ink marble.
//   Evolving (they keep a picture of their own on the graphics card and grow it step by step): Coral growth, Spiral waves, Smoke flow.
// An evolving scene has two shaders: a step (kSimHead + step + kSimTail) that makes the next state from the last one, and a scene that paints the state.
namespace tk
{
namespace vis
{
// 13: Mandelbulb: a 3D fractal that breathes with the bass
inline const char* const kBulb = R"GLSL(
float bulbTrap;
float bulb (vec3 p, float power)
{
    vec3 z = p;
    float dr = 1.0, r = 0.0;
    bulbTrap = 10.0;
    for (int i = 0; i < 7; ++i)
    {
        r = length (z);
        if (r > 2.0) break;
        bulbTrap = min (bulbTrap, length (z.xz) + 0.15 * abs (z.y));
        float th = acos (clamp (z.y / max (r, 0.0001), -1.0, 1.0)) * power;
        float ph = atan (z.x, z.z + 0.00001) * power;
        float zr = pow (max (r, 0.0001), power - 1.0);
        dr = zr * power * dr + 1.0;
        z = zr * r * vec3 (sin (th) * sin (ph), cos (th), sin (th) * cos (ph)) + p;
    }
    return 0.5 * log (max (r, 0.0001)) * r / dr;
}
vec3 scene (vec2 p)
{
    float t = uTime * kv (uKnob.y, 0.0, 0.22, 0.9);
    float power = kv (uKnob.x, 2.5, 7.0, 11.0) + 2.0 * sin (uTime * 0.13) + uBass * 1.6;
    float far1 = 2.5 - uBass * 0.25 + 0.3 * sin (uTime * 0.17);
    vec3 ro = vec3 (sin (t) * far1, 0.9 * sin (t * 0.63), cos (t) * far1);
    vec3 ww = normalize (-ro), uu = normalize (cross (ww, vec3 (0.0, 1.0, 0.0))), vv = cross (uu, ww);
    vec3 rd = normalize (p.x * uu + p.y * vv + 1.9 * ww);
    float haze = fbm (p * 1.2 + vec2 (t * 0.4, 0.0));
    vec3 col = pal (0.62) * (0.015 + 0.09 * haze * haze) + pal (0.5) * (0.03 + uBass * 0.12) * exp (-dot (p, p) * 0.9);
    col += pal (0.9) * stars (p, 24.0, t * 0.05) * (0.2 + uTreble);
    float b = dot (ro, rd), h = b * b - dot (ro, ro) + 1.75;
    if (h < 0.0) return col;
    float d = max (0.0, -b - sqrt (h)), end = -b + sqrt (h);
    float steps = 44.0 + uDetail * 52.0, used = 0.0, aura = 0.0;
    bool hit = false;
    for (int i = 0; i < 96; ++i)
    {
        if (float (i) >= steps) break;
        float e = bulb (ro + rd * d, power);
        aura += exp (-max (e, 0.0) * 30.0);
        if (e < 0.0009 * d) { hit = true; break; }
        d += e; used += 1.0;
        if (d > end) break;
    }
    if (hit)
    {
        float trap = bulbTrap;
        vec3 q = ro + rd * d;
        vec2 k = vec2 (0.0028, -0.0028);   // (a wider step: a calmer surface)
        vec3 n = normalize (k.xyy * bulb (q + k.xyy, power) + k.yyx * bulb (q + k.yyx, power) + k.yxy * bulb (q + k.yxy, power) + k.xxx * bulb (q + k.xxx, power));
        float ao = clamp (1.0 - used / steps, 0.0, 1.0);
        ao *= ao;
        // a warm key from the upper right, a cool fill from below left, a rim from behind
        vec3 l = normalize (uu * 0.75 + vv * 0.6 - ww * 0.35), l2 = normalize (-uu * 0.8 - vv * 0.35 - ww * 0.2);
        float dif = max (dot (n, l), 0.0), fill = max (dot (n, l2), 0.0);
        float rim = pow (1.0 - max (dot (n, -rd), 0.0), 3.0);
        float inner = 0.0;
        for (int i = 1; i <= 3; ++i) { float s = 0.045 * float (i); inner += max (s - bulb (q + l * s, power), 0.0) / s; }
        float shadow = clamp (1.0 - inner * 0.55, 0.15, 1.0);
        float s = spec (clamp (trap * 0.75, 0.0, 1.0));
        vec3 base = pal (trap * 0.55 + uTime * 0.03);
        vec3 accent = pal (trap * 0.55 + 0.35 + uTime * 0.03);
        col = base * (0.14 + 1.35 * dif * (0.4 + 0.6 * shadow)) * (0.45 + ao * 1.2);
        col += accent * fill * 0.32 * ao;
        col += accent * rim * (0.4 + uTreble + uBeat * 0.4) * (0.4 + ao);
        // the deepest folds glow from inside
        col += pal (0.12 + uTime * 0.03) * exp (-trap * 7.0) * (0.35 + s * s * 2.2 + uBeat * 0.3) * kv (uKnob.z, 0.0, 1.0, 3.0);
        col += vec3 (pow (max (dot (reflect (rd, n), l), 0.0), 40.0)) * 0.55 * shadow;
        col = mix (col, pal (0.62) * 0.05, smoothstep (far1 - 0.2, far1 + 1.3, d) * 0.55);
    }
    return col + pal (0.2 + uTime * 0.02) * aura * (0.004 + uBass * 0.012) * kv (uKnob.w, 0.0, 1.0, 5.0);
}
)GLSL";

// 14: Fractal temple: an endless flight through a fractal of square halls (a Menger sponge)
inline const char* const kTemple = R"GLSL(
float level;
float temple (vec3 p)
{
    p.xy = turn (p.xy, p.z * kv (uKnob.x, 0.0, 0.35, 1.2) + sin (uTime * 0.11) * 1.5);
    float d = -10.0, s = 1.0;
    level = 0.0;
    for (int m = 0; m < 4; ++m)
    {
        vec3 a = mod (p * s, 2.0) - 1.0;
        s *= 3.0;
        vec3 r = abs (1.0 - 3.0 * abs (a));
        float c = (min (max (r.x, r.y), min (max (r.y, r.z), max (r.z, r.x))) - 1.0) / s;
        if (c > d) { d = c; level = float (m); }
        p.xz = turn (p.xz, uMid * 0.025);
    }
    return d;
}
vec3 scene (vec2 p)
{
    vec3 ro = vec3 (0.05 * sin (uTime * 0.7), 0.05 * cos (uTime * 0.53), uTime * kv (uKnob.y, 0.0, 0.38, 1.3));
    vec3 rd = normalize (vec3 (turn (p, uTime * 0.07), 1.15));
    float d = 0.02, used = 0.0, aura = 0.0;
    float steps = 40.0 + uDetail * 50.0;
    bool hit = false;
    for (int i = 0; i < 90; ++i)
    {
        if (float (i) >= steps) break;
        float e = temple (ro + rd * d);
        aura += exp (-max (e, 0.0) * 90.0) * 0.02;
        if (e < 0.0006 * d + 0.0002) { hit = true; break; }
        d += e * 0.75; used += 1.0;
        if (d > 7.0) break;
    }
    vec3 col = vec3 (0.0);
    float travel = ro.z + rd.z * d;
    float ring = pow (0.5 + 0.5 * sin (travel * 5.0 - uTime * 4.0), 12.0) * kv (uKnob.z, 0.0, 1.0, 3.0);
    vec3 warm = pal (0.1), cool = pal (0.58);
    if (hit)
    {
        float lv = level;
        vec3 q = ro + rd * d;
        vec2 k = vec2 (0.0012, -0.0012);
        vec3 n = normalize (k.xyy * temple (q + k.xyy) + k.yyx * temple (q + k.yyx) + k.yxy * temple (q + k.yxy) + k.xxx * temple (q + k.xxx));
        float ao = clamp (1.0 - used / steps, 0.0, 1.0);
        // edges: where the surface bends within a small step, a thin line of light
        vec2 e2 = vec2 (0.006, -0.006);
        vec3 n2 = normalize (e2.xyy * temple (q + e2.xyy) + e2.yyx * temple (q + e2.yyx) + e2.yxy * temple (q + e2.yxy) + e2.xxx * temple (q + e2.xxx));
        float edge = clamp ((1.0 - dot (n, n2)) * 6.0, 0.0, 1.0);
        float dif = max (dot (n, normalize (vec3 (0.4, 0.6, -0.7))), 0.0);
        float back = max (dot (n, normalize (vec3 (-0.6, -0.3, 0.2))), 0.0);
        float s = spec (fract (travel * 0.23) * 0.75);
        float grain = 0.8 + 0.4 * vnoise (q.xy * 34.0 + q.z * 17.0);
        col = (warm * dif * 0.62 + cool * back * 0.35 + cool * 0.04) * ao * ao * grain;
        col += pal (lv * 0.13 + 0.15) * edge * (0.12 + s * 0.9 + ring * 0.8) * ao * kv (uKnob.w, 0.0, 1.0, 3.0);
        float lamp = step (1.5, lv) * 0.9 + 0.08;
        col += pal (lv * 0.11 + 0.08) * (s * s * s * 1.1 * lamp + ring * (0.08 + uBeat * 0.5)) * (0.1 + ao);
    }
    col *= exp (-d * 0.36);
    col += pal (travel * 0.04 + 0.2) * aura * (0.12 + uBass * 0.7);
    col += cool * (0.035 + uBass * 0.16) * smoothstep (1.0, 5.0, d);
    col += warm * exp (-dot (p, p) * 5.0) * (0.04 + uBass * 0.1) * smoothstep (1.0, 4.0, d);
    return col;
}
)GLSL";

// 15: Spectrum city: towers as high as the sound, the newest nearest
inline const char* const kCity = R"GLSL(
float towerHeight (vec2 id, float first)
{
    if (abs (id.x + 0.5) < 1.0) return 0.02;
    float x = clamp (abs (id.x + 0.5) / 14.0, 0.0, 1.0);
    float age = clamp ((id.y - first) / 30.0, 0.0, 1.0);
    float h = hist (x * 0.75 + 0.02, age);
    return 0.12 + hash (id) * 0.7 * (0.4 + x) + h * h * (1.6 + x * 3.2) * kv (uKnob.x, 0.15, 1.0, 2.2);
}
vec3 sky (vec3 rd)
{
    float up = clamp (rd.y * 1.6, 0.0, 1.0);
    vec3 c = mix (pal (0.5) * (0.24 + uBass * 0.25), pal (0.65) * 0.025, sqrt (up));
    vec2 s = vec2 (rd.x, rd.y - 0.2) / max (rd.z, 0.2);
    float r = length (s);
    float sun = down (0.17 + uBass * 0.05, 0.16, r) * step (0.0, sin (s.y * 130.0 - uTime * 2.0) + s.y * 14.0);
    c = mix (c, pal (0.42 + s.y * 1.3) * (1.0 + s.y), sun);
    c += pal (0.45) * (exp (-r * 7.0) * 0.32 + exp (-r * 2.0) * 0.1);
    vec2 skyAt = rd.xy / max (rd.z, 0.2);
    c += pal (0.9) * stars (skyAt, 40.0, 0.0) * up * (0.3 + uTreble);
    float cloud = smoothstep (0.52, 0.85, fbm (vec2 (skyAt.x * 2.0 + uTime * 0.03, skyAt.y * 9.0)));
    c = mix (c, pal (0.5) * 0.12 + pal (0.42) * exp (-r * 3.0) * 0.35, cloud * (1.0 - up) * 0.7);
    return c;
}
vec3 scene (vec2 p)
{
    float go = uTime * kv (uKnob.y, 0.0, 1.5, 5.0);
    vec3 ro = vec3 (0.5 * sin (uTime * 0.19), kv (uKnob.z, 0.8, 2.9, 5.5) + 0.6 * sin (uTime * 0.13) + uBass * 0.2, go);
    vec3 rd = normalize (vec3 (p.x, p.y - 0.42, 1.35));
    rd.xy = turn (rd.xy, sin (uTime * 0.23) * 0.12);
    if (abs (rd.x) < 0.0001) rd.x = 0.0001;
    if (abs (rd.y) < 0.0001) rd.y = 0.0001;
    float first = floor (go) + 2.0;
    vec3 inv = 1.0 / rd;
    vec2 cell = floor (ro.xz), dir = sign (rd.xz);
    vec2 delta = abs (1.0 / vec2 (rd.x, rd.z));
    vec2 next = (cell + max (dir, 0.0) - ro.xz) / vec2 (rd.x, rd.z);
    float ground = rd.y < 0.0 ? -ro.y / rd.y : 999.0;
    float t = 0.0, hitT = 999.0, height = 0.0;
    vec3 normal = vec3 (0.0, 1.0, 0.0);
    vec2 id = cell;
    float reach = 22.0 + uDetail * 40.0;
    for (int i = 0; i < 96; ++i)
    {
        float h = towerHeight (cell, first);
        vec3 lo = vec3 (cell.x + 0.13, 0.0, cell.y + 0.13), hi = vec3 (cell.x + 0.87, h, cell.y + 0.87);
        vec3 a = (lo - ro) * inv, b = (hi - ro) * inv, near1 = min (a, b), far1 = max (a, b);
        float in1 = max (near1.x, max (near1.y, near1.z)), out1 = min (far1.x, min (far1.y, far1.z));
        if (in1 > 0.0 && in1 < out1)
        {
            hitT = in1; id = cell; height = h;
            normal = near1.x > max (near1.y, near1.z) ? vec3 (-dir.x, 0.0, 0.0) : near1.y > near1.z ? vec3 (0.0, -sign (rd.y), 0.0) : vec3 (0.0, 0.0, -dir.y);
            break;
        }
        if (next.x < next.y) { t = next.x; next.x += delta.x; cell.x += dir.x; }
        else                 { t = next.y; next.y += delta.y; cell.y += dir.y; }
        if (t > ground || t > reach || (rd.y > 0.0 && ro.y + rd.y * t > 6.0)) break;
    }
    vec3 back = sky (rd);
    vec3 col = back;
    float dist = min (hitT, ground);
    if (hitT < 900.0)
    {
        vec3 q = ro + rd * hitT;
        float x = clamp (abs (id.x + 0.5) / 14.0, 0.0, 1.0);
        float s = spec (x * 0.75 + 0.02);
        vec3 base = pal (x * 0.45 + hash (id) * 0.14 + uTime * 0.02);
        if (abs (normal.y) > 0.5)
        {
            vec2 e = abs (q.xz - id - 0.5);
            float rim = smoothstep (0.3, 0.37, max (e.x, e.y));
            col = base * (0.04 + rim * (0.6 + s) + s * s * 0.5 * down (0.2, 0.05, max (e.x, e.y)));
        }
        else
        {
            float across = abs (normal.x) > 0.5 ? q.z : q.x;
            vec2 w = vec2 (across * 8.0, q.y * 9.0);
            float pane = down (0.42, 0.3, max (abs (fract (w.x) - 0.5), abs (fract (w.y) - 0.5)));
            float lit = step (kv (uKnob.w, 1.2, 0.72, 0.15) - s * 0.5, hash (floor (w) + id * 7.3 + floor (uTime * 0.7 + hash (id)) * 0.13));
            vec3 glass = mix (base, pal (0.1), step (0.7, hash (floor (w) * 1.7 + id)));
            col = base * (0.02 + 0.035 * abs (normal.x)) * (0.5 + q.y * 0.5) + glass * pane * lit * (0.4 + s * 1.0 + uBeat * 0.25);
            col += pal (0.45) * pow (1.0 - abs (dot (rd, normal)), 4.0) * 0.18;
            col += pal (x * 0.45 + 0.35) * exp (-(height - q.y) * 22.0) * (0.45 + s);
            col += pal (0.5) * exp (-q.y * 2.2) * (0.07 + uBass * 0.12);   // (the light of the streets)
        }
    }
    else if (ground < 900.0)
    {
        vec3 q = ro + rd * ground;
        vec2 e = 0.5 - abs (fract (q.xz) - 0.5);
        col = pal (0.2) * (exp (-e.x * 26.0) + exp (-e.y * 26.0)) * (0.2 + uBass * 0.5);
        col += pal (0.75) * exp (-abs (q.x) * 6.0) * pow (0.5 + 0.5 * sin (q.z * 5.0 - uTime * 14.0), 6.0) * (0.4 + uBeat);
        col += pal (0.45) * exp (-abs (q.x) * 1.6) * 0.07 * (0.6 + 0.4 * vnoise (q.xz * vec2 (9.0, 1.5)));
    }
    if (dist < 900.0) col = mix (back, col, exp (-dist * dist * 0.0018));
    col += pal (0.5) * exp (-abs (rd.y + 0.02) * 14.0) * smoothstep (8.0, 30.0, min (dist, 30.0)) * (0.07 + uBass * 0.08);
    return col;
}
)GLSL";

// 16: Gyroid cave: a flight through a living cave with glowing veins
inline const char* const kCave = R"GLSL(
float vein;
vec2 path (float z) { return vec2 (sin (z * 0.31) * 0.9, cos (z * 0.23) * 0.7); }
float cave (vec3 p)
{
    float g = dot (sin (p * 1.7), cos (p.yzx * 1.7)) / 1.7;
    float g2 = dot (sin (p * 5.1), cos (p.yzx * 5.1 + uTime * 0.4)) / 5.1;
    vein = abs (g2);
    float wall = abs (g) - kv (uKnob.x, 0.02, 0.16, 0.42) - uBass * 0.08 + g2 * (0.15 + uDetail * 0.35);
    return max (wall, 0.5 - length (p.xy - path (p.z))) * 0.62;
}
vec3 scene (vec2 p)
{
    float z = uTime * kv (uKnob.y, 0.0, 0.8, 2.5);
    vec3 ro = vec3 (path (z), z), to = vec3 (path (z + 1.2), z + 1.2);
    vec3 ww = normalize (to - ro), uu = normalize (cross (vec3 (sin (uTime * 0.17) * 0.5, 1.0, 0.0), ww)), vv = cross (ww, uu);
    vec3 rd = normalize (p.x * uu + p.y * vv + 1.1 * ww);
    float d = 0.02, aura = 0.0, used = 0.0;
    bool hit = false;
    for (int i = 0; i < 80; ++i)
    {
        float e = cave (ro + rd * d);
        aura += exp (-vein * 55.0) * exp (-d * 0.45) * 0.018;
        if (e < 0.001 * d + 0.0004) { hit = true; break; }
        d += e; used += 1.0;
        if (d > 11.0) break;
    }
    float travel = ro.z + rd.z * d;
    float s = spec (fract (travel * 0.11) * 0.75);
    vec3 col = vec3 (0.0);
    if (hit)
    {
        float v = vein;
        vec3 q = ro + rd * d;
        vec2 k = vec2 (0.002, -0.002);
        vec3 n = normalize (k.xyy * cave (q + k.xyy) + k.yyx * cave (q + k.yyx) + k.yxy * cave (q + k.yxy) + k.xxx * cave (q + k.xxx));
        // wet black stone: little colour of its own, sharp reflections, light from a lamp that flies ahead
        n = normalize (n + (vec3 (vnoise (q.xy * 14.0), vnoise (q.yz * 14.0), vnoise (q.zx * 14.0)) - 0.5) * 0.22);
        vec3 lamp = vec3 (path (z + 2.2), z + 2.2) - q;
        float ld = length (lamp);
        lamp /= max (ld, 0.001);
        float dif = max (dot (n, lamp), 0.0) / (1.0 + ld * ld * 0.35);
        float gloss = pow (max (dot (reflect (rd, n), lamp), 0.0), 24.0) / (1.0 + ld * 0.4);
        float facing = max (dot (n, -rd), 0.0);
        float graze = pow (1.0 - facing, 3.0);
        float ao = clamp (1.0 - used / 80.0, 0.0, 1.0);
        vec3 base = pal (travel * 0.05 + dot (n, uu) * 0.1);
        col = base * (0.025 + 0.65 * dif * kv (uKnob.w, 0.0, 1.0, 3.0) + 0.1 * facing) * ao * ao;
        col += pal (travel * 0.05 + 0.3) * graze * (0.28 + uMid * 0.2) * ao;
        col += mix (base, vec3 (1.0), 0.6) * gloss * 0.8;
        float line = exp (-v * 90.0), soft1 = exp (-v * 18.0);
        col += pal (travel * 0.05 + 0.45) * (line * (0.25 + s * s * 2.2 + uBeat * 0.6) + soft1 * (0.03 + s * 0.12)) * kv (uKnob.z, 0.0, 1.0, 3.0);
    }
    col *= exp (-d * 0.22);
    col += pal (travel * 0.05 + 0.6) * aura * (0.2 + s * 1.2);
    col += pal (0.3) * (0.03 + uBass * 0.2) * smoothstep (2.0, 10.0, d);
    return col;
}
)GLSL";

// 17: Liquid metal: drops of mercury that flow into each other and mirror coloured lights
inline const char* const kMetal = R"GLSL(
vec4 drop[7];
float metal (vec3 p)
{
    float d = 10.0, melt = kv (uKnob.y, 0.04, 0.42, 0.9);
    for (int i = 0; i < 7; ++i)
    {
        float s = length (p - drop[i].xyz) - drop[i].w;
        float h = clamp (0.5 + 0.5 * (d - s) / melt, 0.0, 1.0);
        d = mix (d, s, h) - melt * h * (1.0 - h);
    }
    return d + sin (p.x * 9.0 + uTime * 2.0) * sin (p.y * 9.0 - uTime) * sin (p.z * 9.0 + uTime * 1.4) * (0.006 + uTreble * 0.03) * kv (uKnob.z, 0.0, 1.0, 5.0);
}
// the room the drops mirror: a dark studio with soft coloured lamps and a horizon
vec3 studio (vec3 d)
{
    float t = uTime * 0.2;
    float a = atan (d.x, d.z);
    float cloud = fbm (vec2 (a * 1.2 + t * 0.4, d.y * 2.2));
    vec3 c = pal (0.62 + cloud * 0.2) * (0.03 + 0.22 * cloud * cloud);
    // two long soft boxes and a hot spot
    float box1 = exp (-pow (abs (d.y - 0.45 - 0.08 * sin (a * 2.0 + t)) * 6.0, 2.0)) * smoothstep (-0.2, 0.6, sin (a * 2.0 + t * 1.3));
    float box2 = exp (-pow (abs (sin (a * 1.5 - t) - 0.2) * 4.0, 2.0)) * exp (-d.y * d.y * 3.0);
    c += pal (0.12 + t * 0.1) * box1 * (0.9 + uBass * 0.8);
    c += pal (0.45 + t * 0.1) * box2 * 0.75;
    c += pal (0.3) * exp (-abs (d.y + 0.12) * 14.0) * (0.25 + uMid * 0.4);
    float s = spec (abs (a) / 3.1415927 * 0.8);
    c += pal (a * 0.1 + 0.5) * down (s * 0.7, s * 0.7 - 0.16, abs (d.y)) * 0.3 * smoothstep (0.3, 0.7, 0.5 + 0.5 * sin (a * 22.0));
    c += vec3 (1.0, 0.97, 0.92) * pow (max (dot (d, normalize (vec3 (0.5, 0.65, -0.55))), 0.0), 60.0) * 1.4;
    return c;
}
vec3 scene (vec2 p)
{
    for (int i = 0; i < 7; ++i)
    {
        float k = float (i);
        float s = spec (k / 7.0 * 0.6 + 0.03), tt = uTime * kv (uKnob.w, 0.0, 1.0, 3.0);
        drop[i] = vec4 (sin (tt * (0.37 + 0.09 * k) + k * 2.1) * 0.95, sin (tt * (0.29 + 0.07 * k) + k * 4.4) * 0.65,
                        cos (tt * (0.33 + 0.05 * k) + k * 1.3) * 0.55, (0.17 + s * 0.27 + uDetail * 0.1) * kv (uKnob.x, 0.4, 1.0, 1.6));
    }
    vec3 ro = vec3 (0.0, 0.0, -2.9), rd = normalize (vec3 (p, 1.75));
    float d = 1.4, near1 = 10.0;
    bool hit = false;
    for (int i = 0; i < 60; ++i)
    {
        float e = metal (ro + rd * d);
        near1 = min (near1, e);
        if (e < 0.0015) { hit = true; break; }
        d += e * 0.9;
        if (d > 5.0) break;
    }
    if (! hit)
    {
        vec3 back = studio (rd) * 0.16 + pal (0.3 + uTime * 0.02) * exp (-max (near1, 0.0) * 11.0) * (0.1 + uBass * 0.5);
        back += pal (0.9) * stars (p, 12.0, uTime * 0.01) * (0.1 + uTreble * 0.5);
        return back;
    }
    vec3 q = ro + rd * d;
    vec2 k = vec2 (0.003, -0.003);
    vec3 n = normalize (k.xyy * metal (q + k.xyy) + k.yyx * metal (q + k.yyx) + k.yxy * metal (q + k.yxy) + k.xxx * metal (q + k.xxx));
    vec3 r = reflect (rd, n);
    float fres = pow (1.0 - max (dot (n, -rd), 0.0), 3.0);
    vec3 film = pal (dot (n, -rd) * 0.9 + q.y * 0.2 + uTime * 0.05);
    float crease = clamp (metal (q + n * 0.16) / 0.16, 0.0, 1.0);
    vec3 col = studio (r) * mix (vec3 (0.8), film * 1.5, 0.45) * (0.35 + 0.65 * crease);
    col += film * (0.05 + fres * (0.6 + uBeat * 0.5));
    return col;
}
)GLSL";

// 18: Galaxy: a spiral of dust and stars seen from above its edge
inline const char* const kGalaxy = R"GLSL(
vec3 scene (vec2 p)
{
    float t = uTime * 0.12;
    float tilt = kv (uKnob.x, 0.3, 1.25, 2.4) + 0.35 * sin (uTime * 0.09);
    vec3 ro = vec3 (sin (t * 0.5) * 1.55, tilt * 0.8, -cos (t * 0.5) * 1.55);
    vec3 ww = normalize (-ro), uu = normalize (cross (ww, vec3 (0.0, 1.0, 0.0))), vv = cross (uu, ww);
    vec3 rd = normalize (p.x * uu + p.y * vv + 1.7 * ww);
    vec3 col = pal (0.9) * (stars (p, 30.0, t * 0.02) + 0.6 * stars (p + 3.0, 58.0, t * 0.01)) * (0.25 + uTreble * 0.9);
    float neb = fbm (p * 1.4 + t * 0.2);
    col += pal (0.7 + neb * 0.3) * smoothstep (0.45, 0.95, neb) * 0.13;
    float arms = floor (2.0 + uDetail * 3.0);
    if (rd.y < -0.02)
    {
        for (int i = 0; i < 7; ++i)
        {
            float lift = (float (i) - 3.0) * 0.032;
            vec3 q = ro + rd * ((lift - ro.y) / rd.y);
            float r = length (q.xz) + 0.001, a = atan (q.z, q.x);
            if (r > 2.2) continue;
            float swirl = a * arms - log (r) * kv (uKnob.z, 1.5, 8.0, 16.0) + uTime * kv (uKnob.y, 0.0, 0.9, 3.0);
            float arm = 0.5 + 0.5 * cos (swirl);
            vec2 w = turn (q.xz, -r * 2.8 + t * 2.0);
            float n = fbm (w * 4.5 + float (i) * 0.37);
            float dust = (arm * arm * arm + 0.05) * exp (-r * 1.45) * smoothstep (0.3, 0.8, n);
            float s = spec (clamp (r * 0.5, 0.0, 1.0));
            col += pal (r * 0.4 + n * 0.25 + float (i) * 0.012) * dust * (0.4 + s * s * 1.8) * 1.05;
            // pink knots where stars are born
            col += pal (0.95) * smoothstep (0.68, 0.85, fbm (w * 9.0 + 11.0)) * arm * arm * exp (-r * 1.2) * 0.12;
            // dark lanes that hug the inside of every arm swallow the light behind
            float lane = pow (0.5 + 0.5 * cos (swirl + 1.35), 5.0) * smoothstep (0.35, 0.7, fbm (w * 7.5 + 4.0)) * smoothstep (0.08, 0.3, r);
            if (i == 2 || i == 4) col *= 1.0 - lane * 0.55;
            vec2 g = turn (q.xz, -t * 1.5 / (0.35 + r)) * 55.0;
            vec2 id = floor (g);
            float star = step (0.975, hash (id + float (i) * 3.1)) * down (0.42, 0.05, length (fract (g) - 0.5));
            col += mix (pal (hash (id) * 0.4), vec3 (1.0), 0.35) * star * (arm + 0.2) * exp (-r * 1.0) * (0.6 + s * 1.5 + uBeat * 0.5);
        }
    }
    float core = length (cross (ro, rd)), cb = kv (uKnob.w, 0.0, 1.0, 3.0);
    col += mix (pal (0.12), vec3 (1.0, 0.95, 0.85), 0.35) * exp (-core * 13.0) * (0.55 + uBass * 0.9) * cb;
    col += pal (0.12) * (exp (-core * 4.0) * (0.16 + uBass * 0.12) + exp (-core * 1.5) * 0.04) * cb;
    float wave1 = (1.0 - uBeat) * 1.6;
    if (rd.y < -0.02) col += pal (0.4) * exp (-abs (length ((ro - rd * (ro.y / rd.y)).xz) - wave1) * 22.0) * uBeat * 0.35;
    return col;
}
)GLSL";

// 19: Ink marble: colours poured into each other, folded by noise upon noise
inline const char* const kInk = R"GLSL(
vec3 scene (vec2 p)
{
    float t = uTime * kv (uKnob.y, 0.0, 0.11, 0.5);
    vec2 u = p * (0.45 + uDetail * 1.1);
    vec2 q = vec2 (fbm (u + vec2 (t, 0.0)), fbm (u + vec2 (5.2, 1.3 - t)));
    float push = kv (uKnob.x, 0.3, 2.2, 5.0) + uBass * 1.8;
    vec2 r = vec2 (fbm (u + push * q + vec2 (1.7, 9.2) + t * 1.4), fbm (u + push * q + vec2 (8.3, 2.8) - t * 1.1));
    float f = fbm (u + (2.2 + uMid) * r);
    // deep pools of two inks, a pale third where they curl
    vec3 col = pal (f * 0.5 + uTime * 0.02) * (0.03 + 0.95 * f * f);
    col = mix (col, pal (q.x * 0.5 + 0.28 + uTime * 0.02) * 0.9, smoothstep (0.45, 0.9, length (q) * 0.9) * 0.55);
    col = mix (col, mix (pal (r.y * 0.6 + 0.55 + uTime * 0.02), vec3 (1.0), 0.35), smoothstep (0.55, 0.82, r.x) * 0.7);
    col *= 0.25 + smoothstep (0.2, 0.75, f + r.y * 0.3);
    // relief: the paint stands up and catches light
    vec2 slope = vec2 (dFdx (f), dFdy (f)) * uRes.y * kv (uKnob.w, 0.0, 0.07, 0.25);
    vec3 n = normalize (vec3 (-slope, 1.0));
    vec3 l = normalize (vec3 (-0.6, 0.7, 0.5));
    col *= 0.45 + max (dot (n, l), 0.0) * 0.85;
    col += vec3 (pow (max (dot (reflect (-l, n), vec3 (0.0, 0.0, 1.0)), 0.0), 20.0)) * 0.22;
    // thin gold veins along the borders of the colours
    float s = spec (clamp (f * 1.1 - 0.15, 0.0, 1.0));
    float g1 = abs (fract (f * 5.0 - uTime * 0.12) - 0.5), g2 = abs (r.x - r.y);
    float vein = exp (-g1 * g1 * 2200.0) * smoothstep (0.35, 0.6, r.y) + exp (-g2 * g2 * 4000.0) * smoothstep (0.4, 0.65, f);
    vec3 gold = mix (pal (0.12 + uTime * 0.02), vec3 (1.0, 0.86, 0.5), 0.5);
    col += gold * vein * (0.35 + s * s * 1.1 + uBeat * 0.25) * kv (uKnob.z, 0.0, 1.0, 3.0);
    return col * (0.75 + uLevel * 0.35);
}
)GLSL";

//==============================================================================
// The evolving scenes. The state wraps round at its edges (a torus), so it can be shown at any shape of screen.
inline const char* const kSimHead = R"GLSL(#version 120
varying vec2 vUv;
uniform sampler2D uState, uAudio;
uniform vec2 uStateRes;
uniform float uTime, uBeat, uBass, uMid, uTreble, uLevel, uDetail, uInit, uTick;
uniform vec4 uKnob;
float hash (vec2 p) { return fract (sin (dot (p, vec2 (127.1, 311.7))) * 43758.5453); }
float kv (float k, float lo, float mid, float hi) { return k < 0.5 ? mix (lo, mid, k * 2.0) : mix (mid, hi, k * 2.0 - 1.0); }
float sound (float x, float row) { return texture2D (uAudio, vec2 (clamp (x, 0.0, 1.0) * (255.0 / 256.0) + 0.5 / 256.0, (row + 0.5) / 64.0)).r; }
float spec (float x) { return sound (x, 0.0); }
float down (float hi, float lo, float x) { return 1.0 - smoothstep (lo, hi, x); }
vec4 cell (vec2 off) { return texture2D (uState, fract (vUv + off / uStateRes)); }
// a number from 0 to 1 in two 8-bit channels
vec2 pack2 (float x) { float v = floor (clamp (x, 0.0, 1.0) * 65535.0 + 0.5), hi = floor (v / 256.0); return vec2 (hi, v - hi * 256.0) / 255.0; }
float unpack2 (vec2 c) { return (floor (c.x * 255.0 + 0.5) * 256.0 + floor (c.y * 255.0 + 0.5)) / 65535.0; }
// the shortest way from b to a on the torus
vec2 torus (vec2 a, vec2 b) { vec2 d = a - b; return d - uStateRes * floor (d / uStateRes + 0.5); }
)GLSL";

inline const char* const kSimTail = R"GLSL(
void main() { gl_FragColor = grow(); }
)GLSL";

// 20: Coral growth: two substances that feed on each other (Gray-Scott), seeded by the sound
inline const char* const kCoralStep = R"GLSL(
vec2 both (vec2 off) { vec4 c = cell (off); return vec2 (unpack2 (c.rg), unpack2 (c.ba)); }
vec4 grow()
{
    vec2 px = vUv * uStateRes;
    if (uInit > 0.5)
    {
        vec2 b = floor (px / 18.0);
        float v = hash (b + 3.0) > 0.78 && length (fract (px / 18.0) - 0.5) < 0.2 ? 0.8 : 0.0;
        return vec4 (pack2 (1.0 - v * 0.5), pack2 (v));
    }
    vec2 here = both (vec2 (0.0));
    vec2 lap = -here
        + 0.2  * (both (vec2 (1.0, 0.0)) + both (vec2 (-1.0, 0.0)) + both (vec2 (0.0, 1.0)) + both (vec2 (0.0, -1.0)))
        + 0.05 * (both (vec2 (1.0, 1.0)) + both (vec2 (-1.0, 1.0)) + both (vec2 (1.0, -1.0)) + both (vec2 (-1.0, -1.0)));
    float feed = mix (0.037, 0.055, uDetail), kill = mix (0.0635, 0.062, uDetail) + kv (uKnob.x, 0.0015, 0.0, -0.0015);
    feed += 0.004 * sin (vUv.x * 12.566 + uTime * 0.3) * sin (vUv.y * 6.283 - uTime * 0.2) + uBass * 0.002;
    float react = here.x * here.y * here.y;
    float u = here.x + lap.x - react + feed * (1.0 - here.x);
    float v = here.y + 0.5 * lap.y + react - (feed + kill) * here.y;
    // the sound plants new coral: a ring shaped by the spectrum on the beats, and a drop here and there
    vec2 d = torus (px, uStateRes * 0.5);
    float s = spec (abs (atan (d.y, d.x)) / 3.1415927 * 0.75);
    if (uBeat > 0.8 && s > 0.45 && abs (length (d) - uStateRes.y * (0.08 + 0.36 * s)) < 1.0) v = max (v, 0.45);
    float turnNo = floor (uTick / 45.0);
    vec2 at = vec2 (hash (vec2 (turnNo, 1.0)), hash (vec2 (2.0, turnNo))) * uStateRes;
    if (mod (uTick, 45.0) < 1.0 && length (torus (px, at)) < 2.5 + uBass * 6.0) v = 0.7;
    // something wanders about and clears the ground, so that it keeps growing back
    vec2 eraser = uStateRes * (0.5 + 0.36 * vec2 (cos (uTime * 0.23), sin (uTime * 0.37)));
    if (length (torus (px, eraser)) < uStateRes.y * (0.06 + uBass * 0.05) * kv (uKnob.y, 0.0, 1.0, 3.0)) v *= 0.975;
    return vec4 (pack2 (u), pack2 (v));
}
)GLSL";

inline const char* const kCoral = R"GLSL(
float coralAt (vec2 uv)
{
    vec2 q = uv * uStateRes - 0.5, i = floor (q), f = q - i;
    vec2 a = (i + 0.5) / uStateRes, one = vec2 (1.0) / uStateRes;
    float v00 = dot (texture2D (uState, fract (a)).ba, vec2 (0.996109, 0.003891));
    float v10 = dot (texture2D (uState, fract (a + vec2 (one.x, 0.0))).ba, vec2 (0.996109, 0.003891));
    float v01 = dot (texture2D (uState, fract (a + vec2 (0.0, one.y))).ba, vec2 (0.996109, 0.003891));
    float v11 = dot (texture2D (uState, fract (a + one)).ba, vec2 (0.996109, 0.003891));
    return mix (mix (v00, v10, f.x), mix (v01, v11, f.x), f.y);
}
vec3 scene (vec2 p)
{
    vec2 uv = grid (p);
    float v = coralAt (uv);
    vec2 e = vec2 (1.2) / uStateRes;
    vec2 slope = vec2 (coralAt (uv + vec2 (e.x, 0.0)) - coralAt (uv - vec2 (e.x, 0.0)), coralAt (uv + vec2 (0.0, e.y)) - coralAt (uv - vec2 (0.0, e.y)));
    vec3 n = normalize (vec3 (-slope * kv (uKnob.z, 0.0, 7.0, 20.0), 0.35));
    vec3 l = normalize (vec3 (-0.55, 0.65, 0.55));
    float lit = max (dot (n, l), 0.0);
    float body = smoothstep (0.07, 0.3, v);
    float s = spec (clamp (length (p) * 0.45, 0.0, 1.0));
    float hue = v * 0.9 + length (p) * 0.12 + uTime * 0.02;
    // shadow cast on the sea floor, and a faint shimmer of light through the water
    float shadow = smoothstep (0.07, 0.3, coralAt (uv + vec2 (-6.0, 7.0) / uStateRes));
    float caustic = pow (1.0 - abs (vnoise (p * 4.0 + uTime * 0.25) - vnoise (p * 4.0 - uTime * 0.2 + 7.0)), 10.0);
    vec3 col = pal (0.65) * (0.03 + uBass * 0.08 + caustic * 0.07) * (1.0 - shadow * 0.75) * (1.0 - body);
    // soft living flesh: light creeps into the thin edges
    float thin = body * (1.0 - smoothstep (0.14, 0.38, v));
    vec3 flesh = pal (hue) * (0.1 + lit * 0.75) * (0.6 + s * 0.8 + uBeat * 0.2);
    flesh += pal (hue + 0.3) * thin * (0.45 + s * 0.9);
    flesh += vec3 (pow (max (dot (reflect (-l, n), vec3 (0.0, 0.0, 1.0)), 0.0), 26.0)) * 0.5;
    flesh += mix (pal (hue + 0.45), vec3 (1.0), 0.3) * smoothstep (0.3, 0.45, v) * (0.08 + s * s * 0.7);
    col = mix (col, flesh, body);
    col += pal (hue + 0.4) * smoothstep (0.02, 0.12, length (slope)) * (0.06 + s * s * 0.8) * kv (uKnob.w, 0.0, 1.0, 4.0);
    return col * (1.0 - 0.25 * smoothstep (0.8, 2.0, length (p)));
}
)GLSL";

// 21: Spiral waves: three substances that each eat the next, which makes turning spirals (like the Belousov-Zhabotinsky reaction)
inline const char* const kWavesStep = R"GLSL(
vec4 grow()
{
    vec2 px = vUv * uStateRes;
    if (uInit > 0.5)
    {
        vec2 b = floor (px / 3.0);
        return vec4 (hash (b), hash (b + 17.0), hash (b + 41.0), 1.0);
    }
    float reach = mix (1.5, 0.85, uDetail) * kv (uKnob.x, 0.6, 1.0, 1.6);
    vec3 sum = vec3 (0.0);
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i)
            sum += cell (vec2 (float (i), float (j)) * reach).rgb;
    sum /= 9.0;
    vec3 eat = vec3 (1.2 * kv (uKnob.y, 0.85, 1.0, 1.25) + uBass * 0.15, 1.0, 1.0);   // (each pair is counted once for and once against, so nothing grows out of nothing)
    vec3 v = sum + sum * (eat * sum.gbr - eat.zxy * sum.brg);
    v += (vec3 (hash (px + uTick * 0.13), hash (px.yx + uTick * 0.29), hash (px + uTick * 0.47 + 9.0)) - 0.5) * 0.012;   // (keeps all three alive)
    // a strong beat stirs a patch up, out of which new spirals grow
    float turnNo = floor (uTick / 24.0);
    vec2 at = vec2 (hash (vec2 (turnNo, 4.0)), hash (vec2 (9.0, turnNo))) * uStateRes;
    if (mod (uTick, 24.0) < 1.0 && uBeat > 0.45 && length (torus (px, at)) < 3.0 + uBass * 12.0)
        v = vec3 (hash (floor (px / 3.0) + turnNo), hash (floor (px / 3.0) + turnNo + 5.0), hash (floor (px / 3.0) + turnNo + 11.0));
    return vec4 (clamp (v, 0.0, 1.0), 1.0);
}
)GLSL";

inline const char* const kWaves = R"GLSL(
vec3 scene (vec2 p)
{
    vec2 uv = grid (p);
    vec3 v = texture2D (uState, fract (uv)).rgb;
    vec2 e = vec2 (1.5) / uStateRes;
    vec2 slope = vec2 (texture2D (uState, fract (uv + vec2 (e.x, 0.0))).r - texture2D (uState, fract (uv - vec2 (e.x, 0.0))).r,
                       texture2D (uState, fract (uv + vec2 (0.0, e.y))).r - texture2D (uState, fract (uv - vec2 (0.0, e.y))).r);
    float t = uTime * 0.03;
    vec3 w = pow (v, vec3 (2.6));
    vec3 col = pal (t) * w.r + pal (t + 0.2) * w.g * 0.65 + pal (t + 0.45) * w.b * 0.35;
    vec3 n = normalize (vec3 (-slope * kv (uKnob.z, 0.0, 3.4, 10.0), 0.4));
    vec3 l = normalize (vec3 (-0.5, 0.65, 0.55));
    float lit = max (dot (n, l), 0.0);
    float s = spec (clamp (v.r * 0.7, 0.0, 1.0));
    col *= (0.12 + lit * 1.15) * (0.7 + s * 0.75 + uBeat * 0.2);
    col += vec3 (pow (max (dot (reflect (-l, n), vec3 (0.0, 0.0, 1.0)), 0.0), 30.0)) * (0.1 + v.r * 0.55);
    col += pal (t + 0.5) * smoothstep (0.14, 0.42, length (slope)) * (0.06 + uTreble * 0.6) * kv (uKnob.w, 0.0, 1.0, 4.0);
    col += pal (0.65) * 0.025;
    return col * (1.0 - 0.3 * smoothstep (0.7, 2.0, length (p)));
}
)GLSL";

// 22: Smoke flow: three coloured smokes, blown out by the sound and stirred by slowly changing whirls
inline const char* const kSmokeStep = R"GLSL(
vec2 whirl (vec2 u, vec2 k, float amp, float phase) { return vec2 (k.y, -k.x) / length (k) * amp * cos (6.2831853 * dot (k, u) + phase); }
vec4 grow()
{
    if (uInit > 0.5) return vec4 (0.0, 0.0, 0.0, 1.0);
    float t = uTime;
    vec2 px = vUv * uStateRes;
    vec2 u = vUv;
    u += 0.05 * vec2 (sin (6.2831853 * (u.y * 2.0) + t * 0.31), sin (6.2831853 * (u.x * 1.0) - t * 0.27));
    float fine = 0.35 + uDetail * 1.1;
    vec2 v = kv (uKnob.x, 0.0, 1.0, 2.5) * (whirl (u, vec2 (1.0, 2.0), 0.9, t * 0.43) + whirl (u, vec2 (3.0, -1.0), 0.8, -t * 0.37 + 1.7)
           + whirl (u, vec2 (-2.0, 3.0), 0.6 * fine, t * 0.61 + 4.0) + whirl (u, vec2 (5.0, 4.0), 0.55 * fine, -t * 0.53 + 2.0)
           + whirl (u, vec2 (9.0, -7.0), 0.3 * fine, t * 0.9));
    vec2 away = torus (px, uStateRes * 0.5) / uStateRes.y;
    v += away / (length (away) + 0.05) * (uBeat * uBeat * uBeat * uBass * 1.4);
    vec3 c = texture2D (uState, fract (vUv - v * (1.1 + uMid * 1.4) / uStateRes)).rgb;
    c = max (c * kv (uKnob.y, 0.975, 0.9945, 0.9985) - 0.0022, 0.0);
    for (int i = 0; i < 9; ++i)
    {
        float k = float (i);
        float s = spec (0.03 + k * 0.09);
        vec2 at = uStateRes * (vec2 (0.5) + vec2 (cos (t * (0.23 + 0.03 * k) + k * 0.698) * (0.2 + 0.035 * mod (k, 4.0)), sin (t * (0.31 + 0.02 * k) + k * 2.1) * 0.36));
        float size = (7.0 + s * s * 30.0) * kv (uKnob.z, 0.3, 1.0, 2.5);
        float d = length (torus (px, at));
        float amount = down (size, size * 0.25, d) * (0.3 + s * s * 0.7);
        vec3 which = mod (k, 3.0) < 0.5 ? vec3 (1.0, 0.0, 0.0) : mod (k, 3.0) < 1.5 ? vec3 (0.0, 1.0, 0.0) : vec3 (0.0, 0.0, 1.0);
        c = mix (c, which, clamp (amount, 0.0, 1.0));
    }
    float ring = abs (length (away) - 0.16 - uBass * 0.12);
    c.r = max (c.r, step (0.9, uBeat) * down (0.012, 0.0, ring) * uBass * 0.8);
    return vec4 (c, 1.0);
}
)GLSL";

inline const char* const kSmoke = R"GLSL(
vec3 scene (vec2 p)
{
    vec2 uv = grid (p);
    vec3 d = texture2D (uState, fract (uv)).rgb;
    vec2 e = vec2 (2.0) / uStateRes;
    float all1 = d.r + d.g + d.b;
    vec3 dx = texture2D (uState, fract (uv + vec2 (e.x, 0.0))).rgb, dy = texture2D (uState, fract (uv + vec2 (0.0, e.y))).rgb;
    vec2 slope = vec2 (dx.r + dx.g + dx.b - all1, dy.r + dy.g + dy.b - all1);
    float t = uTime * 0.02;
    vec3 col = pal (t) * pow (d.r, 0.85) + pal (t + 0.22) * pow (d.g, 0.85) + pal (t + 0.5) * pow (d.b, 0.85);
    // thickness seen from a lamp in the upper left: smoke between it and us casts shade
    float shade = 0.0;
    for (int i = 1; i <= 5; ++i)
    {
        vec3 a = texture2D (uState, fract (uv + vec2 (-5.0, 6.0) * float (i) / uStateRes)).rgb;
        shade += a.r + a.g + a.b;
    }
    col *= 1.5 * exp (-shade * kv (uKnob.w, 0.0, 0.22, 0.6));
    col *= 1.0 + clamp (dot (slope, vec2 (-2.2, 2.6)), -0.6, 0.9);
    col += vec3 (1.0, 0.95, 0.9) * smoothstep (0.85, 1.7, all1) * 0.28;
    col += pal (t + 0.5) * min (length (slope) * 1.4, 0.6) * (0.2 + uTreble);
    // a soft light in the room behind the smoke
    col += pal (0.65) * (0.025 + uBass * 0.08) * exp (-length (p) * 1.1) * (1.0 - min (all1, 1.0));
    col += pal (0.9) * stars (p, 16.0, uTime * 0.006) * (0.1 + uTreble * 0.4) * (1.0 - min (all1 * 2.0, 1.0));
    return col * (0.85 + uLevel * 0.3 + uBeat * 0.15);
}
)GLSL";

//==============================================================================
struct SimInfo
{
    int w = 0, h = 0;            // the size of the state (cells)
    float rate = 0;              // steps per sixtieth of a second at speed 1
    int warm = 0;                // steps taken at once when the scene starts, so that there is something to see
    bool smooth = false;         // the state may be read between its cells
    const char* step = nullptr;  // the step shader (null: the scene is not an evolving one)
};

inline SimInfo simInfo (int scene)
{
    switch (scene)
    {
        case 20: return { 480, 270, 9.0f, 700, false, kCoralStep };
        case 21: return { 320, 180, 0.6f, 260, true,  kWavesStep };
        case 22: return { 640, 360, 1.4f, 220, true,  kSmokeStep };
        default: return {};
    }
}
} // namespace vis
} // namespace tk
