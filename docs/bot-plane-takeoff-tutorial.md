# Bot jet take-off phase (BF2CE branch): tutorial

This guide covers the take-off switches of the `experimental/rf/feature/bot-plane-takeoff` branch. They replace the vanilla take-off steering of bot jets with a straight roll, a rotate, a climb and an optional afterburner, and then hand over to the normal AI.

Labels: **recovered** means taken from the original binaries, **chosen** means a decision of this branch
(`[CHOSEN, not recovered]` in the source). Everything this branch adds is chosen. Every switch defaults to the
vanilla value, so a server that sets nothing behaves as the base does.

## Step by step

1. Build the dedicated server with the AI DLL from this branch (see [building](building.md)). New source files were
   added, so CMake must reconfigure. The branch was not compiled when it was written. Only the server needs it.
2. Put the switch lines you want into the server config, or enter them in the console after `rcon login`.
3. Test as described below and read the log lines.

## Switches

Every switch also exists per team as `<name>.t1` / `<name>.t2`; a negative team value means the global value.

| Switch | Default | Meaning |
| --- | --- | --- |
| `openbf2.sv.ai.bot.planeTakeoff` | 0.0 | 0 = vanilla, 1 = take-off phase (straight roll, rotate, climb) |
| `openbf2.sv.ai.bot.planeTakeoffRotateSpeed` | 0.3 | fraction of max speed where the pull-up starts |
| `openbf2.sv.ai.bot.planeTakeoffRotateRamp` | 0.1 | extra fraction of max speed over which it reaches full climb |
| `openbf2.sv.ai.bot.planeTakeoffClimbAngle` | 30.0 | wanted nose angle in degrees during the climb |
| `openbf2.sv.ai.bot.planeTakeoffHeight` | 100.0 | altitude in metres where the normal AI takes over |
| `openbf2.sv.ai.bot.planeTakeoffSteerGain` | 3.0 | rudder per unit of heading error (sine) |
| `openbf2.sv.ai.bot.planeTakeoffSteerDamping` | 0.5 | seconds of yaw rate looked ahead by the rudder |
| `openbf2.sv.ai.bot.planeTakeoffPitchGain` | 4.0 | stick per unit of nose-angle error (sine) |
| `openbf2.sv.ai.bot.planeTakeoffTimeout` | 60.0 | seconds before an unfinished take-off is logged as timeout (log only) |
| `openbf2.sv.ai.bot.planeTakeoffBoostDelay` | 5.0 | seconds after the first take-off tick before the afterburner starts |
| `openbf2.sv.ai.bot.planeTakeoffBoostTime` | 10.0 | seconds of afterburner (PISprint) during the take-off; 0 = none |
| `openbf2.sv.ai.bot.planeTakeoffHeightRef` | 0.0 | 0 = planeTakeoffHeight above the aerial grid, 1 = above the start height |
| `openbf2.sv.ai.bot.planeTakeoffLog` | 0.0 | 1 = write the [AI takeoff] lines to stderr (default 0, logging only) |

## Testing

1. Start a co-op server with bots and a map with airfields, and set `openbf2.sv.ai.bot.planeTakeoff 1` and `openbf2.sv.ai.bot.planeTakeoffLog 1`.
2. Let a bot take a jet. The log shows `ev=start`, `ev=rotate` and `ev=handover` (or `ev=end` with the outcome `timeout`).
3. Compare with `planeTakeoff 0`: the jet should no longer drift off the runway or crash after rotating.

## Troubleshooting

- No `[AI takeoff]` lines: `planeTakeoffLog` is 0 (default).
- The jet rotates too early or too late: change `planeTakeoffRotateSpeed` and `planeTakeoffRotateRamp`.
- The jet leaves the runway: raise `planeTakeoffSteerGain`, or `planeTakeoffSteerDamping` for overshoot.

## Status

Cherry-picked onto kr4uzi's fork commit `f8cd6928e` from a branch based on an older commit; one conflict in `PlaneControl.cpp` (the new `#endif` before the take-off block) was resolved by hand. The `[AI takeoff]` lines are now gated by the new switch `planeTakeoffLog` (default 0); before they were written whenever the phase ran. Not compiled and not tested in game on this base. Layer reasoning: server-only bot AI without protocol change (rf), exercised in earlier test runs but not finished (experimental), as decided by the owner.
