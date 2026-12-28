You may pick and choose, copy wholesale, build upon, tear down, reorganize and do whatever you want with the feature/fix branches I provided here. If you do something cool, let me know, I'd love to see it, and my ego would love a small 'credits' mention in the fine print if anything I do turns into some small part of your project.

I share this for the love of the game, quite literally and the BF2 modding community as a whole

## Console expanded (BF2CE branch)

This branch extends the client console with on-screen statistics, chat-history filters and editing
comforts. The `openbf2.stats.*` overlays show network figures (ping, tick rate, interpolation,
traffic and loss), a frame-time summary, a full per-stage frame timing breakdown and the sound
engine statistics; they show only local figures and change no game state. The `openbf2.console.*`
commands choose which kinds of HUD chat lines are copied into the console, clear or save the
console, log it to a file and define short aliases. Typing gets Ctrl+V paste, cursor movement in the
edit line and Ctrl+L to clear, errors and answers are coloured, and the console key no longer types
its own character. Everything is client-side and off or retail-like by default, so the client still
plays on retail servers. The code is marked `[CHOSEN, not recovered]`.

**How to use it**

Open the console and type a command. `1` turns a setting on and `0` turns it off.

| Command | What it does |
| --- | --- |
| `openbf2.stats.net 1/0` | Ping, tick, interpolation, traffic and loss. |
| `openbf2.stats.perf 1/0` | Fps, frame time, CPU/GPU split, draw calls and graphics API. |
| `openbf2.stats.frame 1/0` | Time of every main-loop and render stage; also writes `frame-timing.log` (path set by `BF2_FRAME_TIMING_LOG`; `BF2_FRAME_TIMING=1` turns it on at start). |
| `openbf2.stats.audio 1/0` | Sound engine statistics, as `Sound.showStats`. |
| `openbf2.stats.showall 1/0` | Every stats block on or off. |
| `openbf2.console.chat 1/0` | Chat lines in the console (default 1, as retail). |
| `openbf2.console.kills 1/0` | Kill lines in the console. |
| `openbf2.console.events 1/0` | Game and server messages in the console. |
| `openbf2.console.radio 1/0` | Radio commands in the console. |
| `openbf2.console.personal 1/0` | Commander chat, notices, votes and requests in the console. |
| `openbf2.console.mute 1/0` | Hides or shows all chat history in the console. |
| `openbf2.console.clear` | Empties the console (also Ctrl+L). |
| `openbf2.console.dump` | Saves the shown console lines to `ConsoleLogs`. |
| `openbf2.console.log [name\|0]` | Logs every new line to `ConsoleLogs`; run it again or with `0` to stop. |
| `openbf2.console.list` | Lists these commands. |
| `openbf2.console.help <command>` | Explains one command and shows its value. |
| `openbf2.console.alias [name ["command"]]` | Lists, shows or sets a short alias. Aliases are saved and loaded again at start. |
| `openbf2.console.unalias <name>` | Removes an alias. |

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
