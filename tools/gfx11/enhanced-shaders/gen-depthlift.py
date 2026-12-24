#!/usr/bin/env python3
"""Writes Code/BF2/Geom/EnhancedDepthLift.inl: which parts of the original houses lie so close on another part that the two flicker (z-fighting), and which triangles others cover.
Input: two files of the study of all static meshes. They hold names of meshes and numbers, no game data:
  z-fighting-offsets-checked.json   materials that lie on another material
  z-fighting-triangles.json         single triangles: covered ones, and ones that lie on others of the same material
Usage: python gen-depthlift.py <z-fighting-offsets-checked.json> <z-fighting-triangles.json>"""
import json, os, sys

STEPS = 4       # one layer in the study: the fewest steps of a 24-bit depth buffer without a wrong pixel
ALL = 65535     # a run over a whole material


def tens(metres):       # rounded down, so the limit is never passed; under 10 m the shift is far below 1 mm in any case
    return max(1, min(15, int(metres // 10)))


def layers(steps):
    n, rest = divmod(steps, STEPS)
    assert rest == 0 and 1 <= n <= 7, steps
    return n


def name(path):
    return path.rsplit('/', 1)[1].rsplit('.', 1)[0].lower()


whole, single = {}, {}
for m in json.load(open(sys.argv[1], encoding='utf-8'))['materials']:
    key, value = (name(m['mesh']), m['geom'], m['lod'], m['material']), (layers(-m['offset_steps']), tens(m['use_to_m']))
    old = whole.get(key, value)             # the same name in two archives: the lower limit counts
    assert old[0] == value[0], key
    whole[key] = (value[0], min(old[1], value[1]))
for m in json.load(open(sys.argv[2], encoding='utf-8'))['meshes']:
    for part in m['lists']:
        key = (name(m['mesh']), part['geom'], part['lod'], part['material'])
        value = {t: (0, 0) for t in part['skip']}
        for t, steps, metres in part['raise']:
            assert t not in value, key
            value[t] = (layers(steps), tens(metres))
        assert single.get(key, (part['triangles'], value)) == (part['triangles'], value), key
        single[key] = (part['triangles'], value)

runs, parts = [], []
for key in sorted(set(whole) | set(single)):
    first = len(runs)
    triangles, value = single.get(key, (0, {}))
    if key in whole:
        n, limit = whole[key]
        if not triangles:
            runs.append((0, ALL, n, limit))
        else:
            value = {t: value.get(t, (n, limit)) for t in range(triangles)}
            value = {t: v if not v[0] else (max(n, v[0]), min(limit, v[1])) for t, v in value.items()}
    for t in sorted(value):
        assert t < triangles
        if len(runs) > first and runs[-1][0] + runs[-1][1] == t and runs[-1][2:] == value[t]:
            runs[-1] = (runs[-1][0], runs[-1][1] + 1) + value[t]
        else:
            runs.append((t, 1) + value[t])
    parts.append(key + (triangles, first, len(runs) - first))
assert len(runs) < 65536
out = '// Made by tools/gfx11/enhanced-shaders/gen-depthlift.py. Do not change by hand. Included twice by EnhancedDepthLift.cpp.\n#ifdef OBF2_DEPTH_RUNS\n'
row = []
for i, r in enumerate(runs):
    row.append('{%d,%d,%d,%d},' % r)
    if len(row) == 12 or i + 1 == len(runs):
        out += ' '.join(row) + '\n'
        row = []
out += '#else       // sorted by name\n' + ''.join('{ "%s", %d, %d, %d, %d, %d, %d },\n' % p for p in parts) + '#endif\n'
here = os.path.dirname(os.path.abspath(__file__))
open(os.path.join(here, '..', '..', '..', 'Code', 'BF2', 'Geom', 'EnhancedDepthLift.inl'), 'w', newline='\n').write(out)
print(len(parts), 'materials,', len({p[0] for p in parts}), 'meshes,', len(runs), 'runs,',
      sum(r[1] for r in runs if not r[2]), 'triangles left out,', sum(r[1] for r in runs if r[2] and r[1] != ALL), 'raised')
