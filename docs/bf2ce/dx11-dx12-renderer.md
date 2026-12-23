# DX11 and DX12 renderer (work in progress)

## What it is
A Direct3D 9 shaped translation layer (`Code/BF2/Platform/Gfx11/d9`) sits between the engine and a small render
interface (`Gfx11/rhi`), which has a Direct3D 11 and a Direct3D 12 backend. The engine keeps calling Direct3D 9.
Effects (`.fx`) are compiled for shader model 5 and cached on disk. With Direct3D 9 selected, none of this code runs.

## How to use
Add `+dx11 1` or `+dx12 1` to the x64 client command line (or set `BF2_GFX_DX11=1` / `BF2_GFX_DX12=1`).
Without either, the client uses Direct3D 9 as before. If no Direct3D 12 device can be created, the client falls back to Direct3D 11 and writes a line to its log.

## Where it stands
- Last commit that was built and run: `e2e2ccb04`. Every newer commit is not built and not run.
- The picture on Direct3D 11 and Direct3D 12 matches Direct3D 9 closely in the places that were compared with pictures (colours, sun, leaves, trunks). Shadow edges, water and particles are not compared yet.
- **Direct3D 9 is still faster.** One PC, one graphics card (AMD RX 7900 XTX), 2560x1440, camera still, mean of one run each:

| Map and spot | Direct3D 9 | Direct3D 11 | Direct3D 12 |
| --- | --- | --- | --- |
| Dragon Valley, hills | 1508-1535 fps (0.65-0.66 ms) | 694-735 fps (1.36-1.44 ms) | 653-682 fps (1.47-1.53 ms) |
| Mashtuur City, street | 1361 fps (0.74 ms) | not measured | 821 fps (1.22 ms) |
| Fushe Pass, overview | 1461 fps (0.68 ms) | not measured | 562 fps (1.78 ms) |

  The lowest 1 % of frames on Dragon Valley: Direct3D 9 about 900-980 fps, Direct3D 12 about 480-510 fps. Direct3D 12 was measured with the frame-chain and per-draw switches below on, two frames in flight.
- Where one Direct3D 12 frame goes on the Dragon Valley spot (1.47 ms, `BF2_DX_PERF` and `BF2_STAGETIMES` on, so the clock itself is in the numbers): HUD and minimap quads 0.28 ms, terrain 0.51 ms, static meshes and plants 0.49 ms, water, sky, name tags and decals 0.16 ms. The draw thread is busy for the whole frame; the submit thread is busy 0.83 ms, the translate thread 0.29 ms. 385 draws and 66 effect begins per frame; the layer costs about 2 microseconds per draw. Graphics card time is not measured yet.
- Input to present on Direct3D 12 (all switches on): 3.6 ms mean, 4.8 ms for the slowest 1 %.
- Known faults:
  - Drawing contexts (`openbf2.mt.drawContexts` with `BF2_DX_CTXEFFECT=1`) lose the Direct3D 12 device about a second after the camera is ready. Cause not found. Direct3D 11 with contexts is not tested.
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
| `BF2_DX_CAPFAST`, `BF2_DX_CHANGELOG`, `BF2_DX_RADIRECT`, `BF2_DX_PIPELAST`, `BF2_DX_CONSTREF`, `BF2_DX_PACKREF`, `BF2_DX_PACKSTATE` | 1, 2 | off | tested | Copy less per draw and skip work whose inputs did not change (draw capture, parameter writes, pipeline lookup, constants, texture and buffer references, render and sampler state). |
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
| `BF2_DX_PIPESWEEP` | 0 | **on** | not built | Pipelines of shaders that are gone (previous map) are removed from the cache when it has doubled. `0` turns it off. |

### Picture
| Variable | Values | Default | Status | What it does |
| --- | --- | --- | --- | --- |
| `BF2_DX_REVDEPTH` | 1 | off | not built | DX11 and DX12: reversed 32-bit float depth for the world buffers (1 at the near plane). Shadow maps keep their own depth. Direct3D 9 never sets it. |
| `BF2_DX_OBJSTEP` | tenths of a millimetre | 0 | not built | Pushes each static mesh towards the camera by 0 to 3 fixed steps taken from a hash of its name and place; equal-distance entries are ordered by place. |
| `BF2_DX_OLDNULLTEX`, `BF2_DX_NOASMVERSION`, `BF2_DX_NOPROFILETABLE` | 1 | off | tested | Go back to the behaviour before the 2026-12-22 fixes (black trunks, bright leaves, half sun on vehicles). |
| `BF2_DX_NOFOGCLAMP`, `BF2_DX_NOCOLORCLAMP` | set | off | tested | For tests: do not clamp the vertex fog factor or colours. |

### Drawing contexts
`openbf2.mt.drawContexts` (an engine option, see [multithreading](multithreading.md)) records parts of the frame (shadow maps, terrain, HUD) on other threads. It needs `BF2_DX_CTXEFFECT=1` here. Status: faulty on Direct3D 12 (see above). Other switches of this part: `BF2_DX_CTXLISTS`, `BF2_DX_CTXQUEUES`, `BF2_DX_CTXMIN`, `BF2_DX_CTXMAX`.

### Measuring and fault finding
Each of these costs time. Do not read frame rates from a run that has one on.
`BF2_DX_PERF=1` (per-frame cost lines), `BF2_STAGETIMES=1` (time and, since the last commit, device call counts per part of the frame), `BF2_DX_INPUTLAT=1`, `BF2_DX_FRAMETIMES=<file>`, `BF2_DX_SAMPLE=1` (thread sampler), `BF2_DX_GPUTIME=1` (graphics card time), `BF2_RENDDX9_LOG=<file>`, `BF2_GFX_DX12_DEBUG=1`, `BF2_GFX_DX12_GBV=1` (debug layer, GPU validation), `BF2_GFX_DX12_DRED=1` (device removed report; since the last commit it names the command list and the memory at the fault), `BF2_DX12_SYNC=1` (run every list to its end), `BF2_DX_LOCKFPS=<n>` (frame cap for tests), `BF2_DX_UAFMARK` (poison released objects).

| Variable | Default | What it does |
| --- | --- | --- |
| `openbf2.mt.*` | per switch | Engine threading switches (included from the base), see [multithreading](multithreading.md). |

## Requires
`bf2cebase` (BF2CE base). No other branch. This branch does not include the settings file loader, so values are not saved between starts: see `base/rf/feature/client-settings-file`.
