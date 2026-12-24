# Alpha test fix for skinned meshes

Branch: `base/rf/fix/alfa_test-fix`. Built on kr4uzi `f8cd6928e`. It does not need the DX11/DX12 renderer.

**Fault.** The flags on the flag poles had a black outline. The part of the texture that must be transparent was drawn black.

**Cause.** The rebuilt `SkinnedMeshTemplate::readMaterials` read the shader name of each material but did not store what the name means. The original stores five flags. Without them:

| Shader name or texture | Flag | What was missing in the game |
| --- | --- | --- |
| name contains `alpha_test` | alpha test on, limit 127 | transparent parts were drawn black (flags) |
| second texture is a normal map | normal map | small surface shape on soldiers, hands and other skinned meshes |
| normal map, name without `tangent` | object space normal map | the right kind of normal map |
| name contains `envmap` | environment map | reflections on skinned meshes |
| name contains `colormapgloss` | gloss from the colour map | stored only; no code in this tree reads it |

**Fix.** The flags are set as in the original (`RendDX9.dll` 1.50, `0x1010FD00`; the writes are at `0x10110394` to `0x1011047E`). This is original behavior, so there is no switch.

**What you will see.** Clean edges on the flags. Soldiers and hands also look different, because their normal maps are now used.

**Game files.** None. No `.con`, `.tweak`, zip or network change. Client only, retail friendly.

**State.** Compared with the original in Ghidra and syntax checked. The same change was built and run in the DX11/DX12 renderer branch on 2026-12-24 (Clean Sweep, a flag seen from 6 m, before and after): the black outline is gone on Direct3D 9 and Direct3D 12, and the cloth has no holes. Normal maps on soldiers and hands were not compared in pictures. This branch alone is not built yet.
