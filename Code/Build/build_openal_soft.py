#!/usr/bin/env python3
"""Build every client's OpenAL Soft from the same pinned release and patches.

[CHOSEN, not recovered] The native clients use one EAX-enabled provider and patch set
(docs/ci-releases.md). Windows builds BF2OpenAL.dll with MSVC/Ninja; Linux builds libopenal.so.1
with its native compiler/Makefiles; macOS builds libopenal.1.dylib with AppleClang/Makefiles and
requires CoreAudio. macOS supports thin or universal builds at the client's deployment target.
Run Windows builds inside the target MSVC developer environment. All builds need CMake and git.

Outputs in --stage-dir: the library, COPYING, BUILD.txt (version, source, patches, options), the
exact source tarball and the patches. With --client-dir the library is also copied there. A stage
directory whose BUILD.txt matches this script's pins is reused as it is (the CI cache).
"""

import argparse
import hashlib
import json
import os
import re
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import urllib.request

VERSION = "1.25.2"
TARBALL = "openal-soft-{}.tar.bz2".format(VERSION)
URL = "https://openal-soft.org/openal-releases/" + TARBALL
# The official tarball; its contents match the upstream tag 1.25.2 (github.com/kcat/openal-soft).
SHA256 = "1dbaac44e7579d5bc8847ca8db4b2e8b9fd3961041f35ee20def4958301e1089"

# [CHOSEN, not recovered] Source patches, applied in this order with `git apply -p1` inside the
# extracted tree. 0001: Creative's OpenAL never sent a multi-channel source to the EAX environment
# (BF2OpenAL.dll 0x100464D0 forces Room/RoomHF to -10000 mB for it in the software mixer;
# 0x1001B110 plays it as a 2D DirectSound buffer with no active FX slot); without it the menu
# music, a stereo stream, picks up the indoor reverb (issue 82).
PATCH_DIR = Path(__file__).resolve().parent / "openal-soft-patches"
PATCHES = ["0001-eax-no-sends-for-multichannel-sources.patch",
           "0002-coreaudio-callback-diagnostic.patch"]

# Shared library with the legacy EAX extensions BF2's "+ EAX" providers ask for, the static MSVC
# runtime (no VC++ redistributable needed for this DLL), and no utilities, examples or tests.
# FORCE_STATIC_VCRT is OpenAL Soft's own switch; CMAKE_MSVC_RUNTIME_LIBRARY covers CMake's runtime
# abstraction (policy CMP0091), under which the switch's flag rewrite finds nothing to rewrite.
CMAKE_OPTIONS = [
    "-DCMAKE_BUILD_TYPE=Release",
    "-DLIBTYPE=SHARED",
    "-DALSOFT_EAX=ON",
    "-DFORCE_STATIC_VCRT=ON",
    "-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded",
    "-DALSOFT_UTILS=OFF",
    "-DALSOFT_NO_CONFIG_UTIL=ON",
    "-DALSOFT_EXAMPLES=OFF",
    "-DALSOFT_TESTS=OFF",
    "-DALSOFT_INSTALL=OFF",
    "-DALSOFT_UPDATE_BUILD_VERSION=OFF",
    "-DALSOFT_ENABLE_MODULES=OFF",
]


def library_name(platform):
    return {"windows": "BF2OpenAL.dll", "linux": "libopenal.so.1", "macos": "libopenal.1.dylib"}[platform]


def cmake_options(platform, arch, deployment_target="11.0"):
    options = list(CMAKE_OPTIONS)
    if platform != "windows":
        options = [x for x in options if not x.startswith(("-DFORCE_STATIC_VCRT=", "-DCMAKE_MSVC_RUNTIME_LIBRARY="))]
        # [CHOSEN, not recovered] Only the native device backends; Null and loopback are
        # always built by upstream and allow device-free checks.
        enabled = ("COREAUDIO",) if platform == "macos" else ("ALSA", "PULSEAUDIO")
        for backend in ("COREAUDIO", "ALSA", "PULSEAUDIO", "PIPEWIRE", "JACK", "OSS", "SOLARIS",
                        "SNDIO", "PORTAUDIO", "OBOE", "OPENSL", "SDL2", "SDL3", "WAVE"):
            options.append("-DALSOFT_BACKEND_{}={}".format(backend, "ON" if backend in enabled else "OFF"))
        options += ["-DALSOFT_SEARCH_INSTALL_DATADIR=OFF", "-DCMAKE_CXX_SCAN_FOR_MODULES=OFF"]
    if platform == "macos":
        options += ["-DALSOFT_REQUIRE_COREAUDIO=ON", "-DCMAKE_OSX_SYSROOT=macosx",
                    "-DCMAKE_OSX_ARCHITECTURES=" + ("arm64;x86_64" if arch == "universal" else arch),
                    "-DCMAKE_OSX_DEPLOYMENT_TARGET=" + deployment_target,
                    "-DCMAKE_INSTALL_NAME_DIR=@rpath"]
    return options


def build_info(arch, platform="windows", deployment_target="11.0", compiler=None):
    changes = ", ".join("{} (SHA-256 {})".format(name, sha256(PATCH_DIR / name)) for name in PATCHES)
    return ("OpenAL Soft {version}\n"
            "Source: {url}\n"
            "Source SHA-256: {sha}\n"
            "Source changes: {changes}\n"
            "Target platform: {platform} {arch}\n"
            "Built with: {toolchain} {arch}, CMake/{generator}, target OpenAL ({library})\n"
            "CMake options: {options}\n").format(version=VERSION, url=URL, sha=SHA256, arch=arch,
                                                 changes=changes or "none",
                                                 platform=platform,
                                                 toolchain=compiler or ("MSVC" if platform == "windows" else "native C++"),
                                                 generator="Ninja" if platform == "windows" else "Unix Makefiles",
                                                 library="OpenAL32.dll renamed BF2OpenAL.dll" if platform == "windows" else library_name(platform),
                                                 options=" ".join(cmake_options(platform, arch, deployment_target)))


def cmake_compiler(build):
    """Read the compiler identity CMake detected, rather than infer it from the host OS."""
    version = json.loads(subprocess.check_output(["cmake", "-E", "capabilities"], text=True))["version"]["string"]
    path = build / "CMakeFiles" / version / "CMakeCXXCompiler.cmake"
    if not path.is_file():
        sys.exit("Missing CMake {} C++ compiler record: {}".format(version, path))
    record = path.read_text()
    def value(name):
        match = re.search(r'set\(' + name + r' "([^"]+)"\)', record)
        if not match:
            sys.exit("CMake did not record {}".format(name))
        return match.group(1)
    return value("CMAKE_CXX_COMPILER_ID") + " " + value("CMAKE_CXX_COMPILER_VERSION")


def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def fetch(path):
    if not path.is_file() or sha256(path) != SHA256:
        print("Downloading", URL)
        with urllib.request.urlopen(URL, timeout=120) as response, path.open("wb") as out:
            shutil.copyfileobj(response, out)
    actual = sha256(path)
    if actual != SHA256:
        path.unlink()
        sys.exit("{}: SHA-256 {} does not match the pinned {}".format(TARBALL, actual, SHA256))


def extract(tarball, destination):
    root = destination.resolve()
    with tarfile.open(tarball, "r:bz2") as archive:
        for member in archive.getmembers():
            target = (root / member.name).resolve()
            if root not in target.parents and target != root:
                sys.exit("{}: unexpected path {}".format(TARBALL, member.name))
            if not (member.isfile() or member.isdir()):
                sys.exit("{}: unexpected entry type for {}".format(TARBALL, member.name))
        archive.extractall(root)
    return root / "openal-soft-{}".format(VERSION)


def patched_files(patch, source):
    """The files a -p1 unified diff changes, below source; each must exist."""
    files = []
    for line in patch.read_text(encoding="utf-8").splitlines():
        if line.startswith("+++ "):
            name = line[4:].split("\t")[0].strip()
            if not name.startswith("b/"):
                sys.exit("{}: expected a b/ path, found {}".format(patch.name, name))
            path = source / name[2:]
            if not path.is_file():
                sys.exit("{}: {} is not in the source tree".format(patch.name, name[2:]))
            files.append(path)
    return files


def check_runtime(dll):
    """The DLL must not need the VC++ redistributable (static runtime)."""
    if not shutil.which("dumpbin"):
        print("dumpbin not on PATH; runtime dependency check skipped")
        return
    listing = subprocess.run(["dumpbin", "/nologo", "/dependents", str(dll)], check=True,
                             capture_output=True, text=True).stdout
    print(listing)
    for name in ("VCRUNTIME", "MSVCP", "api-ms-win-crt-", "ucrtbase"):
        if name.lower() in listing.lower():
            sys.exit("{}: depends on the shared MSVC runtime ({})".format(dll.name, name))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--platform", choices=("windows", "linux", "macos"), default="windows")
    parser.add_argument("--arch", choices=("x86", "x64", "x86_64", "arm64", "universal"), required=True,
                        help="target architecture; Linux uses a native compiler, macOS can cross-compile")
    parser.add_argument("--stage-dir", type=Path, required=True)
    parser.add_argument("--work-dir", type=Path, required=True)
    parser.add_argument("--client-dir", type=Path)
    parser.add_argument("--tarball", type=Path, help="use this checksum-verified local archive without downloading")
    parser.add_argument("--deployment-target", default="11.0")
    parser.add_argument("--jobs", type=int, default=2)
    args = parser.parse_args()

    valid_arches = {"windows": ("x86", "x64"), "linux": ("x86_64", "arm64"),
                   "macos": ("x86_64", "arm64", "universal")}
    if args.arch not in valid_arches[args.platform] or args.jobs < 1:
        parser.error("Use a platform-compatible architecture and positive --jobs")
    stage = args.stage_dir.resolve()
    args.work_dir = args.work_dir.resolve()
    library = library_name(args.platform)
    compiler = None
    if (stage / "BUILD.txt").is_file():
        recorded = (stage / "BUILD.txt").read_text()
        match = re.search(r"^Built with: (.+) " + re.escape(args.arch) + r", CMake/", recorded, re.M)
        if match:
            compiler = match.group(1)
    info = build_info(args.arch, args.platform, args.deployment_target, compiler)
    staged = all((stage / name).is_file()
                 for name in [library, "COPYING", "BUILD.txt", TARBALL] + PATCHES)
    if (staged and (stage / "BUILD.txt").read_text() == info and sha256(stage / TARBALL) == SHA256
            and all(sha256(stage / p) == sha256(PATCH_DIR / p) for p in PATCHES)):
        print("Reusing", stage)
    else:
        if PATCHES and not shutil.which("git"):
            sys.exit("git is not on PATH; it applies Code/Build/openal-soft-patches/ (install Git for Windows "
                     "or run from a prompt that has it)")
        args.work_dir.mkdir(parents=True, exist_ok=True)
        tarball = args.work_dir / TARBALL
        if args.tarball:
            if sha256(args.tarball) != SHA256:
                sys.exit("Local archive does not match the pinned SHA-256")
            if args.tarball.resolve() != tarball:
                shutil.copyfile(args.tarball, tarball)
        else:
            fetch(tarball)
        source = extract(tarball, args.work_dir / "src")
        # The ceiling keeps `git apply` from treating the source tree as part of a checkout the
        # work directory may sit in (where it can skip paths it considers outside it); the content
        # check catches a patch git reports as applied that changed nothing.
        env = dict(os.environ, GIT_CEILING_DIRECTORIES=str(source.parent.resolve()))
        for name in PATCHES:
            before = {path: path.read_bytes() for path in patched_files(PATCH_DIR / name, source)}
            result = subprocess.run(["git", "apply", "--verbose", "-p1", str(PATCH_DIR / name)],
                                    cwd=str(source), env=env)
            if result.returncode != 0:
                sys.exit("{}: does not apply to {}".format(name, source))
            unchanged = [str(path) for path, data in before.items() if path.read_bytes() == data]
            if not before or unchanged:
                sys.exit("{}: git apply reported success but left {} unchanged".format(
                    name, ", ".join(unchanged) or "every file"))
        build = args.work_dir / "build"
        compilers = ["-DCMAKE_C_COMPILER=cl", "-DCMAKE_CXX_COMPILER=cl"] if args.platform == "windows" else []
        subprocess.run(["cmake", "-S", str(source), "-B", str(build), "-G",
                        "Ninja" if args.platform == "windows" else "Unix Makefiles"] + compilers
                       + cmake_options(args.platform, args.arch, args.deployment_target),
                       check=True)
        compiler = cmake_compiler(build)
        if args.platform == "linux":
            system = next((build / "CMakeFiles").glob("*/CMakeSystem.cmake")).read_text()
            processor = re.search(r'set\(CMAKE_SYSTEM_PROCESSOR "([^"]+)"\)', system)
            actual = {"aarch64": "arm64", "AMD64": "x86_64"}.get(processor.group(1), processor.group(1)) if processor else None
            if actual != args.arch:
                sys.exit("Native compiler architecture {} does not match --arch {}".format(actual, args.arch))
        info = build_info(args.arch, args.platform, args.deployment_target, compiler)
        subprocess.run(["cmake", "--build", str(build), "--target", "OpenAL", "-j", str(args.jobs)], check=True)
        dll = build / ("OpenAL32.dll" if args.platform == "windows" else library)
        if not dll.is_file():
            sys.exit("{} was not built in {}".format(library, build))
        if args.platform == "windows":
            check_runtime(dll)
        stage.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(dll, stage / library)
        shutil.copyfile(source / "COPYING", stage / "COPYING")
        shutil.copyfile(tarball, stage / TARBALL)
        for name in PATCHES:
            shutil.copyfile(PATCH_DIR / name, stage / name)    # LGPL: the changes ship with the DLL
        (stage / "BUILD.txt").write_text(info)
    if args.client_dir:
        args.client_dir.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(stage / library, args.client_dir / library)
        print("Staged", args.client_dir / library)


if __name__ == "__main__":
    main()
