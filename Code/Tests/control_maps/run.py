#!/usr/bin/env python3
"""[TEMP] Build/run headless control-map and console checks from a configured native client.

Usage: python3 Code/Tests/control_maps/run.py out/build/<tag>
Pass --sanitize for AddressSanitizer or --dedicated for the native server arithmetic arm.
No game, window, input hardware or audio device is opened.
"""
import json
from pathlib import Path
import re
import shlex
import subprocess
import sys

root = Path(__file__).resolve().parents[3]
build = Path(sys.argv[1]).resolve()
sanitize = "--sanitize" in sys.argv[2:]
dedicated = "--dedicated" in sys.argv[2:]
out = build / ("control_maps_check_asan" if sanitize else "control_maps_check")
out.mkdir(exist_ok=True)
database = json.loads((build / "compile_commands.json").read_text())
sources = ["IO/Input/ControlMap.cpp", "IO/Input/ControlMapManager.cpp",
           "IO/Module.cpp", "IO/Input/InputEnums.cpp",
           "IO/Input/InputMapStream.cpp", "Core/ConsoleObjectBase.cpp",
           "Core/ConsoleObjects.cpp", "Core/StringUtil.cpp"]
objects = []
compiler = None
base = None
for source in sources + [None]:
    if source:
        path = root / "Code/BF2" / source
        entry = next(e for e in database if Path(e["file"]) == path
                     and "bf2_client_objects.dir" in e["command"])
        command = shlex.split(entry["command"])
        if base is None:
            base = command[:]
            compiler = command[0]
    else:
        path = Path(__file__).with_name("runtime.cpp")
        command = base[:]
        command[-1] = str(path)
    if source == "IO/Module.cpp":
        # [TEMP] Select only the attested input slice of the consolidated production TU.
        # Reflection/file/settings bindings need unrelated services this fixture does not model.
        raw = path.read_text()
        helpers = raw[raw.index("// IO/Module.cpp:"):raw.index("// Static declarations")]
        start = raw.index('BF2_CONSOLE_OBJECT("InputDevices", 1, 0)', raw.index("// Static declarations"))
        end = raw.index('BF2_CONSOLE_OBJECT("fileManager", 2, 0)', start)
        selected = helpers + '\nnamespace dice { namespace hfe { namespace io {\n' + raw[start:end] + '\n} } }\n'
        selected = re.sub(r'(#include\s*)"([^"]+)"',
                          lambda m: m[1] + '"' + str((path.parent / m[2]).resolve()) + '"', selected)
        selected_path = out / "input_console.cpp"
        selected_path.write_text("// [TEMP] Verbatim production input helpers and registrations only.\n" + selected)
        command[command.index(str(path))] = str(selected_path)
    obj = out / (path.stem + ".o")
    command[command.index("-o") + 1] = str(obj)
    if sanitize:
        command[1:1] = ["-fsanitize=address", "-fno-omit-frame-pointer"]
    if dedicated:
        command = ["-DDEDICATED=1" if word == "-DDEDICATED=0" else word for word in command]
        command.insert(1, "-frounding-math")
    subprocess.run(command, cwd=build, check=True)
    objects.append(str(obj))
exe = out / "control_maps_check"
link_flags = ["-fsanitize=address"] if sanitize else []
if dedicated:
    link_flags.append(str(build / "libbf2_x87_transcendental.a"))
strip_flag = "-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections"
subprocess.run([compiler, strip_flag, *objects, *link_flags, "-o", str(exe)], check=True)
subprocess.run([str(exe), str(out / "Controls.con"), "+noSound", "1"], check=True)
