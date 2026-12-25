// [CHOSEN, not recovered] DX11 renderer: shader reflection for DXBC.
#include "RhiReflect.h"
#include <d3dcompiler.h>
#include <d3d11shader.h>
#include <wrl/client.h>
#include <cstring>

namespace bf2rhi {

ShaderBindings reflectBindings(const void* bytecode, size_t size)
{
    ShaderBindings out;
    Microsoft::WRL::ComPtr<ID3D11ShaderReflection> reflection;
    D3D11_SHADER_DESC desc;
    if (FAILED(D3DReflect(bytecode, size, __uuidof(ID3D11ShaderReflection),
                          reinterpret_cast<void**>(reflection.GetAddressOf()))) ||
        FAILED(reflection->GetDesc(&desc))) return out;
    for (UINT i = 0; i < desc.BoundResources; ++i) {
        D3D11_SHADER_INPUT_BIND_DESC bind;
        if (FAILED(reflection->GetResourceBindingDesc(i, &bind))) continue;
        for (UINT slot = bind.BindPoint; slot < bind.BindPoint + bind.BindCount && slot < 32; ++slot) {
            if (bind.Type == D3D_SIT_CBUFFER) {
                out.constants |= 1u << slot;
                D3D11_SHADER_BUFFER_DESC buffer;
                if (slot < 4 && SUCCEEDED(reflection->GetConstantBufferByName(bind.Name)->GetDesc(&buffer)))
                    out.constantSize[slot] = buffer.Size;
            }
            else if (bind.Type == D3D_SIT_TEXTURE) out.textures |= 1u << slot;
            else if (bind.Type == D3D_SIT_SAMPLER) out.samplers |= 1u << slot;
        }
    }
    return out;
}

namespace {

// The instructions of a DXBC container: how many `discard`, and how many of them stand inside an `if`. False: no such code (DXIL) or not readable.
bool countDiscards(const void* bytecode, size_t size, unsigned& all, unsigned& inside)
{
    const uint8_t* const bytes = static_cast<const uint8_t*>(bytecode);
    const auto word = [bytes](size_t at) { uint32_t v; std::memcpy(&v, bytes + at, sizeof v); return v; };
    if (size < 32 || std::memcmp(bytes, "DXBC", 4) != 0) return false;
    const uint32_t chunks = word(28);
    all = inside = 0;
    for (uint32_t i = 0; i < chunks && 36 + size_t(i) * 4 <= size; ++i) {
        const size_t chunk = word(32 + size_t(i) * 4);
        if (chunk + 16 > size || (std::memcmp(bytes + chunk, "SHEX", 4) != 0 && std::memcmp(bytes + chunk, "SHDR", 4) != 0)) continue;
        const size_t code = chunk + 8, dwords = word(code + 4);      // version, then the length with these two
        if (dwords < 2 || dwords > (size - code) / 4) return false;
        int depth = 0;
        for (size_t at = 2; at < dwords;) {
            enum { Discard = 13, EndIf = 21, If = 31, CustomData = 53 };
            const uint32_t token = word(code + at * 4), opcode = token & 0x7FF;
            const size_t length = opcode == CustomData ? (at + 1 < dwords ? word(code + at * 4 + 4) : 0) : (token >> 24) & 0x7F;
            if (!length) return false;
            if (opcode == If) ++depth;
            else if (opcode == EndIf) --depth;
            else if (opcode == Discard) { ++all; if (depth > 0) ++inside; }
            at += length;
        }
        return true;
    }
    return false;
}

} // namespace

void reflectCuts(const void* bytecode, size_t size, Shader& shader)
{
    shader.cuts = ShaderCuts::Always;
    Microsoft::WRL::ComPtr<ID3D11ShaderReflection> reflection;
    D3D11_SHADER_DESC desc;
    if (FAILED(D3DReflect(bytecode, size, __uuidof(ID3D11ShaderReflection), reinterpret_cast<void**>(reflection.GetAddressOf()))) || FAILED(reflection->GetDesc(&desc))) return;
    // Constants that only one kind of shader has: OpenBF2_SmokeLight.hlsli and OpenBF2_WaterMirror.hlsli.
    const auto uses = [&reflection](const char* name) {
        D3D11_SHADER_VARIABLE_DESC found = {};
        ID3D11ShaderReflectionVariable* const constant = reflection->GetVariableByName(name);
        return constant && SUCCEEDED(constant->GetDesc(&found)) && (found.uFlags & D3D_SVF_USED);
    };
    shader.soft = uses("OBF2AirPattern") ? CoarseSmoke : uses("OBF2WaterMirror") ? CoarseWater : 0;
    unsigned all = 0, inside = 0;
    if (!countDiscards(bytecode, size, all, inside)) return;
    for (UINT i = 0; i < desc.OutputParameters; ++i) {
        D3D11_SIGNATURE_PARAMETER_DESC p = {};
        // a depth or a coverage: SV_Target is the only system value that leaves the pixel where it is
        if (FAILED(reflection->GetOutputParameterDesc(i, &p)) || !p.SemanticName || _stricmp(p.SemanticName, "SV_Target") != 0) return;
    }
    shader.colourOnly = true;
    if (!all) { shader.cuts = ShaderCuts::Never; return; }
    if (all > 1 || all != inside) return;
    // The one discard: that of OpenBF2_LodFade.hlsli, `[branch] if (OBF2LodFade.w > 1.5)`. A shader that declares OBF2LodFade and uses it has that branch.
    ID3D11ShaderReflectionVariable* const gate = reflection->GetVariableByName("OBF2LodFade");
    D3D11_SHADER_VARIABLE_DESC variable = {};
    D3D11_SHADER_BUFFER_DESC buffer = {};
    D3D11_SHADER_INPUT_BIND_DESC bind = {};
    if (!gate || FAILED(gate->GetDesc(&variable)) || !(variable.uFlags & D3D_SVF_USED) || variable.Size != 16 || !gate->GetBuffer() || FAILED(gate->GetBuffer()->GetDesc(&buffer))
        || FAILED(reflection->GetResourceBindingDescByName(buffer.Name, &bind)) || bind.BindPoint >= MaxConstantSlots) return;
    shader.gateSlot = bind.BindPoint;
    shader.gateOffset = variable.StartOffset + 12;
    shader.cuts = ShaderCuts::Gated;
}

} // namespace bf2rhi
