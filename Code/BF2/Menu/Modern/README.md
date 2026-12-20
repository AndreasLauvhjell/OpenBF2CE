# Modern menu (RmlUi)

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
The button "Classic menu" sets the value back to 0.

A new value from the console is used the next time the menu is drawn. The environment variable
`OPENBF2_MODERN_MENU` (1 or 0) sets the value at start, after the settings file.

## Pages

The files are `mainmenu.rml`, `loading.rml`, `endofround.rml` and `menu.rcss`. The game takes them from
`<mod>/ModernMenu/` when that folder has a `mainmenu.rml`, else from `ModernMenu/` beside
`BF2.exe` (copied there by the build). A changed file is loaded again within one second.
Extra fonts: `ModernMenu/fonts/*.ttf`. Images: png, jpg, tga, dds, from the page folder, or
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
| `join` | join the address in the element with id `address` |
| `singleplayer <n>` | start single-player row `n` |
| `show <id>` | open or close the element with class `panel` and this id |
| `classic` | back to the Flash menu |
| `reload` | load the pages again |

### Ids that the code fills

Main menu: `player`, `message`, `levels` (one button per single-player row).
`body` gets the class `ingame` while a game is running.
Loading page: `server`, `file`, `percent`, `bar_fill` (its width).
Panels of the main menu are elements of class `panel`; `onclick="show <id>"` opens one. An element
with `setting="group.name"` inside a panel with `settings="group"` is filled with that setting
(`select`, range input or checkbox); `apply <id>` writes what was changed, `revert <id>` reads again.
The setting names are in `ModernMenuData.cpp`. Other ids: `profiles`, `loginpassword`, `profilename`,
`servers`, `browsing`, `password`, `address`, `stats`, `bindings`, `demolist`, `bookmarklist`,
`download`, `modlist`, `unlocklist`, `awardlist`, `onlineid`, `onlinepassword`, `onlineremember`,
`search`, `maxping`, `details`, `leaders`, `newnick`, `newemail`, `newpassword`, `newpassword2`, `newcountry`, `newremember`. The panels
`controls`, `demos`, `mods`, `unlocks`, `awards`, `leaderboard` and `statistics` are filled when they open, so keep
those ids. Page commands: `browse internet|lan|history|favourites`, `joinselected`, `join`,
`preset 0|1|2`, `controlmap <name>`, `create`, `logout`, `joingame`, `loginonline`, `createonline`,
`resetcontrols`, `canceldownload`, `favourite`, `filter full|empty|password|favourites`,
`board 0|2|3`. `confirm <command>` runs the command on the second click.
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
| `ModernMenuData.*` | Settings, server browser, profiles, statistics |
| `ModernMenuExtras.cpp` | Key bindings, online accounts, demos, mods, unlocks, awards |
| `ModernMenuBridge.*` | `ISwiffHost` calls, console value, hooks |
| `ModernMenu.cmake` | FreeType, RmlUi, client switch `BF2_MODERN_MENU`, page copy |
| `../../RendDX9/ModernMenuDevice.cpp` | exports: the D3D9 device and the Bink player for the executable |

Not supported by the renderer: clip masks (rounded clipping), layers, filters and shaders.

- `ModernMenuPlay.cpp`: games on this computer (create game, instant battle), the command line's join
  or host request, disconnect reasons and the loading screen's texts.
- `Code/Tests/ModernMenu/run-journeys.cmd`: [TEMP] user journeys through the pages, outside the game.
