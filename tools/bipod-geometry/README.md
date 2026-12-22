# Tutorial: find a weapon's bipod foot

The bipod code needs to know where the foot of the legs is, seen from the gun. `bipodgeo.py` reads
this from the weapon model, so you do not have to guess it.

## What you need
- Python 3 (no extra packages).
- A mod folder with `Objects_client.zip`, or that zip, or an unpacked copy of it.

## 1. Run the tool
From the repository root:

```
python tools/bipod-geometry/bipodgeo.py "<BF2 folder>/mods/bf2"
```

Example output:

```
weapon                 verdict  gunFootForward     gunFootDown    leg  width
rulmg_rpk74            bipod              0.57            0.24   0.23   0.38
uslmg_m249saw          bipod              0.29            0.21   0.26   0.25
ussni_m82a1            check              0.11            0.04   0.14   0.02
```

| Column | Meaning (metres) |
|---|---|
| `gunFootForward` | From the gun's origin forward to the foot. |
| `gunFootDown` | From the gun's origin down to the foot. |
| `leg` | Foot to the top of the legs (the pintle, where the bipod joins the barrel). |
| `width` | Distance between the two feet. |
| `verdict` | `bipod`: legs found. `check`: short legs, look at the model before you use it. |

`--all` also lists moving parts that are no bipod.
`--tweaks <server archive>` also prints the `pivotDistance` / `pivotHeight` lines of the weapon `.tweak` files in that archive. These are not measured: the tool cannot derive them. The `1p leg` column says whether the leg part is in its rest pose in the last frame of the first-person zoom animation. The weapon meshes are modelled with the legs down, so `rest` means the legs are open there (M249, Type 95, Type 88, RPK-74, M82A1). `rotated` means the animation turns the legs away (M24): set `ObjectTemplate.bipod.legPart` (and `legPart2`) from the tool output, and the first-person legs are put back to rest while deployed. Each measured weapon also prints its `pivotDistance`, `pivotHeight` and leg part lines. The pivot is the foot seen from the camera in the first-person zoom pose (gun bone plus the foot in gun space).

## 2. Try the numbers in the game
This changes every weapon until you reset it. In the game console:

```
rcon login admin
rcon exec openbf2.sv.bipod.gunFootForward 0.29
rcon exec openbf2.sv.bipod.gunFootDown 0.21
```

Deploy on a sill and check that the legs stand on the edge. Reset both with the value `-1`.

## 3. Put them into the weapon
Add the lines to the weapon's `.tweak` in the mod's **server** objects archive, inside its
`DefaultBipodComp` block:

```
ObjectTemplate.bipod.gunFootForward 0.29
ObjectTemplate.bipod.gunFootDown 0.21
```

Without these lines a weapon uses `0.40` and `0.12`.

## How it works
1. The soldier skeleton (`3p_setup.ske`) names one bone per weapon part (`mesh1`, `mesh2`, ...).
2. The weapon's `standDeploy` animation swings one part from folded to open: the legs.
3. The foot is the lowest vertices of that part in the `.bundledmesh`; the pintle is the topmost.

## Limits
- A weapon without a `standDeploy` animation is not listed.
- A weapon whose legs are welded to the receiver is not found.
- The eye distance (`bipod.pivotDistance`, `bipod.pivotHeight`) is not computed.
