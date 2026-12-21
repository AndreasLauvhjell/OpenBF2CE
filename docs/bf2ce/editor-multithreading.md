# Level editor multithreading

`[CHOSEN, not recovered]` The level editor (BF2Editor) does its long operations on a pool of worker threads: the
lightmap trace, packing a level and compiling the terrain. It also keeps its window alive while a long command runs,
with a progress box and Cancel. Every operation writes the same bytes with and without its threads.

Step by step use: [tutorial](tutorial-editor-multithreading.md).

## What runs where

| Thread | What runs there |
| --- | --- |
| main | The window, the frame, everything that uses the Direct3D device (the lightmap draws). |
| `bf2-job-1` .. `bf2-job-N` | The job pool. Lightmap sample work, level packing (one zip entry per job), terrain compile and its staging copies. |
| `bf2-editor-task` | Long commands that need no device (reading, packing, encoding and writing files) while the main thread keeps drawing. |
| loading window | A small window with the step and the time while a level opens. |

The game client's threading (render thread, frame packet, rings) is off in the editor: it draws on its own main thread.
`BF2_MT` can still turn those switches on for a test.

## The setting

One environment variable, `BF2_EDITOR_MT`, with `name=value` pairs, comma separated. Without it every option is on.

| Option | Default | What it does |
| --- | --- | --- |
| `workers` | -1 | Worker threads beside the main thread. -1 = physical cores minus one, at most 16. 0 = everything serial. |
| `trace` | 1 | The lightmap trace uses the job pool. |
| `traceGroups` | 1 | The silhouettes of a batch are drawn in two passes (solid, then alpha-tested). |
| `traceUv` | 1 | Meshes with one texture layer (bushes, vines) keep their own leaf coordinates in that pass. |
| `traceOverlap` | 1 | The graphics card paints one batch while the one before it is counted. |
| `traceBlocks` | 1 | The terrain trace draws only the blocks in view. |
| `traceBox` | 1 | The trace reports after every batch: progress box, time left and Cancel. |
| `traceFlush` | 1 | A batch's draws are handed to the graphics card light by light. |
| `pack` | 1 | Packing a level uses the job pool. |
| `terrain` | 1 | The terrain compile (and its textures and staging copies) uses the job pool. |
| `task` | 1 | Long commands keep the window alive. 0 = the window stands still as before. |
| `taskScripts` | 0 | 1 = script lines get the live window too. |
| `taskFps` | 30 | Pictures per second of the progress box (at most). |
| `aside` | 1 | Work without the device runs on `bf2-editor-task`. |
| `splash` | 1 | The loading window while a level opens. |
| `fullSpeed` | 1 | Asks Windows 11 not to slow the editor while it is behind another window (a trace took a fifth longer). |
| `fps` | - | Overrides the frame cap of the options; 0 = no limit. |

Frame cap: **Tools > Options > Running > Most frames a second** (the monitor's refresh rate by default, 30 while
another window has the focus). In the console: `EditorView.maxFps N` (0 = monitor, -1 = no limit).

## Measured (AMD 7900X, 2026-12-19/20)

| Work | Level | Before | Now | Output |
| --- | --- | ---: | ---: | --- |
| Start until the level is open | Karkand | 11.5 s | 4.2 s | - |
| Terrain lightmaps, best quality (3) | Karkand | 499 s | 40-41 s | same bytes |
| Terrain lightmaps, quality 1 | Dragon Valley | 366 s | 13 s | same bytes |
| Object lightmaps, quality 0, 1786 files | Karkand | 557 s | 54 s | same bytes |
| Pack the level | Karkand | 3.5 s | 0.8 s | same bytes |
| Compile the terrain | Karkand | 0.61 s | 0.30 s | same bytes |

Most of the lightmap gain comes from the optimised x64 renderer (`/O2`, about 87 % of the saved time); the threads
give about 10 %.

## Known limits

- Measured on one CPU only (AMD 7900X).
- Minimap, ground hemisphere map and overgrowth still run on the main thread (0.03 to 0.13 s; they need the device).
- A long command started from a script keeps the old still window unless `taskScripts=1`.
