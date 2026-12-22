# Bullet fly-by improvements

Retail Battlefield 2 plays the whispering "bullet fly-by" sound when the path of a bullet enters a 2 m
sphere around your soldier. This branch makes that sphere a setting and removes one double sound.
Tutorial: [bullet-flyby-improvements-tutorial.md](bullet-flyby-improvements-tutorial.md).

> **Status.** This branch is rebased onto kr4uzi's `f8cd6928e` and has **not been compiled or run**.
> The code was tested in game on a BF2CE-based test build (see "Verified"). The tracer fix was rewritten
> for this base and is not tested at all.

## What it does

| Setting | Where | Default | Effect |
|---|---|---|---|
| `openbf2.sv.flyBy.radius <metres>` | Server | `2` | Radius of the fly-by sphere. Whole metres, `0` = no fly-by sound, at most `100`. |
| `openbf2.flyBy.fromHead <0\|1>` | Client | `0` | `0` centres the sphere on the soldier origin, `1` on the soldier camera. |

- **The radius belongs to the server.** The server sends it to every OpenBF2 client over the OpenBF2
  extension channel (event category 7, message 11, capability bit 11) right after the handshake and on every
  change. A client forgets the value when it leaves the server.
- **Retail is unchanged.** With the defaults (radius 2, `fromHead 0`) the sphere is the retail sphere. A retail
  client ignores the message. An OpenBF2 client on a retail server has no radius message and keeps 2 m.
- **Sound only.** The settings decide which bullets you *hear* for your own first-person soldier. Hit tests
  and damage keep their retail inputs.
- **Where the centre is.** The retail centre is the soldier origin, about 1 m above the ground (assumed from the
  measurements below), **not** the feet. With `fromHead 1` the centre is the camera. Measured relative to the
  origin: +0.5 m standing, -0.1 m crouched, -0.6 m prone.
- **One sound per bullet.** A tracer is a second projectile that flies the same tick segment as its round, so
  retail asks for the sound twice. A segment that already started a fly-by sound for the local soldier (within
  5 cm, the last 16 segments) starts none again. See
  [retail-fixes.md](retail-fixes.md#a-tracer-plays-no-second-fly-by-sound).

## Verified

On a BF2CE-based test build (not this base), by log and by ear, 2026-12-08:

- Radius 2: the farthest fly-by was 1.97 m from the centre. Radius 5: up to 4.99 m.
- `fromHead 1` moved the centre to the camera (+0.5 / -0.1 / -0.6 m from the origin).
- A server restart or reconnect went 5 -> 2 -> 5 as expected.
- No bullet started two sounds (`soundTwice=0` over 59 648 checks). That build marked tracers directly; the
  same-segment test used here is new and untested.

## Limits

- The engine's coarse collision search decides which bullets are offered to a soldier. It may cut a very large
  radius short. Radii above 5 are **not tested**.
- A tracer that drifts more than 5 cm from its round still plays its own sound.
- Materials without a fly-by sound cell stay silent whatever the radius (see the tutorial).
- Not implemented: a different sound for supersonic and subsonic bullets. It is only an idea.

## Files

`Code/BF2/Physics/FlyBySettings.h` (settings), `Code/BF2/Physics/SoldierResponse.cpp` (`clientFlyBy`,
`repeatsRecentFlyBy`), `Code/BF2/Game/Main/OpenBF2FlyByConsole.cpp` (console), and a minimal extension channel in
`Code/BF2/Game/Common/OpenBF2Channel.*` (handshake and message 11), wired in `GameClient.cpp` and
`GameServer.cpp`. Other OpenBF2 branches carry their own copy of the channel; merging two of them means merging
the message lists by hand.
