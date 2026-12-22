# Tutorial: blood pools and splatter

## Turn it on or off

Type in the console (open it with the console key):

```
openbf2.effects.groundblood 2
```

- `0` off, and removes the blood that is on the ground
- `1` stains from hits only
- `2` stains and growing pools (default)

Type the command without a value to see the current value.

## Change how it looks

Each of these takes one value. Type the command without a value to read it. Values outside the range are clamped.

| Command (start with `openbf2.effects.groundblood.`) | Default | Range | Meaning |
|---|---|---|---|
| `lifetime` | 60 | 1-600 | seconds; blood fades with the decal lifetime (20 s), so values below 20 do not shorten it |
| `stain.dropHeight` | 3 | 0.5-10 | metres below a hit a stain may land |
| `stain.reachMin` / `stain.reachMax` | 1 / 4 | 0-20 | metres behind the hit |
| `stain.jitter` | 0.6 | 0-3 | sideways spread in metres |
| `stain.spacing` / `stain.spacingSeconds` | 0.35 / 0.3 | 0-5 / 0-10 | no second stain this close within this time |
| `head.sizeScale` / `head.reachScale` | 2 / 1.4 | 0.1-5 / 0-5 | head hit: size and distance, times a body hit |
| `maxHalfSize` | 2 | 0.05-2 | metres, upper limit of a stain |
| `pool.decals` | 12 | 1-32 | decals in a full pool |
| `pool.interval` | 1 | 0.1-10 | seconds between pool decals |
| `pool.spread` | 0.35 | 0-1.5 | metres from the centre |
| `pool.restSeconds` / `pool.restDistance` | 1.5 / 0.15 | 0.1-60 / 0.01-2 | a body that moves less than this for this long counts as at rest |
| `maxStains` / `maxPoolDecals` | 96 / 192 | 0-192 / 0-256 | live decals |
| `look0.texture`, `look1.texture`, `look2.texture` | blood1, blood3, anim_blood | path without extension | the three textures (path under `objects\effects\textures\blood\`) |
| `look0.color`, `look1.color`, `look2.color` | 0.2/0.008/0.008, same, 0.5/0.5/0.5 | each 0-1 | tint as r/g/b |
| `look0.minHalfSize`, `look0.maxHalfSize` (also look1, look2) | see source | 0.05-2 | stain size range in metres |

Example, a brighter red for the first texture:

```
openbf2.effects.groundblood.look0.color 0.5/0.02/0.02
```

## Keep the settings between starts

On this base the console commands last until you quit. A file that runs them at start exists in the separate branch `rf/feature/client-settings-file` (`mods/<mod>/settings/openbf2-clientsettings.con`, one command per line). Put the lines there if you use it.

## Turn it off

`openbf2.effects.groundblood 0`.

## Verify that it works

Start a map with bots, shoot one on open ground and look behind it: dark red stains. Kill it and wait a few seconds: a pool grows under the body.

## Known issues

- No blood on floors, bridges and walls.
- Some pool decals can be cut short when more than about 190 are alive at once (many deaths in a short time).
- **Unverified on this base:** the code was not compiled after the rebase onto `f8cd6928e`.
