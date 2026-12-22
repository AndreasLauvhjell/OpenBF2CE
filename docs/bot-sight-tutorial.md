# Bot sight: tutorial

This guide covers the switches of the `experimental/ce/feature/bot-sight` branch. It is not retail compatible in behaviour, but server-only and without protocol changes.

Labels: **recovered** means taken from the original binaries, **chosen** means a decision of this branch (`[CHOSEN, not recovered]` in the source). Everything this branch adds is chosen. The vanilla sight ray stays the first test; the branch only adds to it.

## What it changes

1. Multi-point sight (`multiPoint`): the bot tests the vanilla sense point first, then head, chest and thigh of a soldier, remembers the visible part and aims at it.
2. Smoke (`smoke`): smoke grenades (when they pop) and vehicle smoke rounds (where they land or end) leave a cloud. A sight line through more than `smokeBlockLength` metres of cloud is blocked, and a bot inside a cloud sees no farther than `smokeInsideRange`.
3. Foliage (`foliage`): see-through leaf materials hide a target that stands more than `foliageDepth` metres behind the first leaf surface, unless it is closer than `foliageRevealRange` or attacked the bot within `foliageRevealTime` seconds.

## Step by step

1. Build the dedicated server with the AI DLL from this branch (see [building](building.md)). New source files and an appended `IAIObjectEnvironment` slot were added, so CMake must reconfigure. The branch was not compiled when it was written. Only the server needs it.
2. Put the lines you want into the server config, or enter them in the console after `rcon login`. All three parts are on by default; set a part to 0 to return to vanilla for it.
3. Test as described below.

## Switches

| Switch | Default | Meaning |
| --- | --- | --- |
| `openbf2.sv.ai.sight.multiPoint` | 1 | soldiers are seen at head, chest or thigh (0 = retail single point) |
| `openbf2.sv.ai.sight.smoke` | 1 | smoke clouds block bot sight |
| `openbf2.sv.ai.sight.foliage` | 1 | see-through leaf materials block bot sight |
| `openbf2.sv.ai.sight.smokeRadius` | 6 | full cloud radius in metres |
| `openbf2.sv.ai.sight.smokeGrowTime` | 3 | seconds from release to full radius |
| `openbf2.sv.ai.sight.smokeGrenadeTime` | 35 | life of a hand smoke cloud after it pops, seconds |
| `openbf2.sv.ai.sight.smokeVehicleTime` | 25 | life of a vehicle smoke cloud where its round lands or ends, seconds |
| `openbf2.sv.ai.sight.smokeBlockLength` | 2 | metres of smoke on the line that block sight |
| `openbf2.sv.ai.sight.smokeInsideRange` | 3 | a bot inside a cloud sees no farther than this, metres |
| `openbf2.sv.ai.sight.foliageDepth` | 1.5 | a target this far behind the first leaf surface is hidden, metres |
| `openbf2.sv.ai.sight.foliageRevealRange` | 8 | closer than this, leaves never hide a target, metres |
| `openbf2.sv.ai.sight.foliageRevealTime` | 5 | a target that attacked the bot this recently is not hidden by leaves, seconds |

## Testing

1. Start a co-op server with 64 bots. Throw a smoke grenade between you and a bot: it should lose sight of you while the cloud lasts.
2. Stand behind dense leaves at medium range: bots should not fire at you until you attack or come within the reveal range.
3. Compare with `openbf2.sv.ai.sight.multiPoint 0`, `smoke 0` and `foliage 0`: bots see as in vanilla.

## Troubleshooting

- Bots ignore smoke: `smoke` is 0, or the round's template name does not contain "smoke" (the branch recognises smoke by template name).
- Bots see through leaves: the target is within `foliageRevealRange` or recently attacked the bot.

## Status

Rebuilt on kr4uzi's fork commit `f8cd6928e` from a branch based on an older commit. Conflicts in `GenericProjectile.cpp` (the removed local `IScaleable` block next to the new helpers) were resolved by hand. The test logging of the original branch (the `[TEMP sight]` lines, their counters and the `sight.log` switch) was removed. Not compiled and not tested in game on this base. Layer reasoning: it was exercised in earlier combo-tick test runs but is not finished (experimental); it is server-only AI, but with all parts on by default it is not retail behaviour (ce).
