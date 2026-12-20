#!/usr/bin/env python3
"""Order open arithmetic functions by dedicated-server execution frequency.

[CHOSEN, not recovered] Inspection scheduling, not runtime profiling. Direct ELF
callers are evidence; indirect dispatch is explicitly left for instruction inspection.
"""
import argparse
import csv
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[2]
HEADER = re.compile(r"^([0-9a-f]+) <(.+)>:$")
CALL = re.compile(r"\bcall[lq]?\s+(?:0x)?([0-9a-f]+)\b")
JUMP = re.compile(r"\bjmp[lq]?\s+(?:0x)?([0-9a-f]+)\b")


def callers(disassembly):
    names, incoming, tails = {}, {}, []
    owner = None
    for line in disassembly.splitlines():
        match = HEADER.match(line)
        if match:
            owner = int(match[1], 16)
            names[owner] = match[2]
        elif owner is not None:
            match = CALL.search(line)
            if match:
                incoming.setdefault(int(match[1], 16), set()).add(owner)
            else:
                match = JUMP.search(line)
                if match:
                    tails.append((owner, int(match[1], 16)))
    for source, target in tails:
        if target in names and target != source:
            incoming.setdefault(target, set()).add(source)
    return names, incoming


def frequency(symbol, ancestors):
    text = " ".join([symbol, *ancestors])
    # These names describe the engine's regular dispatch sites. A virtual method
    # with no direct call still needs inspection of its registration and slot users.
    if re.search(r"PhysicsNode::updatePhysics|ResponsePhysics::|simulateFrame", text):
        return 0, "per tick for every simulated object"
    if re.search(r"handleUpdate|updatePhysics|handleInput|updatePositional|updateRotational|handleFrameUpdate", text):
        return 1, "per tick for some objects"
    if re.search(r"handleCollision|impulseOn|handleMessage|handleEvent|setPosition|setRotation", text):
        return 2, "per event"
    return 3, "load/script/debug or indirect dispatch pending inspection"


def schedule(rows, names, incoming):
    selected = []
    completed = max((int(row.get("server_order") or 0) for row in rows
                     if row["verdict"] != "not yet compared"), default=0)
    for row in rows:
        if row["priority"] != "10" or row["verdict"] != "not yet compared":
            continue
        address = int(row["elf_address"], 16)
        direct = sorted(incoming.get(address, ()))
        seen, frontier = set(), set(direct)
        for _ in range(4):
            seen.update(frontier)
            frontier = {p for a in frontier for p in incoming.get(a, ())} - seen
        rank, label = frequency(row["function"], [names[a] for a in seen if a in names])
        row["server_frequency"] = label
        row["elf_callers"] = "; ".join(f"{a:08X} {names.get(a, '?')}" for a in direct) or "no direct caller; inspect virtual dispatch"
        selected.append((rank, -len(direct), address, row))
    for order, (_, _, _, row) in enumerate(sorted(selected, key=lambda item: item[:3]), completed+1):
        row["server_order"] = str(order)
    return sorted(selected, key=lambda item: item[:3])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", required=True, type=Path)
    parser.add_argument("--table", type=Path, default=ROOT / "docs/tracks/bf2/physics-arithmetic.csv")
    args = parser.parse_args()
    disassembly = subprocess.check_output(["objdump", "-d", "-C", "--no-show-raw-insn", str(args.binary)], text=True)
    names, incoming = callers(disassembly)
    with args.table.open(newline="") as stream:
        reader = csv.DictReader(stream)
        fields, rows = list(reader.fieldnames), list(reader)
    for name in ("server_order", "server_frequency", "elf_callers"):
        if name not in fields:
            fields.append(name)
    ordered = schedule(rows, names, incoming)
    with args.table.open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fields, lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
    for _, _, address, row in ordered:
        print(row["server_order"], f"{address:08X}", row["function"], row["server_frequency"])


if __name__ == "__main__":
    main()
