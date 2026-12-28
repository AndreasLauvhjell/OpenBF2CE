# Shaders: from Direct3D 9 to Direct3D 11 and 12, dos and don'ts

For modders who have a Battlefield 2 shader (`.fx`) and want to use it, or build on it, with the DX11/DX12 renderer.

How sure each statement is: **[tested]** = compiled with the compiler and the effect builder of this renderer on 2026-12-25, outside the game.
**[code]** = read in the source of this renderer. **[D3D]** = general Direct3D knowledge, not tested here. The template in this guide has not been drawn in the game.

## The short version

- You do not write a second shader. One `.fx` file works with DX9, DX11 and DX12. The renderer compiles it again for the Direct3D version that runs.
- Most Battlefield 2 shaders need no change at all. Try yours first, then change it.
- New, heavier effects go inside `#if OBF2_SM5 ... #endif`. Then DX9 does not see them.
- DX11 and DX12 use the same compiled form (shader model 5). A shader that works in one works in the other. Test both all the same.

## How the Direct3D version is chosen

It is chosen when the game starts, on the command line. The shader zip does not choose it, and `openbf2-clientsettings.con` does not choose it.

| Start option of the x64 client | Renderer |
| --- | --- |
| none | Direct3D 9 |
| `+dx11 1` | Direct3D 11 |
| `+dx12 1` | Direct3D 12 |
| `+dx12 2` | Direct3D 12 with the speed switches |

`+dx12` wins over `+dx11`. The variables `BF2_GFX_DX11=1` and `BF2_GFX_DX12=1` do the same; the start option wins over them. When Direct3D 12 cannot start, the game uses Direct3D 11 and writes a line to its log.

What the zip and the settings file do choose:

| You want | Where |
| --- | --- |
| Which shaders are used | the zip in `ClientArchives.con` of your mod |
| Your own sets, for example day and night | `ShaderSets_client.zip` and `openbf2.gfx.useModShaders 1` in `openbf2-clientsettings.con`: [shader sets](tutorial-shader-sets.md) (not run in the game yet) |

Ship ONE zip for all three versions. The zip is part of the content check of a server, so all players need the same one. Compiled shaders are kept in a folder for each version, so they do not mix.

## What is different

| | Direct3D 9 | Direct3D 11 and 12 in this renderer |
| --- | --- | --- |
| Shader model | what the pass says, `vs_1_1` to `ps_3_0` | always `vs_5_0` and `ps_5_0`; the name in the pass is not the limit any more [code] |
| Length | `ps_2_0`: 64 arithmetic and 32 texture instructions [D3D] | no limit that you will meet; time is the limit |
| Whole numbers, bits, long loops | no, or very slow | yes |
| Textures in one pixel shader | 16 | 16 as well; number 17 does not compile [tested] |
| Zero and "not a number" | many old cards make `normalize(0)` = 0 [D3D] | `normalize(0)`, `0/0`, `log(-1)` give NaN, and the part is drawn black. Seen in the game on a tank wheel without a tangent |
| `pow` of a negative number | works on the positive value | the renderer copies the D3D9 result for you [code] |
| Vertex shader to pixel shader | joined by name (`TEXCOORD1`) | joined by place. The renderer builds the pixel shader again for each vertex shader it is used with [code] |
| Alpha test and fog of the pass | done by the card after the shader | the renderer adds them to the end of your shader [code] |
| Half pixel offset | full screen passes shift by half a pixel | the renderer shifts the picture for you. KEEP the shift of the DX9 shader [code] |
| Render states | set one by one | many of them are one object, a pipeline. A new combination costs time at its first draw |

## Start here: a template

Effect file with a DX9 path and a better path. It compiles with and without `OBF2_SM5` [tested].

```hlsl
float4x4 mWorldViewProj : WorldViewProjection;
texture  tDiffuse;
sampler  sDiffuse = sampler_state { Texture = (tDiffuse); MinFilter = Linear; MagFilter = Linear; MipFilter = Linear; };

struct VS_OUT
{
    float4 position : POSITION;
    float2 uv       : TEXCOORD0;
    float3 normal   : TEXCOORD1;
};

VS_OUT vsMain(float4 position : POSITION, float3 normal : NORMAL, float2 uv : TEXCOORD0)
{
    VS_OUT o;
    o.position = mul(float4(position.xyz, 1), mWorldViewProj);
    o.uv = uv;
    o.normal = normal;                  // write every member
    return o;
}

float4 psMain(VS_OUT i) : COLOR
{
    float4 color = tex2D(sDiffuse, i.uv);
#if OBF2_SM5
    // DX11 and DX12 only
    float3 n = i.normal / sqrt(max(dot(i.normal, i.normal), 1e-8));     // never normalize(0)
    float3 sum = 0;
    for (int k = 0; k < 8; ++k)                                          // a fixed upper limit
        sum += tex2Dlod(sDiffuse, float4(i.uv + n.xy * 0.001 * k, 0, 0)).rgb;
    color.rgb = lerp(color.rgb, sum / 8, 0.25);
#endif
    return color;
}

technique Main
{
    pass P0
    {
        AlphaTestEnable = TRUE;
        AlphaRef = 128;
        AlphaFunc = GREATER;
        VertexShader = compile vs_1_1 vsMain();
        PixelShader  = compile ps_2_0 psMain();
    }
}
```

`OBF2_SM5` is 1 with DX11 and DX12 and does not exist with DX9. It is in the branch with the enhanced shaders (`experimental/ce/dx12-enhanced-shaders`), not in the branch that only has the
renderer (`experimental/ce/dx12-renderer`). Without it the `#if` part is left out, and the shader still works.

## Step by step

1. Start the game with your shader **unchanged** and DX9. Take a picture at a fixed place. This is your reference.
2. Start with `+dx11 1`, then `+dx12 1`, at the same place and on the same map. Compare.
3. Is a thing black, missing or in the wrong place? Look in the table "What you see" below. Repair this first.
4. Now add your new effect inside `#if OBF2_SM5`. One effect at a time, each with a strength that you can set to 0.
5. After each step: DX9 again (nothing may change), DX11, DX12.
6. Test day and night, near and far, fog, first person weapon, soldier, vehicle, smoke in front of the thing, map change, and a change of the resolution.
7. Ship one zip.

## Do

- Do keep the names of files, parameters, techniques and semantics. The engine finds them by name.
- Do keep `technique`, `pass`, `texture`, `sampler`, `tex2D`, `POSITION` and `COLOR`. They are right for DX11 and DX12 here.
- Do write every member of the output of the vertex shader. A pixel shader that reads a value nobody wrote gets 0 (and 1 in w) [code].
- Do guard every division, `normalize`, `sqrt` and `log`: `max(x, 1e-6)`.
- Do use `tex2Dlod` or `tex2Dgrad` in loops and inside `if`. `tex2D` needs its neighbour pixels, and in a loop with a changing length it does not compile [tested].
- Do give each loop a fixed upper limit: `for (int k = 0; k < 32; ++k) { if (k >= count) break; ... }`.
- Do put textures that you add at the end, and count them. 16 is the most, and the engine and the enhanced shaders use some.
- Do keep the alpha of grass, leaves and smoke as it is. Else players hide better or worse than others.
- Do include what several shaders share as one file, so a repair reaches all of them. After a change in it, test every effect that includes it.
- Do set every render state that your pass needs in the pass itself. Do not count on what the draw before left behind: with several drawing threads that is another one.

## Don't

- Don't rewrite the file as "real" DX11 or DX12 HLSL. These do not work in an `.fx` file here [tested]: `cbuffer`, `StructuredBuffer`, `SamplerState`, `technique11`.
- Don't use `out` parameters in a pixel shader. Return a `float4` or a struct [tested].
- Don't put a struct inside a struct for constants [tested].
- Don't write new vertex shaders in assembler (`asm { vs_1_1 ... }`). They are not translated. Assembler pixel shaders `ps_1_1` to `ps_1_4` are [tested].
- Don't use `fixed4`. That is Unity. `half4` works [tested].
- Don't change `ps_2_0` to `ps_3_0` only because it is DX12. It gives you nothing there, and D3D9 and this renderer then leave out the fog of the pass [code]. In DX9 a `ps_3_0` pixel shader also needs a `vs_3_0` vertex shader [D3D].
- Don't read `VPOS` as `float2` in the shared part: it does not compile for DX11/DX12 [tested]. Use `float4` inside `#if OBF2_SM5`.
- Don't remove the half pixel shift of old full screen shaders.
- Don't ship compiled D3D9 effects (`.cfx`) as the only form. DX11 and DX12 need the text [code].
- Don't copy shaders from another mod without a yes from the author.

## Crash, hang, deadlock: what a shader can and cannot do

**Deadlock.** A deadlock is two threads of the program that wait for each other. The text of a shader cannot make one. If the game stands still for ever, it is a fault in the
engine: report it with the log.

**Hang of the graphics card.** This one a shader can do. A loop that never ends compiles without any message [tested]:

```hlsl
float k = 0;
while (k < 100) { sum += tex2Dlod(s, float4(uv * k, 0, 0)); k += stepSize; }    // stepSize = 0: never ends
```

Windows stops a graphics card that does not answer for about 2 seconds [D3D]. The game then loses its device and ends or stays black. The same happens when one draw is only far too slow, for
example 500 texture reads per pixel in 4K. So: fixed upper limits, and test the heaviest place in 4K.
With `BF2_GFX_DX12_DRED=1` the log says after a lost device what the card was working on.

**Picture stops for a moment.** The first use of a shader compiles it. A large one takes seconds (13 to 15 seconds for the largest enhanced shader). This is not a crash. Do fewer variants (`#if` on many
switches makes many shaders), and start the game once before you measure or film. The second start reads the store in `Documents\Battlefield 2\cache`.

**Shader does not compile.**

| Where the shader is | What happens |
| --- | --- |
| In a shader set (`ShaderSets_client.zip`) | the stock shader is used, one line in the log [code] |
| In a zip mounted at `Shaders` | no fallback. The thing can be missing, or the game can stop when it needs that shader |

**If you also change C++** (own passes, own textures). These are the usual ways to a real crash or deadlock with DX12. More about threads, with templates: [multithreading, dos and don'ts](multithreading-dos-and-donts.md).

- Never read a texture while you draw into it. Copy it first.
- Never wait for the graphics card in the middle of a frame, and never read back a picture there. The frame may not have been sent yet: then you wait for yourself.
- Never hold a lock while you wait for another thread or for the card.
- Never free a texture or buffer that a frame on its way still uses. The renderer keeps its own until the card is done; do the same with yours.
- Give back every render target before a change of the resolution, and make it again after. Else the change fails.
- Colour target and depth buffer need the same number of MSAA samples.
- `BF2.exe` and `RendDX9.dll` must come from the same build.

## What you see, and why

| You see | Likely reason | Repair |
| --- | --- | --- |
| Part of a model is black | NaN from `normalize(0)`, `0/0` or a missing tangent | `max(..., 1e-6)`, or another vector when the length is 0 |
| Black blocks that grow over the picture | one NaN pixel, spread by blur or bloom | the same; and `max(color, 0)` before the blur |
| Thing is missing | shader did not compile, or the pixel shader has an `out` parameter | log, see below |
| Thing is there in DX9 and wrong in DX11 and DX12 | texture 17, a vertex output not written, a value that is not set before it is read | count textures, write all members |
| Too bright or too dark | the shader asks for the shader model or the card (`SM30`, `NVIDIA`, `PSVERSION`) and takes another path | look which `#if` part runs |
| No fog, only on this thing | the pass is `ps_3_0` | `ps_2_0`, or work out the fog in the shader |
| Leaves and fences flicker or are solid | alpha test left out of the pass | keep `AlphaTestEnable`, `AlphaRef`, `AlphaFunc` |
| Lines or blocks at the edge of an `if` | `tex2D` inside the `if` | `tex2Dlod` or `tex2Dgrad` |
| Your change does nothing | the shader comes from another zip or from the cache | first line in `ClientArchives.con`; delete `Documents\Battlefield 2\cache` |

## Find the fault

1. Set `BF2_RENDDX9_LOG=<file>` before you start the game. Search the file for `FAILED`, `SHADERFAIL`, `shader set`. For a freeze of the engine, search both logs for `[mt]`, `[queue wait]` and `[ctx]`. A `[queue wait]` line also names the shader or pipeline that is being made at that moment.
2. Lines with `bf2dx11:` go to the error output (stderr). Start with `BF2.exe ... 2> log.txt`. Search for `error X`, `shader link`, `unsupported`. `error X` lines are from the HLSL compiler and name the line.
3. Make the pixel shader return one plain colour. Is the thing there? Then the fault is in the pixel shader. Add half of it again, then the next half.
4. To find a NaN: `if (any(color != color)) return float4(1, 0, 1, 1);` at the end. The places turn pink. (`isnan` can be left out by the compiler.) Remove it afterwards.
5. Send the log, the shader, the map, the place and a DX9 picture with a report.

## Real DX12 functions

Compute shaders (`.hlsl`, `cs_5_0`) exist in the renderer, but only the C++ code can start them. A mod zip alone cannot add one. Ray tracing is not in this renderer. Shader model 6 is a second form that the game makes itself from the same effect files, when the zip asks for it: [shader model 6](dx12-enhanced.md#shader-model-6).

## Check list before you share

- [ ] DX9 picture is the same as before your change
- [ ] DX11 and DX12 on at least three maps, one of them a night map
- [ ] At most 16 textures in each pixel shader
- [ ] Every loop has a fixed upper limit, every division is guarded
- [ ] No `error X`, `FAILED` or `SHADERFAIL` in the log
- [ ] First start with an empty cache works
- [ ] Heaviest place in 4K: no hang
- [ ] Map change and a change of the resolution work

More: [renderer and its switches](dx11-dx12-renderer.md), [shader sets and cache](tutorial-shader-sets.md).
