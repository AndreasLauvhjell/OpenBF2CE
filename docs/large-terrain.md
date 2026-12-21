# Large terrain

Terrain above 1024 cells per side. `[CHOSEN, not recovered]` throughout: retail has no such files.

## Limit in the retail format

`terraindata.raw` version `0x1A` uses 128-cell patches and a quadtree (the culler) over them. A culler node
stores its eight neighbours as 16-bit node indices (`0xFFFF` none) and its patch as an 8-bit index
(`0xFF` none) (`RendDX9.dll` `0x100E2FF0`).

| Cells per side | Patches | Culler nodes | Fits `0x1A` |
|---|---|---|---|
| 1024 | 64 | 5461 | yes |
| 2048 | 256 | 21845 | no (patch index) |
| 4096 | 1024 | 87381 | no (both) |

## Version `0x101A`

Identical to `0x1A` except the culler node record:

| Field | `0x1A` | `0x101A` |
|---|---|---|
| neighbours | 8 x u16, `0xFFFF` none | 8 x u32, `0xFFFFFFFF` none |
| bounds | 6 x f32 | 6 x f32 |
| three flag bytes | 3 x u8 | 3 x u8 |
| patch index | u8, `0xFF` none | u32, `0xFFFFFFFF` none |

The version compares above `0x1A`, so every other versioned block is read as in `0x1A`. The editor's
terrain compile writes `0x101A` only when the grid does not fit `0x1A`; levels up to 1024 cells stay
loadable by the retail game. The renderer reads both. Dedicated servers do not read `terraindata.raw`.

## Editor

New levels take sizes up to 4096 cells, for a level of at most 8192 m (4096 cells at 2 m, or 4096 m at
1 m). Sizes above 1024 need the 64-bit editor and get 64-square flat lightmaps.

## Client

Use the 64-bit client. A 4096-cell terrain holds about 400 MB of patch vertices before textures, which
the 32-bit client (2 GB of address space) is unlikely to fit.

## Not verified

- Loading, drawing and frame rate of a 2048 or 4096 level.
- Editable terrain (`+editableTerrain 1`) and its memory use at these sizes.
- Overgrowth, undergrowth, lightmap baking, packing to `client.zip` and bot navigation at these sizes.
- Spawn group positions use 8 bits per axis over the world size: 16 m steps in a 4096 m world, 32 m in
  8192 m.
- Networked positions, projectiles and the minimap in an 8192 m world.

## More than six ground textures

`[CHOSEN, not recovered]`. Retail content has six detail (ground) textures. A patch keeps their weights in
two packed detail maps (layer `3k + c` is byte `c` of map `k`), and its water layer record has index 6.

OpenBF2 takes up to twelve, in up to four detail maps (`_1` to `_4`):

| | Six layers (retail) | Twelve layers |
|---|---|---|
| Detail textures listed in `terraindata.raw` | 6 | 12 |
| Water layer index | 6 | 12 |
| Detail maps per patch | `_1`, `_2` | `_1` to `_4`, each only when a layer needs it |
| Loads in retail | yes | no |

- The renderer numbers the water layer by the detail texture count and loads a detail map only when a
  patch reaches its three layers. The shaders are unchanged: each layer is one additive pass that samples
  one weight map. Each extra layer on a patch therefore costs one more draw call there.
- The editor's compile writes twelve textures only when a patch has weight in layer 7 or higher.
- The editable terrain holds twelve weight maps per patch and set, twice retail's memory.
- The layers' low-detail types are recovered from compiled maps only for levels with six textures. A level
  with more keeps its types in `Editor/GroundProperties.con`.
- Game and editor need the same build: the renderer's editable-terrain classes changed size.
