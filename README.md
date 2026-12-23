# OpenBF2

**Last commit of this branch that was built and run without a crash:** `616661dfe`, 2026-12-23, 8 short runs on Mashtuur City, Songhua Stalemate, Fushe Pass and Dragon Valley (23 minutes). It ran with extra test code that this public copy leaves out. Newer commits are not run yet, each one says so in its message.

## BF2CE feature: shader tiers for the DX11/DX12 renderer

This branch adds changed shaders and a few new passes to the DX11/DX12 renderer of the client.
You choose one of three versions by mounting one zip in your own mod: 2005 (the original look), 2026 faithful (as bright as the original) and 2026 realistic (light and fog may differ). Tiers 2010, 2015 and 2020 are on hold: the sources hold them, there is no zip.
New effects such as more lights, contact shadow, bloom and soft smoke are console switches, `openbf2.gfx.enhanced.*`, and are off by default.
Direct3D 9 keeps its original picture. Requires: the DX11/DX12 renderer branch `wip/cedar`.
The branch also holds the code of `theoretical/ce/feature/real-water` (wind, waves, water shader); all of it is off by default, see [real water](docs/bf2ce/real-water.md).

Work in progress. State on 2026-12-23:

**Tested** (one PC, Direct3D 12, 2560x1440, short runs with a fixed camera)
- `BF2.exe` and `RendDX9.dll` (64 bit) were built from the working branch. No crash on Songhua Stalemate, Fushe Pass, Mashtuur City and Dragon Valley (14 short starts).
- Tier 2026 with the switches of the look, side by side with Direct3D 9. The light level in the open is 0 to 4 % from Direct3D 9.
- Tier 2005 on Songhua Stalemate, Fushe Pass and Mashtuur City: the light level is at most 2 steps (of 255) from Direct3D 9.
- `volumetricFog` on Songhua Stalemate: 154 to 238 frames per second. `wind` and a test explosion every 2 seconds on Dragon Valley: no crash, the light level stays.
- Better in this version: light from explosions has a limit, rock slopes near the camera have no stripes, ground and brick are less grainy, contact shadow at walls and vehicles.

**Not tested**
- This public copy leaves out test code. The copy itself has not been compiled.
- Cloud shadows, warm haze and depth of field: they ran in a crash test only. Tiers 2010 to 2020 in the game, Direct3D 11, expansion maps, long games.

**Fixed after these runs, not run yet**
- `volumetricFog` made the picture 3 to 8 % brighter. Hills at 50 to 150 m looked blurred in tier 2020 and 2026. Leaves towards the sun got nearly white.
- Dark corners inside buildings were too dark, dark patches on the ground too strong, `wind` too weak to be seen, grass near an explosion too bright for a moment.

**Newest: shader-checked, NOT BUILT, NOT RUN**
- 2026 realistic: light of the sky and shade in the houses, lit smoke, marks with the light of their place, trees and grass towards the sun, exposure that keeps sunny ground from getting white, and `closeDetail`, `skyDetail`, `streetMirror`, `waterDepthColor`.
- Depth in compiled roads and on vehicles (`parallax`). The outline of a vehicle stays the same: this is not tessellation.
- `waterFoam`: waves break on the shore and leave foam. Full waves on levels at the sea, a thin line of foam on lakes and rivers.
- Ready settings files for both 2026 versions: `docs/bf2ce/content/dx12-enhanced/openbf2-clientsettings-2026-realistic.con` and `-faithful.con`.
- The depth effects were not drawn in a window that does not fit on the screen (3840x2160 on a 4K screen). Repaired, not run yet.
- The multithreading work of `wip/cedar` up to `862c10f74` is merged. Its switches are environment variables (`BF2_DX_*`), off by default. Leave `openbf2.mt.drawContexts` at 0 with the 2026 versions.
- The three zip files hold exactly these sources. Every shader and every permutation of the three mesh shaders went through the compiler check (FXC) without a fault. The zip files that ran in the game are in the commit that is named at the top.

**New, not built and not run**
- `parallax` (depth in walls, ground, roads and vehicles from height maps; the height maps are a separate zip that is not in this branch), `softShadows` (soft edges of sun shadows), `waterMirror` (calm water mirrors its banks). All off by default. Checked offline only: the shaders translate, and each was compared with an exact picture.

**Good to know**
- `BF2.exe` and `RendDX9.dll` must come from the same commit. A mix of old and new files can crash.

**Switches** (`openbf2.gfx.enhanced.<name>`, 0 = original path): `manyLights`, `effectLights`, `lightFalloff`, `shadowOvergrowth`, `bloom`, `postPolish`, `heatHaze`, `shockwave`, `mirror`, `ssao`, `softParticles`, `dof`, `cloudShade`, `sunHaze`, `volumetricFog`, `wind`, `surface`, `parallax`, `softShadows`, `waterMirror`, `streetMirror`, `closeDetail`, `skyDetail`, `water`, `waterFresnel`, `waterGlitter`, `waterDepthColor` (all 0 or 1, default 0), `lightLimit` (1 to 256, default 256) and `lightFadeMeters` (metres, default 0).
What each one does and needs: [feature page](docs/bf2ce/dx12-enhanced.md#console-commands). Steps: [tutorial](docs/bf2ce/tutorial-dx12-enhanced.md).
Sources and origin of the shaders: [tools/gfx11/enhanced-shaders](tools/gfx11/enhanced-shaders/README.md).

## Work in progress: DX11 and DX12 renderer

**Status of this branch (2026-12-23, 03:10).**** Built and run without a crash (one PC, one GPU, dragon_valley, DX11 and DX12, 75-110 s rows, no crash and no expired frame-memory block in the K2 rows): the code up to and including "Fix literal newline in ROWMASK character constants", with frame memory, the per-call cost fixes, the last-plan cache and the row-mask log. Also built and run (turn10/11): the [TEMP] switches BF2_DX_SKIPDRAWS, BF2_DX_GPUTIME (without the submit-to-GPU-done delay), the dynamic-buffer draw counter in BF2_DX_DRAWSTATS. NOT built and NOT run (last built and run state = the commit "Fix literal newline in ROWMASK character constants" plus the turn10/11 TEMP switches; everything below came after it): FRAMEMEM with drawing contexts, DX11 Event queries through an ID3D11Fence, drawStage section timers (BF2_STAGETIMES), non-indexed counters in BF2_DX_DRAWSTATS, barrier/pass/copy counters in BF2_DX_GPUTIME, the constants split in BF2_DX_PERF, BF2_DX_BANDSHIFT, the submit-to-GPU-done delay in BF2_DX_GPUTIME, the one-copy-per-uniform constant pack, BF2_DX_FAST=1 (one switch for the measured set), and BF2_DX_RADIRECT=1|2 (fast parameter writes from the Ra setters into the effect value store; 2 checks each write against the normal setter; off by default). Also NOT built, NOT run (added 03:10): BF2_DX_FRAMES=1..4 (default 2; one switch for the number of frames in flight: engine fence ring, submit run-ahead, DX12/DX11 frame latency, DX12 swap chain buffers; N counts the frames that exist at the same time, the one being recorded included; BF2_DX_FAST no longer sets the frame numbers), the fix of early fence waits (Event queries: an End that is recorded but not yet played now answers "not done"), BF2_DX_CHUNK pieces (first piece early, BF2_DX_CHUNKUS, BF2_DX_SPIN, BF2_DX12_EXECUTE), BF2_DX_CAPFAST=1|2, BF2_DX_CHANGELOG=1|2, BF2_DX_INPUTLAT=1 (frame top to Present, frames in flight), BF2_DX_FRAMETIMES=<file> (every frame time into a csv at exit). Measured on that build (dx12 SPLIT, 2560x1440): default about 415-435 fps; with BF2_DX_FRAMEMEM=1, BF2_DX_PASSPLAN=1, BF2_DX_FASTQUERY=1, BF2_DX_FENCERING=4, BF2_DX_FRAMEAHEAD=3, BF2_DX12_LATENCY=3, BF2_DX12_BUFFERS=4 about 600-650 fps (CORRECTION 03:10: the fence waits could end early, see the fix above, so those runs had an unknown number of frames in flight, at most the ring and possibly more; read these numbers as upper limits, not as "4 frames"; the D3D9 number is not affected) (the frame chain, not CPU work, was the limit; more frames in flight means more input delay). Known: drawContexts needs BF2_DX_CTXEFFECT=1 (without it the draw thread touches shared effects and the run asserts); drawContexts with the fast set is not tested yet. Not tested: long runs, other maps, the server. Some of the newest per-call savings are ON by default (each has a switch to the old path, see the commit message), and the perf counters are off unless `BF2_DX_PERF=1`; the paragraph below about switches being off by default is true for the threading and test switches only.

This branch is work in progress and is not ready for general use. It adds a Direct3D 11 and a Direct3D 12 renderer
to the x64 Windows client, built on top of the BF2CE base. The default is still Direct3D 9, so the game looks and
plays as before until you ask for another renderer. All new switches below are off by default. The code has been built
and run on one map (dragon_valley, 120 s per run, DX11 and DX12, with each switch on its own and in combination)
without a crash, on one PC and one GPU only. It is not finished: shadow edges and some effects are not yet compared with Direct3D 9 in pictures. Black far tree trunks and stumps,
leaves that were too bright, and the half sun on vehicles, weapons and soldiers are fixed (see the renderer page). Test code marked `[TEMP]` is still in the code.
Frame rate numbers are not measured yet. The server is not changed by the renderers.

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
