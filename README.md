You may pick and choose, copy wholesale, build upon, tear down, reorganize and do whatever you want with the feature/fix branches I provided here. If you do something cool, let me know, I'd love to see it, and my ego would love a small 'credits' mention in the fine print if anything I do turns into some small part of your project.

I share this for the love of the game, quite literally and the BF2 modding community as a whole

## Chat colour codes (BF2CE branch)

This branch lets text choose its own colour in chat, on the HUD and in menus. Retail Battlefield 2
already has a section-sign colour toggle (`§C` followed by four characters), but it ignores the four
characters and always switches to one fixed colour. Here the four characters are read as hexadecimal
digits for red, green, blue and alpha (each `0`-`F`), and that colour is used until the toggle is
closed. Shipped strings use only the payload `1001`, and a payload that is not four hexadecimal
digits cannot name a colour, so both keep the retail colour and vanilla content looks exactly as
before. Kill messages can also show player names in team, squad and commander colours through new
localization tokens. Retail strings contain no such tokens, so nothing changes until a mod uses them.
The change is client-only, so retail players simply see the retail colour.

**How to use it**

- In chat or in a string: `§CF00F` starts red text, `§C0F0F` green, `§CFFFF` white; a second `§C`
  with any four characters ends the colour. Each digit is one channel: R, G, B, A.
- A colour that is still open where a chat or kill line wraps carries on in the next row.
- [docs/bf2-colour-palette.md](docs/bf2-colour-palette.md) lists the colours of the vanilla game
  (squad green, commander gold, team blue and red, and more) with the nearest `§C` code for each.
- In the kill message localization, use these tokens in front of a name, each followed by a section
  sign colour toggle:
  - `#PLAYERCOLOR#`: the colour of the player the line is about.
  - `#PLAYERCOLOR1#`: the killer's colour.
  - `#PLAYERCOLOR2#`: the victim's colour.
  The colour is the commander colour for a commander, squad green for your own squad (or for squad
  leaders when you are commander), blue for your team, red for the enemy, and white without a local
  player.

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
