# Weapon handling (branch `bf2ce-weapon-handling`)

This branch carries eight weapon handling features together: the zoom spring guard, weapon sway, free aim,
bipod deploy, recoil based deviation, exact fire rate, suppression and the picture-in-picture (PiP) scope. Each feature still works alone on its own branch. Here they are merged
and the points where they meet are settled. Everything on this page is a chosen design, not recovered
Battlefield 2 behaviour. A missing partner never causes an error: the feature next to it simply has no effect.

## Presets

One command sets a whole preset on each side. Type the same word on the client and on the server.

| Side | Command |
|---|---|
| Client | `openbf2.weapon.preset <word>` (sets the deviation values and the free aim values) |
| Dedicated server | `rcon exec openbf2.sv.weapon.preset <word>` (sets the deviation values) |

Words: `still`, `truefreeaim`, `dream`, `default`. An unknown word prints the same message on both sides:
`weapon.preset: still, truefreeaim, dream or default`. `default` is retail behaviour.

`dream` on the client: the camera takes all of the mouse (hip and zoomed), sway stays on the weapon (hip and zoomed),
recoil lifts the camera, and the view does not counter the recoil. The hip box stays the weapon's own value. The zoomed box is 8 x 6 degrees (measured at the hip view; it
shrinks with the zoom). On the server: visible deviation on, `kickScale 0`, `kickSmooth 0.1`, and the sway is
capped at 2.5 degrees (`maxSway 2.5`) so that it fits the zoomed box, see "Sway and the free aim box" below.

PiP and fire rate switches do not touch the presets. A preset never changes `openbf2.renderer.pipScope*`,
`openbf2.sv.fireRate` or the suppression values; they stay as the player or the server set them.

## Which value wins

The same order everywhere, from strongest to weakest:

1. A value typed in the console after the preset (for example `openbf2.renderer.freeAimAdsShare 0.5`).
2. A line in the weapon's `.tweak` file.
3. The preset.
4. The code default.

A preset writes console values only. It first puts every single console value back to "no choice", so typing
a preset after single values replaces them. A tweak line that repeats the code default counts as not written.

## Who controls what

| Quantity | One owner | Others only read it |
|---|---|---|
| Spread cone, shot direction noise | deviation (retail comp and the deviation comp) | sway, crosshair gap |
| Kick, spray, climb | recoil comp (with the deviation kick) | free aim (camera side) |
| Size of the sway while visible deviation is on | deviation `getSwayAmplitude()` | sway |
| Shape, ramp and hold of the sway | sway comp | |
| Bipod modifier on deviation, recoil | bipod comp | deviation, recoil |
| Where sway and kick are drawn (camera or weapon) | free aim, client render only; it never changes the shot direction | |
| Zoom FOV and spring weight | zoom comp with the spring guard | sway (hold zoom), free aim, PiP |
| When a round leaves the weapon | fire rate: `FireComp::currentRoundsPerMinute()` (the rate now, per mode, live changes included) | deviation and recoil (kick and spray arrive once per round), fire sound |
| Suppression factor on the sway | suppression: one source, `suppression::clientLevelFraction()`, handed to the sway with `setSwaySuppressionSource`; the sway turns it into `suppressionSwayFactor` | PiP (dark band) reads the same meter through event 40. The deviation never reads suppression, so the meter counts once |
| The scope lens picture | PiP (client render only) | PiP reads the sway's `holdZoomFactor`, free aim's `viewScale` and the zoom comp's FOV; free aim reads PiP's shown FOV while a lens shows |

## Free aim and zoom factors (`freeAimAdsMinFov`)

Free aim while zoomed works only for zoom steps whose field of view factor is at least `openbf2.renderer.freeAimAdsMinFov`
(default **0.5**). The factor is the zoom step's value divided by the hip view: 1.0 is no zoom, 0.5 is a 2x view,
`1/N` is an N times view. So with the default free aim works up to 2x. A scope with a fixed zoom overlay is always
centred, and a weapon's `freeAim.ads` line (above 0 forces it on, 0 forces it off) overrides the factor check.
The value is kept at 0.5 on purpose; a preset does not change it. The zoom spring guard (`openbf2.zoom.safeSpring`)
makes a `1/N` zoom step safe with sway hold zoom, so the two features do not limit each other here.

## Things the player may notice

- Hold zoom of the sway changes the main view and the first-person weapon, not only the lens.
- The free aim crosshair and the deviation spread gap draw the same item. The free aim crosshair is kept, then the gap.

## Sway and the free aim box

With free aim, sway kept on the weapon moves the weapon inside the box. What the box cuts off moves the camera
instead, so a large sway would make the camera sway again. The largest sway comes from the deviation:
`amplitude = swayPerDeviation (0.81) x steady deviation x deviation.scale x swayScale x ratio`, in degrees,
where steady deviation = (minDev + speed + turn + misc) x pose x zoom.

| Weapon (retail values) | Zoomed, standing, still | Zoomed, standing, moving | Standing, moving and jump |
|---|---|---|---|
| Rifle (M16A2: minDev 0.3, speed 1, misc 3, stand 1.5, zoom 0.8) | 0.29 | 1.3 | 4.2 |
| Machine gun (M249: minDev 0.3, speed 3, misc 3, stand 3.5, zoom 1) | 0.85 | 9.4 | 17.9 |

The zoomed box at 1.1 zoom is 8 x 6 degrees; at the smallest zoom that free aim covers (factor 0.5) it shrinks to
about 3.3 x 2.5 degrees. So a moving machine gun clipped the box, and a rifle did at jump. The `dream` preset
therefore caps the sway at 2.5 degrees (`openbf2.deviation.maxSway`, live; 0 removes the cap) and uses the 8 x 6 box.
A weapon's `recoilDeviation.maxSway` tweak line is a second cap; the smaller one wins. A scope below 2x zoom keeps
the aim centred and is not affected. With `still` and `truefreeaim` the sway is not capped.

## Things the player may notice

- Hold zoom of the sway changes the main view and the first-person weapon, not only the lens.
- The free aim crosshair and the deviation spread gap draw the same item. The free aim crosshair is kept, then the gap.

## Fire rate, suppression and PiP (added to this branch)

- **Fire rate** (`core/ce/feature/realistic-fire-rates`): a round is fired on the exact schedule of the weapon's
  rate, several rounds on one tick above the tick rate. The deviation and recoil comps run in `postFire`, which the
  fire loop calls once per round, so kick and spray follow the real rate. Console: `openbf2.sv.fireRate`,
  `openbf2.sv.fireRateReset`, `openbf2.fireRateInfo`. It uses extension channel messages 15 and 16 (capability bits
  15 and 16).
- **Suppression** (`ce/feature/suppression-clean-20261215`): the meter from near misses and close explosions, the
  screen effect and a sound. It uses extension channel message 8 (capability bit 8). Console:
  `openbf2.suppression.effectScale`, `openbf2.suppression.sound`, `openbf2.sv.suppression.fillScale`, and the
  `ObjectTemplate.suppression.*` and `suppressionMeter.*` tweak lines.
- **PiP scope** (the `ce/feature/pip-scope-aim` line, rounds 1 to 9): a picture-in-picture lens for a weapon with a
  lens setting. It is client only, off by default (`openbf2.renderer.pipScope 1`). With free aim the lens follows the
  weapon's aim (`pipScopeFollowAim`), with sway holding breath zooms the lens (`pipScopeHoldBreathZoom`), with
  suppression the world around the lens darkens (`pipScopeSuppression`). The PiP branch that sits on the multithreaded
  render base (`experimental/ce/feature/pip-scope`) is not used: it needs `Core/Mt`, which this tree does not have.

The channel ids in use here: messages 8, 15, 16 and capability bits 8, 15, 16 on category 7 (see
`META\notes\net\channel-registry.md`). Deviation uses no channel message in this tree.

## Name tags in the PiP lens (`openbf2.renderer.pipScopeTags`)

A client console switch, default **0** (off). With 0 the PiP scope works as before and needs no SDF name tag code.

| Value | Effect | Needs |
|---|---|---|
| 0 | tags stay where the main view draws them (default) | nothing |
| 1 | a soldier tag that falls on the lens disc moves to where the lens shows that soldier, or is hidden if the lens does not show him | the PiP scope; hook in `NametagManager::update` (ported from 003 `2a9f71045`) |
| 2 | like 1 for every name tag and 3D icon | same |
| 3 | PiP leaves the tags alone; the name tag code draws its own lens copy from `pipScopeGetLens` (003 `e9b3a6152`, `10a031db4`) | the SDF name tag code (`3a772d58e`, `NametagDrawFrame.h`, `NametagLens.h` from `bc5f03099`). Without it, setting 3 logs one line and does nothing |

The guard is `__has_include("../Geom/NametagDrawFrame.h")` in `RendDX9/PipScope.cpp`. Not taken: `bc5f03099` and `fee11b7e4` (the lens copy inside the SDF tag renderer). The switch is not part of any preset.

## What 003 has that this branch does not (checked 2026-12-22)

| Item | 003 commits | Why it is not here | What is needed |
|---|---|---|---|
| Mode 3 of `openbf2.renderer.pipScopeTags` (second copy of the tags in the lens) | `bc5f03099`, `fee11b7e4` (+ `[TEMP]` `2dec75565`); the PiP side `2a9f71045`, `e9b3a6152`, `10a031db4` IS taken | The tag renderer part does not apply. They need the SDF name tag code (`NameTagRendererSdf.inl`, `NametagManagerLanes.inl`, from `3a772d58e`) and the draw frame (`NametagDrawFrame.h`, from `7e742b756`, `openbf2.mt.nametagFrame`). Neither exists on `f8cd6928e`. | The SDF name tag branch first, then these commits. The PiP side (`PipScopeGetLens`) is only a few lines and can follow. |
| Sway axis step fix | `943f82f60` | Nothing to fix here. This tree has no fine mouse axis, so the sway delivers retail steps (100 per unit), the same as the base. | When the fine axis input (`67363b28b`, channel switches `clientFineAxisEnabled`, `hostFineAxis`) lands, apply `943f82f60`: the sway step follows `clientFineAxisEnabled() \|\| hostFineAxis()`. |
| `openbf2.drop.bipodStand`, `drop.bipodWeapons` | `c354c1489` (helmet-and-weapon-drops; also in squash `13d59d04d`), `DroppedGear.h`, `Particle.cpp` | These switches belong to the falling weapon feature (dropped weapons), not to the aim chain. `DroppedGear.h` does not exist on the base. | the helmet-and-weapon-drops branch. Not part of the weapon handling branch. |
