# Bot Hellfire tutorial

This guide covers the bot TV-missile feature of the `delta/ce/feature/bot-hellfire` branch: helicopter
gunner bots fire the TV-guided Hellfire-class launcher (AH-1Z, Mi-28 Havoc, Z-10) and steer the
missile onto their target. It is not retail compatible. Retail bots never fire these launchers,
and the retail engine has no `openbf2.sv.ai.bot.tvMissile*` switches. Only the dedicated server needs
this branch. A client without it can join and sees the missiles as usual.

Labels used below: **recovered** means taken from the original binaries or files, **chosen** means
a decision of this branch (`[CHOSEN, not recovered]` in the source).

## What the feature changes

Everything here is chosen; with `openbf2.sv.ai.bot.tvMissile 0` (the default) the server behaves as
the base does.

1. A TV launcher that has no AI weapon template gets one made by the engine
   (`OpenBF2BotTV_<launcher>`, range from the switches, armour-heavy strengths). A template from game
   data wins over it.
2. The bot AI may select a seat weapon marked `isSelectable 0` (the TV launcher) by item index.
   Retail skips such weapons for the AI.
3. The bot's missile does not open a missile camera.
4. The server steers the missile to the bot's AI target (steer point `aimUp` metres above the target,
   lagging `aimDelay` seconds, plus a random offset of `aimError` metres drawn once per launch).
5. `lineOfFire 1`: the bot fires the TV launcher only with a clear line (terrain and objects) from
   launcher to target, otherwise it uses another weapon.
6. `[tvbot]` log lines (fire, impact, template).

Human players are never affected.

## Step by step

### 1. Build the server

Build the dedicated server with the AI DLL from this branch (see [building](building.md)). New source
files were added (`BotTvMissile.*`, `OpenBF2BotTvMissileConsole.cpp`, `BAPConTvLineOfFire.*`),
so CMake must reconfigure. The branch was not compiled when it was written.

### 2. Optional: data files

The feature works without any game data. Use the files in `data/bot-hellfire/` to give a helicopter its
own template. For each of `ahe_ah1z`, `ahe_havoc`, `ahe_z10` (vehicle files in the server object
archive, `Vehicles/Air/<heli>/`):

| Vehicle | TV launcher template in `<heli>.tweak` | Line to insert right after its `create` line |
| --- | --- | --- |
| `ahe_ah1z` | `AHE_AH1Z_CoGunner_HellFireLauncherTV` | `ObjectTemplate.aiTemplate AHE_AH1Z_HellfireTV` |
| `ahe_havoc` | `AHE_HAVOC_AtakaLauncher_TV` | `ObjectTemplate.aiTemplate AHE_HAVOC_AtakaTV` |
| `ahe_z10` | `ahe_z10_HJ8Launcher_TV` | `ObjectTemplate.aiTemplate Ahe_Z10_HJ8TV` |

Then append `data/bot-hellfire/<heli>/Weapons.ai.append` to `ai/Weapons.ai` of the same vehicle. The block
defines the matching `weaponTemplate` (range 50 to 1200 m, `allowedDeviation 3.0`). `ai/Objects.ai` needs
no change. Put the modified files into your mod's server object archive; the loose files must replace
the vanilla ones. These files are text, so they belong in the server archive only.

### 3. Server settings

In the server config (or the console after login):

```
openbf2.sv.ai.bot.tvMissile 1
```

Optional tuning (defaults in brackets): `.aimError` (3 m), `.aimDelay` (0.5 s), `.aimUp` (1 m),
`.lineOfFire` (1), `.minRange` (50 m), `.maxRange` (1200 m), `.log` (1). Every switch except the
ranges also exists per team as `<name>.t1` / `<name>.t2`; a negative team value means the global value.
`.minRange` / `.maxRange` only shape the engine-made template, data templates keep their own range.

### 4. Test

1. Start a co-op server with bots on a map with attack helicopters and `tvMissile 1`.
2. Let a bot take a gunner seat in an AH-1Z, Havoc or Z-10 and wait for an enemy vehicle in range.
3. Set `openbf2.sv.ai.bot.tvMissile 0`: bots no longer use the TV launcher.

### 5. Verify with logs

The server writes `[tvbot]` lines to stderr (also needs `openbf2.sv.debug.log 1` in trees that have
`Core/TempLog.h`). Expect `ev=template` once per launcher without data template, then
`ev=fire` per launch and `ev=impact` with `hit=`, `missToTarget=` and `dmg=`.

## Troubleshooting

- No `ev=template` line: the switch is 0, or the launcher already has an `aiTemplate`.
- Template line but no `ev=fire`: no enemy vehicle within `maxRange`, or `lineOfFire 1` blocks the shot.
  Set `.lineOfFire 0` to check.
- Data template ignored: check that the `aiTemplate` line is inside the launcher's `create` block and
  that the name matches the `weaponTemplate.create` name.

## Status

Cherry-picked from `afba827c` onto kr4uzi's fork commit `f8cd6928e`. Not compiled and not tested in
game on this base; an earlier base was tested in 2026-11 and 2026-12.
