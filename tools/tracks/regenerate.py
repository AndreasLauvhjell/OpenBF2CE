#!/usr/bin/env python3
"""Regenerate the recovery inventories in dependency order from this worktree.

[CHOSEN, not recovered] Bookkeeping only. Original images and read-only Ghidra
exports remain external evidence inputs; no disposable CSV is an input prerequisite.
BF2_RETAIL_GAME_DIR must name the original Windows 1.50 installation. Regeneration
reads those external images and exports, and srv_ledger.py records git rev-parse
HEAD in the generated ledger. --log-dir controls logs, not evidence input paths.
"""
import argparse
import os
from pathlib import Path
import subprocess
import sys


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", required=True, type=Path)
    parser.add_argument("--pe-export", required=True, type=Path)
    parser.add_argument("--pe-evidence", required=True, type=Path)
    parser.add_argument("--renderer-export", required=True, type=Path)
    parser.add_argument("--log-dir", type=Path, default=Path("out/tracks"),
                        help="log destination, relative to the worktree or absolute (may be outside it); external evidence is still read")
    parser.add_argument("--start-at", help="resume at this step after its prerequisites passed for unchanged inputs")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[2]
    if not os.environ.get("BF2_RETAIL_GAME_DIR"):
        parser.error("set BF2_RETAIL_GAME_DIR for the independent server-twin check")
    paths = {}
    for name in ("binary", "pe_export", "pe_evidence", "renderer_export"):
        path = getattr(args, name)
        paths[name] = path.resolve() if path.is_absolute() else (root / path).resolve()
        if not paths[name].exists():
            parser.error(f"missing {name}: {paths[name]}")
    # The client twin verifier consumes these pinned exports at the canonical path.
    paths["class_export"] = root / "out/name-map/exports"
    if not paths["class_export"].is_dir():
        parser.error("missing out/name-map/exports (see the client name-map guide)")
    paths["ai_binary"] = paths["binary"].with_name("libaidll.so")
    if not paths["ai_binary"].is_file():
        parser.error(f"missing original AI image: {paths['ai_binary']}")
    env = dict(os.environ)
    env["BF2_LINUX_SERVER_DIR"] = str(paths["binary"].parents[2])
    logs = root / args.log_dir
    logs.mkdir(parents=True, exist_ok=True)
    steps = [("srv", "srv_ledger.py", "--binary", paths["binary"]),
             ("bf2", "bf2_ledger.py", "--binary", paths["binary"], "--check-console-defaults")]
    steps += [(f"pe-{key}", "pe_ledger.py", key, "--export", paths["pe_export"],
               "--evidence", paths["pe_evidence"]) for key in ("audio", "voip", "atlas", "memory")]
    steps += [("rend", "rend_ledger.py", "--export", paths["renderer_export"])]
    steps += [(name, f"{name}.py", "--export", paths["class_export"])
              for name in ("class_registry", "client_classify", "console_bindings")]
    # Rebuilds console-pairs.csv from the current console tables, ELF slots and
    # exported PE calls. Never consume a leftover file from another checkout.
    steps += [("name_map", "name_map.py", "--export", paths["class_export"], "--skip-growth-diagnostics"),
              ("diff_pairs", "diff_pairs.py"),
              ("client_bodies", "client_bodies.py", "--verify-server-twins"),
              ("twin_proof_report", "twin_proof_report.py"),
              ("class_slots", "class_slots.py"),
              ("untied_report", "untied_report.py", "--export", paths["class_export"] / "BF2exe"),
              ("client_ledger", "client_ledger.py"),
              ("ai", "../ai-reconstruct/build_ledger.py", "--binary", paths["ai_binary"]),
              ("progress", "progress.py", "--refresh-markers"),
              ("progress-check", "progress.py", "--check")]
    if args.start_at:
        names = [step[0] for step in steps]
        if args.start_at not in names:
            parser.error("unknown step; choose " + ", ".join(names))
        steps = steps[names.index(args.start_at):]
    for name, script, *options in steps:
        log = logs / f"regen-{name}.log"
        with log.open("w") as stream:
            result = subprocess.run([sys.executable, str(root / "tools/tracks" / script),
                                     *map(str, options)], cwd=root, env=env,
                                    stdout=stream, stderr=subprocess.STDOUT)
        print(f"{name}: exit {result.returncode} ({log.relative_to(root)})", flush=True)
        if result.returncode:
            print("\n".join(log.read_text().splitlines()[-12:]), file=sys.stderr)
            return result.returncode
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
