# Tutorial: graphics maximizing

You need nothing but the optional file `openbf2-graphics.con`. Without it the game is vanilla.

1. Open `mods/<mod>/settings/` (the mod you start with `+modPath`). Create the folder if it is missing.
2. Copy [openbf2-graphics.con.example](content/graphics-maximizing/openbf2-graphics.con.example) there. Rename it `openbf2-graphics.con`.
3. Check that the file has `openbf2.gfx.enabled 1`. Without it every other line does nothing.
4. Start the game and load a level. The file is read again at every level load.
5. Change a value in the console to try it live, for example `openbf2.gfx.lodMult 2`. Values marked "level load" in the
   [feature page](graphics-maximizing.md) need a new level.
6. Read `openbf2-gfx.log` if something does not work. It lists every value read and every line it did not understand.
7. To go back to retail: `openbf2.gfx.enabled 0`, live. Nothing needs a restart.

Every command, value, default and limit: [feature page](graphics-maximizing.md).

## Example presets

**These are starting values. Nobody tested them.** The costs are guesses. Change one value at a time and watch the frame rate.

Quality (target: 4K at high frame rate on a strong GPU):

```
openbf2.gfx.enabled 1
openbf2.gfx.anisotropy 16
openbf2.gfx.lodMult 1.5
openbf2.gfx.terrainLodMult 1.5
openbf2.gfx.terrainTileNearMult 2
openbf2.gfx.decalLifeMult 2
```

Far view (more CPU and GPU, for the strongest PCs):

```
openbf2.gfx.enabled 1
openbf2.gfx.anisotropy 16
openbf2.gfx.lodMult 2
openbf2.gfx.lodMultVehicle 2
openbf2.gfx.lodMultSoldier 2
openbf2.gfx.cullMult 1.5
openbf2.gfx.terrainLodMult 2
openbf2.gfx.grassMult 1.5
openbf2.gfx.grassMaxMult 2
openbf2.gfx.overgrowthDistMult 1.5
openbf2.gfx.particleDistMult 1.5
openbf2.gfx.waterQualityMin 3
```

Light (only filtering, almost no cost): `enabled 1`, `anisotropy 16`.
