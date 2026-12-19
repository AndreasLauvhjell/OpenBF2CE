// [CHOSEN, not recovered] DX11 renderer: SM5 shader backend. See Sm5Compiler.h.
#include "Sm5Compiler.h"
#include "Ps1Translate.h"
#include "../../Gfx/Effect/D3DAsm.h"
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
                                  sm5Profile(stage), D3DCOMPILE_ENABLE_BACKWARDS_COMPATIBILITY | D3DCOMPILE_IEEE_STRICTNESS, 0, &code, &log);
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

namespace {
// D3D9 shader models evaluate pow(x, y) on |x|; SM5 returns NaN for a negative x, and d3dcompiler in compatibility
// mode does not add the abs() itself. Its preprocessor does not expand a macro that names itself, hence bf2_pow.
const std::string kD3d9Math =
    "float bf2_pow(float a, float b) { return pow(abs(a), b); }\n"
    "float2 bf2_pow(float2 a, float2 b) { return pow(abs(a), b); }\n"
    "float2 bf2_pow(float2 a, float b) { return pow(abs(a), b); }\n"
    "float3 bf2_pow(float3 a, float3 b) { return pow(abs(a), b); }\n"
    "float3 bf2_pow(float3 a, float b) { return pow(abs(a), b); }\n"
    "float4 bf2_pow(float4 a, float4 b) { return pow(abs(a), b); }\n"
    "float4 bf2_pow(float4 a, float b) { return pow(abs(a), b); }\n"
    "#define pow(a, b) bf2_pow(a, b)\n";
} // namespace

namespace {

// The preprocessor leaves #line directives inside an asm block, which the assembler does not take.
bool assembleBlock(const std::string& source, bf2fx::Bytes& out, std::string& error)
{
    std::string text;
    for (size_t at = 0; at < source.size();) {
        size_t end = source.find('\n', at);
        if (end == std::string::npos) end = source.size();
        const size_t first = source.find_first_not_of(" \t\r", at);
        if (first == std::string::npos || first >= end || source[first] != '#') text.append(source, at, end - at);
        text += '\n';
        at = end + 1;
    }
    return bf2fx::assemble(text, out, error);
}

} // namespace

bool Sm5Backend::compile(const bf2fx::ShaderJob& job, const std::string& shaderText, bf2fx::Bytes& bytecode,
                         std::string& error)
{
    if (text_ != shaderText && job.stage == bf2fx::PixelShader && job.asmText.empty()) {
        text_ = shaderText;
        effect_.reset();
    }
    const bool ok = compileJob(job, shaderText, bytecode, error);
    if (ok && job.stage == bf2fx::PixelShader) pixelJobs_[bytecode] = job;
    return ok;
}

bool Sm5Backend::compileJob(const bf2fx::ShaderJob& job, const std::string& shaderText, bf2fx::Bytes& bytecode,
                            std::string& error)
{
    if (!job.asmText.empty()) {
        bf2fx::Bytes d3d9;
        std::string hlsl;
        if (!assembleBlock(job.asmText, d3d9, error)) return false;
        if (job.stage != bf2fx::PixelShader) {
            error = "asm vertex shader: no SM5 translation yet";
            return false;
        }
        if (!translatePs1(d3d9, 0, hlsl, error)) return false;
        return compileSm5(hlsl, "main", job.stage, bytecode, error);
    }
    return compileSm5(kD3d9Math + shaderText + job.wrapper, job.entry, job.stage, bytecode, error);
}

bool Sm5Backend::link(const bf2fx::Bytes& vertex, const bf2fx::Bytes& pixel, bf2fx::Bytes& linked, std::string& error)
{
    const auto found = pixelJobs_.find(pixel);
    if (found == pixelJobs_.end()) {
        error = "link: unknown pixel shader";
        return false;
    }
    const bf2fx::ShaderJob& job = found->second;
    std::vector<Varying> varyings;
    if (!vertexOutputs(vertex, varyings, error)) return false;
    const std::string layout = linkParameters(varyings);
    const auto cached = linked_.find({ layout, pixel });
    if (cached != linked_.end()) {
        linked = cached->second;
        return true;
    }
    if (!job.asmText.empty()) {
        bf2fx::Bytes d3d9;
        std::string hlsl;
        if (!assembleBlock(job.asmText, d3d9, error) || !translatePs1(d3d9, 0, hlsl, error, &varyings) ||
            !compileSm5(hlsl, "main", job.stage, linked, error)) return false;
    } else {
        if (!effect_) {
            effect_.reset(new bf2fx::src::Effect);
            bf2fx::src::Error parseError;
            if (!bf2fx::src::parse(text_, *effect_, parseError)) {
                error = "link: " + parseError.message;
                effect_.reset();
                return false;
            }
        }
        std::string wrapper;
        if (!linkWrapper(*effect_, job, varyings, wrapper, error) ||
            !compileSm5(kD3d9Math + text_ + job.wrapper + wrapper, "bf2_link", job.stage, linked, error)) return false;
    }
    linked_[{ layout, pixel }] = linked;
    return true;
}

bool Sm5Backend::reflect(bf2fx::Shader&, const std::vector<bf2fx::SamplerSlot>&, std::string&) { return true; }

} // namespace bf2gfx11
