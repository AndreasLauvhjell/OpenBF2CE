# Bot weapon unlocks

This guide covers the `core/rf/feature/bot-use-weapon-unlocks` branch. It is a personal-mod feature on
top of the OpenBF2 reconstruction. It is not retail behaviour and it is off by default.

## What it does

In retail, a bot only picks a kit (Assault, Medic, Sniper and so on). It never picks a weapon
unlock, so every bot carries the default weapon of its kit.

With this feature, a bot also draws a weapon unlock tier every time the server spawns it:

| Result | Default chance | Weapon |
| --- | --- | --- |
| Tier 0 | 50 % | the default weapon of the kit |
| Tier 1 | 25 % | the first unlock weapon of the kit |
| Tier 2 | 25 % | the second unlock weapon of the kit |

The draw happens at every spawn, so one bot can carry different weapons in different lives. A kit that
has fewer tiers than the drawn one gets its highest tier instead (for example, a kit with only one
unlock never gets tier 2).

Only bots are affected. Human players choose their own unlock as before. Clients need no change:
the server sends the chosen tier together with the kit it creates, so a normal client shows the
right weapon.

## Console switches

The switches exist on the dedicated server only. Type them in the server console or send them with
`rcon exec`. A change applies to the next bot spawn. Bots that are alive keep their weapon.

| Switch | Values | Default | Meaning |
| --- | --- | --- | --- |
| `openbf2.sv.ai.bot.unlocks` | `0` or `1` | `0` | `0` = vanilla, bots use the default weapon. `1` = bots draw a tier. |
| `openbf2.sv.ai.bot.unlock1Percent` | `0` to `100` | `25` | Chance of tier 1 per spawn. |
| `openbf2.sv.ai.bot.unlock2Percent` | `0` to `100` | `25` | Chance of tier 2 per spawn. |

The rest of the chances (100 minus both) is tier 0. If the two values add up to more than 100,
tier 2 keeps its share and tier 1 gets what remains. Values outside `0` to `100` are clamped.

## How to use it

1. Start a dedicated server with bots, for example a co-op round with `+ai 1`.
2. Switch the feature on:

   ```
   rcon login <admin password>
   rcon exec openbf2.sv.ai.bot.unlocks 1
   ```

3. Play. About half of the new bots now carry an unlock weapon.
4. To change the mix, set the two chances. For example, "all unlocks, mostly the second tier":

   ```
   rcon exec openbf2.sv.ai.bot.unlock1Percent 20
   rcon exec openbf2.sv.ai.bot.unlock2Percent 80
   ```

5. To go back to vanilla, run `rcon exec openbf2.sv.ai.bot.unlocks 0`.

## How to test it

1. Switch the feature on as above, then set tier 1 to `0` and tier 2 to `100`:

   ```
   rcon exec openbf2.sv.ai.bot.unlock1Percent 0
   rcon exec openbf2.sv.ai.bot.unlock2Percent 100
   ```

2. Wait until the bots have respawned. Look at the weapons of newly spawned bots (spectate them or
   look at what they drop or fire). Every bot should carry the second unlock weapon of its kit. A kit
   with only one unlock carries that one.
3. Set tier 1 to `100` and tier 2 to `0`. New bots carry the first unlock weapon.
4. Set both to `0`. New bots carry the default weapon, as in vanilla.
5. Restore `25` and `25` and watch a longer round. About half of the bots should carry an unlock.

The branch has no log of the draw. The weapon is the only visible result.

## How it works

- `Game/GameLogic/OpenBF2BotUnlocks.cpp` makes the draw when `ServerGameLogic::spawnPlayer` spawns
  an AI player. It stores the result as the bot's chosen unlock level for its kit and team.
- The server creates the kit object next. A client only learns the chosen level of a bot with a
  later player update, so the level is also put on the kit before `GameServer::createObjectOnAllClients`
  builds its create event. The client then builds the kit with the right weapon from the start.
- The switches are in `Game/Main/OpenBF2BotUnlockConsole.cpp` and the values in
  `Core/OpenBF2BotUnlockSettings.h`.

## Limits

- The server does not check whether a player owns an unlock, so bots may use any tier. This is why
  no stats server is needed.
- Bots do not earn unlocks. The tier is a random draw, not linked to the rank or score of the bot.
  Earning unlocks through stats is a separate piece of work that this branch does not contain.
- Unlocks for human players (for example unlocking all weapons for everyone) is a different setting
  on the stats server side. This feature does not change it.
- The feature depends on the kit having unlock containers in its content. A kit without them always
  gives the default weapon.
- Server code only. Dedicated server image only.

## Status

The feature was tested in game on an earlier base of the reconstruction. This branch is rebased onto
a newer base and has not been compiled or run in that form.
