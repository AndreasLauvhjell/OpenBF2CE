// [CHOSEN, not recovered] DX12 renderer: what the renderer has to know about a compiled shader to draw with it, in one form for shader model 5 (DXBC) and 6 (DXIL). Used by Sm6Twin.cpp to prove
// that two forms of a shader take the same registers. No library is loaded here.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace bf2gfx11 {

// Shader model 5 knows no register spaces.
template<class BindDesc> auto spaceOf(const BindDesc& bind, int) -> decltype(bind.Space) { return bind.Space; }
template<class BindDesc> uint32_t spaceOf(const BindDesc&, long) { return 0; }

struct ShaderFacts {
    struct Resource { std::string name; int kind = 0; uint32_t slot = 0, space = 0; int dimension = 0; };          // kind: D3D_SHADER_INPUT_TYPE; dimension: D3D_SRV_DIMENSION, 0 for a sampler or a buffer
    struct Constant { std::string buffer, name; uint32_t offset = 0, size = 0; bool used = false; };
    struct Value { std::string semantic; uint32_t index = 0, place = 0; int system = 0, type = 0; uint8_t mask = 0; };  // one row of a signature; the semantic in capitals
    std::vector<Resource> resources;
    std::vector<Constant> constants;
    std::vector<Value> inputs, outputs;

    const Resource* at(int kind, uint32_t slot) const
    {
        for (const Resource& r : resources) if (r.kind == kind && r.slot == slot && r.space == 0) return &r;
        return nullptr;
    }
    static const Value* find(const std::vector<Value>& values, const std::string& semantic, uint32_t index)
    {
        for (const Value& v : values) if (v.semantic == semantic && v.index == index) return &v;
        return nullptr;
    }
};

// The structures of ID3D11ShaderReflection and ID3D12ShaderReflection have the same fields under two names.
template<class ShaderDesc, class BindDesc, class BufferDesc, class VariableDesc, class SignatureDesc, class Reflection>
bool readShaderFacts(Reflection& reflection, ShaderFacts& out)
{
    ShaderDesc desc = {};
    out = ShaderFacts();
    if (reflection.GetDesc(&desc) < 0) return false;
    for (unsigned i = 0; i < desc.BoundResources; ++i) {
        BindDesc bind = {};
        if (reflection.GetResourceBindingDesc(i, &bind) < 0) return false;
        ShaderFacts::Resource r;
        r.name = bind.Name ? bind.Name : "";
        r.kind = static_cast<int>(bind.Type);
        r.slot = bind.BindPoint;
        r.space = spaceOf(bind, 0);
        r.dimension = static_cast<int>(bind.Dimension);
        out.resources.push_back(r);
    }
    for (unsigned i = 0; i < desc.ConstantBuffers; ++i) {
        auto* const buffer = reflection.GetConstantBufferByIndex(i);
        BufferDesc b = {};
        if (!buffer || buffer->GetDesc(&b) < 0) return false;
        for (unsigned v = 0; v < b.Variables; ++v) {
            VariableDesc d = {};
            if (buffer->GetVariableByIndex(v)->GetDesc(&d) < 0) return false;
            ShaderFacts::Constant c;
            c.buffer = b.Name ? b.Name : "";
            c.name = d.Name ? d.Name : "";
            c.offset = d.StartOffset;
            c.size = d.Size;
            c.used = (d.uFlags & 2u) != 0;          // D3D_SVF_USED
            out.constants.push_back(c);
        }
    }
    for (int side = 0; side < 2; ++side) {
        const unsigned count = side ? desc.OutputParameters : desc.InputParameters;
        for (unsigned i = 0; i < count; ++i) {
            SignatureDesc p = {};
            if ((side ? reflection.GetOutputParameterDesc(i, &p) : reflection.GetInputParameterDesc(i, &p)) < 0) return false;
            ShaderFacts::Value v;
            for (const char* c = p.SemanticName; c && *c; ++c) v.semantic += *c >= 'a' && *c <= 'z' ? static_cast<char>(*c - 32) : *c;
            v.index = p.SemanticIndex;
            v.place = p.Register;
            v.system = static_cast<int>(p.SystemValueType);
            v.type = static_cast<int>(p.ComponentType);
            v.mask = p.Mask;
            (side ? out.outputs : out.inputs).push_back(v);
        }
    }
    return true;
}

} // namespace bf2gfx11
