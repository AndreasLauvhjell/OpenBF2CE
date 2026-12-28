You may pick and choose, copy wholesale, build upon, tear down, reorganize and do whatever you want with the feature/fix branches I provided here. If you do something cool, let me know, I'd love to see it, and my ego would love a small 'credits' mention in the fine print if anything I do turns into some small part of your project.

I share this for the love of the game, quite literally and the BF2 modding community as a whole

## Red blood (BF2CE branch)

This branch is based on [kr4uzi's fork](https://github.com/Kr4uzi/OpenBF2) of OpenBF2. Bullet and knife hits on soldiers make a red mist instead of the retail puff: a light pink mist for body, limb and vest hits and a pinker one for head hits. Only the colour of the existing hit effects changes; damage and every other effect stay the same. The change is client-only and nothing is sent over the network, so it works on retail servers.

### How to use it

Red blood is on by default. The settings take effect at once. Type them in the in-game console, or put them in `mods/<mod>/settings/openbf2-blood.con` so the mod keeps them.

| Command | Values | What it does |
|---|---|---|
| `openbf2.effects.redblood <0/1>` | 0 or 1 | Turns red blood off or on (default 1); 0 restores the original colours |
| `openbf2.effects.redblood.bodyColorStart <r/g/b>`, `bodyColorEnd <r/g/b>` | 0..1 each | Mist colour for body, limb and vest hits |
| `openbf2.effects.redblood.headColorStart <r/g/b>`, `headColorEnd <r/g/b>` | 0..1 each | Mist colour for head hits |
| `openbf2.effects.redblood.extraBodyTemplates <names>`, `extraHeadTemplates <names>` | template names | More effect templates to tint, in addition to the four built-in ones |
| `openbf2.effects.redblood.knifeVest <0/1>` | 0 or 1 | Plays the soldier effect for knife hits on body armour (default 1) |
| `openbf2.effects.redblood.knifeVest.attacker`, `.target`, `.slot`, `.effect` | material names, slot number, effect name | Which material cell the knife swap changes and the effect it plays |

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
