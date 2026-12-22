# Bot commander (`openbf2.sv.ai.botCommander`)

Tutorial: [TUTORIAL.md](TUTORIAL.md)

This is an OpenBF2 server feature. It is `[CHOSEN, not recovered]`: no retail image does this.

In co-op (`gpm_coop`) on a dedicated server, a real bot can sit in a team's commander seat. The bot
shows on the scoreboard as commander, and clients show the commander HUD and name. The strategic AI
(SAI) keeps making every decision. The server hides the seat change from the SAI, so the SAI does not
switch itself off, and it lets the SAI's artillery, UAV, supply and vehicle-drop calls pass the
sender check as coming from the bot. A human can take the seat at once, with an apply or a mutiny
and no vote. When the human resigns or leaves, a bot is drawn again. The bot also sends the radio
messages that a human commander's client would send (squad orders and request answers) to human
squad leaders. A bot is picked by one weighted random draw. Bots that want the seat get a bonus, and
bots that refuse the seat are never picked.

The default is `0` (off), which means vanilla behaviour. The feature only runs in `gpm_coop` on the
dedicated server. Client images are not changed, and unmodified clients work.

## Console switches

All switches use the prefix `openbf2.sv.ai.botCommander`. A name with `.t1` or `.t2` sets one team.
The plain name sets both teams (global). A per-team value of `-1` uses the global value.

| Switch | Per team | Default | Meaning |
| --- | --- | --- | --- |
| `openbf2.sv.ai.botCommander` | yes | 0 | 0 = vanilla, 1 = a bot holds the commander seat |
| `...noWish` | yes | 0 | When no bot wishes the seat: 0 = pick any bot (see `randomPick`), 1 = leave the seat free |
| `...wishBaseWeight` | yes | 20 | Draw weight of every bot |
| `...wishRankWeight` | yes | 1 | Extra draw weight per rank step of the bot |
| `...wishBonus` | yes | 50 | Weight added for a bot that wishes the seat. 0 = no advantage. 1000000 or more = wishing bots are always drawn first |
| `...wishSettleSeconds` | no | 5 | After round start, wait this long so that all bots are in before the first draw |
| `...wishReplaces` | no | 1 | 1 = a late wishing bot may take the seat from a bot that does not wish. 0 = no late takeover |
| `...randomPick` | yes | 1 | Pick without a wish: 1 = weighted random draw, 0 = first eligible bot in player order |

## Bot profile keys

These lines go in `BotProfiles.ai` and come from the bot profile feature, not from this branch.
Without a provider the pick uses weights only, and no bot wishes or refuses the seat.

- `openbf2.sv.ai.profile.wantsCommander "Name" 0|1` (default 0): the bot wishes the seat and gets the bonus.
- `openbf2.sv.ai.profile.neverCommander "Name" 0|1` (default 0): the bot is never commander. Refusal wins over a wish.

## Where the code is

| Area | Files |
| --- | --- |
| Policy, draw, takeover, radio | `Code/BF2/Game/GameServer/AiBotCommander.cpp`, `AiBotCommander.h` |
| Console switches | `Code/BF2/Game/Main/OpenBF2BotCommanderConsole.cpp` |
| Profile seam | `Code/BF2/AI/AIInterface/OpenBF2BotCommanderWish.h` |
| Hidden AI squad for the seated bot | `Code/BF2/AI/AIDLL/AI/AIBot/OpenBF2BotCommanderSquad.cpp` |

Status: the code was not compiled or run after the rebase onto `f8cd6928e`. Test before use.
