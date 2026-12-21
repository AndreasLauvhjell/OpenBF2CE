# OpenBF2

Modern menu docs: [modding tutorial](docs/modern-menu-modding.md) · [menu README](Code/BF2/Menu/Modern/README.md)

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
and `openbf2.menu.creditsPhotoSeconds`. **Where the pages are:** source `Code/BF2/Menu/Modern/pages/`; in the game loose in `mods/<mod>/ModernMenu/` or in
`ModernMenu/` beside `BF2.exe`, or in `modern_menu_client.zip` (mounted in `ClientArchives.con`). Zip or open folder
is your choice. **Loose files hot reload**: save the file and the menu changes within about a second.
Status: tested outside the game with scripted user journeys; not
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
