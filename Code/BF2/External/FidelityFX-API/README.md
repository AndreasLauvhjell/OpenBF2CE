# AMD FidelityFX SDK v2.4.0, the interface to AMD's upscaler library

Source: https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK, tag `v2.4.0`, commit `7539ae8b6568ad29ed78a753404351daf3b5cca7`. Four headers, not changed, MIT ([LICENSE.txt](LICENSE.txt); each file carries it too).
Used by `Code/BF2/Platform/Gfx11/upscale/Fsr4.cpp`.

The library itself (`amd_fidelityfx_upscaler_dx12.dll`, FSR 4.1) is NOT here and must never be: AMD gives it out in binary form only, under another licence. A player who wants it puts it beside the game.
Without it the game draws with the FSR 3.1 of [FidelityFX](../FidelityFX/README.md).
