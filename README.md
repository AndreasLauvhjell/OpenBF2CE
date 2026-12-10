## Smooth HUD pointer (BF2CE branch)

This branch is based on [kr4uzi's fork](https://github.com/Kr4uzi/OpenBF2) of OpenBF2. Battlefield 2 moves the in-game pointer (spawn screen, commander map, radio menus, TV missile cross) once per simulation tick, so it steps at 30 Hz. On this branch the pointer moves every rendered frame, with the same sensitivity, inversion and limits as before. By default one mouse count also moves the pointer one screen pixel at any resolution, so it stays precise at 1440p and 4K; this is slower than retail. The Flash menus use the Windows cursor and are not affected. Only the client changes, so it works on retail servers.

### How to use it

| Command | Values | Default | What it does |
|---|---|---|---|
| `openbf2.hud.pointer.perFrame <0/1>` | 0 or 1 | 1 | 1 moves the pointer every frame; 0 is retail, once per tick |
| `openbf2.hud.pointer.screenPixels <0/1>` | 0 or 1 | 1 | 1: speed 1.0 is one screen pixel per mouse count; 0: retail travel |
| `openbf2.hud.pointer.speed <factor>` | 0.05 to 10 | 1.0 | Speed factor on top of the mode above |

While `perFrame` is 1, a gamepad mapped to the look axes does not move the HUD pointer.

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
