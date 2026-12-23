# OpenBF2

**Last commit built and run without a crash: `ce05288df` (2026-12-23 05:00 test round, 22 of 22 rows, all error counters 0).** Newer commits on this branch are NOT BUILT YET and NOT RUN until a test round has built them; the round is the only test.

**Not built, not run (newest commits): drawing-context fixes N4, N6, R10, and `BF2_DX12_BARRIERBATCH` (off by default). Open points N5 and R9 of the drawing contexts are reasoned safe, not proven for every path.**

## Work in progress: DX11 and DX12 renderer

This branch is work in progress and not ready for general use. It adds a Direct3D 11 and a Direct3D 12 renderer to the x64 Windows client, on top of the BF2CE base. The default is still Direct3D 9: the game looks and plays as before until you ask for another renderer. The server is not changed.

**Measured on the last tested commit** (05:00 round; one PC, one GPU, one map: dragon_valley, 2560x1440, mean frames per second, 2 frames in flight):

| Renderer | Frames per second |
| --- | --- |
| Direct3D 9 | 1526 |
| Direct3D 11 | 640 |
| Direct3D 12 | 498 |
| Direct3D 12, `BF2_DX_CHUNK=60` | 610 |

Not tested yet: other maps, long runs, the server, and every commit after `ce05288df`. Shadow edges and some effects are not compared with Direct3D 9 in pictures. Test code marked `[TEMP]` is still in the code.

**What is not built yet:** every commit after `ce05288df` (per-draw cost savings in the d9 layer, `BF2_DX_PACKREF`, `BF2_DX_PACKSTATE`, `BF2_DX_CONSTREF`, `BF2_DX_PIPELAST`, `BF2_DX_SAMEVALUE`, `BF2_DX12_VIEWCACHE`, `BF2_DX12_CUT`, the job pool and the shared-state fixes for drawing contexts, `BF2_RENDDX9_LOG`).

**Switches** (environment variables, set before the start; all are off unless said otherwise):
- `BF2_DX_FAST=1`: one switch for the set of measured savings.
- `BF2_DX_FRAMES=1..4`: frames that exist at the same time, the one being recorded included (default 2; more frames means more input delay).
- `BF2_DX_CHUNK=<draws>` (with `BF2_DX12_EXECUTE=1`): hand the draws to the submit thread in pieces.
- Per-draw savings, each `=1` on, `=2` on and checked against the old path (a line `[NAME check]` must show 0 differences): `BF2_DX_CAPFAST`, `BF2_DX_CHANGELOG`, `BF2_DX_RADIRECT`, `BF2_DX_PIPELAST`, `BF2_DX_CONSTREF`, `BF2_DX_PACKREF`, `BF2_DX_PACKSTATE`, `BF2_DX_SAMEVALUE`, `BF2_DX12_VIEWCACHE`; `BF2_DX_NOSTATELOCK=1` (no device lock on the draw thread).
- Threads: `BF2_DX_DEFER=1`, `BF2_DX_SPLIT=1`, `BF2_DX_PARALLELX=2|4`, `BF2_DX12_PARALLEL=2`; drawing contexts need `BF2_DX_CTXEFFECT=1` and the engine option `openbf2.mt.drawContexts`.
- Measuring: `BF2_DX_PERF=1`, `BF2_STAGETIMES=1`, `BF2_DX_INPUTLAT=1`, `BF2_DX_FRAMETIMES=<file>`, `BF2_DX_SAMPLE=1`, `BF2_RENDDX9_LOG=<file>`. These cost time: do not read frame rates from a run that has one on.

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
| Finer mouse steps | [finer mouse steps](docs/finer-mouse-steps.md) | guide and test list in the same page |
| Raw Input mouse | [raw mouse input](docs/raw-mouse-input.md) | guide and test list in the same page |
| HUD pointer | (see tutorial) | [tutorial](docs/bf2ce/tutorial-hud-pointer.md) |
| Client console object `openbf2` | [console object](docs/bf2ce/client-console-object.md) | [tutorial](docs/bf2ce/tutorial-client-console-object.md) |
| Crash and bug fixes | [crash and bug fixes](docs/bf2ce/crash-and-bug-fixes.md) | [tutorial](docs/bf2ce/tutorial-crash-and-bug-fixes.md) |
| OpenAL Soft and HRTF | [OpenAL Soft and HRTF](docs/bf2ce/openal-soft-hrtf.md) | [tutorial](docs/bf2ce/tutorial-hrtf.md) |
| Prone get-up fix | [prone get-up](docs/bf2ce/prone-get-up.md) | [tutorial](docs/bf2ce/tutorial-prone-get-up.md) |
| Client settings file | [client settings file](docs/bf2ce/client-settings-file.md) | [tutorial](docs/bf2ce/tutorial-client-settings-file.md) |
| ModDB package tool | [ModDB package](docs/bf2ce/moddb-package.md) | [tutorial](docs/bf2ce/tutorial-moddb-package.md) |

General tutorials: [settings files](docs/bf2ce/tutorial-settings-files.md), [running a server](docs/bf2ce/tutorial-running-a-server.md).

Use it in another mod: [Use BF2CE in another mod](docs/bf2ce/tutorial-moddb-package.md#use-bf2ce-in-another-mod).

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
