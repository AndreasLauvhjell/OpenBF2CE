# Parachute dead hang: tutorial and switch reference

This branch keeps a dead paratrooper in the harness and lets the canopy take damage. It is
`[CHOSEN, not recovered]` mod code, not retail behaviour. It is based on kr4uzi's fork at commit
`f8cd6928e`. Nothing here is a recovered function: every hook is marked in the source.

## 1. What it does
1. **Dead hang.** A soldier who dies in a parachute stays in the harness. The chute flies on. At ground
   contact the chute lets the body down, the body becomes a ragdoll, and the chute collapses a few
   seconds later. A chute that never touches ground lets go after 120 seconds.
2. **Shoulder point.** The ragdoll hangs from two soft pins at the shoulders, at a fixed point in the
   chute's frame. With `joint 1` the shoulders sit on a movable joint and stay on it after the landing.
3. **Calm arms and legs.** Elbows, hands, hips, knees and feet get soft pins too, so the body does not
   shake. `armstiffness` and `legstiffness` set how hard they are held.
4. **Head hang.** The head hangs forward by `headhang` degrees from upright. It is stiff on the trunk
   and eases in over about half a second.
5. **Reach.** With `reach 1` the arm and hip pin targets lie inside the length of the body's own bones.
   Targets the bones cannot reach make twisted arms. The switch moves every target into reach.
6. **Knee rule off.** The retail knee push (`RagDoll::checkLegAngularConstraints`) is switched off for a
   hung body while `legstiffness` is above 0, because it pulls against the leg pins.
7. **No age.** A dead soldier in a chute does not age; the corpse timer starts when the chute lets go.
8. **No look.** A dead soldier in a chute does not follow the camera with the head and spine.
9. **Canopy damage.** Bullets and shells cross a curved canopy surface above the chute and pass through it.
   The client plays cloth dust. The server adds the damage to the canopy. The chute sinks faster with
   damage (5 m/s to 15 m/s). At full damage it collapses: a living rider is put out, a hung body falls.
   A rider's own team does not damage the canopy.
10. **Death spiral.** At a death in the chute the server can roll a spiral: random side, a roll, a bank and a
    faster sink, until ground contact.
11. **Supply crates.** A supply crate that comes to rest on the terrain counts as landed, so its chute
    goes away.
12. **Decals.** A face record without a mesh asks the decal system for a flat quad on the transform. It is
    used for canopy cloth marks; no retail caller passes that pair.

## 2. Where a value lives
| Where | Names | Who sets it |
|---|---|---|
| Server console (rcon) | `openbf2.sv.parachute.<name>` | Global. The server sends the ones that change what a client shows to every OpenBF2 client. |
| Client | none | A client learns the values from the server. A vanilla server sends nothing. |

Test on a server with `rcon login admin`, then `rcon exec openbf2.sv.parachute.<name> <value>`. A value
outside its range is clamped. Set a switch to its default to reset it.

## 3. Switches (`openbf2.sv.parachute.*`)
| Switch | Default | Range | Sent to clients | Meaning |
|---|---|---|---|---|
| `health` | 600 | 0 and up | no | Damage a canopy takes before it fails. 0 turns canopy damage off. |
| `deathspinchance` | 50 | 0 to 100 | no | Chance in percent that a chute with a dead soldier goes into a spiral. |
| `deathanimation` | 0 | 0 or 1 | yes | 1: the dead soldier stays seated and loops the seat death animation until landing. 0: a ragdoll hung in the harness. |
| `stiffness` | 100 | 0 to 200 | yes | How well the hung ragdoll's hips and head keep their shape. 0 is limp. |
| `joint` | 1 | 0 or 1 | yes | 1: the shoulders sit on a movable joint and stay on it after the landing. 0: held fast, let go at landing. |
| `headhang` | 50 | 0 to 90 | yes | Degrees the head drops forward from upright. 0 holds the head upright. |
| `armstiffness` | 100 | 0 to 200 | yes | How hard elbows and hands are held. |
| `legstiffness` | 100 | 0 to 200 | yes | How hard hips, knees and feet are held. Above 0 the knee rule is off for a hung body. |
| `reach` | 1 | 0 or 1 | yes | 1: pin targets lie inside the reach of the body's own bones (96 percent of their length). 0: the fixed targets, which the arms cannot reach. |

## 4. Recipes
- **Look at the plain hang.** Keep the defaults. Kill a paratrooper high up (suicide on the deploy screen
  also works). The body hangs from the shoulders with the head forward.
- **Limp body.** `armstiffness 0`, `legstiffness 0`, `stiffness 0`. Arms and legs swing free.
- **Upright head.** `headhang 0`.
- **Stiff, still body.** `stiffness 200`, `armstiffness 200`, `legstiffness 200`.
- **Old shape.** `deathanimation 1`: a seated dead soldier that loops the seat animation.
- **No canopy damage.** `health 0`. **No spiral.** `deathspinchance 0`.

## 5. Example files
**Example files were added so you can see what the setup should look like.** They are documentation only;
the `.example` ending keeps the engine from loading them. See [examples/parachute/](../examples/parachute/README.md).
- `parachute-server-switches.con.example`: every switch with its default.
- `ragdoll-hang-recipes.con.example`: the recipes above as switch lines.

A `.con` file is text, so it belongs in a **server** archive (or runs at server start / through rcon).
Do not put it in a client archive: the client mounts the server archives too, and they win.

## 6. Network
The server sends two messages in event category 7 (the OpenBF2 extension channel, a `PostRemoteEvent`).
A vanilla client or server drops them unread.
- Message 9, `MSG_PARACHUTE_CANOPY` (capability bit 9), 4 bytes: version, damage 0 to 255, chute network id.
  Sent to the rider on each hit, so the rider's own canopy sinks like the server's.
- Message 10, `MSG_PARACHUTE_SETTINGS` (capability bit 10), 8 bytes: version, `deathanimation`, `stiffness`,
  `joint`, `headhang`, `armstiffness`, `legstiffness`, `reach`. Sent after the welcome and on each change.
- Message 0 (hello, client to server) and message 3 (welcome, server to client) are the handshake. The
  server sends an extension message only to a client that announced the matching capability bit.

The ids and bits are the same as on the BF2CE branch, so a build with more messages stays compatible.

## 7. Limits
- Not compiled and not run by the author of this branch. Treat it as a patch to test.
- Server code changed: `RagDoll` hang functions and the knee rule are shared code. The Linux server
  (`RagDoll::checkDistanceConstraints`, `checkLegAngularConstraints`) was checked: the retail bodies are
  unchanged and every change is an added branch marked `[CHOSEN, not recovered]`.
- No logs are included: all test logging was removed from this branch.
