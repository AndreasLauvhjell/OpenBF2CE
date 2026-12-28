# BC7 and other new texture formats

`[CHOSEN, not recovered]` The DX11 and DX12 renderer can load textures in four formats that Direct3D 9 does not have: BC4, BC5, BC6H and BC7. All of them are block formats like DXT: the graphics card reads
them directly, so they stay small in its memory.

**State on 2026-12-28:** checked in the cloud on a test bench with Direct3D 11 and 12. Not built with MSVC and not seen in the game.

## Which format

| Format | Channels | Bytes for a 1024 x 1024 texture (without mips) | Use it for |
| --- | --- | --- | --- |
| DXT1 (old) | colour | 0.5 MB | ground and walls far away, where small faults do not matter |
| DXT5 (old) | colour and alpha | 1 MB | what must also work with Direct3D 9 |
| **BC7** | colour and alpha | 1 MB | the best choice for almost everything: colour, normal maps with gloss in alpha, height maps |
| BC5 | two | 1 MB | two values of high quality, for example a normal map without gloss. **Needs a shader made for it** |
| BC4 | one | 0.5 MB | one value: gloss, height, a mask. **Needs a shader made for it** |
| BC6H | colour above 1, no alpha | 1 MB | sky and light with very bright places |

- BC7 has the same size as DXT5 and clearly better quality: smooth colour ramps without steps and less noise at edges. In place of an uncompressed texture it takes a quarter of the memory.
- In place of DXT1, BC7 takes twice the memory. Use it there only where the faults of DXT1 can be seen.
- A shader reads BC5 as (red, green, 0, 1) and BC4 as (red, 0, 0, 1). The shaders of the game expect gloss in the alpha channel of a normal map and blue in it, so **normal maps of the game must be BC7, not BC5**.
- The height maps `<texture>_h.dds` keep the height in alpha. BC7 works for them, BC4 does not.

## How to add such a texture

Two ways:

1. **Beside the old texture (recommended).** Put `<texture>_dx12.dds` into the same folder, for example `my_wall_de.dds` and `my_wall_de_dx12.dds`. DX11 and DX12 take the second file, Direct3D 9 goes on with the
   first. This also works for a texture that lies in a zip of the original game: only the path and the name must be the same.
2. **In place of the old texture.** The file `my_wall_de.dds` itself is BC7. Direct3D 9 cannot show it: the game then shows the "wantu" texture for missing files and writes the reason into the log.

Save the file as a DDS with a **DX10 header** and with **all mip levels**; the game does not make mips for these formats. Width and height must be multiples of 4. For example with texconv from Microsoft's
DirectXTex:

```
texconv -f BC7_UNORM -m 0 -dx10 -y my_wall_de.png
```

Compressonator and the DDS plug-ins of Intel and NVIDIA write the same files. Choose "BC7 linear" or "BC7 UNORM". An sRGB kind is read as if it were linear, because the game works with the numbers as they are in
the file. Arrays of textures are refused.

## Switch

| Command | Values | Default | What it does |
| --- | --- | --- | --- |
| `openbf2.gfx.dx12Textures` | 0, 1 | 1 | 1 = DX11 and DX12 look for `<texture>_dx12.dds` beside each texture. 0 = these files are not used. Set it before the map loads. |

Without such files nothing changes, and Direct3D 9 never looks for them.

## For programmers

- `Platform/Gfx/BlockFormats.h`: the D3DFORMAT numbers of the new formats and the DX10 header. `Platform/Gfx/BlockDecode.h`: a reader for the processor, used for smaller sizes and copies. There is no encoder in
  the game; a copy *into* one of these formats fails.
- `RendDX9/ModernTextures.h`: the switch, the name of the second file and the reasons to refuse a file. `RendDX9/TextureManager.cpp` calls it at three places (find the path, read the header, skip mips).
- `Platform/Gfx11/rhi/Rhi.h`: new `Format` values stand at the end, because the numbers are stored in the pipeline files.
- To move the feature to another rebuild, take these files and the rows for the formats in `RhiD3D11.cpp`, `RhiD3D12.cpp`, `D9Resources.cpp`, `D9Device.cpp`, `RendDX9Types.cpp` and `Platform/Gfx/Metal/D3DX*.cpp`.
- Limits: DXVK and macOS do not know the formats. A texture atlas of the menu is loaded as one picture, so it can be BC7 too, but the atlas builder does not write it.
