# OpenBF2

**Last commit built and run without a crash: `e2e2ccb04` (2026-12-23 11:00 test run: every run finished except the drawing-context run, which lost the Direct3D 12 device, see below).** Every newer commit on this branch is NOT BUILT YET and NOT RUN. They are marked as such in their commit message.

## Work in progress: DX11 and DX12 renderer

This branch is work in progress and not ready for general use. It adds a Direct3D 11 and a Direct3D 12 renderer to the x64 Windows client, on top of the BF2CE base. The default is still Direct3D 9: the game looks and plays as before until you ask for another renderer. The server is not changed.

**Direct3D 9 is still faster.** On the last tested commit, Direct3D 12 needs about 2.2 times as much time per frame as Direct3D 9 in the same place. The limit is the CPU thread that draws the frame (it is busy for the whole frame and nothing waits for it); graphics card time was not measured in this run. Several savings below are written to close it; most of them are not built yet.

**Measured on the last tested commit** (11:00 run; one PC, one graphics card, 2560x1440, mean frames per second and mean frame time; the camera stands still at a fixed spot; all measurement switches off; 2 frames in flight):

| Map and spot | Direct3D 9 | Direct3D 11 | Direct3D 12 |
| --- | --- | --- | --- |
| Dragon Valley, hills | 1508-1535 fps (0.65-0.66 ms) | 694-735 fps (1.36-1.44 ms) | 653-682 fps (1.47-1.53 ms) |
| Mashtuur City, street | 1361 fps (0.74 ms) | not measured | 821 fps (1.22 ms) |
| Fushe Pass, overview | 1461 fps (0.68 ms) | not measured | 562 fps (1.78 ms) |

Each number is one run, not an average of many. Run-to-run spread on the same build is about 5 %. Direct3D 12 was measured with `BF2_DX_FAST=1`, `BF2_DX_CHUNK=60`, `BF2_DX12_EXECUTE=1` and the per-draw savings from the list below switched on.

Where the Direct3D 12 frame goes on the Dragon Valley spot (1.47 ms): the draw thread is busy for all of it. HUD and minimap quads 0.28 ms, terrain 0.51 ms, static meshes and plants 0.49 ms, water, sky and name tags 0.16 ms. The thread that hands the commands to the graphics driver is busy 0.83 ms per frame, so it keeps up with the draw thread. Details: [docs/bf2ce/dx11-dx12-renderer.md](docs/bf2ce/dx11-dx12-renderer.md).

Not tested yet: long runs, the server, other graphics cards, and every commit after `e2e2ccb04`. Drawing contexts with Direct3D 12 lose the device about a second after the camera is ready (cause not found yet). Shadow edges and some effects are not compared with Direct3D 9 in pictures. Test code marked `[TEMP]` is still in the code.

**Switches** (environment variables, set before the start; every one is off unless it says otherwise). `=2` means: on, and every shortcut is also checked against the old path; a line `[NAME check]` in the log must show 0 differences. Status: **tested** = built and run at `e2e2ccb04`; **not built** = newer than that commit.

| Switch | What it does | Status |
| --- | --- | --- |
| `BF2_DX_FAST=1` | one switch for the set of measured frame-chain savings | tested |
| `BF2_DX_FRAMES=1..4` | frames in flight (default 2; more means more input delay) | tested |
| `BF2_DX_CHUNK=<draws>` with `BF2_DX12_EXECUTE=1` | hand the draws to the submit thread in pieces of that many draws | tested |
| `BF2_DX_CAPFAST`, `BF2_DX_CHANGELOG`, `BF2_DX_RADIRECT`, `BF2_DX_PIPELAST`, `BF2_DX_CONSTREF`, `BF2_DX_PACKREF`, `BF2_DX_PACKSTATE` (`=1\|2`) | per-draw savings: copy less per draw, skip work when nothing changed | tested |
| `BF2_DX_SAMEVALUE=1\|2` | a parameter write of the same value does not count as a change | tested |
| `BF2_DX_NOSTATELOCK=1` | no device lock on the thread that draws | tested |
| `BF2_DX12_VIEWCACHE=1\|2` | DX12: reuse texture tables inside a frame | tested |
| `BF2_DX_PASSPLAN=1`, `BF2_DX_PLANCHECK=1` | compiled effect pass plan; the check compares it with the old path | tested |
| `BF2_DX_FRAMEMEM=1` | constants of a draw live in memory of the frame that draws them (the arena lifetime rules were rewritten after the tested commit) | not built (new rules) |
| `BF2_DX_COMMITOPS=1\|2` | a commit walks only the state that can change | not built |
| `BF2_DX_PASSREOPEN=1\|2` | opening the pass that is already open does only a commit | not built |
| `BF2_DX_QUADRUN=1` | HUD quads: one effect begin for neighbour batches of the same pass | not built |
| `BF2_DX_SMALLPACKET=1\|2` | version counters instead of comparing the whole render and sampler state per draw | not built |
| `BF2_DX_TERRFAST=1\|2` | float effect parameters (terrain per-patch constants, water, sky) use the fast setter of `BF2_DX_RADIRECT` (needs `BF2_DX_RADIRECT=1`) | not built |
| `BF2_DX12_BARRIERBATCH=1\|2` | DX12: send resource transitions in one call | not built |
| `BF2_DX_REVDEPTH=1` | DX11 and DX12: reversed 32-bit float depth for the world (less depth fighting at a distance) | not built |
| `BF2_DX_OBJSTEP=<tenths of mm>` | push each static mesh towards the camera by 0 to 3 fixed steps (fixes flicker of overlapping meshes) | not built |
| `BF2_DX_PIPESWEEP=0` | turns off the removal of pipelines of shaders that are gone (the removal is **on** by default) | not built |
| `BF2_DX_DEFER=1`, `BF2_DX_SPLIT=1`, `BF2_DX_PARALLELX=2\|4`, `BF2_DX12_PARALLEL=2` | threads: record on one thread, translate and submit on others | tested on older commits; not repeated in the last run |
| `BF2_DX_CTXEFFECT=1` with `openbf2.mt.drawContexts` | drawing contexts: parts of the frame are recorded on other threads | **faulty** on DX12 (device lost); the DX11 result is not known |
| `BF2_DX_PERF=1`, `BF2_STAGETIMES=1`, `BF2_DX_INPUTLAT=1`, `BF2_DX_FRAMETIMES=<file>`, `BF2_DX_SAMPLE=1`, `BF2_DX_GPUTIME=1`, `BF2_RENDDX9_LOG=<file>`, `BF2_GFX_DX12_DRED=1` | measuring and fault finding. They cost time: do not read frame rates from a run that has one on | tested (DRED names: not built) |

Build the x64 client as described in [docs/building.md](docs/building.md). To choose the renderer, add one option
to the client command line, or set the matching environment variable before the start:

| Renderer | Command line | Environment variable |
| --- | --- | --- |
| Direct3D 9 (default) | nothing | nothing |
| Direct3D 11 | `+dx11 1` | `BF2_GFX_DX11=1` |
| Direct3D 12 | `+dx12 1` | `BF2_GFX_DX12=1` |

The command line option wins over the environment variable. Threading switches (set as environment variables before the start, all off by
default): `BF2_DX_DEFER=1` (the draw thread only records, a submit thread translates), `BF2_DX_SPLIT=1` (translation and submit on two threads, includes DEFER),
`BF2_DX_PARALLELX=2|4` (more translate workers, needs SPLIT or DEFER), `BF2_DX12_PARALLEL=2` (DX12: record command lists in parallel).
More detail: [docs/bf2ce/dx11-dx12-renderer.md](docs/bf2ce/dx11-dx12-renderer.md).

## BF2CE features

This branch is the BF2CE base: kr4uzi's rebuild plus a fixed set of client, server and network improvements.
Every feature has a page and a tutorial. Start with the [BF2CE overview](docs/bf2ce/README.md).

| Feature | Page | Tutorial |
| --- | --- | --- |
| Tick rate (30, 60, 120, 240, 480) | [tickrate](docs/bf2ce/tickrate.md) | steps inside the page |
| Hit registration | [hit registration](docs/bf2ce/hit-registration.md) | [tutorial](docs/bf2ce/tutorial-hit-registration.md) |
| Tracers | [tracers](docs/bf2ce/tracer-speed.md) | [tutorial](docs/bf2ce/tutorial-tracer-speed.md) |
| Multithreading | [multithreading](docs/bf2ce/multithreading.md) | [tutorial](docs/bf2ce/tutorial-multithreading.md) |
| DX11 and DX12 renderer (work in progress) | [DX11 and DX12 renderer](docs/bf2ce/dx11-dx12-renderer.md) | two recipes at the top of the page |
| Finer mouse steps | [finer mouse steps](docs/finer-mouse-steps.md) | guide and test list in the same page |
| Raw Input mouse | [raw mouse input](docs/raw-mouse-input.md) | guide and test list in the same page |
| HUD pointer | (see tutorial) | [tutorial](docs/bf2ce/tutorial-hud-pointer.md) |
| Client console object `openbf2` | [console object](docs/bf2ce/client-console-object.md) | [tutorial](docs/bf2ce/tutorial-client-console-object.md) |
| Crash and bug fixes | [crash and bug fixes](docs/bf2ce/crash-and-bug-fixes.md) | [tutorial](docs/bf2ce/tutorial-crash-and-bug-fixes.md) |
| OpenAL Soft and HRTF | [OpenAL Soft and HRTF](docs/bf2ce/openal-soft-hrtf.md) | [tutorial](docs/bf2ce/tutorial-hrtf.md) |
| Prone get-up fix | [prone get-up](docs/bf2ce/prone-get-up.md) | [tutorial](docs/bf2ce/tutorial-prone-get-up.md) |
| Client settings file | [client settings file](docs/bf2ce/client-settings-file.md) | [tutorial](docs/bf2ce/tutorial-client-settings-file.md) |

General tutorials: [settings files](docs/bf2ce/tutorial-settings-files.md), [running a server](docs/bf2ce/tutorial-running-a-server.md).

Use it in another mod: [Use BF2CE in another mod](docs/bf2ce/use-in-another-mod.md).

OpenBF2 reconstructs the Battlefield 2 1.50 engine from the shipped Windows and Linux
binaries. The goal is a stable & secure dedicated server, modern client(that works on modern operating systems) and proper editor.
It should be indistinguishable from retail and provide all the features retail did.

This is an independent reconstruction in progress. Parts of the engine remain incomplete;
successful compilation or a diagnostic executable does not establish a playable game.

Windows packages ship the x64 client only, so they cannot join PunkBuster servers.
The plain `openbf2-windows.zip` also contains the x86 server and editor, but omits
64-bit `d3dx9_25.dll`, which the client needs to start. Use the Windows installer
to supply it, or provide the DLL separately. See [packages and setup](docs/ci-releases.md#release-assets).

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
