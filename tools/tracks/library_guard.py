#!/usr/bin/env python3
"""[CHOSEN, not recovered] Run all dedicated library guard modes, failing closed.

Requires an already built native dedicated engine, AI library and compile database,
plus the two original ia-32 images. No images are executed and nothing is built.
"""
import argparse
from pathlib import Path
import subprocess
import sys

import library_source_sites as sites


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--originals", type=Path, required=True, help="directory containing bf2 and libaidll.so")
    parser.add_argument("--engine-shared", action="store_true",
                        help="report all AI findings; return 2 when only AI source findings remain")
    args = parser.parse_args()
    build = args.build.resolve()
    output = next((build / name for name in ("bin_macos", "bin_linux") if (build / name / "bf2").is_file()), None)
    ai = next((p for name in ("libaidll.dylib", "libaidll.so")
               if output and (p := output / name).is_file()), None)
    required = [build / "compile_commands.json", args.originals / "bf2", args.originals / "libaidll.so"]
    if not output or not ai or any(not p.is_file() for p in required):
        parser.error("built engine, AI library, compile database and both original images are required")
    # Tests include the image-independent seeds. The join still runs if tests
    # fail, so one invocation reports all available guard failures.
    print("library guard: tools tests", flush=True)
    tests = subprocess.run([sys.executable, "-m", "unittest", "discover", "-s", "tools/tracks"], cwd=sites.ROOT)
    print("library guard: original instruction references", flush=True)
    reference = subprocess.run([sys.executable, "tools/tracks/line_distance_reference.py", "--image",
                                str((args.originals / "bf2").resolve()), "--check"], cwd=sites.ROOT)
    print("library guard: built imports, original facts, preprocessed sources and narrowings", flush=True)
    join = subprocess.run([sys.executable, "-u", str(Path(sites.__file__)),
                           "--binary", str(output / "bf2"), "--binary", str(ai),
                           "--image", "bf2=" + str((args.originals / "bf2").resolve()),
                           "--image", "libaidll.so=" + str((args.originals / "libaidll.so").resolve()),
                           "--compile-commands", str(build), "--narrowing", str(build),
                           "--host-report", str(build / "library-host-calls.json"),
                           "--narrowing-report", str(build / "library-narrowing.json")]
                          + (["--engine-shared"] if args.engine_shared else []), cwd=sites.ROOT)
    return 1 if tests.returncode or reference.returncode else join.returncode


if __name__ == "__main__":
    raise SystemExit(main())
