#!/usr/bin/env python3
"""Prints the bipod foot and pintle of every handheld weapon, from the third-person model.

The leg part is the weapon mesh part that the standDeploy animation turns the most. The foot is the
lowest vertices of that part, the pintle its topmost ones. Weapon coordinates: y up, z forward,
metres. See README.md beside this file. Needs only Python 3."""
import argparse
import os
import struct
import sys
import zipfile


class Source:
    """Case-insensitive files of a mod folder's Objects_client.zip, or of an unpacked copy of it."""

    def __init__(self, path):
        zip_path = path
        if os.path.isdir(path):
            zip_path = next((os.path.join(path, n) for n in os.listdir(path)
                             if n.lower() == 'objects_client.zip'), None)
        if zip_path and os.path.isfile(zip_path):
            self.zip = zipfile.ZipFile(zip_path)
            self.names = {n.lower(): n for n in self.zip.namelist()}
        else:
            self.zip = None
            self.names = {}
            for folder, _, files in os.walk(path):
                for name in files:
                    full = os.path.join(folder, name)
                    self.names[os.path.relpath(full, path).replace(os.sep, '/').lower()] = full

    def read(self, name):
        real = self.names[name.lower()]
        if self.zip:
            return self.zip.read(real)
        with open(real, 'rb') as handle:
            return handle.read()


class Reader:
    def __init__(self, data):
        self.data = data
        self.at = 0

    def get(self, form):
        values = struct.unpack_from('<' + form, self.data, self.at)
        self.at += struct.calcsize('<' + form)
        return values[0] if len(values) == 1 else values

    def skip(self, count):
        self.at += count

    def string(self):
        self.skip(self.get('I'))


def bone_names(data):
    """Bone names of a .ske, in bone id order."""
    reader = Reader(data)
    reader.skip(4)
    names = []
    for _ in range(reader.get('I')):
        length = reader.get('H')
        names.append(data[reader.at:reader.at + length].rstrip(b'\0').decode('latin1'))
        reader.skip(length + 2 + 28)        # name, parent, rotation, position
    return names


def rotations(data):
    """{bone id: (first rotation, last rotation)} of a .baf."""
    reader = Reader(data)
    if reader.get('i') != 4:
        raise ValueError('not a version 4 .baf')
    ids = [reader.get('H') for _ in range(reader.get('H'))]
    frames = reader.get('i')
    reader.skip(1)                          # translation precision
    result = {}
    for bone in ids:
        reader.skip(2)
        channels = []
        for channel in range(7):
            count = reader.get('H')
            words = struct.unpack_from('<%dh' % count, data, reader.at)
            reader.skip(2 * count)
            if channel > 3:
                continue                    # translation
            values, i = [], 0
            while i < len(words) and len(values) < frames:
                header = words[i] & 0xFFFF
                run, size = header & 0x7F, header >> 8
                if header & 0x80:           # one value for the whole run
                    values += [words[i + 1]] * run
                else:
                    values += words[i + 1:i + 1 + run]
                i += size
            channels.append(values)
        result[bone] = ([c[0] / 32767.0 for c in channels], [c[-1] / 32767.0 for c in channels])
    return result


def part_points(data, part, geometry=None):
    """Vertex positions of one part of a .bundledmesh, third-person geometry, first LOD."""
    reader = Reader(data)
    header = [reader.get('I') for _ in range(5)]
    reader.skip(1)
    geometries = reader.get('I')
    lods = [reader.get('I') for _ in range(geometries)]
    attributes = [reader.get('HHBBBB') for _ in range(reader.get('I'))]
    offsets = {(usage, index): offset for flag, offset, _, _, usage, index in attributes
               if flag != 255}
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
    wanted = geometry if geometry is not None else (1 if geometries > 1 else 0)
    points = set()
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
                if g != wanted or lod != 0:
                    continue
                for i in struct.unpack_from('<%dH' % index_num, data, indices + 2 * index_start):
                    base = vertices + stride * (vertex_start + i)
                    if part is None or data[base + offsets[(2, 0)]] == part:
                        points.add(struct.unpack_from('<3f', data, base + offsets[(0, 0)]))
    return points


def mean(points, axis):
    return sum(p[axis] for p in points) / len(points)


def measure(source, names, folder):
    """(part, foot, pintle, width) of one weapon folder, or None without a moving part."""
    anim = next((n for n in source.names if n.startswith(folder + '/animations/3p/')
                 and n.endswith('standdeploy.baf')), None)
    mesh = next((n for n in source.names if n.startswith(folder + '/meshes/')
                 and n.endswith('.bundledmesh')), None)
    if not anim or not mesh:
        return None
    turns = {}
    for bone, (first, last) in rotations(source.read(anim)).items():
        name = names[bone]
        if name.startswith('mesh'):
            turns[int(name[4:]) - 1] = 1.0 - abs(sum(a * b for a, b in zip(first, last)))
    if not turns:
        return None
    part = max(turns, key=turns.get)
    if turns[part] < 0.05:
        return None
    points = part_points(source.read(mesh), part)
    if not points:
        return None
    low, high = min(p[1] for p in points), max(p[1] for p in points)
    feet = [p for p in points if p[1] < low + 0.01]
    top = [p for p in points if p[1] > high - 0.015]
    width = max(p[0] for p in feet) - min(p[0] for p in feet)
    legs = sorted(p for p, t in turns.items() if t >= 0.5 * turns[part] and t >= 0.05)
    return (part, (mean(feet, 2), mean(feet, 1)), (mean(top, 2), mean(top, 1)), width, legs)


def first_person_legs(source, names1, folder, part):
    """True when the leg part is turned away from the rest pose in the last frame of the first-person
    zoom animation, False when it has the rotation of the other parts (rest: the mesh is modelled
    with the legs down), None when there is no such animation."""
    anim = next((n for n in source.names if n.startswith(folder + '/animations/1p/')
                 and n.endswith('zoom_stand.baf')), None)
    if not anim:
        return None
    last = {names1[b]: rot[1] for b, rot in rotations(source.read(anim)).items()}
    leg = last.get('mesh%d' % (part + 1))
    others = [v for k, v in last.items() if k.startswith('mesh') and k != 'mesh%d' % (part + 1)]
    if leg is None or not others:
        return None
    return abs(sum(a * b for a, b in zip(leg, others[0]))) < 0.999


def last_pose(source, names1, animation):
    """{bone name: (rotation, translation)} of the last frame of a version 4 first-person .baf."""
    data = source.read(animation)
    reader = Reader(data)
    reader.get('i')
    ids = [reader.get('H') for _ in range(reader.get('H'))]
    frames = reader.get('i')
    precision = reader.get('B')
    result = {}
    for bone in ids:
        reader.skip(2)
        last = []
        for _ in range(7):
            count = reader.get('H')
            words = struct.unpack_from('<%dh' % count, data, reader.at)
            reader.skip(2 * count)
            values, i = [], 0
            while i < len(words) and len(values) < frames:
                header = words[i] & 0xFFFF
                run, size = header & 0x7F, header >> 8
                values += [words[i + 1]] * run if header & 0x80 else words[i + 1:i + 1 + run]
                i += size
            last.append(values[-1])
        result[names1[bone]] = ([c / 32767.0 for c in last[:4]],
                                [c / float(1 << precision) for c in last[4:]])
    return result


def rotate(q, v):
    x, y, z, w = q
    tx, ty, tz = 2 * (y * v[2] - z * v[1]), 2 * (z * v[0] - x * v[2]), 2 * (x * v[1] - y * v[0])
    return (v[0] + w * tx + y * tz - z * ty, v[1] + w * ty + z * tx - x * tz,
            v[2] + w * tz + x * ty - y * tx)


def gun_in_camera(pose):
    """Position and rotation of the first-person gun root (the mesh bone) in camera space."""
    camera, torus, mesh = pose['Camerabone'], pose['torus'], pose['mesh1']
    shift = rotate(torus[0], mesh[1])
    origin = tuple(torus[1][i] + shift[i] for i in range(3))
    # the rotation of torus and mesh bones cancel (they are inverse): the gun keeps the camera axes
    return tuple(origin[i] - camera[1][i] for i in range(3))


def pivot_of(source, names1, folder, foot, estimated):
    """(pivotDistance, pivotHeight) of a foot (z forward, y up in gun space), or None."""
    anim = next((n for n in source.names if n.startswith(folder + '/animations/1p/')
                 and n.endswith('zoom_stand.baf')), None)
    if not anim:
        return None
    try:
        gun = gun_in_camera(last_pose(source, names1, anim))
    except (KeyError, ValueError, struct.error):
        return None
    return (gun[2] + foot[0], gun[1] + foot[1], gun[2], gun[1])


def estimate_foot(source, folder):
    """(forward, up) of the lowest vertices ahead of the receiver, for a weapon whose legs do not
    move in the third-person animations. An estimate: the legs may be folded along the barrel."""
    mesh = next((n for n in source.names if n.startswith(folder + '/meshes/')
                 and n.endswith('.bundledmesh')), None)
    if not mesh:
        return None
    data = source.read(mesh)
    points = [p for p in part_points(data, None, 1) if p[2] > 0.1]
    if not points:
        return None
    low = min(p[1] for p in points)
    feet = [p for p in points if p[1] < low + 0.01]
    foot = (mean(feet, 2), mean(feet, 1))
    # When the legs are a part of their own (standing down in the mesh), the hinge is the top of that
    # part's vertices beside the foot. Parts shared with the receiver (part 0) give no hinge.
    top = foot[1] + 0.2
    for part in range(1, 16):
        beside = [q for q in part_points(data, part, 1) if abs(q[2] - foot[0]) < 0.04]
        if any(q[1] < low + 0.01 for q in beside):
            top = max(q[1] for q in beside)
            break
    return foot + (top,)


def tweak_pivots(path):
    """{weapon folder name: (pivotDistance, pivotHeight)} from the weapon .tweak files of a zip."""
    found = {}
    with zipfile.ZipFile(path) as archive:
        for name in archive.namelist():
            if not name.lower().endswith('.tweak'):
                continue
            distance = height = None
            for line in archive.read(name).decode('latin1').splitlines():
                parts = line.split()
                if len(parts) == 2 and parts[0] == 'ObjectTemplate.bipod.pivotDistance':
                    distance = parts[1]
                elif len(parts) == 2 and parts[0] == 'ObjectTemplate.bipod.pivotHeight':
                    height = parts[1]
            if distance is not None:
                found[name.split('/')[-1][:-6].lower()] = (distance, height)
    return found


def write_lines(path, archive, collected):
    """The measured lines of every bipod weapon, ready to paste, as markdown."""
    inside = {}
    if archive:
        with zipfile.ZipFile(archive) as z:
            for name in z.namelist():
                parts = name.split('/')
                if name.endswith('.tweak') and len(parts) > 3 and parts[1].lower() == 'handheld':
                    inside[parts[2].lower()] = name
    out = ['# Bipod tweak lines (measured with tools/bipod-geometry/bipodgeo.py)', '',
           'Add each block inside the weapon\'s `.tweak` (server archive%s) after a game build that knows',
           '`gunCamForward`, `gunCamUp`, `legHeight`, `legPart`, `legPart2` (an unknown property can stop the',
           'weapon from loading). `pivotDistance` / `pivotHeight` are already in the archive; they are listed',
           'to compare.', '']
    out[2] = out[2] % (' `%s`' % os.path.basename(archive) if archive else '')
    for weapon, verdict, measured, leg, legs in collected:
        out.append('## %s (%s)' % (weapon, verdict))
        if weapon.lower() in inside:
            out.append('File in the archive: `%s`' % inside[weapon.lower()])
        out.append('')
        out.append('```')
        out.append('ObjectTemplate.bipod.pivotDistance %.2f' % measured[0])
        out.append('ObjectTemplate.bipod.pivotHeight %.2f' % measured[1])
        out.append('ObjectTemplate.bipod.gunCamForward %.3f' % measured[2])
        out.append('ObjectTemplate.bipod.gunCamUp %.3f' % measured[3])
        out.append('ObjectTemplate.bipod.legHeight %.3f' % leg)
        for number, leg_part in zip(('legPart', 'legPart2'), legs):
            out.append('ObjectTemplate.bipod.%s %d' % (number, leg_part))
        out.append('```')
        out.append('')
    with open(path, 'w', encoding='utf-8', newline='\n') as handle:
        handle.write('\n'.join(out))


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('source', help="mod folder (with Objects_client.zip), the zip, or an "
                                       "unpacked copy of it")
    parser.add_argument('--tweaks', help='a server archive with the weapon .tweak files: also '
                                         'prints the pivotDistance / pivotHeight lines found there')
    parser.add_argument('--estimate', action='store_true',
                        help='also estimate the foot of weapons whose legs do not move')
    parser.add_argument('--all', action='store_true', help='also list parts that are no bipod')
    parser.add_argument('--lines', help='write the measured tweak lines of the bipod weapons as a '
                        'markdown file (with --tweaks: with the .tweak path inside that archive)')
    args = parser.parse_args()
    source = Source(args.source)
    skeleton = 'soldiers/common/animations/3p_setup.ske'
    if skeleton not in source.names:
        sys.exit('%s not found in %s' % (skeleton, args.source))
    names = bone_names(source.read(skeleton))
    names1 = bone_names(source.read('soldiers/common/animations/1p_setup.ske'))
    pivots = tweak_pivots(args.tweaks) if args.tweaks else {}
    folders = sorted({'/'.join(n.split('/')[:3]) for n in source.names
                      if n.startswith('weapons/handheld/') and n.count('/') > 3})
    print('%-22s %-7s %15s %15s %6s %6s %8s %s' % ('weapon', 'verdict', 'gunFootForward',
                                                  'gunFootDown', 'leg', 'width', '1p leg',
                                                  'pivotDistance/Height (tweak)'))
    collected = []
    for folder in folders:
        try:
            found = measure(source, names, folder)
        except (ValueError, KeyError, IndexError, struct.error) as error:
            print('%-22s FAILED %s' % (folder.split('/')[2], error))
            continue
        estimated = False
        if found and args.estimate and found[3] == found[3] and (found[2][1] - found[1][1]) < 0.2 \
                and (not pivots or folder.split('/')[2] in pivots):
            # Short legs (below 0.2 m): the part the animation moves may be no bipod. The lowest legs
            # in the mesh are tried instead.
            alt = estimate_foot(source, folder)
            if alt and alt[2] - alt[1] >= 0.2:
                found = None
        if not found:
            if not args.estimate or (pivots and folder.split('/')[2] not in pivots):
                continue
            foot = estimate_foot(source, folder)
            if not foot:
                continue
            found, estimated = (-1, (foot[0], foot[1]), (foot[0], foot[2]), 0.0), True
        part, (foot_z, foot_y), (top_z, top_y), width = found[:4]
        legs = found[4] if len(found) > 4 else []
        leg = top_y - foot_y
        verdict = 'estim' if estimated else 'no'
        if not estimated and foot_z > 0.1 and leg >= 0.1:
            verdict = 'bipod' if leg >= 0.2 else 'check'
        if verdict == 'no' and not args.all:
            continue
        opened = None if estimated else first_person_legs(source, names1, folder, part)
        measured = pivot_of(source, names1, folder, (foot_z, foot_y), estimated)
        pivot = pivots.get(folder.split('/')[2])
        print('%-22s %-7s %15.2f %15.2f %6.2f %6.2f %8s %s'
              % (folder.split('/')[2], verdict, foot_z, -foot_y, leg, width,
                 {None: '?', True: 'rotated', False: 'rest'}[opened],
                 '%s / %s' % pivot if pivot else '-'))
        if measured:
            print('%-22s   -> ObjectTemplate.bipod.pivotDistance %.2f  ObjectTemplate.bipod.pivotHeight %.2f%s'
                  % ('', measured[0], measured[1], '  (estimated)' if estimated else ''))
            print('%-22s   -> ObjectTemplate.bipod.gunCamForward %.3f  ObjectTemplate.bipod.gunCamUp %.3f'
                  % ('', measured[2], measured[3]))
            if not estimated:
                print('%-22s   -> hinge (top of the legs) forward %.3f  down %.3f  leg height %.3f'
                      % ('', top_z, -top_y, leg))
                print('%-22s   -> ObjectTemplate.bipod.legHeight %.3f' % ('', leg))
            for number, leg_part in zip(('legPart', 'legPart2'), legs[:2]):
                print('%-22s   -> ObjectTemplate.bipod.%s %d' % ('', number, leg_part))
            if not estimated:
                collected.append((folder.split('/')[2], verdict, measured, leg, legs[:2]))
    if args.lines:
        write_lines(args.lines, args.tweaks, collected)


if __name__ == '__main__':
    main()
