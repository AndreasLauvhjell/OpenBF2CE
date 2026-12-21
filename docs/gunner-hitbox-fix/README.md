# Gunner hitbox fix

This guide covers the `delta/ce/fix/gunner-hitbox-fix` branch. The branch is based on
[kr4uzi's fork](https://github.com/Kr4uzi/OpenBF2) of OpenBF2, commit `f8cd6928e`.

## What it fixes

In retail, some vehicle gunners cannot be hit. Bullets pass straight through their head and body,
and the server never even tests them. Two shipped seats have the bug:

- the DPV .50 cal (`JEEP_FAAV_rear_passenger`);
- the Nanjing gunner (`JEP_nanjing_cupolabase`).

The cause is general: every seat whose seat object has no collision part of its own is affected.
The fix is general as well. No vehicle or seat name is in the code, so modded vehicles with such
seats are fixed too.

## What the branch adds

| Setting | Default | What it does |
| --- | --- | --- |
| `openbf2.sv.gunner.seatchainfix` | `1` | 1 = the fix is on. 0 = retail behaviour, for comparison. |
| `openbf2.sv.gunner.spawnprotection` | `1` | 1 = retail spawn protection (1 s) also for a soldier who spawns into a vehicle seat. 0 = no spawn protection for soldiers in a seat. Soldiers on foot and vehicles keep it. |

- Both are server settings. You can change them live with rcon, or put them in a `.con` file that
  the server runs at start.
- A change to `seatchainfix` applies from the next time a soldier sits down in a seat.
- The server decides hits and damage, so unmodified retail clients see the fix without any change.

## Files

- Code:
  - `Code/BF2/Game/Objects/Game/PlayerControlObject.cpp` (`markSeatChainDirty`);
  - `Code/BF2/Game/Objects/GameLogicComp/ArmorGLComp.cpp` (`isInvunerable`);
  - `Code/BF2/Game/GameServer/GunnerSeatChainFix.h`;
  - `Code/BF2/Game/GameServer/GunnerSpawnProtection.h`;
  - `Code/BF2/Game/Main/OpenBF2Console.cpp` (the two console settings).
- Retail fix entry: [docs/retail-fixes.md](../retail-fixes.md), section "A soldier in a seat without
  its own collision part can be hit", with the binary evidence.
- Step by step guide and test: [TUTORIAL.md](TUTORIAL.md).
- **Example file added by this branch:** [examples/serversettings-gunner.con](examples/serversettings-gunner.con).
  It is not retail data and is not needed for the fix to work, because both settings default to 1.
  It only shows what the lines look like in a server settings file.

No game data, `.con`/`.tweak` changes or COMP files are needed. The branch adds no logs.
