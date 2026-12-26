# Files for the shader tiers

| File | Tier | Where it goes |
| --- | --- | --- |
| `openbf2_shaders_2005_vanilla_client.zip` | 2005, original look | `mods/<your mod>/` |
| `openbf2_shaders_2026_realistic_client.zip` | 2026 realistic, the main version | `mods/<your mod>/` |
| `openbf2_shaders_2026_faithful_client.zip` | 2026 faithful, as bright as the original | `mods/<your mod>/` |
| `openbf2-clientsettings-2026-realistic.con`, `openbf2-clientsettings-2026-faithful.con` | the zip with the same name | all effects of that zip switched on, with a comment for each line. Copy the lines into `mods/<your mod>/settings/openbf2-clientsettings.con`. The 2005 zip needs none |

- You need your own Battlefield 2 1.50. The zips hold only the changed shaders. All other files come from your game.
- Mount ONE zip, as the first line of `mods/<your mod>/ClientArchives.con`: `fileManager.mountArchive <zip name> Shaders`
- The zips are made from `tools/gfx11/enhanced-shaders`. Do not edit them. How to make and check them: [folder README](../../../../tools/gfx11/enhanced-shaders/README.md).
- Origin of the shaders and licences: [ORIGIN.md](../../../../tools/gfx11/enhanced-shaders/ORIGIN.md).
- Light files of a level are not here: they go into `Levels/<level>/client_dx12.zip`, see the [tutorial](../../tutorial-dx12-enhanced.md#light-files-of-a-level-only-2026-realistic-and-faithful). Each effect says in the [feature page](../../dx12-enhanced.md) what it does without its file.
- Status 2026-12-26: the zips of `5b44b178` are the newest. They ran in the game on that day: Faithful on seven maps, Realistic on Mashtuur City. `BF2.exe`, `RendDX9.dll` and the zips must come from the same commit.
