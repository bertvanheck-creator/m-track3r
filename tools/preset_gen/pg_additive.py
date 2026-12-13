"""Additive engine (3): the spectrum (shape, slope, odd / even, stretch, bump, damping ...) per role; crazy presets.
Shapes: 0 smooth, 1 organ, 2 comb, 3 random, 4 square, 5 triangle, 6..10 vowels A E I O U, 11 bell."""
from pg_roles import *

SHAPE_NAMES = {0: 'Smooth', 1: 'Drawbar', 2: 'Comb', 3: 'Random', 4: 'Hollow', 5: 'Soft', 6: 'Vowel A', 7: 'Vowel E', 8: 'Vowel I', 9: 'Vowel O', 10: 'Vowel U', 11: 'Bell'}

# per role: list of (name words, recipe); the recipes are complete spectra
ROLE_SPECTRA = {
    'Bass': [
        (['Round', 'Smooth'], dict(adShape=0, adPartials=('i', 8, 16), adBright=(.2, .45), adFat=(.1, .3))),
        (['Hollow', 'Woody'], dict(adShape=4, adPartials=('i', 10, 20), adBright=(.3, .5), adOddEven=(-.6, 0))),
        (['Soft', 'Mellow'], dict(adShape=5, adPartials=('i', 8, 14), adBright=(.3, .5))),
        (['Comb', 'Nasal'], dict(adShape=2, adPartials=('i', 12, 24), adBright=(.25, .45), adPeakAmt=(.2, .5), adPeak=(.1, .3))),
        (['Thick', 'Fat'], dict(adShape=0, adPartials=('i', 12, 24), adBright=(.3, .5), adFat=(.4, .8), adBrightEnv=(.3, .6), adBrightTime=(.1, .3))),
        (['Formant', 'Vocal'], dict(adShape=8, adPartials=('i', 20, 36), adBright=(.35, .55))),
    ],
    'Lead': [
        (['Bright', 'Sharp'], dict(adShape=0, adPartials=('i', 24, 48), adBright=(.55, .8), adFat=(.2, .4))),
        (['Hollow', 'Reedy'], dict(adShape=4, adPartials=('i', 20, 40), adBright=(.45, .7), adOddEven=(-.8, -.2))),
        (['Comb', 'Buzzy'], dict(adShape=2, adPartials=('i', 24, 48), adBright=(.45, .7), adFat=(.2, .4))),
        (['Vocal', 'Singing'], dict(adShape=('i', 6, 10), adPartials=('i', 32, 56), adBright=(.5, .7), adFat=(.2, .5))),
        (['Morphing', 'Speaking'], dict(adShape=6, adShapeB=('i', 7, 10), adMorph=(.3, .7), adMorphEnv=(.3, .7), adBrightTime=(.3, 1), adPartials=('i', 32, 56))),
        (['Peaky', 'Nasal'], dict(adShape=0, adPartials=('i', 32, 64), adBright=(.5, .75), adPeakAmt=(.4, .8), adPeak=(.2, .6), adPeakMode=[0, 1])),
        (['Glassy', 'Thin'], dict(adShape=5, adPartials=('i', 24, 40), adBright=(.5, .7), adStretch=(.05, .3))),
    ],
    'Pad': [
        (['Warm', 'Round'], dict(adShape=0, adPartials=('i', 32, 64), adBright=(.35, .55), adFat=(.4, .8), adShimmer=(.1, .35), adShimRate=(.1, .6))),
        (['Choral', 'Vowel'], dict(adShape=('i', 6, 10), adPartials=('i', 40, 80), adBright=(.5, .7), adFat=(.4, .7), adShimmer=(.2, .5), adShimRate=(.2, .8))),
        (['Evolving', 'Morphing'], dict(adShape=6, adShapeB=('i', 7, 10), adMorph=(.3, .6), adMorphEnv=(.5, .9), adBrightTime=(1.5, 4), adPartials=('i', 40, 72), adFat=(.3, .6))),
        (['Blooming', 'Opening'], dict(adShape=0, adBloom=(.5, .9), adPartials=('i', 48, 96), adBright=(.4, .6), adFat=(.4, .7), adShimmer=(.1, .3))),
        (['Glass', 'Crystal'], dict(adShape=11, adPartials=('i', 24, 48), adStretch=(.1, .4), adBright=(.5, .7), adFat=(.3, .6), adShimmer=(.2, .4))),
        (['Hollow', 'Airy'], dict(adShape=4, adPartials=('i', 32, 64), adBright=(.4, .6), adOddEven=(-.5, 0), adFat=(.4, .7), adShimmer=(.2, .4))),
        (['Shimmering', 'Glowing'], dict(adShape=2, adPartials=('i', 40, 80), adBright=(.35, .55), adFat=(.5, .8), adShimmer=(.4, .7), adShimRate=(.1, .4))),
    ],
    'Keys': [
        (['Tine', 'Electric'], dict(adShape=5, adPartials=('i', 16, 28), adBright=(.45, .65), adDamp=(.4, .7), adBrightEnv=(.4, .8), adBrightTime=(.15, .5))),
        (['Drawbar', 'Combo'], dict(adShape=1, adPartials=('i', 10, 16), adBright=(.5, .7))),
        (['Glass', 'Bright'], dict(adShape=11, adPartials=('i', 16, 32), adStretch=(.1, .5), adDamp=(.4, .8))),
        (['Woody', 'Soft'], dict(adShape=0, adPartials=('i', 12, 24), adBright=(.3, .5), adDamp=(.5, .8), adBrightEnv=(.3, .6), adBrightTime=(.2, .6))),
        (['Hollow', 'Clav'], dict(adShape=4, adPartials=('i', 16, 28), adBright=(.5, .7), adDamp=(.5, .8), adPeakAmt=(.2, .5))),
    ],
    'Pluck': [
        (['Metal', 'Wire'], dict(adShape=0, adPartials=('i', 24, 40), adBright=(.5, .75), adDamp=(.6, .95), adStretch=(.2, .6))),
        (['Glass', 'Harp'], dict(adShape=11, adPartials=('i', 16, 32), adDamp=(.5, .9), adStretch=(.1, .4))),
        (['Wood', 'Marimba'], dict(adShape=5, adPartials=('i', 8, 16), adBright=(.35, .55), adDamp=(.7, 1), adStretch=(.1, .3))),
        (['Nylon', 'Soft'], dict(adShape=0, adPartials=('i', 16, 28), adBright=(.3, .5), adDamp=(.6, .9), adBrightEnv=(.4, .8), adBrightTime=(.1, .3))),
        (['Comb', 'Kalimba'], dict(adShape=2, adPartials=('i', 14, 28), adBright=(.4, .6), adDamp=(.6, .9), adStretch=(.1, .5))),
    ],
    'Strings': [
        (['Warm', 'Round'], dict(adShape=0, adPartials=('i', 40, 72), adBright=(.45, .65), adFat=(.5, .9), adShimmer=(.1, .3))),
        (['Hollow', 'Reed'], dict(adShape=4, adPartials=('i', 32, 56), adBright=(.45, .65), adFat=(.5, .8), adOddEven=(-.4, 0))),
        (['Bowed', 'Rich'], dict(adShape=0, adPartials=('i', 48, 80), adBright=(.5, .7), adFat=(.6, 1), adBrightEnv=(.2, .5), adBrightTime=(.3, .8))),
        (['Vocal', 'Choir'], dict(adShape=('i', 6, 10), adPartials=('i', 40, 64), adBright=(.5, .7), adFat=(.5, .8))),
    ],
    'Brass': [
        (['Bright', 'Brassy'], dict(adShape=0, adPartials=('i', 24, 48), adBright=(.5, .7), adBrightEnv=(.4, .8), adBrightTime=(.08, .25), adFat=(.2, .4), adPeakAmt=(.2, .5), adPeak=(.2, .4))),
        (['Hollow', 'Reedy'], dict(adShape=4, adPartials=('i', 20, 40), adBright=(.5, .7), adBrightEnv=(.4, .8), adBrightTime=(.08, .25))),
        (['Nasal', 'Horn'], dict(adShape=2, adPartials=('i', 24, 44), adBright=(.45, .65), adBrightEnv=(.3, .7), adBrightTime=(.1, .3))),
        (['Vowel', 'Mute'], dict(adShape=9, adPartials=('i', 28, 48), adBright=(.5, .7), adBrightEnv=(.3, .6), adBrightTime=(.1, .3))),
    ],
    'Organ': [
        (['Drawbar', 'Jazz'], dict(adShape=1, adPartials=('i', 8, 16), adBright=(.5, .8), adOddEven=(-.3, .3))),
        (['Pipe', 'Church'], dict(adShape=1, adPartials=('i', 12, 16), adBright=(.6, .85), adFat=(.2, .4))),
        (['Hollow', 'Reed'], dict(adShape=4, adPartials=('i', 12, 24), adBright=(.5, .7))),
        (['Flute', 'Soft'], dict(adShape=5, adPartials=('i', 6, 12), adBright=(.4, .6))),
        (['Comb', 'Rock'], dict(adShape=2, adPartials=('i', 12, 24), adBright=(.5, .7), adFat=(.2, .4))),
    ],
    'Arp': [
        (['Glass', 'Bright'], dict(adShape=11, adPartials=('i', 14, 28), adStretch=(.05, .3), adDamp=(.4, .8), adBrightEnv=(.3, .7), adBrightTime=(.1, .3))),
        (['Square', 'Hollow'], dict(adShape=4, adPartials=('i', 14, 28), adBright=(.5, .7), adDamp=(.4, .7))),
        (['Tine', 'Soft'], dict(adShape=5, adPartials=('i', 12, 24), adBright=(.45, .65), adDamp=(.4, .8))),
        (['Metal', 'Zippy'], dict(adShape=0, adPartials=('i', 20, 36), adBright=(.5, .75), adDamp=(.6, .95), adStretch=(.2, .5))),
        (['Vowel', 'Speaking'], dict(adShape=('i', 6, 10), adPartials=('i', 24, 40), adBright=(.5, .7), adDamp=(.4, .7))),
    ],
    'Stab': [
        (['Bright', 'Sharp'], dict(adShape=0, adPartials=('i', 24, 40), adBright=(.55, .8), adBrightEnv=(.4, .8), adBrightTime=(.08, .25), adFat=(.3, .6))),
        (['Hollow', 'Hit'], dict(adShape=4, adPartials=('i', 20, 36), adBright=(.5, .75), adBrightEnv=(.3, .7), adBrightTime=(.1, .3), adFat=(.3, .6))),
        (['Bell', 'Ring'], dict(adShape=11, adPartials=('i', 16, 32), adStretch=(.1, .4), adFat=(.3, .6), adDamp=(.3, .6))),
        (['Vocal', 'Shout'], dict(adShape=('i', 6, 10), adPartials=('i', 28, 48), adBright=(.5, .75), adFat=(.3, .6), adBrightEnv=(.3, .6), adBrightTime=(.1, .3))),
    ],
    'Retro': [
        (['Chip', 'Square'], dict(adShape=4, adPartials=('i', 6, 14), adBright=(.55, .8))),
        (['Pixel', 'Tri'], dict(adShape=5, adPartials=('i', 6, 12), adBright=(.5, .75))),
        (['Buzz', 'Comb'], dict(adShape=2, adPartials=('i', 8, 16), adBright=(.5, .75))),
        (['Noise', 'Random'], dict(adShape=3, adPartials=('i', 8, 20), adBright=(.5, .7))),
        (['Bit', 'Pure'], dict(adShape=0, adPartials=('i', 4, 10), adBright=(.5, .8))),
    ],
    'Ambient': [
        (['Shimmering', 'Glowing'], dict(adShape=0, adPartials=('i', 64, 112), adBright=(.35, .55), adFat=(.6, 1), adShimmer=(.4, .8), adShimRate=(.08, .35), adBloom=(.2, .6))),
        (['Voices', 'Ghostly'], dict(adShape=('i', 6, 10), adPartials=('i', 56, 96), adBright=(.5, .7), adFat=(.5, .9), adShimmer=(.3, .7), adShimRate=(.1, .4))),
        (['Glass', 'Frozen'], dict(adShape=11, adPartials=('i', 40, 80), adStretch=(.1, .5), adFat=(.5, .9), adShimmer=(.3, .6), adShimRate=(.1, .4))),
        (['Morphing', 'Drifting'], dict(adShape=6, adShapeB=('i', 7, 11), adMorph=(.3, .7), adMorphEnv=(.5, 1), adBrightTime=(3, 7), adPartials=('i', 48, 96), adFat=(.5, .9), adShimmer=(.3, .6))),
        (['Dark', 'Deep'], dict(adShape=0, adPartials=('i', 32, 64), adBright=(.15, .35), adFat=(.5, .9), adShimmer=(.3, .6), adBloom=(.3, .7))),
    ],
    'Bell': [
        (['Glass', 'Crystal'], dict(adShape=11, adPartials=('i', 20, 40), adStretch=(.2, .6), adDamp=(.4, .8))),
        (['Gong', 'Metal'], dict(adShape=0, adPartials=('i', 24, 48), adBright=(.5, .75), adStretch=(.4, .9), adDamp=(.5, .9))),
        (['Chime', 'Tubular'], dict(adShape=11, adPartials=('i', 16, 32), adStretch=(.05, .3), adDamp=(.3, .7), adBrightEnv=(.3, .6), adBrightTime=(.3, .9))),
        (['Mallet', 'Wooden'], dict(adShape=5, adPartials=('i', 10, 20), adStretch=(.3, .7), adDamp=(.7, 1))),
    ],
    'Perc': [
        (['Tick', 'Click'], dict(adShape=3, adPartials=('i', 12, 28), adBright=(.5, .8), adDamp=(.8, 1), adStretch=(.3, .8))),
        (['Knock', 'Wood'], dict(adShape=5, adPartials=('i', 8, 16), adBright=(.4, .6), adDamp=(.8, 1), adStretch=(.4, .9))),
        (['Metal', 'Tin'], dict(adShape=11, adPartials=('i', 14, 28), adStretch=(.4, .9), adDamp=(.6, .95))),
        (['Tom', 'Skin'], dict(adShape=0, adPartials=('i', 8, 16), adBright=(.25, .45), adDamp=(.7, 1), adStretch=(.5, 1))),
    ],
    'FX': [
        (['Morphing', 'Shifting'], dict(adShape=('i', 6, 10), adShapeB=('i', 6, 11), adMorph=(.2, .7), adMorphEnv=(.6, 1), adBrightTime=(1, 5), adPartials=('i', 32, 72), adFat=(.3, .7))),
        (['Stretched', 'Inharmonic'], dict(adShape=0, adPartials=('i', 24, 64), adBright=(.4, .7), adStretch=(.6, 1), adFat=(.3, .7), adShimmer=(.2, .5))),
        (['Sweeping', 'Rising'], dict(adShape=0, adPartials=('i', 32, 64), adBright=(.1, .3), adBrightEnv=(.7, 1), adBrightTime=(1, 4), adFat=(.4, .8))),
        (['Falling', 'Fading'], dict(adShape=2, adPartials=('i', 32, 64), adBright=(.7, .9), adBrightEnv=(-1, -.5), adBrightTime=(1, 3), adDamp=(.3, .7))),
        (['Bloom', 'Swell'], dict(adShape=0, adPartials=('i', 64, 128), adBloom=(.2, .45), adBright=(.3, .5), adFat=(.5, .9), adShimmer=(.3, .6))),
        (['Random', 'Scrambled'], dict(adShape=3, adPartials=('i', 20, 60), adBright=(.5, .8), adStretch=(.3, .9), adShimmer=(.4, .8), adShimRate=(.5, 3))),
        (['Peaking', 'Ringing'], dict(adShape=0, adPartials=('i', 40, 80), adBright=(.4, .6), adPeakAmt=(.7, 1), adPeak=(.05, .9), adPeakMode=[0, 1], adBrightEnv=(.3, .8), adBrightTime=(.5, 2))),
    ],
}


def core(role, rng, k):
    lst = ROLE_SPECTRA[role]
    words, rec = lst[(k + rng.randrange(len(lst))) % len(lst)] if k >= len(lst) else lst[k % len(lst)]
    r = dict(rec)
    sh = r.get('adShape', 0)
    nm = SHAPE_NAMES.get(sh, 'Additive') if isinstance(sh, int) else 'Vowel'
    if role in ('Bass', 'Organ'):
        r['adPhase'] = [0, 1]
    return nm, words, r


CRAZY = [
    ('Alien Mathematics', dict(adShape=3, adPartials=('i', 60, 96), adStretch=(.7, 1), adOddEven=(.3, .8), adShimmer=.8, adShimRate=(2, 5), adFat=.8, adPeakAmt=.8, adPeak=(.2, .7), adMorph=0, attack=.1, decay=.4, sustain=.9, release=1.2,
                               filtType=1, cutoff=6000, reso=.3, fx=[[REV_L]])),
    ('Spectral Scream', dict(adShape=2, adPartials=128, adBright=1, adPeakAmt=1, adPeak=.35, adBrightEnv=1, adBrightTime=.3, adOddEven=.5, adFat=.7, drive=.5, driveMode=2, attack=.005, decay=.3, sustain=.9, release=.3,
                             filtType=1, cutoff=9000, reso=.3, fx=[[DIST, REV_S]])),
    ('Inharmonic Rain', dict(adShape=11, adPartials=96, adStretch=1, adDamp=.5, adShimmer=.7, adShimRate=(1, 4), adFat=.9, attack=.002, decay=2, sustain=.1, release=2, filtType=1, cutoff=12000, reso=.1, vaChorus=.4,
                             fx=[[DLY_L, REV_XL]])),
    ('Vowel Machine Gun', dict(adShape=6, adShapeB=10, adMorph=.5, adMorphEnv=1, adBrightTime=.08, lfo2Target=2, lfo2Rate=(6, 10), lfo2Shape=2, lfo2Depth=.6, adPartials=64, adFat=.5, attack=.002, decay=.2, sustain=.7, release=.15,
                               filtType=1, cutoff=7000, reso=.2, fx=[[DLY_S]])),
    ('Frozen Cathedral', dict(adShape=1, adShapeB=11, adMorph=.5, adBloom=1, adPartials=128, adBright=.45, adFat=1, adShimmer=.8, adShimRate=.1, attack=2, decay=1.5, sustain=1, release=4, filtType=1, cutoff=6000, reso=.1, vaChorus=.7,
                              width=1.8, fx=[[REV_XL, DLY_L]])),
    ('Comb Filter Hell', dict(adShape=2, adPartials=96, adBright=.8, adPeakAmt=1, adPeak=(.3, .7), adPeakMode=1, adOddEven=-.9, adStretch=.15, lfo2Target=2, lfo2Rate=.7, lfo2Depth=.6, adFat=.5, attack=.01, decay=.3, sustain=.9, release=.5,
                             filtType=1, cutoff=9000, reso=.4, fx=[[CHO_W, REV_M]])),
    ('Sine Swarm', dict(adShape=0, adPartials=128, adBright=.5, adFat=1, adWidth=1, adPanSpread=1, adShimmer=1, adShimRate=(3, 8), adStretch=.2, attack=.5, decay=.6, sustain=.9, release=1.8, filtType=1, cutoff=7000, reso=.1,
                       fx=[[REV_L]])),
    ('Metal Choir', dict(adShape=8, adShapeB=11, adMorph=.55, adPartials=80, adStretch=.6, adFat=.8, adShimmer=.5, adPeakAmt=.6, adPeak=.4, adPeakMode=1, attack=.3, decay=.5, sustain=.9, release=1.5, filtType=1, cutoff=8000, reso=.2,
                         fx=[[CHO_W, REV_L]])),
    ('Falling Skyscraper', dict(adShape=0, adPartials=128, adBright=1, adBrightEnv=-1, adBrightTime=(2.5, 4), adStretch=-.6, pitchEnv=-24, pitchTime=3, adFat=.7, attack=.01, decay=2.5, sustain=.2, release=2, filtType=1, cutoff=12000,
                                fx=[[DLY_L, REV_L]])),
    ('Drawbar Demon', dict(adShape=1, adPartials=16, adBright=1, adOddEven=.9, adFat=.8, drive=.8, driveMode=2, adShimmer=.5, adShimRate=6, attack=.005, decay=.2, sustain=1, release=.1, filtType=1, cutoff=12000, reso=.2,
                           lfo2Target=1, lfo2Rate=6, lfo2Depth=.15, fx=[[DIST_H, REV_S]])),
    ('Crystal Collapse', dict(adShape=11, adPartials=64, adStretch=.9, adBloom=.8, adDamp=.9, adBrightEnv=-1, adBrightTime=1, crush=.2, crushRate=.2, adFat=.9, attack=.001, decay=1.8, sustain=0, release=1.5, filtType=1, cutoff=14000,
                              fx=[[DLY_L, REV_XL]])),
    ('Breathing Machine', dict(adShape=('i', 6, 10), adShapeB=3, adMorph=.4, adMorphEnv=.8, adBrightTime=2, adPartials=72, adShimmer=.7, adShimRate=(.3, .8), lfo2Target=3, lfo2Rate=(.25, .5), lfo2Depth=.8, adFat=.6, attack=.4, decay=.5, sustain=.9,
                               release=1.2, filtType=1, cutoff=6000, reso=.2, fx=[[REV_L]])),
    ('Ultrasonic Wasp', dict(adShape=0, adPartials=128, adBright=.95, adStretch=-.9, adOddEven=-.5, adFat=.9, lfo2Target=1, lfo2Rate=(14, 22), lfo2Depth=.25, playMode=2, glide=.1, attack=.005, decay=.2, sustain=.9, release=.2,
                             filtType=1, cutoff=14000, reso=.3, fx=[[DIST, DLY_S]])),
    ('Reverse Bell Storm', dict(adShape=11, adPartials=64, adStretch=.5, adBloom=1, adBrightEnv=-.5, adBrightTime=1.5, adFat=.8, adShimmer=.6, attack=1.2, decay=1, sustain=.5, release=2.5, filtType=1, cutoff=12000, vaChorus=.6,
                               fx=[[REV_XL, DLY_L]])),
]
