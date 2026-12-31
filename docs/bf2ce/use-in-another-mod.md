# Use BF2CE in another mod

- Start the programs with `+modPath mods/<your mod>`. They work with any mod folder.
- Optional: copy `openbf2-clientsettings.con` and `openbf2-serversettings.con` from `mods/bf2ce-base/Settings` (a comment above every setting) into `mods/<your mod>/Settings`. They are loose files, so a server content check does not see them. The client reads its file at start and after each level load (`ClientSettingsFile.cpp:18`). The server reads its file at start (`NetTuning.cpp:525`).
- Without them the defaults apply: the server runs at 30 Hz with the `retail` network profile. On the client the OpenBF2 features are on (multithreading, finer mouse steps, HUD pointer, blood sync). Raw mouse is off: start the client with `+rawMouse 1`.
- Tick rate above 30 Hz: set `openbf2.sv.tickRate` in the server file and keep `openbf2.sv.netProfile openbf2`. Only OpenBF2 clients of the same build can join.
- HRTF is not part of a mod: `alsoft.ini` in the Battlefield 2 folder and `BF2OpenAL.dll` in `openbf2\client` (comes with the release).
- Nothing else in the mod is needed for these features. **Not verified:** that the HUD and font changes of `bf2ce-base` need nothing from its mod folder.
- Do not change anything in `mods/bf2` if you want to join normal servers.

## The game stops in the menu with a HUD error

Some mods, Forgotten Hope 2 for example, have HUD files that name values which only an add-on of the original game makes. The client then stops with a text such as `Failed setting position on node: IngameHudRight` (`Bf2HudBuilder.cpp`).

- Set the environment variable `OPENBF2_HUD_SKIPUNKNOWN=1` before you start the client. It is off by default, and then the client does the same as the original game.
- An unknown value then stays 0. A part of the HUD that such a value shows stays hidden, and other failed lines are left out. The log names each of them once (`[HUD] unknown value ...`).
- The console property `openbf2.hud.skipUnknown` is the same switch, but the HUD files are read before the settings file of the mod. So use the environment variable.
- This does not make the missing values work. Code: `Menu/HudUnknownValues.h`.
- State: the menu of Forgotten Hope 2 opens with it (Direct3D 9).

## The client or the server stops at another unknown name

The same mods have more names that only their own programs know, for example the animation type `SwitchBundlesTrigger` of Forgotten Hope 2 (`TriggerManager.cpp ... type not found`).

- Set `OPENBF2_CONTENT_SKIPERRORS=1` before you start the client, and also before you start the server. It is off by default. It includes `OPENBF2_HUD_SKIPUNKNOWN`.
- An error in a file is then one line that begins with `[SKIPPED ERROR]` on stderr, and the program goes on. Without the switch it ends.
- An animation of an unknown type is not played.
- Use it to try a mod, not on a server for players: a part that needs the missing thing can still end the program later. Python that does not start and failed asserts stop as before.
- Code: `Core/ContentErrorsGoOn.h`. State: one map of Forgotten Hope 2 (Bardia) opens with it on Direct3D 9, 11 and 12, with the same picture. It ran with the Python scripts of `bf2`, because those of the mod need Python 2.7. Not tested: play with weapons and vehicles.
