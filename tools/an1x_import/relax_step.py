import json, re, os
d = os.path.dirname(os.path.abspath(__file__))
t = open(os.path.join(os.environ['TEMP'], 'import_gains.inc'), encoding='utf-8').read()
rep = t.split('\n// ')[-1]
names = json.load(open(os.path.join(d, 'names.json')))
rf = os.path.join(d, 'relax.json')
relax = json.load(open(rf)) if os.path.exists(rf) else {}
n = 0
for m in re.finditer(r'([^;]+?) needs gain ([\d.]+)', rep):
    nm = m.group(1).strip()
    if nm in names:
        relax[names[nm]] = min(4, relax.get(names[nm], 0) + 1)
        n += 1
json.dump(relax, open(rf, 'w'))
print('bumped', n, 'presets; levels', {l: sum(1 for v in relax.values() if v == l) for l in (1, 2, 3, 4)})
