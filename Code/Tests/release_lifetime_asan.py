"""[TEMP] [CHOSEN, not recovered] Instrument the actual lifetime owners on macOS.

Reuse a built client's collaborators and strict link, replacing only StaticMesh and
ZipArchiveHandler with ASan objects. Rename the production entry point in a private
object. No game initialization, device, audio, sockets or content are involved.
"""
import argparse
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[2]
SOURCES = ("Code/BF2/Geom/StaticMesh.cpp", "Code/BF2/IO/File/ZipArchiveHandler.cpp")


def run(command, cwd):
    subprocess.run([str(x) for x in command], cwd=cwd, check=True)


def compile_source(database, build, relative, output, *, source=None, sanitize=True, extra=()):
    entry, = [row for row in database if Path(row["file"]).resolve() == ROOT / relative
              and ("bf2_renddx9_static.dir" if "/Geom/" in relative else
                   "bf2_client_objects.dir") in row.get("command", " ".join(row.get("arguments", [])))]
    arguments = entry.get("arguments") or shlex.split(entry["command"])
    command = []
    skip = False
    for argument in arguments:
        if skip:
            skip = False
            continue
        if argument in ("-o", "-MF", "-MT", "-MQ"):
            skip = True
        elif argument not in ("-c", "-MD", "-MMD", "-MP", entry["file"]):
            command.append(argument)
    if sanitize:
        command += ["-fsanitize=address", "-fno-omit-frame-pointer", "-O1"]
    command += list(extra) + ["-iquote", str((ROOT / relative).parent),
                             "-c", str(source or ROOT / relative), "-o", str(output)]
    run(command, entry["directory"])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", required=True, type=Path)
    parser.add_argument("--negative-control", choices=("mesh", "handler"))
    args = parser.parse_args()
    build = args.build_dir.resolve()
    scratch = build / "release_lifetime"
    scratch.mkdir(exist_ok=True)
    database = json.loads((build / "compile_commands.json").read_text())
    objects = []
    for relative, mode in zip(SOURCES, ("mesh", "handler")):
        source = ROOT / relative
        if args.negative_control == mode:
            # Change only the release return in a private full-TU copy. Production files stay intact.
            text = source.read_text()
            signature = ("int StaticMesh::release()" if mode == "mesh" else
                         "int ZipArchiveHandler::release()")
            start = text.index(signature)
            end = text.index("\n}", start)
            body = text[start:end]
            if body.count("return remaining;") != 1:
                raise RuntimeError("release body no longer has one saved-count return")
            text = text[:start] + body.replace("return remaining;", "return m_refCount;") + text[end:]
            source = scratch / Path(relative).name
            source.write_text(text)
        obj = scratch / (Path(relative).name + ".o")
        compile_source(database, build, relative, obj, source=source)
        objects.append(obj)
    entry = scratch / "entry.o"
    compile_source(database, build, "Code/BF2/Game/Main/BF2.cpp", entry,
                   sanitize=False, extra=("-Dmain=bf2_unused_client_entry",))
    fixture = scratch / "fixture.o"
    compile_source(database, build, SOURCES[0], fixture,
                   source=ROOT / "Code/Tests/release_lifetime_runtime.cpp",
                   extra=("-I" + str(ROOT / "Code/BF2/External/zlib-1.2.3"),
                          "-I" + str(ROOT / "Code/BF2/External/zlib-1.2.3/contrib/minizip")))

    archive = scratch / "renderer.a"
    shutil.copyfile(build / "libbf2_renddx9_static.a", archive)
    members = subprocess.check_output(["ar", "-t", str(archive)], text=True).splitlines()
    if members.count("StaticMesh.cpp.o") != 1:
        raise RuntimeError("expected exactly one StaticMesh object in the renderer archive")
    run(["ar", "-d", archive, "StaticMesh.cpp.o"], build)
    run(["ar", "-rs", archive, objects[0]], build)

    link = shlex.split((build / "CMakeFiles/bf2_client.dir/link.txt").read_text())
    architecture = []
    for i, argument in enumerate(link):
        if argument in ("-arch", "-isysroot"):
            architecture += link[i:i + 2]
        elif argument.startswith("-mmacosx-version-min="):
            architecture.append(argument)
    renderer = scratch / "renderer.o"
    run([link[0], *architecture, "-r", "-nostdlib", "-o", renderer,
         "-Wl,-force_load," + str(archive),
         "-Wl,-unexported_symbols_list," + str(ROOT / "Code/StaticPlugins/image-private-symbols.txt")], build)
    replacements = {
        "CMakeFiles/bf2_client_objects.dir/Code/BF2/Game/Main/BF2.cpp.o": entry,
        "CMakeFiles/bf2_client_objects.dir/Code/BF2/IO/File/ZipArchiveHandler.cpp.o": objects[1],
        "StaticPlugins/bf2_renddx9_static_prelinked.o": renderer,
    }
    for old in replacements:
        if link.count(old) != 1:
            raise RuntimeError("expected exactly one link input: " + old)
    link = [str(replacements.get(item, item)) for item in link if not item.startswith("-Wl,-map,")]
    output = build / "bin_macos/bf2_release_lifetime_asan"
    if args.negative_control:
        output = output.with_name(output.name + "_" + args.negative_control)
    link[link.index("-o") + 1] = str(output)
    run(link + [str(fixture), "-fsanitize=address"], build)
    if args.negative_control:
        environment = dict(os.environ, ASAN_OPTIONS="detect_leaks=0:halt_on_error=1:abort_on_error=0",
                           BF2_RENDDX9_FRONTIER="abort")
        result = subprocess.run([str(output), args.negative_control, "+noSound", "1"],
                                cwd=build, env=environment, text=True, capture_output=True)
        log = scratch / ("negative_" + args.negative_control + ".log")
        log.write_text(result.stdout + result.stderr)
        if result.returncode == 0 or "ERROR: AddressSanitizer: heap-use-after-free" not in result.stderr:
            raise RuntimeError("negative control did not expose heap-use-after-free; see " + str(log))
        print("PASS: pre-fix " + args.negative_control + " rejected with ASan heap-use-after-free")
    else:
        print("Built ASan lifetime fixture: " + str(output))
    # Keep executables/logs; private full-TU copies and intermediate archives are reproducible.
    for temporary in (*objects, entry, fixture, archive, renderer,
                      scratch / "StaticMesh.cpp", scratch / "ZipArchiveHandler.cpp"):
        temporary.unlink(missing_ok=True)


if __name__ == "__main__":
    main()
