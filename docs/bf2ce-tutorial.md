# BF2CE tutorial

> **This version is not built or tested yet.** Every name, value and default below was read from the source code of
> this branch. Nobody has run it in a game. The tutorial will be checked once the branch has passed build and test.

This tutorial belongs to the [README](../README.md). It covers what BF2CE adds on top of the BF2CE base. For the
base features (tick rate, hit registration, multithreading, mouse, HRTF, settings files) see
[docs/bf2ce/README.md](bf2ce/README.md) and its tutorials.

`[CHOSEN, not recovered]` means the behaviour is an OpenBF2 decision, not a recovered retail one.

## 1. Build

1. Follow [docs/building.md](building.md) and [docs/getting-started.md](getting-started.md). For the exact steps of the base build
   (embedded Python, CMake preset, D3DX, OpenAL Soft) see "Build from source" in [docs/bf2ce/README.md](bf2ce/README.md).
2. Build the client and the server in separate build folders, so you can run both at once.
3. You need your own Battlefield 2 1.50. This repository has no game file from it.

## 2. Install

1. Put the program files (client `BF2.exe` with its plugin DLLs and `BF2OpenAL.dll`, server `bf2_w64ded.exe` or `bf2_w32ded.exe`) in
   your Battlefield 2 folder, for example under `openbf2\client` and `openbf2\server`.
2. Use a mod folder under `mods\`. The base mod `mods\bf2ce-base` only holds the OpenBF2 settings files and the retail English
   text; everything else falls back to `mods\bf2`. See [Use BF2CE in another mod](bf2ce/README.md#use-bf2ce-in-another-mod) to use
   your own mod.
3. Some features read data files from your mod's client archives. The code works without them; the feature then shows nothing.

| Feature | File (inside the mod, client archive) |
| --- | --- |
| Squad 7-9 leader icons | `Menu/Nametag/Objects2.dds` |
| Headshot cue | the sound `openbf2_headshot` (and `openbf2_headshot_<weapon template>`, `..._<projectile material>`, `..._<helmet>` variants) |
| Kits without a helmet | `Common/Material/OpenBf2_Helmets.con` |
| Kill feed icons | `Menu/HUD/HudSetup/OpenBF2/Killfeed.con` |
| Kill feed words | lexicon lines with the tokens `#HEADSHOT#`, `#DISTANCE#`, `#VEHICLE#`, `#WALLBANG#`, `#RICOCHET#`, `#VEHICLEEXPLOSION#`, `#PLAYERCOLOR#` |
| Suppression blur | `suppressioneffect_shader_client.zip` with `openbf2_suppression.fx` at its root, mounted with `fileManager.mountArchive suppressioneffect_shader_client.zip Shaders` ([guide](suppression.md)) |
| Suppression values | suppression components on the weapons in the mod data ([guide](suppression.md)) |
| Chat font sizes | the `_8` and `_16` size variants of the chat font files |
| Blood colours | `settings/openbf2-blood.con` (optional) |
| Settings | `settings/openbf2-clientsettings.con`, `settings/openbf2-serversettings.con` |

## 3. Start a server and a client

Start from your Battlefield 2 folder (the paths are the ones of the base release; change them to yours):

```
openbf2\server\bf2_w64ded.exe +modPath mods/bf2ce-base +config mods/bf2ce-base/Settings/ServerSettings.con +mapList mods/bf2ce-base/Settings/maplist.con
openbf2\client\BF2.exe +modPath mods/bf2ce-base
```

Server and client settings can go in two text files in the mod folder. Each line is a console command; `rem` starts a comment.

| File | Read by | When |
| --- | --- | --- |
| `mods/<mod>/settings/openbf2-serversettings.con` | dedicated server | at start |
| `mods/<mod>/settings/openbf2-clientsettings.con` | client | after `Init.con` and after every level load |

More: [settings files](bf2ce/tutorial-settings-files.md) and [running a server](bf2ce/tutorial-running-a-server.md).

Console commands in this tutorial start with `openbf2.`. Type them in the in-game console, put them in a settings file, or send them
to a server with `rcon`. Commands that start with `openbf2.sv.` belong to the server.

## 4. Become admin

The admin features (free camera, third person) check the player name against a list on the server. The list is a text with names
separated by `;`. Names must match exactly (spaces and tabs at either end are ignored).

1. Log in to the server console as rcon user: `rcon login <your rcon password>`.
2. Set the list: `rcon openbf2.sv.admins "Name1;Name2"`.
   Or put the line `openbf2.sv.admins "Name1;Name2"` in `openbf2-serversettings.con`.
3. Join the server with that player name. Dead, or before you spawned, run `openbf2.freecam`. On foot run `openbf2.thirdperson`.

`openbf2.sv.admins` serves every admin feature. `openbf2.sv.adminFreecam "..."` and `openbf2.sv.adminThirdPerson "..."` are the lists
for one feature each. An empty list (the default) means nobody, so the retail behaviour stays.

## 5. Features and settings

Values are shown as `<values>`, the default is named in the table. "Where" tells you who needs the feature: **client**, **server**, or **both** (OpenBF2 on both ends).

### 5.1 Console package (client)

Overlays and console tools. `openbf2.stats.*` overlays default to 0 (hidden).

| Command | Values | What it does |
| --- | --- | --- |
| `openbf2.stats.net` | 0 / 1 | Network overlay. |
| `openbf2.stats.perf` | 0 / 1 | Short frame-time summary (fps, CPU and GPU split, likely limit, draw calls). Measures only while on. |
| `openbf2.stats.frame` | 0 / 1 | Per-stage timing breakdown on screen and in a log file (see Optional diagnostics). |
| `openbf2.stats.audio` | 0 / 1 | Audio statistics (provider, voices, buffers, volumes, listener). |
| `openbf2.stats.showall` | 0 / 1 | 1 turns every overlay on, 0 turns all off. |
| `openbf2.console.chat` / `.kills` / `.events` / `.radio` / `.personal` | 0 / 1, default 1 | 1 copies that chat category into the console when it leaves the HUD (retail); 0 keeps it out. |
| `openbf2.console.mute` | 0 / 1, default 0 | 1 silences every category at once. |
| `openbf2.console.clear` | - | Empties the console history. |
| `openbf2.console.dump` | - | Saves the shown lines to a text file in `ConsoleLogs`. |
| `openbf2.console.log [name]` | name or 0 | Writes every new line to `ConsoleLogs\<name>.txt` until stopped (0 stops). |
| `openbf2.console.list`, `openbf2.console.help [name]` | - | List the OpenBF2 commands, or help for one. |
| `openbf2.console.alias [name [command]]` and `openbf2.console.unalias [name]` | - | List, show, define or remove an alias. |

The console also accepts Ctrl+V paste and cursor movement in the edit line, and the console key no longer types its character.

### 5.2 Chat colour codes, Latin-1 text, name fixes (client)

No commands. A section sign followed by `C` and four hexadecimal RGBA digits colours text; a colour stays on over a line wrap. Chat, menu
fields and profile names accept Latin-1 characters (`æ`, `ø`, `å`). Letters such as `ø` and `Æ` are no longer cut in narrow list cells,
and a player without a clan tag has no leading space in chat and kill lines. The server keeps names up to 31 characters (retail 23); the protocol is unchanged.

### 5.3 Pixel-perfect widescreen HUD (client)

Mods other than `bf2` get an unstretched HUD on a canvas that follows the window. More in [widescreen-hud.md](widescreen-hud.md).

| Command | Values (default) | What it does |
| --- | --- | --- |
| `openbf2.hud.maskAspect` | width / height (4:3), 0 = retail | Shape of the gas mask and night vision overlays. |
| `openbf2.hud.chatWidth` | HUD units (0) | 0 = by screen shape, above 0 = that width, below 0 = the retail wrapping. |
| `openbf2.hud.halfPixel` | 0 / 1 / 2 (1) | 0 = retail half HUD unit, 1 = half a pixel at the view scale, 2 = none. |
| `openbf2.hud.atlasInset` | 0 / 1 | 1 keeps HUD quads from sampling neighbouring icon cells; 0 = retail. |

### 5.4 Chat font size (client)

| Command | Values (default) | What it does |
| --- | --- | --- |
| `openbf2.hud.chatFontSize` | 8, 12, 16 (12 = retail) | Size of chat and kill feed text; rows, the Say box and rank icons follow. Needs the `_8` / `_16` font files in the mod. |
| `openbf2.hud.chatFontFiles` | comma list of font file names | Font files that have size variants (file name only, any case). The mod sets it. |

### 5.5 Kill feed

Client part (works on every server): kills of one killer with the same weapon in one frame group on one line; your own headshot plays a cue.

| Command (client) | Values (default) | What it does |
| --- | --- | --- |
| `openbf2.hud.killfeedIcons` | 0 / 1 / 2 (2) | 0 text, 1 weapon and headshot icons, 2 headshot icon only. |
| `openbf2.hud.killfeed.groupkills` | 0 / 1 (1) | Group simultaneous kills of one killer on one line. |
| `openbf2.hud.killfeed.groupkills.maxnames` | 1-64 (64) | Most victim names on a grouped line (the rest shows as `+n`). |
| `openbf2.hud.killfeed.headshot.show` | 0 / 1 (1) | `#HEADSHOT#` when the killing hit was on the head material. |
| `openbf2.hud.killfeed.headshot.soundvolume` | 0-100 (100) | Volume of the cue for your own headshot, 0 = off. |
| `openbf2.hud.killfeed.headshot.nohelmet [kit]` | kit template name | Adds a kit to the list of kits that wear no helmet; with no argument it lists them. |
| `openbf2.hud.killfeed.icon.headshot` / `.wallbang` / `.ricochet` / `.destroyedvehicle` / `.vehicleexplosion` | texture path under `Menu/HUD/Texture/` | Kill feed icons. A mod sets them in `Killfeed.con`. |
| `openbf2.hud.killfeed.enemycommandercolor` | 0 / 1 (0) | 1 = an enemy commander's name is yellow in the kill feed, like your own. 0 = red. |
| `openbf2.hud.killfeed.reloadlexicon` | - | Reads the lexicon files again (to test a text change without a restart). |
| `openbf2.hud.killfeed.testlines [1-4]` | page | Shows sample kill feed lines. |

Server data (both; needs an OpenBF2 server and client). The client switches decide what to show; the server switches decide what is sent.

| Server command | Values (default) | Client command | What it does |
| --- | --- | --- | --- |
| `openbf2.sv.killfeed.distance.show` | 0 / 1 (1) | `openbf2.hud.killfeed.distance.show` (1) | Shot distance (`#DISTANCE#`). |
| `openbf2.sv.killfeed.destroyedvehicle.show` | 0 / 1 (1) | `openbf2.hud.killfeed.destroyedvehicle.show` (1) | The destroyed vehicle (`#VEHICLE#`). |
| `openbf2.sv.killfeed.wallbang.show` | 0 / 1 (1) | `openbf2.hud.killfeed.wallbang.show` (1) | Kill through a wall (`#WALLBANG#`). |
| `openbf2.sv.killfeed.ricochet.show` | 0 / 1 (1) | `openbf2.hud.killfeed.ricochet.show` (1) | Kill after a ricochet (`#RICOCHET#`). |
| `openbf2.sv.killfeed.vehicleexplosion.show` | 0 / 1 (1) | `openbf2.hud.killfeed.vehicleexplosion.show` (1) | A kill by the explosion of a destroyed vehicle (`#VEHICLEEXPLOSION#`, with an icon per vehicle type). |
| `openbf2.sv.killfeed.allowpersonalkillfeed` | 0 / 1 (1) | `openbf2.hud.killfeed.youdestroyedvehicle.show` (1) | The personal "You destroyed ..." line after your kills. |
| - | - | `openbf2.hud.killfeed.artillerydistance` (0) | 1 = a commander's (artillery) kill shows its distance. |

Distance ranges: `openbf2.sv.killfeed.distance.minrange.<kind>` and `.maxrange.<kind>` on the server (default min 0, max 0 = no ceiling), and the same under
`openbf2.hud.killfeed.distance.` on the client (default min 0, 0, 150, max 0). `<kind>` is `headshot`, `vehicle` or `longkill`. A distance shows only when
the kill lies within the range of its kind; whole metres.

Statistics: server scripts get the destroyed vehicle with its weapon as the `OpenBF2VehicleDestroyed` event and every kill (weapon, headshot, distance,
positions, wallbang/ricochet marks) as `OpenBF2PlayerKilled`.

### 5.6 Blood (client)

| Command | Values (default) | What it does |
| --- | --- | --- |
| `openbf2.effects.redblood` | 0 / 1 (1) | Red tint on bullet and knife hits on soldiers. |
| `openbf2.effects.redblood.bodyColorStart` / `.bodyColorEnd` | colour (0.70 0.10 0.12 / 0.45 0.04 0.06) | Body, limb and vest mist, start and end. |
| `openbf2.effects.redblood.headColorStart` / `.headColorEnd` | colour (0.90 0.35 0.45 / 0.65 0.15 0.25) | Head mist. |
| `openbf2.effects.redblood.extraBodyTemplates` / `.extraHeadTemplates` | template names, comma or space separated, `none` | Extra effect templates a mod wants tinted. |
| `openbf2.effects.redblood.knifeVest` | 0 / 1 (1) | The knife-to-vest effect swap; 0 leaves the cell alone. |
| `openbf2.effects.redblood.knifeVest.attacker` / `.target` / `.slot` / `.effect` | material, material, slot, effect (`Knife`, `Human_bodyarmour`, 0, `e_bhit_s_sold_bodyarmor`) | What the swap matches and which effect it uses. |
| `openbf2.effects.groundblood` | 0 / 1 / 2 (2) | 0 off, 1 stains only, 2 stains and pools. |

Ground blood tuning (all `openbf2.effects.groundblood.` + name; defaults in brackets): `lifetime` (60 s), `stain.dropHeight` (3), `stain.reachMin` (1),
`stain.reachMax` (4), `stain.jitter` (0.6), `stain.spacing` (0.35), `stain.spacingSeconds` (0.3), `head.sizeScale` (2), `head.reachScale` (1.4), `maxHalfSize`,
`pool.decals` (12), `pool.interval` (1 s), `pool.spread` (0.35), `pool.restSeconds` (1.5), `pool.restDistance` (0.15), `maxStains` (96), `maxPoolDecals` (192),
and per look 0-2: `look<n>.texture`, `look<n>.color`, `look<n>.minHalfSize`, `look<n>.maxHalfSize`. Blood colours can also be set in `settings/openbf2-blood.con`.
A pool stops growing when the body despawns or is revived.

### 5.7 Audio and weather (client)

| Command | Values (default) | What it does |
| --- | --- | --- |
| `openbf2.audio.radioVolume` | 0-100 (100 = retail) | Loudness of radio messages. Put the line in `openbf2-clientsettings.con` to keep it. |
| `rainManager.particleCount <n>` | number | Number of drops. Must be above 0 for rain to start. |
| `rainManager.enabled 1` | 0 / 1 | Starts the rain. |
| `rainManager.texture`, `.particleSpeed`, `.particleVelocity` | - | Picture, speed and direction of the drops. Other `rainManager.` commands set size, colour, spread and streak lines. |

No rain sound, and roofs do not stop the rain. Nothing changes on the network.

### 5.8 Vehicles and gunners

| Command | Where | Values (default) | What it does |
| --- | --- | --- | --- |
| `openbf2.physics.vehicleDistanceScale` | client | number (retail value, 1 = vanilla) | Multiplies the distance where retail stops wheel collision and friction (about 25 m). 2 or 4 = further, 0 = no limit. Costs client CPU time. |
| `openbf2.sv.gunner.seatchainfix` | server | 0 / 1 (1) | Soldiers in seats without their own collision part can be hit. 0 = retail. Applies from the next seat attach. |
| `openbf2.sv.gunner.spawnprotection` | server | 0 / 1 (1) | 1 = retail spawn protection for seated soldiers, 0 = none for them. |

The helicopter alt-fire fix, the fixed gunner seats, the compass fix and the multisample overlay fix have no switch.

### 5.9 HUD and name tags (client)

| Command | Values (default) | What it does |
| --- | --- | --- |
| `openbf2.hud.3d.nametag.commanderYellow` | 0 / 1 (1) | The friendly commander is yellow in name tags. 0 = retail. |
| `openbf2.hud.3d.nametag.commanderFlashBlue` | 0 / 1 (1) | The yellow commander tag flashes blue. |
| `openbf2.hud.3d.nametag.extraSquadIcons` | 0 / 1 (1) | Own leader icons for squads 7-9 (need `Objects2.dds`). |
| `openbf2.hud.3d.flag.heightFix` | 0 / 1 (1) | The control point icon stands above the highest point of the flag. |

No switch: the squad lead takeover, the single leader flag, passenger vehicle icons, the picked-player blink, the resign click fix and the speaker marker.

### 5.10 Fly-by

| Command | Where | Values (default) | What it does |
| --- | --- | --- | --- |
| `openbf2.sv.flyBy.radius` | server | metres, 0-100 (2 = retail; sent to OpenBF2 clients over channel 7, message 11) | How far from a soldier a passing bullet plays the fly-by sound. 0 = no fly-by sound. OpenBF2 clients get it over the OpenBF2 channel. |
| `openbf2.flyBy.fromHead` | client | 0 / 1 (0) | 1 measures from the camera instead of the soldier origin. |

A tracer no longer plays a second fly-by sound (no switch; client only). New method: a tracer flies the same tick segment as its round, so a segment that
already started a fly-by sound for the local soldier (within 5 cm, the last 16 segments) starts none again. A tracer that drifts more than 5 cm from its round
still plays its own sound. Details and test steps: [description](bullet-flyby-improvements.md), [tutorial](bullet-flyby-improvements-tutorial.md).

### 5.11 Suppression (both)

Bullets that pass close to a soldier and close explosions fill a meter. Full guide: [suppression.md](suppression.md).

| Command | Where | Values (default) | What it does |
| --- | --- | --- | --- |
| `openbf2.sv.suppression.fillScale` | server | 0-5 (1) | Multiplies every gain of the meter. |
| `openbf2.suppression.effectScale` | client | 0-2 (1) | Strength of blur, darkening and sound together. 0 = no effect. |
| `openbf2.suppression.sound` | client | file, `none` | Sound that loops with the meter, for example `Common/Sound/tinnitus.wav`. Blank or `none` = no sound. |
| `openbf2.suppression.tunnel` | client | 0 / 1 (1) | 0 blurs the whole screen. |
| `openbf2.suppression.tunnelOuter` / `tunnelInner` / `tunnelSoft` / `tunnelDark` | client | numbers (-1 = shader value 1.4 / 0.35 / 0.45 / 0) | Shape of the clear ellipse and the darkening. |

### 5.12 Ricochets (both)

A bouncing round loses speed and damage. A bounce takes `baseSpeedLoss` + `speedLossPerDegree` times the grazing angle percent of the speed;
`extraDrag` is added from the first bounce. All 0 = retail. OpenBF2 clients get the values over the OpenBF2 channel.

| Command (server) | Values (default) | What it does |
| --- | --- | --- |
| `openbf2.sv.ricochet.baseSpeedLoss` | percent, 0-100 (10) | Speed lost on every bounce. |
| `openbf2.sv.ricochet.speedLossPerDegree` | percent, 0-10 (1.0) | Extra loss per degree of grazing angle. |
| `openbf2.sv.ricochet.extraDrag` | `ObjectTemplate.drag` units, 0-500 (0) | Extra drag of a bounced round. |

The chance per surface material comes from the mod data. The two retail fixes (same fraction on the client and the server, never leave into the surface) have no switch.

### 5.13 Admin free camera and third person (both)

| Command | Where | What it does |
| --- | --- | --- |
| `openbf2.sv.admins "A;B"` | server | The shared admin list (default empty). |
| `openbf2.sv.adminFreecam "A;B"` | server | List for the free camera only. |
| `openbf2.sv.adminThirdPerson "A;B"` | server | List for third person only. Needs `sv.allowExternalViews 1`. |
| `openbf2.freecam` | client | Free flying camera on or off while dead or before spawning. The mouse wheel changes the speed. |
| `openbf2.thirdperson` | client | Switches between first person and the chase camera on foot. The normal camera keys (C, F9-F12) work on foot too. |

### 5.14 AI bot commander (server)

In co-op (`gpm_coop`) a bot takes the commander seat at round start and the strategic AI keeps commanding; its orders go out as radio messages in the bot's
name. A human who applies for commander or starts a mutiny takes the seat at once. The draw is one weighted draw of all bots that may take the seat.

| Command | Values (default) | What it does |
| --- | --- | --- |
| `openbf2.sv.ai.botCommander` | 0 / 1 (0) | 1 = a bot holds the commander seat of the team until a human applies. `.t1` and `.t2` set one team (-1 = use the global value). |
| `openbf2.sv.ai.botCommander.noWish[.t1/.t2]` | 0 / 1 (0) | No wishing bot on the team: 0 picks any bot, 1 picks none. |
| `openbf2.sv.ai.botCommander.wishBaseWeight[.t1/.t2]` | number (20) | Draw weight of every bot. |
| `openbf2.sv.ai.botCommander.wishRankWeight[.t1/.t2]` | number (1) | Extra weight per rank step. |
| `openbf2.sv.ai.botCommander.wishBonus[.t1/.t2]` | number (50) | Added for a bot that wants the seat; 1000000 or more = wishing bots always go first. |
| `openbf2.sv.ai.botCommander.wishSettleSeconds` | seconds (5) | Wait after round start. |
| `openbf2.sv.ai.botCommander.wishReplaces` | 0 / 1 (1) | A wishing bot that appears after the draw may take the seat from a bot that does not wish. |
| `openbf2.sv.ai.botCommander.randomPick[.t1/.t2]` | 0 / 1 (1) | The pick when no bot wishes the seat: 1 weighted draw, 0 the first in player order. |

## 6. Optional diagnostics

BF2CE has no test logging that is always on. These are the optional switches that write or print diagnostic output. All are off by default.

| Switch | What it does |
| --- | --- |
| `openbf2.hud.killfeed.headshot.soundlog 1` | Prints which headshot cue played and the weapon, projectile material and victim kit it was chosen from. Default 0. |
| `openbf2.stats.frame 1` | Per-stage timing overlay and a frame timing log. The log file is `frame-timing.log` in the working directory, or the file named by the environment variable `BF2_FRAME_TIMING_LOG`. `BF2_FRAME_TIMING=1` turns the overlay on at start. Client only. |
| `openbf2.stats.net`, `.perf`, `.audio`, `.showall` | On-screen overlays only; nothing is written to a file. |
| `openbf2.console.log [name]` | Writes every new console line to `ConsoleLogs\<name>.txt` until stopped. `openbf2.console.dump` saves the shown lines once. |
| `openbf2.suppression.debugRing 1` | Draws red debug lines around the suppression ellipse. Default 0. |
| `openbf2.hud.killfeed.testlines`, `.reloadlexicon` | Print to the console only when you run them. |

The AI library guards of the base write `<mod>/Logs/plsfix.log`; see [crash and bug fixes](bf2ce/crash-and-bug-fixes.md).

## 7. Retail compatibility in short

| Feature | Retail client on an OpenBF2 server | OpenBF2 client on a retail server |
| --- | --- | --- |
| Retail-friendly list in the README | Works. Server-side features (gunner hitbox, bot commander, longer names) are not visible to a retail client. | Client features work. |
| Kill feed server data, fly-by radius, suppression, ricochet settings | Not sent; the retail behaviour stays. | Not available; the client keeps its own defaults. |
| Admin free camera and third person | Retail clients can join but cannot use them. | Not available. |
