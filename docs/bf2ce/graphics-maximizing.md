# Graphics maximizing

Part of the collection `experimental/ce/graphics-settings-expanded` (graphics settings expanded; source branch `ce/feature/graphics-maximizing`). Built on `bf2cebase-mt`. **Not compiled or tested yet.** Content and example file: [content/graphics-maximizing](content/graphics-maximizing/requirements.md).

`[CHOSEN, not recovered]` This feature lets a PC with spare power draw farther and finer than retail. Every setting is a multiplier on the
retail value: 1 = retail, 2 = twice as far. It is meant for strong PCs and is not retail friendly. It does not touch the level view
distance or the video-option sliders; it multiplies their result. Client only. Nothing is sent over the network.

**Master switch.** `openbf2.gfx.enabled` must be 1 (default 0). At 0 every multiplier counts as 1 and the game is exactly vanilla,
also when you switch it off while playing. Nothing here was built or run by the author: all costs below are **assumed**, not measured.

## Where in the code

`Code/BF2/RendDX9/OpenBf2GfxScale.cpp/.h` (settings, file reader, console, apply). Small hooks in `Geom/` (terrain, decals, particles,
overgrowth, roads, object drawer), `RendDX9/ShaderManager.cpp`, `Ra/EffectManager.cpp`, `VideoOptions.cpp`, `BF2Render.cpp`.
Changed values are tracked so repeated apply never compounds, and going back to 1 restores the retail value.

## Commands

Range of every multiplier: 0.1 to 32 (outside is clamped; NaN is refused). "Live" = takes effect at once. "Level load" = read when the next level loads.

| Command | Default | What it does | When | Limit / cost (assumed) |
| --- | --- | --- | --- | --- |
| `openbf2.gfx.enabled 0\|1` | 0 | Master switch. 0 = retail. | live | |
| `openbf2.gfx.anisotropy 0..16` | 0 | Anisotropic filtering. 0 = retail limits (2/4). | live | GPU small |
| `openbf2.gfx.lodMult <f>` | 1 | Distance where cheaper LOD models start, all meshes. | live | CPU+GPU medium |
| `openbf2.gfx.lodMultStatic <f>` | 1 | Extra factor for static objects. | live | |
| `openbf2.gfx.lodMultVehicle <f>` | 1 | Extra factor for vehicles. | live | |
| `openbf2.gfx.lodMultSoldier <f>` | 1 | Extra factor for soldiers. | live | |
| `openbf2.gfx.cullMult <f>` | 1 | Object cull distance. Cannot pass the far plane (map view distance x slider). | live | CPU+GPU high |
| `openbf2.gfx.clutterMult <f>` | 1 | Minimum cull distance, small objects. Same limit. | live | |
| `openbf2.gfx.pcoCullMult <f>` | 1 | Extra factor for player controlled objects (vehicles). | live | |
| `openbf2.gfx.terrainLodMult <f>` | 1 | Terrain LOD switch distance. | live | GPU medium |
| `openbf2.gfx.terrainTileNearMult <f>` | 1 | Ground texture tiles per patch, near layers. 2 = smaller squares, more detail per metre. Rounded to whole tiles, at least 1. | live | repetition is easier to see far away |
| `openbf2.gfx.terrainTileFarMult <f>` | 1 | Same for the far layer and the terrain outside the play area. | live | |
| `openbf2.gfx.grassMult <f>` | 1 | Grass draw radius. | live up to the pool size | CPU+GPU medium |
| `openbf2.gfx.grassMaxMult <f>` | 1 | Pool size for grass is built for max(grassMult, grassMaxMult). Cap 3 on x86, 6 on x64. | level load | memory |
| `openbf2.gfx.overgrowthMult <f>` | 1 | Near (full model) reach of bushes and small trees. | live | |
| `openbf2.gfx.overgrowthDistMult <f>` | 1 | Outer distance of overgrowth. Cap 4, at most 2 x map width. | level load | CPU+GPU medium to high, memory unverified |
| `openbf2.gfx.lightCullMult <f>` | 1 | Dynamic light distance. Quality 0 stays 0. Lights per mesh stay at 3. | live | |
| `openbf2.gfx.decalLifeMult <f>` | 1 | Bullet hole life time (20 s x factor). | live | CPU tiny |
| `openbf2.gfx.decalDistMult <f>` | 1 | Decal fade distance (50 m x factor). | live | |
| `openbf2.gfx.decalPoolMult <f>` | 1 | Decal pool (2048 records x factor). Cap 4 on x86, 8 on x64. | level load | memory small |
| `openbf2.gfx.particleDistMult <f>` | 1 | Particle view distance. | live | CPU medium |
| `openbf2.gfx.particleLodMult <f>` | 1 | Where particle detail tiers start. Never past the view distance. | live | |
| `openbf2.gfx.particlePoolMult <f>` | 1 | Particle pools. Cap 4 on x86, 8 on x64. Only when the pools are built: set it before the first level. | level load | memory |
| `openbf2.gfx.occlusionPlanesMult <f>` | 1 | How far static objects still count as occluders (60 m x factor). | live | CPU rises; GPU may win. Net effect unknown |
| `openbf2.gfx.roadLodMult <f>` | 1 | Road draw distance on its own (terrain LOD distance x 1.3 x factor). | live | GPU small |
| `openbf2.gfx.waterQualityMin 0..3` | 0 | Lowest water quality: 1 flat, 2 3D, 3 high 3D. 0 = follow the Terrain video option. | live (may hitch once) | GPU, water pass. Not tested with Terrain on Low |

## Not tested

Nothing has been compiled or run. Not known: the frame cost of each setting at 4K, memory of overgrowth at long distance, water quality 3
with Terrain on Low, tile seams at large factors. See the static review in the author's notes.
