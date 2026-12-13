"""Reads Yamaha AN1x bulk dumps (.syx) into patches. Layout (from the open-source QAN1xEditor): one message per voice,
F0 43 0n 5C cnt cnt 11 vv 00 <1942 data bytes> cs F7; data = common 1640 + scene1 116 + scene2 116 + sequencer 70."""
import glob, os, collections

SYSDIR = r'Z:\UserProfile\Downloads\an1x\WCOG_an1x_banks'

SCENE = ['PolyMode', 'PitchUp', 'PitchDown', 'PEGDecay', 'PEGDepth', 'PEGSwitch', 'PortaMode', 'PortaTime', 'LFOReset', 'LFO1Wave',
         'LFO1Speed', None, 'LFODelay', 'LFO2Speed', None, 'FMAlgo', 'SyncPitch', 'SyncDepth', 'SyncSrc', 'SyncModSw', 'FMDepth',
         'FMSrc1', 'FMSrc2', 'VCO1Wave', 'VCO1Pitch', 'VCO1Fine', 'VCO1Edge', 'VCO1PW', 'VCO1PWMDepth', 'VCO1PWMSrc', 'VCO1PitchMod', None,
         'VCO2Wave', 'VCO2Pitch', 'VCO2Fine', 'VCO2Edge', 'VCO2PW', 'VCO2PWMDepth', 'VCO2PWMSrc', 'VCO2PitchMod', None,
         'MixVCO1', 'MixVCO2', 'MixRing', 'MixNoise', 'FEGA', 'FEGD', 'FEGS', 'FEGR', 'HPF', 'FType', 'FCut', 'FRes', 'FEGDepth', None,
         'FVel', 'FKey', 'FMod', 'AEGA', 'AEGD', 'AEGS', 'AEGR', 'Feedback', 'Volume', 'AVel', 'AMod', 'VariFxDW', None]
# stored value = shown value + offset  (the editor's table); two-byte parameters are MSB first
OFF = {'PEGSwitch': 1, 'SyncModSw': 1, 'PEGDepth': 64, 'PEGDecay': 64, 'SyncPitch': 64, 'SyncDepth': 64, 'FMDepth': 64, 'VCO1Pitch': 64, 'VCO2Pitch': 64,
       'VCO1Fine': 64, 'VCO2Fine': 64, 'VCO1PWMDepth': 64, 'VCO2PWMDepth': 64, 'AVel': 64, 'AMod': 64, 'FMod': 64, 'FVel': 64, 'FKey': 32,
       'FRes': 25, 'LFO1Speed': -1, 'LFO2Speed': -1, 'VCO1PitchMod': 128, 'VCO2PitchMod': 128, 'FEGDepth': 128}
TWO = {'LFO1Speed', 'LFO2Speed', 'VCO1PitchMod', 'VCO2PitchMod', 'FEGDepth'}

COMMON_FIELDS = {'Category': 10, 'SceneSel': 11, 'Layer': 12, 'LayerPan': 13, 'LayerSep': 14, 'Detune': 15, 'Tempo': 16, 'Split': 18, 'Porta': 19,
                 'FxType': 26, 'FxP1': 28, 'FxP2': 30, 'FxP3': 32, 'FxP4': 34, 'FxP5': 36, 'FxP6': 38,
                 'LowFq': 40, 'LowGain': 41, 'MidFq': 42, 'MidGain': 43, 'MidRes': 44, 'HiFq': 45, 'HiGain': 46,
                 'DlyRevConn': 47, 'DlyType': 48, 'DlyReturn': 49, 'RevType': 64, 'RevReturn': 65}
COMMON_SIZE, SCENE_SIZE, SEQ_SIZE = 1640, 116, 70
LAYERS = ['Single', 'Unison', 'Dual', 'DualUnison', 'Split', 'SplitUnison']


def parse_scene(b):
    d = {}
    for i, name in enumerate(SCENE):
        if name is None:
            continue
        raw = b[i] * 128 + b[i + 1] if name in TWO else b[i]
        d[name] = raw - OFF.get(name, 0)
    return d


def parse_patch(data):
    assert len(data) == COMMON_SIZE + 2 * SCENE_SIZE + SEQ_SIZE
    c = data[:COMMON_SIZE]
    name = bytes(c[:10]).decode('ascii', 'replace').rstrip()
    com = {k: c[v] for k, v in COMMON_FIELDS.items()}
    com['FxP1'] = c[28] * 128 + c[29]
    s1 = parse_scene(data[COMMON_SIZE:COMMON_SIZE + SCENE_SIZE])
    s2 = parse_scene(data[COMMON_SIZE + SCENE_SIZE:COMMON_SIZE + 2 * SCENE_SIZE])
    return {'name': name, 'common': com, 'scene': [s1, s2], 'raw': bytes(data)}


def read_bank(path):
    d = open(path, 'rb').read()
    out, i = [], 0
    while i < len(d):
        if d[i] == 0xF0:
            j = d.index(0xF7, i)
            m = d[i:j + 1]
            i = j + 1
            # voice bulk dumps: address 11 vv 00 and 1942 data bytes
            if len(m) == 1953 and m[6] == 0x11:
                body = m[9:-2]
                cs = (-(sum(m[4:-2]))) & 0x7F
                out.append((m[7], parse_patch(body), cs == m[-2]))
        else:
            i += 1
    return out


def all_banks():
    res = {}
    for f in sorted(glob.glob(os.path.join(SYSDIR, '*.syx'))):
        res[os.path.basename(f)] = read_bank(f)
    return res


if __name__ == '__main__':
    banks = all_banks()
    tot = 0
    stat = collections.defaultdict(collections.Counter)
    bad_cs = 0
    for fn, vs in banks.items():
        tot += len(vs)
        for num, p, ok in vs:
            if not ok:
                bad_cs += 1
            sel = p['common']['SceneSel']
            stat['Layer'][p['common']['Layer']] += 1
            stat['SceneSel'][sel] += 1
            stat['Category'][p['common']['Category']] += 1
            stat['FxType'][p['common']['FxType']] += 1
            stat['Porta'][p['common']['Porta']] += 1
            for sc in p['scene']:
                for k, v in sc.items():
                    stat[k][v] += 1
    print('voices', tot, 'bad checksums', bad_cs)
    for k, c in stat.items():
        vals = sorted(c)
        small = len(vals) <= 12
        print(k, 'min', vals[0], 'max', vals[-1], 'distinct', len(vals), dict(sorted(c.items())) if small else '')
