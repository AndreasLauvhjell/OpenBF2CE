# Origin of the shader files

Written 2026-12-22. It says for every file where the text comes from.

How it was checked: every line, and every run of 7 words, was compared with the shaders of Battlefield 2 1.50 (225 files), with the shaders of
Project Reality (253 files) and with 1399 other shader files (Forgotten Hope 2, Battlefield 2142, Battlefield Play4Free and others).

- **Project Reality:** no text from it. The equal runs are short pieces such as `float2(0.5, -0.5)`, names that both have from the original game, and two published formulas (see below).
- **Other games and mods:** the same result, no text from them.

## 1. Written for this project

| File | Remark |
| --- | --- |
| `OpenBF2_Strength.fxh`, `OpenBF2_ManyLightsApply.hlsli`, `OpenBF2_ManyLightsTex.hlsli`, `OpenBF2_Mirror.hlsli`, `OpenBF2_SoftSmoke.hlsli`, `OpenBF2_Shadows.hlsli` | own code |
| `OpenBF2_CloudShade.hlsli`, `openbf2_sunhaze.fx` | own code (value noise and an integer hash, common technique) |
| `OpenBF2_AirFlow.hlsli` | own code (one format for the air of rotors, jets and explosions) |
| `openbf2_fogvolume.fx` | own code (a march through the depth buffer towards the sun, an ordered 4x4 pattern and value noise, common techniques) |
| `OpenBF2_Wind.hlsli` | own code (sums of sine waves, common technique) |
| `OpenBF2_SmokeAir.hlsli` | own code |
| `OpenBF2_Surface.hlsli` | own code after published formulas (GGX lobe, Schlick) |
| `OpenBF2_SpecularAA.hlsli` | own code after published formulas (Kaplanyan 2016, Tokuyoshi and Kaplanyan 2019, Toksvig 2005) |
| `OpenBF2_FarRelief.hlsli` | own code; waves in the cells of a grid after the idea of Gabor noise (Lagae and others 2009) |
| `OpenBF2_GroundFilter.hlsli`, `OpenBF2_RoadFilter.hlsli`, `OpenBF2_Tangent.hlsli` | own code |
| `OpenBF2_WaterLook.fxh` | own code; it uses names of the original water shader |
| `RaShaderLeafOGShadowed.fx` | own code: five settings and an include |
| `openbf2_heathaze.fx`, `openbf2_shockwave.fx` | own code, common technique |
| `openbf2_bloom.fx` | own code; uses formula F1 |
| `openbf2_polish.fx` | own code; uses formula F2 |
| `openbf2_nightvision.fx` | own code; what a tube does after public texts on image intensifiers (halo, gain, noise of counting, colour of P43) |
| `openbf2_gtao.fx` | own code after a published method (F3); uses F1 |
| `openbf2_exposure.fx` | own code; mean of the logarithm of the brightness, common method. Glare: own code after the published glare formula of Stiles and Holladay (also in CIE 146) |
| `openbf2_taa.fx` | own code; shift per frame, reprojection, variance clipping, Catmull-Rom fetch and upscaling over time are common methods |
| `openbf2_fsrinput.fx`, `OpenBF2_Temporal.hlsli` | own code; the second was cut out of `openbf2_taa.fx`. No code of FSR |
| `openbf2_bounce.fx` | own code after a published paper (Therrien, Levesque, Gilet 2023: "Screen Space Indirect Lighting with Visibility Bitmask"); no code copied |
| `openbf2_cull.hlsl` | own code; boxes and balls against six planes, the common method |
| `openbf2_sprites.hlsl` | own code after our `psmWriteParticleVertices` |
| `OpenBF2_RadialFog.hlsli`, `add-radial-fog.py` | own code; fog by the real distance, a common method |
| `openbf2_lighttiles.hlsl` | own code; a ball against the four sides of a tile, the common method of tiled lighting |
| `OpenBF2_LampAir.hlsli` | own code; closed sum of our own falloff curve along a ray, checked against a plain sum |
| `OpenBF2_NightSide.hlsli`, `OpenBF2_ThingNormal.hlsli` | own code |
| `OpenBF2_LateLamps.hlsli` | own code |
| `OpenBF2_LateFog.hlsli`, `gen-smokeair.py` | own code; the light of the fog is that of `OpenBF2_FogLight.hlsli` |
| `OpenBF2_SmokeLight.hlsli`, `OpenBF2_SunShade.hlsli`, `OpenBF2_BounceMap.hlsli`, `OpenBF2_BounceFine.hlsli` | own code; the light of a smoke ball is a formula fitted to our own path tracer |
| `OpenBF2_HillShade.hlsli` | own code |
| `openbf2_lampshadow.fx`, `OpenBF2_LampShadow.hlsli` | own code |
| `openbf2_sunmap.fx`, `OpenBF2_SunMap.hlsli` | own code from the published method of soft shadows (R. Fernando, "Percentage-Closer Soft Shadows", 2005) |
| `OpenBF2_GroundShadow.hlsli`, `OpenBF2_ThingShade.hlsli`, `pack-ground-shadow.py` | own code; the filter is the well known Catmull-Rom spline |
| `OpenBF2_ObjectLight.hlsli` | own code |
| `OpenBF2_StreetMirror.hlsli` | own code; the common method of reflections from the picture, one direction of the GGX lobe for each pixel, checked against a traced street |
| `OpenBF2_LocalMirror.hlsli` | own code; the common method of reflection probes with distance |
| `openbf2_skypicture.fx`, `OpenBF2_SkyMirror.hlsli` | own code; stereographic picture of the dome and the usual GGX blur |
| `OpenBF2_WaterDepth.hlsli` | own code; the law of absorption (Beer and Lambert) and of refraction (Snell). The share of the reflection in `OpenBF2_WaterLook.fxh` follows Bruneton, Neyret and Holzschuch, "Real-time realistic ocean lighting" (2010), formula only |
| `OpenBF2_WaterFoam.hlsli` | own code; waves in shallow water move with sqrt(g * depth), the net of foam is the usual distance to the nearest random points (Worley) |
| `OpenBF2_WaterAir.hlsli` | own code |
| `OpenBF2_WaterWake.hlsli` | own code; waves behind a boat spread at 19.5 degrees (Kelvin), for fast boats narrower |
| `OpenBF2_WheelDust.hlsli`, `test-cloud-cover.py` | own code; noise in three steps |
| `test-smoke-light.py` | own code; the usual photon count |
| `OpenBF2_SmokeLayers.hlsli` | own code: thickness of the smoke in 16 slices of the drawing order |
| `openbf2_barrelsmoke.fx` | own code |
| `openbf2_barrelglow.fx` | own code |
| `OpenBF2_ShoreWet.hlsli` | own code; Schlick for the shine |
| `OpenBF2_CloseDetail.hlsli` | own code; value noise in six sizes (a well known method), the strengths chosen on pictures of the game |
| `openbf2_handdepth.fx`, `OpenBF2_HandShade.hlsli` | own code; the common method of screen space shadows and corner shade, tuned against a traced model of a rifle |
| `OpenBF2_RealGloss.hlsli` | own code; text book formulas (GGX, Smith, Schlick, split sum), the short curves are fitted to our own sum over the lobe |
| `OpenBF2_SkyShine.hlsli` | own code; text book formulas (GGX, Smith, Schlick), the short curve is fitted to our own sum over them |
| `OpenBF2_Crown.hlsli` | own code; light through a medium of leaves (Beer-Lambert law), the sky part fitted to our own calculation |
| `OpenBF2_PlantLight.hlsli` | own code |
| `OpenBF2_DepthLift.hlsli`, `gen-depthlift.py` | own code; the list of parts is our own study of the meshes (names and numbers) |
| `OpenBF2_LodFade.hlsli` | own code |
| `openbf2_sightglass.fx` | own code |
| `openbf2_air.fx` | own code after text book optics; the light of fine drops is the published fit of Jendersie and d'Eon (2023) |
| `openbf2_sightblur.fx` | own code after the thin lens formula |
| `openbf2_dof.fx` | own code after the thin lens formula |
| `openbf2_hdr.fx`, `OpenBF2_PostFx.hlsli` (drafts) | own code; the tone curve is F4; `openbf2_hdr.fx` uses F2 |

## 2. Changed copies of original Battlefield 2 shaders

The original text belongs to DICE / Electronic Arts. Only our changes are ours. "Added" and "removed" count lines against the original 1.50 file, without differences in space at line ends.

| File | Original | Original lines | Added | Removed | Other origin |
| --- | --- | --- | --- | --- | --- |
| `obf2_bf2_Decals.fx` | bf2 `Decals.fx` | 230 | 88 | 0 | |
| `obf2_bf2_MeshParticleMesh.fx` | bf2 `MeshParticleMesh.fx` | 162 | 23 | 0 | |
| `obf2_bf2_NonScreenAlignedParticles.fx` | bf2 `NonScreenAlignedParticles.fx` | 294 | 35 | 3 | |
| `obf2_bf2_Particles.fx` | bf2 `Particles.fx` | 357 | 72 | 8 | |
| `obf2_bf2_RaShaderBM.fx` | bf2 `RaShaderBM.fx` | 502 | 67 | 0 | F5 |
| `obf2_bf2_RaShaderLeaf.fx` | bf2 `RaShaderLeaf.fx` | 250 | 93 | 3 | |
| `obf2_bf2_RaShaderSM.fx` | bf2 `RaShaderSM.fx` | 452 | 43 | 0 | F5 |
| `obf2_bf2_RaShaderSTM.fx` | bf2 `RaShaderSTM.fx` | 587 | 104 | 1 | F5 |
| `obf2_bf2_RoadCompiled.fx` | bf2 `RoadCompiled.fx` | 262 | 32 | 0 | relief from a height map (switch `parallax`, own code) |
| `obf2_bf2_SkinnedMesh.fx` | bf2 `SkinnedMesh.fx` | 2187 | 30 | 4 | F5 |
| `obf2_bf2_SkyDome.fx` | bf2 `SkyDome.fx` | 339 | 123 | 14 | F2 |
| `obf2_bf2_StaticMesh.fx` | bf2 `StaticMesh.fx` | 723 | 18 | 0 | made by `gen-staticmesh.py` |
| `obf2_bf2_TerrainShader_Hi.fx` | bf2 `TerrainShader_Hi.fx` | 1074 | 296 | 0 | **L1, MIT** |
| `obf2_bf2_Trail.fx` | bf2 `Trail.fx` | 336 | 53 | 3 | |
| `obf2_bf2_RaShaderRoad.fx`, `obf2_bf2_RaShaderRoadDetail.fx`, `obf2_bf2_RaShaderRoadDetailNoBlend.fx` | bf2 file of the same name | made by `gen-road.py`: light, cloud shadows and contrast as in `obf2_bf2_RoadCompiled.fx` | | | |
| `obf2_bf2_RaShaderTrunkOG.fx`, `obf2_bf2_RaShaderTrunkSTMDetail.fx` | bf2 file of the same name | made by `gen-trunk.py`: a few lines for the cloud shadows and the wind | | | |
| `obf2_bf2_` and `obf2_xpack_`: `TerrainShader_Shared.fx`, `RaShaderBMadditive.fx`, `RaShader1Dif.fx`, `RaShader1Dif1BoneSkinned.fx` | bf2 and xpack file of the same name | made by `add-radial-fog.py --stock`: only the distance that the fog counts with. In `RaShaderBMadditive.fx` also the soft edge of the glow round lamps, by hand. The bf2 `TerrainShader_Shared.fx` also has gullies on the hills round the level (`OpenBF2_FarRelief.hlsli`) | | | |
| `obf2_bf2_Undergrowth.fx` | bf2 `Undergrowth.fx` | 959 | 90 | 4 | |
| `obf2_xpack_RaShaderSTM.fx` | xpack `RaShaderSTM.fx` | 1251 | 49 | 0 | F5 |
| `obf2_xpack_SkinnedMesh.fx` | xpack `SkinnedMesh.fx` | 2181 | 30 | 4 | F5 |
| `obf2_xpack_TerrainShader_Hi.fx` | xpack `TerrainShader_Hi.fx` | 1360 | 214 | 5 | **L1, MIT** |
| `RaShaderTrunkOGShadowed.fx` | bf2 `RaShaderTrunkOG.fx`, with a new name | about 87 % of the code lines are original | | | |
| `openbf2_waterbase_enhanced.fx` | `openbf2_waterbase.fx` of `theoretical/ce/feature/real-water`, which builds on bf2 `RaShaderWaterBase.fx` | about 36 % of the code lines are original | | | |

The scripts `gen-*.py` hold single lines of the original files as search text.
The zips hold no unchanged original file (checked with `check-zips.py --stock`).

## 3. Code from others, with licence

**L1. Hex grid** (`obf2Hash`, `obf2HexGrid` in the two terrain files). They follow the functions `hash` and `TriangleGrid` of
[hextile-demo](https://github.com/mmikk/hextile-demo) by Morten S. Mikkelsen step by step. MIT licence, "Copyright (c) 2022 mmikk".
The full licence text stands in both files at that place, so every zip with a terrain file holds it too.
Paper: Mikkelsen, "Practical Real-Time Hex-Tiling", JCGT 11(3), 2022.

## 4. Published formulas

No licence text is known for F1, F2, F3 and F5. They are formulas or methods, written in our own code.

| | Formula | Source |
| --- | --- | --- |
| F1 | interleaved gradient noise (one line, three constants) | Jimenez, "Next Generation Post Processing in Call of Duty: Advanced Warfare", SIGGRAPH 2014 |
| F2 | sine hash (one line, `12.9898, 78.233, 43758.5453`) | in general use, first author unknown |
| F3 | ground truth ambient occlusion | Jimenez and others, "Practical Real-Time Strategies for Accurate Indirect Occlusion", 2016 |
| F4 | tone curve fit (five constants) | Krzysztof Narkowicz, "ACES Filmic Tone Mapping Curve", 2016; the author gives it free under CC0 or MIT |
| F5 | GGX (Trowbridge-Reitz) highlight, Schlick edge term | text book formulas |

## 5. Not in this folder

`Code/BF2/Platform/Gfx11/fx/Sm6Compiler.cpp` uses the header `dxcapi.h` of the Windows SDK. No file of the DirectX shader compiler (DXC) is in the repository.
