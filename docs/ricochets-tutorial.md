# Ricochets tutorial

This branch replaces retail's fixed ricochet rule for bullets with a chance that depends on the
surface material and the grazing angle. A bounced round also loses speed and damage. Everything is
set with console commands, so a server owner can tune it live and keep the values in a file.

Branch overview: [docs/ricochets/README.md](ricochets/README.md). Example data file:
[docs/examples/ricochets/Settings/openbf2-ricochet.con](examples/ricochets/Settings/openbf2-ricochet.con).

## 1. What retail does, and what changes

Retail 1.50 decides a bounce from the angle alone. A bullet bounces when the grazing angle (the angle
between the flight path and the surface) is below `hardness x cos x 90 degrees`, where the hardness is
the product of the two materials' `projectileCollisionHardness`. For small arms that is about 13 degrees
on metal, 9 on rock and 4.5 on concrete, and 0 on every material with no hardness. There is no chance:
the same shot always does the same thing. A bounced round keeps all of its speed.

This branch changes three things for **bullets** (projectile materials 38 to 41):

1. **Chance per material.** A material with a rule gets an S-curve of the grazing angle instead of the
   fixed angle rule.
2. **Bullet angle scale.** Each bullet material has a scale, so the .50 can bounce at wider angles than a
   rifle round without a second material table.
3. **Speed and damage loss.** A bounce takes speed, optional extra drag acts from the first bounce on, and
   the damage follows the kinetic energy.

Not changed: tank shells and other projectiles (material 43 and all non-bullet types) follow retail.
Grenades follow retail. Hits from behind (a negative angle) follow retail. A material without a rule
follows retail. An empty table is exactly retail.

## 2. The S-curve

```text
chance = maxChance / (1 + e^((angle - criticalAngle) / width))      0 from criticalAngle + 4 * width
angle  = grazing angle from the surface, in degrees, divided by the bullet's angleScale
```

| Value | Unit | Meaning |
| --- | --- | --- |
| `criticalAngle` | degrees | The angle where the chance is **half of maxChance**. Bullet studies call this 50 % point the critical angle. |
| `maxChance` | 0 to 1 | The chance of a bounce for a flat shot, as a share of all hits. `-1` removes the rule. |
| `width` | degrees | How fast the chance falls. A small width is a sharp edge, a large one is a soft one. |

Examples, rifle bullet (scale 1.0), chance in percent:

| Surface (critical / max / width) | 2 deg | 5 | 8 | 11 | 14 | 17 | 20 | 25 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Concrete (11 / 0.80 / 2) | 79 | 76 | 65 | 40 | 15 | 4 | 0 | 0 |
| Solid metal (15 / 0.65 / 2) | 65 | 65 | 63 | 57 | 40 | 17 | 5 | 0 |
| Tarmac (9 / 0.65 / 2) | 63 | 57 | 40 | 17 | 5 | 0 | 0 | 0 |
| Deep water (7 / 0.90 / 1) | 89 | 79 | 24 | 0 | 0 | 0 | 0 | 0 |

With `maxChance` below 1 the chance at the critical angle is half of `maxChance`, not 50 %.

## 3. Commands

All commands work on a dedicated server and on a listen host. Admins run them with
`rcon login <password>` and `rcon exec <command>`.

```text
openbf2.sv.ricochet.material <material> <criticalAngle> <maxChance> <width>
openbf2.sv.ricochet.projectile <38-41> <angleScale>
openbf2.sv.ricochet.baseSpeedLoss <percent>
openbf2.sv.ricochet.speedLossPerDegree <percent>
openbf2.sv.ricochet.extraDrag <drag>
```

- `material`: the rule of one surface material. The id is the `Material.active` number in the mod's
  `Material/materialManagerDefine.con`. Example: `openbf2.sv.ricochet.material 78 11 0.80 2` (concrete).
  `openbf2.sv.ricochet.material 78 11 -1 2` removes the rule again. Critical angle and width are kept in
  tenths of a degree, `maxChance` in whole percent.
- `projectile`: the bullet material, 38 small arms, 39 .50 caliber, 40 minigun, 41 shotgun. The surface
  angle is divided by the scale first, so scale 1.3 makes the .50 behave on a concrete wall at 13 degrees
  like a rifle round at 10. Range 0.1 to 10, default 1.0.
- `baseSpeedLoss` (default 10, 0 to 100) and `speedLossPerDegree` (default 1.0, 0 to 10): a bounce takes
  `baseSpeedLoss + speedLossPerDegree x grazing angle` percent of the speed. A round never loses more than
  95 %. Both 0 is retail speed.
- `extraDrag` (default 0, 0 to 500): drag added to the round from its first bounce on (a deformed bullet).
  The damage of a bounced round follows the kept speed squared.

Put the lines in `mods/<mod>/Settings/openbf2-ricochet.con`. The server runs that file once at start
(after `openbf2.con`). The file is optional. Lines starting with `rem` are comments.

## 4. Which materials have a rule

The example file gives a rule to these materials (name in `materialManagerDefine.con`). Critical angle,
`maxChance` and width follow in brackets.

| Ids | Surface | Critical / max / width |
| --- | --- | --- |
| 21, 36 | Metal_solid, Stairs_metal | 15 / 0.65 / 2 |
| 26 to 30 | Armor plating (jeep, APC, tank) | 15 / 0.60 / 2 |
| 60 | wreck | 14 / 0.55 / 2 |
| 1013, 1014 | Penetrable metal plating | 13 / 0.60 / 2 |
| 20, 1000 | Metal_plate_thin | 11 / 0.55 / 2 |
| 86 | Tank_tracks | 13 / 0.40 / 2 |
| 78, 34 | concrete, Stairs_concrete | 11 / 0.80 / 2 |
| 1012 | Concrete_slippery | 13 / 0.85 / 2 |
| 12 | rock | 11 / 0.75 / 2 |
| 82 | Ceramic_tiles | 12 / 0.70 / 2 |
| 4 | Tarmac | 9 / 0.65 / 2 |
| 1001 | Penetrable_plaster_wall | 6 / 0.30 / 2 |
| 19, 1006 / 18, 1005 / 17, 1004 | Bulletproof, vehicle and common glass | 11 / 0.65, 8 / 0.45, 6 / 0.35 (width 2) |
| 1, 94 / 9 | Water, muddy water / puddle | 7 / 0.90 / 1, 7 / 0.70 / 1 |
| 15, 35 / 93 / 14, 1003 | Wood solid, tree trunk, thin wood | 10 / 0.45, 8 / 0.35, 6 / 0.25 (width 2) |
| 8, 3, 5, 6, 2, 58 | Dirt, gravel, grass, tall grass, sand, wet mud | 5 to 9 degrees, max 0.10 to 0.40 |

Not in the table, on purpose:

- **Wire netting (33, `Chicken_Wire_Thin`) and barbed wire (96)** never ricochet. Rounds go through them.
  They have no rule, and their material lets rounds penetrate without damage loss. Do not add a rule.
- **Helicopter and aircraft skin (31, 32)** and plastic (11) have commented rules in the example file. Retail
  never bounces them. Remove `rem` to try.
- The solid metal parts of a fence (posts and rails, material 21) can bounce.

## 5. Tuning

1. Start with the example file. Fire a rifle at a concrete wall from about 5, 10 and 15 degrees. Expect
   many bounces at 5, about half near 11, a few at 15.
2. To make a material bounce more at shallow angles, raise `maxChance`. To move the whole edge to wider
   angles, raise `criticalAngle`. To make the edge softer, raise `width`.
3. To make a calibre bounce earlier than the rifle, raise its `angleScale`. Do not make a second table.
4. Raise `baseSpeedLoss` or `extraDrag` if bounced rounds fly too far. 50 drag was used in the tests.
5. All commands work live. Change a value and fire again. Clients receive the change within a moment.

The draw: server and client compute the same random number from the impact point (in 0.25 m cells),
the tick (in steps of 256, about 2 seconds at 120 Hz) and the two materials. A burst into the same spot
therefore gets the same answer, so it counts as one try. A bounce and its tracer agree on both sides.

## 6. Server and client

The server owns the rules. An OpenBF2 client announces the capability in the extension channel handshake
and gets the table after the welcome and on every change (`MSG_RICOCHET_SETTINGS` 12 and
`MSG_RICOCHET_SURFACES` 13, version 2, 52 bytes each, event category 7). A retail client drops the
messages and keeps the retail rule on its own screen, but the server decides hits and damage. A client
that has not joined an OpenBF2 server uses retail. Client and server must use the same branch for the
bounces to look the same.

## 7. Where the numbers come from

- **Retail rule:** read from the reconstructed `calculateCollisionType` and `DefaultRicochetComp`.
- **Critical angles:** measured for steel sheet, concrete, ceramic tile, glass, wood and water in published
  shooting studies: 1 mm steel sheet 11.4 degrees (7.62x51) and 15 to 16 (9 mm), AK bullets on concrete
  10.8 to 13.2, tile 10 to 16, float glass 15.8, water about 7, wallboard, car steel and wood 5 to 9.
- **Everything else is an estimate.** No study gives a bounce share for a flat shot, so `maxChance` and
  `width` are chosen (lower for break-up, cracking and loose material). Asphalt, stone, soil, gravel,
  grass, mud and armour have no data; their values come from hardness and surface. Large calibres have
  little data, so the .50 scale of 1.3 is a guess.
- The curve shape is a logistic S-curve, which fits the shape that ricochet studies report. The cut-off
  at critical + 4 x width ends the tail at about 2 % of `maxChance`.

Tune the file to taste. It is a game model, not a ballistics simulation.

## 8. Limits

- Bullets only. Shells, rockets and grenades follow retail.
- One rule per surface for all small arms. Pistols bounce at higher real angles than rifles; use
  `angleScale` for a calibre, not the material table.
- The branch does not move the tracer of a bounced round. That is a separate fix.
- The effect (spark, splash, dust) of a bounce comes from the material cell's effect template
  (`materialManagerSettings.con`), not from this branch. A mod can change it there.
