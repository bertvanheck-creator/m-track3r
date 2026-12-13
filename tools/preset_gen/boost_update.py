"""After --syn-gain-gen: raises the make-up gain (boost.json) of the presets that are too quiet for the gain knob (the report says "E/Name needs gain G").
Usage: python boost_update.py <output of --syn-gain-gen>      then run gen.py again and rebuild"""
import json
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
path = os.path.join(HERE, 'boost.json')
boost = json.load(open(path, encoding='utf-8')) if os.path.exists(path) else {}
txt = open(sys.argv[1], encoding='utf-8').read()
rep = txt.partition('\n// ')[2]
n = 0
silent = []
for m in re.finditer(r'(\d)/([^;]+?) needs gain ([\d.]+)', rep):
    key = f"{m.group(1)}/{m.group(2).strip()}"
    g = float(m.group(3))
    if g < 1:
        continue   # too loud: not something a boost fixes
    if g > 60:
        silent.append((key, g)); continue
    add = 20 * math.log10(g / 1.15)
    if isinstance(boost.get(key), dict):
        boost[key]['limiter'] = min(24.0, round(boost[key]['limiter'] + add, 1))
    else:
        boost[key] = min(24.0, round(boost.get(key, 0) + add, 1))
    n += 1
json.dump(boost, open(path, 'w', encoding='utf-8'), indent=1, sort_keys=True)
print(n, 'boosts updated,', len(boost), 'in the file;', len(silent), 'nearly silent (fix the recipe):')
for k, g in silent:
    print('   ', k, g)
