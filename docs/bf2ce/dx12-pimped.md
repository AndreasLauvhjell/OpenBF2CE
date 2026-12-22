# Shader tiers for the DX11/DX12 renderer

Status, 2026-12-22: work in progress. `RendDX9.dll` is built and had its first short runs. See [What was tested](#what-was-tested). Statements marked **(not tested)** come from the code only.

This branch adds changed shaders and some new passes on top of the DX11/DX12 renderer. With Direct3D 9 the game keeps its original picture.

- Requires: the DX11/DX12 renderer (branch `wip/cedar`). It does not work without it.
- Side: client only. No change to the network, the server or saved data.
- Steps to use it: [tutorial](tutorial-dx12-pimped.md). Files: [requirements](content/dx12-pimped/requirements.md).
- Where each shader comes from, and licences: [ORIGIN.md](../../tools/gfx11/enhanced-shaders/ORIGIN.md).

## Two parts

1. **The tier zip** changes the shaders of the ground, roads, houses, vehicles, soldiers, trees and sky. It works as soon as the zip is mounted. It has no console switch. To turn it off, mount the 2005 zip or none.
2. **The console switches** `openbf2.gfx.pimped.*` turn on new things: more lights, bloom, haze and so on. All are off by default. With all of them off and the 2005 zip, the renderer takes the original path.

## Tiers

| Tier | Zip | What it changes |
| --- | --- | --- |
| 2005 | `openbf2_shaders_2005_vanilla_client.zip` | nothing, original shaders |
| 2010 | `openbf2_shaders_2010_vanillaplus_client.zip` | less visible repeating of the ground texture, sun gloss at flat angles on houses |
| 2015 | `openbf2_shaders_2015_vanillaplusplus_client.zip` | also: sunlight through leaves, and the shaders for more lights, bloom, polish, heat haze and tree shadows |
| 2020 | `openbf2_shaders_2020_modern_client.zip` | also: relief on the ground, stronger bumps and contact shade on houses and vehicles, local contrast, shock wave |
| 2026 | `openbf2_shaders_2026_overkill_client.zip` | the same effects as 2020, stronger; no frame rate goal |

All strengths stand in one table: `tools/gfx11/enhanced-shaders/OpenBF2_Strength.fxh`. Rule for every value: the average brightness and colour of the scene stay close to the original.
Soldiers, grass and bushes get no extra contrast, so that nobody becomes easier or harder to see. The HUD, the menus and the name tags are not touched.

## Console commands

Type `openbf2.gfx.pimped.<name> <value>`. A change works at once. `0` always gives the original path.
At start-up the environment variable `BF2_GFX_PIMPED_<NAME>=1` does the same, for example `BF2_GFX_PIMPED_BLOOM=1`.

| Command | Values | Default | Needs | What it does |
| --- | --- | --- | --- | --- |
| `openbf2.gfx.pimped.manyLights` | 0, 1 | 0 | tier 2015+ | up to 256 lights on all surfaces instead of the few of the original; also a soft bright area around the sun at 2020+ |
| `openbf2.gfx.pimped.effectLights` | 0, 1 | 0 | `manyLights 1` | explosions and fires give light |
| `openbf2.gfx.pimped.lightFalloff` | 0, 1 | 0 | `manyLights 1` | softer edge of each light |
| `openbf2.gfx.pimped.lightLimit` | 1 to 256 | 256 | `manyLights 1` | most lights in one picture; 256 = no limit |
| `openbf2.gfx.pimped.lightFadeMeters` | 0 or metres | 0 | `manyLights 1` | lights fade out at this distance; 0 = no fade |
| `openbf2.gfx.pimped.shadowOvergrowth` | 0, 1 | 0 | tier 2015+ | trees get the moving sun shadow |
| `openbf2.gfx.pimped.bloom` | 0, 1 | 0 | tier 2015+ | bright spots glow a little |
| `openbf2.gfx.pimped.postPolish` | 0, 1 | 0 | tier 2015+ | light sharpening, less banding; local contrast at 2020+ |
| `openbf2.gfx.pimped.heatHaze` | 0, 1 | 0 | tier 2015+ | hot air over explosions and fires |
| `openbf2.gfx.pimped.shockwave` | 0, 1 | 0 | tier 2020+ | a ring that bends the picture after a large explosion |
| `openbf2.gfx.pimped.waterFresnel`, `.waterGlitter`, `.waterDepthColor` | 0, 1 | 0 | the branch `theoretical/ce/feature/real-water` | water look; no visible effect on this branch |

These commands exist, but nothing uses them yet. They have no effect:
`openbf2.gfx.pimped.shadowTerrain`, `.shadowUndergrowth`, `.hdr`, `.dof`, `.softParticles`, `.ssao`, `.water`, `.heatHazeBarrel`, `.heatHazeScreen`, `.effectLightGlow`, and `openbf2.gfx.sm6`.

Values typed in the console are not saved. Put them in the [client settings file](tutorial-client-settings-file.md).

## Where it is in the code

| Part | Files |
| --- | --- |
| Switches and console names | `Platform/Gfx11/PimpedSwitches.h`, `RendDX9/RendererConsole.cpp` |
| Use of the changed shaders, own cache folder per zip | `Geom/PimpedShaderRedirect.cpp`; calls in `RendDX9/ShaderManager.cpp`, `RendDX9/Ra/EffectManager.cpp`, `RendDX9/Ra/RaShader.cpp` |
| List of lights, light textures | `Geom/ManyLightsFeed.cpp`, `Platform/Gfx11/d9/D9LightList.cpp`, `Geom/PimpedTextures.cpp`; call in `RendDX9/BF2Render.cpp` |
| Explosions and fires | `Core/PimpedFxEvents.h`, `Game/Objects/Fx/EffectBundle.cpp`, `Geom/EffectFlashLights.cpp`, `Geom/HeatHazeSources.cpp` |
| Passes over the scene | `RendDX9/PostProductionFrameWork.cpp` |
| Tree shadow | `Geom/Overgrowth/OvergrowthShadowReceiver.cpp` |

The game thread writes plain data only. All Direct3D calls are made on the thread that draws.

## What was tested

2026-12-22, one PC, Direct3D 12, 1920x1080, the map Dragon Valley with bots. `RendDX9.dll` came from this branch, `BF2.exe` and the server from the base.

| What | Result |
| --- | --- |
| Build of `RendDX9.dll`, 64 bit, optimized | no errors |
| All shaders of tier 2026, and tier 2005 against the original shaders, outside the game | all compile; tier 2005 gives the same instructions as the original. The only difference is two extra functions in a prepared water file, and that file is not in the 2005 zip |
| Tier 2005 in the game | runs, 156 to 170 frames per second at the first camera place |
| Tier 2026, no switches | runs, about 160 frames per second at the same place; the processor is probably the limit, so the cost of the shaders is not known |
| Tier 2026, `bloom` and `postPolish` | runs, 151 to 155 frames per second; all 13 changed shaders in use |
| All switches on | not finished: the run was stopped in the loading screen after 90 seconds |

Three crashes at the start of tier 2026 were found and fixed on that day: no sun in the main menu, a fixed 16 KB buffer for the shader code, and room for only 8 texture places in the state manager.

Not tested: `manyLights`, `effectLights`, `heatHaze`, `shockwave`, `shadowOvergrowth`, the water switches, tiers 2010 to 2020, expansion maps, Direct3D 11, a long game, and the changed parts of `BF2.exe`.
The public copy of this branch (`wip/maple`) leaves out test code and has not been compiled by itself.
Many source files still say UNCOMPILED or UNTESTED in their first lines. Those words are older than this test.

## Known faults and limits

- Leaves of near trees are too dark in tier 2026 (average brightness 136, original 154). Distant trees keep the original brightness, so near and far trees do not fit together.
- The relief on plaster walls is too strong in tier 2026. On wall posts it looks like waves.
- `postPolish` sharpens too much.
- Distant tree trunks are black, and there are small black lumps on the grass. Both show with the original shaders too, so they do not come from the tiers.
- The first start with a tier prepares about 1350 shaders in the loading screen. This took about three minutes. Later starts load in about 20 seconds. The same happens again after a change of a water switch.
- `BF2.exe` and `RendDX9.dll` must come from the same base commit of the DX11/DX12 renderer. A mix can crash.
- `effectLights`, `heatHaze` and `shockwave` need `BF2.exe` AND `RendDX9.dll` from this branch. With an older `BF2.exe` no explosion is reported, and nothing shows.
- The first explosion after start-up compiles a shader. The picture can stop for a moment.
- Expansion maps (`xpack`): only the flash lights of `effectLights` are added there, and the leaves stay original.
- Turning an effect switch off and on again while a fire burns can leave its light for up to 10 minutes.
- Maximum quality needs one zip at a time. Two mounted tier zips give a mix.
- The macOS and Linux clients, and the option `BF2_GFX_SEAM=ON`, do not build from this branch.
