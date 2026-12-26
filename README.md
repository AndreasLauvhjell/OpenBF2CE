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

**Newest: shader-checked, built 2026-12-24 (x64, no errors), not yet seen in the game in this form**
- `radialFog`: fog by the real distance to the camera, so nobody sees farther at the side of the picture than in the middle. On by default, only with the 2026 zips.
- `objectLight`: new ray traced light maps for walls, roofs and bridges, 5 cm per texel. The light map files are separate and not in this branch. The shade of a bridge goes away when the bridge is destroyed.
- Exact light tiles for `manyLights`. Code for `ps_5_1` and three compute shaders that nothing calls yet.
- Calmer edges in water, foam and sun lines, and no double near light on walls with new light maps.
- 2026 realistic: light of the sky and shade in the houses, lit smoke, marks with the light of their place, trees and grass towards the sun, exposure that keeps sunny ground from getting white, and `closeDetail`, `skyDetail`, `streetMirror`, `waterDepthColor`.
- Depth in compiled roads and on vehicles (`parallax`). The outline of a vehicle stays the same: this is not tessellation.
- `waterFoam`: waves break on the shore and leave foam. Full waves on levels at the sea, a thin line of foam on lakes and rivers.
- `vehicleShade`: soft dark shade on the ground under and beside vehicles, also under a grey sky.
- `groundTiling`: ground without a pattern that repeats. Fields, wheel tracks and paving stay as they are.
- `wetGround`: puddles mirror the sky and the houses, and the mud round them looks wet.
- `lampDirection`: lamps light forward in a wide cone and not the wall behind them (not tested yet).
- `hillShade`: mountains keep the sun off aircraft, soldiers, trees and smoke (not tested yet).
- `thingShadows`: handles, hatches and ladders throw their own small shadow on a vehicle, 0.6 cm for each texel near the camera (not tested yet).
- `roundEnds`: the flat ends of sandbag walls look round (not tested yet).
- `grassTufts`: free-standing tufts of grass in place of wide cards, as much and as high as before (not tested yet).
- `wind`: the air of rotors and low jets bends plants and makes rings on water; maps without a wind are nearly still (not tested yet).
- `smokeLightFast`: cheaper light on smoke (not built yet; 2 in the Realistic settings file).
- `fogDetail`, `bounceDetail`, `sunShadowDetail`, `mirrorDetail`: 0 to 3, the same light worked out more or less exactly (not built yet; 2 = as before).
- `waterWake`, `wheelDust`, `smokeShape`, `barrelSmoke`: foam behind boats, dust and smoke with a light and a dark side, thin smoke from a barrel that is too hot (not tested yet).
- `realGloss`, `localMirror`: one roughness for each texture, and shiny things mirror the room or the street that they stand in (not tested yet). The roughness table and the pictures are not in this branch.
- `lampShadowSoft`, `lampShadowQuick`, `lampContact`: shadows of lamps get soft edges, short lights such as explosions throw shadows too, and boots and wheels stand on the ground (not tested yet).
- `farShade`, `farRelief`: hills and houses far away keep their shade, and slopes far away show their gullies (not tested yet). The shade needs a file for each map that is not in this branch.
- `skyMirror`, `specularAA`: shiny things and water mirror the sky as it is now, and far metal does not glitter (not tested yet).
- `godRays`, `smokeShade`, `smokeAir`: rays of the sun in dusty air, smoke throws a soft shadow, and dark rays behind smoke (not tested yet).
- `lodFade`: houses and vehicles change softly to their simpler shape (not tested yet).
- `heatHazeBarrel`, `heatHazeExhaust`, `barrelGlow`, `sightBlur`: hot air over barrels and behind engines, a dull red glow of a barrel that is too hot, and a sharp front sight while you aim (not tested yet).
- `flameLight`: fires and burning cars light what is round them, and the light flickers with the flame (not tested yet).
- `realFlash`: shots and explosions give light as real ones do: strength, colour and time (not tested yet).
- `fireSize`: the light of a fire or an explosion has the size of the flame, 1 is the default (not tested yet).
- `rockRelief`: rough rock instead of smooth hills. Only light and shade, the ground keeps its shape.
- `farRelief`: slopes and mountains far away show gullies in light and shade, also the hills round the level.
- `grassShape` and `grassBlend`: grass without visible triangles, stars, rows and dark lines. As much grass and as high as before.
- `weaponLights` and `tracerLights`: shots of ordinary weapons and their tracers give light. Off in the settings files.
- Light: a clear sky lights by direction, no violet or green cast on walls and ground, no glow on things in the shade, bumps lit from the right side where a texture is mirrored, bright fog stays bright, and the eye opens far only inside houses.
- `modelNormals`: normal maps for hand weapons and wrecks that do not name one. The table is separate and not in this branch.
- The first start compiles the shaders on several threads (`BF2_SHADER_THREADS`, 0 = off).
- Ready settings files for both 2026 versions: `docs/bf2ce/content/dx12-enhanced/openbf2-clientsettings-2026-realistic.con` and `-faithful.con`.
- The depth effects were not drawn in a window that does not fit on the screen (3840x2160 on a 4K screen). Repaired, not run yet.
- The multithreading work of `wip/cedar` up to `160458877` is merged. Its switches are environment variables (`BF2_DX_*`), off by default. Leave `openbf2.mt.drawContexts` at 0 with the 2026 versions. Leave `BF2_DX_REVDEPTH` off with them.
- The three zip files hold exactly these sources. All shaders without permutations and a choice of the permutations of walls, vehicles and soldiers went through the compiler check (FXC) without a fault; an earlier state of today passed with all permutations at High. The zip files that ran in the game are in the commit that is named at the top.

**New, built 2026-12-23 (x64), not yet seen in the game in this form**
- `parallax` (depth in walls, ground, roads and vehicles from height maps; the height maps are a separate zip that is not in this branch), `softShadows` (soft edges of sun shadows), `waterMirror` (calm water mirrors its banks). All off by default. Checked offline only: the shaders translate, and each was compared with an exact picture.

**Good to know**
- `BF2.exe` and `RendDX9.dll` must come from the same commit. A mix of old and new files can crash.

**Switches** (`openbf2.gfx.enhanced.<name>`, 0 = original path): `manyLights`, `effectLights`, `flameLight`, `realFlash`, `fireSize`, `realGloss`, `hillShade`, `lightFalloff`, `shadowOvergrowth`, `bloom`, `postPolish`, `heatHaze`, `shockwave`, `lampShadow`, `mirror`, `ssao`, `softParticles`, `dof`, `cloudShade`, `sunHaze`, `volumetricFog`, `godRays`, `objectLight`, `wind`, `surface`, `parallax`, `modelNormals`, `softShadows`, `waterMirror`, `streetMirror`, `localMirror`, `bumpLight`, `bounceFine`, `globalLight`, `lightMapDetail`, `closeDetail`, `skyDetail`, `water`, `waterFresnel`, `waterGlitter`, `waterDepthColor` (all 0 or 1, default 0), `lampGlow` (1 to 8, default 1), `radialFog` (0 or 1, default 1), `lightLimit` (1 to 1024 = no limit, default 1024), `weaponLights` and `tracerLights` (number of lights, 0 to 256 = no limit, default 0) and `lightFadeMeters` (metres, default 0).
What each one does and needs: [feature page](docs/bf2ce/dx12-enhanced.md#console-commands). Steps: [tutorial](docs/bf2ce/tutorial-dx12-enhanced.md).
Sources and origin of the shaders: [tools/gfx11/enhanced-shaders](tools/gfx11/enhanced-shaders/README.md).

## Work in progress: DX11 and DX12 renderer

This branch adds a Direct3D 11 and a Direct3D 12 renderer to the x64 Windows client, on top of the BF2CE base.
Direct3D 9 is still the default: the game looks and plays as before until you ask for another renderer.
With the original shaders, the picture of the new renderers is meant to be the same as that of Direct3D 9.
Direct3D 12 with the speed set can use many processor cores, and on a processor with eight or more cores it is faster than Direct3D 9 in the places that were measured.
The branch also has switches for heavy content of mods, for thick smoke and for less mouse delay. They are all off by default.
The server is not changed, and nothing of this goes over the network, so it works with every server.
The new shaders of 2026 (light, shade, fog, water) are not here. They are in the branch `wip/maple`, which contains this one.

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
