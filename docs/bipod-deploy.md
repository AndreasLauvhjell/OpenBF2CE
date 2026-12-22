# Bipod deploy: tutorial and switch reference

`DefaultBipodComp` lets a soldier rest a bipod weapon on a sill, ledge, wall or the ground. It is
`[CHOSEN, not recovered]` mod code, not retail behaviour. Client and server run the same state
machine; the server's values count and are sent to every client.

## Measure your weapon: bipodgeo.py
The program [`tools/bipod-geometry/bipodgeo.py`](../tools/bipod-geometry/README.md) (Python 3, no
extra packages, changes no file) reads the weapon mesh, the soldier skeletons and the weapon
animations from the mod archives and prints, per weapon, the foot (`gunFootForward`, `gunFootDown`),
the leg height and hinge, the leg parts, and the foot seen from the camera (`pivotDistance`,
`pivotHeight`). Run it from the repository root:

```
python tools/bipod-geometry/bipodgeo.py "<BF2 folder>/mods/bf2"
python tools/bipod-geometry/bipodgeo.py "<BF2 folder>/mods/bf2" --tweaks "<BF2 folder>/mods/<yourmod>/openbf2_weapons_server.zip" --estimate
```

Paste the printed `ObjectTemplate.bipod.*` lines into the weapon's `.tweak` in the server archive
(section 3 lists them). `--tweaks` shows the values that are there today beside the measured ones,
`--estimate` adds the weapons whose legs do not move (PKM, HK21, MG36, L96A1, M95), which are only
estimated, `--all` also lists parts that are no bipod. The columns and the options are explained in
[tools/bipod-geometry/README.md](../tools/bipod-geometry/README.md). The M249 reads, for example,
`pivotDistance 0.43`, `pivotHeight -0.31`, `gunFootForward 0.29`, `gunFootDown 0.21`.

## The three things the bipod is made of (plain words)
- **Snap point** (`gunFootForward`, `gunFootDown`; also `snapPointForward`, `snapPointDown`, the same values): the place on the weapon where the bipod foot is, from the gun's origin ahead and down. On the support it is the point the deploy puts on the edge of the sill, or on the ground (the "snap", `snapTime`, `sillSnap`).
- **Pivot point** (`pivotDistance`, `pivotHeight`; with `lockModel 1` also `legHeight`): the point the view turns about. Old model (`lockModel 0`): the foot, seen from the eye (ahead and up from the eye). New model (`lockModel 1`): the hinge at the top of the legs, `legHeight` above the foot.
- **Eye to gun** (`gunCamForward`, `gunCamUp`): where the first person gun's origin is seen from the camera in the zoom pose. `lockModel 1` places the gun from it. When a weapon has none, they are derived from the pivot and the snap point, so old tweaks keep working.

## 1. What it does
1. Press aim at a valid support: after `deployTime` the weapon is deployed and the view zooms.
2. Deployed, the view stays inside a yaw and pitch arc around the deploy aim.
3. The weapon snaps to the sill edge (`sillSnap`). Where the bipod cannot stand but the weapon can lie
   on the support, the gun itself rests on it (`sillRest`).
4. Third person: the soldier uses the stationary machine gun animation, blended from sit to stand by
   the aim; the gun sits on the aim line, the feet stay on the ground, the arms reach for the gun.
5. Prone, pushing past the arc plays the soldier's prone turn animation; other players see it.
6. Crouched, the crouch key can be released (`crouchHold`); standing, crouch ducks behind cover.
7. Leaving the sights does not lift the bipod (`stayDeployedAfterAds 1` is the default). Moving (WASD, with or without sprint), the prone key, changing weapon, dying, entering a vehicle, being pushed away or losing the support lift it. The jump key and the sprint key alone do nothing (`jumpSprintLifts 0`, the default). `stayDeployedAfterAds 0` brings back "leaving the sights lifts it".

## 2. Where a value lives
| Where | Names | Who sets it |
|---|---|---|
| Weapon `.tweak` in the server archive | `ObjectTemplate.bipod.<name>` | Per weapon, at load. Console too, while a weapon template is active. |
| Server console (rcon) | `openbf2.sv.bipod.<name>` | Global, all weapons. The server sends it to every client. |
| Client console | `openbf2.bipod.<name>` | Global. The server overwrites it on the next change or resend. Only `crouchHold` is the client's own. |
| Old global names | `ObjectTemplate.bipodExperimental`, `bipodSnap`, `bipodSnapMax`, `bipodLock`, `bipodDuck`, `bipodTurnRedeploy`, `bipodSillSnap` | Same values as the matching `openbf2.*` ones below. |
| HUD script | `Menu/HUD/HudSetup/OpenBF2/BipodIcons.con` | A mod that ships the file shows the icons. |

Test on a server with `rcon login admin`, then `rcon exec openbf2.sv.bipod.<name> <value>`. Set a
switch to its default (or `-1` where the default is "the weapon's own") to reset it.

## 3. Weapon properties (`ObjectTemplate.bipod.*`)
| Property | Default | Meaning |
|---|---|---|
| `deviationModifier` | 0.8 | Factor on the prone deviation while deployed and zoomed (ADS). |
| `deviationModifierHip` | 0.9 | The same, deployed but not zoomed (right mouse left the sights). |
| `recoilModifier` | 0.4 | Factor on the recoil force while deployed and zoomed. |
| `recoilModifierHip` | 0.6 | The same, deployed but not zoomed. |
| `yawArc` | 45 | Degrees to each side on a ledge. |
| `yawArcProne` | 30 | Degrees to each side when prone. |
| `pitchArc` | 20 | Degrees down (and the window size) from the deploy aim. |
| `deployTime` | 0.4 | Seconds from the press to deployed. |
| `pivotDistance` | 0.5 | Metres from the eye to the bipod foot, along the aim. Also the view pivot. 0 = no foot: any support under the eye line works. |
| `pivotHeight` | -0.2 | Metres up from the aim line to the foot (negative = below). |
| `footRadius` | 0.25 | Radius of the ball around the foot that must touch a support. |
| `maxPitchUp` | 30 | Degrees up the aim may be at the press, and the room up. |
| `undeployTime` | 0.3 | Seconds the lift takes (no deploy during it). |
| `snapTime` | 0.3 | Seconds to ease the eye into and out of the sill snap. |
| `gunFootForward` | 0.40 | Metres from the gun's origin forward to the foot (third-person gun fit). |
| `gunFootDown` | 0.12 | Metres from the gun's origin down to the foot. |
| `gunCamForward` | -99 (unset) | **EXPERIMENTAL (lockModel 1).** Metres: where the first person gun origin is seen from the camera, ahead, in the zoom pose. `bipodgeo.py` prints it. Unset: derived as `pivotDistance - gunFootForward`. |
| `gunCamUp` | -99 (unset) | **EXPERIMENTAL (lockModel 1).** Same, up. Unset: derived as `pivotHeight + gunFootDown`. |
| `snapPointForward` / `snapPointDown` | = `gunFootForward` / `gunFootDown` | The same two values under their plain name (the snap point on the weapon). Either name works, also as the global switch. |
| `legHeight` | -1 (0.25) | **EXPERIMENTAL (lockModel 1).** Metres from the foot up to the hinge (the pintle the gun turns about). `bipodgeo.py` prints it as `leg height`. |
| `startAds` | 1 | 1: deploy from the aim press and zoom. 0: no zoom; moving lifts. |
| `stayDeployedAfterAds` | 0 | Per weapon. The global switch below (default 1) overrides it unless it is -1. |
| `readyIcon`, `deployedIcon` | `Ingame/Bipod/bipod_ready.tga`, `bipod_deployed.tga` | HUD icons. |
| `iconPosX`, `iconPosY` | 384, 380 | HUD icon position on the 800x600 HUD canvas. |

`gunFootForward` and `gunFootDown` can be read from the weapon model: see
[tools/bipod-geometry/README.md](../tools/bipod-geometry/README.md).

## 4. Global switches (`openbf2.bipod.*` client, `openbf2.sv.bipod.*` server)
Order is the order the server sends them. `-1` means "the weapon's own value".

| Switch | Default | Meaning |
|---|---|---|
| `experimental` | 1 | Master for `snap`, `lock`, `duck`, `turnRedeploy`. |
| `snap` | 1 | Under `experimental`: the eye moves up or down so the foot sits on the support. |
| `snapMax` | 0.15 | Largest `snap`, metres. |
| `lock` | 0 | Under `experimental`: deployed, the move keys do nothing. |
| `duck` | 1 | Under `experimental`: crouch while deployed standing ducks behind cover. |
| `turnRedeploy` | 1 | Under `experimental`: prone, turning past the arc lifts the bipod and it goes down when the view stops. |
| `sillSnap` | 1 | The foot goes to the near edge of the support. Not under `experimental`. |
| `snapTime` | -1 | Seconds of the eye shift; -1 the weapon's own. |
| `groundGrace` | 0.25 | Seconds not grounded that are ignored. |
| `stayDeployedAfterAds` | 1 | 1 for all weapons (default): zooming out keeps it deployed, and pressing aim again zooms in without a new deploy. 0 lifts the bipod when you leave the sights. -1 the weapon's own. |
| `pose` | 2 | Third-person body: 0 off, 1 hips and legs of the stationary MG animation, 2 whole body. Standing and crouched. |
| `bodyFollow` | 1 | The body follows the eye shift: 0 off, 1 level, 2 level and height. |
| `poseBlend` | -3 | Sit-to-stand blend: -1 sit .. 1 stand fixed; -2 follows the gun height; -3 the stationary MG rule (pitch and height mixed). |
| `poseTurn` | -2 | Turn frame: -1 .. 1 fixed; -2 follows the look yaw from the deploy. |
| `poseOffsetY` | 0 | Metres up for the animated body. |
| `poseOffsetZ` | 0 | Metres forward for the animated body. |
| `gunFit` | 1 | 1: third-person gun on the aim line, foot on the support, body moves with it. 0 off. |
| `gunFootForward` | -1 | Same as the weapon property, for all weapons. |
| `gunFootDown` | -1 | Same. |
| `stationaryThirdPerson` | 1 | Stationary MGs allow the chase camera views. |
| `poseSitHeight` | -0.10 | Metres: the gun's height in the soldier frame with the sit animation. |
| `poseStandHeight` | 0.25 | The same with the stand animation. |
| `proneDrop` | 0 | Lying, the gun fit may lower the body to the aim line. |
| `fitLimit` | 2 | 0 off; 1 the body moves at most `fitLiftMax` up and `fitDropMax` down for the fit; 2 also a hard pitch window. |
| `fitLiftMax` | 0.10 | Metres up. |
| `fitDropMax` | 0.10 | Metres down. |
| `fitSlack` | 0.05 | Metres added to both ends of the window. |
| `soldierHeight` | 1.80 | Metres; scales the sit and stand heights. |
| `poseBlendCurve` | 1.0 | Above 1 pushes the follow toward the sit and stand ends (`poseBlend` -2). |
| `deployCheck` | 1 | 0 off; 1 no deploy when the gun would lie below the window; 2 also above it. |
| `turnPushTicks` | 8 | Prone turn redeploy: ticks pushing past the arc before the lift. |
| `turnStillTime` | 0.3 | Seconds still before it goes down again. |
| `proneTurnAnim` | 1 | Prone, pushing past the arc: 0 off, 1 the soldier's turn animation, 2 trigger messages 1024 (left) and 2048 (right) for a modder's trigger. |
| `proneTurnAnimSpeed` | 1.0 | Turn value for mode 1. |
| `proneTurnAnimFlip` | 0 | Swaps left and right. |
| `poseBlendPitchWeight` | 0.5 | `poseBlend -3`: weight of the pitch term. |
| `poseBlendHeightWeight` | 0.5 | `poseBlend -3`: weight of the height term. |
| `poseBlendPitchRange` | 30 | Degrees of pitch for the full stand (down +). |
| `poseBlendHeightRange` | 1.5 | Times the sit-to-stand window for the height term. |
| `pitchUpLimit` | -1 | Degrees up from the deploy level; -1 the weapon's own. |
| `pitchDownLimit` | -1 | Degrees down; -1 the weapon's own. |
| `yawLimit` | -1 | Degrees to each side; -1 the weapon's own. |
| `startLevel` | 0 | The limits count from the level view, not from the deploy pitch. |
| `pivotDistanceAdd` | 0 | Metres added to the weapon's `pivotDistance`. |
| `pivotHeightAdd` | 0 | Metres added to `pivotHeight`. |
| `gunHeightStand` | 0 | Metres added to the fitted gun, standing. |
| `gunHeightCrouch` | 0 | The same, crouched. |
| `deployMargin` | 0.10 | Metres the deploy check allows below the window, on top of `fitSlack`. |
| `proneMoveMax` | 0.30 | Metres the lying body may move level for the fit; -1 off. |
| `fitEase` | 12 | Ticks the fit takes to come in and go out; 0 off. |
| `armIk` | 1 | The third-person arms reach for the fitted gun. |
| `sillRest` | 1 | Where the bipod cannot stand, the gun rests on the support. |
| `sillRestHeight` | -0.08 | Metres: the gun's underside below the aim line when it rests. |
| `netTurn` | 1 | The server tells other players about the prone turn and the rest without bipod. |
| `clipGuard` | 1 | The shifted eye keeps `clipGuardRadius` from walls (standing, crouched, prone) and the lying body's level move stops that far from a wall. 0: only the old 0.1 m eye margin. |
| `clipGuardRadius` | 0.2 | Metres of clearance for `clipGuard` (0.1 to 0.6). |
| `turnRedeployStand` | 0 | Standing: pushing the view past the arc lifts the bipod, and it goes down again where the view stops. Under `experimental 1`. |
| `footLock1p` | 1 | First person, while deployed the whole first person skeleton (arms too) moves so the gun's foot (`gunFootForward`, `gunFootDown`) stands on the point the deploy fixed. Unzoomed the whole error, zoomed only along the view. At most 0.35 m, eased. No effect on aim or bullets. Client render only. |
| `openLegs1p` | 1 | First person, while deployed the weapon's leg parts (`ObjectTemplate.bipod.legPart`, `legPart2`) are put into their rest pose, eased with the deploy time. A weapon without `legPart` is not touched. Client render only. |
| `springHold` | 1 | First person, while deployed (and not ducked) the camera spring look and move offsets are dropped, so the gun does not slide with the mouse or the soldier's movement. The fire kick stays, along the gun axis. Client render only. 0 = old behaviour. |
| `anchorFoot` | 1 | The camera position of the first deployed frame is held, so the eased pose camera (crouch, stand, follow) does not carry the foot along; the foot stays on the point it had at the deploy. 0 = the old shift only. |
| `jumpSprintLifts` | 0 | 0 (default): the jump key is ignored while deployed and the sprint key without WASD does nothing, so only WASD and prone lift the bipod. 1: jump and sprint lift it as before. |
| `turnRedeployCrouch` | 0 | The same, crouched. Prone is `turnRedeploy`. |
| `lockModel` | 0 | **EXPERIMENTAL, off by default.** 1 turns on the whole new model with this one switch. The eye swings on the hinge at the top of the legs (foot + `legHeight`), not on the foot. The pivot comes from the weapon data (`gunCamForward/Up` + `gunFootForward/Down`, or derived from `pivotDistance/Height`, so old tweaks work). The gun stays on the hinge, also unzoomed (only the eye moves up and back a little). Snap-in uses `lockSnapTime`, then the hold is rigid. The clip guard never shortens the eye shift: a look that would put the eye in a wall or the ground is stopped instead (yaw and pitch separately; a look back toward the deploy aim always works), and a deploy with the eye already in a wall is lifted at once. Changing the switch while deployed ends the deploy cleanly; deploy again. 0 = the old model, unchanged. The leg parts (`legPart`) stand on the foot in the deploy heading while the gun turns on the hinge (1P and 3P); past 45 degrees round the legs follow the rest. Lying, a body move that meets a wall stops the look (a look back works). |
| `lockSnapTime` | 0.15 | lockModel 1: seconds the snap-in eases, then the foot is rigid. |
| `lockEyeUp` | 0.04 | lockModel 1: not zoomed, the eye sits this far up (m) from the sights; zoomed it is exactly at the sights. |
| `lockEyeBack` | 0.05 | lockModel 1: not zoomed, the eye sits this far back (m). |
| `coverAnim` | 1 | Deployed and ducked (crouch press): the stationary gun's cover animation (duck behind the support), no eye shift, no gun fit. 0: the plain soldier pose. Others see the plain pose. |
| `coverBlend` | -2 | Look x of the cover animation: -2 follows the aim pitch, -1..1 fixed. |
| `coverOffsetY` | 0 | Metres up for the body in cover. |
| `turnAnimStand` | 1 | Deployed standing: 1 lets the legs of the stationary gun animation turn with the view yaw (the sideways shuffle). 0 keeps them still. |
| `turnAnimCrouch` | 1 | The same, deployed crouched. Prone has its own: `proneTurnAnim`. |
| `crouchHold` | 1 | Client only, not sent: a bipod deployed crouched stays crouched while the crouch key is released. A new crouch press ducks behind the support. Works for hold and toggle crouch players (it reads the physical key before any crouch toggle). Only moving or the prone key ends the deploy; crouch never does. |

### Quick answers
| I want | Full command (admin: `rcon login admin`, then `rcon exec ...`) |
| --- | --- |
| Stay deployed after leaving the sights, all weapons, all stances | `rcon exec openbf2.sv.bipod.stayDeployedAfterAds 1` (0 lifts as before, -1 the weapon's own). The server sends it to every client. Per weapon: `ObjectTemplate.bipod.stayDeployedAfterAds 1`. |
| Cover animation off | `rcon exec openbf2.sv.bipod.coverAnim 0` |
| Stop the legs shuffling when I look sideways, standing or crouched (the shuffle is on by default, 0 turns it off) | `rcon exec openbf2.sv.bipod.turnAnimStand 0` and `rcon exec openbf2.sv.bipod.turnAnimCrouch 0`. The prone crawl: `rcon exec openbf2.sv.bipod.proneTurnAnim 0`. Back on: the same with 1 |
| Crouch release must not lift the bipod | `openbf2.bipod.crouchHold 1` (client, default 1) |

## 5. HUD variables
Registered in `HudInformationLayer`, used by `BipodIcons.con`: `BipodCanDeployShow` (blinks while
aiming at a valid support), `BipodDeployedShow`, `BipodReadyIconString`, `BipodDeployedIconString`,
`BipodIconPosX`, `BipodIconPosY`. They come from the weapon's `readyIcon`, `deployedIcon`, `iconPosX`,
`iconPosY`.

## 6. Network
No new message id. The server sends the body pose and the switches in the existing
`PlayerTearGassedEvent`, in the range of its first float: below 1000 the eye shift, 1000 "not posed",
2000 and above switch `n-2000`, 3000 prone turn (second float -1, 0, 1) and rest without bipod (third).

## 7. Example files
**Example files were added so you can see what it should look like**, in [examples/bipod/](../examples/bipod/README.md):
- [USLMG_M249SAW.tweak.example](../examples/bipod/USLMG_M249SAW.tweak.example): a weapon with a full `ObjectTemplate.bipod.*` block (foot values, arcs, `deviationModifierHip`, `recoilModifierHip`, `stayDeployedAfterAds`).
- [bipod-server-switches.con.example](../examples/bipod/bipod-server-switches.con.example): the `openbf2.sv.bipod.*` server switches with their defaults.
They are documentation only (the `.example` ending stops the engine from loading them).

## 8. Recipes
**Test `lockModel` (experimental, off by default).** Log in and switch it on, deploy on a sill, then turn the view slowly, zoomed and not zoomed:
```
rcon login admin
rcon exec openbf2.sv.bipod.lockModel 1
```
The gun should stay on the hinge and the legs on the same spot of the sill. Near a wall the view stops instead of the eye being pushed back. `rcon exec openbf2.sv.bipod.lockModel 0` goes back to the old model (a deploy that is up ends, deploy again). Optional: `lockSnapTime`, `lockEyeUp`, `lockEyeBack` (section 4).

- Weapon feels too far forward on the sill: `gunFootForward`, `gunFootDown` (read them with the
  geometry tool).
- Legs float or sink: `poseOffsetY`, `gunHeightStand`, `gunHeightCrouch`, `soldierHeight`.
- Hands leave the gun: check `armIk 1`; reduce `fitLiftMax` and `fitDropMax`.
- Limits too tight or loose: `yawLimit`, `pitchUpLimit`, `pitchDownLimit`, `startLevel`.
- No deploy on a high sill: `sillRest 1`, `sillRestHeight`, `deployCheck 0` to test.

## Weapon table (every weapon with a bipod in the test mod)

Measured with `bipodgeo.py` from the game meshes, skeletons and animations, and checked with the simulation `bipod-lock-sim.py` (maths of this component, with each weapon's own values). Metres. "Foot err model 0" is the worst error of the foot with `lockModel 0`; "hinge err model 1" the worst error of the hinge with `lockModel 1`, over looks of +-45 / +-20 degrees, the body turning, camera easing, 0.1 m drift, standing, crouched and prone, zoomed and not zoomed. The sill columns are the surface heights the bipod can stand on (foot ball +-0.25 m round the foot), eye height 1.50 standing and 1.10 crouched (assumed). It proves the maths, not the game.

| weapon | verdict | snap pt fwd/down | leg height | eye-to-gun fwd/up | pivot (measured) | in the zip today | foot err model 0 (cm) | hinge err model 1 (cm) | sill standing (m) | sill crouched (m) |
|---|---|---|---|---|---|---|---|---|---|---|
| chlmg_type95 | bipod | 0.43 / 0.26 | 0.27 | 0.036 / -0.127 | 0.47 / -0.38 | 0.47 / -0.38 | 0.00 | 0.000 | 0.87 - 1.37 | 0.47 - 0.97 |
| chsni_type88 | bipod | 0.30 / 0.25 | 0.23 | 0.201 / -0.083 | 0.50 / -0.34 | 0.50 / -0.34 | 0.00 | 0.000 | 0.91 - 1.41 | 0.51 - 1.01 |
| eurif_hk21 | from picture | 0.39 / 0.19 | 0.25 | 0.374 / -0.133 | 0.77 / -0.32 | 0.77 / -0.32 (was 0.45 / -0.25) | 0.00 | 0.000 | 0.93 - 1.43 | 0.53 - 1.03 |
| gbrif_l96a1 | from picture | 0.14 / 0.13 | 0.20 | 0.382 / -0.074 | 0.52 / -0.20 | 0.52 / -0.2 (was 0.45 / -0.15) | 0.00 | 0.000 | 1.05 - 1.55 | 0.65 - 1.15 |
| rulmg_pkm | from picture | 0.33 / 0.30 | 0.27 | 0.337 / -0.081 | 0.67 / -0.38 | 0.67 / -0.38 (was 0.50 / -0.15) | 0.00 | 0.000 | 0.87 - 1.37 | 0.47 - 0.97 |
| rulmg_rpk74 | bipod | 0.57 / 0.24 | 0.23 | 0.003 / -0.074 | 0.57 / -0.31 | 0.57 / -0.31 | 0.00 | 0.000 | 0.94 - 1.44 | 0.54 - 1.04 |
| sasrif_mg36 | from picture | 0.38 / 0.25 | 0.24 | 0.163 / -0.066 | 0.55 / -0.32 | 0.55 / -0.32 (was 0.50 / -0.25) | 0.00 | 0.000 | 0.93 - 1.43 | 0.53 - 1.03 |
| uslmg_m249saw | bipod | 0.29 / 0.21 | 0.26 | 0.142 / -0.105 | 0.43 / -0.31 | 0.43 / -0.31 | 0.00 | 0.000 | 0.94 - 1.44 | 0.54 - 1.04 |
| usrif_m24 | bipod | 0.25 / 0.25 | 0.23 | 0.260 / -0.050 | 0.51 / -0.30 | 0.51 / -0.30 | 0.00 | 0.000 | 0.95 - 1.45 | 0.55 - 1.05 |
| ussni_m82a1 | from picture | 0.33 / 0.24 | 0.27 | 0.265 / -0.124 | 0.59 / -0.36 | 0.59 / -0.36 (was 0.55 / -0.25) | 0.00 | 0.000 | 0.89 - 1.39 | 0.49 - 0.99 |
| ussni_m95_barret | from picture | 0.20 / 0.21 | 0.20 | 0.252 / -0.077 | 0.45 / -0.29 | 0.45 / -0.29 (was 0.55 / -0.20) | 0.00 | 0.000 | 0.96 - 1.46 | 0.56 - 1.06 |

Verdicts:
- `bipod` (M249, RPK-74, Type 95, Type 88, M24): the leg part moves in the third person deploy animation, so foot, leg height and hinge are measured from it.
- `from picture` (HK21, PKM, MG36, L96A1, M95, M82A1): the legs stand in the mesh and no animation moves them. `bipodview.py` draws the mesh as side and front views with a centimetre grid (`META/notes/gameplay/bipod-weapon-views`, also in the HTML table); the legs were found in the pictures and the foot (lowest leg point) and the hinge (top of the leg part) read off. The method was checked on the M249 and RPK-74, where the measured answer is known: within 1 cm. `bipodgeo.py --estimate` now finds the same values (the part with the lowest vertices, its top is the hinge). L96A1: the legs are no part of their own and are drawn folded half-way, so its leg height (0.18) and foot are the least certain. HK21 (pivot 0.77 forward) and PKM (0.67) are long because their bipod sits at the front of the handguard.
- The zips hold the new pivot and snap point (`gunFootForward`/`gunFootDown`) of all eleven weapons since the picture check; the old hand-set pivots are noted in the "in the zip today" column.

Where the lauvhjells test mod has the values: the weapon tweaks in `openbf2_weapons_server.zip` and `openbf2_zoom_server.zip` (the same weapon tweaks in both). New properties (`gunCamForward`, `gunCamUp`, `legHeight`, `legPart`, `legPart2`) are listed ready to paste by `bipodgeo.py --lines`; add them only after a game build that knows them.
