# BF2CE base (`bf2cebase`)

`bf2cebase` is a clean starting point for OpenBF2: kr4uzi's rebuild at `f8cd6928e` plus a fixed set of
client, server and network improvements. Every improvement can be switched off with a console command, so
the game can behave like Battlefield 2 1.50 again. The mod `mods/bf2ce-base` (not in the repository) holds only the OpenBF2 settings
files and the retail English text; everything else falls back to `mods/bf2`.

`[CHOSEN, not recovered]` means the behaviour is an OpenBF2 decision, not a recovered retail one. Statements
marked **(unverified)** come from reading code or notes. Nobody has run them in a game.

You need your own Battlefield 2 1.50. This project has no game file from it.

## What is in it

| Area | What it does | Where it works |
| --- | --- | --- |
| Tick rate | The server can simulate at 30 (retail), 60 or 120 ticks per second. Linux code paths that hard-coded 30 Hz were moved to the shared tick rate code. | Server; 60/120 need an OpenBF2 client |
| Network profile | `openbf2` profile: bigger packets, more objects per packet, higher update rate. Default is `retail`. | Server; retail clients can join both |
| Hit registration | The server can send confirmed hit details and the real shots of other players to OpenBF2 clients. Blood and flinch then follow the server. Latency compensation defaults tuned for the `openbf2` profile. | Needs an OpenBF2 server and client; otherwise as retail |
| Finer mouse steps | Mouse, vehicle and aircraft axes use 1/2048 steps instead of 0.01. | Both ends must be OpenBF2 |
| Raw Input mouse | Start option `+rawMouse 1` reads the mouse through `WM_INPUT` instead of the 128-event DirectInput buffer. | Client only, Windows |
| HUD pointer | The pointer on the spawn screen, map and radio menus moves every frame, in screen pixels. On by default, in bf2cebase and on the standalone feature branch. Turn it off with `openbf2.hud.pointer.perFrame 0` or `OPENBF2_HUD_POINTER=0`. | Client only; works on every server |
| Prone get-up fix | Getting up from prone no longer flashes the new pose for 0.1 s. | Client only (server switch off by default) |
| Crash and bug fixes | AI library guards (log in `<mod>/Logs/plsfix.log`), bots no longer spin, toggle fire mode, or re-enter a seat at once, grenade pull cancel, bit writer read. Entries with evidence: `docs/retail-fixes.md`. | Server and local bots |
| OpenAL Soft and HRTF | OpenAL Soft as `BF2OpenAL.dll`, HRTF for headphones, direct channels for music and 2D sounds. | Client only |
| Client settings file | `mods/<mod>/settings/openbf2-clientsettings.con` runs at start and after each level load. | Client only |
| Multithreading | Render thread, frame packet, job workers on the client; AI thread and job pool on the server. Every part is a live switch `openbf2.mt.<name>`. | Both; no protocol change |

Per feature, each with a README and a tutorial: [hit registration](hit-registration.md) ([tutorial](tutorial-hit-registration.md)),
[tracers](tracer-speed.md) ([tutorial](tutorial-tracer-speed.md)),
[HUD pointer](tutorial-hud-pointer.md) (tutorial only; the mouse thread owns it),
[client console object `openbf2`](client-console-object.md) ([tutorial](tutorial-client-console-object.md)),
[tickrate](tickrate.md) (the tutorial steps are inside this page),
[finer mouse steps](../finer-mouse-steps.md) and [raw mouse input](../raw-mouse-input.md) (guide and test list in one page each),
[crash and bug fixes](crash-and-bug-fixes.md) ([tutorial](tutorial-crash-and-bug-fixes.md)),
[OpenAL Soft and HRTF](openal-soft-hrtf.md) ([tutorial](tutorial-hrtf.md)),
[prone get-up](prone-get-up.md) ([tutorial](tutorial-prone-get-up.md)),
[client settings file](client-settings-file.md) ([tutorial](tutorial-client-settings-file.md)),
[Multithreading](multithreading.md) ([tutorial](tutorial-multithreading.md)); mouse and tickrate have their own pages from their owner threads. General tutorials:
[settings files](tutorial-settings-files.md), [running a server](tutorial-running-a-server.md),
[multithreading switches](tutorial-multithreading.md), [HRTF setup](tutorial-hrtf.md).

## What is NOT in it

- No armoured test vehicles and no OpenBF2 localization changes (the mod uses the retail English text).
- No console overlays or `openbf2.stats.*` commands, no test logging (`[TEMP]` lines).
- No Linux or macOS support yet (see Known issues).
- Bot skill switches (`openbf2.sv.bot.*FollowsTickrate`) are in this branch; see [tickrate](tickrate.md).
- No picture-in-picture scopes, no ragdoll or other features from the test builds.

## Build from source (Windows x64)

Run the commands from the repository root in a Visual Studio x64 environment. The same steps run in
`.github/workflows/release-bf2cebase.yml`.

1. Build the embedded Python: `call Code\Build\python\build_python.cmd x64`.
2. Configure: `cmake --preset msvc-x64 -B out\build\x64 -DBF2_GAME_DIR:PATH="<your Battlefield 2 folder>" -DBF2_DICE_PY_LIB:FILEPATH=<dice_py.lib> -DBF2_DICE_PY_DLL:FILEPATH=<dice_py.dll>`.
   The workflow shows the exact Python paths. Use the build folder per role (client and server) if you want both at once.
3. Build the server: `cmake --build out\build\x64 --target bf2_w64ded`. Build the client: `cmake --build out\build\x64 --target bf2_client`.
4. The client needs D3DX (April 2005 DirectX SDK files). `Code\Build\dxsdk.cmd` and `docs/ci-releases.md` describe the sources.
5. For HRTF, build OpenAL Soft: `python Code\Build\build_openal_soft.py --arch x64 ...` (see the workflow).

Local builds compile the plugin DLLs (`RendDX9.dll`, `BF2Audio.dll`, `SwiffPlayer.dll`) without `/O2`.
Set the environment variable `BF2_PLUGIN_OPT=/O2` to optimize them. The release workflow does that.
The workflow `release-bf2cebase.yml` ran on GitHub on 2026-12-21 and made the program ZIP (reported by the owner; the ZIP itself was not tested here).

## Requirements

- 64-bit Windows and your own Battlefield 2 1.50.
- **Do not overwrite your Battlefield 2 folder.** Never copy the x64 files over your retail `BF2.exe` or DLLs: that mixes 32-bit and 64-bit files (the retail root has 32-bit `d3dx9_24.dll`/`d3dx9_25.dll` that a 64-bit client may load instead of the 64-bit ones; likely, not confirmed). Keep the folder `openbf2` as shipped and start `openbf2\client\BF2.exe` with `+modPath mods/<mod>`. If you already overwrote retail files, repair or reinstall Battlefield 2. The client finds the game data (`mods/...`, levels) through the working folder, not the folder of `BF2.exe`. Start it with the Battlefield 2 folder as the working folder (shortcut: "Start in" = the Battlefield 2 folder). Checked: our test starts do `cd` to the Battlefield 2 folder and run `BF2.exe` from a different folder, and that works; I found no code that uses the exe folder for game data. Not tested: starting without that working folder.
- Install the "DirectX End-User Runtime (June 2010)" from Microsoft. It gives the 64-bit `d3dx9_24.dll` and `d3dx9_25.dll`. Both 64-bit DLLs are needed.
- If the game crashes right after you choose a map, this is the first thing to check (likely cause, not confirmed). Send `openbf2\client\RendDX9Rebuilt.log`, the `bf2_v*.dmp` file and the Event Viewer entry "Faulting module name".

## Run (with the GitHub release)

You do not build anything. Two downloads go into your Battlefield 2 folder:

1. The program ZIP from the GitHub release (`bf2cebase-<version>-windows-x64-programs.zip`). It makes `openbf2\client` (BF2.exe, plugin DLLs, `BF2OpenAL.dll`) and `openbf2\server` (`bf2_w64ded.exe`). It has only program files.
2. The data ZIP (the mod folder `mods\bf2ce-base`, `alsoft.ini` for HRTF, `README-BF2CE.txt`), published separately on ModDB.

Use BF2CE in another mod: see [use-in-another-mod.md](use-in-another-mod.md).

The client needs the 64-bit `d3dx9_24.dll` and `d3dx9_25.dll` (see Requirements). They are not in the ZIP.

Start the client from the Battlefield 2 folder: `openbf2\client\BF2.exe +modPath mods/bf2ce-base`.
Start the server: `openbf2\server\bf2_w64ded.exe +modPath mods/bf2ce-base +config mods/bf2ce-base/Settings/ServerSettings.con +mapList mods/bf2ce-base/Settings/maplist.con`.
Settings: `mods\bf2ce-base\Settings\openbf2-clientsettings.con` and `openbf2-serversettings.con` (every setting has a comment line).
Other mods: see [Use BF2CE in another mod](#use-bf2ce-in-another-mod).
See the [server tutorial](tutorial-running-a-server.md).

## Retail compatibility

| Part | Retail client on an OpenBF2 server | OpenBF2 client on a retail server |
| --- | --- | --- |
| `tickRate 30` | Works. | Works. |
| `tickRate 60`, `120`, `240` or `480` | Cannot join. | Not applicable (retail servers run 30). |
| `netProfile retail` or `openbf2` | Works with both. | Not applicable. |
| Hit details, real shots | Not sent. Hits behave as retail. | `bloodSync 2` falls back to the local hit **(unverified in play)**. |
| Fine mouse steps | 100 steps as retail. | 100 steps as retail. |
| Raw mouse, HUD pointer, HRTF, prone fix | No effect on the server. | Work. |
| Crash and bug fixes | Only the server's own bots decide differently. No packet changes. | Not applicable. |
| Multithreading | No protocol change. | No protocol change. |

Fine steps, hit details and real shots travel on an extension channel (message channel 7) that starts with a
hello and welcome message. A peer that does not answer never gets these messages. The tick rate values in the
server code are 30, 60, 120, 240 and 480.

## Known issues

- **Looping voice shouts with HRTF**: a grenade or radio shout can repeat without a pause (once seen with
  Creative EAX, Ultra High, 2026-12-01). The cause is not found. Notes: `META\notes\audio\voice-loop-log-plan.md` (outside this repository).
- **Linux and macOS**: the Linux code paths exist (kr4uzi), but nothing in bf2cebase was built or run on Linux **(unverified)**.
- **x64 runtime**: the x64 client and server build; most play tests were made with x86 builds **(unverified)**.
- **Multithreading on other CPUs**: only measured on one 12-core AMD CPU. Intel P/E cores and X3D are untested.
- **Three test programs** (`Code/Tests/hud_projection_runtime.cpp`, `quad_drawer_states_runtime.cpp`, `ref2system_runtime.cpp`) do not compile in the quick check; they are not part of the game.

## Use BF2CE in another mod

- Start the programs with `+modPath mods/<your mod>`. They work with any mod folder.
- Optional: copy `openbf2-clientsettings.con` and `openbf2-serversettings.con` from `mods/bf2ce-base/Settings` (a comment above every setting) into `mods/<your mod>/Settings`. They are loose files, so a server content check does not see them. The client reads its file at start and after each level load (`ClientSettingsFile.cpp:18`). The server reads its file at start (`NetTuning.cpp:525`).
- Without them the defaults apply: the server runs at 30 Hz with the `retail` network profile. On the client the OpenBF2 features are on (multithreading, finer mouse steps, HUD pointer, blood sync). Raw mouse is off: start the client with `+rawMouse 1`.
- Tick rate above 30 Hz: set `openbf2.sv.tickRate` in the server file and keep `openbf2.sv.netProfile openbf2`. Only OpenBF2 clients of the same build can join.
- HRTF is not part of a mod: `alsoft.ini` in the Battlefield 2 folder and `BF2OpenAL.dll` in `openbf2\client` (comes with the release).
- Nothing else in the mod is needed for these features. **Not verified:** that the HUD and font changes of `bf2ce-base` need nothing from its mod folder.
- Do not change anything in `mods/bf2` if you want to join normal servers.
