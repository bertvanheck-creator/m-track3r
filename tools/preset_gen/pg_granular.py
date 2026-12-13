"""Granular engine (2): the source (1 pad, 2 voices, 3 bells, 4 noise texture) and how the grain cloud behaves, per role; crazy presets."""
from pg_roles import *

SOURCE_NAMES = {1: 'Haze', 2: 'Vocal', 3: 'Chime', 4: 'Grit'}

STYLES = {
    'cloud': (['Cloudy', 'Soft', 'Hazy'], dict(grSize=(150, 320), grDensity=(22, 40), grSpray=(.2, .45), grSpread=(.8, 1), grScan=(0, .12), grPitch=(0, .15), grTimeJit=(.4, .7), grLayers=2, grDetune=(8, 18), grTone=(.6, .9), grWander=(.2, .4), grWanderRate=(.2, .5))),
    'tonal': (['Pitched', 'Clear', 'Focused'], dict(grSize=(60, 140), grDensity=(50, 100), grSpray=(.02, .1), grSpread=(.3, .7), grScan=0, grPitch=0, grTimeJit=(.05, .2), grLayers=2, grDetune=(6, 14), grTone=1, grKey=1)),
    'dust': (['Dusty', 'Crumbling', 'Sparse'], dict(grSize=(20, 45), grDensity=(35, 80), grSpray=(.5, .9), grSpread=1, grPitch=(1, 4), grSizeJit=(.4, .8), grTimeJit=(.6, 1), grAmpJit=(.3, .7))),
    'stream': (['Flowing', 'Streaming', 'Travelling'], dict(grScan=(.3, 1), grSize=(80, 200), grDensity=(25, 50), grSpray=(.03, .1), grSpread=(.5, .9), grScanMode=[0, 1])),
    'rhythm': (['Pulsing', 'Ticking', 'Rhythmic'], dict(grSync=('i', 1, 5), grSize=(40, 110), grSpray=(.05, .15), grDensity=(20, 40), grScan=(.1, .4), grSpread=(.4, .8))),
    'shimmer': (['Shimmering', 'Glittering', 'Sparkling'], dict(grHarmMode=('i', 1, 4), grHarm=(.3, .6), grSize=(100, 260), grDensity=(30, 55), grSpread=1, grTone=(.8, 1), grSpray=(.1, .25))),
    'reverse': (['Reversed', 'Backwards', 'Sucking'], dict(grReverse=(.4, .8), grSize=(120, 300), grDensity=(18, 30), grShape=2, grScan=(.1, .5), grSpray=(.05, .2))),
    'bend': (['Bending', 'Sliding', 'Sinking'], dict(grBend=[(-1, -.5), (.5, 1)], grSize=(150, 300), grDensity=(10, 25), grScan=(.2, .5), grSpray=(.02, .1))),
    'freeze': (['Frozen', 'Held', 'Suspended'], dict(grScan=0, grPos=(0, 1), grWander=(.1, .3), grWanderRate=(.1, .4), grSize=(200, 400), grDensity=(15, 30), grSpray=(.03, .1), grSpread=(.6, 1))),
    'glitch': (['Glitchy', 'Broken', 'Stuttering'], dict(grShape=4, grSize=(10, 40), grDensity=(30, 70), grSpray=(.6, .9), grReverse=(.3, .6), grSizeJit=(.6, .9), grTimeJit=1, grAmpJit=(.4, .7), grPitch=(1, 4), grSpread=1)),
    'swirl': (['Swirling', 'Drifting', 'Wandering'], dict(grWander=(.4, .8), grWanderRate=(.5, 3), grScan=(.1, .3), grSpread=1, grLayers=3, grDetune=(10, 24), grSize=(120, 260), grDensity=(25, 45))),
    'gritty': (['Gritty', 'Rough', 'Worn'], dict(grTone=(.25, .5), grToneJit=(.4, .7), grSize=(120, 220), grDensity=(20, 35), grAmpJit=(.4, .6), grPitch=(.1, .3), grScan=(.2, .5), grSpray=(.2, .4))),
}
ROLE_STYLES = {
    'Bass': ['tonal', 'gritty', 'tonal', 'bend'], 'Lead': ['tonal', 'shimmer', 'stream', 'gritty'], 'Pad': ['cloud', 'freeze', 'swirl', 'shimmer', 'gritty', 'stream'],
    'Keys': ['tonal', 'shimmer', 'tonal'], 'Pluck': ['tonal', 'dust', 'rhythm', 'glitch'], 'Strings': ['cloud', 'tonal', 'swirl'], 'Brass': ['tonal', 'gritty'],
    'Organ': ['tonal', 'freeze', 'cloud'], 'Arp': ['rhythm', 'dust', 'tonal', 'glitch'], 'Stab': ['tonal', 'shimmer', 'glitch', 'gritty'], 'Retro': ['dust', 'glitch', 'tonal', 'gritty'],
    'Ambient': ['cloud', 'swirl', 'freeze', 'shimmer', 'reverse', 'bend'], 'Bell': ['shimmer', 'tonal', 'cloud'], 'Perc': ['glitch', 'dust', 'tonal', 'rhythm'],
    'FX': ['bend', 'reverse', 'glitch', 'stream', 'swirl', 'dust', 'rhythm'],
}
ROLE_SOURCES = {
    'Bass': [1, 2, 3], 'Lead': [2, 3, 1], 'Pad': [1, 2, 3, 1], 'Keys': [3, 1, 2], 'Pluck': [3, 2, 4, 1], 'Strings': [1, 2], 'Brass': [2, 1], 'Organ': [1, 2],
    'Arp': [3, 2, 1, 4], 'Stab': [2, 3, 1], 'Retro': [4, 3, 2], 'Ambient': [1, 2, 3, 4], 'Bell': [3, 1], 'Perc': [4, 3, 2], 'FX': [4, 1, 3, 2],
}


def core(role, rng, k):
    srcs = ROLE_SOURCES[role]
    src = srcs[(k + rng.randrange(len(srcs))) % len(srcs)]
    sts = ROLE_STYLES[role]
    st = sts[(k + rng.randrange(len(sts))) % len(sts)]
    words, rec = STYLES[st]
    r = dict(rec)
    r['grSource'] = src
    r.setdefault('grPos', (0, 1))
    r.setdefault('grShape', [0, 0, 1, 2, 3])
    if role == 'Bass':
        r['grTune'] = [-12, -12, -7, 0]
    return SOURCE_NAMES[src], words, r


CRAZY = [
    ('Grain Hurricane', dict(grSource=4, grSize=(8, 20), grDensity=(120, 190), grSpray=1, grPitch=12, grSpread=1, grSizeJit=.9, grTimeJit=1, grAmpJit=.8, grReverse=.5, grLayers=4, grDetune=90, filtType=1, cutoff=('l', 2500, 6000), reso=.3,
                             attack=.05, decay=.4, sustain=.9, release=.5, fx=[[REV_M]])),
    ('Time Stretch Cathedral', dict(grSource=1, grSize=(600, 900), grDensity=(8, 14), grScan=.02, grSpray=.1, grSpread=1, grLayers=4, grDetune=24, grTone=.6, grWander=.2, attack=1.6, decay=1, sustain=1, release=3.5, filtType=1, cutoff=4000, reso=.1,
                                    fx=[[REV_XL, DLY_L]])),
    ('Bit Crush Choir', dict(grSource=2, grSize=(30, 60), grDensity=(60, 100), grHarmMode=3, grHarm=.8, grSpread=1, grLayers=3, grDetune=60, crush=.5, crushRate=.5, grTimeJit=.6, attack=.1, decay=.4, sustain=.9, release=.8,
                             filtType=1, cutoff=5000, reso=.2, fx=[[CHO_W, REV_L]])),
    ('Reverse Tape Dream', dict(grSource=1, grReverse=1, grBend=-.8, grSize=(300, 500), grDensity=14, grScan=.4, grPosEnv=.8, grPosEnvTime=3, grSpread=1, grTone=.5, attack=.9, decay=.6, sustain=.8, release=2, filtType=1, cutoff=3500, reso=.15,
                                fx=[[DLY_L, REV_XL]])),
    ('Granular Stutter Gun', dict(grSource=3, grShape=4, grSync=('i', 4, 5), grSize=(12, 25), grScan=1.5, grScanMode=1, grSpray=.2, grPitch=7, grSpread=1, attack=.001, decay=.3, sustain=.7, release=.2, filtType=1, cutoff=6000, reso=.2,
                                 fx=[[DLY_S]])),
    ('Cosmic Dust Bath', dict(grSource=3, grSize=(5, 14), grDensity=(150, 200), grSpray=1, grSpread=1, grPitch=12, grHarmMode=1, grHarm=.7, grTone=.8, grAmpJit=.7, grTimeJit=1, grLayers=4, attack=.8, decay=.8, sustain=.8, release=2.5, filtType=1, cutoff=7000,
                              fx=[[REV_XL]])),
    ('Voice From The Void', dict(grSource=2, grSize=(150, 260), grDensity=(10, 18), grScan=.05, grWander=.8, grWanderRate=.2, grBend=-.4, grPitch=2, grSpread=1, grTone=.45, grLayers=3, grDetune=40, attack=1.2, decay=1, sustain=.9, release=3,
                                 filtType=1, cutoff=2500, reso=.2, fx=[[DLY_L, REV_XL]])),
    ('Swarm Of Bells', dict(grSource=3, grSize=(20, 50), grDensity=(60, 110), grHarmMode=2, grHarm=.6, grPitch=5, grSpray=.5, grSpread=1, grAmpJit=.6, grTimeJit=.9, grLayers=3, grDetune=30, attack=.01, decay=.5, sustain=.8, release=1.5, filtType=1, cutoff=9000,
                            fx=[[REV_L]])),
    ('Sample Shredder', dict(grSource=4, grShape=4, grSize=(6, 15), grDensity=(80, 150), grSpray=.9, grReverse=.5, grSizeJit=1, grTimeJit=1, grAmpJit=.6, grPitch=9, grTone=.9, drive=.6, driveMode=1, crush=.3, crushRate=.3,
                             attack=.003, decay=.3, sustain=.8, release=.15, filtType=1, cutoff=7000, reso=.3, fx=[[DIST_H]])),
    ('Pitch Waterfall', dict(grSource=1, grBend=-1, grSize=(200, 350), grDensity=(20, 35), grPitch=3, grScan=.3, grPosEnv=1, grPosEnvTime=2.5, pitchEnv=24, pitchTime=(1.5, 2.5), grSpread=1, attack=.05, decay=1.5, sustain=.4, release=1.5,
                             filtType=1, cutoff=5000, reso=.2, fx=[[DLY_L, REV_L]])),
    ('Tremor Engine', dict(grSource=2, grSync=5, grSize=(8, 15), grDensity=100, grSpray=.05, grScan=.8, grLayers=2, grDetune=30, lfo2Target=5, lfo2Shape=2, lfo2Rate=(5, 9), lfo2Depth=.9, grTone=.8, attack=.01, decay=.3, sustain=.9, release=.3,
                           filtType=1, cutoff=5000, reso=.35, fx=[[REV_M]])),
    ('Ghost Orchestra', dict(grSource=2, grSize=(220, 320), grDensity=(14, 22), grHarmMode=3, grHarm=.5, grScan=.1, grWander=.6, grWanderRate=.15, grLayers=4, grDetune=45, grSpread=1, grTone=.5, grToneJit=.6, attack=1.4, decay=1, sustain=.9, release=3,
                             vaChorus=.7, filtType=1, cutoff=3500, reso=.1, fx=[[REV_XL]])),
    ('Sinking Ship', dict(grSource=1, grBend=-1, grSize=(300, 420), grDensity=(10, 18), grScan=.15, grTune=-12, pitchEnv=-12, pitchTime=2.5, grTone=.3, grSpread=.8, grLayers=3, grDetune=25, attack=.3, decay=1.5, sustain=.6, release=2,
                          filtType=1, cutoff=1800, reso=.3, fx=[[REV_L]])),
    ('Magnetic Storm', dict(grSource=4, grSize=(40, 90), grDensity=(40, 80), grSpray=.7, grScan=1, grScanMode=1, grWander=1, grWanderRate=(4, 9), grHarmMode=1, grHarm=.4, grSpread=1, lfo2Target=0, lfo2Rate=.4, lfo2Depth=.9,
                            attack=.4, decay=.6, sustain=.9, release=1.5, filtType=3, cutoff=1500, reso=.5, fx=[[REV_L]])),
]
