# Recoil based deviation example files

**These files were added to the repository by the author so you can see what a setup should look like.**
They are documentation, not game data and not part of retail Battlefield 2: the `.example` ending keeps the
engine from loading them. Copy the lines you need into your own mod.

| File | Shows |
| --- | --- |
| [rifle.tweak.example](rifle.tweak.example) | **COMP file lines**: the `DefaultRecoilDeviationComp` block and the `ObjectTemplate.recoilDeviation.*` properties of a rifle, with the spray pattern. The weapon values around it (`minDev`, fire deviation, recoil) are chosen for the example, not copied from a retail weapon. Goes into the weapon's `.tweak` in a **server** archive (see the tutorial, "Which archive"). |
| [deviation-server-switches.con.example](deviation-server-switches.con.example) | The `openbf2.sv.deviation.*` and `openbf2.sv.weapon.preset` switches with their defaults, as a `.con` to run at server start or type with `rcon exec`. |
| [deviation-client-switches.con.example](deviation-client-switches.con.example) | The same switches for the client console (`openbf2.deviation.*`). Client and server must hold the same values. |

The helper [tools/recoil-deviation/add_deviation_comp.py](../../tools/recoil-deviation/README.md) writes the comp block into
many weapon tweaks at once.

Full reference: [docs/recoil-based-deviation-tutorial.md](../../docs/recoil-based-deviation-tutorial.md).
