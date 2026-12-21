# Tutorial: the client settings file

The client can run a text file of console commands at start. Use it to keep client settings between starts.

## Steps

1. Go to your mod folder, for example `mods/bf2ce-base`, and open or create the folder `settings`.
2. Create the file `openbf2-clientsettings.con` in it.
3. Write one console command per line. Lines starting with `rem` are comments. Example:

   ```
   rem Finer mouse steps off
   openbf2.fineMouse 0
   rem HUD pointer per frame
   openbf2.hud.pointer.perFrame 1
   ```

4. Start the client with that mod (`+modPath mods/bf2ce-base`).

## When it runs

Once after `Init.con` and again after every level load. The file wins over values typed in the console and over `OPENBF2_*` environment variables. A missing file is not an error. The dedicated server does not read it; the server has `openbf2-serversettings.con`.

## Defaults

There is no default file in your mod folder unless the mod ships one. The mod `mods/bf2ce-base` ships an example with every line commented out. A list of client commands is in [the settings tutorial](tutorial-settings-files.md).

## Turn it off

Rename or delete the file. Nothing else is needed.

## Verify that it works

Start the client from a console window. When the file is found it prints `[openbf2] loaded mods/<mod>/settings/openbf2-clientsettings.con` on stderr. Then type the command in the in-game console without a value; it prints the value from your file.

## Known issues

- It is a loose file, not in a zip, so the content check does not see it.
- A wrong command name in the file is ignored by the console **(unverified: the message text was not read)**.
- Only the active mod's file is read (the folder named by `+modPath`).
