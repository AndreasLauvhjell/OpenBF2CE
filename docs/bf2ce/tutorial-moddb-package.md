# Tutorial: the ModDB package tool

`tools/make-moddb-zip.ps1` assembles the ZIP that a user drags into the Battlefield 2 folder. The ZIP has no OpenBF2 program files and no retail file. The user builds OpenBF2 from the source with the included bat files. The script builds nothing, downloads nothing, uploads nothing and never pushes. It deletes only its own `stage` folder.

## Steps

1. Open PowerShell in the repository root.
2. Run `powershell -File tools\make-moddb-zip.ps1`. The defaults point to folders on the author's computer.
3. To use other folders, pass `-Mod <mod folder>`, `-OpenAL <OpenAL Soft folder>`, `-Out <output folder>` and `-Name <zip name>`.
4. The OpenAL Soft folder must hold `bin\Win32\soft_oal.dll`, `COPYING` and `LICENSE-pffft`.

## What is in the ZIP

- `OpenAL32.dll` and `alsoft.ini` (OpenAL Soft with HRTF).
- `mods\bf2ce-base\` (the mod).
- Three bat files: build from source, play (client), server.
- `bf2ce-licenses\` and `README-BF2CE.txt`.

## Turn it off

There is nothing to turn off. The tool runs only when you start it.

## Verify that it works

Open the ZIP in `-Out`. Check the list above. Unpack it into a test folder (not your real game folder) and read `README-BF2CE.txt`.

## Known issues

- The script was not run in this session, so the output was **not checked now (unverified)**.
- The defaults are fixed paths on one computer.
- The GitHub release workflow (`release-bf2cebase.yml`) is the intended way to build a package; this tool is only for the ModDB ZIP.
