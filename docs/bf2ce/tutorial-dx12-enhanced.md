# Tutorial: new shaders for the DX11/DX12 renderer (2026 Realistic and 2026 Faithful)

What it is: [feature page](dx12-enhanced.md). The renderer itself has its own [tutorial](tutorial-dx11-dx12-renderer.md). You need your own Battlefield 2 1.50 and a mod folder of your own, for example a copy of `mods/bf2ce-base`.

## 1. Build

1. Take this branch. It must stand on the DX11/DX12 renderer.
2. Build the x64 client as in [building](../building.md). The files that matter are `BF2.exe` and `RendDX9.dll`.
3. Put them where your OpenBF2 client is started from.

## 2. Install a tier

1. Copy the three zips from [content/dx12-enhanced](content/dx12-enhanced/requirements.md) into your mod folder.
2. Open `ClientArchives.con` in that folder.
3. Write this as the FIRST line. Use the zip of the look that you want: `2026_realistic`, `2026_faithful` or `2005_vanilla`:

   ```
   fileManager.mountArchive openbf2_shaders_2026_realistic_client.zip Shaders
   ```

4. Mount only one tier zip. To change the tier, change the name in this line and start the game again.

### Light files of a level (only 2026 realistic and faithful)

1. Copy `client_dx12.zip` of the level into `mods/<your mod>/Levels/<level>/`, beside `client.zip`. Do not change `client.zip`.
2. That is all. The game finds the zip when the level loads. A level without this zip uses its original light maps.
3. Look in the renderer log for lines such as `[enhanced light] bounce light of mashtuur_city: read`. `no file` means that the zip does not hold this file or is in the wrong folder.
4. To make the zip from finished light files, or from older zips such as `openbf2-objectlight-<level>_client.zip`:

   ```
   python tools/gfx11/enhanced-shaders/pack-level-light.py <level> mods/<your mod>/Levels/<level> <folders, files or zips>
   ```

   The script stops when files of two different calculations are mixed.
5. To say how hot the level is and which ground shows a mirage, put a text file `<level>.heat.txt` with the light files before step 4, or into the zip as `heat/<level>.heat.txt`:

   ```
   temperature 42
   materials sand/asphalt
   ```

   What the lines mean: [heat of a level](dx12-enhanced.md#heat-of-a-level).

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
2. The first start with a new zip compiles about 1350 shaders. This takes some minutes, once.
3. Look in the log for `[enhanced shaders] tier zip: tier 2026`. After a short time in a map it also writes `[enhanced shaders] SUMMARY: x of y overrides active`.

## 4. Turn effects on

Copy all lines of the settings file that belongs to your zip into `mods/<your mod>/settings/openbf2-clientsettings.con`. Each line has a comment that says what it does, its values and its default:

- [2026 realistic](content/dx12-enhanced/openbf2-clientsettings-2026-realistic.con)
- [2026 faithful](content/dx12-enhanced/openbf2-clientsettings-2026-faithful.con)

Without these lines you see little of the new look: nearly all effects are off by default. To try one effect, type it in the console, for example `openbf2.gfx.enhanced.volumetricFog 0`, and `1` again. The [feature page](dx12-enhanced.md#console-commands) says which ones must be set before a map loads.

Write `rem ` in front of a line to leave an effect out. The settings file loader comes from the branch `base/rf/feature/client-settings-file`, and this branch has it.

### More frames per second

Try one line at a time, in this order. The first ones change the picture least:

| Line | What you lose |
| --- | --- |
| `openbf2.gfx.enhanced.fogDetail 0`, `bounceDetail 0`, `mirrorDetail 0` | a little exactness in fog, bounced light and mirrors. The 2026 realistic settings file has these values already; `2` gives the exact picture |
| `openbf2.gfx.enhanced.lampShadowSoft 2` | soft edges of the shadows of explosions. Also in the 2026 realistic file already |
| `openbf2.gfx.enhanced.lightMapDetail 1` or `2` | fine shade on walls and ground, but much less memory on the card is needed. Set it before the map loads |
| `openbf2.gfx.enhanced.thirdPartyFsr 1` (or `amdFsr 1`) with `fsrMode 1` | some sharpness: the world is drawn in 67 % of the width and height, and FSR makes the full picture from it |
| the 2026 faithful zip in place of realistic | the realistic light and fog |

Measured on Mashtuur City with an RX 7900 XTX: the detail lines at 0, together with `sunShadowDetail 0`, save about 0.8 ms of 5 ms at 1440p and about 1.7 ms of 10 ms at 4K. Leave `sunShadowDetail` at 2: it saves almost nothing, and at 0 the shadow of a cable breaks into dots. `lampShadowSoft 2` saves about 1 ms while something explodes. The other lines are not measured yet (2026-12-26).

### Smoke: switches that work at once

All lines work while the game runs, so you can compare two values in the same cloud. `smokeEffects` turns everything off and on at once. The other switches keep their values, so 1 brings back what you had.

`smokeShade`, `smokeAir`, `smokeShape`, `wheelDust` and `smokeBlown` need the 2026 realistic zip.

| Line | What you see |
| --- | --- |
| `openbf2.gfx.enhanced.smokeEffects 0`, `1` | all lines below down to `barrelSmoke`. 0 = smoke as in the original game |
| `openbf2.gfx.enhanced.smokeLight 0`, `1` | smoke has a side in the sun and a side in the shade; in 2026 realistic also the shade of houses and the light of the sky. 0 = the flat light of the original |
| `openbf2.gfx.enhanced.smokeLamps 0`, `1` | lamps, fires and explosions light the smoke. Needs `manyLights 1` |
| `openbf2.gfx.enhanced.smokeBlown 0`, `1` | rotors and jets blow smoke aside. Needs `wind 1` |
| `openbf2.gfx.enhanced.smokeShade 0` to `1` | soft shadow of smoke and dust on the ground, on walls and on things. Needs `bounceLight 1` |
| `openbf2.gfx.enhanced.smokeAir 0` to `1` | dark rays in fog and dust behind the smoke. Needs `volumetricFog 1` |
| `openbf2.gfx.enhanced.smokeLightFast 0`, `1`, `2` | how exactly smoke is lit. 0 = every pixel (slow), 2 = cheapest |
| `openbf2.gfx.enhanced.smokeShape 0` to `1` | billows with a light and a dark side in large smoke. 0 = the flat pictures of the original |
| `openbf2.gfx.enhanced.wheelDust 0` to `1` | the same for dust of wheels and tracks |
| `openbf2.gfx.enhanced.softParticles 0`, `1` | smoke ends softly at the ground and at walls |
| `openbf2.gfx.enhanced.barrelSmoke 0` to `1` | a thin line of smoke from a hot barrel |
| `openbf2.gfx.smokeLayers 0`, `1` | speed only: no light for smoke that is hidden behind smoke |
| `openbf2.gfx.coarseSmoke 0` to `3` | speed only: coarser light in smoke, needs a card with variable rate shading |

`sixWaySmoke` and `openbf2.gfx.particleRoom` are read when the map loads.

## 5. Turn it off

1. Set the commands back to `0`.
2. Remove the line from `ClientArchives.con`, or name the 2005 zip in it.
3. Or start without `+dx12 1` and `+dx11 1`. With Direct3D 9 every tier acts as 2005.

## 6. Change a shader

1. Edit the source in `tools/gfx11/enhanced-shaders`. For a strength, edit `OpenBF2_Strength.fxh`.
2. Make the zips again and check them. The two commands are in the [folder README](../../tools/gfx11/enhanced-shaders/README.md).
3. Copy the zips into your mod folder. The game makes a new cache folder for them by itself.
