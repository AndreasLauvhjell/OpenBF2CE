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


def part_points(data, part):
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
    wanted = 1 if geometries > 1 else 0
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
                    if data[base + offsets[(2, 0)]] == part:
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
    return (part, (mean(feet, 2), mean(feet, 1)), (mean(top, 2), mean(top, 1)), width)


def first_person_legs(source, names1, folder, part):
    """True when the leg part is open in the last frame of the first-person zoom pose, False when it
    is folded (the same rotation as the other parts), None when there is no such animation."""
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


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('source', help="mod folder (with Objects_client.zip), the zip, or an "
                                       "unpacked copy of it")
    parser.add_argument('--tweaks', help='a server archive with the weapon .tweak files: also '
                                         'prints the pivotDistance / pivotHeight lines found there')
    parser.add_argument('--all', action='store_true', help='also list parts that are no bipod')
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
                                                  'gunFootDown', 'leg', 'width', '1p legs',
                                                  'pivotDistance/Height (tweak)'))
    for folder in folders:
        try:
            found = measure(source, names, folder)
        except (ValueError, KeyError, IndexError, struct.error) as error:
            print('%-22s FAILED %s' % (folder.split('/')[2], error))
            continue
        if not found:
            continue
        part, (foot_z, foot_y), (_, top_y), width = found
        leg = top_y - foot_y
        verdict = 'no'
        if foot_z > 0.1 and leg >= 0.1:
            verdict = 'bipod' if leg >= 0.2 else 'check'
        if verdict == 'no' and not args.all:
            continue
        opened = first_person_legs(source, names1, folder, part)
        pivot = pivots.get(folder.split('/')[2])
        print('%-22s %-7s %15.2f %15.2f %6.2f %6.2f %8s %s'
              % (folder.split('/')[2], verdict, foot_z, -foot_y, leg, width,
                 {None: '?', True: 'open', False: 'folded'}[opened],
                 '%s / %s' % pivot if pivot else '-'))


if __name__ == '__main__':
    main()
