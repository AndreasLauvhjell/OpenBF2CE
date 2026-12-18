#!/usr/bin/env python3
"""Write fixed-seed review samples and source/disassembly excerpts under out/.

This prepares a manual classification audit, not an automated correctness verdict.
The default populations are 60 todo, 60 ordinary done, 40 console-name, 20 console-binding and
20 generated rows. No game is executed and no ledger is modified.
"""

import argparse
import csv
import functools
import os
import random

import bf2_ledger as bf


def select(rows, seed):
    rng = random.Random(seed)
    populations = [("todo", 60, lambda r: r["status"] == "todo"),
                   ("ordinary-done", 60, lambda r: r["status"] == "done" and not r["evidence"]),
                   ("console-name", 40, lambda r: r["status"] == "done" and r["evidence"] == "console-name"),
                   ("console-binding", 20, lambda r: r["status"] == "done" and r["evidence"] == "console-binding"),
                   ("generated", 20, lambda r: r["status"] == "generated")]
    return [(kind, r) for kind, count, predicate in populations for r in
            rng.sample(sorted((r for r in rows if predicate(r)), key=lambda r: r["address"]), count)]


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--binary", required=True)
    ap.add_argument("--seed", type=int, default=20261128)
    ap.add_argument("--output", default=os.path.join(bf.REPO, "out/ledger-round3/audit"))
    ap.add_argument("--ledger", default=bf.LEDGER)
    ap.add_argument("--bindings", default=bf.BINDINGS)
    ap.add_argument("--cache", default=os.path.join(bf.REPO, "out/ledger-round2"))
    ap.add_argument("--gaps-from", help="also sample 40 no-invocation and 15 handwritten candidates from this earlier binding table")
    args = ap.parse_args()
    os.makedirs(args.output, exist_ok=True)
    sampled = select(list(bf.read_ledger(args.ledger).values()), args.seed)
    _, symbols = bf.srv.load_symbols(args.binary, all_functions=True)
    by_addr = {s["addr"]: s for s in symbols}
    bindings = {}
    with open(args.bindings, newline="") as f:
        for r in csv.DictReader(f):
            bindings[(r["namespace"], int(r["class"]))] = r
    elf, _ = bf.evidence.load_binary(args.binary, args.cache)
    # Include ordinary and helper functions too; the production evidence reader
    # deliberately retains only console-related functions.
    import hashlib
    cache = os.path.join(args.cache, hashlib.sha256(elf.data).hexdigest() + ".disassembly")
    selected = {int(r["address"], 16) for _, r in sampled}
    listing, current = {}, None
    with open(cache) as f:
        for line in f:
            m = bf.evidence.gc.LABEL_RE.match(line.strip())
            if m:
                addr = int(m[1], 16)
                current = listing.setdefault(addr, []) if addr in selected else None
            elif current is not None:
                current.append(line.rstrip())
    base_parser = functools.lru_cache(maxsize=None)(bf.parse_source)
    parser = functools.lru_cache(maxsize=None)(lambda rel: bf.bf2_open.branch_parser(rel, base_parser))
    with open(os.path.join(args.output, "sample.csv"), "w", newline="") as f:
        writer = csv.DictWriter(f, ["sample", "seed"] + bf.FIELDS, lineterminator="\n")
        writer.writeheader()
        for kind, row in sampled:
            writer.writerow(dict(row, sample=kind, seed=args.seed))
    with open(os.path.join(args.output, "review.txt"), "w") as f:
        for number, (kind, row) in enumerate(sampled, 1):
            addr = int(row["address"], 16)
            key = bf.evidence.console_key(by_addr[addr]["mangled"])
            binding = bindings.get(key)
            f.write("\n%d %s %s %s\nfile=%s tu=%s evidence=%s\n" %
                    (number, kind, row["address"], row["symbol"], row["file"], row["tu"], row["evidence"]))
            if binding:
                f.write("binding=" + repr(binding) + "\n")
            rel = row["file"] or (binding or {}).get("file", "")
            if rel and os.path.isfile(os.path.join(bf.REPO, rel)):
                info = bf.bl.parse_demangled(row["symbol"].split(" | ")[0])
                defs, _, _ = parser(rel)
                matches = [d for d in defs if bf.bl.names_agree(d["comps"], info["comps"])]
                for d in matches[:4]:
                    f.write("source %s:%d %s(%s)\n%s\n" %
                            (rel, d["line"], d["qual"], d["params"], d["body"]))
                if not matches:
                    with open(os.path.join(bf.REPO, rel), errors="replace") as source:
                        lines = source.readlines()
                    line = int((binding or {}).get("line") or 1)
                    if kind == "generated" and row["evidence"] == "implicit-member":
                        cls = info["comps"][-2]
                        import re
                        line = next((n + 1 for n, text in enumerate(lines) if
                                     re.search(r"\b(?:class|struct)\s+" + re.escape(cls) + r"\b", text)), 1)
                    f.write("source %s:%d\n%s\n" % (rel, line, "".join(lines[max(0, line - 2):line + 18])))
            if binding and binding["initializer"]:
                base = int(binding["instance"], 16)
                f.write("registration name stored at 0x%08x; vtable=0x%08x\n" %
                        (base + 12, int(binding["vtable"], 16)))
            f.write("disassembly\n" + "\n".join(listing.get(addr, [])) + "\n")
    if args.gaps_from:
        with open(args.gaps_from, newline="") as f:
            earlier = list(csv.DictReader(f))
        rng = random.Random(args.seed)
        gaps = [(reason, r) for reason, count in (("no invocation", 40), ("handwritten binding candidate", 15))
                for r in rng.sample([r for r in earlier if r["open_reason"] == reason], count)]
        with open(os.path.join(args.output, "binding-gap-sample.csv"), "w", newline="") as f:
            cols = ["seed", "previous_reason"] + list(next(iter(bindings.values())))
            writer = csv.DictWriter(f, cols, lineterminator="\n")
            writer.writeheader()
            for reason, r in gaps:
                current = bindings[(r["namespace"], int(r["class"]))]
                writer.writerow(dict(current, seed=args.seed, previous_reason=reason))
    print("Wrote %d samples (seed %d) to %s" % (len(sampled), args.seed, args.output))


if __name__ == "__main__":
    main()
