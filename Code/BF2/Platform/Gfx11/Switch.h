// [CHOSEN, not recovered] DX11 renderer: the start-up choice between Direct3D 9 and the D3D11 layer.
// Set the environment variable BF2_GFX_DX11=1 before the game starts to use D3D11.
#pragma once

struct IDirect3D9;

namespace bf2gfx11 {

bool active();
// Direct3DCreate9 of the chosen renderer.
IDirect3D9* createDirect3D(unsigned sdkVersion);

} // namespace bf2gfx11
