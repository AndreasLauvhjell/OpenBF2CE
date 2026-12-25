"""Makes the light pictures from six sides for all smoke of a mod in one step.

    python make_pictures.py <mod folder> --tool sixway.exe --out <new folder> [--make]

Without --make it only lists what it found, so look at the list first. With --make it writes to --out:
  sixway_smoke_client.zip   the light pictures, with the paths that the game uses
  mount.txt                 the line for ClientArchives.con of the mod
  preview/*.ppm             opacity, the six pictures and the smoke in the sun, for each smoke picture
The game files are only read. Pictures made from them belong in a mod, not in a public repository.

It reads the effect files (.con, .tweak) and the pictures (.dds) in the archives that ClientArchives.con and
ServerArchives.con of the mod name. A picture is taken if a sprite system that is not additive uses it, the light of the
map reaches it (LightAffectionFactor not 0) and its name fits --names.
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
import zipfile

SPRITE = re.compile(r"^\s*ObjectTemplate\.create\s+(\S+)\s+(\S+)", re.I)
ACTIVE = re.compile(r"^\s*ObjectTemplate\.(?:active|activeSafe\s+(\S+))\s+(\S+)", re.I)
VALUE = re.compile(r"^\s*ObjectTemplate\.(\w+)\s+(.+?)\s*$", re.I)
RUN = re.compile(r"^\s*run\s+(\S+)", re.I)
MOUNT = re.compile(r"^\s*fileManager\.mountArchive\s+(\S+)\s+(\S+)", re.I)


def norm(path):
    return path.strip().strip('"').replace("\\", "/").strip("/").lower()


def archives(mod):
    """The archives in the order of the mount lines: the first one that has a file wins, as in the game."""
    found = []
    game = os.path.join(mod, "..", "..")

    def read(path, depth):
        with open(path, errors="replace") as lines:
            for line in lines:
                m, more = MOUNT.match(line), RUN.match(line)
                if not m and not more:
                    continue
                name = (m or more).group(1).strip('"').replace("\\", "/")
                places = [os.path.normpath(os.path.join(root, name)) for root in (os.path.dirname(path), mod, game)]
                place = next((p for p in places if os.path.isfile(p)), None)
                if not place:
                    print("not there:", places[0])
                elif m:
                    if (place, m.group(2).strip('"')) not in found:
                        found.append((place, m.group(2).strip('"')))
                elif depth < 4:
                    read(place, depth + 1)

    for name in ("ClientArchives.con", "ServerArchives.con"):
        if os.path.isfile(os.path.join(mod, name)):
            read(os.path.join(mod, name), 0)
    return found


def systems(text):
    """The sprite systems of one effect file: name -> properties. The last grid that is set counts, as in the engine."""
    out, now = {}, None
    for line in text.splitlines():
        m = SPRITE.match(line)
        if m:
            now = out.setdefault(m.group(2).lower(), {"type": m.group(1).lower()})
            continue
        m = ACTIVE.match(line)
        if m:
            now = out.setdefault(m.group(2).lower(), {"type": (m.group(1) or "").lower()})
            continue
        m = VALUE.match(line)
        if m and now is not None:
            key, value = m.group(1).lower(), m.group(2).strip('"')
            now[key] = value
            if key == "animationframecountx" and value != "0":
                now["x"] = now["y"] = ("count", value)
            elif key == "animationframewidth":
                now["x"] = ("pixels", value)
            elif key == "animationframeheight":
                now["y"] = ("pixels", value)
            elif key == "setanimationframewidthrelative":
                now["x"] = ("part", value)
            elif key == "setanimationframeheightrelative":
                now["y"] = ("part", value)
    return out


def number(value, default=0.0):
    try:
        return float(value)
    except (TypeError, ValueError):
        return default


def frames(entry, side):
    if not entry:
        return 1
    kind, value = entry[0], number(entry[1])
    if value <= 0:
        return 1
    n = value if kind == "count" else side / value if kind == "pixels" else 1 / value
    return max(1, int(round(n)))


def main():
    ask = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ask.add_argument("mod")
    ask.add_argument("--tool", help="the built sixway program")
    ask.add_argument("--out", help="a new folder for the results")
    ask.add_argument("--make", action="store_true")
    ask.add_argument("--names", default="smoke|dust|steam|cloud|mist|rook|damp", help="words that the name of a picture must have; . = all")
    ask.add_argument("--skip", default="", help="words that leave a picture out")
    ask.add_argument("--size", type=int, default=0, help="pixels of one frame (default: as in the picture, at most 256)")
    ask.add_argument("--paths", type=int, default=384)
    ask.add_argument("--threads", type=int, default=4)
    ask.add_argument("--only", type=int, default=0, help="make only the first N, for a first look")
    given = ask.parse_args()

    pictures, texts, mounts = {}, [], archives(given.mod)
    if not mounts:
        sys.exit("no archives found: is this the folder of the mod, with ClientArchives.con?")
    for place, mount in mounts:
        with zipfile.ZipFile(place) as z:
            for info in z.infolist():
                inner = norm(info.filename)
                if inner.endswith(".dds"):
                    # the engine finds a picture with or without the mount name in front
                    for key in (norm(mount) + "/" + inner, inner):
                        pictures.setdefault(key, (place, mount, info.filename))
                elif inner.endswith((".con", ".tweak")):
                    text = z.read(info).decode("latin-1")
                    if "texturename" in text.lower():
                        texts.append((inner, text))

    wanted, other, missing = {}, set(), set()
    for inner, text in texts:
        for system in systems(text).values():
            name = norm(system.get("texturename", ""))
            if not name:
                continue
            key = name if name.endswith(".dds") else name + ".dds"
            if key not in pictures:
                missing.add(key)
                continue
            place, mount, path = pictures[key]
            if norm(path).endswith(("_6a.dds", "_6b.dds")):
                continue
            additive = system.get("particletype", "").lower().startswith("add")
            light = number(system.get("lightaffectionfactor"), 1.0)     # below 0: the value of the map
            flat = "trail" in system["type"] or "nonscreen" in system["type"] or "nsa" in system["type"]     # they do not use light pictures
            if additive or light == 0 or flat or not re.search(given.names, key, re.I) or (given.skip and re.search(given.skip, key, re.I)):
                other.add("%s (%s, light %.2g)" % (key, "additive" if additive else "trail or flat" if flat else "sorted", light))
                continue
            with zipfile.ZipFile(place) as z, z.open(path) as f:
                head = f.read(20)
            height, width = int.from_bytes(head[12:16], "little"), int.from_bytes(head[16:20], "little")
            moving = system.get("animationenable", "0").lower() not in ("0", "false")
            grid = (frames(system.get("x"), width), frames(system.get("y"), height)) if moving else (1, 1)
            row = wanted.setdefault((place, mount, path), {"size": (width, height), "grids": {}, "users": set()})
            row["grids"][grid] = row["grids"].get(grid, 0) + 1
            row["users"].add(inner)

    print("%d smoke pictures:" % len(wanted))
    todo = []
    for (place, mount, path), row in sorted(wanted.items(), key=lambda item: -len(item[1]["users"])):
        # A frame of the finest grid is a frame of the others too, or a part of one.
        grid = max(row["grids"], key=lambda g: g[0] * g[1])
        note = "" if len(row["grids"]) == 1 else "  LOOK: more than one grid: %s" % row["grids"]
        if row["size"][0] % grid[0] or row["size"][1] % grid[1]:
            note += "  LEFT OUT: the frames do not divide the picture"
        else:
            todo.append((place, mount, path, grid))
        print("  %4d effects  %5d x %-5d frames %2d x %-2d  %s : %s%s" % (len(row["users"]), *row["size"], *grid, os.path.basename(place), path, note))
    print("\n%d other particle pictures (not taken; change --names if smoke is among them):" % len(other))
    for line in sorted(other):
        print("  " + line)
    if missing:
        print("\n%d pictures that no archive has: %s" % (len(missing), ", ".join(sorted(missing)[:20])))
    if not given.make:
        return
    if not given.tool or not given.out:
        sys.exit("--make needs --tool and --out")
    todo = todo[:given.only] if given.only else todo
    mounts_used = sorted({mount for _, mount, _, _ in todo})
    if len(mounts_used) > 1:
        print("LOOK: the pictures come from more than one mount point: %s. One archive for each is written." % ", ".join(mounts_used))
    os.makedirs(os.path.join(given.out, "preview"), exist_ok=True)
    lines, failed = [], 0
    for mount in mounts_used:
        name = "sixway_smoke_client.zip" if len(mounts_used) == 1 else "sixway_smoke_%s_client.zip" % re.sub(r"\W+", "_", mount.lower())
        lines.append("fileManager.mountArchive %s %s" % (name, mount))
        with zipfile.ZipFile(os.path.join(given.out, name), "w", zipfile.ZIP_DEFLATED) as target:
            for place, _, path, grid in (t for t in todo if t[1] == mount):
                base = os.path.basename(path)[:-4]
                with tempfile.TemporaryDirectory() as room:
                    source = os.path.join(room, base + ".dds")
                    with zipfile.ZipFile(place) as z, open(source, "wb") as f:
                        f.write(z.read(path))
                    call = [os.path.abspath(given.tool), source, "-frames", str(grid[0]), str(grid[1]), "-paths", str(given.paths), "-threads", str(given.threads),
                            "-preview", os.path.join(os.path.abspath(given.out), "preview", base + ".ppm")]
                    if given.size:
                        call += ["-size", str(given.size)]
                    if subprocess.call(call):
                        failed += 1
                        continue
                    for end in ("_6a.dds", "_6b.dds"):
                        target.write(source[:-4] + end, path[:-4] + end)
    with open(os.path.join(given.out, "mount.txt"), "w") as f:
        f.write("\n".join(lines) + "\n")
    print("\n%d made, %d failed. Line for the top of ClientArchives.con:\n%s" % (len(todo) - failed, failed, "\n".join(lines)))


if __name__ == "__main__":
    main()
