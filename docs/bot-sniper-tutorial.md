# Bot snipers: tutorial

This guide covers the `experimental/ce/feature/bot-sniper` branch. It is not retail compatible in behaviour, but server-only AI plus one engine hook (the spread in `DeviationComp::postFire` and `WeaponObject::setBotSkill`); no protocol change.

Labels: everything this branch adds is **chosen** (`[CHOSEN, not recovered]` in the source). It does not claim to match retail.

## What it changes

1. Range-normalised spread (`sniperAccuracyFix`): a zoomed sniper-kit bot aiming at a non-explosive target gets its deviation scaled by `referenceRange / clamp(distance, referenceRange, holdDistance)`. Closer than the reference range nothing changes.
2. Neck/head aim (`sniperAimChest`, `sniperAim*Offset`, `openbf2.sv.botSnipersGoForHeadshots`): the aim point on a soldier is the pose's eye height plus an offset. Defaults: neck standing and crouching, head prone.
3. Wait for zoom (`sniperWaitForZoom`, `sniperZoomWaitMax`, `sniperZoomPressAfter`): the fire press is held until the weapon is zoomed; after `sniperZoomPressAfter` seconds the bot presses the zoom input itself.
4. Steady fire (`sniperSteadyShot`, `sniperFirePose`, `sniperStopTime`, `sniperStopCooldown`, `sniperPoseWaitMax`, `sniperStandFallbackTime`): the sniper fires only standing still in its fire pose. A moving sniper has its movement inputs zeroed for at most `sniperStopTime` seconds, then not again for `sniperStopCooldown` seconds. A requested prone pose falls back to crouch after `sniperPoseWaitMax`, and a stationary zoomed sniper may fire standing after `sniperStandFallbackTime`.
5. Range multipliers (`openbf2.sv.botWeaponMaxRangeMult` and three more): multiply the AI weapon ranges bots read, hand weapons and vehicle weapons separately.

## Step by step

1. Build the dedicated server with the AI DLL from this branch (see [building](building.md)). New headers were added; CMake does not need new source files. The branch was not compiled when it was written.
2. Set the values in the server's AI settings or console (after `rcon login <password>`), for example `aiSettings.sniperReferenceRange 40`.
3. Test in a co-op game with snipers in the bot kit mix.

## Settings

| Setting | Default | Meaning |
| --- | --- | --- |
| `aiSettings.sniperAccuracyFix` | 1 | range-normalised sniper spread |
| `aiSettings.sniperReferenceRange` | 30 | reference distance in metres |
| `aiSettings.sniperAimChest` | 1 | use the pose-based aim point instead of the retail one |
| `aiSettings.sniperAimStandOffset` / `CrouchOffset` / `ProneOffset` | -0.15 / -0.15 / 0 | metres from the target's eye height |
| `aiSettings.sniperWaitForZoom` | 1 | hold fire until zoomed |
| `aiSettings.sniperZoomWaitMax` | 2 | seconds after which a long wait is only counted |
| `aiSettings.sniperSteadyShot` | 1 | fire only standing still in the fire pose |
| `aiSettings.sniperFirePose` | 0 | 0 auto, 1 crouch, 2 prone |
| `aiSettings.sniperStopTime` / `sniperStopCooldown` | 4 / 6 | bounded forced stop, seconds (0 disables) |
| `aiSettings.sniperPoseWaitMax` | 3 | seconds before prone falls back to crouch |
| `aiSettings.sniperStandFallbackTime` | 5 | seconds before a held sniper may fire standing (0 = never) |
| `aiSettings.sniperZoomPressAfter` | 2 | seconds before the bot presses zoom itself (0 = never) |
| `openbf2.sv.botSnipersGoForHeadshots` | 0 | 1 = eye point in every pose |
| `openbf2.sv.botWeaponMaxRangeMult`, `botWeaponOptimalRangeMult`, `botVehicleMaxRangeMult`, `botVehicleOptimalRangeMult` | 1 | AI weapon range multipliers |

Environment variables `OPENBF2_SNIPER_FIX`, `_REF`, `_AIM_CHEST`, `_AIM_STAND`, `_AIM_CROUCH`, `_AIM_PRONE`, `_WAIT_ZOOM`, `_ZOOM_WAIT_MAX`, `_STEADY`, `_FIRE_POSE`, `_STOP_TIME`, `_STOP_COOLDOWN`, `_POSE_WAIT_MAX`, `_STAND_FALLBACK` and `_ZOOM_PRESS_AFTER` set the start values for one server process.

## Testing

1. Start a co-op server with bots and snipers. Watch a sniper at 100 m or more: it should stop, go prone or crouch, wait for the scope and then fire, and hit more often than vanilla.
2. Set `aiSettings.sniperAccuracyFix 0`, `sniperWaitForZoom 0`, `sniperSteadyShot 0` and `sniperAimChest 0`: snipers behave as vanilla.

## Troubleshooting

- A sniper never fires: it waits for a pose or zoom; the waits are bounded by the timeouts above, set a timeout to a lower value or 0 where 0 means never.
- No effect on a rifleman: the spread scale applies only to zoomed weapons of sniper-kit bots.

## Status

Rebuilt on kr4uzi's fork commit `f8cd6928e` from a branch based on an older commit. Conflicts in `BAPWrapperAiming.cpp`, `WeaponObject.cpp` and `DeviationComp.cpp` (next to the new x87 matching code) were resolved by hand, keeping the matching branches unchanged and adding the scale after them. The test logging of the original branch (the `[SNIPER]` shot line, the `[SNIPER-HOLD]` line, `sniperLogShots`, `openbf2.sv.debug.log`, the temporary extra spread divisor `sniperTempBoost`) was removed with the `TempLog.h` header. Not compiled and not tested on this base. Layer reasoning: it was exercised in earlier test runs but is not finished (experimental); it improves bot AI but is not retail behaviour (ce).
