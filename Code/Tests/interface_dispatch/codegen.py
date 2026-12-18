#!/usr/bin/env python3
"""Inspect dedicated object code for the five interface dispatch boundaries.

Accept an engine build directory or a directory containing saved basename.cpp.o
objects. Include cold partitions and aliases, which can contain the only call.
"""
import argparse
from pathlib import Path
import re
import subprocess

BOUNDARIES = {
    "AI/AIInterface/BFKnowledge/DebugRenderer.cpp": [
        "dice::hfe::ai::DebugRenderer::drawScreenText(",
        "dice::hfe::ai::DebugRenderer::draw3dText("],
    "Game/Objects/Fx/Particle.cpp": ["dice::hfe::world::Particle::handleUpdate("],
    "Game/Objects/Projectiles/GenericProjectile.cpp": [
        "dice::hfe::world::GenericProjectile::activate(",
        "dice::hfe::world::GenericProjectile::updateTracer("],
    "Scene/Object/ObjectManager.cpp": ["dice::hfe::world::ObjectManager::addObjectToCuller("],
    "Scene/Object/WorldObjTemplPortal/PortalManager.cpp": [
        "dice::hfe::world::PortalManager::checkAddPortalCollision("],
}


def run(*args):
    return subprocess.check_output(args, text=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("objects", type=Path)
    parser.add_argument("--expect-pure", action="store_true",
                        help="require each method to contain a pure-virtual call")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    if args.output:
        args.output.mkdir(parents=True, exist_ok=True)
    failures = 0
    for relative, methods in BOUNDARIES.items():
        obj = args.objects / "CMakeFiles/bf2_engine_objects.dir/Code/BF2" / (relative + ".o")
        if not obj.exists():
            obj = args.objects / (Path(relative).name + ".o")
        table = run("objdump", "-t", str(obj))
        symbols = []
        for line in table.splitlines():
            match = re.match(r"^([0-9a-f]+)\s+\w+\s+F\s+(\S+)\s+([0-9a-f]+)\s+(\S+)$", line)
            if match:
                address, section, size, symbol = match.groups()
                symbols.append((int(address, 16), section, int(size, 16), symbol))
        names = subprocess.check_output(["c++filt"], input="\n".join(s[3] for s in symbols),
                                        text=True).splitlines()
        for method in methods:
            partitions = [(s, n) for s, n in zip(symbols, names) if n.startswith(method)]
            if not partitions:
                raise RuntimeError("missing method: " + method)
            pure = False
            saved = []
            print(method[:-1])
            for (address, section, size, _), name in partitions:
                code = run("objdump", "-drC", "-j", section,
                           "--start-address=" + hex(address),
                           "--stop-address=" + hex(address + size), str(obj))
                saved.append(name + "\n" + code)
                lines = code.splitlines()
                print(f"  {section}+0x{address:x}, size=0x{size:x}")
                for index, line in enumerate(lines):
                    if "__cxa_pure_virtual" in line:
                        pure = True
                        print("    " + lines[index - 1].strip())
                        print("    " + line.strip())
                    elif re.search(r"\b(call|jmp)\s+\*", line):
                        print("    " + line.strip())
            ok = pure == args.expect_pure
            print(f"  {'PASS' if ok else 'FAIL'} pure_virtual={pure}")
            failures += not ok
            if args.output:
                name = method.split("::")[-1][:-1]
                (args.output / (Path(relative).name + "." + name + ".s")).write_text("\n".join(saved))
    print(f"dispatch codegen: {failures} errors")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
