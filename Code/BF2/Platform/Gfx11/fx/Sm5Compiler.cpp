// [CHOSEN, not recovered] DX11 renderer: SM5 shader backend. See Sm5Compiler.h.
#include "Sm5Compiler.h"
#include <d3dcompiler.h>

namespace bf2gfx11 {

const char* sm5Profile(uint32_t stage) { return stage == bf2fx::VertexShader ? "vs_5_0" : "ps_5_0"; }

bool compileSm5(const std::string& source, const std::string& entry, uint32_t stage,
                bf2fx::Bytes& bytecode, std::string& error)
{
    ID3DBlob* code = nullptr;
    ID3DBlob* log = nullptr;
    // Backwards compatibility lets the SM1-SM3 source (tex2D, COLOR/POSITION semantics) compile as SM5.
    const HRESULT hr = D3DCompile(source.data(), source.size(), "effect", nullptr, nullptr, entry.c_str(),
                                  sm5Profile(stage), D3DCOMPILE_ENABLE_BACKWARDS_COMPATIBILITY, 0, &code, &log);
    if (log) {
        error.assign(static_cast<const char*>(log->GetBufferPointer()), log->GetBufferSize());
        log->Release();
    }
    if (FAILED(hr) || !code) {
        if (error.empty()) error = "D3DCompile failed";
        return false;
    }
    const uint8_t* begin = static_cast<const uint8_t*>(code->GetBufferPointer());
    bytecode.assign(begin, begin + code->GetBufferSize());
    code->Release();
    return true;
}

bool Sm5Backend::compile(const bf2fx::ShaderJob& job, const std::string& shaderText, bf2fx::Bytes& bytecode,
                         std::string& error)
{
    if (!job.asmText.empty()) {
        error = "asm block: no SM5 translation yet";
        return false;
    }
    return compileSm5(shaderText + job.wrapper, job.entry, job.stage, bytecode, error);
}

bool Sm5Backend::reflect(bf2fx::Shader&, const std::vector<bf2fx::SamplerSlot>&, std::string&) { return true; }

} // namespace bf2gfx11
