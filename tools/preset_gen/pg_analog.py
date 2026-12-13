"""Analog VA engine (4): 100 more factory presets (the first 100 are in AnalogPresetData.inc). Written as AnalogPresetData2.inc: { category, "name", "key=value ..." }.
Categories 0..9 are the old banks (Bass, Lead, Pad, Strings, Brass, Keys, Sequence, FX, Drums, Retro); 10 Pluck, 11 Organ, 12 Arp, 13 Ambient, 14 Bell, 15 Crazy are new."""
import math
import random

from pg_common import fmt, sample
from pg_layers import VA_KEYS

CATS = ['Bass', 'Lead', 'Pad', 'Strings', 'Brass', 'Keys', 'Sequence', 'FX', 'Drums', 'Retro', 'Pluck', 'Organ', 'Arp', 'Ambient', 'Bell', 'Crazy']
INT_KEYS = {'wave', 'oct', 'semi1', 'wave2', 'o2m', 'subw', 'subo', 'nc', 'uv', 'ust', 'flt', 'f2', 'f2m', 'l1s', 'l1t', 'l2s', 'l2t', 'free', 'drvm'}


def rs(recipe, rng):
    d = {}
    for k, sp in recipe.items():
        if k not in VA_KEYS:
            raise KeyError('unknown analog key ' + k)
        x = sample(sp, rng, d)
        lo, hi = VA_KEYS[k]
        x = min(hi, max(lo, x))
        d[k] = int(round(x)) if k in INT_KEYS else float(x)
    return d


def text(d):
    return ' '.join(f"{k}={fmt(v)}" for k, v in d.items())


def m(*recipes):
    out = {}
    for r in recipes:
        out.update(r)
    return out


# ---- role templates (analog names)
R = {
    'Bass': dict(flt=0, cut=('l', 200, 900), res=(.2, .7), fenv=(.3, .8), fdec=(.1, .35), fsus=(0, .2), fkey=(.2, .5), a=.002, d=(.2, .4), s=(.5, .9), r=(.08, .2), glide=[0, 0, (.02, .1)], drive=[0, (.1, .4)], sub=[0, (.3, .7)], chorus=0, drift=(.1, .3)),
    'Lead': dict(flt=0, cut=('l', 1500, 5000), res=(.15, .5), fenv=(.2, .5), fdec=(.3, .6), fsus=(.3, .6), fkey=(.4, .7), a=.004, d=.3, s=(.7, .9), r=(.15, .3), glide=[0, (.03, .1)], uv=[1, 1, 2, 3], ud=(6, 18), l1s=0, l1t=0, l1r=(5, 6), l1d=(.03, .07), lfade=(.3, .8),
                 chorus=(0, .35), drift=(.2, .4)),
    'Pad': dict(wave2=2, mix2=(.5, .9), fine2=(6, 14), uv=('i', 3, 6), ud=(6, 16), us=.9, flt=0, cut=('l', 800, 2500), res=(.1, .3), fenv=.2, fatk=(.5, 1.2), fdec=(1, 2), fsus=(.5, .7), a=(.4, 1), d=.5, s=.9, r=(.8, 1.6), chorus=(.4, .8), width=(1.1, 1.4), drift=(.3, .6), tol=(.2, .4)),
    'Strings': dict(wave=2, wave2=2, mix2=(.5, .8), fine2=(-9, -4), uv=('i', 3, 5), ud=(7, 12), us=.9, flt=2, cut=('l', 3000, 5500), res=.05, fenv=.1, a=(.2, .4), d=.5, s=.9, r=(.5, .9), chorus=(.7, 1), width=(1.2, 1.4), tilt=(-.1, .1), drift=.3),
    'Brass': dict(wave=2, wave2=2, mix2=(.6, .8), fine2=(5, 10), flt=0, cut=('l', 700, 1300), res=(.15, .3), fenv=(.45, .7), fatk=(.04, .1), fdec=(.25, .4), fsus=(.3, .5), fkey=.5, a=(.02, .06), d=.3, s=(.8, .9), r=(.12, .2), drive=(.1, .3), l1s=0, l1t=0, l1r=5.5, l1d=(.04, .1), lfade=.6),
    'Keys': dict(wave=[0, 1], wave2=0, mix2=(.2, .5), semi2=[12, 7, 19], flt=2, cut=('l', 3000, 7000), res=(.05, .2), fenv=(.2, .4), fdec=(.3, .6), fsus=.2, a=.002, d=(.5, 1.2), s=(.1, .4), r=(.3, .6), chorus=(.2, .5), fm=[0, (.05, .2)], fmenv=(.3, .7)),
    'Sequence': dict(flt=0, cut=('l', 600, 2200), res=(.3, .6), fenv=(.5, .85), fdec=(.08, .25), fsus=0, a=.001, d=(.1, .25), s=(0, .2), r=(.06, .15), drive=[0, (.1, .3)], chorus=0),
    'Arp': dict(flt=[0, 1], cut=('l', 1200, 5000), res=(.2, .5), fenv=(.4, .8), fdec=(.06, .2), fsus=0, a=.001, d=(.08, .2), s=(0, .15), r=(.05, .15), uv=[1, 1, 2], ud=(6, 14), chorus=[0, (.2, .5)]),
    'Pluck': dict(flt=0, cut=('l', 500, 2000), res=(.2, .45), fenv=(.5, .8), fdec=(.1, .3), fsus=0, a=.001, d=(.15, .4), s=0, r=(.1, .25), uv=[1, 2], ud=(6, 12), chorus=[0, (.2, .4)]),
    'Organ': dict(wave=0, wave2=0, mix2=(.5, .7), semi2=[12, 19, 7], sub=(.3, .6), flt=2, cut=('l', 5000, 10000), res=.1, a=.005, d=.1, s=1, r=(.06, .12), chorus=(.3, .7), l2s=0, l2t=1, l2r=(5.5, 6.8), l2d=(.02, .05), avel=0),
    'Ambient': dict(wave=[0, 2, 1], wave2=[0, 1, 2], mix2=(.4, .8), semi2=[0, 7, 12], uv=('i', 3, 6), ud=(10, 24), flt=2, cut=('l', 1500, 4500), res=(.1, .3), a=(1, 2.4), d=1, s=.9, r=(2, 4), chorus=(.7, 1), width=(1.4, 1.8), l1s=6, l1t=1, l1r=(.1, .25), l1d=(.3, .6), drift=(.5, .8)),
    'Bell': dict(wave=0, wave2=0, semi2=[7, 12, 19, 24], mix2=(.3, .6), fm=(.1, .3), fmenv=(.4, .8), flt=2, cut=('l', 6000, 12000), res=.1, a=.001, d=(1.2, 2.5), s=0, r=(.8, 1.8), chorus=(.2, .4), avel=(.6, 1)),
}
CORES = {
    'Saw': dict(wave=2), 'Square': dict(wave=3, pw=(.4, .5)), 'Pulse': dict(wave=3, pw=(.12, .3)), 'Triangle': dict(wave=1), 'Sine': dict(wave=0),
    'Twin Saw': dict(wave=2, wave2=2, mix2=(.7, 1), fine2=(6, 14)), 'Saw Square': dict(wave=2, wave2=3, mix2=(.4, .7), semi2=[-12, 0, 7], fine2=(-8, 8)),
    'Sync': dict(wave=2, lvl1=.4, wave2=2, mix2=1, o2m=2, semi2=('i', 3, 12), pe2=(5, 24), pt=(.15, .4)),
    'Ring': dict(wave=0, wave2=0, o2m=1, mix2=(.6, .9), semi2=('i', 3, 14)),
    'FM': dict(wave=0, wave2=0, mix2=0, fm=(.12, .3), fmenv=(.4, .8)), 'PWM': dict(wave=3, pw=.5, wave2=3, pw2=.5, mix2=.6, l2s=1, l2t=0, l2r=(.4, 1.2), l2d=(.4, .7)),
    'Super': dict(wave=2, uv=('i', 4, 7), ud=(14, 28), us=(.7, 1)), 'Sub Saw': dict(wave=2, sub=(.5, .8), subw=[0, 1]), 'Noisy Saw': dict(wave=2, noise=(.06, .2), nc=[1, 2]),
    'Detuned Pulse': dict(wave=3, pw=(.3, .5), wave2=3, pw2=(.3, .6), mix2=.8, fine2=(8, 15)), 'Fifth Saw': dict(wave=2, wave2=2, semi2=7, mix2=(.4, .7)),
}
ROLE_CORES = {
    'Bass': ['Saw', 'Square', 'Pulse', 'Sub Saw', 'Sync', 'FM', 'PWM', 'Twin Saw', 'Saw Square', 'Triangle'],
    'Lead': ['Saw', 'Super', 'Sync', 'Twin Saw', 'PWM', 'Square', 'Fifth Saw', 'Saw Square', 'Detuned Pulse', 'Noisy Saw'],
    'Pad': ['Saw', 'Super', 'PWM', 'Twin Saw', 'Detuned Pulse', 'Fifth Saw', 'Noisy Saw', 'Triangle'],
    'Strings': ['Saw', 'Super', 'Twin Saw', 'Fifth Saw'],
    'Brass': ['Saw', 'Twin Saw', 'Fifth Saw', 'Saw Square'],
    'Keys': ['Sine', 'Triangle', 'FM', 'Ring', 'Saw Square'],
    'Sequence': ['Saw', 'Square', 'Pulse', 'Sync', 'FM', 'Ring'],
    'Arp': ['Saw', 'Square', 'Pulse', 'Sync', 'FM', 'Triangle', 'Fifth Saw', 'Detuned Pulse'],
    'Pluck': ['Saw', 'Square', 'Pulse', 'Triangle', 'FM', 'Saw Square', 'Twin Saw', 'Detuned Pulse', 'Sine', 'Ring'],
    'Organ': ['Sine', 'Triangle', 'Square', 'Detuned Pulse', 'Fifth Saw', 'FM'],
    'Ambient': ['Saw', 'Super', 'Sine', 'Triangle', 'Ring', 'FM', 'PWM', 'Detuned Pulse', 'Noisy Saw'],
    'Bell': ['Sine', 'FM', 'Ring', 'Triangle', 'Sync', 'Saw Square'],
}
NOUN = {'Bass': ['Bass', 'Sub', 'Low End', 'Growl'], 'Lead': ['Lead', 'Solo', 'Line'], 'Pad': ['Pad', 'Wash', 'Bed', 'Pad'], 'Strings': ['Strings', 'Ensemble', 'Section'], 'Brass': ['Brass', 'Horns', 'Stack'],
        'Keys': ['Keys', 'Tines', 'Clav', 'Piano'], 'Sequence': ['Sequence', 'Pulse', 'Run'], 'Arp': ['Arp', 'Ripple', 'Trill'], 'Pluck': ['Pluck', 'Pick', 'Twang'], 'Organ': ['Organ', 'Drawbars', 'Pipes'],
        'Ambient': ['Ambience', 'Texture', 'Haze', 'Air'], 'Bell': ['Bell', 'Chime', 'Gong', 'Mallet']}
ADJ = ['Warm', 'Dark', 'Bright', 'Soft', 'Hard', 'Fat', 'Thin', 'Wide', 'Dry', 'Lush', 'Dirty', 'Clean', 'Deep', 'Airy', 'Tight', 'Round', 'Sharp', 'Glassy', 'Vintage', 'Modern', 'Rusty', 'Silky', 'Hollow', 'Rich']
COUNTS = {'Bass': 7, 'Lead': 8, 'Pad': 6, 'Strings': 4, 'Brass': 4, 'Keys': 5, 'Sequence': 4, 'Arp': 8, 'Pluck': 10, 'Organ': 6, 'Ambient': 8, 'Bell': 6}
ROLE_CAT = {k: CATS.index(k) for k in COUNTS}

# hand-made banks: FX, Drums, Retro and the crazy ones
HAND = {
    'FX': [
        ('Analog Riser', dict(wave=2, uv=3, ud=20, flt=0, cut=300, res=.5, fenv=1, fatk=2.4, fdec=.5, fsus=1, pe=-24, pt=2.4, a=1.5, d=.5, s=1, r=.8, chorus=.4)),
        ('Laser Tag', dict(wave=2, wave2=3, mix2=.4, pe=48, pt=.14, flt=0, cut=4000, res=.4, a=.001, d=.2, s=0, r=.1, drive=.2)),
        ('Noise Sweeper', dict(wave=4, flt=2, cut=400, res=.6, fenv=.9, fdec=2, fsus=0, a=.2, d=2, s=0, r=1, noise=.8, nc=1, chorus=.3)),
        ('Power Down', dict(wave=2, pe=12, pt=1.6, flt=0, cut=2500, res=.3, fenv=-.6, fdec=1.5, a=.005, d=1.8, s=0, r=.6, drive=.3)),
        ('Cave Drip', dict(wave=0, pe=14, pt=.04, flt=2, cut=3500, a=.001, d=.4, s=0, r=.4, chorus=.3)),
        ('Alarm Bell', dict(wave=3, pw=.5, l1s=2, l1t=0, l1r=3.5, l1d=.22, flt=2, cut=4000, a=.01, d=.3, s=1, r=.3)),
    ],
    'Drums': [
        ('Analog Kick 2', dict(wave=0, pe=36, pt=.05, flt=0, cut=700, res=.1, a=.001, d=.35, s=0, r=.1, drive=.2)),
        ('Noise Hat 2', dict(wave=4, nc=3, flt=3, cut=6500, res=.2, a=.001, d=.06, s=0, r=.04)),
        ('Sync Tom', dict(wave=2, wave2=2, o2m=2, mix2=1, semi2=5, pe=14, pt=.1, pe2=18, flt=0, cut=2000, res=.2, a=.001, d=.35, s=0, r=.15)),
    ],
    'Retro': [
        ('Chip Lead', dict(wave=3, pw=.25, flt=6, a=.001, d=.2, s=.7, r=.05, l1s=0, l1t=0, l1r=6, l1d=.03, lfade=.4, glide=.02, chorus=0, drift=0, tol=0)),
        ('Tracker Bass', dict(wave=3, pw=.5, flt=6, a=.001, d=.2, s=.8, r=.04, chorus=0, drift=0, tol=0, glide=.01)),
        ('Hollow Arcade', dict(wave=3, pw=.5, wave2=3, pw2=.3, mix2=.5, semi2=7, flt=6, a=.001, d=.15, s=.7, r=.06, chorus=0, drift=0, tol=0)),
    ],
    'Crazy': [
        ('Sync Storm', dict(wave=2, lvl1=.3, wave2=2, mix2=1, o2m=2, semi2=19, pe2=48, pt=1.2, uv=4, ud=30, flt=0, cut=5000, res=.4, drive=.5, drvm=2, l2s=1, l2t=5, l2r=.4, l2d=.8, a=.003, d=.4, s=.85, r=.3)),
        ('Ring Of Doom', dict(wave=2, wave2=3, o2m=1, mix2=1, semi2=(5.2, 5.7), fine2=(-30, 30), flt=0, cut=2500, res=.6, fenv=.5, fdec=.5, drive=.6, drvm=2, l1s=3, l1t=1, l1r=8, l1d=.35, a=.003, d=.4, s=.7, r=.3)),
        ('Feedback Choir', dict(wave=0, fm=.8, fmenv=-.5, uv=5, ud=35, us=1, flt=2, cut=1800, res=.5, l1s=6, l1t=1, l1r=.2, l1d=.7, l2s=1, l2t=1, l2r=.3, l2d=.5, a=.9, d=.5, s=1, r=2, chorus=.8)),
        ('Bit Saw Swarm', dict(wave=2, uv=8, ud=90, us=1, flt=0, cut=2500, res=.5, fdrv=.7, drive=.8, drvm=1, l1s=3, l1t=0, l1r=18, l1d=.25, a=.01, d=.3, s=.9, r=.2)),
        ('Pitch Avalanche', dict(wave=2, wave2=3, mix2=.5, sub=.5, pe=-48, pt=2, flt=0, cut=1500, res=.5, fenv=.5, fdec=1.5, drive=.5, a=.002, d=1.5, s=.3, r=1, chorus=.3)),
        ('Acid Meltdown', dict(wave=2, flt=0, cut=180, res=.97, fenv=1, fdec=.35, fsus=0, fkey=.5, drive=.8, drvm=2, fdrv=.8, glide=.1, a=.001, d=.3, s=.5, r=.1, l2s=3, l2t=2, l2r=6, l2d=.3, chorus=0)),
        ('Siren Planet', dict(wave=3, pw=.5, wave2=2, mix2=.5, fine2=13, l1s=1, l1t=0, l1r=2.2, l1d=1, l2s=1, l2t=2, l2r=.3, l2d=.7, flt=0, cut=3500, res=.4, a=.05, d=.3, s=1, r=.4, chorus=.5)),
        ('Void Choir', dict(wave=4, noise=.8, nc=1, flt=2, cut=1200, res=.65, l2s=6, l2t=2, l2r=.12, l2d=.8, uv=1, a=1.4, d=.5, s=1, r=2.5, chorus=.9, width=1.8, drift=.8)),
        ('Wobble Reactor', dict(wave=2, wave2=3, mix2=.5, sub=.6, flt=0, cut=350, res=.75, l1s=1, l1t=1, l1r=(1.8, 3.2), l1d=.9, drive=.5, a=.002, d=.3, s=.9, r=.15, glide=.05)),
        ('Dying Robot', dict(wave=2, wave2=3, o2m=1, mix2=.8, semi2=-5, pe=-12, pt=1.4, flt=0, cut=1200, res=.7, l1s=3, l1t=1, l1r=11, l1d=.45, drive=.4, a=.01, d=1.2, s=.3, r=.6)),
        ('Glass Eater', dict(wave=0, wave2=0, o2m=1, mix2=1, semi2=19.4, fm=.5, fmenv=.7, flt=2, cut=9000, res=.2, l2s=3, l2t=9, l2r=14, l2d=.4, a=.002, d=1.2, s=.1, r=1, chorus=.4)),
        ('Slow Motion Rave', dict(wave=2, uv=6, ud=45, us=1, wave2=3, mix2=.4, semi2=-12, flt=0, cut=700, res=.55, fenv=.7, fatk=.3, fdec=2.5, fsus=.2, l1s=4, l1t=1, l1r=.35, l1d=.8, drive=.4, a=.01, d=.6, s=.8, r=1.5, chorus=.6, width=1.6)),
    ],
}
HAND_NOTE = {'FX': 7, 'Drums': 8, 'Retro': 9, 'Crazy': 15}


def build(rng, reserved):
    used = {n.lower() for n in reserved}
    rows = []

    def take(cands):
        for c in cands:
            if len(c) <= 24 and c.lower() not in used:
                used.add(c.lower())
                return c
        n = 2
        while True:
            c = f"{cands[0][:20]} {n}"
            if c.lower() not in used:
                used.add(c.lower()); return c
            n += 1

    for role in COUNTS:
        cores = ROLE_CORES[role][:]
        rng.shuffle(cores)
        for i in range(COUNTS[role]):
            cn = cores[i % len(cores)]
            d = rs(m(R[role], CORES[cn]), rng)
            # a few touches that make every preset its own (drift, tolerance, a little drive) without changing its character
            d.setdefault('drift', round(rng.uniform(.1, .4), 2)); d.setdefault('tol', round(rng.uniform(.1, .4), 2))
            noun = rng.choice(NOUN[role]); adj = rng.choice(ADJ); adj2 = rng.choice(ADJ)
            name = take([f"{cn} {noun}", f"{adj} {cn} {noun}", f"{adj} {noun}", f"{adj2} {cn} {noun}", f"{adj} {adj2} {noun}"])
            rows.append((ROLE_CAT[role], name, text(d)))
    for bank, lst in HAND.items():
        for nm, rec in lst:
            d = rs(rec, rng)
            rows.append((HAND_NOTE[bank], take([nm]), text(d)))
    return rows


if __name__ == '__main__':
    import re, os
    reserved = re.findall(r'\{ \d+, "([^"]+)"', open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'Source', 'AnalogPresetData.inc'), encoding='utf-8').read())
    print(len(reserved))
    rows = build(random.Random(77), reserved)
    print(len(rows))
    for r in rows[::7]:
        print(CATS[r[0]], '|', r[1], '|', r[2][:150])
