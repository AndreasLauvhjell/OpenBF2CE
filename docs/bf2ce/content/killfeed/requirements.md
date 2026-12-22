# Content requirements: killfeed

> **BUILT (x86 server + client, 2026-12-22), NOT PLAY-TESTED.** The example files in this folder are **examples only**. Every line is commented out; remove the leading `//` to use one.

## Files and mod content

Kill feed icons: `Menu/HUD/HudSetup/OpenBF2/Killfeed.con` and the icon textures it names, in your mod client archive. Localization tokens `#DISTANCE#`, `#VEHICLE#`, `#WALLBANG#`, `#RICOCHET#`, `#VEHICLEEXPLOSION#` in your mod text. Without the files the kill feed still works but shows no icons.

## Where the settings go

- No client commands.
- Server commands: `mods/<mod>/settings/openbf2-serversettings.con` (section `// ---- killfeed ----`), written without `rcon`. Example: `openbf2-serversettings.con.example` here.
- Values typed in the console last only until the file runs again (client: next level load). The loader is `base/rf/feature/client-settings-file`; a build without it does not save values between starts.

## Commands (13)

| Command | Side | Type |
| --- | --- | --- |
| `openbf2.sv.killfeed.allowpersonalkillfeed` | server | bool |
| `openbf2.sv.killfeed.destroyedvehicle.show` | server | bool |
| `openbf2.sv.killfeed.distance.maxrange.headshot` | server | int |
| `openbf2.sv.killfeed.distance.maxrange.longkill` | server | int |
| `openbf2.sv.killfeed.distance.maxrange.vehicle` | server | int |
| `openbf2.sv.killfeed.distance.minrange.headshot` | server | int |
| `openbf2.sv.killfeed.distance.minrange.longkill` | server | int |
| `openbf2.sv.killfeed.distance.minrange.vehicle` | server | int |
| `openbf2.sv.killfeed.distance.show` | server | bool |
| `openbf2.sv.killfeed.headshot.show` | server | bool |
| `openbf2.sv.killfeed.ricochet.show` | server | bool |
| `openbf2.sv.killfeed.vehicleexplosion.show` | server | bool |
| `openbf2.sv.killfeed.wallbang.show` | server | bool |

Defaults and meaning: [console reference](../../experimental-console-reference.md) (type and source file) and the source file named there. A default not written in a feature page is **unverified**.

## Test logs

Logs of this feature (if any) need `BF2_LOG_ALL=1` or `openbf2.debug.log 1` plus the feature variable; see [logging](../logging/requirements.md).
