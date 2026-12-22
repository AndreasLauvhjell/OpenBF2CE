"""Draws a weapon mesh as a side view and a front view (PNG) with a centimetre grid, the gun origin and
optional foot / hinge points, so the bipod legs can be found by eye.

  python -I tools/bipod-geometry/bipodview.py <mod folder> <weapon folder name> <out folder>
        [--geometry N] [--foot FORWARD DOWN] [--leg HEIGHT]

Geometry 1 is the third person mesh, 0 the first person one (the weapon's origin is the same).
Needs Pillow. Parts get different colours (the part number is printed in the legend)."""
import argparse
import importlib.util
import os
import struct
import sys

here = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location('bipodgeo', os.path.join(here, 'bipodgeo.py'))
geo = importlib.util.module_from_spec(spec)
spec.loader.exec_module(geo)

PALETTE = [(120, 120, 120), (200, 80, 60), (60, 140, 200), (90, 170, 90), (200, 160, 40), (150, 90, 190),
           (60, 180, 170), (190, 100, 140), (140, 110, 60), (90, 90, 170)]


def part_triangles(data, geometry):
    """[(part, (p0, p1, p2))] of the first LOD of one geometry of a .bundledmesh."""
    reader = geo.Reader(data)
    header = [reader.get('I') for _ in range(5)]
    reader.skip(1)
    geometries = reader.get('I')
    lods = [reader.get('I') for _ in range(geometries)]
    attributes = [reader.get('HHBBBB') for _ in range(reader.get('I'))]
    offsets = {(usage, index): offset for flag, offset, _, _, usage, index in attributes if flag != 255}
    reader.skip(4)
    stride, count = reader.get('I'), reader.get('I')
    vertices = reader.at
    reader.skip(stride * count)
    index_count = reader.get('I')
    indices = reader.at
    reader.skip(2 * index_count)
    reader.skip(4)
    version = header[1]
    for g in range(geometries):
        for _ in range(lods[g]):
            reader.skip(24 + (12 if version <= 6 else 0))
            reader.skip(4)
    triangles = []
    for g in range(geometries):
        for lod in range(lods[g]):
            for _ in range(reader.get('I')):
                reader.skip(4)
                reader.string()
                reader.string()
                for _ in range(reader.get('I')):
                    reader.string()
                vertex_start, index_start, index_num, _ = [reader.get('I') for _ in range(4)]
                reader.skip(8)
                if version == 11:
                    reader.skip(24)
                if g != geometry or lod != 0:
                    continue
                idx = struct.unpack_from('<%dH' % index_num, data, indices + 2 * index_start)
                for t in range(0, index_num - 2, 3):
                    pts, part = [], 0
                    for i in idx[t:t + 3]:
                        base = vertices + stride * (vertex_start + i)
                        part = data[base + offsets[(2, 0)]]
                        pts.append(struct.unpack_from('<3f', data, base + offsets[(0, 0)]))
                    triangles.append((part, tuple(pts)))
    return triangles


def draw(triangles, axis_h, axis_depth, title, out, foot=None, leg=None, scale=900):
    from PIL import Image, ImageDraw
    xs = [p[axis_h] for _, t in triangles for p in t] + [0.0]
    ys = [p[1] for _, t in triangles for p in t] + [0.0]
    lo_h, hi_h, lo_v, hi_v = min(xs) - 0.1, max(xs) + 0.1, min(ys) - 0.1, max(ys) + 0.1
    width, height = int((hi_h - lo_h) * scale), int((hi_v - lo_v) * scale)
    img = Image.new('RGB', (width, height + 40), (250, 250, 250))
    d = ImageDraw.Draw(img)
    px = lambda h: (h - lo_h) * scale
    py = lambda v: height - (v - lo_v) * scale
    step = 0.01
    k = int(lo_h / step) - 1
    while k * step < hi_h:
        h = k * step
        d.line([(px(h), 0), (px(h), height)], fill=(150, 150, 150) if k % 10 == 0 else (225, 225, 225), width=1)
        if k % 10 == 0:
            d.text((px(h) + 2, height + 2), '%d' % round(h * 100), fill=(0, 0, 0))
        k += 1
    k = int(lo_v / step) - 1
    while k * step < hi_v:
        v = k * step
        d.line([(0, py(v)), (width, py(v))], fill=(150, 150, 150) if k % 10 == 0 else (225, 225, 225), width=1)
        if k % 10 == 0:
            d.text((2, py(v) + 2), '%d' % round(v * 100), fill=(0, 0, 0))
        k += 1
    for part, tri in sorted(triangles, key=lambda t: sum(p[axis_depth] for p in t[1])):
        d.polygon([(px(p[axis_h]), py(p[1])) for p in tri], fill=PALETTE[part % len(PALETTE)],
                  outline=(40, 40, 40))
    # gun origin
    d.ellipse([px(0) - 6, py(0) - 6, px(0) + 6, py(0) + 6], outline=(0, 0, 0), width=3)
    if foot:
        horizontal = foot[0] if axis_h == 2 else 0.0
        fy = -foot[1]
        d.ellipse([px(horizontal) - 7, py(fy) - 7, px(horizontal) + 7, py(fy) + 7], fill=(255, 0, 0))
        if leg:
            d.ellipse([px(horizontal) - 7, py(fy + leg) - 7, px(horizontal) + 7, py(fy + leg) + 7],
                      fill=(0, 0, 255))
    parts = sorted({p for p, _ in triangles})
    d.text((8, 6), '%s  (cm; origin = black ring; red = foot, blue = hinge; parts: %s)'
           % (title, ' '.join('%d' % p for p in parts)), fill=(0, 0, 0))
    for n, p in enumerate(parts):
        d.rectangle([8 + n * 28, 24, 30 + n * 28, 38], fill=PALETTE[p % len(PALETTE)])
        d.text((12 + n * 28, 25), '%d' % p, fill=(255, 255, 255))
    img.save(out)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('source')
    parser.add_argument('weapon')
    parser.add_argument('out')
    parser.add_argument('--geometry', type=int, default=1)
    parser.add_argument('--foot', nargs=2, type=float, metavar=('FORWARD', 'DOWN'))
    parser.add_argument('--leg', type=float)
    args = parser.parse_args()
    source = geo.Source(args.source)
    folder = 'weapons/handheld/' + args.weapon.lower()
    mesh = next((n for n in source.names if n.startswith(folder + '/meshes/')
                 and n.endswith('.bundledmesh')), None)
    if not mesh:
        sys.exit('no mesh for ' + args.weapon)
    triangles = part_triangles(source.read(mesh), args.geometry)
    os.makedirs(args.out, exist_ok=True)
    tag = '%s_g%d' % (args.weapon.lower(), args.geometry)
    draw(triangles, 2, 0, args.weapon + ' side (forward ->)', os.path.join(args.out, tag + '_side.png'),
         args.foot, args.leg)
    draw(triangles, 0, 2, args.weapon + ' front (right ->)', os.path.join(args.out, tag + '_front.png'),
         args.foot, args.leg)
    print('wrote', tag)


if __name__ == '__main__':
    main()
