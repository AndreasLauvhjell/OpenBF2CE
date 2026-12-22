# DX11 and DX12 renderer (work in progress)

## What it is
A D3D9-shaped translation layer (`Code/BF2/Platform/Gfx11/d9`) sits between the engine and a small render
interface (`Gfx11/rhi`), which has a Direct3D 11 and a Direct3D 12 backend. The engine keeps calling Direct3D 9.
Effects (`.fx`) are compiled for shader model 5 and cached on disk.

## How to use
Add `+dx11 1` or `+dx12 1` to the x64 client command line (or set `BF2_GFX_DX11=1` / `BF2_GFX_DX12=1`).
Without either, the client uses Direct3D 9 as before. If no Direct3D 12 device can be created, the client falls back to Direct3D 11 and writes a line to its log.

## Status
- Built and run on the author's PC only.
- Known wrong or missing pieces are not listed yet; this page will grow.
- Test code marked `[TEMP]` is still in this snapshot (extra environment variables starting with `BF2_DX_`). It is for debugging and will be removed.
- Frame rate numbers are not measured yet.
- Not covered: x86 client, server, Linux.

## Requires
`bf2cebase` (BF2CE base). No other branch.
