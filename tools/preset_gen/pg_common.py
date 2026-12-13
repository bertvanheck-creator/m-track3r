"""Shared machinery of the preset generator: value specs, sampling, naming, output strings.

A *spec* describes how one value is chosen for one preset:
    3.5                   fixed value
    (0.2, 0.6)            a random float in that range
    ('i', 2, 5)           a random integer (both ends included)
    ('l', 200, 2000)      a random float, evenly spread on a log scale (cutoffs, times)
    [a, b, c]             one of the entries (each entry is a spec again, so [0, 0, (.1,.3)] means "usually 0")
    callable(cur, rng)    computed from the values chosen so far (cur) and the random generator
A *recipe* is a dict key -> spec; several recipes are merged (later ones win) and sampled key by key in insertion order.
The special key 'fx' holds a list of options, an option being a list of slots ('reverb', spec, spec, ...), one of the options is chosen.
"""
import math
import random

from pg_keys import KEYMAP, LAYER_KEYS, FX_TYPES, FX_RANGES, SRC, DST


def sample(spec, rng, cur):
    if callable(spec):
        return spec(cur, rng)
    if isinstance(spec, list):
        return sample(rng.choice(spec), rng, cur)
    if isinstance(spec, tuple):
        if spec and spec[0] == 'i':
            return rng.randint(spec[1], spec[2])
        if spec and spec[0] == 'l':
            return math.exp(rng.uniform(math.log(spec[1]), math.log(spec[2])))
        return rng.uniform(spec[0], spec[1])
    return spec


def merge(*recipes):
    out = {}
    for r in recipes:
        if r:
            out.update(r)
    return out


def fmt(v):
    if isinstance(v, bool):
        return '1' if v else '0'
    if isinstance(v, int):
        return str(v)
    if abs(v - round(v)) < 1e-9:
        return str(int(round(v)))
    a = abs(v)
    s = f"{v:.3f}" if a < 10 else (f"{v:.2f}" if a < 100 else f"{v:.1f}")
    s = s.rstrip('0').rstrip('.')
    return s if s not in ('', '-', '-0') else '0'


class Sound:
    """The values chosen for one sound (a preset, or one layer of a Layers preset)."""

    def __init__(self):
        self.v = {}          # key -> number
        self.fx = []         # [(typeName, [values])]
        self.mm = []         # [(src, dst, amount)] matrix rows
        self.extra = {}      # other raw key=value (macros, free envelopes / LFOs)


def resolve(recipe, rng, allowed=None):
    """Sample a merged recipe into a Sound; every key is clamped into its range (and integers rounded)."""
    s = Sound()
    cur = s.v
    for key, spec in recipe.items():
        if key == 'fx':
            opt = rng.choice(spec)
            for slot in opt:
                name = slot[0]
                t = FX_TYPES[name]
                vals = []
                for i, sp in enumerate(slot[1:]):
                    x = sample(sp, rng, cur)
                    lo, hi = FX_RANGES[t][i]
                    vals.append(min(hi, max(lo, x)))
                s.fx.append((name, vals))
            continue
        if key == 'mm':
            for row in spec:
                if rng.random() < (row[3] if len(row) > 3 else 1.0):
                    s.mm.append((row[0], row[1], sample(row[2], rng, cur)))
            continue
        if key == 'ex':
            for kk, sp in spec.items():
                s.extra[kk] = sample(sp, rng, cur)
            continue
        if key in LAYER_KEYS:
            lo, hi = LAYER_KEYS[key]
            s.v[key] = min(hi, max(lo, sample(spec, rng, cur)))
            continue
        if key not in KEYMAP:
            raise KeyError('unknown key ' + key)
        _, kind, lo, hi = KEYMAP[key]
        x = sample(spec, rng, cur)
        x = min(hi, max(lo, x))
        s.v[key] = int(round(x)) if kind == 'i' else float(x)
    return s


def sound_text(s, layer_prefix=None):
    parts = []
    for k, v in s.v.items():
        parts.append(f"{k}={fmt(v)}")
    for i, (name, vals) in enumerate(s.fx):
        parts.append(f"fx{i}={FX_TYPES[name]}")
        for j, x in enumerate(vals):
            parts.append(f"fx{i}p{j}={fmt(x)}")
    for i, (src, dst, amt) in enumerate(s.mm):
        parts.append(f"mm{i}s={SRC[src]} mm{i}d={DST[dst]} mm{i}a={fmt(amt)}")
    for k, v in s.extra.items():
        parts.append(f"{k}={fmt(v)}")
    return ' '.join(parts)


class Namer:
    """Unique names per engine, at most 24 characters."""

    def __init__(self):
        self.used = set()

    def take(self, candidates, fallback):
        for c in candidates:
            if c and len(c) <= 24 and c.lower() not in self.used:
                self.used.add(c.lower())
                return c
        base = fallback
        n = 2
        while True:
            c = f"{base[:20]} {n}"
            if c.lower() not in self.used:
                self.used.add(c.lower())
                return c
            n += 1

    def reserve(self, name):
        self.used.add(name.lower())


def features(p, fxnames=()):
    """Words that are true for a sound with the values in p (synth member names)."""
    w = []
    f = p.get('filtType', 0)
    c = p.get('cutoff', 8000)
    if f in (1,) and c < 600:
        w += ['Dark', 'Deep', 'Muffled']
    if f in (1,) and 6000 < c:
        w += ['Bright', 'Open']
    if f in (2, 3):
        w += ['Thin', 'Airy']
    if p.get('reso', 0) > 0.6 and f > 0:
        w += ['Squelchy', 'Resonant', 'Screaming']
    a = p.get('attack', 0.005)
    if a > 0.5:
        w += ['Slow', 'Swelling', 'Rising']
    elif a > 0.15:
        w += ['Soft', 'Gentle']
    if p.get('release', 0.15) > 1.4:
        w += ['Long', 'Lingering']
    if p.get('uniVoices', 1) >= 5:
        w += ['Wide', 'Fat', 'Super', 'Massive']
    elif p.get('uniVoices', 1) >= 2:
        w += ['Thick', 'Detuned']
    if p.get('drive', 0) > 0.4:
        w += ['Dirty', 'Gritty', 'Hot']
    if p.get('crush', 0) > 0.15:
        w += ['Lo-Fi', 'Crunchy']
    if p.get('glide', 0) > 0.05:
        w += ['Gliding', 'Sliding']
    if p.get('lfoDepth', 0) > 0.4 and p.get('lfoTarget', 0) in (1, 4, 5):
        w += ['Moving', 'Wobbly', 'Pulsing']
    if p.get('fmAmount', 0) > 0.25:
        w += ['Metallic', 'Glassy']
    if p.get('sustain', 1) < 0.05 and p.get('decay', 1) < 0.3:
        w += ['Short', 'Tight', 'Snappy']
    if p.get('vaChorus', 0) > 0.45:
        w += ['Ensemble', 'Lush']
    if 'reverb' in fxnames:
        w += ['Spacious', 'Airy', 'Vast']
    if 'delay' in fxnames:
        w += ['Echo', 'Dub']
    if 'chorus' in fxnames:
        w += ['Shimmering']
    if 'distort' in fxnames:
        w += ['Fuzzy', 'Burnt']
    if 'halftime' in fxnames:
        w += ['Slowed']
    return w


NEUTRAL = ['Classic', 'Modern', 'Vintage', 'Studio', 'Prime', 'Royal', 'Neon', 'Velvet', 'Crystal', 'Solid', 'Pure', 'Basic', 'Simple', 'Grand', 'Cool', 'Warm',
           'Sharp', 'Smooth', 'Rough', 'Bold', 'Fresh', 'Mellow', 'Rich', 'Silky', 'Rusty', 'Hazy', 'Golden', 'Silver', 'Iron', 'Amber', 'Dusty', 'Frosty']
