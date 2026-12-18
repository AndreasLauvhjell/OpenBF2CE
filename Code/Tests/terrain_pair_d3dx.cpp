// [TEMP] [CHOSEN, not recovered] Real Windows effect compiler without a device. Supply an
// extracted content root containing mods/{bf2,xpack}/Shaders.
// Production code used here: ShaderIncludeHandler (Open/Close forwarding), ShaderSourceParents
// (prepare, parent records, parentKind), TerrainShaderPairCache, decodeShaderSource,
// terrainHeightFile, the static kShaderDefines table and terrainQualityDefines.
// The check's own copies: the read / prepare / release lambdas (filesystem IO and a mod-prefix
// strip in place of smReadInclude, prepareShaderSource and releaseShaderSource), the
// static table values for the nine entries updateShaderDefines computes from the device, one
// fixed filter / shader-model / A2M profile, and D3DXCreateEffectCompiler + CompileEffect where
// production calls D3DXCreateEffect with a device.
#include "../BF2/RendDX9/ShaderSource.h"
#include "../BF2/RendDX9/ShaderIncludeHandler.h"
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <vector>

using namespace dice::hfe::dx9rend;
using ShaderDefine = D3DXMACRO;
#include "../BF2/RendDX9/ShaderManagerDefines.inc"
using CreateCompiler = HRESULT (WINAPI *)(const char*, UINT, const D3DXMACRO*, ID3DXInclude*,
                                          DWORD, ID3DXEffectCompiler**, ID3DXBuffer**);

int main(int argc, char** argv)
{
    if (argc == 1 || (argc == 2 && !argv[1][0]))
    { std::puts("TERRAIN-PAIR SKIP: configure BF2_TERRAIN_SHADER_ROOT with extracted shader archives"); return 77; }
    if (argc != 2)
    { std::fprintf(stderr, "usage: bf2_terrain_pair_d3dx_check <extracted content root>\n"); return 2; }
    HMODULE library = LoadLibraryA("d3dx9_25.dll");
    auto create = library ? reinterpret_cast<CreateCompiler>(GetProcAddress(library, "D3DXCreateEffectCompiler")) : nullptr;
    if (!create) { std::fprintf(stderr, "D3DX effect compiler unavailable\n"); return 2; }
    bool pass = true;
    for (const char* mod : {"bf2", "xpack"})
    for (int quality : {1, 2, 3})
    {
        const std::string modPath = std::string("mods/") + mod;
        const std::string rootPath = modPath + "/Shaders/TerrainShader.fx";
        std::string resolved;
        const auto read = [&](const std::string& name, std::string& bytes) {
            std::string path(name);
            for (char& c : path) if (c == '\\') c = '/';
            // FileManager::stripModPath removes any mod prefix before the shader path.
            // The stock ClientArchives.con mounts Shaders_client.zip once, resolved from the
            // active mod. Extraction represents that archive, not an extra base archive mount.
            // Explicit mods/bf2 paths do not bypass an xpack override.
            std::string lower(path);
            for (char& c : lower) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
            const auto shader = lower.find("shaders");
            if (lower.find("mods/") != std::string::npos && shader != std::string::npos && shader != 0)
                path.erase(0, shader);
            resolved = modPath + "/" + path;
            std::ifstream stream(std::string(argv[1]) + "/" + resolved, std::ios::binary);
            if (!stream) return false;
            bytes.assign(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
            return !bytes.empty();
        };
        const auto decoded = [&](const std::string& path, std::string& bytes) {
            if (!read(path, bytes)) return false;
            decodeShaderSource(reinterpret_cast<unsigned char*>(&bytes[0]), static_cast<unsigned int>(bytes.size()));
            std::printf("source-read logical=%s resolved=%s decoded=%zu\n", path.c_str(), resolved.c_str(), bytes.size());
            return true;
        };
        std::string root;
        if (!decoded(rootPath, root))
        { std::fprintf(stderr, "cannot read %s\n", rootPath.c_str()); pass = false; continue; }
        ShaderSourceParents source(root.data());
        TerrainShaderPairCache cache;
        unsigned int size = static_cast<unsigned int>(root.size());
        source.prepare(cache, modPath, rootPath.c_str(), reinterpret_cast<unsigned char*>(&root[0]),
                       size, true, nullptr, decoded);
        const auto expectedPair = std::strcmp(mod, "bf2") == 0
            ? TerrainShaderPairDecision::Inconsistent : TerrainShaderPairDecision::Consistent;
        TerrainShaderPreparation pair;
        bool includesOk = true;
        unsigned int hiOpened = 0, sharedOpened = 0, assignmentsRewritten = 0;
        std::map<const void*, std::string> files;
        ShaderIncludeHandler include(
            [&](const char* name, const void** data, unsigned int* bytes) -> long {
                std::string text;
                if (!read(name, text))
                {
                    std::printf("include logical=%s resolved=missing decoded=0 parent=unavailable decision=read-failed\n", name);
                    return -2005530522;
                }
                void* buffer = std::malloc(text.size());
                if (!buffer) return -2147024882;
                std::memcpy(buffer, text.data(), text.size());
                files[buffer] = resolved;
                *data = buffer; *bytes = static_cast<unsigned int>(text.size()); return 0;
            }, [&](const char* name, unsigned char* data, unsigned int& bytes, const void* parent) {
                decodeShaderSource(data, bytes);
                const unsigned int decodedSize = bytes;
                const std::string parentKind = source.parentKind(parent);
                TerrainShaderPreparation report;
                source.prepare(cache, modPath, name, data, bytes, true, parent, decoded, &report);
                const int file = shaderSourceDetail::terrainHeightFile(name);
                if (file)
                {
                    pair = report;
                    includesOk = includesOk && report.pair == expectedPair;
                    if (file == 1) ++hiOpened; else ++sharedOpened;
                }
                assignmentsRewritten += report.replacements;
                std::printf("include logical=%s resolved=%s decoded=%u parent=%s pair=%s decision=%s replacements=%u prepared=%u\n",
                    name, files.at(data).c_str(), decodedSize, parentKind.c_str(), report.pairName(),
                    report.action, report.replacements, bytes);
            }, [&](const void* data) {
                source.parents.erase(data); files.erase(data); std::free(const_cast<void*>(data));
            });
        // The terrain pair updateShaderDefines appends for VideoOptions terrain quality 1/2/3.
        // The static table alone selects Low, so it never opens or rewrites Hi.
        std::vector<D3DXMACRO> defines(kShaderDefines, kShaderDefines + 120);
        D3DXMACRO terrainDefines[2];
        const int terrainDefineCount = terrainQualityDefines(quality - 1, terrainDefines);
        if (terrainDefineCount > 0)
            defines.insert(defines.end(), terrainDefines, terrainDefines + terrainDefineCount);
        // The check's copy of one supported profile: linear filters, no shader-model forcing or A2M.
        const D3DXMACRO filters[] = {
            {"FILTER_TRN_DIFF_MIN", "LINEAR"}, {"FILTER_TRN_DIFF_MAG", "LINEAR"},
            {"FILTER_ROAD_DIFF_MIN", "LINEAR"}, {"FILTER_ROAD_DIFF_MAG", "LINEAR"},
            {"FILTER_TRN_MIP", "LINEAR"}, {"FILTER_ROAD_MIP", "POINT"},
            {"FILTER_PARTICLE_MIP", "POINT"}, {"_FORCE_1_4_SHADERS_", "0"},
            {"_FORCE_1_3_SHADERS_", "0"}, {"A2MEnable", "0"}, {"A2MDisable", "0"}, {nullptr, nullptr}
        };
        defines.insert(defines.end(), std::begin(filters), std::end(filters));
        std::printf("effect=%s quality=%d\n", rootPath.c_str(), quality);
        ID3DXEffectCompiler* compiler = nullptr;
        ID3DXBuffer* errors = nullptr;
        HRESULT hr = create(root.data(), size, defines.data(), &include, 0, &compiler, &errors);
        if (FAILED(hr) && errors) std::fprintf(stderr, "%.*s\n", static_cast<int>(errors->GetBufferSize()),
                                               static_cast<const char*>(errors->GetBufferPointer()));
        if (errors) errors->Release();
        errors = nullptr;
        ID3DXBuffer* effect = nullptr;
        if (SUCCEEDED(hr) && compiler) hr = compiler->CompileEffect(0, &effect, &errors);
        if (FAILED(hr) && errors) std::fprintf(stderr, "%.*s\n", static_cast<int>(errors->GetBufferSize()),
                                               static_cast<const char*>(errors->GetBufferPointer()));
        const unsigned int expected = quality != 1 && std::strcmp(mod, "bf2") == 0 ? 1 : 0;
        const bool ok = SUCCEEDED(hr) && effect && includesOk && pair.pair == expectedPair
            && sharedOpened == 1 && hiOpened == (quality == 1 ? 0u : 1u)
            && source.corrections == expected && assignmentsRewritten == expected * 2;
        std::printf("%s quality=%d pair=%s corrections=%u assignments=%u hi=%u shared=%u parent=%s compile=%s %s\n",
                    rootPath.c_str(), quality, pair.pairName(), source.corrections, assignmentsRewritten,
                    hiOpened, sharedOpened, source.parentKind(), SUCCEEDED(hr) && effect ? "ok" : "failed",
                    ok ? "PASS" : "FAIL");
        pass = pass && ok;
        if (errors) errors->Release();
        if (effect) effect->Release();
        if (compiler) compiler->Release();
    }
    FreeLibrary(library);
    std::printf("TERRAIN-PAIR %s\n", pass ? "PASS" : "FAIL");
    return pass ? 0 : 1;
}
