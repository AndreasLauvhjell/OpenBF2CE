# Porthole seats: example files (ADDED EXAMPLES)

These files were ADDED by this branch as examples. They are not part of the retail game data and
are not read by the engine from this folder. Copy the lines into your own mod. They show how the
data must look. See the [tutorial](../../porthole-seats-tutorial.md).

| File | Goes into | Archive |
| --- | --- | --- |
| `weapon-porthole.tweak` | the weapon's `.tweak` (pistol, primary) | server zip (text file) and the client's weapon zip if you ship one |
| `seat-flash-offset.tweak` | the vehicle's `.tweak`, on the seat's `PlayerControlObject` | server zip |
| `openbf2-serversettings.con` | the server's settings `.con` | server only |

Text files (`.con`, `.tweak`) belong in the server archive. Do not copy them into a client-only zip.
