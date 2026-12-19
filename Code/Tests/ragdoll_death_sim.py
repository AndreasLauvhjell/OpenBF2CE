#!/usr/bin/env python3
"""[TEMP] Offline ragdoll death testbed (Windows, MSVC x86).

Builds the real RagDoll solver with a flat ground, runs death scenarios and draws them as strips of
stick figures. No game, map or server is started.

    python ragdoll_death_sim.py --engine-build out/ragdoll --output <dir> --scripts <ragDoll script dir>

--engine-build is a configured CMake build in which RagDoll.cpp and RagDollTemplate.cpp were compiled.
Run from a Visual Studio x86 prompt (Code/Build/vsdevcmd.cmd x86).
"""
import argparse
import json
import math
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BONES = [1, 2, 4, 6, 7, 9, 15, 16, 19, 31, 32, 34, 47]
LINES = [(1, 2), (2, 4), (6, 7), (7, 9), (1, 6), (1, 15), (6, 31), (15, 31), (15, 16), (16, 19),
         (31, 32), (32, 34), (15, 47), (31, 47)]
RIGHT = {1, 2, 4, 15, 16, 19}
EXTRA = ["Code/BF2/IO/BitStream.cpp", "Code/BF2/Animation/BoneAnimation/RagDollDeath.cpp", "Code/BF2/Math/Mat4.cpp", "Code/BF2/Math/Vec3.cpp", "Code/BF2/Physics/GeomUtil.cpp",
         "Code/BF2/Game/Utility/Vars.cpp"]


def heightmap_stubs():
    """Empty bodies for the terrain interface, from its header."""
    import re
    text = (ROOT / "Code/BF2/Physics/HeightmapCluster.h").read_text()
    body = text[text.index("class IHeightmapCluster"):]
    body = re.sub(r"//[^\n]*", "", body[:body.index("\n};")])
    out = []
    for decl in re.findall(r"virtual\s+([^;{}]+?)\s*=\s*0\s*;", body, re.S):
        decl = " ".join(decl.split())
        head = decl[:decl.index("(")].rsplit(" ", 1)
        if head[1] in ("intersectRayInWorldCoords", "getWaterLevelInWorldCoords", "getHeightInWorldCoords"):
            continue
        impl = "{}" if head[0] == "void" else "{ std::abort(); }" if "&" in head[0] else "{ return 0; }"
        out.append("    %s override %s" % (decl, impl))
    return "\n".join(out) + "\n"


def build(engine_build, output, extra_sources):
    commands = json.loads((engine_build / "compile_commands.json").read_text())
    entry = next(c for c in commands if c["file"].replace("\\", "/").endswith("BoneAnimation/RagDoll.cpp")
                 and "DDEDICATED=1" in c["command"])
    words = entry["command"].split()
    compiler = entry["command"][:entry["command"].index("cl.exe") + 6]
    flags = [w for w in words if w[:2] in ("/D", "-D", "-I", "/I", "/E", "-s", "-M", "/p", "/F")
             and not w.startswith(("/Fo", "/Fd", "/FS"))]
    (output / "ragdoll_death_sim_heightmap.inc").write_text(heightmap_stubs())
    objects = []
    objdir = engine_build / "CMakeFiles/bf2_engine_objects.dir/Code/BF2/Animation/BoneAnimation"
    engine = [objdir / "RagDoll.cpp.obj", objdir / "RagDollTemplate.cpp.obj"]
    # The two engine objects are rebuilt first: a stale one gives wrong pictures without any error.
    targets = [o.relative_to(engine_build).as_posix() for o in engine]
    subprocess.run(["cmake", "--build", str(engine_build), "--target"] + targets, check=True)
    objects += engine
    for source in [ROOT / "Code/Tests/ragdoll_death_sim.cpp"] + [ROOT / s for s in EXTRA + extra_sources]:
        obj = output / (source.stem + ".obj")
        command = '%s /nologo /c /GR- %s /I"%s" /Fo"%s" "%s"' % (
            compiler, " ".join(flags), output, obj, source)
        subprocess.run(command, check=True, cwd=str(ROOT), )
        objects.append(obj)
    exe = output / "ragdoll_death_sim.exe"
    link = ["link", "/nologo", "/DEBUG", "/MAP:%s" % (output / "sim.map"), "/OPT:REF", "/FORCE:UNRESOLVED", "/OUT:%s" % exe] + [str(o) for o in objects]
    result = subprocess.run(link, capture_output=True, text=True)
    if result.returncode:
        sys.exit(result.stdout)
    (output / "link.log").write_text(result.stdout)
    return exe


def run(exe, scripts, pose, bone, direction, cause, terrain=0, speed=None, move=0, seconds=4.0,
        net=0, seed=0, yaw=0, tune="", server=False):
    """One death: a list of (time, {bone: (x, y, z)}). With net, the client's body (or the server's)."""
    power = {1: 0.6, 2: 1.0, 4: 1.7}.get(cause, cause)
    if speed is None:
        speed = 6.0 if pose == "run" else 0.0
    command = [str(exe), str(scripts), pose, str(bone)] + [str(v) for v in direction] + [
        str(v) for v in (power, terrain, speed, move, seconds, net, seed, yaw)]
    text = subprocess.check_output(command, text=True, env=dict(os.environ, SIM_TUNE=tune))
    frames = []
    for line in text.splitlines():
        v = line.split()
        if len(v) != 1 + 13 * 4:
            continue
        stamp = v[0]
        if stamp.startswith("S") != server:
            continue
        stamp = stamp.lstrip("S")
        if not stamp[0].isdigit():
            continue
        frames.append((float(stamp), {int(v[i]): tuple(map(float, v[i + 1:i + 4]))
                                      for i in range(1, len(v), 4)}))
    return frames


def draw(rows, path, top=False, times=(0.0, 0.1, 0.2, 0.33, 0.5, 0.67, 0.9, 1.2, 1.6, 2.2, 4.0)):
    """One row per scenario, a column per time: side view (z right, y up) or top view (z right, x up)."""
    from PIL import Image, ImageDraw
    cell, scale = 170, 75
    image = Image.new("RGB", (cell * len(times), cell * len(rows)), "white")
    pen = ImageDraw.Draw(image)
    for r, (label, frames) in enumerate(rows):
        for c, t in enumerate(times):
            _, p = min(frames, key=lambda f: abs(f[0] - t))
            ox = c * cell + cell / 2 - p[1][2] * scale * 0
            oy = r * cell + cell - 20

            def xy(bone):
                if top:
                    return (ox + p[bone][2] * scale, oy - 65 - p[bone][0] * scale)
                return (ox + p[bone][2] * scale, oy - p[bone][1] * scale)
            if not top:
                pen.line([(c * cell, oy), ((c + 1) * cell - 4, oy)], fill=(180, 180, 180))
            for a, b in LINES:
                colour = (200, 40, 40) if a in RIGHT and b in RIGHT else (30, 60, 160)
                pen.line([xy(a), xy(b)], fill=colour, width=3)
            x, y = xy(47)
            pen.ellipse([x - 7, y - 7, x + 7, y + 7], outline=(0, 0, 0), width=2)
            pen.text((c * cell + 4, r * cell + 4), "%.2fs" % t, fill=(0, 0, 0))
        pen.text((4, r * cell + 16), label, fill=(0, 0, 0))
        pen.line([(0, (r + 1) * cell - 1), (cell * len(times), (r + 1) * cell - 1)], fill=(120, 120, 120))
    image.save(path)


SCENARIOS = [
    # label, pose, hit bone, direction (z = the way the soldier faces), cause
    ("stand, chest from front", "stand", 15, (0, 0, -1), 2),
    ("stand, chest from behind", "stand", 31, (0, 0, 1), 2),
    ("stand, head from front", "stand", 47, (0, 0, -1), 2),
    ("run, leg, shotgun", "run", 2, (0, 0, -1), 4),
    ("crouch, chest", "crouch", 15, (0, 0, -1), 2),
    ("prone, chest", "prone", 15, (0, 0, -1), 2),
    ("run, chest", "run", 15, (0, 0, -1), 2),
    ("stand, leg from front", "stand", 2, (0, 0, -1), 2),
    ("stand, arm from side", "stand", 16, (-1, 0, 0), 4),
    ("stand, chest from side", "stand", 15, (1, 0, 0), 2),
    ("crouch, chest from behind", "crouch", 31, (0, 0, 1), 2),
    ("crouch, head from side", "crouch", 47, (1, 0, 0), 2),
    ("run, chest from front, sniper", "run", 15, (0, 0, -1), 4),
    ("run, head", "run", 47, (0, 0, -1), 2),
]


def measure(frames):
    """(highest knee or ankle above the hips after 0.6 s, its time above 0.25 m, rest time, end length).

    End length is head to the middle of the ankles: a folded or bunched body is short.
    """
    high, above, rest = 0.0, 0.0, 0.0
    previous = None
    for t, p in frames:
        hips = (p[1][1] + p[6][1]) / 2
        up = max(p[b][1] for b in (2, 4, 7, 9)) - hips
        if t > 0.6:
            high = max(high, up)
            if up > 0.25:
                above += 1 / 30
        if previous and max(math.dist(p[b], previous[b]) for b in p) > 0.02:
            rest = t
        previous = p
    end = frames[-1][1]
    feet = [(a + b) / 2 for a, b in zip(end[4], end[9])]
    return high, above, rest, math.dist(end[47], feet)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine-build", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--scripts", required=True, type=Path)
    parser.add_argument("--source", action="append", default=[])
    parser.add_argument("--name", default="deaths")
    args = parser.parse_args()
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    exe = build(args.engine_build.resolve(), output, args.source)
    rows = [(s[0], run(exe, args.scripts.resolve(), *s[1:])) for s in SCENARIOS]
    for label, frames in rows:
        print("METRIC %-28s legsUp=%.2f m for %.2f s, rest %.2f s, length %.2f m" % ((label,) + measure(frames)))
    draw(rows, output / (args.name + ".png"))
    draw(rows, output / (args.name + "_top.png"), top=True)
    print(output / (args.name + ".png"))


if __name__ == "__main__":
    main()
