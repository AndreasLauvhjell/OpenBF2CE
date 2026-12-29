# Shader sources for the DX11/DX12 renderer

This folder holds all shader sources, the scripts that make the zips, and the origin list.
The finished zips are in [docs/bf2ce/content/dx12-enhanced](../../../docs/bf2ce/content/dx12-enhanced/requirements.md).
What the shaders do, all console commands and the known faults: [feature page](../../../docs/bf2ce/dx12-enhanced.md).

There is ONE set of sources for all tiers. Each zip gets a small generated file, `OpenBF2_Tier.fxh`, that says which tier it is.

## Files

| Files | What |
| --- | --- |
| `obf2_bf2_*.fx`, `obf2_xpack_*.fx` | changed copies of original game shaders, used in place of `shaders/<name>.fx` (and `mods/xpack/shaders/<name>.fx`) |
| `RaShaderLeafOGShadowed.fx`, `RaShaderTrunkOGShadowed.fx` | trees far away with the sun shadow |
| `openbf2_bloom.fx`, `openbf2_polish.fx`, `openbf2_heathaze.fx`, `openbf2_shockwave.fx`, `openbf2_dof.fx` | passes over the finished scene |
| `openbf2_gtao.fx`, `openbf2_sunhaze.fx`, `openbf2_fogvolume.fx` | contact shadow, warm haze and volumetric fog: passes over the scene before smoke and water |
| `openbf2_exposure.fx` | 2026 realistic: the eye gets used to dark and bright places, each part of the picture for itself (`localExposure`), and the glare of very bright light |
| `openbf2_nightvision.fx` | 2026: night vision goggles as real ones are (`nightVision`), in place of the colour table of the original |
| `openbf2_taa.fx` | 2026: smooth edges over time (leaves, wires, roofs), then the lost sharpness back. Also makes a full-size picture from a smaller world picture (`temporalScale`) |
| `openbf2_fsrinput.fx` | 2026, DX12: motion and depth of each pixel for FSR (`fsr`) |
| `OpenBF2_Temporal.hlsli` | where each pixel was one frame ago; shared by `openbf2_taa.fx` and `openbf2_fsrinput.fx` |
| `openbf2_bounce.fx` | 2026 realistic: light between surfaces, corners, short sun shadows; in place of `openbf2_gtao.fx` |
| `openbf2_cull.hlsl` | compute shader: which things are in the picture, for draws whose arguments lie on the graphics card. NOT RUN YET: no code calls it |
| `openbf2_sprites.hlsl` | compute shader: the four corners of each smoke and fire sprite, so the processor writes a sixth of the bytes. NOT RUN YET: no code calls it |
| `pack-enhanced-shaders.ps1 -Out <folder> -Grey` | a zip of 2026 realistic for measuring: walls, ground, roads, soldiers and vehicles show only their light. Light = (2 * value / 255) ^ 2.2, 1 = open flat ground in the sun. Turn exposure, glare, fog and mirrors off for it |
| `OpenBF2_RadialFog.hlsli`, `add-radial-fog.py` | fog by the real distance to the camera (switch `radialFog`), and the script that puts it into the overrides |
| `openbf2_lighttiles.hlsl` | compute shader: which lights reach which tile of the picture (`manyLights`). NOT RUN YET: no code calls it until the renderer has compute. `Geom/EnhancedLightTiles.h` does the same on the processor |
| `OpenBF2_LampAir.hlsli` | 2026 realistic: lamps, flashes and explosions light the fog round them |
| `OpenBF2_SmokeLight.hlsli`, `OpenBF2_SunShade.hlsli`, `OpenBF2_BounceMap.hlsli`, `OpenBF2_BounceFine.hlsli` | 2026 realistic: light of smoke (with `sunMap` also sun and shade inside the smoke), readers of the sun shadow map and the bounce light of a level |
| `OpenBF2_LateFog.hlsli`, `gen-smokeair.py` | 2026 realistic: smoke, dust and debris get the lit fog of `volumetricFog`. The script puts both files into the four particle shaders; run it after `gen-nonscreen.py`, `gen-trail.py` and `gen-meshparticle.py` |
| `OpenBF2_HillShade.hlsli` | 2026: the shade of mountains on all that has no light map (`hillShade`) |
| `openbf2_lampshadow.fx`, `OpenBF2_LampShadow.hlsli` | 2026: the still world seen from each lamp and fire, so that walls stop their light (`lampShadow`). The first file draws the picture, the second one reads it |
| `openbf2_sunmap.fx`, `OpenBF2_SunMap.hlsli` | 2026: the still world seen from the sun, for sharp sun shadows on everything near the camera (`sunMap`). The first file draws the picture, the second one reads it |
| `OpenBF2_GroundShadow.hlsli` | 2026: sharp sun shadows of houses and trees on the ground (`groundShadows`); `pack-ground-shadow.py` makes the file of a level |
| `OpenBF2_ObjectLight.hlsli` | 2026 realistic: reads the new light maps of walls, roofs and bridges (`objectLight`) |
| `OpenBF2_ThingShade.hlsli` | 2026, both versions: the same shade on soldiers, vehicles and weapons, and the sun in the shade taken away from the sun alone |
| `OpenBF2_NightSide.hlsli`, `OpenBF2_ThingNormal.hlsli` | 2026, both versions: the round normal of soldiers, vehicles and flags, for the lamps of a night level |
| `OpenBF2_LateLamps.hlsli` | 2026 realistic: the lit air of the lamps of a night level before smoke, decals, debris and trees that fade in |
| `OpenBF2_ScreenPicture.hlsli` | the picture that `openbf2_watersource.fx` made one frame before, and the way from a place in the world to it. For the next two and for `OpenBF2_WetGround.hlsli` |
| `OpenBF2_LampContact.hlsli` | 2026 realistic: short shadows of lamps where things touch the ground (`lampContact`) |
| `OpenBF2_StreetMirror.hlsli` | 2026 realistic: the street shows in windows, roads and metal (`streetMirror`). It reads the picture that `openbf2_watersource.fx` made one frame before |
| `OpenBF2_LocalMirror.hlsli` | 2026 realistic: metal and windows mirror the place where they stand, from pictures made beforehand (`localMirror`) |
| `openbf2_skypicture.fx`, `OpenBF2_SkyMirror.hlsli` | 2026 realistic: the sky with its clouds as a picture for everything that mirrors it (`skyMirror`) |
| `OpenBF2_WaterMirror.hlsli` | 2020, 2026: calm water mirrors its banks (`waterMirror`) |
| `OpenBF2_WaterDepth.hlsli` | 2020, 2026: water gets darker with its depth and ends softly on the bank, ripples bend the bottom, lines of sunlight (`waterDepthColor`) |
| `OpenBF2_WaterFoam.hlsli` | 2020, 2026: waves that break on the shore and leave a net of foam; the depth comes from the height map of the level (`waterFoam`) |
| `OpenBF2_WaterAir.hlsli` | 2020, 2026: water under a rotor and behind a low jet: rings of short waves, streaks, spray (`wind`) |
| `OpenBF2_WaterWake.hlsli` | 2026 realistic: foam and waves behind boats (`waterWake`) |
| `OpenBF2_WheelDust.hlsli` | 2026 realistic: billows in dust of wheels and tracks and in large smoke (`wheelDust`, `smokeShape`) |
| `OpenBF2_SmokeLamps.hlsli` | light on smoke, worked out in the vertex shader (`smokeLightFast`) |
| `OpenBF2_SmokeSwitch.hlsli` | parts of the light of smoke that can be turned off live (`smokeEffects`, `smokeLight`, `smokeLamps`, `smokeBlown`) |
| `OpenBF2_SmokeShade.hlsli` | 2026 realistic: smoke as soft clouds that stop the sun, on things (`smokeShade`) and in the air (`smokeAir`) |
| `OpenBF2_SixWaySmoke.hlsli` | smoke with light pictures from six sides (`sixWaySmoke`) |
| `OpenBF2_SmokeLayers.hlsli` | no light for smoke that lies hidden behind smoke (`openbf2.gfx.smokeLayers`) |
| `openbf2_barrelsmoke.fx` | 2026 realistic: smoke of an overheated barrel, a pass over the scene before the first person weapon (`barrelSmoke`) |
| `openbf2_barrelglow.fx` | 2026 realistic: the metal of an overheated barrel glows, one pass for the weapons of others and one for the weapon in the hands (`barrelGlow`) |
| `OpenBF2_ShoreWet.hlsli` | 2020, 2026: the ground beside the water is wet: darker, with a shine at a flat angle (`waterFoam`) |
| `OpenBF2_CloseDetail.hlsli` | 2026: fine grains on walls, ground, roads, vehicles and weapons where the texture is too coarse for the screen (`closeDetail`) |
| `openbf2_sightglass.fx` | 2020+: glass in red dot sights and in scopes that magnify (`redDotGlass`, `scopeGlass`) |
| `openbf2_air.fx` | 2020+: light that the air bends: trails of your own bullets, trembling air and mirages over hot ground (`bulletWake`, `groundHeat`, `heatMirage`) |
| `openbf2_sightblur.fx` | 2020+: the weapon gets softer towards the eye while you aim (`sightBlur`) |
| `openbf2_handdepth.fx`, `OpenBF2_HandShade.hlsli` | 2026 realistic: the weapon in your hands throws shadows on itself and on the hands (`handShade`). The first file keeps its distances, the second one reads them in the next frame |
| `OpenBF2_RealGloss.hlsli` | 2026 realistic: one mirror by roughness and metal for vehicles, weapons, crates and houses (`realGloss`), in place of the picture of the surroundings and `skyShine` on them |
| `OpenBF2_SkyShine.hlsli` | 2026 realistic: the sky shows in roads, metal, windows, walls, vehicles and weapons at a flat angle (`skyShine`) |
| `OpenBF2_Crown.hlsli` | 2026 realistic: shade inside and under the crown of a tree (`crownShade`) |
| `OpenBF2_PlantLight.hlsli` | lamps, fires, explosions and headlights on leaves and trunks (`manyLights`) |
| `OpenBF2_DepthLift.hlsli` | 2020+: less flicker where a part of a house lies on a wall (`depthLift`); `gen-depthlift.py` makes the list of the parts |
| `OpenBF2_LodFade.hlsli` | "2026 realistic": two levels of detail share the pixels during a change (`lodFade`) |
| `OpenBF2_Mirror.hlsli`, `OpenBF2_SoftSmoke.hlsli`, `OpenBF2_CloudShade.hlsli` | reflections, soft smoke, cloud shadows |
| `OpenBF2_Wind.hlsli` | wind in grass, trees and tree shadows, push from explosions and helicopters |
| `OpenBF2_SmokeAir.hlsli` | 2026 realistic: rotors and jets blow smoke and dust aside (`wind`) |
| `OpenBF2_RoundEnds.hlsli` | switch roundEnds: flat ends of sandbag walls lit as round sacks |
| `OpenBF2_Surface.hlsli` | roughness and metal for the sun highlight |
| `OpenBF2_SpecularAA.hlsli` | 2020 and up: far surfaces count as rougher where bumps are smaller than a pixel, so highlights do not glitter (`specularAA`) |
| `OpenBF2_FarRelief.hlsli` | 2020 and up: gullies on slopes and mountains far away, only as light and shade (`farRelief`) |
| `OpenBF2_GroundFilter.hlsli` | 2020 and up: detail textures, far map and colour map of the ground with the anisotropic filter that a flat angle needs (16, 16, 8; the original has 2, 1, 1) |
| `OpenBF2_SteepColour.hlsli` | 2020 and up: the colour map on steep ground, read wider along the slope (`steepColour`) |
| `OpenBF2_RoadFilter.hlsli` | 2020 and up: the same filter for roads (16; the original has 4 and 2) |
| `OpenBF2_Tangent.hlsli` | 2010 and up: parts of a model without a tangent get one, else shader model 5 draws them black |
| `openbf2_waterbase_enhanced.fx`, `OpenBF2_WaterLook.fxh` | water look; it includes `openbf2_waterwaves.fxh` from `Code/BF2/RendDX9/Shaders` |
| `OpenBF2_Strength.fxh` | all strengths, one column per tier |
| `OpenBF2_ManyLightsApply.hlsli`, `OpenBF2_ManyLightsTex.hlsli` | the light list for all shaders |
| `openbf2_hdr.fx`, `OpenBF2_PostFx.hlsli`, `OpenBF2_Shadows.hlsli` | drafts. No code uses them and no zip holds them. |
| `gen-*.py`, `add-active-markers.py` | make some of the changed copies from the files of your own game |
| `pack-enhanced-shaders.ps1`, `check-zips.py`, `select-tier.ps1` | make the zips, check the zips, choose a tier |

Origin and licences: [ORIGIN.md](ORIGIN.md).

## Make the zips

Never edit a file inside a zip. Change the source here, then:

```powershell
.\tools\gfx11\enhanced-shaders\pack-enhanced-shaders.ps1 -Out docs\bf2ce\content\dx12-enhanced
python .\tools\gfx11\enhanced-shaders\check-zips.py
```

The first command makes the four zips: 2005, 2026 realistic for shader model 5, the same for shader model 6, and 2026 faithful. `-OnHold` also makes 2010, 2015 and 2020; nobody works on them now. The second one compares every file in every zip with its source and must end with `ZIP CHECK OK`.
Commit the sources and the zips together. With `--stock <folder>` the check also looks for unchanged files of the original game; there must be none.
