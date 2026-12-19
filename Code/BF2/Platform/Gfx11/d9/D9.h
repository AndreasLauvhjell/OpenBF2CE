// [CHOSEN, not recovered] DX11 renderer: entry points of the D3D9 shaped layer. d3d9.h must be included first.
#pragma once
#include <string>
#include <vector>

namespace bf2d9 {

// Replaces Direct3DCreate9. The caller owns one reference.
IDirect3D9* createDirect3D9(bool debugLayer);
// Messages of the D3D11 debug layer, for tests. The device must come from createDirect3D9.
std::vector<std::string> debugMessages(IDirect3DDevice9* device);
// Number of calls to methods the layer does not implement.
unsigned stubCount();

} // namespace bf2d9
