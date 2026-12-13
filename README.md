# OpenBF2

> **This branch: free aim from the hip.** Based on kr4uzi's fork. The mouse movement is split between
> the screen and the weapon, which moves inside a box or ellipse; at the edge the screen takes all of
> it. Zooming or sprinting brings the view to the weapon smoothly, and the hit indicator follows the
> weapon. A weapon has free aim when its tweak says so:
> `ObjectTemplate.createComponent FreeAimComp`, then `ObjectTemplate.freeAim.shape` (`box` or
> `ellipse`), `.yawLimit`, `.pitchLimit` (degrees), `.zoomTime`, `.sprintTime` (seconds) and
> `.cameraShare` (0 to 1, the screen's part of the movement). The defaults are the Red Orchestra 2
> hip values: 11 x 8.2 degrees and 0.741. The client turns free aim on with `openbf2.renderer.freeAim 1`;
> it is off by default.
> `openbf2.hud.freeAimCrosshair 1` shows a crosshair that follows the weapon.
> Free aim stays while zoomed (not through scopes), with the Red Orchestra 2 iron sight values;
> `openbf2.renderer.freeAimAds 0` turns that off. Zoomed, sway and recoil stay on the weapon
> and the view does not follow them; a deployed bipod turns free aim off. Zoomed recoil may climb past the box
> (`freeAim.adsRecoilLimit`). Every value is a `freeAim.*` tweak line. Further
> `openbf2.renderer.freeAim*` and `openbf2.hud.freeAim*` commands change the values live. The view is changed on the client only. This is a new feature, not recovered
> Battlefield 2 behaviour. A retail game skips the lines.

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
