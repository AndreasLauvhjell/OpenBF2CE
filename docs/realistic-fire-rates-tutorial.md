# Realistic fire rates: tutorial

> Three groups of files were **ADDED by this branch only to show how things should look**. The game does not load them.
> Copy lines from them into your own mod.
>
> - `docs/realistic-fire-rates/examples/Weapons/Handheld/example_rifle.tweak.example`: the fire lines of a weapon.
> - `docs/realistic-fire-rates/examples/rcon-commands.example.txt` and `client-console.example.txt`: the console commands.
> - `docs/realistic-fire-rates/real-life-fire-rates.md`: a table of real-life rates for the vanilla weapons.
>
> The branch needs **no component file** (no `.tweak` component, no `.con` file of its own). It adds one new property
> line for weapon files, `ObjectTemplate.fire.fireRateRoundsPerMinute`, and four console commands.

This tutorial belongs to the branch `core/ce/feature/realistic-fire-rates`. The README has the short command list.

## 1. What the branch does

Retail completes a round after a whole number of ticks and keeps no remainder. At the retail 30 Hz a weapon set to
650 rpm fires 900 rpm, and 451 to 600 rpm all fire 600. This branch keeps the remainder from round to round, so the
**average rate equals the rpm in the weapon file** at any tick rate. A rate above the ticks per minute fires more than
one round on a tick. In addition:

- A weapon can have its **own rate per fire mode** (a burst faster than the single shots).
- A weapon can list **one mode twice** (two automatic rates, a fast one and a slow one). The fire mode key then
  steps through the list by position.
- A server admin can **change a rate while the game runs**, and OpenBF2 clients follow at once.
- A looped fire sound repeats at the length of one shot of the current rate, so the sound keeps up.

Rounds still land on whole ticks, so two neighbouring intervals can differ by one tick (720 rpm at 30 Hz is 2 and 3
ticks). The spacing inside one tick is not coded.

## 2. Install

1. Use a client and a server built from this branch. The schedule runs on both sides.
2. The weapon data is yours. This branch ships no weapon files. Change `ObjectTemplate.fire.roundsPerMinute` in the
   weapon's `.tweak` file inside your mod's server archive (see section 3). The table
   `docs/realistic-fire-rates/real-life-fire-rates.md` lists a real-life rate for every vanilla weapon.
3. A retail client on a server from this branch is not tested. Use matching builds.

## 3. Set a rate in a weapon file

Open the weapon's `.tweak` file (for example `usrif_m16a2`). The fire block looks like this:

```
ObjectTemplate.createComponent SingleFireComp
ObjectTemplate.fire.roundsPerMinute 800
ObjectTemplate.fire.addFireRate 1
ObjectTemplate.fire.addFireRate 0
```

1. `roundsPerMinute` is the rate of the whole weapon.
2. Each `addFireRate` line adds a mode to the list, in switch order. The first one is the starting mode.
   Mode values: `0` single, `1` burst, `2` automatic.
3. **New:** put `ObjectTemplate.fire.fireRateRoundsPerMinute <rpm>` directly after an `addFireRate` line to give that
   entry its own rate. An entry without it uses `roundsPerMinute`.
4. **Two automatic rates:** list the mode twice, each with its own rate:

```
ObjectTemplate.fire.roundsPerMinute 600
ObjectTemplate.fire.addFireRate 2
ObjectTemplate.fire.fireRateRoundsPerMinute 800
ObjectTemplate.fire.addFireRate 2
ObjectTemplate.fire.fireRateRoundsPerMinute 450
```

   The weapon starts at 800 rpm. The fire mode key switches to 450 and back.
5. Weapon files are server files. Put the changed `.tweak` in the **server** archive of the mod
   (for example `openbf2_weapons_server.zip`), not in a client archive. The client mounts the server archives too, and they
   win. A player who joins a server needs the same mod files as the server, or the rates differ on his side. The admin can
   also set a rate live (section 4); an OpenBF2 client follows that without any file.

## 4. Change a rate while the game runs

Type these in the server console, or send them with rcon (`rcon login admin` first, then `rcon exec <command>`).
A map must be loaded.

| Command | Meaning |
| --- | --- |
| `openbf2.sv.fireRate <weapon> <rpm> [all\|single\|burst\|auto\|1..n]` | Change the rate now. The target defaults to `all`. A number is a list position. The rate is 1 to 6000. |
| `openbf2.sv.fireRateReset <weapon\|all>` | Go back to the rates in the weapon files. |
| `openbf2.fireRateInfo <weapon>` | Print the mode list, the rate of each entry and the live changes (server or client). |

Example: `openbf2.sv.fireRate usrif_m16a2 800 burst`. The weapon is the template name in lower case. The change reaches
every OpenBF2 client on the server, including clients that join later, and survives a map change.

## 5. Check the rate you get

1. In the client console type `openbf2.stats.fireRate 1`.
2. Fire the weapon for a few seconds.
3. Type `openbf2.fireRateStats`. It prints the weapon, the mode, the list entry, the rate that is set and where it
   comes from, and the rate measured from your shots (now, and the last burst of three or more rounds).
4. Ask again after more shots. `openbf2.stats.fireRate 0` stops measuring.

A pistol or shotgun at 600 rpm measures about 565 to 570 rpm in the log. That is the time between your trigger
presses, not a cyclic rate: the trigger arrives one or two ticks after the weapon is ready. Held automatic fire
measures the set rate.

## 6. Better together

Every feature of the weapon group works **alone**. A missing partner means no effect, never an error.

| Combine | Better because | How |
| --- | --- | --- |
| Fire rate + Recoil based deviation | Kick and spray arrive per round on the exact schedule, so the recoil you feel per second follows the real rate of the weapon. Damage and recoil per shot do not change. | Merge both branches. Set the rpm in the weapon file or with `openbf2.sv.fireRate`. Untested together. |

Fire rate has no link to sway, free aim, bipod, scope picture-in-picture, zoom or suppression. It changes only the
timing of the shots.

A feature that reads the rate must ask the fire component: `FireComp::currentRoundsPerMinute()` is the rate now and
`getFireRateIndex()` is the list entry, reached from a weapon with `GenericFireArm::getFireComp()`. Do not read the
template rpm and do not cache the rate: a mode switch or `openbf2.sv.fireRate` changes it. A per-shot effect must
run once per round, not once per tick: above 1800 rpm at 30 Hz (3600 at 60 Hz, 7200 at 120 Hz) a tick holds more
than one round.

## 7. Client and server files

The weapon `.tweak` files are server files. Do not put one asset in both a client and a server archive. This branch
adds no client asset.

## 8. What is not here

- There is no on-screen overlay. `openbf2.fireRateStats` prints the numbers in the console instead.
- There is no live switch to turn the exact schedule, the several-rounds-per-tick loop or the sound loop off.
- The spacing of rounds inside one tick is not coded: the rounds of one tick start at the same place.
- The server logic follows the retail image for the fire block. The branch changes the timing only for weapons whose
  rate does not divide the ticks per minute, or that list a mode twice or give an entry its own rate. [CHOSEN, not
  recovered]
