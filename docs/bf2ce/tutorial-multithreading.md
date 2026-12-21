# Tutorial: multithreading

What the feature is and every switch: [multithreading](multithreading.md). This page shows how to use it.

Nothing of it goes over the network, so it works with every client and server. Each part is a live switch
`openbf2.mt.<name>`. The value 0 is the old single-thread path. A change takes effect at the next frame.

## 1. Check that it is on

Threading is on by default on the client. You do not need to do anything.

1. Start the game and open the console (the key left of `1`).
2. Type `openbf2.mt.render` and press Enter. The answer `6` means the draw runs on its own thread.
3. Type `openbf2.mt.workers`. The answer `-1` means the job pool picks its size from your CPU.
4. On the dedicated server, type `openbf2.mt.aiThread` in the server console. The answer `1` means the AI runs beside the send.

In the test build with logs, the game also writes start lines such as `[mt] job pool: 3 worker(s) ...` and
`[mt] core group 1 of 2: 6 cores, 32 MB shared cache ...`. With `openbf2.mt.log 1` it writes one `[mt]` line every 10 s
to the file that the environment variable `BF2_MT_LOG` names.

## 2. Turn it off and on

In the console (client):

1. `openbf2.mt.render 0` - the draw runs on the game thread again.
2. `openbf2.mt.packet 0` - no frame packet: the old draw path.
3. `openbf2.mt.workers 0` - every job runs one after another.

Set the same switches back to `6`, `1` and `-1` to turn it on again.

On the server: `openbf2.mt.aiThread 0` and `openbf2.mt.workers 0`.

To set values at start, use the environment variable `BF2_MT` in your start file, comma separated:

```
set BF2_MT=render=0,packet=0,workers=0
BF2.exe +modPath mods/bf2ce-base
```

`BF2_MT` overrides the default of each switch it names.

## 3. Compare on and off

1. Pick one map and one place (for example a fixed spectator view) so both runs see the same picture.
2. Turn on the frame counter: `renderer.drawFps 1`.
3. Play or watch for at least one minute with the defaults. Note the fps.
4. Set `openbf2.mt.render 0`, `openbf2.mt.packet 0` and `openbf2.mt.workers 0`. Wait 10 s. Note the fps again.
5. Set them back. One run each is noisy: repeat each run twice if the difference is small.

## 4. Tune workers and cores

- `openbf2.mt.workers -1` (default) chooses physical cores minus 2, at most 3. You can set a number, for example
  `openbf2.mt.workers 2`. More than 3 rarely helps.
- On the dedicated server `workers` is 0 by default. With many bots or a high tick rate, try `openbf2.mt.workers 2`.
- Client and server on one PC: on a CPU with two core groups (for example AMD 7900X or 9900X), `domain 1` puts the client
  on one group and the server on the other. Do not set an affinity then; an affinity makes `domain` stand down.
- If you set an affinity yourself (`start "" /affinity FFC BF2.exe ...`), give the client and the server different cores.

## 5. If something goes wrong

1. Set `openbf2.mt.render 0` and `openbf2.mt.packet 0`. If the problem goes away, it is in the draw threading.
2. Set `openbf2.mt.workers 0`. If the problem goes away, it is in a job.
3. On the server set `openbf2.mt.aiThread 0`.
4. To find the part, set the switches back to their defaults one at a time. The list is in [multithreading](multithreading.md).
5. Report: the CPU model, the switch values that make the problem come and go, the map, and the log of the run
   (`<mod>/Logs`, and the `[mt]` lines if you use the test build).

## Not verified

- x64 builds: all numbers come from x86 builds.
- Intel P/E cores, single-CCD AMD, X3D and SMT off follow the same code path but were not measured.
