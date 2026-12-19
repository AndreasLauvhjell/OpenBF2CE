// Offline tool: compiles every pass of one .fx effect to shader model 5 and writes the blobs and an index.
// Usage: fxsm5 <stage root> <effect path relative to the root> <defines file> <out dir>
#include "../../Code/BF2/Platform/Gfx11/fx/Sm5Compiler.h"
#include "../../Code/BF2/Platform/Gfx/Effect/FxStates.h"
#include <d3dcompiler.h>
#include <cstdio>
#include <fstream>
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

std::string json(const std::string& s)
{
    std::string out = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') { out += '\\'; out += c; }
        else if (static_cast<unsigned char>(c) < 32) out += ' ';
        else out += c;
    }
    return out + "\"";
}

int fail(const std::string& why)
{
    std::printf("{\"error\": %s}\n", json(why).c_str());
    return 1;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc != 5) return fail("usage: fxsm5 <root> <file> <defines> <out>");
    const std::string root = argv[1], file = root + "/" + argv[2], out = argv[4];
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
    std::printf("{\"shaders\": %u, \"compiled\": %u, \"failures\": [", report.shaders, report.compiled);
    for (size_t i = 0; i < report.shaderFailures.size(); ++i)
        std::printf("%s%s", i ? ", " : "", json(report.shaderFailures[i]).c_str());
    std::vector<std::string> linkFailures;
    std::printf("], \"techniques\": [");
    for (size_t t = 0; t < description.techniques.size(); ++t) {
        const bf2fx::Technique& technique = description.techniques[t];
        std::printf("%s{\"name\": %s, \"passes\": [", t ? ", " : "", json(technique.name).c_str());
        for (size_t p = 0; p < technique.passes.size(); ++p) {
            std::string blobs[2];
            bf2fx::Bytes code[2];
            for (const bf2fx::State& state : technique.passes[p].states) {
                const int stage = state.id == pixelState ? 0 : state.id == vertexState ? 1 : -1;
                if (stage < 0 || state.value.words.empty()) continue;
                uint32_t object = state.value.words[0];
                // `PixelShader = (name)` or `(array[i])`: a selector naming the parameter that holds the shader
                for (const bf2fx::Shader& shader : description.shaders) {
                    if (shader.object != object || !shader.selectorKind) continue;
                    const bf2fx::Words& words = description.parameters.at(shader.selectorParameter).value.words;
                    if (shader.selectorElement < words.size()) object = words[shader.selectorElement];
                    break;
                }
                for (const bf2fx::Shader& shader : description.shaders) {
                    if (shader.object != object || shader.bytecode.empty()) continue;
                    const std::string name = std::to_string(shader.object) + (stage ? ".vs" : ".ps");
                    std::ofstream(out + "/" + name, std::ios::binary)
                        .write(reinterpret_cast<const char*>(shader.bytecode.data()), shader.bytecode.size());
                    blobs[stage] = name;
                    code[stage] = shader.bytecode;
                }
            }
            std::string linkedName;
            if (!code[0].empty() && !code[1].empty()) {
                bf2fx::Bytes linked;
                std::string linkError;
                if (backend.link(code[1], code[0], linked, linkError)) {
                    linkedName = std::to_string(t) + "_" + std::to_string(p) + ".link.ps";
                    std::ofstream(out + "/" + linkedName, std::ios::binary)
                        .write(reinterpret_cast<const char*>(linked.data()), linked.size());
                } else {
                    linkFailures.push_back(technique.name + ": " + linkError.substr(0, 300));
                }
            }
            std::printf("%s{\"ps\": %s, \"vs\": %s, \"linked\": %s}", p ? ", " : "", json(blobs[0]).c_str(),
                        json(blobs[1]).c_str(), json(linkedName).c_str());
        }
        std::printf("]}");
    }
    std::printf("], \"linkFailures\": [");
    for (size_t i = 0; i < linkFailures.size(); ++i)
        std::printf("%s%s", i ? ", " : "", json(linkFailures[i]).c_str());
    std::printf("]}\n");
    return 0;
}
