# Modern menu (RmlUi)

See also: [modding tutorial](../../../../docs/modern-menu-modding.md) (how to change the pages, step by step).

## Key facts / Quick start

### HOT RELOAD: save the file, see the change

- **Loose page files reload live.** Save a `.rml` or `.rcss` file and the menu shows it in about 1 second.
- No restart. No build. Only for loose files (not for a zip).
- Zip files need a game restart. `openbf2.menu.zipOnly 1` turns hot reload off.

Try it in 3 steps:
1. Start the game with `openbf2.menu.modern 1` and open `<game folder>/mods/<mod>/ModernMenu/menu.rcss`
   (copy it from `ModernMenu/` beside `BF2.exe` first) in a text editor.
2. Change a colour, for example `#fcc425` to `#ff0000`, and save.
3. Look at the game: the colour has changed. Nothing else to do.

### Where the files are

| What | Where |
|---|---|
| Source in the repo (edit and commit these) | `Code/BF2/Menu/Modern/pages/` |
| Made by the build, loose | `bin_client/ModernMenu/` beside `BF2.exe` |
| Made by the build, zip | `bin_client/modern_menu_client.zip` (files at the zip root) |
| Your own loose files (per mod) | `mods/<mod>/ModernMenu/` |
| Your own zip (per mod) | `mods/<mod>/modern_menu_client.zip` and this line in the mod's `ClientArchives.con`: `fileManager.mountArchive modern_menu_client.zip ModernMenu` |

```
<game folder>/
  BF2.exe                       (bin_client/)
  ModernMenu/                   default pages, loose, hot reload
  modern_menu_client.zip        the same pages, zipped
  mods/<mod>/
    ModernMenu/                 your loose pages, hot reload (wins over everything)
      mainmenu.rml  loading.rml  endofround.rml  menu.rcss
    modern_menu_client.zip      or your zipped pages (mounted in ClientArchives.con)
    ClientArchives.con
    settings/openbf2-clientsettings.con
```

### Zip or loose folder: your choice

- Both work. Use one or both.
- A loose file wins over the same file in the zip, file by file.
- A mod owner who wants zip only sets `openbf2.menu.zipOnly 1`.

A replacement for the Flash menus, drawn by [RmlUi](https://github.com/mikke89/RmlUi) with a
Direct3D 9 renderer. Windows client only. Off by default.

It has a main menu (profile, online account, singleplayer, multiplayer with server browser, video,
audio, game and control settings, key bindings, statistics, unlocks, awards, leaderboard, demos, mods, resume,
disconnect, quit), a loading page with the Join button and an end-of-round page (winner and scores).

Not there: a friends list (this engine has none; the Flash lists are empty too) and the detailed
statistics views of the Flash pages (per weapon, vehicle and map).

### Server list

Internet, LAN, History and Favourites. Search (name, map, mode, mod), a ping limit and filters for
full, empty, locked and not favourite servers; the list shows at most 200 rows. A click on a row asks
that server for its details (map picture, rules, players) and offers "Add to favourites". Favourites
are the list in the player's profile, the same one the Flash menu uses. The engine's server query
waits for the answer: a server that is off makes the menu stand still for a few seconds.

### Menu timing

Retail waits 2 s after the menu key before it builds the menu, and lets Escape close it only after
more than 3 s. These switches change that:

| Value | Default | Effect |
|---|---|---|
| `openbf2.menu.creditsPhotoSeconds` | 0.8 | seconds between two new photos in the credits |
| `openbf2.menu.zipOnly` | 0 | 1 = read the pages only from a mounted zip, never from a loose folder |
| `openbf2.menu.leaderboardScroll` | 1 | leaderboard: one list that grows while scrolled (0 = pages) |
| `openbf2.menu.openDelay` | 0 | seconds between the menu key and the menu (retail 2) |
| `openbf2.menu.closeDelay` | 0.5 | seconds before Escape can close the menu again (retail 3) |

Both also apply to the Flash menu. The engine still loads `SwiffPlayer.dll` and `mainMenu.swf` on
every open, also with the modern menu. `menutiming.log`, beside `modernmenu.log`, has one line
per opened menu: menu key to start of the menu, start to first drawn frame.

### Controls page

As in the Flash menu, the page edits copies of the control maps. `Apply` makes them the maps in use
and saves the profile; `Revert`, or opening the page again, drops them. To bind a key, click the key
of an action and then press a key or a mouse button. The game waits at most 10 seconds and does not
draw meanwhile. `Esc` removes the binding. A key that another action uses is refused.

Buttons that cannot be undone (delete a demo, activate a mod, unlock a weapon, reset the controls)
ask with a second click.

## Use

Console, or a line in `mods/<mod>/settings/openbf2-clientsettings.con`:

    openbf2.menu.modern 1

`0` is the Flash menu (default). Without a logged in profile the modern menu shows its profile page.
The console sets the value back to 0.

A new value from the console is used the next time the menu is drawn. The environment variable
`OPENBF2_MODERN_MENU` (1 or 0) sets the value at start, after the settings file.

## Pages

The files are `mainmenu.rml`, `loading.rml`, `endofround.rml` and `menu.rcss`. Each file is taken from the
first of these places that has it:

1. `<mod>/ModernMenu/` (loose folder of the active mod),
2. `ModernMenu/` beside `BF2.exe` (copied there by the build),
3. `ModernMenu/` in the game's file system, for example a client zip that `ClientArchives.con` mounts
   with `fileManager.mountArchive modern_menu_client.zip ModernMenu`. The build writes this zip beside
   `BF2.exe`; its files sit at the zip root.

A changed loose file is loaded again within one second (live reload). Zip files are not watched.
`openbf2.menu.zipOnly 1` ignores every loose folder; a mod owner sets it in
`mods/<mod>/settings/openbf2-clientsettings.con`. The log says where each page came from.
Extra fonts (`ModernMenu/fonts/*.ttf`) and `background.mp4/.wmv` are read from loose folders only. Images: png, jpg, tga, dds, from the page folder, or
`game:<path>` for a file of the game and its archives (for example
`game:Menu/External/FlashMenu/images/ranks/front/rank_3.png`).

The pages follow the look of the retail Flash menu. The menu draws in a centred 4:3 area; sizes in
`dp` are pixels of a 768 line screen (the retail 1024x768 layout) and scale with the video mode.

An `onclick` can hold several commands separated by `;`. After a login no tab and no page is chosen.
Text on buttons is the yellow #fcc425. The login page has "Remember password", which saves or clears
the password of an online profile as the Flash menu does.

### Background, sound and music

Behind the main menu (not over a running game) a movie plays: `background.mp4` or
`background.wmv` in the page folder (decoded with Windows Media Foundation, without sound), else
the retail `Movies/menu_loggedin.bik` of the mod or of `mods/bf2`. The page's `body` then has the
class `video`; give it a transparent background to see the movie.

Buttons play `toggleFieldPress` on hover and `buttonPress` on click (names from
`Menu/MenuSounds.con`). `sound="name"` on a button replaces the click sound. The menu music is the
engine's and is not changed.

Messages from the engine and from RmlUi go to `modernmenu.log` beside `BF2.exe`, or to the file in
`OPENBF2_MODERN_MENU_LOG`. If the pages or
the fonts cannot be loaded, the Flash menu is shown.

### Commands for `onclick`

| Command | Effect |
|---|---|
| `quit` | leave the game program |
| `resume` | close the menu (in a game) |
| `disconnect` | leave the running game |
| `join` | join the address of the Connect to IP dialog |
| `startbattle` | start the map chosen on the singleplayer page against bots |
| `show <id>` | open or close the element with class `panel` and this id |
| `classic` | back to the Flash menu |
| `reload` | load the pages again |

### Ids that the code fills

The ids and page commands are listed in `docs/modern-menu-modding.md`.
`body` gets the class `ingame` while a game is running.
Loading page: `server`, `file`, `percent`, `bar_fill` (its width).
Panels of the main menu are elements of class `panel`; `onclick="show <id>"` opens one. An element
with `setting="group.name"` inside a panel with `settings="group"` is filled with that setting
(`select`, range input or checkbox); `apply <id>` writes what was changed, `revert <id>` reads again.
The setting names are in `ModernMenuData.cpp`. The panel `unlocks` is the BFHQ kit page. `confirm <command>`
runs the command on the second click.
The `body` has the class `loggedout` without a profile, and `ready` on the loading page when the
game can be joined.

End of round: `winner`, `map`, `team1name`, `team2name`, `team1`, `team2` (rows of class `row`,
the local player also `local`).

## Code

| File | Contents |
|---|---|
| `ModernMenuUi.h` | the only border between engine (C++14) and RmlUi (C++17) |
| `ModernMenuUi.cpp` | documents, commands, input, live reload |
| `ModernMenuRenderer.*` | `Rml::RenderInterface` for Direct3D 9, fixed function |
| `ModernMenuVideoFile.*` | Media Foundation movie into a texture |
| `ModernMenuData.*` | Settings, server browser, profiles |
| `ModernMenuExtras.cpp` | Key bindings, online accounts, countries, demos, mods, unlocks, microphone test |
| `ModernMenuStats.cpp` | Statistics, leaderboards and awards of the BFHQ pages |
| `ModernMenuBridge.*` | `ISwiffHost` calls, console value, hooks |
| `ModernMenu.cmake` | FreeType, RmlUi, client switch `BF2_MODERN_MENU`, page copy |
| `../../RendDX9/ModernMenuDevice.cpp` | exports: the D3D9 device and the Bink player for the executable |

Not supported by the renderer: clip masks (rounded clipping), layers, filters and shaders.

- `ModernMenuPlay.cpp`: games on this computer (create game, instant battle), the command line's join
  or host request, disconnect reasons and the loading screen's texts.
- `Code/Tests/ModernMenu/`: user journeys through the pages, run outside the game with mock data.

## Architecture

- The game thread calls the menu through `ModernMenuBridge.cpp` in place of the Flash host. The bridge
  owns the page files, the settings and the engine calls.
- `ModernMenuUi.h` is the only border between the engine (C++14) and RmlUi (C++17). The engine side
  implements `Backend`; `ModernMenuUi.cpp` holds the documents and the commands.
- Drawing: `ModernMenuRenderer.*` is an `Rml::RenderInterface` for Direct3D 9 (fixed function). It uses
  the game's own device, which `RendDX9.dll` exports (`ModernMenuDevice.cpp`).
- Files: `PageFiles` in `ModernMenuUi.cpp` is the RmlUi file interface (order above). Pictures and
  game text come from the game's own file system (`game:<path>`): the menu does not ship EA's files.
  Fonts are made at run time from the outlines in the retail `mainMenu.swf`.
- Libraries: RmlUi 6.3 (MIT) and FreeType 2.14.3 (FreeType License), both under `Code/BF2/External/`
  with their licence files; see `Code/BF2/External/README.md`.

## Known gaps

From the comparison with the retail Flash menu (the full list is in the project's visual-parity notes):
no Play Now button (Join and Disconnect are own buttons); PunkBuster is only a notice; the rent-server
dialog only logs; no Forgot-password and Falcon pages; Compare shows the player that was clicked;
awards only of the running mod; no jump to a typed rank; no briefing tab or round table at the end of a round.
Status: built for x86 and x64 and tested with the journeys outside the game; not fully tested in
a running game.

## Later requirement

The menu draws in a centred 4:3 area (letterbox). This is temporary. It must later fill any aspect
ratio (4:3, 16:10, 16:9, 21:9, 32:9) and stay sharp at any resolution up to 4K.
