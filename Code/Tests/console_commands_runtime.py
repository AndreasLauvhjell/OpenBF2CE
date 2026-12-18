#!/usr/bin/env python3
"""[TEMP] [CHOSEN, not recovered] Run console fixtures against built macOS images.

Usage: python3 Code/Tests/console_commands_runtime.py out/build/<directory>
Selects a fixture entry point; never enters the game/server main or opens a window.
"""
import json
import os
from pathlib import Path
import shlex
import subprocess
import sys

root = Path(__file__).resolve().parents[2]
build = Path(sys.argv[1]).resolve()
output = Path(sys.argv[2]).resolve() if len(sys.argv) > 2 else build
output.mkdir(parents=True, exist_ok=True)
# [TEMP] Minimal game-mode package for the real PythonHost reinitialization path.
for directory in (output / "python/game", output / "python/game/gamemodes"):
    directory.mkdir(parents=True, exist_ok=True)
    (directory / "__init__.py").write_text("")
(output / "python/game/gamemodes/fixture.py").write_text("def init():\n    pass\n")
(output / "python/fixture_admin.py").write_text(
    "def init():\n    pass\ndef shutdown():\n    pass\ndef update():\n    pass\n")
database = json.loads((build / "compile_commands.json").read_text())
source = root / "Code/Tests/console_commands_runtime.cpp"
for target, dedicated in (("bf2_client", 0), ("bf2", 1)):
    entry = next(r for r in database if r["file"].endswith("/Game/GameLogic/GameLogicConsole.cpp")
                 and f"-DDEDICATED={dedicated}" in r["command"])
    obj = output / f"console_commands_{target}.o"
    exe = output / f"console_commands_{target}"
    command = shlex.split(entry["command"])
    command[command.index("-o") + 1] = str(obj)
    command[command.index(entry["file"])] = str(source)
    result = subprocess.run(command, cwd=entry["directory"], capture_output=True, text=True)
    (output / f"console_commands_{target}.compile.log").write_text(result.stdout + result.stderr)
    if result.returncode:
        sys.exit(result.stderr)
    link = shlex.split((build / f"CMakeFiles/{target}.dir/link.txt").read_text())
    link[link.index("-o") + 1] = str(exe)
    link = [arg for arg in link if not arg.startswith("-Wl,-map,")]
    link += [str(obj), "-Wl,-e,_bf2ConsoleCommandsMain"]
    subprocess.run(link, cwd=build, check=True)
    env = os.environ.copy()
    env["DYLD_LIBRARY_PATH"] = str(build / "bin_macos")
    command = [str(exe), "+noSound", "1"]
    if dedicated:
        command += ["+port", "16890"]
        # [TEMP] Use the documented offline server policy even though this entry point opens no sockets.
        # sandbox-exec strips DYLD_*; set the fixture's library path inside the sandbox.
        command = ["/usr/bin/sandbox-exec", "-D", "REFERENCE=" + str(Path.home() / "Applications"),
                   "-f", str(root / "Code/Tests/macos_stage1a/offline.sb"),
                   "/usr/bin/env", "DYLD_LIBRARY_PATH=" + str(build / "bin_macos")] + command
    result = subprocess.run(command, cwd=output, env=env,
                            capture_output=True, text=True, timeout=30)
    (output / f"console_commands_{target}.run.log").write_text(result.stdout + result.stderr)
    print(result.stdout, end="", flush=True)
    if result.returncode:
        sys.exit(result.stderr or f"{target} fixture exited {result.returncode}")
