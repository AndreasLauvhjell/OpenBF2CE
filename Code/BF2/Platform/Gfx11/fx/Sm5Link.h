// [CHOSEN, not recovered] DX11 renderer: makes a pixel shader's input layout match a vertex shader.
// Direct3D 9 connects the two stages by semantic. Direct3D 11 connects them by register, so the pixel shader is
// compiled again behind an entry point that declares exactly the vertex shader's outputs, in the same order.
#pragma once
#include "../../Gfx/Effect/EffectData.h"
#include "../../Gfx/Effect/FxBuild.h"
#include "../../Gfx/Effect/FxParser.h"
#include <string>
#include <vector>

namespace bf2gfx11 {

// One element of a vertex shader's output signature.
struct Varying {
    std::string semantic;    // upper case without index; the position is "POSITION"
    uint32_t index = 0;
    uint32_t components = 4;
    uint32_t reg = 0, firstComponent = 0;
    bool alone = false;      // the only element of its register, but not all of it
};

// The vertex shader's outputs in signature order.
bool vertexOutputs(const bf2fx::Bytes& vertexBytecode, std::vector<Varying>& out, std::string& error);

// Parameter list "float4 bf2_v0 : SV_Position, ..." for `varyings`.
std::string linkParameters(const std::vector<Varying>& varyings);

// HLSL to append after the job's wrapper: an entry point "bf2_link" that takes `varyings` and calls job.entry.
bool linkWrapper(const bf2fx::src::Effect& effect, const bf2fx::ShaderJob& job, const std::vector<Varying>& varyings,
                 std::string& wrapper, std::string& error);

} // namespace bf2gfx11
