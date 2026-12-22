# Ricochets branch

Based on kr4uzi's OpenBF2 fork (`f8cd6928e`). Tutorial: [docs/ricochets-tutorial.md](../ricochets-tutorial.md).

## What it does

In retail a bullet bounces off a surface if its grazing angle is below a fixed limit that comes from the
two materials' hardness. This branch gives every surface material you choose a chance of a bounce instead:
an S-curve of the grazing angle, with a critical angle (the angle of half the maximum chance), a maximum
chance for flat shots and a width. Each bullet type has an angle scale, so the .50 caliber can bounce at
wider angles than a rifle round. A bounced round loses speed and damage. Server owners set all of it with
console commands, live, or in a settings file. The server sends the rules to OpenBF2 clients, so
the bounces match on both sides. Without a rule, a material behaves as in retail.
Shells and grenades are not changed. Wire netting and barbed wire never ricochet; rounds go through.

## Quick start

1. Copy [docs/examples/ricochets/Settings/openbf2-ricochet.con](../examples/ricochets/Settings/openbf2-ricochet.con)
   to `mods/<mod>/Settings/openbf2-ricochet.con`. The server runs it at start. It is a loose file, not part of any
   game archive.
2. Start the server. Fire a rifle at a concrete wall at about 5, 10 and 15 degrees. Many rounds bounce at 5,
   about half near 11, few at 15.
3. Change a value live: `rcon login <password>`, then
   `rcon exec openbf2.sv.ricochet.material 78 11 0.80 2`.

## Commands

| Command | Meaning |
| --- | --- |
| `openbf2.sv.ricochet.material <material> <criticalAngle> <maxChance> <width>` | Rule for one surface material. `maxChance` -1 removes it. |
| `openbf2.sv.ricochet.projectile <38-41> <angleScale>` | Angle scale of a bullet material: 38 small arms, 39 .50, 40 minigun, 41 shotgun. |
| `openbf2.sv.ricochet.baseSpeedLoss <percent>` | Speed a bounce takes. Default 10. |
| `openbf2.sv.ricochet.speedLossPerDegree <percent>` | More speed loss per degree of the grazing angle. Default 1.0. |
| `openbf2.sv.ricochet.extraDrag <drag>` | Drag added from the first bounce on. Default 0. |

Both loss values 0 and `extraDrag` 0 give retail speed. No material rule gives retail bounces.

## What is in the branch

- `Code/BF2/Game/Objects/Projectiles/RicochetSettings.h`: the tables, the S-curve and the shared random draw.
- `Code/BF2/Game/Main/OpenBF2RicochetConsole.cpp`: the commands above.
- `Code/BF2/Game/Common/OpenBF2Channel.h/.cpp`: the OpenBF2 extension channel (handshake plus the two
  ricochet messages `MSG_RICOCHET_SETTINGS` 12 and `MSG_RICOCHET_SURFACES` 13). Other OpenBF2 branches
  that use the channel share its handshake; their message ids do not collide.
- `GameLogicCollision.cpp` and `ClientGameLogic.cpp`: the chance replaces the retail decision, on the server
  and on the client.
- `DefaultRicochetComp.cpp` and `GenericProjectile.cpp/.h`: speed loss, extra drag and the damage that
  follows. Retail fixes in the same files: a bounced round without `minDamage` keeps its damage loss, and a
  bounce never leaves into the surface it bounces off (both in [retail-fixes.md](../retail-fixes.md)).
- `GameServer.cpp`: runs `settings/openbf2-ricochet.con` at start.

## Limits

- The research shows where the chance falls to half (critical angle) for some materials. The maximum chance
  and the width are estimates. See section 7 of the tutorial.
- Tracers do not follow a bounced round in this branch; that is a separate fix.
- Written against the reconstruction at `f8cd6928e`. It has not been built or run on this base by the author.
