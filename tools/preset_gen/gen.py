"""Writes the factory preset data of the synth:
    Source/SynthKeys.inc          the key table of SynthParams.h (from pg_keys.py)
    Source/SynthPresetData.inc    the generated presets of the Classic, Wavetable, Granular, Additive and Layers engines
    Source/AnalogPresetData2.inc  the 100 further presets of the analog engine
Run:  python tools/preset_gen/gen.py        (the data is made with fixed seeds: the same run gives the same files)"""
import json
import os
import random
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
SRC = os.path.normpath(os.path.join(HERE, '..', '..', 'Source'))

import pg_analog
import pg_layers
import pg_synth
from pg_common import Namer, fmt
from pg_keys import KEYS

TARGET = 200   # factory presets per engine (the hand-made ones of SynthPresets.h count)
BOOST = os.path.join(HERE, 'boost.json')   # "engine/name": dB of make-up gain (a compressor slot at ratio 1) for the presets whose sound is too quiet for the gain knob; made by boost_update.py


# hand fixes for single generated presets that came out too quiet or too spiky: "engine/name" -> {key: value} replacing that key in the text (the random stream, and with it every other preset, stays as it is)
TWEAKS = {
    '2/Rhythmic Grit Arp': {'sustain': 0.5, 'decay': 0.4, 'filtType': 0, 'cutoff': 6000, 'fltEnv': 0, 'grShape': 0},   # (the rhythmic grains of the Grit source left only a click in the loudest tenth of a second)
}


def apply_tweak(text, tw):
    for k, v in tw.items():
        text, n = re.subn(rf'(?:(?<=^)|(?<= )){k}=\S+', f'{k}={fmt(v)}', text)
        if n == 0:
            text += f' {k}={fmt(v)}'
    return text


def load_boost():
    return json.load(open(BOOST, encoding='utf-8')) if os.path.exists(BOOST) else {}


def apply_boost(text, db):
    n = len(re.findall(r'(?:^| )fx\d=', text))
    assert n < 4, 'no free effect slot for the make-up gain'
    if isinstance(db, dict):   # {"limiter": dB}: for the spiky sounds the peak cap holds back, a look-ahead limiter (ceiling -3 dB) gives the gain and tames the peaks
        return text + f' fx{n}=8 fx{n}p0={fmt(db["limiter"])} fx{n}p1=-3 fx{n}p2=80'
    return text + f' fx{n}=6 fx{n}p0=0 fx{n}p1=1 fx{n}p2=10 fx{n}p3=100 fx{n}p4={fmt(db)}'
ENUMS = {'wave': 'I::Wave', 'wave2': 'I::Wave', 'filtType': 'I::FilterType', 'lfoTarget': 'I::LfoTarget'}


def write_keys():
    lines = ['// Made by tools/preset_gen/gen.py from pg_keys.py: the controls a synth preset text may set (name, range, setter, getter). Edit the script, not this file.']
    for name, kind, lo, hi in KEYS:
        if kind == 'f':
            body = f'i.{name} = v;'
        elif name in ENUMS:
            body = f'i.{name} = ({ENUMS[name]}) (int) std::lround (v);'
        else:
            body = f'i.{name} = (int) std::lround (v);'
        lines.append(f'{{ "{name}", {float(lo)}f, {float(hi)}f, {"true" if kind == "i" else "false"}, [] (Instrument& i, float v) {{ {body} }}, [] (const Instrument& i) {{ return (float) i.{name}; }} }},')
    open(os.path.join(SRC, 'SynthKeys.inc'), 'w', encoding='utf-8', newline='\n').write('\n'.join(lines) + '\n')


def q(s):
    assert '"' not in s and '\\' not in s, s
    return s


def main():
    write_keys()
    hand = open(os.path.join(SRC, 'SynthPresets.h'), encoding='utf-8').read()
    existing = {}
    for m in re.finditer(r'add \((\d), "([^"]+)", "([^"]+)"', hand):
        existing.setdefault(int(m.group(1)), []).append(m.group(3))
    rows = []
    for e in (0, 1, 2, 3):
        nm = Namer()
        for n in existing.get(e, []):
            nm.reserve(n)
        rows += pg_synth.make_bank(e, random.Random(1000 + e), nm, TARGET - len(existing.get(e, [])))
    nm = Namer()
    for n in existing.get(5, []):
        nm.reserve(n)
    rows += pg_layers.make_bank(random.Random(1005), nm, TARGET - len(existing.get(5, [])))
    boost = load_boost()
    rows = [(e, b, n, apply_tweak(t, TWEAKS[f'{e}/{n}']) if f'{e}/{n}' in TWEAKS else t) for e, b, n, t in rows]
    rows = [(e, b, n, apply_boost(t, boost[f'{e}/{n}']) if f'{e}/{n}' in boost else t) for e, b, n, t in rows]
    out = ['// Made by tools/preset_gen/gen.py: the generated factory presets of the Classic, Wavetable, Granular, Additive and Layers engines.',
           '// { engine, bank, name, "key=value ..." } on top of the default synth of the engine (see synApplyParams in SynthParams.h). Edit the script, not this file.']
    for e, bank, name, text in rows:
        assert len(name) <= 24, name
        out.append(f'{{ {e}, "{q(bank)}", "{q(name)}", "{q(text)}" }},')
    open(os.path.join(SRC, 'SynthPresetData.inc'), 'w', encoding='utf-8', newline='\n').write('\n'.join(out) + '\n')

    old = open(os.path.join(SRC, 'AnalogPresetData.inc'), encoding='utf-8').read()
    reserved = re.findall(r'\{ \d+, "([^"]+)"', old)
    arows = pg_analog.build(random.Random(77), reserved)
    aout = ['// Made by tools/preset_gen/gen.py (pg_analog.py): the 100 further factory presets of the analog engine, part of kVaPresetDefs. Edit the script, not this file.']
    for cat, name, text in arows:
        assert len(name) <= 24, name
        aout.append(f'    {{ {cat}, "{q(name)}", "{q(text)}" }},')
    open(os.path.join(SRC, 'AnalogPresetData2.inc'), 'w', encoding='utf-8', newline='\n').write('\n'.join(aout) + '\n')

    per = {}
    for r in rows:
        per[r[0]] = per.get(r[0], 0) + 1
    print('generated', per, 'analog', len(arows), 'total synth rows', len(rows))
    for e in (0, 1, 2, 3, 5):
        names = [r[2] for r in rows if r[0] == e] + existing.get(e, [])
        assert len({n.lower() for n in names}) == len(names), 'duplicate names in engine %d' % e
        print('engine', e, len(names), 'presets,', len({r[1] for r in rows if r[0] == e}), 'banks,', sum(1 for r in rows if r[0] == e and r[1] == 'Crazy'), 'crazy')


if __name__ == '__main__':
    main()
