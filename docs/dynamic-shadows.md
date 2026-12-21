# Dynamic shadows

This guide describes the dynamic (sun) shadow changes of the `experimental/ce/feature/dynamic-shadow-improvements`
branch. Everything is client-only. A server needs no change, and retail servers and clients are not affected.
All values are `[CHOSEN, not recovered]` and are not retail behavior. The corrections to retail behavior are listed in
[Retail fixes](retail-fixes.md).

## What it changes

- **Stable sun-aligned shadow map (mode 4, default).** Retail fits a trapezoid map to the camera every frame
  and crops it to the casters of that frame. The map turns with the camera and the crop changes with the number of casters,
  so the sharpness comes and goes and the edges shimmer. Mode 4 uses a square orthographic map aligned to the sun, centred on
  the camera and moved only in whole texels. The shadows stay still while you move.
- **Larger shadow maps.** Retail clamps the size to 2048 (default 1024). This branch allows 256 to 16384. The default is 4096.
- **Constant edge smoothing.** The receiver shaders smooth the edge with four samples at a fixed UV offset (`0.5/1024` or
  `1/1024`). On a large map that offset is many texels, and a shadow shows ghost copies of its edge. The branch scales the
  receiver matrix so that the offset is the same number of texels at every size. No shader file is changed.
- **Driver shadow.** The driver of a vehicle in cockpit view now sees the shadow of the vehicle.
- **Own shadow.** The local soldier can cast a shadow in first person. The shadow is drawn by a stand-in soldier that is posed from
  your movement. Your real soldier, its hit skeleton and its animation are not changed.

## Console commands

| Command | Values | Default | Effect |
| --- | --- | --- | --- |
| `openbf2.shadows.mapSize <n>` | 256 to 16384 | 4096 | Shadow map size in texels. A bigger map gives sharper shadows and uses more video memory. |
| `openbf2.shadows.distance <m>` | 5 to 300 | 40 | Half-width of the mode 4 map around you, in metres. A smaller value gives a sharper map. Shadows farther away are not drawn. |
| `openbf2.shadows.softness <t>` | 0.1 to 32 | 1 | Width of the edge smoothing in texels. 1 equals the retail look at 2048. Larger is softer. |
| `openbf2.shadows.cropMode <m>` | 0 to 4 | 4 | 0 = retail crop. 1 = steady crop. 2 = no caster crop. 3 = crop of casters near you. 4 = stable sun-aligned map. |
| `openbf2.shadows.ownVehicle <0/1>` | 0 or 1 | 1 | The driver sees the shadow of the vehicle. |
| `openbf2.shadows.ownSoldier <0/1>` | 0 or 1 | 0 | Your own soldier casts a shadow in first person. The game setting for dynamic first-person shadows must be on. |
| `openbf2.shadows.nearCropRadius <m>`, `openbf2.shadows.minCropSize <u>` | metres, clip units | 30, 0.25 | Mode 3 only. |

Type a command without a value to see the current value. The values reset at the next start until a client settings file
loads them.

## Video memory

The map uses two textures and a depth surface. These are estimates, not measurements:

| mapSize | Video memory |
| --- | --- |
| 2048 | about 40 MB |
| 4096 | about 160 MB |
| 8192 | about 640 MB |
| 16384 | about 2.7 GB |

Many cards cannot make a texture of 16384 texels. If the size is refused, the previous size stays. The CPU cost of the
shadow pass does not depend on the size (measured about 0.6 ms at 4096 and at 16384 in the same scene); it depends on the number of casters.

## Tuning

1. Start with `openbf2.shadows.mapSize 4096` and `openbf2.shadows.distance 40`. This is a good balance.
2. For sharper shadows close to you, lower `distance` (for example 15 to 25) before you raise `mapSize`.
   The texel size is `2 * distance / mapSize` metres.
3. For soft edges on a large map, raise `softness` (2 to 4).
4. If your card runs out of video memory, lower `mapSize`.
5. To compare with the old behavior: `openbf2.shadows.cropMode 0`.

## Known limits

- With mode 4, shadows beyond `distance` metres are not drawn, and a low sun gives long, thin shadows with a lower density.
- A shadow that falls far from its caster (a helicopter 30 to 40 m above the ground) can be cut at the edges of terrain
  squares. The terrain draws a shadow only on the terrain nodes that overlap the caster's stretched footprint
  (`QuadPatch::gatherShadowRecord`). This is retail behavior and is not fixed in this branch.
- Own shadow: weapons, helmets and ghillie suits cast no shadow. On foot only. One-shot animations (fire, reload) can be missing.
  The first-person arms and weapon get no dynamic shadows while the own shadow is on.
- Sizes above 2048 do not scale the point and spot light shadow atlas. It is built for the retail sizes only.
- This branch was not run in game in the form that is published here. The parts were tested in the 003 test build of the project
  on top of an older base. Treat it as experimental.

## Files

- `Code/BF2/Geom/XpLightManager.cpp`: map fit (`calculateStableOrthoShadowMatrix`), crop modes, map size clamp, receiver matrix scale, vehicle and own-shadow hooks.
- `Code/BF2/Geom/LightManagerConsole.cpp`: the `openbf2.shadows.*` commands.
- `Code/BF2/Geom/QuadPatch.cpp`: the terrain skips the first-person record unless it holds own-shadow stand-ins.
- `Code/BF2/Game/Objects/Game/SoldierShadowProxy.cpp/.h`: the own-shadow stand-in and its console command.
