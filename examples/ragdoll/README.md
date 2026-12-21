# Ragdoll example files

**These files were added to the repository so you can see what a ragdoll setup should look like.**
They are documentation, not part of the game: the `.example` ending keeps the engine from loading
them. Nothing in the branch needs them. The defaults are already built in.

| File | Shows |
| --- | --- |
| [ragdoll-switches.con.example](ragdoll-switches.con.example) | Every switch (`ragDoll.openbf2Switch <name> <0/1>`) with its default. |
| [ragdoll-tuning.con.example](ragdoll-tuning.con.example) | Every value command (`ragDoll.openbf2*`) with its default and a one-line meaning. |
| [ragdoll-compare-old.con.example](ragdoll-compare-old.con.example) | The lines that turn the new death model off, to compare it with the older behaviour. |

How to use one: load a map first (the ragdoll commands exist only after the map's ragdoll template
is made), then type the lines in the console, or run the file. On a dedicated server use
`rcon login admin` and then `rcon exec <command>` for each line. The server and the client keep
separate values; this branch does not send them from server to client, so set them on both.

Full reference: [docs/ragdoll-overhaul.md](../../docs/ragdoll-overhaul.md).
