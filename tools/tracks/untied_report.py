#!/usr/bin/env python3
"""[CHOSEN, not recovered] Inspect untied runs; private output may contain literals.

Read only the explicitly supplied PE and primary Ghidra exports. Import references,
literal references and console initializer membership describe a region, never
establish an individual function identity or a library classification.
--image overrides BF2_RETAIL_GAME_DIR/BF2.exe; one of them is required.
"""
import argparse
import collections
import csv
import json
from pathlib import Path
import re

import client_bodies as bodies
from pe_evidence import PE
from input_paths import require_input


def inspect(rows, pe, instructions, bindings=(), count=10):
    runs = bodies.untied_runs(rows)[:count]
    owners = {int(r["address"], 16): n for n, rs in enumerate(runs) for r in rs}
    strings = [collections.Counter() for _ in runs]
    imports = [collections.Counter() for _ in runs]
    calls = [collections.Counter() for _ in runs]
    thunks = {}
    # Import-jump thunks are exact instruction evidence, not function names.
    with instructions.open(newline="") as f:
        for r in csv.DictReader(f, delimiter="\t"):
            if r["function"] and r["address"] == r["function"] and r["mnemonic"] == "JMP":
                m = re.fullmatch(r"dword ptr \[(0x[0-9a-fA-F]+)\]", r["operands"])
                if m and int(m[1], 16) in pe.imports:
                    thunks[int(r["function"], 16)] = pe.imports[int(m[1], 16)]
    with instructions.open(newline="") as f:
        for r in csv.DictReader(f, delimiter="\t"):
            if not r["function"] or int(r["function"], 16) not in owners:
                continue
            n = owners[int(r["function"], 16)]
            for raw in re.findall(r"0x[0-9a-fA-F]+", r["operands"]):
                a = int(raw, 16)
                if a in pe.imports:
                    imports[n][pe.imports[a]] += 1
                elif r["mnemonic"] in ("CALL", "JMP") and a in thunks:
                    imports[n][thunks[a]] += 1
                if r["mnemonic"] == "CALL":
                    calls[n][raw.upper().replace("0X", "0x")] += 1
                if pe.section(a) not in (".rdata", ".data"):
                    continue
                value = pe.cstr(a, 512)
                if value and len(value) >= 4 and all(c in "\t\n\r" or 32 <= ord(c) < 127 for c in value):
                    strings[n][value] += 1
    result = []
    for n, rs in enumerate(runs):
        init = [r for r in bindings if r["image"] == "BF2.exe" and int(r["initializer"], 16) in owners
                and owners[int(r["initializer"], 16)] == n]
        hooks = [(r, a) for r in bindings if r["image"] == "BF2.exe"
                 for a in [r["constructor"], *r["slots"].split(";")]
                 if a and int(a, 16) in owners and owners[int(a, 16)] == n]
        result.append(dict(first=rs[0]["address"], last=rs[-1]["address"],
                           functions=len(rs), bytes=sum(int(r["size"]) for r in rs),
                           kinds=dict(sorted(collections.Counter(r.get("kind", "") for r in rs).items())),
                           imports=sorted(imports[n].items(), key=lambda x: (-x[1], x[0])),
                           calls=sorted(calls[n].items(), key=lambda x: (-x[1], x[0]))[:30],
                           strings=sorted(strings[n].items(), key=lambda x: (-x[1], x[0])),
                           console_initializers=len(init), console_names=sorted(r["console_name"] for r in init),
                           console_hook_functions=len({a for _, a in hooks}),
                           hook_owners=sorted({r["console_name"] for r, _ in hooks})))
    return result


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[2])
    p.add_argument("--image", type=Path, help="client PE; defaults to $BF2_RETAIL_GAME_DIR/BF2.exe")
    p.add_argument("--export", type=Path, default=Path("out/name-map/exports/BF2exe"))
    p.add_argument("--output", type=Path, default=Path("out/name-map/untied-runs.json"))
    a = p.parse_args()
    require_input(p, a, "--image", "BF2_RETAIL_GAME_DIR", "BF2.exe")
    def read(path):
        with path.open(newline="") as f:
            return list(csv.DictReader(f))
    rows = read(a.root / "docs/tracks/client/bodies.csv")
    ledger = {r["address"]: r for r in read(a.root / "docs/tracks/client/ledger.csv")}
    rows = [{**ledger[r["address"]], **r} for r in rows]
    bindings = read(a.root / "out/name-map/console-bindings-raw.csv")
    report = inspect(rows, PE(a.image), a.export / "console-instructions.tsv", bindings)
    a.output.parent.mkdir(parents=True, exist_ok=True)
    a.output.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n")


if __name__ == "__main__":
    main()
