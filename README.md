You may pick and choose, copy wholesale, build upon, tear down, reorganize and do whatever you want with the feature/fix branches I provided here. If you do something cool, let me know, I'd love to see it, and my ego would love a small 'credits' mention in the fine print if anything I do turns into some small part of your project.

I share this for the love of the game, quite literally and the BF2 modding community as a whole

# OpenBF2

## PiP sniper scope branch (experimental)

This branch adds a picture-in-picture (PiP) sniper scope to `bf2ce-base`. When you aim down a listed scope, only the lens zooms: the world outside it stays at your normal field of view and the weapon stays in your hands. The engine draws the world a second time with a narrow camera and puts that picture on a disc at the eyepiece, with an optional scope shadow, lens filter presets, and nametags that follow the lens. Weapons get a lens through one console list, `openbf2.renderer.pipScopeWeapons` (default `sasrif_fn2000=0.3`); every other weapon zooms as in retail. It is client only and off by default: type `openbf2.renderer.pipScope 1` in the console to try it.

**Multithreading is required.** The lens is a second world picture in every zoomed frame, so it is only playable with the `bf2ce-base` multithreading on (`openbf2.mt.lensRing 1`, the default): about 0.4 ms extra per frame there, against about three times the frame time without it. This branch has not been built or played in this exact form yet.

- **[PiP scope: every switch, the multithreading part and measured cost](docs/pip-scope.md)**
- **[Tutorial: turn it on, add a weapon, shadow, filter, nametags](docs/tutorial-pip-scope.md)**
- **Example files were added so you can see what a PiP setup should look like:** [examples/pip-scope/](examples/pip-scope/README.md) (client settings lines and the F2000 zoom block). They are documentation only.

---

## BF2CE features

This branch is the BF2CE base: kr4uzi's rebuild plus a fixed set of client, server and network improvements.
Every feature has a page and a tutorial. Start with the [BF2CE overview](docs/bf2ce/README.md).

| Feature | Page | Tutorial |
| --- | --- | --- |
| Tick rate (30, 60, 120, 240, 480) | [tickrate](docs/bf2ce/tickrate.md) | steps inside the page |
| Hit registration | [hit registration](docs/bf2ce/hit-registration.md) | [tutorial](docs/bf2ce/tutorial-hit-registration.md) |
| Tracers | [tracers](docs/bf2ce/tracer-speed.md) | [tutorial](docs/bf2ce/tutorial-tracer-speed.md) |
| Multithreading | [multithreading](docs/bf2ce/multithreading.md) | [tutorial](docs/bf2ce/tutorial-multithreading.md) |
| Finer mouse steps | [finer mouse steps](docs/finer-mouse-steps.md) | guide and test list in the same page |
| Raw Input mouse | [raw mouse input](docs/raw-mouse-input.md) | guide and test list in the same page |
| HUD pointer | (see tutorial) | [tutorial](docs/bf2ce/tutorial-hud-pointer.md) |
| Client console object `openbf2` | [console object](docs/bf2ce/client-console-object.md) | [tutorial](docs/bf2ce/tutorial-client-console-object.md) |
| Crash and bug fixes | [crash and bug fixes](docs/bf2ce/crash-and-bug-fixes.md) | [tutorial](docs/bf2ce/tutorial-crash-and-bug-fixes.md) |
| OpenAL Soft and HRTF | [OpenAL Soft and HRTF](docs/bf2ce/openal-soft-hrtf.md) | [tutorial](docs/bf2ce/tutorial-hrtf.md) |
| Prone get-up fix | [prone get-up](docs/bf2ce/prone-get-up.md) | [tutorial](docs/bf2ce/tutorial-prone-get-up.md) |
| Client settings file | [client settings file](docs/bf2ce/client-settings-file.md) | [tutorial](docs/bf2ce/tutorial-client-settings-file.md) |
| Use BF2CE in another mod | [use in another mod](docs/bf2ce/use-in-another-mod.md) | (same page) |

General tutorials: [settings files](docs/bf2ce/tutorial-settings-files.md), [running a server](docs/bf2ce/tutorial-running-a-server.md).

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
