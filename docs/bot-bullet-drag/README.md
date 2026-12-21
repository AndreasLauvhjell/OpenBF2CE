# Bot bullet drag (`delta/ce/fix/bot-bullet-velocity`)

> **The files under `examples/` were added by this branch.** They are example and companion files so
> that you can see what the data should look like. They are not part of retail data and not part of
> the engine. See [examples/README.md](examples/README.md).

This branch is based on [kr4uzi's fork](https://github.com/Kr4uzi/OpenBF2) of OpenBF2 (commit `f8cd6928e`).
It is part of a personal mod: there is no upstream issue and no pull request for it.

In retail, a bot stops firing a weapon when its projectile has drag and flies faster than 200 m/s. The
AI aimer then lets drag grow with the square of the speed, while the engine slows a bullet in proportion
to its speed. A 1000 m/s bullet with `ObjectTemplate.drag 1` therefore looks unreachable beyond about
17 m, and the bot gives up. This branch makes `WeaponInfo::getDrag` answer 0 for weapons with an exit
velocity above 200 m/s, so those bots aim without drag. They still compensate gravity and lead their
target. Slower weapons (C4, bombs, missiles) keep the retail value. The branch also stops
`Aimer::getPredictedImpactPosition` from looping forever when the time step is zero, negative or NaN.
Only the AI module changes: `AIDLL_w32ded.dll` for the dedicated server, and `AIDLL.dll` for a bot game
hosted by a client. There is no console switch and no log; the change is always on.

## Short guide

1. Build the AI module from this branch (see [building](../building.md)) and run the server with it.
2. Give the bullet of a fast weapon `ObjectTemplate.drag 1` (or any value). See the
   [tutorial](TUTORIAL.md), and mind its section on **shared AI weapon templates**: the drag the AI
   sees is the drag of the first firearm measured in that template, so every firearm that shares a
   template needs the line.
3. Play with bots. A bot with that weapon must fire at targets 50 m and more away.

## Status

Not built and not game-tested on this base (the same change was built and run on an older base).
The Aimer is unchanged from the retail binaries apart from the two points above. Not changed: the
Linux AI module has the same functions (checked earlier in the ELF); no Linux build was made here.

## Files

- `Code/BF2/AI/AIDLL/AI/AIKnowledge/WeaponInfo.cpp`, `Code/BF2/AI/AIDLL/AI/AIBotActionPlan/Aimer.cpp`:
  the change, marked `[CHOSEN, not recovered]`.
- `docs/bot-bullet-drag/`: this file, the tutorial and the added examples.
