#!/usr/bin/env python3
"""Assembles the BF2CE base release ZIP from the per-role ZIPs of package_release.py.

Layout (the user drags the folder content into the Battlefield 2 folder; no retail file is replaced):
  mods/bf2ce-base/        the mod
  openbf2/client/         x64 client, plugins, BF2OpenAL.dll (OpenAL Soft), runtime DLLs, licenses
  openbf2/server/         x64 dedicated server and AI library
  alsoft.ini              OpenAL Soft settings (HRTF)
  Play / Server .bat      start files
  bf2ce-licenses/, README-BF2CE.txt
Beside the ZIP: the OpenAL Soft source tarball (LGPL) and a .sha256 for each file.
The script builds and signs nothing and contacts no server."""

import argparse
import hashlib
import shutil
import sys
import zipfile
from pathlib import Path

ALSOFT_INI = """# OpenAL Soft settings for BF2CE. This file makes HRTF (3D sound for headphones) active.
# Speakers instead of headphones: delete this file.
[general]
channels = stereo
stereo-mode = headphones
stereo-encoding = hrtf
"""

PLAY_BAT = """@echo off
rem Starts the BF2CE base client. Keep this file in your Battlefield 2 folder.
rem ===== Change the values after the "=" sign. Empty = not used. =====
set "MOD=bf2ce-base"
rem 1 = window, 0 = full screen:
set "WINDOWED=1"
set "WIDTH=1600"
set "HEIGHT=900"
rem Join a server at start:
set "SERVER="
set "PORT="
rem Anything else, for example: +noSound 1
set "EXTRA="
rem ===== No changes needed below this line. =====
set "ALSOFT_CONF=%~dp0alsoft.ini"
cd /d "%~dp0"
if not exist "%~dp0openbf2\\client\\BF2.exe" (echo BF2.exe not found in openbf2\\client & pause & exit /b 1)
set "ARGS=+modPath mods/%MOD%"
if "%WINDOWED%"=="1" set "ARGS=%ARGS% +fullscreen 0 +szx %WIDTH% +szy %HEIGHT%"
if not "%SERVER%"=="" set "ARGS=%ARGS% +joinServer %SERVER%"
if not "%PORT%"=="" set "ARGS=%ARGS% +port %PORT%"
"%~dp0openbf2\\client\\BF2.exe" %ARGS% %EXTRA% %*
"""

SERVER_BAT = """@echo off
rem Starts the BF2CE base dedicated server. Keep this file in your Battlefield 2 folder.
rem ===== Change the values after the "=" sign. Empty = not used. =====
set "MOD=bf2ce-base"
rem Network port (UDP):
set "PORT=16568"
rem Maximum number of players:
set "PLAYERS="
rem Server options: mods\\bf2ce-base\\Settings\\ServerSettings.con
rem Tick rate: mods\\bf2ce-base\\Settings\\openbf2-serversettings.con
rem With a tick rate above 30, unmodified retail clients can not join.
set "EXTRA="
rem ===== No changes needed below this line. =====
cd /d "%~dp0"
if not exist "%~dp0openbf2\\server\\bf2_w64ded.exe" (echo bf2_w64ded.exe not found in openbf2\\server & pause & exit /b 1)
set "ARGS=+modPath mods/%MOD% +config mods/%MOD%/Settings/ServerSettings.con +mapList mods/%MOD%/Settings/maplist.con"
if not "%PORT%"=="" set "ARGS=%ARGS% +port %PORT%"
if not "%PLAYERS%"=="" set "ARGS=%ARGS% +maxPlayers %PLAYERS%"
"%~dp0openbf2\\server\\bf2_w64ded.exe" %ARGS% %EXTRA% %*
pause
"""

README = """BF2CE base {version}
====================
Windows 64-bit client and dedicated server of OpenBF2 with the bf2ce-base mod and OpenAL Soft.
Built by GitHub Actions from {source}
You need your own Battlefield 2 1.50. This ZIP has no game file from it.
This project is not made or approved by EA or DICE. The programs are not signed.

Install
  1. Drag everything in this ZIP into your Battlefield 2 folder. No original file is replaced.
  2. The client needs the 64-bit d3dx9_25.dll (DirectX 9 files, April 2005). It is not in this ZIP.
     Put it in openbf2\\client. See the OpenBF2 documentation (docs\\ci-releases.md).
  3. Start "Play BF2CE.bat" (client) or "Server BF2CE.bat" (server). Both are text files you can edit.
  Sound: alsoft.ini turns on HRTF (headphones). Delete it for speakers.

Licenses: bf2ce-licenses\\ and openbf2\\*\\licenses\\.
OpenAL Soft (LGPL) is BF2OpenAL.dll in openbf2\\client. Its exact source is the file
openal-soft-*.tar.bz2 that is published beside this ZIP.
Program source: {source}
"""


def sha256(path):
    digest = hashlib.sha256()
    with open(path, "rb") as handle:
        for block in iter(lambda: handle.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--packages", type=Path, required=True, help="package_release.py output folder")
    parser.add_argument("--mod", type=Path, required=True, help="folder of the bf2ce-base mod")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--version", required=True)
    parser.add_argument("--revision", required=True)
    parser.add_argument("--repository", required=True)
    args = parser.parse_args()

    if not (args.mod / "Mod.desc").is_file():
        sys.exit("Missing mod: " + str(args.mod / "Mod.desc"))
    tarballs = sorted(args.packages.glob("openal-soft-*.tar.bz2"))
    if len(tarballs) != 1:
        sys.exit("Expected one OpenAL Soft source tarball in {}, found {}".format(args.packages, len(tarballs)))
    source = "https://github.com/{}/tree/{}".format(args.repository, args.revision)

    stage = args.output / "stage"
    if stage.exists():
        shutil.rmtree(stage)
    for role, target in (("client", "openbf2/client"), ("server", "openbf2/server")):
        archive = args.packages / "openbf2-windows-x64-{}.zip".format(role)
        if not archive.is_file():
            sys.exit("Missing package: " + str(archive))
        with zipfile.ZipFile(archive) as zf:
            prefix = "openbf2-windows-x64-{}/".format(role)
            for name in zf.namelist():
                if not name.startswith(prefix) or name.endswith("/"):
                    continue
                destination = stage / target / name[len(prefix):]
                destination.parent.mkdir(parents=True, exist_ok=True)
                with zf.open(name) as src, open(destination, "wb") as dst:
                    shutil.copyfileobj(src, dst)
    for required in ("openbf2/client/BF2.exe", "openbf2/client/BF2OpenAL.dll", "openbf2/server/bf2_w64ded.exe"):
        if not (stage / required).is_file():
            sys.exit("Package lacks " + required)

    skip = {".log", ".pyc", ".bak", ".orig"}
    for path in args.mod.rglob("*"):
        if path.is_file() and path.suffix not in skip and not {"Logs", "cache", "__pycache__"} & set(path.parts):
            destination = stage / "mods/bf2ce-base" / path.relative_to(args.mod)
            destination.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(path, destination)

    licenses = stage / "bf2ce-licenses"
    licenses.mkdir(parents=True, exist_ok=True)
    notice = stage / "openbf2/client/licenses/OpenAL-Soft-COPYING.txt"
    if notice.is_file():
        shutil.copyfile(notice, licenses / "OpenAL-Soft-COPYING.txt")
    (stage / "alsoft.ini").write_text(ALSOFT_INI, encoding="ascii", newline="\r\n")
    (stage / "Play BF2CE.bat").write_text(PLAY_BAT, encoding="ascii", newline="\r\n")
    (stage / "Server BF2CE.bat").write_text(SERVER_BAT, encoding="ascii", newline="\r\n")
    (stage / "README-BF2CE.txt").write_text(README.format(version=args.version, source=source),
                                            encoding="ascii", newline="\r\n")

    name = "bf2cebase-{}-windows-x64".format(args.version)
    zip_path = args.output / (name + ".zip")
    with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for path in sorted(stage.rglob("*")):
            if path.is_file():
                archive.write(path, path.relative_to(stage).as_posix())
    shutil.rmtree(stage)
    tarball = args.output / tarballs[0].name
    shutil.copyfile(tarballs[0], tarball)
    for path in (zip_path, tarball):
        path.with_name(path.name + ".sha256").write_text(
            "{}  {}\n".format(sha256(path), path.name), encoding="ascii")
        print(path)


if __name__ == "__main__":
    main()
