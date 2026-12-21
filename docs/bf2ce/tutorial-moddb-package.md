# Tutorial: the ModDB package tool

`tools/make-moddb-zip.ps1` assembles the ZIP that a user drags into the Battlefield 2 folder. The ZIP has no OpenBF2 program files and no retail file. The user gets the programs from the GitHub release (`openbf2\client`, `openbf2\server`, x64) and does not build anything. Before the release the user built OpenBF2 from the source with the included bat files. The script builds nothing, downloads nothing, uploads nothing and never pushes. It deletes only its own `stage` folder.

## Steps

1. Open PowerShell in the repository root.
2. Run `powershell -File tools\make-moddb-zip.ps1`. The defaults point to folders on the author's computer.
3. To use other folders, pass `-Mod <mod folder>`, `-OpenAL <OpenAL Soft folder>`, `-Out <output folder>` and `-Name <zip name>`.
4. The OpenAL Soft folder must hold `bin\Win32\soft_oal.dll`, `COPYING` and `LICENSE-pffft`.

## What is in the ZIP

- `OpenAL32.dll` and `alsoft.ini` (OpenAL Soft with HRTF).
- `mods\bf2ce-base\` (the mod).
- Two optional bat files that start the release programs: `2 Play BF2CE (edit me).bat` (client, `openbf2\client\BF2.exe`) and `3 Server BF2CE (edit me).bat` (`openbf2\server\bf2_w64ded.exe`). You can start the programs directly with `+modPath mods/bf2ce-base`. The old build bat is left out unless you pass `-IncludeBuildBat`.
- `bf2ce-licenses\` and `README-BF2CE.txt`.

## Turn it off

There is nothing to turn off. The tool runs only when you start it.

## Verify that it works

Open the ZIP in `-Out`. Check the list above. Unpack it into a test folder (not your real game folder) and read `README-BF2CE.txt`.

## Known issues

- The script was not run in this session, so the output was **not checked now (unverified)**.
- The defaults are fixed paths on one computer.
- The GitHub release workflow (`release-bf2cebase.yml`) is the intended way to build a package; this tool is only for the ModDB ZIP.

## Other mods

Another mod works with the OpenBF2 programs when you start with `+modPath mods/<mod>`. The mod folder needs the normal Battlefield 2 mod files (`Mod.desc`, archive lists, content). OpenBF2 settings are optional: `mods/<mod>/Settings/openbf2-clientsettings.con` (client) and `mods/<mod>/Settings/openbf2-serversettings.con` (server). Without them every feature runs with its default value (30 Hz, `retail` network profile on the server).
