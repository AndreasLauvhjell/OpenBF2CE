# Modern menu (RmlUi)

A replacement for the Flash menus, drawn by [RmlUi](https://github.com/mikke89/RmlUi) with a
Direct3D 9 renderer. Windows client only. Off by default.

It has a main menu (singleplayer, join by address, resume, disconnect, quit) and a loading page.
Login, server browser, options, statistics, the Join button after loading and the end of a round
are still the Flash menus.

## Use

Console, or a line in `mods/<mod>/settings/openbf2-clientsettings.con`:

    openbf2.menu.modern 1

`0` is the Flash menu (default). The modern main menu takes over only when a profile is logged in;
log in with the Flash menu first. The button "Classic menu" sets the value back to 0.

A new value from the console is used the next time the menu is drawn.

## Pages

The files are `mainmenu.rml`, `loading.rml` and `menu.rcss`. The game takes them from
`<mod>/ModernMenu/` when that folder has a `mainmenu.rml`, else from `ModernMenu/` beside
`BF2.exe` (copied there by the build). A changed file is loaded again within one second.
Extra fonts: `ModernMenu/fonts/*.ttf`. Images: png, jpg, tga, dds.

Sizes in `dp` are for a 1080 line screen and scale with the video mode.

Messages from the engine and from RmlUi go to `modernmenu.log` beside `BF2.exe`. If the pages or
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

## Code

| File | Contents |
|---|---|
| `ModernMenuUi.h` | the only border between engine (C++14) and RmlUi (C++17) |
| `ModernMenuUi.cpp` | documents, commands, input, live reload |
| `ModernMenuRenderer.*` | `Rml::RenderInterface` for Direct3D 9, fixed function |
| `ModernMenuBridge.*` | `ISwiffHost` calls, console value, hooks |
| `ModernMenu.cmake` | FreeType, RmlUi, client switch `BF2_MODERN_MENU`, page copy |
| `../../RendDX9/ModernMenuDevice.cpp` | export that hands the D3D9 device to the executable |

Not supported by the renderer: clip masks (rounded clipping), layers, filters and shaders.
