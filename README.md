You may pick and choose, copy wholesale, build upon, tear down, reorganize and do whatever you want with the feature/fix branches I provided here. If you do something cool, let me know, I'd love to see it, and my ego would love a small 'credits' mention in the fine print if anything I do turns into some small part of your project.

I share this for the love of the game, quite literally and the BF2 modding community as a whole

# OpenBF2

## Vehicle physics distance (BF2CE branch)

This branch is based on kr4uzi's fork. Retail Battlefield 2 stops collision and friction on the client for
vehicles far from the camera. The limit is about 25 m, and more with a long view distance or with zoom. The wheels
of such a vehicle keep their last speed and direction, also when it stops or reverses. The new client setting
`openbf2.physics.vehicleDistanceScale` multiplies that limit. The default 1 is vanilla. A higher value costs client
CPU time, because more vehicles are simulated. One machine measured about 118 fps at 25 m, 109 fps at 50 m and
62 fps with no limit (not the same places on the map).

### How to use it

Type the command in the client console. Without a value it reads the setting. Both print one line, for example
`vehicleDistanceScale 2: retail limit 25 m, limit now 50 m`.

| Command | What it does |
|---|---|
| `openbf2.physics.vehicleDistanceScale 1` | Vanilla limit (default). |
| `openbf2.physics.vehicleDistanceScale 2` | Twice the limit. |
| `openbf2.physics.vehicleDistanceScale 4` | Four times the limit. |
| `openbf2.physics.vehicleDistanceScale 0` | No limit. Costs the most CPU time. |

Values meant for a graphics menu are 0.5, 1, 2, 4 and 10. A build that loads
`mods/<mod>/settings/openbf2-clientsettings.con` also takes the same line there.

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
