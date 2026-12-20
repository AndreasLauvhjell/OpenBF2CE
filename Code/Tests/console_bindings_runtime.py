#!/usr/bin/env python3
"""Content-free console binding checks using a completed macOS client build.

python3 Code/Tests/console_bindings_runtime.py --engine-build out/build/local --output out/console-check
No game, window, sound, socket or production startup is run. Files stay in the output directory.
"""
import argparse
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
from template_save_runtime import descriptors


def vehicle_scaffolding(root, output):
    """Copy the production allocation boundary and model game queries without server state."""
    # [TEMP] Only named settings calls are observed; unrelated interface slots abort.
    code = ["// [TEMP] [CHOSEN, not recovered] Settings argument observers; unused slots abort.",
            "namespace dice { namespace hfe {"]
    for owner in ("AudioSettings", "GeneralSettings", "HapticSettings", "VideoSettings",
                  "GameServerSettings", "LocalProfileManager"):
        header = (root / ("Code/BF2/Game/" + owner + ".h")).read_text()
        interface = "I" + owner
        header = header[header.index("class " + interface + " :"):]
        header = header[:header.index("\n};")]
        header = re.sub(r"//[^\n]*", "", header)
        methods = re.findall(r"virtual\s+([^;{}]+?)\s+(\w+)\s*\(([^;{}]*)\)\s*(const)?\s*=\s*0\s*;", header)
        code.append("struct Console" + owner + "Probe : " + interface + " {")
        code.append("void addRef() override { std::abort(); } int getRef() override { std::abort(); }")
        code.append("int release() override { std::abort(); } void* queryInterface(unsigned) const override { std::abort(); }")
        for result, method, params, const in methods:
            code.append(f"{result} {method}({params}) {const} override {{ std::abort(); }}")
        code.append("};")
    header = (root / "Code/BF2/Menu/ISwiffHost.h").read_text()
    header = header[header.index("struct ISwiffHost :"):]
    header = header[:header.index("\n};")]
    header = re.sub(r"//[^\n]*", "", header)
    methods = re.findall(r"virtual\s+([^;{}]+?)\s+(\w+)\s*\(([^;{}]*)\)\s*(const)?\s*=\s*0\s*;", header)
    code.append("namespace ui { struct ConsoleSwiffHostProbe : ISwiffHost {")
    code.append("void addRef() override { std::abort(); } int getRef() override { std::abort(); }")
    code.append("int release() override { std::abort(); } void* queryInterface(unsigned) const override { std::abort(); }")
    for result, method, params, const in methods:
        code.append(f"{result} {method}({params}) {const} override {{ std::abort(); }}")
    code.append("}; }")
    code.append("} }")
    (output / "console_settings_probes.h").write_text("\n".join(code) + "\n")
    header = (root / "Code/BF2/Geom/DecalSystem/IDecalTemplate.h").read_text()
    methods = re.findall(r"virtual\s+([^;{}]+?)\s+(\w+)\(([^()]*)\)\s*(const)?\s*= 0;", header)
    code = ["// [TEMP] Records only frame dimensions and the static flag; unused slots abort.",
            "namespace dice { namespace hfe { namespace geom {",
            "struct ConsoleDecalProbe : IDecalTemplate {",
            "unsigned width = 0, height = 0, refreshes = 0; bool isStatic = false;"]
    bodies = {"setAnimationFrameWidth": "width = widthValue;", "getAnimationFrameWidth": "return width;",
              "setAnimationFrameHeight": "height = heightValue;", "getAnimationFrameHeight": "return height;",
              "setIsStatic": "this->isStatic = staticValue;", "getIsStatic": "return isStatic;",
              "refresh": "++refreshes;"}
    for result, method, params, const in methods:
        if method in ("setAnimationFrameWidth", "setAnimationFrameHeight", "setIsStatic"):
            params = params.rsplit(" ", 1)[0] + " " + {
                "setAnimationFrameWidth": "widthValue", "setAnimationFrameHeight": "heightValue",
                "setIsStatic": "staticValue"}[method]
        code.append(f"{result} {method}({params}) {const} override {{ {bodies.get(method, 'std::abort();')} }}")
    code.append("}; } } }")
    (output / "console_decal_probe.h").write_text("\n".join(code) + "\n")
    source = (root / "Code/BF2/Game/Objects/Game/PlayerControlObject.cpp").read_text()
    start = source.index("#if !DEDICATED", source.index("gameLogic->addPco(this);"))
    end = source.index("    setSleepTimeoutRecursive(this, 90);", start)
    (output / "console_ground_contact_init.h").write_text(
        "// [TEMP] Production init tail copied verbatim; preceding world setup is untested.\n"
        + source[start:end])
    header = (root / "Code/BF2/Game/IGame.h").read_text()
    header = re.sub(r"//[^\n]*", "", header)
    methods = re.findall(r"virtual\s+([^;{}]+?)\s+(\w+)\(([^()]*)\)\s*(const)?\s*= 0;", header)
    code = ["// [TEMP] Spawner/squad construction queries a game without server state.",
            "namespace dice { namespace hfe { struct ConsoleGameProbe : IGame {"]
    for result, method, params, const in methods:
        body = "return 0;" if method == "queryInterface" else "std::abort();"
        code.append(f"{result} {method}({params}) {const} override {{ {body} }}")
    code.append("}; } }")
    (output / "console_game_probe.h").write_text("\n".join(code) + "\n")
    header = (root / "Code/BF2/Game/IGameLogic.h").read_text()
    header = re.sub(r"//[^\n]*", "", header)
    methods = re.findall(r"virtual\s+([^;{}]+?)\s+(\w+)\(([^()]*)\)\s*(const)?\s*= 0;", header)
    code = ["// [TEMP] Only explicitly overridden console calls are permitted; unused slots abort.",
            "namespace dice { namespace hfe { struct ConsoleGameLogicProbe : IGameLogic {"]
    for result, method, params, const in methods:
        code.append(f"{result} {method}({params}) {const} override {{ std::abort(); }}")
    code.append("}; } }")
    (output / "console_game_logic_probe.h").write_text("\n".join(code) + "\n")
    header = (root / "Code/BF2/Geom/ParticleSystem/ParticleSystemManager.h").read_text()
    header = header[header.index("class IParticleSystemInstance\n"):header.index("// Common descriptor surface")]
    header = re.sub(r"//[^\n]*", "", header)
    methods = re.findall(r"virtual\s+([^;{}]+?)\s+(\w+)\(([^()]*)\)\s*(const)?\s*= 0;", header)
    code = ["// [TEMP] Records only the five effectTweak particle-property calls; unused slots abort.",
            "namespace dice { namespace hfe { namespace geom {",
            "struct ConsoleEffectProbe : IParticleSystemInstance {",
            "std::vector<std::pair<int, float>> writes;"]
    for result, method, params, const in methods:
        slot = int(method[8:]) if method.startswith("reserved") else -1
        body = f"writes.emplace_back({slot}, value);" if slot in (22, 24, 26, 30, 32) else "std::abort();"
        code.append(f"{result} {method}({params}) {const} override {{ {body} }}")
    code.append("}; } } }")
    (output / "console_effect_probe.h").write_text("\n".join(code) + "\n")
    header = (root / "Code/BF2/Game/Objects/IPlayer.h").read_text()
    header = re.sub(r"//[^\n]*", "", header)
    methods = re.findall(r"virtual\s+([^;{}]+?)\s+(\w+)\(([^()]*)\)\s*(const)?\s*= 0;", header)
    bodies = {
        "getName": "return name;",
        "setFlags": "writes.emplace_back(flags.set, flags.clear); word = flags.apply(word);",
        "testFlags": "return flags.test(word);",
        "getVehicle": "return vehicle;",
        "setVehicle": "this->vehicle = vehicle; inputId = seat; return accepted;",
    }
    code = ["// [TEMP] Models player identity, flags and vehicle dispatch; every unused query aborts.",
            "namespace dice { namespace hfe { namespace world {",
            "struct ConsolePlayerProbe : IPlayer {",
            "std::string name; unsigned word = 0; IObject* vehicle = 0; int inputId = 0; bool accepted = true;",
            "std::vector<std::pair<unsigned, unsigned>> writes;",
            "void addRef() override { std::abort(); } int getRef() override { std::abort(); }",
            "int release() override { std::abort(); } void* queryInterface(unsigned) const override { std::abort(); }"]
    for result, method, params, const in methods:
        code.append(f"{result} {method}({params}) {const} override {{ {bodies.get(method, 'std::abort();')} }}")
    code.append("}; } } }")
    (output / "console_player_probe.h").write_text("\n".join(code) + "\n")


def run_fixture(build, output, source, image="bf2_client", included_sources=(), arguments=()):
    build, output = build.resolve(), output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    descriptors(Path(__file__).resolve().parents[2], output)
    entries = json.loads((build / "compile_commands.json").read_text())
    objects = "bf2_client_objects.dir" if image == "bf2_client" else "bf2_engine_objects.dir"
    row = next(row for row in entries if row["file"].endswith("/Game/Main/BF2.cpp")
               and objects in row["command"])
    compile = shlex.split(row["command"])
    link = shlex.split((build / ("CMakeFiles/" + image + ".dir/link.txt")).read_text())
    if any("undefined" in arg or "multiply_defined" in arg for arg in link):
        raise RuntimeError("The fixture requires a strict input link")
    original = (build / compile[compile.index("-o") + 1]).resolve()
    renamed = output / "BF2.renamed-main.o"
    matches = [i for i, arg in enumerate(link) if arg.endswith("/Game/Main/BF2.cpp.o")]
    assert len(matches) == 1 and (build / link[matches[0]]).resolve() == original
    link[matches[0]] = str(renamed)
    # A fixture may include a production TU verbatim to reach its file-local operators.
    # Replace exactly that TU's object; keep the rest of the strict image link intact.
    for included in included_sources:
        matches = [i for i, arg in enumerate(link) if arg.endswith("/" + included + ".o")]
        assert len(matches) == 1, included
        del link[matches[0]]
    exe = output / source.stem
    link[link.index("-o") + 1] = str(exe)
    link = ["-Wl,-map," + str(output / (source.stem + ".map"))
            if arg.startswith("-Wl,-map,") else arg for arg in link]
    link.append(str(output / "fixture.o"))
    with (output / "build.log").open("w") as log:
        cmd = compile[:]
        cmd[cmd.index("-o") + 1] = str(renamed)
        cmd.append("-Dmain=bf2_fixture_unused_main")
        subprocess.run(cmd, cwd=build, stdout=log, stderr=subprocess.STDOUT, check=True)
        cmd = compile[:]
        cmd[cmd.index("-o") + 1] = str(output / "fixture.o")
        cmd[cmd.index("-c") + 1] = str(source.resolve())
        cmd.append("-I" + str(output))
        subprocess.run(cmd, cwd=build, stdout=log, stderr=subprocess.STDOUT, check=True)
        subprocess.run(link, cwd=build, stdout=log, stderr=subprocess.STDOUT, check=True)
    env = os.environ.copy()
    env["DYLD_LIBRARY_PATH"] = str(build / "bin_macos")
    with (output / "runtime.log").open("w") as log:
        command = [str(exe), "+noSound", "1", *arguments]
        if image == "bf2":
            command += ["+port", "16890"]
            root = Path(__file__).resolve().parents[2]
            command = ["/usr/bin/sandbox-exec", "-D", "REFERENCE=" + str(Path.home() / "Applications"),
                       "-f", str(root / "Code/Tests/macos_stage1a/offline.sb"),
                       "/usr/bin/env", "DYLD_LIBRARY_PATH=" + str(build / "bin_macos")] + command
        result = subprocess.run(command, cwd=output, env=env,
                                stdout=log, stderr=subprocess.STDOUT, timeout=30)
    print((output / "runtime.log").read_text(), end="")
    return result.returncode


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine-build", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    vehicle_scaffolding(Path(__file__).resolve().parents[2], output)
    result = run_fixture(args.engine_build, output / "value-streams",
                         Path(__file__).with_name("console_value_streams_runtime.cpp"),
                         included_sources=("Game/Objects/Game/ModuleWorldObjTemplGame.cpp",
                                           "Game/Utility/Vars.cpp"))
    if result:
        return result
    result = run_fixture(args.engine_build, output, Path(__file__).with_suffix(".cpp"))
    if result:
        return result
    dedicated = output / "tool-dedicated"
    dedicated.mkdir(exist_ok=True)
    vehicle_scaffolding(Path(__file__).resolve().parents[2], dedicated)
    result = run_fixture(args.engine_build, dedicated,
                         Path(__file__).with_name("console_tool_bindings_runtime.cpp"), "bf2")
    commands = subprocess.run([sys.executable, str(Path(__file__).with_name("console_commands_runtime.py")),
                               str(args.engine_build.resolve()), str(output / "commands")]).returncode
    return result or commands


if __name__ == "__main__":
    raise SystemExit(main())
