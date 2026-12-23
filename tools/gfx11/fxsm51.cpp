// Offline tool: compiles every pixel shader of one .fx effect a second time as ps_5_1 without the Direct3D 9 compatibility mode (Platform/Gfx11/fx/Sm51Text.h), once with bound textures and once
// with the table of all textures, and compares both with the ps_5_0 shader the game uses. It ran on all own effects of the 2026 versions on 2026-12-23.
// Usage: fxsm51 <stage root> <effect path relative to the root> <defines file> [folder for the text of failed shaders]
// Prints one line per shader: ok or FAIL, technique, pass, instructions 5_0 / 5_1 / table. Exit code 1 when one failed.
#include "../../Code/BF2/Platform/Gfx11/fx/Sm5Compiler.h"
#include "../../Code/BF2/Platform/Gfx11/fx/Sm51Text.h"
#include "../../Code/BF2/Platform/Gfx/Effect/FxStates.h"
#include <d3d11shader.h>
#include <d3d12shader.h>
#include <wrl/client.h>
#include <d3dcompiler.h>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <set>
#include <map>
#include <sstream>

namespace {

bool readFile(const std::string& path, std::string& out)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::ostringstream s;
    s << f.rdbuf();
    out = s.str();
    return true;
}

std::string folderOf(const std::string& path)
{
    const size_t at = path.find_last_of("/\\");
    return at == std::string::npos ? std::string(".") : path.substr(0, at);
}

// Resolves #include against the including file's folder, the effect's folder, then the stage root.
struct Includes : ID3DInclude {
    std::string root, first;
    std::map<const void*, std::string> folders;
    HRESULT __stdcall Open(D3D_INCLUDE_TYPE, LPCSTR name, LPCVOID parent, LPCVOID* data, UINT* bytes) override
    {
        std::string bases[3] = { folders.count(parent) ? folders[parent] : first, first, root };
        for (const std::string& base : bases) {
            std::string text;
            const std::string path = base + "/" + name;
            if (!readFile(path, text)) continue;
            char* copy = new char[text.size() + 1];
            memcpy(copy, text.data(), text.size());
            folders[copy] = folderOf(path);
            *data = copy;
            *bytes = static_cast<UINT>(text.size());
            return S_OK;
        }
        return E_FAIL;
    }
    HRESULT __stdcall Close(LPCVOID data) override
    {
        delete[] static_cast<const char*>(data);
        return S_OK;
    }
};

int fail(const std::string& why)
{
    std::printf("FAIL %s\n", why.c_str());
    return 1;
}

// What must be the same in both shaders: where each constant lies, and which stage each sampler reads.
struct Shape {
    unsigned instructions = 0;
    std::map<std::string, std::pair<unsigned, unsigned>> constants;   // name -> offset, size (only those the shader reads)
    std::map<std::string, uint32_t> samplers;
};

template<class Reflection, class ShaderDesc, class BindDesc>
bool shapeOf(const void* code, size_t size, REFIID id, Shape& out)
{
    Microsoft::WRL::ComPtr<Reflection> r;
    ShaderDesc desc;
    if (FAILED(D3DReflect(code, size, id, reinterpret_cast<void**>(r.GetAddressOf()))) || FAILED(r->GetDesc(&desc))) return false;
    out.instructions = desc.InstructionCount;
    for (UINT i = 0; i < desc.BoundResources; ++i) {
        BindDesc b;
        if (SUCCEEDED(r->GetResourceBindingDesc(i, &b)) && b.Type == D3D_SIT_SAMPLER) {
            std::string name = b.Name;
            if (name.compare(0, 5, "bf2_s") == 0) name = name.substr(5);
            out.samplers[name] = b.BindPoint;
        }
    }
    return true;
}

template<class Reflection, class BufferDesc, class VariableDesc>
void constantsOf(const void* code, size_t size, REFIID id, Shape& out)
{
    Microsoft::WRL::ComPtr<Reflection> r;
    if (FAILED(D3DReflect(code, size, id, reinterpret_cast<void**>(r.GetAddressOf())))) return;
    auto* const globals = r->GetConstantBufferByName("$Globals");
    BufferDesc buffer;
    if (FAILED(globals->GetDesc(&buffer))) return;
    for (UINT v = 0; v < buffer.Variables; ++v) {
        VariableDesc d;
        if (SUCCEEDED(globals->GetVariableByIndex(v)->GetDesc(&d)) && (d.uFlags & D3D_SVF_USED)) out.constants[d.Name] = { d.StartOffset, d.Size };
    }
}

bool compile51(const std::string& text, Shape& shape, std::string& error)
{
    ID3DBlob* code = nullptr;
    ID3DBlob* log = nullptr;
    const HRESULT hr = D3DCompile(text.data(), text.size(), "effect", nullptr, nullptr, "bf2_post", "ps_5_1", D3DCOMPILE_IEEE_STRICTNESS, 0, &code, &log);
    if (log) { error.assign(static_cast<const char*>(log->GetBufferPointer()), log->GetBufferSize()); log->Release(); }
    if (FAILED(hr) || !code) return false;
    const bool ok = shapeOf<ID3D12ShaderReflection, D3D12_SHADER_DESC, D3D12_SHADER_INPUT_BIND_DESC>(code->GetBufferPointer(), code->GetBufferSize(), IID_ID3D12ShaderReflection, shape);
    constantsOf<ID3D12ShaderReflection, D3D12_SHADER_BUFFER_DESC, D3D12_SHADER_VARIABLE_DESC>(code->GetBufferPointer(), code->GetBufferSize(), IID_ID3D12ShaderReflection, shape);
    code->Release();
    if (!ok) error = "reflection failed";
    return ok;
}

std::string differs(const Shape& a, const Shape& b)
{
    for (const auto& c : b.constants) {
        const auto o = a.constants.find(c.first);
        if (o != a.constants.end() && o->second != c.second) return "constant " + c.first + " moved from " + std::to_string(o->second.first) + " to " + std::to_string(c.second.first);
    }
    for (const auto& s : b.samplers) {
        const auto o = a.samplers.find(s.first);
        if (o == a.samplers.end() || o->second != s.second) return "sampler " + s.first + " has another stage";
    }
    return std::string();
}

std::string firstError(const std::string& log)
{
    const size_t at = log.find("error");
    const size_t from = at == std::string::npos ? 0 : log.rfind('\n', at) + 1;
    return log.substr(from, log.find('\n', at == std::string::npos ? 0 : at) - from);
}

} // namespace

int main(int argc, char** argv)
{
    if (argc != 4 && argc != 5) return fail("usage: fxsm51 <root> <file> <defines> [folder]");
    const std::string root = argv[1], file = root + "/" + argv[2], folder = argc == 5 ? argv[4] : "";
    std::string source, defineText;
    if (!readFile(file, source)) return fail("cannot read " + file);
    if (!readFile(argv[3], defineText)) return fail("cannot read the defines file");

    std::vector<std::pair<std::string, std::string>> defines;
    std::istringstream lines(defineText);
    for (std::string line; std::getline(lines, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t eq = line.find('=');
        if (eq != std::string::npos) defines.emplace_back(line.substr(0, eq), line.substr(eq + 1));
    }
    std::vector<D3D_SHADER_MACRO> macros;
    for (const auto& d : defines) macros.push_back({ d.first.c_str(), d.second.c_str() });
    macros.push_back({ nullptr, nullptr });

    Includes includes;
    includes.root = root;
    includes.first = folderOf(file);
    ID3DBlob* text = nullptr;
    ID3DBlob* log = nullptr;
    if (FAILED(D3DPreprocess(source.data(), source.size(), file.c_str(), macros.data(), &includes, &text, &log)))
        return fail(log ? static_cast<const char*>(log->GetBufferPointer()) : "preprocess failed");
    std::string preprocessed(static_cast<const char*>(text->GetBufferPointer()), text->GetBufferSize());
    while (!preprocessed.empty() && preprocessed.back() == '\0') preprocessed.pop_back();

    bf2gfx11::Sm5Backend backend;
    bf2fx::Description description;
    bf2fx::BuildReport report;
    report.tolerateShaderFailures = true;
    std::string error;
    if (!bf2fx::build(preprocessed, backend, description, error, &report)) return fail(error);

    const uint32_t pixelState = bf2fx::passState("PixelShader")->id;
    const uint32_t vertexState = bf2fx::passState("VertexShader")->id;
    int failed = 0, done = 0;
    std::set<std::string> seen;                                  // a pass with the same two shaders is not compiled again
    for (const bf2fx::Technique& technique : description.techniques)
        for (size_t p = 0; p < technique.passes.size(); ++p) {
            bf2fx::Bytes code[2];
            for (const bf2fx::State& state : technique.passes[p].states) {
                const int stage = state.id == pixelState ? 0 : state.id == vertexState ? 1 : -1;
                if (stage < 0 || state.value.words.empty()) continue;
                uint32_t object = state.value.words[0];
                for (const bf2fx::Shader& shader : description.shaders) {
                    if (shader.object != object || !shader.selectorKind) continue;
                    const bf2fx::Words& words = description.parameters.at(shader.selectorParameter).value.words;
                    if (shader.selectorElement < words.size()) object = words[shader.selectorElement];
                    break;
                }
                for (const bf2fx::Shader& shader : description.shaders)
                    if (shader.object == object && !shader.bytecode.empty()) code[stage] = shader.bytecode;
            }
            if (code[0].empty() || code[1].empty()) continue;
            const auto pixel = backend.source(code[0]);
            if (!pixel || !pixel->text) continue;                // an asm block: it has its own translation
            const std::string where = technique.name + " " + std::to_string(p) + " " + pixel->job.function;
            std::vector<bf2gfx11::Varying> varyings;
            if (!bf2gfx11::vertexOutputs(code[1], varyings, error)) { ++failed; fail(where + ": " + error); continue; }
            if (!seen.insert(pixel->job.key + "|" + bf2gfx11::linkParameters(varyings)).second) continue;

            // With alpha test and fog, as the game links it for most surfaces.
            bf2gfx11::PostProcess post;
            post.alphaFunc = 5;
            post.fog = 1;
            bf2fx::Bytes linked;
            Shape now, bound, table;
            if (!bf2gfx11::linkPixelShader(*pixel, varyings, post, linked, error)) { std::printf("skip %s: ps_5_0 does not link either\n", where.c_str()); continue; }
            shapeOf<ID3D11ShaderReflection, D3D11_SHADER_DESC, D3D11_SHADER_INPUT_BIND_DESC>(linked.data(), linked.size(), IID_ID3D11ShaderReflection, now);
            constantsOf<ID3D11ShaderReflection, D3D11_SHADER_BUFFER_DESC, D3D11_SHADER_VARIABLE_DESC>(linked.data(), linked.size(), IID_ID3D11ShaderReflection, now);

            std::string wrapper, returns, member;
            if (!bf2gfx11::linkWrapper(*pixel->parsed, pixel->job, varyings, wrapper, error) || !bf2gfx11::colorOutput(*pixel->parsed, pixel->job, returns, member)) {
                ++failed; fail(where + ": " + error); continue;
            }
            const std::string whole = *pixel->text + pixel->job.wrapper + wrapper + bf2gfx11::postWrapper(post, varyings, "bf2_link", returns, member);
            bf2gfx11::Sm51Options options;
            options.registers = now.samplers;
            bool good = true;
            for (int mode = 0; mode < 2 && good; ++mode) {
                if (mode) {
                    options.declarations = "cbuffer BF2Textures : register(b3) { uint4 bf2_textures[4]; };\n";
                    for (const auto& s : now.samplers) options.tableIndex[s.first] = "bf2_textures[" + std::to_string(s.second / 4) + "][" + std::to_string(s.second % 4) + "]";
                }
                std::string text;
                Shape& shape = mode ? table : bound;
                bool ok = bf2gfx11::sm51PixelText(whole, options, text, error);
                while (!ok && mode) {                            // cube and 3D textures stay bound
                    const size_t end = error.find(" is no 2D texture");
                    const size_t begin = end == std::string::npos ? end : error.rfind(' ', end - 1) + 1;
                    if (begin == std::string::npos || !options.tableIndex.erase(error.substr(begin, end - begin))) break;
                    ok = bf2gfx11::sm51PixelText(whole, options, text, error);
                }
                if (ok) ok = compile51(text, shape, error);
                if (ok) { error = differs(now, shape); ok = error.empty(); }
                if (!ok) {
                    good = false;
                    ++failed;
                    fail(where + (mode ? " table: " : ": ") + firstError(error));
                    if (!folder.empty()) std::ofstream(folder + "/" + std::to_string(failed) + ".hlsl", std::ios::binary) << text;
                }
            }
            ++done;
            if (good) std::printf("ok %s: %u / %u / %u\n", where.c_str(), now.instructions, bound.instructions, table.instructions);
        }
    std::printf("%s: %d shaders, %d failed, %u of %u effect shaders compiled as ps_5_0\n", argv[2], done, failed, report.compiled, report.shaders);
    return failed ? 1 : 0;
}
