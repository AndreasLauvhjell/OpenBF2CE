You may pick and choose, copy wholesale, build upon, tear down, reorganize and do whatever you want with the feature/fix branches I provided here. If you do something cool, let me know, I'd love to see it, and my ego would love a small 'credits' mention in the fine print if anything I do turns into some small part of your project.

I share this for the love of the game, quite literally and the BF2 modding community as a whole

# OpenBF2

## Branch: larger terrain and more ground textures (experimental)

This branch is a personal-mod experiment on top of `kr4uzi-fork`. It is not retail-faithful. It is not built or tested yet.

- **Larger terrain.** New editor levels can have 2048 or 4096 cells per side. A level can be up to 8192 m
  (4096 cells at 2 m, or 4096 m at 1 m). Above 1024 cells the editor writes `terraindata.raw` version `0x101A`
  (32-bit culler indices) and needs the x64 editor. Levels up to 1024 cells are written as before.
- **Twelve ground textures.** A level can use up to 12 detail textures instead of 6, in up to four detail maps.
  The editor panel and console accept layers 1-12. The 12-texture format is written only when texture 7 or higher is painted.
- **Compatibility.** The retail client cannot load a level that uses either feature. Dedicated servers do not read `terraindata.raw`.
- **Debug log.** `[TEMP]` `BF2_LOG_LARGEMAP=<file>` writes three lines per terrain load.
- **Not done.** Less than 1 m per cell (the scale is truncated to a whole number in several places), terrain streaming, and sizes above 4096 cells.

Details: [docs/large-terrain.md](docs/large-terrain.md).

### How to use it

1. Build the x64 editor and the x64 client (and the x86 server) from this branch. The game and the editor must come from the same build.
2. Start the x64 editor. For a test of the twelve textures, start it with editable terrain (`+editableTerrain 1`).
3. `File > New level`: choose size 4096 and scale 1 (4096 m) or scale 2 (8192 m), low resolution 256.
4. Add at least one control point and two spawn points for it (Gameplay), then save.
5. For more than six textures, set detail textures on layers 7-12 in the ground properties, paint them, merge, save.
6. In the editor console run `EditorLevel.pack mods/bf2pack`, then close the editor.
7. Copy the packed level to a mod's `Levels` folder, start the server and join with the x64 client.
8. Optional: set the environment variable `BF2_LOG_LARGEMAP=<file>` to log each terrain load.

Test plan and open risks (memory use of editable terrain at 4096 cells, bot navmesh, overgrowth, minimap):
`docs/large-terrain.md`.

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
