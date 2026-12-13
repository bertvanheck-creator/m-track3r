"""Wavetable engine (1): the table and how it moves, per role; crazy presets."""
from pg_roles import *

TABLE_NAMES = ['Shapes', 'Pulse Width', 'Harmonic', 'Vowel', 'Sync Saw', 'Folder', 'Organ', 'Digital', 'FM Bell', 'Resonance', 'Octaves', 'Metal']

ROLE_TABLES = {
    'Bass': [0, 1, 4, 5, 7, 9, 10], 'Lead': [0, 1, 2, 4, 5, 7, 9, 10, 3], 'Pad': [0, 1, 2, 3, 6, 8, 9, 10, 11], 'Keys': [0, 2, 6, 8, 10, 3],
    'Pluck': [0, 2, 5, 7, 8, 9, 11], 'Strings': [0, 1, 2, 4, 9], 'Brass': [4, 5, 9, 0], 'Organ': [6, 10, 0, 2], 'Arp': [0, 1, 4, 5, 7, 8, 9],
    'Stab': [4, 5, 7, 9, 11], 'Retro': [7, 1, 0, 4, 5], 'Ambient': [2, 3, 8, 10, 11, 6], 'Bell': [8, 11, 2, 10], 'Perc': [7, 8, 11, 5, 9],
    'FX': [5, 7, 9, 11, 3, 8, 4],
}

# how the table moves: name words, and the recipe
STYLES = {
    'static': (['Steady', 'Plain', 'Still'], dict(wtPos=(0, 1))),
    'sweep': (['Sweeping', 'Opening', 'Rising'], dict(wtPos=(0, .55), wtEnv=(.3, .9), wtEnvTime=(.2, 1.6))),
    'dive': (['Falling', 'Closing', 'Diving'], dict(wtPos=(.5, 1), wtEnv=(-.9, -.3), wtEnvTime=(.2, 1))),
    'lfo': (['Morphing', 'Moving', 'Breathing'], dict(wtPos=(.1, .9), lfo2Shape=[0, 1], lfo2Target=0, lfo2Rate=(.1, 2), lfo2Depth=(.2, .7))),
    'warp': (['Bent', 'Warped', 'Twisted'], dict(wtPos=(0, 1), wtWarpMode=('i', 1, 10), wtWarp=(.2, .8))),
    'warp2': (['Mangled', 'Doubled', 'Knotted'], dict(wtPos=(0, 1), wtWarpMode=('i', 1, 5), wtWarp=(.2, .6), wtWarpMode2=('i', 6, 10), wtWarp2=(.2, .6))),
    'fold': (['Folded', 'Wrapped', 'Creased'], dict(wtPos=(0, 1), wtFold=(.2, .7))),
    'dual': (['Blended', 'Dual', 'Hybrid'], dict(wtPos=(0, 1), wtTableB=('i', 0, 11), wtPosB=(0, 1), wtMixB=(.3, .7))),
    'fmb': (['Cross', 'Ringing', 'Modulated'], dict(wtPos=(0, 1), wtTableB=('i', 0, 11), wtPosB=(0, 1), wtMixB=(.3, .6), wtWarpMode=('i', 11, 13), wtWarp=(.15, .5))),
    'step': (['Stepped', 'Digital', 'Quantised'], dict(wtPos=(0, 1), wtStep=1)),
    'spread': (['Wide', 'Scattered', 'Spread'], dict(wtPos=(.1, .9), wtSpread=(.3, .8), uniVoices=('i', 4, 7), uniDetune=(10, 24), uniSpread=(.7, 1))),
    'keyvel': (['Expressive', 'Touchy', 'Playable'], dict(wtPos=(.2, .7), wtVel=(.3, .8), wtKey=(-.3, .5))),
    'phase': (['Hard', 'Phased', 'Tight'], dict(wtPos=(0, 1), wtPhase=0, wtPhaseRand=0)),
    'wander': (['Random', 'Restless', 'Shifting'], dict(wtPos=(.1, .9), wtRand=(.2, .6))),
}
ROLE_STYLES = {
    'Bass': ['static', 'sweep', 'dive', 'warp', 'fold', 'phase', 'keyvel'], 'Lead': ['static', 'sweep', 'lfo', 'warp', 'dual', 'fmb', 'keyvel', 'spread'],
    'Pad': ['lfo', 'dual', 'spread', 'sweep', 'wander', 'fmb', 'warp'], 'Keys': ['sweep', 'dive', 'keyvel', 'static', 'warp'], 'Pluck': ['dive', 'sweep', 'fold', 'step', 'warp', 'keyvel'],
    'Strings': ['spread', 'lfo', 'static', 'dual'], 'Brass': ['sweep', 'warp', 'keyvel', 'fold'], 'Organ': ['static', 'lfo', 'dual', 'spread'],
    'Arp': ['dive', 'step', 'sweep', 'warp', 'fold', 'fmb'], 'Stab': ['dive', 'warp2', 'fold', 'step', 'sweep', 'dual'], 'Retro': ['step', 'static', 'phase', 'warp'],
    'Ambient': ['lfo', 'wander', 'spread', 'dual', 'fmb', 'warp2'], 'Bell': ['dive', 'static', 'dual', 'fmb', 'sweep'], 'Perc': ['dive', 'step', 'fold', 'warp', 'fmb'],
    'FX': ['sweep', 'dive', 'warp2', 'fmb', 'wander', 'fold', 'lfo'],
}


def core(role, rng, k):
    """(words, recipe) for the k-th preset of the role: the table walks through the list of the role, the way it moves is drawn."""
    tabs = ROLE_TABLES[role]
    t = tabs[k % len(tabs)]
    sts = ROLE_STYLES[role]
    st = sts[(k // len(tabs) + k) % len(sts)] if k >= len(tabs) else rng.choice(sts)
    words, rec = STYLES[st]
    r = dict(rec)
    r['wtTable'] = t
    if role == 'Bass':
        r['wtPos'] = (0, .6) if st not in ('sweep', 'dive') else r['wtPos']
    return TABLE_NAMES[t], words, r


CRAZY = [
    ('Digital Rain', dict(wtTable=7, wtStep=1, wtPos=(.2, .8), wtWarpMode=4, wtWarp=(.4, .8), lfo2Target=0, lfo2Shape=3, lfo2Rate=(8, 14), lfo2Depth=.8, filtType=1, cutoff=('l', 3000, 7000), reso=.3,
                          attack=.002, decay=.3, sustain=.7, release=.3, crush=(.2, .4), crushRate=.3, fx=[[DLY_8, REV_M]])),
    ('Table Tornado', dict(wtTable=0, wtTableB=11, wtMixB=.5, wtPosB=.5, wtWarpMode=12, wtWarp=.6, wtWarpMode2=6, wtWarp2=.5, wtFold=.5, lfo2Target=0, lfo2Rate=(2, 5), lfo2Depth=1, wtSpread=.8, uniVoices=6, uniDetune=40,
                           filtType=1, cutoff=('l', 3000, 6000), reso=.35, attack=.01, decay=.3, sustain=.85, release=.4, fx=[[REV_M]])),
    ('Fold Over Beethoven', dict(wtTable=5, wtPos=(.3, .8), wtFold=1, wtWarpMode=9, wtWarp=.7, drive=.5, driveMode=2, filtType=1, cutoff=('l', 2500, 5000), reso=.4, fltEnv=.5, fltDecay=.4, attack=.003, decay=.4, sustain=.7, release=.3,
                                 fx=[[DIST, REV_S]])),
    ('Metal Mouth', dict(wtTable=11, wtTableB=3, wtMixB=.5, wtWarpMode=13, wtWarp=.5, wtPos=.5, lfo2Target=0, lfo2Rate=(.3, .8), lfo2Depth=.8, filtType=3, cutoff=('l', 900, 1600), reso=.7, attack=.02, decay=.4, sustain=.9, release=.5,
                         fx=[[CHO_W, REV_M]])),
    ('Quantum Foam', dict(wtTable=9, wtRand=.8, wtPhaseRand=1, wtSpread=1, uniVoices=8, uniDetune=70, uniSpread=1, wtWarpMode=3, wtWarp=.6, lfo2Target=0, lfo2Shape=3, lfo2Rate=(10, 20), lfo2Depth=.6, filtType=1, cutoff=('l', 3000, 6000), reso=.3,
                          attack=.05, decay=.3, sustain=.9, release=.6, fx=[[REV_L]])),
    ('Glitch Cathedral', dict(wtTable=6, wtStep=1, wtPos=(.1, .9), wtWarpMode=4, wtWarp=.7, crush=.4, crushRate=.5, attack=.02, decay=.3, sustain=.9, release=1.5, filtType=1, cutoff=4500, reso=.2,
                              fx=[[('halftime', 2, .5, .2, 12000, 1), REV_XL]])),
    ('Sync Hyperdrive', dict(wtTable=4, wtWarpMode=2, wtWarp=.8, wtEnv=.8, wtEnvTime=(.5, 1.2), uniVoices=5, uniDetune=35, uniSpread=1, driveMode=1, drive=.5, filtType=1, cutoff=('l', 4000, 8000), reso=.3,
                             playMode=2, glide=.08, attack=.003, decay=.3, sustain=.85, release=.3, fx=[[DLY_8]])),
    ('Alien Vowels', dict(wtTable=3, wtPos=.5, lfo2Target=0, lfo2Shape=1, lfo2Rate=(.7, 1.6), lfo2Depth=1, wtTableB=8, wtMixB=.35, wtWarpMode=5, wtWarp=.5, filtType=3, cutoff=1500, reso=.5,
                          lfoShape=3, lfoTarget=0, lfoRate=(3, 6), lfoDepth=.2, attack=.1, decay=.3, sustain=.9, release=.6, uniVoices=2, uniDetune=40, fx=[[REV_M]])),
    ('Bit Hurricane', dict(wtTable=7, wtStep=1, uniVoices=8, uniDetune=90, uniSpread=1, crush=.7, crushRate=.7, wtWarpMode=6, wtWarp=.8, drive=.6, driveMode=1, filtType=1, cutoff=('l', 2500, 5000), reso=.4,
                           attack=.002, decay=.25, sustain=.8, release=.15, fx=[[DIST_H]])),
    ('Spectral Whale', dict(wtTable=2, wtPos=(.3, .6), wtEnv=-.8, wtEnvTime=3, lfo2Target=0, lfo2Rate=.08, lfo2Depth=.8, pitchEnv=-12, pitchTime=1.5, wtTableB=10, wtMixB=.4, uniVoices=3, uniDetune=20, attack=.6, decay=1, sustain=.8, release=2.5,
                            filtType=1, cutoff=3000, reso=.35, fx=[[DLY_L, REV_XL]])),
    ('Zipper Machine', dict(wtTable=1, wtPos=.5, lfo2Target=0, lfo2Shape=2, lfo2Rate=(12, 24), lfo2Depth=.9, wtWarpMode=8, wtWarp=.7, filtType=1, cutoff=('l', 2500, 5000), reso=.5, fltEnv=.4, attack=.001, decay=.25, sustain=.7, release=.2,
                            fx=[[DLY_S]])),
    ('Broken Organ', dict(wtTable=6, wtWarpMode=10, wtWarp=.8, wtFold=.6, wtSpread=.6, uniVoices=4, uniDetune=60, drift=1, detuneRand=40, crush=.25, filtType=1, cutoff=4000, reso=.3, lfo2Target=0, lfo2Rate=.3, lfo2Depth=.6,
                          attack=.01, decay=.3, sustain=1, release=.6, fx=[[REV_L]])),
    ('Pitch Avalanche', dict(wtTable=11, wtPos=.6, pitchEnv=-48, pitchTime=(1.2, 2), wtEnv=-.9, wtEnvTime=1.5, subLevel=.4, filtType=1, cutoff=('l', 2000, 4000), reso=.5, drive=.4, attack=.002, decay=1.2, sustain=.2, release=.8,
                             fx=[[REV_L]])),
    ('Wobble Planet', dict(wtTable=0, wtPos=.3, wtWarpMode=1, wtWarp=.5, subLevel=.5, playMode=1, filtType=1, cutoff=('l', 350, 700), reso=.75, lfoShape=0, lfoTarget=1, lfoRate=(1.5, 3), lfoDepth=.9, lfo2Target=0, lfo2Rate=.5, lfo2Depth=.6,
                           drive=.5, attack=.002, decay=.3, sustain=.9, release=.2, fx=[[COMP]])),
]
