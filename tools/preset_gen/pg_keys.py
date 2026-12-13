"""The controls of the Classic / Wavetable / Granular / Additive / Layers engines by name (the member names of Instrument).

This table is the single source: gen.py writes Source/SynthKeys.inc from it (the C++ key table of SynthParams.h) and checks every value of every preset against it.
Kinds: 'f' float, 'i' integer (rounded)."""

KEYS = [
    # oscillator 1, oscillator 2, sub, noise
    ('wave', 'i', 0, 4), ('pulseW', 'f', 0.05, 0.95), ('octave', 'i', -3, 3), ('semi1', 'i', -24, 24), ('fine1', 'f', -100, 100),
    ('wave2', 'i', 0, 4), ('mix2', 'f', 0, 1), ('semi2', 'f', -24, 24), ('fine2', 'f', -100, 100), ('osc2Mode', 'i', 0, 2),
    ('subLevel', 'f', 0, 1), ('subWave', 'i', 0, 3), ('subOct', 'i', 1, 2), ('noiseLevel', 'f', 0, 1), ('noiseColor', 'i', 0, 3),
    ('drive', 'f', 0, 1), ('driveMode', 'i', 0, 3),
    # unison
    ('uniVoices', 'i', 1, 16), ('uniDetune', 'f', 0, 100), ('uniSpread', 'f', 0, 1), ('uniStack', 'i', 0, 3),
    # filter
    ('filtType', 'i', 0, 6), ('cutoff', 'f', 20, 20000), ('reso', 'f', 0, 1), ('fltEnv', 'f', -1, 1), ('fltDecay', 'f', 0.01, 3), ('fltKey', 'f', 0, 1),
    ('fltSlope', 'i', 0, 1), ('fltDrive', 'f', 0, 1), ('fltVel', 'f', -1, 1), ('fltMorph', 'f', 0, 1),
    # LFOs
    ('lfoShape', 'i', 0, 3), ('lfoTarget', 'i', 0, 8), ('lfoRate', 'f', 0.05, 30), ('lfoDepth', 'f', 0, 1), ('lfoFade', 'f', 0, 5),
    ('lfo2Shape', 'i', 0, 3), ('lfo2Target', 'i', 0, 10), ('lfo2Rate', 'f', 0.05, 30), ('lfo2Depth', 'f', 0, 1),
    # pitch, feel
    ('pitchEnv', 'f', -48, 48), ('pitchTime', 'f', 0.005, 2), ('glide', 'f', 0, 1), ('drift', 'f', 0, 1), ('detuneRand', 'f', 0, 100),
    # FM
    ('fmAmount', 'f', 0, 1), ('fmRatio', 'f', 0.25, 12), ('fmEnv', 'f', -1, 1), ('fmFeedback', 'f', 0, 1), ('fmB2A', 'f', 0, 1), ('fmA2B', 'f', 0, 1),
    # output
    ('crush', 'f', 0, 1), ('crushRate', 'f', 0, 1), ('ampVel', 'f', 0, 1), ('envKey', 'f', -1, 1), ('width', 'f', 0, 2), ('tilt', 'f', -1, 1),
    ('vaChorus', 'f', 0, 1), ('fatBody', 'f', 0, 1), ('fatWarm', 'f', 0, 1),
    # amplifier
    ('attack', 'f', 0, 2), ('decay', 'f', 0.001, 2), ('sustain', 'f', 0, 1), ('release', 'f', 0.002, 4), ('gain', 'f', 0, 1.5),
    # play
    ('playMode', 'i', 0, 2), ('playVoices', 'i', 0, 16), ('glideMode', 'i', 0, 1), ('bendRange', 'f', 0, 48),
    # wavetable
    ('wtTable', 'i', 0, 11), ('wtPos', 'f', 0, 1), ('wtEnv', 'f', -1, 1), ('wtEnvTime', 'f', 0.01, 5), ('wtWarpMode', 'i', 0, 13), ('wtWarp', 'f', 0, 1),
    ('wtWarpMode2', 'i', 0, 13), ('wtWarp2', 'f', 0, 1), ('wtFold', 'f', 0, 1), ('wtTableB', 'i', 0, 11), ('wtPosB', 'f', 0, 1), ('wtMixB', 'f', 0, 1),
    ('wtSpread', 'f', 0, 1), ('wtStep', 'i', 0, 1), ('wtVel', 'f', -1, 1), ('wtKey', 'f', -1, 1), ('wtRand', 'f', 0, 1), ('wtPhase', 'f', 0, 1), ('wtPhaseRand', 'f', 0, 1),
    # granular
    ('grSource', 'i', 1, 4), ('grShape', 'i', 0, 4), ('grPos', 'f', 0, 1), ('grSize', 'f', 5, 1000), ('grDensity', 'f', 1, 200), ('grSpray', 'f', 0, 1), ('grPitch', 'f', 0, 12),
    ('grSpread', 'f', 0, 1), ('grScan', 'f', -2, 2), ('grReverse', 'f', 0, 1), ('grTune', 'f', -24, 24), ('grKey', 'f', 0, 1), ('grHarmMode', 'i', 0, 4), ('grHarm', 'f', 0, 1),
    ('grSizeJit', 'f', 0, 1), ('grTimeJit', 'f', 0, 1), ('grAmpJit', 'f', 0, 1), ('grScanMode', 'i', 0, 2), ('grRange', 'f', 0.01, 1), ('grPosEnv', 'f', -1, 1),
    ('grPosEnvTime', 'f', 0.01, 10), ('grSync', 'i', 0, 5), ('grLayers', 'i', 1, 4), ('grDetune', 'f', 0, 100), ('grBend', 'f', -1, 1), ('grTone', 'f', 0, 1),
    ('grToneJit', 'f', 0, 1), ('grWander', 'f', 0, 1), ('grWanderRate', 'f', 0.05, 10),
    # additive
    ('adPartials', 'i', 1, 128), ('adShape', 'i', 0, 11), ('adShapeB', 'i', 0, 11), ('adMorph', 'f', 0, 1), ('adMorphEnv', 'f', -1, 1), ('adBright', 'f', 0, 1),
    ('adOddEven', 'f', -1, 1), ('adStretch', 'f', -1, 1), ('adFat', 'f', 0, 1), ('adPeak', 'f', 0, 1), ('adPeakAmt', 'f', 0, 1), ('adPeakMode', 'i', 0, 1),
    ('adDamp', 'f', 0, 1), ('adShimmer', 'f', 0, 1), ('adShimRate', 'f', 0.05, 10), ('adBrightEnv', 'f', -1, 1), ('adBrightTime', 'f', 0.01, 10),
    ('adKeyTrack', 'f', -1, 1), ('adVelBright', 'f', 0, 1), ('adBloom', 'f', 0, 1), ('adWidth', 'f', 0, 1), ('adPanSpread', 'f', 0, 1), ('adPhase', 'i', 0, 2),
    # the Vowel engine (engine 7, 0.3.247; appended: the index of a key is its automation number)
    ('vwX', 'f', 0, 1), ('vwY', 'f', 0, 1), ('vwRound', 'f', 0, 1), ('vwXB', 'f', 0, 1), ('vwYB', 'f', 0, 1), ('vwRoundB', 'f', 0, 1), ('vwMorph', 'f', 0, 1), ('vwMotion', 'i', 0, 3), ('vwRate', 'f', 0.05, 20), ('vwShift', 'f', -12, 12), ('vwReso', 'f', 0, 1), ('vwBreath', 'f', 0, 1), ('vwTension', 'f', 0, 1), ('vwSource', 'i', 0, 3), ('vwVib', 'f', 0, 1), ('vwVibRate', 'f', 0.5, 12),
    # the mouth of the Vowel engine (0.3.254)
    ('vwLip', 'f', -1, 1), ('vwJaw', 'f', -1, 1), ('vwTip', 'f', 0, 1), ('vwTeeth', 'f', 0, 1), ('vwPalate', 'f', -1, 1), ('vwNasal', 'f', 0, 1), ('vwThroat', 'f', -1, 1),
]
KEYMAP = {k[0]: k for k in KEYS}

# keys the parser handles itself (see SynthParams.h): host / layer mix, effects of the synth, the modulation matrix
LAYER_KEYS = {'lv': (0, 1), 'lt': (-24, 24), 'lp': (-1, 1), 'ls': (0, 1)}
FX_TYPES = {'filter': 1, 'delay': 2, 'reverb': 3, 'chorus': 4, 'distort': 5, 'compress': 6, 'halftime': 7, 'limiter': 8}
FX_RANGES = {   # per effect: the (min, max) of its parameters, in real units (Effects.cpp)
    1: [(0, 2), (20, 20000), (0.5, 12)],
    2: [(0.0625, 4), (0, 0.95), (0, 1), (0, 1)],
    3: [(0, 1), (0, 1), (0, 1), (0, 1)],
    4: [(0.05, 8), (0, 10), (1, 30), (-0.9, 0.9), (0, 1)],
    5: [(0, 1), (200, 20000), (0, 1), (0, 1.5)],
    6: [(-60, 0), (1, 20), (0.1, 100), (10, 1000), (0, 24)],
    7: [(0.25, 8), (0.25, 1), (0, 1), (500, 20000), (0, 1)],
    8: [(0, 24), (-12, 0), (10, 1000)],
}
# modulation matrix (ModSys.h): sources and destinations by number
SRC = {'none': 0, 'env1': 1, 'env2': 2, 'env3': 3, 'lfo1': 4, 'lfo2': 5, 'lfo3': 6, 'lfo4': 7, 'lfo5': 8, 'follow': 9, 'vel': 10, 'key': 11, 'rand': 12,
       'macro1': 13, 'macro2': 14, 'macro3': 15, 'macro4': 16}
DST = {'none': 0, 'pitch': 1, 'level': 2, 'pan': 3, 'cut1': 4, 'reso1': 5, 'cut2': 6, 'reso2': 7, 'drive': 8, 'wtpos': 9, 'wtwarp': 10, 'grpos': 11, 'grsize': 12,
       'grdens': 13, 'adbright': 14, 'admorph': 15, 'adpeak': 16, 'fm': 17, 'pulse': 18, 'osc2': 19, 'sub': 20, 'noise': 21, 'wtmixb': 27, 'wtposb': 28}
