# Bot C4, mines and ambushes: tutorial

This guide covers the `experimental/ce/feature/bot-mines-ambush` branch. It is not retail compatible in behaviour: server-only AI, no protocol change. Everything it adds is **chosen** (`[CHOSEN, not recovered]` in the source).

## What it changes

1. C4 (`openbf2.sv.ai.c4.*`, `BBC4::calculateC4Improved`): a spec ops bot walks to a chosen spot (`placeMin`..`placeMax` from the flag centre, toward the enemy side) before arming the charge. It detonates when an enemy is within `triggerRadius` and no friendly (the bot included) within `safeRadius`. It remembers its charge `lifeTime` seconds (retail 240). It sprints at a C4 target closer than `sprintDistance` path metres.
2. Spec ops C4 priorities: two charges on an intact bridge segment within `bridgeRadius` (blow at once, or wait for an enemy on it with chance `bridgeWaitChance`); one or two charges at the flag, then `flagEscape` metres toward a friendly flag, prone, blow on capture; or sprint to an enemy ground vehicle within `vehicleRadius` of the flag, plant, sprint away and blow. `threatRadius` is the distance at which seen enemies count as a threat at the flag.
3. Mines (`openbf2.sv.ai.mines.*`, `BBC4::calculateMine`): snipers place claymores and engineers AT mines around a flag, at most `claymoresPerFlag` / `atMinesPerFlag` per side and control point, in the rings `claymoreMin..Max` and `atMineMin..Max` from the flag, `spacing` metres apart, counted for `lifeTime` seconds. `spawnChance` is the chance that a bot places one right after spawning, `routeChance` / `routeClaymoreChance` the chance of dropping one on the way from a friendly to an enemy flag (once per life).
4. Ambushes (`mines.ambush*`, `BBC4::calculateAmbush`): an engineer that sees an enemy ground vehicle `ambushRoadMin..Max` away driving toward a friendly flag sprints ahead of it, throws 1-3 AT mines across the road and sprints aside; a vehicle closer than `ambushCloseMax` gets one AT mine thrown at it. A sniper that sees enemy soldiers `ambushMin..Max` away coming toward a friendly flag places 1-2 claymores facing them, sprints back about 10 m and goes prone. `ambushAngle` is the corridor half angle, `ambushCooldown` the seconds between one bot's ambushes.

## Step by step

1. Build the dedicated server with the AI DLL from this branch (see [building](building.md)). New headers only (`BotMines.h`, `BotMinesAmbush.h`, `OpenBF2BotMines.h`); no new source files. The branch was not compiled when it was written.
2. Set the switches in the server console after `rcon login <password>`, for example `openbf2.sv.ai.mines.ambushCooldown 60`.
3. Test in a co-op game with spec ops, engineer and sniper bots.

## Settings

| Setting | Default | Meaning |
| --- | --- | --- |
| `openbf2.sv.ai.c4.improved` | 1 | 0 = vanilla C4 placement and detonation |
| `openbf2.sv.ai.c4.triggerRadius` / `safeRadius` | 5 / 8 | detonation distances, metres |
| `openbf2.sv.ai.c4.lifeTime` | 600 | seconds a bot remembers its charge |
| `openbf2.sv.ai.c4.placeMin` / `placeMax` | 6 / 12 | charge distance from the flag centre |
| `openbf2.sv.ai.c4.sprintDistance` | 100 | sprint at a C4 target closer than this |
| `openbf2.sv.ai.c4.bridgeRadius` / `bridgeWaitChance` | 50 / 0.5 | bridge charges |
| `openbf2.sv.ai.c4.flagEscape` | 30 | metres toward a friendly flag before lying down |
| `openbf2.sv.ai.c4.vehicleRadius` / `threatRadius` | 30 / 80 | vehicle charge and threat distances |
| `openbf2.sv.ai.mines.enabled` | 1 | bots place claymores and AT mines |
| `mines.claymoresPerFlag` / `atMinesPerFlag` | 2 / 2 | per side and control point |
| `mines.claymoreMin` / `claymoreMax` / `atMineMin` / `atMineMax` | 10 / 20 / 15 / 25 | rings around the flag |
| `mines.spacing` / `mines.lifeTime` | 6 / 600 | spacing and memory |
| `mines.spawnChance` / `routeChance` / `routeClaymoreChance` | 0.5 / 0.5 / 0.75 | extra placement chances |
| `mines.ambush` | 1 | ambushes on |
| `mines.ambushMin` / `Max` | 50 / 200 | claymore ambush range |
| `mines.ambushRoadMin` / `RoadMax` / `CloseMax` | 100 / 200 / 50 | AT mine ranges |
| `mines.ambushAngle` / `ambushCooldown` | 35 / 30 | corridor half angle, seconds |
| `mines.log` | 0 | `[AI mine]` lines in the server log |

## Testing

1. Start a co-op server with bots. Watch spec ops bots plant near flags and blow when enemies come; engineers and snipers should leave mines near flags and set ambushes against approaching vehicles or infantry.
2. Set `openbf2.sv.ai.c4.improved 0`, `openbf2.sv.ai.mines.enabled 0` and `openbf2.sv.ai.mines.ambush 0`: bots behave as vanilla.

## Troubleshooting

- No mines appear: check that the bot kit has claymores or AT mines in the weapon template and that `mines.enabled` is 1.
- No ambush: the target must come toward a friendly flag inside the corridor (`ambushAngle`) and the bot must stand on navmesh; `ambushCooldown` limits repeats.

## Status

Cut from the personal mixed branch `mod/bot-mines` onto kr4uzi's fork commit `f8cd6928e`. Left out as not mines: squad rules, spotting, leader overwatch, assault run with smoke, high ground, frog leap, bail-out sprint, helicopter transport landing, hardware spawn, knife and close-fire rules, and all test logging (`[TEMP mine]`, `[TEMP killweapon]`, sprint log). Because of that, the smoke-grenade assault of the original branch is not included. In `BBC4.cpp` the `else` of the ambush plan resume (the loop copying the remaining throws) was bound correctly again after the temporary log block that sat between `}` and `else` was removed. Not compiled and not tested on this base. Layer reasoning: it was exercised in combined test runs but is not finished (experimental); it is not retail behaviour (ce).
