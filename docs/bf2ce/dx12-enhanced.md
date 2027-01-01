# Shader tiers for the DX11/DX12 renderer

Status, 2026-12-26: work in progress. The newest build without errors is `5b44b178` (MSVC, x64). It ran on seven maps with the settings files (Direct3D 12, no crash). Before that, both versions of 2026 ran on twelve maps (`2aadb600`). In the table of switches, a row without a word on its state was on in those runs. That does not mean that each effect was judged alone. The other rows say what is missing. See [What was tested](#what-was-tested).

This branch adds changed shaders and some new passes on top of the DX11/DX12 renderer. With Direct3D 9 the game keeps its original picture. All switches `openbf2.gfx.enhanced.*` do nothing there, whatever a settings file says.

- Requires: the DX11/DX12 renderer (branch `experimental/ce/dx12-renderer`). It does not work without it.
- Side: client only. No change to the network, the server or saved data.
- Steps to use it: [tutorial](tutorial-dx12-enhanced.md). Files: [requirements](content/dx12-enhanced/requirements.md).
- Where each shader comes from, and licences: [ORIGIN.md](../../tools/gfx11/enhanced-shaders/ORIGIN.md).

## Two parts

1. **The tier zip** changes the shaders of the ground, roads, houses, vehicles, soldiers, trees and sky. It works as soon as the zip is mounted. It has no console switch. To turn it off, mount the 2005 zip or none: then all console switches of this list count as off too (the log says it once), so a settings file of the 2026 shaders costs nothing. Only `timing` and `sm6` still work.
2. **The console switches** `openbf2.gfx.enhanced.*` turn on new things: more lights, bloom, haze and so on. The main switches are off by default, except `radialFog`, which does something only with the zips of 2026. Some finer switches stand at 1, for example `smokeLight`, `crownShade` and `globalLight`; they do something only when the switch in their column "Needs" is on. [All switches and their values](#all-switches-and-their-values). With all of them off and the 2005 zip, the renderer takes the original path.

## Tiers

| Tier | Zip | What it changes |
| --- | --- | --- |
| 2005 | `openbf2_shaders_2005_vanilla_client.zip` | nothing, original shaders |
| 2010 | on hold, no zip | less visible repeating of the ground texture, sun gloss at flat angles on houses |
| 2015 | on hold, no zip | also: sunlight through leaves, and the shaders for more lights (also on smoke, trails and grass), wind in grass and trees, bloom, polish, heat haze and tree shadows |
| 2020 | on hold, no zip | also: relief on the ground, ground texture from the side on steep slopes, stronger bumps and contact shade on houses and vehicles, smoke and dust with a sun side and a shadow side, grass with sun through the blades, a sky without bands, local contrast, and the shaders for shock wave, reflections, contact shadow, soft smoke, depth of field, cloud shadows and warm haze |
| 2026 faithful | `openbf2_shaders_2026_faithful_client.zip` | the effects of 2020, stronger; no frame rate goal. On average as bright as Direct3D 9 |
| 2026 realistic | `openbf2_shaders_2026_realistic_sm5_client.zip`; `openbf2_shaders_2026_realistic_sm6_client.zip` is the same for [shader model 6](#shader-model-6) | the main version: the same effects, and light, shade and fog that may differ from the original picture (`realLight`, `volumetricFog`, `parallaxShadow`) |

All strengths stand in one table: `tools/gfx11/enhanced-shaders/OpenBF2_Strength.fxh`. Rule for every value: the average brightness and colour of the scene stay close to the original.
This rule does not hold for 2026 realistic with `realLight` or `volumetricFog`: there the light follows the real weather of the map. The amount of fog is always that of the map.
Soldiers get no extra contrast, and the transparency of grass, bushes and smoke is never changed, so that nobody becomes easier or harder to see. The HUD, the menus and the name tags are not touched.

## Console commands

Type `openbf2.gfx.enhanced.<name> <value>`. A change works at once. `0` always gives the original path.
At start-up the environment variable `BF2_GFX_ENHANCED_<NAME>=1` does the same, for example `BF2_GFX_ENHANCED_BLOOM=1`.

| Command | Values | Default | Needs | What it does |
| --- | --- | --- | --- | --- |
| `openbf2.gfx.enhanced.quality` | 1 to 4 | 3 | a zip of 2026 | One choice for the whole picture: 1 = low, 2 = medium, 3 = high = everything as in the settings file, 4 = finer, for strong cards. [What each level changes](#quality-levels). 1 to 3 built and measured 2026-12-31; 4 is not built yet |
| `openbf2.gfx.enhanced.quality<Group>` | -1 to 4 | -1 | a zip of 2026 | The same for one subject: `qualityShadows`, `qualityLampShadows`, `qualityContactShade`, `qualityFog`, `qualityReflections`, `qualityWater`, `qualitySurfaces`, `qualityGround`, `qualitySmoke`, `qualityGlobalLight`. -1 = as `quality` says, 0 = off. [What each level changes](#quality-levels). Not built yet |
| `openbf2.gfx.enhanced.manyLights` | 0, 1 | 0 | tier 2015+ | up to 1024 lights on all surfaces instead of the few of the original; also a soft bright area around the sun at 2020+. Walls with a light map leave out the lamps of the map, because their light is in the light map already, as in the original |
| `openbf2.gfx.enhanced.effectLights` | 0, 1 | 0 | `manyLights 1` | explosions and fires give light |
| `openbf2.gfx.enhanced.weaponLights` | 0 to 256 (= no limit) | 0 | `manyLights 1` | Built; off in the settings files, not judged in the game. Shots of ordinary weapons light the ground and the walls beside them. The number is the largest number of these lights at one time: the nearest weapons come first, so your own is always there. One light for each weapon, 4 to 11 m, renewed by each shot. No shadow: a light can show on the ground behind a thin wall. A pistol with a silencer gives none. It takes the place of the light that the original game has in a muzzle flash (0.75 to 3 m, two frames long). Try 8. |
| `openbf2.gfx.enhanced.tracerLights` | 0 to 256 (= no limit) | 0 | `manyLights 1` | Built; off in the settings files, not judged in the game. A weak light (5 m) flies with each tracer you can see, red, green or orange like the tracer. Rounds without a tracer have none: machine guns show one in three, rifles none. Since 2026-12-26 the colours are measured ones: red of strontium, yellow-green of barium. With `realFlash` it has about 100 candela, not 300 (20 to 60 are measured for 5.56 mm). By day such a light hardly shows on the ground. The number is the largest number at one time, nearest first. Try 6. |
| `openbf2.gfx.enhanced.lightFalloff` | 0, 1 | 0 | `manyLights 1` | softer edge of each light |
| `openbf2.gfx.enhanced.lightLimit` | 1 to 1024 | 1024 | `manyLights 1` | most lights in one picture; 1024 = no limit |
| `openbf2.gfx.enhanced.lampShadow` | -1, 0 or a number | 0 | `manyLights 1`, 2026 realistic or faithful | Walls, floors, fences and wrecks stop the light of lamps and fires, on surfaces and in the air. -1 = every light that stands still for a second has a shadow, 0 = off, a number = at most so many, the nearest first. A light without a shadow lights through walls, as before. Only a lamp of the map does not: its light stays in the light maps until its shadow is there, and then comes in half a second. The still world is drawn once for each light, spread over some frames, and again every 30 seconds or more, so that a wall that was blown up lets the light through. After that a light costs four more reads for each pixel that it reaches. Hills, dunes and the edges of trenches stop the light too, from a grid of the height map with 2 m between its points; it is ready some seconds after the start of a level. Not in the shadow: soldiers and vehicles (`lampShadowMoving` does them). Trees and bushes of the overgrowth stop the light too, with holes between their leaves. Explosions, shots and lights that move need `lampShadowQuick` |
| `openbf2.gfx.enhanced.lampShadowSoft` | 0, 1, 2 | 0 | `lampShadow` | Since 2026-12-29 an edge that is too sharp for it takes the mean of 3 x 3 texels, so a slanting edge close to the thing has no teeth (not seen in the game yet). The edge of a shadow gets as soft as the light is wide: a large fire gives a soft shadow that is sharp only close to the wall, a shot a sharp one. The half shade is up to 11 degrees wide to each side and goes on over the edge of a side of the picture. Costs 12 to 36 more reads of the picture for each pixel and each wide light near it, none for small lights far away. 2 = the cheap way (a fire in a shed: 0.3 ms less at 2560x1440 and 0.6 at 3840x2160; the peak of an explosion: 1.2 and 2.3 ms less, RX 7900 XTX): 6 to 18 reads, shadows of explosions and shots are sharp and are left out where the light is below a hundredth of the sun, and `lampContact` looks only at the strongest lamp. With 0 and 1 the picture is the same as before |
| `openbf2.gfx.enhanced.lampShadowQuick` | -1, 0 or a number | 0 | `lampShadow` | Explosions, shots, tracers, rocket motors, headlights and fires that begin are stopped by walls too, from their first frame. `lampShadow` alone waits until a light has stood still for a second. Each such light in the picture gets a new small picture of the still world when it begins and when it has moved 0.5 m. An explosion keeps one picture as long as it lasts, taken from close above the ground: its ball rises, and light from its middle came over the roofs. One that gets no picture lights only what is nearer than 10 m. -1 = every one, 0 = off, a number = at most so many new pictures in one frame, the strongest lights first. Soldiers and vehicles stop this light with `lampShadowMoving`. A rocket or a rifle does not stop the light that sits on it, and a burning car not the light of its own fire. A headlight makes only the sides of the picture that its cone reaches, and its own vehicle does not stop it. |
| `openbf2.gfx.enhanced.lampShadowMoving` | -1, 0 or a number | 0 | `lampShadow` | Soldiers and vehicles throw a shadow in the light of each lamp: four lamps round a soldier give four shadows. -1 = every lamp in the picture, 0 = off, a number = at most so many, the nearest first. Only lamps that have a soldier or a vehicle in their light cost something, one to three small pictures each in every frame. As far as the shadow distance of the game. Your own soldier has none while you see through its eyes, as with the sun |
| `openbf2.gfx.enhanced.lampContact` | 0 to 1 | 0 | `manyLights 1`, both zips of 2026, MSAA off, a map with fog | The last half metre of the shadows of lamps and fires: where a boot, a wheel, a kerb or a crate touches the ground. `lampShadow` has texels of 5 to 20 cm and leaves a gap of light there. The two lamps that give most at a pixel follow a short ray through the picture of the frame before. Ground, roads, houses, vehicles and crates get this shade, soldiers do not (they do throw it). Up to 28 m from the camera. Without `temporalAA` the edge shows a fine grain. No draw of the world more |
| `openbf2.gfx.enhanced.lampShadowSize` | 128, 256, 512 | 256 | `lampShadow` | finer edges, more memory on the graphics card: 0.2, 0.8 and 3 MB for each light. The texture grows with the number of lights on the map. It ends at 16384 x 16384 texels, room for 160 lights with 512 and 672 with 256 |
| `openbf2.gfx.enhanced.lightFadeMeters` | 0 or metres | 0 | `manyLights 1` | lights fade out at this distance; 0 = no fade |
| `openbf2.gfx.enhanced.shadowOvergrowth` | 0, 1 | 0 | tier 2015+ | trees get the moving sun shadow. Distant trees keep the original shader where the zip has no shaders for this (2005) or they do not build; the log says it once |
| `openbf2.gfx.enhanced.farShade` | 0, 1 | 0 | 2026 realistic | Beyond the reach of the sun map, plants and things without a light map read the file `NAME.sunshade` of the level (see below). |
| `openbf2.gfx.enhanced.bloom` | 0, 1 | 0 | tier 2015+ | bright spots glow a little |
| `openbf2.gfx.enhanced.postPolish` | 0, 1 | 0 | tier 2015+ | light sharpening, less banding; local contrast at 2020+; at 2026 a mild tone: light parts warmer, dark parts cooler |
| `openbf2.gfx.enhanced.sharpness` | 0 to 1 | 0 | `postPolish 1`, a zip of 2026 | How sharp the picture is. 0 = as the zip is tuned (2026: no sharpening), 1 = clearly sharper. Turn the sharpening of the graphics driver off, or leaves and wires get black dots. FSR has its own: `fsrSharpness`. Not built yet |
| `openbf2.gfx.enhanced.colourTone` | 0 to 1 | 1 | `postPolish 1`, a zip of 2026 | The warm tone in light parts and the cool tone in dark parts, with a little more contrast. 0 = the colours as the scene has them. Not built yet |
| `openbf2.gfx.enhanced.heatHaze` | 0, 1 | 0 | tier 2015+ | Hot air over what burns: vehicles and fuel that explode, burning wrecks and other fires. Grenades, shells, mines and bombs leave none (since 2026-12-29). From tier 2020 on, without MSAA, walls in front hide it and the weapon in the hands is not bent. Nothing moves within 6 % of the picture height round the middle of the screen, and nothing moves more than 3 pixels at 1080 lines. The 8 largest sources in the picture count |
| `openbf2.gfx.enhanced.heatHazeBarrel` | 0, 1 | 0 | `heatHaze 1` | Hot air over the barrel of a weapon that has fired much: from a heat of 0.2 on, weak at 0.3, full just before the weapon gets too hot. The heat is that of the game itself; nothing is sent |
| `openbf2.gfx.enhanced.heatHazeExhaust` | 0, 1 | 0 | `heatHaze 1`, tier 2020+ | Hot air behind the engines of helicopters (while the rotor turns), jets, and the tanks M1A2, T-90 and Type 98 (while they drive and 6 seconds after, so a tank that waits gives nothing away). The places are worked out from the size of the hull, not read from the game |
| `openbf2.gfx.enhanced.heatHazeStrength` | 0.1 to 4 | 1.6 | `heatHaze 1`, tier 2020+ | How far all hot air moves the picture, live: burning vehicles, fires, barrels, engines. 1 = as before 2026-12-26. On in the run of `5b44b178`, not judged alone. [CHOSEN] |
| `openbf2.gfx.enhanced.barrelGlow` | 0 to 1 | 0 | both zips of 2026, MSAA off | The first 14 cm of a barrel that is too hot glow dull red, only where the picture is dark. It gives no light to other things. Up to 25 m |
| `openbf2.gfx.enhanced.shockwave` | 0, 1 | 0 | tier 2020+ | The shock wave of an explosion is a thin ball of dense air that bends the light for 0.1 to 0.65 seconds. Since 2026-12-29 (not built, not seen) its size follows the radius and the damage that the explosion has in the game (`explosionRadius`, `explosionDamage` of the weapon or the vehicle, also those of a mod; they are only read): `charge = 0.5 kg * (radius * damage / 1287)^2`, at most 100 kg. 1287 is a hand grenade (9 m, 143). More radius or damage makes the wave go farther, last longer, bend the light more and move the picture more. Calculated reach: hand grenade 41 m, C4 54 m, laser guided missile 125 m, bomb 160 m, artillery 210 m. Rounds of automatic cannons (below 0.01 kg) make no wave. Where the game gives no numbers the name of the effect decides. The log names each pair of numbers once (`[enhanced fx] shock wave:`). The wave is much faster than sound close to the explosion, 340 m/s farther out. It bends 24 times as much as a real one, or nobody would see it, and moves the picture by 7 pixels at most for a hand grenade, 14 for a large bomb (1080 lines, times `shockwaveStrength`). Walls and soldiers in front hide it, and the weapon in the hands is not bent. Dry bare ground close by throws up thin dust for about a second; plants and water do not. With MSAA there is no depth: then the wave is drawn over everything, without dust |
| `openbf2.gfx.enhanced.shockwaveStrength` | 0.1 to 4 | 1.6 | `shockwave 1` | How far a shock wave moves the picture, live. 1 = as before 2026-12-26 (24 times the real bend). Built 2026-12-26, not judged in the game yet. [CHOSEN] |
| `openbf2.gfx.enhanced.mirror` | 0, 1 | 0 | tier 2020+; houses also `manyLights 1` | shiny vehicles, windows and metal show the surroundings more clearly |
| `openbf2.gfx.enhanced.ssao` | 0, 1 | 0 | tier 2020+, MSAA off | contact shadow: soft dark shade where things touch the ground or a wall |
| `openbf2.gfx.enhanced.softParticles` | 0, 1 | 0 | tier 2020+, MSAA off | smoke, dust and fire end softly at the ground and at walls. A soldier in smoke is hidden as before (calculated: 1.5 points of 100 less to 0.1 points more visible) |
| `openbf2.gfx.enhanced.smokeEffects` | 0, 1 | 1 | a zip of 2015 or later | Built 2026-12-26; 1 has run, 0 has not been judged. One live switch for all smoke. 0 = `smokeLight`, `smokeLamps`, `smokeBlown`, `softParticles`, `wheelDust`, `smokeShape`, `smokeLightFast`, `sixWaySmoke`, `smokeShade`, `smokeAir` and `barrelSmoke` count as off. They keep their values. Fog over smoke stays, because it belongs to `volumetricFog` and `radialFog`. Smoke hides the same with 0 and 1 |
| `openbf2.gfx.enhanced.smokeLight` | 0, 1 | 1 | tier 2020+ | Built 2026-12-26, on in the run of `5b44b178`; before, this light had no switch of its own. Smoke, dust and trails are lit as balls by the sun, in 2026 Realistic by the sky and the walls round them too, with the shade of houses (`sunMap`). 0 = the light of the original game. Flying pieces of debris keep their light |
| `openbf2.gfx.enhanced.smokeLamps` | 0, 1 | 1 | `manyLights 1` | Built 2026-12-26, on in the run of `5b44b178`. Lamps, fires and explosions light smoke, dust and trails |
| `openbf2.gfx.enhanced.smokeBlown` | 0, 1 | 1 | 2026 Realistic, `wind 1` | Built 2026-12-26. Rotors and jets blow smoke and dust aside. The air of a jet moves only large pictures (clouds) since `5b44b178`; before, it pushed the flame of the jet itself out to the sides. That repair is not seen in the game yet |
| `openbf2.gfx.enhanced.wheelDust`, `openbf2.gfx.enhanced.smokeShape` | 0 to 1 | 0 | `particles` override of the enhanced shaders | Billows that roll, with a light and a dark side: dust of wheels and tracks (`wheelDust`), and large lit smoke with pictures of 4 m and more, such as smoke grenades and smoke launchers (`smokeShape`). `smokeShape 1` can show round dark and light spots in the smoke of a smoke grenade (seen in Realistic on 2026-12-26), so it is off in the settings file since that day. Number, size, life and place of the pictures are the original ones. Cover is checked outside the game with `test-cloud-cover.py`. |
| `openbf2.gfx.enhanced.smokeLightFast` | 0, 1, 2 | 0 | `manyLights 1`, effects on High | Ran on Mashtuur City on 2026-12-26: a picture full of smoke took 16.2 ms with 2 and 25.5 ms with 0 (2560x1440, RX 7900 XTX). Only for speed: the light of lamps, fires and explosions on smoke and dust is worked out in the vertex shader, at five places of each picture (one in 2026 Faithful), not in each pixel. By the AMD compiler the smoke pixel shader is 62 % less work (4514 to 1694). Where a small lamp stands inside a large cloud its light is softer; else the picture is nearly the same (calculated: 3 % off on average near a lamp). It is the first shader here that reads textures in a vertex shader. 2 (Realistic, else as 1): the shade of houses inside the smoke and the light of sky and walls come from the vertices too, 78 % less work in the pixel shader than with 0. The edge of a shadow in the smoke is then as wide as one picture of smoke, so a palm no longer draws a sharp bar through a cloud. The smoke hides the same: alpha is equal bit for bit in the test scene. |
| `openbf2.gfx.enhanced.sixWaySmoke` | 0, 1 | 0 | 2026 Realistic, effects with light pictures; set it before the map loads | Built 2026-12-26, results not in yet. Smoke pictures `X.dds` with `X_6a.dds` and `X_6b.dds` beside them get light and shade on their lumps from the real direction of the sun, the sky, lamps and fires. The opacity stays, so the smoke hides as much as before. `tools/gfx11/six-way-smoke` makes the light pictures from the smoke that a mod has. |
| `openbf2.gfx.enhanced.barrelSmoke` | 0 to 1 | 0 | both zips of 2026, MSAA off | A thin line of smoke for up to 6 seconds after a weapon got too hot. The original has no such smoke: `GenericFireArm::postFire` only stops the sound of the fire. The place is that of the first `e_muzz_*` effect of the weapon. It hides at most 22 % of what is behind it. |
| `openbf2.gfx.enhanced.redDotGlass` | 0 to 1 | 0 | tier 2020+, MSAA off | A red dot sight has real glass: a little less light and less red come through, a weak red mirror picture lies on it, and the dot glows softly. The dot does not move. The dot is found in the picture, so iron sights do not change. On foot only. Not seen in the game yet |
| `openbf2.gfx.enhanced.scopeGlass` | 0 to 1 | 0 | tier 2020+, MSAA off | A scope that magnifies looks like glass: a weak tint, and towards the rim the picture gets softer, darker and has thin coloured edges. The middle stays sharp, nothing is moved, the reticle does not change. In the dark, where the black tube cannot be told from the world, nothing is drawn. On foot only. Not seen in the game yet |
| `openbf2.gfx.enhanced.bulletWake` | 0 to 4 | 0 | tier 2020+, MSAA off | The trail that your own bullets leave in the air for a third of a second (rounds faster than sound). Bullets of others have none: it would show where they shoot from. The bullet warms the air on its way, and that tube bends the light. From the side it is far too weak to see, from right behind it is a hundred times as strong, so it shows for the shooter, mostly in a scope. In damp air (a map with clouds) there is also a thin line of fine drops. Its light follows the angle to the sun: bright towards a low sun, weak with the sun behind, nearly nothing at right angles or at noon. 1 = as calculated. Costs a pass only while a bullet flies. No wind on it. Not seen in the game yet |
| `openbf2.gfx.enhanced.groundHeat` | 0 to 4 | 0 | tier 2020+, MSAA off | The air over ground in the sun trembles, by the height of the sun, the clouds of the map, the shade on the ground, the distance and how low the view goes over the ground. 1 = as calculated (text book turbulence): about a pixel in a scope, more when you lie down, nothing with the bare eye. The middle of the picture stays still. Not seen in the game yet |
| `openbf2.gfx.enhanced.heatMirage` | 0 to 1 | 0 | tier 2020+, MSAA off | Hot flat ground that is seen at less than 0.3 degrees shows the sky, as water on a road. Standing up that begins about 300 m away. Only ground changes, never soldiers or things, and not the sea. Not seen in the game yet |
| `openbf2.gfx.enhanced.mapTemperature <degrees>` | Celsius | none | `groundHeat` or `heatMirage` | Tries a temperature on the level that runs now. Gone with the next level, and without effect in a settings file: the lasting value stands in [`client_dx12.zip` of the level](#heat-of-a-level). No return value. Not seen in the game yet |
| `openbf2.gfx.enhanced.mapMirageMaterials <list>` | names or numbers with `/` between them | none | `heatMirage` | Tries a list of materials on the level that runs now, as above. No return value. Not seen in the game yet |
| `openbf2.gfx.enhanced.sightBlur` | 0 to 2 | 0 | tier 2020+, MSAA off | The weapon as the eye sees it while you aim: the front sight is sharp, and the weapon gets softer towards the eye. The real distances count, so a rifle gets softer at the back than a pistol. 1 = a pupil of 4 mm. Only the weapon and the hands change, never the world. A red dot or the picture in a glass stays sharp, its tube gets soft. Many weapons of the original game show a flat picture of the sight (`zoomLod 1`). It has no distances, so there the blur grows from the middle outwards. Scopes that magnify do not change. On foot only |
| `openbf2.gfx.enhanced.dof` | 0, 1 | 0 | tier 2020+, MSAA off | very light depth of field |
| `openbf2.gfx.enhanced.cloudShade` | 0, 1 | 0 | tier 2020+, not on night maps, terrain quality above Low | slow cloud shadows over the land |
| `openbf2.gfx.enhanced.sunHaze` | 0, 1 | 0 | tier 2020+, MSAA off | the fog is a little warmer towards the sun and cooler away from it; the amount of fog does not change |
| `openbf2.gfx.enhanced.volumetricFog` | 0, 1 | 0 | tier 2020+, MSAA off, a map with fog | the fog gets light and shade from the sun: brighter towards the sun, darker where houses, hills and trees stand in the light, soft beams between them. The amount of fog does not change, and a soldier stands out from the background as before (calculated: 5 % less to 2 % more). Water has the same light in its fog. smoke, dust, debris and marks on walls too (2026 realistic) |
| `openbf2.gfx.enhanced.clearAir` | 0 to 1 | 0 | 2026 realistic, `volumetricFog 1` | Built 2026-12-26, results not in yet. 1 = in the open the dust in the air is only as thick as the light of the sun on the level says (Mashtuur City: about 12 km of sight, in place of 700 m), so it lays no veil over near shade. One rule for all levels, no table. Beams through doors and windows of dark rooms stay; beams between houses in the open nearly go. The fog of the map is not touched. A level that is not in `realistic-maps.csv` always has clear air, whatever the switch says |
| `openbf2.gfx.enhanced.godRays` | 0, 1 | 0 | 2026 realistic, `volumetricFog 1` | Stronger and finer rays of the sun in the dust of the air: between houses, through trees, windows and hangar doors. With `sunMap 1` they have the shape of the real walls and leaves. The dust follows the air of the map: twice as much on Strike at Karkand, 1.6 times on Mashtuur City, 1.2 times on clear maps, almost none on Songhua Stalemate, whose white fog stays as it is. No rays on maps with a grey sky (Daqing Oilfields, Operation Blue Pearl, Operation Harvest): the sun is behind clouds there. A beam in a dark room or wood is up to 7 times as strong as before; open sunny places only get the thicker dust. Vehicles and aircraft throw their shade into the dust (`thingShadows`), soldiers do not, so no dark beam shows where one stands. Only light is added, so nobody sees less or farther |
| `openbf2.gfx.enhanced.radialFog` | 0, 1 | **1** | 2026 realistic or faithful | Fog by the real distance to the camera. The original game counts only the distance straight ahead, so with 90 degrees from side to side a player sees 1.4 times as far at the edge of the picture as in the middle. The middle stays, the sides get more fog. Walls, roads and water count it for each pixel, the rest for each corner of a triangle. The only switch that is on by default; the 2005 zip has the original fog |
| `openbf2.gfx.enhanced.radialFogStrength` | 1 to 3 | 1 | `radialFog 1`, 2026 realistic or faithful | More of this fog towards the sides of the picture, live. 1 = as much as in the middle at the same distance. 2 = twice the extra distance: calculated for Mashtuur City, a thing 120 m away and 30 degrees to the side keeps 16 percent of its colour in place of 27. The middle of the picture never changes, and nothing is seen farther away than with 1. Both settings files set 1 (Andreas, 2026-12-28: a thing at the limit straight ahead and one at the edge of the screen are seen equally far). Realistic had 2 from 2026-12-26 to then, and its view was 23 percent shorter at 45 degrees to the side. [CHOSEN] |
| `openbf2.gfx.enhanced.lampFog` | 0, 1 | 0 | 2026 realistic, `manyLights 1`, `volumetricFog 1` | Lamps, muzzle flashes, fires and explosions light the fog round them. How strong follows the fog of the map: much on a foggy map, very little on a clear one. The amount of fog does not change. Walls do not stop this light |
| `openbf2.gfx.enhanced.lampDirection` | 0, 1 | 0 | both zips of 2026, `manyLights 1` | The lamps of a map light forward in a wide soft cone, two to four times as far as in the original, with the falloff of a real lamp but 8 times its strength (2026 faithful: 28 times), so that one sees by day that it is on, and not the wall behind them. In the original they are point lights that reach 3 to 5 m, so the wall behind a lamp gets the most light and the plane in front of it none. Near a lamp its own light takes the place of the light in the light map. Such a lamp throws no shadow. On a night level the lamps keep their reach and strength, and the housing of each one stops its light. [How it works](#night-levels) |
| `openbf2.gfx.enhanced.nightShaders` | 0, 1 | 0 | both zips of 2026, terrain quality above Low; set it before the level loads | Night levels (`<isnightmap>`: Devils Perch, Leviathan, Night Flight) get the shaders of the day, which know the light of a night: the lamps in the light maps, the darkness with distance, the shadow of the moon and night vision. All other switches then work there too, and so do the paths of `openbf2.mt`. 0 = the original shaders of the night. [How it works](#night-levels) |
| `openbf2.gfx.enhanced.nightBounce` | 0 to 1000 | 0 | 2026 realistic, `nightShaders 1`, `globalLight 1`, a level with a `.bounce` or `.bounce2` file | Night levels: the light of the lamps that ground and walls throw back, on ground, roads, walls, soldiers and vehicles. It adds at most this many times the light that a place has already: 0.5 = at most half as much again, so a black hiding place stays black. 1000 = as calculated, without that limit. [How it works](#night-levels) |
| `openbf2.gfx.enhanced.moonLight` | 0 to 1 | 0 | 2026 realistic, `nightShaders 1`, `sunMap 1` | Night levels: a weak light of the moon with shadows, on ground, roads, walls, soldiers and vehicles. Each level has its own strength and colour, worked out from the moon in the picture of its sky; the number is how much of that is shown. 1 = as a camera would show it beside the lamps. A level can bring [its own moon](#moon-of-a-level). It gets darker with the distance as the sky does. The original game has none. [How it works](#night-levels) |
| `openbf2.gfx.enhanced.nightSky` | 0.02 to 1 | 1 | 2026 realistic, `nightShaders 1` | Night levels: what is left of the even light of the sky, on ground, walls, soldiers, vehicles, plants, grass, smoke and dust, and since 2026-12-28 of the picture of the sky, the fog and the sky in the water (not built yet). 1 = as in the original. 1 is about a night with a full moon already, 0.4 with `moonLight 0.1` a dark night with a weak moon. Lamps keep their strength. With night vision it does nothing. [How it works](#night-levels) |
| `openbf2.gfx.enhanced.backgroundLight` | 0 to 1 | 1 | 2026 realistic, a level with the light files | How much light comes from nowhere. By day the least light in a house (4 % of the light of the sky with `exposure`, 10 % without), at night the even light that rooms have in the original light maps, and the blue of water under a roof. 0 = only sun, moon, sky and lamps, and what ground, walls and things send back. A level without a `.bounce` file keeps it, because there the light of a room is only a curve. The settings file of 2026 realistic has 0. Not built and not seen in the game yet (2026-12-29) |
| `openbf2.gfx.enhanced.lampSeen` | 0, 1 to 2 | 0 | 2026 realistic, `nightShaders 1`, `lampFog 1` | Night levels: each lamp shows as a small bright point, and that point and its glow are seen this many times farther than the fog. 0 = no point, and the glow ends with the fog. Lamps are known up to 200 m away with lighting on High, 100 m on Medium. [How it works](#night-levels) |
| `openbf2.gfx.enhanced.lampSilhouettes` | 0, 1 | 0 | 2026 realistic, `nightShaders 1`, `lampFog 1` | Night levels: a soldier or a vehicle that the fog hides is a dark shape when a lamp shines behind it. 0 = it stays hidden. [How it works](#night-levels) |
| `openbf2.gfx.enhanced.nightVision` | 0, 1, 2 | 0 | both zips of 2026 | Not built yet. Night vision goggles as real ones are: one colour, round halos of a fixed size round lamps, grain that grows in the dark, a gain that turns itself down when a lamp comes into view, blue nearly black and leaves bright. 1 = green phosphor (P43), 2 = white phosphor, 0 = the picture of the original game. Live. The light and the fog of the level with night vision stay, so nobody sees farther. The camera of a missile does not change. [How it works](#night-vision) |
| `openbf2.gfx.enhanced.vanillaLightGlow` | 0, 1 | 1 | - | The bright card that the original game (vanilla) hangs at each lamp of the map (`glow2`, `glow3`, `glow4` and so on). 0 = it is not drawn; the light on the walls stays. 0 has not run in the game yet. Until 26 December 2026 this was `lampGlow 0` |
| `openbf2.gfx.enhanced.vanillaLightGlowReach` | 1 to 8 | 1 | `vanillaLightGlow 1` | That bright spot stays in the picture this many times farther away. In the original it goes out at 80 to 190 m. 6 = 380 to 1140 m (calculated for High). Until 26 December 2026 this was `lampGlow 1` to `lampGlow 8` |
| `openbf2.gfx.enhanced.flameLight` | 0 to 4 | 0 | both zips of 2026, `manyLights 1` | The flames of a map (fires, burning cars and barrels, wrecks) light the ground, walls, things, soldiers and smoke round them. The light is made from the pictures of the flame that live at that moment, so its strength and place follow the animation. Its colour is that of real burning wood and candles (1880 K, orange with some yellow). Big fires breathe slowly, small ones flicker fast. The light moves by about 25 %, as that of real fires, so one sees it by day too. 1 = the usual strength. It takes the place of the fires of `effectLights`. No shadows. A soldier beside a fire on a dark map is easier to see |
| `openbf2.gfx.enhanced.realFlash` | 0 to 4 | 0 | both zips of 2026, `manyLights 1` | The lights of `effectLights`, `weaponLights` and `tracerLights` get the strength, size, colour and time of real shots and explosions. Before, a grenade gave 110 times too much light at 10 m, a rifle 300 times at 3 m and 14 times too long, and all fireballs were too white. Now a fireball is orange with some yellow, as cameras measured it (2090 K, then 1980 K; burning fuel 1850 K); a shot is over in 2 ms and by day hardly shows; the burning gas before the gun of a tank lights the ground for 80 ms. The burning motor of a rocket or missile in flight and a decoy flare light the ground below them. Small sources get 8 times the real light, as the lamps and flames do. The light is the mean over each picture, so it does not change with the frame rate. It adds no lights to a map. 1 = the usual strength |
| `openbf2.gfx.enhanced.fireSize` | 0, 1 | 1 | both zips of 2026, `flameLight` or `realFlash` | The light of flames, shots and explosions has the size of the flame, and the light of a fire has its shape too (high or wide): a large fire lights farther and stronger than a small one. 0 = each is a ball of 1 m, to compare. |
| `openbf2.gfx.enhanced.flashFade` | 0 to 2 | 1 | `realFlash` | Only the second explosion of a vehicle, the one of its wreck (`e_vexp_tank_2nd`, `e_vexp_armoredcar_2nd`, `e_vexp_heli_generic_2nd`, `e_vexp_airgeneric_2nd`): the flash stays for a moment longer, then the light fades all the way down in about 3 seconds in place of 1.2. The fire of the wreck goes out with this explosion, so before the place was dark at once. The explosion of the vehicle itself, C4 and grenades keep their times. 0 = no change, 2 = 5 seconds. Built 2026-12-26, not judged in the game yet. [CHOSEN] |
| `openbf2.gfx.enhanced.realGloss` | 0 to 1 | 0 | 2026 realistic, `realLight 1`, not on night maps; `surface 1` with its table for the right roughness | Vehicles, weapons, crates and houses have one mirror in place of three: the picture of the surroundings of the original game, `mirror` and `skyShine` do not count on them any more. How much and how sharply they mirror follows from roughness and metal: paint and rubber little from the front and much at a flat angle, metal in its own colour from all sides. The light in the mirror is that of the sky and the ground of the map, as much of it as reaches the place, so a jet in a hangar does not mirror the open sky. With `streetMirror 1` (needs `skyShine` above 0) houses and cars show in it. Only smooth things (roughness below 0.45) show the picture of the surroundings, so without the table of `surface` none of it is left. Calculated: the mean brightness of a vehicle changes by -4 to +5 %. The gloss picture of a texture moves its roughness by up to 0.15, so scratches and dirt stay visible. With `localMirror 1` the mirror shows the pictures of the level in place of sky and ground, and the glass of vehicles shows them too. Soldiers stay as they are. 1 = on |
| `openbf2.gfx.enhanced.specularAA` | 0 to 1 | 0 | tier 2020+ | No glittering pixels far away on metal, glass, walls, soldiers and water. Where the normal turns inside one pixel, or a pixel covers more than one texel of the normal map, the surface counts as rougher: the highlight gets wider and weaker, its light in all stays. Close to a surface nothing changes. Glints on far water become an even lane of light. On maps of the expansion the walls use only the turn from pixel to pixel. The ground and its puddles have no bumps in their mirror, so nothing changes there. 1 = full |
| `openbf2.gfx.enhanced.realLight` | 0, 1 | 0 | 2026 realistic, not on night maps | Sun and sky get the strength and the colour of the real weather of each map, with the white balance of a camera: shade is bluer and darker, a shed is dark inside, also on a floor of soil. How much sky a place sees comes from the light maps of the game, with a curve from 17 600 traced points in 13 buildings (`EnhancedLightMapLift.inl` has the numbers of each map). Soldiers, vehicles and the weapon in your hands follow: under a roof they get only the light of the sky that comes in from the sides (up to 8 extra rays for each of them, only under a roof), and in the shade of a house they lose the sun but keep the blue light of the sky. A helicopter high over a forest is no longer dark. Bullet marks, craters and blood get the light of the place where they are: in the original game they shine in a dark room and in the shade of a house (up to 18 rays for a new mark, once, for two marks in each frame). Night maps do not change |
| `openbf2.gfx.enhanced.realLightStrength` | 0 to 1 | 1 | `realLight 1` | 0.5 = half of the way from the original light |
| `openbf2.gfx.enhanced.realLightContrast` | 1 to 2.5 | 1.5 | `realLight 1` | From light to picture. Higher = darker shade. 1.0 = the plain eye, 1.8 = slide film |
| `openbf2.gfx.enhanced.crownShade` | 0 to 1 | 1 | `realLight 1`, 2026 realistic | A tree has depth: leaves inside the crown and under it get less sun and less sky than leaves on the outside, and the branches are in the shade of the leaves. Seen towards the sun a crown is dark with a little green light through it, as in nature. The renderer finds the size and the density of each crown when the mesh is loaded. 0 = every leaf as bright as those on the outside |
| `openbf2.gfx.enhanced.skyDirection` | 0, 1 | 0 | 2026 realistic, `realLight 1` | A clear sky is not the same on all sides: bright low down and round the sun, dark high up on the other side. A surface gets light by the part of the sky that it sees. So a wall under arches, that sees only the low sky, gets more light than before, and the floor under a bridge less. Low down the sky is also whiter. Clouds: even light, walls a little darker than the ground. |
| `openbf2.gfx.enhanced.bumpLight` | 0, 1 | 0 | 2026 realistic, `realLight 1`, a level with a `.bounce` file | Bricks, sheet iron, vehicles and soldiers in the shade get their light from the side it really comes from: blue sky from above, light of the sunny ground from below, light of the door from the side. In the original game bumps in the shade are always lit from the top of the texture. Vehicles and soldiers have round shade in place of one step for each triangle. In direct sun nothing changes but a little in the shaded sides. On night levels (2026-12-29, not seen in the game yet) the lamps and the light they send back show the bumps of walls too: in the original game only the even light of the sky does, so without it (`backgroundLight 0`) corrugated iron in a hall was flat |
| `openbf2.gfx.enhanced.bounceFine` | 0, 1 | 0 | 2026 realistic, `realLight 1`, a level with a `.bounce2` file | Ran on Mashtuur City on 2026-12-25. Version 2 of the light of sky, ground and walls: points every 0.5 to 1 m near houses in place of 2 m everywhere, so sheds, alleys and things under a roof get their own light. The file goes beside `NAME.bounce` (`objects/bounce/` or `common/bounce/`). Without it, or with 0, the game uses `NAME.bounce`. Changes at once, so both can be compared from one place (a short stop while the file is read). On in the settings file of 2026 realistic since 2026-12-26: against 16 traced views the mean error on walls and things fell from 0.38 to 0.20 stops, and dark rooms with the light maps of the original game are no longer too bright. Costs 114 MB on the card in place of 42 (Mashtuur City). Since `5b44b178` the file also says where walls of dark rooms stand, so the light outside does not come through in the corners; see [Bounce light of a level](#bounce-light-of-a-level) |
| `openbf2.gfx.enhanced.bounceSky` | 0, 1 | 0 | 2026 realistic, `bounceFine 1`, a level with a `.bounce2` file | Another rule for the light of the sky from the same file. Where houses, hills and trees hide the low sky, surfaces that face up got too little light. Calculated on five maps, the difference to traced light falls from 10.1 to 8.0 % on average, and the light rises by 2 to 4 %. Walls and floors with new light maps and terrain with a `.groundlight` file do not change. Changes at once. Not seen in the game yet |
| `openbf2.gfx.enhanced.bounceDirections` | 0, 1 | 0 | 2026 realistic, `bounceFine 1`, a level with a `.bounce3` file | Reads `NAME.bounce3` in place of `NAME.bounce2`: five numbers more for each point near houses, that say from where the light of ground and walls comes. Always uses the rule of `bounceSky`, because the file is fitted to it. For things without a new light map (vehicles, soldiers, weapons, plants, furniture), for the bumps of walls (`bumpLight`) and for the lamp light on night levels. A wall or floor with a new light map keeps its brightness. Without the file the game takes `NAME.bounce2`. Changes at once. On in the settings file of 2026 realistic since 2026-12-28. Not seen in the game yet, frames per second not measured |
| `openbf2.gfx.enhanced.skyShine` | 0 to 2 | 0 | 2026 realistic, `realLight 1`; `surface 1` for the right roughness | The sky shows in roads, sheet iron, windows, walls, vehicles and weapons when you look at them at a flat angle: asphalt 30 m down the road is about 9 % lighter in the sun and 20 % in the shade, at your feet it does not change. 1 = as in nature. Not on grass, sand and soldiers, and not in rooms |
| `openbf2.gfx.enhanced.streetMirror` | 0 to 1 | 0 | 2026 realistic, `realLight 1`, `skyShine` above 0, MSAA off; best with `temporalAA 1` | The houses, trees and cars of the street show in windows, roads, sheet iron and vehicles, where `skyShine` alone shows the open sky. A road before a house no longer shines as if the house were not there. A rough road mirrors a wide, soft picture, a window a sharp one. Only things that are in the picture count, up to 70 m; everything else keeps the sky. The mirror shows the frame before. The ray goes through the picture in steps of texels, so a thing is mirrored right from its foot. Without `temporalAA` there is a fine grain. 1 = as in nature |
| `openbf2.gfx.enhanced.localMirror` | 0, 1 | 0 | 2026 realistic, `realLight 1`, `skyShine` above 0, and the file `<level>.mirrors` (see below) | The original game has one reflection map for all things of a level. With this, metal, windows and vehicles mirror the place where they stand: a jet in a hangar shows the hangar. The pictures hold only what stands still, `streetMirror` adds what moves and is in the picture. Without a file nothing changes Water sees walls and the underside of bridges in them where the picture on the screen does not have them. Where the screen shows the sky for the whole way of the mirrored ray, the water takes the sky (needs `waterMirror 1`) |
| `openbf2.gfx.enhanced.skyMirror` | 0, 1 | 0 | 2026 realistic, `realLight 1` | No reflection map of the original game is read any more. The dome of the sky is drawn into a picture of 768 x 512 four times each second (`Geom/EnhancedSkyPicture.cpp`), with blurred versions for rough surfaces. Metal, glass, scope lenses, water and puddles read it for the sky; ground and things come from `streetMirror` and `localMirror`. |
| `openbf2.gfx.enhanced.handShade` | 0 to 1 | 0 | 2026 realistic, MSAA off; `realLight 1` for the corners | The weapon in your hands throws shadows on itself and on the hands: the carrying handle on the receiver, the sight on the rail, the fingers on the grip. Corners between its parts see less of the sky. In a cockpit the frame of the window does the same. The game keeps the distances of the weapon from the last frame; nothing is drawn twice. Without `temporalAA` a soft shadow shows a fine grain. 1 = as in a traced picture |
| `openbf2.gfx.enhanced.closeDetail` | 0 to 1 | 0 | 2026 realistic or faithful; `surface 1` for the right roughness | Walls, ground, roads, vehicles and weapons close to the eye are no longer a blur. On a 4K screen one point of a wall texture covers ten to forty pixels when you stand beside the wall. There the shader adds fine grains that lie still on the surface: soft borders get rough, and the grains tilt a little in the light. Rough stone gets more than wood, wood more than painted metal. The colours, the brightness and everything farther away stay. Not on soldiers, plants, glass and the marks of a sight. 1 = full |
| `openbf2.gfx.enhanced.groundRelief` | 0 to 1 | 0 | both zips of 2026 | Ground and roads only: the part of all made-up shape that is shown, live. It covers the height maps (`parallax`), the grains of `closeDetail`, the stones that are lit from the brightness of the picture, and the stronger contrast. 0 = the plain picture of the original game in the light of this version. 1 = all of it, as before 2026-12-26. Walls, vehicles and weapons are not touched. 1 was on in the run of Faithful with `5b44b178`, other values have not been judged. [CHOSEN] |
| `openbf2.gfx.enhanced.skyDetail` | 0 to 1 | 0 | 2026 realistic or faithful | The clouds have fine, torn edges instead of soft stains. One point of the sky picture covers 8 pixels on a 4K screen, and 40 in a rifle scope. The shader moves the place where it reads the picture by up to two points, in eddies of all sizes. Clear sky and the colours stay, clouds stay where they are, drifting clouds take their eddies along. Hills that are painted at the horizon keep nearly straight edges. 1 = full |
| `openbf2.gfx.enhanced.globalLight` | 0, 1 | 1 | 2026 realistic, `realLight 1` | 1 has run, 0 has not been judged. The light of sky, ground and walls that was worked out beforehand (`NAME.bounce`, `.bounce2`, `.groundlight` and the blue of the new light maps). 0 = these files are not used; the light of the sky comes from the light maps then, as on a level without the files. The new light maps work without it. Changes at once |
| `openbf2.gfx.enhanced.groundShadows` | 0, 1 | 0 | 2026 realistic or faithful, a `.sunground` file of the level, terrain quality above Low | Sharp sun shadows of houses and trees on the ground, on roads and in grass, ray traced beforehand. They replace the shadows in the light map of the game; the light on slopes stays. The same shade falls over soldiers, vehicles and weapons that stand on the ground, pixel by pixel; on a bridge or a roof they keep the shade of the game. In 2026 faithful the light of the sky stays, so full shade is as bright as in the original game. A level without the file does not change |
| `openbf2.gfx.enhanced.objectLight` | 0, 1 | 0 | 2026 realistic, the `.objmaps.csv` and `_objlight-K.dds` files of the level | New light maps for walls, roofs and bridges, ray traced beforehand, 5 cm per texel: sharper shade of the sun, and light of the sky without the lift of the original light maps. Read when a level loads. A mesh that the table does not name keeps its original light map |
| `openbf2.gfx.enhanced.tracedLamps` | 0, 1 | 0 | `objectLight 1`, a night level whose `.objmaps.csv` has the column `lamps_traced` | Written 2026-12-29, not built, no such files yet. 1 = walls get the direct light of the lamps from ray traced pages, with the housings of the lamps. The original light maps have walls near lamps that are nearly black (hall of Leviathan). 0 = the lamps of the original light maps. Live when the level has the pages `_objlightold-K.dds` too, else it counts when a level loads. Lit walls also show a soldier in front of them more clearly |
| `openbf2.gfx.enhanced.lightMapDetail` | 0, 1, 2 | 0 | `objectLight 1` or `groundShadows 1` | Built 2026-12-26, results not in yet. For cards with little memory. 0 = the new light maps and the ground shadows as fine as the files. 1 = half, 2 = a quarter of the texels in each direction, so a quarter and a sixteenth of the memory, from the same files. The texture quality of the video options makes the light maps of the walls smaller too, and both count together. Walls and roofs: read when a level loads |
| `openbf2.gfx.enhanced.sunMap` | 0, 1 | 0 | 2026 realistic or faithful, terrain quality above Low, not on night maps and Special Forces maps | Sharp sun shadows of houses, walls, fences, trees and bushes on walls, floors, ground, grass, trees, soldiers, vehicles and weapons, on every map and without a file. Under a tree the sun comes through between the leaves. The sun shines through a window onto the floor, and with `volumetricFog 1` the beam shows in the dust of the room. In 2026 realistic smoke and dust have sun and shade inside: the shadow of a wall goes through a cloud of smoke, and a window throws a beam into it. Without `temporalAA` this shows a fine grain at the edge of the shade. The game draws the still world from the place of the sun, a sharp picture of 192 m round the camera and a coarse one of 768 m, and again only when the camera has moved 24 m (96 m), or every 5 (30) seconds. Shadows of hills stay as they were. Trees throw the shadow that they have without wind. The sharp one ends about 60 m from the camera, the coarse one at 280 m, where the light map takes over. With 2026 faithful the brightness of sun and shade stays as in the original game and only the edges get sharp, on soldiers, vehicles and weapons too; fog does not change there |
| `openbf2.gfx.enhanced.hillShade` | 0, 1 | 0 | 2026 realistic or faithful, not on Special Forces maps | Hills and mountains keep the sun off everything that has no light map: helicopters and jets in the air, soldiers and vehicles on objects, things that can be destroyed, trees, smoke, and the beams in the fog. In the original game all of these stand in the sun behind a mountain. Worked out from the height map when a level starts (about 0.1 to 0.3 s), so it needs no file. The edge is soft by the real size of the sun |
| `openbf2.gfx.enhanced.sunMapSize` | 2048, 4096, 8192 | 4096 | `sunMap 1` | finer shadows, more memory on the graphics card: 9 cm and 64 MB, 5 cm and 256 MB, 2 cm and 1 GB. Farther away than 60 m the texels are four times as wide |
| `openbf2.gfx.enhanced.thingShadows` | 0, 1 | 0 | `sunMap 1`, both zips of 2026 | Soldiers and vehicles throw a sharp sun shadow on themselves, on each other, on the ground and on houses: a handle, a hatch or a ladder has its own small shadow. In the shadow map of the game one texel is a decimetre or more, so a low sun drew steps like a comb on the side of a tank. Two more pictures from the sun hold only the things that move, drawn anew in each frame with the same mesh that you see: 26 m wide with 0.6 cm for each texel, and 128 m wide with 3 cm. Farther away, and for your own hands, the shadow map of the game stays. The shadow distance of the game still counts. 260 MB more memory on the graphics card with `sunMapSize 4096`. For the graphics card only; the processor draws the vehicles near you twice more Vehicles up to 400 m away have their shadow too, in a third picture with 20 cm for each texel. |
| `openbf2.gfx.enhanced.ownHandShadow` | 0, 1 | 0 | `thingShadows 1` | 1 = your own hands and weapon in the first-person view stand in the shadow pictures too. Then floating arms throw a shadow on the ground, and the weapon has a second shadow of itself beside the one of `handShade`. 0 = they stay out, as in the original game. A vehicle that you sit in keeps its shadow. A shadow of the whole soldier for the own player is work for later. Built 2026-12-26, not judged in the game yet. |
| `openbf2.gfx.enhanced.ownBodyShadow` | 0, 1 | 0 | `thingShadows 1`, day maps | 1 = in the first-person view the whole body of your own soldier throws a shadow on the ground and on the world, as the others see it. Hands and weapon stay out of the shadow pictures (`ownHandShadow 0`) and read no picture within 0.9 m of the camera. The body is a client-only stand-in with its own skeleton (`SoldierShadowProxy.cpp`, no network data, no change to hit poses). The game's own sun pass does not draw it a second time while this picture is on. On foot only. The weapon in your hands throws no body shadow of its own, and while the body is in the pictures the weapon does not read them: the body would throw its shadow on a long barrel when the sun stands low behind you. Built 2026-12-30: the shadow is on the ground; walking, prone, vehicles and death have not been judged. |
| `openbf2.gfx.enhanced.compute` | 0, 1 | 0 | Direct3D 12, tier 2020+ | Built and run with `47283b76` on a Radeon RX 7900 XTX: 4K, 2026 realistic, thick smoke 82 to 94 FPS (lowest 61 to 75), no gain beside vehicles without smoke. On in the settings file of 2026 realistic (Andreas, 2026-12-28). Only for speed, the picture stays the same: some steps of our passes run as compute shaders (see "Compute shaders" below). `bounceLight 1` and `temporalAA 1` use it. Without it, on Direct3D 11 and while the shaders are made the pixel shaders draw as before. Changes at once |
| `openbf2.gfx.enhanced.sunMapQuick` | 0, 1 | 1 | `sunMap 1` and `thingShadows 1` | Built and measured 2026-12-25 (x64, Direct3D 12, GTX 1060, one place on Fushe Pass, 2026 Realistic): 34.6 ms of the graphics card without it, 30.2 ms with it, two runs each, and the two pictures look the same. Not looked at yet: driving vehicles and the shadow of your own soldier. Only for speed: the picture stays the same. Small pictures say for each 8 x 8 texels how near the light is stopped at all, so a place with nothing near needs one read in place of 17 for each of up to five pictures. Of the pictures with soldiers and vehicles only the part is made new where such a thing is or was. Calculated for 6 million places: no difference. 0 = search everywhere, to compare |
| `openbf2.gfx.enhanced.bounceLight` | 0, 1 | 0 | `realLight 1`, 2026 realistic, MSAA off | Light goes from one surface to the next: a sunny road lights the shaded wall beside it. Corners get a little darker. Grass, bushes, stones and boxes throw a short sun shadow (up to 2 m). Only things that are in the picture count. Takes the place of `ssao` |
| `openbf2.gfx.enhanced.bounceLightStrength` | 0 to 1 | 1 | `bounceLight 1` | how strong |
| `openbf2.gfx.enhanced.smokeShade` | 0 to 1, 2 | 0 | `bounceLight 1`, 2026 realistic | Smoke and dust throw a soft shadow of the sun on ground, houses, vehicles and soldiers, at any distance. The pictures of each particle system become up to six soft clouds, and the 64 that matter most at the camera go to the last draw of `bounceLight`. Flames, sparks and the smoke of the own weapon throw none. Under a grey sky there is no shadow. It is not in water, in fog, on the hands or in the smoke itself. A fire that burns behind the player keeps its shadow. Changed 2026-12-25: the shadow has a lumpy edge as smoke has, before it faded out over several metres and looked like darker ground. 1 = thick smoke takes 85 % of the sun, 0.6 = half as dark as the shadow of a vehicle. 2 (since 2026-12-30, in the Realistic settings file) = as calculated: sun left = 1 / (1 + 0.5 * thickness), from light followed through a round cloud (`test-smoke-light.py`). Thin smoke is as with 0.6. Behind thick smoke a quarter of the sun is left, with 0.6 it is half |
| `openbf2.gfx.enhanced.smokeAir` | 0 to 1 | 0 | `volumetricFog 1`, 2026 realistic | Built 2026-12-26, results not in yet. Dark rays in fog and dust behind smoke, away from the sun: the opposite of `godRays`. The 32 clouds that matter most at the camera count. They are seen as clearly as the air is hazy, so in clear air they are weak. With no smoke in view it costs nothing. |
| `openbf2.gfx.enhanced.fogDetail` | 0 to 3 | 2 | `volumetricFog 1`, 2026 realistic | Measured on Mashtuur City, RX 7900 XTX, still camera, 3840x2160: 0 saves 0.2 to 0.3 ms, 1 saves 0.1 ms, 3 costs 0.6 ms. Steps along the way of the light through fog and dust (`volumetricFog`, `godRays`). 1 = two thirds of the steps: nearly the same picture in the calculation. 0 = two fifths. 3 = twice as many. The amount of fog is the same at all levels. 2 = the exact picture. The 2026 realistic settings file uses 0. Live |
| `openbf2.gfx.enhanced.bounceDetail` | 0 to 3 | 2 | `bounceLight 1`, 2026 realistic | Measured on Mashtuur City, RX 7900 XTX, still camera, 3840x2160: 0 saves 0.7 to 1.0 ms, 1 saves up to 0.15 ms, 3 costs 0.7 to 0.9 ms. Places that `bounceLight` looks at for light and shade between things. 1 = five in place of eight to each side, 0 = three, and no short shade of grass on the ground. 3 = twelve, in two directions at once. 2 = the exact picture. The 2026 realistic settings file uses 0. Live |
| `openbf2.gfx.enhanced.sunShadowDetail` | 0 to 3 | 2 | `sunMap 1` | Measured on Mashtuur City, RX 7900 XTX, still camera, 3840x2160: 0 and 1 save 0.1 ms or nothing, and at 0 the shadow of a cable breaks into dots. Edges of sun shadows. 1 = from about 60 m on, and the shadows of far vehicles, four reads with an edge of one texel. 0 = everywhere, so no edge gets wider with the distance. 3 is the same as 2. 2 = the picture as before. Live |
| `openbf2.gfx.enhanced.mirrorDetail` | 0 to 3 | 2 | `streetMirror` or `localMirror`, 2026 realistic | Measured on Mashtuur City, RX 7900 XTX, still camera, 3840x2160: 0 saves 0.15 to 0.5 ms, 1 saves up to 0.1 ms, 3 costs 0.2 to 0.5 ms. Mirrors of the street and of rooms. 1 = half the steps, each longer, a little more grain and fewer corrections. 0 = also no street in dull surfaces (roughness above 0.35). 3 = twice the steps. 2 = the exact picture. The 2026 realistic settings file uses 0. Live |
| `openbf2.gfx.enhanced.vehicleShade` | 0 to 1 | 0 | `bounceLight 1` | The ground under and beside a vehicle gets less light of the sky, so a tank stands on the ground on a grey day too. Soldiers, floors, roofs and walls: Worked out from the body of each of the 12 nearest vehicles, cut into four slabs with their own width and bottom, and from the box round the 20 nearest soldiers (standing, kneeling or lying). The higher the thing, the wider and weaker the shade. It never touches the sun, and it never makes a soldier darker |
| `openbf2.gfx.enhanced.grassShade` | 0, 1, 2 | 1 | `ssao 1` or `bounceLight 1` | What grass does to the ground. 0 = no shade. 1 = a short shadow of the sun (`bounceLight` only). 2 = it also darkens the corners as a wall does: that gives a dark line under each strip of grass. With 0 and 1 the grass gets the corner shade of the ground right behind it |
| `openbf2.gfx.enhanced.exposure` | 0, 1 | 0 | `realLight 1`, 2026 realistic | The eye gets used to the light: a dark shed becomes readable after about 3 seconds, and the street outside is too bright for a moment. Rooms are darker with it (4 % of the light of the sky at least, 10 % without it), because the eye makes up for it. Not with night vision, camera screens or while a scope is up |
| `openbf2.gfx.enhanced.exposureStrength` | 0 to 1 | 1 | `exposure 1` | how strong |
| `openbf2.gfx.enhanced.localExposure` | 0 to 1 | 0 | `exposure 1`, 2026 realistic | Each part of the picture gets an exposure of its own: seen from a dark shed, the shed is lighter and the sunny street outside keeps its houses. An open street does not change. 1 = as tuned on pictures of the game |
| `openbf2.gfx.enhanced.localExposureIndoors` | 0 to 1 | 0 | `localExposure` above 0, 2026 realistic | Ran with 1 on Mashtuur City on 2026-12-26, not judged alone. 1 = `localExposure` makes common shade lighter only while the player is in a house or in the shade under a roof, as it always did. In the open, shade under balconies and vehicles keeps its depth, and only dark rooms seen through a door get lighter. It changes slowly on the way in and out. Rays from the camera find roof, walls and sun: at most two in a frame. 0 = the same everywhere |
| `openbf2.gfx.enhanced.glare` | 0, 1 | 0 | 2026 realistic; the sun also needs `realLight 1` and is only bright with `floatScene 1` | Bright light spreads as in the eye. The sun becomes a round disc of the real size in the sky, behind trees and houses, and the glow round it follows the glare that was measured for the eye. Glints, lamps, fire (with `floatScene 1`) and a door seen from a dark room glow too. Only light that is too bright for the screen spreads, so dark places stay dark. Works at night. Takes the place of `bloom`, and a third of the original sun flare stays. No disc on maps with grey weather |
| `openbf2.gfx.enhanced.glareStrength` | 0 to 2 | 1 | `glare 1` | how strong the glow is. 1 = as in the eye, for a sun that is eight times weaker than the real one |
| `openbf2.gfx.enhanced.depthLift` | 0, 1 | 0 | 2026 zip, set it before the level loads (off works at once, except for the triangles that are left out) | Less flicker where a window frame, a sign or dirt lies on a wall, where two triangles of one material lie on each other, and where two pieces of a fence, a wall, a rail or a sidewalk overlap. The list comes from a study of all original houses: 549 materials in 241 meshes, each with the distance up to which the shift may grow; 1038 triangles that others cover are not drawn. The overlapping pieces are found when a level starts, also between different meshes of one family (not on night maps and Special Forces maps). The parts get a depth a little closer to the eye (1 cm at 50 m, 13 cm at most); nothing moves on the screen and no draw calls are added: the shift stands in the vertices. A mesh with another number of triangles is left alone. Two other objects that stand in each other need a more precise depth buffer. Roads (tier 2020 and up), bullet holes, scorch and blood (2026 realistic) no longer paint over what stands close in front of them: the original game pulls a road by 2.4 m at 100 m towards the eye and a mark by 1 m at 20 m; now both rise only as far above their own surface as the simpler ground and walls far away need It also draws a runway or a helipad a few centimetres higher (at most 8) where the ground of the map was made higher than the model, as on the MEC airfield of Operation Clean Sweep. Only the picture moves. The log says `road model at ... lies under the ground`. |
| `openbf2.gfx.enhanced.timing` | 0, 1 | 0 | any version of the zip | Runs in the game. For tests: one line per second in the renderer log, how long the processor and the graphics card need for a frame, and the graphics card for each pass (contact shadow, bounce light, fog, water source, bloom and so on). The names in brackets are the draws inside bounce light and fog: do not add them to the others. A second line has the parts of the frame of the game: shadow maps, terrain, houses, vehicles, plants, water and so on (with `+dx12 2` drawing on other threads is counted where the draw thread waits for it, so use it without) |
| `openbf2.gfx.enhanced.lodFade` | 0, 1 | 0 | both zips of 2026, works at once | Houses, things and vehicles change to their simpler mesh and back in 0.3 seconds: both meshes are drawn, each on its own pixels, and with `temporalAA` the eye sees a smooth change. The shading also stays the same at each distance; the original game takes simpler shaders far away. The second mesh is drawn only during the change, for 48 things at a time at most; more change at once. Not for your own weapon and vehicle, trees (overgrowth has a soft change of its own), roads, water, glass, and levels of the expansion. |
| `openbf2.gfx.enhanced.temporalAA` | 0, 1 | 0 | 2026 zip, MSAA off | Smooth edges over time: leaves, grass, wires and roofs flicker less. With a still camera, things thinner than a pixel (railings, wires, the edge of a low wall) are kept steady too; this needs two more small pictures (29 MB at 2560x1440). The shader finds the movement of soldiers and vehicles in the pictures. The first person weapon is smoothed too. Until `5b44b178` a dark weapon that moved in the shade left smears of its old places; the repair is calculated, nobody has looked at it in the game |
| `openbf2.gfx.enhanced.temporalScale` | 0.5 to 1 | 1 | `temporalAA 1`, DX11/DX12, MSAA off | Size of the world picture, in parts of the width and height of the screen. 1 = as today. 0.67 on a 4K screen draws the world in 2560 x 1440, and the frames together make the 4K picture. HUD, names and text always have full size. A change takes about 8 frames. Worked out on made-up scenes: as good as 4K without temporalAA and with less flicker, but a little softer than 4K with it |
| `openbf2.gfx.enhanced.thirdPartyFsr` | 0, 1 | 0 | DX12, 2026 zip, MSAA off | FSR 3.1, built into the game (code of AMD, MIT, on every card with DX12) smooths the edges over time in place of `temporalAA`, and makes the full-size picture from a smaller world (`fsrMode`). In full size FSR 3.1 has run in the game: GTX 1060, 1920x1080, 2.7 ms per frame more than without it. The smaller sizes: Built 2026-12-26, results not in yet. `temporalScale` does not count while it runs. The first start compiles its shaders on a thread of its own (about 10 seconds); until then `temporalAA` draws, if it is on. The log says when FSR is ready, or why not. FSR also gets a number for each pixel that says how little the older frames can be trusted there (rotor blades, smoke, leaves); the shader `openbf2_fsrinput.fx` makes it, with `OBF2_FSR_DOUBT` and `OBF2_FSR_DOUBT_MISFIT`. Calculated, not measured: about 0.7 ms at 2560x1440 and 1.5 ms at 3840x2160 on an RX 7900 XTX, without the time for memory. |
| `openbf2.gfx.enhanced.amdFsr` | 0, 1 | 0 | as above, 64-bit | FSR 4.1 from the file of AMD that you add yourself (below). When it is missing or the card cannot run it, FSR 3.1 draws, and the log says so. The switch that you turn on last counts: 4.1 and 3.1 never run together. The older `openbf2.gfx.enhanced.fsr` still works: 0 off, 1 `amdFsr`, 2 `thirdPartyFsr` |
| `openbf2.gfx.enhanced.fsrMode` | 0, 1, 2, 3 | 1 | `amdFsr` or `thirdPartyFsr` | Built 2026-12-26, results not in yet. Size of the world picture, in width and height, works at once: 0 full size (the best picture, no gain in speed), 1 Quality 67 %, 2 Balanced 59 %, 3 Performance 50 %. On a 3840x2160 screen that is 3840x2160, 2560x1440, 2258x1270 and 1920x1080. HUD, names and text always have full size. A change while you play takes about 8 frames, with FSR 4.1 a little longer: FSR 3.1 draws meanwhile. Builds up to 2026-12-26 04:00 had a fault here: modes 1 to 3 changed the size without end, with dark ground in a part of the picture. Textures keep the detail that they have at full size. Worked out on made-up scenes against pictures with 64 samples per pixel: Quality has about twice the error of full size, and 10 to 20 % less than `temporalAA` with a world of the same small size |
| `openbf2.gfx.enhanced.fsrTextureDetail` | 0 to 1 | 0 | `fsrMode` 1 to 3 | Built 2026-12-26, results not in yet. Textures finer by this many steps than at full size. AMD advises 1; leaves, fences and wires can flicker with it |
| `openbf2.gfx.enhanced.fsrSharpness` | 0 to 1 | 0.5 | `amdFsr` or `thirdPartyFsr` | how much FSR sharpens; 0 = nothing |
| `openbf2.gfx.enhanced.floatScene` | 0, 1 | 0 | MSAA off | The scene keeps light above white, so `exposure` can also darken a bright place. More memory on the graphics card: 28 MB at 2560x1440 for the scene and its copy |
| `openbf2.gfx.enhanced.groundTiling` | 0, 1 | 0 | tier 2020+ | Ground without a pattern that repeats. The ground is cut in cells with six corners and each cell shows another part of the texture. Rows of a field, wheel tracks and paving would be torn, so `common/groundpattern.csv` says which textures may be moved (`full` or `shift`; `off` or not in the list = lies still). Large light and dark patches near and far, with the mean 0. Ragged edges where two layers meet |
| `openbf2.gfx.enhanced.wetGround` | 0 to 1 | 0 | tier 2020+, MSAA off for the mirrored picture | Puddles and mud. A few layers of the ground have an environment map in the original game, and the alpha of their texture says where it shows: in the puddles. There the painted grey goes away, the mud under the water is dark, and the water mirrors with the angle what the picture of the frame before shows: clouds, houses, vehicles. The mud round it is darker and shines a little. Dry levels have no such layer and do not change |
| `openbf2.gfx.enhanced.rockRelief` | 0 to 2 | 0 | tier 2020+ | Rock looks rough, not smooth. The far map of the level is read as a height map where the ground is rock, and the stones get light and shade from the sun and the sky. The shape of the ground stays, so feet, vehicles and bullet holes stay where they are. The mean light stays |
| `openbf2.gfx.enhanced.farRelief` | 0 to 1 | 0 | tier 2020+ | Slopes and mountains far away keep a shape. Water has cut gullies into every steep slope: they run downhill in three sizes (46, 21 and 10 m), with a bright and a dark side from the sun and less sky at the bottom. Also on the hills round the level, which have no light of their own. It starts 120 m from the camera and is full at 350 m. Flat ground has none. Only light: the ground keeps its shape, and the mean brightness stays within 1 % (calculated). Not on maps of the expansion |
| `openbf2.gfx.enhanced.steepColour` | 0 to 1 | 0 | tier 2020+, terrain quality above the lowest | The colour of steep mountains without streaks. The colour map of a level lies on the ground from straight above, so on a steep slope it is pulled out downhill. With this switch it is read about 6 m wide along the slope there: the large colours stay, and the detail texture and the far map, which come from the side, draw the rock. Nothing changes up to 35 degrees, all of it from 55 degrees, so the colour does not jump. Not on the levels of the expansion and not on the hills round the level. Written 2026-12-29, not seen in the game yet; also off in the settings files. |
| `openbf2.gfx.enhanced.grassShape` | 0, 1 | 0 | none (works with the original shaders too) | Grass without polygons and rows. The grass meshes of the game are cards in a triangle or a star, all alike, on a square net. Now each mesh has eight versions with the cards moved, turned and bent a little, and the tufts are scattered. A wide card is cut into two to four pieces, each turned by up to 40 degrees, so no card shows as a long straight hedge . The same number of tufts, the same width and height of the grass, so it hides as much as before. Up to four times the triangles. Rows of planted crops, stones, rubbish and ferns stay as they are. The server and the bots do not use the places of single tufts |
| `openbf2.gfx.enhanced.grassTufts` | 0, 1 | 0 | tier 2020+, set before the map is loaded | Free-standing tufts in place of the wide cards that show as lines. Each wide card is cut into narrow strips of its own picture, and three strips make one tuft with tips that bend outward. The tufts stand evenly scattered, each with a slightly different tone. They stand in still air with a weak movement, and the air of helicopters and explosions bends them without making them lower (`OpenBF2_AirFlow.hlsli`, needs `wind 1`). The side towards the sun is lighter. The same area of grass for each square metre (at most 6 % more), the same height, the same places on the density map, so grass hides as much as before. Stones, ferns, single plants and planted rows are drawn as with `grassShape 1`. More memory and triangles than before: a cell of grass has at most 40 000 vertices |
| `openbf2.gfx.enhanced.grassBlend` | 0 to 1 | 0 | tier 2020+, MSAA off | The foot of the grass (16 cm) goes over into the colour of the ground that is drawn at that place, with its light and shade, so no hard dark lines show under the grass. For this the grass is drawn after the colours of the ground and the roads (in the original it comes between the light and the colours of the ground: the first version of this switch read black there and made the foot dark). The alpha is not touched. One more half-size copy of the picture for each frame, and the ground under the grass is worked out too |
| `openbf2.gfx.enhanced.wind` | 0, 1 | 0 | tier 2015+, distant trees 2020+ | plants and water react to moving air. The maps of the game have no wind, so there plants stand nearly still. Explosions push them. the air of a turning rotor falls, runs away over the ground in rings and gets weak with the height of the helicopter; it bends grass, bushes and trees, and on water it makes rings of short waves, white streaks and spray (tier 2020+). Engine off = no air. A jet that passes low pulls a gust behind it. Rotors and jets count within the shadow distance. With a wind on the map (`openbf2.wind.*`) gusts move over grass and trees, the shadow of a tree moves with it, and all players see nearly the same gusts. A soldier in grass is hidden as before (calculated: at most 1.5 points of 100 less on average, in thin grass) 2026 realistic, written 2026-12-24, not seen in the game: rotors and jets blow smoke and dust aside too (`OpenBF2_SmokeAir.hlsli`); large smoke moves at most 0.4 of half its width. |
| `openbf2.gfx.enhanced.surface` | 0, 1 | 0 | tier 2020+, table of materials, set it before the level loads | The sun highlight of houses and vehicles follows roughness and metal: concrete and brick shine less, sheet metal and tiles have a small bright spot. Houses and vehicles take the values from `objects/surface.csv` (made by `gen-surface.py`; all values are estimates from the material ids of the original collision meshes). Put it in a zip and mount it on `Objects` in `ClientArchives.con`. Without the zip the picture does not change. A map for each texel lies beside the texture, `<texture>_rm.dds`, see [Extra maps beside a texture](#extra-maps-beside-a-texture). Steel on houses is never smoother than the texture as a whole, also where such a map says so, except polished steel (0.12 and less): else a door gets square blotches (2026-12-28, not seen in the game yet) |
| `openbf2.gfx.enhanced.surfaceRoughness` | 0 to 1 | 0 | `surface 1` | one roughness for all materials, for tests: 0.2 = smooth, 1 = rough, 0 = use the table |
| `openbf2.gfx.enhanced.surfaceMetal` | 0 to 1 | 0 | `surface 1` | one value for all materials, for tests: 1 = the highlight has the colour of the surface |
| `openbf2.gfx.enhanced.roundEnds` | 0, 1 | 0 | tier 2020+, the table `objects/roundends.csv` in a mounted archive, set it before the level loads | The flat end of a sandbag wall cuts through the middle of the bags; inside the listed range of the texture the normal bends outwards and the edges get a little darker. The mean light of the face stays. One line for each material: `<mesh name>,<material>,<u0>,<u1>` |
| `openbf2.gfx.enhanced.parallax` | 0, 1 | 0 | tier 2020+, height maps, set it before the level loads | Depth in flat walls and in the ground. A wall needs `<normal map>_h.dds` (height in the alpha channel, white = high, with all mip levels) and its height: `<normal map>_h.csv` beside it, see [Extra maps beside a texture](#extra-maps-beside-a-texture), or a line `name,ratio` in `objects/heightmaps.csv` or `common/heightmaps.csv`; with the expansion the table is `heightmaps-xpack.csv`. Vehicles get depth in dents, plates and bolts in the same way, from `<normal map>_h.dds` or `<normal map>_h_est.dds`. Roads get depth too: `<picture of the road>_h.dds` beside the picture and a line with the name of the picture. Most roads show two pictures on top of each other; the one that is seen most gives the depth, at most 8 cm. Put them in a zip and mount it on `Objects` in `ClientArchives.con`. Without the zip the walls and the ground do not change. 2026 realistic with `realLight 1`: small bullet holes have depth too, so the light falls into them from the right side; they need no file It also finds out for each pixel which way the texture runs: where a texture is mirrored and the mesh does not say so (airstrips, stone walls, corrugated iron, rails) the bumps were lit from the wrong side. |
| `openbf2.gfx.enhanced.parallaxStrength` | 0 to 4 | 1 | `parallax 1` | 1 = the true height in the table |
| `openbf2.gfx.enhanced.parallaxShadow` | 0 to 1 | 0.8 | `parallax 1`, 2026 realistic | The relief of walls and ground throws small shadows of its own |
| `openbf2.gfx.enhanced.modelNormals` | 0, 1 | 0 | tier 2015+, the table `objects/modelnormals.csv` in a mounted archive, set it before the level loads | Hand weapons and wrecks get a normal map that lies in the game files but that their model does not name, so light falls on their dents, screws and grips. One line for each: `<name of the colour map>,<path of the normal map>`. The model needs tangents. With `parallax 1` a height map of that normal map counts too. A second table, `objects/normals-turned.csv` (`<normal map>,r`), names the normal maps of vehicles that have red the other way round; the shaders of tier 2026 turn it back |
| `openbf2.gfx.enhanced.softShadows` | 0, 1 | 0 | tier 2020+ | The edge of a sun shadow on ground and houses is sharp at the foot of a thing and gets wider with the distance to it, at most 0.3 m. Shadows on vehicles and soldiers keep their width, but lose the steps of the shadow map  |
| `openbf2.gfx.enhanced.softShadowsStrength` | 0 to 2 | 1 | `softShadows 1` | width of the edge |
| `openbf2.gfx.enhanced.waterMirror` | 0, 1 | 0 | tier 2020+, `water 1`, MSAA off | Calm water mirrors what stands on its banks and is in the picture |
| `openbf2.gfx.enhanced.waterMirrorStrength` | 0 to 1 | 1 | `waterMirror 1` | how strong |
| `openbf2.gfx.enhanced.water` | 0, 1 | 0 | tier 2010+ | the water file of this branch for the original maps |
| `openbf2.gfx.enhanced.waterFresnel`, `.waterGlitter` | 0, 1 | 0 | `water 1` | reflection by angle, sun glitter. In the 2026 zips the share of the reflection is the mean over ripples, so far water is not a mirror . A change makes the game compile its effects again |
| `openbf2.gfx.enhanced.waterDepthColor` | 0, 1 | 0 | tier 2020+, `water 1`, MSAA off | Each pixel knows how much water lies over the bottom. The bottom takes the colour of the water and is gone at about 3 metres, the same depth as in the light maps of the original game. The water ends softly on the bank and round poles, and ripples bend the picture of the bottom. 2026 realistic: the ripples draw bright lines of sunlight on a shallow bottom. Deep water keeps a colour near the one of the map. A change makes the game compile its effects again |
| `openbf2.gfx.enhanced.waterFoam` | 0 to 1 | 0 | tier 2020+, `water 1` | Waves run to the shore, break and leave foam with round holes. The depth comes from the height map of the level, so the foam stays in place when the camera moves. Full waves on Wake Island, Operation Clean Sweep, Gulf of Oman and Sharqi Peninsula; a thin line of foam on lakes and rivers, also on the rivers of a level with a sea. Quays and bridges are not in the height map, so there is no foam at them. The surface of the water does not change. The ground beside the water is wet: darker, with a shine at a flat angle (0.45 m high at the sea, 0.15 m at lakes and rivers). |
| `openbf2.gfx.enhanced.waterWake` | 0 to 1 | 0 | `water 1`, normal water shader | Foam and waves behind boats for 14 seconds, at most 4 boats. The way of a boat comes from the vehicles that are drawn (`Geom/EnhancedWake.cpp`); the particle effects of the original stay. The waves are only in the normal: the water surface does not move. |

The wind, wave and current commands (`openbf2.wind.*`, `openbf2.water.*`, `openbf2.physics.wind*`) come from the real water branch. They are all off by default: [real water](real-water.md).

`openbf2.gfx.enhanced.windTime` is written by the game itself. Do not set it.

These commands exist, but nothing uses them yet. They have no effect:
`openbf2.gfx.enhanced.shadowTerrain`, `.shadowUndergrowth`, `.hdr`, `.heatHazeScreen` and `.effectLightGlow`.

Two things have no switch of their own. With `volumetricFog 1` and 2026 realistic, thin dust near the camera shows the rays of the sun (amount for each map: column `dust` in `realistic-maps.csv`). On eight levels with a dusty or smoky sky (Highway Tampa, Kubra Dam, Smoke Screen, Sharqi, Karkand, Taraba Quarry, Mass Destruction, Warlord) the light in the shade has the colour of the sky that the level draws, not of a clear blue sky.
With `realLight 1` and 2026 realistic, smoke is lit like a ball by the sun and the sky of the map (`smokeLight 0` turns the ball light off). Smoke hides as much as before.

### Quality levels

`openbf2.gfx.enhanced.quality` is one choice for the whole picture. Under it stands one choice for each subject, as in the graphics menu of other games. All of them work at once: no restart, no new map, no new shaders.

- 0 = off, 1 = low, 2 = medium, 3 = high, 4 = finer. `quality` itself goes from 1 to 4.
- 3 (the standard) changes nothing: everything is as the settings file has it.
- 0 to 2 are limits. A switch that the settings file has off or lower stays as it is.
- 4 raises only how exactly an effect is worked out. It turns nothing on that the settings file has off.
- A subject at -1 (the standard) follows `quality`. Any other number counts for that subject alone, whatever `quality` says. Example: `quality 1` with `qualityShadows 3` and `qualityReflections 3`.

| Subject | 4 finer | 2 medium | 1 low (all of medium, and) | 0 off (all of low, and) |
| --- | --- | --- | --- | --- |
| `qualityShadows` | `sunMapSize` 8192 (about 1 GB of memory on the card) | no small shadows of handles, hatches and hands on the thing itself (`thingShadows`, `handShade` 0) | `sunMapSize` 2048, edges that do not get wider (`softShadows` 0) | `sunMap` 0. The shadows of the light maps, of `groundShadows` and of the original game stay. The moon of night levels goes with it |
| `qualityLampShadows` | `lampShadowSize` 512, `lampShadowSoft` 1 | 16 lamps, 2 explosions or shots at once, 4 with soldiers and vehicles; `lampContact` 0 | 8 lamps, no explosions, no soldiers and vehicles | none: light goes through walls, as in the original game |
| `qualityContactShade` | `bounceDetail` 2 | `bounceDetail` 0 (the Realistic file has 0 already) | `bounceLight` 0: `ssao` draws the corners. The soft shade under vehicles and the shadow of smoke go with it | `ssao` 0 |
| `qualityFog` | `fogDetail` 2 | `godRays` 0 | by day `volumetricFog` 0: fog in one colour, no dust in the air near you. The amount of fog of the level stays | the same on night levels: the glow of the lamps goes with it |
| `qualityReflections` | `mirrorDetail` 2 | `streetMirror` 0 | `localMirror` 0: things mirror the sky and no rooms | `skyMirror` 0: the reflection maps of the original game |
| `qualityWater` | as 3 | `waterMirror` 0: no banks in the water | `waterWake` 0 | `waterFoam` 0 |
| `qualitySurfaces` | as 3 | `parallaxShadow` 0 | `closeDetail` 0 | `parallaxStrength` 0: flat walls |
| `qualityGround` | as 3 | `wetGround` 0: no puddles | `rockRelief`, `farRelief` 0 | `groundTiling` 0: the pattern of the ground repeats |
| `qualitySmoke` | `smokeLightFast` 0: light in each pixel of the smoke. Dear in thick smoke | `smokeLightFast` at least 2 (the Realistic file has 2 already) | `wheelDust`, `smokeShade`, `smokeAir` 0 | `smokeEffects` 0: smoke as in the original game |
| `qualityGlobalLight` | as 3 | `bounceDirections` 0 | `bounceFine` 0 | `globalLight` 0 |

`qualityGlobalLight` changes the light itself, not only how exactly it is drawn. 2 to 0 need less memory on the card. A change reads other light files, so the game stops for a moment.

What `quality` gives each subject:

| `quality` | Shadows | LampShadows | ContactShade | Fog | Reflections | Water | Surfaces | Ground | Smoke | GlobalLight |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 1 low | 0 | 0 | 1 | 0 | 1 | 2 | 0 | 3 | 1 | 3 |
| 2 medium | 2 | 2 | 3 | 1 | 3 | 3 | 2 | 3 | 2 | 3 |
| 3 high, 4 finer | 3, 4 | 3, 4 | 3, 4 | 3, 4 | 3, 4 | 3, 4 | 3, 4 | 3, 4 | 3, 4 | 3, 4 |

No level changes how much fog there is, how well smoke hides or how much grass stands: nobody sees more than others because of it.

Other choices that games have in their menu, each with a switch of its own here:

| In other games | Here |
| --- | --- |
| anti-aliasing | `temporalAA`; or FSR: `amdFsr`, `thirdPartyFsr` |
| upscaling | `fsrMode` 0 to 3 |
| sharpness | `sharpness`; with FSR `fsrSharpness` |
| colour tone, contrast | `colourTone`, `realLightContrast` |
| eye adaptation | `exposure`, `localExposure` |
| bloom, glare of the sun | `bloom` (Faithful), `glare` with `glareStrength` (Realistic) |
| depth of field | `dof`; weapon in front of the eye while you aim: `sightBlur` |
| heat and shock waves | `heatHaze` with `heatHazeStrength`, `shockwave` with `shockwaveStrength` |
| cloud shadows, clouds | `cloudShade`, `skyDetail` |
| wind in plants | `wind` |
| memory for light maps | `lightMapDetail` 0 to 2 (counts from the next map) |
| night vision | `nightVision` 0 original, 1 green, 2 white |

Why these switches: on a GTX 1060 at 1080p (2026-12-25) `sunMap` with `thingShadows` took 10.9 ms of a frame of 27 to 30 ms, `volumetricFog` with `godRays` 6.2, `bounceLight` 5.6, `lampShadow` 3.7, `lampContact` 3.0 and `localMirror` 2.6 to 3.9. Some have become cheaper since. Measured on the same card on Wake Island (build 48465499, time of the graphics card, median of a run of 150 s): high 22.7 ms, medium 19.2, low 10.1. Off on top of medium: `volumetricFog` 2.3 ms less, the three mirrors 2.4, `bounceLight` 1.7, `sunMap` 1.2, `softShadows` no difference; one run each, and two equal runs differ by 1.1 ms. After these numbers medium got `volumetricFog` 0 too. Measured again (1513b2b8, 2027-01-01): high 21.1 ms, medium 17.1, low 9.7, and 46, 57 and 97 frames per second.

Those numbers are for `quality` 1 to 3. The single subjects and level 4 are not measured.

Order in the settings file: these lines stand last, in any order among themselves. A single switch below them counts on top of the level. The game reads the file again after each map, so a level typed in the console lasts until the next map; write it into the file to keep it.
With the sm6 zip and `steadyShaders 1` the full gain comes about a minute after a change, because the graphics card first gets new shader states in the background.

### Shader model 6

`openbf2_shaders_2026_realistic_sm6_client.zip` holds the same shader files as the sm5 zip. One line in `OpenBF2_Tier.fxh`, `// shader model 6`, asks the game for shader model 6. Written on 28 December 2026. Not built with the game and not seen in the game. In a test program 936 pairs of shaders drew the same pictures as with shader model 5, with made-up textures and values. That test ran the text through the Vulkan output of the compiler, so it does not test the Direct3D 12 code of a real driver.

- `openbf2.gfx.sm6` (1): 0 = the sm6 zip draws with shader model 5 too. It can be changed while the game runs: 0 counts after about five frames, 1 after about 60, and the first time when the new shaders are ready. The log says which kind the picture uses. Look there before you compare pictures. The compute shaders keep the kind that they started with.
- `openbf2.gfx.sm6FastMath` (1): the pixel shaders of the sm6 zip are compiled without the strict rules of IEEE, so the compiler and the driver may join and reorder sums. Measured on an RX 7900 XTX at 1440p on 2026-12-30 with `BF2_SHADER_FASTMATH=2`: Clean Sweep 226 to 240 FPS, Fushe Pass 242 to 262, Mashtuur City 288 to 309, Night Flight 152 to 170. The pictures are the same: clouds and tank tracks differ between two starts with the same setting too. 0 = strict. Put it in the settings file and start the game again: a change counts only for shaders that are made after it. The log says which kind it is. Shader model 5 is always strict, unless `BF2_SHADER_FASTMATH` says otherwise.
- `openbf2.gfx.steadyShaders` (0; the settings file of Realistic sets 1): the pixel shaders of the sm6 zip get the numbers that never change on a level written into them. 9 to 11 percent more FPS on three levels, same picture. See [Steady shaders](dx11-dx12-renderer.md#steady-shaders).
- Needs Direct3D 12, shader model 6.0 or higher from the card and Windows (the game uses 6.6 at most), and `dxcompiler.dll` and `dxil.dll` beside `BF2.exe`. Without them the game stays on shader model 5 and the log says why (`bf2sm6: stays on shader model 5: ...`). Direct3D 11, Faithful and 2005 always use shader model 5.
- Every pair of shaders is compiled for shader model 5 first, as before. That code gives the registers and the places of the constants. `Platform/Gfx11/fx/Sm6Twin.cpp` then makes the same pair for shader model 6 on a thread of low priority and refuses it when a register, a constant or a link between the two shaders differs. The result goes into the shader store.
- When the renderer changes over: [the renderer guide](dx11-dx12-renderer.md#shader-model-6-beside-shader-model-5).
- With `openbf2.gfx.enhanced.compute 1` the three compute shaders run with shader model 6 too. The one that sorts vehicles, soldiers and clouds into squares lets neighbouring threads join their numbers (wave operations). If the card takes no pipeline of that kind, the same shader runs with shader model 5. The log says `bf2sm6: compute shader ... runs with shader model 6`.
- This gives no new effect. The gain in speed is not measured yet and is probably small. It is the base for textures by number ("bindless").
- `openbf2.gfx.bindless 1` or `2` (0): the pixel shaders of the sm6 zip read their textures by number. All 792 pairs that the test compiles can do it. One that cannot keeps its registers and the log says `bf2sm6: textures keep their registers: ...`; the picture is the same. The renderer's part: [Textures by number and joined draws](dx11-dx12-renderer.md#textures-by-number-and-joined-draws-bindless). It saves work for the processor, not for the card. Not built, not seen in the game.
- Test without the game: `tools/gfx11/fxsm6.cpp` makes all pairs of an effect file and reports each fault. With `SM6_NUMBERS=1` in the environment the textures go by number.

Values typed in the console are not saved. Put them in the [client settings file](tutorial-client-settings-file.md). Ready files with all effects of 2026 realistic and of 2026 faithful are in [content/dx12-enhanced](content/dx12-enhanced/requirements.md).

### All switches and their values

The names go after `openbf2.gfx.enhanced.`. Default = the value without a settings file. The two other columns are the values in the [settings files](content/dx12-enhanced/requirements.md); `-` = the file does not name it, so the default counts. The 2005 zip needs no settings: every switch but `timing` counts as off there.

| Switch | Default | 2026 Realistic | 2026 Faithful |
| --- | --- | --- | --- |
| `amdFsr` | 0 | 0 | 0 |
| `barrelGlow` | 0 | 1 | 1 |
| `barrelSmoke` | 0 | 1 | 1 |
| `bloom` | 0 | 0 | 1 |
| `bounceDetail` | 2 | 0 | - |
| `bounceFine` | 0 | 1 | - |
| `bounceLight` | 0 | 1 | - |
| `bounceLightStrength` | 1 | 1 | - |
| `bounceSky` | 0 | 0 | - |
| `bounceDirections` | 0 | 1 | - |
| `bulletWake` | 0 | 0 | 0 |
| `bumpLight` | 0 | 1 | - |
| `clearAir` | 0 | 0 | - |
| `closeDetail` | 0 | 1 | 1 |
| `cloudShade` | 0 | 1 | 1 |
| `colourTone` | 1 | 1 | 1 |
| `crownShade` | 1 | 1 | - |
| `depthLift` | 0 | 1 | 1 |
| `dof` | 0 | 0 | - |
| `effectLights` | 0 | 1 | 1 |
| `exposure` | 0 | 1 | - |
| `exposureStrength` | 1 | 1 | - |
| `farRelief` | 0 | 1 | 1 |
| `farShade` | 0 | 1 | - |
| `fireSize` | 1 | 1 | 1 |
| `flameLight` | 0 | 1 | 1 |
| `flashFade` | 1 | 1 | 1 |
| `floatScene` | 0 | 1 | - |
| `fogDetail` | 2 | 0 | - |
| `fsrMode` | 1 | 1 | 1 |
| `fsrSharpness` | 0.5 | 0.5 | 0.5 |
| `fsrTextureDetail` | 0 | 0 | 0 |
| `glare` | 0 | 1 | - |
| `glareStrength` | 1 | 1 | - |
| `globalLight` | 1 | 1 | - |
| `godRays` | 0 | 1 | - |
| `grassBlend` | 0 | 1 | 1 |
| `grassShade` | 1 | 1 | 1 |
| `grassShape` | 0 | 1 | 1 |
| `grassTufts` | 0 | 1 | 1 |
| `groundHeat` | 0 | 0 | 0 |
| `groundRelief` | 0 | 0 | 1 |
| `groundShadows` | 0 | 1 | 1 |
| `groundTiling` | 0 | 1 | 1 |
| `handShade` | 0 | 1 | - |
| `heatHaze` | 0 | 1 | 1 |
| `heatHazeBarrel` | 0 | 1 | 1 |
| `heatHazeExhaust` | 0 | 1 | 1 |
| `heatHazeStrength` | 1.6 | 1.6 | 1.6 |
| `heatMirage` | 0 | 0 | 0 |
| `hillShade` | 0 | 1 | 1 |
| `lampContact` | 0 | 1 | 1 |
| `lampDirection` | 0 | 1 | 1 |
| `lampFog` | 0 | 1 | - |
| `lampSeen` | 0 | 1.3 | - |
| `lampShadow` | 0 | -1 | -1 |
| `lampShadowMoving` | 0 | -1 | -1 |
| `lampShadowQuick` | 0 | -1 | -1 |
| `lampShadowSize` | 256 | 256 | 256 |
| `lampShadowSoft` | 0 | 2 | 1 |
| `lampSilhouettes` | 0 | 0 | - |
| `lightFadeMeters` | 0 | 0 | - |
| `lightFalloff` | 0 | 1 | 1 |
| `lightLimit` | 1024 | 1024 | 1024 |
| `lightMapDetail` | 0 | 0 | 0 |
| `localExposure` | 0 | 1 | - |
| `localExposureIndoors` | 0 | 1 | - |
| `localMirror` | 0 | 1 | - |
| `lodFade` | 0 | 1 | 1 |
| `manyLights` | 0 | 1 | 1 |
| `mirror` | 0 | 1 | 1 |
| `mirrorDetail` | 2 | 0 | - |
| `modelNormals` | 0 | 1 | 1 |
| `moonLight` | 0 | 0.25 | - |
| `nightBounce` | 0 | 0.5 | - |
| `nightShaders` | 0 | 1 | 1 |
| `nightSky` | 1 | 1 | - |
| `backgroundLight` | 1 | 0 | - |
| `nightVision` | 0 | 1 | 0 |
| `objectLight` | 0 | 1 | - |
| `sharpness` | 0 | 0 | 0 |
| `tracedLamps` | 0 | 0 | - |
| `ownBodyShadow` | 0 | 0 | 0 |
| `ownHandShadow` | 0 | 0 | 0 |
| `parallax` | 0 | 1 | 1 |
| `parallaxShadow` | 0.8 | 0.8 | - |
| `parallaxStrength` | 1 | 1 | 1 |
| `postPolish` | 0 | 1 | 1 |
| `quality` | 3 | 3 | 3 |
| `qualityContactShade` | -1 | -1 | -1 |
| `qualityFog` | -1 | -1 | -1 |
| `qualityGlobalLight` | -1 | -1 | -1 |
| `qualityGround` | -1 | -1 | -1 |
| `qualityLampShadows` | -1 | -1 | -1 |
| `qualityReflections` | -1 | -1 | -1 |
| `qualityShadows` | -1 | -1 | -1 |
| `qualitySmoke` | -1 | -1 | -1 |
| `qualitySurfaces` | -1 | -1 | -1 |
| `qualityWater` | -1 | -1 | -1 |
| `radialFog` | 1 | 1 | 1 |
| `radialFogStrength` | 1 | 1 | 1 |
| `realFlash` | 0 | 1 | 1 |
| `realGloss` | 0 | 1 | - |
| `realLight` | 0 | 1 | - |
| `realLightContrast` | 1.5 | 1.5 | - |
| `realLightStrength` | 1 | 1 | - |
| `redDotGlass` | 0 | 0 | 0 |
| `rockRelief` | 0 | 1 | 1 |
| `roundEnds` | 0 | 1 | 1 |
| `scopeGlass` | 0 | 0 | 0 |
| `shadowOvergrowth` | 0 | 1 | 1 |
| `shockwave` | 0 | 1 | 1 |
| `shockwaveStrength` | 1.6 | 1.6 | 1.6 |
| `sightBlur` | 0 | 1 | 1 |
| `sixWaySmoke` | 0 | 0 | 0 |
| `skyDetail` | 0 | 1 | 1 |
| `skyDirection` | 0 | 1 | - |
| `skyMirror` | 0 | 1 | - |
| `skyShine` | 0 | 1 | - |
| `smokeAir` | 0 | 0 | - |
| `smokeBlown` | 1 | 1 | - |
| `smokeEffects` | 1 | 1 | 1 |
| `smokeLamps` | 1 | 1 | 1 |
| `smokeLight` | 1 | 1 | 1 |
| `smokeLightFast` | 0 | 2 | 0 |
| `smokeShade` | 0 | 2 | - |
| `smokeShape` | 0 | 0 | - |
| `softParticles` | 0 | 1 | 1 |
| `softShadows` | 0 | 1 | 1 |
| `softShadowsStrength` | 1 | 1 | - |
| `specularAA` | 0 | 1 | 1 |
| `ssao` | 0 | 1 | 1 |
| `steepColour` | 0 | 0 | 0 |
| `streetMirror` | 0 | 1 | - |
| `sunHaze` | 0 | 0 | - |
| `sunMap` | 0 | 1 | 1 |
| `compute` | 0 | 1 | - |
| `sunMapQuick` | 1 | - | - |
| `sunMapSize` | 4096 | 4096 | 4096 |
| `sunShadowDetail` | 2 | 2 | 2 |
| `surface` | 0 | 1 | 1 |
| `surfaceMetal` | 0 | 0 | - |
| `surfaceRoughness` | 0 | 0 | - |
| `temporalAA` | 0 | 1 | 1 |
| `temporalScale` | 1 | 1 | 1 |
| `thingShadows` | 0 | 1 | 1 |
| `thirdPartyFsr` | 0 | 0 | 0 |
| `timing` | 0 | 0 | - |
| `tracerLights` | 0 | 0 | 0 |
| `vanillaLightGlow` | 1 | 0 | 1 |
| `vanillaLightGlowReach` | 1 | 6 | 6 |
| `vehicleShade` | 0 | 1 | - |
| `volumetricFog` | 0 | 1 | 1 |
| `water` | 0 | 1 | 1 |
| `waterDepthColor` | 0 | 1 | 1 |
| `waterFoam` | 0 | 1 | 1 |
| `waterFresnel` | 0 | 1 | 1 |
| `waterGlitter` | 0 | 1 | 1 |
| `waterMirror` | 0 | 1 | 1 |
| `waterMirrorStrength` | 1 | 1 | - |
| `waterWake` | 0 | 1 | 1 |
| `weaponLights` | 0 | 0 | 0 |
| `wetGround` | 0 | 1 | 1 |
| `wheelDust` | 0 | 1 | - |
| `wind` | 0 | 1 | 1 |

The renderer has more switches under `openbf2.gfx.` and `openbf2.renderer.`, for speed and for heavy mods: [DX11 and DX12 renderer](dx11-dx12-renderer.md) and [picture-in-picture scope](../pip-scope.md).

## FSR 4.1: a file that you add yourself

FSR 3.1 is part of the game. FSR 4.1 exists only as a library of AMD, under a licence of its own, so it is not in this project and not in any download of it. Without it `openbf2.gfx.enhanced.amdFsr 1` draws with FSR 3.1, and the log says `FSR 4.1 cannot draw` with the reason.

1. You need the 64-bit game, DX12, and a card that AMD's library has FSR 4 for: Radeon RX 9000 or RX 7000. AMD's own table of speeds also names the RX 6000. On other cards, NVIDIA too, FSR 3.1 draws.
2. Open AMD's page of the [FidelityFX SDK v2.4.0](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/tree/v2.4.0/Kits/FidelityFX/signedbin) and download `amd_fidelityfx_upscaler_dx12.dll` (58 MB). No other file is needed.
3. Put it into the folder of the game program (`BF2.exe`).
4. Set `openbf2.gfx.enhanced.amdFsr 1`. After a moment the log says `FSR 4.1.2 of amd_fidelityfx_upscaler_dx12.dll draws`, or why FSR 3.1 draws.

`openbf2.gfx.enhanced.thirdPartyFsr 1` draws with FSR 3.1 also when the file is there: to compare the two while you play. AMD gives 3.1 ms per frame for a 4K screen on an RX 7900 XTX. FSR 3.1 is probably cheaper; not measured. The first eight frames of the library are not shown. The library is made for at most 4 frames that wait for the card: do not combine it with 4 frames in flight (2 is our normal).

FSR 4.1 has run in the game in full size: 166 frames per second against 208 without it (RX 7900 XTX, Mashtuur City). The smaller sizes are built, results not in yet. In the cloud, without an AMD card, the library ran with the FSR 3.1.6 that it also holds (`BF2_DX12_FSRLIBANY=1`, for tests only); its picture is the same as that of our own FSR 3.1.

## Where it is in the code

| Part | Files |
| --- | --- |
| Switches, quality levels and console names | `Platform/Gfx11/EnhancedSwitches.h`, `Platform/Gfx11/EnhancedQuality.h`, `RendDX9/RendererConsole.cpp` |
| Use of the changed shaders, own cache folder per zip | `Geom/EnhancedShaderRedirect.cpp`; calls in `RendDX9/ShaderManager.cpp`, `RendDX9/Ra/EffectManager.cpp`, `RendDX9/Ra/RaShader.cpp` |
| List of lights, light textures | `Geom/ManyLightsFeed.cpp`, `Platform/Gfx11/d9/D9LightList.cpp`, `Geom/EnhancedLightTiles.h`, `Geom/EnhancedTextures.cpp`; call in `RendDX9/BF2Render.cpp` |
| Explosions and fires | `Core/EnhancedFxEvents.h`, `Game/Objects/Fx/EffectBundle.cpp`, `Geom/EffectFlashLights.cpp`, `Geom/HeatHazeSources.cpp` |
| Passes over the scene | `RendDX9/PostProductionFrameWork.cpp` |
| Readable depth, contact shadow, bounce light, depth of field, warm haze, volumetric fog, picture for the water mirror | `RendDX9/EnhancedDepthEffects.cpp` |
| Wind in plants | `Geom/EnhancedTextures.cpp` (values), `Geom/EffectFlashLights.cpp` (explosions, helicopters), `Geom/StaticMesh.cpp` (shadow of a tree), `Geom/Overgrowth/OverGrowthCellRender.cpp` (distant trees), `Game/Main/BF2Render.cpp` (shared time) |
| Water | `Geom/WaterShader.cpp`, `Geom/EnhancedWaterDefines.cpp`, `Physics/Water*.cpp`, `Physics/PhysicsWind.cpp` |
| Height maps for walls and ground | `Geom/EnhancedHeightMaps.cpp`; calls in `Geom/StaticMeshMaterial.cpp`, `Geom/Terrain.cpp`, `Geom/QuadPatch.cpp`, `RendDX9/Ra/RaShader.cpp` |
| Tree shadow | `Geom/Overgrowth/OvergrowthShadowReceiver.cpp` |

| Sun and sky of each map, ray traced sun shadow map | `Geom/EnhancedRealLight.cpp` |

### One zip with the light files of a level

`mods/<mod>/Levels/<level>/client_dx12.zip` holds all light files of one level. The client mounts it at `Objects` when the level loads and drops it when the level ends. No line in a `.con` file is needed. Used on seven maps on 2026-12-26.

| In the zip | Says |
| --- | --- |
| `sunshade/<level>.sunground`, `sunshade/<level>.sunshade` | where the sun reaches the ground |
| `lightmaps-new/<level>.objmaps.csv`, `<level>_objlight-K.dds`, `<level>.objbreak` | light on walls, roofs and bridges |
| `bounce/<level>.bounce`, `.bounce2`, `.groundlight` | sky light and light that comes back from ground and walls |
| `mirrors/<level>.mirrors` | what metal, windows and water mirror |
| `heat/<level>.heat.txt` | how hot the level is and which ground shows a mirage, see below |
| `moon/<level>.moon.txt` | the moon of a night level: how much of it is lit, clouds, colour, strength, see below |

- Each file is optional, and so is the zip. The sections below say what the game does without a file.
- `tools/gfx11/enhanced-shaders/pack-level-light.py` makes the zip from finished files and from older zips: `python pack-level-light.py mashtuur_city <level folder> <folders, files or zips>`.
- The files of this zip win over the same files in an archive of the mod (`FileManager::searchFirst`). An older zip with light files in the mod folder still serves levels without a zip of their own.
- Never put these files into the original `client.zip`: servers compare that file. A server that compares contents (`archive.md5` in the level folder) also counts `client_dx12.zip`, as it counts the shader zip, and can refuse the player.
- When a house is moved or the sun of the level changes, all files must be made again. Files from different calculations do not fit together.

### Heat of a level

`heat/<level>.heat.txt` in `client_dx12.zip` of the level is a text file for `groundHeat` and `heatMirage`. For example `heat/gulf_of_oman.heat.txt`:

```
# How hot the map is, degrees Celsius
temperature 42
# Ground that shows a mirage: materials of the game by name or number
materials sand/asphalt
```

- `temperature` takes the place of the clouds: 5 degrees and less = no hot air, 20 = half, 35 = full, 44 and more = 1.3 times. The height of the sun counts too, and a night map has none.
- `materials` uses the material map of the level (one value per 4 m). It is the ground itself: a road that lies on sand counts as sand, and things (houses, containers, vehicles) have no part in it. The renderer log tells once per level which materials the ground has and how much of each, and names that the game does not know.
- Each line is optional, and so is the file. Without `temperature` the sun and the clouds of the level decide. Without `materials` all flat ground can show a mirage.
- The file only says how the level is. The player turns the effects on with `groundHeat` and `heatMirage`.
- To find good values, try them in the console with `mapTemperature` and `mapMirageMaterials` while the level runs, then write them into the file. The file is read again at each level load.
- `pack-level-light.py` puts the file into the zip with the light files.

### Moon of a level

`moon/<level>.moon.txt` in `client_dx12.zip` of a night level is a text file for `moonLight` (`Geom/EnhancedMoon.cpp`). The three night levels of the original game need none, their values are in the program. For example `moon/leviathan.moon.txt`, with the values that the program has:

```
# How much of the disc is lit, per cent. 100 = full moon, 50 = half moon
lit 67
# How much of its light the clouds hold back, per cent
clouds 27
# Colour. Only the share between the three numbers counts
colour 0.998/0.999/1.013
# Times the calculated light
strength 1
```

- Each line is optional, and so is the file. A night level that the program does not know and that has no file gets a full moon in a clear sky. The height comes from the sun of the level (`Lightmanager.sunDirection`), so put that where the moon is in the picture of the sky.
- `strength` counts light, and the picture shows its 2.2th root: `strength 4.6` looks twice as bright.
- The file is read at each level load. The renderer log then tells the values and the light in lux.

### Extra maps beside a texture

All pictures of an object can lie in one folder, with the names of the original textures. Example: `objects/staticobjects/_texturemaps/my_wall_deb.dds` is the normal map of a wall.

| File, in the same folder | What it is | Used by |
| --- | --- | --- |
| `my_wall_deb_h.dds` | height map: DXT5, height in the alpha channel, white = high, green = share of open sky, all mip levels | `parallax` |
| `my_wall_deb_h.csv` | one line of text: `<height / width of one tile>`, and if wanted `,<height / height of one tile>` for a texture that is not square. Example: `0.015` = 1.5 cm on a wall where the texture is 1 m wide. At most 0.25 | `parallax` |
| `my_wall_de_rm.dds` | roughness and metal: red = roughness (0.05 to 1), green = metal (0 or 1), blue = 1 when the gloss picture is in the roughness already. Named after the detail texture of a house, or after the colour texture (`..._c.dds`) of a vehicle or weapon | `surface` |

- The height map is named after the normal map. The ground and the roads have none: there it is named after the detail map of the ground, or the picture of the road.
- Put the files into a client zip of your mod that is mounted at `Objects` (or `Common`), for example `Objects_dx12_client.zip`, with the same paths as in `Objects_client.zip`. Your own `Objects_client.zip` works as well. Leave the original zips of the game as they are: servers can compare them.
- The older places still work: one line for each texture in `heightmaps.csv` and `surface.csv`, and maps in `objects/surface/<name>_rm.dds`. A file beside the texture wins.
- This is parallax: the surface looks deep, the mesh stays as it is. There is no tessellation in the renderer.
- The height maps are loaded by the renderer itself (`Geom/HeightMaps.cpp`, [renderer page](dx11-dx12-renderer.md#height-maps-beside-the-textures)); `parallax 1` turns that on.
- `<normal map>_h.csv` and `_rm.dds` beside the texture are new (2026-12-26): built, not run yet.

### Sun shadow map of a level

`volumetricFog` with 2026 realistic reads `objects/sunshade/<level>.sunshade` or `common/sunshade/<level>.sunshade` from a mounted archive. It holds the shade of hills, houses and trees, ray traced beforehand.
With the switch `farShade`, plants and things without a light map read the same file beyond the reach of the sun map (230 to 280 m).
Without this file the fog uses the shadow map of the level as before. All numbers are little endian:

| Bytes | Content |
| --- | --- |
| 0 to 7 | `SUNSHD01` |
| 8 to 15 | two int32: texels in x and in z |
| 16 to 31 | four float: lowest x and lowest z (corner of the first texel), metres per texel, lowest height |
| 32 to 47 | four float: range of the heights, direction to the sun (x, y, z) |
| 48 to 63 | four float: share of the sun that passes a leaf, three not used |
| from 64 | two uint16 per texel, x first, the row with the lowest z first: share of the sun on the ground, height where the shade ends |

A file is refused, with a line in the log, when its size is wrong or its sun stands more than 6 degrees from the sun of the level.

### Ground shadow map of a level

`groundShadows` with 2026 realistic reads `objects/sunshade/<level>.sunground` or `common/sunshade/<level>.sunground` from a mounted archive. `tools/gfx11/enhanced-shaders/pack-ground-shadow.py` makes it
from the sun shadow maps above. All numbers are little endian:

| Bytes | Content |
| --- | --- |
| 0 to 7 | `SUNGRD01` |
| 8 to 15 | two int32: texels in x and in z, 64 to 16384 |
| 16 to 27 | three float: lowest x and lowest z (corner of the first texel), metres per texel (0.025 to 64) |
| 28 to 39 | three float: direction to the sun (x, y, z), at most 6 degrees from the sun of the level |
| 40 to 47 | not used |
| from 48 | one byte per texel, x first, the row with the lowest z first: share of the sun that reaches the ground, 255 = all, mean over the texel, without the slope of the ground |

Memory on the graphics card for a level of 2 km: 22 MB with texels of 0.5 m, 89 MB with 0.25 m, 358 MB with 0.125 m. The ground tiles of a `.objbreak` file count in texels of this map, so make both with the same texel.

### New light maps of the objects of a level

`objectLight` with 2026 realistic reads `objects/lightmaps-new/<level>.objmaps.csv` and the pages `objects/lightmaps-new/<level>_objlight-K.dds` from a mounted archive. A new page takes the place of
the original page: same texture slot, no more constants. An archive that is mounted at `Objects` must have the names without `objects/`: `lightmaps-new/<level>.objmaps.csv`.

| File | Content |
| --- | --- |
| `.objmaps.csv` | one line for each light map of the original level. The heading names the columns; needed are `mesh`, `key` (LOD + 10 * geometry, 10 and up = destroyed), `x`, `y`, `z` (place in the world, metres), `new_page` (0 to 15), `new_u`, `new_v`, `new_width`, `new_height` (parts of the page). `bounce_scale` may be there too: the light that a full blue stands for, the same number in every line, 1 = sun and sky on open level ground. `lamps_traced` may be there on a night level: 1 in every line = the red of the pages was traced with the cones of `Geom/EnhancedNightLamps.inl`, so the shader does not apply them again (switch `tracedLamps`). Without the column the red counts as that of the original light maps. `sky_root` may be there: 1 in every line = green holds the root of the light of the sky, for dark rooms (2026-12-29; builds before that show such pages too bright) |
| `_objlight-K.dds` | page K, BC3 (DXT5) or BC7 (DXGI format 98, DX10 header) with mip levels, all pages of a level in one format. No dot before `objlight`: the texture loader takes a second dot for an extension and does not find the file. Alpha = part of the sun disc that is seen, green = light of the sky, 1 = open level ground (the angle to the wall counts already; its root with `sky_root`), red = lamps as in the original light map, blue = root of (light that comes back from ground and walls / `bounce_scale`), brightness only. Every place needs a rim of repeated texels. On a night level (written 2026-12-29, no such page exists yet): alpha = part of the moon that is seen, green = light of the sky as by day, red = lamps as in the original light map, blue = root of (light of the lamps that comes back / `bounce_scale`), in the units of the `.bounce` file of that level |
| `_objlightold-K.dds` | not needed, only with `lamps_traced`: page K once more, same size, format, mip levels, places, alpha, green and blue, but with the red of the original light map. All pages or none. With them `tracedLamps` works live, for the price of the memory of a second set. Tiles of a `.objbreak` file go into the set that is shown |
| `.objbreak` | not needed. The light round things that can be destroyed, without the thing, in tiles of 64 x 64 texels: `OBJBRK02` (tiles of pages in BC3) or `OBJBRK03` (in BC7, for pages in BC7; the same layout and sizes), int32 objects; for each object int32 number (column `object` of the table, with `breaks` = 1) and int32 tiles; for each tile int32 kind, page, x, y in texels, and its bytes. Kind 0 = a page, BC3 with 5 mip levels, 5456 bytes. Kind 2 = the ground shadows (`.sunground`), 4096 bytes |

When a bridge or a fence with a wreck of its own is destroyed, its tiles go into the textures, 48 tiles per picture, and the old ones come back when it is repaired. Where two things are destroyed, the
brighter light counts. A thing without a wreck, which the game only hides, leaves its shade behind. The bounce light and `.sunshade` do not change.

Water (`objects/water/`) and the maps of the expansion keep their original light maps, also when the table names them: their shaders read the original channels. When a page or a column is missing, the level keeps all of its original light maps, and the
renderer log says why.

### Bounce light of a level

`realLight` with 2026 realistic reads `objects/bounce/<level>.bounce` or `common/bounce/<level>.bounce` from a mounted archive. It says for a grid of places how much sky they see and how much light
comes back from ground and walls. Ground, roads, houses, vehicles, soldiers and grass use it in place of the light of the sky. Without this file they use the light maps of the level as before.
A second file beside it, `<level>.groundlight`, is optional: the light on the ground itself every 0.5 m, for the ground, the roads and the grass. Without it they use the points of the first file, which are 2 m
apart, and some light leaks in under bridges and in sheds. It must be made for the same grid.

A third file, `<level>.bounce2`, is optional too (`bounceFine 1`): points every 0.5 to 1 m near houses. The mark is `BOUNCE02`. Since 2026-12-26 it also says beside which points the wall of a dark room stands, with much brighter light behind it. The shader stays on its own side of such a wall, so the corners of the room are no longer lit from outside. A file from before that has 0 in these bytes: it works as before, with the bright corners.
The numbers of the walls are described in `tools/gfx11/enhanced-shaders/OpenBF2_BounceFine.hlsli`.

The head of `.bounce` and `.bounce2` has nine floats from byte 64: the direction to the sun, the colour of the sun and the colour of the sky. A file of a night level has no sun. From version 4 on it has the direction 0/0/0 and, in place of the colour of the sun (byte 76), the `singlePointColor` that it was calculated with, best the Low one of `sky.con`. Then the bounced light follows the lamps of the game. A night level refuses a file with another direction ("made with a sun, but this is a night level" in the renderer log): v3 was calculated with a day sun by mistake. A day level refuses a file with the direction 0/0/0.

Known fault of v1 and v2 files: on roofs higher than about 30 m the top points of the grid can lie inside the house, and the roof, or what stands on it, is black.

**Version 3 (2026-12-26)** has the same format and size as version 2; the mark stays `BOUNCE02`, so no switch or new shader is needed. The points inside high houses are moved over the roof, and the stored numbers are fitted to traced light through the reading rule of the shader (0.5 m from the surface, with the walls, `bounceSky 1`). Mean difference to traced light, at places that were not used for the fit:

| Sharqi Peninsula, both with `bounceSky 1` | v2 | v3 |
| --- | --- | --- |
| all walls, floors and things | 9.3 % | 7.5 % |
| dark rooms | 52 % | 29 % |
| roofs over 20 m | 41 % | 5 % |
| in the air (soldiers, vehicles) | 6.1 % | 6.0 % |

With `bounceSky 0`, v3 has 8.1 % on all walls, floors and things, and 30 % in dark rooms. On Daqing Oilfields, where only the walls and the fit were tried, dark rooms went from 41 to 29 %. These numbers are calculated: no v3 file has been seen in the game, and frames per second were not measured. [How the light is calculated](tutorial-dx12-enhanced.md#how-the-bounced-light-is-calculated).

**`<level>.bounce3` (2026-12-28)** is a file of its own, with the mark `BOUNCE03` (switch `bounceDirections`). Heads, coarse points, ground and table of the blocks are as in `BOUNCE02`. A block has five rows of pictures in place of three: row 3 (r g b) and row 4 (r g) hold q0 to q4, value = (byte - 128) / 127 * 1.25, the other bytes are 0. The light that comes back to a surface with the normal n (y = up) is the colour of row 1 times max(0, 1 + 2 dot(way, n) + q0 k x y + q1 k y z + q2 k x z + q3 k/2 (x x - z z) + q4 (3 y y - 1) / 2), k = root of 3. Byte 128 = nothing; points beside a place without a block must have it. The picture may be 16384 wide (a power of two) and 8192 high at most. Files so far: Mashtuur City and Fushe Pass. Calculated for Mashtuur City against traced light, not seen in the game: all surfaces 7.3 to 5.7 %, dark rooms 29 to 21 %. Most of this comes from a new fit and more marked walls, not from the five numbers alone. In the game a wall with a new light map takes only the colour from this file, so its brightness does not change.

Parts of `<level>.bounce`. All numbers are little endian:

| Part | Type | Content |
| --- | --- | --- |
| mark | 8 bytes | `BOUNCE01` |
| size | 3 int32 | points in x, points in z, layers |
| place | 6 float | lowest x, lowest z, metres between points, height of the first layer, stretch, growth. Layer k lies first + stretch * (exp(growth * k) - 1) over the ground |
| scale | 3 float | largest light that comes back (red, green, blue) |
| ground | 2 float | lowest height, metres per step |
| light | 9 float | direction to the sun, colour of the sun, colour of the sky |
| heights | uint16 for each point in x and z | height of the ground |
| sky | 4 bytes for each point | direction / 2 + 0.5, square root of twice the share of the sky |
| light that comes back | 4 bytes for each point | square root of colour / largest, y of its direction / 2 + 0.5 |
| direction | 2 bytes for each point | x and z of that direction / 2 + 0.5 |
| walls | 1 byte for each point | bits 0 to 5: a wall towards -x +x -z +z -up +up; bit 6: the point is inside a wall |
### Mirror pictures of a level

`localMirror` reads `objects/mirrors/<level>.mirrors` or `common/mirrors/<level>.mirrors` from a mounted archive. It holds what about a hundred places of the level see round them, worked out beforehand from
the still things of the level, and a list that says which places serve each 8 m of ground. All numbers are little endian:

| Part | Type | Content |
| --- | --- | --- |
| mark | 8 bytes | `MIRROR01` |
| texture | 2 int32 | width and height in texels |
| list | 2 int32 | cells in x and z |
| pictures | 6 int32 | size of the sharp picture, levels (5), width and height of the block of one place, blocks side by side, number of places |
| place | 4 float | lowest x, lowest z, metres of a cell, height that counts as 0 |
| light | 9 float | direction to the sun, colour of the sun, colour of the sky |
| texels | 4 half floats each, row after row | first the list: one row for each cell in z, 4 texels for each cell in x, the best place first: x and z from the middle of the cell with the height between them, number of the picture (below 0 = none). Then the blocks |

A block has the sharp picture on the left and four blurred ones on the right, each half as wide as the one before, on top of each other. All have a rim of one texel that repeats the other side of the fold.
A picture is an octahedron laid flat with up in the middle (`obf2MirrorOct` in `OpenBF2_LocalMirror.hlsli`). Red, green, blue = light, 1 = a white surface on open level ground in the sun, without the disc
of the sun. Alpha = distance in metres, 1000 = sky. In level k the light is
blurred with the GGX lobe of roughness 0.1 + 0.225 * k. The distance is not blurred like that, it is the mean of 1 / distance over the texel: the shader asks it where the walls are.

When the program loads the file it adds one row for each cell in z below the blocks (so the height and the cells in z together may be 16384 at most). A texel there belongs to one cell and has one value for each of its
four pictures: which of the eight cells round it, and itself, have the same picture in their lists (bit 4 + x + 3 z, 0 = no picture). Near the border of a cell the shader needs this for each pixel.

x comes first, then z, then the layer.

The game thread writes plain data only. All Direct3D calls are made on the thread that draws.

### The lens of a picture in picture scope

A picture in picture scope draws the world a second time, in its own small picture. It comes after the world of the main view and before the weapon in your hands ([renderer side](../pip-scope.md), switch `openbf2.renderer.pipScope 1`). The effects take part in it (built 2026-12-26, no result from the game yet):

| In the lens | Effects |
|---|---|
| drawn, with textures of its own | bounce light or contact shadow, sun haze, volumetric fog, soft smoke, the picture that water mirrors, bullet trails, desert heat, hot air, shock waves, glowing and smoking barrels of others |
| the pictures of the main view | sun, lamp and object shadows, all light files, what windows and roads mirror |
| a light list of its own | `manyLights`: the lamps of the main view, sorted anew for the lens |
| left out | everything of the weapon in your hands, `dof`, `temporalAA` and FSR, `sightBlur`, `redDotGlass`, `scopeGlass`, `grassBlend`, `lodFade` |
| once, on the finished picture with the lens in it | `exposure`, `glare`, `bloom`, colour and sharpening |

`enhancedLensBegin` and `enhancedLensEnd` in `RendDX9/EnhancedDepthEffects.h` go round the second view (`Renderer::renderPipScope`). Between them the same passes work for the lens, so the renderer calls them in the same order as for the main view. `enhancedLensDisc` tells where the lens lies on the screen: `temporalAA` and FSR use no older frames there, because the depth under it belongs to the world behind it. `Geom/EnhancedLens.h` tells each thread if it works for the lens. The textures of the lens go 10 seconds after the last one was shown. With `openbf2.renderer.pipScopeMainInterval` above 1, hot air, bullet trails, shock waves and barrel smoke outside the lens show only in the frames that draw the world.

## What was tested

### 2026-12-26, seven maps, `5b44b178`

One PC (Ryzen 9 7900X, Radeon RX 7900 XTX), 2560x1440, Direct3D 12 with the speed set, clean mods with only the zip, its settings file and the light files. A fixed camera, two places for each map, no bots. No crash. Mean frames per second:

| Map | 2005 | 2026 Faithful | 2026 Realistic |
| --- | --- | --- | --- |
| Mashtuur City | 1132 | 323 | 273 |
| Operation Clean Sweep | 1671 | 276 | 243 |
| Songhua Stalemate | 1738 | 284 | 253 |
| Daqing Oilfields | 1754 | 325 | 259 |
| FuShe Pass | 1920 | 313 | 283 |
| Strike at Karkand | 1727 | 322 | 261 |
| Sharqi Peninsula | 1981 | 328 | 305 |

Smoke and fire were in the picture at four places of Mashtuur City. Seen fault: smoke in Realistic has round dark and light spots (`smokeShape 1`; the settings file has 0 now). Two pictures taken again with 0 have no spots; the cloud is even, with little shape. The light files of Realistic came from `client_dx12.zip` of each level, with walls in `.bounce2`. No picture shows a corner of a dark room, so that repair is not judged. Nothing moved in this round, so it says nothing about smears or the flames of jets.

### 2026-12-25 and 2026-12-26, twelve maps and Mashtuur City

One PC (Ryzen 9 7900X, Radeon RX 7900 XTX), Direct3D 12 with the speed set, a fixed camera, one run each. No crash.

| Commit, place | Result |
| --- | --- |
| `2aadb600`, twelve maps, 69 places, 2560x1440 | mean frames per second: original shaders 1660, 2026 Faithful 310, 2026 Realistic 165 |
| `dff4649b`, Mashtuur City, 3840x2160, 2026 Realistic | street 107, garage 132, shade beside a vehicle 95, open place 112 (Faithful 168) |
| `dff4649b`, the same, one smoke grenade in the picture | 59, from inside the smoke 33. The cheaper smoke (`smokeLightFast 2`) came after this commit |
| `dff4649b`, Mashtuur City, GTX 1060, 1920x1080, Realistic, street | 41.7 without the light files, 32.5 with them |

The time of the graphics card for each effect (2560x1440, `bounceLight` 0.77 ms, `volumetricFog` 0.46, `temporalAA` 0.41, `exposure` 0.23, `sunMap` 0.19 to 0.27, `localMirror` 0.14) says where time can be saved. Savings do not add up.


### 2026-12-23, four maps

One PC, Direct3D 12, 2560x1440, tier 2026, a fixed camera at several places for each map, one start for each row. The light level is the average of the picture without the map and the bars (0 to 255).

| Map and switches | Result |
| --- | --- |
| Songhua Stalemate, the look and `volumetricFog` | no crash, 154 to 238 frames per second. Light level: Direct3D 9 137, 168, 154; the look alone 139, 168, 155; with the fog pass 143, 176, 166 (too bright) |
| Fushe Pass, the look | no crash. Light level: Direct3D 9 123, 106, 119; tier 2026 124, 107, 115 |
| Mashtuur City, the look | no crash. Light level: Direct3D 9 114, 129; tier 2026 112, 128. In a dark barn: 68 and 63 (too dark) |
| Dragon Valley with bots, the look and `wind` | no crash, 111 and 109 frames per second (without `wind` 120 and 111). The light level is the same in every picture. The movement is much too weak: a tree trunk 20 m away moves less than one pixel |
| Dragon Valley with bots, the look, `wind` and a test explosion every 2 seconds | no crash, 104 frames per second. Up to half of the grass near an explosion is at the top of the scale for a moment |
| Fushe Pass, the look and `wind` | no crash, 179 to 244 frames per second. The light level is the same as without `wind` |
| Mashtuur City, the look and `surface` with `surfaceRoughness 0.35` for every material | no crash, 185 to 279 frames per second. Light level 112, 128, dark barn 63: the same as without it (at most 1 step) |
| Songhua Stalemate, Fushe Pass and Mashtuur City, tier 2005 | no crash. The light level is at most 2 steps from Direct3D 9 at every place that was measured |

### 2026-12-22, Dragon Valley

One PC, Direct3D 12, 1920x1080, the map Dragon Valley with bots, driver sharpening on. `BF2.exe` and `RendDX9.dll` were built from the working branch, the server came from the base.
"The look" below means these switches together: manyLights, lightFalloff, effectLights, mirror, ssao, softParticles, shockwave, heatHaze, bloom, postPolish, shadowOvergrowth, water, waterFresnel, waterGlitter.

| What | Result |
| --- | --- |
| Build of `BF2.exe` and `RendDX9.dll`, 64 bit, optimized | no errors |
| All shaders of all tiers outside the game | all compile. Tier 2005 gives the same instructions as the original (houses, vehicles, soldiers: a sample of the variants) |
| Tier 2005, tier 2026 with the look, Direct3D 9 as the reference | run at three places. All 16 changed shaders that the map can use were in use |
| Light level (0 to 255) at the houses | Direct3D 9 141, tier 2005 140, tier 2026 137 |
| Light level at the vehicles | Direct3D 9 105, tier 2005 103, tier 2026 103 |
| Frames per second at the houses | tier 2005 193, tier 2026 with the look 150, all switches with a test explosion every 2 seconds 112 |
| All switches on | runs, no crash |
| Smoke of a grenade, visible part of a wall behind it after 6 s | tier 2005 17 %, tier 2026 13 %. One puff each, so only a hint |

One crash was found in this round and fixed: the format of the readable depth buffer had no entry in the size table, and the client stopped at the first join. No crash in the runs after it.

Judged better than the original: ground near the camera, relief of brick walls close up, smoke at the ground, bands in the sky. Hardly any difference: leaves, roofs, vehicles, steep slopes.

Not tested in this round: other maps, tiers 2010 to 2020 in the game, expansion maps, Direct3D 11, a long game, MSAA. Cloud shadows, warm haze and depth of field ran in the crash test only; nobody has judged the picture.

## Known faults and limits

- Seen on Fushe Pass on 2026-12-23 with `realLight 1`, `exposure 1` and `skyDirection 1`; fixed: pink ground and concrete, brown shade sides of houses, corrugated iron with half the
  relief of the original, sunny ground nearly white. The ground and the roads take over the green of a level whose original light is green (first all things did, and walls and trees on Fushe Pass were 10 % too green); the shade side of a wall gets light of the sky from the ground before it; bumps
  are never much weaker than in the original game; and `exposure` measures the brighter part of the picture (from the 40th to the 95th percent), not all of it.
- Seen on Songhua Stalemate on 2026-12-23, fixed: fog towards the sun was grey and had lost its blue. `exposure` closes the eye less now, `localExposure` only takes back what the eye
  has opened, and the warm tone of `postPolish` leaves bright things alone that are bluish (sky, fog).
- Seen on Operation Clean Sweep and Daqing Oilfields on 2026-12-23, fixed: from inside a hangar the runway was four times as bright as from outside, and beside a tank on a grey day the picture
  was bright and flat. The eye opened to the most in both places. Now it opens a little for dark ground outside, far only inside houses, and `localExposure` takes most of that back from sunny places.
- Fixed after the runs of 2026-12-23: brightness of `volumetricFog`, blurred hills at 50 to 150 m, white leaves towards the sun, dark corners, dark patches on the ground, weak `wind`, light of explosions on grass.
- Fixed: crossings and road pieces are houses to the game (`objects/roads/`), not part of the road of the map. They had the original shader, so they did not follow `realLight`,
  cloud shadows and `manyLights`, and stood out against the road beside them. They now have the same light as the ground.
- The first start with a tier prepares about 1350 shaders in the loading screen. This took three to four minutes. Later starts take about one minute to the first picture. The same happens again after a change of a water switch.
- `BF2.exe` and `RendDX9.dll` must come from the same commit. A mix can crash.
- The first explosion after start-up compiles a shader. The picture can stop for a moment.
- The three night maps of the expansion (Devil's Perch, Leviathan, Night Flight) use the shaders of the day with `nightShaders 1`, see [Night levels](#night-levels). With 0 they use the shaders of the expansion: only the flash lights of `effectLights`, the look of walls and the ground, and no new light; leaves, vehicles and soldiers stay original there. The five day maps (Ghost Town, Iron Gator, Mass Destruction, Surge, Warlord) use the shaders of the original game, so they get everything, with light values of their own. Not tested yet.
- Turning an effect switch off and on again while a fire burns can leave its light for up to 10 minutes.
- Mount one tier zip at a time. Two give a mix.
- The macOS and Linux clients, and the option `BF2_GFX_SEAM=ON`, do not build from this branch.

## Night levels

One set of shaders for day and night (`openbf2.gfx.enhanced.nightShaders`, `OpenBF2_Night.hlsli`, `Geom/EnhancedNight.cpp`). Seen in the game on Leviathan on 27 December 2026 (2026 realistic).

The original game has a second set of shaders for a level with `<isnightmap> 1`. Their light differs from that of a day in four things, and the shaders of the day now know them:

| What | Day | Night |
| --- | --- | --- |
| Red of the light map | lamps on walls | lamps on walls, twice as strong; lamps on the ground, roads and grass too |
| Green of the light map | the sun | where the shadow of the moon counts. It takes light from the sky, blue |
| Distance | nothing | what no lamp lights gets darker with the distance (`renderer.ambientIlluminationRange`; night vision changes it). The ground loses it after about half of the range, as `1 - power * w - w^3`; walls, vehicles, soldiers and plants as `1 - w^3` (w = distance / range), because the original game gives the last number of the setting to the terrain alone |
| Sun | the colour of the sun | black |

The shaders of a day are compiled without the code of the night (`OBF2_DAY_LEVEL`, since 2026-12-29, not built yet). The text is the same; only the number that says "night" is a fixed 0. The picture of a day stays the same, and a night level gets the same shaders as before.

- The largest wall shader has 13 % fewer instructions by day and needs 63 temporary registers in place of 70 (counted in the shader model 5 form). What that gives in FPS is not measured.
- When the next level is of the other kind (day after night, or night after day), all shaders are loaded again at the start of that level, as the original game does for its night shaders. The log says `[enhanced shaders] the shaders are loaded again, with the code of the night` or `without`.
- The first night level after a new shader zip compiles its own shaders, also when a day level was played before. A shader pack needs one day map and one night map for that reason.
- In a shader, ask `OBF2_IsNight()`, `OBF2_NIGHT_ON` or `OBF2_NIGHT_NUMBER(i)`, never `OBF2Night[0].x`: only then the code of the night drops out.

- Soldiers and vehicles get their light from all lamps near them, not from the nearest three only. Walls stop this light, for each pixel, from the pictures of `lampShadow`. The original casts one ray from each lamp to the middle of the object and drops the lamp for the whole object when a wall is in the way (`LightManager::gatherLights`), so a soldier blinks when a corner crosses that ray. A lamp without its picture yet lights through walls. Many lamps hang there twice; both copies use one picture (`firstOfPair` in `Geom/ManyLightsFeed.cpp`).
- Soldiers and vehicles take the light of a lamp away from the ground and the walls behind them (`lampShadow`, `lampShadowMoving`). The light map keeps the lamp itself.
- Round things have a round shade under a lamp, with the bumps of their normal map (`OpenBF2_NightSide.hlsli`). By day the light list has flashes for the most part, and there the flat side of each triangle is enough. A flag shows 40 % of the light on its other side. Only things that stand still throw a shadow on a flag: it moves too, and when the wind turned it to the lamp it lay in its own shadow and was black.
- The lit air (2026 realistic, `lampFog`) takes one light of each pair of lamps, and asks for no shadow: the edges of a lamp's shadow picture stood in the dark sky as arcs and cones. Instead the light lies close round the lamp, as real light does, so little of it passes a wall and the air far from a lamp stays dark (`obf2NightLampAlong`, `OBF2_NIGHT_LAMP_AIR`).
- Lit air on things that are drawn late: smoke, decals, debris, and trees that fade in are drawn after the lit air of the picture, so they get it themselves (`OpenBF2_LateLamps.hlsli`). Without it they were black shapes in the glow.
- Grass, stones and rubbish read the lamps in the light map, as in the original (`OBF2_NightGrass`).
- Strength of the lamps: as the original shaders (`kLampsOnWalls`, `kLampsOnGround` in `Geom/EnhancedNight.cpp`). The light maps have the light of the lamps already, so the list of lights must know them as lamps of the level (`enhancedIsNightLamp`). If it does not, they light walls and ground twice and the air gets dark cones and arcs: floors 1.6 times as bright as DX9 are the sign of it.
- A road gets twice the lamp light of the ground beside it, as in the original (`RoadCompiled.fx` of the expansion, `enhancedNightRoad`).
- Leaves let light through, so lamps light a crown weaker and more evenly than a wall (`OBF2_LEAF_NIGHT` in `OpenBF2_PlantLight.hlsli`, measured against traced pictures). The original has no lamp light on plants at all.
- Water is never in the shade at night: its light map holds the sun, and there is none. It mirrors the sky and shows as much sky in its depth as the original (0.4).
- The darkness with distance is calculated at the corners of a wall, as in the original, and not in every pixel. A long wall keeps some light far away, and nobody hides better in front of it.
- The log has a line `night light` when the light of the level changes between its low and its high setting: lamps, sky on walls, sky on ground.
- `realLight`, `exposure`, `hillShade`, `cloudShade`, the mirrors of the level (`localMirror`) and the files of the sun (`.sunground`, `.sunshade`, light maps of `objectLight`) do nothing at night: these need a sun.
- A mod that mounts `mods/xpack/Shaders_client.zip` by its path (in `ClientArchives.con`) works too: with a 2026 zip the client drops that archive when a level gets the shaders of the day, because they do not compile together with it.
- The shaders take 0 to 4 % more instructions on a day level, and the picture of a day does not change.

The housings of the lamps (switch `lampDirection`, both zips of 2026). The original has only points that shine all round, also up through their own housing, and the light maps were made with them.

- `Geom/EnhancedNightLamps.inl` has 698 of the 837 lamps of the three levels: the way each one lights, the half angle of its full light and the half angle where it ends. `tools/gfx11/enhanced-shaders/gen-night-lamps.py` makes it. The mesh that a lamp hangs in and how it is turned are read from the level; the angles for each kind of mesh are chosen from its shape [CHOSEN]: street lamp 70 and 100 degrees, lantern 110 and 130, bulb with a shade 60 and 80, flood light 60 and 100 along its glass (it is flat and open, so the wall or door under it keeps about half of its light), bare bulb 140 and 165. A lamp on a wall or under a ceiling lights where rays from it get out. The other lamps shine all round.
- Soldiers, vehicles, plants, smoke and the lit air take the cone itself (`OBF2_NightCone`). So the crown of a palm over a street lamp is dark again: with light all round it was brighter than in DX9.
- Walls, ground and roads: the red of the light map is multiplied with (light of the lamps in their cones) / (light of the same lamps all round), for each pixel. The strength and the shadows of the light map stay. Where the list knows no lamp, the red stays as it is (`OBF2_NightMoving`).
- 317 of the 837 lamps are second copies for soldiers and vehicles, up to 2 m from the lamp they belong to. They do not light the air and do not count for the walls. They are known by the flag of `ObjectTemplate.castsDynamicShadow` in `getFlags()`: `getCastsDynamicShadow()` of a light is always false, because the console line of the same name for all templates comes first.
- The v3 files for `nightBounce` were calculated with lamps that shine all round, and with a day sun by mistake, so their light is too strong and too warm. The game does not use them any more. Version 4 (ordered 2026-12-28, being calculated) uses the cones of this list.

Lamps in the fog:

- `lampSeen`: in real fog a lamp is seen farther than the wall beside it. The glow gets the fog of a place nearer by, and a lamp that stands in the glass of its mesh (167 of them: 0.25 m from the middle of a street lamp, 0.15 m of smaller ones, at most) also shows as a point of light, at least a pixel wide, with the cone of its housing. Walls hide it. Lamps on a mast of flood lights have the glow only: the level has one lamp for all heads, up to 4 m under them. A cloud of smoke right behind a lamp covers its point.
- `lampSilhouettes`: what stands before a glow is a dark shape. With 0 a thing up to 9 m wide that the fog hides gets the glow of the background, so it stays hidden (`lampEnd` in `openbf2_fogvolume.fx`). A shed of that size in thick fog lets the glow through as well.

Two things are new light, only in 2026 realistic, each with its own switch:

- `nightBounce`: the light of the lamps that ground and walls throw back. It comes from the same files as by day (`objects/bounce/<level>.bounce2` or `.bounce`, with `.groundlight`), calculated with the lamps of the level and without a sun. Such a file is not compared with the sun of the level. Lamps and sky stay as the light maps have them; only the light that comes back is added. Its unit: red 1 of a light map on a wall, 4 times `singlePointColor`. The ground shows its lamps half as strong (2 times `singlePointColor`), so it gets half of it. The original game is nearly black in places where the calculated light is not, so the light that is added is held: `added = light * most / (most + light)`, with `most` = `nightBounce` times the light that is there. Black stays black, and what the distance makes dark stays dark. The game changes the colour of the lamps while it runs: Low in the open, High in the shade, and about 5 times Low with night vision. A file that says which `singlePointColor` it was made with (see [the format](#bounce-light-of-a-level)) follows that: its light is multiplied with the colour now / the colour in the file. The files hold only the light of the lamps; the little light of the sky that ground and walls throw back is left out. An older file is not used (2026-12-28, not built yet, not seen in the game).
- `moonLight`: the sun of a night level is black, but it stands where the moon is in the picture of the sky. With this switch it gives light to a surface that looks at it, times the darkness with distance. How much is worked out for each level, see the table below. The shadows of houses and trees come from the sharp picture of `sunMap` (5 cm for each texel, 56 m round the camera). The light is gone before that, 29 to 37 m from the camera on the three levels, so nobody sees farther than in the original game. Leaves and grass do not get it. With `sunMap 0` there is no moonlight.
- `nightSky` is no new light but less of the old one. The game mixes the light of a level each frame from a High and a Low set (`terrain.GIColorHigh` and `Low`, and so on): Low in the open, more of High in the shade, as an eye that gets used to the dark. In real light the Low sky is 1 to 4 % of what a lamp gives. A full moon gives 0.05 to 0.3 lux and a lit street 5 to 15, so the original is about a night with a full moon in the open, and up to five times too bright in the shade. With 0.4 the sky is 0.1 to 0.5 % of a lamp. The switch scales `OBF2_NightAmbient` from the program (`enhancedNightValues`), so no shader has another number for it; the moon is divided by it and keeps its own strength.
- `nightSky` and the air (2026-12-28, not built yet, not seen in the game). Andreas saw that a night level looks like dusk, and that its dark is black fog and not lack of light. Measured in pictures of Devils Perch: the sky is 0.8 to 1.2 % of white, fog without end 0.28 %, a wall under a lamp 9 to 12 %. So sky and air are a tenth of a lit wall; in life they are a hundredth or less. Up to 30 m from the camera the ground gets even light of the sky, behind that dark blue fog lies over everything, lit walls too. With a lower `nightSky` only the ground got darker, and the far fog was brighter than the ground at your feet. Now the same number scales the colour of the fog (`enhancedNightAir`, where the program gives the fog to the shaders), the picture of the sky with its clouds (`obf2_bf2_SkyDome.fx`), and the sky that the water mirrors. The moon in the picture keeps its brightness. The fog begins and ends where it did, so nobody sees farther and what it hides stays hidden.
- `backgroundLight` 0 (2026-12-29, Andreas: no background light, only light sources and what they send back). The light maps of the original game give closed rooms an even light of the sky, and things without a light map have all of it, in a hall too. The `.bounce` files know how much of the sky each place sees (row 0, and red of `.groundlight` on the ground). The shader takes the smaller of the two, so nothing gets lighter. Checked in the cloud with the real shader and the real files against traced light: hangar of Clean Sweep 0.011 for 0.008 traced at the back, 0.042 for 0.039 and 0.20 for 0.19 toward the door; dock of the carrier of Wake Island 0.010 for 0.005 and 0.044 for 0.031. What lamps send back (`nightBounce`) was tied to the light that a place had already, so it would have gone with the background: it now stays, times `nightBounce`, and ends with the distance as everything else does.
- Strength and colour of the moon come from the moon that each level shows. The picture of the sky was drawn without the bend of the dome (`skydome.staticMesh`, `domeRotation`), and there all three moons are round and stand within 2 degrees of the sun of the level:

  | | Devils Perch | Leviathan | Night Flight |
  | --- | --- | --- | --- |
  | Moon in the picture: height, direction | 54, 145 | 49, 142 | 50, 231 |
  | Sun of the level: height, direction | 54, 146 | 48, 140 | 50, 229 |
  | Part of the disc that is lit | 41 % (30 to 60 is possible: clouds stand before the rest) | 67 % | 100 % |
  | Light that drifting clouds hold back, mean | 28 % | 27 % | 27 % |
  | Light of the moon | 0.009 lux | 0.026 lux | 0.15 lux |
  | Light in the game, `moonLight 1` | 0.05 | 0.08 | 0.22 |
  | Same, `moonLight 0.25` | 0.012 | 0.019 | 0.055 |
  | For comparison: even light of the sky in the open | 0.20/0.30/0.50 | 0.20/0.20/0.30 | 0.20/0.20/0.30 |

  The brightness of the pixels was not used, for the pictures are painted. A full moon gives 0.265 lux above the air (magnitude -12.74). A half moon gives a tenth of that, for its hills throw shadows (`0.026 * angle + 4e-9 * angle^4` magnitudes, Allen, Astrophysical Quantities). Clean air takes 0.2 magnitudes from a light overhead, more from a low one. Then it is set against a street of 10 lux, red 0.5 in a light map, with the 2.2th root, because the game multiplies its light in the numbers of a picture. That last step is our choice. The light follows `singlePointColor`, so it goes up and down with the lamps between dark and light places.
- The colour is that of the lit part of the drawn moon: nearly white, a little blue on Devils Perch. Before 27 December it was that of `terrain.GIColor`, much bluer. Real moonlight is sunlight from a grey stone, slightly redder than daylight; it looks blue because the eye sees blue better in the dark.
- A set of a mod named `night` in `ShaderSets_client.zip` is not used while the switch works. Put 0 for such a mod.

## Night vision

Switch `nightVision`, `openbf2_nightvision.fx`, `RendDX9/EnhancedNightVision.inl`. Written on 28 December 2026. Tried in the cloud on pictures of the game; not built, not seen in the game.

The original game changes the light of the level when the goggles go on (`nightvision.con`: even light 0.65 in place of 0.1, stronger lamps, more fog distance), lets everything glow, and puts the grey picture through a colour table with the noise of a TV. The switch takes the place of the glow and of the colour table. The light, the fog and the rim of the goggles stay.

It draws only on night levels, the only ones where the game lets a player put the goggles on. A mod that keeps `renderer.nightVisionEnabled 1` by day for a colour look of its own (Forgotten Hope 2) keeps the original pass. Before 31 December 2026 its whole picture was green.

A real tube, and what the shader does with it:

| Real | Here |
| --- | --- |
| Light falls on a cathode of gallium arsenide. It sees green, red and most of all near infrared, nearly no blue. Leaves throw back infrared, so they are bright | Red counts 0.6, green 0.35, blue 0.05. The game has no infrared, so a green surface gets more |
| The picture comes from a phosphor of one colour | P43: yellow-green (CIE x 0.333, y 0.556). White phosphor: pale blue-white |
| The gain (40 000 and more) turns itself down when much light comes in, for the whole picture | One pixel measures the picture. Down in 0.1 s, up in 0.7 s. It stays between 0.7 and 1.2 times, for the level is lit for night vision already. Dark places are then as bright as in the original (12 places, 2026-12-28) |
| A modern tube switches itself on and off so fast that places in strong light keep their detail | Light counts less and less from 0.18 on (a logarithm). The levels light their lamps 4 to 6 times as strong with night vision. The original cuts that off: 1 to 55 % of its picture is one flat green. Needs `floatScene 1`; without it the scene itself is cut off at white |
| A lamp cannot be brighter than the phosphor. Electrons that bounce inside the tube make a halo of always the same size round it | Every point gives a fifth of its light to a disc of 1.1 degrees radius. See "Halo" below. In a scope it is larger in the picture, as it should be |
| In the dark few photons come in, and each one is a spark. The noise of counting is the root of the number | Grain with that spread, a spark is 1.1 thousandths of the distance wide or 1.5 pixels. Single bright sparks in the dark |
| Less light, less sharp | 0.4 to 1.2 thousandths of the distance |

**Halo.** Electrons that hit the plate between two channels bounce back and land again up to twice the gap before the plate away. A maker states about 20 % ([US 9177764](https://patents.google.com/patent/US9177764B1/en)), another shows the distance ([US 7023126](https://patents.google.com/patent/US7023126)). A gap of 0.25 mm on a screen of 18 mm for 40 degrees gives a disc of 1.1 degrees radius. The rest is counting: light round a thing = its light x 0.2 x the part of the disc that it fills. A lit pole gives 2 to 4 % of its light, a lit wall 10 % right at its edge and nothing 1.1 degrees away. A lamp has some thousand times the light of the wall beside it, so its disc is always as bright as the tube can show. Measured on people with goggles: the disc has the same size at every distance and strength ([Allison and others](https://www.eecs.yorku.ca/~rallison/papers/Allison-%20Psychophysics%20of%20Night%20Vision%20Device%20Halo.pdf)). How bright the disc of a lamp is in the picture (0.22) is chosen, not measured.

The first round in the game (2026-12-29) showed floors under lamps as one flat field with a hard edge (hangar of Night Flight, hall of Leviathan) and a glow round a lit flag. Lit surfaces reached up to 70 times white, the limit for "this is a lamp" was 16, and so floors got the halo of lamps. The limit is 300 now, a lamp point is written at 40 times white in front of it, the bend keeps some slope above its end, so a floor shows its texture, and small detail in bright places counts 1.5 times. Tried in the cloud on two pictures of that round.

The game lights walls beside a lamp up to 10 times as strong as white with goggles on, so brightness alone does not tell a lamp from a wall. `OBF2_LampAirOnScreen` therefore writes the bright points of `lampSeen` far above white while the goggles are on (last number of `OBF2Night`). So the round discs need `lampSeen` 1 or more, `lampFog 1` and `floatScene 1`; without them only the weak light of the counting rule is left. Before 28 December 2026 all that was brighter than white got a disc as strong as a lamp: lit poles, palms and walls had a flat rim round them.

Left out on purpose: the narrow field of real goggles (40 degrees) and the missing sense of depth, because they change the game. `bloom`, `glare`, `exposure` and `postPolish` do not run while the tube is drawn. `postPolish` cuts off all light above white; with it before the tube a floor under a lamp was one flat green (Leviathan, 2026-12-28).

Sources: L3Harris, Guide to Gen III image intensifier tubes; Oak Ridge National Laboratory, report Pub57090 on night vision (halo, grain, sharpness with light).

## HDR10

`Platform/Gfx11/HdrOutput.h`, `RendDX9/EnhancedHdr.inl`, technique `OpenBF2ExposureApplyHdr` in `openbf2_exposure.fx`. Written on 28 December 2026. Tried in the cloud on numbers; not built, not seen on an HDR screen. How to turn it on (`openbf2.gfx.hdr`, `hdrWhite`, `hdrBrightest`) stands in [the guide of the renderer](dx11-dx12-renderer.md#hdr10); this part is about the picture.

The game draws the same picture as on a common screen, into the same back buffer of 8 bits. HUD, menus, films, picture in picture and screenshots do not change. The exposure pass also writes a gain map: how much brighter each pixel is on a screen that can show more than white. After the HUD the renderer puts the two together and writes HDR10 (10 bits, SMPTE ST 2084, BT.2020). HDR photos work the same way (ISO 21496-1).

| Rule | How |
| --- | --- |
| Up to 0.8 (gamma) the picture is the same as without HDR | The gain is exactly 1 there |
| Brighter light goes up to the brightest nits of the screen, and never gets darker than without HDR in its brightest channel | The same soft bend as on a common screen, with a higher end |
| A bright colour keeps its colour longer | It turns white at the end of the range of the screen, not at white. The gain has three colours |
| The HUD keeps its brightness | The pixel shader compares the back buffer with the picture before the HUD, and leaves out the gain where they differ |

Needs `floatScene 1` and `exposure 1` or `glare 1`, which 2026 realistic has. Without them (2005, 2026 faithful) the picture is the common one at the brightness of white. There is no gain map with night vision, through a camera screen, with MSAA, and while the ears ring after an explosion. The gain map takes 8 bytes for each pixel: 28 MB at 2560 x 1440, 63 MB at 3840 x 2160. Without HDR nothing is made or drawn.

## Compute shaders

`RendDX9/EnhancedCompute.inl`, contract `Platform/Gfx11/EnhancedCompute.h`, switch `openbf2.gfx.enhanced.compute` (off). Written on 28 December 2026, Direct3D 12 only, shader model 5.0. On in the settings file of 2026 realistic. Measured with `47283b76`: about 15 percent more FPS in thick smoke at 4K.

It does not work against `openbf2.gfx.coarseSmoke`: that switch makes the drawing of the clouds themselves cheaper, this one the passes over the finished picture (light and shade of clouds and vehicles, `temporalAA`). By the single runs both save a part of their own, about 1.6 and 1.3 ms in thick smoke at 4K. Both together: not measured.

A full-screen draw answers every question again in every pixel. A compute shader can ask once for a group of pixels and share the answer. The picture stays the same, so the switch is about speed only. These steps use it:

| Shader | What it does | Who uses the answer | Compared with the pixel shaders |
| --- | --- | --- | --- |
| `openbf2_tiles.hlsl` | For each square of 16 x 16 pixels: which vehicles and soldiers (up to 32) and clouds of smoke (up to 64) can change something there | The last draw of `openbf2_bounce.fx`. A pixel then asks about 9 things in place of 96 in a full scene | Same picture |
| `openbf2_tiles_grass.hlsl` | Whether a blade of grass stands within 2 m towards the sun from the square | The draw `OpenBF2BounceSun`, which skips its 20 steps where the answer is no, and the last draw, which skips 16 reads | Same shadow, last draw within 0.00003 |
| `openbf2_taa_resolve.hlsl` | The step "resolve" of `openbf2_taa.fx`: a group of 8 x 8 pixels reads its surroundings once. Only when the world has the size of the screen | `temporalAA` | Within 0.0001 |

Rules for a new step:

1. The pixel shader stays, and it is what runs without the answer. A step that a pixel shader cannot do needs a new look at Direct3D 11.
2. Put the text that both need into one `.hlsli` file (`OpenBF2_TaaResolve.hlsli`), so that they cannot drift apart.
3. A limit in a shader that sorts things out must be the limit of the shader that uses them. The comments in both files name each other.
4. The line `[enhanced timing]` shows the cost: `bounce squares` is the price, `bounce sun`, `bounce apply)` and `temporal` must fall by more.
