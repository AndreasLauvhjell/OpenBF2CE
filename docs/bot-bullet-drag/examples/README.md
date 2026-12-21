# Examples (ADDED by this branch)

**These files were added by the `delta/ce/fix/bot-bullet-velocity` branch.** They are example and
companion files. They are not retail data and not engine code. They show how the data should look so
that the bot bullet drag change can be seen working. See [../TUTORIAL.md](../TUTORIAL.md).

## Bullet files

`Weapons/common/projectiles/infantry/` holds four bullet templates from a mod whose weapon data keeps
each projectile in its own `.con` file under that path. In the retail data the projectile is a section
inside the weapon `.tweak` (for example `M4Projectile` in `Weapons/Handheld/USRIF_M4/USRIF_M4.tweak`);
the line goes there instead. In every file the one added line is:

```
ObjectTemplate.drag 1
```

and it sits directly after `include ../common_Bullet_small_arms.tweak`.

| File | Firearm | AI template | Old | New |
| --- | --- | --- | --- | --- |
| `5,56_usrif_m4.con` | `usrif_m4` | `usrif_m4AI` | no drag line | `ObjectTemplate.drag 1` |
| `5,56_usrif_fnscarl.con` | `usrif_fnscarl` | `usrif_m4AI` | no drag line | `ObjectTemplate.drag 1` |
| `5,56_usrif_m16a2.con` | `usrif_m16a2`, `usrif_m203` | `usrif_m16a2` | no drag line | `ObjectTemplate.drag 1` |
| `5,56_sasrif_g36e.con` | `sasrif_g36e` | `usrif_m16a2` | no drag line | `ObjectTemplate.drag 1` |

The two groups also contain `chrif_type95`, `eurif_famas` (and `sasrif_g36k`), whose bullets are not in
these examples. Give them the same line, or the template may again be measured with drag 0 (tutorial,
section 4).

`Weapons/common/projectiles/common_Bullet_small_arms.tweak` is the companion file that the four bullet
files include (physics type `Point`, material 38, collision components). It has no drag line and is
shared by many bullets: do **not** put the drag line there.

In a mod these files go into the server object archive (for the mod these examples come from:
`openbf2_weapons_server.zip`, mounted as `fileManager.mountArchive openbf2_weapons_server.zip Objects`),
under the same path inside the zip. The line endings of the files are CRLF as in the game data.

## `own-ai-template/` (not tested)

An alternative to putting drag on every bullet of a group: give a firearm its own AI weapon template.
Two small files, with the exact line to add and the block to append. Added as an example only.
