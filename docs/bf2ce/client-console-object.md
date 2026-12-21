# Client console object `openbf2`

Branch: `base/rf/improvement/client-console-object`. Built on kr4uzi `f8cd6928e`. Client only.

All OpenBF2 settings are console commands that start with `openbf2.`, for example `openbf2.fineMouse` or `openbf2.effects.bloodSync`. In the kr4uzi base the console object `openbf2` existed only in the dedicated server image, so the client console did not know it. This branch adds a minimal block that declares the object in the client image and registers it, so the client commands work in the typed in-game console and in `openbf2-clientsettings.con`. It has no commands of its own. Other features add their commands to it (mouse, HUD pointer, sound, hit effects, raw mouse). Nothing is sent over the network and no game file changes. The object has access level 1, the level of the typed in-game console.

## Limits

- It is infrastructure: without a feature that adds a command, it does nothing you can see.
- Listing the commands: no list command was written for it. Whether the console's own help lists `openbf2.*` has not been checked (unverified).
- Not run in the game from this branch alone.
