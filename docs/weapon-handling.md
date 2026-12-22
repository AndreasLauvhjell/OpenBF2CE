# Weapon handling (branch `bf2ce-weapon-handling`)

This branch carries five weapon handling features together: the zoom spring guard, weapon sway, free aim,
bipod deploy and recoil based deviation. Each feature still works alone on its own branch. Here they are merged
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
recoil lifts the camera, and the view does not counter the recoil. The box sizes stay the weapon's own values
(default zoomed box 4.6 x 3.2 degrees, measured at the hip view). On the server: visible deviation on,
`kickScale 0`, `kickSmooth 0.1`.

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
| Zoom FOV and spring weight | zoom comp with the spring guard | sway (hold zoom), free aim |
