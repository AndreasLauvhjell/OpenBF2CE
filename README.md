You may pick and choose, copy wholesale, build upon, tear down, reorganize and do whatever you want with the feature/fix branches I provided here. If you do something cool, let me know, I'd love to see it, and my ego would love a small 'credits' mention in the fine print if anything I do turns into some small part of your project.

I share this for the love of the game, quite literally and the BF2 modding community as a whole

# OpenBF2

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

## Kill feed handling (branch `core/rt/feature/killfeed-handling`)

> The file `docs/killfeed-handling/example-localization/English.utxt.example` was **ADDED by this branch only to show how the
> kill feed lexicon lines should look**. The game does not load it. Copy the lines into your own `English.utxt`.

This branch adds a richer kill feed to the client and server. A kill line can show a headshot mark, the shot distance,
a mark for a kill through a wall (wallbang) or after a ricochet, the destroyed vehicle with a per-type icon, and a mark for
a kill by the explosion of a destroyed vehicle. Kills by one killer with the same weapon and detail in one frame are grouped
into one line with several victim names. The server sends the extra detail over the OpenBF2 channel, and an admin limits it
with `openbf2.sv.killfeed.*` switches; every client chooses what it shows with `openbf2.hud.killfeed.*`. The lines are text
from the lexicon (`English.utxt`), so a mod decides the look with tokens such as `#HEADSHOT#` and `#DISTANCE#`. Colour
escapes (`§C`) now work in chat and kill lines, also on wrapped lines, and the list box grows its text buffer instead of
overrunning it. Statistics scripts get the same facts through the `OpenBF2PlayerKilled` and `OpenBF2VehicleDestroyed` events.
Start with the [tutorial](docs/killfeed-handling-tutorial.md).

### Console commands (client)

All commands start with `openbf2.hud.killfeed.`. Switches take `0` or `1` unless noted.

| Full command | Meaning |
| --- | --- |
| `openbf2.hud.killfeed.headshot.show` | `#HEADSHOT#` in kill lines (works on every server) |
| `openbf2.hud.killfeed.distance.show` | shot distance, when the server sends it |
| `openbf2.hud.killfeed.distance.minrange.headshot` / `.vehicle` / `.longkill` | smallest distance (metres) that shows, per kill kind |
| `openbf2.hud.killfeed.distance.maxrange.headshot` / `.vehicle` / `.longkill` | largest distance (metres) that shows, 0 = no limit |
| `openbf2.hud.killfeed.wallbang.show`, `openbf2.hud.killfeed.ricochet.show` | `#WALLBANG#`, `#RICOCHET#` |
| `openbf2.hud.killfeed.destroyedvehicle.show` | `#VEHICLE#` (vehicle destroyed by the kill) |
| `openbf2.hud.killfeed.vehicleexplosion.show` | `#VEHICLEEXPLOSION#` (kill by a vehicle explosion) |
| `openbf2.hud.killfeed.youdestroyedvehicle.show` | personal "You destroyed ..." line |
| `openbf2.hud.killfeed.groupkills`, `openbf2.hud.killfeed.groupkills.maxnames` (1-64) | grouped lines |
| `openbf2.hud.killfeed.enemycommandercolor` | enemy commander name yellow (default 0: red) |
| `openbf2.hud.killfeed.artillerydistance` | distance on commander (artillery) kills (default 0) |
| `openbf2.hud.killfeed.headshot.soundvolume` (0-100) | 2D cue for your own headshot, 0 = off |
| `openbf2.hud.killfeed.icon.headshot`, `.destroyedvehicle`, `.wallbang`, `.ricochet`, `.vehicleexplosion` | icon texture, relative to `Menu/HUD/Texture/` |
| `openbf2.hud.killfeed.testlines [1-4]` | sample lines on your own HUD (nothing is sent) |
| `openbf2.hud.killfeed.reloadlexicon` | read the lexicon files again |

### Lexicon tokens

`#WALLBANG#`, `#RICOCHET#`, `#HEADSHOT#`, `#VEHICLEEXPLOSION#`, `#VEHICLE#`, `#DISTANCE#`, `#VEHICLEICON#`,
`#VEHICLETYPE#`, `#WEAPON#`, `#PLAYERNAME1#`, `#PLAYERNAME2#`, `#PLAYERCOLOR1#`, `#PLAYERCOLOR2#`, `#PLAYERNAME#`,
`#PLAYERCOLOR#`. An empty token also removes the one space in front of it. `#VEHICLEICON#` works only in the lines
`HUD_TEXT_KILLFEED_VEHICLE_DESTROYED`, `HUD_TEXT_KILLFEED_VEHICLE_EXPLOSION` and `HUD_CHAT_YOUDESTROYEDAVEHICLE`.

### Icons

### Example icons (added to this branch)

The icons made by the project owner were **ADDED to this branch as examples** in
[`docs/killfeed-handling/example-icons/`](docs/killfeed-handling/example-icons/README.md). Copy
`docs/killfeed-handling/example-icons/HUD/Texture/Ingame/Killfeed/` into the `HUD/Texture/Ingame/Killfeed/` folder of your
menu client archive to use them. The game does not load them from `docs/`.

Icons are textures that the mod supplies; the example icons above are the only ones on this branch. Put them under `Menu/HUD/Texture/Ingame/Killfeed/` in the
mod. Use 48x48 or 64x64 `.dds` files with mipmaps. Point a setting at a file in `Menu/HUD/HudSetup/OpenBF2/Killfeed.con`,
for example `openbf2.hud.killfeed.icon.wallbang Ingame/Killfeed/icon_wallbang.dds`.

### Client and server files

Lexicon, `Killfeed.con` and icons are client files: every player needs them. The server only needs the build of this branch
and its `openbf2.sv.killfeed.*` settings. Do not put an asset in both a client and a server archive.

### Server switches (`openbf2.sv.killfeed.*`)

`headshot.show`, `distance.show`, `distance.minrange.headshot|vehicle|longkill`, `distance.maxrange.headshot|vehicle|longkill`,
`wallbang.show`, `ricochet.show`, `destroyedvehicle.show`, `vehicleexplosion.show` and `allowpersonalkillfeed`. Set them
as an admin, for example:

```
rcon login admin
rcon exec openbf2.sv.killfeed.wallbang.show 0
```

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
