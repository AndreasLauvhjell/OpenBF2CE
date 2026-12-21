# Gunner hitbox fix: tutorial

**The file `examples/serversettings-gunner.con` was added by this branch.** It is an example file,
not retail data, so that you can see what the settings lines should look like. The fix does not need
it, because both settings default to 1.

This tutorial covers the `delta/ce/fix/gunner-hitbox-fix` branch, based on kr4uzi's fork at commit
`f8cd6928e`. Two labels are used below:

- **recovered** means read from the original binaries;
- **chosen** means a decision of this branch, marked `[CHOSEN, not recovered]` in the source.

## 1. Why some gunners cannot be hit in retail (recovered)

1. **How the server tests bullets.** When a bullet passes a vehicle, the server does not test every
   object in the world. It walks the vehicle's own collision chain: the "next-to-check" list hanging
   from the vehicle's root object. A soldier in a seat can only be hit when he is on that list.
2. **When the list is rebuilt.** The list is rebuilt only after it has been marked dirty.
3. **What happens when a soldier sits down.** The seat attaches him with `Object::addChild` on the
   seat object. `addChild` marks the list dirty through that parent only, and only when the parent
   has response physics, that is, its own collision part. Evidence:
   - Linux `bf2` ia32: `0x0830AA75`, which calls `0x08307870`;
   - `bf2_w32ded.exe`: `0x006DD3AC`, inlined.
4. **Which seats fail.** A seat object whose geometry part has no collision part has no response
   physics. The list is never marked dirty, and the soldier never joins it. Shipped examples, both
   `geometryPart 2` with no collision part 2:
   - DPV .50 cal: `JEEP_FAAV_rear_passenger`;
   - Nanjing gunner: `JEP_nanjing_cupolabase`.
5. **Why it looks random.** The bug lasts until something else marks the list dirty, for example any
   soldier leaving a seat. So switching seats (F1 and back) often "fixes" it for a while.

## 2. What the branch changes (chosen)

- **`markSeatChainDirty`** in `PlayerControlObject.cpp` runs right after a seat attaches its
  occupant.
  - If the seat object has no response physics, it marks the vehicle root's list dirty, and the next
    bullet test rebuilds the list with the soldier on it.
  - If the seat object has response physics, nothing changes, because retail already handles it.
- **Every vehicle is covered.** The check is the same for every seat in every vehicle. There is no
  list of vehicles or seats, so modded vehicles are covered too.
- **Retail clients are unaffected.** Hits and damage are decided by the server.
- **The fix is documented** in [docs/retail-fixes.md](../retail-fixes.md), section "A soldier in a
  seat without its own collision part can be hit".

## 3. The two server settings (chosen)

### `openbf2.sv.gunner.seatchainfix` (default 1)

- 1: the fix is on.
- 0: retail behaviour, for a side-by-side comparison.

A change applies from the next time a soldier sits down. A gunner who is already seated keeps the
state he got when he sat down, until he or someone else changes seat.

### `openbf2.sv.gunner.spawnprotection` (default 1)

Retail protects a freshly spawned soldier for `armor-invunerable-time` (1 s). That protection also
applies when he spawns straight into a vehicle seat, so a gunner can take confirmed head shots
without damage during his first second.

- 1: retail protection for seated soldiers.
- 0: no spawn protection for soldiers in a vehicle seat.

Soldiers on foot and vehicles keep the retail protection in both cases.

## 4. Changing the settings live

Open the console on a client that is connected to the server and log in as admin:

```
rcon login admin
```

Read the current values:

```
rcon exec openbf2.sv.gunner.seatchainfix
rcon exec openbf2.sv.gunner.spawnprotection
```

Turn the fix off (retail) and back on:

```
rcon exec openbf2.sv.gunner.seatchainfix 0
rcon exec openbf2.sv.gunner.seatchainfix 1
```

Turn spawn protection for seated soldiers off and back on:

```
rcon exec openbf2.sv.gunner.spawnprotection 0
rcon exec openbf2.sv.gunner.spawnprotection 1
```

Replace `admin` with your own rcon password if it differs.

## 5. Setting them at server start

1. Add the lines to the `serversettings.con` your server runs at start, by default
   `mods/<your mod>/settings/serversettings.con` (or the file given with `+config`), or to another `.con` file the server runs at start.
2. The example file shows the lines with comments:
   [examples/serversettings-gunner.con](examples/serversettings-gunner.con). **It was added by this
   branch as an example.**

Its contents:

```
openbf2.sv.gunner.seatchainfix 1
openbf2.sv.gunner.spawnprotection 1
```

## 6. How to check that it works

You need two players, A and B, on different teams.

1. **Fix on.** Player A walks to an empty DPV and enters the .50 cal seat directly (F2). Player B
   stands 3-5 m away and fires 5 single shots at A's head. A takes damage and dies.
2. **Fix off.** A gets out. In B's console:
   `rcon login admin`, then `rcon exec openbf2.sv.gunner.seatchainfix 0`. A enters the .50 cal seat
   directly again. B fires 5 head shots from 3 m: no hit, no damage, and the bullets pass through.
3. **Fix back on.** A gets out. In B's console: `rcon exec openbf2.sv.gunner.seatchainfix 1`. A
   enters the seat again, and the first head shot kills.
4. **Spawn protection.** In B's console: `rcon exec openbf2.sv.gunner.spawnprotection 0`. A spawns
   straight into a vehicle seat, and B shoots at once: the hits deal damage in the first second. With
   `rcon exec openbf2.sv.gunner.spawnprotection 1`, hits in that first second deal no damage.

The Nanjing gunner seat behaves like the DPV .50 cal seat. A tank cupola (for example the M1A2) has its
own collision part, so it was never affected, and it behaves the same with either setting.
