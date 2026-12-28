You may pick and choose, copy wholesale, build upon, tear down, reorganize and do whatever you want with the feature/fix branches I provided here. If you do something cool, let me know, I'd love to see it, and my ego would love a small 'credits' mention in the fine print if anything I do turns into some small part of your project.

I share this for the love of the game, quite literally and the BF2 modding community as a whole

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

## Realistic fire rates (branch `core/ce/feature/realistic-fire-rates`)

> The files under `docs/realistic-fire-rates/examples/` and the table `docs/realistic-fire-rates/real-life-fire-rates.md`
> were **ADDED by this branch only to show how weapon lines, console commands and real-life rates should look**. The game
> does not load them. The branch needs **no component file**; it adds one property line, `ObjectTemplate.fire.fireRateRoundsPerMinute`.

Retail completes a round after a whole number of ticks and keeps no remainder, so at the retail 30 Hz a weapon set to 650 rpm
fires 900 rpm. This branch keeps the remainder from round to round: the average rate equals the rpm in the weapon file at any
tick rate, and a rate above the ticks per minute fires more than one round on a tick. A weapon can have its own rate per fire
mode and can list one mode twice (two automatic rates, switched by list position). A server admin changes a rate while the game
runs, and OpenBF2 clients follow at once. A looped fire sound repeats at the length of one shot of the current rate. Start with
the [tutorial](docs/realistic-fire-rates-tutorial.md).

### Weapon file lines

| Line | Meaning |
| --- | --- |
| `ObjectTemplate.fire.roundsPerMinute <rpm>` | Rate of the whole weapon (retail line, now exact). |
| `ObjectTemplate.fire.addFireRate <0\|1\|2>` | Adds a fire mode to the list: 0 single, 1 burst, 2 automatic. List the same mode twice for two rates. |
| `ObjectTemplate.fire.fireRateRoundsPerMinute <rpm>` | **New.** Own rate of the entry added just before. Without it the entry uses `roundsPerMinute`. |

### Console commands

| Full command | Where | Meaning |
| --- | --- | --- |
| `openbf2.sv.fireRate <weapon> <rpm> [all\|single\|burst\|auto\|1..n]` | server | Change a rate now (1 to 6000 rpm). Clients built from this branch follow. |
| `openbf2.sv.fireRateReset <weapon\|all>` | server | Back to the rates in the weapon files. |
| `openbf2.fireRateInfo <weapon>` | client, server | Mode list, rate of each entry and live changes. |
| `openbf2.stats.fireRate 0/1` | client | 1 starts measuring your own shots. |
| `openbf2.fireRateStats` | client | Prints weapon, mode, entry, set rate and measured rate. |

Set the server commands as an admin, for example:

```
rcon login admin
rcon exec openbf2.sv.fireRate usrif_m16a2 800 burst
```

### Better together

Every weapon handling feature works alone. A missing partner means no effect, never an error.

| Combine | Better because | How |
| --- | --- | --- |
| Fire rate + Recoil based deviation | Kick and spray arrive per round on the exact schedule, so the recoil you feel per second follows the real rate of the weapon. | Merge both branches. Set the rpm in the weapon file or with `openbf2.sv.fireRate`. Untested together. |

Fire rate has no link to sway, free aim, bipod, scope picture-in-picture, zoom or suppression.

### Client and server files

The weapon `.tweak` files are server files: put a changed rate in the mod's server archive. The branch adds no client asset.
The branch adds a small OpenBF2 extension channel (event category 7) for the two fire-rate messages; a vanilla peer drops them
unread. Not built or run yet.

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
