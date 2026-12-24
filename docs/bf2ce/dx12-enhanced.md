# Shader tiers for the DX11/DX12 renderer

Status, 2026-12-23: work in progress. Built, and run on four maps; the last commit that was built and run is `1789c3795`. What came after it was built on 2026-12-23 (x64) without errors, but is not yet seen in the game in this form. The shaders compile. The newest lines of program code (fog per pixel, near light on walls) are not built. See [What was tested](#what-was-tested).

This branch adds changed shaders and some new passes on top of the DX11/DX12 renderer. With Direct3D 9 the game keeps its original picture.

- Requires: the DX11/DX12 renderer (branch `wip/cedar`). It does not work without it.
- Side: client only. No change to the network, the server or saved data.
- Steps to use it: [tutorial](tutorial-dx12-enhanced.md). Files: [requirements](content/dx12-enhanced/requirements.md).
- Where each shader comes from, and licences: [ORIGIN.md](../../tools/gfx11/enhanced-shaders/ORIGIN.md).

## Two parts

1. **The tier zip** changes the shaders of the ground, roads, houses, vehicles, soldiers, trees and sky. It works as soon as the zip is mounted. It has no console switch. To turn it off, mount the 2005 zip or none.
2. **The console switches** `openbf2.gfx.enhanced.*` turn on new things: more lights, bloom, haze and so on. All but `radialFog` are off by default, and that one does something only with the zips of 2026. With all of them off and the 2005 zip, the renderer takes the original path.

## Tiers

| Tier | Zip | What it changes |
| --- | --- | --- |
| 2005 | `openbf2_shaders_2005_vanilla_client.zip` | nothing, original shaders |
| 2010 | on hold, no zip | less visible repeating of the ground texture, sun gloss at flat angles on houses |
| 2015 | on hold, no zip | also: sunlight through leaves, and the shaders for more lights (also on smoke, trails and grass), wind in grass and trees, bloom, polish, heat haze and tree shadows |
| 2020 | on hold, no zip | also: relief on the ground, ground texture from the side on steep slopes, stronger bumps and contact shade on houses and vehicles, smoke and dust with a sun side and a shadow side, grass with sun through the blades, a sky without bands, local contrast, and the shaders for shock wave, reflections, contact shadow, soft smoke, depth of field, cloud shadows and warm haze |
| 2026 faithful | `openbf2_shaders_2026_faithful_client.zip` | the effects of 2020, stronger; no frame rate goal. On average as bright as Direct3D 9 |
| 2026 realistic | `openbf2_shaders_2026_realistic_client.zip` | the main version: the same effects, and light, shade and fog that may differ from the original picture (`realLight`, `volumetricFog`, `parallaxShadow`) |

All strengths stand in one table: `tools/gfx11/enhanced-shaders/OpenBF2_Strength.fxh`. Rule for every value: the average brightness and colour of the scene stay close to the original.
This rule does not hold for 2026 realistic with `realLight` or `volumetricFog`: there the light follows the real weather of the map. The amount of fog is always that of the map.
Soldiers get no extra contrast, and the transparency of grass, bushes and smoke is never changed, so that nobody becomes easier or harder to see. The HUD, the menus and the name tags are not touched.

## Console commands

Type `openbf2.gfx.enhanced.<name> <value>`. A change works at once. `0` always gives the original path.
At start-up the environment variable `BF2_GFX_ENHANCED_<NAME>=1` does the same, for example `BF2_GFX_ENHANCED_BLOOM=1`.

| Command | Values | Default | Needs | What it does |
| --- | --- | --- | --- | --- |
| `openbf2.gfx.enhanced.manyLights` | 0, 1 | 0 | tier 2015+ | up to 1024 lights on all surfaces instead of the few of the original; also a soft bright area around the sun at 2020+. Walls with a light map leave out the lamps of the map, because their light is in the light map already, as in the original |
| `openbf2.gfx.enhanced.effectLights` | 0, 1 | 0 | `manyLights 1` | explosions and fires give light |
| `openbf2.gfx.enhanced.weaponLights` | 0 to 256 (= no limit) | 0 | `manyLights 1` | Built 2026-12-23 (x64), not yet seen in the game. Shots of ordinary weapons light the ground and the walls beside them. The number is the largest number of these lights at one time: the nearest weapons come first, so your own is always there. One light for each weapon, 4 to 11 m, renewed by each shot. No shadow: a light can show on the ground behind a thin wall. A pistol with a silencer gives none. It takes the place of the light that the original game has in a muzzle flash (0.75 to 3 m, two frames long). Try 8. |
| `openbf2.gfx.enhanced.tracerLights` | 0 to 256 (= no limit) | 0 | `manyLights 1` | Built 2026-12-23 (x64), not yet seen in the game. A weak light (5 m) flies with each tracer you can see, red, green or orange like the tracer. Rounds without a tracer have none: machine guns show one in three, rifles none. The number is the largest number at one time, nearest first. Try 6. |
| `openbf2.gfx.enhanced.lightFalloff` | 0, 1 | 0 | `manyLights 1` | softer edge of each light |
| `openbf2.gfx.enhanced.lightLimit` | 1 to 1024 | 1024 | `manyLights 1` | most lights in one picture; 1024 = no limit |
| `openbf2.gfx.enhanced.lampShadow` | -1, 0 or a number | 0 | `manyLights 1`, 2026 realistic or faithful | NOT BUILT YET. Walls, floors, fences and wrecks stop the light of lamps and fires, on surfaces and in the air. -1 = every light that stands still for a second has a shadow, 0 = off, a number = at most so many, the nearest first. A light without a shadow lights through walls, as before. The still world is drawn once for each light, spread over some frames, and again every 30 seconds or more, so that a wall that was blown up lets the light through. After that a light costs four more reads for each pixel that it reaches. Not in the shadow: soldiers and vehicles (`lampShadowMoving` does them), trees and the ground. Explosions, shots and lights that move need `lampShadowQuick` |
| `openbf2.gfx.enhanced.lampShadowQuick` | -1, 0 or a number | 0 | `lampShadow` | NOT BUILT YET. Explosions, shots, tracers, rocket motors, headlights and fires that begin are stopped by walls too, from their first frame. `lampShadow` alone waits until a light has stood still for a second. Each such light in the picture gets a new small picture of the still world when it begins and when it has moved 0.5 m. -1 = every one, 0 = off, a number = at most so many new pictures in one frame, the strongest lights first. Soldiers and vehicles stop this light with `lampShadowMoving`. A rocket or a rifle does not stop the light that sits on it, and a burning car not the light of its own fire. Not in the shadow: the ground and trees of the overgrowth |
| `openbf2.gfx.enhanced.lampShadowMoving` | -1, 0 or a number | 0 | `lampShadow` | NOT BUILT YET. Soldiers and vehicles throw a shadow in the light of each lamp: four lamps round a soldier give four shadows. -1 = every lamp in the picture, 0 = off, a number = at most so many, the nearest first. Only lamps that have a soldier or a vehicle in their light cost something, one to three small pictures each in every frame. As far as the shadow distance of the game. Your own soldier has none while you see through its eyes, as with the sun |
| `openbf2.gfx.enhanced.lampContact` | 0 to 1 | 0 | `manyLights 1`, 2026 realistic, MSAA off, a map with fog | NOT BUILT YET. The last half metre of the shadows of lamps and fires: where a boot, a wheel, a kerb or a crate touches the ground. `lampShadow` has texels of 5 to 20 cm and leaves a gap of light there. The two lamps that give most at a pixel follow a short ray through the picture of the frame before. Ground, roads, houses, vehicles and crates get this shade, soldiers do not (they do throw it). Up to 28 m from the camera. Without `temporalAA` the edge shows a fine grain. No draw of the world more |
| `openbf2.gfx.enhanced.lampShadowSize` | 128, 256, 512 | 256 | `lampShadow` | finer edges, more memory on the graphics card: 0.2, 0.8 and 3 MB for each light. The texture grows with the number of lights on the map. It ends at 16384 x 16384 texels, room for 160 lights with 512 and 672 with 256 |
| `openbf2.gfx.enhanced.lightFadeMeters` | 0 or metres | 0 | `manyLights 1` | lights fade out at this distance; 0 = no fade |
| `openbf2.gfx.enhanced.shadowOvergrowth` | 0, 1 | 0 | tier 2015+ | trees get the moving sun shadow |
| `openbf2.gfx.enhanced.bloom` | 0, 1 | 0 | tier 2015+ | bright spots glow a little |
| `openbf2.gfx.enhanced.postPolish` | 0, 1 | 0 | tier 2015+ | light sharpening, less banding; local contrast at 2020+; at 2026 a mild tone: light parts warmer, dark parts cooler (NOT RUN YET) |
| `openbf2.gfx.enhanced.heatHaze` | 0, 1 | 0 | tier 2015+ | hot air over explosions and fires. Written 2026-12-24, not built and not seen in the game. From tier 2020 on, without MSAA, walls in front hide it and the weapon in the hands is not bent. Nothing moves within 6 % of the picture height round the middle of the screen, and nothing moves more than 3 pixels at 1080 lines. The 8 largest sources in the picture count |
| `openbf2.gfx.enhanced.heatHazeBarrel` | 0, 1 | 0 | `heatHaze 1` | Written 2026-12-24, not built and not seen in the game. Hot air over the barrel of a weapon that has fired much: from a heat of 0.2 on, weak at 0.3, full just before the weapon gets too hot. The heat is that of the game itself; nothing is sent |
| `openbf2.gfx.enhanced.heatHazeExhaust` | 0, 1 | 0 | `heatHaze 1`, tier 2020+ | Written 2026-12-24, not built and not seen in the game. Hot air behind the engines of helicopters (while the rotor turns), jets, and the tanks M1A2, T-90 and Type 98 (while they drive and 6 seconds after, so a tank that waits gives nothing away). The places are worked out from the size of the hull, not read from the game |
| `openbf2.gfx.enhanced.barrelGlow` | 0 to 1 | 0 | 2026 realistic, MSAA off | Written 2026-12-24, not built and not seen in the game. The first 14 cm of a barrel that is too hot glow dull red, only where the picture is dark. It gives no light to other things. Up to 25 m |
| `openbf2.gfx.enhanced.shockwave` | 0, 1 | 0 | tier 2020+ | a ring that bends the picture after a large explosion |
| `openbf2.gfx.enhanced.mirror` | 0, 1 | 0 | tier 2020+; houses also `manyLights 1` | shiny vehicles, windows and metal show the surroundings more clearly |
| `openbf2.gfx.enhanced.ssao` | 0, 1 | 0 | tier 2020+, MSAA off | contact shadow: soft dark shade where things touch the ground or a wall |
| `openbf2.gfx.enhanced.softParticles` | 0, 1 | 0 | tier 2020+, MSAA off | smoke, dust and fire end softly at the ground and at walls. A soldier in smoke is hidden as before (calculated: 1.5 points of 100 less to 0.1 points more visible) |
| `openbf2.gfx.enhanced.wheelDust`, `openbf2.gfx.enhanced.smokeShape` | 0 to 1 | 0 | `particles` override of the enhanced shaders | Written 2026-12-24, not built and not seen in the game. Billows that roll, with a light and a dark side: dust of wheels and tracks (`wheelDust`), and large lit smoke with pictures of 4 m and more, such as smoke grenades and smoke launchers (`smokeShape`). Number, size, life and place of the pictures are the original ones. Cover is checked outside the game with `test-cloud-cover.py`. |
| `openbf2.gfx.enhanced.barrelSmoke` | 0 to 1 | 0 | 2026 realistic, MSAA off | Written 2026-12-24, not built and not seen in the game. A thin line of smoke for up to 6 seconds after a weapon got too hot. The original has no such smoke: `GenericFireArm::postFire` only stops the sound of the fire. The place is that of the first `e_muzz_*` effect of the weapon. It hides at most 22 % of what is behind it. |
| `openbf2.gfx.enhanced.dof` | 0, 1 | 0 | tier 2020+, MSAA off | very light depth of field |
| `openbf2.gfx.enhanced.cloudShade` | 0, 1 | 0 | tier 2020+, not on night maps, terrain quality above Low | slow cloud shadows over the land |
| `openbf2.gfx.enhanced.sunHaze` | 0, 1 | 0 | tier 2020+, MSAA off | the fog is a little warmer towards the sun and cooler away from it; the amount of fog does not change |
| `openbf2.gfx.enhanced.volumetricFog` | 0, 1 | 0 | tier 2020+, MSAA off, a map with fog | the fog gets light and shade from the sun: brighter towards the sun, darker where houses, hills and trees stand in the light, soft beams between them. The amount of fog does not change, and a soldier stands out from the background as before (calculated: 5 % less to 2 % more). Water has the same light in its fog. Built 2026-12-23 (x64), this form not yet seen in the game: smoke, dust, debris and marks on walls too (2026 realistic) |
| `openbf2.gfx.enhanced.radialFog` | 0, 1 | **1** | 2026 realistic or faithful | Built 2026-12-23 (x64), this form not yet seen in the game. Fog by the real distance to the camera. The original game counts only the distance straight ahead, so with 90 degrees from side to side a player sees 1.4 times as far at the edge of the picture as in the middle. The middle stays, the sides get more fog. Walls, roads and water count it for each pixel, the rest for each corner of a triangle. The only switch that is on by default; the 2005 zip has the original fog |
| `openbf2.gfx.enhanced.lampFog` | 0, 1 | 0 | 2026 realistic, `manyLights 1`, `volumetricFog 1` | Built 2026-12-23 (x64), this form not yet seen in the game. Lamps, muzzle flashes, fires and explosions light the fog round them. How strong follows the fog of the map: much on a foggy map, very little on a clear one. The amount of fog does not change. Walls do not stop this light |
| `openbf2.gfx.enhanced.lampDirection` | 0, 1 | 0 | 2026 realistic, `manyLights 1` | Built 2026-12-24 (x64), not yet seen in the game. The lamps of a map light forward in a wide soft cone, two to four times as far as in the original, with the falloff of a real lamp but 8 times its strength, so that one sees by day that it is on, and not the wall behind them. In the original they are point lights that reach 3 to 5 m, so the wall behind a lamp gets the most light and the plane in front of it none. Near a lamp its own light takes the place of the light in the light map. Such a lamp throws no shadow |
| `openbf2.gfx.enhanced.lampGlow` | 1 to 8 | 1 | - | NOT BUILT YET. The bright spot of a lamp of the map stays in the picture this many times farther away. In the original it goes out at 80 to 190 m. 6 = 380 to 1140 m (calculated for High) |
| `openbf2.gfx.enhanced.flameLight` | 0 to 4 | 0 | 2026 realistic, `manyLights 1` | BUILT 2026-12-24, NOT TESTED YET. The flames of a map (fires, burning cars and barrels, wrecks) light the ground, walls, things, soldiers and smoke round them. The light is made from the pictures of the flame that live at that moment, so its strength, colour and place follow the animation. Big fires breathe slowly, small ones flicker fast. The light moves by about 25 %, as that of real fires, so one sees it by day too. 1 = the usual strength. It takes the place of the fires of `effectLights`. No shadows. A soldier beside a fire on a dark map is easier to see |
| `openbf2.gfx.enhanced.realFlash` | 0 to 4 | 0 | 2026 realistic, `manyLights 1` | NOT BUILT YET. The lights of `effectLights`, `weaponLights` and `tracerLights` get the strength, size, colour and time of real shots and explosions. Before, a grenade gave 110 times too much light at 10 m, a rifle 300 times at 3 m and 14 times too long, and all fireballs were too white. Now a fireball is orange, then deep red; a shot is over in 2 ms and by day hardly shows; the burning gas before the gun of a tank lights the ground for 80 ms. The burning motor of a rocket or missile in flight and a decoy flare light the ground below them. Small sources get 8 times the real light, as the lamps and flames do. The light is the mean over each picture, so it does not change with the frame rate. It adds no lights to a map. 1 = the usual strength |
| `openbf2.gfx.enhanced.realGloss` | 0 to 1 | 0 | 2026 realistic, `realLight 1`, not on night maps; `surface 1` with its table for the right roughness | NOT BUILT YET. Vehicles, weapons, crates and houses have one mirror in place of three: the picture of the surroundings of the original game, `mirror` and `skyShine` do not count on them any more. How much and how sharply they mirror follows from roughness and metal: paint and rubber little from the front and much at a flat angle, metal in its own colour from all sides. The light in the mirror is that of the sky and the ground of the map, as much of it as reaches the place, so a jet in a hangar does not mirror the open sky. With `streetMirror 1` (needs `skyShine` above 0) houses and cars show in it. Only smooth things (roughness below 0.45) show the picture of the surroundings, so without the table of `surface` none of it is left. Calculated: the mean brightness of a vehicle changes by -4 to +5 %. The gloss picture of a texture moves its roughness by up to 0.15, so scratches and dirt stay visible. With `localMirror 1` the mirror shows the pictures of the level in place of sky and ground, and the glass of vehicles shows them too. Soldiers stay as they are. 1 = on |
| `openbf2.gfx.enhanced.realLight` | 0, 1 | 0 | 2026 realistic, not on night maps | Built 2026-12-23 (x64), this form not yet seen in the game. Sun and sky get the strength and the colour of the real weather of each map, with the white balance of a camera: shade is bluer and darker, a shed is dark inside, also on a floor of soil. How much sky a place sees comes from the light maps of the game, with a curve from 17 600 traced points in 13 buildings (`EnhancedLightMapLift.inl` has the numbers of each map). Soldiers, vehicles and the weapon in your hands follow: under a roof they get only the light of the sky that comes in from the sides (up to 8 extra rays for each of them, only under a roof), and in the shade of a house they lose the sun but keep the blue light of the sky. A helicopter high over a forest is no longer dark. Bullet marks, craters and blood get the light of the place where they are: in the original game they shine in a dark room and in the shade of a house (up to 18 rays for a new mark, once, for two marks in each frame). Night maps do not change |
| `openbf2.gfx.enhanced.realLightStrength` | 0 to 1 | 1 | `realLight 1` | 0.5 = half of the way from the original light |
| `openbf2.gfx.enhanced.realLightContrast` | 1 to 2.5 | 1.5 | `realLight 1` | From light to picture. Higher = darker shade. 1.0 = the plain eye, 1.8 = slide film |
| `openbf2.gfx.enhanced.crownShade` | 0 to 1 | 1 | `realLight 1`, 2026 realistic | Built 2026-12-23 (x64), this form not yet seen in the game. A tree has depth: leaves inside the crown and under it get less sun and less sky than leaves on the outside, and the branches are in the shade of the leaves. Seen towards the sun a crown is dark with a little green light through it, as in nature. The renderer finds the size and the density of each crown when the mesh is loaded. 0 = every leaf as bright as those on the outside |
| `openbf2.gfx.enhanced.skyDirection` | 0, 1 | 0 | 2026 realistic, `realLight 1` | Built 2026-12-23 (x64), this form not yet seen in the game. A clear sky is not the same on all sides: bright low down and round the sun, dark high up on the other side. A surface gets light by the part of the sky that it sees. So a wall under arches, that sees only the low sky, gets more light than before, and the floor under a bridge less. Low down the sky is also whiter. Clouds: even light, walls a little darker than the ground. |
| `openbf2.gfx.enhanced.bumpLight` | 0, 1 | 0 | 2026 realistic, `realLight 1`, a level with a `.bounce` file | NOT BUILT, NOT TESTED YET. Bricks, sheet iron, vehicles and soldiers in the shade get their light from the side it really comes from: blue sky from above, light of the sunny ground from below, light of the door from the side. In the original game bumps in the shade are always lit from the top of the texture. Vehicles and soldiers have round shade in place of one step for each triangle. In direct sun nothing changes but a little in the shaded sides |
| `openbf2.gfx.enhanced.skyShine` | 0 to 2 | 0 | 2026 realistic, `realLight 1`; `surface 1` for the right roughness | Built 2026-12-23 (x64), this form not yet seen in the game. The sky shows in roads, sheet iron, windows, walls, vehicles and weapons when you look at them at a flat angle: asphalt 30 m down the road is about 9 % lighter in the sun and 20 % in the shade, at your feet it does not change. 1 = as in nature. Not on grass, sand and soldiers, and not in rooms |
| `openbf2.gfx.enhanced.streetMirror` | 0 to 1 | 0 | 2026 realistic, `realLight 1`, `skyShine` above 0, MSAA off; best with `temporalAA 1` | Built 2026-12-23 (x64), this form not yet seen in the game. The houses, trees and cars of the street show in windows, roads, sheet iron and vehicles, where `skyShine` alone shows the open sky. A road before a house no longer shines as if the house were not there. A rough road mirrors a wide, soft picture, a window a sharp one. Only things that are in the picture count, up to 70 m; everything else keeps the sky. The mirror shows the frame before. The ray goes through the picture in steps of texels, so a thing is mirrored right from its foot (this form: NOT BUILT YET). Without `temporalAA` there is a fine grain. 1 = as in nature |
| `openbf2.gfx.enhanced.localMirror` | 0, 1 | 0 | 2026 realistic, `realLight 1`, `skyShine` above 0, and the file `<level>.mirrors` (see below) | NOT BUILT, NOT TESTED YET. The original game has one reflection map for all things of a level. With this, metal, windows and vehicles mirror the place where they stand: a jet in a hangar shows the hangar. The pictures hold only what stands still, `streetMirror` adds what moves and is in the picture. Without a file nothing changes Water sees walls and the underside of bridges in them where the picture on the screen does not have them |
| `openbf2.gfx.enhanced.skyMirror` | 0, 1 | 0 | 2026 realistic, `realLight 1` | Written 2026-12-24, not built and not seen in the game. No reflection map of the original game is read any more. The dome of the sky is drawn into a picture of 768 x 512 four times each second (`Geom/EnhancedSkyPicture.cpp`), with blurred versions for rough surfaces. Metal, glass, scope lenses, water and puddles read it for the sky; ground and things come from `streetMirror` and `localMirror`. |
| `openbf2.gfx.enhanced.handShade` | 0 to 1 | 0 | 2026 realistic, MSAA off; `realLight 1` for the corners | Built 2026-12-23 (x64), this form not yet seen in the game. The weapon in your hands throws shadows on itself and on the hands: the carrying handle on the receiver, the sight on the rail, the fingers on the grip. Corners between its parts see less of the sky. In a cockpit the frame of the window does the same. The game keeps the distances of the weapon from the last frame; nothing is drawn twice. Without `temporalAA` a soft shadow shows a fine grain. 1 = as in a traced picture |
| `openbf2.gfx.enhanced.closeDetail` | 0 to 1 | 0 | 2026 realistic or faithful; `surface 1` for the right roughness | Built 2026-12-23 (x64), this form not yet seen in the game. Walls, ground, roads, vehicles and weapons close to the eye are no longer a blur. On a 4K screen one point of a wall texture covers ten to forty pixels when you stand beside the wall. There the shader adds fine grains that lie still on the surface: soft borders get rough, and the grains tilt a little in the light. Rough stone gets more than wood, wood more than painted metal. The colours, the brightness and everything farther away stay. Not on soldiers, plants, glass and the marks of a sight. 1 = full |
| `openbf2.gfx.enhanced.skyDetail` | 0 to 1 | 0 | 2026 realistic or faithful | Built 2026-12-23 (x64), this form not yet seen in the game. The clouds have fine, torn edges instead of soft stains. One point of the sky picture covers 8 pixels on a 4K screen, and 40 in a rifle scope. The shader moves the place where it reads the picture by up to two points, in eddies of all sizes. Clear sky and the colours stay, clouds stay where they are, drifting clouds take their eddies along. Hills that are painted at the horizon keep nearly straight edges. 1 = full |
| `openbf2.gfx.enhanced.groundShadows` | 0, 1 | 0 | 2026 realistic or faithful, a `.sunground` file of the level, terrain quality above Low | Built 2026-12-23 (x64), this form not yet seen in the game. Sharp sun shadows of houses and trees on the ground, on roads and in grass, ray traced beforehand. They replace the shadows in the light map of the game; the light on slopes stays. The same shade falls over soldiers, vehicles and weapons that stand on the ground, pixel by pixel; on a bridge or a roof they keep the shade of the game. In 2026 faithful the light of the sky stays, so full shade is as bright as in the original game. A level without the file does not change |
| `openbf2.gfx.enhanced.objectLight` | 0, 1 | 0 | 2026 realistic, the `.objmaps.csv` and `_objlight-K.dds` files of the level | Built 2026-12-23 (x64), this form not yet seen in the game. New light maps for walls, roofs and bridges, ray traced beforehand, 5 cm per texel: sharper shade of the sun, and light of the sky without the lift of the original light maps. Read when a level loads. A mesh that the table does not name keeps its original light map |
| `openbf2.gfx.enhanced.sunMap` | 0, 1 | 0 | 2026 realistic or faithful, terrain quality above Low, not on night maps and Special Forces maps | Built 2026-12-23 (x64), this form not yet seen in the game. Sharp sun shadows of houses, walls, fences, trees and bushes on walls, floors, ground, grass, trees, soldiers, vehicles and weapons, on every map and without a file. Under a tree the sun comes through between the leaves. The sun shines through a window onto the floor, and with `volumetricFog 1` the beam shows in the dust of the room. In 2026 realistic smoke and dust have sun and shade inside: the shadow of a wall goes through a cloud of smoke, and a window throws a beam into it. Without `temporalAA` this shows a fine grain at the edge of the shade. The game draws the still world from the place of the sun, a sharp picture of 192 m round the camera and a coarse one of 768 m, and again only when the camera has moved 24 m (96 m), or every 5 (30) seconds. Shadows of hills stay as they were. Trees throw the shadow that they have without wind. The sharp one ends about 60 m from the camera, the coarse one at 280 m, where the light map takes over. With 2026 faithful the brightness of sun and shade stays as in the original game and only the edges get sharp, on soldiers, vehicles and weapons too; fog does not change there |
| `openbf2.gfx.enhanced.hillShade` | 0, 1 | 0 | 2026 realistic or faithful, not on Special Forces maps | NOT BUILT YET. Hills and mountains keep the sun off everything that has no light map: helicopters and jets in the air, soldiers and vehicles on objects, things that can be destroyed, trees, smoke, and the beams in the fog. In the original game all of these stand in the sun behind a mountain. Worked out from the height map when a level starts (about 0.1 to 0.3 s), so it needs no file. The edge is soft by the real size of the sun |
| `openbf2.gfx.enhanced.sunMapSize` | 2048, 4096, 8192 | 4096 | `sunMap 1` | finer shadows, more memory on the graphics card: 9 cm and 64 MB, 5 cm and 256 MB, 2 cm and 1 GB. Farther away than 60 m the texels are four times as wide |
| `openbf2.gfx.enhanced.thingShadows` | 0, 1 | 0 | `sunMap 1`, 2026 realistic | NOT BUILT, NOT TESTED YET. Soldiers and vehicles near the camera throw a sharp sun shadow on themselves, on each other, on the ground and on houses: a handle, a hatch or a ladder has its own small shadow. In the shadow map of the game one texel is a decimetre or more, so a low sun drew steps like a comb on the side of a tank. Two more pictures from the sun hold only the things that move, drawn anew in each frame with the same mesh that you see: 51 m wide with 1.25 cm for each texel, and 205 m wide with 5 cm. Farther away, and for your own hands, the shadow map of the game stays. The shadow distance of the game still counts. 260 MB more memory on the graphics card with `sunMapSize 4096`. For the graphics card only; the processor draws the vehicles near you twice more |
| `openbf2.gfx.enhanced.bounceLight` | 0, 1 | 0 | `realLight 1`, 2026 realistic, MSAA off | BUILT 2026-12-24, NOT TESTED YET. Light goes from one surface to the next: a sunny road lights the shaded wall beside it. Corners get a little darker. Grass, bushes, stones and boxes throw a short sun shadow (up to 2 m). Only things that are in the picture count. Takes the place of `ssao` |
| `openbf2.gfx.enhanced.bounceLightStrength` | 0 to 1 | 1 | `bounceLight 1` | how strong |
| `openbf2.gfx.enhanced.smokeShade` | 0 to 1 | 0 | `bounceLight 1`, 2026 realistic | NOT BUILT YET. Smoke and dust throw a soft shadow of the sun on ground, houses, vehicles and soldiers, at any distance. The pictures of each particle system become up to six soft clouds, and the 64 that matter most at the camera go to the last draw of `bounceLight`. Flames, sparks and the smoke of the own weapon throw none. Under a grey sky there is no shadow. It is not in water, in fog, on the hands or in the smoke itself. A fire that burns behind the player keeps its shadow |
| `openbf2.gfx.enhanced.vehicleShade` | 0 to 1 | 0 | `bounceLight 1` | Built 2026-12-23 (x64), not yet seen in the game. The ground under and beside a vehicle gets less light of the sky, so a tank stands on the ground on a grey day too. Worked out exactly from the box round the body of each of the eight nearest vehicles. It never touches the sun, and it never makes a soldier darker |
| `openbf2.gfx.enhanced.grassShade` | 0, 1, 2 | 1 | `ssao 1` or `bounceLight 1` | Built 2026-12-23 (x64), this form not yet seen in the game. What grass does to the ground. 0 = no shade. 1 = a short shadow of the sun (`bounceLight` only). 2 = it also darkens the corners as a wall does: that gives a dark line under each strip of grass. With 0 and 1 the grass gets the corner shade of the ground right behind it |
| `openbf2.gfx.enhanced.exposure` | 0, 1 | 0 | `realLight 1`, 2026 realistic | Built 2026-12-23 (x64), this form not yet seen in the game. The eye gets used to the light: a dark shed becomes readable after about 3 seconds, and the street outside is too bright for a moment. Rooms are darker with it (4 % of the light of the sky at least, 10 % without it), because the eye makes up for it. Not with night vision, camera screens or while a scope is up |
| `openbf2.gfx.enhanced.exposureStrength` | 0 to 1 | 1 | `exposure 1` | how strong |
| `openbf2.gfx.enhanced.localExposure` | 0 to 1 | 0 | `exposure 1`, 2026 realistic | Built 2026-12-23 (x64), this form not yet seen in the game. Each part of the picture gets an exposure of its own: seen from a dark shed, the shed is lighter and the sunny street outside keeps its houses. An open street does not change. 1 = as tuned on pictures of the game |
| `openbf2.gfx.enhanced.glare` | 0, 1 | 0 | 2026 realistic; the sun also needs `realLight 1` and is only bright with `floatScene 1` | Built 2026-12-23 (x64), this form not yet seen in the game. Bright light spreads as in the eye. The sun becomes a round disc of the real size in the sky, behind trees and houses, and the glow round it follows the glare that was measured for the eye. Glints, lamps, fire (with `floatScene 1`) and a door seen from a dark room glow too. Only light that is too bright for the screen spreads, so dark places stay dark. Works at night. Takes the place of `bloom`, and a third of the original sun flare stays. No disc on maps with grey weather |
| `openbf2.gfx.enhanced.glareStrength` | 0 to 2 | 1 | `glare 1` | how strong the glow is. 1 = as in the eye, for a sun that is eight times weaker than the real one |
| `openbf2.gfx.enhanced.depthLift` | 0, 1 | 0 | 2026 zip, set it before the level loads (off works at once) | Built 2026-12-23 (x64), this form not yet seen in the game. Less flicker where a window frame, a sign or dirt lies on a wall, and where two pieces of a fence, a wall or a rail overlap. A study of all original houses found 333 such parts in 160 meshes; the overlapping pieces are found when a level starts (not on night maps and Special Forces maps). They get a depth a little closer to the eye (1 cm at 50 m, 13 cm from 150 m on); nothing moves on the screen. Not for two walls inside one material, and not for two different objects that stand in each other: these need a more precise depth buffer |
| `openbf2.gfx.enhanced.timing` | 0, 1 | 0 | any version of the zip | Built 2026-12-23 (x64), this form not yet seen in the game. For tests: one line per second in the renderer log, how long the processor and the graphics card need for a frame, and the graphics card for each pass (contact shadow, bounce light, fog, water source, bloom and so on) |
| `openbf2.gfx.enhanced.temporalAA` | 0, 1 | 0 | 2026 zip, MSAA off | Built 2026-12-23 (x64), this form not yet seen in the game. Smooth edges over time: leaves, grass, wires and roofs flicker less. The shader finds the movement of soldiers and vehicles in the pictures. The first person weapon is smoothed too |
| `openbf2.gfx.enhanced.temporalScale` | 0.5 to 1 | 1 | `temporalAA 1`, DX11/DX12, MSAA off | Built 2026-12-23 (x64), this form not yet seen in the game. Size of the world picture, in parts of the width and height of the screen. 1 = as today. 0.67 on a 4K screen draws the world in 2560 x 1440, and the frames together make the 4K picture. HUD, names and text always have full size. A change takes about 12 frames. Worked out on made-up scenes: as good as 4K without temporalAA and with less flicker, but a little softer than 4K with it |
| `openbf2.gfx.enhanced.floatScene` | 0, 1 | 0 | MSAA off | Built 2026-12-23 (x64), this form not yet seen in the game. The scene keeps light above white, so `exposure` can also darken a bright place. More memory on the graphics card: 28 MB at 2560x1440 for the scene and its copy |
| `openbf2.gfx.enhanced.groundTiling` | 0, 1 | 0 | tier 2020+ | Built 2026-12-23 (x64), not yet seen in the game. Ground without a pattern that repeats. The ground is cut in cells with six corners and each cell shows another part of the texture. Rows of a field, wheel tracks and paving would be torn, so `common/groundpattern.csv` says which textures may be moved (`full` or `shift`; `off` or not in the list = lies still). Large light and dark patches near and far, with the mean 0. Ragged edges where two layers meet |
| `openbf2.gfx.enhanced.wetGround` | 0 to 1 | 0 | tier 2020+, MSAA off for the mirrored picture | Built 2026-12-23 (x64), not yet seen in the game. Puddles and mud. A few layers of the ground have an environment map in the original game, and the alpha of their texture says where it shows: in the puddles. There the painted grey goes away, the mud under the water is dark, and the water mirrors with the angle what the picture of the frame before shows: clouds, houses, vehicles. The mud round it is darker and shines a little. Dry levels have no such layer and do not change |
| `openbf2.gfx.enhanced.rockRelief` | 0 to 2 | 0 | tier 2020+ | Built 2026-12-23 (x64), not yet seen in the game. Rock looks rough, not smooth. The far map of the level is read as a height map where the ground is rock, and the stones get light and shade from the sun and the sky. The shape of the ground stays, so feet, vehicles and bullet holes stay where they are. The mean light stays |
| `openbf2.gfx.enhanced.grassShape` | 0, 1 | 0 | none (works with the original shaders too) | Built 2026-12-23 (x64), not yet seen in the game. Grass without polygons and rows. The grass meshes of the game are cards in a triangle or a star, all alike, on a square net. Now each mesh has eight versions with the cards moved, turned and bent a little, and the tufts are scattered. A wide card is cut into two to four pieces, each turned by up to 40 degrees, so no card shows as a long straight hedge (NOT BUILT YET). The same number of tufts, the same width and height of the grass, so it hides as much as before. Up to four times the triangles. Rows of planted crops, stones, rubbish and ferns stay as they are. The server and the bots do not use the places of single tufts |
| `openbf2.gfx.enhanced.grassTufts` | 0, 1 | 0 | tier 2020+, set before the map is loaded | Not built, not yet seen in the game. Free-standing tufts in place of the wide cards that show as lines. Each wide card is cut into narrow strips of its own picture, and three strips make one tuft with a narrow foot and tips that bend outward. The tufts stand scattered in loose clumps, each with a slightly different tone. They stand in still air with a weak movement, and the air of helicopters and explosions bends them without making them lower (`OpenBF2_AirFlow.hlsli`, needs `wind 1`). The side towards the sun is lighter. The same area of grass for each square metre (at most 6 % more), the same height, the same places on the density map, so grass hides as much as before. Stones, ferns, single plants and planted rows are drawn as with `grassShape 1`. More memory and triangles than before: a cell of grass has at most 40 000 vertices |
| `openbf2.gfx.enhanced.grassBlend` | 0 to 1 | 0 | tier 2020+, MSAA off | NOT TESTED YET in this form. The foot of the grass (16 cm) goes over into the colour of the ground that is drawn at that place, with its light and shade, so no hard dark lines show under the grass. For this the grass is drawn after the colours of the ground and the roads (in the original it comes between the light and the colours of the ground: the first version of this switch read black there and made the foot dark). The alpha is not touched. One more half-size copy of the picture for each frame, and the ground under the grass is worked out too |
| `openbf2.gfx.enhanced.wind` | 0, 1 | 0 | tier 2015+, distant trees 2020+ | plants and water react to moving air. The maps of the game have no wind, so there plants stand nearly still. Explosions push them. NOT BUILT, NOT TESTED YET: the air of a turning rotor falls, runs away over the ground in rings and gets weak with the height of the helicopter; it bends grass, bushes and trees, and on water it makes rings of short waves, white streaks and spray (tier 2020+). Engine off = no air. A jet that passes low pulls a gust behind it. Rotors and jets count within the shadow distance. With a wind on the map (`openbf2.wind.*`) gusts move over grass and trees, the shadow of a tree moves with it, and all players see nearly the same gusts. A soldier in grass is hidden as before (calculated: at most 1.5 points of 100 less on average, in thin grass) |
| `openbf2.gfx.enhanced.surface` | 0, 1 | 0 | tier 2020+, table of materials, set it before the level loads | BUILT 2026-12-24, NOT TESTED YET with the table. The sun highlight of houses and vehicles follows roughness and metal: concrete and brick shine less, sheet metal and tiles have a small bright spot. Houses and vehicles take the values from `objects/surface.csv` (made by `gen-surface.py`; all values are estimates from the material ids of the original collision meshes). Put it in a zip and mount it on `Objects` in `ClientArchives.con`. Without the zip the picture does not change |
| `openbf2.gfx.enhanced.surfaceRoughness` | 0 to 1 | 0 | `surface 1` | one roughness for all materials, for tests: 0.2 = smooth, 1 = rough, 0 = use the table |
| `openbf2.gfx.enhanced.surfaceMetal` | 0 to 1 | 0 | `surface 1` | one value for all materials, for tests: 1 = the highlight has the colour of the surface |
| `openbf2.gfx.enhanced.roundEnds` | 0, 1 | 0 | tier 2020+, the table `objects/roundends.csv` in a mounted archive, set it before the level loads | Not built, not seen in the game. The flat end of a sandbag wall cuts through the middle of the bags; inside the listed range of the texture the normal bends outwards and the edges get a little darker. The mean light of the face stays. One line for each material: `<mesh name>,<material>,<u0>,<u1>` |
| `openbf2.gfx.enhanced.parallax` | 0, 1 | 0 | tier 2020+, height maps, set it before the level loads | BUILT 2026-12-24, NOT TESTED YET. Depth in flat walls and in the ground. A wall needs `<normal map>_h.dds` (height in the alpha channel, white = high, with all mip levels) and a line `name,ratio` in `objects/heightmaps.csv` or `common/heightmaps.csv`; with the expansion the table is `heightmaps-xpack.csv`. Vehicles get depth in dents, plates and bolts in the same way, from `<normal map>_h.dds` or `<normal map>_h_est.dds`. Roads get depth too: `<picture of the road>_h.dds` beside the picture and a line with the name of the picture. Most roads show two pictures on top of each other; the one that is seen most gives the depth, at most 8 cm. Put them in a zip and mount it on `Objects` in `ClientArchives.con`. Without the zip the walls and the ground do not change. 2026 realistic with `realLight 1`: small bullet holes have depth too, so the light falls into them from the right side; they need no file It also finds out for each pixel which way the texture runs: where a texture is mirrored and the mesh does not say so (airstrips, stone walls, corrugated iron, rails) the bumps were lit from the wrong side. |
| `openbf2.gfx.enhanced.parallaxStrength` | 0 to 4 | 1 | `parallax 1` | 1 = the true height in the table |
| `openbf2.gfx.enhanced.parallaxShadow` | 0 to 1 | 0.8 | `parallax 1`, 2026 realistic | Built 2026-12-23 (x64), this form not yet seen in the game. The relief of walls and ground throws small shadows of its own |
| `openbf2.gfx.enhanced.modelNormals` | 0, 1 | 0 | tier 2015+, the table `objects/modelnormals.csv` in a mounted archive, set it before the level loads | Built 2026-12-23 (x64), not yet seen in the game. Hand weapons and wrecks get a normal map that lies in the game files but that their model does not name, so light falls on their dents, screws and grips. One line for each: `<name of the colour map>,<path of the normal map>`. The model needs tangents. With `parallax 1` a height map of that normal map counts too. A second table, `objects/normals-turned.csv` (`<normal map>,r`), names the normal maps of vehicles that have red the other way round; the shaders of tier 2026 turn it back |
| `openbf2.gfx.enhanced.softShadows` | 0, 1 | 0 | tier 2020+ | Built 2026-12-23 (x64), this form not yet seen in the game. The edge of a sun shadow on ground and houses is sharp at the foot of a thing and gets wider with the distance to it, at most 0.3 m. Shadows on vehicles and soldiers keep their width, but lose the steps of the shadow map (NOT BUILT YET) |
| `openbf2.gfx.enhanced.softShadowsStrength` | 0 to 2 | 1 | `softShadows 1` | width of the edge |
| `openbf2.gfx.enhanced.waterMirror` | 0, 1 | 0 | tier 2020+, `water 1`, MSAA off | Built 2026-12-23 (x64), this form not yet seen in the game. Calm water mirrors what stands on its banks and is in the picture |
| `openbf2.gfx.enhanced.waterMirrorStrength` | 0 to 1 | 1 | `waterMirror 1` | how strong |
| `openbf2.gfx.enhanced.water` | 0, 1 | 0 | tier 2010+ | the water file of this branch for the original maps |
| `openbf2.gfx.enhanced.waterFresnel`, `.waterGlitter` | 0, 1 | 0 | `water 1` | reflection by angle, sun glitter. In the 2026 zips the share of the reflection is the mean over ripples, so far water is not a mirror (Built 2026-12-23 (x64), this form not yet seen in the game). A change makes the game compile its effects again |
| `openbf2.gfx.enhanced.waterDepthColor` | 0, 1 | 0 | tier 2020+, `water 1`, MSAA off | Built 2026-12-23 (x64), this form not yet seen in the game. Each pixel knows how much water lies over the bottom. The bottom takes the colour of the water and is gone at about 3 metres, the same depth as in the light maps of the original game. The water ends softly on the bank and round poles, and ripples bend the picture of the bottom. 2026 realistic: the ripples draw bright lines of sunlight on a shallow bottom. Deep water keeps a colour near the one of the map. A change makes the game compile its effects again |
| `openbf2.gfx.enhanced.waterFoam` | 0 to 1 | 0 | tier 2020+, `water 1` | Built 2026-12-23 (x64), this form not yet seen in the game. Waves run to the shore, break and leave foam with round holes. The depth comes from the height map of the level, so the foam stays in place when the camera moves. Full waves on Wake Island, Operation Clean Sweep, Gulf of Oman and Sharqi Peninsula; a thin line of foam on lakes and rivers, also on the rivers of a level with a sea. Quays and bridges are not in the height map, so there is no foam at them. The surface of the water does not change. The ground beside the water is wet: darker, with a shine at a flat angle (0.45 m high at the sea, 0.15 m at lakes and rivers). |
| `openbf2.gfx.enhanced.waterWake` | 0 to 1 | 0 | `water 1`, normal water shader | Written 2026-12-24, not built and not seen in the game. Foam and waves behind boats for 14 seconds, at most 4 boats. The way of a boat comes from the vehicles that are drawn (`Geom/EnhancedWake.cpp`); the particle effects of the original stay. The waves are only in the normal: the water surface does not move. |

The wind, wave and current commands (`openbf2.wind.*`, `openbf2.water.*`, `openbf2.physics.wind*`) come from the real water branch. They are all off by default: [real water](real-water.md).

`openbf2.gfx.enhanced.windTime` is written by the game itself. Do not set it.

These commands exist, but nothing uses them yet. They have no effect:
`openbf2.gfx.enhanced.shadowTerrain`, `.shadowUndergrowth`, `.hdr`, `.heatHazeScreen`, `.effectLightGlow`, and `openbf2.gfx.sm6`.

Two things have no switch of their own. With `volumetricFog 1` and 2026 realistic, thin dust near the camera shows the rays of the sun (amount for each map: column `dust` in `realistic-maps.csv`).
With `realLight 1` and 2026 realistic, smoke is lit like a ball by the sun and the sky of the map. Neither is built yet. Smoke hides as much as before.

Values typed in the console are not saved. Put them in the [client settings file](tutorial-client-settings-file.md). Ready files with all effects of 2026 realistic and of 2026 faithful are in [content/dx12-enhanced](content/dx12-enhanced/requirements.md).

## Where it is in the code

| Part | Files |
| --- | --- |
| Switches and console names | `Platform/Gfx11/EnhancedSwitches.h`, `RendDX9/RendererConsole.cpp` |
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

### Sun shadow map of a level

`volumetricFog` with 2026 realistic reads `objects/sunshade/<level>.sunshade` or `common/sunshade/<level>.sunshade` from a mounted archive. It holds the shade of hills, houses and trees, ray traced beforehand.
With the switch `farShade`, plants and things without a light map read the same file beyond the reach of the sun map (230 to 280 m).
Without this file the fog uses the shadow map of the level as before. Built 2026-12-23 (x64), this form not yet seen in the game. All numbers are little endian:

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
from the sun shadow maps above. Built 2026-12-23 (x64), this form not yet seen in the game. All numbers are little endian:

| Bytes | Content |
| --- | --- |
| 0 to 7 | `SUNGRD01` |
| 8 to 15 | two int32: texels in x and in z, 64 to 16384 |
| 16 to 27 | three float: lowest x and lowest z (corner of the first texel), metres per texel |
| 28 to 39 | three float: direction to the sun (x, y, z), at most 6 degrees from the sun of the level |
| 40 to 47 | not used |
| from 48 | one byte per texel, x first, the row with the lowest z first: share of the sun that reaches the ground, 255 = all, mean over the texel, without the slope of the ground |

Memory on the graphics card for a level of 2 km: 22 MB with texels of 0.5 m, 89 MB with 0.25 m.

### New light maps of the objects of a level

`objectLight` with 2026 realistic reads `objects/lightmaps-new/<level>.objmaps.csv` and the pages `objects/lightmaps-new/<level>_objlight-K.dds` from a mounted archive. A new page takes the place of
the original page: same texture slot, no more constants. Built 2026-12-23 (x64), this form not yet seen in the game. An archive that is mounted at `Objects` must have the names without `objects/`: `lightmaps-new/<level>.objmaps.csv`.

| File | Content |
| --- | --- |
| `.objmaps.csv` | one line for each light map of the original level. The heading names the columns; needed are `mesh`, `key` (LOD + 10 * geometry, 10 and up = destroyed), `x`, `y`, `z` (place in the world, metres), `new_page` (0 to 15), `new_u`, `new_v`, `new_width`, `new_height` (parts of the page). `bounce_scale` may be there too: the light that a full blue stands for, the same number in every line, 1 = sun and sky on open level ground |
| `_objlight-K.dds` | page K, BC3 (DXT5) with mip levels. No dot before `objlight`: the texture loader takes a second dot for an extension and does not find the file. Alpha = part of the sun disc that is seen, green = light of the sky, 1 = open level ground (the angle to the wall counts already), red = lamps as in the original light map, blue = root of (light that comes back from ground and walls / `bounce_scale`), brightness only. Every place needs a rim of repeated texels |
| `.objbreak` | not needed. The light round things that can be destroyed, without the thing, in tiles of 64 x 64 texels: `OBJBRK02`, int32 objects; for each object int32 number (column `object` of the table, with `breaks` = 1) and int32 tiles; for each tile int32 kind, page, x, y in texels, and its bytes. Kind 0 = a page, BC3 with 5 mip levels, 5456 bytes. Kind 2 = the ground shadows (`.sunground`), 4096 bytes |

When a bridge or a fence with a wreck of its own is destroyed, its tiles go into the textures, 48 tiles per picture, and the old ones come back when it is repaired. Where two things are destroyed, the
brighter light counts. A thing without a wreck, which the game only hides, leaves its shade behind. The bounce light and `.sunshade` do not change.

Water (`objects/water/`) and the maps of the expansion keep their original light maps, also when the table names them: their shaders read the original channels. When a page or a column is missing, the level keeps all of its original light maps, and the
renderer log says why.

### Bounce light of a level

`realLight` with 2026 realistic reads `objects/bounce/<level>.bounce` or `common/bounce/<level>.bounce` from a mounted archive. It says for a grid of places how much sky they see and how much light
comes back from ground and walls. Ground, roads, houses, vehicles, soldiers and grass use it in place of the light of the sky. Without this file they use the light maps of the level as before.
A second file beside it, `<level>.groundlight`, is optional: the light on the ground itself every 0.5 m, for the ground, the roads and the grass. Without it they use the points of the first file, which are 2 m
apart, and some light leaks in under bridges and in sheds. It must be made for the same grid. NOT TESTED YET.
BUILT 2026-12-24, NOT TESTED YET. All numbers are little endian:
Built 2026-12-23 (x64), this form not yet seen in the game. All numbers are little endian:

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
the still things of the level, and a list that says which places serve each 8 m of ground. NOT BUILT, NOT TESTED YET. All numbers are little endian:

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

x comes first, then z, then the layer.

The game thread writes plain data only. All Direct3D calls are made on the thread that draws.

## What was tested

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

Not tested: other maps, tiers 2010 to 2020 in the game, expansion maps, Direct3D 11, a long game, MSAA. Cloud shadows, warm haze and depth of field ran in the crash test only; nobody has judged the picture.
The public copy of this branch (`wip/maple`) leaves out test code and has not been compiled by itself.

## Known faults and limits

- Seen on Fushe Pass on 2026-12-23 with `realLight 1`, `exposure 1` and `skyDirection 1`; fixed and built 2026-12-23 (x64), this form not yet seen in the game: pink ground and concrete, brown shade sides of houses, corrugated iron with half the
  relief of the original, sunny ground nearly white. The ground and the roads take over the green of a level whose original light is green (first all things did, and walls and trees on Fushe Pass were 10 % too green); the shade side of a wall gets light of the sky from the ground before it; bumps
  are never much weaker than in the original game; and `exposure` measures the brighter part of the picture (from the 40th to the 95th percent), not all of it.
- Seen on Songhua Stalemate on 2026-12-23, fixed, but not run yet: fog towards the sun was grey and had lost its blue. `exposure` closes the eye less now, `localExposure` only takes back what the eye
  has opened, and the warm tone of `postPolish` leaves bright things alone that are bluish (sky, fog).
- Seen on Operation Clean Sweep and Daqing Oilfields on 2026-12-23, fixed, but not run yet: from inside a hangar the runway was four times as bright as from outside, and beside a tank on a grey day the picture
  was bright and flat. The eye opened to the most in both places. Now it opens a little for dark ground outside, far only inside houses, and `localExposure` takes most of that back from sunny places.
- Fixed after the runs of 2026-12-23, but not run yet: brightness of `volumetricFog`, blurred hills at 50 to 150 m, white leaves towards the sun, dark corners, dark patches on the ground, weak `wind`, light of explosions on grass.
- Fixed and built 2026-12-23 (x64), this form not yet seen in the game: crossings and road pieces are houses to the game (`objects/roads/`), not part of the road of the map. They had the original shader, so they did not follow `realLight`,
  cloud shadows and `manyLights`, and stood out against the road beside them. They now have the same light as the ground.
- The first start with a tier prepares about 1350 shaders in the loading screen. This took three to four minutes. Later starts take about one minute to the first picture. The same happens again after a change of a water switch.
- `BF2.exe` and `RendDX9.dll` must come from the same commit. A mix can crash.
- The first explosion after start-up compiles a shader. The picture can stop for a moment.
- The three night maps of the expansion (Devil's Perch, Leviathan, Night Flight) use the shaders of the expansion: only the flash lights of `effectLights`, the look of walls and the ground, and no new light. Leaves, vehicles and soldiers stay original there. The five day maps (Ghost Town, Iron Gator, Mass Destruction, Surge, Warlord) use the shaders of the original game, so they get everything, with light values of their own. Not tested yet.
- Turning an effect switch off and on again while a fire burns can leave its light for up to 10 minutes.
- Mount one tier zip at a time. Two give a mix.
- The macOS and Linux clients, and the option `BF2_GFX_SEAM=ON`, do not build from this branch.
