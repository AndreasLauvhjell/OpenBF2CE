# Bot helicopters and jets: tutorial

This guide covers the `theoretical/rf/feature/bot-heli-plane` branch: server-only bot AI, no protocol change, defaults equal to vanilla.

Labels: all new behaviour is **chosen** (`[CHOSEN, not recovered]` in the source). With no switch set the bots fly the vanilla code paths; the helicopter and jet switch blocks are only published to the AI image once a switch is set.

## Step by step

1. Build the dedicated server with the AI DLL from this branch (see [building](building.md)). The branch adds new headers and console files and was not compiled when it was written.
2. Set the switches in the server console after `rcon login <password>`, for example `openbf2.sv.ai.bot.planeLookAheadTime 6` or `openbf2.sv.ai.bot.heliMaxSpeed 45`. Append `.t1` or `.t2` to a name to set one team only; a negative team value uses the global value.
3. Test in a co-op game with bot pilots. Turn the sortie log on with `openbf2.sv.ailog.plane 1` to read the `[AI plane]` and `heliSortie` lines in the server log.

## Helicopter switches

| Switch | Default | Meaning |
| --- | --- | --- |
| `heliClimbSpeedCut` | 0.9 | how much of the cruise speed a climbing helicopter gives up |
| `heliTurnSlowAngle` | 45 | heading error (degrees) that triggers the slow-down |
| `heliTurnSlowSpeed` | 5 | forward speed limit while turning (m/s) |
| `heliMaxSpeed` | 35 | cruise speed (m/s) |

## Jet flight switches

| Switch | Default | Meaning |
| --- | --- | --- |
| `planeReturnCentre` | 0 | 1 = fly back to the real combat-area centre |
| `planeLookAheadTime` | 0 | seconds of velocity for the terrain probe (0 = vanilla 100 m); the probe is clamped to the height map |
| `planeLevelOnPullUp` | 0 | 1 = wanted bank scaled by 1 - altitudeFactor |
| `planeBreakOffTime` | 0 | break off an air attack at closing speed x T metres |
| `planeBreakOffDist` | 0 | minimum break-off distance, metres |
| `planeBreakOffHold` | 0 | longest break-off, seconds |

## Jet target selection

For jets scoring non-air targets only; each factor multiplies the vanilla score.

| Switch | Default | Meaning |
| --- | --- | --- |
| `planeTargetCrowd` | 0 | score x (1 + w x max(net - 1, 0)); net = enemies - friends within the radius |
| `planeTargetCrowdRadius` | 15 | metres around the target (and the bomb impact point) |
| `planeTargetCrowdLos` | 0 | 1 = an enemy counts only with a clear line to the target |
| `planeTargetFriendlyVeto` | 0 | 1 = no target and no bomb drop next to friends |
| `planeTargetShare` | 0 | score / (1 + k x other team jets already on the target) |
| `planeTargetFlag` | 0 | score x (1 + f) near a frontline control point |
| `planeTargetFlagRadius` | 100 | metres (XZ) from a frontline control point |

## Troubleshooting

- Nothing changes: no switch was set, or the value equals the default.
- A jet circles without bombing: `planeTargetFriendlyVeto 1` holds the drop while friends are near the impact point.

## Status

Rebuilt on kr4uzi's fork commit `f8cd6928e` from two older bot branches (heli on #63, jet flight on #49). Conflicts in `HeliControl.cpp` and `PlaneControl.cpp` against the x87 matching code were resolved by hand: the switches were added to both the portable and the x87 paths, and the vanilla x87 arithmetic is unchanged while no switch is set. The sortie log was made opt-in (default off); the per-shot test lines of the original branches are not included. The jet team-kill diagnostic line (`ev=jetTk`) of the jet branch was not included, because it could not be merged with the heli log without a compiler. Not compiled and not tested in game. Layer reasoning: server-only AI without protocol change (rf); written but never tested in game or the combined test build (theoretical).
