# Tutorial: the ModDB package tool

`tools/make-moddb-zip.ps1` assembles the ZIP that a user drags into the Battlefield 2 folder. The ZIP has no OpenBF2 program files and no retail file. The user gets the programs from the GitHub release (`openbf2\client`, `openbf2\server`, x64) and does not build anything. Before the release the user built OpenBF2 from the source with the included bat files. The script builds nothing, downloads nothing, uploads nothing and never pushes. It deletes only its own `stage` folder.

## Use BF2CE in another mod

- Start the programs with `+modPath mods/<your mod>`. They work with any mod folder.
- Optional: copy `openbf2-clientsettings.con` and `openbf2-serversettings.con` from `mods/bf2ce-base/Settings` (a comment above every setting) into `mods/<your mod>/Settings`. They are loose files, so a server content check does not see them. The client reads its file at start and after each level load (`ClientSettingsFile.cpp:18`). The server reads its file at start (`NetTuning.cpp:525`).
- Without them the defaults apply: the server runs at 30 Hz with the `retail` network profile. On the client the OpenBF2 features are on (multithreading, finer mouse steps, HUD pointer, blood sync). Raw mouse is off: start the client with `+rawMouse 1`.
- Tick rate above 30 Hz: set `openbf2.sv.tickRate` in the server file and keep `openbf2.sv.netProfile openbf2`. Only OpenBF2 clients of the same build can join.
- HRTF is not part of a mod: `alsoft.ini` in the Battlefield 2 folder and `BF2OpenAL.dll` in `openbf2\client` (comes with the release).
- Nothing else in the mod is needed for these features. **Not verified:** that the HUD and font changes of `bf2ce-base` need nothing from its mod folder.
- Do not change anything in `mods/bf2` if you want to join normal servers.

## Steps

1. Open PowerShell in the repository root.
2. Run `powershell -File tools\make-moddb-zip.ps1`. The defaults point to folders on the author's computer.
3. To use other folders, pass `-Mod <mod folder>`, `-OpenAL <OpenAL Soft folder>`, `-Out <output folder>` and `-Name <zip name>`.
4. The OpenAL Soft folder must hold `bin\Win32\soft_oal.dll`, `COPYING` and `LICENSE-pffft`.

## What is in the ZIP

- `OpenAL32.dll` and `alsoft.ini` (OpenAL Soft with HRTF).
- `mods\bf2ce-base\` (the mod).
- The programs come from the GitHub release; this ZIP has no start files. Start them directly with `+modPath mods/bf2ce-base`.
- `bf2ce-licenses\` and `README-BF2CE.txt`.

## Turn it off

There is nothing to turn off. The tool runs only when you start it.

## Verify that it works

Open the ZIP in `-Out`. Check the list above. Unpack it into a test folder (not your real game folder) and read `README-BF2CE.txt`.

## Known issues

- The script was not run in this session, so the output was **not checked now (unverified)**.
- The defaults are fixed paths on one computer.
- The GitHub release workflow (`release-bf2cebase.yml`) is the intended way to build a package; this tool is only for the ModDB ZIP.

