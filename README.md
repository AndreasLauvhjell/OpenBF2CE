You may pick and choose, copy wholesale, build upon, tear down, reorganize and do whatever you want with the feature/fix branches I provided here. If you do something cool, let me know, I'd love to see it, and my ego would love a small 'credits' mention in the fine print if anything I do turns into some small part of your project.

I share this for the love of the game, quite literally and the BF2 modding community as a whole

## Bot helicopters and jets: flight switches and jet target selection (BF2CE branch)

This branch is based on [kr4uzi's fork](https://github.com/Kr4uzi/OpenBF2) of OpenBF2 (commit `f8cd6928e`). Vanilla bot helicopters fly with fixed constants (cruise speed 35 m/s, climb-speed cut 0.9, a 45 degree turn error that slows them to 5 m/s), bot jets look 100 m ahead for terrain, fly back to a fixed return point, and pick ground targets and drop bombs without caring about friends. Here every one of those constants is a server console switch, with defaults equal to vanilla, so nothing changes until you set one. Jets can also look a number of seconds ahead for terrain (with the probe clamped to the height map), level their bank while pulling up, break off an air attack in time, return to the real combat-area centre, and choose ground targets by how many enemies and friends are around, how many other jets already attack the target, and whether it is near a frontline flag; bomb drops can be held next to friends. A sortie log (`openbf2.sv.ailog.plane`, off by default) counts heli and jet sorties. It is server-only AI with no protocol change; the values are [CHOSEN, not recovered], and the branch was not compiled and not tested in game.

### How to use it

On the dedicated server, helicopter switches: `openbf2.sv.ai.bot.heliClimbSpeedCut` (0.9), `heliTurnSlowAngle` (45), `heliTurnSlowSpeed` (5), `heliMaxSpeed` (35). Jet flight switches: `planeReturnCentre`, `planeLookAheadTime`, `planeLevelOnPullUp`, `planeBreakOffTime`, `planeBreakOffDist`, `planeBreakOffHold` (all 0 = vanilla). Jet target selection: `planeTargetCrowd`, `planeTargetCrowdRadius` (15 m), `planeTargetCrowdLos`, `planeTargetFriendlyVeto`, `planeTargetShare`, `planeTargetFlag`, `planeTargetFlagRadius` (100 m). All have `.t1` and `.t2` team overrides. The log is `openbf2.sv.ailog.plane 1`. Overlaps with other bot branches: `GameLogicDamage.cpp`, `GameServer.cpp` and `syntaxcheck.cmd` and `PlaneControl.cpp` with bot-plane-takeoff.  The full guide is [docs/bot-heli-plane-tutorial.md](docs/bot-heli-plane-tutorial.md).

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
