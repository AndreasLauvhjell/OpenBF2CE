# OpenBF2

**State of this branch, 2026-12-26:** `1e3ce94d` was built with MSVC (x64) without errors. Run in the game without a crash: `2aadb600` on twelve maps (69 places) and `dff4649b` on Mashtuur City. `73a04b9c` is being tested on Mashtuur City. Later commits say in their message what is not built or not run.

## BF2CE feature: new shaders for the DX11/DX12 renderer (2005, 2026 Faithful, 2026 Realistic)

This branch adds changed shaders and new passes to the DX11/DX12 renderer of the client. You choose the look by mounting one zip in your own mod:

| Zip | Look | Frames per second, 2560x1440 |
| --- | --- | --- |
| none or `openbf2_shaders_2005_vanilla_client.zip` | the original game | 1660 |
| `openbf2_shaders_2026_faithful_client.zip` | modern shadows, water, grass and smoke; light and colours stay close to the original | 310 |
| `openbf2_shaders_2026_realistic_client.zip` | the main version: light, shade, fog and mirrors as in the real place, so the picture may differ from the original | 165 |

Mean of 69 places on twelve maps, Direct3D 12 with the speed set, Radeon RX 7900 XTX, Ryzen 9 7900X, commit `2aadb600`. In 3840x2160 on Mashtuur City, 2026 Realistic gives 95 to 132 and Faithful 168 at an open place (`dff4649b`). Thick smoke in front of the camera costs much more.

**Start here:** [tutorial](docs/bf2ce/tutorial-dx12-enhanced.md). Every switch: [feature page](docs/bf2ce/dx12-enhanced.md#console-commands). Sources and origin of the shaders: [tools/gfx11/enhanced-shaders](tools/gfx11/enhanced-shaders/README.md).

- Client only, 64 bit, Windows. Nothing goes over the network. Direct3D 9 keeps its original picture.
- It needs the DX11/DX12 renderer (`wip/cedar`), which is in this branch.
- Each effect is a console switch, `openbf2.gfx.enhanced.*`. Ready settings files with a comment for each line: [2026 Realistic](docs/bf2ce/content/dx12-enhanced/openbf2-clientsettings-2026-realistic.con), [2026 Faithful](docs/bf2ce/content/dx12-enhanced/openbf2-clientsettings-2026-faithful.con).

### What is in it

| Part | Switches (`openbf2.gfx.enhanced.`) | 2026 version |
| --- | --- | --- |
| Sun and sky with the strength of the real weather, light that comes back from ground and walls (global illumination) | `realLight`, `skyDirection`, `globalLight`, `bounceFine`, `bounceLight`, `bumpLight`, `crownShade` | Realistic |
| Sun shadows worked out beforehand by ray tracing, for the ground, walls and roofs | `groundShadows`, `objectLight`, `farShade` | ground: both; walls and far shade: Realistic |
| Sharp sun shadows of houses, vehicles and soldiers near the camera | `sunMap`, `thingShadows`, `ownHandShadow`, `softShadows`, `hillShade`, `shadowOvergrowth`, `handShade` (Realistic) | both |
| Mirrors by material: sky, street, and real pictures of the place in metal and windows | `surface`, `realGloss`, `skyMirror`, `skyShine`, `streetMirror`, `localMirror`, `specularAA` | Realistic; `surface`, `specularAA` both |
| Fog with light in it, rays of the sun | `volumetricFog`, `godRays`, `lampFog`, `clearAir` | Realistic |
| Fog by the real distance, so nobody sees farther at the side of the picture | `radialFog` (on by default), `radialFogStrength` | both |
| Many lamps, fires, shots and explosions with light and shadow | `manyLights`, `effectLights`, `flameLight`, `realFlash`, `fireSize`, `flashFade`, `lampShadow`, `lampContact`, `lampDirection` | both |
| Smoke and dust with light and shade | `smokeEffects` (all at once), `smokeLight`, `smokeLamps`, `smokeBlown`, `smokeShape`, `wheelDust`, `smokeLightFast`, `smokeShade`, `smokeAir`, `softParticles`, `barrelSmoke` | mostly Realistic |
| Water with depth, foam, wakes and mirrored banks | `water`, `waterFresnel`, `waterGlitter`, `waterMirror`, `waterDepthColor`, `waterFoam`, `waterWake` | both |
| Ground, rock, grass and plants | `groundTiling`, `rockRelief`, `farRelief`, `wetGround`, `parallax`, `closeDetail`, `groundRelief`, `grassShape`, `grassTufts`, `grassBlend`, `wind` | both |
| An eye that gets used to the light, glare, smooth edges | `exposure`, `localExposure`, `localExposureIndoors`, `glare` (Realistic), `temporalAA`, `thirdPartyFsr` (FSR 3.1), `amdFsr` (FSR 4.1), `fsrMode` | see names |
| Detail against speed, 0 to 3 | `fogDetail`, `bounceDetail`, `sunShadowDetail`, `mirrorDetail`, `lightMapDetail` (0 to 2) | mostly Realistic |

### Light files of a level

The light that is worked out beforehand lies in one zip for each level: `Levels/<level>/client_dx12.zip`, beside `client.zip`. The files are not in this branch. Without them the game uses the original light maps, and Realistic works out bounced light from the picture alone.
How to install or make the zip: [tutorial](docs/bf2ce/tutorial-dx12-enhanced.md#light-files-of-a-level-only-2026-realistic-and-faithful). What is in it: [feature page](docs/bf2ce/dx12-enhanced.md#one-zip-with-the-light-files-of-a-level).

### Tested, and not

- **Run on twelve maps:** both 2026 versions with their settings files, except the switches of the next two lines.
- **Run and measured on one map (Mashtuur City, RX 7900 XTX, 2026-12-26):** `smokeLightFast`, `smokeShade`, `lampShadowSoft`, the four `Detail` switches.
- **Built, results not in yet:** `clearAir`, `smokeAir`, `localExposureIndoors`, `globalLight 0`, `lightMapDetail`, `sixWaySmoke`.
- **Repaired after the last build, not built, not run:** `fsrMode` 1 to 3 (the size of the picture changed without end), `temporalAA` on thin rails, `vanillaLightGlow 0` (before: `lampGlow 0`), `radialFogStrength`, `groundRelief`, `ownHandShadow`.
- **Not built with MSVC, not run:** `client_dx12.zip` in the level folder (`9b5918ac`).
- FSR 3.1 and FSR 4.1 have run in full size. They cost time there; `fsrMode` (a smaller world, from 67 %) is meant to save time.
- Not tested: expansion maps, long games, multisampling, Direct3D 11 with the 2026 versions as a whole.

### Good to know

- `BF2.exe`, `RendDX9.dll` and the zip must come from the same commit. A mix can crash.
- The first start with a new zip compiles about 1350 shaders and takes some minutes.
- Turn off multisampling (MSAA). Leave `BF2_DX_REVDEPTH` off.
- The roughness table, height maps and light files are made from game files and are not in this branch.
- The branch also holds the code of `theoretical/ce/feature/real-water` (wind, waves), see [real water](docs/bf2ce/real-water.md).

## Work in progress: DX11 and DX12 renderer

This branch adds a Direct3D 11 and a Direct3D 12 renderer to the x64 Windows client, on top of the BF2CE base.
Direct3D 9 is still the default: the game looks and plays as before until you ask for another renderer.
With the original shaders, the picture of the new renderers is meant to be the same as that of Direct3D 9.
Direct3D 12 with the speed set can use many processor cores, and on a processor with eight or more cores it is faster than Direct3D 9 in the places that were measured.
The branch also has switches for heavy content of mods, for thick smoke and for less mouse delay. They are all off by default.
The server is not changed, and nothing of this goes over the network, so it works with every server.
The new shaders of 2026 (light, shade, fog, water) are the feature above. The renderer alone is the branch `wip/cedar`.

**Start here:** [tutorial](docs/bf2ce/tutorial-dx11-dx12-renderer.md). Every switch: [feature page](docs/bf2ce/dx11-dx12-renderer.md).

### How to use it

| Renderer | Command line | Environment variable |
| --- | --- | --- |
| Direct3D 9 (default) | nothing | nothing |
| Direct3D 12, simple | `+dx12 1` | `BF2_GFX_DX12=1` |
| Direct3D 12 with the speed set (8 cores or more) | `+dx12 2` | `BF2_GFX_DX12=1` and `BF2_DX12_SPEED=1` |
| Direct3D 11 | `+dx11 1` | `BF2_GFX_DX11=1` |
| Direct3D 11 with the speed set | `+dx11 2` | `BF2_GFX_DX11=1` and `BF2_DX12_SPEED=1` |

The command line wins over the environment variable. The first start of a new shader set takes some minutes, because the game compiles its shaders once.

### State on 2026-12-26

- **Built:** everything up to commit `80d55603`, as a part of `wip/maple` `1e3ce94d` (MSVC, x64, no errors). This branch alone was not compiled.
- **Run in the game:** rounds on twelve maps on 2026-12-25, and on Mashtuur City on 2026-12-25 and 2026-12-26, on two computers.
- **Not run yet:** `lowLatency`, `lodSteady`, the loading screen during the first start, and the repairs of 2026-12-26 below.

Frames per second, Direct3D 9 against Direct3D 12 with the speed set. Original shaders, camera still, one run each; one run varies by 5 to 8 %:

| Computer and place | Direct3D 9 | Direct3D 12 |
| --- | --- | --- |
| Ryzen 9 7900X, RX 7900 XTX, 2560x1440, twelve maps, mean of 69 places | 1250 | 1660 |
| The same, Fushe Pass, mean of 14 places | 1320 | 1950 |
| The same, Dragon Valley, mean of 14 places | 1290 | 1760 |
| Core i5-8400, GTX 1060, 1920x1080, Fushe Pass, one place | 467 | 395 |

So with six cores or fewer and the original shaders, Direct3D 9 can still be the faster choice.

### What is in it

| Part | How to turn it on | State |
| --- | --- | --- |
| Speed set: drawing on many threads, less work for each draw | `+dx12 2` or `+dx11 2` | DX12: run on twelve maps. DX11: built, not measured |
| Compiled shaders kept on the disk, built on up to 6 threads | on | run |
| Loading screen with a counter while shaders are compiled, and the game can be closed meanwhile | on | built, not run yet |
| Shader pack: a mod brings its compiled shaders ([how to](docs/bf2ce/dx11-dx12-renderer.md#finished-shaders-in-the-mod-openbf2-shaderspack)) | `openbf2-shaders.pack` in the mod folder | built, a first pack was made, not in a release |
| Shader sets of a mod: day, night, or one map ([tutorial](docs/bf2ce/tutorial-shader-sets.md)) | `openbf2.gfx.useModShaders 1` | built, not run |
| Less mouse delay when the graphics card is the slow part | `openbf2.gfx.lowLatency 1` | built, not run |
| Coarser shading where it is hard to see (needs a card with variable rate shading tier 2) | `openbf2.gfx.coarseShading`, `coarseSmoke`, `coarseWater`, 0 to 3 | run: thick smoke 118 to 148 FPS, no gain on a street or on water at 1440p |
| No light for smoke behind smoke | `openbf2.gfx.smokeLayers 1` | built, results not in yet |
| Room for more smoke, and faster smoke | `openbf2.gfx.particleRoom`, `openbf2.gfx.particleFast` | built, results not in yet |
| Heavy models of mods get lighter with the distance | `openbf2.gfx.autoLod 0.5` | built, results not in yet |
| No flicker between two levels of detail | `openbf2.gfx.lodSteady 1` | built, not run |
| Very large textures of mods fit into the memory of the card | `openbf2.gfx.textureFit 1` | built, results not in yet |
| Height maps beside the textures, for shaders that give flat walls, vehicles, ground and roads depth ([how to](docs/bf2ce/dx11-dx12-renderer.md#height-maps-beside-the-textures)) | `openbf2.gfx.heightMaps 1` | not built yet; needs a shader that reads them |
| One zip for the DX11 and DX12 files of a level: `Levels/<level>/client_dx12.zip` ([how to](docs/bf2ce/dx11-dx12-renderer.md#one-zip-for-the-files-of-a-level)) | the file is there | not built yet |
| Picture-in-picture scope: only the lens zooms, drawn with several threads ([page](docs/pip-scope.md), [tutorial](docs/tutorial-pip-scope.md)) | `openbf2.renderer.pipScope 1` | not built yet |
| Objects behind houses and hills are not drawn | `openbf2.gfx.hideCovered 1` | built, results not in yet |

### Good to know

- `BF2.exe` and `RendDX9.dll` must come from the same commit. A mix of old and new files can crash.
- Windows x64 client only. Not covered: x86, Linux, macOS, multisampling with all effects, Intel cards.
- Direct3D 12 is used without the parts of "DirectX 12 Ultimate", except for variable rate shading. No ray tracing on the card, no mesh shaders.
- Test code marked `[TEMP]` is still in the code.
- Open fault: on one laptop the game could not get its graphics device back after the first shader compile in full screen. Since 2026-12-26 the game can be closed then, and the renderer log says why.

Build the x64 client as described in [docs/building.md](docs/building.md).

## BF2CE features

This branch is the BF2CE base: kr4uzi's rebuild plus a fixed set of client, server and network improvements.
Every feature has a page and a tutorial. Start with the [BF2CE overview](docs/bf2ce/README.md).

| Feature | Page | Tutorial |
| --- | --- | --- |
| Tick rate (30, 60, 120, 240, 480) | [tickrate](docs/bf2ce/tickrate.md) | steps inside the page |
| Hit registration | [hit registration](docs/bf2ce/hit-registration.md) | [tutorial](docs/bf2ce/tutorial-hit-registration.md) |
| Tracers | [tracers](docs/bf2ce/tracer-speed.md) | [tutorial](docs/bf2ce/tutorial-tracer-speed.md) |
| Multithreading | [multithreading](docs/bf2ce/multithreading.md) | [tutorial](docs/bf2ce/tutorial-multithreading.md) |
| DX11 and DX12 renderer (work in progress) | [DX11 and DX12 renderer](docs/bf2ce/dx11-dx12-renderer.md) | [tutorial](docs/bf2ce/tutorial-dx11-dx12-renderer.md) |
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
