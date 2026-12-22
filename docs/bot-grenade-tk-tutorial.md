# Bot grenade team-kill prevention (BF2CE branch): tutorial

This guide covers the grenade switches of the `theoretical/rf/feature/bot-grenade-tk` branch. They make bots check friendly positions around the aim point and the throw path, shift the aim to a better point, and warn friendly bots before a throw. They are server-only AI.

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
| `openbf2.sv.ai.bot.grenadeFriendlyRadius` | 7.0 | metres around the aim point that must be free of friendly soldiers (vanilla 7) |
| `openbf2.sv.ai.bot.grenadeFriendlyHeight` | 2.5 | a friendly soldier counts only when its height differs from the aim point by less than this (vanilla 2.5) |
| `openbf2.sv.ai.bot.grenadeFriendlyLead` | 0.0 | seconds a friendly's current velocity is projected ahead; that position is checked too (vanilla 0 = current position only) |
| `openbf2.sv.ai.bot.grenadeMinRange` | 0.0 | thrown weapons are not chosen or thrown at an aim point closer than this many metres (vanilla 0 = vanilla 10 m / 5 m band only) |
| `openbf2.sv.ai.bot.grenadeLog` | 0.0 | 1 writes the [AI grenade] lines for this side's bots (default 0, no lines; logging only, no behaviour change) |
| `openbf2.sv.ai.bot.grenadeWarnFriendlies` | 0.0 | 1 gives friendly bots near the aim point a grenade warning when a bot throws (vanilla 0: no warning at the throw) |
| `openbf2.sv.ai.bot.grenadeWarnRadius` | 12.0 | metres around the aim point for kWarnFriendlies (12) |
| `openbf2.sv.ai.bot.grenadeCheckAllThrows` | 0.0 | 1 applies the friendly check (kFriendlyRadius / Height / Lead, kMinRange) to every hand-grenade throw, not only to static attacks (vanilla 0: normal throws have no friendly check) |
| `openbf2.sv.ai.bot.grenadeShiftAim` | 0.0 | 1 moves a hand grenade's aim point (up to kShiftMax) to the nearby point with the most enemies minus friendlies inside the blast, and holds the throw when no point scores at least +1 (vanilla 0) |
| `openbf2.sv.ai.bot.grenadeShiftMax` | 5.0 | metres the aim point may move (5) |
| `openbf2.sv.ai.bot.grenadeExplosionRadius` | 0.0 | blast radius the scoring uses for friendlies (0 = the weapon's AI explosion radius) |
| `openbf2.sv.ai.bot.grenadeLethalMargin` | 2.0 | an enemy counts as hit within the blast radius minus this many metres (2: 9 m M67 -> 7 m) |
| `openbf2.sv.ai.bot.grenadeShiftLead` | 2.8 | seconds soldiers' velocities are projected for the scoring (2.8, the fuse); friendlies count at both positions |
| `openbf2.sv.ai.bot.grenadeTraceAllThrows` | 0.0 | 1 applies the vanilla throw-path trace of "Ok to throw grenade" to every hand-grenade throw (vanilla 0: static attacks only) |
| `openbf2.sv.ai.bot.grenadeFriendlyMargin` | 0.0 | metres added to the blast radius for friendlies in the grenadeShiftAim score (0: same radius as the blast) |

## Testing

1. Start a co-op server with 64 bots and set `openbf2.sv.ai.bot.grenadeCheckAllThrows 1` and `openbf2.sv.ai.bot.grenadeLog 1`.
2. Watch `[AI grenade]` lines: `ev=abort` marks a throw that was held back and says why.
3. Compare own-grenade team kills per round with all switches at their defaults.
4. Add `openbf2.sv.ai.bot.grenadeShiftAim 1` and compare again.

## Troubleshooting

- No `[AI grenade]` lines: `grenadeLog` is 0 (default).
- Bots never throw: the friendly radius or `grenadeMinRange` is too large for the fight distance; lower them.
- No effect on normal throws: `grenadeCheckAllThrows` is 0, which keeps the vanilla rule (check on static attacks only).

## Status

Cherry-picked onto kr4uzi's fork commit `f8cd6928e` from a branch based on an older commit without conflicts. Not compiled and not tested in game on this base. Layer reasoning: server-only bot AI without protocol change (rf), never tested (theoretical).
