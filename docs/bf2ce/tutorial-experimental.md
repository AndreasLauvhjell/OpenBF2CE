# Tutorial: BF2CE experimental

> **BUILT (x86 server + client, 2026-12-22). NOT PLAY-TESTED.** Steps below follow the code and notes. Mark anything that fails and fix it in the source.
> Feature overview: [bf2ce-experimental.md](../bf2ce-experimental.md). All commands: [experimental-console-reference.md](experimental-console-reference.md).

## 1. Build

1. Read [docs/building.md](../building.md). You need Visual Studio with the C++ tools, CMake and Ninja.
2. Build the client and the server **separately** (they use different folders): `out/build/x86/client` and `out/build/x86/server`
   (x64 folders exist too, but the x86 client is the one the features were written for).
3. Copy the built `BF2.exe` (client) and `bf2_w32ded.exe` (server) into a copy of your own Battlefield 2 1.50 folder. Never overwrite the original files.

## 2. Make a mod folder

1. Create `mods/<yourmod>` with a `Mod.desc` that falls back to `mods/bf2`.
2. Put the OpenBF2 settings files in `mods/<yourmod>/settings/` (`openbf2-clientsettings.con`, `openbf2-serversettings.con`; see
   [client settings file](client-settings-file.md) and [settings files](tutorial-settings-files.md)).
3. Start the client with `+modPath mods/<yourmod>`.

## 3. Start a server and join

1. Pick a free port that is not in use by another server. Set it in the server settings.
2. Start `bf2_w32ded.exe +modPath mods/<yourmod>`. See [running a server](tutorial-running-a-server.md).
3. Start the client, open the console and join. Client and server both need this build for every CE feature.
4. To use a server command: `rcon login <admin password>`, then `rcon openbf2.sv.<name> <value>`.

## 4. Use a switch

1. Type the command with no value to see its value: `openbf2.sway.scale`.
2. Type the command with a value to set it: `openbf2.sway.scale 0.5`.
3. Put commands you want every time into `openbf2-clientsettings.con` (client) or `openbf2-serversettings.con` (server).
4. `0` gives the older behaviour for a feature switch. Check the feature page for values of tuning commands.

## 5. Test logs

1. Set `BF2_LOG_ALL=1` in the shell before you start the game (`set BF2_LOG_ALL=1` in cmd, `$env:BF2_LOG_ALL=1` in PowerShell).
2. Pick the feature log variable if the feature has one (for example `BF2_LOG_NAMETAGSDF=<file>`).
3. Turn the logs on or off live with `openbf2.debug.log 1|0` (client) or `rcon openbf2.sv.debug.log 1|0` (server).
4. Without `BF2_LOG_ALL` and without the console switch nothing is written. See the logging table in [bf2ce-experimental.md](../bf2ce-experimental.md#test-logging-global-switch).

## 6. Try a feature (examples, all unverified)

| Feature | Steps |
| --- | --- |
| Kill feed test lines | In the client: `openbf2.hud.killfeed.testlines 1` (pages 1 to 4). `openbf2.hud.killfeed.reloadlexicon` reads the text again. |
| Chat font size | `openbf2.hud.chatFontSize 16` (8, 12 or 16). |
| Bipod | Copy the weapon block from [docs/bf2ce/content/bipod/](content/bipod/README.md) into a weapon tweak, deploy on a sill while prone or crouched. |
| Ragdoll | Kill a bot. `openbf2.ragdoll.*` values tune the fall; `openbf2.sv.ragdoll.*` on the server. |
| Shadows | `openbf2.shadows.mapSize 4096` and see [dynamic-shadows.md](../dynamic-shadows.md). |
| Minimap bake | `openbf2.hud.minimapBake 1`, then load a level. |
| Bot commander | Server: `rcon openbf2.sv.ai.botCommander 1`, start a co-op round. |

## 7. When something does not work

1. Set the feature switch to `0` to see whether the feature causes it.
2. Turn on the logs (section 5) and read the file the feature names.
3. Compare with [the console reference](experimental-console-reference.md) for the exact command name and type.
