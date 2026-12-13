"""Archetypes for the FX and Perc banks of the Wavetable / Granular / Additive engines (and the FX bank of the Classic one): the shape in time of the sound
(envelopes, pitch, filter, movement). The engine core gives the timbre; the archetype is merged over it. (name words, recipe)"""
from pg_roles import *

FX_ARCH = [
    (['Riser', 'Build', 'Rise'], dict(pitchEnv=(-36, -12), pitchTime=(1.5, 3), attack=(1.2, 3), decay=1, sustain=1, release=(.4, 1), filtType=1, cutoff=('l', 2500, 7000), reso=(.1, .4), playMode=0,
                                      fx=[[REV_L], [DLY_L, REV_L]])),
    (['Fall', 'Drop', 'Descent'], dict(pitchEnv=(12, 36), pitchTime=(.5, 1.5), attack=.001, decay=(1, 2), sustain=0, release=.5, filtType=1, cutoff=('l', 2000, 6000), reso=(.1, .4), fx=[[REV_M], [DLY_8, REV_M]])),
    (['Sweep', 'Swish', 'Flow'], dict(noiseLevel=(.3, .7), noiseColor=[0, 1], filtType=3, cutoff=('l', 300, 700), reso=(.5, .8), fltEnv=(.7, 1), fltDecay=(1.2, 2.5), attack=(.05, .3), decay=(1.5, 2.5),
                                      sustain=0, release=(.5, 1.2), fx=[[REV_L], [DLY_L, REV_M]])),
    (['Laser', 'Zap', 'Phaser'], dict(pitchEnv=(24, 48), pitchTime=(.08, .2), attack=.001, decay=(.15, .3), sustain=0, release=.1, filtType=1, cutoff=('l', 3000, 8000), reso=(.2, .5), fx=[[DLY_S], [DLY_8, REV_S]])),
    (['Siren', 'Wail', 'Alert'], dict(lfoShape=1, lfoTarget=0, lfoRate=(.8, 2.5), lfoDepth=(.5, 1), lfoFade=0, sustain=1, attack=(.05, .2), decay=.3, release=(.2, .5), filtType=1, cutoff=('l', 3000, 7000), playMode=0,
                                      fx=[[DLY_L, REV_M], [REV_M]])),
    (['Wind', 'Breath', 'Gust'], dict(noiseLevel=(.6, 1), noiseColor=[1, 2], filtType=3, cutoff=('l', 400, 1500), reso=(.5, .8), lfo2Shape=0, lfo2Target=2, lfo2Rate=(.1, .4), lfo2Depth=(.5, .9), attack=(.8, 1.6),
                                      decay=1, sustain=1, release=(1.2, 2.5), fx=[[REV_XL], [REV_L]])),
    (['Impact', 'Boom', 'Slam'], dict(pitchEnv=(12, 24), pitchTime=(.12, .2), attack=.001, decay=(1.2, 2), sustain=0, release=(.8, 1.5), filtType=1, cutoff=('l', 500, 1200), reso=.2, drive=(.3, .6), fx=[[REV_L, COMP], [REV_XL]])),
    (['Drone', 'Hum', 'Undertow'], dict(attack=(.8, 2), decay=1, sustain=1, release=(1.5, 3), lfo2Shape=0, lfo2Target=1, lfo2Rate=(.05, .2), lfo2Depth=(.04, .12), uniVoices=('i', 3, 5), uniDetune=(10, 24), uniSpread=1, filtType=1,
                                        cutoff=('l', 700, 2000), reso=(.1, .3), playMode=0, fx=[[REV_XL], [REV_L, CHO_W]])),
    (['Gate', 'Chopper', 'Stutter'], dict(lfoShape=2, lfoTarget=2, lfoRate=(4, 12), lfoDepth=(.7, 1), lfoFade=0, sustain=1, attack=.005, decay=.3, release=.15, filtType=1, cutoff=('l', 2500, 7000), playMode=0,
                                          fx=[[REV_S], [DLY_8]])),
    (['Blip', 'Glitch', 'Bleep'], dict(attack=.001, decay=(.04, .12), sustain=0, release=.05, pitchEnv=[(-19, -5), (5, 19)], pitchTime=(.01, .04), filtType=1, cutoff=('l', 3000, 9000), reso=.3, fx=[[('delay', [.25, .333, .5], (.6, .85), (.25, .5), 1)]])),
    (['Swirl', 'Orbit', 'Spin'], dict(lfoShape=0, lfoTarget=6, lfoRate=(.3, 1.5), lfoDepth=(.7, 1), lfo2Shape=0, lfo2Target=2, lfo2Rate=(.2, .6), lfo2Depth=(.3, .6), attack=(.4, 1), decay=1, sustain=1, release=(.8, 1.6), filtType=1,
                                       cutoff=('l', 1500, 5000), reso=.3, playMode=0, fx=[[REV_L], [DLY_L, REV_L]])),
    (['Alarm', 'Warning', 'Beacon'], dict(lfoShape=2, lfoTarget=0, lfoRate=(2, 5), lfoDepth=(.15, .35), lfoFade=0, sustain=1, attack=.01, decay=.3, release=.2, filtType=1, cutoff=('l', 2500, 6000), playMode=0, fx=[[REV_S], [DLY_8]])),
    (['Zoom', 'Whoosh', 'Pass'], dict(pitchEnv=(-24, -12), pitchTime=(.4, 1), attack=(.2, .5), decay=1, sustain=.6, release=.5, filtType=3, cutoff=('l', 800, 2400), reso=(.3, .6), fltEnv=.6, fltDecay=(.6, 1.2),
                                      fx=[[REV_M], [DLY_L, REV_M]])),
    (['Static', 'Noise Bed', 'Hiss'], dict(noiseLevel=(.4, .8), noiseColor=[0, 3], lfoShape=3, lfoTarget=1, lfoRate=(.5, 3), lfoDepth=(.3, .6), filtType=3, cutoff=('l', 1500, 5000), reso=(.2, .5), attack=(.3, 1), decay=1, sustain=1,
                                          release=(.6, 1.4), fx=[[REV_M], [REV_L]])),
    (['Shimmer', 'Sparkle', 'Glitter'], dict(attack=(.1, .4), decay=(1, 2), sustain=(.2, .5), release=(1, 2.2), pitchEnv=[0, 12], pitchTime=(.1, .3), filtType=2, cutoff=('l', 500, 1500), reso=.1, vaChorus=(.3, .7), fx=[[REV_XL, DLY_L]])),
]

PERC_ARCH = [
    (['Thud', 'Boom', 'Kick'], dict(pitchEnv=(12, 30), pitchTime=(.04, .1), attack=.001, decay=(.3, .6), sustain=0, release=.12, filtType=1, cutoff=('l', 400, 1200), reso=.15, drive=(.1, .35), playMode=0)),
    (['Tick', 'Tap', 'Dot'], dict(pitchEnv=0, attack=.001, decay=(.03, .08), sustain=0, release=.03, filtType=[0, 1], cutoff=('l', 3000, 9000), reso=(.1, .3), playMode=0)),
    (['Snap', 'Crack', 'Snare'], dict(pitchEnv=(6, 14), pitchTime=.03, attack=.001, decay=(.08, .18), sustain=0, release=.06, filtType=3, cutoff=('l', 1500, 3500), reso=(.3, .5), noiseLevel=(.2, .5), playMode=0)),
    (['Knock', 'Rap', 'Block'], dict(pitchEnv=(3, 9), pitchTime=.02, attack=.001, decay=(.08, .18), sustain=0, release=.05, filtType=1, cutoff=('l', 1500, 3000), reso=.25, playMode=0)),
    (['Click', 'Clip', 'Chip'], dict(pitchEnv=0, attack=.001, decay=(.02, .05), sustain=0, release=.02, filtType=[0, 1], cutoff=('l', 5000, 12000), reso=.2, playMode=0)),
    (['Tom', 'Drum', 'Skin'], dict(pitchEnv=(8, 16), pitchTime=(.08, .14), attack=.001, decay=(.3, .5), sustain=0, release=.15, filtType=1, cutoff=('l', 800, 2000), reso=.2, playMode=0, fx=[[], [REV_S]])),
    (['Blip', 'Beep', 'Bit'], dict(pitchEnv=(5, 12), pitchTime=.03, attack=.001, decay=(.08, .2), sustain=0, release=.06, filtType=1, cutoff=4000, reso=.25, playMode=0)),
    (['Pop', 'Bloop', 'Burst'], dict(pitchEnv=(12, 24), pitchTime=.02, attack=.001, decay=(.1, .2), sustain=0, release=.08, filtType=1, cutoff=('l', 2500, 5000), reso=.2, playMode=0)),
    (['Clack', 'Clap', 'Slap'], dict(pitchEnv=0, attack=.002, decay=(.05, .1), sustain=0, release=.05, filtType=3, cutoff=('l', 2000, 4000), reso=.5, noiseLevel=(.3, .6), playMode=0, fx=[[REV_S], []])),
    (['Bonk', 'Boink', 'Plonk'], dict(pitchEnv=(-7, -3), pitchTime=.05, attack=.001, decay=(.15, .28), sustain=0, release=.08, filtType=1, cutoff=('l', 1200, 3000), reso=.3, playMode=0)),
    (['Zap', 'Zip', 'Spit'], dict(pitchEnv=(24, 40), pitchTime=(.05, .1), attack=.001, decay=(.15, .3), sustain=0, release=.08, filtType=1, cutoff=('l', 3000, 7000), reso=.3, playMode=0, fx=[[DLY_S], []])),
    (['Ping', 'Ring', 'Tink'], dict(pitchEnv=0, attack=.001, decay=(.3, .6), sustain=0, release=(.2, .4), filtType=[0, 1], cutoff=('l', 3000, 9000), reso=.15, playMode=0, fx=[[REV_M], [REV_S]])),
]
