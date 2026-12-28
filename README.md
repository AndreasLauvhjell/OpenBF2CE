You may pick and choose, copy wholesale, build upon, tear down, reorganize and do whatever you want with the feature/fix branches I provided here. If you do something cool, let me know, I'd love to see it, and my ego would love a small 'credits' mention in the fine print if anything I do turns into some small part of your project.

I share this for the love of the game, quite literally and the BF2 modding community as a whole

## Bot snipers: range-scaled aim, steady fire, neck/head aim (BF2CE branch)

This branch is based on [kr4uzi's fork](https://github.com/Kr4uzi/OpenBF2) of OpenBF2 (commit `f8cd6928e`). Vanilla bot snipers shoot with the normal bot spread at any distance, press fire while the scope is still coming up, fire while running or standing in the open, and aim at the middle of the body. Here a zoomed sniper-kit bot gets a spread that is normalised to a reference range (so a long shot has the same angular hit chance as a 30 m one), holds its fire press until the weapon is zoomed, stops and goes prone or crouched before it fires (with bounded timeouts so it never freezes), and aims at the neck or head of its target for the target's pose. A separate server setting makes snipers go for the head in every pose, and four range multipliers change the AI weapon ranges bots read. It is server-only AI with a small engine hook for the spread, changes no protocol, and is not retail behaviour; the values are [CHOSEN, not recovered]. The branch was not compiled on this base; the test logging of the original branch was removed.

### How to use it

On the dedicated server use the AI settings `aiSettings.sniperAccuracyFix` (1 = on, the default), `sniperReferenceRange` (30 m), `sniperAimChest` (1), `sniperAimStandOffset`, `sniperAimCrouchOffset`, `sniperAimProneOffset`, `sniperWaitForZoom`, `sniperZoomWaitMax`, `sniperSteadyShot`, `sniperFirePose`, `sniperStopTime`, `sniperStopCooldown`, `sniperPoseWaitMax`, `sniperStandFallbackTime` and `sniperZoomPressAfter`, and the console settings `openbf2.sv.botSnipersGoForHeadshots` (0) and `openbf2.sv.botWeaponMaxRangeMult`, `botWeaponOptimalRangeMult`, `botVehicleMaxRangeMult`, `botVehicleOptimalRangeMult` (all 1 = unchanged). Set `sniperAccuracyFix 0`, `sniperAimChest 0`, `sniperWaitForZoom 0` and `sniperSteadyShot 0` to return to vanilla sniper behaviour. Overlaps with other bot branches: `BAPWrapperAiming.cpp` with bot-sight and bot-grenade-tk, `EntryTrigger.cpp` with bot-mines, and `syntaxcheck.cmd` with all of them. The full guide is [docs/bot-sniper-tutorial.md](docs/bot-sniper-tutorial.md).

---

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
