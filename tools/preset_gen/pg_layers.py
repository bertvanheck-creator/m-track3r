"""Layers engine (5): 2 - 5 layers, every layer the sound of an engine tab (0 wavetable, 1 granular, 2 additive, 3 classic, 4 analog VA) with its own level, tuning and balance.
rows: (5, bank, name, text) with the text "host keys @k lv=.. lt=.. lp=.. key=value ... @k2 ...": the layer segments are read by synApplyParams (SynthParams.h)."""
import os
import random
import re

import pg_arche
import pg_synth
from pg_common import *
from pg_roles import *

LAYER_ENGINE = {0: 1, 1: 2, 2: 3, 3: 0, 4: 4}           # layer -> engine (tab)
LAYER_NAME = {0: 'Wave', 1: 'Grain', 2: 'Add', 3: 'Osc', 4: 'Analog'}

# the analog keys (AnalogParams.h): name -> (lo, hi)
_va_src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'Source', 'AnalogParams.h'), encoding='utf-8').read()
VA_KEYS = {m.group(1): (float(m.group(2)), float(m.group(3))) for m in re.finditer(r'VA_[FI] \("(\w+)", \w+, ([-\d.]+), ([-\d.]+)', _va_src)}

TO_VA = {'wave': 'wave', 'pulseW': 'pw', 'octave': 'oct', 'semi1': 'semi1', 'fine1': 'fine1', 'wave2': 'wave2', 'mix2': 'mix2', 'semi2': 'semi2', 'fine2': 'fine2', 'osc2Mode': 'o2m',
         'subLevel': 'sub', 'subWave': 'subw', 'subOct': 'subo', 'noiseLevel': 'noise', 'noiseColor': 'nc', 'uniVoices': 'uv', 'uniDetune': 'ud', 'uniSpread': 'us', 'uniStack': 'ust',
         'cutoff': 'cut', 'reso': 'res', 'fltEnv': 'fenv', 'fltDecay': 'fdec', 'fltKey': 'fkey', 'fltVel': 'fvel', 'fltDrive': 'fdrv', 'pitchEnv': 'pe', 'pitchTime': 'pt', 'glide': 'glide',
         'vaChorus': 'chorus', 'detuneRand': 'rtune', 'drive': 'drive', 'driveMode': 'drvm', 'ampVel': 'avel', 'envKey': 'ekey', 'width': 'width', 'tilt': 'tilt',
         'attack': 'a', 'decay': 'd', 'sustain': 's', 'release': 'r', 'fmAmount': 'fm', 'fmEnv': 'fmenv'}


def to_va(v):
    """The values of a Classic-style sound as analog VA keys."""
    out = {}
    for k, x in v.items():
        if k in TO_VA:
            out[TO_VA[k]] = x
    ft = v.get('filtType', 1)
    out['flt'] = {0: 6, 1: 2 if v.get('fltSlope', 0) == 0 else 0, 2: 3, 3: 4, 4: 5}.get(ft, 0)
    if v.get('lfoDepth', 0) > 0 and v.get('lfoTarget', 0) in (0, 1, 2, 3) and v.get('lfoShape', 0) in (0, 1):
        out['l1s'] = v.get('lfoShape', 0); out['l1t'] = v.get('lfoTarget', 0); out['l1r'] = v.get('lfoRate', 5); out['l1d'] = v.get('lfoDepth', 0)
        if 'lfoFade' in v: out['lfade'] = v['lfoFade']
    out.setdefault('drift', 0.25); out.setdefault('tol', 0.25)
    if 'uv' in out: out['uv'] = min(8, out['uv'])
    for k in list(out):
        lo, hi = VA_KEYS[k]
        out[k] = min(hi, max(lo, out[k]))
    return out


def va_text(d):
    parts = []
    for k, v in d.items():
        if k not in VA_KEYS: raise KeyError('unknown analog key ' + k)
        parts.append(f"{k}={fmt(v)}")
    return ' '.join(parts)


AFFINITY = {
    'Bass': [0, 3, 4, 2], 'Lead': [0, 3, 4, 2, 1], 'Pad': [0, 2, 1, 4, 3], 'Keys': [0, 2, 3, 1, 4], 'Pluck': [0, 3, 2, 4, 1], 'Strings': [4, 3, 2, 0, 1], 'Brass': [4, 3, 0, 2],
    'Arp': [0, 3, 4, 1], 'Stab': [4, 0, 3, 2], 'Ambient': [1, 2, 0, 4], 'Bell': [2, 0, 1, 3], 'FX': [0, 1, 2, 3, 4], 'Perc': [3, 0, 1, 2],
}
TUNES = {
    'Bass': [0, 0, -12, 0.07, -0.07], 'Lead': [0, 0, 12, 7, 0.08, -0.08, -12], 'Pad': [0, 0, 12, 7, -12, 0.1, -0.1, 19], 'Keys': [0, 0, 12, 0.05, -12], 'Pluck': [0, 0, 12, 0.06, 7],
    'Strings': [0, 0, 12, 0.1, -0.1, -12], 'Brass': [0, 0, 12, -12, 0.06], 'Arp': [0, 0, 12, 7, 0.06], 'Stab': [0, 0, 12, 7, 0.08, -12], 'Ambient': [0, 12, 7, -12, 19, 0.12, -0.12],
    'Bell': [0, 12, 19, 7, 24, 0.05], 'FX': [0, 12, -12, 7, 0.15, -0.15, 24, -24], 'Perc': [0, 12, -12, 0.1],
}
COUNTS = {'Bass': 16, 'Lead': 22, 'Pad': 22, 'Keys': 14, 'Pluck': 12, 'Strings': 10, 'Brass': 8, 'Arp': 10, 'Stab': 10, 'Ambient': 12, 'Bell': 8, 'FX': 14, 'Perc': 10}
BANK_ORDER = ['Bass', 'Lead', 'Pad', 'Keys', 'Pluck', 'Strings', 'Brass', 'Arp', 'Stab', 'Ambient', 'Bell', 'Perc', 'FX']


def layer_recipe(role, layer, rng, env, k):
    """Recipe of one layer: the role template and a core of the engine of the layer, with the shared amplitude envelope."""
    e = LAYER_ENGINE[layer]
    eng = 0 if e == 4 else e
    r = 'FX' if role == 'FX' else role
    nm, words, rec = pg_synth.pick_core(eng, 'Lead' if r in ('FX', 'Perc') else r, rng, k) if r in ('FX', 'Perc') else pg_synth.pick_core(eng, r, rng, k)
    base = ROLES['Pad'] if role == 'FX' else ROLES[role]
    recipe = merge(base, rec, env)
    for k2 in ('fx', 'mm', 'playMode', 'playVoices', 'glideMode', 'bendRange'):
        recipe.pop(k2, None)
    if layer in (4,):
        pass
    return nm, recipe


def compose(role, rng, namer, k, theme_chance=.2):
    aff = AFFINITY[role]
    n = rng.choices([2, 3, 4, 5], [45, 38, 13, 4])[0]
    if role in ('Bass',): n = min(n, 3)
    n = min(n, len(aff))
    # the main layer walks through the first three of the affinity list; the rest are drawn
    main = aff[k % min(3, len(aff))]
    rest = [x for x in aff if x != main]
    rng.shuffle(rest)
    layers = [main] + rest[:n - 1]
    # the shared envelope of the role (the archetype of an FX / Perc preset gives it)
    base_role = ROLES['Pad'] if role == 'FX' else ROLES[role]
    arch = {}
    if role == 'FX':
        arch = dict(pg_arche.FX_ARCH[k % len(pg_arche.FX_ARCH)][1])
    elif role == 'Perc':
        arch = dict(pg_arche.PERC_ARCH[k % len(pg_arche.PERC_ARCH)][1])
    envsrc = {kk: arch.get(kk, base_role[kk]) for kk in ('attack', 'decay', 'sustain', 'release') if kk in arch or kk in base_role}
    es = resolve(envsrc, rng).v
    hostsrc = {'playMode': arch.get('playMode', base_role.get('playMode', 0)), 'fx': arch.get('fx', base_role.get('fx', [[]]))}
    host = resolve(hostsrc, rng)
    heavy = n >= 4
    parts = []
    cores = []
    sounds = []
    for j, ly in enumerate(layers):
        env = dict(es)
        if j > 0 and rng.random() < .3 and role not in ('Perc',):   # a layer with its own time shape: slower in, or a tight attack layer
            env['attack'] = max(env['attack'] * rng.uniform(1.5, 3.5), 0.01) if env['attack'] > .05 else env['attack']
        nm, recipe = layer_recipe(role, ly, rng, merge(arch, env), k + j)
        if heavy:
            recipe['uniVoices'] = rng.randint(1, 3)
        s = resolve(recipe, rng)
        level = 1.0 if j == 0 else rng.uniform(.35, .85)
        tune = 0 if j == 0 else rng.choice(TUNES[role])
        pan = 0 if j == 0 else rng.choice([0, 0, -.3, .3, -.15, .15])
        if role == 'Bass' and j > 0 and rng.random() < .6:
            tune = -12 if ly in (3, 0) else tune
        cores.append((ly, nm))
        txt = f"@{ly} lv={fmt(level)} lt={fmt(tune)} lp={fmt(pan)} ls=1 " + (va_text(to_va(s.v)) if ly == 4 else sound_text(s))
        parts.append(txt)
        sounds.append(s)
    # the host: how the notes are taken (mono / legato) and the effects behind all the layers
    htxt = sound_text(host)
    text = (htxt + ' ' if htxt else '') + ' '.join(parts)
    return text, layers, cores, sounds, host


def name_for(namer, rng, role, layers, cores, sounds, host):
    nouns = NOUNS.get(role, [role]) if role != 'FX' else ['FX', 'Texture', 'Scape', 'Motion']
    noun = rng.choice(nouns)
    fx = [n for n, _ in host.fx]
    feats = features(sounds[0].v, fx)
    rng.shuffle(feats)
    a = LAYER_NAME[layers[0]]
    b = LAYER_NAME[layers[1]]
    cands = []
    if rng.random() < .2 and pg_synth.THEMES.get(role):
        t = pg_synth.THEMES[role][:]
        rng.shuffle(t)
        cands += t[:2]
    if len(layers) == 2:
        cands += [f"{a} + {b} {noun}", f"{b} + {a} {noun}"]
    elif len(layers) == 3:
        cands += [f"{a} {b} {LAYER_NAME[layers[2]]} {noun}", f"Triple {noun}", f"{a} + {b} + {LAYER_NAME[layers[2]]}"]
    else:
        cands += [f"{len(layers)} Layer {noun}", f"Stacked {noun}", f"{len(layers)}-Way {noun}"]
    for f in feats[:4]:
        cands.append(f"{f} {a} + {b}"); cands.append(f"{f} {noun} Stack"); cands.append(f"{f} {noun}")
    for w in rng.sample(NEUTRAL, 5):
        cands.append(f"{w} {a} + {b} {noun}"); cands.append(f"{w} {noun} Stack")
    return namer.take(cands, f"{a} + {b} {noun}")


def L(k, level=1.0, tune=0.0, pan=0.0, **kw):
    """A layer of a hand-made preset: the keys are the ones of its engine (analog keys for layer 4)."""
    return (k, level, tune, pan, kw)


def crazy_text(rng, host, layers):
    parts = []
    s = resolve(host, rng)
    htxt = sound_text(s)
    for k, level, tune, pan, kw in layers:
        lv = sample(level, rng, {}); lt = sample(tune, rng, {}); lp = sample(pan, rng, {})
        if k == 4:
            d = {}
            for kk, sp in kw.items():
                lo, hi = VA_KEYS[kk]
                d[kk] = min(hi, max(lo, sample(sp, rng, d)))
            body = va_text(d)
        else:
            body = sound_text(resolve(kw, rng))
        parts.append(f"@{k} lv={fmt(lv)} lt={fmt(lt)} lp={fmt(lp)} ls=1 " + body)
    return (htxt + ' ' if htxt else '') + ' '.join(parts)


_E = dict(attack=.003, decay=.3, sustain=.8, release=.3)
CRAZY = [
    ('Everything At Once', dict(playMode=0, fx=[[REV_L, DLY_L]]), [
        L(0, 1, 0, 0, wtTable=5, wtPos=.6, wtFold=.6, filtType=1, cutoff=4000, **_E), L(1, .5, 0, .3, grSource=4, grSize=30, grDensity=90, grSpray=.8, grSpread=1, **_E),
        L(2, .6, 12, -.3, adShape=11, adPartials=32, adStretch=.5, **_E), L(3, .6, -12, 0, wave=2, wave2=0, osc2Mode=1, mix2=.8, semi2=5.3, filtType=1, cutoff=2500, **_E),
        L(4, .7, 7, .2, wave=2, wave2=2, o2m=2, mix2=1, semi2=7, pe2=12, flt=0, cut=3500, res=.4, a=.003, d=.3, s=.8, r=.3)]),
    ('Octave Cascade', dict(playMode=0, fx=[[REV_M, DLY_8]]), [
        L(3, 1, -24, 0, wave=2, filtType=1, cutoff=900, reso=.3, **_E), L(4, .8, -12, 0, wave=2, flt=0, cut=2000, res=.3, a=.004, d=.3, s=.8, r=.3), L(0, .8, 0, 0, wtTable=4, wtPos=.4, filtType=1, cutoff=6000, **_E),
        L(2, .6, 12, .2, adShape=0, adPartials=40, adBright=.6, **_E), L(1, .4, 24, -.2, grSource=3, grSize=80, grDensity=60, grSpread=1, **_E)]),
    ('Detune Army', dict(playMode=0, fx=[[CHO_W, REV_M]]), [
        L(3, 1, .12, -.5, wave=2, filtType=1, cutoff=4000, **_E), L(4, 1, -.12, .5, wave=2, flt=0, cut=4000, res=.15, a=.004, d=.3, s=.8, r=.3), L(0, .8, .25, -.2, wtTable=4, wtPos=.3, filtType=1, cutoff=5000, **_E),
        L(2, .7, -.25, .2, adShape=0, adPartials=48, adBright=.65, adFat=.7, **_E)]),
    ('Choir Of Machines', dict(playMode=0, fx=[[REV_XL]]), [
        L(2, 1, 0, 0, adShape=6, adShapeB=9, adMorph=.5, adMorphEnv=.6, adBrightTime=2, adPartials=64, adFat=.6, attack=.6, decay=.5, sustain=.9, release=1.8), L(1, .6, 0, .3, grSource=2, grSize=150, grDensity=30, grSpread=1, attack=.7, decay=.5, sustain=.9, release=1.8),
        L(3, .4, 12, -.3, wave=2, osc2Mode=1, wave2=0, mix2=.7, semi2=7.2, filtType=3, cutoff=1500, reso=.5, attack=.5, decay=.5, sustain=.9, release=1.8), L(0, .5, 0, 0, wtTable=3, wtPos=.5, lfo2Target=0, lfo2Rate=.3, lfo2Depth=.7, attack=.6, decay=.5, sustain=.9, release=1.8)]),
    ('Glass Furnace', dict(playMode=0, fx=[[DIST, REV_L]]), [
        L(0, 1, 0, 0, wtTable=11, wtPos=.5, wtWarpMode=3, wtWarp=.5, filtType=1, cutoff=7000, **_E), L(2, .7, 12, .2, adShape=11, adPartials=40, adStretch=.6, adDamp=.4, attack=.002, decay=1.5, sustain=.2, release=1.2),
        L(4, .6, 0, -.2, wave=2, uv=4, ud=30, drive=.7, drvm=2, flt=0, cut=3000, res=.3, a=.003, d=.4, s=.7, r=.3)]),
    ('Haunted Piano', dict(playMode=0, fx=[[DLY_L, REV_XL]]), [
        L(1, .8, 0, 0, grSource=3, grSize=120, grDensity=40, grSpray=.3, grTone=.6, grLayers=3, attack=.002, decay=2, sustain=.1, release=2), L(2, 1, 0, 0, adShape=11, adPartials=24, adDamp=.7, attack=.002, decay=1.8, sustain=0, release=1.5),
        L(0, .6, 12, .3, wtTable=8, wtPos=.5, attack=.002, decay=1.5, sustain=0, release=1.2), L(3, .5, 0, -.3, wave=0, filtType=1, cutoff=2000, attack=.002, decay=1.2, sustain=0, release=1)]),
    ('Dual Universe', dict(playMode=0, fx=[[REV_XL, DLY_L]]), [
        L(0, 1, 7, -.6, wtTable=2, wtPos=.4, uniVoices=6, uniDetune=24, filtType=1, cutoff=3500, attack=1, decay=1, sustain=.9, release=2.5, vaChorus=.5),
        L(4, 1, -5, .6, wave=2, uv=7, ud=26, us=1, flt=0, cut=2200, res=.2, chorus=.7, a=1.2, d=1, s=.9, r=2.5), L(1, .5, 0, 0, grSource=1, grSize=300, grDensity=20, grSpread=1, attack=1.5, decay=1, sustain=.9, release=3)]),
    ('Stutter Orchestra', dict(playMode=0, fx=[[REV_M]]), [
        L(2, 1, 0, 0, adShape=0, adPartials=48, adBright=.5, adFat=.6, lfoShape=2, lfoTarget=2, lfoRate=(6, 10), lfoDepth=.9, **_E), L(3, .8, 0, 0, wave=2, uniVoices=3, uniDetune=14, filtType=1, cutoff=3000, lfoShape=2, lfoTarget=2, lfoRate=(6, 10), lfoDepth=.9, **_E),
        L(0, .7, 12, 0, wtTable=7, wtStep=1, lfoShape=2, lfoTarget=2, lfoRate=(6, 10), lfoDepth=.9, **_E)]),
    ('Wobble Cannon', dict(playMode=1, fx=[[COMP, DIST]]), [
        L(3, 1, 0, 0, wave=2, wave2=3, mix2=.5, subLevel=.5, filtType=1, cutoff=450, reso=.7, lfoShape=0, lfoTarget=1, lfoRate=(1.8, 3), lfoDepth=.9, drive=.4, attack=.002, decay=.3, sustain=.9, release=.15),
        L(0, .8, 0, 0, wtTable=5, wtFold=.5, filtType=1, cutoff=500, reso=.6, lfoShape=0, lfoTarget=1, lfoRate=(1.8, 3), lfoDepth=.9, attack=.002, decay=.3, sustain=.9, release=.15),
        L(4, .7, -12, 0, wave=3, pw=.3, sub=.6, flt=0, cut=300, res=.6, l1s=0, l1t=1, l1r=2.4, l1d=.9, a=.002, d=.3, s=.9, r=.15)]),
    ('Time Traveller', dict(playMode=0, fx=[[DLY_L, REV_XL]]), [
        L(3, 1, 0, 0, wave=2, pitchEnv=-24, pitchTime=2.2, filtType=1, cutoff=4000, attack=1, decay=1, sustain=.9, release=1.5), L(0, .8, 0, .3, wtTable=11, wtEnv=-.8, wtEnvTime=2, pitchEnv=24, pitchTime=1.5, attack=.01, decay=1.8, sustain=.3, release=1.5),
        L(1, .6, 0, -.3, grSource=1, grBend=-1, grSize=300, grDensity=18, attack=.5, decay=1.5, sustain=.7, release=2)]),
    ('Static Cathedral', dict(playMode=0, fx=[[REV_XL]]), [
        L(2, 1, 0, 0, adShape=1, adPartials=16, adBright=.7, adFat=.4, attack=.4, decay=.5, sustain=1, release=2), L(3, .6, 0, 0, wave=4, noiseColor=1, filtType=3, cutoff=1200, reso=.6, attack=1, decay=.5, sustain=1, release=2.5),
        L(1, .5, 12, 0, grSource=4, grSize=60, grDensity=60, grSpray=.8, grSpread=1, attack=1, decay=.5, sustain=1, release=2.5)]),
    ('Cyborg Brass', dict(playMode=2, fx=[[DIST, REV_S]]), [
        L(4, 1, 0, 0, wave=2, uv=3, ud=16, wave2=2, mix2=.6, fine2=9, flt=0, cut=800, res=.25, fenv=.6, fdec=.3, a=.04, d=.3, s=.9, r=.15, drive=.3), L(3, .7, 0, 0, wave=0, fmAmount=.4, fmRatio=2, fmEnv=.5, filtType=1, cutoff=1500, attack=.04, decay=.3, sustain=.9, release=.15),
        L(0, .6, 12, 0, wtTable=4, wtPos=.4, wtEnv=.6, wtEnvTime=.4, filtType=1, cutoff=2500, attack=.04, decay=.3, sustain=.9, release=.15)]),
    ('Phase Cannon', dict(playMode=0, fx=[[REV_L, DLY_L]]), [
        L(3, 1, 0, 0, wave=2, uniVoices=3, uniDetune=14, filtType=1, cutoff=3000, attack=.002, decay=.5, sustain=.8, release=1), L(0, .9, 0, -.3, wtTable=2, wtPos=.4, filtType=1, cutoff=3500, attack=.4, decay=.5, sustain=.9, release=1.5),
        L(2, .8, 12, .3, adShape=11, adPartials=32, adStretch=.3, attack=.9, decay=.5, sustain=.9, release=2), L(1, .6, 0, 0, grSource=2, grSize=160, grDensity=30, grSpread=1, attack=1.6, decay=.5, sustain=.9, release=2.5),
        L(4, .6, -12, 0, wave=2, uv=5, ud=20, flt=0, cut=1800, res=.2, a=2, d=.5, s=.9, r=2.5, chorus=.6)]),
    ('Sub Zero', dict(playMode=1, fx=[[COMP]]), [
        L(3, 1, -24, 0, wave=0, subLevel=.6, filtType=1, cutoff=250, reso=.2, drive=.3, attack=.003, decay=.6, sustain=.8, release=.2), L(4, .8, -12, 0, wave=3, pw=.4, flt=0, cut=350, res=.35, fenv=.4, fdec=.2, a=.003, d=.4, s=.8, r=.15, drive=.4),
        L(0, .6, 0, 0, wtTable=7, wtPos=.2, filtType=1, cutoff=600, reso=.3, attack=.003, decay=.4, sustain=.7, release=.15)]),
]


def make_bank(rng, namer, total):
    rows = []
    counts = dict(COUNTS)
    counts['Pad'] += total - len(CRAZY) - sum(counts.values())
    for role in BANK_ORDER:
        for i in range(counts[role]):
            text, layers, cores, sounds, host = compose(role, rng, namer, i)
            rows.append((5, role, name_for(namer, rng, role, layers, cores, sounds, host), text))
    for nm, host, layers in CRAZY:
        rows.append((5, 'Crazy', namer.take([nm], nm), crazy_text(rng, host, layers)))
    return rows
