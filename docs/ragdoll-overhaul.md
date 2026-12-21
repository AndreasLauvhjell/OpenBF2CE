# Ragdoll overhaul: tutorial and reference

This branch changes how a killed soldier falls. It is `[CHOSEN, not recovered]` mod code, not retail
behaviour, and it is based on kr4uzi's fork (`f8cd6928e`). It has two layers:

1. **Calm ragdolls with joints** (steps 1-3): a killing hit pushes the struck part instead of throwing one
   limb, loose limbs are damped, knees bend one way only, elbows, hips, neck and shoulders have anatomical
   limits, the trunk is heavier than the limbs, and the body starts in the pose of the soldier at death.
2. **Death model** (`ragDoll.openbf2DeathModel 1`, on by default): the killing hit, the weapon and the soldier's
   movement decide the fall. This is the part you will see most.

Both are on by default. Nothing needs to be set up to use them.

## 1. What you will see

- The struck part gets a push sized by the weapon (a shotgun pushes more than a pistol). Its neighbours get
  40 % of it, the whole body a little.
- A leg hit makes that knee give first and most. A trunk hit makes both knees give. A head hit is limp.
- The hands go to the wound, then to the ground. Arms stay out of the trunk.
- A soldier who runs keeps his speed and tumbles forward. A crouched soldier does not buckle; he is pushed
  over. A body that already lies does not react again.
- Knees never bend backwards, a lying body's legs do not stand up, bodies come to rest instead of creeping.

## 2. Where a value lives

| What | Where | Who sets it |
| --- | --- | --- |
| Switches (on/off) | `ragDoll.openbf2Switch <name> <1/0>` | Per process. |
| Values | `ragDoll.openbf2<Name> ...` | Per process. |
| Built-in defaults | `Code/BF2/Animation/BoneAnimation/RagDollSettings.h` | The code. |

**The server and the client keep their own values. This branch does not send them from the server to
joined clients.** The server's values decide the fall of the body the server simulates (and the hit it
sends). A client simulates its own body of the dead soldier with its own values. Set the same on both to
compare. Nothing is saved: the defaults return at the next start.

The commands exist only after a map is loaded (they need the ragdoll template that a map's
`ragDollInit.con` makes). Typing one before that does nothing.

- **Client console** (`~` in game, or the menu console): `ragDoll.openbf2DeathModel 0`
- **Dedicated server**: `rcon login admin`, then `rcon exec ragDoll.openbf2DeathModel 0`
- Several lines at once: the engine's `run` command takes a `.con` file. This branch did not test `run`;
  type the lines if it does not work. See the [example files](../examples/ragdoll/README.md).

## 3. Quick test, step by step

1. Start a server with bots (any map) and join it.
2. Kill a bot with a rifle from the front. Note how it falls.
3. Client console: `ragDoll.openbf2DeathModel 0`. Server: `rcon login admin`, then
   `rcon exec ragDoll.openbf2DeathModel 0`.
4. Kill a bot the same way. This is the older behaviour (steps 1-3 only).
5. Turn the death model on again: `ragDoll.openbf2DeathModel 1` on both.
6. Kill a bot with a shotgun in the leg, and a running bot in the leg. The shotgun and the leg hit change the fall.
7. To see the arm collision: `ragDoll.openbf2ArmTorso 0 0.10` turns it off (width 0), the default
   `ragDoll.openbf2ArmTorso 0.07 0.10` turns it on.

## 4. Switches (`ragDoll.openbf2Switch <name> <1/0>`)

A switch works only if the master `fixes` and, for steps 1-3, its group are on too. Default: on, except
`legFriction` and `shoulderLimits`.

| Name | Does |
| --- | --- |
| `fixes` | Master: all of the below. |
| `step1`, `step2`, `step3` | Groups: calm start, anatomy, guided death. |
| `legNudge` | Scales the retail leg corrections when the step differs from 1/90 s. **No effect in this branch** (no tick-rate option). |
| `firstSnap` | Client only: moves the whole body on the first network state. |
| `deathKick` | A killing hit is one set speed change. |
| `damping` | Damps the limbs' speed relative to the body. |
| `kneeHinge` | Knees bend one way, within a range. |
| `elbowLimit` | Elbows have a bend range. |
| `hipLimits` | Hips have flexion, extension and spread limits. |
| `masses` | Heavier trunk, lighter limbs. |
| `contactFriction` | A contact removes the stored speed into the surface. |
| `sleepFix` | The sleep threshold is a speed, not a distance per call. **No effect in this branch** (retail rate only). |
| `stepRescale` | Keeps speeds when the step length changes. |
| `muscle` | The pose at death is held with a strength that fades out. |
| `neck` | The head nods about the shoulders, within a range. |
| `blastOnce` | A blast's push is not given to the body a second time. |
| `seatExit` | A crew body does not collide with its own vehicle at first. |
| `muscleHeadOnly` | Only a real head hit ends the muscle. |
| `speedGuard` | A position jump is not taken as the body's start speed. |
| `birthLift` | A body made inside the ground or a floor is moved up first. |
| `legCalm` | A lying body's knees and ankles may not shoot up from the hips. |
| `birthPose` | The body starts from the soldier's pose at death. |
| `hipTight` | Narrower hip ranges, reached shortly after death. |
| `legFriction` | Hips and knees resist movement (**off** by default; knees ended folded). |
| `legRoll` | The drawn leg keeps its knee forward when nearly straight. |
| `worldGravity` | The world's gravity instead of the ragdoll's own (twice as strong). |
| `settle` | A lying body that moves slowly is brought to rest. |
| `ownPose` | Your own body starts in the pose from before man-down. |
| `poseFit` | The start pose is fitted to the joints and the ground without giving speed. |
| `shoulderLimits` | Upper-arm swing and shoulder twist ranges (**off** by default). |

## 5. Values (`ragDoll.openbf2<Name>`)

Defaults in brackets. Angles in degrees, speeds in m/s, rates per second. All values are clamped to a sane range.

| Command | Meaning |
| --- | --- |
| `DeathModel <0/1>` (1) | 1 = the death model, 0 = the older step 1-3 behaviour. |
| `DeathMotion <time> <buckle> <arms>` (0.9 1.6 9) | Seconds the dying body reacts, speed the knees give with, how fast the hands go to the wound or the ground. |
| `JointDamping <falling> <down>` (8 9) | Joint friction while falling and once the body lies. |
| `LegKickDamping <rate>` (20) | Brakes lower legs that rise over a lying trunk; 0 = off. |
| `DeathKneeRate <rate>` (720) | Fastest knee correction on the ground under the death model. |
| `ArmTorso <width> <depth>` (0.07 0.10) | Half width and half depth, in metres, of the trunk the elbows, hands and arm middles stay out of. Width 0 = off. |
| `KneeLie <bend> <time>` (60 1.0) | Largest bend of a lying body's raised leg, and seconds to get there; 140 or more = off. |
| `KneeLimits <flex> <hyper> <side>` (140 0 20) | Largest knee bend, bend allowed past straight, sideways play. |
| `KneeMin <bend> <time>` (30 0.5) | Smallest knee bend of a dead body (retail has about 30), seconds to reach it. 0 = may be straight. |
| `KneeGroundRate <rate>` (1440) | Knee correction speed on the ground (the death model caps it with `DeathKneeRate`). |
| `ElbowLimit <flex>` (145) | Largest elbow bend. |
| `HipLimits <flex> <ext> <out> <in>` (120 20 45 30) | Thigh forward, backward, away from and across the other leg. |
| `HipStiffness <0-1>` (0.5) | Share of a hip error removed per 1/90 s. |
| `LimitRates <knee> <elbow> <hip>` (360 360 1440) | Fastest corrections. |
| `LimitPasses <n>` (1) | Extra limit and distance passes per round. |
| `HipTight <time> <flex> <out> <in>` (0.8 80 30 10) | The narrow hip ranges and when they are full. |
| `HipTightRate <rate>` (360) | Hip correction speed under `hipTight`. |
| `NeckLimits <fwd> <back> <stiffness> <rate>` (50 40 0.5 720) | Head nod range. |
| `ShoulderLimits <back> <across> <twist>` (60 45 90) | Only with the `shoulderLimits` switch. |
| `KickSpeed <m/s>` (3) | Speed of the hit particle at the retail hit force; neighbours half. |
| `Damping <rate>` (2.74) | Limb damping. |
| `ContactFriction <0-1>` (0.5) | Share of the stored speed a contact removes. |
| `Muscle <time> <rate> <legShare>` (0.35 12 0) | How long and how hard the death pose is held. |
| `Mass <bone> <value>` | Mass of one bone's particle (0 = the ragDoll.addParticle mass). |
| `SeatExit <seconds>` (0.2) | How long a crew body ignores its own vehicle. |
| `LegCalm <speed>` (1.5) | Rise speed of a knee or ankle over its hip that is allowed. |
| `LegFriction <rate>` (6) | Only with the `legFriction` switch. |
| `WorldGravity <g> <ramp>` (14.73 0.2) | Gravity and how fast it ramps in. |
| `Settle <rate>` (4) | How fast a slow lying body stops. |

## 6. How the death model decides

Weapon strength comes from the weapon's template name (by pattern, e.g. `sht_`, `sni_`, `pis_`):
knife 0.3, pistol 0.6, SMG 0.7, rifle (default) 1.0, machine gun 1.15, designated marksman 1.4, sniper 1.5,
shotgun 1.7, heavy machine gun and anti-materiel 1.8. The struck bone gets `KickSpeed` times that. A
soldier faster than 2.5 m/s keeps his full speed; leg and trunk hits brake the feet and push the trunk, so he
tumbles. Explosions and vehicle deaths keep their old force; they only get the new limits and damping.
The retail angle constraints are off under the death model (they lifted lying bodies); the anatomical limits stay.

## 7. What this branch does not do

- No network sync of the switches and values (no `openbf2.*` console in kr4uzi's fork).
- No tick-rate option, so `legNudge` and `sleepFix` do nothing.
- Not run in the game by the author on this base; the code builds (client and server, x86) and the offline test
  bench gives the numbers below.
- Hands do not aim for walls or ledges, there is no stumble step, and forearm or head twist is not simulated.

## 8. Offline test bench

`Code/Tests/ragdoll_death_sim.py` draws deaths with the real solver without starting the game;
`Code/Tests/ragdoll_death_bench.py` runs many random deaths, old against new, as numbers. They need an x86
developer prompt and a build directory of this branch. They are test scaffolding (`[TEMP]` marks in them mean
that), not game code.

On 1500 random deaths (old = `DeathModel 0`, no arm collision):

| Share of deaths | Old | New |
| --- | --- | --- |
| Arm inside the trunk at rest | 0.1 % | 0.1 % |
| Arm inside the trunk while falling | 12.1 % | 4.7 % |
| Knee bent backwards while falling | 1.7 % | 1.5 % |
| A joint moves 0.25 m in 1/30 s relative to the hips | 26.1 % | 15.1 % |
| Still moving after 6 s | 3.3 % | 0.9 % |
| Creeping in the last 2 s | 2.5 % | 0.5 % |

The bench has a height field only (no walls or vehicles), synthetic start poses and an assumed network delay.
It cannot tell whether a fall looks right; only the game can.

## 9. Files

- `Code/BF2/Animation/BoneAnimation/RagDollDeath.cpp` (new): the death model.
- `RagDoll.cpp`, `RagDoll.h`, `RagDollSettings.h` (new): the solver changes, switches and values.
- `ModuleBoneAnimation.cpp`: the `ragDoll.openbf2*` console commands.
- `Soldier*.cpp`, `KilledByEvent.cpp`, `PlayerControlObject.cpp`, `Code/BF2/Game/Objects/Game/RagdollDeath.h`: hand the hit, the weapon and the pose to the ragdoll.
- **Example files, added to show what a setup looks like:** [examples/ragdoll/](../examples/ragdoll/README.md). They are documentation only.
