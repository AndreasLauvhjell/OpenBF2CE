You may pick and choose, copy wholesale, build upon, tear down, reorganize and do whatever you want with the feature/fix branches I provided here. If you do something cool, let me know, I'd love to see it, and my ego would love a small 'credits' mention in the fine print if anything I do turns into some small part of your project.

I share this for the love of the game, quite literally and the BF2 modding community as a whole

## Rain and snow (BF2CE branch)

This branch is based on [kr4uzi's fork](https://github.com/Kr4uzi/OpenBF2) of OpenBF2. The Battlefield 2 1.50 renderer contains a working rain system, but no console command can switch it on. This branch adds the `rainManager` console object, with the names and value types that Battlefield 2142 uses. A level script or the in-game console can then make rain or snow until the next level load. Only the client changes, and nothing is sent over the network, so it works on retail servers. There is no rain sound, and roofs do not stop the drops.

### How to use it

Type the commands in the in-game console, or put them in a script and run it with `run <file>`. Set the count and the texture first; `enabled 1` starts the effect only when the count is above 0.

| Command | Values | What it does |
|---|---|---|
| `rainManager.particleCount <n>` | whole number | Number of drops or flakes |
| `rainManager.texture <path>` | texture path | Picture of one drop or flake |
| `rainManager.enabled <0/1>` | 0 or 1 | Starts or stops the effect |
| `rainManager.particleSpeed <f>` | number | Fall speed |
| `rainManager.particleVelocity <x/y/z>` | vector | Fall direction |
| `rainManager.particleSize <f>`, `particleMaxSize <f>`, `particleScale <x/y/z>` | numbers | Size of each drop |
| `rainManager.particleColor <r/g/b/a>` | vector | Colour and transparency |
| `rainManager.emitRadius <x/y/z>`, `offset <x/y/z>`, `pos <x/y/z/w>` | vectors | Size and position of the volume around the camera |
| `rainManager.fadeOutRange <f>` | number | Fade with distance |
| `rainManager.maxDeviation <x/y/z>`, `angleSpeed <x/y>` | vectors | Wind sway |
| `rainManager.lineDisplay <0/1>`, `lineLength <f>` | | Draw drops as streak lines |
| `rainManager.freeze <0/1>`, `cellDisplay <0/1>` | | Debug: freeze the drops, show the cells |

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
