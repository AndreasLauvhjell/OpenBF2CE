# Content requirements: weapon-sway

> **BUILT (x86 server + client, 2026-12-22), NOT PLAY-TESTED.** The example files in this folder are **examples only**. Every line is commented out; remove the leading `//` to use one.

## Files and mod content

Weapon values (sway, recoil, rounds per minute) live in the weapon `.tweak` files of the SERVER archive (text files go in the server zip, not the client zip).

## Where the settings go

- Client commands: `mods/<mod>/settings/openbf2-clientsettings.con` (section `// ---- weapon-sway ----`). Example: `openbf2-clientsettings.con.example` here.
- Server commands: `mods/<mod>/settings/openbf2-serversettings.con` (section `// ---- weapon-sway ----`), written without `rcon`. Example: `openbf2-serversettings.con.example` here.
- Values typed in the console last only until the file runs again (client: next level load). The loader is `base/rf/feature/client-settings-file`; a build without it does not save values between starts.

## Commands (7)

| Command | Side | Type |
| --- | --- | --- |
| `openbf2.sway.mouseOverrides` | client | bool |
| `openbf2.sway.scale` | client | float |
| `openbf2.sway.suppression` | client | bool |
| `openbf2.sway.suppressionScale` | client | float |
| `openbf2.weapon.preset` | client | std::string |
| `openbf2.zoom.safeSpring` | client | bool |
| `openbf2.sv.weapon.preset` | server | std::string |

Defaults and meaning: [console reference](../../experimental-console-reference.md) (type and source file) and the source file named there. A default not written in a feature page is **unverified**.

## Test logs

Logs of this feature (if any) need `BF2_LOG_ALL=1` or `openbf2.debug.log 1` plus the feature variable; see [logging](../logging/requirements.md).
