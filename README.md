You may pick and choose, copy wholesale, build upon, tear down, reorganize and do whatever you want with the feature/fix branches I provided here. If you do something cool, let me know, I'd love to see it, and my ego would love a small 'credits' mention in the fine print if anything I do turns into some small part of your project.

I share this for the love of the game, quite literally and the BF2 modding community as a whole

# BF2CE

In 1999 Codename Eagle was released by Refraction Games, before being acquired by Digital Illusions.
Inspired by Codename Eagle, I decided to call this repo (BF2)CE. 

"Codename Eagle", "Codebase Expansion" or "COOP Extended" or "Claude Excrements". The abbreviation can mean what you want it to be. 

It is just a collection of stuff that I am dabbling with when it comes to the OpenBF2 project. Some fixes, some enhancements, some expansions. 
Main branch is the original OpenBF2 project, Kr4uzi-fork is the fork that seems most advanced currently and the one I use as a base until OpenBF2's main repo becomes more mature.
BF2CE is the branch I use to create my own version of BF2 I want and has most, if not all of the individual branches that also lies here.
The individual branches are fixes and features that I've made that lies individually so anyone can pick and choose if they want to adopt them. They have some prefixes (base, core, delta, experimental, theoretical), and the feature names carry one of these marks:
- retail-friendly = signifies that it's compatible with vanilla BF2 and can be used to play on retail servers or create OpenBF2 servers that accepts retail clients
- ce = signifies that it's NOT compatible with vanilla BF2

You may pick and choose, copy wholesale, build upon, tear down, reorganize and do whatever you want with the features I provided here. If you do something cool, let me know, I'd love to see it, and my ego would love a small 'credits' mention in the fine print if anything I do turns into some small part of your project.

I share this for the love of the game, quite literally and the BF2 modding community as a whole

## BF2CE collection: all/bf2ce-experimental

This branch collects every feature of `all/bf2ce-core` plus the experimental features of a long personal test build. It is built on kr4uzi's rebuild of OpenBF2 at `f8cd6928e`
(through `bf2cebase`, `origin/bf2ce-base`, `226556f65`) and sits on `all/bf2ce-core` `c8b6679a6`. It is for people who want to read, test or copy single features.
Requires: nothing else; it already contains the base and the core. Switches: every feature has live console commands, listed in the
[console reference](docs/bf2ce/experimental-console-reference.md). Features and their files: [feature table](docs/bf2ce-experimental.md#feature-table).
Not built and not tested; not included on purpose: the modern menu, `bf2ce-weapon-handling`, Maximizing / max players / real water.

> **This branch is `all/bf2ce-experimental`: BUILT, NOT PLAY-TESTED. The x86 server and client compile and link (Visual Studio, 2026-12-22, tree `c2e51e640` plus documentation); the newest additions have not been played yet.** It is `all/bf2ce-core` plus the experimental features of a long personal test build
> (weapon handling, bipod, ragdoll, name tags, kill feed, minimap bake, shadows and more). Read the
> [experimental feature list](docs/bf2ce-experimental.md), the [experimental tutorial](docs/bf2ce/tutorial-experimental.md) and the
> [console command reference](docs/bf2ce/experimental-console-reference.md). **All test logs are off by default**; set `BF2_LOG_ALL=1` or type
> `openbf2.debug.log 1` to turn them on. Not included: the modern menu, `bf2ce-weapon-handling`, Maximizing / max players / real water.

## What BF2CE is

Main branch of the original repository is the original OpenBF2 project. This branch (`all/bf2ce-core`) is BF2CE: the branch I use to
create my own version of BF2. It is built on the **BF2CE base**, which is itself built on
[kr4uzi's rebuild](https://github.com/Kr4uzi/OpenBF2) of OpenBF2 (at `f8cd6928e`). The branch sits on top of
`bf2cebase` (`origin/bf2ce-base`, `226556f65`); where BF2CE and the base overlap, the base version is used.

The individual features also exist as separate branches, so anyone can pick and choose what to adopt. They use two prefixes:

- **retail-friendly** = compatible with vanilla BF2. The feature can be used on retail servers, or on OpenBF2 servers that accept retail clients.
- **ce** = NOT compatible with vanilla BF2. Client and server both need OpenBF2 (they talk over the OpenBF2 channel).

You may pick and choose, copy wholesale, build upon, tear down, reorganize and do whatever you want with the features I provided here.
If you do something cool, let me know, I'd love to see it, and my ego would love a small 'credits' mention in the fine print if anything I
do turns into some small part of your project.

I share this for the love of the game, quite literally and the BF2 modding community as a whole.

## What is in the base

The base (`bf2cebase`) has its own feature table with a page and a tutorial for every feature: see
[docs/bf2ce/README.md](docs/bf2ce/README.md) (including [Use BF2CE in another mod](docs/bf2ce/README.md#use-bf2ce-in-another-mod)).
It gives BF2CE:

- **Multithreading**: render thread, frame packet and job workers on the client, AI thread and job pool on the server ([page](docs/bf2ce/multithreading.md)).
- **Tick rate up to 480 Hz** and a network profile with bigger packets ([page](docs/bf2ce/tickrate.md)).
- **Hit registration** over the OpenBF2 channel ([page](docs/bf2ce/hit-registration.md)) and **tracer fixes** ([page](docs/bf2ce/tracer-speed.md)).
- **Finer mouse steps**, **Raw Input mouse** and the **smooth HUD pointer** ([finer](docs/finer-mouse-steps.md), [raw](docs/raw-mouse-input.md), [pointer](docs/bf2ce/tutorial-hud-pointer.md)).
- **OpenAL Soft HRTF** with direct channels ([page](docs/bf2ce/openal-soft-hrtf.md)), the **client settings file** ([page](docs/bf2ce/client-settings-file.md)),
  the **prone get-up fix**, **crash and bug fixes** (AI guards) and the **wheel speed fix**.

These are not listed again below.

## What BF2CE adds

Every feature below is on top of the base. Every switch is a console command; 0 gives the retail behaviour wherever the feature changes retail.
All commands, values and defaults are in the [tutorial](docs/bf2ce-tutorial.md).

### Retail-friendly (a vanilla client or server keeps working)

- **Console package**: `openbf2.stats.*` overlays for network, performance, frame timing and audio, and `openbf2.console.*` commands to filter the chat
  history, save the console and define aliases. The console gets Ctrl+V paste, cursor movement in the edit line and coloured errors and answers, and
  the console key no longer types its character. Client only.
- **OpenAL Soft HRTF extras**: [tools/bf2ce/alsoft.ini](tools/bf2ce/alsoft.ini) turns HRTF on even when Windows lists the headphones as speakers
  (for example a Focusrite interface), and a [guide](docs/openal-soft-hrtf.md) shows how to get Ultra High through Creative X-Fi + EAX.
- **Chat colour codes**: a section-sign `C` followed by four hexadecimal RGBA digits colours HUD, menu and chat text. Kill messages can show names in
  team, squad and commander colours (`#PLAYERCOLOR#`), and a colour stays on when a line wraps.
- **Bullet impacts after penetration**: the impact effect shows every time a bullet hits something, also right after it went through an object.
- **Pixel-perfect widescreen HUD**: mods other than vanilla `bf2` get an unstretched HUD on a canvas that follows the window, with HUD groups
  anchored to the screen edges; at 1440p and 4K every HUD unit covers whole pixels ([page](docs/widescreen-hud.md)). Flash bang and TV screens cover
  the whole canvas, gas mask and night vision keep their shape, chat and kill lines use the wider screen and wrap with the width the list paints, and
  the commander screen has black bars on the wider canvas. Half-pixel and atlas-inset switches remove thin edge stripes. **Updated** with the newest
  commits of the widescreen branch.
- **Kill feed (client part)**: kills of one killer with the same weapon in one frame group on one line, artillery kills can hide their distance, and
  your own headshot plays a cue like in Hell Let Loose (variants per weapon, projectile material and helmet; kill feed icons are configurable). Works on
  every server. Server scripts also get the `OpenBF2VehicleDestroyed` and `OpenBF2PlayerKilled` events for statistics.
- **Latin-1 text**: chat, menu text fields and profile names accept `æ`, `ø`, `å` and the other Latin-1 characters and show them correctly.
- **Scoreboard letters fix**: letters such as `ø` and `Æ` are no longer squeezed or cut in narrow list cells.
- **Name indent fix**: a player without a clan tag no longer shows the leading space the server puts in front of the name.
- **Longer player names**: the server keeps up to 31 characters of a player or bot name instead of 23 (protocol unchanged).
- **Red blood**: tints the puffs from bullet and knife hits on soldiers red, without changing damage. On by default.
- **Ground blood**: hits leave blood stains on the terrain and dead bodies get a slowly growing blood pool. Client only.
- **Radio volume**: `openbf2.audio.radioVolume 0-100` sets the loudness of radio messages.
- **Helicopter alt-fire**: in the gunner seat one press switches once between cannon and TV missile (fixes the retail flicker).
- **Fixed gunner seats**: helicopter co-pilots, door gunners, jeep and boat gunners and tank cupola gunners no longer float against the vehicle's turns.
- **Rain and snow**: `rainManager` console commands switch on the rain built into the renderer.
- **Helicopter compass fix**: the HUD compass falls through to the trailing-copy test, as retail does.
- **Multisample overlay fix**: overlays are drawn after post-production without multisampling.
- **Chat font size**: `openbf2.hud.chatFontSize 8/12/16` changes the size of chat and kill feed text.
- **Squad leader speaker marker**: after a squad leader takeover the marker no longer keeps the leader icon on the old leader.
- **Vehicle physics distance**: `openbf2.physics.vehicleDistanceScale` raises the 25 m limit where retail stops wheel collision on distant vehicles.
- **Flag icon height**: the control point icon stands above the highest point of the flag.
- **HUD logic fixes**: a human can take the squad lead from an AI leader, only one leader flag remains, the friendly commander is yellow (and flashes blue)
  in name tags, lists and chat, squads 7-9 get their own leader icons, passengers show their vehicle icon, a picked player blinks on the map, and resigning
  as commander no longer fires the weapon. **Updated:** four live switches (`commanderYellow`, `commanderFlashBlue`, `extraSquadIcons`, `heightFix`) turn the
  name tag changes off again.
- **Fly-by (tracer rule)**: a tracer no longer plays a second fly-by sound. **Updated (new method):** a tracer is a second projectile on the same tick segment as its
  round, so the rule now compares segments: a segment that already started a fly-by sound for the local soldier (within 5 cm, the last 16 segments) never plays
  again. See [bullet fly-by improvements](docs/bullet-flyby-improvements.md).
- **Ricochet fixes**: a client ricochet keeps the same fraction as the server's, and a ricochet never leaves into the surface it bounced off.
- **Networkable previous record**: networked objects carry the previous record from `m_prev`, as retail (no wire change).
- **AI bot commander** (server only): in co-op a bot takes a team's commander seat at round start and the strategic AI keeps commanding through it. A
  human who applies takes the seat at once. Off by default.
- **Gunner hitbox** (server only): soldiers in seats without their own collision part can be hit; retail lets bullets pass through them.

### CE (not retail compatible: client and server both need OpenBF2)

- **Kill feed details**: the server sends the shot distance, the destroyed vehicle, wallbang and ricochet marks and the vehicle explosion that did the
  kill. The localization shows them through the tokens `#DISTANCE#`, `#VEHICLE#`, `#WALLBANG#`, `#RICOCHET#` and `#VEHICLEEXPLOSION#`, and a personal
  "You destroyed" line follows your kills. The server sets limits in `openbf2.sv.killfeed.*`. **Updated:** a vehicle explosion that kills gets its own line
  with an icon per vehicle type, `openbf2.hud.killfeed.testlines` prints sample lines, `openbf2.hud.killfeed.reloadlexicon` reads the text again, and
  two switches decide the enemy commander colour and the artillery distance.
- **Fly-by radius**: the server sets how many metres from a soldier a passing bullet plays the fly-by sound (`openbf2.sv.flyBy.radius`) and sends it to
  OpenBF2 clients (default 2 m = retail, 0 = no sound). `openbf2.flyBy.fromHead 1` measures from the camera instead of the soldier origin
  ([description](docs/bullet-flyby-improvements.md), [tutorial](docs/bullet-flyby-improvements-tutorial.md)).
- **Suppression**: bullets that pass close to a soldier and close explosions fill a meter; the victim gets a blurred tunnel view and a sound ([guide](docs/suppression.md)).
- **Ricochets**: a bouncing round loses speed and damage and bullets get a chance to bounce per surface material, set by the server with `openbf2.sv.ricochet.*`.
- **Admin list and admin free camera**: names in `openbf2.sv.admins` (or `openbf2.sv.adminFreecam`) can fly a free camera while dead.
- **Admin third person**: names in `openbf2.sv.admins` (or `openbf2.sv.adminThirdPerson`) can use the camera keys on foot.

### Not included yet

- **SDF outline text** and **SDF name tags with lanes** (need the base's render-thread HUD to be adapted first). The name tag switches above are
  the part of that work that does not need SDF.
- **Crouch toggle** (and the stance/animation work around it).

## What you need

- Your own Battlefield 2 1.50. This repository has no game file from it.
- **Client and server both run OpenBF2** for every feature in the CE list. A retail client can still join an OpenBF2 server, but it gets only the
  retail-friendly features that work on the server side.
- Data files in your mod's client archives (the code works without them, the feature then shows nothing):
  `Menu/Nametag/Objects2.dds` (squad 7-9 leader icons), `Common/Material/OpenBf2_Helmets.con` and the sound `openbf2_headshot` (headshot cue),
  `Menu/HUD/HudSetup/OpenBF2/Killfeed.con` (kill feed icons), the localization tokens above, `suppressioneffect_shader_client.zip` with
  `openbf2_suppression.fx`, a suppression sound, the `_8` and `_16` chat font files, suppression values on the weapons, and `settings/openbf2-blood.con` for blood colours.
  The base package already ships `settings/openbf2-clientsettings.con` and `openbf2-serversettings.con`.
- To build it yourself see [docs/building.md](docs/building.md). To run it see the [tutorial](docs/bf2ce-tutorial.md).

## Tutorial

[docs/bf2ce-tutorial.md](docs/bf2ce-tutorial.md): build, install, start a server and a client, become admin, and every console command and
setting per feature with values and defaults.

# OpenBF2

## Experimental: minimap ammo mark (switch)

On this branch a support or ammo kit no longer paints a red mark under every teammate at round start. The server sends only one bit per weapon (has more than one magazine), and the client turns it into a count of 2 or 1. Retail then computes (count - 1) / max, which is below 0.5 for every soldier with a spare magazine. The branch treats count 2 as "has spare magazines" and draws no mark; count 1 (no spare magazine) keeps the mark. The change is client only and does not touch the network. Live switch: console command `openbf2.hud.minimapAmmoMarkSpareBit 1` (default, fix on) or `0` (retail behaviour); the command without an argument prints the current value. This is a non-retail choice, marked `[CHOSEN, not recovered]` in `Menu/Bf2MenuMapNode.cpp`; findings are in `META/notes/hud/minimap-red-ammo-mark-findings.md`.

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
- [Tutorial: find a weapon's bipod foot](tools/bipod-geometry/README.md): read the bipod position from a weapon model.
- [Bipod deploy: tutorial and switch reference](docs/bf2ce/bipod-deploy.md): every bipod property and switch, recipes and the weapon table.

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

## Dropped gear

Dropped gear collides at any distance from the camera (`openbf2.drop.fullCollision`, default 1), and a falling
weapon loses spin and slide while it touches the ground (`openbf2.drop.settleDamping`, default 1). A soft hat
floats with its lowest point `openbf2.drop.hatFloatHeight` metres above the water (default -0.01).
