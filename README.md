You may pick and choose, copy wholesale, build upon, tear down, reorganize and do whatever you want with the feature/fix branches I provided here. If you do something cool, let me know, I'd love to see it, and my ego would love a small 'credits' mention in the fine print if anything I do turns into some small part of your project.

I share this for the love of the game, quite literally and the BF2 modding community as a whole

## Bot C4, mines and ambushes (BF2CE branch)

This branch is based on [kr4uzi's fork](https://github.com/Kr4uzi/OpenBF2) of OpenBF2 (commit `f8cd6928e`). Vanilla bots place C4 and mines rarely and blindly, and never set a trap on purpose. Here spec ops bots plant their C4 at a chosen spot toward the enemy side of a flag and walk there first, detonate when an enemy comes close and no friendly is near the charge, put two charges on a bridge segment, plant at a flag and lie down until it is captured, or sprint to an enemy ground vehicle near the flag, plant and blow. Snipers and engineers place claymores and AT mines around flags, spaced apart, and set ambushes: an engineer sees an enemy ground vehicle coming toward a friendly flag and throws AT mines across its road, or an AT mine at a close vehicle; a sniper places claymores in front of enemy infantry coming toward a flag. Bots may also drop a mine on the way between flags and right after spawning, and they sprint at a C4 or mine target. It is server-only AI, not retail behaviour, and the values are [CHOSEN, not recovered]. The branch was not compiled on this base; the leader, squad, overwatch, helicopter transport, bail-out sprint, high ground and frog leap code of the original mixed branch was left out, and the test logging was removed (the `[AI mine]` log is behind a default-off switch).

### How to use it

On the dedicated server use the console switches `openbf2.sv.ai.c4.improved` (1 = on, the default; 0 restores the vanilla C4 behaviour), `openbf2.sv.ai.c4.triggerRadius`, `safeRadius`, `lifeTime`, `placeMin`, `placeMax`, `sprintDistance`, `bridgeRadius`, `bridgeWaitChance`, `flagEscape`, `vehicleRadius` and `threatRadius`, and `openbf2.sv.ai.mines.enabled` (1), `claymoresPerFlag`, `atMinesPerFlag`, `claymoreMin`, `claymoreMax`, `atMineMin`, `atMineMax`, `spacing`, `lifeTime`, `spawnChance`, `routeChance`, `routeClaymoreChance`, `ambush` (1), `ambushMin`, `ambushMax`, `ambushRoadMin`, `ambushRoadMax`, `ambushCloseMax`, `ambushAngle`, `ambushCooldown` and `log` (0). Set `openbf2.sv.ai.c4.improved 0`, `openbf2.sv.ai.mines.enabled 0` and `openbf2.sv.ai.mines.ambush 0` to return to vanilla. Overlaps with other bot branches: none in code that this branch touches beyond `BotMain.cpp`, `BAPAMoveToObjectFinding.cpp` and `OpenBF2Console.cpp` (small hunks); it does not touch `BBFire.cpp` or `BBPFireInfantery.cpp` (bot-grenade-tk), and `syntaxcheck.cmd` is not changed. The full guide is [docs/bot-mines-ambush-tutorial.md](docs/bot-mines-ambush-tutorial.md).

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
