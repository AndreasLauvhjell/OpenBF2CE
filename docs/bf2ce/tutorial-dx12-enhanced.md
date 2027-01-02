# Tutorial: new shaders for the DX11/DX12 renderer (2026 Realistic and 2026 Faithful)

Shaders are the small programs that work out light, shade, water, smoke and fog on the graphics card. This branch brings new ones. The branch with the renderer alone (`experimental/ce/dx12-renderer`) keeps the original look; this branch has the same renderer in it.

What each effect does: [feature page](dx12-enhanced.md). The renderer itself has its own [tutorial](tutorial-dx11-dx12-renderer.md). You need your own Battlefield 2 1.50 and a mod folder of your own. A clean one is best for a first test: a copy of `mods/bf2ce-base`, or a mod that points to the original `bf2`, with only the files of this page in it.

There are three looks. You choose one with one zip. Realistic has two zips with the same picture:

| Look | Zip | Choose it when |
| --- | --- | --- |
| 2005 | `openbf2_shaders_2005_vanilla_client.zip` | you want the picture of the original game |
| 2026 Faithful | `openbf2_shaders_2026_faithful_client.zip` | you want modern shadows, water and grass, but the light and colours of the original |
| 2026 Realistic | `openbf2_shaders_2026_realistic_sm5_client.zip` | you want light, shade, fog and mirrors as in the real place. This is the main version |
| 2026 Realistic, shader model 6 | `openbf2_shaders_2026_realistic_sm6_client.zip` | the same look, for tests of shader model 6. Needs Direct3D 12 and two more files, see [below](#realistic-with-shader-model-6) |

## 1. Build

1. Take this branch. It must stand on the DX11/DX12 renderer.
2. Build the x64 client as in [building](../building.md). The files that matter are `BF2.exe` and `RendDX9.dll`.
3. Put them where your OpenBF2 client is started from. Both files and the zip must come from the same commit, else the game can crash.

## 2. Install a look

1. Copy the zips from [content/dx12-enhanced](content/dx12-enhanced/requirements.md) into your mod folder.
2. Open `ClientArchives.con` in that folder.
3. Write this as the FIRST line. Use the zip of the look that you want: `2026_realistic_sm5`, `2026_realistic_sm6`, `2026_faithful` or `2005_vanilla`:

   ```
   fileManager.mountArchive openbf2_shaders_2026_realistic_sm5_client.zip Shaders
   ```

4. Mount only one tier zip. To change the tier, change the name in this line and start the game again.

Before 2026-12-28 the Realistic zip had the name `openbf2_shaders_2026_realistic_client.zip`. It is `..._2026_realistic_sm5_client.zip` now. Change the line in `ClientArchives.con`.

### Realistic with shader model 6

Shader model 6 is the newer language level for shaders in Direct3D 12. The picture is meant to be the same as with `realistic_sm5`.

1. Mount `openbf2_shaders_2026_realistic_sm6_client.zip` in place of the sm5 zip. The settings file is the same.
2. Put `dxcompiler.dll` and `dxil.dll` (64 bit) in the folder of the game program, beside `BF2.exe`. They are the shader compiler of Microsoft (DirectXShaderCompiler). They are not in this repository.
3. Start with Direct3D 12. The card and Windows must give shader model 6.0 or higher.
4. The first time, the game draws with shader model 5 while threads of low priority make the new shaders. Then the whole picture changes over. The finished shaders are saved, so the next start is quicker.
5. Look in the renderer log for lines with `bf2sm6:` and `bf2rhi: shader model 6`. If something is missing, the game stays on shader model 5 and the log says why.

To compare the two, type `openbf2.gfx.sm6 0` in the console. Then the sm6 zip draws with shader model 5. `openbf2.gfx.sm6 1` goes back. Wait until the renderer log says which kind the picture uses.

### Light files of a level (only 2026 realistic and faithful)

1. Copy `client_dx12.zip` of the level into `mods/<your mod>/Levels/<level>/`, beside `client.zip`. Do not change `client.zip`.
2. That is all. The game finds the zip when the level loads. A level without this zip uses its original light maps.
3. Look in the renderer log for lines such as `[enhanced light] bounce light of mashtuur_city: read`. `no file` means that the zip does not hold this file or is in the wrong folder.
4. Light files made before 2026-12-26 work, but the corners of dark rooms are too bright with them (Realistic, `bounceFine 1`). The newer `.bounce2` files say where the walls stand. See [which version do I have](#which-version-of-the-bounced-light-do-i-have).
5. To make the zip from finished light files, or from older zips such as `openbf2-objectlight-<level>_client.zip`:

   ```
   python tools/gfx11/enhanced-shaders/pack-level-light.py <level> mods/<your mod>/Levels/<level> <folders, files or zips>
   ```

   The script stops when files of two different calculations are mixed.
6. To say how hot the level is and which ground shows a mirage, put a text file `<level>.heat.txt` with the light files before step 5, or into the zip as `heat/<level>.heat.txt`:

   ```
   temperature 42
   materials sand/asphalt
   ```

   What the lines mean: [heat of a level](dx12-enhanced.md#heat-of-a-level).

#### Which version of the bounced light do I have?

| Version | How to know it | What to expect |
| --- | --- | --- |
| v1 | the zip has `.bounce` but no `.bounce2` | light leaks into sheds and small houses |
| v2 | `.bounce2`, made before the evening of 2026-12-26 | good near houses. Dark rooms are too bright, and roofs higher than about 30 m can be black. Files of 2026-12-26 already mark the walls of dark rooms |
| v3 | the maker of the file says v3. The format and the size are those of v2 | dark rooms nearer the right light, high roofs repaired |

1. Take all files of a level from the same version. `.mirrors` belongs to the `.bounce` it was made from, so take that from the same set too.
2. Use v3 with shaders of `5b44b178` or newer. The numbers in the file are fitted to how these shaders read it.
3. Use `openbf2.gfx.enhanced.globalLight 1` and `bounceFine 1` (the 2026 realistic settings file has both).
4. Try `openbf2.gfx.enhanced.bounceSky 1`. v3 is fitted to this rule. With 0 the calculated error is a little larger (Sharqi Peninsula: 8.1 % in place of 7.5 %).
5. To compare, stand still in a dark room and change `openbf2.gfx.enhanced.bounceFine` between 0 and 1: 0 shows v1, 1 shows v2 or v3.

#### How the bounced light is calculated

This is for people who make or judge light files. The programs and the finished files are not in this branch, because the files are made from the content of the game.

1. Read the level: ground, houses, trees, mean colours of the textures, direction of the sun. Game files are only read.
2. Trace rays from points in the air: how much sky does the point see, and how much sun and sky light comes back from ground and walls? Points every 2 m everywhere, and every 0.5 to 1 m near houses.
3. Move points that lie inside a high house to the air over its roof (v3).
4. Mark the walls of dark rooms (since 2026-12-26).
5. Fit (v3): trace the right light on about two million places on walls, floors and in the air. Then change the stored numbers a little until the light that the shader reads is as near as possible. Neighbour points must change alike, so that walls get no blotches. Doors and windows set into a wall count little, because points 0.5 m apart cannot hold them.
6. Check against traced light on other places than those of the fit.

Move a house, or change the sun, and you must calculate the level again.

Known limits: water reads 2 to 10 % too dark from `.bounce2` (the `.groundlight` file covers the water). Some walls keep weak blotches. The mean error in dark rooms is still 29 % (Sharqi Peninsula). The v3 files of the night levels of the expansion are wrong (a day sun was in them), and the game refuses them; v4 files are being calculated (2026-12-28).

### Depth, roughness and metal for your own objects

Put the extra maps into the same folder as the textures of the object:

```
objects/staticobjects/_texturemaps/my_wall_deb.dds       normal map, as before
objects/staticobjects/_texturemaps/my_wall_deb_h.dds     height map
objects/staticobjects/_texturemaps/my_wall_deb_h.csv     one number, for example 0.015
objects/staticobjects/_texturemaps/my_wall_de.dds        detail texture, as before
objects/staticobjects/_texturemaps/my_wall_de_rm.dds     roughness (red) and metal (green)
```

1. Pack them with these paths into `Objects_dx12_client.zip` (without `objects/` in front, because it is mounted there) and add `fileManager.mountArchive Objects_dx12_client.zip Objects` to `ClientArchives.con`. Or put them into your own `Objects_client.zip`.
2. Set `openbf2.gfx.enhanced.parallax 1` and `openbf2.gfx.enhanced.surface 1` before the map loads.
3. Look in the renderer log for `[heightMaps] height 0.0150, ...my_wall_deb_h.dds FOUND`.

More: [Extra maps beside a texture](dx12-enhanced.md#extra-maps-beside-a-texture).

## 3. Start

1. Start the client with your mod and Direct3D 12: `BF2.exe +modPath mods/<your mod> +dx12 1`. With eight processor cores or more use `+dx12 2`, it is faster. Direct3D 11 is `+dx11 1`. Turn off multisampling in the video settings of the game.
2. The first start with a new zip compiles about 1350 shaders. This takes some minutes, once (about 11 minutes on a laptop with six cores). The window can look frozen meanwhile. Later starts are much faster.
3. Look in the log for `[enhanced shaders] tier zip: tier 2026`. After a short time in a map it also writes `[enhanced shaders] SUMMARY: x of y overrides active`.

## 4. Turn effects on

Copy all lines of the settings file that belongs to your zip into `mods/<your mod>/settings/openbf2-clientsettings.con`. Each line has a comment that says what it does, its values and its default:

- [2026 realistic](content/dx12-enhanced/openbf2-clientsettings-2026-realistic.con)
- [2026 faithful](content/dx12-enhanced/openbf2-clientsettings-2026-faithful.con)

The file for Realistic belongs only to the Realistic zip, and the file for Faithful only to the Faithful zip. The 2005 zip needs none.

Without these lines you see little of the new look: nearly all effects are off by default. To try one effect, type it in the console, for example `openbf2.gfx.enhanced.volumetricFog 0`, and `1` again. The [feature page](dx12-enhanced.md#console-commands) says which ones must be set before a map loads, and it has [one table with every switch, its default and the value of both files](dx12-enhanced.md#all-switches-and-their-values).

Write `rem ` in front of a line to leave an effect out. The settings file loader comes from the branch `base/rf/feature/client-settings-file`, and this branch has it.

### More frames per second

Start with the last part of the settings file: `openbf2.gfx.enhanced.quality 2` (medium) or `1` (low). It turns many costly effects down together and works at once, also in the console. `3` (high, the standard) is the full look again. `4` is finer than the standard, for strong cards. [What each level changes](dx12-enhanced.md#quality-levels).

Then choose for each subject, as in the menu of other games. Type the line in the console and look: it works at once. 0 = off, 1 = low, 2 = medium, 3 = high, 4 = finer, -1 = as `quality` says.

| Line | Subject |
| --- | --- |
| `openbf2.gfx.enhanced.qualityShadows` | sun shadows near you |
| `openbf2.gfx.enhanced.qualityLampShadows` | shadows in the light of lamps, fires and explosions |
| `openbf2.gfx.enhanced.qualityContactShade` | soft shade in corners and under things (ambient occlusion) |
| `openbf2.gfx.enhanced.qualityFog` | sun rays and light in the fog |
| `openbf2.gfx.enhanced.qualityReflections` | mirror pictures in glass, metal and roads |
| `openbf2.gfx.enhanced.qualityWater` | the surface of the water |
| `openbf2.gfx.enhanced.qualitySurfaces` | depth and fine grains in walls and things close by |
| `openbf2.gfx.enhanced.qualityGround` | puddles, relief and pattern of the ground |
| `openbf2.gfx.enhanced.qualitySmoke` | light and shade of smoke and dust |
| `openbf2.gfx.enhanced.qualityGlobalLight` | the light that ground and walls send back |

Example for a card like the GTX 1060: `quality 1`, then `qualityShadows 2` for the sun shadows, or `qualityReflections 3` for the mirrors. Take the one you like best.
`openbf2.gfx.enhanced.sharpness 0.5` makes the picture sharper. Its cost is not measured; it is four more reads in one pass.

If that is not enough, or you want to choose yourself, try one line at a time, in this order. The first ones change the picture least:

| Line | What you lose |
| --- | --- |
| `openbf2.gfx.enhanced.fogDetail 0`, `bounceDetail 0`, `mirrorDetail 0` | a little exactness in fog, bounced light and mirrors. The 2026 realistic settings file has these values already; `2` gives the exact picture |
| `openbf2.gfx.enhanced.lampShadowSoft 2` | soft edges of the shadows of explosions. Also in the 2026 realistic file already |
| `openbf2.gfx.enhanced.lightMapDetail 1` or `2` | fine shade on walls and ground, but much less memory on the card is needed. Set it before the map loads |
| `openbf2.gfx.enhanced.thirdPartyFsr 1` (or `amdFsr 1`) with `fsrMode 1` | some sharpness: the world is drawn in 67 % of the width and height, and FSR makes the full picture from it |
| the 2026 faithful zip in place of realistic | the realistic light and fog |

At 2560x1440 with an RX 7900 XTX, Mashtuur City gives 1132 frames per second with 2005, 323 with Faithful and 273 with Realistic (`5b44b178`, mean of two places, no bots).
Measured on the same map and card: the detail lines at 0, together with `sunShadowDetail 0`, save about 0.8 ms of 5 ms at 1440p and about 1.7 ms of 10 ms at 4K. Leave `sunShadowDetail` at 2: it saves almost nothing, and at 0 the shadow of a cable breaks into dots. `lampShadowSoft 2` saves about 1 ms while something explodes. The other lines are not measured yet (2026-12-26).

### Smoke: switches that work at once

All lines work while the game runs, so you can compare two values in the same cloud. `smokeEffects` turns everything off and on at once. The other switches keep their values, so 1 brings back what you had.

`smokeShade`, `smokeAir`, `smokeShape`, `wheelDust` and `smokeBlown` need the 2026 realistic zip.

| Line | What you see |
| --- | --- |
| `openbf2.gfx.enhanced.smokeEffects 0`, `1` | all lines below down to `barrelSmoke`. 0 = smoke as in the original game |
| `openbf2.gfx.enhanced.smokeLight 0`, `1` | smoke has a side in the sun and a side in the shade; in 2026 realistic also the shade of houses and the light of the sky. 0 = the flat light of the original |
| `openbf2.gfx.enhanced.smokeLamps 0`, `1` | lamps, fires and explosions light the smoke. Needs `manyLights 1` |
| `openbf2.gfx.enhanced.smokeBlown 0`, `1` | rotors and jets blow smoke aside. Needs `wind 1` |
| `openbf2.gfx.enhanced.smokeShade 0` to `1`, or `2` | soft shadow of smoke and dust on the ground, on walls and on things. 2 = as dark as calculated. Needs `bounceLight 1` |
| `openbf2.gfx.enhanced.smokeAir 0` to `1` | dark rays in fog and dust behind the smoke. Needs `volumetricFog 1` |
| `openbf2.gfx.enhanced.smokeLightFast 0`, `1`, `2` | how exactly smoke is lit. 0 = every pixel (slow), 2 = cheapest |
| `openbf2.gfx.enhanced.smokeShape 0` to `1` | billows with a light and a dark side in large smoke. 0 = the flat pictures of the original |
| `openbf2.gfx.enhanced.wheelDust 0` to `1` | the same for dust of wheels and tracks |
| `openbf2.gfx.enhanced.softParticles 0`, `1` | smoke ends softly at the ground and at walls |
| `openbf2.gfx.enhanced.barrelSmoke 0` to `1` | a thin line of smoke from a hot barrel |
| `openbf2.gfx.smokeLayers 0`, `1` | speed only: no light for smoke that is hidden behind smoke |
| `openbf2.gfx.smokeCorners 0`, `1` | speed only: the empty corners of smoke pictures are not drawn. Best set before the map loads. Together with `smokeLightMap`, measured 2027-01-02 on Operation Clean Sweep with an RX 7900 XTX at 1440p: from 149 to 157 FPS. On in the Realistic settings file |
| `openbf2.gfx.smokeLightMap 0`, `1` | speed only: the light of each picture of smoke is worked out once in a small square, not in each pixel. Needs 2026 realistic, effects on High, `smokeLightFast 2` and `sixWaySmoke 0`. The smoke looks the same; measured 2027-01-02 on Operation Clean Sweep with an RX 7900 XTX at 1440p: from 122 to 149 FPS (DX12, shader model 6). On in the Realistic settings file |
| `openbf2.gfx.coarseSmoke 0` to `3` | speed only: coarser light in smoke, needs a card with variable rate shading |

`sixWaySmoke` and `openbf2.gfx.particleRoom` are read when the map loads.

If the smoke of a smoke grenade shows round dark and light spots in Realistic, your settings file is from before the evening of 2026-12-26: set `openbf2.gfx.enhanced.smokeShape 0`. The smoke hides the same.

### Effects that are off in both settings files

They are finished, but there is no result from the game yet. Turn them on one at a time:

| Line | What you should see |
| --- | --- |
| `openbf2.gfx.enhanced.redDotGlass 1` | glass in a red dot sight: weak tint, weak mirror picture. The dot stays in its place |
| `openbf2.gfx.enhanced.scopeGlass 1` | a scope that is softer and darker at the rim. The middle stays sharp |
| `openbf2.gfx.enhanced.bulletWake 1` | a short trail of your own bullets in the air, best in a scope towards a low sun |
| `openbf2.gfx.enhanced.groundHeat 1` | air that trembles over hot ground, about a pixel in a scope |
| `openbf2.gfx.enhanced.heatMirage 1` | hot flat ground far away shows the sky, as water on a road |
| `openbf2.gfx.enhanced.tracerLights 6`, `weaponLights 8` | weak light of tracers and of shots on what is beside them |
| `openbf2.gfx.enhanced.bounceSky 1` | a little more light from the sky between houses. Needs a `.bounce2` file and Realistic |

### Picture-in-picture scope

With this scope only the lens zooms, and the world round it keeps its size. The new effects work in the lens too.

1. Type `openbf2.renderer.pipScope 1` in the console, or write it into the settings file. It is off by default.
2. Keep multithreading on (`openbf2.mt.*`, on by default). Without it the frame takes about three times as long while the lens shows.
3. Aim with a weapon from the list. How to add weapons: [tutorial of the scope](../tutorial-pip-scope.md).

It was built on 2026-12-26. There is no result with DX11 or DX12 from the game yet.

## 5. If something looks wrong

| You see | Try |
| --- | --- |
| the original picture, though the zip is mounted | the zip must be the FIRST line of `ClientArchives.con`, and the game must run with `+dx12 1` or `+dx11 1` |
| smears round the weapon while it moves | take the zips of `5b44b178` or newer. `openbf2.gfx.enhanced.temporalAA 0` shows if this effect is the cause |
| the flame of a jet beside its engines | the same zips. `openbf2.gfx.enhanced.smokeBlown 0` shows if this effect is the cause |
| bright corners in dark rooms | newer `.bounce2` files, see step 2. `openbf2.gfx.enhanced.bounceFine 0` shows if they are the cause |
| black roofs or masts on high houses | the `.bounce2` or `.bounce` file is v1 or v2. Take a v3 file of the level if there is one. `openbf2.gfx.enhanced.globalLight 0` shows if the light files are the cause |
| Alt+Tab in full screen stops the game | take `af01a00e` or newer (not tested on Windows yet), or play in a window |
| text of the HUD is not sharp | your mod has fonts of the kind SDF (`Sdf` in the file name). This branch has no code for them; use the original fonts |

## 6. Turn it off

1. Set the commands back to `0`.
2. Remove the line from `ClientArchives.con`, or name the 2005 zip in it.
3. Or start without `+dx12 1` and `+dx11 1`. With Direct3D 9 every tier acts as 2005.

## 7. Change a shader

1. Edit the source in `tools/gfx11/enhanced-shaders`. For a strength, edit `OpenBF2_Strength.fxh`.
2. Make the zips again and check them. The two commands are in the [folder README](../../tools/gfx11/enhanced-shaders/README.md).
3. Copy the zips into your mod folder. The game makes a new cache folder for them by itself.
