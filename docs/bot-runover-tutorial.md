# Bot run-over team-kill prevention (BF2CE branch): tutorial

Driving bots in vanilla BF2 only honk at friendly soldiers in their path, which gives about six run-over team kills per round with 64 bots. This guide covers the switches of the `theoretical/rf/feature/bot-runover` branch that make drivers brake, steer around and wait for friendly soldiers, and soldiers dodge friendly vehicles. It is server-only and not retail-network-visible.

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
| `openbf2.sv.ai.bot.vehicleSoldierBrake` | 0.0 | 1 = a driving bot limits its speed for friendly soldiers in its path (vanilla 0: soldiers are only honked at) |
| `openbf2.sv.ai.bot.vehicleSoldierStopDist` | 4.0 | gap in metres (after both radii) where the speed limit reaches 0 |
| `openbf2.sv.ai.bot.vehicleSoldierBrakeDecel` | 4.0 | m/s^2 used for the limit sqrt(2 * decel * (gap - stopDist)) |
| `openbf2.sv.ai.bot.vehicleSoldierBrakeRange` | 30.0 | gap in metres within which soldiers count; 0 = the stopping distance v^2 / (2 * decel) + stopDist + 2 m |
| `openbf2.sv.ai.bot.vehicleHornInterval` | 20.0 | seconds between horns towards a bot (vanilla 20) |
| `openbf2.sv.ai.bot.hornDodgeTime` | 0.0 | seconds a honked bot sidesteps the honking vehicle (vanilla 0: the horn only doubles an avoid that already runs) |
| `openbf2.sv.ai.bot.avoidMinVehicleSpeed` | 2.0 | a soldier ignores vehicles slower than this many m/s (vanilla 2) |
| `openbf2.sv.ai.bot.avoidMinRelSpeed` | 3.0 | a soldier ignores relative speeds below this many m/s (vanilla 3) |
| `openbf2.sv.ai.bot.avoidLookAhead` | 0.0 | seconds a soldier predicts collisions ahead (vanilla 0 = the soldier template's avoidCollisionLookAhead) |
| `openbf2.sv.ai.bot.avoidDrivenTargets` | 0.0 | 1 = the vehicle a soldier wants to enter or repair counts as a threat while it is occupied (vanilla 0: never) |
| `openbf2.sv.ai.bot.vehicleSoldierBrakeBoxWidth` | 0.0 | 1 = the brake corridor is the hull's half width + the soldier's radius + 0.5 m (0: both smallest radii) |
| `openbf2.sv.ai.bot.vehicleSoldierBrakeClosing` | 0.0 | 1 = the limit adds the soldier's own speed along our heading when he moves away from us |
| `openbf2.sv.ai.bot.vehicleSoldierBrakeSides` | 0.0 | 1 = below 3 m/s soldiers beside the hull count too, and the reverse move status reverses the corridor |
| `openbf2.sv.ai.bot.vehicleSoldierSteer` | 0.0 | 1 = checkCollisions offers friendly soldiers in the path as obstacles, so the vehicle steers around them |
| `openbf2.sv.ai.bot.vehicleSoldierBrakeNoStuck` | 0.0 | 1 = time spent held by the soldier brake is progress for the stuck check |
| `openbf2.sv.ai.bot.avoidInsideRadius` | 0.0 | 1 = a soldier already inside a moving vehicle's collision radius sidesteps it (vanilla: no prediction, no avoid) |
| `openbf2.sv.ai.bot.runOverLog` | 0.0 | 0 = no [AI runover] lines, 1 = 60 s summary and contact lines, 2 = also the per-event lines |
| `openbf2.sv.ai.bot.avoidHullBox` | 0.0 | 1 = a soldier also predicts collisions against the vehicle's hull box + 1 m (vanilla: a sphere shrunk to 0.6) |
| `openbf2.sv.ai.bot.avoidKeepClear` | 0.0 | metres; a soldier within this distance of a friendly moving vehicle's hull box steps away from it (0 = off, vanilla) |
| `openbf2.sv.ai.bot.vehicleSoldierSweep` | 0.0 | seconds; a driving bot stops while a friendly soldier is inside its hull box moved that far ahead along its velocity and yaw rate (0 = off, vanilla) |

## Testing

1. Start a co-op server with 64 bots and set `openbf2.sv.ai.bot.vehicleSoldierBrake 1` and `openbf2.sv.ai.bot.runOverLog 1`.
2. Let bots drive jeeps and tanks through infantry. Look for `[AI runover]` lines (a 60 s summary, plus contact lines).
3. Compare the number of run-over team kills per round with all switches at 0.
4. Set the switch back to 0: bots drive as in vanilla.

## Troubleshooting

- No `[AI runover]` lines: `runOverLog` is 0 (default), or no switch of this branch was ever set.
- Bots still run over soldiers: raise `vehicleSoldierBrakeRange` or turn on `vehicleSoldierSweep` and `vehicleSoldierBrakeSides`.
- Bots crawl or get stuck: lower `vehicleSoldierStopDist`, or set `vehicleSoldierBrakeNoStuck 1` so held time counts as progress.

## Status

Cherry-picked onto kr4uzi's fork commit `f8cd6928e` from a branch based on an older commit; one conflict in `CommunicationAgent.cpp` (the horn interval hook next to the new `elapsedLess` path) was resolved by hand. Not compiled and not tested in game on this base. Layer reasoning: server-only bot AI without protocol change (rf), never tested (theoretical). The `runOverLog` default was changed from 1 to 0 for this branch.
