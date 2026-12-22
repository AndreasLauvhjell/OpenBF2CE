# Bipod example files

**These files were added to the repository so you can see what a bipod setup should look like.**
They are documentation, not part of the game: the `.example` ending keeps the engine from loading
them. Copy the lines you need into your own mod.

| File | Shows |
| --- | --- |
| [USLMG_M249SAW.tweak.example](USLMG_M249SAW.tweak.example) | A weapon's `ObjectTemplate.bipod.*` block: pivot, foot values from the geometry tool, arcs, accuracy (ADS and hip), timing. Goes into the weapon's `.tweak` in a **server** archive. |
| [bipod-server-switches.con.example](bipod-server-switches.con.example) | The `openbf2.sv.bipod.*` server switches with their defaults, as a `.con` you can run at server start or type with `rcon exec`. |

Full reference of every property and switch: [docs/bipod-deploy.md](../../bipod-deploy.md).
Foot values for a weapon: [tools/bipod-geometry/README.md](../../../../tools/bipod-geometry/README.md).


The weapon example also shows, as comments, the properties of the experimental `lockModel` (`gunCamForward`, `gunCamUp`, `legHeight`, `legPart`) and the plain names `snapPointForward` / `snapPointDown` for `gunFootForward` / `gunFootDown`. `bipodgeo.py --lines` prints them for every weapon.
