# DX11 and DX12 renderer (work in progress)

## What it is
A D3D9-shaped translation layer (`Code/BF2/Platform/Gfx11/d9`) sits between the engine and a small render
interface (`Gfx11/rhi`), which has a Direct3D 11 and a Direct3D 12 backend. The engine keeps calling Direct3D 9.
Effects (`.fx`) are compiled for shader model 5 and cached on disk.

## How to use
Add `+dx11 1` or `+dx12 1` to the x64 client command line (or set `BF2_GFX_DX11=1` / `BF2_GFX_DX12=1`).
Without either, the client uses Direct3D 9 as before. If no Direct3D 12 device can be created, the client falls back to Direct3D 11 and writes a line to its log.

## Switches (environment variables, read at start)
| Variable | Values | Default | What it does |
| --- | --- | --- | --- |
| `BF2_DX_DEFER` | set (any value) | off | The draw thread records; a submit thread translates and presents. |
| `BF2_DX_SPLIT` | set | off | Translation and submit run on two threads. Includes DEFER. |
| `BF2_DX_PARALLELX` | 0-4 | off | Extra translate workers. Refused (with a log line) without DEFER or SPLIT. |
| `BF2_DX12_PARALLEL` | 0-n | off | DX12 only: record command lists in parallel. |
| `BF2_DX_CHUNK` | number | 0 | Hand over a list every n draws instead of once per frame (needs DEFER). |
| `BF2_DX_FLATPASS` | set | off | Experimental: flatten effect passes. |
| `BF2_DX_PASSPLAN` | set | off | Experimental, not yet built or run: compiled effect pass plan (per pass flat state list and direct constant copy). `BF2_DX_PLANCHECK` compares it with the old path. |
| `BF2_DX_OLDLOCK` | set | off | Use the old recursive mutex for the device lock. |
| `BF2_DX_NOFOGCLAMP` | set | off | Do not clamp the vertex fog factor to 0..1 (Direct3D 9 clamps it). For tests. |
| `BF2_DX_NOCOLORCLAMP` | set | off | Do not clamp vertex colours (see source). For tests. |
| `BF2_DX_UAFMARK` | set | off | Poison released objects to name a use after free. For debugging. |
| `openbf2.mt.*` | see [multithreading](multithreading.md) | per switch | Engine threading switches (included from the base). |

## Status
- Built and run on one PC and one GPU (AMD RX 7900 XTX), one map, DX11 and DX12, 120 s per run. 10 runs (DX12 default, DEFER, SPLIT, PARALLELX 2 and 4, DX12 parallel lists, FLATPASS, fog clamp off) ended normally with no crash.
- Fixed 2026-12-22: black far tree trunks and stumps (an unset texture parameter no longer overwrites the stage texture the engine set directly; `BF2_DX_OLDNULLTEX=1` = old), leaves twice too bright (the shader version of an asm block is read from its text; `BF2_DX_NOASMVERSION=1` = old), half sun on vehicles, weapons and soldiers (the engine starts its pixel-profile search at the Direct3D 9 result for the 1352 original effects: `ProfileTable.inc`; `BF2_DX_NOPROFILETABLE=1` = old). Mean leaf luminance in one picture: DX12 old 198.8, new 158.7, Direct3D 9 161.4.
- Shader caches are one folder per renderer: `Documents\Battlefield 2\mods\dx9|dx11|dx12\bf2|xpack\cache` (effects) and `dx11-shader-cache`, `dx12-shader-cache` beside the executable. The first start with each renderer builds its cache (about 1350 effects), the second start builds nothing. Old folders are not touched.
- Known faults: shadow edges, water and particles are not compared with Direct3D 9 in pictures yet; the vehicle and soldier light is checked by profile identity, not by a picture.
- Test code marked `[TEMP]` is still in this snapshot (extra variables starting with `BF2_DX_`, for debugging). It will be removed.
- Frame rate numbers are not measured yet.
- Not covered: x86 client, server, Linux, MSAA with depth textures, other GPUs.

## Requires
`bf2cebase` (BF2CE base). No other branch. This branch does not include the settings file loader, so values are not saved between starts: see `base/rf/feature/client-settings-file`.
