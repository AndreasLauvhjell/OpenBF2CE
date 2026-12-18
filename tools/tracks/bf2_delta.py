#!/usr/bin/env python3
"""Compare server inventories and prepare reproducible source/binary samples.

[CHOSEN, not recovered] audit aid, never a status rule. --before is an earlier
ledger, --bindings-before its binding table. Every changed non-commit ledger row
is grouped by resulting evidence; reason-only binding changes are grouped by
reason. A fixed seed selects 20 rows per group (all rows for smaller groups).
The sample includes source excerpts and the original instructions, not an
automatic claim that a human inspected them. Outputs belong in --output.
"""

import argparse
import collections
import csv
import hashlib
import os
import random
import functools

import bf2_ledger as bf
import bf2_identity


def select(before, after, seed, count=20):
    groups = collections.defaultdict(list)
    fields = [k for k in bf.FIELDS if k != "commit"]
    for address, current in sorted(after.items()):
        old = before.get(address)
        if old and any(old[k] != current[k] for k in fields):
            groups[current["evidence"] or "baseline-source-update"].append((old, current))
    rng = random.Random(seed)
    return groups, {kind: rng.sample(rs, min(count, len(rs))) for kind, rs in sorted(groups.items())}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--before", required=True)
    ap.add_argument("--bindings-before", required=True)
    ap.add_argument("--binary", required=True)
    ap.add_argument("--ledger", default=bf.LEDGER)
    ap.add_argument("--bindings", default=bf.BINDINGS)
    ap.add_argument("--seed", type=int, default=20261128)
    ap.add_argument("--output", required=True)
    ap.add_argument("--cache", default=os.path.join(bf.REPO, "out/ledger-round2"))
    args = ap.parse_args()
    before, after = bf.read_ledger(args.before), bf.read_ledger(args.ledger)
    groups, sampled = select(before, after, args.seed)
    os.makedirs(args.output, exist_ok=True)
    with open(args.bindings, newline="") as f:
        bindings = {(r["namespace"], int(r["class"])): r for r in csv.DictReader(f)}
    with open(args.bindings_before, newline="") as f:
        old_bindings = {(r["namespace"], int(r["class"])): r for r in csv.DictReader(f)}
    elf, _ = bf.evidence.load_binary(args.binary, args.cache)
    wanted = {int(r["address"], 16) for rs in sampled.values() for _, r in rs}
    symbols = {s["addr"]: s for s in elf.syms if "F" in s["flags"]}
    listings, current = {}, None
    cache = os.path.join(args.cache, hashlib.sha256(elf.data).hexdigest() + ".disassembly")
    with open(cache) as f:
        for line in f:
            m = bf.evidence.gc.LABEL_RE.match(line.strip())
            if m:
                addr = int(m[1], 16)
                current = listings.setdefault(addr, []) if addr in wanted else None
            elif current is not None:
                current.append(line.rstrip())
    with open(os.path.join(args.output, "samples.csv"), "w", newline="") as f:
        writer = csv.writer(f, lineterminator="\n")
        writer.writerow(["rule", "seed", "before_status", "before_evidence"] + bf.FIELDS)
        for kind, rs in sorted(sampled.items()):
            for old, r in rs:
                writer.writerow([kind, args.seed, old["status"], old["evidence"]] + [r[k] for k in bf.FIELDS])
    with open(os.path.join(args.output, "source-binary.txt"), "w") as f:
        base = functools.lru_cache(maxsize=None)(bf.parse_source)
        parser = functools.lru_cache(maxsize=None)(lambda rel: bf.bf2_open.branch_parser(rel, base))
        for kind, rs in sorted(sampled.items()):
            f.write("\nRULE %s: %d changed; sample %d; seed %d\n" % (kind, len(groups[kind]), len(rs), args.seed))
            for old, r in rs:
                address = int(r["address"], 16)
                key = bf.evidence.console_key(symbols[address]["mangled"])
                binding = bindings.get(key)
                f.write("\n%s %s: %s/%s -> %s/%s\n" % (r["address"], r["symbol"], old["status"], old["evidence"], r["status"], r["evidence"]))
                if binding:
                    f.write(repr(binding) + "\n")
                    with open(os.path.join(bf.REPO, binding["file"]), errors="replace") as source:
                        lines = source.readlines()
                    line = int(binding["line"])
                    f.write("source %s:%d\n%s" % (binding["file"], line, "".join(lines[max(0, line - 2):line + 4])))
                elif r["file"]:
                    for d in parser(r["file"])[0]:
                        if d["comps"][-1] == bf.bl.parse_demangled(r["symbol"].split(" | ")[0])["comps"][-1] or address in bf2_identity.citations(d["comment"]):
                            f.write("source %s:%d %s(%s) %s\n%s\n" % (r["file"], d["line"], d["qual"], d["params"], d["comment"], d["body"]))
                f.write("disassembly\n" + "\n".join(listings.get(address, [])) + "\n")
        for key, r in sorted(bindings.items()):
            if r["open_reason"] != old_bindings.get(key, {}).get("open_reason") and r["open_reason"]:
                f.write("\nBINDING REASON %s %s\n%s\n" % (key, r["console_name"], r["open_reason"]))
    for kind, rs in sorted(groups.items()):
        transitions = collections.Counter((old["status"], new["status"]) for old, new in rs)
        print(kind, len(rs), dict(transitions), "sample", len(sampled[kind]))


if __name__ == "__main__":
    main()
