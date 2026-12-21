# Bot Hellfire data

Small data patches for the bot TV-missile feature (openbf2.sv.ai.bot.tvMissile). They are
optional: when a TV launcher has no `aiTemplate`, the engine creates an equivalent AI weapon
template itself (range from `openbf2.sv.ai.bot.tvMissile.minRange` / `.maxRange`). A template from
data always wins over the code-made one, so use these files when you want to tune range and
strengths per helicopter without touching the console.

Only the changed lines are shipped, not the retail files. Apply them to your own copy of the
vanilla server objects (Objects_server.zip, `Vehicles/Air/<heli>/`). Each helicopter folder has:

- `tweak.insert`: one line for the `.tweak`, and a README.txt saying after which line it goes.
- `Weapons.ai.append`: a `weaponTemplate` block to append to `ai/Weapons.ai`.

Helicopters with a TV launcher in vanilla BF2 1.50: AH-1Z (`ahe_ah1z`), Mi-28 Havoc (`ahe_havoc`)
and Z-10 (`ahe_z10`). The transport helicopters (Mi-17, UH-60, Z-8) have none.

## Where it comes from

- Recovered from the files: nothing. The vanilla files have no AI template on the TV launchers; that
  is the gap the feature fills.
- Chosen (not recovered): the line `ObjectTemplate.aiTemplate <name>`, the template names, and the
  `weaponTemplate` values (range 50 to 1200 m, `allowedDeviation 3.0`, armour-heavy strengths
  Infantry 2, LightArmour 12, HeavyArmour 15, NavalArmour 6, Helicopter 4, Airplane 0).
- The data was taken from the author's working test mod (`Objects_server_modded.zip`) and checked
  against untouched copies of the vanilla files: those differ only by exactly these additions.

See `docs/bot-hellfire-tutorial.md` for the full procedure.
