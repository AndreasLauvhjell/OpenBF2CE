#!/usr/bin/env python3
"""[TEMP] [CHOSEN, not recovered] Drive the bf2_openal_loader_probe in relocated layouts.

Check bundle lookup, precedence and visible packaging failures without game media,
an output device, or changes to the supplied executable and library.
"""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("library", type=Path)
    parser.add_argument("--work-dir", type=Path, required=True)
    args = parser.parse_args()
    executable = args.executable.resolve(strict=True)
    library = args.library.resolve(strict=True)
    if sys.platform not in ("darwin", "linux"):
        parser.error("This fixture checks the native POSIX bundle layouts")
    alternate = "Frameworks" if sys.platform == "darwin" else "lib"
    library_filename = "libopenal.1.dylib" if sys.platform == "darwin" else "libopenal.so.1"
    variable = "DYLD_LIBRARY_PATH" if sys.platform == "darwin" else "LD_LIBRARY_PATH"
    args.work_dir.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="openal-layout-", dir=args.work_dir) as scratch:
        root = Path(scratch).resolve()
        def run_loader(binary, request, expected, env, label):
            result = subprocess.run([str(binary), "--loader", request, str(expected)],
                                    env=env, text=True, stdout=subprocess.PIPE,
                                    stderr=subprocess.STDOUT, timeout=30)
            if result.returncode:
                sys.exit("FAIL {}: {}".format(label, result.stdout))
            refusal = "System OpenAL providers are unavailable on this platform; no library was loaded."
            if (refusal in result.stdout) != (expected == "refused"):
                sys.exit("FAIL {}: incorrect refusal diagnostic: {}".format(label, result.stdout))
            print("PASS OpenAL loader " + label)

        for name in ("adjacent", "alternate", "missing", "broken-adjacent", "adjacent-first"):
            case = root / name
            binary = case / "bin" / executable.name
            binary.parent.mkdir(parents=True)
            shutil.copy2(executable, binary)
            adjacent = binary.parent / library_filename
            packaged = case / alternate / library_filename
            packaged.parent.mkdir(parents=True)
            if name in ("adjacent", "adjacent-first"):
                shutil.copyfile(library, adjacent)
            if name in ("alternate", "broken-adjacent"):
                shutil.copyfile(library, packaged)
            if name == "broken-adjacent":
                adjacent.write_bytes(b"synthetic invalid library")
            if name == "adjacent-first":
                packaged.write_bytes(b"synthetic invalid library")
            environment = dict(os.environ)
            if name == "missing":
                # An available installed/search-path library must not hide a missing bundle.
                environment[variable] = os.pathsep.join(filter(None, (str(library.parent), os.environ.get(variable, ""))))
            expected = "missing" if name in ("missing", "broken-adjacent") else adjacent if name != "alternate" else packaged
            run_loader(binary, "BF2OpenAL.dll", expected, environment, name)

        binary = root / "adjacent/bin" / executable.name
        adjacent = binary.parent / library_filename
        environment = dict(os.environ)
        environment.pop(variable, None)
        for name in ("adjacent", "alternate", "missing"):
            candidate_binary = root / name / "bin" / executable.name
            run_loader(candidate_binary, "OpenAL32.dll", "refused", environment,
                       "system-refused-" + name)
            if name != "missing":
                run_loader(candidate_binary, "system-after-bundle", "refused", environment,
                           "system-refused-after-" + name)

        # An installed search-path candidate must never be loaded for a System row.
        # Its constructor writes a marker; a direct load proves this canary works.
        system = root / "system"
        system.mkdir()
        source = system / "fixture.c"
        source.write_text('#include <stdio.h>\n#include <stdlib.h>\n'
                          '__attribute__((constructor)) static void loaded(void) { '
                          'FILE* f = fopen(getenv("BF2_TEST_OPENAL_MARKER"), "w"); '
                          'if (f) { fputs("loaded", f); fclose(f); } }\n'
                          'int alGetError(void) { return 0; }\n')
        # Apple's system framework has the basename OpenAL, unlike the bundled dylib.
        system_library = system / ("OpenAL" if sys.platform == "darwin" else library_filename)
        flags = ["-dynamiclib"] if sys.platform == "darwin" else ["-shared", "-fPIC", "-Wl,-soname," + library_filename]
        subprocess.run(["cc", *flags, str(source), "-o", str(system_library)], check=True)
        marker = system / "loaded.txt"
        environment["BF2_TEST_OPENAL_MARKER"] = str(marker)
        environment[variable] = os.pathsep.join(filter(None, (str(system), os.environ.get(variable, ""))))
        run_loader(binary, str(system_library), system_library, environment, "system-canary-control")
        if not marker.is_file():
            sys.exit("FAIL system canary constructor did not run")
        marker.unlink()
        for name in ("adjacent", "alternate", "missing"):
            candidate_binary = root / name / "bin" / executable.name
            run_loader(candidate_binary, "OpenAL32.dll", "refused", environment,
                       "system-refused-with-search-library-" + name)
            if marker.exists():
                sys.exit("FAIL System OpenAL loaded a search-path library")
        run_loader(binary, "BF2OpenAL.dll", adjacent, environment, "bundle-ignores-system-search")


if __name__ == "__main__":
    main()
