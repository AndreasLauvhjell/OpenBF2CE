## BF2CE features
In 1999 Codename Eagle was released by Refraction Games, before being acquired by Digital Illusions.
Inspired by Codename Eagle, I decided to call this repo (BF2)CE. 

"Codename Eagle", "Codebase Expansion" or "COOP Extended" or "Claude Excrements". The abbreviation can mean what you want it to be. 

It is just a collection of stuff that I am dabbling with when it comes to the OpenBF2 project. Some fixes, some enhancements, some expansions. 
Main branch is the original OpenBF2 project, Kr4uzi-fork is the fork that seems most advanced currently and the one I use as a base until OpenBF2's main repo becomes more mature.
BF2CE is the branch I use to create my own version of BF2 I want and has most, if not all of the individual branches that also lies here.
The individual branches are fixes and features that I've made that lies individually so anyone can pick and choose if they want to adopt them. They have some prefixes, like
- retail-friendly = signifies that it's compatible with vanilla BF2 and can be used to play on retail servers or create OpenBF2 servers that accepts retail clients
- ce = signifies that it's NOT compatible with vanilla BF2

You may pick and choose, copy wholesale, build upon, tear down, reorganize and do whatever you want with the features I provided here. If you do something cool, let me know, I'd love to see it, and my ego would love a small 'credits' mention in the fine print if anything I do turns into some small part of your project.

I share this for the love of the game, quite literally and the BF2 modding community as a whole

BF2CE is a combo mod based on [kr4uzi's fork](https://github.com/Kr4uzi/OpenBF2) of OpenBF2.

**In here you will find these features (More info about them in each branch)** 

- **Console package**: Adds `openbf2.stats.*` overlays for network, performance, frame timing and
  audio, and `openbf2.console.*` commands to filter the chat history, save the console and define
  aliases. The console also gets Ctrl+V paste, cursor movement in the edit line and coloured errors
  and answers, and the console key no longer types its character.
- **OpenAL Soft HRTF**: HRTF that works on any headphones, Ultra High sound quality and clean music.
  Music and 2D sounds play straight to the headphones instead of through HRTF, so they no longer
  sound distant. [tools/bf2ce/alsoft.ini](tools/bf2ce/alsoft.ini) turns HRTF on even when Windows
  lists the headphones as speakers (for example a Focusrite interface), and a
  [guide](docs/openal-soft-hrtf.md) shows how to get Ultra High through Creative X-Fi + EAX on x86
  and x64.
- **Raw mouse input**: Start the client with `+rawMouse 1` to read the mouse through Windows Raw
  Input instead of DirectInput, so movement is not lost when a high polling-rate mouse overflows the
  old buffer. Without the option the client reads the mouse as before.
- **Combat area map fix**: Closes the outline of the combat area on the map before it is filled.
  This removes the red notch that cut into the playable area on some maps.
- **Chat colour codes**: A section-sign `C` followed by four hexadecimal RGBA digits colours HUD,
  menu and chat text, while shipped strings keep their retail colour. Kill messages can show player
  names in team, squad and commander colours when the localization uses the `#PLAYERCOLOR#` tokens.
- **Bullet impacts after penetration**: Shows the impact effect every time a bullet hits something,
  also right after it has gone through an object. Retail drops the second effect.
- **Pixel-perfect widescreen HUD**: Mods other than vanilla `bf2` get an unstretched HUD on a canvas
  that follows the window, with HUD groups anchored to the screen edges; at 1440p and 4K every HUD
  unit covers a whole number of pixels. Vanilla `bf2` keeps kr4uzi's
  [widescreen HUD](docs/widescreen-hud.md).
- **Kill feed details**: Kill lines can show headshots, the shot distance and the destroyed vehicle
  through `#HEADSHOT#`, `#DISTANCE#` and `#VEHICLE#` in the localization, with server limits in
  `openbf2.sv.killfeed.*`. Your own headshot plays a cue, and a long sniper headshot a random taunt.
- **Scoreboard letters fix**: Letters such as `ø` and `Æ` are no longer squeezed or cut in narrow
  list cells like the scoreboard. Their glyph size and kerning are now looked up correctly.
- **SDF outline text**: Fonts named `...Sdf_<size>.dif` are drawn as signed-distance-field text with
  a smooth outline in one pass. The mod supplies those fonts, the HUD scripts that use them and a
  `PortedMenuShader.fx` with the two SDF passes.
- **Red blood**: Tints the puffs from bullet and knife hits on soldiers red, without changing
  damage or any other effect. It is on by default; `openbf2.effects.redblood 0` turns it off.
- **Client frame cap**: The client runs at 120 fps by default, or at the refresh rate of the chosen
  video mode when that is higher, instead of the retail 100. A value set with `game.lockFps` is kept,
  and `game.lockFps 0` removes the cap.
- **Latin-1 text**: Chat, menu text fields and profile names accept `æ`, `ø`, `å` and the other
  Latin-1 characters, and the menus show them correctly. Retail only takes plain ASCII there. Names that already contain
  characters such as the euro sign or curly quotes now show them instead of a blank.
- **Longer player names**: The server keeps up to 31 characters of a player or bot name instead of
  the retail 23. The network protocol is unchanged, and account names still follow the menu's limit
  of 20 characters.
- **Radio volume**: `openbf2.audio.radioVolume 0-100` sets the loudness of radio messages; 100, the
  default, is retail loudness and 0 is silent. To keep a value, put the line in
  `mods/<mod>/settings/openbf2settings.con`, which the client runs after every level load.
- **Tracer speed**: Machine gun tracers keep the full speed of their bullet, where retail slows them on
  the client. A tracer also follows its round after a ricochet or penetration, and steep fire is drawn
  smoothly.
- **Helicopter alt-fire**: In the gunner seat, one press of alt-fire switches once between cannon and TV
  missile. This fixes the retail flicker and missed switches after a server correction.
- **Finer mouse steps**: Player input axes are sent in steps of 1/2048 instead of 0.01, so slow
  mouse movements are no longer lost. This is **not retail compatible**: client and server must both
  be built with this change. See the [guide](docs/mouse-axis-steps.md).
- **Fixed gunner seats**: Helicopter co-pilots, door gunners, jeep and boat gunners and tank cupola
  gunners no longer float against the vehicle's turns on a server. The view stays fixed to the vehicle.
- **Rain and snow**: New `rainManager` console commands switch on the rain built into the renderer:
  `rainManager.particleCount` sets the number of drops, `rainManager.texture` their picture,
  `rainManager.particleSpeed` and `rainManager.particleVelocity` their speed and direction, and
  `rainManager.enabled 1` starts it (the count must be above 0). Other `rainManager.` commands set size,
  colour, spread and streak lines, so a script can make rain or snow until the next level load. Only the
  client needs it and nothing changes on the network; there is no rain sound, and roofs do not stop it.
- **Smooth HUD pointer**: The in-game pointer (spawn screen, commander map, radio menus, TV missile
  cross) moves every rendered frame instead of once per simulation tick; Flash menus are not affected.
  By default one mouse count is one screen pixel at any resolution (slower than retail), and
  `openbf2.hud.pointer.speed <0.05-10>` scales it. `openbf2.hud.pointer.perFrame 0` and
  `openbf2.hud.pointer.screenPixels 0` restore the retail movement and travel; only the client needs this.
- **Crash and bug fixes**: Fixes two crash risks in what a server sends (the kit creation event and a
  one-byte over-read in the bit writer) and makes the bot AI survive missing vehicles, weapon information,
  cover records and out-of-range map lookups. The ladder climb animation also runs at the retail speed
  again. Each time a bot AI guard acts, it writes a report to `mods/<mod>/Logs/plsfix.log`.
- **Admin free camera**: A dead or not yet spawned player listed in the server setting
  `openbf2.sv.adminFreecam "Name1;Name2"` (dedicated server) can turn a free flying camera on and off
  with the client command `openbf2.freecam`. The mouse wheel changes the speed, and the spawn menu stays
  closed until you open it. Server and client both need this; retail clients can still join but cannot
  use it.
- **Helicopter compass**: Heading compasses wrap all the way round again instead of stopping at one end,
  and climb arrows snap as in retail. Only the client needs it, and nothing changes on the network.
- **Hit registration**: The client command `openbf2.effects.bloodSync 0|1|2` (default 2) tests your hits
  against the soldier as drawn and shows blood and flinch when the server confirms the hit; 0 is retail.
  A dedicated server turns on its part with `openbf2.sv.netProfile openbf2` (default `retail`) in
  `mods/<mod>/settings/openbf2-serversettings.con`: hit details, server-side real shots for other
  shooters' tracers (`openbf2.sv.realShots`, `openbf2.sv.hitDetailsToOthers`), latency compensation and
  faster network sending (`openbf2.sv.net*`). The extra messages go only to OpenBF2 clients, so retail
  clients still work; both server and client need this for the full effect.

# OpenBF2

OpenBF2 reconstructs the Battlefield 2 1.50 engine from the shipped Windows and Linux
binaries. The goal is a stable & secure dedicated server, modern client(that works on modern operating systems) and proper editor.
It should be indistinguishable from retail and provide all the features retail did.

This is an independent reconstruction in progress. Parts of the engine remain incomplete;
successful compilation or a diagnostic executable does not establish a playable game.

## Start here

- [Getting started](docs/getting-started.md): toolchains, build targets, and runtime setup.
- [Engine architecture](docs/architecture.md): image boundaries, source layout, and lifecycle.
- [Development guide](docs/development.md): recovery evidence, code conventions, and validation.
- [Documentation index](docs/README.md): public engineering guides and contribution workflow.
- [Reconstruction progress](docs/progress.md): generated function inventories and client review coverage.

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
