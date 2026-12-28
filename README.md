You may pick and choose, copy wholesale, build upon, tear down, reorganize and do whatever you want with the feature/fix branches I provided here. If you do something cool, let me know, I'd love to see it, and my ego would love a small 'credits' mention in the fine print if anything I do turns into some small part of your project.

I share this for the love of the game, quite literally and the BF2 modding community as a whole

# OpenBF2

## This branch: weapon handling (eight features together)

`bf2ce-weapon-handling` merges eight weapon handling features: the **zoom spring guard** (a 1.1 zoom is allowed), **weapon sway**, **free aim**, **bipod deploy**, **recoil based deviation**, **exact fire rate**, **suppression** and the **PiP scope**. Each one still works alone on its own branch. Here they are merged and settled, so you can take one branch instead of eight. A missing partner never causes an error; the feature next to it just has no effect. A weapon with no tweak lines for a feature behaves as in retail. All of it is a chosen design, not recovered Battlefield 2 behaviour. Full guide: [docs/weapon-handling.md](docs/weapon-handling.md) (rules, values and checks) and [docs/weapon-handling-tutorial.md](docs/weapon-handling-tutorial.md) (how to use it).

**Better together**

| Combine | Better because | How |
|---|---|---|
| Deviation + Sway | the deviation cone becomes a visible sway of the weapon, and holding breath calms it | `openbf2.deviation.visible 1`; the weapon needs a sway component |
| Deviation + Free aim | the camera stays still while the weapon sways and kicks; bullets go where the weapon points | a preset (below) |
| Deviation + Bipod | the bipod's bonus shows as a calmer sway and a smaller kick | nothing to set |
| Free aim + Bipod | free aim pauses while the weapon is deployed, so it locks to the sill | `openbf2.renderer.freeAimBipod 0` (default) |
| Sway + Bipod | a deployed weapon sways less | `sway.deployedBipodScale` per weapon |
| Zoom guard + Sway / Free aim | scopes with a zoom factor close to the hip view (`1/N`) work with hold-breath zoom | `openbf2.zoom.safeSpring 1` (default) |
| Fire rate + Deviation | kick and spray arrive once per round on the exact schedule, so the felt recoil per second follows the weapon's real rate | set the rate in the weapon file or with `openbf2.sv.fireRate` |
| Suppression + Sway | under fire the sway grows (the deviation does not read suppression, so it counts once) | `openbf2.sway.suppression 1` (default), `openbf2.sway.suppressionScale` |
| Suppression + PiP | under fire the world around the lens darkens and blurs | `openbf2.renderer.pipScopeSuppression` |
| Free aim + PiP | the lens follows the weapon's aim | `openbf2.renderer.pipScopeFollowAim 1` |
| Sway + PiP | holding breath zooms the lens | `openbf2.renderer.pipScopeHoldBreathZoom` |
| Zoom guard + PiP | a `1/N` scope works with the lens | `openbf2.zoom.safeSpring 1` |
| Fire rate + Sway, Free aim, Bipod, PiP, Suppression | no coupling; fire rate changes the shot timing only | nothing to set |

**Presets** (type the same word on the client and on the server)

| Preset | What it does |
|---|---|
| `default` | everything off: the branch behaves like retail |
| `still` | camera still while zoomed, the weapon sways, recoil lifts the camera, bullets go where the sight points |
| `truefreeaim` | free aim as in Red Orchestra 2: hip box 11 x 8.2 degrees, camera share 0.741 |
| `dream` | like `still`, but the camera takes all the mouse, sway stays on the weapon hip and zoomed, no kick, sway capped at 2.5 degrees |

**How to use it**

- Client, in the game console: `openbf2.weapon.preset dream` (sets the deviation and the free aim values).
- Dedicated server: `rcon login <password>`, then `rcon exec openbf2.sv.weapon.preset dream`.
- A single value typed afterwards wins over the preset; a weapon's `.tweak` line wins over the preset too.
- Fire rate, suppression and PiP switches are not part of any preset.
- PiP name tags in the lens: `openbf2.renderer.pipScopeTags` 0 (default, off) or 1/2; 3 needs the SDF name tag code and does nothing without it.


## This branch: weapon sway

Based on kr4uzi's OpenBF2 fork. Adds an optional `DefaultSwayComp` weapon component: while zoomed, the local player's aim drifts in a pattern (figure eights, random and more), a hold-breath meter calms it, and the picture zooms a little while holding. It is added to the mouse look on the client, so the server, the protocol and bots are unchanged. A weapon without the component behaves as before. Live switches: `openbf2.sway.scale`, `openbf2.sway.mouseOverrides`, `openbf2.sway.suppression`, `openbf2.sway.suppressionScale`. Rules, tweak lines and test steps: [docs/weapon-sway.md](docs/weapon-sway.md).

**Added example file:** `docs/examples/weapon-sway/Weapons/Handheld/usrif_m4/usrif_m4.sway-example.tweak` is the sway block of one weapon. Retail does not have it; a mod copies the lines into a weapon's `.tweak` (server archive). Without such lines nothing sways.

**Better together:** each weapon handling branch works alone, and they are made to be merged. Sway + bipod: a deployed weapon sways less. Sway + suppression: under fire the sway grows. Sway + free aim: the weapon sways while the camera stays still. Sway + PiP scope: holding breath zooms the lens. Sway + recoil based deviation: the spread cone becomes a visible sway. See the table in the tutorial.

> **This branch: free aim from the hip.** Based on kr4uzi's fork. The mouse movement is split between
> the screen and the weapon, which moves inside a box or ellipse; at the edge the screen takes all of
> it. Zooming or sprinting brings the view to the weapon smoothly, and the hit indicator follows the
> weapon. A weapon has free aim when its tweak says so:
> `ObjectTemplate.createComponent FreeAimComp`, then `ObjectTemplate.freeAim.shape` (`box` or
> `ellipse`), `.yawLimit`, `.pitchLimit` (degrees), `.zoomTime`, `.sprintTime` (seconds) and
> `.cameraShare` (0 to 1, the screen's part of the movement). The defaults are the Red Orchestra 2
> hip values: 11 x 8.2 degrees and 0.741. The client turns free aim on with `openbf2.renderer.freeAim 1`;
> it is off by default.
> `openbf2.hud.freeAimCrosshair 1` shows a crosshair that follows the weapon.
> Free aim stays while zoomed (not through scopes), with the Red Orchestra 2 iron sight values;
> `openbf2.renderer.freeAimAds 0` turns that off. Zoomed, sway and recoil stay on the weapon
> and the view does not follow them; a deployed bipod turns free aim off. Zoomed recoil may climb past the box
> (`freeAim.adsRecoilLimit`). Every value is a `freeAim.*` tweak line. Further
> `openbf2.renderer.freeAim*` and `openbf2.hud.freeAim*` commands change the values live. The view is changed on the client only. This is a new feature, not recovered
> Battlefield 2 behaviour. A retail game skips the lines.
## Bipod deploy branch

This branch adds a bipod deploy feature for machine guns and sniper rifles. Press aim at a sill, ledge, wall or the ground and the weapon deploys: the view zooms and stays inside a yaw and pitch arc, and the weapon snaps to the edge. Where the bipod cannot stand, the gun itself rests on the support. In third person the soldier uses the stationary machine gun animation, with the feet on the ground and the hands on the gun. Prone, pushing past the arc plays the turn animation, and other players see it. Crouched, you can release the crouch key and duck into cover. Every part has a live switch for the server console (`openbf2.sv.bipod.*`) and the client console (`openbf2.bipod.*`), and per-weapon properties (`ObjectTemplate.bipod.*`).

- **[Bipod deploy: tutorial and every switch, property and variable](docs/bipod-deploy.md)**
- [Find a weapon's bipod foot from its model](tools/bipod-geometry/README.md) (`tools/bipod-geometry/bipodgeo.py`)
- **Example files were added so you can see what a bipod setup should look like:** [examples/bipod/](examples/bipod/README.md) (a weapon `.tweak` block and the server switches). They are documentation only.
## Recoil based deviation branch

This branch adds an optional way to show a weapon's accuracy instead of hiding it. Retail Battlefield 2 hides the deviation of a weapon in a random cone around the aim. With `openbf2.sv.deviation.visible 1` (server) and `openbf2.deviation.visible 1` (client), a weapon that has the `DefaultRecoilDeviationComp` component shows the bloom of each shot as a sideways kick of the aim, and the bullet leaves along the aim line. `toRecoilRatio` (0 to 1) sets how much of the cone becomes kick; the rest stays a hidden cone. A weapon can also follow a spray pattern: a fixed angle and a preferred side (`ObjectTemplate.recoilDeviation.sprayAngle`, `sprayPreferredSide`). One command, `openbf2.weapon.preset` / `openbf2.sv.weapon.preset`, sets a whole setup (`still`, `truefreeaim`, `dream` or `default`). With every switch at its default the game plays exactly as retail. Client and server both run the simulation, so both must hold the same values. This branch has not been built or played yet.

**Better together.** This feature works on its own. It gets better when it is combined with the other weapon handling branches (a better experience and more functionality): with the sway branch the cone also shows as a visible sway of the weapon; with free aim the camera stays still while the weapon sways and kicks; with the bipod branch the bipod's accuracy bonus shows as a calmer weapon. Without a partner there is no error, the part that needs the partner is simply off. The pairs and the commands are in the tutorial, section "Better together".

- **[Recoil based deviation: tutorial, every switch and property](docs/recoil-based-deviation-tutorial.md)**
- [Add the component to many weapon tweaks at once](tools/recoil-deviation/README.md) (`tools/recoil-deviation/add_deviation_comp.py`)
- **Example files were added by the author so you can see what a setup should look like:** [examples/recoil-based-deviation/](examples/recoil-based-deviation/README.md) (a weapon `.tweak` block with the component lines, and the server and client switches). They are documentation only, not retail game data.

---

OpenBF2 reconstructs the Battlefield 2 1.50 engine from the shipped Windows and Linux
binaries. The goal is a stable & secure dedicated server, modern client(that works on modern operating systems) and proper editor.
It should be indistinguishable from retail and provide all the features retail did.

This is an independent reconstruction in progress. Parts of the engine remain incomplete;
successful compilation or a diagnostic executable does not establish a playable game.

Windows packages ship the x64 client only, so they cannot join PunkBuster servers.
The plain `openbf2-windows.zip` also contains the x86 server and editor, but omits
64-bit `d3dx9_25.dll`, which the client needs to start. Use the Windows installer
to supply it, or provide the DLL separately. See [packages and setup](docs/ci-releases.md#release-assets).

## Change of approach (December 2026)

The reconstruction is changing its method.

Until now each original function was read from the shipped programs and rewritten as modern C++,
and its behaviour was then compared with the original by inspection. That produced source for
almost all of the server and bot code and most of the client, but confirming equal behaviour
this way is too slow for the tens of thousands of functions that remain.

From here on the aim is a matching reconstruction: source that the original toolchains compile
to the same bytes as the shipped programs.

- Linux dedicated server and bot library: GCC 3.3.6 (Ubuntu package 3.3.6-15ubuntu4) for nearly all
  files and GCC 4.2.4 (Ubuntu 8.04) for a few, 32-bit x86.
- Windows client, dedicated server and libraries: Microsoft Visual C++ .NET 2003 (compiler 13.10).

A function counts as done when its compiled bytes equal the original's. The comparison is
mechanical.

The current tree stays buildable, and releases keep coming from it until matched source replaces
it part by part. The workflow will be described in the development guide before contributions in
the new form are asked for. Fixes to the current tree remain welcome.

## Start here

- [Getting started](docs/getting-started.md): toolchains, build targets, and runtime setup.
- [Engine architecture](docs/architecture.md): image boundaries, source layout, and lifecycle.
- [Development guide](docs/development.md): recovery evidence, code conventions, and validation.
- [Documentation index](docs/README.md): public engineering guides and contribution workflow.
- [Reconstruction progress](docs/progress.md): generated function inventories and client review coverage.

## Zoom spring guard (experimental branch)

This branch keeps the zoomed first-person weapon spring in range. Retail weighs it with
`1 - (fov - aim) / (hip - aim)` and neither clamps the result nor tests for a zero divisor, so an
`addZoomFactor` next to the hip FOV (1.1) gives a huge weight or no zoomed spring at all. The guard treats an
aim factor within 0.05 rad of the hip FOV as "aimed, weight 1" and clamps every other weight to 0..2.
Retail-like data is unchanged. The client console switch `openbf2.zoom.safeSpring 0/1` turns the guard off or
on (default 1), and 0 gives the retail formula back. **The files under `examples/zoom-spring-guard/` and the
tutorial [docs/zoom-spring-guard.md](docs/zoom-spring-guard.md) were added by this branch to show how the data
should look; they are not retail data.** This branch has not been compiled yet.

**Better together.** The guard works alone, but it is meant to be combined with the other weapon-handling branches:
with the sway branch the hold-breath zoom steadies the view and adds a small zoom (BF2CE only, not in this tree), with the PiP
scope branch the lens uses the correct 1/N zoom, and with free aim and recoil deviation the aimed view, crosshair and
deviation follow the same zoom value. Those parts exist only in the combined BF2CE build.
## Realistic fire rates (branch `core/ce/feature/realistic-fire-rates`)

> The files under `docs/realistic-fire-rates/examples/` and the table `docs/realistic-fire-rates/real-life-fire-rates.md`
> were **ADDED by this branch only to show how weapon lines, console commands and real-life rates should look**. The game
> does not load them. The branch needs **no component file**; it adds one property line, `ObjectTemplate.fire.fireRateRoundsPerMinute`.

Retail completes a round after a whole number of ticks and keeps no remainder, so at the retail 30 Hz a weapon set to 650 rpm
fires 900 rpm. This branch keeps the remainder from round to round: the average rate equals the rpm in the weapon file at any
tick rate, and a rate above the ticks per minute fires more than one round on a tick. A weapon can have its own rate per fire
mode and can list one mode twice (two automatic rates, switched by list position). A server admin changes a rate while the game
runs, and OpenBF2 clients follow at once. A looped fire sound repeats at the length of one shot of the current rate. Start with
the [tutorial](docs/realistic-fire-rates-tutorial.md).

### Weapon file lines

| Line | Meaning |
| --- | --- |
| `ObjectTemplate.fire.roundsPerMinute <rpm>` | Rate of the whole weapon (retail line, now exact). |
| `ObjectTemplate.fire.addFireRate <0\|1\|2>` | Adds a fire mode to the list: 0 single, 1 burst, 2 automatic. List the same mode twice for two rates. |
| `ObjectTemplate.fire.fireRateRoundsPerMinute <rpm>` | **New.** Own rate of the entry added just before. Without it the entry uses `roundsPerMinute`. |

### Console commands

| Full command | Where | Meaning |
| --- | --- | --- |
| `openbf2.sv.fireRate <weapon> <rpm> [all\|single\|burst\|auto\|1..n]` | server | Change a rate now (1 to 6000 rpm). Clients built from this branch follow. |
| `openbf2.sv.fireRateReset <weapon\|all>` | server | Back to the rates in the weapon files. |
| `openbf2.fireRateInfo <weapon>` | client, server | Mode list, rate of each entry and live changes. |
| `openbf2.stats.fireRate 0/1` | client | 1 starts measuring your own shots. |
| `openbf2.fireRateStats` | client | Prints weapon, mode, entry, set rate and measured rate. |

Set the server commands as an admin, for example:

```
rcon login admin
rcon exec openbf2.sv.fireRate usrif_m16a2 800 burst
```

### Better together

Every weapon handling feature works alone. A missing partner means no effect, never an error.

| Combine | Better because | How |
| --- | --- | --- |
| Fire rate + Recoil based deviation | Kick and spray arrive per round on the exact schedule, so the recoil you feel per second follows the real rate of the weapon. | Merge both branches. Set the rpm in the weapon file or with `openbf2.sv.fireRate`. Untested together. |

Fire rate has no link to sway, free aim, bipod, scope picture-in-picture, zoom or suppression.

### Client and server files

The weapon `.tweak` files are server files: put a changed rate in the mod's server archive. The branch adds no client asset.
The branch adds a small OpenBF2 extension channel (event category 7) for the two fire-rate messages; a vanilla peer drops them
unread. Not built or run yet.

## Contributing

Make sure to name precisely which retail gap your PR fills. If this is an extension on top
of retail make sure to link the issue in which this was discussed.

Read [AGENTS.md](AGENTS.md) before changing the tree; it contains the repository's working
rules and validation requirements. Reconstructed code defaults to the observed engine behavior;
record uncertain boundaries and validate the image you changed. Keep concise contracts and
important quirks beside the code. Engineering guides live under [docs](docs/README.md).

Non-retail fixes, improvements and features are welcome only when a linked issue already
contains discussion of the proposed approach before implementation begins. This includes
editor-only work. AI may assist with these changes. Link the issue in the change description
or documentation, and in source comments where needed to explain an intentional departure.
Clearly distinguish the new behavior from recovered code.

Fixes of incorrect retail behavior are the exception. A client fix, or a server fix that stays
backwards compatible for retail clients, needs no separate issue: list it in
[docs/retail-fixes.md](docs/retail-fixes.md) in the same PR.

Agents working on recovered engine implementations must have IDA or Ghidra connected and
accessible with the relevant original Battlefield 2 1.50 binaries loaded. If the tool or
required evidence is missing, stop that recovery work rather than guess. Intentional changes
can follow the issue-discussed design, with original-binary verification where needed for
affected behavior and compatibility contracts.

Agents must not create or submit pull requests or reply to reviewer questions. The human
author must fully understand every submitted code change, its evidence and its validation.
The human submits the pull request, answers review questions and takes responsibility for
the contribution. See the [development guide](docs/development.md) for the full workflow.
