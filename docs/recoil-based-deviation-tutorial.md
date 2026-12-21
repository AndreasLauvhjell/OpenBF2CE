# Recoil based deviation

A mod feature of this branch. It is not part of retail Battlefield 2 1.50 and not a recovered behaviour: every part is `[CHOSEN, not recovered]`.
**Status: written but not built and not played yet.** Nothing here was tested in a running game.

> **Example files and comp lines were added by the author.** The folder [`examples/recoil-based-deviation/`](../examples/recoil-based-deviation/README.md)
> and the helper [`tools/recoil-deviation/`](../tools/recoil-deviation/README.md) were added to this repository only so you can see how a setup
> should look. They are not retail game data. Weapon values in them are chosen for the example. The `.example` ending keeps the engine from loading them.

## 1. The idea

Retail hides a weapon's deviation: every shot goes in a random direction inside a cone, and you cannot see why. This feature can show the same
deviation instead:

- The bloom that a shot adds (the "fire" part of the deviation) becomes a **sideways kick** of your aim.
- The bullet leaves along your aim line. Where the sight points, the bullet goes (except for the part `toRecoilRatio` keeps as a hidden cone).
- A weapon can follow a **spray pattern**: the sideways part of the recoil follows a fixed angle and side instead of a random left/right value.
- The steady part of the deviation (standing, moving, turning) is available to a **sway component** as a sway size, if you have one (section 6).

With `deviation.visible 0` (the default) nothing changes: the game plays as retail.

## 2. Presets

One command sets a whole setup. A single switch typed after it changes one value.

| Preset | visible | kickScale | kickSmooth | Meaning |
| --- | --- | --- | --- | --- |
| `default` | 0 | 1 | 0 | retail (all values back to default) |
| `still` | 1 | 1 | 0 | no random cone: bullets go where the weapon points; kick and spray as the weapon says |
| `truefreeaim` | 1 | 1 | 0 | same values as `still`; the name marks the setup with free aim (section 6) |
| `dream` | 1 | 0 | 0.1 | no random sideways kick; the side motion comes only from the weapon's spray pattern, spread over 0.1 s |

Commands: server `openbf2.sv.weapon.preset <name>`, client `openbf2.weapon.preset <name>`. `<name>` is `still`, `truefreeaim`, `dream` or `default`.
A preset writes every value of the table below, so it resets earlier changes.

## 3. Switches

Server (dedicated server, by `rcon exec` or a `.con` at start): `openbf2.sv.deviation.<name>`. Client (in-game console or a client `.con`): `openbf2.deviation.<name>`.
**Client and server both run the simulation and use no network channel in this branch. Both must hold the same values.** If they differ, your aim and the server's aim drift apart.

| Name | Default | Range | What it does |
| --- | --- | --- | --- |
| `visible` | 0 | 0 or 1 | Master switch. 0 = retail. Works for human soldiers holding a weapon that has the component. Bots keep the retail cone. |
| `toRecoilRatio` | 1 | 0.00 to 1.00 (hundredths) | Share of the cone that becomes kick. 1 = no hidden cone; 0 = the whole retail cone and no kick. |
| `kickScale` | 1 | 0 to 10 | Factor on the sideways kick of a shot. 0 = no random kick (the spray pattern still works). |
| `kickSmooth` | 0 | 0 to 0.5 s | A shot's kick is spread over this time (at 30 ticks per second). 0 = all in the next tick. |
| `sprayScale` | 1 | 0 to 10 | Factor on the weapon's spray pattern. |
| `swayScale`, `maxSway`, `holdRemovesAll` | 1, 0, 0 | 0 to 10, 0 to 30 degrees, 0 or 1 | Only for a sway component (section 6). They have no effect without one. |

## 4. Weapon properties

In the weapon's `.tweak`: `ObjectTemplate.createComponent DefaultRecoilDeviationComp` (one line), then optional properties. All defaults mean "as the engine default".

| Property | Default | Range | What it does |
| --- | --- | --- | --- |
| `recoilDeviation.kickPerFireDeviation` | 0.99 | degrees per unit | Size of the sideways kick per unit of fire deviation. |
| `recoilDeviation.sprayAngle` | 0 | 0 to 80 degrees | Spray pattern: the sideways recoil is `climb x tan(angle)`. 0 = off (retail random left/right). |
| `recoilDeviation.sprayPreferredSide` | 0 | -1 to 1 | Side of the spray: -1 always left, 1 always right, 0 random each shot, 0.6 mostly right. With only this set (angle 0) the retail sideways sample keeps its size and takes the side. |
| `recoilDeviation.swayPerDeviation`, `swayRampTime`, `scale`, `maxSway` | 0.81, 0.15, 1, 0 | | Only for a sway component (section 6). |

A weapon needs a `SoldierDeviationComp` (and a recoil with `hasRecoilForce 1`) to take part. Without them, or without the component line, it stays retail.
With both spray values 0 the spray pattern does nothing (retail exactly).

## 5. Step by step: turn it on

1. **Add the component to the weapons.** Either copy the three marked lines of [`rifle.tweak.example`](../examples/recoil-based-deviation/rifle.tweak.example)
   into a weapon's `.tweak`, or run the helper on a whole mod: `python tools/recoil-deviation/add_deviation_comp.py "<mod folder>"` (lists only), then again with `--apply`.
2. **Which archive.** A weapon `.tweak` is a text file, so it goes into a **server** archive (for example `openbf2_weapons_server.zip` mounted before the retail archives).
   The client mounts the server archives too and uses them. Do not copy the same file into a client zip.
3. **Set the switches on both sides.** Server: `rcon login <password>`, then `rcon exec openbf2.sv.weapon.preset still`. Client console: `openbf2.weapon.preset still`.
   (Or put the lines of [`deviation-server-switches.con.example`](../examples/recoil-based-deviation/deviation-server-switches.con.example) and
   [`deviation-client-switches.con.example`](../examples/recoil-based-deviation/deviation-client-switches.con.example) into your start files.)
4. **Try it.** Fire a weapon that has the component: the aim kicks sideways, the bullets go where the sight points. For a spray pattern set
   `recoilDeviation.sprayAngle 25` and `recoilDeviation.sprayPreferredSide 0.6` on that weapon.
5. **Go back.** `openbf2.sv.weapon.preset default` and `openbf2.weapon.preset default` restore retail behaviour.

## 6. Better together

This feature works alone. It becomes a better experience, with more functionality, when you combine it with the other weapon handling branches.
Each pair below is optional. **If a partner is missing, nothing breaks: the part that needs it is off.**
Design and merge recipe: see the author's `combination-design.md` (weapon handling group notes).

| Combine with | You get | How |
| --- | --- | --- |
| **Sway branch** | The steady deviation shows as a visible sway of the weapon (with hold-breath calm), and the cone as kick. | Merge both branches; `openbf2(.sv).deviation.visible 1`. The sway component asks `findVisibleDeviationComp(weapon)` for the amplitude (`getSwayAmplitude`, `getHoldFloor`, `getSwayRampTime`, `getHoldRemovesAll`). **This branch alone has no sway: the weapon only kicks.** |
| **Free aim branch** | The camera stays still while the weapon kicks; the bullet goes where the weapon points. | Presets `still`, `truefreeaim`, `dream` (client `openbf2.weapon.preset`). |
| **Bipod branch** | The bipod's deviation and recoil bonus shows as a calmer weapon and a smaller kick. | Nothing to set: the bipod modifier is part of the deviation. |
| **PiP scope branch** | The scope lens follows the weapon through the kick. | Nothing to set. |

Each other branch also says this in its own README.

## 7. Known limits

- **Not built, not played.** Written without a build; the first build may need small fixes.
- No sway on this branch alone (section 6).
- No network channel: the values are not sent from the server. Set the same values on both sides.
- `kickSmooth` assumes 30 ticks per second.
- Only human soldiers with a weapon that has the component and a `SoldierDeviationComp` take part. Bots, vehicles and weapons without the component stay retail.
- The client preset `dream` of the free aim branch (camera takes all mouse input, no recoil on the weapon) belongs to that branch; here `dream` only sets the deviation values.
- The retail "first shot kick" difference of other branches is not part of this branch.

## 8. Retail compatibility

With `deviation.visible 0`, or on a weapon without the component, the code paths give retail results. The spray pattern draws one extra random number only while the feature is active.
Since client and server must hold the same values, a retail client on a server that has this feature on will not match the server's aim. Use it on your own server with your own clients.
