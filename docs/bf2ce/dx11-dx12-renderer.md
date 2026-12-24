# DX11 and DX12 renderer (work in progress)

## Two recipes

**Tested, normal use** (Direct3D 12 or 11 without drawing contexts; built and run in the round of 2026-12-23, 11:00, commit `e2e2ccb04`). Set before the start, add `+dx12 1` (or `+dx11 1`) to the x64 client command line:
`BF2_DX_FAST=1 BF2_DX_FRAMES=2 BF2_DX_CHUNK=60 BF2_DX_CAPFAST=1 BF2_DX_CHANGELOG=1 BF2_DX_RADIRECT=1 BF2_DX_PIPELAST=1 BF2_DX_CONSTREF=1 BF2_DX_PACKREF=1 BF2_DX_PACKSTATE=1 BF2_DX_NOSTATELOCK=1 BF2_DX12_EXECUTE=1`
(on Direct3D 11 leave out `BF2_DX12_EXECUTE`). Frame rate and picture of this set are in the tables below.

**All drawing threads, not tested yet** (every newer commit is not built and not run; Direct3D 12 lost its device with drawing contexts in the 11:00 round, so expect faults). Add to the set above:
`BF2_MT=drawContexts=3,workers=2 BF2_DX_CTXEFFECT=1 BF2_DX_CTXLISTS=400 BF2_DX_CTXQUEUES=3 BF2_DX_CTXEXPAND=1 BF2_DX_CTXHUDLATE=1 BF2_DX_CTXSTEAL=1`
and on Direct3D 12 also `BF2_DX12_CTXRECORD=1 BF2_DX12_RECWORKERS=2`. If the device is lost, take the switches off one at a time from the end of the list. `BF2_GFX_DX12_DRED=1` writes a report about the fault.

## What it is
A Direct3D 9 shaped translation layer (`Code/BF2/Platform/Gfx11/d9`) sits between the engine and a small render
interface (`Gfx11/rhi`), which has a Direct3D 11 and a Direct3D 12 backend. The engine keeps calling Direct3D 9.
Effects (`.fx`) are compiled for shader model 5 and cached on disk. With Direct3D 9 selected, none of this code runs.

## How to use
Add `+dx11 1` or `+dx12 1` to the x64 client command line (or set `BF2_GFX_DX11=1` / `BF2_GFX_DX12=1`).

**Speed set**: `+dx12 2` (or `+dx12 1` with `BF2_DX12_SPEED=1`) turns on the whole set of DX12 speed switches at once, drawing contexts included. Off by default. The switch works in the game (24.12.2026); the
values below were measured with the same switches set one by one, because the last four of them (`BF2_DX_CTXSPLIT`, `BF2_DX_LISTSPLIT=3`, `BF2_DX_CTXFRAMELATE=9ffc`, `BF2_DX_CTXLISTS=1c1f`) joined the set after that build.
One run of 45 s each, camera still, Ryzen 9 7900X and RX 7900 XTX, build of `b37ba280`, pictures looked at and right. Frames per second, mean / lowest 1 %:

| Map and spot | Direct3D 9 | Direct3D 12, speed set |
| --- | --- | --- |
| Karkand, hotel tower, 2560x1440 | 1293 / 940 | 1288 / 912 |
| Karkand, hotel tower, 1280x720 | 1291 / 987 | 1331 / 1039 |
| Dragon Valley, hills, 2560x1440 | 1432 / 654 (earlier build) | 1567 / 857 |
| Mashtuur City, street, 2560x1440 | 1310 / 646 (earlier build) | 1319 / 771 |
| Fushe Pass, village, 2560x1440 | 1495 / 1100 | 1358 / 788 |

One run varies by 5 to 8 %. Fushe Pass is slower than Direct3D 9. The processor is the limit in all of them, not the graphics card. A switch that you set yourself keeps your value. With fewer than 8 processor cores the
parts that need more threads stay off. List of the set: `Code/BF2/Game/Main/Dx12SpeedSet.h`.

Without either, the client uses Direct3D 9 as before. If no Direct3D 12 device can be created, the client falls back to Direct3D 11 and writes a line to its log.

## Where it stands
- Last commit that was built and run: `e2e2ccb04` (round of 2026-12-23, 11:00). Every newer commit, this one included, is not built and not run. Status words below: **tested 23.12 11:00** = built and run at `e2e2ccb04`; **not built yet** = newer; **faulty** = known to fail.
- The picture on Direct3D 11 and Direct3D 12 matches Direct3D 9 closely in the places that were compared with pictures (colours, sun, leaves, trunks). Shadow edges, water and particles are not compared yet.
- Older numbers, without the speed set, from the round of 23.12.2026: Direct3D 9 was much faster. One PC, one graphics card (AMD RX 7900 XTX), 2560x1440, camera still, mean of one run each:

| Map and spot | Direct3D 9 | Direct3D 11 | Direct3D 12 |
| --- | --- | --- | --- |
| Dragon Valley, hills | 1508-1535 fps (0.65-0.66 ms) | 694-735 fps (1.36-1.44 ms) | 653-682 fps (1.47-1.53 ms) |
| Mashtuur City, street | 1361 fps (0.74 ms) | not measured | 821 fps (1.22 ms) |
| Fushe Pass, overview | 1461 fps (0.68 ms) | not measured | 562 fps (1.78 ms) |

  The lowest 1 % of frames on Dragon Valley: Direct3D 9 about 900-980 fps, Direct3D 12 about 480-510 fps. Direct3D 12 was measured with the frame-chain and per-draw switches below on, two frames in flight.
- Where one Direct3D 12 frame goes on the Dragon Valley spot (1.47 ms, `BF2_DX_PERF` and `BF2_STAGETIMES` on, so the clock itself is in the numbers): HUD and minimap quads 0.28 ms, terrain 0.51 ms, static meshes and plants 0.49 ms, water, sky, name tags and decals 0.16 ms. The draw thread is busy for the whole frame; the submit thread is busy 0.83 ms, the translate thread 0.29 ms. 385 draws and 66 effect begins per frame; the layer costs about 2 microseconds per draw. Graphics card time is not measured yet.
- Input to present on Direct3D 12 (all switches on): 3.6 ms mean, 4.8 ms for the slowest 1 %.
- Known faults:
  - Drawing contexts (`openbf2.mt.drawContexts` with `BF2_DX_CTXEFFECT=1`) lose the Direct3D 12 device about a second after the camera is ready. Cause not found. Direct3D 11 with contexts is not tested. One real counting fault was found in the code afterwards (a context slot opened twice in one frame was counted twice) and is fixed in a newer commit; it is not known whether it caused the device loss.
  - Drawing contexts, state of 2026-12-24: the game runs, but the far hills of Dragon Valley are drawn magenta (cause not found) and memory grew from about 5 to 15 GB in one run. A cause of the growth was found by reading the code: an effect that the draw thread writes only while contexts record kept one copy of all its values per frame. The repair (the copies go as soon as no recording thread can ask for them) is **not built or run yet**.
  - Shadow edges, water and particles are not compared with Direct3D 9 in pictures.
  - Flicker of overlapping meshes at a distance (depth fighting) is the same kind as on Direct3D 9 (same depth format by default). `BF2_DX_REVDEPTH` and `BF2_DX_OBJSTEP` try to reduce it and are not built.
- Test code marked `[TEMP]` is still in this snapshot (extra variables starting with `BF2_DX_`, for debugging). It will be removed.
- Not covered: x86 client, server, Linux, MSAA with depth textures, other graphics cards.

## Switches (environment variables, read at start)
All are off unless the Default column says otherwise. `=2` runs the shortcut and the old path side by side and counts differences (the log line `[NAME check]` must show 0).
Status: **tested** = built and run at `e2e2ccb04`; **not built** = newer.

### Frame chain
| Variable | Values | Default | Status | What it does |
| --- | --- | --- | --- | --- |
| `BF2_DX_FAST` | 1 | off | tested | One switch for the set of frame-chain savings that were measured together. |
| `BF2_DX_FRAMES` | 1-4 | 2 | tested | Frames in flight. More frames: faster, more input delay. |
| `BF2_DX_FRAMEAHEAD` | 1-3 | 1 | tested | How many frames the draw thread may run ahead of the submit thread. |
| `BF2_DX_CHUNK` | draws | 0 | tested | Hand the recorded draws to the submit thread in pieces of this many draws. |
| `BF2_DX12_EXECUTE` | draws | built-in | tested | DX12: send the open command list to the graphics card once it holds this many draws. |
| `BF2_DX12_CUT` | draws | off | older | DX12: cut a list in the middle of a replay. |
| `BF2_DX_DEFER`, `BF2_DX_SPLIT` | set | off | tested on older commits | The draw thread only records; a submit thread (and with SPLIT a translate thread) does the rest. |
| `BF2_DX_PARALLELX` | 2-4 | off | tested on older commits | More translate workers (needs DEFER or SPLIT). |
| `BF2_DX12_PARALLEL` | 2 | off | tested on older commits | DX12: record command lists in parallel. |

### Per-draw savings
| Variable | Values | Default | Status | What it does |
| --- | --- | --- | --- | --- |
| `BF2_DX_CAPFAST`, `BF2_DX_CHANGELOG`, `BF2_DX_RADIRECT`, `BF2_DX_PIPELAST`, `BF2_DX_CONSTREF`, `BF2_DX_PACKREF`, `BF2_DX_PACKSTATE` | 1, 2 | off | tested | Copy less per draw and skip work whose inputs did not change (draw capture, parameter writes, pipeline lookup, constants, texture and buffer references, render and sampler state). Since the commit "Fewer reference counts per draw" (not built yet) `PACKREF` also covers the draws of `BF2_DX_DRAWRUN`. |
| `BF2_DX_SAMEVALUE` | 1, 2 | off | tested | A parameter write of the value already there does not count as a change. |
| `BF2_DX_NOSTATELOCK` | 1 | off | tested | No device lock for state setters on the thread that draws. |
| `BF2_DX12_VIEWCACHE` | 1, 2 | off | tested | DX12: a texture table that equals an earlier one in the frame is not copied again. |
| `BF2_DX_PASSPLAN`, `BF2_DX_PLANCHECK` | 1 | off | tested | Compiled effect pass: a flat list of states and a direct constant copy. `PLANCHECK` compares with the old path. |
| `BF2_DX_FLATPASS` | set | off | older | Flatten effect passes. |
| `BF2_DX_FRAMEMEM` | 1 | off | not built (rules rewritten) | Constants of a draw are packed into memory that belongs to the frame. A block names its memory by a generation number, so a late reader sees that it is gone. |
| `BF2_DX_COMMITOPS` | 1, 2 | off | not built | A commit walks only the states that can change. |
| `BF2_DX_PASSREOPEN` | 1, 2 | off | not built | Opening the pass that is already open does only a commit when nothing wrote to the state in between. |
| `BF2_DX_QUADRUN` | 1 | off | not built | HUD and minimap quads: one effect begin for neighbour batches of the same pass. |
| `BF2_DX_SMALLPACKET` | 1, 2 | off | not built | Version counters replace the per-draw compare of the whole render and sampler state; one reader for all draw packets. |
| `BF2_DX_TERRFAST` | 1, 2 | off | not built | Float effect parameters (terrain per-patch and per-detail-level constants, water, sky) use the fast setter of `BF2_DX_RADIRECT` (which must be on). |
| `BF2_DX12_BARRIERBATCH` | 1, 2 | off | not built | DX12: resource transitions go to the list in one call before the next draw, clear or copy. |
| `BF2_DX12_PASSKEEP` | 1, 2 | off | run in the game 24.12 (Dragon Valley), same picture | DX12: a command list that draws into the same textures as the list before goes on without giving them back to the shaders in between (turns `BF2_DX12_BARRIERBATCH` on). 2 also checks the state of every texture in the order of the queue. |
| `BF2_DX_PIPESWEEP` | 0 | **on** | not built | Pipelines of shaders that are gone (previous map) are removed from the cache when it has doubled. `0` turns it off. |

### Picture
| Variable | Values | Default | Status | What it does |
| --- | --- | --- | --- | --- |
| `BF2_DX_REVDEPTH` | 1 | off | not built | DX11 and DX12: reversed 32-bit float depth for the world buffers (1 at the near plane). Shadow maps keep their own depth. Direct3D 9 never sets it. |
| `BF2_DX_OBJSTEP` | tenths of a millimetre | 0 | not built | Pushes each static mesh towards the camera by 0 to 3 fixed steps taken from a hash of its name and place; equal-distance entries are ordered by place. |
| `BF2_DX_OLDNULLTEX`, `BF2_DX_NOASMVERSION`, `BF2_DX_NOPROFILETABLE` | 1 | off | tested | Go back to the behaviour before the 2026-12-22 fixes (black trunks, bright leaves, half sun on vehicles). |
| `BF2_DX_NOFOGCLAMP`, `BF2_DX_NOCOLORCLAMP` | set | off | tested | For tests: do not clamp the vertex fog factor or colours. |

### Drawing contexts
`openbf2.mt.*` values (engine options, set here with `BF2_MT=name=value,name=value`, see [multithreading](multithreading.md)): `drawContexts` 0 = off, 1 = shadow list on a worker, 2 = also the terrain lists, 3 = ordered contexts (every list and part keeps its place in the order of the frame); `workers` = most worker threads that may record at once; `domain=1` = the process uses a CPU set of its own (see the multithreading page). Drawing contexts need `BF2_DX_CTXEFFECT=1` here. All of this part is **faulty on Direct3D 12** (device lost, see above) and **not tested on Direct3D 11**.

| Variable | Values | Default | Needs | Status | What it does |
| --- | --- | --- | --- | --- | --- |
| `BF2_DX_CTXEFFECT` | 1 | off | `drawContexts` | tested 23.12 11:00, faulty on DX12 | Each context has its own effect state. |
| `BF2_DX_CTXRETURN` | 0 | **on** | CTXEFFECT | built and run only in a small test program, not in the game | What a drawing context writes to an effect goes back to the shared values at the end of the frame. Before, a value that the engine sets only when it changes was gone in the next frame: the far hills were flat green. `0` turns it off. |
| `BF2_DX_CTXLISTS` | hex mask | 0 | CTXEFFECT, `drawContexts=3` | tested 23.12 11:00, faulty on DX12 | Which world lists go to a context (1 overgrowth, 2 grass, 4 roads, 8 sky, 0x10 decals, 0x20-0x40 particles, 0x80-0x100 sky 1-2, 0x200 particles 2, 0x400 HUD list, 0x800 with 0x400: nametags and sun flare in the HUD context). 0x1000 (not built yet): the particles, the weather and the water, transparent and additive queues go to a context when a frame has many of them (`BF2_DX_CTXBUSY`, default 24 calls or entries), otherwise the draw thread records them. |
| `BF2_DX_CTXQUEUES` | 2-6 | off | CTXEFFECT, `drawContexts=3` | not built yet | The opaque world queues are cut into ranges; all but the last are recorded on contexts. The plants that are added later (`openbf2.mt.worldBeside`) go into second queues of their own, so nobody waits for the ranges. |
| `BF2_DX_CTXQUEUESALL` | 1 | off | CTXQUEUES | not built yet | The last range and the plants go to contexts too: the draw thread records none of the opaque meshes. Needs free processors (`BF2_DX_CTXMAX`, now up to 10 by default). |
| `BF2_DX_CTXSPLIT` | 1 | off | CTXQUEUESALL, CTXEFFECT, DRAWRUN | run in the game 24.12 (Karkand), same picture: 820 FPS without, 1288 with it, Direct3D 9 1293 | One shader queue may be cut into parts for several contexts, in the order in which one thread would draw it, and two contexts may draw with one shader. For places where nearly everything has the same shader (Karkand: 205 of 255 entries, one context recorded for 1 ms). The draw thread waits for no range. |
| `BF2_DX_CTXEXPAND` | 1 | off | `drawContexts=3`, DX12 or DX11 | tested 23.12 11:00 | The context thread translates its list itself, so the submit thread has less to do. `BF2_DX_CTXEXPAND_MIN=<calls>` sets the smallest list that is translated there. |
| `BF2_DX_CTXMIN`, `BF2_DX_CTXMAX` | calls | 0 | `drawContexts` | older, not checked at 11:00 | Lists with fewer (or more) recorded calls than this stay on the draw thread. |
| `BF2_DX_PLANSAMPLERREF` | 0 = off | on | `BF2_DX_FAST` | not built yet | A pass that names its samplers (`Sampler[1] = (sampler0Clamp);`, used with assembler pixel shaders) gets a pass plan and can take draw runs. The first terrain pass is such a pass; without this it takes the old, slow walk for every draw. |
| `BF2_DX_SAMPLER` | 1, 2 | off | none, also with Direct3D 9 | not built yet | Measurement only: every 20 seconds the log gets the functions that the draw thread spends its time in (`[TEMP sampler]`), with a call tree. 2 = also the drawing contexts and the layer threads. |
| `BF2_DX_CTXTERRPAR` | 1, 2 | off | drawContexts 3, CTXEFFECT | bench only, not run in game | The two terrain lists record at the same time. 1: the second list starts at its turn and does not wait for the first. 2: it starts together with the first one, before the world pass, and gets its place in the frame later (`contextPlace`). Both values turn `BF2_DX_CTXEFFECTSIDE` on, because both lists use one effect. |
| `BF2_DX12_KEEPALIVE` | frames | off | DX12 | not built yet | Keeps released buffers and descriptors alive for this many frames (finds use-after-release device loss). Surplus uploads, large uploads, retired heaps and ahead-retired buffers go through the same delayed release. |
| `BF2_DX12_KEEPALIVE_MB` | MB | 1024 | KEEPALIVE | not built yet | Cap of memory held by KEEPALIVE. |
| `BF2_DX12_KEEPALIVE_LOG` | 1 | off | KEEPALIVE | not built yet | Keeps a ring of the last 8192 released resources and prints the matching one at the first device loss. |
| `BF2_DX_CTXOWNERCHUNK` | 1 | off | CHUNK | not built yet | With drawing contexts open, the owner thread also hands over CHUNK pieces and they are recorded ahead. |
| `BF2_DX_CTXEFFECTSIDE` | 1 | off (on with CTXTERRPAR) | drawing contexts | not built yet | Technique and pass state of an effect that a context worker uses live in that worker's own table, not in the shared fields (lets two workers play lists on one effect). |
| `BF2_DX12_EXECMERGE` | 1 | off | CTXRECORD | not built yet | The submit thread sends ready recorded lists (up to 8) with one ExecuteCommandLists and one Signal. |
| `BF2_DX12_EXECLAZY` | 1, or most draws per list | off | CHUNK | built and run only in a small test program, not in the game | The pieces of a frame that already wait go to the graphics card in one ExecuteCommandLists. Before, every piece had an ExecuteCommandLists and a Signal of its own. The list is still sent at once when nothing waits, at 200 draws (or the number given) and at the present. |
| `BF2_DX12_QUEUETHREAD` | 1, or microseconds of looking for work before sleeping (1 = 50) | off | - | not built yet | ExecuteCommandLists, Signal and Present run on a thread of their own, in order. The submit thread records the next frame while Present runs. The index of the next back buffer is counted and compared with the real one after every present; the first 64 presents of a swap chain, and 64 after a difference, are waited for. |
| `BF2_DX12_VIEWKEEP` | 1 | off | FASTBIND | built and run only in a small test program, not in the game | The texture tables stay in one heap from frame to frame, so a draw with textures that were drawn before copies nothing. Before, every frame copied the descriptors of every draw again. Replaces VIEWCACHE when both are on. |
| `BF2_DX12_COMPUTE` | 1, 2 | off | D3D12 | not built yet | RHI compute: Storage (raw) buffers, cs_5_0 pipelines, dispatch with 16 root constants + 4 root SRV + 4 root UAV, indirect indexed draw. D3D11 refuses (says so once). 2 = start-up self check (two chained dispatches read back; `[COMPUTE check]` must show 0 differences). Used by the later GPU-driven switches. |
| `BF2_DX_INSTANCE` | 1, 2 | off | DEFER (submit thread translate) | not built yet | Neighbouring draws that differ only in vertex shader constants (same shaders, states, textures, streams, index range, pixel constants; opaque, depth write on) become one instanced draw. The vertex shader variant is made from the effect source (assigns the differing globals from cbuffer b3 by SV_InstanceID), built on a helper thread; plain draws until ready. 2 = checks every group (`[INSTANCE check]` 0 differences). `[INSTANCE]` line every 10 s: draws seen, groups, joined, resortable, refused by reason. |
| `BF2_DX_DYNSTATE` | 1, 2 | off | `BF2_DX_FAST=1` | not built yet | A pass state that comes from a parameter (`ZFunc = (dwZFunc)`; the HUD shader has nine per pass) is computed only when that parameter was written since the last time. Before, every BeginPass and CommitChanges looked the parameter up by name and built a value object in heap memory for each such state. 2 = also computes the old way and compares (`DYNSTATE` in the check lines, 0 differences). |
| `BF2_DX12_FASTBIND` | 1 | off | DX12 | not built yet | A draw sends the GPU only what changed for the shaders it uses. Before, a new vertex buffer sent all ten buffer slots, a new texture copied a table of 16 descriptors, every static buffer got a barrier in every list, and its state was looked up in a tree for every draw. Now: only the changed slots, tables as long as the last texture the shader reads, no table for a stage that reads none, and no barrier for buffers that are only read. To find a fault, a sum of 2 (buffers), 4 (tables) and 8 (pipeline and scissor) switches on a part of it. |
| `BF2_DX_CBDIRECT` | 1 | off | `BF2_DX_FRAMEMEM=1` (part of `BF2_DX_FAST=1`) | not built yet | The shader constants of a draw (about 2.5 KB) are written once. Before, they were copied again on the translate thread and on the submit thread. On DX12 the memory the draw thread writes is memory the GPU can read, and it is used again only when the GPU is done with it. On DX11 one of the two copies goes away. The start of the log says which of the two is active. |
| `BF2_DX_CTXLIVE` | 1 | off | `BF2_DX_CTXEFFECT=1`, `openbf2.mt.drawContexts` 1-3 | not built yet | The copies of an effect that the drawing contexts and the owner snapshots work with are kept and filled again. Before, every context built a new copy of each effect it touched, in every frame: one heap block per parameter, and all names, copy plans and pass plans again. The recording thread also gives them back, not the draw thread. |
| `BF2_DX_STRUCTPLAN` | 1 | off | `BF2_DX_FAST=1` | not built yet | Shaders with a struct constant (the lights of the mesh shaders) get their constant block by plain copies, as all other shaders do. Before, one struct sent the whole shader through a slow conversion at every draw. Each such plan is compared once with the slow way before it is used; on a difference (`[STRUCTPLAN]` in the log) the slow way stays. |
| `BF2_DX_DRAWRUN` | 1, 2 | off | `BF2_DX_FAST=1` | run in the game 24.12 (Karkand, Fushe): 80 of 100 mesh draws are records, 0 differences in 26 million comparisons, same picture. Karkand 1288 FPS before, 1597 with textures in the runs, Direct3D 9 1303 | Draws of a recorded terrain list that differ only in shader values, textures, vertex buffer and index range, and neighbour HUD batches that differ only in their textures and vertices, and the entries of a mesh queue (objects, vehicles, soldiers, plants) with the same shader and vertex declaration, are handed to the layer as changes to the draw before: no effect values, no CommitChanges, no draw packet per draw. The GPU gets the same draws in the same order. Meshes also need `openbf2.mt.directParams` (on by default) and, for shaders with lights, `BF2_DX_STRUCTPLAN=1`. `BF2_DX_DRAWRUNPARTS` = 1 lists and HUD, 2 meshes, 3 both (default). Works on DX11 and DX12 without shader changes. 2 = draw normally and compare every draw (`[DRAWRUN check]` 0 differences). `BF2_DX_DRAWRUNMAX` = most draws per packet (64). `BF2_DX_DRAWRUNLOG=1` prints counts every 10 s. |
| `BF2_DX_LOCKUSED` | 0 | on | - | not built yet | A vertex or index buffer lock copies only the part that the caller says it wrote (HUD quads, HUD shapes, text, terrain shadow indices). The engine locks these ring buffers whole, up to 1 MB, and D3D9 maps them for free; this layer copied all of it twice per lock. 0 copies the whole lock as before. |
| `BF2_DX_LOCKPLACE` | 1 | off | - | not built yet | D3D12 only. A dynamic vertex or index buffer (HUD, text, particles, rain, decals, terrain indices) is written straight into memory that the graphics card reads. Before, each lock was copied up to three times: into the list, into the translated list and into upload memory. No command goes into the lists, so a lock no longer ends a run of draws (`BF2_DX_DRAWRUN`), and more lists can be recorded ahead (`BF2_DX12_CTXRECORD`). At most 256 MB; past that the copies come back. |
| `BF2_DX_FRAMEFENCE` | 1 | off | - | not built yet | D3D12 only. The wait for the graphics card after Present uses the numbers the submit thread keeps for every present, in place of an event query of its own. The query costs one more command list, one more `ExecuteCommandLists` and one more signal in every frame. Same ring length, so the same delay. |
| `BF2_DX_PACEMS` | milliseconds, e.g. `4` | 0 | `BF2_DX_FRAMEFENCE=1` | not built yet | A frame that was handed over less than this long ago may stay unfinished: one frame more than the ring. With the ring alone the submit thread and the card must both finish inside one frame of the draw thread. Long frames keep the ring, so a scene the card cannot keep up with gets no extra delay. |
| `BF2_DX_UPLOADLOG` | frames | off | - | not built yet | [TEMP] log: every so many frames, the ten buffers and textures that copied the most bytes. |
| `BF2_DX_CTXOPENFAST` | 1 or 2 | off | drawing contexts | not built yet | A context open takes over the owner state with less work: holds only changed slots, copies maps only when different, stamps only on change, constant registers only when one side wrote them (they are 11 of 13 KB). 2: the worker thread copies the state from a picture that several contexts share (not built yet). |
| `BF2_DX_CTXHUDLATE` | 1 | off | `drawContexts=3`, CTXEFFECT | not built yet | The draw thread does not wait for the HUD context at the end of the frame; the present is queued behind its place. Textures of a cleared HUD list stay referenced until the draw thread releases them. |
| `BF2_DX_CTXFRAMELATE` | 1, or a hex mask of slots | off | `BF2_MT=drawContexts=3`, `BF2_DX_CTXEFFECT=1` | not built yet | The draw thread does not wait at the end of the frame for the contexts of plants, grass, roads, sky, decals, particles, weather and HUD (slots 3 to 12 and 15). Present is queued behind them and the next frame starts beside them. What frees engine objects still waits for the last of them. The first terrain list, shadows and the world queues are always waited for. The second terrain list may stay too when the mask names it: `9ffc` = everything that can stay (not built yet). |
| `BF2_MT_POOLFAST` | 1, or microseconds | off | `openbf2.mt.workers` | run in the game 24.12 (Dragon Valley), same picture | Job pool of the game thread, with every renderer: a job no longer waits for workers that wake up too late to help, and the workers wait awake for 200 us between jobs. The game thread and the draw thread also wait awake for each other before they offer their processor to other threads. |
| `BF2_MT_COREWAIT` | 1, 2 | off | - | run in the game 24.12, same picture, no gain: leave it off | All renderers, AMD processors: a thread that waits awake stops until the number it waits for is written (MONITORX, MWAITX), so the other thread of its core runs faster. 2: the core may also enter its first sleep state. |
| `BF2_MT_HUDTHREAD` | 1 | off | `openbf2.mt.hudJob`, `openbf2.mt.listJob` | run in the game 24.12, same picture, no gain: leave it off | All renderers: the HUD is painted on a thread of its own. Without it the thread that builds the draw lists paints it, so the game thread waits for all lists of the last frame before it starts the HUD and the object pass of the next one. |
| `BF2_DX12_FRAMESLOTS` | 2, 3, 4 | 2 | DX12 | run in the game 24.12 (Dragon Valley), same picture | How many frames have transient memory of their own. With 2 the submit thread waits for the graphics card at each frame start, and `BF2_DX_PACEMS` and `BF2_DX12_CTXRECORD` cannot work ahead. Also raises the frame latency limit and the buffers of the swap chain; the frame limit stays with the draw thread. |
| `BF2_DX12_PIPEAHEAD` | 1 | off | DX12, a shader store | not built yet | Pipelines made before their first draw (`Gfx11/rhi/RhiPipelineAhead.h`). The graphics driver compiles a shader pair when its pipeline is created, which stopped the first draw. `pipelines.bin` in the shader store remembers every pipeline that was made; the shader threads (`BF2_SHADER_THREADS`) make the known ones as soon as an effect is loaded. The first visit to a place still makes them in the draw, the next start does not. Also: effects with equal shader byte code share one shader object and so one pipeline. The log says at a level change how many were made ahead, used and made in a draw (`pipelines since the last level`). |
| `BF2_DX_LISTSPLIT` | 1, 2, 3 | off | `openbf2.mt.listJob`, `openbf2.mt.listStages` | run in the game 24.12 (Dragon Valley), same picture | Two threads build the draw lists of a frame: terrain, plants and particles on one, grass, roads and sky on the other. The builder threads also wait awake for their next job. The particles and the roads and sky go to the thread that is free first. 2: the roads and sky also start beside the shadow maps. 3 (not built yet, needs `BF2_DX_CTXTERRPAR=2`): as 1, and the draw takes the first terrain list while the second one is still recorded, and the plants go to the thread that is free first. |
| `BF2_DX_CTXPACK` | 1 | off | `drawContexts=3`, follows `BF2_DX_PACKREF`, `BF2_DX_PACKSTATE`, `BF2_DX_SMALLPACKET` | not built yet | Contexts make the same small packets as the draw thread, and a job holds each shader once instead of once per draw. Effects and state managers of a context keep plain pointers of their textures. `BF2_DX_CTXTEXREF=1`: they hold references again (to find a fault). |
| `BF2_DX_CTXHOLD` | 0 | on | drawing contexts | not built yet | A context keeps the holds it lets go of and gives them to the next bind of the same object, so the count of a texture or buffer that all contexts use changes about once per list. 0 = count every bind at the object. |
| `BF2_DX_CTXPOOL` | 1, or a number of threads (at most 16) | off | `drawContexts=3` | not built yet | A few threads take the lists of all contexts from one queue, instead of one thread per slot. 1 = 3 to 8 threads, by the free processors. `BF2_DX_CTXMAX` has no effect then. `BF2_DX_CTXSPIN` = how long a thread looks for work before it sleeps (50 us unless set). |
| `BF2_DX_UPLOADMB` | MB, 0 = off | 32 | none | not built yet | Texture and buffer uploads that no draw follows go to the submit thread when this much waits. Before, a whole level load stood in one command list. |
| `BF2_DX_DROPCOPY` | 1 | off | none | not built yet | The system memory copy of a texture that nobody locked for 600 frames is given back. A later lock reads it from the graphics card once (a short stall) and then the copy stays. |
| `BF2_DX_MEMLOG` | 1 | off | none | not built yet | Every 10 seconds one `[mem]` line: private memory, graphics memory in use and allowed, textures, targets, system copies, idle jobs, arenas, upload pages, compiled shaders. |
| `BF2_DX_CTXHELP` | 1, 2, 3 (sum) | off | CTXPOOL, `drawContexts=3` | run in the game 24.12 (Karkand): 1556 FPS with 3, 1597 without: no gain | 1 = the threads take the lists that the draw thread waits for at the end of the frame before those that may go on into the next frame. 2 = the draw thread records such lists itself there, as long as no thread has taken them, instead of waiting. |
| `BF2_DX_CTXSTEALMIN` | number, at least 8 | 48 | CTXSPLIT | run in the game 24.12: 24 is slower (Karkand 1328 against 1597), 96 and 160 are the same as 48 within the noise (Fushe) | Least number of entries in one part of the opaque world queues. With `BF2_DX_CTXSPLIT=1` there are up to 12 parts: 24 gives twice as many parts as 48, so the threads finish closer together, at the price of one more start of a context per part. |
| `BF2_DX_CTXSTEAL` | 1 | off | CTXQUEUES, `drawContexts=3` | not built yet | The opaque world queues are cut into up to 8 smaller ranges (`BF2_DX_CTXSTEALMIN` = least entries per range, default 48). A context that is free takes the next range, otherwise the draw thread records it itself. The order of the pieces in the frame does not change. With `BF2_DX_CTXQUEUESALL=1` all pieces go to contexts instead, and a frame with many entries is cut into up to 6 pieces (not built yet; before, the draw thread kept a large part of the world on heavy maps). |
| `BF2_DX_CTXSPIN` | microseconds | 0 | `drawContexts` | not built yet | A worker that has finished looks for new work this long before it sleeps. Costs a busy processor. |
| `BF2_DX_HANDOFF` | microseconds (try 300) | 0 | `BF2_DX_FAST=1` | not built yet | The draw, translate and submit threads wait awake this long before they sleep, without touching the queue lock, and a change wakes only the thread it is for. Before, each of about seven pieces per frame woke every sleeping thread, and a sleeping thread needs 20 to 60 microseconds to start. The draw thread also waits awake for a drawing context. |
| `BF2_DX_CTXCPUSET`, `BF2_DX_CTXBASE`, `BF2_DX_CTXCHUNK`, `BF2_DX_CTXEARLY` | 1 / threads / draws / 0 | off, 8, off, on | `drawContexts` | CTXCPUSET not built yet, others older and not checked at 11:00 | CPUSET: count the processors of the CPU set, not of the affinity mask, for the worker limit. BASE: busy threads assumed outside the workers. CHUNK: the owner's pieces are cut at this many draws. EARLY: `0` turns off an early hand-over of the first piece. |
| `BF2_DX12_CTXRECORD` | 1 | off | CTXEXPAND, `drawContexts=3`, DX12 | not built yet | Lists are recorded into DX12 command lists by the context threads before the submit thread reaches them; the submit thread only executes them. Lists with uploads, copies, queries, a swap chain target, or a dynamic buffer without a discard in front stay on the old way. The log line `[ctx] CTXRECORD` says how many and why not. |
| `BF2_DX12_RECWORKERS` | 0-3 | 0 | CTXRECORD, `BF2_DX_SPLIT` | not built yet | Threads that record the owner's own pieces the same way. |
| `BF2_DX_CTXLOG` | 1 | off | `drawContexts` | older, not checked at 11:00 | Log: what the draw thread does around the contexts (open, wait, join). Not for frame rates. |

### Shader compiling
With a new shader text the first level load compiles about 1330 effects. Before, one core did that in 16 minutes, and pixel shaders were compiled once more in the middle of play.

| Switch | Values | Default | Status | What it does |
| --- | --- | --- | --- | --- |
| `BF2_SHADER_THREADS` | 0-16 | a quarter of the logical processors, 1 to 6 | not built yet | Threads of the lowest priority for shader compiling. The warm-up of a level load reads and preprocesses the effects on the main thread and compiles them on these threads (`RendDX9/Ra/ShaderPrecompile.h`). In play, half as many threads make the pixel shaders of a new effect ready before its first draw (`Gfx11/d9/LinkAhead.h`). A thread that needs a shader another one is making takes the next effect first and comes back to this one. 0 = one core, as before. |
| `BF2_SHADER_SHARE` | 0, 1, 2 | 1 | not built yet | 1 = two effects that need the same shader compile it once. The store is addressed by the part of the text that the shader depends on (`Gfx11/fx/ShaderKey.h`). In a measured warm-up only 719 of 2700 shaders were different. 0 = the whole text is the key, as before. 2 = check: compiles every shared shader all the same and compares (`[shader share] DIFFERENCE`, must never appear; slow). |
| `BF2_SHADER_QUICK` | 0, 1, 2, 3 | 1 | not built yet | Leaves out the optimiser of the HLSL compiler, which takes most of the time for a large pixel shader. 1 = for the pixel shader as it stands in the effect, which is only read for its constants and samplers and never drawn with. 2 = for the linked pixel shaders too, and the pixel shader of the effect is not compiled at all: the form linked to the vertex shader of its pass is read instead. The graphics driver alone optimises them (effect on the frame rate not measured yet). 3 = as 2, and the optimised shaders are made while the game runs, for the next level or start (`BF2_SHADER_LATER`). An optimised shader in the store is always preferred. 0 = the optimiser runs for all, as before. Outside the game (wine, 4 threads, two permutations of the enhanced static mesh): 0 = 31 s, 3 = 3.5 s, and the shaders optimised later are byte for byte those of 0. |
| `BF2_SHADER_LATER` | 0-4 | 2 | not built yet | Threads of idle priority that make the optimised shaders with `BF2_SHADER_QUICK=3`, after the warm-up of a level (`Gfx11/fx/ShaderLater.h`). A shader that waits has a `.todo` file in the store, so a later start goes on where this one stopped. 0 = none; use it when measuring the frame rate. |

The store is the folder `Documents\Battlefield 2\cache\_shared\dx11` or `dx12`, for all mods together. The older place, `dx11-shader-cache` or `dx12-shader-cache` beside the game, is still read, and used when Documents cannot be written. The other caches and the shader sets of a mod: [shader sets](tutorial-shader-sets.md) (not built yet). Two text files in it are learned while playing: `links.txt` (the alpha test and fog each pixel function is drawn with) and `effects.txt` (effects that the warm-up did not know). Keep both when you replace the shaders: they make the next first start complete. A pixel shader is made ready only for the alpha test and fog that its pass can have, and the 24 effects of BF2 that no level load names (water, trees, roads) are built in, so an empty store is complete at the first level load too (not built yet). Older stores still work.
The renderer log says what happened: `[WARMUP] N shader thread(s): ...` after a warm-up, and `shader links since the last level: ...` at the next level load.

### Measuring and fault finding
Each of these costs time. Do not read frame rates from a run that has one on.
`BF2_DX_PERF=1` (per-frame cost lines), `BF2_STAGETIMES=1` (time and, since the last commit, device call counts per part of the frame), `BF2_DX_INPUTLAT=1`, `BF2_DX_FRAMETIMES=<file>`, `BF2_DX_SAMPLE=1` (thread sampler), `BF2_DX_GPUTIME=1` (graphics card time), `BF2_RENDDX9_LOG=<file>`, `BF2_GFX_DX12_DEBUG=1`, `BF2_GFX_DX12_GBV=1` (debug layer, GPU validation), `BF2_GFX_DX12_DRED=1` (device removed report; since the last commit it names the command list and the memory at the fault), `BF2_DX12_SYNC=1` (run every list to its end), `BF2_DX_LOCKFPS=<n>` (frame cap for tests), `BF2_DX_UAFMARK` (poison released objects).

### Other switches (fault finding and old paths)
All off unless the text says otherwise; most are marked `[TEMP]` in the code and will go.

| Variable | What it does |
| --- | --- |
| `BF2_DX_ASYNCSUBMIT`, `BF2_DX_SPIN`, `BF2_DX_CHUNKUS`, `BF2_DX_CHUNK_FIRST`, `BF2_DX_FENCERING`, `BF2_DX12_LATENCY`, `BF2_DX12_BUFFERS` | Submit thread on its own; spin time of the submit thread; chunk by time and size of the first piece; the three single frame-chain values that `BF2_DX_FRAMES` sets together. |
| `BF2_DX12_PARALLEL_MIN`, `BF2_DX_PARALLELX_MIN` | Smallest batch / run for the parallel recording and translation (older switches). |
| `BF2_DX_FASTQUERY`, `BF2_DX_FRAMEMEM_POISON`, `BF2_DX_NOJOBPOOL`, `BF2_DX_OLDLOCK`, `BF2_DX_FLUSHEACH` | Query shortcut; poison freed frame memory; no job pool; old device lock; flush after every draw. |
| `BF2_DX_NOELIDE`, `BF2_DX_NOFASTSET`, `BF2_DX_NOCONSTSKIP`, `BF2_DX_NODIRECTCONST`, `BF2_DX_NOCOPYPLAN`, `BF2_DX_NOPLAN`, `BF2_DX_NOPASSCACHE`, `BF2_DX_NONAMECACHE`, `BF2_DX_NOSAMPLERFAST`, `BF2_DX_FULLREGS`, `BF2_DX_PASSCACHE`, `BF2_DX_ROWMASK`, `BF2_DX_NORMSWAP` | Turn single shortcuts off (default on) or back to the old path, to find which one causes a fault. `BF2_DX_PASSCACHE=2` compares with the old path. |
| `BF2_DX11_CBRING`, `BF2_DX11_FLIP`, `BF2_DX11_NOSTATECACHE`, `BF2_DX_NOREADONLYDEPTH`, `BF2_DX12_CONVERT`, `BF2_DX12_PADCB` | Backend options: constant buffer ring, flip-model swap chain, no state cache (DX11); no read-only depth; vertex conversion mode; padded constant buffers (DX12). |
| `BF2_DX_B_NOCONVCACHE`, `BF2_DX_B_NOPIPECACHE`, `BF2_DX_B_NORANGED`, `BF2_DX_B_NOREADABLE`, `BF2_DX_B_NOSAMPLERCACHE`, `BF2_DX_B_SKIP`, `BF2_DX_RANGEDALL`, `BF2_DX_NOCONV` | `[TEMP]` bisect switches: one cache or path off at a time. |
| `BF2_DX_A2C`, `BF2_DX_MSAA`, `BF2_DX_MSAAMISMATCH`, `BF2_DX_CLAMP`, `BF2_DX_VSCOLORCLAMP`, `BF2_DX_BANDSHIFT`, `BF2_DX_FORCEMIP0`, `BF2_DX_MISSING`, `BF2_DX_PIXEL` | Picture options and tests: `BF2_DX_A2C=0` and `BF2_DX_MSAA=0` turn alpha-to-coverage and multisampling off (default on); the others change clamps, mip level, missing-texture handling or a test pixel. |
| `BF2_DX9_FAILLOG`, `BF2_DX9_GEC`, `BF2_DX9_LEGACY31`, `BF2_DX9_SKIPPS1X`, `BF2_DX9_SM3` | Options of the Direct3D 9 shaped layer: failure log, shader model 3 path, legacy 3.1 behaviour, skipping pixel shader 1.x. |
| `BF2_DX_BLACKWATCH`, `BF2_DX_CONSTDUMP`, `BF2_DX_CUBELOG`, `BF2_DX_DECLLOG`, `BF2_DX_DENORMLOG`, `BF2_DX_DRAWFRAME`, `BF2_DX_DRAWSTATS`, `BF2_DX_FRAMELOG`, `BF2_DX_LOCKSTATS`, `BF2_DX_MIPLOG`, `BF2_DX_NULLTEXLOG`, `BF2_DX_PROFILELOG`, `BF2_DX_SHOTAT`, `BF2_DX_SHOTDIR`, `BF2_DX_SKIPDRAWS`, `BF2_DX_TARGETLOG`, `BF2_DX_THREADLOG`, `BF2_DX_TRACE`, `BF2_DX_QPC`, `BF2_DX_NOPERF`, `BF2_DX_SAMPLER` | Logs and dumps for fault finding: each costs time; do not read frame rates from a run that has one on. |

| Variable | Default | What it does |
| --- | --- | --- |
| `openbf2.mt.*` | per switch | Engine threading switches (included from the base), see [multithreading](multithreading.md). |

## Requires
`bf2cebase` (BF2CE base). No other branch. This branch does not include the settings file loader, so values are not saved between starts: see `base/rf/feature/client-settings-file`.
