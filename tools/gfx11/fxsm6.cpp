// Offline tool: does with one .fx effect what the game does with the zip realistic_sm6. Every pass is compiled and linked as shader model 5 (Platform/Gfx11/fx/Sm5Compiler.h), then the twin of each
// pair of shaders is made (Sm6Twin.h), with all its comparisons. It needs Windows or Wine, and d3dcompiler_47.dll, dxcompiler.dll and dxil.dll beside the program.
// Usage: fxsm6 <root> <effect path relative to the root> <defines file, one NAME=VALUE in each line> [<technique>, * = all] [<folder for the byte code of both forms>]
// Prints one line for each pair: ok or FAIL, technique, pass, function, bytes 5 / 6. The reason of a FAIL is a line "bf2sm6:" on stderr. Exit code 1 when one failed.
#include "../../Code/BF2/Platform/Gfx11/fx/Sm5Compiler.h"
#include "../../Code/BF2/Platform/Gfx11/fx/Sm6Twin.h"
#include "../../Code/BF2/Platform/Gfx11/EnhancedSwitches.h"
#include "../../Code/BF2/Platform/Gfx/Effect/FxStates.h"
#include <d3dcompiler.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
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

// Resolves #include against the including file's folder, the effect's folder, then the root.
struct Includes : ID3DInclude {
    std::string root, first;
    std::map<const void*, std::string> folders;
    HRESULT __stdcall Open(D3D_INCLUDE_TYPE, LPCSTR name, LPCVOID parent, LPCVOID* data, UINT* bytes) override
    {
        const std::string bases[3] = { folders.count(parent) ? folders[parent] : first, first, root };
        for (const std::string& base : bases) {
            std::string text;
            const std::string path = base + "/" + name;
            if (!readFile(path, text)) continue;
            char* const copy = new char[text.size() + 1];
            std::memcpy(copy, text.data(), text.size());
            folders[copy] = folderOf(path);
            *data = copy;
            *bytes = static_cast<UINT>(text.size());
            return S_OK;
        }
        std::printf("missing include %s\n", name);
        return E_FAIL;
    }
    HRESULT __stdcall Close(LPCVOID data) override { delete[] static_cast<const char*>(data); return S_OK; }
};

int fail(const std::string& why)
{
    std::printf("FAIL %s\n", why.c_str());
    return 1;
}

void write(const std::string& path, const std::vector<uint8_t>& bytes) { std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())); }

} // namespace

int main(int argc, char** argv)
{
    if (argc < 4) return fail("usage: fxsm6 <root> <file> <defines> [technique] [folder]");
    const std::string root = argv[1], file = root + "/" + argv[2], only = argc > 4 && std::strcmp(argv[4], "*") ? argv[4] : "", folder = argc > 5 ? argv[5] : "";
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
    if (FAILED(D3DPreprocess(source.data(), source.size(), file.c_str(), macros.data(), &includes, &text, &log))) return fail(log ? static_cast<const char*>(log->GetBufferPointer()) : "preprocess failed");
    std::string preprocessed(static_cast<const char*>(text->GetBufferPointer()), text->GetBufferSize());
    while (!preprocessed.empty() && preprocessed.back() == '\0') preprocessed.pop_back();

    if (const char* const store = std::getenv("SM6_STORE")) bf2gfx11::setShaderCache(store);
    bf2gfx11::enhanced::settings().sm6.store(1);
    bf2gfx11::sm6SetZip(true);
    if (!bf2gfx11::sm6Wanted()) return fail("no shader model 6 compiler");
    const int model = std::getenv("SM6_MODEL") ? std::atoi(std::getenv("SM6_MODEL")) : 66;
    const bool numbers = std::getenv("SM6_NUMBERS") != nullptr;    // textures by number (rhi/RhiTextureNumbers.h); a pixel shader that cannot is a FAIL
    const int steady = std::getenv("SM6_STEADY") ? std::atoi(std::getenv("SM6_STEADY")) : 0;      // 1 = also with made-up values written in, 2 = with zeros: does each still compile and fit?
    bf2gfx11::Sm5Backend backend;
    bf2fx::Description description;
    bf2fx::BuildReport report;
    report.tolerateShaderFailures = true;
    std::string error;
    if (!bf2fx::build(preprocessed, backend, description, error, &report)) return fail(error);

    const uint32_t pixelState = bf2fx::passState("PixelShader")->id, vertexState = bf2fx::passState("VertexShader")->id;
    int failed = 0, done = 0;
    for (const std::string& why : report.shaderFailures) { ++failed; fail(why); }      // else such a pass was left out without a word
    std::set<std::pair<bf2fx::Bytes, bf2fx::Bytes>> seen;        // a pass with the same two shaders is not compiled again
    for (const bf2fx::Technique& technique : description.techniques) {
        if (!only.empty() && technique.name != only) continue;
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
            std::vector<bf2gfx11::Varying> varyings;
            const std::string where = technique.name + " " + std::to_string(p) + " " + (pixel ? pixel->job.function.empty() ? "asm" : pixel->job.function : "?");
            if (!pixel || !bf2gfx11::vertexOutputs(code[1], varyings, error)) { ++failed; fail(where + ": " + error); continue; }
            for (int look = 0; look < 2; ++look) {                // as it is, and with alpha test and fog, as the game links it for most surfaces
                bf2gfx11::PostProcess post;
                if (look) { post.alphaFunc = 5; post.fog = 1; }
                bf2fx::Bytes linked, six[2];
                if (!bf2gfx11::linkPixelShader(*pixel, varyings, post, linked, error)) { std::printf("skip %s: shader model 5 does not link either\n", where.c_str()); continue; }
                if (!seen.insert({ code[1], linked }).second) continue;
                ++done;
                bool byNumber = false;
                if (!bf2gfx11::sm6Pair(code[1], linked, model, numbers, six[0], six[1], byNumber) || byNumber != numbers) { ++failed; fail(where); continue; }
                std::printf("ok %s: %u+%u / %u+%u\n", where.c_str(), static_cast<unsigned>(code[1].size()), static_cast<unsigned>(linked.size()), static_cast<unsigned>(six[0].size()), static_cast<unsigned>(six[1].size()));
                if (steady) {                                     // the same pair with values written into the pixel shader (rhi/RhiSteady.h)
                    std::vector<std::pair<uint32_t, uint32_t>> values;
                    for (const bf2gfx11::Sm6Stretch& s : bf2gfx11::sm6SteadyParts(linked))
                        for (uint32_t at = 0; at < s.size; at += 4) {
                            const float value = steady == 2 ? 0.0f : 0.2f + 0.37f * static_cast<float>((s.offset + at) / 4 % 7);
                            uint32_t bits;
                            std::memcpy(&bits, &value, 4);
                            values.emplace_back(s.offset + at, bits);
                        }
                    std::vector<uint8_t> vertex, pixelSteady;
                    if (!values.empty()) {
                        if (!bf2gfx11::sm6SteadyPair(code[1], linked, model, numbers, values, vertex, pixelSteady) || vertex != six[0]) { ++failed; fail(where + " steady"); continue; }
                        std::printf("steady %s: %u values, %u / %u\n", where.c_str(), static_cast<unsigned>(values.size()), static_cast<unsigned>(six[1].size()), static_cast<unsigned>(pixelSteady.size()));
                    }
                }
                if (folder.empty()) continue;
                const std::string base = folder + "/" + technique.name + "_" + std::to_string(p) + (look ? "_fog" : "");
                write(base + ".vs5", code[1]); write(base + ".ps5", linked); write(base + ".vs6", six[0]); write(base + ".ps6", six[1]);
            }
        }
    }
    const bf2gfx11::Sm6Counts counts = bf2gfx11::sm6Counts();
    std::printf("%s: %d pairs, %d failed; twins compiled %u, from the store %u\n", argv[2], done, failed, counts.compiled, counts.stored);
    std::fflush(stdout);
    return failed ? 1 : 0;
}
