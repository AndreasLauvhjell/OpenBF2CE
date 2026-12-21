# Server tick rate (30, 60, 120, 240, 480 Hz)

Branch: `rf/improvement/tickrate`. Built on kr4uzi `f8cd6928e`.

Retail runs the simulation at 30 ticks per second. This branch makes the rate a server start setting: `openbf2.sv.tickRate` accepts 30 (default), 60, 120, 240 or 480. 60 and 120 are enough. 240 needs a fast server CPU. 480 needs a very powerful PC and an optimized (/O2) server build, and is not recommended. Everything that retail counts per tick is converted so that it takes the same time per second at every rate: physics integration, soldier and vehicle movement, weapon recoil and deviation, ability and heal amounts, tick-count timers and windows, projectile and latency-compensation windows, and the bot AI (see below). Fire rate is rounded to whole ticks, so the rounding error shrinks as the rate rises. A client and a server that are both OpenBF2 agree on the rate in the connect handshake: the client lists the rates it supports (one bit per rate) and the server appends its rate to the connect accept. A retail client can join only at 30 Hz. At 30 Hz every switch below makes no difference. The server and the client were run at 480 Hz on one PC (loopback, 30 Hz retail run for comparison) for the vehicle camera, jet and APC mouse control and ragdolls; the rest is reviewed against the code. Recommended rates: 60 and 120.

**What you must do.** Put `openbf2.sv.tickRate 120` in `mods/<mod>/settings/openbf2-serversettings.con` and start the server. The rate is read once at start. A later `openbf2.sv.tickRate` command is refused with a message; restart the server to change the rate. Any other value is refused and the server stays at 30 Hz. The server log repeats the recommendation when you pick 240 or 480.

## Limits

- Demos are recorded and played at 30 Hz only. At any other rate `recordDemo` and the automatic recorder refuse to record.
- 480 Hz leaves 2.08 ms for one tick. In a perf test the optimized (/O2) server used 1.2 to 1.4 ms on average in a big fight, with the slowest 0.1 percent of ticks at 2 to 3 ms. An unoptimized (/Od) server does not hold 480 Hz. The client simulates at the same rate, so a high rate also costs client FPS. Network load at 480 Hz was not measured: the server sends up to one packet per tick to each client. At 480 Hz keep the client frame rate at or above 160. Everything else at 480 Hz is untested.
- 240 Hz leaves about 3.5 ms for one tick. If the server cannot finish a tick in time, it catches up with at most ten retail ticks' worth of ticks per frame and then drops the backlog; the game runs in slow motion until the load falls. The server limiter wakes early and spins for `openbf2.sv.limiterSpinMs` (default 1.0) before each deadline.
- Above 120 Hz the client sends one packet per frame with up to 15 actions (the last ones repeated for lost packets). Keep the client frame rate at or above one third of the tick rate (80 at 240 Hz, 160 at 480 Hz). The client catch-up allowance, the connection-problem limit and the number of queued client actions on the server are spans of time, not tick counts, so they hold the same time at every rate.
- The Linux server code paths were checked against the Linux binary at 30 Hz only. Above 30 Hz the portable per-tick code runs on Linux too. Not run.
- Some client-side effects and animations were not reviewed for the tick rate.

## Switches (all server side, console prefix `openbf2.sv.`)

| Switch | Default | Meaning |
| --- | --- | --- |
| `tickRate` | 30 | Simulation rate. Start setting, 30, 60, 120, 240 or 480. 60 and 120 are enough. 480 needs a very powerful PC and an optimized (/O2) server build; not recommended. |
| `tickrate.fixes` | 1 | 1: barbed wire damage and tick-count windows keep the same amount and time at every rate. 0: retail numbers (kept for comparison). |
| `vehicleAbility.tickScale` | 1 | 1: in-vehicle medic heal, engineer repair and ammo amounts per second equal 30 Hz. 0: full strength every tick (4x at 120 Hz). |
| `recoil.firstFrameKickRestored` | 0 | 0: the first sample of a shot's recoil graph is not applied (the shot's kick starts one tick later). 1: it is applied with the first read. Same amount at every rate. |
| `limiterSpinMs` | 1.0 | Milliseconds the tick limiter spins before a deadline. |

### Bot switches

Each `bot.*FollowsTickrate` switch says whether one part of a bot follows the tick rate (1) or stays at the 30 Hz level (0). With all five at 0, a bot behaves like a vanilla 30 Hz bot at every rate. `openbf2.sv.bot.help` prints this text in the console.

| Switch | Default | Meaning |
| --- | --- | --- |
| `bot.decisionsFollowTickrate` | 1 | How often a bot thinks, plans and senses. 1: every tick (more decisions per second at 120 Hz). 0: 30 runs per second. |
| `bot.lookTurnFollowsTickrate` | 0 | Turn speed of the bot aim. 1: faster turns at high rates. 0: same degrees per second as at 30 Hz. |
| `bot.aimDerivativeFollowsTickrate` | 0 | Damping of the aim controller. 1: weaker damping at high rates. 0: same as at 30 Hz. |
| `bot.pitchAverageFollowsTickrate` | 0 | Length of the pitch average in the turret aim. 1: the window shrinks with the rate. 0: 0.33 s as at 30 Hz. |
| `bot.turnSpreadFollowsTickrate` | 0 | Weapon spread a bot gets while it turns. 1: more per second at high rates. 0: same as at 30 Hz. |

The default keeps the better decisions of a high rate and the raw weapon skill of 30 Hz. Strategic AI and squad updates run every tick and have no switch. With `bot.decisionsFollowTickrate 0` the plan execution skips the ticks between AI runs and assumes that held bot inputs persist; not tested.

### Above 120 Hz: camera, mouse and ragdolls

At 240 and 480 Hz three things behave differently from 120 Hz and have their own switches. Each switch is live in the console of the machine it runs on. At 30, 60 and 120 Hz they change nothing.

| Switch (client console) | Default | Meaning |
| --- | --- | --- |
| `openbf2.ragdoll.stepCap` | 1 | 1: a ragdoll step is never shorter than 1/120 s, so ragdolls look the same at 240 and 480 Hz as at 120 Hz. 0: the step shrinks with the tick (unstable, for comparison only). |
| `openbf2.input.smoothMouseTicks` | 1 | 1: above 120 Hz the mouse counts of each tick are averaged over one 120 Hz tick (2 ticks at 240 Hz, 4 at 480 Hz), so a slow mouse movement does not arrive as 0, 16, 0, 0, 32. Jet, APC turret and vehicle camera feel as at 120 Hz. The soldier look sums the counts and does not change. 0: raw counts. |
| `openbf2.replay.skipUnnetworked` | 1 | 1: above 120 Hz a vehicle camera mount (a rotating part without a network component) is not stepped again in the client prediction replay. The server does not set it back, so every replay only added turning. 0: it is stepped in every replay step. |

The vehicle regulation (the camera of a jeep that follows the road) is converted without a switch: its acceleration term and its mouse-axis level are scaled so that the camera moves as at 30 Hz at every rate. Measured at 480 Hz in a jeep: the camera pitch input was 1.58 (RMS) before the fix and 0.06 after; at 30 Hz it is 0.04.

## Tutorial: run a server at 480 Hz and test the vehicle camera

1. Add `openbf2.sv.tickRate 480` to `mods/<mod>/settings/openbf2-serversettings.con` and start an optimized (/O2) server. 480 Hz is allowed but not recommended; 60 or 120 Hz is enough.
2. Start an OpenBF2 client of the same build and join. Drive a jeep on a road and over rough ground. The camera should shake as little as at 30 Hz.
3. Compare: run the same drive on a 30 Hz server.
4. If a part feels wrong, try one switch at a time in the client console: `openbf2.input.smoothMouseTicks 0`, `openbf2.replay.skipUnnetworked 0`, `openbf2.ragdoll.stepCap 0`. Set it back to 1 afterwards.

## Tutorial: run a server at 120 Hz

1. Add `openbf2.sv.tickRate 120` to `mods/<mod>/settings/openbf2-serversettings.con` and start the server. The console prints `tickRate 120 Hz`.
2. Start an OpenBF2 client of the same build and join. The client follows the server rate.
3. Open the server console or rcon: `rcon login admin`, then `rcon exec openbf2.sv.tickRate` prints the active rate.
4. Compare with 30 Hz: change the settings file back to `openbf2.sv.tickRate 30`, restart, join again. Movement speed, weapon damage per second, heal rate and bot turn speed should feel the same.
5. Bots: `rcon exec openbf2.sv.bot.decisionsFollowTickrate 0` gives vanilla-paced decisions. `rcon exec openbf2.sv.bot.lookTurnFollowsTickrate 1` shows faster bot turns at 120 Hz. Set it back to 0 afterwards.
6. Slow motion: the server cannot finish the ticks in time. Lower the rate, reduce the bot count, or free server CPU. Client low fps: see the limit above.
7. The test branch `rf/improvement/tickrate-test` also prints a `[TEMP tick]` line once per minute (achieved tick rate and time per tick) when `openbf2.sv.debug.log 1` is set. The main branch has no such line.

## Rates and wire format

The connect request lists the supported rates in an 8-bit mask (one bit per rate, bit 4 is 480 Hz). The connect accept carries the rate in a 16-bit field from handshake version 2, because 480 does not fit in 8 bits. Both ends must be this build; an older OpenBF2 build is treated like a retail peer.

## Merge notes

The handshake is in `IO/Network/ProtocolLayer/OpenBF2Connect.h`, used by `NetClient.cpp` and `NetServer.cpp`. A retail peer ignores the extra bits. Merge conflicts in those three files with other network branches need a manual merge.
