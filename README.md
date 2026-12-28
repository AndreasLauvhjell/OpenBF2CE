You may pick and choose, copy wholesale, build upon, tear down, reorganize and do whatever you want with the feature/fix branches I provided here. If you do something cool, let me know, I'd love to see it, and my ego would love a small 'credits' mention in the fine print if anything I do turns into some small part of your project.

I share this for the love of the game, quite literally and the BF2 modding community as a whole

# OpenBF2

Modern menu docs: [modding tutorial](docs/modern-menu-modding.md) · [menu README](Code/BF2/Menu/Modern/README.md)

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

## Branch: experimental/ce/feature/menu-rmlgui-rewrite

This branch is an experiment. It is based on the kr4uzi fork and needs no other branch. It draws the
main menu, loading and end-of-round screens with RmlUi (Direct3D 9) instead of Flash, and it looks as
close to the retail menu as possible. The new menu has profiles, a server list with search, filters,
details and favourites, settings, key bindings, statistics with pictures, leaderboard, demos and mods.
Build the client as usual; the build copies the pages beside `BF2.exe` and packs `modern_menu_client.zip`.
Turn it on with `openbf2.menu.modern 1` (default 0 = Flash menu) in
`mods/<mod>/settings/openbf2-clientsettings.con` or in the console.
Other switches: `openbf2.menu.zipOnly` (read the pages only from a mounted zip), `openbf2.menu.leaderboardScroll`,
`openbf2.menu.openDelay`, `openbf2.menu.closeDelay` (the menu opens without the retail 2 s and 3 s waits)
and `openbf2.menu.creditsPhotoSeconds`. Status: tested outside the game with scripted user journeys; not
yet fully tested in a running game.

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
