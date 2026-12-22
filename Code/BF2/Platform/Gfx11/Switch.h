// [CHOSEN, not recovered] DX11/DX12 renderer: the start-up choice between Direct3D 9 and the layer over bf2rhi.
// Set the environment variable BF2_GFX_DX11=1 before the game starts to use D3D11, or BF2_GFX_DX12=1 for D3D12
// (which wins when both are set).
#pragma once

struct IDirect3D9;

namespace bf2gfx11 {

// True when the layer renders (D3D11 or D3D12).
bool active();
// "dx9" (the real Direct3D 9 path), "dx11" or "dx12": the renderer chosen at start. Names the shader cache folders.
const char* rendererName();
// Direct3DCreate9 of the chosen renderer.
IDirect3D9* createDirect3D(unsigned sdkVersion);

} // namespace bf2gfx11
