You may pick and choose, copy wholesale, build upon, tear down, reorganize and do whatever you want with the feature/fix branches I provided here. If you do something cool, let me know, I'd love to see it, and my ego would love a small 'credits' mention in the fine print if anything I do turns into some small part of your project.

I share this for the love of the game, quite literally and the BF2 modding community as a whole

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
- **Chat colour codes**: A section-sign `C` followed by four hexadecimal RGBA digits colours HUD,
  menu and chat text, while shipped strings keep their retail colour. Kill messages can show player
  names in team, squad and commander colours when the localization uses the `#PLAYERCOLOR#` tokens,
  and a colour stays on when a chat or kill line wraps.
- **Bullet impacts after penetration**: Shows the impact effect every time a bullet hits something,
  also right after it has gone through an object. Retail drops the second effect.
- **Pixel-perfect widescreen HUD**: Mods other than vanilla `bf2` get an unstretched HUD on a canvas
  that follows the window, with HUD groups anchored to the screen edges; at 1440p and 4K every HUD
  unit covers a whole number of pixels. Vanilla `bf2` keeps kr4uzi's
  [widescreen HUD](docs/widescreen-hud.md). The flash bang and the vehicle TV screens cover the whole
  canvas, the gas mask and night vision overlays keep their shape (`openbf2.hud.maskAspect`), and chat
  and kill lines use the wider screen (`openbf2.hud.chatWidth`). `openbf2.hud.halfPixel` and
  `openbf2.hud.atlasInset` remove thin edge stripes and neighbouring icon pixels on magnified quads.
- **Kill feed details**: Kill lines can show headshots, the shot distance and the destroyed vehicle
  through `#HEADSHOT#`, `#DISTANCE#` and `#VEHICLE#` in the localization, with server limits in
  `openbf2.sv.killfeed.*`; [docs/English.utxt](docs/English.utxt) is an example localization that uses
  these tokens and `#PLAYERCOLOR#`. Kills of one killer with the same weapon in one frame are grouped on
  one line (`openbf2.hud.killfeed.groupkills`), artillery kills show no distance, and bullet kills can show
  wallbang and ricochet marks (`#WALLBANG#`, `#RICOCHET#`). Your own headshot plays a cue, like in Hell Let Loose (a mod's `openbf2_headshot` sound, with variants
  per weapon, projectile material and helmet - kits without one listed in
  `Common/Material/OpenBf2_Helmets.con` - and kill feed icons are configurable), and destroying a manned
  enemy vehicle adds a "You destroyed" line below your kills. For statistics, server scripts get the
  destroyed vehicle with its weapon as the `OpenBF2VehicleDestroyed` event and every kill with its weapon,
  headshot, distance, positions and wallbang/ricochet marks as `OpenBF2PlayerKilled`.
- **Name tags and world icons**: Name tags are sharp SDF text at sizes 8, 12 or 16, crowded names
  stack in three lanes, and there can be more than 64 player tags. Icons and flag distances are sized
  and placed by `openbf2.hud.3d.nametag.*`, `openbf2.hud.3d.flag.*`, `openbf2.hud.3d.miscicons.*`,
  `openbf2.hud.3d.iconScale` and `openbf2.hud.3d.iconFollowHud`.
  Needs client files in the mod: `openbf2_nametag.fx` (shader archive), the `ingameChatFontSdf_*` fonts and,
  optionally, `Nametag/openbf2_ranks.dds`; they are not in this repository.
- **Name indent fix**: Chat and kill feed lines show a player without a clan tag without the leading
  space the server puts in front of the name.
- **Scoreboard letters fix**: Letters such as `ø` and `Æ` are no longer squeezed or cut in narrow
  list cells like the scoreboard. Their glyph size and kerning are now looked up correctly.
- **SDF outline text**: Fonts named `...Sdf_<size>.dif` are drawn as signed-distance-field text with
  a smooth outline in one pass. The mod supplies those fonts, the HUD scripts that use them and a
  `PortedMenuShader.fx` with the two SDF passes.
- **Red blood**: Tints the puffs from bullet and knife hits on soldiers red, without changing
  damage or any other effect. It is on by default; `openbf2.effects.redblood 0` turns it off. Body
  hits give a light pink mist and head hits a pinker one. The colours, extra effect templates and the
  knife-to-vest swap are `openbf2.effects.redblood.*` settings, which a mod can keep in
  `settings/openbf2-blood.con`.
- **Ground blood**: Hits on soldiers leave blood stains on the terrain, and dead bodies get a slowly
  growing blood pool. `openbf2.effects.groundblood 0/1/2` turns it off, shows stains only, or stains and
  pools; `openbf2.effects.groundblood.*` tunes it. A pool stops growing when the body
  despawns or is revived. Only the client needs it, so it works on vanilla
  servers.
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
  cover records and out-of-range map lookups. Each time a bot AI guard acts, it writes a report to `mods/<mod>/Logs/plsfix.log`.
- **Admin free camera**: A dead or not yet spawned player listed in the server setting
  `openbf2.sv.adminFreecam "Name1;Name2"` or `openbf2.sv.admins` (dedicated server) can turn a free flying camera on and off
  with the client command `openbf2.freecam`. The mouse wheel changes the speed, and the spawn menu stays
  closed until you open it. Server and client both need this; retail clients can still join but cannot
  use it.
- **Admin third person**: Players listed in the server setting `openbf2.sv.admins "Name1;Name2"` (or
  `openbf2.sv.adminThirdPerson`, for this feature only) can use the normal camera keys (C, F9-F12) on
  foot, which retail ignores there. The client command `openbf2.thirdperson` switches between first
  person and the chase camera. It needs `sv.allowExternalViews 1`, and empty lists (the default) keep
  retail behaviour.
- **Hit registration**: The client command `openbf2.effects.bloodSync 0|1|2` (default 2) tests your hits
  against the soldier as drawn and shows blood and flinch when the server confirms the hit; 0 is retail.
  A dedicated server turns on its part with `openbf2.sv.netProfile openbf2` (default `retail`) in
  `mods/<mod>/settings/openbf2-serversettings.con`: hit details, server-side real shots for other
  shooters' tracers (`openbf2.sv.realShots`, `openbf2.sv.hitDetailsToOthers`), latency compensation and
  faster network sending (`openbf2.sv.net*`). The extra messages go only to OpenBF2 clients, so retail
  clients still work; both server and client need this for the full effect.
- **AI bot commander**: In co-op (`gpm_coop`) a bot takes a team's commander seat at round start, and the
  strategic AI keeps commanding through it; its orders go out as radio messages in the bot's name. A human
  who applies for commander or starts a mutiny takes the seat at once. It is off by default:
  `openbf2.sv.ai.botCommander 1` (or `.t1` / `.t2` for one team) turns it on, and
  `openbf2.sv.ai.botCommander.*` tunes which bots want the seat: by default one weighted draw decides among the bots. Only the server needs it.
- **Flyby radius**: The server decides how many metres from a soldier a passing bullet plays the flyby
  sound (`openbf2.sv.flyBy.radius`, default 2, 0 turns it off) and sends it to OpenBF2 clients on the OpenBF2
  channel. `openbf2.flyBy.fromHead 1` on the client measures from the camera instead of the soldier origin.
  Tracer rounds no longer play the flyby sound twice. Retail clients and servers are unaffected.
- **Tank wheel speed**: Wheels and tank tracks no longer spin faster than the vehicle moves on the client
  (retail turned them again in every prediction replay, about 1.5 times too fast at 30 Hz). Only the drawn
  wheel changes, nothing is sent over the network, and there is nothing to configure. Tested at 120 Hz so far,
  not yet at 30 Hz.
- **Suppression**: Bullets that pass close to a soldier and close explosions fill a meter, and the victim gets a
  blurred tunnel view and a sound that grow with it. Both the server and the client need it, plus suppression
  values on the weapons in the mod data (`mods/lauvhjells`); it uses OpenBF2 channel 7, message 8. Tune it with
  `openbf2.sv.suppression.fillScale` and `openbf2.suppression.*` ([guide](docs/suppression.md)).
- **Gunner hitbox**: On a server, soldiers in seats without their own collision part (for example the DPV .50 cal and the
  Nanjing cupola) can now be hit; retail lets bullets pass through them. `openbf2.sv.gunner.seatchainfix 0`
  gives the retail behaviour, and `openbf2.sv.gunner.spawnprotection 0` removes spawn protection for seated
  soldiers. Only the server needs it.
- **Ricochets**: A bouncing round loses speed and damage, and bullets get a chance to bounce per surface material. The
  server sets it with `openbf2.sv.ricochet.*` and sends the values to OpenBF2 clients on the OpenBF2 channel.
  A retail fix also stops a ricochet from leaving into the surface it bounced off.
- **Flag icon height**: The control point icon now stands above the highest point of the flag, so a raised flag no longer covers
  it. Client only.
- **Chat font size**: `openbf2.hud.chatFontSize 8/12/16` changes the size of the chat and kill feed text; rows, the Say box and
  rank icons follow. It needs the matching `_8` and `_16` font files in the mod and only the client needs
  it. 12, the default, is retail.
- **Prone get-up fix**: Getting up from prone no longer flashes the new pose for a moment before the animation starts.
  `openbf2.anim.proneTransitionFix 0` (client) or `openbf2.sv.anim.proneTransitionFix 0` (server) gives the
  retail behaviour.
- **Squad leader speaker marker**: After a squad leader takeover, the speaker marker on the minimap and spawn map no longer keeps the leader
  icon on the old leader. Client only.
- **Vehicle physics distance**: Retail stops wheel collision and friction on the client about 25 m from the camera,
  so the wheels of a distant vehicle keep their last speed and direction. `openbf2.physics.vehicleDistanceScale`
  multiplies that limit (1 = vanilla, 2 or 4 = further, 0 = no limit). Higher values cost client CPU time.
- **HUD logic fixes**: A human can take the squad lead from an AI leader, only one leader flag remains, and the
  friendly commander is yellow in name tags, lists and chat. Passengers show their vehicle icon, a picked player
  blinks on the map, and resigning as commander no longer fires the weapon. Squad 7-9 leader icons need an
  `Objects2.dds` in your own client archive, which is not in this repository.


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
