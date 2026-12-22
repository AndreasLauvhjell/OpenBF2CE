# Bot commander tutorial

Overview and switch table: [README.md](README.md). Everything here is `[CHOSEN, not recovered]` and
applies to the dedicated server in `gpm_coop` only.

## 1. Turn it on

In the server console (or the startup script), before or during a round:

```
openbf2.sv.ai.botCommander 1
```

For one team only, use `.t1` or `.t2`:

```
openbf2.sv.ai.botCommander.t1 1
openbf2.sv.ai.botCommander.t2 0
```

Value `0` is the default and gives vanilla behaviour. Switching it off while a bot holds the seat
stands the bot down. If you switch it on during a round, the first pick reads as a round-start pick.

## 2. How the bot is chosen

At round start the server waits `wishSettleSeconds` (default 5) so that all bots have joined. Then it
makes one weighted draw among the candidates of the team.

- Candidates: AI players of the team that wish the seat or lead no squad. Refusing bots are never
  candidates. If there is none, the non-refusing squad leaders are candidates.
- Weight: `max(1, wishBaseWeight + wishRankWeight * rank)`, plus `wishBonus` for a bot that wishes.
- Chance of a bot = its weight / the sum of all weights.

With the defaults the weight is `20 + rank`, plus `50` for a wishing bot. At rank 0 a wishing bot
has 70 and another bot has 20, so it is 3.5 times as likely. With one wishing bot and seven other
bots, all rank 0, the wishing bot wins 33 % and each other bot 9.5 %.

Examples:

```
// no advantage for wishing bots, rank has no effect: every bot has the same chance
openbf2.sv.ai.botCommander.wishBonus 0
openbf2.sv.ai.botCommander.wishRankWeight 0

// wishing bots are always drawn first (weighted by rank only)
openbf2.sv.ai.botCommander.wishBonus 1000000

// higher ranks are strongly preferred
openbf2.sv.ai.botCommander.wishRankWeight 10

// no wishing bot on team 2: leave the seat free
openbf2.sv.ai.botCommander.noWish.t2 1

// no wishing bot: take the first eligible bot in player order, no random draw
openbf2.sv.ai.botCommander.randomPick 0
```

`noWish 1` without a bot profile provider means no bot commander at all. It does not remove a bot that
already holds the seat.

A wishing bot that joins late gets one chance to replace a seated bot that does not wish
(`wishReplaces 1`). Its chance is its weight / (the weights drawn so far + its weight). A wishing
commander is never replaced. Set `wishReplaces 0` to disable this.

## 3. Wish and refuse in bot profiles

In `BotProfiles.ai`, with the bot profile feature:

```
openbf2.sv.ai.profile.wantsCommander "Sgt_Hartman" 1
openbf2.sv.ai.profile.neverCommander "Rookie_01" 1
```

A bot with `wantsCommander 1` gets the `wishBonus`. A bot with `neverCommander 1` is never a candidate,
is taken off the seat within about a second if it holds it, and loses against a wish on the same bot.
If every bot of a team refuses, the seat stays free.

## 4. Take the seat as a human

You do not need a vote.

1. Join the team that has a bot commander.
2. Apply for commander from the commander screen, or start a mutiny against the bot.
3. The bot resigns and you are seated at once. The button now reads RESIGN.

The retail vote count (`sv.minPlayersForVoting`) does not block a mutiny against a bot. An unmodified
client works.

## 5. Resign and re-pick

When you resign or leave the server, or change team, the server draws a new bot by the same rule
within about a second. The same happens when the commander bot leaves, changes team or starts to
refuse. A seated commander is never redrawn otherwise. At most one commander exists per team.

## 6. What a human sees

- The bot is named as commander on the scoreboard and in the commander HUD.
- Artillery kills, UAV, supply and vehicle drops come from the bot.
- Human squad leaders hear the order and request-answer radio messages in the bot's name (for example
  `supply_deny`). A dead bot commander is not heard by a living leader, as in retail.
- The bot sits in a hidden AI-only squad, so the SAI can still order it. It does not join an engine squad.

## 7. Check that it works

1. Start a `gpm_coop` map with bots on both teams and set `openbf2.sv.ai.botCommander 1`.
2. Wait `wishSettleSeconds`. A bot is shown as commander of each team.
3. Apply as a human. You take the seat and the bot returns to normal duty.
4. Resign. A bot is commander again.
5. Test only on a server port other than 16567.
