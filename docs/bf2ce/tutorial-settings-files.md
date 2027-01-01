# Tutorial: the settings files

bf2cebase has two optional settings files. Both are loose text files inside your mod folder. Each line is a
console command. Lines that start with `rem` are comments. Retail Battlefield 2 does not read them.

| File | Read by | When |
| --- | --- | --- |
| `mods/<mod>/settings/openbf2-serversettings.con` | dedicated server | at start, after `ServerSettings.con` |
| `mods/<mod>/settings/openbf2-clientsettings.con` | client | after `Init.con`, and again after every level load |

`<mod>` is the folder you start with `+modPath`, for example `bf2ce-base`. The files in
`mods/bf2ce-base/settings/` are examples with every line commented out except the two server lines below.
The client file wins over values typed in the console and over the `OPENBF2_*` environment variables.
A missing file is not an error. The files are not in a zip, so the content check does not see them.

## Client file: `openbf2-clientsettings.con`

Put it in the `settings` folder of the mod you start. Remove `rem ` in front of a line to use it. The value
shown is the default.

| Command | Default | What it does |
| --- | --- | --- |
| `openbf2.fineMouse 0\|1` | 1 | Finer mouse steps (1/2048). Needs a server that offers them. 0 forces the retail steps of 0.01. |
| `openbf2.rawMouse 0\|1` | 0 | Raw Input mouse instead of DirectInput. Applied at the next focus change or level load. |
| `openbf2.hud.pointer.perFrame 0\|1` | 1 | The HUD pointer moves every frame. 0 = retail, once per tick. |
| `openbf2.hud.pointer.screenPixels 0\|1` | 1 | One mouse count moves the pointer one screen pixel. 0 keeps the retail travel. |
| `openbf2.hud.pointer.speed <f>` | 1.0 | Pointer speed. |
| `openbf2.effects.bloodSync 0\|1\|2` | 2 | Blood and flinch for your hits. 0 retail (at once, on the tick position). 1 at once, on the drawn model. 2 wait for the server. |
| `openbf2.audio.directChannels 0\|1` | 1 | Music and 2D sounds skip HRTF (OpenAL Soft only). |
| `openbf2.anim.proneTransitionFix 0\|1` | 1 | No pose flash when getting up from prone. |
| `openbf2.gfx.useModShaders 0\|1` | 0 | Shader sets of the mod: day, night, or one named by the map. See [shader sets](tutorial-shader-sets.md). Used from the next level load. |
| `openbf2.gfx.lowLatency 0\|1` | 0 | Less delay from the mouse to the picture when the graphics card is the slow part (DX12). |
| `openbf2.gfx.coarseShading 0-3`, `coarseSmoke 0-3`, `coarseWater 0-3` | 0 | Coarser shading where it is hard to see (DX12, a card with variable rate shading tier 2). |
| `openbf2.gfx.hdr 0\|1` | 0 | HDR10 on a screen that has it (DX12). HDR must be on in Windows. |
| `openbf2.gfx.hdrWhite <nits>`, `hdrBrightest <nits>` | 0 | With `hdr 1`: the brightness of white and of the brightest light. 0 = what Windows and the screen say. |
| `openbf2.gfx.smokeLayers 0\|1` | 0 | No light for smoke that is hidden behind smoke (DX11, DX12, shaders of 2020 and later). |
| `openbf2.gfx.smokeCorners 0\|1` | 0 | The same smoke with less work for the card: the empty corners are not drawn. Set it before the map loads. |
| `openbf2.gfx.smokeLightMap 0\|1` | 0 | The same smoke with much less work for the card: its light is worked out once for each picture (DX11, DX12, realistic shaders of 2026). |
| `openbf2.gfx.particleFast 0\|1` | 0 | The same smoke with less work for the processor. |
| `openbf2.gfx.particleRoom 1-16` | 1 | Room for so many times more smoke in a level. Set it before the map loads. All players of a server should have the same value. |
| `openbf2.gfx.lodSteady 0\|1` | 0 | No flicker of a thing that stands exactly at a limit between two models. |
| `openbf2.gfx.hideCovered 0\|1` | 0 | Objects behind houses and hills are not drawn (DX11, DX12). |
| `openbf2.gfx.depthFirst 0\|1` | 0 | Less work for a slow graphics card with the shaders of 2026: it does not shade what is covered later. Costs a little time of the processor (DX11, DX12). Set it before the map loads. |
| `openbf2.gfx.bindless 0\|1\|2` | 0 | New, not tried in the game yet. Does something only with DX12, the speed set (`+dx12 2`) and a shader set for shader model 6: less work for the processor, same picture. 1 = textures by number, 2 = also many draws in one command. Set it before the map loads; then 1 and 2 can be changed at any time. |
| `openbf2.gfx.steadyShaders 0\|1` | 0 | 9 to 11 percent more FPS in tests on three levels. The settings file of 2026 Realistic sets 1. Does something only with DX12 and a shader set for shader model 6: less work for the graphics card, same picture. The game makes extra shaders in the background, so the gain comes after a minute or more the first time on a level. |
| `openbf2.gfx.drawLater 0\|1` | 0 | Only with DX12. 1: the game does not stop while the driver prepares a new shader. The thing is left out and appears when it is ready, so something can be missing for a moment after a level load. |
| `openbf2.gfx.autoLod 0-16` | 0 | Lighter lists for heavy models; the number is the largest error in pixels, 0.5 is good. Set it before the map loads. |
| `openbf2.gfx.autoLodTriangles <n>` | 2000 | From how many triangles a material counts as heavy. |
| `openbf2.gfx.textureFit 0\|1` | 0 | Very large textures start one step smaller when they do not fit into the memory of the card. 64 and more = this many MB, for tests. Set it before the map loads. |
| `openbf2.gfx.dx12Textures 0\|1` | 1 | DX11 and DX12 take `<texture>_dx12.dds` (BC7 and other [new formats](dx12-textures.md)) when it lies beside a texture. Set it before the map loads. |
| `openbf2.gfx.heightMaps 0\|1` | 0 | Height maps beside the textures are loaded for shaders that read them (DX11, DX12). Set it before the map loads. |
| `openbf2.renderer.pipScope 0\|1` | 0 | Only the lens of a scope zooms, not the whole screen. The weapons and the other switches: [PiP scope](../pip-scope.md). |
| `openbf2.input.spreadMouseTicks 0\|1` | 1 | Spreads mouse movement evenly over ticks. Not in the example file; the command exists. |

Shader tiers, only with the DX11/DX12 renderer and a tier zip (see [the feature page](dx12-enhanced.md); 0 = original path):

| Command | Default | What it does |
| --- | --- | --- |
| `openbf2.gfx.enhanced.quality 1..4` | 3 | 1 = low, 2 = medium, 3 = high, 4 = finer, for strong cards. Changes the costly effects of the 2026 zips together. Put it in the last part of the file: a single switch below it counts on top. |
| `openbf2.gfx.enhanced.qualityShadows -1..4` | -1 | Sun shadows near you. -1 = as `quality` says, 0 = off, 1 to 4 as there. |
| `openbf2.gfx.enhanced.qualityLampShadows -1..4` | -1 | Shadows in the light of lamps, fires and explosions. -1 = as `quality` says, 0 = off, 1 to 4 as there. |
| `openbf2.gfx.enhanced.qualityContactShade -1..4` | -1 | Soft shade in corners and under things (ambient occlusion). -1 = as `quality` says, 0 = off, 1 to 4 as there. |
| `openbf2.gfx.enhanced.qualityFog -1..4` | -1 | Sun rays and light in the fog. -1 = as `quality` says, 0 = off, 1 to 4 as there. |
| `openbf2.gfx.enhanced.qualityReflections -1..4` | -1 | Mirror pictures in glass, metal and roads. -1 = as `quality` says, 0 = off, 1 to 4 as there. |
| `openbf2.gfx.enhanced.qualityWater -1..4` | -1 | The surface of the water. -1 = as `quality` says, 0 = off, 1 to 4 as there. |
| `openbf2.gfx.enhanced.qualitySurfaces -1..4` | -1 | Depth and fine grains in walls and things close by. -1 = as `quality` says, 0 = off, 1 to 4 as there. |
| `openbf2.gfx.enhanced.qualityGround -1..4` | -1 | Puddles, relief and pattern of the ground. -1 = as `quality` says, 0 = off, 1 to 4 as there. |
| `openbf2.gfx.enhanced.qualitySmoke -1..4` | -1 | Light and shade of smoke and dust. -1 = as `quality` says, 0 = off, 1 to 4 as there. |
| `openbf2.gfx.enhanced.qualityGlobalLight -1..4` | -1 | The light that ground and walls send back. -1 = as `quality` says, 0 = off, 1 to 4 as there. |
| `openbf2.gfx.enhanced.manyLights 0\|1` | 0 | Up to 256 lights on all surfaces. Tier 2015+. |
| `openbf2.gfx.enhanced.effectLights 0\|1` | 0 | Explosions and fires give light. Needs `manyLights 1`. |
| `openbf2.gfx.enhanced.weaponLights <0-256>` | 0 | Shots of ordinary weapons give light. The number is the largest number at one time, nearest first. Needs `manyLights 1`. |
| `openbf2.gfx.enhanced.tracerLights <0-256>` | 0 | A weak light flies with tracers. Same meaning of the number. Needs `manyLights 1`. |
| `openbf2.gfx.enhanced.lightFalloff 0\|1` | 0 | Softer edge of each light. Needs `manyLights 1`. |
| `openbf2.gfx.enhanced.lightLimit <1-1024>` | 1024 | Most lights in one picture. 1024 = no limit. |
| `openbf2.gfx.enhanced.lampShadow <n>` | 0 | Walls stop the light of lamps and fires. -1 = all lights, 0 = off, a number = at most so many, the nearest first. Tier 2026, both versions. Needs `manyLights 1`. |
| `openbf2.gfx.enhanced.lampShadowSoft 0\|1\|2` | 0 | Soft edges of these shadows, by the width of the light. 2 = cheaper, a little rougher. |
| `openbf2.gfx.enhanced.lampShadowQuick <n>` | 0 | Walls stop the light of explosions, shots, rockets and new fires too. -1 = all, 0 = off, a number = at most so many new pictures in one frame. Needs `lampShadow`. |
| `openbf2.gfx.enhanced.lampShadowMoving <n>` | 0 | Soldiers and vehicles throw a shadow in the light of each lamp. -1 = all lamps, 0 = off, a number = at most so many. Needs `lampShadow`. |
| `openbf2.gfx.enhanced.lampContact 0..1` | 0 | The last half metre of these shadows: boots, wheels and kerbs stand on the ground. Needs `manyLights`. Tier 2026 realistic. |
| `openbf2.gfx.enhanced.lampShadowSize 128\|256\|512` | 256 | Finer edges of these shadows, more memory on the graphics card. |
| `openbf2.gfx.enhanced.lightFadeMeters <m>` | 0 | Lights fade out at this distance. 0 = no fade. |
| `openbf2.gfx.enhanced.shadowOvergrowth 0\|1` | 0 | Trees get the moving sun shadow. Tier 2015+. |
| `openbf2.gfx.enhanced.bloom 0\|1` | 0 | Bright spots glow a little. Tier 2015+. |
| `openbf2.gfx.enhanced.bumpLight 0\|1` | 0 | Bricks, vehicles and soldiers in the shade are lit from where the light really comes. Needs `realLight 1`. Tier 2026 realistic. |
| `openbf2.gfx.enhanced.bounceFine 0\|1` | 0 | Finer light in and near houses, from the file `NAME.bounce2` of the level. Needs `realLight 1`. Tier 2026 realistic. The settings file of 2026 realistic sets 1. |
| `openbf2.gfx.enhanced.bounceSky 0\|1` | 0 | Better light on surfaces that face up where houses and hills hide a part of the sky. Needs `bounceFine 1`. Tier 2026 realistic. |
| `openbf2.gfx.enhanced.bounceDirections 0\|1` | 0 | Light from ground and walls comes from the right sides in and near houses, from the file `NAME.bounce3` of the level. Needs `bounceFine 1`. Tier 2026 realistic. |
| `openbf2.gfx.enhanced.skyShine 0..2` | 0 | The sky shows in roads, sheet iron, windows, vehicles and weapons at a flat angle. 1 = as in nature. Needs `realLight 1`. Tier 2026 realistic. |
| `openbf2.gfx.enhanced.streetMirror 0..1` | 0 | Houses and cars show in windows, roads and metal. Needs `skyShine`. Tier 2026 realistic. |
| `openbf2.gfx.enhanced.localMirror 0\|1` | 0 | Shiny things mirror the place where they stand, from pictures made beforehand. Needs `skyShine` and a file of the level. Tier 2026 realistic. |
| `openbf2.gfx.enhanced.skyMirror 0\|1` | 0 | Glass, metal, water and puddles mirror the sky with its clouds as it is now, not the old reflection maps. Needs `realLight`. Tier 2026 realistic. |
| `openbf2.gfx.enhanced.handShade 0..1` | 0 | The weapon in your hands throws shadows on itself and on the hands. Tier 2026 realistic. |
| `openbf2.gfx.enhanced.closeDetail 0..1` | 0 | Walls, ground, roads, vehicles and weapons close to the eye get fine grains instead of a blur. Tier 2026, both versions. |
| `openbf2.gfx.enhanced.groundRelief 0..1` | 0 | Ground and roads: how much made-up shape they show (height maps, grains, lit stones, contrast). 0 = the plain picture of the original game. Tier 2026, both versions. |
| `openbf2.gfx.enhanced.roundEnds 0\|1` | 0 | The flat ends of sandbag walls get the light of a round sack. Needs the zip with `objects/roundends.csv`. Read when a level loads. |
| `openbf2.gfx.enhanced.modelNormals 0\|1` | 0 | Light falls on the dents, screws and grips of hand weapons and wrecks. Needs the zip with `objects/modelnormals.csv`. Read when a level loads. |
| `openbf2.gfx.enhanced.skyDetail 0..1` | 0 | Clouds with fine edges instead of soft stains. Tier 2026, both versions. |
| `openbf2.gfx.enhanced.localExposure 0..1` | 0 | A dark room and the sunny street outside its door show at the same time. Needs `exposure 1`. Tier 2026 realistic. |
| `openbf2.gfx.enhanced.localExposureIndoors 0..1` | 0 | 1 = shade is made lighter only while you are in a house or in the shade under a roof. In the open it stays dark. Needs `localExposure`. |
| `openbf2.gfx.enhanced.glare 0\|1` | 0 | Bright light spreads as in the eye, with a real disc of the sun. Takes the place of bloom. Tier 2026 realistic. |
| `openbf2.gfx.enhanced.glareStrength <0-2>` | 1 | How strong the glow of `glare` is. 1 = as in the eye. Needs `glare 1`. |
| `openbf2.gfx.enhanced.sunMap 0\|1` | 0 | Sharp sun shadows of houses, walls and trees on everything within 280 m. Tier 2026 realistic, there also inside smoke and dust; tier 2026 faithful: on houses, ground, grass and trees. |
| `openbf2.gfx.enhanced.hillShade 0\|1` | 0 | Mountains keep the sun off aircraft, vehicles, soldiers, trees, smoke and fog. Tier 2026. |
| `openbf2.gfx.enhanced.sunMapSize 2048\|4096\|8192` | 4096 | Finer shadows, more memory on the graphics card. |
| `openbf2.gfx.enhanced.thingShadows 0\|1` | 0 | Small sharp shadows of soldiers and vehicles on themselves and on the ground within about 100 m. Needs `sunMap 1`. Tier 2026 realistic. |
| `openbf2.gfx.enhanced.ownHandShadow 0\|1` | 0 | Your own first-person hands and weapon throw a shadow on the world. 0 = off, as in the original game. Needs `thingShadows`. |
| `openbf2.gfx.enhanced.ownBodyShadow 0\|1` | 0 | In first person the whole body of your own soldier throws a shadow on the world. Hands and weapon stay out. 0 = off, as in the original game. Needs `thingShadows`. |
| `openbf2.gfx.enhanced.compute 0\|1` | 0 | Only for speed, the picture stays the same. Direct3D 12 only. Realistic sets 1: about 15 percent more FPS in thick smoke at 4K. |
| `openbf2.gfx.enhanced.sunMapQuick 0\|1` | 1 | Only for speed, the picture stays the same. 0 = to compare. |
| `openbf2.gfx.enhanced.objectLight 0\|1` | 0 | New, finer light maps for walls, roofs and bridges. Tier 2026 realistic, needs the zip with the files. Read when a level loads. About 350 MB more memory on the graphics card. |
| `openbf2.gfx.enhanced.tracedLamps 0\|1` | 0 | Night levels: 1 = walls get the direct light of lamps from ray traced light maps, where the level has such files. 0 = as in the original light maps. Needs `objectLight 1`. |
| `openbf2.gfx.enhanced.depthLift 0\|1` | 0 | Less flicker where a window frame, a sign or dirt lies on a wall, where pieces of a fence overlap, and where the ground comes through a runway. Set it before the level loads. Tier 2020+. |
| `openbf2.gfx.enhanced.postPolish 0\|1` | 0 | Light sharpening, less banding. Tier 2015+. |
| `openbf2.gfx.enhanced.sharpness 0..1` | 0 | How sharp the picture is. 0 = as the zip is tuned. Needs `postPolish 1`. |
| `openbf2.gfx.enhanced.colourTone 0..1` | 1 | Warm tone in light parts, cool in dark parts. 0 = none. Needs `postPolish 1`. |
| `openbf2.gfx.enhanced.heatHaze 0\|1` | 0 | Hot air over fires, burning wrecks and exploding vehicles, not over grenades and bombs. Tier 2015+. |
| `openbf2.gfx.enhanced.heatHazeBarrel 0\|1` | 0 | Hot air over weapon barrels that have fired much. Needs `heatHaze`. |
| `openbf2.gfx.enhanced.heatHazeExhaust 0\|1` | 0 | Hot air behind the engines of helicopters, jets and tanks. Needs `heatHaze`. Tier 2020+. |
| `openbf2.gfx.enhanced.heatHazeStrength 0.1..4` | 1.6 | How far hot air moves the picture. 1 = weaker. Needs `heatHaze`. |
| `openbf2.gfx.enhanced.barrelGlow 0..1` | 0 | A barrel that is too hot glows dull red in the dark. 2026 realistic, MSAA off. |
| `openbf2.gfx.enhanced.shockwave 0\|1` | 0 | The shock wave of an explosion bends the light for a moment. More radius and damage in the weapon file makes it larger, stronger and longer. Dry ground close by throws up dust. Tier 2020+. |
| `openbf2.gfx.enhanced.shockwaveStrength 0.1..4` | 1.6 | How far a shock wave moves the picture. 1 = weaker. Needs `shockwave`. |
| `openbf2.gfx.enhanced.lodFade 0\|1` | 0 | Houses and vehicles change softly to their simpler shape at a distance, with the same shading. Zip "2026 realistic". |
| `openbf2.gfx.enhanced.mirror 0\|1` | 0 | Shiny vehicles, windows and metal show the surroundings more clearly. Tier 2020+. |
| `openbf2.gfx.enhanced.ssao 0\|1` | 0 | Contact shadow where things touch. Tier 2020+, MSAA off. |
| `openbf2.gfx.enhanced.smokeShade 0..1` | 0 | Smoke and dust throw a soft shadow of the sun. 0.6 = half as dark as the shadow of a vehicle, 2 = as dark as calculated. 2026 realistic. Needs `bounceLight 1`. |
| `openbf2.gfx.enhanced.smokeAir 0..1` | 0 | Dark rays in fog and dust behind smoke. 2026 realistic. Needs `volumetricFog 1`. |
| `openbf2.gfx.enhanced.fogDetail 0\|1\|2\|3` | 2 | How exactly light in fog, dust and sun rays is worked out. 0 cheapest (used by 2026 realistic), 2 exact, 3 finer. |
| `openbf2.gfx.enhanced.bounceDetail 0\|1\|2\|3` | 2 | How exactly light and shade between things near each other is worked out. 0 cheapest (used by 2026 realistic; no short shade of grass), 2 exact, 3 finer. |
| `openbf2.gfx.enhanced.sunShadowDetail 0\|1\|2\|3` | 2 | Edges of sun shadows. 1 cheaper far away, 0 cheaper everywhere, 2 as before. |
| `openbf2.gfx.enhanced.mirrorDetail 0\|1\|2\|3` | 2 | How exactly surfaces mirror the street and rooms. 0 cheapest (used by 2026 realistic; dull surfaces mirror only sky and rooms), 2 exact, 3 finer. |
| `openbf2.gfx.enhanced.vehicleShade 0..1` | 0 | Soft dark shade on the ground under and beside vehicles. 2026 realistic. Needs `bounceLight 1`. |
| `openbf2.gfx.enhanced.softParticles 0\|1` | 0 | Smoke ends softly at the ground and at walls. Tier 2020+, MSAA off. |
| `openbf2.gfx.enhanced.smokeEffects 0\|1` | 1 | One switch for all smoke. 0 = smoke as in the original game; the switches of single smoke effects keep their values. |
| `openbf2.gfx.enhanced.smokeLight 0\|1` | 1 | Smoke and dust have a side in the sun and a side in the shade; 2026 realistic also shade of houses and light of the sky. 0 = the light of the original game. Tier 2020+. |
| `openbf2.gfx.enhanced.smokeLamps 0\|1` | 1 | Lamps, fires and explosions light smoke and dust. Tier 2015+. Needs `manyLights 1`. |
| `openbf2.gfx.enhanced.smokeBlown 0\|1` | 1 | Rotors and jets blow smoke and dust aside. 2026 realistic. Needs `wind 1`. |
| `openbf2.gfx.enhanced.wheelDust 0..1` | 0 | Dust from wheels and tracks rolls and has a light and a dark side. |
| `openbf2.gfx.enhanced.smokeShape 0..1` | 0 | The same for smoke grenades, smoke launchers and other large smoke. |
| `openbf2.gfx.enhanced.smokeLightFast 0\|1\|2` | 0 | Only for speed: 1 = lamps and fires light smoke at a few places of each picture and not in each pixel. 2 = shade of houses and light of the sky too (2026 realistic). Needs effects on High. |
| `openbf2.gfx.enhanced.sixWaySmoke 0\|1` | 0 | Lumps of smoke get light and shade from the real direction of the light, if the mod has light pictures for the smoke. It hides as much as before. Set it before the map loads. |
| `openbf2.gfx.enhanced.barrelSmoke 0..1` | 0 | A thin line of smoke from the barrel of an overheated weapon. The original game has none. MSAA off. |
| `openbf2.gfx.enhanced.redDotGlass 0..1` | 0 | Real glass in red dot sights: a weak tint, a weak mirror picture, a soft glow round the dot. Tier 2020+, MSAA off. |
| `openbf2.gfx.enhanced.scopeGlass 0..1` | 0 | Real glass in scopes that magnify: a weak tint, and a softer, darker rim. The middle and the reticle stay the same. Tier 2020+, MSAA off. |
| `openbf2.gfx.enhanced.bulletWake 0..4` | 0 | The trail that your own bullets leave in the air. Best in a scope, brightest towards a low sun. 1 = as calculated. Tier 2020+, MSAA off. |
| `openbf2.gfx.enhanced.groundHeat 0..4` | 0 | The air over ground in the sun trembles. 1 = as calculated, it shows in a scope. Tier 2020+, MSAA off. |
| `openbf2.gfx.enhanced.heatMirage 0..1` | 0 | Hot flat ground far away shows the sky, as water on a road. Tier 2020+, MSAA off. |
| `openbf2.gfx.enhanced.mapTemperature 42` | none | Only to try a value in the console, not for a settings file: how hot the level that runs now is, in Celsius, for `groundHeat` and `heatMirage`. 5 = no hot air, 35 = a hot day. Gone with the next level. The lasting value stands in [`client_dx12.zip` of the level](dx12-enhanced.md#heat-of-a-level). |
| `openbf2.gfx.enhanced.mapMirageMaterials sand/asphalt` | none | Only to try a value in the console, as above: which ground of the level shows a mirage, materials of the game by name or number. The renderer log lists the numbers of the level. |
| `openbf2.gfx.enhanced.sightBlur 0..2` | 0 | While you aim the front sight is sharp and the weapon gets softer towards the eye. 1 = as a real eye, 0 = off. Tier 2020+, MSAA off. |
| `openbf2.gfx.enhanced.dof 0\|1` | 0 | Very light depth of field. Tier 2020+, MSAA off. |
| `openbf2.gfx.enhanced.cloudShade 0\|1` | 0 | Slow cloud shadows over the land. Tier 2020+. |
| `openbf2.gfx.enhanced.radialFog 0\|1` | **1** | Fog by the real distance, so nobody sees farther at the sides of the picture. 2026. |
| `openbf2.gfx.enhanced.radialFogStrength 1..3` | 1 | More of this fog towards the sides of the picture. 1 = as much as in the middle at the same distance. The middle never changes. Needs `radialFog`. |
| `openbf2.gfx.enhanced.sunHaze 0\|1` | 0 | Warmer fog towards the sun. Tier 2020+, MSAA off. |
| `openbf2.gfx.enhanced.volumetricFog 0\|1` | 0 | Light and shade from the sun in the fog. Tier 2020+, MSAA off. |
| `openbf2.gfx.enhanced.clearAir 0..1` | 0 | 1 = clear air near you: no veil of dust over shade in the open. The fog far away stays, and so do beams of light in dark rooms. 2026 realistic, needs `volumetricFog 1`. |
| `openbf2.gfx.enhanced.godRays 0\|1` | 0 | Rays of the sun in dusty air: between houses, through trees, windows and hangar doors. 2026 realistic, needs `volumetricFog 1`, best with `sunMap 1`. |
| `openbf2.gfx.enhanced.water 0\|1` | 0 | The water file of the tier zip. Tier 2010+. |
| `openbf2.gfx.enhanced.waterFresnel 0\|1`, `.waterGlitter 0\|1` | 0 | Water: reflection by angle, sun glitter. Need `water 1`. |
| `openbf2.gfx.enhanced.waterDepthColor 0\|1` | 0 | Water gets darker with its depth and ends softly on the bank. Needs `water 1`. Not with MSAA. |
| `openbf2.gfx.enhanced.waterFoam 0..1` | 0 | Waves break on the shore and leave foam, and the sand beside the water is wet. Needs `water 1`. |
| `openbf2.gfx.enhanced.waterWake 0..1` | 0 | Boats leave foam and waves behind them. Needs `water 1`. |
| `openbf2.gfx.enhanced.groundTiling 0\|1` | 0 | Ground without a pattern that repeats. 2020 and 2026. Reads `common/groundpattern.csv`: `texture,mode`, mode `full` = may be moved and turned, `shift` = may be moved, `off` = lies still. |
| `openbf2.gfx.enhanced.lampDirection 0\|1` | 0 | Lamps of the map light forward in a wide cone, not the wall behind them. On night levels the housing of each lamp stops its light: none over a street lamp, none behind a flood light. 2026, with `manyLights 1`. |
| `openbf2.gfx.enhanced.nightShaders 0\|1` | 0 | Night levels get the shaders of the day, which know the light of a night. 2026, terrain quality above Low. Read when a level loads. |
| `openbf2.gfx.enhanced.nightBounce 0..1000` | 0 | Night levels: light of the lamps that ground and walls throw back. It adds at most this many times the light that a place has already. 0.5 = dark places stay dark, 1000 = as calculated. 2026 realistic, `nightShaders 1`, `globalLight 1` and a `.bounce` or `.bounce2` file. |
| `openbf2.gfx.enhanced.moonLight 0..1` | 0 | Night levels: weak light of the moon with shadows of houses, trees, soldiers and vehicles. Strength and colour come from the moon in the sky of each level; the number is how much of that is shown, 1 = all. A level can bring its own moon in `moon/<level>.moon.txt` of its `client_dx12.zip`. 2026 realistic, `nightShaders 1`, `sunMap 1`. |
| `openbf2.gfx.enhanced.nightSky 0.02..1` | 1 | Night levels: what is left of the even light of the sky on everything that no lamp lights, and of the sky, the fog and the sky in the water. 0.4 with `moonLight 0.1` = a dark night with a weak moon. Not with night vision. 2026 realistic, `nightShaders 1`. |
| `openbf2.gfx.enhanced.backgroundLight 0..1` | 1 | Light that comes from nowhere: the least light in houses by day, the even light in rooms at night, blue water under a roof. 0 = only sun, moon, sky, lamps and what they send back: closed rooms get really dark. 2026 realistic, a level with the light files. |
| `openbf2.gfx.enhanced.lampSeen 0, 1..2` | 0 | Night levels: each lamp shows as a point of light, and that point and its glow are seen this many times farther than the fog. 0 = off. 2026 realistic, `nightShaders 1`, `lampFog 1`. |
| `openbf2.gfx.enhanced.nightVision 0\|1\|2` | 0 | Night vision goggles as real ones are: halos round lamps, grain in the dark, a gain that turns itself down. 1 = green, 2 = white phosphor, 0 = the original. 2026. |
| `openbf2.gfx.enhanced.lampSilhouettes 0\|1` | 0 | Night levels: soldiers and vehicles in the fog are dark shapes when a lamp shines behind them. 0 = they stay hidden. 2026 realistic, `nightShaders 1`, `lampFog 1`. |
| `openbf2.gfx.enhanced.vanillaLightGlow 0\|1` | 1 | The bright spot that the original game (vanilla) draws at each lamp of the map. 0 = it is not drawn; the light on the walls stays. |
| `openbf2.gfx.enhanced.vanillaLightGlowReach 1..8` | 1 | That bright spot is seen this many times farther away. In the original it goes out at 80 to 190 m. 6 = 380 to 1140 m. Needs `vanillaLightGlow 1`. |
| `openbf2.gfx.enhanced.flameLight 0..4` | 0 | Flames of the map light what is round them and flicker with their animation. 1 = usual. 2026 realistic, with `manyLights 1`. |
| `openbf2.gfx.enhanced.realFlash 0..4` | 0 | Shots, explosions and launches give the light of real ones: strength, colour and time. 1 = usual. 2026 realistic, with `manyLights 1`. |
| `openbf2.gfx.enhanced.fireSize 0/1` | 1 | The light of flames, shots and explosions has the size of the flame, and the light of a fire has its shape too (high or wide). 0 = each is a ball of 1 m. Needs `flameLight` or `realFlash`. |
| `openbf2.gfx.enhanced.flashFade 0..2` | 1 | The light of an exploding wreck flashes longer and fades slowly. 0 = off. Other explosions are not changed. Needs `realFlash`. |
| `openbf2.gfx.enhanced.realGloss 0..1` | 0 | Vehicles, weapons, crates and houses mirror sky, ground and street as their paint, rubber or metal does. Replaces `mirror` and `skyShine` on them. 2026 realistic, with `realLight 1`. |
| `openbf2.gfx.enhanced.specularAA 0..1` | 0 | No glittering pixels on metal, glass, walls and water far away. Tier 2020+. |
| `openbf2.gfx.enhanced.wetGround 0..1` | 0 | Puddles mirror the sky and the houses, the mud round them is wet. 2020 and 2026. Only on ground that has puddles in the original game. |
| `openbf2.gfx.enhanced.rockRelief 0..2` | 0 | Light and shade on the stones of rock. 2020 and 2026. Only light: the ground keeps its shape. |
| `openbf2.gfx.enhanced.farRelief 0..1` | 0 | Gullies in light and shade on slopes and mountains far away. 2020 and 2026. Only light: the ground keeps its shape. |
| `openbf2.gfx.enhanced.steepColour 0..1` | 0 | The colour of steep mountains without streaks from top to bottom. 2020 and 2026. |
| `openbf2.gfx.enhanced.grassShape 0\|1` | 0 | Grass without visible triangles, stars and rows. As much grass and as high as before. |
| `openbf2.gfx.enhanced.grassTufts 0\|1` | 0 | Free-standing tufts of grass, no wide cards that show as lines. As much grass and as high as before. 2020 and 2026. Set it before the map is loaded. |
| `openbf2.gfx.enhanced.grassBlend 0..1` | 0 | The foot of the grass takes the colour of the ground. 2020 and 2026. Not with MSAA. |
| `openbf2.gfx.enhanced.realLight 0\|1` | 0 | Sun and sky as strong as the real weather of the map. Only with the zip 2026 realistic; not on expansion maps. |
| `openbf2.gfx.enhanced.realLightStrength 0..1` | 1 | How far the light goes from the original game to the real weather. Needs `realLight 1`. |
| `openbf2.gfx.enhanced.realLightContrast 1..2.5` | 1.5 | From light to picture. 1 = plain eye, 1.8 = slide film. Higher = darker shade. Needs `realLight 1`. |
| `openbf2.gfx.enhanced.skyDirection 0\|1` | 0 | The sky is brighter round the sun and whiter low down. Needs `realLight 1`. |
| `openbf2.gfx.enhanced.exposure 0\|1` | 0 | The eye gets used to dark and bright places. Zip 2026 realistic, needs `realLight 1`. |
| `openbf2.gfx.enhanced.exposureStrength 0..1` | 1 | How strong `exposure` is. |
| `openbf2.gfx.enhanced.floatScene 0\|1` | 0 | The scene keeps light above white, so `exposure` can darken a bright place. More memory. Read when the render path starts: set it in the file. |
| `openbf2.gfx.enhanced.bounceLight 0\|1` | 0 | Light from one surface to the next, dark corners, short sun shadows of grass. Zip 2026 realistic, needs `realLight 1`. Takes the place of `ssao`. |
| `openbf2.gfx.enhanced.bounceLightStrength 0..1` | 1 | How strong `bounceLight` is. |
| `openbf2.gfx.enhanced.grassShade 0..2` | 1 | With `ssao` and `bounceLight`: 0 = grass throws no shade, 1 = a short sun shadow only, 2 = it also darkens the ground (dark lines). |
| `openbf2.gfx.enhanced.crownShade 0..1` | 1 | Leaves inside and under the crown of a tree are darker than those outside. |
| `openbf2.gfx.enhanced.globalLight 0\|1` | 1 | Light of sky, ground and walls worked out beforehand, from the files `NAME.bounce` and `NAME.bounce2`. 0 is for weak cards. Tier 2026 realistic. |
| `openbf2.gfx.enhanced.groundShadows 0\|1` | 0 | Sharp sun shadows of houses and trees on the ground, from a file of the level. Zips of 2026. |
| `openbf2.gfx.enhanced.lightMapDetail 0\|1\|2` | 0 | 1 and 2 load the new light maps and ground shadows with a quarter and a sixteenth of the memory. Read when a level loads. |
| `openbf2.gfx.enhanced.farShade 0\|1` | 0 | Beyond the sun map, plants and things without a light map read `NAME.sunshade` of the level. Zip 2026 realistic. |
| `openbf2.gfx.enhanced.softShadows 0\|1` | 0 | The edges of sun shadows get wider with the distance to the thing that throws them. Tier 2020+. |
| `openbf2.gfx.enhanced.softShadowsStrength 0..2` | 1 | How wide those edges are. 1 = the width in `OpenBF2_Strength.fxh`. |
| `openbf2.gfx.enhanced.surface 0\|1` | 0 | Roughness and metal shape the sun highlight of houses and vehicles. Tier 2020+. |
| `openbf2.gfx.enhanced.surfaceRoughness 0..1` | 0 | One roughness for every material, in place of the table. For tests; 0 = use the table. |
| `openbf2.gfx.enhanced.surfaceMetal 0..1` | 0 | One metal value for every material, in place of the table. For tests. |
| `openbf2.gfx.enhanced.parallax 0\|1` | 0 | Depth in flat walls from height maps. Tier 2020+. The height maps load with a level: set it before the level starts. |
| `openbf2.gfx.enhanced.parallaxStrength 0..4` | 1 | 1 = the height that the table gives. |
| `openbf2.gfx.enhanced.parallaxShadow 0..1` | 0.8 | How dark the small shadows in the relief are. Zip 2026 realistic. |
| `openbf2.gfx.enhanced.lampFog 0\|1` | 0 | Lamps, flashes and explosions light the air round them. Zip 2026 realistic; needs `manyLights 1` and `volumetricFog 1`. |
| `openbf2.gfx.enhanced.waterMirror 0\|1` | 0 | Calm water mirrors what stands on its banks. Tier 2020+, needs `water 1`. |
| `openbf2.gfx.enhanced.waterMirrorStrength 0..1` | 1 | How strong `waterMirror` is. |
| `openbf2.gfx.enhanced.waterGlitter 0\|1` | 0 | Sun glitter on the water. Needs `water 1`. |
| `openbf2.gfx.enhanced.wind 0\|1` | 0 | Gusts move over grass and trees; trunks bend with the leaves. Tier 2015+. The maps of the game have no wind, so plants stand nearly still. |
| `openbf2.gfx.enhanced.temporalAA 0\|1` | 0 | Smooth edges over time (`openbf2_taa.fx`). |
| `openbf2.gfx.enhanced.temporalScale 0.5..1` | 1 | Size of the world picture as a part of the screen. Below 1 the frames together make a full-size picture. HUD and text keep full size. |
| `openbf2.gfx.enhanced.thirdPartyFsr 0\|1` | 0 | New. FSR 3.1, built into the game, in place of `temporalAA`: more frames per second from a smaller world picture (`fsrMode`). DX12 only, every card. |
| `openbf2.gfx.enhanced.amdFsr 0\|1` | 0 | New. The same with FSR 4.1, from a file of AMD that you add ([how](dx12-enhanced.md#fsr-41-a-file-that-you-add-yourself)). If it cannot run, FSR 3.1 draws and the log says why. |
| `openbf2.gfx.enhanced.fsrMode 0\|1\|2\|3` | 1 | New, not tried in the game yet. Size of the world picture: 0 = full size, 1 = Quality (67 %), 2 = Balanced (59 %), 3 = Performance (50 %). HUD and text keep full size. |
| `openbf2.gfx.enhanced.fsrTextureDetail 0..1` | 0 | Finer textures in modes 1 to 3. 1 = as AMD advises; thin things can flicker. |
| `openbf2.gfx.enhanced.fsrSharpness 0..1` | 0.5 | How much FSR sharpens. 0 = nothing. |
| `openbf2.gfx.enhanced.timing 0\|1` | 0 | Writes how long the graphics card needs for each pass into the renderer log, once per second. For tests. |
| `openbf2.gfx.sm6 0\|1` | 1 | Does something only with the zip `2026_realistic_sm6` and DX12: 0 = that zip draws with shader model 5 too. Can be changed while the game runs. |
| `openbf2.gfx.sm6FastMath 0\|1` | 1 | Only with the zip `2026_realistic_sm6` and DX12. 1 = the graphics card may calculate in a shorter way: 6 to 12 % more FPS, same picture. 0 = exact order of every sum. Start the game again after a change. |
| `openbf2.gfx.enhanced.shadowTerrain`, `.shadowUndergrowth`, `.hdr`, `.heatHazeScreen`, `.effectLightGlow` | 0 | The commands exist, but nothing uses them yet. They do nothing. |

## Server file: `openbf2-serversettings.con`

The shipped file has two active lines:

```
openbf2.sv.netProfile openbf2
openbf2.sv.tickRate 120
```

| Command | Default (retail / openbf2 profile) | What it does |
| --- | --- | --- |
| `openbf2.sv.netProfile retail\|openbf2` | retail | Presets the values below. Retail clients can join both. |
| `openbf2.sv.tickRate 30\|60\|120` | 30 | Simulation rate. Read at start only; restart to change. Above 30, retail clients cannot join. |
| `openbf2.sv.netUpdateRate <n>` | table / 30 | Packets per second to each client. |
| `openbf2.sv.netPacketSize <bytes>` | table / 1400 | Packet size, at most 1458. |
| `openbf2.sv.netGhostsPerPacket <n>` | 40 / 255 | Objects per packet. |
| `openbf2.sv.netMaxGhosts <n>` | 1023 / 4096 | Objects per client. |
| `openbf2.sv.netScopeBudget <n>` | 20 / 0 | 0 = automatic. |
| `openbf2.sv.netViewDistanceMargin <percent>` | 0 / 0 | Extra send range. |
| `openbf2.sv.highResTimer 0\|1` | 0 / 1 | Precise Windows timer. |
| `openbf2.sv.explosionLatencyCompSoldiers 0\|1` | 0 / 1 | Lag compensation for explosions. |
| `openbf2.sv.botInputIndex 0\|1` | 0 / 1 | Spread seed of bot shots. 1 = tick * 37 + player id (each bot its own value, the client can reproduce it). 0 = retail: every bot uses the last human player's old input index. Fixes client/server disagreement on bot bullets. |
| `openbf2.sv.hitConfirmDetails 0\|1` | 0 / 1 | Hit details to the shooter. |
| `openbf2.sv.hitDetailsToOthers 0\|1` | 0 / 1 | Hit details to the other OpenBF2 clients. |
| `openbf2.sv.realShots 0\|1` | 0 / 1 | Send the server's final shot position and velocity (after spread) for ALL other shooters, players and bots, to nearby OpenBF2 clients. Fixes ghost hits from bot shots. |
| `openbf2.sv.realShotsRange <m>` | 1000 | 0 = any distance. |
| `openbf2.sv.interpMin <n>` | 0 | Floor for the client interpolation time the server rewinds to. 0 = retail. |
| `openbf2.sv.latencyCompMax <s>` | 0.3 | Longest rewind. |
| `openbf2.sv.latencyCompExtra <s>` | 0 / automatic | Seconds added to the rewind. -1 = automatic. |
| `openbf2.sv.fineMouse 0\|1` | 1 | Finer mouse steps. 0 forces the retail steps for all players. |
| `openbf2.sv.anim.proneTransitionFix 0\|1` | 0 | Prone get-up fix on the server (hit-test pose). |
| `openbf2.sv.ai.bot.reenterDelay <s>` | 15 | Seconds a bot skips the seat it just left. 0 = retail. |
| `openbf2.sv.ai.bot.weaponKeyOnce 0\|1` | 1 | A held weapon key counts once for bots. 0 = retail. |

The `openbf2` profile also sets `latencyCompExtra` automatically and the latency compensation defaults.
The table is taken from comments in the shipped file and from the code; values marked "table" depend on the
retail connection table **(unverified in play)**. The server prints each applied value to its log.

## Console commands

The same commands work in the in-game console (client) and in the server console or rcon, with the exception
that `sv.*` commands exist only in the dedicated server. Type the full name with the value.
Commands typed in the console are not saved; put them in the file.

## Environment variables and start options

| Name | Where | Effect |
| --- | --- | --- |
| `OPENBF2_FINE_MOUSE=0` | client, server | Turns finer mouse steps off at start. |
| `OPENBF2_HUD_POINTER=0` | client | Starts the client with the per-frame HUD pointer off (the default in bf2cebase is on; any other value keeps it on). |
| `OPENBF2_DIRECT_CHANNELS=0` | client | Turns direct channels off for the audio DLL. The console command sets it for you. |
| `BF2_MT=name=value,...` | client, server | Start values of `openbf2.mt.*`. See the [multithreading tutorial](tutorial-multithreading.md). |
| `ALSOFT_CONF=<path>` | client | OpenAL Soft settings file. See the [HRTF tutorial](tutorial-hrtf.md). |
| `BF2_PLUGIN_OPT=/Od` | build | Builds the x64 plugin DLLs without optimization, for debugging. The default is `/O2`. |
| `+rawMouse 1` | client start option | Raw Input mouse. The console command `openbf2.rawMouse 1` and the line in `openbf2-clientsettings.con` do the same (applied at the next focus change or level load). |
