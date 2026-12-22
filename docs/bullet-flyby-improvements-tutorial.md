# Bullet fly-by improvements: tutorial

Feature overview: [bullet-flyby-improvements.md](bullet-flyby-improvements.md). You need a client **and** a
server built from this branch. Retail clients and servers work, but with the retail 2 m sphere.

## 1. Set the radius on a server

The radius is a whole number of metres: `2` is retail, `0` turns the sound off.

**While the server runs.** Use the server console, or rcon:

```
rcon login <your rcon password>
rcon exec openbf2.sv.flyBy.radius 5
```

Connected OpenBF2 clients get the new value at once. To go back: `rcon exec openbf2.sv.flyBy.radius 2`.

**At every start.** A dedicated server reads the optional file `mods/<mod>/openbf2.con` before it starts Python.
Put one line in it:

```
openbf2.sv.flyBy.radius 5
```

(Not tested on this branch. Any file the server runs at start, for example `ServerSettings.con`, should work too.)

## 2. Set the centre on a client

Open the console and type:

```
openbf2.flyBy.fromHead 1
```

`1` centres the sphere on your camera, `0` (default) on the soldier origin. The setting is per player and is not
saved: this branch has no settings file for it.

## 3. Test it by ear

1. Join a server with bots. Stand still in first person.
2. Let a bot fire a machine-gun burst past you, 3 to 5 m away, with radius `2`. You should hear little or nothing.
3. Set the radius to `5` and repeat. Every bullet that passes within 5 m should whisper.
4. Check the double-sound fix: with an MG that fires tracers, each bullet should give **one** sound, not two
   stacked ones.
5. Set `openbf2.flyBy.fromHead 1` and let a burst pass above your head and then near your feet. The sound
   follows your camera instead of your body.

## 4. Fly-by sounds for more weapons (data only, no code)

The sound is chosen by the **material of the projectile**. In the retail data the sound is a *cell* of
`MaterialManager`: the pair (projectile material, `5501`), and sound slot `0`. The file is
`common_client/Material/materialManagerSettings.con` (the server copy is identical). A cell looks like this:

```
MaterialManager.createCell 38 5501
MaterialManager.damageMod 1
MaterialManager.setSoundTemplate 0 S_FlyBy
```

`38` is the projectile material (`Bullet_small_arms`), `S_FlyBy` the sound template. Retail defines it in
`common_client/Material/ImpactSounds.con`:

```
ObjectTemplate.create Sound S_FlyBy
ObjectTemplate.soundFilename "Common/Material/Bullet-Fly-By/Flyby_01.wav,..."
```

To give a weapon its own fly-by sound:

1. Find the material of its projectile in `materialManagerDefine.con` (`Material.active <id>`, `Material.name`).
   Retail ids that matter: `38` small arms, `39` .50 cal, `40` minigun, `41` shotgun, `42` 25 mm shell.
2. In your mod, copy the three-line cell for that id, or give it a new sound: create a sound template
   (copy `S_FlyBy`, change `soundFilename`, for example `S_FlyBy_Heavy`) and point the cell at it with
   `MaterialManager.setSoundTemplate 0 S_FlyBy_Heavy`.
3. Put the changed `.con` files and the `.wav` files in your mod's archives. Sound files are client files. The
   `.con` files are server files too: give the server and the clients the same ones.
4. Restart the game and test as in section 3.

What was **measured** (OpenBF2 test logs, retail data): materials `38`, `39` and `40` start the sound.
Materials `41` (shotgun), `42` (25 mm shell), `48` and `57` (20 mm AAA shell) did not, **although the retail
settings file has a (material, 5501) cell for 41, 42 and 57**. The reason is not found, so do not rely on the
file alone: add or copy the cell and listen. If a material stays silent after you add a cell, report it.

A bigger radius makes the sound audible further out; it does not add a sound to a silent material.
