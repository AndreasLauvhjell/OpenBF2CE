You may pick and choose, copy wholesale, build upon, tear down, reorganize and do whatever you want with the feature/fix branches I provided here. If you do something cool, let me know, I'd love to see it, and my ego would love a small 'credits' mention in the fine print if anything I do turns into some small part of your project.

I share this for the love of the game, quite literally and the BF2 modding community as a whole

## Branch: pixel-perfect widescreen HUD

This branch is based on [kr4uzi's fork](https://github.com/Kr4uzi/OpenBF2) of OpenBF2. Mods other
than vanilla `bf2` get an unstretched HUD on a canvas that follows the window. HUD groups of the
retail 800x600 scripts are anchored to the screen edges. At 1440p and 4K every HUD unit covers a
whole number of pixels. The crosshair, pointer bounds, minimap, hit rectangles and lock-marker labels
follow the canvas. The flash bang white-out covers the whole screen, and black bars surround the
vehicle TV and laser screens and around the commander screen. Vanilla `bf2` keeps kr4uzi's [widescreen HUD](docs/widescreen-hud.md). The canvas
is Windows only, and its size is fixed once the HUD has been built. The gas mask and night vision
overlays are no longer stretched across wide screens (they are drawn in a centred 4:3 area), and chat
and kill lines are longer.

**Console commands** (type them in the in-game console; they are not saved):

| Command | Effect |
|---|---|
| `openbf2.hud.chatWidth 0` | Chat and kill line length by screen, the default: almost the whole screen width from 16:10 on when the window is taller than 1080 pixels (and on 21:9 and wider at any height), otherwise 380 HUD units. Put `openbf2.hud.chatWidth <units>` in the mod's `Settings/openbf2-clientsettings.con` to keep a value |
| `openbf2.hud.chatWidth 500` | Lines up to 500 HUD units (any value above 0) |
| `openbf2.hud.chatWidth -1` | The retail line length |
| `openbf2.hud.atlasInset 1` | HUD quads sample no further out than their atlas cell's own texels, so pixels of the neighbouring icon no longer show beside an icon at 1.5x, 2x and 3x. `0` (default) is retail. Takes effect at once |
| `openbf2.hud.halfPixel` | The half-pixel shift of HUD and menu quads: `1` half a pixel at the view's scale (default), `0` retail (half a HUD unit, only right at 1 pixel per unit), `2` none (for a renderer whose pixel centres sit at .5). Takes effect at once |
| `openbf2.hud.maskAspect` | Shows the width / height of the gas mask and night vision area |
| `openbf2.hud.maskAspect 1.3333` | 4:3, the default |
| `openbf2.hud.maskAspect 1.6667` | 5:3, for a mask texture drawn in that shape: 16:10 and wider show all of it (16:10 with bars above and below), narrower screens crop its sides |
| `openbf2.hud.maskAspect 0` | Stretched over the whole screen, as retail does |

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
