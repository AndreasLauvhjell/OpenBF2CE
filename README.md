You may pick and choose, copy wholesale, build upon, tear down, reorganize and do whatever you want with the feature/fix branches I provided here. If you do something cool, let me know, I'd love to see it, and my ego would love a small 'credits' mention in the fine print if anything I do turns into some small part of your project.

I share this for the love of the game, quite literally and the BF2 modding community as a whole

# OpenBF2

## Work in progress: DX11 and DX12 renderer

This branch is the engine part: it lets the original game draw with Direct3D 11 or Direct3D 12 in place of Direct3D 9, with the same picture. With a processor of many cores it is also faster.
It does not make the game look new. The new look (light, shade, fog, water, smoke of 2026) is a set of shaders in another branch, `experimental/ce/dx12-enhanced-shaders`, which contains this branch and builds on it.
Take this branch if you want the original look, or a base for shaders of your own. Take the other one if you want the new look.

- For the x64 Windows client, on top of the BF2CE base. Direct3D 9 is still the default: nothing changes until you ask for another renderer.
- Direct3D 12 with the speed set uses many processor cores. With eight or more cores it is faster than Direct3D 9 in the places that were measured.
- There are switches for heavy content of mods, for thick smoke, for less mouse delay and for a scope with a picture of its own. They are all off by default.
- The server is not changed, and nothing of this goes over the network, so it works with every server.

**Start here:** [tutorial](docs/bf2ce/tutorial-dx11-dx12-renderer.md). Every switch: [feature page](docs/bf2ce/dx11-dx12-renderer.md).

### How to use it

| Renderer | Command line | Environment variable |
| --- | --- | --- |
| Direct3D 9 (default) | nothing | nothing |
| Direct3D 12, simple | `+dx12 1` | `BF2_GFX_DX12=1` |
| Direct3D 12 with the speed set (8 cores or more) | `+dx12 2` | `BF2_GFX_DX12=1` and `BF2_DX12_SPEED=1` |
| Direct3D 11 | `+dx11 1` | `BF2_GFX_DX11=1` |
| Direct3D 11 with the speed set | `+dx11 2` | `BF2_GFX_DX11=1` and `BF2_DX12_SPEED=1` |

The command line wins over the environment variable. The first start of a new shader set takes from some minutes to more than ten, because the game compiles its shaders once.

### State on 2026-12-26

- **Built:** everything up to commit `03383833`, as a part of `experimental/ce/dx12-enhanced-shaders` `5b44b178` (MSVC, x64). This branch alone was not compiled.
- **Run in the game:** rounds on twelve maps on 2026-12-25, on Mashtuur City on 2026-12-25 and 2026-12-26, and on seven maps on 2026-12-26, on two computers.
- **Not built yet:** Alt+Tab out of full screen and back with Direct3D 11 and 12. It passed 40 times on a small test program under Wine, not on Windows.
- **Built, but no result from the game yet:** the scope with a picture of its own, `depthFirst` in its present form, `heightMaps`, `lowLatency`, `lodSteady`, `autoLod`, `textureFit`, `hideCovered`, `particleRoom`, `particleFast`, and the shader pack for all settings.
- **Repaired and built, not confirmed in the game:** a crash when the game removes a mesh while its smoke or debris is drawn, and white or missing frame lines in the menu with Direct3D 11 and 12.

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
| Loading screen with a counter while shaders are compiled, and the game can be closed meanwhile | on | built, not checked in the game |
| Shader pack: a mod brings its compiled shaders ([how to](docs/bf2ce/dx11-dx12-renderer.md#finished-shaders-in-the-mod-openbf2-shaderspack)) | `openbf2-shaders.pack` in the mod folder; made with `BF2_SHADER_PACKMAKE=1` | built. A first pack was made before the maker went through all terrain, lighting and antialiasing settings; that part ran only on a test bench. Not in a release |
| Alt+Tab out of full screen minimises the game, and the way back is quick | on; `BF2_DX_FULLSCREENFOCUS=0` turns it off | not built yet, test bench only |
| Less work for a slow graphics card with heavy shaders: what is covered later is not shaded | `openbf2.gfx.depthFirst 1`, before the map loads | built, not tried. An older version saved 2.1 ms per frame on a GTX 1060, but the sky and the brightness were not the same, and the cause is not known |
| Shader sets of a mod: day, night, or one map ([tutorial](docs/bf2ce/tutorial-shader-sets.md)) | `openbf2.gfx.useModShaders 1` | built, not run |
| Less mouse delay when the graphics card is the slow part | `openbf2.gfx.lowLatency 1` | built, not run |
| Coarser shading where it is hard to see (needs a card with variable rate shading tier 2) | `openbf2.gfx.coarseShading`, `coarseSmoke`, `coarseWater`, 0 to 3 | run: thick smoke 118 to 148 FPS, no gain on a street or on water at 1440p |
| HDR10 on a screen that has it ([how it works](docs/bf2ce/dx11-dx12-renderer.md#hdr10)) | `openbf2.gfx.hdr 1`, DX12 | not built yet, test bench only. Light above white needs shaders that give it (2026 realistic) |
| Textures by number and many draws in one command, for shader model 6 ([how it works](docs/bf2ce/dx11-dx12-renderer.md#textures-by-number-and-joined-draws-bindless)) | `openbf2.gfx.bindless 1` or `2`, DX12, before the map loads | not built yet, test bench only. Needs a shader set for model 6, which is not in this branch |
| No light for smoke behind smoke | `openbf2.gfx.smokeLayers 1` | run on Mashtuur City with the shaders of 2026: 7 to 8 % less work for the card when smoke fills the picture, but up to 17 % more with a burning wreck. Leave it off for normal play |
| No work for the empty corners of smoke, same picture | `openbf2.gfx.smokeCorners 1` | not built yet, test bench only. All renderers |
| Light of smoke once for each picture and not for each pixel, same picture | `openbf2.gfx.smokeLightMap 1` | not built yet, test bench only. DX11, DX12, realistic shaders of 2026 |
| Room for more smoke, and faster smoke | `openbf2.gfx.particleRoom`, `openbf2.gfx.particleFast` | built, not run |
| Heavy models of mods get lighter with the distance | `openbf2.gfx.autoLod 0.5` | built, not run |
| No flicker between two levels of detail | `openbf2.gfx.lodSteady 1` | built, not run |
| Very large textures of mods fit into the memory of the card | `openbf2.gfx.textureFit 1` | built, not run |
| Textures in BC7, BC5, BC4 and BC6H: better quality at the size of DXT5 ([how to](docs/bf2ce/dx12-textures.md)) | put `<texture>_dx12.dds` beside the texture; `openbf2.gfx.dx12Textures 0` turns it off | not built yet, test bench only |
| Height maps beside the textures, for shaders that give flat walls, vehicles, ground and roads depth ([how to](docs/bf2ce/dx11-dx12-renderer.md#height-maps-beside-the-textures)) | `openbf2.gfx.heightMaps 1` | built, not tried; needs a shader that reads them |
| One zip for the DX11 and DX12 files of a level: `Levels/<level>/client_dx12.zip` ([how to](docs/bf2ce/dx11-dx12-renderer.md#one-zip-for-the-files-of-a-level)) | the file is there | built, and in the test mods of 2026-12-26; no log has confirmed yet that a level reads its files from it |
| Picture-in-picture scope: only the lens zooms, drawn with several threads ([page](docs/pip-scope.md), [tutorial](docs/tutorial-pip-scope.md)) | `openbf2.renderer.pipScope 1` | built, not tried with Direct3D 11 and 12 |
| Objects behind houses and hills are not drawn | `openbf2.gfx.hideCovered 1` | built, not run |

### Good to know

- `BF2.exe` and `RendDX9.dll` must come from the same commit. A mix of old and new files can crash.
- Windows x64 client only. Not covered: x86, Linux, macOS, multisampling with all effects, Intel cards.
- Direct3D 12 is used without the parts of "DirectX 12 Ultimate", except for variable rate shading. No ray tracing on the card, no mesh shaders.
- Test code marked `[TEMP]` is still in the code.
- Open fault: the game can stutter in the first minutes after you spawn. The likely cause is that the graphics driver prepares shaders at their first draw; it is not measured yet. `BF2_DX12_PIPEAHEAD=1` is written against that and has not been tried in the game.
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
