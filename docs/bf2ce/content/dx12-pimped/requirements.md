# Files for the shader tiers

| File | Tier | Where it goes |
| --- | --- | --- |
| `openbf2_shaders_2005_vanilla_client.zip` | 2005, original look | `mods/<your mod>/` |
| `openbf2_shaders_2010_vanillaplus_client.zip` | 2010 | `mods/<your mod>/` |
| `openbf2_shaders_2015_vanillaplusplus_client.zip` | 2015 | `mods/<your mod>/` |
| `openbf2_shaders_2020_modern_client.zip` | 2020 | `mods/<your mod>/` |
| `openbf2_shaders_2026_overkill_client.zip` | 2026 | `mods/<your mod>/` |
| `openbf2-clientsettings-example.con` | all | copy the lines that you want into `mods/<your mod>/settings/openbf2-clientsettings.con` |

- You need your own Battlefield 2 1.50. The zips hold only the changed shaders. All other files come from your game.
- Mount ONE zip, as the first line of `mods/<your mod>/ClientArchives.con`: `fileManager.mountArchive <zip name> Shaders`
- The zips are made from `tools/gfx11/enhanced-shaders`. Do not edit them. How to make and check them: [folder README](../../../../tools/gfx11/enhanced-shaders/README.md).
- Origin of the shaders and licences: [ORIGIN.md](../../../../tools/gfx11/enhanced-shaders/ORIGIN.md).
- Status 2026-12-23: made from the present sources, with fixes and three new functions that were not run in the game yet. The zip files that ran on four maps are in the commit that the README names at its top.
