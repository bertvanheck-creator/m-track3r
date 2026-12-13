"""Classic engine (0): cores (the oscillator part of a sound), drums, crazy presets.
A core is (name, roles it suits, recipe); the recipe is merged over the role template (pg_roles.py)."""
from pg_roles import *


def _c(lst, name, roles, **rec):
    lst.append((name, set(roles.split()), rec))


CORES = []
_c(CORES, 'Saw', 'Bass Lead Pad Strings Brass Arp Stab Retro Pluck Keys', wave=2)
_c(CORES, 'Super Saw', 'Lead Pad Stab Arp Strings Brass Ambient', wave=2, uniVoices=('i', 5, 8), uniDetune=(14, 30), uniSpread=(.7, 1))
_c(CORES, 'Square', 'Bass Lead Pluck Arp Retro Keys', wave=3, pulseW=(.42, .5))
_c(CORES, 'Pulse', 'Bass Lead Arp Pluck Retro Stab', wave=3, pulseW=(.12, .3))
_c(CORES, 'PWM', 'Lead Pad Strings Bass Arp Ambient', wave=3, pulseW=.5, lfoTarget=3, lfoShape=[0, 1], lfoRate=(.3, 1.4), lfoDepth=(.4, .85), lfoFade=0)
_c(CORES, 'Saw Square', 'Bass Lead Pad Stab Brass Keys', wave=2, wave2=3, mix2=(.4, .7), semi2=[-12, 0, 0, 7], fine2=(-9, 9))
_c(CORES, 'Twin Saw', 'Lead Pad Strings Brass Stab Bass', wave=2, wave2=2, mix2=(.7, 1), fine2=(6, 15))
_c(CORES, 'Hard Sync', 'Lead Bass Arp Stab', wave=2, wave2=2, mix2=(.6, 1), semi2=('i', 3, 12), osc2Mode=2)
_c(CORES, 'Ring Mod', 'Bell Perc Arp Stab Keys', wave=0, wave2=[0, 1], mix2=(.5, .9), semi2=('i', 3, 19), osc2Mode=1)
_c(CORES, 'FM Bell', 'Bell Keys Pluck Arp', wave=0, fmAmount=(.2, .45), fmRatio=[3.5, 2.41, 5, 7, 1.4], fmEnv=(.3, .7))
_c(CORES, 'FM Keys', 'Keys Pluck Bass Stab Lead', wave=0, fmAmount=(.15, .4), fmRatio=[1, 2, 3, 4], fmEnv=(.4, .8))
_c(CORES, 'FM Drive', 'Lead Bass Brass Stab', wave=0, fmFeedback=(.35, .8), fmAmount=(0, .2))
_c(CORES, 'Triangle', 'Bass Lead Pad Pluck Keys Ambient Retro Strings', wave=1)
_c(CORES, 'Sine', 'Bass Pad Keys Pluck Ambient Bell Organ', wave=0)
_c(CORES, 'Sub Saw', 'Bass', wave=2, subLevel=(.5, .9), subWave=[0, 1])
_c(CORES, 'Noisy Saw', 'Lead Pad Brass Strings Ambient Retro', wave=2, noiseLevel=(.08, .3), noiseColor=[1, 2])
_c(CORES, 'Organ Sines', 'Organ Keys', wave=0, wave2=0, mix2=(.5, .8), semi2=12, subLevel=(.4, .7))
_c(CORES, 'Drawbars', 'Organ', wave=0, wave2=0, mix2=.6, semi2=[7, 12, 19], subLevel=.5, noiseLevel=(0, .05))
_c(CORES, 'Detuned Squares', 'Lead Pad Stab Brass Organ', wave=3, wave2=3, mix2=(.7, 1), fine2=(8, 16), pulseW=(.3, .5))
_c(CORES, 'Wavefold', 'Lead Bass Stab Arp', wave=2, driveMode=2, drive=(.4, .8))
_c(CORES, 'Crushed', 'Retro Arp Lead Bass', wave=2, crush=(.2, .5), crushRate=(.2, .6))
_c(CORES, 'Hollow Fifth', 'Pad Strings Lead Organ Retro', wave=3, pulseW=.5, wave2=3, semi2=7, mix2=(.35, .6))
_c(CORES, 'Tube Saw', 'Bass Lead Brass', wave=2, driveMode=3, drive=(.3, .6))
_c(CORES, 'Octave Saw', 'Lead Bass Brass Stab', wave=2, wave2=2, semi2=12, mix2=(.4, .7))
_c(CORES, 'Fifth Saw', 'Lead Pad Brass Stab Strings', wave=2, wave2=2, semi2=7, mix2=(.4, .7))
_c(CORES, 'Stacked Saw', 'Lead Pad Stab Brass Ambient', wave=2, uniStack=[1, 2, 3], uniVoices=('i', 2, 4), uniDetune=(8, 18))
_c(CORES, 'Pulse Stack', 'Bass Arp Retro Lead', wave=3, wave2=3, pulseW=(.12, .3), mix2=(.7, 1), fine2=(-12, 12))
_c(CORES, 'Glassy Sine', 'Bell Ambient Pad Keys', wave=0, wave2=0, semi2=[12, 19], mix2=.3, fmAmount=(.05, .15), fmRatio=3)
_c(CORES, 'Pipe', 'Organ Lead Ambient', wave=1, wave2=0, semi2=12, mix2=(.3, .6), noiseLevel=(.02, .08))
_c(CORES, 'Tine', 'Keys Bell Pluck', wave=0, fmAmount=(.1, .25), fmRatio=[14, 7, 1], fmEnv=(.5, .9), subLevel=(0, .2))
_c(CORES, 'Rough Square', 'Bass Retro Brass Lead', wave=3, pulseW=(.35, .5), driveMode=1, drive=(.3, .6))
_c(CORES, 'Fat Triangle', 'Bass Pad Lead Ambient', wave=1, uniVoices=('i', 2, 4), uniDetune=(8, 18), subLevel=(.2, .5))
_c(CORES, 'Bright Saw', 'Lead Arp Stab Strings', wave=2, filtType=1, cutoff=('l', 6000, 14000), fltEnv=(0, .2))

# role specific changes of the Classic engine on top of the role template
ROLE_TWEAK = {}

# ---- drums (the Classic engine builds them from a sine / noise, a pitch envelope and a short amplitude)
DRUMS = [
    ('Kick Deep', dict(wave=0, pitchEnv=('i', 30, 40), pitchTime=(.04, .07), filtType=1, cutoff=('l', 500, 900), reso=.1, fltEnv=0, attack=.001, decay=(.35, .55), sustain=0, release=.1, drive=(.1, .35), noiseLevel=0)),
    ('Kick Punch', dict(wave=0, wave2=1, mix2=.3, pitchEnv=('i', 24, 34), pitchTime=(.02, .04), filtType=1, cutoff=('l', 1500, 3000), reso=.15, fltEnv=0, attack=.001, decay=(.2, .32), sustain=0, release=.08, drive=(.2, .5), driveMode=1)),
    ('Kick Sub', dict(wave=0, subLevel=.7, pitchEnv=('i', 14, 22), pitchTime=(.05, .09), filtType=1, cutoff=('l', 300, 500), reso=.1, fltEnv=0, attack=.002, decay=(.55, .85), sustain=0, release=.2, drive=.2)),
    ('Kick Click', dict(wave=0, noiseLevel=(.15, .3), noiseColor=3, pitchEnv=('i', 36, 46), pitchTime=(.015, .03), filtType=1, cutoff=('l', 2500, 5000), reso=.2, fltEnv=0, attack=.001, decay=(.25, .38), sustain=0, release=.08, drive=.3)),
    ('Snare Crack', dict(wave=1, wave2=4, mix2=.9, pitchEnv=('i', 8, 14), pitchTime=.03, filtType=2, cutoff=('l', 200, 400), reso=.2, noiseColor=0, attack=.001, decay=(.16, .26), sustain=0, release=.1, drive=.2)),
    ('Snare Fat', dict(wave=0, wave2=4, mix2=.8, semi2=0, pitchEnv=('i', 12, 18), pitchTime=.04, filtType=1, cutoff=('l', 6000, 12000), reso=.1, attack=.001, decay=(.22, .34), sustain=0, release=.12, drive=.25, fx=[[REV_S], [REV_M]])),
    ('Hat Closed', dict(wave=4, filtType=2, cutoff=('l', 6000, 9000), reso=(.1, .3), attack=.001, decay=(.03, .06), sustain=0, release=.03, noiseColor=3, pitchEnv=0)),
    ('Hat Open', dict(wave=4, filtType=2, cutoff=('l', 5500, 8500), reso=(.1, .3), attack=.001, decay=(.2, .35), sustain=0, release=(.1, .2), noiseColor=3, pitchEnv=0)),
    ('Tom Low', dict(wave=0, wave2=1, mix2=.3, semi2=12, pitchEnv=('i', 10, 16), pitchTime=(.08, .14), filtType=1, cutoff=('l', 800, 1600), attack=.001, decay=(.3, .5), sustain=0, release=.15)),
    ('Clap Wide', dict(wave=4, filtType=3, cutoff=('l', 1200, 2400), reso=(.25, .45), attack=.002, decay=(.15, .25), sustain=0, release=.1, pitchEnv=0, fx=[[REV_S], [REV_M]])),
    ('Rim Shot', dict(wave=3, pulseW=.5, wave2=4, mix2=.25, pitchEnv=('i', 6, 12), pitchTime=.015, filtType=3, cutoff=('l', 1500, 2500), reso=.3, attack=.001, decay=(.04, .08), sustain=0, release=.05)),
    ('Cowbell', dict(wave=3, pulseW=.5, wave2=3, semi2=('i', 6, 9), mix2=.8, filtType=3, cutoff=('l', 700, 1100), reso=.2, attack=.001, decay=(.15, .28), sustain=0, release=.08, pitchEnv=0)),
    ('Conga Hit', dict(wave=0, wave2=1, mix2=.3, semi2=7, pitchEnv=('i', 5, 9), pitchTime=.05, filtType=1, cutoff=('l', 1800, 3500), attack=.001, decay=(.2, .3), sustain=0, release=.1)),
    ('Shaker', dict(wave=4, filtType=3, cutoff=('l', 4000, 8000), reso=.2, attack=(.005, .02), decay=(.06, .12), sustain=0, release=.05, noiseColor=0, pitchEnv=0)),
    ('Zap Tom', dict(wave=2, pitchEnv=('i', 36, 48), pitchTime=(.1, .2), filtType=1, cutoff=('l', 1500, 3500), reso=.3, attack=.001, decay=(.2, .35), sustain=0, release=.1, drive=.3)),
    ('Wood Block', dict(wave=0, wave2=3, mix2=.2, semi2=12, pitchEnv=('i', 3, 6), pitchTime=.01, filtType=3, cutoff=('l', 1200, 2200), reso=.4, attack=.001, decay=(.04, .08), sustain=0, release=.03)),
]

# ---- crazy ones: each a hand-made idea; the numbers vary a little with the seed
CRAZY = [
    ('Bit Storm', dict(wave=2, uniVoices=8, uniDetune=(55, 80), uniSpread=1, crush=(.6, .8), crushRate=(.5, .7), filtType=1, cutoff=('l', 1800, 3500), reso=.3, lfoShape=3, lfoTarget=0, lfoRate=(6, 14), lfoDepth=(.2, .4),
                       attack=.002, decay=.3, sustain=.8, release=.2, fx=[[('distort', .6, 5000, .6, .6), REV_S]])),
    ('Ring Of Fire', dict(wave=2, wave2=0, osc2Mode=1, mix2=1, semi2=(5.2, 5.6), fine2=(-30, 30), drive=.5, driveMode=2, filtType=1, cutoff=('l', 2500, 5000), reso=.4, fltEnv=.4, fltDecay=.3,
                          lfo2Shape=0, lfo2Target=1, lfo2Rate=(.2, .5), lfo2Depth=.35, attack=.003, decay=.3, sustain=.7, release=.3, fx=[[DLY_8]])),
    ('Feedback Scream', dict(wave=0, fmAmount=.5, fmRatio=1, fmFeedback=(.9, 1), drive=.6, driveMode=1, filtType=1, cutoff=('l', 3000, 6000), reso=.35, playMode=2, glide=.1,
                             lfoShape=0, lfoTarget=0, lfoRate=6, lfoDepth=.2, lfoFade=.5, attack=.01, decay=.2, sustain=.9, release=.3, fx=[[DIST, DLY_L]])),
    ('Alien Choir', dict(wave=3, pulseW=(.3, .45), uniVoices=7, uniDetune=(70, 95), uniSpread=1, filtType=3, cutoff=('l', 900, 1600), reso=(.55, .75), lfo2Shape=0, lfo2Target=1, lfo2Rate=(.15, .3), lfo2Depth=(.45, .7),
                         lfoShape=3, lfoTarget=1, lfoRate=(2, 4), lfoDepth=(.2, .35), attack=.8, decay=.6, sustain=.9, release=1.8, vaChorus=.8, fx=[[REV_XL]])),
    ('Black Hole Bass', dict(wave=0, subLevel=.9, subWave=0, pitchEnv=-36, pitchTime=(1.2, 1.8), filtType=1, cutoff=('l', 250, 450), reso=.2, drive=.5, driveMode=3, playMode=1,
                             attack=.01, decay=1.5, sustain=.7, release=.8, fx=[[COMP]])),
    ('Siren Machine', dict(wave=3, pulseW=.5, wave2=2, mix2=.4, fine2=14, lfoShape=1, lfoTarget=0, lfoRate=(1.6, 3.2), lfoDepth=1, lfoFade=0, filtType=1, cutoff=6000, reso=.3,
                           attack=.05, decay=.3, sustain=1, release=.4, playMode=0, fx=[[DLY_L, REV_M]])),
    ('Chaos Machine', dict(wave=2, wave2=3, mix2=.5, semi2=7, filtType=1, cutoff=('l', 800, 2000), reso=.55, attack=.003, decay=.4, sustain=.7, release=.3, drive=.3,
                           mm=[('lfo3', 'pitch', (.15, .3)), ('lfo4', 'cut1', (.4, .7)), ('lfo5', 'fm', (.3, .6)), ('rand', 'pan', (.5, 1))],
                           ex={'ml0shape': 5, 'ml0rate': (6, 12), 'ml1shape': 5, 'ml1rate': (3, 7), 'ml2shape': 5, 'ml2rate': (9, 16)}, fmAmount=.2, fmRatio=3.5, fx=[[DLY_8]])),
    ('Time Melt', dict(wave=2, uniVoices=4, uniDetune=(15, 25), filtType=1, cutoff=('l', 2000, 3500), reso=.2, attack=.02, decay=.4, sustain=.8, release=1.2, vaChorus=.5,
                       fx=[[('halftime', (1, 3), (.35, .6), (.1, .3), 12000, 1), ('delay', 1.5, .8, .3, 1), REV_L]])),
    ('Laser Rain', dict(wave=2, pitchEnv=48, pitchTime=(.1, .16), filtType=1, cutoff=('l', 3000, 6000), reso=.4, fltEnv=.3, attack=.001, decay=(.1, .2), sustain=0, release=.1, glide=0,
                        fx=[[('delay', .25, .85, .45, 1), REV_M]])),
    ('Vacuum Choir', dict(wave=4, noiseColor=1, filtType=3, cutoff=('l', 700, 1100), reso=(.85, .95), fltEnv=0, lfo2Shape=0, lfo2Target=2, lfo2Rate=(.1, .2), lfo2Depth=.7, uniVoices=1,
                          attack=1.2, decay=.5, sustain=1, release=2.2, width=1.8, fx=[[REV_XL]])),
    ('Shredder', dict(wave=2, uniVoices=4, uniDetune=40, noiseLevel=.2, drive=1, driveMode=1, crush=.35, crushRate=.3, filtType=1, cutoff=('l', 3000, 6000), reso=.45, fltDrive=.8,
                      attack=.001, decay=.2, sustain=.8, release=.1, fx=[[('distort', (.45, .7), (1500, 6000), (.5, 1), .35)]])),
    ('Gravity Well', dict(wave=0, fmAmount=.9, fmRatio=.25, fmEnv=-1, subLevel=.6, filtType=1, cutoff=('l', 500, 900), reso=.4, pitchEnv=-12, pitchTime=.4, playMode=1, drive=.3,
                          attack=.005, decay=.8, sustain=.6, release=.5, fx=[[COMP, REV_S]])),
    ('Tape Wobble', dict(wave=2, wave2=2, mix2=.7, fine2=11, drift=1, detuneRand=(25, 45), filtType=1, cutoff=('l', 1800, 3000), reso=.2, lfoShape=0, lfoTarget=0, lfoRate=(.5, 1.2), lfoDepth=(.5, .8),
                         lfo2Shape=1, lfo2Target=2, lfo2Rate=(.3, .7), lfo2Depth=.4, attack=.05, decay=.4, sustain=.9, release=.6, crush=.15, fx=[[DLY_L, REV_M]])),
    ('Insect Swarm', dict(wave=3, pulseW=.15, uniVoices=8, uniDetune=(90, 100), uniSpread=1, filtType=3, cutoff=('l', 2500, 4500), reso=.5, lfoShape=3, lfoTarget=0, lfoRate=(18, 28), lfoDepth=(.35, .6),
                          lfo2Shape=3, lfo2Target=1, lfo2Rate=(7, 12), lfo2Depth=.5, attack=.2, decay=.3, sustain=.9, release=.5, fx=[[REV_M]])),
    ('Robot Voice', dict(wave=2, wave2=3, osc2Mode=1, mix2=.8, semi2=-5, filtType=3, cutoff=('l', 800, 1400), reso=.7, lfoShape=3, lfoTarget=1, lfoRate=(8, 13), lfoDepth=(.3, .5),
                         attack=.01, decay=.2, sustain=.9, release=.15, playMode=2, glide=.06, fx=[[DLY_S]])),
]
