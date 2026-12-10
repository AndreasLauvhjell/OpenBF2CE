## Pixel-perfect widescreen HUD (BF2CE branch)

This branch gives mods other than vanilla `bf2` a sharp, unstretched HUD on widescreen monitors. The
retail HUD scripts are made for an 800x600 canvas, which is stretched to the window. Here the canvas
follows the window instead: it is at least 1280x720, it matches the window's aspect, and at 1440p
and 4K every HUD unit covers a whole number of pixels, so text and icons stay crisp. The groups of the
800x600 HUD scripts are anchored to the nearest screen edges, and the crosshair, mouse pointer
bounds, minimap, hit rectangles and lock-marker labels follow the new canvas. Windows with a 4:3 or
narrower aspect keep the retail 800x600 canvas. Vanilla `mods/bf2` keeps kr4uzi's
[widescreen HUD](docs/widescreen-hud.md). The flash bang and the vehicle TV and laser screens cover the
whole canvas, the gas mask and night vision overlays keep their own shape instead of being stretched,
and chat and kill lines use the extra width. The change is client-only, Windows only, and works on
retail servers. [docs/widescreen-hud.md](docs/widescreen-hud.md) explains the details.

**How to use it**

1. Run a mod other than `bf2` in a widescreen resolution, for example 2560x1440 or 3840x2160.
2. Set the resolution before you join; the HUD size is fixed once the HUD has been built, so
   restart the client after you change the resolution.
3. Optional console settings (they take effect at once and are not saved; put a line in the mod's
   `Settings/openbf2-clientsettings.con` to keep one):
   - `openbf2.hud.maskAspect <width/height>`: shape of the gas mask and night vision overlay area,
     default 4:3 (1.3333), `0` = retail full-screen stretch.
   - `openbf2.hud.chatWidth <units>`: length of chat and kill lines. `0` = by screen shape
     (default), above `0` = that width in HUD units, below `0` = retail wrapping.
   - `openbf2.hud.halfPixel <0|1|2>`: `1` = half-pixel shift at the view scale (default, no thin
     edge stripes), `0` = retail, `2` = none.
   - `openbf2.hud.atlasInset <0|1>`: `1` keeps magnified icons from showing pixels of the
     neighbouring icon; default `0`.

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
