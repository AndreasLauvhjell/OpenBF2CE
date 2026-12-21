# Tutorial: the `openbf2` console object

You need to do nothing. The object is part of the client. It lets you type OpenBF2 commands in the console.

## Use a command

1. Start the client and join or start a game.
2. Open the console.
3. Type a command with no value to read its current value, for example `openbf2.fineMouse` and Enter. It prints the value.
4. Type the command with a value to change it, for example `openbf2.fineMouse 0` and Enter.
5. To keep a value, put the same line in `mods/<mod>/settings/openbf2-clientsettings.con` (see [the client settings file](tutorial-client-settings-file.md)).

## Commands you can try

| Command | Default | Feature |
| --- | --- | --- |
| `openbf2.fineMouse` | 1 | finer mouse steps |
| `openbf2.rawMouse` | 0 | raw mouse input |
| `openbf2.hud.pointer.perFrame` | 1 | HUD pointer |
| `openbf2.effects.bloodSync` | 2 | blood and flinch for your hits |
| `openbf2.audio.directChannels` | 1 | HRTF |
| `openbf2.anim.proneTransitionFix` | 1 | prone get-up |

## Verify that it works

1. Type `openbf2.hud.pointer.perFrame` in the client console. It prints 1 (or 0 if you changed it). If the console says the command is unknown, the object is missing from your build.

## Turn it off

There is no switch. It is only a name for the commands.

## Known issues

- No command lists all `openbf2.*` commands (unverified whether the console help does).
- Not run in the game from this branch alone.
