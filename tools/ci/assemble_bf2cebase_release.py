#!/usr/bin/env python3
"""Assembles the BF2CE base program ZIP from the per-role ZIPs of package_release.py.

Only Windows x64 program files are packed (no mod folder, no start files, no game data):
  openbf2/client/         x64 client, plugins, BF2OpenAL.dll (OpenAL Soft), runtime DLLs, licenses
  openbf2/server/         x64 dedicated server and AI library
  bf2ce-licenses/, README-BF2CE.txt
Beside the ZIP: the OpenAL Soft source tarball (LGPL) and a .sha256 for each file.
The ModDB ZIP (data files: HRTF settings and the mod folder bf2ce-base) is published separately on ModDB;
it is not part of this script.
The script builds and signs nothing and contacts no server."""

import argparse
import hashlib
import shutil
import sys
import zipfile
from pathlib import Path

README = """BF2CE base programs {version}
==============================
Windows 64-bit client and dedicated server of OpenBF2 (program files only), with OpenAL Soft.
Built by GitHub Actions from {source}
This ZIP has no game file, no mod folder and no start file. You need your own Battlefield 2 1.50.
This project is not made or approved by EA or DICE. The programs are not signed.

Use
  1. Unpack this ZIP into your Battlefield 2 folder (it makes the folder openbf2).
     DO NOT OVERWRITE YOUR BATTLEFIELD 2 FOLDER. Never copy these x64 files over your retail BF2.exe
     or DLLs: that mixes 32-bit and 64-bit files (the retail 32-bit d3dx9_24/25.dll may be loaded by
     the 64-bit client instead of the 64-bit ones; likely, not confirmed). Keep the folder openbf2 as
     shipped. If you already overwrote retail files, repair or reinstall Battlefield 2.
     The client finds the game data (mods/..., levels) through the working folder, not the folder of
     BF2.exe. Start it with the Battlefield 2 folder as working folder (shortcut: "Start in" = the
     Battlefield 2 folder). Checked in test starts: cd to the Battlefield 2 folder, BF2.exe run from a
     different folder: works. Not tested: starting without that working folder.
  2. Get the data files (mod folder bf2ce-base, HRTF settings) from the ModDB package (published separately on ModDB) and unpack them
     into the same folder.
  3. The client needs the 64-bit d3dx9_24.dll and d3dx9_25.dll. Install the "DirectX End-User Runtime
     (June 2010)" from Microsoft. Both 64-bit DLLs are needed. They are not in this ZIP.
     If the game crashes right after you choose a map, check this first (likely cause, not confirmed).
     Send openbf2\\client\\RendDX9Rebuilt.log, the bf2_v*.dmp file and the Event Viewer entry
     "Faulting module name".
  4. Start openbf2\\client\\BF2.exe or openbf2\\server\\bf2_w64ded.exe with +modPath mods/bf2ce-base.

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
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--version", required=True)
    parser.add_argument("--revision", required=True)
    parser.add_argument("--repository", required=True)
    args = parser.parse_args()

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

    licenses = stage / "bf2ce-licenses"
    licenses.mkdir(parents=True, exist_ok=True)
    notice = stage / "openbf2/client/licenses/OpenAL-Soft-COPYING.txt"
    if notice.is_file():
        shutil.copyfile(notice, licenses / "OpenAL-Soft-COPYING.txt")
    (stage / "README-BF2CE.txt").write_text(README.format(version=args.version, source=source),
                                            encoding="ascii", newline="\r\n")

    name = "bf2cebase-{}-windows-x64-programs".format(args.version)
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
