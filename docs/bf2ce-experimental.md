# BF2CE experimental (`all/bf2ce-experimental`)

> **BUILT (x86 server + client compile and link, 2026-12-22). NOT PLAY-TESTED.** This branch was assembled by merging and cherry-picking. Nobody has played it in this form; the code was built from this tree plus documentation.
> Expect compile errors, merge mistakes and features that do not work. Every statement below comes from reading code and
> notes; a statement marked **(unverified)** was never checked in a game. Use the branch to read, pick code from, or test and fix.

## What this branch is

`all/bf2ce-experimental` = `all/bf2ce-core` (the BF2CE base plus the features of the core branch) + the **experimental
features** below. The experimental features come from one long test build that was used for personal play testing.
Most of them are small, switchable changes. The ones that change how a weapon, a body or a camera feels have many tuning values,
and the defaults are personal choices: change them.

Rules that hold for the whole branch:

- Every feature has a live console switch. `0` (or "off") gives the older behaviour wherever the feature changes it.
- `[CHOSEN, not recovered]` in code means the behaviour is a design decision of this project, not a recovered retail one.
- The branch does not try to stay compatible with retail. Where a feature needs both ends to know it, client and server both need this build.
- No game file of Battlefield 2 is in the repository. You need your own copy of BF2 1.50.

## What is not included

These exist in other branches or older builds, and are **not** in this branch:

- **Modern menu** (`menu-rmlgui-rewrite`, about 400 files): the menu stays the retail one.
- **`bf2ce-weapon-handling`** (the master version of the weapon handling code): this branch keeps its own weapon code (sway,
  free aim, bipod, recoil deviation, fire rate). The two versions overlap in about 50 files, so they are alternatives, not additions.
- **Maximizing / max players beyond the core limit, real water**: the changes overlap a lot with the base and were left out.
- **Own soldier shadow** (the old version in the 003 test build): replaced by the shadow branch `fcdb26047`
  (`experimental/ce/feature/dynamic-shadow-improvements`). See [dynamic shadows](dynamic-shadows.md).
- Logging builds of the performance work (`004*`) and all test bats: they are local files, not in the repository.

## Test logging (global switch)

Many features write test logs (lines starting with `[TEMP ...]`). The code for them stays in the branch, but **all logs are off by default**.

| What | How |
| --- | --- |
| Turn every test log on at start | Set the environment variable `BF2_LOG_ALL=1` before you start the client or server. |
| Turn the logs on or off while running | Client: `openbf2.debug.log 1` (or `0`). Server: `rcon openbf2.sv.debug.log 1`. |
| Pick one feature log | The feature also needs its own variable, for example `BF2_LOG_NAMETAGSDF=<file>`. A per-feature variable only works when the global switch is on. |
| Performance logs | `openbf2.debug.perfLog` and `openbf2.debug.perfData` (client), `openbf2.sv.debug.perfData` (server) follow the global switch; `BF2_PERF003=0` and `BF2_PERFDATA003=0` switch them off even when the global switch is on. |
| Memory log | `[MEMLOG]` lines follow the global switch; `BF2_MEMLOG=0` switches them off. |

A few diagnostic variables that you set by hand (`BF2_AUDIO_TRACE`, `BF2_PLAY_TRACE`, `BF2_INPUT_SCRIPT`, `BF2_HOST_TRACE` and similar) are
opt-in on their own and do not run unless you set them. **(unverified)**: not every one of the roughly 65 files that read a `BF2_*`
variable was checked against the global switch; the audit list is `git grep -n "getenv(\"BF2_"`.

## How to build

See [building.md](building.md). The client and the server are separate builds (they can run at the same time):

- Presets and folders: `out/build/x86/client`, `out/build/x86/server`, `out/build/x64/client`, `out/build/x64/server`.
- The x86 client is the one the features were written for. The x64 build exists for the kill feed texture handles and similar fixes; **(unverified)** here.
- After a build, copy the new files into your own mod folder and run with `+modPath mods/<yourmod>`.

## Feature list

Per feature: what it does, the main switches, and where to read more. The full list of every command with its value type is in
[the console reference](bf2ce/experimental-console-reference.md). A step by step guide is in the [tutorial](bf2ce/tutorial-experimental.md).

### Weapons and aiming

- **Weapon sway** (`openbf2.sway.*`, `openbf2.sv.deviation.*`): the weapon sways in the view instead of the camera; the sway has its own scale,
  hold-breath behaviour and mouse overrides. Presets: `openbf2.weapon.preset` (client) and `openbf2.sv.weapon.preset` (server).
- **Recoil-based visible deviation** (`openbf2.sv.deviation.visible`, `...maxSway`, `...swayScale`, `...holdRemovesAll`): the deviation of a shot is the
  sum of the recoil you can see. First-frame kick (`openbf2.sv.recoil.firstFrameKickRestored`, 0 = no kick on any shot).
- **Free aim** (`openbf2.renderer.freeAim*`): the weapon moves inside a box before the view follows. Separate values for aiming down sights.
- **Bipod** (`openbf2.renderer.bipod*`, server switches in `docs/bf2ce/content/bipod/`): deploy on cover with the legs, snap to the sill, hold and toggle crouch,
  the prone leg crawl is shown to other players, the third-person arms reach for the fitted gun. Experimental and lock are **on by default** in this
  branch. Example weapon block and server switches: [docs/bf2ce/content/bipod/README.md](bf2ce/content/bipod/README.md); the bipod geometry tool: [tools/bipod-geometry/README.md](../tools/bipod-geometry/README.md).
- **Fire rate** (`openbf2.sv.weapon.*`, fire rate commands): the rounds-per-minute value is read exactly from the weapon data; live commands set and show the mode **(unverified)**.
- **Suppression** (`openbf2.suppression.*`, `openbf2.sv.suppression.fillScale`): blur, tunnel view and sound when bullets pass close ([suppression.md](suppression.md)).
- **Ricochets** (`openbf2.sv.ricochet.*`): speed loss, extra drag and chance per surface material.
- **Fly-by** (`openbf2.sv.flyBy.radius`, `openbf2.flyBy.fromHead`): radius of the passing-bullet sound; a tracer never plays a second sound ([page](bullet-flyby-improvements.md)).
- **PiP scope** (`openbf2.renderer.pipScope*`): a picture-in-picture scope lens; `pipScopeTags 0-3` decides whether name tags follow the lens (3 = a second copy inside the lens).
- **Zoom spring guard** (`openbf2.zoom.safeSpring`): protects the zoom camera from a broken spring value.
- **Callouts** (`openbf2.callout.*`, `openbf2.sv.callout.*`): reload, pack and grenade shouts, your own clean voice for requests, orders and confirms (`openbf2.audio.ownRequestCleanVoice`).
- **Gunner hitbox** and **gunner seat fixes** (`openbf2.sv.gunner.*`): soldiers in seats without their own collision can be hit.

### Soldier, body and camera

- **Ragdoll** (`openbf2.ragdoll.*`, `openbf2.sv.ragdoll.*`): a death model where the hit, the weapon and the movement decide the fall; arms stay out of the trunk,
  more joint friction while falling, a knee on the ground is corrected, live ground friction (`ragDoll.openbf2GroundFriction`, 0 = off), world gravity default 14.73 with no ramp.
- **Rest contact** (`openbf2.physics.restGravityComp`, `...restGravityCompSize`): dropped gear up to 2 m is held down by contact gravity compensation.
- **Dropped gear** (`openbf2.drop.*`): helmets and weapons that fall, spin and stay on the ground.
- **Prone and crouch** (`openbf2.controls.crouchToggle`, `openbf2.anim.proneTransitionFix`, `openbf2.pose.blockFireWhileGoingProne`): crouch toggle, a get-up camera that follows one curve from prone to standing.
- **Parachute** (`openbf2.sv.parachute.*`): canopy damage, death spin and stiffness values.
- **Antenna sway** (`openbf2.antenna.*`): vehicle antennas move with a spring model.
- **Vehicle physics** (`openbf2.physics.vehicleDistanceScale`, `openbf2.newCar2.*`): the wheel collision distance limit and the car model values.

### HUD, kill feed and minimap

- **Name tags** (`openbf2.hud.3d.nametag.*`, SDF text and lanes, `openbf2.hud.3d.flag.heightFix`): signed-distance-field tags with lanes and icon scale; live switches for the commander colour,
  the blue flash, extra squad leader icons and the flag icon height.
- **Kill feed** (`openbf2.hud.killfeed.*`, `openbf2.sv.killfeed.*`): distance, vehicle kills, vehicle explosion lines with an icon per vehicle type, test lines (`openbf2.hud.killfeed.testlines [1-4]`),
  lexicon reload (`openbf2.hud.killfeed.reloadlexicon`), a "You destroyed" line.
- **Widescreen HUD** (`openbf2.hud.*`): black bars around the commander screen on the wider canvas; see [widescreen-hud.md](widescreen-hud.md).
- **HUD extras** (`openbf2.hud.squad.vehicleIcon`, `openbf2.hud.map.newPlayerBlink`, `openbf2.hud.chat.commanderOnlyYellow`): [page](bf2ce/hud-extras.md).
- **Minimap bake** (`openbf2.hud.minimapBake*`): the top-down minimap is baked from the terrain at level load; **minimap ammo mark** (`openbf2.hud.minimapAmmoMarkSpareBit`).
- **Chat font size** (`openbf2.hud.chatFontSize`, `openbf2.hud.chatFontFiles`): 8, 12 or 16.
- **Grenade spot** (`openbf2.spot.*`): the comm rose spots a live grenade within a distance (default 20 m).
- **Console** (`openbf2.console.*`, `openbf2.stats.*`): filtered chat history, aliases that expand before arguments, did-you-mean after "Wrong syntax", Ctrl+Backspace.

### Effects and rendering

- **Blood** (`openbf2.effects.*`): red blood, ground blood stains and pools, blood sync.
- **Dynamic shadows** (`openbf2.shadows.*`): stable sun-aligned shadow map up to 16384, own soldier and own vehicle shadow switches ([dynamic-shadows.md](dynamic-shadows.md)). **Taken from the shadow branch, not from the old test build.**
- **Geometry and renderer switches** (`openbf2.geometry.*`, `openbf2.renderer.*`).
- **Cache switches** (`openbf2.perf.cache.*`): caches for constants, name tags, marker labels and rays **(unverified)**.

### Server, bots and network

- **Bot commander** (`openbf2.sv.ai.botCommander*`): a bot takes the commander seat in co-op. Off by default.
- **Bot behaviour** (`openbf2.sv.ai.*`, `openbf2.sv.bot.*`): profiles, aiming, field of fire, sniper and mine handling, ground driving, plane return and heli take-off values. Many values; read the source file named in the reference.
- **APC porthole weapons** (`openbf2.sv.porthole.*`): bots aim and look from the APC portholes.
- **Tick rate follow** (`openbf2.sv.tickrate.fixes`, `openbf2.sv.bot.*FollowsTickrate`, `openbf2.sv.vehicleAbility.tickScale`): time-based values follow the server tick rate.
- **Network** (`openbf2.sv.net*`, `openbf2.sv.fineMouse`, `openbf2.sv.hit*`, `openbf2.sv.realShots`): the network profile and hit registration switches of the base.
- **Server status window** (`openbf2.sv.statusWindow.*`): expanded rows, fitted buffer, changed rows only.
- **Performance** (`openbf2.perf.*`, `openbf2.debug.perf*`, `openbf2.mt.*`): multithreading switches of the base and 003 performance logs (off by default, see logging).

### Input and misc

- **Mouse** (`openbf2.rawMouse`, `openbf2.input.rawMouse`, `openbf2.input.spreadMouseTicks`): raw input mouse; `input.rawMouse` is the name the client settings file uses.
- **Audio** (`openbf2.audio.*`): direct channels, radio volume, own spot voice.
- **Replay** (`openbf2.replay.skipUnnetworked`).

## Known problems and open points

- Nothing here was built after the final merge. The first build will show errors; fix them in the file named in the error, not by reverting a feature.
- The perf cache and some bot tuning values are **(unverified)** in a game.
- Public history of `all/bf2ce-core` is not rewritten by this branch. The commits above it have the noreply identity of the author.

## Content requirements, examples and settings files

Every feature has a folder in [docs/bf2ce/content/](bf2ce/content/README.md) with its requirements (game files, mod folders, where settings go) and example settings
files. Settings follow the base template: `mods/<mod>/settings/openbf2-clientsettings.con` and `openbf2-serversettings.con`, one section per feature.
All example files are examples (every line commented out). Every command is listed with its type in the [console reference](bf2ce/experimental-console-reference.md).
Known deviation: the ricochet rules are read from `mods/<mod>/settings/openbf2-ricochet.con` by the core code (`GameServer.cpp`); that name is not the template name and
is left as it is in this branch. Values are not saved between starts unless the settings loader (`base/rf/feature/client-settings-file`) is present.

## Feature table

Source: the 003 test build (`integration/003-testbuild`), unless the row says "core" or "shadow branch". One row per feature folder; the folder has the requirements and example settings.

| Feature (content folder) | Source | What and which switches | Files and requirements |
| --- | --- | --- | --- |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bf2ce | 003 test build | see folder | [requirements](bf2ce/content/bf2ce/requirements.md) |
| bipod | 003 test build | bipod weapon block and server switches (examples) | [README](bf2ce/content/bipod/README.md) |
