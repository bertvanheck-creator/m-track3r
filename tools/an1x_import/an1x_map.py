"""AN1x voices -> M-Track3r analog engine presets. Writes Source/AnalogImportData.inc.
Mapping notes (see manual of the AN1x, owner's manual pages 54-70, and the QAN1xEditor sources for the byte layout)."""
import math, re, os, sys, collections, hashlib
import an1x_parse as A

SRC = r'C:\Users\bertv\Desktop\claude\tracker-daw\Source'


def clamp(x, lo, hi):
    return max(lo, min(hi, x))


# ---- the synth's keys: (type, lo, hi) and the value a preset starts from (vaBase on top of the Instrument defaults)
ap = open(os.path.join(SRC, 'AnalogParams.h'), encoding='utf-8').read()
KEYS = {k: (t, float(lo), float(hi)) for t, k, m, lo, hi in re.findall(r'VA_([IF]) \("(\w+)", (\w+), ([-\d.]+), ([-\d.]+)', ap)}
BASE = {'pw': .5, 'oct': 0, 'semi1': 0, 'fine1': 0, 'lvl1': 1, 'semi2': 0, 'fine2': 0, 'mix2': 0, 'pw2': .5, 'o2m': 0, 'pe2': 0, 'fm': 0, 'fmenv': 0,
        'sub': 0, 'subw': 0, 'subo': 1, 'noise': 0, 'nc': 0, 'uv': 1, 'ud': 12, 'us': .5, 'ust': 0, 'flt': 0, 'cut': 6000, 'res': .2, 'fenv': 0, 'fatk': 0,
        'fdec': .3, 'fsus': 0, 'frel': .3, 'fkey': 0, 'fvel': 0, 'fdrv': 0, 'f2': 0, 'f2m': 0, 'f2o': 0, 'r2': .2, 'l1s': 0, 'l1t': 0, 'l1r': 5, 'l1d': 0,
        'lfade': 0, 'l2s': 0, 'l2t': 0, 'l2r': .5, 'l2d': 0, 'pe': 0, 'pt': .1, 'glide': 0, 'drift': .25, 'tol': .25, 'free': 0, 'chorus': 0, 'rtune': 0,
        'drive': 0, 'drvm': 0, 'avel': 1, 'ekey': 0, 'width': 1, 'tilt': 0, 'a': .004, 'd': .3, 's': .8, 'r': .2, 'wave': 2, 'wave2': 2}
assert set(BASE) == set(KEYS) - {'gain'}, (set(KEYS) - set(BASE), set(BASE) - set(KEYS))

# ---- tables
LFO_SHAPE = [0] * 5 + [1] * 5 + [2] * 3 + [5] * 2 + [4] * 2 + [3] * 2 + [6] * 2   # sine, tri, square, saw down, saw up, s/h, s/h2 -> sine tri square saw-down saw-up random smooth
FILT = {0: 0, 1: 1, 2: 2, 3: 4, 4: 3, 5: 5}   # LPF24 LPF18 LPF12 BPF HPF12 BEF -> ladder24 ladder18 LP12 BP HP notch


def lfo_hz(v):   # shown speed 1..256 (editor table: 0.0845 Hz per step up to about 9 Hz, then faster)
    return 0.08 + 0.0845 * (v - 1) if v <= 110 else 9.3 + 0.55 * (v - 110)


def eg_time(raw, lo, hi):   # 0..127 -> seconds, exponential (1.5 ms .. 6 s)
    return clamp(0.0015 * math.exp(raw / 127.0 * math.log(4000.0)), lo, hi)


def cut_hz(raw):
    return 30.0 * (20000.0 / 30.0) ** (raw / 127.0)


def wave_of(w, edge, sync):
    if sync:
        base = [2, 3, 2, 3, 1][w] if w < 5 else 2   # saw, pulse, inner 1..3 (guesses)
    else:
        base = [2, 3, 2, 2][w] if w < 4 else 2   # saw, pulse, saw2, mix
    if edge < 20:
        return 0, base   # a sine
    if edge < 56:
        return 1, base   # rounded: a triangle
    return base, base


def hpf_hz(raw):   # the AN1x high-pass cutoff 0..127 -> 20 Hz .. 6 kHz (the manual gives no frequencies: a guess, kept gentle)
    return 20.0 * 300.0 ** (raw / 127.0)


def map_patch(p, relax=0):
    # relax > 0: a second pass for presets the engine rendered (almost) silent: 1 = no high-pass, 2 = also a floor under the cutoff, 3 = also plain mixing (no sync / ring / FM), 4 = also a low-pass in place of a band-pass / high-pass / notch
    c, flags = p['common'], []
    layer = c['Layer']
    si = 1 if c['SceneSel'] == 2 else 0
    s = p['scene'][si]
    k = dict(BASE)
    v1, v2, ring, nz = s['MixVCO1'] / 127.0, s['MixVCO2'] / 127.0, s['MixRing'] / 127.0, s['MixNoise'] / 127.0
    algo = s['FMAlgo']
    sync = algo != 0 and (abs(s['SyncPitch']) >= 1 or (s['SyncSrc'] in (1, 2) and abs(s['SyncDepth']) >= 4)) and v1 >= 0.5 * v2 and v1 >= 0.05   # (a sync master nobody mixes in is not a sync sound)
    w1, b1 = wave_of(s['VCO1Wave'], s['VCO1Edge'], algo != 0)
    pw1 = clamp(s['VCO1PW'] / 127.0, 0.05, 0.95)
    p1, p2 = s['VCO1Pitch'], s['VCO2Pitch']
    octv = int(clamp(round(p1 / 12.0), -3, 3))
    k['oct'] = octv
    k['semi1'] = int(clamp(p1 - 12 * octv, -24, 24))
    k['fine1'] = s['VCO1Fine']
    k['wave'] = w1
    k['pw'] = pw1 if w1 == 3 else 0.5
    pe_d, pe_dec, pe_sw = s['PEGDepth'], s['PEGDecay'], s['PEGSwitch']
    sync_sweep = False

    if sync:
        k['o2m'] = 2
        k['wave2'] = w1
        k['pw2'] = pw1 if w1 == 3 else 0.5
        k['semi2'] = clamp(p1 + s['SyncPitch'], -24, 24)
        k['fine2'] = s['VCO1Fine']
        k['lvl1'] = round(0.12 * v1, 3)
        k['mix2'] = v1
        if s['SyncSrc'] in (1, 2) and abs(s['SyncDepth']) >= 4:
            k['pe2'] = clamp(s['SyncDepth'] / 63.0 * 24.0, -48, 48)
            if s['SyncSrc'] == 1:
                k['pt'] = clamp(0.01 * math.exp(abs(pe_dec) / 63.0 * math.log(150)), 0.01, 1.5) if pe_dec != 0 else 0.2
            else:
                k['pt'] = eg_time(s['FEGD'], 0.02, 1.5)
            sync_sweep = True
        flags.append('sync')
    else:
        w2, b2 = wave_of(s['VCO2Wave'], s['VCO2Edge'], False)
        k['wave2'] = w2
        k['pw2'] = clamp(s['VCO2PW'] / 127.0, 0.05, 0.95) if w2 == 3 else 0.5
        k['semi2'] = clamp(p2, -24, 24)
        k['fine2'] = s['VCO2Fine']
        k['lvl1'] = v1
        k['mix2'] = v2
        if ring >= 0.5 * max(v1, v2, 0.001) and ring > 0.1:
            # our ring mode is oscillator 1 faded into oscillator 1 x oscillator 2 (mix 2 = the ring part), all at the level of oscillator 1
            k['o2m'] = 1
            k['lvl1'] = max(v1, ring)
            k['mix2'] = clamp(ring / (ring + v1), 0.0, 1.0)
            flags.append('ring')
        if abs(s['FMDepth']) >= 3 and s['FMSrc2'] == 0:
            amt = clamp(abs(s['FMDepth']) / 63.0, 0, 1)
            if s['FMSrc1'] == 2:
                k['fm'] = 0.05
                k['fmenv'] = clamp(amt * 0.9, -1, 1)
            else:
                k['fm'] = round(amt * 0.5, 3)
            flags.append('fm')
    k['noise'] = nz

    # ---- unison
    if layer in (1, 3, 5):
        k['uv'] = 3 if s['PolyMode'] in (1, 2) else 2
        k['ud'] = clamp(c['Detune'] * 0.35, 3, 60)
        k['us'] = 0.6

    # ---- pitch envelope (positive decay: the note starts PEG depth semitones away and falls to its pitch)
    if pe_dec > 0 and abs(pe_d) >= 1:
        depth = clamp(pe_d, -48, 48)
        t = clamp(0.01 * math.exp(pe_dec / 63.0 * math.log(150)), 0.01, 1.5)
        if not sync_sweep:
            k['pt'] = t
        if pe_sw == 2 or sync:
            k['pe'] = depth
        elif pe_sw == 0:   # osc 1 only: cancel on oscillator 2
            k['pe'] = depth
            k['pe2'] = clamp(-depth, -48, 48)
        else:   # osc 2 only
            k['pe2'] = depth

    # ---- filter
    k['flt'] = FILT[s['FType']]
    cut = cut_hz(s['FCut'])
    # the envelope depth is in cutoff steps (127 steps = the whole cutoff range of ~9.4 octaves); our depth knob reaches six octaves, so a deeper sweep raises the starting cutoff to keep the peak
    rise = clamp(s['FEGDepth'] / 127.0 * 8.0, -8, 8)
    if rise > 6:
        cut = cut * 2.0 ** (rise - 6)
    k['cut'] = cut
    k['res'] = clamp(s['FRes'] / 105.0, 0, 1)
    k['fenv'] = clamp(rise / 6.0, -1, 1)
    k['fatk'] = eg_time(s['FEGA'], 0, 4) if s['FEGA'] > 2 else 0
    k['fdec'] = eg_time(s['FEGD'], 0.005, 6)
    k['fsus'] = s['FEGS'] / 127.0
    k['frel'] = eg_time(s['FEGR'], 0.005, 6)
    kt = s['FKey'] - 32   # shown value (-32..63 in the data)
    k['fkey'] = clamp(kt / 64.0, 0, 1.5)
    k['fvel'] = clamp(s['FVel'] / 63.0, -1, 1)
    if relax >= 2:
        k['cut'] = cut = max(cut, 1500.0)
        if k['fenv'] < 0:
            k['fenv'] *= 0.3
    if relax >= 4:
        k['flt'] = 0 if k['flt'] in (3, 4, 5) else k['flt']   # a band-pass / high-pass / notch main filter becomes the plain low-pass
    if relax >= 3:
        k['res'] = min(k['res'], 0.5)
        k['o2m'] = 0
        k['fm'] = k['fmenv'] = 0
        k['lvl1'] = max(k['lvl1'], 0.5)
    if s['HPF'] >= 8 and relax < 1:
        hz = hpf_hz(s['HPF'])
        k['f2'] = 2
        k['f2m'] = 0
        k['r2'] = 0.0
        # our filter 2 follows filter 1 (it is an offset from it), the AN1x high-pass stays where it is: aim at the middle of the sweep and stay clearly below the low-pass
        mid = cut * 2.0 ** (clamp(rise, -6, 6) / 2.0)
        k['f2o'] = clamp(math.log2(hz / mid), -4, -1.2)

    # ---- amplifier
    k['a'] = eg_time(s['AEGA'], 0, 4) if s['AEGA'] > 2 else 0.001
    k['d'] = eg_time(s['AEGD'], 0.001, 6)
    k['s'] = s['AEGS'] / 127.0
    k['r'] = eg_time(s['AEGR'], 0.002, 6)
    k['avel'] = clamp(0.4 + s['AVel'] / 63.0 * 0.6, 0, 1)
    k['drive'] = clamp(s['Feedback'] / 127.0 * 0.55, 0, 1)

    # ---- LFOs: LFO 1 gets the strongest of vibrato / wah / tremolo, LFO 2 the pulse width (LFO 1 or 2 as source) or the second one
    l1hz = clamp(lfo_hz(s['LFO1Speed']), 0.05, 30)
    l1shape = LFO_SHAPE[clamp(s['LFO1Wave'], 0, 20)]
    l2hz = clamp(lfo_hz(s['LFO2Speed']), 0.01, 30)
    pitchD = max(abs(s['VCO1PitchMod']), abs(s['VCO2PitchMod'])) / 127.0
    cand = []
    if pitchD > 0.02:
        cand.append((pitchD * 4.0, 0, clamp(pitchD * 4.0, 0, 1)))   # (weight, our target, depth)
    if abs(s['FMod']) / 63.0 > 0.06:
        cand.append((abs(s['FMod']) / 63.0, 1, clamp(abs(s['FMod']) / 63.0, 0, 1)))
    if abs(s['AMod']) / 63.0 > 0.06:
        cand.append((abs(s['AMod']) / 63.0 * 0.8, 2, clamp(abs(s['AMod']) / 63.0, 0, 1)))
    cand.sort(reverse=True)
    pw_mod = None
    for pwd, pws, wv in ((s['VCO1PWMDepth'], s['VCO1PWMSrc'], k['wave']), (s['VCO2PWMDepth'], s['VCO2PWMSrc'], k['wave2'])):
        if abs(pwd) >= 6 and pws in (3, 4, 5, 6) and wv == 3 and (pw_mod is None or abs(pwd) > abs(pw_mod[0])):
            pw_mod = (pwd, pws)
    if cand:
        _, t, d = cand[0]
        k['l1t'], k['l1d'], k['l1r'], k['l1s'] = t, d, l1hz, l1shape
        k['lfade'] = clamp((s['LFODelay'] / 127.0) ** 2 * 5.0, 0, 5) if s['LFODelay'] > 6 else 0
    if pw_mod is not None:
        pwd, pws = pw_mod
        k['l2t'], k['l2d'] = 0, clamp(abs(pwd) / 63.0 * 1.2, 0, 1)
        if pws == 3:
            k['l2r'], k['l2s'] = l1hz, l1shape
        else:
            k['l2r'], k['l2s'] = clamp(l2hz * (1.1 if pws == 6 else 1.0), 0.01, 30), 1
    elif len(cand) > 1:
        _, t, d = cand[1]
        k['l2t'] = {0: 1, 1: 2, 2: 3}[t]
        k['l2d'], k['l2r'], k['l2s'] = d, l1hz, l1shape

    # ---- portamento
    if c['Porta'] and s['PortaTime'] > 0:
        k['glide'] = clamp(0.004 + (s['PortaTime'] / 127.0) ** 2 * 0.4, 0, 1)

    # ---- the vari effect: chorus-like effects -> chorus, distortion-like -> drive
    fx = c['FxType']
    wet = clamp((s['VariFxDW'] - 1) / 126.0, 0, 1)
    if fx in (0, 1, 2, 3) and wet > 0.05:
        k['chorus'] = round(clamp(wet * 0.85, 0, 1), 3)
    elif fx == 4 and wet > 0.05:
        k['chorus'] = round(clamp(wet * 0.4, 0, 1), 3)
    elif fx in (11, 12, 13) and wet > 0.05:
        k['drive'] = clamp(k['drive'] + wet * 0.5, 0, 1)
        k['drvm'] = {11: 1, 12: 0, 13: 3}[fx]
    if max(v1, v2, ring, nz) < 0.02:
        flags.append('silent')   # nothing is mixed in: the patch makes no sound by itself (it waits for a controller)
    if layer in (2, 3):
        flags.append('dual-scene')
    if layer in (4, 5):
        flags.append('split')
    return k, flags


def fmt(key, v):
    t, lo, hi = KEYS[key]
    v = clamp(float(v), lo, hi)
    if t == 'I':
        return str(int(round(v)))
    if key == 'cut':
        return str(int(round(v)))
    s = '%.3f' % v
    s = s.rstrip('0').rstrip('.')
    if s.startswith('0.'):
        s = s[1:]
    elif s.startswith('-0.'):
        s = '-' + s[2:]
    return s if s not in ('', '-0') else '0'


def params_string(k):
    parts = []
    for key in KEYS:
        if key == 'gain':
            continue
        t, lo, hi = KEYS[key]
        v = clamp(float(k[key]), lo, hi)
        b = BASE[key]
        if t == 'I':
            if int(round(v)) == int(round(b)):
                continue
        elif abs(v - b) < (0.5 if key == 'cut' else 0.0008):
            continue
        parts.append('%s=%s' % (key, fmt(key, v)))
    return ' '.join(parts)


BANK_ORDER = ['wc_olo_garb_an1x_A-F.syx', 'wc_olo_garb_an1x_G-N.syx', 'wc_olo_garb_an1x_O-S.syx', 'wc_olo_garb_an1x_T-Z.syx', 'wc_olo_garb_an1x_Q_1-64.syx',
              'wc_olo_garb_an1x_Q_65-128.syx', 'wc_olo_garb_an1x_Arps_and_Seqs.syx', 'wc_olo_garb_an1x_20041209.syx', 'wc_olo_garb_an1x_20060420.syx',
              'wc_olo_garb_an1x_20060504.syx', 'wc_olo_garb_an1x_20060827.syx', 'wc_olo_garb_an1x_Pre_reissue.syx', 'wc_olo_garb_an1x_backup_20120812.syx', 'wcog_an1x_04_b.syx']
BANK_NAME = {'wc_olo_garb_an1x_A-F.syx': 'WCOG A-F', 'wc_olo_garb_an1x_G-N.syx': 'WCOG G-N', 'wc_olo_garb_an1x_O-S.syx': 'WCOG O-S', 'wc_olo_garb_an1x_T-Z.syx': 'WCOG T-Z',
             'wc_olo_garb_an1x_Q_1-64.syx': 'WCOG Q 1-128', 'wc_olo_garb_an1x_Q_65-128.syx': 'WCOG Q 1-128', 'wc_olo_garb_an1x_Arps_and_Seqs.syx': 'WCOG Arps Seqs',
             'wc_olo_garb_an1x_20041209.syx': 'WCOG 2004-12', 'wc_olo_garb_an1x_20060420.syx': 'WCOG 2006-04', 'wc_olo_garb_an1x_20060504.syx': 'WCOG 2006-05',
             'wc_olo_garb_an1x_20060827.syx': 'WCOG 2006-08', 'wc_olo_garb_an1x_Pre_reissue.syx': 'WCOG Pre-reissue', 'wc_olo_garb_an1x_backup_20120812.syx': 'WCOG 2012 backup',
             'wcog_an1x_04_b.syx': 'WCOG 04 b'}


def clean_name(n, bank_short, slot):
    n = re.sub(r'[^\x20-\x7e]', '', n).strip()
    n = re.sub(r'\s+', ' ', n)
    n = n.replace('"', "'").replace('\\', '/')
    if n == '' or n == 'Q' or n.lower().startswith('init'):
        return None
    return n[:22]


RELAX_FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'relax.json')
NAMES_FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'names.json')


def main():
    import json
    relax = json.load(open(RELAX_FILE)) if os.path.exists(RELAX_FILE) else {}
    names_map = {}
    banks = A.all_banks()
    fac = set(re.findall(r'\{ \d+, "([^"]+)"', open(os.path.join(SRC, 'AnalogPresetData.inc'), encoding='utf-8').read()))
    used = {n.lower() for n in fac}
    seen = set()
    out = collections.OrderedDict()
    stats = collections.Counter()
    for fn in BANK_ORDER:
        for slot, p, ok in banks[fn]:
            nm = clean_name(p['name'], BANK_NAME[fn], slot)
            if nm is None:
                stats['skipped init / unnamed'] += 1
                continue
            k, flags = map_patch(p, relax.get('%s|%d' % (fn, slot), 0))
            if 'silent' in flags:
                stats['silent (all mixer levels 0)'] += 1
                continue
            ps = params_string(k)
            h = hashlib.md5(params_string(map_patch(p, 0)[0]).encode()).hexdigest()   # two patches that map to the same sound are one preset, whatever the repair did to either
            if h in seen:
                stats['duplicate sound'] += 1
                continue
            seen.add(h)
            base, i = nm, 2
            while nm.lower() in used:
                nm = '%s %d' % (base[:20], i)
                i += 1
            used.add(nm.lower())
            for f in flags:
                stats[f] += 1
            names_map[nm] = '%s|%d' % (fn, slot)
            out.setdefault(BANK_NAME[fn], []).append((nm, ps))
    # small banks are merged
    final = collections.OrderedDict()
    other = []
    for b, lst in out.items():
        if len(lst) < 8:
            other += lst
        else:
            final[b] = lst
    if other:
        final['WCOG Other'] = other
    names = list(final)
    n_total = sum(len(v) for v in final.values())
    lines = ['// Generated by the AN1x importer script from the WCOG AN1x voice banks (.syx): %d presets in %d banks, duplicates removed.' % (n_total, len(final)),
             '// Every preset is a list of "key=value" pairs on top of the plain analog voice (vaBase), like the factory presets; the loudness comes from AnalogImportGains.inc.',
             '#pragma once', '',
             'inline const char* const kVaImportBanks[] = { ' + ', '.join('"%s"' % n for n in names) + ' };',
             'constexpr int kVaNumImported = %d;' % n_total,
             'inline const VaPresetDef kVaImportDefs[kVaNumImported] = {']
    for bi, (b, lst) in enumerate(final.items()):
        for nm, ps in lst:
            lines.append('    { %d, "%s", "%s" },' % (10 + bi, nm, ps))
    lines.append('};')
    open(os.path.join(SRC, 'AnalogImportData.inc'), 'w', encoding='utf-8', newline='\n').write('\n'.join(lines) + '\n')
    json.dump(names_map, open(NAMES_FILE, 'w'))
    print('presets', n_total, 'banks', {b: len(v) for b, v in final.items()})
    print(dict(stats))


if __name__ == '__main__':
    main()
