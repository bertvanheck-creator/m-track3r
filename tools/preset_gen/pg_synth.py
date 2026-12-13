"""Builds the factory bank of one engine (0 Classic, 1 Wavetable, 2 Granular, 3 Additive): a role template + an engine core (+ an archetype for FX / Perc), with a seeded jitter.
rows: (engine, bank, name, text)."""
import random
import zlib

import pg_classic, pg_wavetable, pg_granular, pg_additive, pg_arche
from pg_common import *
from pg_roles import *

MODS = {0: pg_classic, 1: pg_wavetable, 2: pg_granular, 3: pg_additive}

# (preset counts of a role; the first role `Lead` takes what is needed to reach the total)
BASE_COUNTS = {'Bass': 16, 'Lead': 20, 'Pad': 18, 'Keys': 12, 'Pluck': 12, 'Strings': 8, 'Brass': 8, 'Organ': 8, 'Arp': 12, 'Stab': 10, 'Retro': 8, 'Ambient': 10, 'Bell': 8, 'Perc': 12, 'FX': 14}
CLASSIC_COUNTS = {'Bass': 18, 'Lead': 20, 'Pad': 14, 'Keys': 10, 'Pluck': 12, 'Strings': 8, 'Brass': 8, 'Organ': 8, 'Arp': 12, 'Stab': 8, 'Retro': 10, 'Ambient': 6, 'Bell': 6, 'Perc': 16, 'FX': 14}

THEMES = {
    'Bass': ['Subterranean', 'Tectonic', 'Basement Floor', 'Low Tide', 'Heavy Machinery', 'Undertow', 'Foundation', 'Deep Cellar', 'Thunder Road', 'Bottomless', 'Concrete', 'Dark Matter', 'Rolling Thunder', 'Bruiser'],
    'Lead': ['Skyline', 'Spotlight', 'Solo Flight', 'Neon Runner', 'Razor Edge', 'High Voltage', 'Daydream', 'Torch Song', 'Last Light', 'Front Row', 'Comet', 'Tightrope', 'Silver Tongue', 'Sunburst'],
    'Pad': ['Aurora', 'Nebula', 'Velvet Hour', 'Slow Tide', 'Open Sky', 'Warm Front', 'Cathedral Air', 'Afterglow', 'Moonlit', 'Horizon', 'Lullaby', 'Still Water', 'Twilight', 'Sunrise Wash', 'Soft Focus'],
    'Keys': ['Late Night', 'Rainy Day', 'Smoke Room', 'Studio A', 'Lounge', 'Old Upright', 'Wurly Dreams', 'Chapel', 'Sunday Morning', 'Back Porch', 'Cafe', 'Honey', 'Mellow Gold'],
    'Pluck': ['Droplet', 'Fingertip', 'Tin Whistle', 'Picked Clean', 'Garden Path', 'Tiny Dancer', 'Wire Walker', 'Sparrow', 'Marble Run', 'Pebble', 'Bamboo', 'Cricket'],
    'Strings': ['Silk Road', 'Hall Ensemble', 'Chamber', 'Rosin', 'Longbow', 'Winter Strings', 'Velour', 'Orchard', 'Concert Hall', 'Cinema', 'Swell'],
    'Brass': ['Fanfare', 'Big Band', 'Horn Stack', 'Parade', 'Gold Rush', 'Town Square', 'Marching', 'Victory', 'Sunset Brass', 'Stadium'],
    'Organ': ['Sunday Service', 'Cathedral', 'Rock Church', 'Smoky Club', 'Pipe Dream', 'Vestry', 'Gospel', 'Nave', 'Chapel Bell', 'Fairground'],
    'Arp': ['Clockwork', 'Treadmill', 'Night Drive', 'Circuit', 'Bouncing Ball', 'Typewriter', 'Metronome', 'Carousel', 'Sprinkler', 'Escalator', 'Domino', 'Gear Train', 'Ticker'],
    'Stab': ['Rave Hit', 'House Chord', 'Punch Card', 'Club Stab', 'Warehouse', 'Hands Up', 'Brass Knuckle', 'Gunshot', 'Flash', 'Sidechain', 'Rewind'],
    'Retro': ['Arcade Boss', 'Level One', 'Joystick', 'Game Over', 'Coin Slot', 'Pixel Dust', 'Cartridge', 'Boss Fight', 'Bonus Stage', 'High Score', 'Pocket Synth'],
    'Ambient': ['Deep Space', 'Fog Bank', 'Glacier', 'Tidal Pool', 'Weightless', 'Dream State', 'Mist', 'Observatory', 'Drifting Island', 'Cloud Atlas', 'Floating World', 'Silent Lake'],
    'Bell': ['Church Tower', 'Wind Chimes', 'Ice Bell', 'Temple', 'Music Box', 'Glass Harmonica', 'Crystal Shop', 'Sleigh', 'Small Gong', 'Dinner Bell'],
    'Perc': ['Wooden Fish', 'Tin Can', 'Pebble Drop', 'Hand Drum', 'Rim Tap', 'Bucket', 'Anvil', 'Gravel', 'Spoon', 'Marble Tap'],
    'FX': ['Hyperspace', 'Wormhole', 'Reactor', 'Power Down', 'Distant Storm', 'Engine Room', 'Warp Core', 'Signal Lost', 'Radar Sweep', 'Tractor Beam', 'Underwater', 'Overload', 'Ghost Train', 'Dial-up'],
}

BANK_NAME = {'Perc': 'Perc', 'FX': 'FX', 'Crazy': 'Crazy'}


def fit_counts(base, total, fixed_extra, adjust='Lead'):
    c = dict(base)
    cur = sum(c.values()) + fixed_extra
    c[adjust] += total - cur
    return c


_order = {}


def pick_core(engine, role, rng, k):
    """(core name, adjective words, recipe) of the k-th preset of the role."""
    if engine == 0:
        key = (0, role)
        if key not in _order:
            if role == 'FX':
                names = {'Saw', 'Super Saw', 'Square', 'Pulse', 'Ring Mod', 'FM Drive', 'Noisy Saw', 'Detuned Squares', 'Hard Sync', 'Crushed', 'Triangle', 'Sine', 'Twin Saw', 'Wavefold'}
                lst = [c for c in pg_classic.CORES if c[0] in names]
            else:
                lst = [c for c in pg_classic.CORES if role in c[1]]
            rr = random.Random(zlib.crc32(role.encode()))
            rr.shuffle(lst)
            _order[key] = lst
        lst = _order[key]
        nm, _, rec = lst[k % len(lst)]
        return nm, [], dict(rec)
    return MODS[engine].core(role if role != 'FX' else 'FX', rng, k)


def sound_for(engine, role, rng, k, extra=None):
    """A Sound (and its naming words) for a role of an engine."""
    nm, words, rec = pick_core(engine, role, rng, k)
    arch_words = []
    if role == 'FX':
        aw, arch = pg_arche.FX_ARCH[k % len(pg_arche.FX_ARCH)]
        recipe = merge(rec, arch)
        arch_words = aw
    elif role == 'Perc':
        aw, arch = pg_arche.PERC_ARCH[k % len(pg_arche.PERC_ARCH)]
        recipe = merge(ROLES['Perc'], rec, arch)
        arch_words = aw
    else:
        recipe = merge(ROLES[role], rec)
    if extra:
        recipe = merge(recipe, extra)
    s = resolve(recipe, rng)
    return s, nm, words, arch_words


def make_name(namer, rng, role, corename, words, arch_words, s):
    fx = [n for n, _ in s.fx]
    feats = features(s.v, fx)
    nouns = NOUNS.get(role, [role]) if role not in ('FX',) else arch_words
    noun = nouns[0] if role == 'FX' else rng.choice(nouns)
    cands = []
    rng.shuffle(words)
    rng.shuffle(feats)
    nn = list(NEUTRAL)
    rng.shuffle(nn)
    if role == 'FX':
        for w in arch_words:
            cands.append(f"{corename} {w}")
        for a in (words + feats)[:5]:
            cands.append(f"{a} {arch_words[0]}")
            cands.append(f"{a} {corename} {arch_words[0]}")
        for t in THEMES['FX']:
            cands.append(t)
    else:
        if rng.random() < .22 and THEMES.get(role):
            t = THEMES[role][:]
            rng.shuffle(t)
            cands += t[:2]
        cands.append(f"{corename} {noun}")
        for a in words + feats:
            cands.append(f"{a} {corename} {noun}")
            cands.append(f"{a} {noun}")
        for a in nn[:6]:
            cands.append(f"{a} {corename} {noun}")
        for w in rng.sample(nouns, min(3, len(nouns))):
            cands.append(f"{corename} {w}")
    return namer.take(cands, f"{corename} {noun}")


def make_bank(engine, rng, namer, total, existing=0):
    rows = []
    mod = MODS[engine]
    crazy = mod.CRAZY
    base = CLASSIC_COUNTS if engine == 0 else BASE_COUNTS
    if engine == 0:
        base = dict(base)
        base['Perc'] = len(pg_classic.DRUMS)
    counts = fit_counts(base, total, len(crazy))
    k_of = {}
    for role in ROLE_ORDER + ['FX']:
        n = counts.get(role, 0)
        bank = 'Drums' if (role == 'Perc' and engine == 0) else BANK_NAME.get(role, role)
        for i in range(n):
            if role == 'Perc' and engine == 0:
                nm, rec = pg_classic.DRUMS[i % len(pg_classic.DRUMS)]
                s = resolve(merge(ROLES['Perc'], rec), rng)
                name = namer.take([nm, f"{nm} {rng.choice(NEUTRAL)}", f"{rng.choice(NEUTRAL)} {nm}"], nm)
            else:
                s, corename, words, arch_words = sound_for(engine, role, rng, i)
                name = make_name(namer, rng, role, corename, list(words), list(arch_words), s)
            rows.append((engine, bank, name, sound_text(s)))
    for nm, rec in crazy:
        s = resolve(rec, rng)
        name = namer.take([nm], nm)
        rows.append((engine, 'Crazy', name, sound_text(s)))
    return rows
