// [CHOSEN, not recovered] Optional shader model 6 compile path through DXC (dxcompiler.dll), next to the FXC SM5 path.
// Branch ce/feature/dx12-enhanced. Compiled 2026-12-22; no code calls it yet. Switch: openbf2.gfx.enhanced.sm6 (default 0), env BF2_GFX_ENHANCED_SM6=1.
//
// Scope of this first step: the compiler only. It turns HLSL text into DXIL for the NEW enhanced shaders (compute for the
// light tiles and SSAO, mesh/amplification shaders later, DXR libraries later). The legacy .fx effects (SM1-SM3 source
// compiled as SM5 through compatibility mode) keep using Sm5Compiler: DXC has no compatibility mode, and the D3D11 backend
// cannot take DXIL at all. Use only on D3D12 (see supportsSm6()).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace bf2gfx11 {

enum class Sm6Stage : uint8_t { Vertex, Pixel, Compute, Mesh, Amplification, Library };

// True when dxcompiler.dll (and dxil.dll, needed to sign the container) can be loaded and the switch is on.
// Loads once; logs one line to stderr with prefix "bf2sm6:" on failure.
bool sm6Available();

// Profile text for a stage, for example "ps_6_6". `minor` 0..8 selects the 6.x level (clamped by the caller to what
// the device reports, D3D12_FEATURE_DATA_SHADER_MODEL).
const char* sm6Profile(Sm6Stage stage, int minor);

// Compiles `source` at `entry` to a signed DXIL container. `defines` are "NAME" or "NAME=VALUE" strings. IEEE strict maths,
// row-major matrices (as the SM5 path). Returns false with the compiler log in `error`. Never fakes success.
bool compileSm6(const std::string& source, const std::string& entry, Sm6Stage stage, int minor,
                const std::vector<std::string>& defines, std::vector<uint8_t>& dxil, std::string& error);

} // namespace bf2gfx11
