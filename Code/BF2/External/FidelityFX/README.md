# AMD FidelityFX SDK v1.1.4, the shaders of the FSR 3.1 upscaler

Source: https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK, tag `v1.1.4`, commit `c6efa6bf7f2027b3ec94f28578bb5965eabb9e55`. MIT ([LICENSE.txt](LICENSE.txt); each file carries it too).
Used by `Code/BF2/Platform/Gfx11/upscale/Fsr3.cpp`, which replaces AMD's host code. No frame generation, no DLL, nothing of FSR 4.

- `gpu/`: from `sdk/include/FidelityFX/gpu/`, only what the passes include.
- `passes/`: from `sdk/src/backends/dx12/shaders/fsr3upscaler/`.

`tools/gfx11/enhanced-shaders/pack-enhanced-shaders.ps1` puts the `.h` and `.hlsl` files, without folders, into the zips of 2026.

## Changes

1. `gpu/fsr3upscaler/ffx_fsr3upscaler_accumulate.h`: `params` and `data` start as zero. FXC refuses them otherwise.
2. `passes/ffx_fsr3upscaler_luma_pyramid_pass.hlsl`: the places u2 and u8 are swapped. Our layer has u0 to u7, and u2 was not used.

Both are marked `OpenBF2:`. The shaders are compiled as `cs_5_0`, so `FFX_SPD_NO_WAVE_OPERATIONS` is set.
