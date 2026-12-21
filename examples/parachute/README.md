# Parachute example files

**These files were added to the repository so you can see what a parachute dead hang setup should look
like.** They are documentation, not part of the game: the `.example` ending keeps the engine from loading
them. Copy the lines you need into your own server setup.

| File | Shows |
| --- | --- |
| [parachute-server-switches.con.example](parachute-server-switches.con.example) | The `openbf2.sv.parachute.*` switches with their defaults, as a `.con` you can run at server start or type with `rcon exec`. |
| [ragdoll-hang-recipes.con.example](ragdoll-hang-recipes.con.example) | Four ready setups: limp body, stiff body, upright head, seated death animation. |

A `.con` file belongs in a **server** archive, never in a client archive.

Full reference of every switch: [docs/parachute-dead-hang.md](../../docs/parachute-dead-hang.md).
