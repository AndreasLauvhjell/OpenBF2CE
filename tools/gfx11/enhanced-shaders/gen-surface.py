"""Makes openbf2_surface_client.zip from the table of materials: surface.csv (one line per texture) and a small map for each texture that holds several materials.
usage: python -I gen-surface.py <materials-textures.json> <output folder>        Reads the table only. Own data, no original game file goes into the zip."""
import json, os, struct, sys, zipfile
SIZE = 64; SURE = 0.6
rows, maps, twice, skipped = {}, {}, [], 0
data = json.load(open(sys.argv[1], encoding='utf-8'))['textures']
def is_ours(path): return path.startswith(('objects/', 'common/'))
for t in sorted(data, key=lambda t: not is_ours(t['texture'])):            # the paths of the game first: the others are left-overs of the developers with the same names
    d = t['default']; name = t['texture'].rsplit('/', 1)[-1].lower()
    if t['slot'] == 'terrain' or not d['roughness'] or d['class'] in ('none', 'leaves', 'skin', 'glass'): skipped += 1; continue      # glass and leaves have their own light
    row = (round(max(d['roughness'], 0.05), 3), round(d['metal'], 3) if d['sure'] >= SURE else 0.0)
    if name in rows:
        if rows[name] != row: twice.append('%s: %s and %s' % (name, rows[name], row))
        continue
    rows[name] = row
    areas = [a for a in t.get('areas', []) if a['sure'] >= SURE and a['roughness']]
    if any((a['roughness'], a['metal']) != row for a in areas):
        pix = [[row] * SIZE for _ in range(SIZE)]
        for a in reversed(areas):                                          # largest share first in the table, and the first hit wins: so draw it last
            l, o, r, u = [int(round(v * SIZE)) for v in a['uv']]
            for y in range(max(o, 0), min(u, SIZE)):
                for x in range(max(l, 0), min(r, SIZE)): pix[y][x] = (a['roughness'], a['metal'])
        maps[name] = pix
def dds(pix):
    """A8R8G8B8 with all mip levels: red = roughness, green = metal."""
    levels, size, body = 0, SIZE, b''
    while size:
        body += b''.join(struct.pack('4B', 0, int(p[1] * 255 + .5), int(p[0] * 255 + .5), 255) for line in pix for p in line); levels += 1; size //= 2
        if size: pix = [[tuple(sum(pix[2 * y + j][2 * x + i][k] for i in (0, 1) for j in (0, 1)) / 4 for k in (0, 1)) for x in range(size)] for y in range(size)]
    return b'DDS ' + struct.pack('<7I44x', 124, 0x2100F, SIZE, SIZE, SIZE * 4, 0, levels) + struct.pack('<2I4s5I', 32, 0x41, b'\0' * 4, 32, 0xFF0000, 0xFF00, 0xFF, 0xFF000000) + struct.pack('<5I', 0x401008, 0, 0, 0, 0) + body
out = os.path.join(sys.argv[2], 'openbf2_surface_client.zip'); os.makedirs(sys.argv[2], exist_ok=True)
text = 'name,roughness,metal,map\n' + ''.join('%s,%g,%g,%d\n' % (n, *rows[n], n in maps) for n in sorted(rows))
with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
    def put(name, content): i = zipfile.ZipInfo(name, (2026, 12, 23, 0, 0, 0)); i.compress_type = zipfile.ZIP_DEFLATED; z.writestr(i, content)      # fixed date: the same table gives the same zip
    put('surface.csv', text)
    for n in sorted(maps): b = dds(maps[n]); assert len(b) == 128 + sum(4 * (SIZE >> k) ** 2 for k in range(7)); put('surface/%s_rm.dds' % n, b)
print('%d textures, %d with a map, %d left out, %d names twice with other values (the first one counts)' % (len(rows), len(maps), skipped, len(twice)))
for t in twice[:12]: print('  ', t)
print(out, os.path.getsize(out), 'bytes')
