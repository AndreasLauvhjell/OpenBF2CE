#!/usr/bin/env python3
"""Writes Code/BF2/Geom/EnhancedDepthLift.inl: which parts of the original houses lie so close on another part that the two flicker (z-fighting).
Input: z-fighting-offsets.json of the study of all static meshes. It holds names of meshes and numbers, no game data.
Usage: python gen-depthlift.py <z-fighting-offsets.json>"""
import json, os, sys

STEPS = 4       # one layer in the study: the fewest steps of a 24-bit depth buffer without a wrong pixel
rows = {}
for m in json.load(open(sys.argv[1], encoding='utf-8'))['materials']:
    name = m['mesh'].rsplit('/', 1)[1].rsplit('.', 1)[0].lower()
    layers, rest = divmod(-m['offset_steps'], STEPS)
    assert rest == 0 and 1 <= layers <= 3, m
    key = (name, m['geom'], m['lod'], m['material'])
    assert rows.get(key, layers) == layers, key         # the same mesh in two archives must say the same
    rows[key] = layers
out = '// Made by tools/gfx11/enhanced-shaders/gen-depthlift.py from z-fighting-offsets.json. Do not change by hand. Sorted by name.\n'
out += ''.join('{ "%s", %d, %d, %d, %d },\n' % (key + (rows[key],)) for key in sorted(rows))
here = os.path.dirname(os.path.abspath(__file__))
open(os.path.join(here, '..', '..', '..', 'Code', 'BF2', 'Geom', 'EnhancedDepthLift.inl'), 'w', newline='\n').write(out)
print(len(rows), 'materials,', len({key[0] for key in rows}), 'meshes')
