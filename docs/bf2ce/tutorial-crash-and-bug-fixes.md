# Tutorial: crash and bug fixes

These fixes are on by default. You do not need to do anything. This page tells you how to see them work and how to switch the two switchable ones off.

## What you get

- The AI library no longer crashes on missing objects or out-of-range lookups (island index past the end, height cell outside the grid, player without a vehicle, weapon handle without information).
- Bots no longer spin in place when the move goal is straight above or below them.
- A bot's held weapon key no longer toggles its fire mode on every tick.
- A bot no longer climbs straight back into a seat it just left.
- A grenade pull is cancelled when the weapon is put away.
- The bit writer no longer reads one byte past its source.

Each entry, with the retail addresses and the retail-client effect, is in `docs/retail-fixes.md`.

## Settings

| Command | Default | Meaning |
| --- | --- | --- |
| `openbf2.sv.ai.bot.reenterDelay <s>` | 15 | Seconds a bot skips the vehicle or emplacement it just left. 0 = retail. |
| `openbf2.sv.ai.bot.weaponKeyOnce 0\|1` | 1 | A held weapon select key counts once for a bot. 0 = retail. |

Both exist in the dedicated server. A local game with bots uses the defaults. Put them in `mods/<mod>/settings/openbf2-serversettings.con`. The AI guards, the spin fix, the grenade cancel and the bit writer change have **no switch** (none found in the code).

## Turn the two switchable fixes off

```
openbf2.sv.ai.bot.reenterDelay 0
openbf2.sv.ai.bot.weaponKeyOnce 0
```

## Verify that it works

- **AI guards:** when a guard fires, the game appends a line to `<mod>/Logs/plsfix.log` (the folder is created if missing). The first 5 hits per site are logged, then hits 100, 1000, 10000 and so on. stderr gets one short `[guard]` line at a site's first hit. No file means no guard fired, which is normal.
- **Re-enter delay:** watch a bot leave an emplacement. For the next 15 s it does not enter it again.
- **Weapon key:** bots keep the default fire mode of their rifle.
- Not run against a retail client **(unverified)**. No packet or file format changes.

## Known issues

- The guards hide a crash; the log line is the only sign. Read `plsfix.log` after a long server run.
- One test program (`Code/Tests/aidll/material_query_runtime.cpp`) has no compile command in the quick check. It is not part of the game.
