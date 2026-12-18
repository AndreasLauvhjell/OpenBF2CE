#!/usr/bin/env python3
"""Build and run six omitted-initialization controls for the replication fixture.

[TEMP] Each control replaces one production object in the existing strict fixture
link, using a temporary source copy. The source tree and build objects stay intact.
Execution requires the same offline sandbox as the dedicated fixture.
"""

import argparse
import json
from pathlib import Path
import shlex
import shutil
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[2]
CONTROLS = (
    ("player", "Game/GameLogic/Player.cpp",
     (("new NetUpdateSlot[kNetUpdateSlots]()", "new NetUpdateSlot[kNetUpdateSlots]"),),
     "each player record has a defined alive comparison byte"),
    ("scores", "Game/GameLogic/ScoreSystem/ScoreManager.cpp",
     (("new unsigned char[0x290]()", "new unsigned char[0x290]"),),
     "all score history bytes are defined before comparison"),
    ("spawn", "Game/GameLogic/SpawnSystem/SpawnGroup.cpp",
     (("new BaseLine[4]()", "new BaseLine[4]"),),
     "each spawn record has defined fields omitted by retail initialization"),
    ("seat-weapons", "Game/Objects/Networkables/PlayerControlObjectNetworkable.cpp",
     (("ring[i].weaponIndex[0] = ring[i].weaponIndex[1] = ring[i].weaponIndex[2] = 0;", ""),),
     "each seat record has defined weapon indices before the first snapshot"),
    ("seat-ducking", "Game/Objects/Networkables/PlayerControlObjectNetworkable.cpp",
     (("ring[i].isDucking = false;", ""),),
     "each seat record has a defined ducking byte before the first snapshot"),
    ("target", "Game/Objects/Networkables/TargetObjectNetworkable.cpp",
     (("ring[i].targetPlayerId = 0;", ""),),
     "each target record has a defined player id before the first snapshot"),
)


def sandbox(command):
    return ["/usr/bin/sandbox-exec", "-D", "REFERENCE=" + str(Path.home() / "Applications"),
            "-f", str(ROOT / "Code/Tests/macos_stage1a/offline.sb")] + command


def run_fixture(build, executable, expected_failure=None):
    command = sandbox(["/usr/bin/env", "BF2_PORT=16890",
                       "DYLD_LIBRARY_PATH=" + str(build / "bin_macos"),
                       str(executable), "+noSound", "1", "+port", "16890"])
    result = subprocess.run(command, cwd=build, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True, timeout=60)
    if expected_failure is None:
        passed = result.returncode == 0 and "0 failures" in result.stdout
    else:
        passed = result.returncode == 1 and "FAIL " + expected_failure in result.stdout
        passed = passed and "FAIL the real record array was poisoned" not in result.stdout
    if not passed:
        raise RuntimeError("fixture exit %d:\n%s" % (result.returncode, result.stdout))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("--build-only", action="store_true",
                        help="compile/link controls without claiming runtime validation")
    args = parser.parse_args()
    build = args.build.resolve()
    if shutil.disk_usage(Path.home()).free < 10 * 1024 ** 3:
        raise RuntimeError("less than 10 GiB free; refusing compilation")
    if not args.build_only:
        preflight = subprocess.run(sandbox(["/usr/bin/true"]))
        if preflight.returncode:
            return preflight.returncode
        run_fixture(build, build / "bf2_fx_sound_check")
    commands = json.loads((build / "compile_commands.json").read_text())
    link = shlex.split((build / "CMakeFiles/bf2_fx_sound_check.dir/link.txt").read_text())
    if any("undefined" in arg or "multiply_defined" in arg for arg in link):
        raise RuntimeError("controls require the strict fixture link")
    archive = link.index("libbf2_recovered.a")
    with tempfile.TemporaryDirectory(prefix="replication-controls-", dir=build) as directory:
        scratch = Path(directory)
        for name, relative, replacements, failure in CONTROLS:
            source = ROOT / "Code/BF2" / relative
            text = source.read_text()
            for before, after in replacements:
                if text.count(before) != 1:
                    raise RuntimeError("initialization is no longer unique: " + relative)
                text = text.replace(before, after)
            copy = scratch / source.name
            copy.write_text(text)
            matches = [entry for entry in commands if Path(entry["file"]) == source
                       and "-DDEDICATED=1" in entry["command"]
                       and entry["output"].startswith("CMakeFiles/bf2_engine_objects.dir/")]
            if len(matches) != 1:
                raise RuntimeError("dedicated compile command is not unique: " + relative)
            compile_command = shlex.split(matches[0]["command"])
            obj, executable = scratch / "control.o", scratch / "control"
            compile_command[compile_command.index("-c") + 1] = str(copy)
            compile_command[compile_command.index("-o") + 1] = str(obj)
            compile_command += ["-iquote", str(source.parent)]
            control_link = link[:]
            control_link[control_link.index("-o") + 1] = str(executable)
            control_link.insert(archive, str(obj))
            with (scratch / "build.log").open("w") as log:
                for command in (compile_command, control_link):
                    result = subprocess.run(command, cwd=build, stdout=log, stderr=subprocess.STDOUT)
                    if result.returncode:
                        raise RuntimeError((scratch / "build.log").read_text())
            if args.build_only:
                print(name + ": omitted-initialization control compiled and linked; not run", flush=True)
            else:
                run_fixture(build, executable, failure)
                print(name + ": omitted initialization rejected", flush=True)
    if not args.build_only:
        print("replication defaults: %d omitted-initialization controls rejected" % len(CONTROLS))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
