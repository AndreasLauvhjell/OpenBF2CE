## BF2CE collection: graphics settings expanded

**Not compiled or tested yet.** Nothing in this branch was built or run by its author. The code was checked by reading only.

### What `ce` means

This branch is part of BF2CE. "Codename Eagle", "Codebase Expansion" or "COOP Extended" or "Claude Excrements": the abbreviation can mean what you want it to be. It is a collection of fixes, enhancements and expansions for the OpenBF2 project, built on [kr4uzi's rebuild](https://github.com/Kr4uzi/OpenBF2). Branches use two prefixes: **retail-friendly** = compatible with vanilla BF2, and **ce** = NOT guaranteed compatible with vanilla BF2 (client and server both need OpenBF2). The `experimental/` prefix means the branch is untested.

You may pick and choose, copy wholesale, build upon, tear down, reorganize and do whatever you want with the features provided here. If you do something cool, let the author know. A small credits mention in the fine print is appreciated.

`[CHOSEN, not recovered]` `experimental/ce/graphics-settings-expanded` puts three graphics branches into one build, so that a strong PC can try all the distance and detail settings together. It is built on `bf2cebase-mt` (multithreading, DX9), which stands on kr4uzi `f8cd6928e`. It adds no code of its own except the merge fixes and one link: the lines `openbf2.shadows.*` and `openbf2.physics.*` in `openbf2-graphics.con` are passed to the console commands of the two other branches. Nothing here was built or run by the author. Tutorial: [graphics maximizing tutorial](docs/bf2ce/tutorial-graphics-maximizing.md).

### Features inside

**Graphics maximizing** (`ce/feature/graphics-maximizing`). Multipliers for anisotropic filtering, LOD, object, grass, overgrowth, light, decal, particle and road distances, terrain detail and tile size, and a minimum water quality. 1 is retail, 2 is twice. Master switch `openbf2.gfx.enabled 1` (default 0 = vanilla); every other switch is `openbf2.gfx.*`, set in `mods/<mod>/settings/openbf2-graphics.con`. Guide: [feature page](docs/bf2ce/graphics-maximizing.md).

**Vehicle physics distance** (`ce/improvement/vehicle-physics-distance`, commit e013f2c6). Retail stops collision and friction for vehicles farther than about 25 m from the camera, so their wheels keep a frozen speed. `openbf2.physics.vehicleDistanceScale` multiplies that limit: 1 is retail, 0 is no limit. A higher value costs CPU; one machine measured about 118 fps at 25 m and 62 fps with no limit. Section below.

**Dynamic shadow improvements** (`experimental/ce/feature/dynamic-shadow-improvements`, fcdb26047). Larger and steadier sun shadow maps, with an own-shadow stand-in for the first-person soldier. Switches `openbf2.shadows.mapSize` (default 4096, up to 16384), `.distance` (default 40 m), `.softness`, `.cropMode` and more. Section below.

Not included on purpose: other shadow or physics experiments of those branches, and everything outside graphics.

## Dynamic shadow improvements (BF2CE branch)

This branch is based on [kr4uzi's fork](https://github.com/Kr4uzi/OpenBF2) of OpenBF2 (commit `f8cd6928e`). It makes the sun shadows of soldiers, vehicles and objects stable and sharper, and lets you see your own shadow. The default shadow map is now a square that is aligned to the sun and centred on you, and it moves only in whole texels. The map no longer turns with the camera, so the shadow edges no longer shimmer, pump or warp. The shadow map can be 256 to 16384 texels (retail: 1024, limited to 2048). The shadow edge smoothing keeps the same width in texels at every size, so large maps do not show ghost copies of a shadow. The driver of a vehicle sees the shadow of the vehicle, and your own soldier can cast a shadow in first person. This is client-only and nothing is sent over the network. The retail look is still available through a console switch. It is not retail compatible in look, so the branch is `ce`.

### How to use it

Everything works from the console and needs no setup. The defaults are map size 4096, distance 40 m and mode 4. The commands are `openbf2.shadows.mapSize`, `.distance`, `.softness`, `.cropMode`, `.ownVehicle` and `.ownSoldier`. See the [guide](docs/dynamic-shadows.md) for values, video memory use and known limits.

# OpenBF2

## Vehicle physics distance (BF2CE branch)

This branch is based on kr4uzi's fork. Retail Battlefield 2 stops collision and friction on the client for
vehicles far from the camera. The limit is about 25 m, and more with a long view distance or with zoom. The wheels
of such a vehicle keep their last speed and direction, also when it stops or reverses. The new client setting
`openbf2.physics.vehicleDistanceScale` multiplies that limit. The default 1 is vanilla. A higher value costs client
CPU time, because more vehicles are simulated. One machine measured about 118 fps at 25 m, 109 fps at 50 m and
62 fps with no limit (not the same places on the map).

### How to use it

Type the command in the client console. Without a value it reads the setting. Both print one line, for example
`vehicleDistanceScale 2: retail limit 25 m, limit now 50 m`.

| Command | What it does |
|---|---|
| `openbf2.physics.vehicleDistanceScale 1` | Vanilla limit (default). |
| `openbf2.physics.vehicleDistanceScale 2` | Twice the limit. |
| `openbf2.physics.vehicleDistanceScale 4` | Four times the limit. |
| `openbf2.physics.vehicleDistanceScale 0` | No limit. Costs the most CPU time. |

Values meant for a graphics menu are 0.5, 1, 2, 4 and 10. A build that loads
`mods/<mod>/settings/openbf2-clientsettings.con` also takes the same line there.
## BF2CE feature: graphics maximizing

`[CHOSEN, not recovered]` This feature lets strong PCs draw farther and finer than retail. Every setting is a multiplier on the retail value: 1 is retail, 2 is twice as far. It covers anisotropic filtering up to 16, LOD, object, grass, overgrowth, light, decal, particle and road distances, terrain detail and tile size, and a minimum water quality. It is for players with spare power and is not retail friendly. It does not touch the level view distance or the video sliders. Master switch: `openbf2.gfx.enabled 1` (default 0 = vanilla). Settings live in their own file, `mods/<mod>/settings/openbf2-graphics.con`. Requires: `bf2cebase-mt`. Client only; not built or run yet.
Guide: [graphics maximizing](docs/bf2ce/graphics-maximizing.md), [tutorial](docs/bf2ce/tutorial-graphics-maximizing.md), [content requirements](docs/bf2ce/content/graphics-maximizing/requirements.md).


OpenBF2 reconstructs the Battlefield 2 1.50 engine from the shipped Windows and Linux
binaries. The goal is a stable & secure dedicated server, modern client(that works on modern operating systems) and proper editor.
It should be indistinguishable from retail and provide all the features retail did.

This is an independent reconstruction in progress. Parts of the engine remain incomplete;
successful compilation or a diagnostic executable does not establish a playable game.

Windows packages ship the x64 client only, so they cannot join PunkBuster servers.
The plain `openbf2-windows.zip` also contains the x86 server and editor, but omits
64-bit `d3dx9_25.dll`, which the client needs to start. Use the Windows installer
to supply it, or provide the DLL separately. See [packages and setup](docs/ci-releases.md#release-assets).

## Multithreading (this branch)

`[CHOSEN, not recovered]` This branch spreads work over several threads: on the client a render thread, a frame packet
and job workers; on the dedicated server an AI thread beside the network send and a job pool. Nothing is sent over the
network for it, so it works with retail clients and servers. It also builds the x86 game client and dedicated server
with `/O2`.

- Defaults: client threading on (`openbf2.mt.render 6`, `packet 1`, `workers -1` = automatic); server `aiThread 1`, `workers 0`.
- Turn it off: `openbf2.mt.render 0`, `openbf2.mt.packet 0`, `openbf2.mt.workers 0` (client); `openbf2.mt.aiThread 0` (server),
  or at start `BF2_MT=render=0,packet=0,workers=0`.
- Every switch, the threads and measured gains: [multithreading](docs/bf2ce/multithreading.md).
  Step by step: [tutorial](docs/bf2ce/tutorial-multithreading.md).

## Change of approach (December 2026)

The reconstruction is changing its method.

Until now each original function was read from the shipped programs and rewritten as modern C++,
and its behaviour was then compared with the original by inspection. That produced source for
almost all of the server and bot code and most of the client, but confirming equal behaviour
this way is too slow for the tens of thousands of functions that remain.

From here on the aim is a matching reconstruction: source that the original toolchains compile
to the same bytes as the shipped programs.

- Linux dedicated server and bot library: GCC 3.3.6 (Ubuntu package 3.3.6-15ubuntu4) for nearly all
  files and GCC 4.2.4 (Ubuntu 8.04) for a few, 32-bit x86.
- Windows client, dedicated server and libraries: Microsoft Visual C++ .NET 2003 (compiler 13.10).

A function counts as done when its compiled bytes equal the original's. The comparison is
mechanical.

The current tree stays buildable, and releases keep coming from it until matched source replaces
it part by part. The workflow will be described in the development guide before contributions in
the new form are asked for. Fixes to the current tree remain welcome.

## Start here

- [Getting started](docs/getting-started.md): toolchains, build targets, and runtime setup.
- [Engine architecture](docs/architecture.md): image boundaries, source layout, and lifecycle.
- [Development guide](docs/development.md): recovery evidence, code conventions, and validation.
- [Documentation index](docs/README.md): public engineering guides and contribution workflow.
- [Reconstruction progress](docs/progress.md): generated function inventories and client review coverage.

## Contributing

Make sure to name precisely which retail gap your PR fills. If this is an extension on top
of retail make sure to link the issue in which this was discussed.

Read [AGENTS.md](AGENTS.md) before changing the tree; it contains the repository's working
rules and validation requirements. Reconstructed code defaults to the observed engine behavior;
record uncertain boundaries and validate the image you changed. Keep concise contracts and
important quirks beside the code. Engineering guides live under [docs](docs/README.md).

Non-retail fixes, improvements and features are welcome only when a linked issue already
contains discussion of the proposed approach before implementation begins. This includes
editor-only work. AI may assist with these changes. Link the issue in the change description
or documentation, and in source comments where needed to explain an intentional departure.
Clearly distinguish the new behavior from recovered code.

Fixes of incorrect retail behavior are the exception. A client fix, or a server fix that stays
backwards compatible for retail clients, needs no separate issue: list it in
[docs/retail-fixes.md](docs/retail-fixes.md) in the same PR.

Agents working on recovered engine implementations must have IDA or Ghidra connected and
accessible with the relevant original Battlefield 2 1.50 binaries loaded. If the tool or
required evidence is missing, stop that recovery work rather than guess. Intentional changes
can follow the issue-discussed design, with original-binary verification where needed for
affected behavior and compatibility contracts.

Agents must not create or submit pull requests or reply to reviewer questions. The human
author must fully understand every submitted code change, its evidence and its validation.
The human submits the pull request, answers review questions and takes responsibility for
the contribution. See the [development guide](docs/development.md) for the full workflow.
