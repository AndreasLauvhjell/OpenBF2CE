#!/usr/bin/env python3
"""Collects the finished light files of one level into Levels/<level>/client_dx12.zip ("2026 realistic", docs/bf2ce/dx12-enhanced.md).

    python pack-level-light.py LEVEL OUT SOURCE [SOURCE ...]

LEVEL   name of the level folder, for example mashtuur_city
OUT     the zip, or a level folder: then OUT/client_dx12.zip is written
SOURCE  a light file, <level>.heat.txt, a folder (searched with its subfolders), or a zip that holds light files, for example an older openbf2-objectlight-<level>_client.zip

Files of other levels and all other files are left out. When two sources have the same file with other content, the script stops and names both: old and new light do not fit
together. It also stops when the files were made for different suns, and when a page of the wall light is missing. A file that is not there is only named: each is optional."""
import argparse
import hashlib
import math
import os
import re
import struct
import sys
import zipfile

# ending: folder in the zip (it is mounted at Objects), first bytes
KINDS = {
    ".sunground": ("sunshade", b"SUNGRD01"),
    ".sunshade": ("sunshade", b"SUNSHD01"),
    ".bounce": ("bounce", b"BOUNCE01"),
    ".bounce2": ("bounce", b"BOUNCE02"),
    ".bounce3": ("bounce", b"BOUNCE03"),
    ".groundlight": ("bounce", b"GROUND01"),
    ".mirrors": ("mirrors", b"MIRROR01"),
    ".objmaps.csv": ("lightmaps-new", None),
    ".objbreak": ("lightmaps-new", (b"OBJBRK02", b"OBJBRK03")),
    ".heat.txt": ("heat", None),            # text: temperature, materials
    ".moon.txt": ("moon", None),            # text: how the moon of a night level is
}
SUN_AT = {".sunground": 28, ".sunshade": 36, ".bounce": 64, ".bounce2": 64, ".bounce3": 64, ".mirrors": 64}         # byte of the direction to the sun, three floats
STEP = 1 << 20          # bytes read at a time: a ground map of 0.125 m has 268 MB


def place(level, name):
    """Path in the zip for a file name, None = not a light file of this level."""
    name = os.path.basename(name.replace("\\", "/")).lower()
    if not name.startswith(level):
        return None
    ending = name[len(level):]
    if re.fullmatch(r"_objlight(old)?-\d+\.dds", ending):
        return "lightmaps-new/" + name
    return f"{KINDS[ending][0]}/{name}" if ending in KINDS else None


class Source:
    """One file on the disk or in a zip."""
    def __init__(self, path, inside=None):
        self.path, self.inside = path, inside

    def __str__(self):
        return self.path + (f" ({self.inside})" if self.inside else "")

    def parts(self):
        with (zipfile.ZipFile(self.path).open(self.inside) if self.inside else open(self.path, "rb")) as stream:
            while part := stream.read(STEP):
                yield part

    def digest(self):
        total = hashlib.sha256()
        for part in self.parts():
            total.update(part)
        return total.hexdigest()


def files(level, sources):
    for source in sources:
        if os.path.isdir(source):
            for folder, _, names in sorted(os.walk(source)):
                yield from ((place(level, n), Source(os.path.join(folder, n))) for n in sorted(names))
        elif zipfile.is_zipfile(source):
            yield from ((place(level, n), Source(source, n)) for n in zipfile.ZipFile(source).namelist())
        elif os.path.isfile(source):
            yield place(level, source), Source(source)
        else:
            sys.exit(f"{source}: not found")


def main():
    arguments = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    arguments.add_argument("level")
    arguments.add_argument("out")
    arguments.add_argument("source", nargs="+")
    given = arguments.parse_args()
    level = given.level.lower()
    out = os.path.join(given.out, "client_dx12.zip") if os.path.isdir(given.out) else given.out
    if os.path.basename(out).lower() == "client.zip":
        sys.exit("client.zip belongs to the original level: servers compare it")

    found = {}
    for name, source in files(level, given.source):
        if name is None:
            continue
        if name in found and found[name].digest() != source.digest():
            sys.exit(f"{name} is there twice with different content:\n  {found[name]}\n  {source}")
        found.setdefault(name, source)
    if not found:
        sys.exit(f"no light files of {level} in the sources")

    suns, table = {}, None
    for name, source in found.items():
        ending = name.split("/")[1][len(level):]
        if ending == ".objmaps.csv":
            table = b"".join(source.parts()).decode("utf-8", "replace")
        if ending not in KINDS:
            continue
        head = next(source.parts(), b"")
        mark = KINDS[ending][1]
        if mark and not head.startswith(mark):
            sys.exit(f"{source}: starts with {head[:8]!r}, not with {mark!r}")
        if ending in SUN_AT:
            sun = struct.unpack_from("<3f", head, SUN_AT[ending])
            if any(sun):        # 0/0/0 = a night level, it has no sun
                suns[name] = sun
    first = next(iter(suns), None)
    for name, sun in suns.items():
        cosine = sum(a * b for a, b in zip(sun, suns[first])) / (math.hypot(*sun) * math.hypot(*suns[first]))
        if cosine < math.cos(math.radians(1.0)):
            sys.exit(f"{name} and {first} were made for different suns: {sun} and {suns[first]}")
    pages = {name for name in found if name.endswith(".dds")}
    if table:
        lines = [line.split(",") for line in table.splitlines() if line]
        column = lines[0].index("new_page")
        for page in sorted({int(line[column]) for line in lines[1:]}):
            if f"lightmaps-new/{level}_objlight-{page}.dds" not in pages:
                sys.exit(f"page {page} of the wall light is missing: the game would keep all original light maps of the level")
        old = {name for name in pages if "_objlightold-" in name}
        if old and len(old) * 2 != len(pages):
            print(f"note: {len(old)} pages with the original lamps for {len(pages) - len(old)} new ones: the game leaves them out, tracedLamps works only when the level loads")
    elif pages:
        sys.exit(f"there are pages of the wall light, but no {level}.objmaps.csv")

    with zipfile.ZipFile(out + ".part", "w", zipfile.ZIP_DEFLATED, compresslevel=6) as pack:
        for name in sorted(found):
            entry = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0))        # always the same date: the same files give the same zip
            entry.compress_type = zipfile.ZIP_DEFLATED
            with pack.open(entry, "w") as stream:
                for part in found[name].parts():
                    stream.write(part)
            print(f"{pack.getinfo(name).compress_size / 1e6:8.1f} MB  {name}  from {found[name]}")
    os.replace(out + ".part", out)
    for ending, (folder, _) in KINDS.items():
        if f"{folder}/{level}{ending}" not in found:
            print(f"   not there  {folder}/{level}{ending}")
    print(f"{os.path.getsize(out) / 1e6:8.1f} MB  {out}")


if __name__ == "__main__":
    main()
