# Tutorial: shader tiers for the DX11/DX12 renderer

What it is: [feature page](dx12-enhanced.md). You need your own Battlefield 2 1.50 and a mod folder of your own, for example a copy of `mods/bf2ce-base`.

## 1. Build

1. Take this branch. It must stand on the DX11/DX12 renderer.
2. Build the x64 client as in [building](../building.md). The files that matter are `BF2.exe` and `RendDX9.dll`.
3. Put them where your OpenBF2 client is started from.

## 2. Install a tier

1. Copy the three zips from [content/dx12-enhanced](content/dx12-enhanced/requirements.md) into your mod folder.
2. Open `ClientArchives.con` in that folder.
3. Write this as the FIRST line. Use the zip of the tier that you want:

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

## 3. Start

1. Start the client with your mod and Direct3D 12: `BF2.exe +modPath mods/<your mod> +dx12 1`. Direct3D 11 is `+dx11 1`.
2. Look in the log for `[enhanced shaders] tier zip: tier 2026`. After a short time in a map it also writes `[enhanced shaders] SUMMARY: x of y overrides active`.

## 4. Turn effects on

Type in the console, for example:

```
openbf2.gfx.enhanced.manyLights 1
openbf2.gfx.enhanced.effectLights 1
openbf2.gfx.enhanced.bloom 1
openbf2.gfx.enhanced.postPolish 1
openbf2.gfx.enhanced.heatHaze 1
openbf2.gfx.enhanced.shockwave 1
openbf2.gfx.enhanced.mirror 1
openbf2.gfx.enhanced.shadowOvergrowth 1
```

To turn on everything that belongs to a zip, copy the lines of its settings file into `mods/<your mod>/settings/openbf2-clientsettings.con`:

- [2026 realistic](content/dx12-enhanced/openbf2-clientsettings-2026-realistic.con)
- [2026 faithful](content/dx12-enhanced/openbf2-clientsettings-2026-faithful.con)

Write `rem ` in front of a line to leave an effect out. The settings file loader comes from the branch `base/rf/feature/client-settings-file`, and this branch has it.

## 5. Turn it off

1. Set the commands back to `0`.
2. Remove the line from `ClientArchives.con`, or name the 2005 zip in it.
3. Or start without `+dx12 1` and `+dx11 1`. With Direct3D 9 every tier acts as 2005.

## 6. Change a shader

1. Edit the source in `tools/gfx11/enhanced-shaders`. For a strength, edit `OpenBF2_Strength.fxh`.
2. Make the zips again and check them. The two commands are in the [folder README](../../tools/gfx11/enhanced-shaders/README.md).
3. Copy the zips into your mod folder. The game makes a new cache folder for them by itself.
