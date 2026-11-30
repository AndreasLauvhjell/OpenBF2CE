## BF2CE features
In 1999 Codename Eagle was released by Refraction Games, before being acquired by Digital Illusions.
Inspired by Codename Eagle, I decided to call this repo (BF2)CE. "Codename Eagle", "Codebase Expansion" or "COOP Extended", the abbreviation can mean what you want. 
It is just a collection of stuff that I am dabbling with when it comes to the OpenBF2 project. Some fixes, some enhancements, some expansions. 
Main branch is the original OpenBF2 project, Kr4uzi-fork is the fork that seems most advanced currently and the one I use as a base until OpenBF2 becomes more mature.
OpenBF2CE is the branch I use to create my own version of BF2 I want and has most, if not all of the individual branches that also lies here.
The individual branches are fixes and features that I've made that lies individually so anyone can pick and choose if they want to adopt them. They have some prefixes, like
- retail-friendly = signifies that it's compatible with vanilla BF2 and can be used to play on retail servers or create OpenBF2 servers that accepts retail clients
- ce = signifies that it's NOT compatible with vanilla BF2

BF2CE is a combo mod based on [kr4uzi's fork](https://github.com/Kr4uzi/OpenBF2) of OpenBF2.

- **Console package**: Adds `openbf2.stats.*` overlays for network, performance, frame timing and
  audio, and `openbf2.console.*` commands to filter the chat history, save the console and define
  aliases. The console also gets Ctrl+V paste, cursor movement in the edit line and coloured errors
  and answers, and the console key no longer types its character.
- **OpenAL Soft HRTF**: Music and 2D sounds go straight to the headphones instead of being
  virtualised by HRTF. A [guide](docs/openal-soft-hrtf.md) covers HRTF and Ultra High sound quality
  on x86 and x64, and [tools/bf2ce/alsoft.ini](tools/bf2ce/alsoft.ini) turns HRTF on for headphones
  that Windows lists as speakers.

# OpenBF2

OpenBF2 reconstructs the Battlefield 2 1.50 engine from the shipped Windows and Linux
binaries. The goal is a stable & secure dedicated server, modern client(that works on modern operating systems) and proper editor.
It should be indistinguishable from retail and provide all the features retail did.

This is an independent reconstruction in progress. Parts of the engine remain incomplete;
successful compilation or a diagnostic executable does not establish a playable game.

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
