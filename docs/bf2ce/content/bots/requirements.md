# Content requirements: bots

> **BUILT (x86 server + client, 2026-12-22), NOT PLAY-TESTED.** The example files in this folder are **examples only**. Every line is commented out; remove the leading `//` to use one.

## Files and mod content

No extra game file is known for this feature (code only). **(unverified)**

## Where the settings go

- No client commands.
- Server commands: `mods/<mod>/settings/openbf2-serversettings.con` (section `// ---- bots ----`), written without `rcon`. Example: `openbf2-serversettings.con.example` here.
- Values typed in the console last only until the file runs again (client: next level load). The loader is `base/rf/feature/client-settings-file`; a build without it does not save values between starts.

## Commands (73)

| Command | Side | Type |
| --- | --- | --- |
| `openbf2.sv.ai.allowNsfwBots` | server | bool |
| `openbf2.sv.ai.bot.ladderTest` | server | int |
| `openbf2.sv.ai.bot.ladderTestHold` | server | float |
| `openbf2.sv.ai.bot.ladderTestKit` | server | int |
| `openbf2.sv.ai.bot.lookLog` | server | float |
| `openbf2.sv.ai.bot.lookLog.t1` | server | float |
| `openbf2.sv.ai.bot.lookLog.t2` | server | float |
| `openbf2.sv.ai.bot.navLog` | server | float |
| `openbf2.sv.ai.bot.navLog.t1` | server | float |
| `openbf2.sv.ai.bot.navLog.t2` | server | float |
| `openbf2.sv.ai.bot.planLockRelease` | server | float |
| `openbf2.sv.ai.bot.reenterDelay` | server | float |
| `openbf2.sv.ai.bot.reloadShoutMinInterval` | server | int |
| `openbf2.sv.ai.bot.rocketSteerStop` | server | float |
| `openbf2.sv.ai.bot.spinLog` | server | float |
| `openbf2.sv.ai.bot.spinLog.t1` | server | float |
| `openbf2.sv.ai.bot.spinLog.t2` | server | float |
| `openbf2.sv.ai.bot.tvMissile` | server | float |
| `openbf2.sv.ai.bot.tvMissile.aimDelay` | server | float |
| `openbf2.sv.ai.bot.tvMissile.aimDelay.t1` | server | float |
| `openbf2.sv.ai.bot.tvMissile.aimDelay.t2` | server | float |
| `openbf2.sv.ai.bot.tvMissile.aimError` | server | float |
| `openbf2.sv.ai.bot.tvMissile.aimError.t1` | server | float |
| `openbf2.sv.ai.bot.tvMissile.aimError.t2` | server | float |
| `openbf2.sv.ai.bot.tvMissile.aimUp` | server | float |
| `openbf2.sv.ai.bot.tvMissile.aimUp.t1` | server | float |
| `openbf2.sv.ai.bot.tvMissile.aimUp.t2` | server | float |
| `openbf2.sv.ai.bot.tvMissile.lineOfFire` | server | float |
| `openbf2.sv.ai.bot.tvMissile.lineOfFire.t1` | server | float |
| `openbf2.sv.ai.bot.tvMissile.lineOfFire.t2` | server | float |
| `openbf2.sv.ai.bot.tvMissile.log` | server | float |
| `openbf2.sv.ai.bot.tvMissile.log.t1` | server | float |
| `openbf2.sv.ai.bot.tvMissile.log.t2` | server | float |
| `openbf2.sv.ai.bot.tvMissile.maxRange` | server | float |
| `openbf2.sv.ai.bot.tvMissile.minRange` | server | float |
| `openbf2.sv.ai.bot.tvMissile.t1` | server | float |
| `openbf2.sv.ai.bot.tvMissile.t2` | server | float |
| `openbf2.sv.ai.bot.unlock1Percent` | server | int |
| `openbf2.sv.ai.bot.unlock2Percent` | server | int |
| `openbf2.sv.ai.bot.unlocks` | server | int |
| `openbf2.sv.ai.bot.waterLog` | server | bool |
| `openbf2.sv.ai.bot.weaponKeyOnce` | server | int |
| `openbf2.sv.ai.botCommander` | server | int |
| `openbf2.sv.ai.botCommander.noWish` | server | int |
| `openbf2.sv.ai.botCommander.noWish.t1` | server | int |
| `openbf2.sv.ai.botCommander.noWish.t2` | server | int |
| `openbf2.sv.ai.botCommander.randomPick` | server | int |
| `openbf2.sv.ai.botCommander.randomPick.t1` | server | int |
| `openbf2.sv.ai.botCommander.randomPick.t2` | server | int |
| `openbf2.sv.ai.botCommander.t1` | server | int |
| `openbf2.sv.ai.botCommander.t2` | server | int |
| `openbf2.sv.ai.botCommander.wishBaseWeight` | server | int |
| `openbf2.sv.ai.botCommander.wishBaseWeight.t1` | server | int |
| `openbf2.sv.ai.botCommander.wishBaseWeight.t2` | server | int |
| `openbf2.sv.ai.botCommander.wishBonus` | server | int |
| `openbf2.sv.ai.botCommander.wishBonus.t1` | server | int |
| `openbf2.sv.ai.botCommander.wishBonus.t2` | server | int |
| `openbf2.sv.ai.botCommander.wishRankWeight` | server | int |
| `openbf2.sv.ai.botCommander.wishRankWeight.t1` | server | int |
| `openbf2.sv.ai.botCommander.wishRankWeight.t2` | server | int |
| `openbf2.sv.ai.botCommander.wishReplaces` | server | int |
| `openbf2.sv.ai.botCommander.wishSettleSeconds` | server | int |
| `openbf2.sv.ai.waterEscape` | server | bool |
| `openbf2.sv.ai.waterEscapeAttempts` | server | int |
| `openbf2.sv.ai.waterEscapeSearchMax` | server | float |
| `openbf2.sv.ai.waterEscapeSearchMin` | server | float |
| `openbf2.sv.ai.waterEscapeStuckTime` | server | float |
| `openbf2.sv.bot.aimDerivativeFollowsTickrate` | server | bool |
| `openbf2.sv.bot.decisionsFollowTickrate` | server | bool |
| `openbf2.sv.bot.help` | server | std::string |
| `openbf2.sv.bot.lookTurnFollowsTickrate` | server | bool |
| `openbf2.sv.bot.pitchAverageFollowsTickrate` | server | bool |
| `openbf2.sv.bot.turnSpreadFollowsTickrate` | server | bool |

Defaults and meaning: [console reference](../../experimental-console-reference.md) (type and source file) and the source file named there. A default not written in a feature page is **unverified**.

## Test logs

Logs of this feature (if any) need `BF2_LOG_ALL=1` or `openbf2.debug.log 1` plus the feature variable; see [logging](../logging/requirements.md).
