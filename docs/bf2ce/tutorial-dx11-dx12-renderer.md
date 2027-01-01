# Tutorial: DX11 and DX12 renderer

What it is and every switch: [DX11 and DX12 renderer](dx11-dx12-renderer.md). This page shows how to use it.

This renderer keeps the original look. For the new look of 2026 you need the branch with the enhanced shaders, `experimental/ce/dx12-enhanced-shaders`, which contains this renderer.

Nothing of it goes over the network, so it works with every server. You need Windows, the x64 client and your own
Battlefield 2 1.50. `BF2.exe` and `RendDX9.dll` must come from the same build.

## 1. Start with Direct3D 12

1. Choose the start option for your processor:

   | Your processor | Option |
   | --- | --- |
   | 8 cores or more | `+dx12 2` |
   | Fewer than 8 cores | try `+dx12 2` and `+dx12 1`, and compare (step 3) |

2. Put it in your start file, for example:

   ```
   BF2.exe +modPath mods/bf2ce-base +dx12 2
   ```

3. Start a map. The first start with new shader files compiles all shaders once. That takes from less than one minute to more than
   ten minutes. It depends on the shaders and on the processor. The loading screen shows `Compiling shaders 120/1353 (first start only)`.
   You can close the game meanwhile. What is ready is kept, and the next start goes on from there.
4. Open `RendDX9Rebuilt.log` beside `BF2.exe`. The line `[CARD] dx12 on ...` names the renderer and the graphics card.

`+dx11 2` and `+dx11 1` do the same for Direct3D 11. If the card cannot do Direct3D 12, the game takes Direct3D 11 by itself.
To go back to Direct3D 9, leave the option out.

## 2. Choose the graphics card

On a computer with two cards the game takes the one with the most memory. To choose another one, write this line in the start file
before `BF2.exe`. The number is the one that Windows gives the card, and the first one is 0:

```
set BF2_GFX_ADAPTER=1
```

## 3. Compare the renderers

1. Choose one map and one place, and do not move the camera.
2. Open the console and type `game.lockFps 0`. Without it the game stops at the refresh rate of your screen, or at 120. Then type `renderer.drawFps 1`.
3. Wait one minute. In the first minutes after a first start the game still improves its shaders beside the play, so wait longer then.
4. Note the number. Do the same with the other renderer.
5. Do each run twice. One run varies by 5 to 8 %.
6. Type `game.lockFps 120`, or your own limit, before you play on.

Use the same shader files, the same resolution and the same switches in all runs. With the shaders of 2026 the graphics card does much
more work, so do not compare them with Direct3D 9.

## 4. Turn on more

Type these in the console, or write them in `mods/<your mod>/settings/openbf2-clientsettings.con` to keep them
([settings files](tutorial-settings-files.md)). All of them are off by default.

| You want | Command | Set it |
| --- | --- | --- |
| Less delay from the mouse to the picture when the graphics card is the slow part | `openbf2.gfx.lowLatency 1` | at any time |
| More FPS in thick smoke, on a card with variable rate shading tier 2 (RX 6000, RTX 20, GTX 16, Arc, and newer) | `openbf2.gfx.coarseSmoke 2` | at any time |
| The same for the whole picture, or for water | `openbf2.gfx.coarseShading 1`, `openbf2.gfx.coarseWater 1` | at any time |
| Less work for the card when smoke fills the whole picture (shaders of 2020 and later). With a small or burning cloud it costs more than it saves, so measure your own scene | `openbf2.gfx.smokeLayers 1` | at any time |
| Less work for the card in smoke, same picture (not tried in the game yet) | `openbf2.gfx.smokeCorners 1` | before the map loads |
| Much less work for the card in smoke, same picture (realistic shaders of 2026, not tried in the game yet) | `openbf2.gfx.smokeLightMap 1` | at any time |
| Less work for the processor in smoke, same picture | `openbf2.gfx.particleFast 1` | at any time |
| No flicker of a house or vehicle that stands exactly at a limit between two models | `openbf2.gfx.lodSteady 1` | at any time |
| A scope where only the lens zooms (first the F2000; [how to add weapons](../tutorial-pip-scope.md)) | `openbf2.renderer.pipScope 1` | at any time |
| HDR10, on a screen that has it. First turn on HDR in the display settings of Windows. DX12 only | `openbf2.gfx.hdr 1` | at any time |
| Do not draw objects that stand behind houses and hills | `openbf2.gfx.hideCovered 1` | at any time |
| More FPS when the graphics card is the slow part, with the shaders of 2026: the card does not shade what is covered later. The processor does a little more | `openbf2.gfx.depthFirst 1` | before the map loads |

Most of these have not been tried in the game yet. The [README](../../README.md) says which. `depthFirst` once gave another sky and brightness on a GTX 1060, so compare the picture with it on and off.

`coarseSmoke`, `coarseShading` and `coarseWater` go from 0 (off) to 3 (coarsest). They change the picture a little. They do nothing with
Direct3D 9, with Direct3D 11 and on older cards.

## 5. For the one who makes a mod

Set these before a map loads, best in the settings file of the mod:

| Your mod has | Command |
| --- | --- |
| Models with very many triangles | `openbf2.gfx.autoLod 0.5` (the largest error on the screen, in pixels). `openbf2.gfx.autoLodTriangles 2000` says from how many triangles a material counts as heavy |
| Very large textures | `openbf2.gfx.textureFit 1`. If they do not fit into the memory of the card, the largest ones start one step smaller |
| Textures that look better at the same size | Put `my_wall_de_dx12.dds` in BC7 beside `my_wall_de.dds`, see [new texture formats](dx12-textures.md) |
| Much smoke and fire at the same time | `openbf2.gfx.particleRoom 4` (1 to 16 times the original number). Thick smoke then stays thick. It is cover, so all players of a server should have the same value |
| Shaders of its own for day, night or one map | `openbf2.gfx.useModShaders 1`, see [shader sets](tutorial-shader-sets.md) |

Height maps lie beside the textures that they belong to, in the same folder and in the same zip: `my_wall_deb.dds`, `my_wall_deb_h.dds` and `my_wall_deb_h.csv` with one number, the height. Turn them on with
`openbf2.gfx.heightMaps 1` and use a shader that reads them. The whole list is in [height maps beside the textures](dx11-dx12-renderer.md#height-maps-beside-the-textures).

To keep the original zips as they are, put such files into a zip of your own with the same paths, for example `Objects_dx12_client.zip`, and add this line to `ClientArchives.con` of your mod:

```
fileManager.mountArchive Objects_dx12_client.zip Objects
```

Files that belong to one level and only to the DX11 and DX12 renderers go into `Levels/<level>/client_dx12.zip`, beside `client.zip`. The game opens it by itself:
[one zip for the files of a level](dx11-dx12-renderer.md#one-zip-for-the-files-of-a-level). Do not change `client.zip`.

So that your players do not wait for the shaders, make a shader pack after your last change to the shaders:

1. Write `set BF2_SHADER_PACKMAKE=1` in your start file and load a day map. The maker goes through every terrain quality, every lighting quality, and antialiasing on and off by itself, so your own settings do not matter. That can be up to six times the work of a normal first start. `set BF2_SHADER_THREADS=16` (at most 16, not more than your processors) makes it shorter.
2. Play for a minute. The file is written again if the level used shaders that the loading screen did not know.
3. Load a night map in the same game. Its shaders are added.
4. Look in the renderer log for `[WARMUP] BF2_SHADER_PACKMAKE:`. It names the file, `openbf2-shaders.pack`, and has a line for each group of settings.
5. To add shaders in a later start of the game, write `set BF2_SHADER_PACKMAKE=2`.
6. Remove the line, and ship the file in your mod folder. Do not put it in a public source repository.

Each shader zip needs a pack of its own. A shader that is not in the pack is compiled on the computer of the player, so an old pack never gives a wrong picture. The part for all settings ran only on a test bench so far.

How to write shaders that work in all renderers: [dos and don'ts](shader-dx9-to-dx12.md).

## 6. When something is wrong

| What you see | What to do |
| --- | --- |
| The game stands still at the first start | Look at the counter on the loading screen. If it goes up, wait |
| Single short stops in the first minutes | A new shader or effect. The shaders are kept on the disk. With Direct3D 12 the stops become fewer with each start of a level: what the last games drew is made ready during the load. New places still stop. For those, try `openbf2.gfx.drawLater 1`: the game goes on, and things appear when they are ready. Not tried in the game yet |
| Stutter after you spawn, and you want to know why | Look in `RendDX9Rebuilt.log` for lines with `[DRAW] made in a draw`. They say how long new pipelines and shaders held the picture back |
| Alt+Tab in full screen freezes the picture | Take a build with the repair of 2026-12-26 "Alt+Tab in full screen minimises the game" (not confirmed on Windows yet), or play in a window |
| Wrong picture or a crash with `+dx12 2` | Try `+dx12 1`, then `+dx11 1`, then Direct3D 9. The first one that is right tells where the fault is |
| Frame lines in the menu are white or missing in place of yellow | Take a build of 2026-12-26 or later that has the repair "the frame lines of the menu keep their own colour" |
| Wrong picture after new shader files | Close the game and delete the folder `Documents\Battlefield 2\cache\_shared`. The next start compiles everything again |
| The picture does not come back after Alt+Tab | Close the game with Alt+F4. The lines `full screen: ...` in the error output of the game say when it was minimised and when it came back. `resetDevice:` in `RendDX9Rebuilt.log` gives the reason of a failed reset, at the end of the line |
| A fault that you want to report | Start with `set BF2_GFX_DX12_DRED=1`. The log then names what the graphics card did last. It costs FPS, so remove it afterwards |

## 7. Turn it off

Leave `+dx11` and `+dx12` out of the start file. Then the game uses Direct3D 9, and nothing of the new renderer runs.
