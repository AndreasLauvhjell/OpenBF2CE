# Modern menu (RmlUi)

A replacement for the Flash menus, drawn by [RmlUi](https://github.com/mikke89/RmlUi) with a
Direct3D 9 renderer. Windows client only. Off by default.

It has a main menu (profile, singleplayer, multiplayer with server browser, video, audio, game and
control settings, statistics, resume, disconnect, quit), a loading page with the Join button and an
end-of-round page (winner and scores). Still in the Flash menus (button "Classic menu"): key bindings,
online account creation, demo and mod pages, friends and unlocks.

## Use

Console, or a line in `mods/<mod>/settings/openbf2-clientsettings.con`:

    openbf2.menu.modern 1

`0` is the Flash menu (default). The modern main menu takes over only when a profile is logged in;
log in with the Flash menu first. The button "Classic menu" sets the value back to 0.

A new value from the console is used the next time the menu is drawn. The environment variable
`OPENBF2_MODERN_MENU` (1 or 0) sets the value at start, after the settings file.

## Pages

The files are `mainmenu.rml`, `loading.rml`, `endofround.rml` and `menu.rcss`. The game takes them from
`<mod>/ModernMenu/` when that folder has a `mainmenu.rml`, else from `ModernMenu/` beside
`BF2.exe` (copied there by the build). A changed file is loaded again within one second.
Extra fonts: `ModernMenu/fonts/*.ttf`. Images: png, jpg, tga, dds.

Sizes in `dp` are for a 1080 line screen and scale with the video mode.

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
`servers`, `browsing`, `password`, `address`, `stats`. Page commands: `browse internet|lan`,
`joinselected`, `join`, `preset 0|1|2`, `controlmap <name>`, `create`, `logout`, `joingame`.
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
| `ModernMenuBridge.*` | `ISwiffHost` calls, console value, hooks |
| `ModernMenu.cmake` | FreeType, RmlUi, client switch `BF2_MODERN_MENU`, page copy |
| `../../RendDX9/ModernMenuDevice.cpp` | exports: the D3D9 device and the Bink player for the executable |

Not supported by the renderer: clip masks (rounded clipping), layers, filters and shaders.
