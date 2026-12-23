# Real water and wind: tutorial

Branch: `theoretical/ce/feature/real-water`. Based on `f8cd6928e` (Kr4uzi/OpenBF2 `main`).

> **Status: theoretical.** This branch was rebased onto the base above by hand-resolving conflicts.
> It was **never compiled on this base** and **never run in the game**. Earlier revisions of the same
> work were syntax-checked on an older base (`dx9_43`), the shader files were compile-checked with the
> legacy `d3dx9_31` path (vs_2_0, ps_2_0/2_a/2_b/3_0), and the wave and shore maths were checked with
> offline simulations. None of that replaces a build and a play test on this base.

Everything described here is **off by default**. With every switch at its default the game behaves
like the base. All switches live on the `openbf2` console object. Set the same values on the server and
on every client (put them in the server `openbf2.con` and the client settings file), because physics,
waves and flow are computed on both sides from the same shared tick.

The console rows are defined in `Code/BF2/Game/Main/OpenBF2WindConsole.cpp` (physics side) and
`Code/BF2/Geom/WaterWind.cpp`, `Code/BF2/Geom/WaterShader.cpp` (renderer side). Each file lists the
default and the range of every row next to its definition.

## 1. Wind moves bodies (`openbf2.physics.windScale`)
```
openbf2.physics.windScale 1
WindManager.globalWindSpeed 8
WindManager.globalWindDirection 1/0/0
```
The retail wind value is fed into body drag. Per-consumer scales: `windScaleSoldier`, `windScaleVehicle`,
`windScaleWing`, `windScaleOther`. `openbf2.physics.windMax` limits the wind speed used (15 m/s).
Sleeping bodies are not woken by wind. A scale of 0 is the retail behaviour.

## 2. Water pattern drifts with the wind (`openbf2.water.windScroll`, client only, 3D water)
```
openbf2.water.windScroll 1
```
Reads the global wind (needs the wind values of step 1). `windScrollScale` (0.03) sets how fast the
pattern drifts as a fraction of the wind speed; `windScrollMax` limits the speed used.

## 3. Gusts (`openbf2.wind.gusts`)
```
openbf2.wind.gusts 1
openbf2.wind.gustAmplitude 0.5
openbf2.wind.gustPeriod 8
```
The wind speed swings over time. The swing is computed from the shared world tick
(`WorldPref::getTickCount`), so server and clients agree. It feeds steps 1, 2 and 4.
The client hands the current gust factor to the renderer once per frame
(`openbf2.water.windGustFactor`, do not set it by hand).
The clock and the gust lattice use `water_time::ticksPerSecond()`: 30 by default; a tick-rate source can call `water_time::setTicksPerSecond(rate)` once (same value on server and clients). Nothing calls it in this branch.

## 4. Waves for floating bodies (`openbf2.water.waves`)
```
openbf2.water.waves 1
```
Boats and floaters heave with Gerstner waves (up to 4 waves, driven by wind speed and direction).
Rows: `wavesCount`, `wavesAmplitude`, `wavesLength`, `wavesSteepness`, `wavesSpread`, `wavesMinWind`,
`wavesShoreDepth`, `wavesWindExponent` (0.5..3, default 1 = wave size linear in the wind below 12 m/s; 1.5 gives calmer small waves, fits lakes better than the open sea). Each wave is also limited to a steepness a*k <= 0.35 (only extreme values reach it). Soldiers, camera, AI, effects and projectiles keep the flat water level.
Without the shader layer (below) the picture stays flat.

## 5. Currents and waterfalls (`openbf2.water.flow`)
```
openbf2.water.flow 1
openbf2.waterFlowAdd 100 200 60 12 0 2.0
openbf2.waterFlowAddFall 300 250 20 3.0 4.0
```
`waterFlowAdd cx cz halfLength halfWidth yawDeg [speed]`: a river segment.
`waterFlowAddFall cx cz radius speed [sink]`: a plunge pool. `openbf2.waterFlowClear` removes all.
A level can ship `openbf2-water-flow.con` with these lines. With `openbf2.water.flowAutoLoad 1`
(set before the level loads) it runs at level load on the server and on every client.
Waterfalls without coordinates: in that file write
`openbf2.waterFlowTemplate <objectTemplateName> <radius> <speed> <sink>`; every object of that template
becomes a plunge pool (a side table, no template change; needs `flow 1` and `flowAutoLoad 1`).
Tuning rows: `flowMax`, `flowScaleVehicle/Soldier/Other`, `flowRelax`, `flowMaxAccel`, `flowWakeSpeed`, `flowPulse`, `flowSinkCap` (0/1, default 0; 1 limits the summed downward push of overlapping plunge pools to `flowMaxAccel`). The push relaxation is limited to the tick rate so a low tick rate cannot overshoot.

## 6. Shader layer: the picture follows the waves (`openbf2.water.shader`, client only)
The renderer replaces the water base include (`RaShaderWaterBase.fx`) with an OpenBF2 file.
The shipped files stay reachable under the names `openbf2_orig_waterbase.fx` (and the xpack path).
1. Copy two files into your mod's `shaders/` folder: `Code/BF2/RendDX9/Shaders/openbf2_waterbase.fx` and
   `Code/BF2/RendDX9/Shaders/openbf2_waterwaves.fxh` (the shared wave vertex code that the `.fx` includes).
2. If the mod uses the expansion-pack water files, also copy
   `Code/BF2/RendDX9/Shaders/openbf2_waterbase_xpack.fx` AND a second copy of `openbf2_waterwaves.fxh` into
   `mods/xpack/shaders/` of the mod (the xpack file includes it by its `mods/xpack/shaders/` path).
   Waves then fade per vertex along the shore. The two copies of the `.fxh` are identical.
   Summary of the files to copy: `shaders/openbf2_waterbase.fx`, `shaders/openbf2_waterwaves.fxh`,
   `mods/xpack/shaders/openbf2_waterbase_xpack.fx`, `mods/xpack/shaders/openbf2_waterwaves.fxh`.
   Best: put all four files in the mod's zip/archive. The engine maps `shaders/X`, `mods/<mod>/shaders/X` and
   `mods/xpack/shaders/X` to the same virtual path and the first mounted archive with the name wins, so one copy of
   `openbf2_waterwaves.fxh` in a mounted archive is enough and the folder does not matter. A loose file in
   `mods/xpack/shaders/` is not verified.
3. In the client settings or the console: `openbf2.water.waves 1`, `openbf2.water.shader 1`, then
   `shadermanager.reloadAllEffects`. Use the same wave values as the server.
4. Optional looks (reload effects after each change): `shaderPhases 1`, `shaderFoam 1`; tuning rows
   `shaderPhaseScale`, `shaderPhasePeriod`, `shaderWaveNormal`, `shaderFoamThreshold`, `shaderFoamGain`.
5. Both `waves 1` and `shader 1` are needed for moving waves. Shader 1 alone gives no wave data (phases
   and foam still work). Waves 1 alone gives physics waves on a flat picture.
6. DX12 water look (a separate branch): if the console row `openbf2.gfx.enhanced.water` exists and is 1, the engine uses
   `openbf2_waterbase_enhanced.fx` (from that branch) instead of our file for the vanilla base. The order is:
   enhanced.water 1, else `openbf2.water.shader 1` (ours), else stock. The expansion-pack base ignores enhanced.water
   (their file is written for the vanilla form only): it follows `openbf2.water.shader 1` -> our xpack file, else stock. The row belongs to the other branch and is only read here; without it
   nothing changes. With enhanced.water 1 our foam (`shaderFoam`) is skipped, their coastal foam replaces it. The wave
   constants are still written only while `openbf2.water.shader` is 1, so set both for moving waves.
7. `shaderGridCells` 0 = automatic (128 cells per 256 m patch edge with the shader on, retail 64
   otherwise); set 64 or 128 to force. If the file is missing in the mod, the shipped shader is kept and
   one line is logged. Water-plane meshes and 2D water stay as shipped.

The wave constants reach the renderer as one text line per frame (`openbf2.water.shaderWaveData`),
written from the game image to the renderer through the console binding in
`Code/BF2/Game/Main/WaterRenderLink.h`. **On this base that binding route is unverified** (it was
proven in-engine only on the older base).

## Dependencies between steps (to lift one out alone)
| Step | Needs | Files |
|---|---|---|
| 1 wind on bodies | nothing | `Physics/PhysicsWind.*`, hooks in `PhysicsNode`, `PointPhysicsNode`, `RotationalPointPhysicsNode`, `SoldierPhysicsNode` (both arithmetic arms) |
| 2 water scroll | step 1 (global wind); step 3 optional | `Geom/WaterWind.*`, hook in `Geom/TerrainDraw.cpp`, gust publish in `Game/Main/BF2Render.cpp` |
| 3 gusts | step 1 (`physics_wind::sample`) | `Physics/WaterTime.*`, gust rows in `OpenBF2WindConsole.cpp` |
| 4 waves | step 1 (`globalWind()`), step 3 (`water_time::now`) | `Physics/WaterWaves.*`, hooks in `PhysicsFloatingBundle`, `PointResponsePhysics`, `RotationalPointResponsePhysics`, `ResponsePhysics`, cache invalidation in `Heightmap.cpp` |
| 5 flow | step 3 (`water_time::now`); `sinD` from `WaterWaves.cpp` | `Physics/WaterFlow.*`, `WaterFlowAutoLoad.*`, `WaterFlowTemplates.*`, hooks in `PhysicsFloatingBundle`, `SoldierResponse`, `GameLogic.cpp`, `ObjectManager.cpp` |
| 6 shader | step 4 for wave data; step 3 for gusts | `Geom/WaterShader.*`, `RendDX9/Ra/EffectManager.cpp` (include redirect), `RendDX9/Effect.cpp` (`effectSetFloatsByName`), `Geom/TerrainDraw.cpp`, the two `.fx` files, `Game/Main/WaterRenderLink.h`, wave publish in `BF2Render.cpp` |

Steps 4 and 5 both hook `PhysicsFloatingBundle.cpp`; take both hunks together or merge by hand.
Build lists touched: `CMakeLists.txt`, `Code/Build/renddx9.cmd`, `Code/Tests/syntaxcheck.cmd`.

## Test blocks
### All on (the wind needs a real value first)
```
WindManager.globalWindSpeed 8
WindManager.globalWindDirection 1/0/0
openbf2.physics.windScale 1
openbf2.physics.windMax 15
openbf2.water.windScroll 1
openbf2.wind.gusts 1
openbf2.wind.gustAmplitude 0.5
openbf2.wind.gustPeriod 8
openbf2.water.waves 1
openbf2.water.flow 1
openbf2.water.flowAutoLoad 1
openbf2.waterFlowClear
openbf2.waterFlowAdd 100 200 60 12 0 2.0
openbf2.waterFlowAddFall 300 250 20 3.0 4.0
openbf2.water.shader 1
openbf2.water.shaderPhases 1
openbf2.water.shaderFoam 1
shadermanager.reloadAllEffects
```
### All off (vanilla)
```
openbf2.physics.windScale 0
openbf2.water.windScroll 0
openbf2.wind.gusts 0
openbf2.water.waves 0
openbf2.water.flow 0
openbf2.water.flowAutoLoad 0
openbf2.water.shader 0
openbf2.water.shaderPhases 0
openbf2.water.shaderFoam 0
openbf2.water.shaderGridCells 0
openbf2.waterFlowClear
shadermanager.reloadAllEffects
```
All off must behave exactly like the base. All on: boats and soldiers must not sink, launch or drift out
of sync between server and client.

## Known limits
- Only 4 waves; the surface is a vertex displacement on a fixed grid (no tessellation, no normal map).
- Waves in physics apply to floating bodies and vehicles; soldiers, camera, AI, effects and projectiles use flat water.
- The shader replaces the water base include only; water-plane meshes and 2D water are untouched.
- Lake edges next to the open sea fade from the sea mask (a 0.34 m offset was measured in the offline sim).
- The server needs no shader; clients without the `.fx` file keep the shipped water.
- Wind does not wake sleeping bodies.
- Flow volumes are global tables (not saved with the level except through `openbf2-water-flow.con`).
- Threads: wind, waves and flow are read and written on the game (main) thread only: console setters, the simulation tick,
  the level-load hook and the wave publishing in `BF2Render::render`. The renderer reads the published wave constants and
  the global wind in its draw stage. With a separate render thread (an experimental multithreading branch, not part of this
  base) a draw can see wave constants or wind from the next tick: at worst one frame with a mixed set. All loops are
  bounded by fixed array sizes, so this is a visual glitch, not a memory error. No locks are used.
- Shared clock: `water_time::now()` comes from `WorldPref::getTickCount()`. On a client that tick is re-anchored to the
  server tick during prediction replay (`GameClient.cpp`, `handleControlObjectState`), so wave phase, gusts and flow pulse
  match the server. This was read from source; the PE was not checked (no symbols in the BF2.exe image).

## Needed verifications (not done on this base)
- Build and syntax gates (`Code/Tests/syntaxcheck.cmd`) on `f8cd6928e`.
- Both arithmetic arms of the drag code (x87 emulation arm and plain arm) after the hook substitution.
- The console binding `mainConsoleObjects->getConsoleObject("openbf2", "water.*")` reaching the RendDX9 rows.
- ELF/PE: `HeightmapCluster::getWaterLevelInWorldCoords` is a virtual with no direct callers (checked on the ELF ia32 image only);
  `WorldPref::incTickCount` is called from `ClientGameLogic::update` and `ServerGameLogic::uPlaying`
  (shared tick); the `PhysicsFloatingBundle::updatePhysics` wake call was seen only as an unnamed virtual slot.
- Cell edge of the water grid (`m_patchSize` 128 x `m_primaryWorldScale.x` 2.0 = 256 m) is a constructor default, not checked per level.
- Server and client agreement of waves and flow with a real client join, a map reload and a reconnect.

## What DX11/DX12 would add
Hull/domain tessellation (distance-adaptive density instead of a fixed grid), a compute-shader FFT ocean
(hundreds of waves instead of 4), displacement maps with correct normals, a GPU foam pass (history, boat
trails), depth-aware shore fade and refraction per pixel, wave data from a structured buffer instead of
constant registers, GPU particles that read the same wind as the physics, and a real dynamic river
simulation. None of this is possible in the D3D9 path used here.
