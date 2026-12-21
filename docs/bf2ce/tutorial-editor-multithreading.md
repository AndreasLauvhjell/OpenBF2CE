# Tutorial: level editor multithreading

What it does and every option: [editor multithreading](editor-multithreading.md).

## 1. Nothing to set

Threads are on by default. Start BF2Editor as usual. The log (`Logs` folder of the editor) names the worker count at start.

## 2. Set the frame cap

1. Open **Tools > Options**.
2. Under **Running**, pick **Most frames a second**: the monitor's refresh rate, a number, or no limit.
3. Another number: type `EditorView.maxFps 75` in the Console (0 = the monitor's rate, -1 = no limit).

When another window has the focus, the editor draws 30 frames a second to save power.

## 3. Lightmaps with the live window

1. Start a lightmap generation as usual.
2. A box shows the step, the percentage and the time left. The window still moves and answers.
3. Click **Cancel** to stop. The trace stops after the batch it is on.
4. Close the window during a trace: the editor cancels first, then asks as always.

## 4. Change the number of threads

Set the environment variable before you start the editor, for example in a start file:

```
set BF2_EDITOR_MT=workers=4
BF2Editor.exe
```

`workers=0` runs everything on one thread (the old way).

## 5. If something goes wrong

1. Turn one part off: `BF2_EDITOR_MT=trace=0`, `pack=0`, `terrain=0` or `task=0` (several: `trace=0,task=0`).
2. If the problem goes away, report which option fixed it.
3. `BF2_EDITOR_MT=workers=0` turns all threads off.
4. Report the CPU model, the level, the option values and the editor log.
