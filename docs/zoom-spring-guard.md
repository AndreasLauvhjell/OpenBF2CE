# Zoom spring guard: tutorial

**Added by the `experimental/ce/fix/zoom-spring-guard` branch. The example files in
`examples/zoom-spring-guard/` were also added by this branch, so a reader can see how weapon data should
look. They are not retail data.** This branch has not been compiled yet.

## The problem

While a soldier aims, the first-person weapon uses two springs: the hip spring and a damped zoomed spring.
`Soldier::updateFirstPersonAnimations` blends them with a weight:

```
weight = 1 - (fov - aim) / (hip - aim)
```

- `fov` is the player's current vertical FOV in radians.
- `hip` is the camera's FOV when not zoomed. It is 1.1 rad (63 degrees).
- `aim` is the weapon's `ObjectTemplate.zoom.addZoomFactor`. It is an absolute vertical FOV in radians,
  not a multiplier. 0 means "camera FOV".

The weight is 0 at the hip FOV and 1 at the aim FOV. Retail does not clamp it and does not test the divisor
(`BF2.exe` `0x61D8A0`, Linux ia-32 `0x081B3D40`). Stock weapons never reach the bad cases. Mod data does:

| Data | Retail result |
|---|---|
| aim 1.1 (iron sight, no view change) | `fov < hip` never holds, so the zoomed spring never runs |
| aim 1.099, FOV drops to 1.0 (a sway or hold-breath zoom) | weight 100, the weapon flies off the screen |
| aim 1.1 and the test is bypassed | division by zero, NaN or infinity |

## What the guard does

- Aim factor within 0.05 rad of the hip FOV: no view change. The weight is 1 while the weapon is aimed.
- Every other weight is clamped to 0..2. Retail-like data (aim 0.9 and FOV 0.85 gives 1.25) is unchanged.
- Switch: `openbf2.zoom.safeSpring 1` (default) is the guard, `openbf2.zoom.safeSpring 0` is the retail formula.
  It is a client console command and takes effect at once.
- The Linux dedicated server keeps the shipped arithmetic; the guard is a view effect of the local player.

## Zoom factors: how to choose the values

A scope with magnification N uses `addZoomFactor = 1.0 / N`. 1.0 is the "base zoom level" for scopes. The hip
FOV stays 1.1. Irons and red dots use the hip FOV (1.1), so aiming does not zoom.

| Magnification | addZoomFactor (1.0 / N) | Hold-breath value (factor / 1.1) |
|---|---|---|
| 1.6x | 0.625 | 0.568 |
| 2x | 0.5 | 0.4545 |
| 3x | 0.333 | 0.303 |
| 4x | 0.25 | 0.227 |
| 5x | 0.2 | 0.182 |
| 6x | 0.1667 | 0.152 |
| 8x | 0.125 | 0.114 |
| 10x | 0.1 | 0.091 |
| 12x | 0.0833 | 0.076 |

The hold-breath column is for builds with the sway component's `holdZoomFactor` (see "Hold-breath zoom" below).
It is not used by this tree's stock components.

## Step by step

1. Open the weapon's `.tweak` file. Find its `ObjectTemplate.createComponent DefaultZoomComp` block.
2. List the zoom steps with `ObjectTemplate.zoom.addZoomFactor`. The first is `0` (camera FOV, the hip view).
   The second is the aimed view:
   - iron sight or red dot: `ObjectTemplate.zoom.addZoomFactor 1.1`
   - 4x scope: `ObjectTemplate.zoom.addZoomFactor 0.25`
3. Start the game with the weapon. Aim. The view stays at the hip FOV for an iron sight and the weapon moves
   to the zoomed spring (small weapon movement, as for any aimed weapon).
4. Type `openbf2.zoom.safeSpring 0` in the console and aim again. With an iron sight at 1.1 the zoomed spring
   no longer runs (retail behaviour). Type `openbf2.zoom.safeSpring 1` to get the guard back.

The example files show both cases:

- `examples/zoom-spring-guard/example_iron_sight.tweak` (**added by this branch**): zoom lines of an iron sight.
- `examples/zoom-spring-guard/example_scope_4x.tweak` (**added by this branch**): zoom lines of a 4x scope.

They contain only the zoom component lines. In a real weapon `.tweak` they sit inside the weapon's existing
template, next to the other `createComponent` lines. No extra `.comp` file is needed: `DefaultZoomComp` is part of
the engine, and the two files do not replace anything in the game data. Each file starts with a comment that says
it was added as an example.

## Hold-breath zoom (builds with the sway component only)

Some builds (for example BF2CE) have a sway component with `ObjectTemplate.sway.holdZoomFactor`, an absolute FOV
that the view moves to while the player holds breath. Then the weight above can reach beyond 1 (aim 0.25, hold
0.227 gives about 1.2 at hip 1.1; aim 1.099, hold 1.0 gave 100 without the guard). The guard clamps it to 2. For
an iron sight use aim 1.1 and hold 1.0; for a scope use hold = aim / 1.1. This tree does not contain that
component, so these lines would be ignored here.

## Checking it

Not compiled or tested in game yet. To check after a build: aim with an iron sight at 1.1 and with
`openbf2.zoom.safeSpring 1`; the weapon must stay in place and move like any aimed weapon. With
`openbf2.zoom.safeSpring 0` an iron sight at 1.1 has no zoomed spring.

## Better together

Each weapon-handling branch works alone, and they are meant to be combined. What improves when they are:

- **Sway (hold breath).** `sway.holdZoomFactor` and `holdZoomTime` give the hold-breath zoom: the view steadies and zooms a
  little (iron sights 1.1 to 1.0, scopes aim / 1.1). This exists only in the BF2CE build, not in this tree. The guard is what
  keeps the weapon on screen when that zoom takes the FOV below the aim factor.
- **PiP scope.** The scope lens reads the zoom FOV and the hold factor. With `addZoomFactor = 1.0 / N` the lens shows the
  correct magnification. Only in the combined BF2CE build.
- **Free aim.** Free aim is off while the aim factor is below `freeAimAdsMinFov` (0.5), so with the 1/N values it works with irons,
  red dots and up to 2x scopes. Only in the combined BF2CE build.
- **Recoil and deviation.** The crosshair and the deviation use the zoom state, so the aimed values follow the same zoom value.
  Only in the combined BF2CE build.

Used alone, this branch gives the guard, the console switch and the example data only.
