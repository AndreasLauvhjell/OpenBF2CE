# Weapon handling tutorial

This page shows how to use the merged weapon handling branch. The rules behind it, the values and the checks are in
[weapon-handling.md](weapon-handling.md). Everything here is a chosen design, not recovered Battlefield 2 behaviour.

## 1. What you need

- The client of this branch, and for a server the dedicated server of this branch. Client and server run the same
  simulation of the deviation, so use the same preset word and the same deviation values on both.
- A weapon with the components you want. A retail weapon has none of them, so only the zoom guard and the
  bipod-free parts work on it. Example tweak files: `docs/examples/weapon-sway/`, `examples/bipod/` and
  `examples/zoom-spring-guard/`.

| Feature | Weapon `.tweak` lines | Own guide |
|---|---|---|
| Sway | `ObjectTemplate.createComponent DefaultSwayComp`, then `ObjectTemplate.sway.*` | [weapon-sway.md](weapon-sway.md) |
| Free aim | `ObjectTemplate.createComponent FreeAimComp`, then `ObjectTemplate.freeAim.*` | README, section "free aim" |
| Bipod | `ObjectTemplate.createComponent DefaultBipodComp`, then `ObjectTemplate.bipod.*` | [bipod-deploy.md](bipod-deploy.md) |
| Deviation | `ObjectTemplate.createComponent DefaultRecoilDeviationComp`, then `ObjectTemplate.recoilDeviation.*` | [recoil-based-deviation-tutorial.md](recoil-based-deviation-tutorial.md) |
| Zoom guard | none; it works on every weapon | [zoom-spring-guard.md](zoom-spring-guard.md) |

## 2. Try a preset

1. Start a game on a flat map with a weapon that has sway, free aim and deviation.
2. In the client console: `openbf2.weapon.preset dream`.
3. On a dedicated server: `rcon login <password>`, then `rcon exec openbf2.sv.weapon.preset dream`.
   (On your own listen or test server, type the server line in the same way.)
4. Zoom in, hold the mouse still and fire. You should see the weapon sway and kick while the camera stays calm.
5. `openbf2.weapon.preset default` puts everything back to retail behaviour.

An unknown word prints `weapon.preset: still, truefreeaim, dream or default` on both sides.

## 3. Single switches

All start with `openbf2.` on the client. The server names have `sv.` after `openbf2.` (for the deviation).

| Switch | Default | Meaning |
|---|---|---|
| `deviation.visible 0/1` | 0 | the spread becomes visible sway and kick |
| `deviation.toRecoilRatio 0..1` | 1 | share of the spread that becomes sway and kick |
| `deviation.swayScale`, `kickScale`, `kickSmooth`, `sprayScale`, `maxSway`, `holdRemovesAll` | 1, 1, 0, 1, 0, 0 | size of the sway and kick; `maxSway` 0 = no cap |
| `renderer.freeAim 0/1` | 0 | free aim from the hip |
| `renderer.freeAimAds 0/1` | 1 | free aim while zoomed |
| `renderer.freeAimAdsMinFov` | 0.5 | smallest zoom factor with free aim (up to 2x) |
| `renderer.freeAimBipod 0/1` | 0 | 1 = free aim stays on while the bipod is deployed |
| `sway.scale` | 1 | strength of every weapon's sway; ignored while visible deviation is on |
| `zoom.safeSpring 0/1` | 1 | 0 = retail spring weight formula |

While visible deviation is on, the deviation's `swayScale` is the only sway knob. `sway.scale` has no effect then.

## 4. Settings file lines

This branch has no settings file example, so use these lines in the mod's `settings/openbf2-clientsettings.con`
(client) or `settings/openbf2-serversettings.con` (server). A line starts with a comment that says what it does.

```
// ---- weapon handling ----
// Preset: default, still, truefreeaim or dream. Type the same word on the server.
openbf2.weapon.preset dream
// Smallest zoom factor that keeps free aim while zoomed (0.5 = up to 2x).
openbf2.renderer.freeAimAdsMinFov 0.5
// 1 = free aim stays on while a bipod is deployed.
openbf2.renderer.freeAimBipod 0
```

Server file, one line per setting:

```
// ---- weapon handling ----
// Preset for the server side of the deviation. Same word as the client.
openbf2.sv.weapon.preset dream
```

A preset line must come before single value lines, because a preset puts the single values back.

## 5. If something looks wrong

| Symptom | Check |
|---|---|
| Nothing sways | the weapon has no sway component, or `deviation.visible` is 0 |
| The camera sways too | the sway is larger than the free aim box; lower `deviation.maxSway` or use `dream` |
| Free aim does nothing | the weapon has no `FreeAimComp`, or `renderer.freeAim` is 0 (a preset other than `default` turns it on) |
| Client and server disagree on the spread | the preset word or a deviation value differs between them |
