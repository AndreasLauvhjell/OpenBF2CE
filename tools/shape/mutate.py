#!/usr/bin/env python3
"""Apply reproducible sensitivity mutations to clean source files, or restore them.

Run only in an isolated worktree. No input image is executed. See README.md for
the build/copy/restore sequence and the separate measurement command.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

import shape


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("apply", "restore"))
    parser.add_argument("--spec", type=Path, default=Path(__file__).with_name("mutations.json"))
    parser.add_argument("--state", type=Path, default=Path("out/shape/mutants/set-a/state.json"))
    parser.add_argument("--baseline", type=Path, default=Path("docs/tracks/bf2/function-shapes-summary.csv"))
    args = parser.parse_args()
    spec = json.loads(args.spec.read_text())
    files = sorted({m["file"] for m in spec})
    if args.action == "restore":
        state = json.loads(args.state.read_text())
        # Refuse to overwrite any intervening edit.
        for file in files:
            assert hashlib.sha256(Path(file).read_bytes()).hexdigest() == state[file]["mutated"], file
        # A private index also works when the shared git metadata is read-only.
        index = subprocess.check_output(["git", "rev-parse", "--git-path", "index"], text=True).strip()
        with tempfile.TemporaryDirectory(dir=args.state.parent) as temp:
            private_index = str(Path(temp) / "index")
            shutil.copyfile(index, private_index)
            subprocess.run(["git", "checkout", "--", *files], check=True,
                           env={**os.environ, "GIT_INDEX_FILE": private_index})
        for file in files:
            assert hashlib.sha256(Path(file).read_bytes()).hexdigest() == state[file]["original"], file
        print(subprocess.check_output(["git", "status", "--short"], text=True), end="")
        return
    assert not args.state.exists(), "state already exists; use a fresh state path"
    assert not subprocess.check_output(["git", "status", "--porcelain", "--", *files], text=True), "source files must be clean"
    rows = {r["original_address"]: r for r in shape.table_rows(args.baseline)}
    contents = {file: Path(file).read_text() for file in files}
    state = {file: {"original": hashlib.sha256(Path(file).read_bytes()).hexdigest()} for file in files}
    for mutation in spec:
        row = rows[mutation["address"]]
        assert row["verdict"] in ("equal", "equal_after_folding"), (mutation, row["verdict"])
        text = contents[mutation["file"]]
        marker = mutation["function"] + "("
        # Restrict replacement to the single named out-of-line definition.
        start = text.index(marker)
        brace = text.index("{", start)
        depth, end = 1, brace + 1
        while depth:
            depth += (text[end] == "{") - (text[end] == "}")
            end += 1
        body = text[brace:end]
        assert body.count(mutation["before"]) == 1, mutation
        body = body.replace(mutation["before"], mutation["after"], 1)
        contents[mutation["file"]] = text[:brace] + body + text[end:]
    for file, text in contents.items():
        state[file]["mutated"] = hashlib.sha256(text.encode()).hexdigest()
    args.state.parent.mkdir(parents=True, exist_ok=True)
    args.state.write_text(json.dumps(state, indent=2) + "\n")
    for file, text in contents.items():
        Path(file).write_text(text)
    print(f"Applied {len(spec)} mutations across {len(files)} clean source files")


if __name__ == "__main__":
    main()
