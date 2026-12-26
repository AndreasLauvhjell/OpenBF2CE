# PiP scope example files

These files show what a picture-in-picture scope setup looks like. They are documentation only: the build does not
use them, and nothing here is copied into a game archive.

| File | What | Where it belongs |
| --- | --- | --- |
| [openbf2-clientsettings.con](openbf2-clientsettings.con) | The PiP switches for one player, with the F2000 lens radius 0.3, the scope shadow, lens filter preset 1 and nametags that follow the lens. | `mods/<mod>/settings/openbf2-clientsettings.con` on the client. Not in any zip. |
| [sasrif_fn2000-zoom.tweak](sasrif_fn2000-zoom.tweak) | The zoom block of the F2000's `.tweak` file, as in retail, with notes on what the lens uses from it. | `objects_server.zip`, `Weapons/Handheld/sasrif_fn2000/sasrif_fn2000.tweak`. A `.tweak` or `.con` file belongs in the server archive, never only in a client archive. |

There is no PiP scope component for `.tweak` files. A weapon gets a lens through the console list
`openbf2.renderer.pipScopeWeapons` (`name[=radius][/lod0]`), so the weapon files need no change.

The lens only shows where the scope model lets it. It is drawn behind the weapon, so a scope with an opaque lens texture
hides it. Use `openbf2.renderer.pipScopeOverWeapon 1` for such a scope, or a model with open glass.

Guide: [PiP scope](../../docs/pip-scope.md). Tutorial: [tutorial](../../docs/tutorial-pip-scope.md).
