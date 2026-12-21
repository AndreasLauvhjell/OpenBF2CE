# Tutorial: bot personalities

This branch is server code plus plain text files in your mod. The files in [examples/](examples/) were **added by
this branch as examples** so you can see how they should look. They are not retail files. Nothing is loaded from the
`docs` folder.

> **ADDED FILES.** These example files were added by this branch to show how it should look. They are not
> retail files and the game does not load them from the `docs` folder. Copy what you need into your mod.
>
> - `docs/bot-personalities/examples/AI/BotNames.ai` (64 invented bot names)
> - `docs/bot-personalities/examples/AI/BotNamesNsfw.ai` (5 mildly rude placeholder names, the mark list)
> - `docs/bot-personalities/examples/AI/BotProfiles.ai` (14 sample profiles, one per scenario)
> - `docs/bot-personalities/examples/AI/AIDefault.ai.snippet` (the two `run` lines the mod needs)
> - `docs/bot-personalities/examples/openbf2.con.example` (the `allowNsfwBots` line)
>
> No COMP file (object component) is needed or added: bot profiles are plain console lines in `.ai` files, not
> data of a weapon, kit or vehicle.

## 1. Where the files go

All three data files are **server** files (text, run by the dedicated server). Put them in `AI/` of your mod folder, for
example `mods/<mod>/AI/BotProfiles.ai`. Text belongs next to the server data or in a server archive, not in a client
archive (client archives hold assets only; text in a server archive wins over a client copy).

| File | Needed | What it holds |
| --- | --- | --- |
| `AI/BotNames.ai` | yes (retail has one) | The bot name roster. One `aiSettings.addBotName [B] "Name"` line per bot. |
| `AI/BotProfiles.ai` | for profiles | The profile lines. |
| `AI/BotNamesNsfw.ai` | only for the NSFW filter | A mark list of names, same line format as `BotNames.ai`. |

Encoding: 8-bit text (Windows-1252) with CRLF line ends, like `BotNames.ai`. Plain ASCII is safe.
The full name of a bot is `[B] <name>`: first part, one space, second part. A profile line uses the full name
in quotes. A name may be at most 31 characters in the roster.

## 2. Load the profiles

Retail `AI/AIDefault.ai` runs `BotNames.ai`. Add one line after it (see `examples/AI/AIDefault.ai.snippet`):

```
run BotNames.ai
run BotProfiles.ai
```

`BotProfiles.ai` must come after `BotNames.ai`: a profile only controls a name that is in the roster.
Restart the server after every change; the profile lines run once when the server starts.

## 3. The profile lines

Every line starts with `openbf2.sv.ai.profile.`, then the command, the full name in quotes, and the value.
Start each bot with `add`. Lines for a name that has no `add` print a warning and are ignored.

| Line | Value | What it does |
| --- | --- | --- |
| `add "[B] Name"` | | Creates the profile. Always first. |
| `chance "[B] Name" 0..1` | 1 = certain | Chance to join, drawn when the level loads. Chance 1 bots take the first slots. |
| `mapChance "[B] Name" level[,level] 0..1` | | Chance on named levels (level folder names, for example `strike_at_karkand`, `dragon_valley`, `daqing_oilfields`, `fushe_pass`, `gulf_of_oman`, `operationharvest`). Beats `chance` on those levels. |
| `appearsOnOtherMaps "[B] Name" 0/1` | 1 | For levels that are not in the `mapChance` list. 0 = never joins there (needs a `mapChance` list, else the line is ignored with a warning). 1 = `chance`, or the normal name rotation when there is none. |
| `skill "[B] Name" 0..1` | global bot skill | Replaces the global bot skill for this bot. |
| `kit "[B] Name" Kit[,Kit...]` | game's choice | `Specops`, `Sniper`, `Assault`, `Support`, `Engineer`, `Medic`, `AT`. A list is an array of allowed kits: when the game's pick is in the list the bot keeps it, else it draws one kit from the list. A kit that the mod does not have is skipped. |
| `team "[B] Name" 1\|2\|Faction[,Faction...]` | no rule | `1` is the CH / MEC side, `2` is the US / EU side. Factions (`US`, `EU`, `CH`, `MEC`): the bot plays on the side that has one of them and stays out of levels that have none. |
| `squadLeader "[B] Name" 0/1` | no rule | 0: when the bot leads a squad it hands the lead to another member. 1: the bot takes the lead from a bot leader. |
| `wantsCommander "[B] Name" 0/1` | 0 | 1: the bot asks for the commander seat. |
| `neverCommander "[B] Name" 0/1` | 0 | 1: the bot refuses the seat. Wins over `wantsCommander`; both set prints a warning. |

## 4. How the rules work together

- No `chance`, no `mapChance`: the bot is not controlled. It appears through the normal name rotation (unless its
  `team` faction is missing on this level; then the rotation skips it).
- A controlled bot must be in `BotNames.ai`. A profile for a name that is not in the roster stays out (warning).
- Join draw: done when a level loads, once per profile. Chance 1 joins for sure. 0 never joins.
- `team` is applied when the bot is added. A bot with a fixed team is not moved by the game's balance. Bots with a
  profile but no `team` are spread over the two sides at the first fill (wishing commanders alternate).
- Skill and kit are read when the bot spawns, so a change of a profile needs a server restart.
- `squadLeader 0`: the next leader is a bot with `squadLeader 1` first, then any bot, then a human; a bot that is
  `0` is never the successor. If nobody else can lead, the bot stays leader.
  `squadLeader 1`: the bot takes the lead only from a bot leader that is not a `1` bot; never from a human.
  The rule is checked about once a second. Squads are not rearranged.
- Defaults are vanilla: no profile line means no change.

## 5. The NSFW filter

1. Copy the names you want marked from `BotNames.ai` to `BotNamesNsfw.ai` (the line also stays in `BotNames.ai`).
2. Add `openbf2.sv.ai.allowNsfwBots 0` to `mods/<mod>/openbf2.con` (see `examples/openbf2.con.example`).
3. With 0 the marked names leave the roster; a profile for a removed name stays out. With 1 (default) the file does nothing.

If `BotNamesNsfw.ai` does not exist, the switch changes nothing. The roster keeps at least one name.

## 6. Commander lines (limit)

`wantsCommander` and `neverCommander` only answer questions. The branch publishes the interface
`IOpenBf2BotCommanderWish` (header `Code/BF2/AI/AIInterface/OpenBF2BotCommanderWish.h`) in the class manager under the
name `OpenBF2BotCommanderWish`. A bot commander policy has to ask it. This branch has no such policy, so on a server
built from this branch alone the two lines are stored and do nothing. `neverCommander` is not part of the shared
interface yet either: the profile module has the answer (`botRefusesCommander`), but no caller.

## 7. Try it

1. Copy the three example files into `AI/` of your mod and add the `run` line to `AIDefault.ai`.
2. Start a server on `strike_at_karkand` with bots (co-op or a bot count).
3. `Major Mayhem`, `Silent Sven`, `Tin Hat Tony`, `Hotshot Harry` and `Rude Randy` have chance 1 and join first.
   `Silent Sven` carries the Sniper kit; `Tin Hat Tony` is on team 1.
4. Add `openbf2.sv.ai.allowNsfwBots 0` and restart: `Rude Randy` stays out.
5. Make a typo in a profile (`kit "[B] Wrench Wally" Rifle`): the server console prints
   `[AI] bot profile: kit: '[B] Wrench Wally' unknown kit 'Rifle', command ignored`.

## 8. Known limits

- Profiles are read once at server start; there is no reload.
- Bots are not moved between squads; `squadLeader` only changes who leads.
- The commander lines need a commander policy (section 6).
- The sample profiles are a demonstration, not a balanced set. Nothing was built or run for this branch as published.
