# HUD extras

Branch: `ce/feature/hud-extras-draft` (intended name on GitHub: `delta/ce/feature/hud-extras`, not confirmed). Client only. Built on kr4uzi `f8cd6928e`. C++ only: no zip, swf, `.con` or `.tweak` change.

Three small HUD conveniences. Each one has a live switch. Default is on. `0` gives the retail behaviour exactly. Type the command in the in-game console. The value lasts until you restart the game. This branch has no settings file loader, so the value is not saved.

| Console command | Default | What it does | With `0` (retail) |
|---|---|---|---|
| `openbf2.hud.squad.vehicleIcon <0\|1>` | 1 | A passenger shows the icon of the vehicle he rides in the squad list. A passenger you pick in a squad list lights up his vehicle on the map. | The vehicle column of a passenger stays empty. The map colours a vehicle only by its owner. |
| `openbf2.hud.map.newPlayerBlink <0\|1>` | 1 | A player you newly pick in the squad list blinks fast white on the map for 2 seconds (5 blinks a second). Then he stays white. | He is steady white at once. |
| `openbf2.hud.chat.commanderOnlyYellow <0\|1>` | 1 | In chat, only the own team's commander has the yellow name. An enemy commander gets the normal enemy colours. | Every commander has a yellow name. |

Type the command without a value to read the current value.

## Not in this branch

- Yellow commander name in other places, the blinking blue commander tag and the squad 7 to 9 leader icons are in `delta/ce/feature/sdf-font-adoption`.
- The black bars around the commander screen are in `core/rf/fix/HUD-pixelperfected-dynamic`.
- The commander colour in the kill feed is in `core/rt/feature/killfeed-handling` (it has its own switch, `openbf2.hud.killfeed.enemycommandercolor`).

## Limits

- Not built and not tested in the game on this branch.
- The console registration uses the same pattern as `OpenBF2ChatFontConsole.cpp` on the SDF branch: a separate file with its own list. A merge with that branch conflicts on a few adjacent lines in `Core/ModuleRegistry.cpp`, `CMakeLists.txt` and `Code/Build/build.cmd`. Keep both blocks.
