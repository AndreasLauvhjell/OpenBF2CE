# Tutorial: multithreading switches

bf2cebase spreads work over several threads. Nothing is sent over the network for it, so it works with every
client and server. Each part is a live switch `openbf2.mt.<name>`. A value of 0 is the old single-thread path.
A change takes effect at the next frame; the code reads a switch once per frame.

## Defaults

**Client** (render thread on):

- `packet 1`: the frame is drawn from a frame packet.
- `render 6`: the draw runs on its own thread, overlapped with the next tick.
- `workers -1`: automatic job workers (see below).
- Most smaller switches (`ringObjects`, `ringUpdate`, `cullJobs`, `passJobs`, `interpJobs`, `animJobs`,
  `objectJobs`, `tailJobs`, `shadowList`, `listJob`, `hudJob`, `directParams`, `fenceLimit` and about 50 more) are 1.
- Off by default: `phaseEarly`, `listAhead` (no gain measured), `targetTicks`.

**Server** (`workers` stays 0, so jobs run serially unless you change it):

- `aiThread 1`: the AI of the next tick runs on its own thread while this tick's packets are sent.
- `maskJobs`, `terrainPrefill`, `lazyScope`, `masksBeside`, `groupMasksAside`, `tickAlign` are 1.
- `abilityTicks`, `spawnGroupTicks`, `triggerTicks` are 1: these run at the retail rate of 30 per second
  even when the server ticks faster.

The authoritative list with one line per switch is the comment block in `Code/BF2/Core/Mt/MtSwitches.h`.

## How to change a switch

- In the console: `openbf2.mt.render 0` (one switch, one integer).
- At start: environment variable `BF2_MT`, comma separated, for example `BF2_MT=workers=2,render=0`.
  `BF2_MT` overrides the default for that switch.
- `render 0` and `packet 0` give the old single-thread draw. Use them to see whether a problem comes from threading.

## Core count behaviour (Windows only)

Read from code and tested on one 12-core AMD (7900X, 2026-12-19/20). Not tested on Intel hybrid or X3D CPUs.

| Switch | Rule |
| --- | --- |
| `workers -1` (automatic) | physical cores minus 2, at most 3, none below 4 cores. SMT siblings count once. Capped by the allowed logical processors minus 2. |
| `fewCores 1` | With 1 physical core the spare thread (lists, HUD, extract, tail overlap, shadow list) is off. |
| `domain 1` | Asks Windows (CPU Sets) to keep the threads on one group of cores with a shared L3 cache. The client takes the group with the largest cache, the server another one. Only when no CPU affinity was set at start, there are at least 2 L3 groups and at least 4 cores in the group. |
| Render thread, rings, packet, HUD job | Do not adapt to the CPU. On or off by switch. |

A hard affinity in a start file (`/affinity` or setting `ProcessorAffinity`) makes `domain` stand down. This
breaks nothing. Linux: none of this adapts.

Measured on the 7900X, 2026-12-19, x86 builds, frames per second with threads on and off:

| Cores for the client | on | off |
| --- | --- | --- |
| 1 | 242 | 230 |
| 2 | 398 | 257 |
| 4 | 719 | 278 |
| 6 | 818 | 283 |

One run per cell. Your numbers will differ. No core count was slower with threads on.

## If something goes wrong

1. Set `openbf2.mt.render 0` and `openbf2.mt.packet 0`. If the problem goes away, it is in the draw threading.
2. Set `openbf2.mt.workers 0`. Jobs then run serially.
3. Report the switch values and the CPU model.

## Unverified

- The x64 client and server: all measurements above come from x86 builds.
- Intel P/E cores, single-CCD AMD, X3D and SMT off follow the same code path but were not measured.
