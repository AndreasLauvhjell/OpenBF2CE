# Tutorial: measure a weapon's bipod with bipodgeo.py

`bipodgeo.py` is a small Python program. It reads a weapon's model, the soldier skeleton and the
weapon animations from the mod archives, and prints, for every bipod weapon, the numbers the
bipod code needs: where the foot is, where the legs hinge, and where the foot is seen from the
camera. You paste the numbers into the weapon's `.tweak`. Nothing is guessed for weapons with
moving legs.

It does not change any file.

## What you need
- Python 3 (no extra packages).
- A mod folder with `Objects_client.zip` (for example `mods/bf2`), or that zip, or an unpacked
  copy of it.
- Optional: the server archive that holds the weapon `.tweak` files (for example
  `mods/<yourmod>/openbf2_weapons_server.zip`), to print the lines that are there today.

## 1. Run it
From the repository root. Quote paths that contain spaces.

```
python tools/bipod-geometry/bipodgeo.py "<BF2 folder>/mods/bf2"
python tools/bipod-geometry/bipodgeo.py "<BF2 folder>/mods/bf2" --tweaks "<BF2 folder>/mods/<yourmod>/openbf2_weapons_server.zip"
python tools/bipod-geometry/bipodgeo.py "<BF2 folder>/mods/bf2" --estimate
python tools/bipod-geometry/bipodgeo.py "<BF2 folder>/mods/bf2" --all
python tools/bipod-geometry/bipodgeo.py --help
```

| Option | What it adds |
|---|---|
| (none) | The weapons whose legs the third-person animation swings open: foot, hinge, pivot. |
| `--tweaks <zip>` | The `pivotDistance` / `pivotHeight` found in that archive, so you can compare old and measured. |
| `--estimate` | Weapons whose legs do not move in the animation (PKM, HK21, MG36, L96A1, M95, M82A1): the foot from the lowest vertices ahead of the receiver, the hinge from the top of that leg part. Marked `estim` and `(estimated)`; check them with `bipodview.py`. Combine with `--tweaks` to list only the weapons the archive has. |
| `--lines <file>` | Writes the measured tweak lines of the bipod weapons as a markdown file, ready to paste (with `--tweaks`: with the `.tweak` path inside that archive). |
| `--all` | Also moving parts that are no bipod (grenade launchers, mines, ...). They show verdict `no`. |

Example output for the vanilla M249 (`--tweaks` given):

```
weapon                 verdict  gunFootForward     gunFootDown    leg  width   1p leg pivotDistance/Height (tweak)
uslmg_m249saw          bipod              0.29            0.21   0.26   0.25     rest 0.43 / -0.31
                         -> ObjectTemplate.bipod.pivotDistance 0.43  ObjectTemplate.bipod.pivotHeight -0.31
                         -> ObjectTemplate.bipod.gunCamForward 0.142  ObjectTemplate.bipod.gunCamUp -0.105
                         -> hinge (top of the legs) forward 0.289  down -0.050  leg height 0.260
                         -> ObjectTemplate.bipod.legPart 4
```

## 2. Read the columns
All numbers are metres.

| Column | Meaning |
|---|---|
| `verdict` | `bipod`: legs found. `check`: short legs, look at the model (`bipodview.py`) before you trust it. `estim`: estimated (see below). `no`: a moving part that is no bipod (`--all`). |
| `gunFootForward` | From the gun's origin forward to the foot. |
| `gunFootDown` | From the gun's origin down to the foot. |
| `leg` | Foot to the top of the legs, the hinge (pintle) where the legs join the gun. |
| `width` | Distance between the two feet. |
| `1p leg` | `rest`: in the last frame of the first-person zoom animation the legs have the rest pose, which is open (the meshes are modelled with the legs down). `rotated`: the animation turns the legs away (M24); the legs have to be put back (`openLegs1p`, `legPart`). |
| `pivotDistance/Height (tweak)` | The two values found in the archive given with `--tweaks`, or `-`. |

The lines under a weapon:

| Line | Meaning |
|---|---|
| `pivotDistance`, `pivotHeight` | The foot seen from the camera in the first-person zoom pose: forward and up from the eye. This is the gun's place in the camera (`gunCam...`) plus the foot in gun space. Paste into the `.tweak`. |
| `gunCamForward`, `gunCamUp` | Where the first-person gun origin is seen from the camera, zoom pose. |
| `hinge ... forward / down / leg height` | The hinge (top of the legs) from the gun's origin, and the leg height. Down is negative above the origin. |
| `legHeight` | The leg height (foot to hinge) again as a tweak line, for the experimental `lockModel`. |
| `legPart`, `legPart2` | Mesh part numbers of the legs (one or two). |

## 3. Put the numbers into the weapon
Add the lines to the weapon's `.tweak` in the mod's **server** objects archive, inside its
`DefaultBipodComp` block (see [examples/bipod](../../examples/bipod/README.md)):

```
ObjectTemplate.bipod.gunFootForward 0.29
ObjectTemplate.bipod.gunFootDown 0.21
ObjectTemplate.bipod.pivotDistance 0.43
ObjectTemplate.bipod.pivotHeight -0.31
```

A build that knows `gunCamForward`, `gunCamUp`, `legPart` and `legPart2` also takes those lines. Do
not put a property into an archive before the game build you run knows it: an unknown property can
stop the weapon from loading. Without the lines a weapon uses `0.40` / `0.12` for the foot and the
template default for the pivot.

## 4. Try the numbers live
This changes every weapon until you reset it. In the game console:

```
rcon login admin
rcon exec openbf2.sv.bipod.gunFootForward 0.29
rcon exec openbf2.sv.bipod.gunFootDown 0.21
```

Deploy on a sill and check that the legs stand on the edge. Reset both with the value `-1`.

## Drawing a weapon: bipodview.py
`tools/bipod-geometry/bipodview.py` (needs Pillow) draws a weapon's mesh as a side and a front view with a centimetre grid, so you can see where the legs are:

```
python -I tools/bipod-geometry/bipodview.py "<BF2 folder>/mods/bf2" uslmg_m249saw <out folder> --foot 0.29 0.21 --leg 0.26
```
Parts have different colours (numbers in the legend). The black ring is the gun origin, red the foot, blue the hinge. Use it for weapons whose legs do not move in the animation: find the leg part, read off the foot and the hinge, and compare with the `--estimate` numbers.

## Weapons with fixed legs (`estim` rows)
PKM, HK21, MG36, L96A1 and M95 have no leg part that the third-person deploy animation moves: their
legs are part of the receiver mesh, or they lie along the barrel. The tool then takes the lowest
vertices ahead of the receiver. The result is an estimate. HK21 and PKM look too far forward
(the legs probably lie along the barrel): check them in the game before you keep the numbers. The M82A1
has short legs (verdict `check`).

## How it works
1. The soldier skeletons (`3p_setup.ske`, `1p_setup.ske`) name one bone per weapon part (`mesh1`,
   `mesh2`, ...).
2. The weapon's `standDeploy` animation swings one part from folded to open: the legs. That part is
   the leg part.
3. The foot is the lowest vertices of that part in the `.bundledmesh`; the hinge is the topmost.
4. In the first-person zoom animation (`..._zoom_stand.baf`, last frame) the gun bone is placed
   relative to the camera bone. The foot seen from the camera is that place plus the foot in gun
   space. The first-person and the third-person model share their origin.

## Limits
- A weapon without a `standDeploy` animation is not listed unless you give `--estimate`.
- A weapon whose legs are welded to the receiver (L96A1) is only estimated; draw it with `bipodview.py`.
- The pivot is exact for the pose it is measured in (first-person zoom); the engine's own extra
  offset for the first-person weapon, if any, is not included.
