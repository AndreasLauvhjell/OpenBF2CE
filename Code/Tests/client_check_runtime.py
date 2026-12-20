#!/usr/bin/env python3
"""[TEMP] [CHOSEN, not recovered] Link a device-free check to a built image.

Replaces the entry point, never starts the game, and always supplies +noSound 1.
"""
import argparse
import json
import os
import re
import signal
from pathlib import Path
import shlex
import subprocess
from wheel_mutations import CASES as WHEEL_MUTATIONS, ARMS, mutate

p = argparse.ArgumentParser()
p.add_argument("build", type=Path)
p.add_argument("source")
p.add_argument("--include-bf2", action="store_true")
p.add_argument("--dedicated", action="store_true", help="use the dedicated image and offline sandbox")
p.add_argument("--link-only", action="store_true", help="compile and link the fixture without runtime validation")
p.add_argument("--baseline", action="store_true", help="compile this row's production TU from HEAD")
p.add_argument("--mutation", choices=sorted(WHEEL_MUTATIONS), help="undo one arithmetic correction in an isolated TU")
args = p.parse_args()
arm = "native" if args.dedicated else "client"
if args.mutation and arm not in ARMS[args.mutation]:
    if not ARMS[args.mutation]:
        p.error(args.mutation + " is only a component of rpm_nan_rules")
    p.error(args.mutation + " applies to " + ", ".join(sorted(ARMS[args.mutation])) + "; selected arm is " + arm)
root = Path(__file__).resolve().parents[2]
build = args.build.resolve()
target = "bf2" if args.dedicated else "bf2_client"
dedicated = int(args.dedicated)
if args.baseline and args.mutation:
    p.error("--baseline and --mutation are mutually exclusive")
output = build / (Path(args.source).stem + ("_dedicated" if args.dedicated else "")
                  + ("_" + args.mutation if args.mutation else ""))
output.mkdir(parents=True, exist_ok=True)
run_log = output / ("baseline-run.log" if args.baseline else "run.log")
if run_log.exists():
    run_log.unlink()  # A compile/link refusal must not leave a stale successful run.
database = json.loads((build / "compile_commands.json").read_text())
entry = next(e for e in database if e["file"].endswith("/Game/Main/BF2.cpp")
             and f"-DDEDICATED={dedicated}" in e["command"])
obj = output / "check.o"
exe = output / "check"
command = shlex.split(entry["command"])
command[command.index("-o") + 1] = str(obj)
command[command.index(entry["file"])] = str(root / "Code/Tests" / args.source)
command += ["-I", str(output)]
replaced = []
baseline_objects = []
if args.baseline or args.mutation:
    sources = {
        "client_text_styles_runtime.cpp": "Menu/Bf2Style.cpp",
        "client_compass_runtime.cpp": "Menu/Bf2CompassNode.cpp",
        "client_row_highlight_runtime.cpp": "Menu/BfListBoxData.cpp",
        "client_list_commands_runtime.cpp": "Menu/Bf2HudBuilder.cpp",
        "client_edit_font_runtime.cpp": "Menu/Bf2HudBuilder.cpp",
        "client_voice_busy_runtime.cpp": "Game/VoipClient/BF2VoipClient.cpp",
        "client_transmit_runtime.cpp": "Game/GameClient/GameClient.cpp",
        "client_profile_bindings_runtime.cpp": "Game/Module.cpp",
        "client_message_params_runtime.cpp": "Game/Main/BF2.cpp",
    }
    source = WHEEL_MUTATIONS[args.mutation][0] if args.mutation else sources.get(args.source)
    if source is None:
        # New independent checks declare their production TU without extending this table.
        marker = re.search(r'^// Production source: (.+)$',
                           (root / "Code/Tests" / args.source).read_text(), re.MULTILINE)
        if marker is None:
            raise SystemExit("check must declare // Production source: <path relative to Code/BF2>")
        source = marker[1]
    relative = "Code/BF2/" + source
    original = root / relative
    def from_head(path):
        return subprocess.check_output(["git", "show", "HEAD:" + str(path.relative_to(root))],
                                       cwd=root, text=True)
    def absolute_includes(text, path, overrides=None):
        overrides = overrides or {}
        return re.sub(r'(#\s*include\s*)"([^"]+)"',
                      lambda m: m[1] + '"' + str(overrides.get(m[2], (path.parent / m[2]).resolve())) + '"', text)
    overrides = {}
    if args.source == "client_text_styles_runtime.cpp":
        header = original.with_suffix(".h")
        saved_header = output / header.name
        saved_header.write_text(absolute_includes(from_head(header), header))
        overrides[header.name] = saved_header
    saved = output / "original.cpp"
    body = mutate(original.read_text(), args.mutation) if args.mutation else from_head(original)
    saved.write_text(absolute_includes(body, original, overrides))
    if args.include_bf2:
        command += ['-DBF2_MESSAGE_SOURCE="' + str(saved) + '"']
    else:
        prod_entry = next(e for e in database if e["file"] == str(original)
                          and f"-DDEDICATED={dedicated}" in e["command"])
        prod = shlex.split(prod_entry["command"])
        baseline_obj = output / "original.o"
        prod[prod.index("-o") + 1] = str(baseline_obj)
        prod[prod.index(prod_entry["file"])] = str(saved)
        with (output / "baseline-compile.log").open("w") as log:
            subprocess.run(prod, cwd=prod_entry["directory"], stdout=log, stderr=log, check=True)
        replaced.append("/" + source + ".o")
        baseline_objects.append(str(baseline_obj))
if args.include_bf2:
    # Copy only the production WM_COMMAND arm. Win32 cannot execute on this host;
    # its close observer records DestroyWindow and the shared dispatch jump.
    path = root / "Code/BF2/Game/Main/BF2Window.cpp"
    window = from_head(path) if args.baseline else path.read_text()
    arm = window.split("case WM_COMMAND:", 1)[1].split("case WM_SYSCOMMAND:", 1)[0]
    (output / "window_close_arm.h").write_text(arm)
with (output / "compile.log").open("w") as log:
    subprocess.run(command, cwd=entry["directory"], stdout=log, stderr=log, check=True)
link = shlex.split((build / f"CMakeFiles/{target}.dir/link.txt").read_text())
link[link.index("-o") + 1] = str(exe)
link = [a for a in link if not a.startswith("-Wl,-map,")]
if args.include_bf2:
    link = [a for a in link if not a.endswith("/Game/Main/BF2.cpp.o")]
link = [a for a in link if not any(a.endswith(suffix) for suffix in replaced)]
link += baseline_objects
link += [str(obj), "-Wl,-e,_bf2ClientCheckMain"]
with (output / "link.log").open("w") as log:
    subprocess.run(link, cwd=build, stdout=log, stderr=log, check=True)
if args.link_only:
    print("fixture linked; not executed (--link-only): " + str(exe))
    raise SystemExit(0)
env = os.environ.copy()
env["DYLD_LIBRARY_PATH"] = str(build / "bin_macos")
run = [str(exe), "+noSound", "1"]
if args.dedicated:
    # Same offline policy as console_commands_runtime.py; this entry opens no sockets.
    run += ["+port", "16890"]
    run = ["/usr/bin/sandbox-exec", "-D", "REFERENCE=" + str(Path.home() / "Applications"),
           "-f", str(root / "Code/Tests/macos_stage1a/offline.sb"),
           "/usr/bin/env", "DYLD_LIBRARY_PATH=" + str(build / "bin_macos")] + run
result = subprocess.run(run, cwd=output, env=env,
                        capture_output=True, text=True, timeout=30)
diagnostic = ""
if result.returncode < 0:
    diagnostic = "FAIL fixture terminated by " + signal.Signals(-result.returncode).name
    if args.mutation:
        diagnostic += " (mutation " + args.mutation + ")"
    diagnostic += "\n"
run_log.write_text(result.stdout + result.stderr + diagnostic)
print(result.stdout + result.stderr + diagnostic, end="")
if diagnostic:
    raise SystemExit(1)
raise SystemExit(result.returncode)
