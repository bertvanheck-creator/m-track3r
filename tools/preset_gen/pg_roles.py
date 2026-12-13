"""Roles: what a Bass, a Lead, a Pad ... is, independent of the engine (envelopes, filter, unison, play mode, effects, a little movement).
An engine adds its timbre (pg_synth.py: cores) on top of a role, and a recipe may override anything of the role."""

# ---- effect slots: ('type', param specs ...) in the real units of Effects.cpp
REV_S = ('reverb', (.3, .5), (.3, .6), (.10, .20), 1)
REV_M = ('reverb', (.55, .75), (.3, .5), (.18, .28), 1)
REV_L = ('reverb', (.75, .92), (.3, .5), (.26, .42), 1)
REV_XL = ('reverb', (.88, .98), (.25, .45), (.35, .55), 1)
DLY_8 = ('delay', [.5, .75, 1.0], (.25, .45), (.10, .24), [0, 0, 1])
DLY_L = ('delay', [1.0, 1.5, 2.0], (.4, .62), (.18, .32), [0, 1])
DLY_S = ('delay', [.25, .333, .5], (.2, .4), (.10, .2), 0)
CHO = ('chorus', (.3, 1.2), (2, 5), (10, 18), (0, .2), (.28, .5))
CHO_W = ('chorus', (.15, .6), (3, 7), (14, 24), (0, .3), (.35, .55))
DIST = ('distort', (.25, .6), (2500, 9000), (.35, .7), .7)
DIST_H = ('distort', (.6, .95), (1500, 6000), (.5, 1), .6)
COMP = ('compress', (-26, -14), (3, 6), (4, 20), (80, 200), (0, 5))
FLT_HP = ('filter', 1, (120, 400), .7)
FLT_LP = ('filter', 0, (3000, 9000), .8)

# movement every role may take: (src, dst, amount, chance): the filter or the amplitude moved by a free LFO / the key / the velocity
MM_VEL = ('vel', 'cut1', (.1, .35), .5)
MM_KEY = ('key', 'cut1', (.1, .4), .35)
MM_SLOW = ('lfo3', 'cut1', (.08, .3), .45)
MM_PAN = ('lfo4', 'pan', (.2, .6), .3)

NOUNS = {
    'Bass': ['Bass', 'Bass', 'Sub', 'Low End', 'Bass Line', 'Rumble', 'Growl', 'Bottom'],
    'Lead': ['Lead', 'Lead', 'Solo', 'Lead Line', 'Melody', 'Voice'],
    'Pad': ['Pad', 'Pad', 'Wash', 'Bed', 'Cloud', 'Drift', 'Pad Chord'],
    'Keys': ['Keys', 'Keys', 'Piano', 'Tines', 'Chords', 'Clav'],
    'Pluck': ['Pluck', 'Pluck', 'Pick', 'Pizz', 'Twang', 'Harp'],
    'Strings': ['Strings', 'Strings', 'Ensemble', 'Section', 'Bows', 'Orchestra'],
    'Brass': ['Brass', 'Brass', 'Horns', 'Blast', 'Section', 'Trumpet'],
    'Organ': ['Organ', 'Organ', 'Drawbars', 'Church', 'Reed', 'Pipes'],
    'Arp': ['Arp', 'Arp', 'Sequence', 'Run', 'Ripple', 'Pulse'],
    'Stab': ['Stab', 'Stab', 'Chord', 'Hit', 'Punch', 'Shot'],
    'Retro': ['Retro', 'Chip', '8-Bit', 'Arcade', 'Tracker', 'Game'],
    'Ambient': ['Ambience', 'Texture', 'Atmos', 'Space', 'Haze', 'Air'],
    'Bell': ['Bell', 'Chime', 'Mallet', 'Glass', 'Gong', 'Tines'],
    'Perc': ['Hit', 'Perc', 'Tom', 'Knock', 'Click', 'Drum'],
}

ROLES = {
    'Bass': dict(
        playMode=[1, 1, 1, 0], glide=[0, 0, (.01, .08)], filtType=1, cutoff=('l', 260, 1500), reso=(.1, .55), fltEnv=(.3, .8), fltDecay=(.1, .4),
        fltSlope=[0, 1], fltKey=(0, .5), attack=(.001, .006), decay=(.15, .5), sustain=(.45, .9), release=(.05, .2),
        subLevel=[0, .2, (.3, .7)], drive=[0, 0, (.1, .4)], driveMode=[0, 3],
        fx=[[], [], [], [DIST], [COMP], [CHO]], mm=[MM_VEL]),
    'Lead': dict(
        playMode=[2, 2, 1, 0], glide=[0, (.02, .12)], filtType=1, cutoff=('l', 1800, 9000), reso=(.05, .4), fltEnv=(.1, .5), fltDecay=(.15, .6),
        attack=(.002, .03), decay=(.15, .4), sustain=(.65, .95), release=(.15, .5), uniVoices=[1, 2, 3, 3, 5], uniDetune=(6, 24), uniSpread=(.3, .9),
        lfoShape=0, lfoTarget=0, lfoRate=(4.5, 6.5), lfoDepth=(.03, .15), lfoFade=(.2, .8),
        fx=[[DLY_8], [DLY_8, REV_S], [REV_S], [DLY_L, REV_M], [CHO, DLY_8]], mm=[MM_VEL, MM_KEY]),
    'Pad': dict(
        attack=(.3, 1.4), decay=(.4, 1.2), sustain=(.7, .95), release=(.8, 2.6), uniVoices=('i', 3, 7), uniDetune=(10, 28), uniSpread=(.7, 1),
        filtType=1, cutoff=('l', 1200, 6500), reso=(.05, .3), vaChorus=(.2, .7), width=(1, 1.5),
        lfo2Shape=[0, 1], lfo2Target=2, lfo2Rate=(.05, .4), lfo2Depth=(.1, .4),
        fx=[[REV_L], [REV_M], [REV_L, CHO_W], [DLY_L, REV_L], [REV_XL]], mm=[MM_SLOW, MM_PAN]),
    'Keys': dict(
        filtType=1, cutoff=('l', 2200, 9000), reso=(.05, .25), fltEnv=(.15, .5), fltDecay=(.2, .8), attack=(.001, .01), decay=(.5, 1.6),
        sustain=(.05, .45), release=(.25, .8), vaChorus=(0, .45), uniVoices=[1, 1, 2], uniDetune=(5, 12), ampVel=(.6, 1),
        fx=[[REV_S], [CHO, REV_S], [REV_M], [DLY_S, REV_S], []], mm=[MM_VEL, MM_KEY]),
    'Pluck': dict(
        filtType=1, cutoff=('l', 900, 4200), reso=(.1, .4), fltEnv=(.4, .85), fltDecay=(.08, .3), attack=(.001, .003), decay=(.12, .45),
        sustain=0, release=(.08, .3), uniVoices=[1, 1, 2, 3], uniDetune=(6, 16), ampVel=(.6, 1),
        fx=[[DLY_8], [DLY_8, REV_S], [REV_S], [REV_M], [CHO, DLY_S]], mm=[MM_VEL]),
    'Strings': dict(
        filtType=1, cutoff=('l', 2500, 8000), reso=(.04, .2), fltEnv=(0, .25), fltDecay=(.4, 1), attack=(.12, .6), decay=(.4, 1), sustain=(.75, .95),
        release=(.35, 1.2), uniVoices=('i', 3, 6), uniDetune=(8, 18), uniSpread=(.7, 1), vaChorus=(.4, .8), width=(1, 1.4),
        lfoShape=0, lfoTarget=0, lfoRate=(4.8, 6), lfoDepth=(.02, .07), lfoFade=(.5, 1.2),
        fx=[[REV_M], [REV_L], [REV_M, CHO_W]], mm=[MM_SLOW]),
    'Brass': dict(
        playMode=[2, 0], filtType=1, cutoff=('l', 600, 1800), reso=(.1, .3), fltEnv=(.45, .8), fltDecay=(.2, .5), attack=(.02, .09), decay=(.2, .45),
        sustain=(.7, .95), release=(.1, .3), uniVoices=[1, 2, 3], uniDetune=(5, 14), uniSpread=(.4, .8), drive=(.05, .3), ampVel=(.7, 1),
        lfoShape=0, lfoTarget=0, lfoRate=(5, 6), lfoDepth=(.03, .1), lfoFade=(.4, .9),
        fx=[[REV_S], [REV_M], [DLY_8, REV_S], []], mm=[MM_VEL]),
    'Organ': dict(
        filtType=1, cutoff=('l', 3000, 12000), reso=(.03, .15), attack=(.004, .02), decay=(.1, .3), sustain=1, release=(.06, .18),
        uniVoices=[1, 1, 2], uniDetune=(4, 10), vaChorus=(.2, .6), ampVel=0,
        lfo2Shape=0, lfo2Target=1, lfo2Rate=(5.5, 7), lfo2Depth=(.02, .09),
        fx=[[REV_S], [REV_M], [CHO, REV_S], [DIST, REV_S]], mm=[]),
    'Arp': dict(
        filtType=1, cutoff=('l', 1200, 6000), reso=(.1, .45), fltEnv=(.3, .75), fltDecay=(.06, .25), attack=(.001, .004), decay=(.1, .3),
        sustain=(0, .3), release=(.05, .2), uniVoices=[1, 1, 2, 3], uniDetune=(6, 16), glide=0,
        fx=[[DLY_8], [DLY_8, REV_S], [DLY_L, REV_M], [CHO, DLY_8]], mm=[MM_VEL, MM_SLOW]),
    'Stab': dict(
        filtType=1, cutoff=('l', 900, 5000), reso=(.1, .4), fltEnv=(.4, .85), fltDecay=(.1, .35), attack=(.001, .008), decay=(.2, .5), sustain=(0, .35),
        release=(.1, .35), uniVoices=('i', 2, 5), uniDetune=(10, 26), uniSpread=(.6, 1), vaChorus=(0, .5),
        fx=[[REV_S], [DLY_8, REV_S], [REV_M], [CHO, REV_S]], mm=[MM_VEL]),
    'Retro': dict(
        playMode=[0, 2], filtType=[0, 1], cutoff=('l', 2500, 12000), reso=(0, .2), attack=(.001, .01), decay=(.1, .4), sustain=(.5, .9), release=(.04, .15),
        crush=[0, (.15, .5)], crushRate=[0, (.2, .6)], lfoShape=[0, 1, 2], lfoTarget=0, lfoRate=(5, 7), lfoDepth=(.02, .1),
        fx=[[], [], [DLY_S], [REV_S]], mm=[]),
    'Ambient': dict(
        attack=(.8, 2), decay=(.8, 1.6), sustain=(.8, 1), release=(1.5, 3.8), uniVoices=('i', 3, 8), uniDetune=(12, 34), uniSpread=(.8, 1),
        filtType=1, cutoff=('l', 900, 5000), reso=(.05, .25), vaChorus=(.3, .8), width=(1.2, 1.8),
        lfo2Shape=[0, 1], lfo2Target=[2, 4, 2], lfo2Rate=(.05, .25), lfo2Depth=(.2, .6),
        fx=[[REV_XL], [REV_XL, DLY_L], [REV_XL, CHO_W], [DLY_L, REV_XL]], mm=[MM_SLOW, MM_PAN]),
    'Bell': dict(
        filtType=1, cutoff=('l', 4000, 14000), reso=(.03, .2), attack=(.001, .004), decay=(1, 2), sustain=0, release=(.6, 1.8),
        ampVel=(.7, 1), vaChorus=(0, .3), uniVoices=[1, 1, 2], uniDetune=(4, 10),
        fx=[[REV_M], [REV_L], [DLY_L, REV_M], [CHO, REV_M]], mm=[MM_VEL]),
    'Perc': dict(
        filtType=[0, 1], cutoff=('l', 1500, 8000), reso=(.05, .35), attack=0.001, decay=(.12, .4), sustain=0, release=(.05, .2),
        pitchEnv=(6, 24), pitchTime=(.02, .08), playMode=0,
        fx=[[], [], [REV_S], [DLY_S]], mm=[MM_VEL]),
}

# the roles every engine bank is made from, with how many presets each takes
ROLE_ORDER = ['Bass', 'Lead', 'Pad', 'Keys', 'Pluck', 'Strings', 'Brass', 'Organ', 'Arp', 'Stab', 'Retro', 'Ambient', 'Bell', 'Perc']
