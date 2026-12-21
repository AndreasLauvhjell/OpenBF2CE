# Client settings file

Branch: `base/rf/feature/client-settings-file`. Built on kr4uzi `f8cd6928e`.

Retail has no place for per-mod client settings that survive restarts, apart from the profile. This branch runs the optional file `mods/<mod>/settings/openbf2-clientsettings.con` once after `Init.con` and again after every level load. Each line is a console command, for example `openbf2.fineMouse 0`. The file wins over values typed in the console and over `OPENBF2_*` environment variables. A missing file is not an error. It runs only in the client image; the dedicated server has its own `openbf2-serversettings.con`. Nothing is sent over the network.

**What you must do.** Create the file in the settings folder of your mod and write one console command per line, for example `openbf2.hud.pointer.perFrame 1`. The folder name is the mod you start with `+modPath`.
