# Bot personalities (core/rf/feature/bot-personalities)

This branch gives single bots a personality. A server owner writes one profile per bot name in a plain text file:
the chance that the bot joins (also per map), its skill, its kit or a list of kits, the team or faction it plays for,
and whether it may lead a squad. A bot can also ask for, or refuse, the commander seat; that part only has an effect
when a bot commander policy asks the profile module for it. A second file marks names as NSFW, and the server switch
`openbf2.sv.ai.allowNsfwBots 0` removes those names from the bot roster. Bots without a profile behave exactly as
before, and with no profile file and the default switch value the game is unchanged. It is a retail-friendly (rf)
branch: it only changes the dedicated server's bot logic and needs nothing from the client.

Read [TUTORIAL.md](TUTORIAL.md) for the steps. The short version: put `BotNames.ai`, `BotProfiles.ai` and, if you
want the NSFW filter, `BotNamesNsfw.ai` in `AI/` of your mod, make `AI/AIDefault.ai` run `BotProfiles.ai` after
`BotNames.ai`, and restart the server.

## Settings

| Line | Default | What it does |
| --- | --- | --- |
| `openbf2.sv.ai.allowNsfwBots 0/1` (server settings, `mods/<mod>/openbf2.con`) | 1 | 0 removes the names listed in `AI/BotNamesNsfw.ai` from the roster. |
| `openbf2.sv.ai.profile.*` (lines in `AI/BotProfiles.ai`) | no profile | One profile per bot name; see the tutorial for every line. |

## What is in this branch

- Code: `BotProfileManager` (profiles, join draw, team and faction rules, skill, kit lists, squad leader rule,
  commander wish), hooks in `AIMain` / `BotSpawner` / `AISettings` (name choice, team choice, skill, kit),
  `GameLogic` (NSFW filter script), `OpenBF2BotConsole.cpp` (the `allowNsfwBots` switch),
  `OpenBF2BotCommanderWish.h` (the small interface a commander policy can ask).
- The profile commands, the NSFW file and the commander interface are [CHOSEN, not recovered]: retail has none of them.

## Added example files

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

## Not verified

Nothing was built or run for this branch as published (it was rebased onto `f8cd6928e` and the test logging was
removed after the last test run). The behaviour was tested earlier in a longer test build that also had the logging.
The commander lines need a bot commander policy that is not part of this branch.
