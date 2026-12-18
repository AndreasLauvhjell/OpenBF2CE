#!/usr/bin/env python3
"""Measure named mutations against the original image using the complete ranking."""
import argparse
import collections
import csv
import json
from pathlib import Path

import shape


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--original", type=Path, default=Path.home() / "bf2-re/retail-linux/ia-32/bf2")
    parser.add_argument("--baseline", type=Path, default=Path("out/shape/mutants/baseline/bf2"))
    parser.add_argument("--mutant", type=Path, default=Path("out/shape/mutants/set-a/bf2"))
    parser.add_argument("--spec", type=Path, default=Path(__file__).with_name("mutations.json"))
    parser.add_argument("--output", type=Path, default=Path(__file__).with_name("mutation-results.csv"))
    parser.add_argument("--cache", type=Path, default=Path("out/shape/cache"))
    args = parser.parse_args()
    original = shape.extract_image(args.original, args.cache)
    print("original extracted", flush=True)
    baseline = shape.extract_image(args.baseline, args.cache)
    print("baseline extracted", flush=True)
    mutant = shape.extract_image(args.mutant, args.cache)
    print("mutant extracted", flush=True)
    _, base_rows = shape.generate(original, baseline)
    _, changed_rows = shape.generate(original, mutant)
    base_rows = {r["original_address"]: r for r in base_rows}
    # Ranks count differing rows only, with the same deterministic score order.
    differing = {r["original_address"]: i for i, r in enumerate(
        (r for r in changed_rows if r["verdict"] == "different"), 1)}
    changed_rows = {r["original_address"]: r for r in changed_rows}
    rows = []
    spec = json.loads(args.spec.read_text())
    assert len(spec) >= 30 and len({m["file"] for m in spec}) >= 6
    for mutation in spec:
        address = mutation["address"]
        before, after = base_rows[address], changed_rows[address]
        assert before["verdict"] in ("equal", "equal_after_folding"), before
        assert mutation["function"] + "(" in before["function"], mutation
        assert before["rebuilt_address"] and after["rebuilt_address"], mutation
        detected = after["verdict"] == "different"
        rows.append(dict(function=before["function"], file=mutation["file"], original_address=address,
            kind=mutation["kind"], before=mutation["before"], after=mutation["after"],
            baseline_verdict=before["verdict"], mutant_verdict=after["verdict"],
            result="detected" if detected else "missed",
            components=";".join(k for k in shape.COMPONENTS if after[k] == "different"),
            rank=differing.get(address, ""), score=after["score"],
            original_sha256=original["sha256"], baseline_sha256=baseline["sha256"],
            mutant_sha256=mutant["sha256"]))
    with args.output.open("w", newline="") as f:
        writer = csv.DictWriter(f, list(rows[0]), lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
    counts = collections.defaultdict(collections.Counter)
    for row in rows:
        counts[row["kind"]][row["result"]] += 1
        counts["overall"][row["result"]] += 1
    print(json.dumps(counts, indent=2, sort_keys=True))


if __name__ == "__main__":
    main()
