# Dropped equipment: weapons and helmets

Branch `delta/ce/feature/helmet-and-weapon-drops`, based on kr4uzi's fork at `f8cd6928e`.
This is a client feature. The server and the network protocol do not change, so no Linux server check is needed
(all code is under `#if !DEDICATED`). Every rule below is `[CHOSEN, not recovered]`: retail ships the drop
particles but never uses them for this.

## What it does

- **Weapon drop.** A soldier who dies on foot drops the weapon in his hands. A soldier who dies under a parachute
  drops it too, with the speed of the parachute. An M203 and a silenced pistol keep their launcher and silencer.
- **Helmet (headwear) drop.** A killing head hit knocks the helmet or hat off along the shot. It spins from the
  shot direction. Tank crew get their own crew helmet (`<army>_headwear_crew`, only if the mod defines it).
  Soft hats float on water.
- **Rest (sleep).** Dropped gear does not jitter on the ground. When it has held still for a short time, it
  stops its physics and rests. It turns smoothly into its resting pose.
- **Bipod weapons** may rest standing on their bipod and stock.
- **Taking the kit** of a dead soldier removes his dropped weapon and the headwear that was knocked off.
- **Kit ghost.** The dead body keeps showing its kit after the kit is dropped (look only).

## Rules in the code

A falling weapon stays `weaponTime` seconds (15). Then it is removed, resting or not.

| Rule | Value | Switch |
|---|---|---|
| A dead soldier drops the weapon in hand | on | `openbf2.drop.weaponOnDeath` |
| Death under a parachute drops weapon and, on a head kill, headwear | on | `openbf2.drop.parachuteWeaponDropOnDeath`, `parachuteHeadwearDropOnDeath` |
| No drop if the item has no collision mesh or geometry; one drop per death | fixed | none |
| Gear collides at any distance from the camera | on | `openbf2.drop.fullCollision` |
| While it touches: spin and slide are damped (4 and 3 per second) | on | `settleDamping`, `settleSpinDamping`, `settleSlideDamping` |
| Never below the terrain: lifted when any mesh point is more than 1 cm under | fixed | none |
| More than 0.5 m through the terrain: lifted and rests at once | fixed | none |
| Bodies and parachutes do not count as contact | fixed | none |
| Rests when it stays within 0.1 m for 1 s after a contact, or when it is less than 0.3 m above the terrain | on | `objectRest` (also `weaponRest`), `objectRestSeconds`, `objectRestMove` |
| Hats and helmets use the same sleep rule | on | `headwearRest` |
| Bipod weapon that lands upright (horizontal speed below 2 m/s) rests at once, standing | on | `bipodStand`, `bipodWeapons` |
| Terrain: nothing rests by the time rule before 5 s after the first ground contact | fixed | none |
| Terrain, 5 to 7 s: rests if slow (below 1 m/s) and its flattest side is within 12 degrees | fixed | none |
| Terrain, 7 s after the first ground contact: rests in any pose | fixed | none |
| Sleep waits while the turn to the resting pose is larger than N degrees | 0 = off | `sleepMaxTurn` |
| Resting pose: nearest of side 1, side 2 (and standing on bipod and stock, when it has a bipod) | 1 | `restFlat`, `bipodStand` |
| The turn into the pose takes `restBlendSeconds` for 90 degrees; smaller turns are quicker | 0.3 s | `restBlendSeconds`, `restBlendByAngle` |
| Taking the dead soldier's kit removes the weapon, and the headwear | on | `removeOnKitTake`, `removeHeadwearOnKitTake` |
| Reviving the soldier removes the weapon | fixed | none |

Far gear (more than about 25 m from the camera) may not run the rest rules: the engine updates far particles
rarely. It is then removed at the 15 s lifetime.

## Console switches

All are client console properties of the `openbf2` object. Type the full name, then the value. Without a value the
console shows the current value. All are live: a new value applies at once to resting rules, and to gear dropped
after it for `weaponTime`. Values are clamped to the shown range.

| Command | Values | Default | What it does |
|---|---|---|---|
| `openbf2.drop.weaponOnDeath` | 0/1 | 1 | a dead soldier drops the weapon |
| `openbf2.drop.headwearOnDeath` | 0/1 | 1 | a head kill knocks the headwear off |
| `openbf2.drop.parachuteWeaponDropOnDeath` | 0/1 | 1 | the weapon drops when he dies under a parachute |
| `openbf2.drop.parachuteHeadwearDropOnDeath` | 0/1 | 1 | the headwear drops on a head kill under a parachute |
| `openbf2.drop.kitGhost` | 0/1 | 1 | the dead body keeps showing its kit |
| `openbf2.drop.weaponTime` | seconds, 1 or more | 15 | how long a dropped weapon stays |
| `openbf2.drop.fullCollision` | 0/1 | 1 | dropped gear collides at any distance |
| `openbf2.drop.settleDamping` | 0/1 | 1 | a falling weapon loses spin and slide while it touches |
| `openbf2.drop.settleSpinDamping` | per second | 4 | strength of the spin damping |
| `openbf2.drop.settleSlideDamping` | per second | 3 | strength of the slide damping |
| `openbf2.drop.objectRest` | 0/1 | 1 | a weapon that holds still rests |
| `openbf2.drop.weaponRest` | 0/1 | 1 | another name for `objectRest` |
| `openbf2.drop.headwearRest` | 0/1 | 1 | the same for hats and helmets |
| `openbf2.drop.objectRestSeconds` | 0.1 to 10 | 1 | how long it must hold still |
| `openbf2.drop.objectRestMove` | 0.005 to 1 metres | 0.1 | how far it may move and still hold still |
| `openbf2.drop.sleepMaxTurn` | 0 to 90 degrees | 0 (off) | no sleep while the remaining turn is larger |
| `openbf2.drop.restFlat` | 0/1/2 | 1 | 0 keeps the landed pose; 1 nearest of two sides; 2 also underside and top edge (turn at most about 45 degrees) |
| `openbf2.drop.restBlendSeconds` | 0 to 3 | 0.3 | time to turn into the pose; 0 = instant |
| `openbf2.drop.restBlendByAngle` | 0/1 | 1 | `restBlendSeconds` is for 90 degrees; smaller turns are quicker |
| `openbf2.drop.bipodStand` | 0/1/2 | 1 | 0 = two sides only; 1 = standing when nearest; 2 = always standing (test) |
| `openbf2.drop.bipodWeapons` | list of template names | 11 bipod weapons | which weapons have a bipod; comma separated |
| `openbf2.drop.headwearSpin` | rad/s | 8 | pitch spin from the shot; 0 = retail random spin |
| `openbf2.drop.headwearSpinYaw` | rad/s | 6 | yaw spin for a hit 0.12 m beside the head centre |
| `openbf2.drop.headwearSpinMax` | rad/s | 20 | cap on the headwear spin |
| `openbf2.drop.hatFloatHeight` | metres | -0.01 | lowest point of a floating soft hat above the water |
| `openbf2.drop.removeOnKitTake` | 0/1 | 1 | taking the kit removes the dropped weapon |
| `openbf2.drop.removeHeadwearOnKitTake` | 0/1 | 1 | taking the kit removes the knocked-off headwear |

Default `bipodWeapons`: `chlmg_type95, eurif_hk21, rulmg_pkm, rulmg_rpk74, sasrif_mg36, uslmg_m249saw,
chsni_type88, gbrif_l96a1, usrif_m24, ussni_m82a1, ussni_m95_barret`.

## Settings file and data

**Added example file.** This branch adds one example file that retail does not have:

- `docs/examples/dropped-equipment/Common/Material/OpenBf2_Drops.con` — every setting above, with its default value,
  and a header that says it is an example.

The feature works **without** it: all defaults are built in. A mod that wants other values copies the file to
`Common/Material/OpenBf2_Drops.con` and edits it. It is a text file, so it belongs in the **server** archive
(`Common_server.zip`) of the mod, in one zip only, not in a client zip (the client reads server archives too).
The client runs it with the HUD scripts at start; a mod without the file runs nothing.

The feature needs no other new data. It uses retail data that exists already:
the `fallingWeapon` particle template, a kit's `ObjectTemplate.dropHeadwear` (a mod can change it per kit),
`crewKitIndex` of a seat, and the `<army>_headwear_crew` template if a mod defines it.

## Tutorial: how to try it

Start a client in a normal game. Open the console. Die, or kill a bot, on foot. Look at the weapon and the helmet.

1. Head shot a bot on foot. The helmet leaves along the shot. Expect a spin and a rest after 1 to 2 s.
2. Kill a bot on foot with a body shot. The weapon falls about 1 m and rests on a side.
3. Kill a bot that carries a bipod weapon (for example an M249 SAW). Expect it to stand on bipod and stock, or to lie.
   Type `openbf2.drop.bipodStand 0` and repeat: now it lies on a side.
4. Type `openbf2.drop.restFlat 2`. Kill more bots with a Jackhammer or a Remington. The weapon may lie on its
   underside or top edge, and the turn at rest is small. Type `openbf2.drop.sleepMaxTurn 30` to make it sleep only
   when the remaining turn is below 30 degrees.
5. Type `openbf2.drop.restBlendSeconds 0` — the turn into the pose is instant. Type `openbf2.drop.restBlendSeconds 0.8`
   — it is slow. Type `openbf2.drop.restBlendSeconds 0.3` to go back.
6. Type `openbf2.drop.weaponRest 0`. Weapons rest only by the 5 to 7 s rules. Type `openbf2.drop.weaponRest 1` to go back.
7. Kill a bot, walk to the body and take his kit. The dropped weapon disappears. Type `openbf2.drop.removeOnKitTake 0`
   and repeat: the weapon stays.
8. Jump with a parachute and get killed under it, or kill a bot under a parachute. The weapon falls with the speed of the chute.
9. Type `openbf2.drop.weaponTime 5`, kill a bot: the weapon is removed after 5 s. Type `openbf2.drop.weaponTime 15` to go back.
10. Drop a soft hat on water. It floats; `openbf2.drop.hatFloatHeight 0.05` lifts it.

## Files in the code

- `Code/BF2/Game/Objects/Fx/Particle.cpp` — all rest, sleep, pose, blend and removal rules, and the console switches.
- `Code/BF2/Game/Objects/Fx/DroppedGear.h` — the interface and the switch list.
- `Code/BF2/Game/Objects/Game/Soldier.cpp`, `Soldier.h` — the weapon and helmet drops, the kit ghost, the parachute drop.
- `Code/BF2/Game/Objects/Game/Kit.cpp` — taking a kit removes its gear.
- `Code/BF2/Game/Objects/Game/HelmetDrop.h`, `Code/BF2/Game/Common/HeadMaterial.h` — head-hit test for the drop.
- `Code/BF2/Game/GameLogic/GameLogic.cpp` — level precache of the dropped headwear.
- `Code/BF2/Physics/ResponsePhysicsManager.cpp` — collision for dropped gear at any distance.
- `Code/BF2/Menu/BF2HudManagerInit.cpp` — runs the optional `OpenBf2_Drops.con`.

No logging code is part of this branch.
