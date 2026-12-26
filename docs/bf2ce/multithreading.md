# Multithreading (`openbf2.mt.*`)

`[CHOSEN, not recovered]` Retail Battlefield 2 runs the game, the draw and the server on one thread each. OpenBF2 adds a
multithreading layer on top of the rebuild. It spreads the client draw, the object pass and the server's AI and network
work over several threads. Every part is a live switch `openbf2.mt.<name>`; the value 0 is the old single-thread path.

Nothing of it is sent over the network. Retail clients can join a server with every switch on, and an OpenBF2 client
with every switch on can join a retail server.

Step by step use: [tutorial](tutorial-multithreading.md). For your own shaders and C++: [dos and don'ts](multithreading-dos-and-donts.md).

## Threads

| Thread | Process | What runs there |
| --- | --- | --- |
| main (game thread) | client, server | Input, the simulation tick, the object pass, the frame packet. As in retail. |
| `bf2-render` | client | The draw of a finished frame packet, present and the wait for the graphics card (`render` 2 to 6). With `render 6` it overlaps the next game tick. |
| `bf2-extract` | client | Copies the frame's draw data into the packet (`ringExtractAsync`). The same thread is the "spare thread" for lists, HUD and tail work (`listJob`, `hudJob`, `tailOverlap`). |
| `bf2-job-1` .. `bf2-job-N` | client, server | The job pool. Culling, object pass, animation, interpolation (client); state masks and terrain prefill (server). `workers` sets N. |
| `bf2-send` | server | Builds and sends this tick's packets while the main thread runs the AI of the next tick (`aiThread`, `masksBeside`). |
| `bf2-device` | client | Only with `deviceThread 1` (off by default, under test): the Direct3D calls of the draw. |

Values change at a frame boundary: the code takes a snapshot of all switches once per frame and keeps it until the next.

## Defaults

- **Client:** threading on. `packet 1`, `render 6`, `workers -1` (automatic), `domain 1`, and almost every smaller switch 1.
  Off by default: `viewUpdate`, `pacing`, `shuffle`, `phaseEarly`, `listAhead`, `deviceThread`, `targetTicks`, `log`.
- **Server:** `aiThread 1` and the server switches below are 1, but `workers` is 0 on the dedicated server unless you set it, so
  its jobs run one after another on the main thread. `workers 2` gave a small gain at 240 Hz (see Measured gains).
- The tick-rate switches `abilityTicks`, `spawnGroupTicks`, `triggerTicks`, `clientTriggers` are 1: those systems run at the
  retail 30 per second even when the server ticks at 60, 120 or 240. `targetTicks` is 0.

## Core count and core groups (Windows)

| Switch | Rule |
| --- | --- |
| `workers -1` | Physical cores minus 2, at most 3, no workers below 4 cores. SMT siblings count once. Never more than the allowed logical processors minus 2. |
| `fewCores 1` | With one physical core the spare thread (lists, HUD, extract, tail overlap) is off. |
| `domain 1` | Asks Windows (CPU Sets) to keep the threads on one group of cores that share an L3 cache. The client takes the group with the largest cache, the server another one. Only when no affinity was set at start, there are at least 2 L3 groups and at least 4 cores in the group. A hard affinity (`start /affinity`, `ProcessorAffinity`) makes it stand down. |
| `domain 2`, `3`, `4` | Client only, not measured yet. As 1, and the busiest threads get a physical core of their own: 2 = the game thread and the draw thread. 3 = also the translate and the submit thread of the DX11/DX12 layer, in the second group. 4 = also the drawing contexts, in the second group. Needs at least 6 cores in the group; 3 and 4 need a second group, else they are the same as 2. Can be changed while playing. |

The render thread, the rings, the packet and the HUD job do not adapt to the CPU. Linux: nothing adapts; the switches
still work.

## Requirements

- Windows, x86 or x64 build of this branch. The client needs the D3D9 renderer of the same build (`RendDX9.dll`).
- At least 2 physical cores for a gain; 4 or more for the job pool.
- No change to mods, maps or settings files is needed.

## How to turn it off

- All client threading: `openbf2.mt.render 0` and `openbf2.mt.packet 0`, then `openbf2.mt.workers 0`.
- Server: `openbf2.mt.aiThread 0` and `openbf2.mt.workers 0`.
- At start: environment variable `BF2_MT`, comma separated, for example `BF2_MT=render=0,packet=0,workers=0`.

## Measured gains

AMD Ryzen 9 7900X, Fushe Pass co-op, 64 bots, 2560x1440, x86 `/Od` builds, one run per cell. Your numbers will differ.

| Build | Server tick rate | Five route segments, fps / ms | 1 % low |
| --- | --- | --- | --- |
| 004A (single thread, 2026-12-13) | 30 Hz | 145.9 / 6.86 | not logged |
| Z6 (threads on, 2026-12-20) | 30 Hz | 781.2 / 1.28 | 241 |
| Q3 (before the late steps) | 120 Hz | 348.7 / 2.87 | 135 |
| X3 (threads on) | 120 Hz | 568.5 / 1.76 | 202 |

Client threads on/off by core count (2026-12-19): 1 core 242/230, 2 cores 398/257, 4 cores 719/278, 6 cores 818/283 fps.
No core count was slower with threads on.

Server at 240 Hz, 64 bots (2026-12-21, test rig): the `/Od` server holds 240 ticks per second until a big fight, then
falls to about 220 (tick 4.5 ms against 4.17 ms). The same code built with `/O2` holds 240 with a tick of 1.0 to 1.4 ms.

## Known limits

- All measurements are from one AMD 7900X. Intel P/E cores, single-CCD AMD, X3D and SMT off follow the same code but were not measured.
- x64 builds were not measured.
- `render 4` and `render 5` are experimental; `render 6` is the tested mode.
- `deviceThread 1`, `phaseEarly 1` and `listAhead 1` are under test or slower; keep them 0.
- The `[mt]` log line every 10 s (`log 1`, file from `BF2_MT_LOG`) exists only in the test branch with logs.
  The clean branch prints only the start lines `[mt] job pool: ...` and `[mt] core group ...` (stderr).

## Every switch

Console: `openbf2.mt.<name> <integer>`. `BF2_MT=<name>=<value>,...` sets the start value. The source list with one line
per switch is the comment block in `Code/BF2/Core/Mt/MtSwitches.h`; this table is made from it. `queryLoops`,
`areaLean`, `crushLean` and `bspLoop` are in `bf2cebase-mt-test` and not yet in the clean `bf2cebase-mt`.

| Switch | Default | What it does when on |
| --- | --- | --- |
| `log` | 0 | one [mt] log line per 10 s (BF2_MT_LOG names the file) |
| `viewUpdate` | 0 | the update work of renderFrame runs in its own stage before render |
| `packet` | 1 | draw from a FramePacket on the calling thread |
| `render` | 6 | 0 = draw on the game thread; 6 = frame ring: two packet sides, the draw of frame N runs on `bf2-render` while the game thread builds frame N+1 (default); 5 = like 4, but only the shadow-map pass must finish before the poses are restored (the rest of the draw overlaps the tick); 4 = the whole draw overlaps the next game tick (experimental); 2 = the draw stage runs on the render thread (caller waits); 3 = also present and the GPU fence overlap the next game tick (needs a multithreaded device, set at start) |
| `pacing` | 0 | late input sampling for the game thread |
| `framesInFlight` | 2 | packets in the ring |
| `workers` | -1 | job pool size, 0 = every job runs serially, -1 = auto (physical cores minus 2, at most 3, none below 4 cores) |
| `domain` | 1 | : the threads stay on one group of cores with a shared L3 cache, CoreGroup.h |
| `shuffle` | 0 | debug: run jobs in random order |
| `nametagUpdate` | 1 | NametagManager::update() (game logic) runs on the game thread before the draw stage |
| `terrainCullEarly` | 1 | the terrain culler update (camera only) runs on the game thread before the draw stage |
| `objectsEarly` | 1 | light preparation and the object pass (entry building) run on the game thread before the draw stage |
| `ringObjects` | 1 | render 6: with the ring the light preparation, the object pass and the packet extract run in front of the wait for the previous draw (not with the expansion pack) |
| `ringUpdate` | 1 | render 6: sky, light manager and decal updates run in front of the wait for the previous draw (before the ring object pass) |
| `ringWeather` | 1 | render 6: storm and rain update in front of the wait |
| `ringUndergrowth` | 1 | render 6: undergrowth wind update in front of the wait |
| `ringParticles` | 1 | render 6: particle update runs while the previous draw paints nametags and the HUD (after draw phase 2) |
| `ringTerrain` | 1 | render 6: terrain cull runs while the previous draw paints nametags and the HUD (after draw phase 2) |
| `ringSafe` | 2 | render 6: the ring early phase starts only after draw phase 2 (world, transparent and first person drawn): the previous draw no longer reads bone palettes and object records while this frame rewrites them |
| `ringView` | 1 | render 6: the second view and the shader camera constants of this frame are set before the early cull and object pass |
| `ringNametags` | 1 | render 6: the nametag update runs in front of the wait for the previous draw |
| `ringExtractAsync` | 1 | render 6: the packet extract runs on its own thread while the game thread updates nametags, particles and terrain |
| `terrainPrefill` | 1 | server: the job pool looks up the terrain heights for vehicle collision before the pass |
| `cullJobs` | 1 | client: the frustum query's per-object tests run on the job pool |
| `passJobs` | 1 | client: the per-instance half of the static mesh object pass runs on the job pool |
| `interpJobs` | 1 | client: the matrix maths of the frame interpolation runs on the job pool |
| `lazyScope` | 1 | server: the root groups for the scope pass are built when a scope pass asks |
| `maskJobs` | 1 | server: the state masks of most networked objects are built on the job pool |
| `tickAlign` | 1 | server: the frame limiter wakes just after the next tick is due |
| `animJobs` | 1 | client: the skeleton solves of the visual updates run on the job pool |
| `objectJobs` | 1 | client, render 6: the whole object pass (entry building and the packet copies) runs on the job pool |
| `tailJobs` | 1 | client, render 6: nametag update, particle update and terrain cull run as jobs beside the object pass |
| `worldAnimJobs` | 1 | client: the soldiers' animation systems are updated on the job pool in the world stage |
| `aiThread` | 1 | server: the AI of the next tick runs on its own thread while this tick's packets are sent |
| `interpFast` | 1 | client: the frame interpolation handles the objects of the last snapshot, one job per object tree, and leaves the grid alone |
| `shadowEarly` | 1 | client, render 6: the shadow maps are drawn while the game thread updates the HUD, and their object searches run beside the object pass |
| `abilityTicks` | 1 | server: the heal, repair and ammo aura of a vehicle runs 30 times a second as in retail, not on every tick of a faster server |
| `terrainAside` | 1 | server: with terrainPrefill, the terrain lookups run on bf2-send beside the collision pass, and a part that is clear of the ground skips its vertex loop |
| `passEarly` | 1 | client, render 6 with ringSafe 2: the jobs of the object pass run while the previous frame is still drawn; only what the draw reads (queues, material blocks, the second view) waits for draw phase 2 |
| `tailOverlap` | 1 | client, render 6: the rest of the frame work (deferred destroys, update stage, HUD update) runs while the previous frame is presented, and the two threads spin longer before they sleep at the hand-off |
| `playerFrameOnce` | 1 | the per-frame player update asks once per frame, not once per player, whether the commander screen is up and whether any particle system is a gas cloud |
| `masksBeside` | 1 | server, with aiThread: the state masks of the tick are built by the send stage, so they run beside the AI too |
| `spawnGroupTicks` | 1 | server: whether a spawn group is open is looked up 30 times a second as in retail, not on every tick of a faster server |
| `effectInputs` | 1 | an effect bundle finds only the speed, height and engine values that its own table uses, and none without a particle system or sound |
| `historyAsync` | 1 | client: the saved favourite and history servers are asked without waiting for their answers |
| `materialTable` | 1 | materials and material pairs with ids below 256 are read from a flat table, not from the map and the hash |
| `queryFast` | 1 | object searches test the distance before the filter, and the filters of the vehicle aura, the mine warning and the flag triggers stop at the first answer |
| `targetTicks` | 0 | server: a wire-guided launcher without a missile in the air refreshes its target 30 times a second as in retail, not on every tick of a faster server; a shot refreshes it at once |
| `groupMasksAside` | 1 | server, with masksBeside and maskJobs: the state masks of the spawn groups are built on the job pool, so their object searches run beside the AI |
| `triggerTicks` | 1 | server: the script triggers (flag zones) get the retail budget of 5 searches per 1/30 s, spread over the ticks, not 5 on every tick |
| `queueList` | 1 | client: the frame packet visits only the draw queues that hold entries, not every shader's queue, and holds the packet lock only then |
| `hudJob` | 1 | client: the HUD is updated and painted right after the cull, on the spare thread beside the object pass, into a list of quad batches; the render thread only sends that list |
| `frustumMemo` | 1 | client: an orthographic frustum with the same size, distances and transformation as one of the last eight is copied, not calculated again |
| `shadowFresh` | 1 | client, render 6: objects get the sun shadow matrices of the shadow map drawn in the same frame; the object pass ran before it and copied those of the frame before |
| `frameValues` | 1 | client, render 6: the draw gets its own copy of the second view, the camera constants, the frame times and the frame number, so the game thread may set those of the next frame |
| `nametagFrame` | 1 | client: the nametag draw reads finished values and does the texts itself; add and remove of tags then need not wait for the draw |
| `shadowList` | 1 | client, render 6 with frameValues: the game thread builds the shadow maps as a list of calls with their values and the draw only plays it, so the tick need not wait for the shadow maps |
| `decalList` | 1 | client, with shadowList: the game thread also builds the decals (bullet holes, blood) as a list of calls, so decals and their owners may change while the draw runs |
| `particleList` | 1 | client, with shadowList: the game thread also builds the particle passes as lists of calls, so effects may start, end and move while the draw runs |
| `skyList` | 1 | client, with shadowList: the sky dome, the lightning and the rain are built as lists of calls too |
| `roadList` | 1 | client, with shadowList: the compiled roads are built as a list of calls too |
| `packetMaterials` | 1 | client, with packet: each queued entry reads a per frame copy of its material block, so the next object pass may write the live block |
| `terrainList` | 1 | client, with shadowList: both terrain passes (ground, water, light passes) are built as lists of calls too |
| `listJob` | 1 | client, with shadowList and shadowEarly: the lists are built on the spare thread; the draw waits for them, the tick only for the shadow maps |
| `grassList` | 1 | client, with shadowList: the undergrowth is built as a list of calls too, not with its simple shader |
| `overgrowthList` | 1 | client, with shadowList: the overgrowth queues its plants when the lists are built, not during the draw |
| `phaseEarly` | 0 | client: draw phase 2 is reported when the lists are finished, if the rest of the draw reads nothing that the game changes |
| `listAhead` | 0 | client, with listJob: the shadow maps are built during the update stage already, when the draw before has ended by then. 2 = also while the present and the fence of that draw still run (needs `tailOverlap`; not built, not run). The draw thread waits for the shadow list at the start of each frame: 0.22 of 2.8 ms on a laptop with six cores (Fushe Pass, 2005 shaders) |
| `listStages` | 1 | client, with listJob: the draw waits for each list when it gets to it, not for all of them after the shadow maps |
| `directParams` | 1 | client: the Ra shaders' parameters go to the registers they feed, not through the D3DX effect |
| `fenceLimit` | 1 | client: the wait for the graphics card after a frame ends after 1 s without an answer, instead of never |
| `worldBeside` | 1 | client, with listJob, listStages and overgrowthList: the draw flushes the world queues while the plants are recorded and draws the plants after them |
| `frameRest` | 1 | client, with frameValues and tailOverlap: the draw gets post-processing, the sun flare and the light colours as values of its own frame |
| `deviceThread` | 0 | client, render 6: the Direct3D calls of the draw are made by the thread bf2-device |
| `fewCores` | 1 | client: with one physical core the spare thread (lists, HUD, extract, tail) is off |
| `deviceRestore` | 1 | client: a lost graphics device is restored by the game thread between two frames, not by the thread that presents |
| `passLights` | 1 | client, with passEarly: also in frames with point or spot lights, when everything of the previous draw that reads them is a finished list |
| `textureRefs` | 1 | client: the light map references of the draw entries are counted per thread, not with two Direct3D calls per entry |
| `streamClock` | 1 | client: the scan that loads meshes ahead runs 30 times a second, or at once when the camera jumps, not in every 4th frame |
| `cullLoops` | 1 | client: a tree part that is wholly in view is collected in one loop |
| `passSlices` | 1 | client, with objectJobs: the threads of the object pass take eight objects at a time, so no thread is left with a long part at the end |
| `heightClock` | 1 | client: the rays under and over a soldier or vehicle mesh (shadow fade, ground and roof light) run about 60 times a second and when it has moved 0.5 m, not in every frame |
| `tagCamera` | 1 | client: the nametag update asks for the camera of the viewer once, not once per player |
| `clientTriggers` | 1 | client: the trigger areas (TriggerManager) are searched 30 times a second as in retail, not on every tick of a faster simulation |
| `tickLean` | 1 | client, tick: remote fire walks the players without the score sort; the world position of a weapon or engine is not worked out only to test a distance that does not count for it |
| `tagParked` | 1 | client: a nametag that update() parked behind the near plane is left out of the draw. Retail draws its icon and bars, and the graphics card clips them |
| `fastStart` | 1 | client and level editor: the program start asks the graphics device for its memory instead of the DirectX diagnostics service (3 to 6 s), and the two clock measurements take 50 ms each, not a second |
| `loadAhead` | 1 | client and level editor: while a level loads, a few threads unpack the packed mesh and texture files that the renderer is about to open |
| `drawLean` | 1 | client: the world pass finds the entries and streams of a material with less searching and sets the values that all entries of a material share once, and the nametag draw walks its items plainly |
| `queryLoops` | 1 | object searches by position and radius walk the trees in one loop, without a call per tree node; the same objects in the same order |
| `areaLean` | 1 | the combat area test reads the corners of an area plainly, without a vector call per corner; the same answer |
| `crushLean` | 1 | the vehicle crush test of a soldier does not copy the object list that its own search replaces at once; the same test |
| `bspLoop` | 1 | Windows: a ray search in a collision mesh walks its tree in one loop, without a call per tree node; the same faces in the same order, the same hit |
| `lightRetire` | 1 | Client, expansion pack lights: a light wrapper the game removes during its tick is kept for three light frames before it is freed, because the light lists of the draw in flight (terrain light records) still point at it. A round reset and a level unload free the waiting ones before they look for leaked objects. 0 = freed at once, as before. |
| `shaderTableLock` | 1 | Client: one recursive lock around the Ra shader table (lookup by name, creation of a shader for a template loaded late) and around the first build of a shader. Object pass workers, the game thread and the draw thread could otherwise grow the map and the queue collections, or build the same shader, at the same time. 0 = no lock, as before. |
| `unbuiltBones` | 1 | Client, overlapped draw: a skinned or bundled mesh whose shader is drawn for the first time is left out of that one frame. Before its first draw the shader has no parameter list, so the frame packet did not copy its bone matrices, and the game thread may free them while the draw reads them (crash in `raApplyMatrixPointerArray`). 0 = drawn with the live bones, as before. |
