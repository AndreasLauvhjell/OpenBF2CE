# Kill feed handling: tutorial

> The file `docs/killfeed-handling/example-localization/English.utxt.example` was **ADDED by the killfeed-handling branch
> only to show how the lexicon lines should look**. The game does not load it. Copy lines from it into your own
> `English.utxt`.

This tutorial belongs to the branch `core/rt/feature/killfeed-handling`. The README has the full command list.

## Example icons (added to this branch)

The icons made by the project owner were **ADDED to this branch as examples**, so you can see them and use them. They are in
`docs/killfeed-handling/example-icons/HUD/Texture/Ingame/Killfeed/` (five 64x64 DDS files: headshot, vehicle destroyed,
vehicle explosion, wallbang, ricochet). To install them, copy that `Killfeed` folder into `HUD/Texture/Ingame/Killfeed/` of your
menu client archive (for example `openbf2_menu_client.zip`). See `docs/killfeed-handling/example-icons/README.md`.

## 1. Install

1. Use a client and a server built from this branch. A client that does not have it shows the plain retail kill feed.
2. The extras (distance, wallbang, ricochet, vehicle marks) arrive only from a server built from this branch.
   Headshot works on every server.

## 2. Lexicon lines

1. Open your mod's `localization/English.utxt` (UTF-16LE with a byte order mark).
2. Copy the lines you want from the example file. Do not copy the lines that start with `NOTE:`.
3. A line is the key, then **one space**, then the text. A TAB after the key breaks the line: the game cuts the key at the
   first space, so a TAB stays in the key, the key is not found, and the line shows grey text and no icon.
4. The section sign `§C` is a **toggle**. Close every colour span you open. `§C1001` closes the current span.
5. Which line does what:
   - `HUD_HUD_KILLEDBY_KILLS`: normal kill, `#WEAPON#` is the weapon.
   - `HUD_HUD_KILLEDBY_KILLED`: a kill without a weapon, for example a vehicle explosion.
   - `HUD_HUD_KILLEDBY_TEAMKILLS`: team kill.
   - `HUD_CHAT_YOUGOTAKILLSCORE` and `HUD_CHAT_YOUWEREKILLEDBY`: your own kills and deaths.
   - `HUD_TEXT_KILLFEED_VEHICLE_DESTROYED`: the text behind `#VEHICLE#`.
   - `HUD_TEXT_KILLFEED_VEHICLE_EXPLOSION`: the text behind `#VEHICLEEXPLOSION#`. Optional; without it the icon is used.
   - `HUD_CHAT_YOUDESTROYEDAVEHICLE`: the personal "You destroyed" line.

## 3. Icons

1. Make 48x48 or 64x64 `.dds` files with mipmaps.
2. Put them under `Menu/HUD/Texture/Ingame/Killfeed/` in your mod. This branch only ships the example icons described at the top.
3. In `Menu/HUD/HudSetup/OpenBF2/Killfeed.con` set the icon settings, for example
   `openbf2.hud.killfeed.icon.headshot Ingame/Killfeed/icon_headshot.dds`. The path is relative to `Menu/HUD/Texture/`.
   The same file can set `openbf2.hud.killfeedIcons` (0 text, 1 weapon and headshot icons, 2 headshot icon only).

## 4. Switches

Client switches are `openbf2.hud.killfeed.*`. Server switches are `openbf2.sv.killfeed.*`. A client shows a detail only
when the server sends it **and** the client switch is on. To change a server switch while the server runs:

```
rcon login admin
rcon exec openbf2.sv.killfeed.distance.show 0
```

## 5. Test lines

Join a game, open the console and run:

```
openbf2.hud.killfeed.testlines 1
```

Pages 1 to 4 show sample lines with the same lexicon keys, tokens, icons and colours as real kills. They appear only on your
own HUD; nothing is sent or counted. After you edit the lexicon, run:

```
openbf2.hud.killfeed.reloadlexicon
```

Text that is already on screen keeps its old value.

## 6. Troubleshooting

- **A line is grey and has no icons.** The key is followed by a TAB. Use one space.
- **Colours run on into the next word.** A `§C` span is not closed. Count the opens and closes.
- **No distance, wallbang or vehicle marks.** The server is not built from this branch, or its switch is off.
- **`reloadlexicon` says the file is not UTF-16LE.** Save `English.utxt` as UTF-16LE with a byte order mark.
- **An icon does not show.** Check the path in `Killfeed.con` and that the file is in the client's mod files.
