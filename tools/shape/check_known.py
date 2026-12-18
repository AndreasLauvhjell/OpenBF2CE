#!/usr/bin/env python3
"""Report historical source evidence and current binary-shape acceptance.

This does not compile historical objects and does not report a binary detection
rate for them. Use --require-acceptance to fail unless all current controls have
equal shapes. Historical source assertions are independent of that acceptance.
"""
import argparse
import csv
import collections
import json
from pathlib import Path
import re
import subprocess

import shape


def source_at(revision, path):
    return subprocess.check_output(["git", "show", f"{revision}:{path}"], text=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--table", type=Path, default=Path("docs/tracks/bf2/function-shapes-summary.csv"))
    parser.add_argument("--require-acceptance", action="store_true")
    parser.add_argument("--mutations", type=Path, default=Path(__file__).with_name("mutation-results.csv"))
    args = parser.parse_args()
    ladder = "Code/BF2/Game/Objects/Game/LadderContainer.cpp"
    engine = "Code/BF2/Game/Objects/EngineTemplate.cpp"
    old_ladder = source_at("bea8d941^", ladder)
    new_ladder = Path(ladder).read_text()
    old_engine = source_at("ad1d093f^", engine)
    new_engine = Path(engine).read_text()
    assertions = {
        "ladder_before_multiplies_step_by_itself": bool(re.search(r"ladderStepSize\s*\*\s*\*ladder_detail::ladderStepSize", old_ladder)),
        "ladder_after_adds_step_to_itself": "bf2x87::add(step, step)" in new_ladder,
        "engine_before_propeller_default_500": bool(re.search(r"m_noPropellerEffectAtSpeed\s*=\s*500\.0f", old_engine)),
        "engine_after_propeller_default_100": bool(re.search(r"m_noPropellerEffectAtSpeed\s*=\s*100\.0f", new_engine)),
        "engine_before_inertia_12_253398": "12.253398f" in old_engine,
        "engine_after_elf_inertia_4144051f": "12.25125026702880859375f" in new_engine,
    }
    csv.field_size_limit(32 * 1024 * 1024)
    controls = []
    for row in shape.table_rows(args.table):
        if row["original_address"] in ("0x0818bde0", "0x082a3ce0", "0x082a4130"):
            controls.append({k: row[k] for k in ("function", "original_address", "verdict", "score", "arithmetic", "floats", "integers")})
    report = {
        "source_assertions": assertions,
        "source_assertions_pass": all(assertions.values()),
        "historical_binary_builds": "unavailable: request interface only builds existing targets; no historical objects were produced",
        "historical_binary_false_negative_rate": None,
        "current_binary_controls": controls,
        "current_controls_unflagged": len(controls) == 3 and all(r["verdict"] in ("equal", "equal_after_folding") for r in controls),
        "wrong_member_limit": "same counts with different offsets compare equal by definition; see test_this_field_offsets_are_reported_but_compared_by_count",
        "unidentified_history_cases": "the reload-member and argument-ignoring console setters were not identified as fixes in the last 40 mainline commits; no historical detection result is claimed",
    }
    if args.mutations.exists():
        with args.mutations.open(newline="") as f:
            mutations = list(csv.DictReader(f))
        report["mutation_sensitivity"] = dict(collections.Counter(r["result"] for r in mutations))
        report["mutation_files"] = len({r["file"] for r in mutations})
    print(json.dumps(report, indent=2, sort_keys=True))
    if not all(assertions.values()) or args.require_acceptance and not report["current_controls_unflagged"]:
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
