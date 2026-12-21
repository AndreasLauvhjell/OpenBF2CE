# Crash and bug fixes

Branch: `base/rf/fix/crash-and-bug-fixes`. Built on kr4uzi `f8cd6928e`.

A set of server and client fixes for crashes and clearly wrong behaviour in retail. The AI library no longer dereferences missing objects or out-of-range lookups (an island index past the end, a height cell outside the grid, a player without a vehicle, a weapon handle without information); each guard that fires writes a line to `<mod>/Logs/plsfix.log`. Bots no longer spin in place when the move goal is straight above or below them, no longer toggle the fire mode every tick while a weapon key is held, and no longer climb straight back into a seat they just left. A grenade pull is cancelled when the weapon is put away, and the bit writer never reads past its source. Every fix is described with its retail evidence, the changed behaviour and the effect on retail clients in `docs/retail-fixes.md`. No packet, event or file format changes; retail clients are not affected (not run against a retail client).

**Settings.** `openbf2.sv.ai.bot.reenterDelay` (seconds, default 15, 0 = retail) and `openbf2.sv.ai.bot.weaponKeyOnce` (default 1, 0 = retail) in the dedicated server.

**What you must do.** Nothing. To look at what the AI guards caught, read `<mod>/Logs/plsfix.log`.
