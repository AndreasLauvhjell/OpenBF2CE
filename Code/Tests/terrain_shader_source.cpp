// [TEMP] [CHOSEN, not recovered] Device-free checks of terrain height source preparation.
#include "../BF2/RendDX9/ShaderSource.h"
#include "../BF2/RendDX9/ShaderIncludeHandler.h"

#include <cstdio>
#include <string>
#include <fstream>
#include <iterator>
#include <thread>

#if defined(BF2_SHADER_SOURCE_CACHE_CHECK)
#include "../BF2/Platform/Gfx/Effect/Cache.h"
#endif

using dice::hfe::dx9rend::correctTerrainShaderHeight;
using dice::hfe::dx9rend::TerrainShaderPairCache;

namespace {

const char stock[] = "wPos.yw = (indata.Pos1.xw * vScaleTransY.xy) + vScaleTransY.zw;";
const char corrected[] = "wPos.yw = indata.Pos1.xw * vScaleTransY.xy;";
const char parent[] = "#include \"mods/bf2/Shaders/TerrainShader_Shared.fx\"\n"
                      "#include \"mods/bf2/Shaders/TerrainShader_Hi.fx\"\n";
int failures = 0;
unsigned int checks = 0;

void check(bool ok, const char* name)
{
    ++checks;
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", name); ++failures; }
}

void checkText(const char* name, const char* path, std::string text,
               const std::string& expected, unsigned int expectedCount)
{
    unsigned int size = static_cast<unsigned int>(text.size());
    const unsigned int count = correctTerrainShaderHeight(path, text.empty() ? nullptr : &text[0], size, true);
    text.resize(size);
    check(text == expected && count == expectedCount, name);
    check(correctTerrainShaderHeight(path, text.empty() ? nullptr : &text[0], size, true) == 0,
          "correction is idempotent");
}

// [TEMP] Two mounted layers: an override may supply only Hi, with Shared inherited from base.
struct PairFiles
{
    std::string hi, shared, hiOverride;
    unsigned int reads = 0;
    bool missing = false;
    bool operator()(const std::string& path, std::string& bytes)
    {
        ++reads;
        if (missing) return false;
        if (path.find("TerrainShader_Hi.fx") != std::string::npos)
            bytes = hiOverride.empty() ? hi : hiOverride;
        else if (path.find("TerrainShader_Shared.fx") != std::string::npos)
            bytes = shared;
        else return false;
        return true;
    }
};

std::string prepare(TerrainShaderPairCache& cache, PairFiles& files, const char* mod,
                    bool hi, unsigned int expectedCount)
{
    std::string text = hi ? (files.hiOverride.empty() ? files.hi : files.hiOverride) : files.shared;
    unsigned int size = static_cast<unsigned int>(text.size());
    // The same parent names both includes, after their ordinary mod resolution.
    const unsigned int count = cache.prepare(mod, hi ? "mods/bf2/Shaders/TerrainShader_Hi.fx"
                                                   : "mods/bf2/Shaders/TerrainShader_Shared.fx",
        text.empty() ? nullptr : &text[0], size, true, parent,
        [&](const std::string& path, std::string& bytes) { return files(path, bytes); });
    check(count == expectedCount, "pair replacement count");
    text.resize(size);
    return text;
}

#if defined(BF2_SHADER_SOURCE_CACHE_CHECK)
void checkPairRequest(const std::string& hi, const std::string& shared,
                      const std::string& preparedHi, bool changed);
#endif

void checkPair(const std::string& hi, const std::string& shared, unsigned int expectedCount)
{
    std::string expected = hi;
    unsigned int size = static_cast<unsigned int>(expected.size());
    correctTerrainShaderHeight("TerrainShader_Hi.fx", &expected[0], size, expectedCount != 0);
    expected.resize(size);
    for (bool sharedFirst : { false, true })
    {
        TerrainShaderPairCache cache;
        PairFiles files{hi, shared, {}};
        if (sharedFirst)
            check(prepare(cache, files, "mods/pair", false, 0) == shared, "Shared-first bytes preserved");
        check(prepare(cache, files, "mods/pair", true, expectedCount) == expected, "Hi pair bytes");
        check(prepare(cache, files, "mods/pair", false, 0) == shared, "Shared pair byte-identical");
        check(files.reads == 1, "one sibling read per mod pair, independent of load order");
    }
#if defined(BF2_SHADER_SOURCE_CACHE_CHECK)
    checkPairRequest(hi, shared, expected, expectedCount != 0);
#endif
}

void checkPairCache()
{
    checkPair(stock, corrected, 1);
    checkPair(stock, stock, 0);
    checkPair(corrected, corrected, 0);
    TerrainShaderPairCache cache;
    PairFiles files{stock, corrected, std::string(stock) + "\n" + stock};
    check(prepare(cache, files, "mods/hi-only", true, 2) == std::string(corrected) + "\n" + corrected,
          "only Hi overridden: inherited Shared decides correction");
    files.shared = stock;
    check(prepare(cache, files, "mods/consistent", true, 0) == files.hiOverride,
          "same virtual path in another mod has its own decision");
    cache.clear();
    check(prepare(cache, files, "mods/hi-only", true, 0) == files.hiOverride,
          "reload discards old pair decision");
    cache.clear();
    files.missing = true;
    check(prepare(cache, files, "mods/missing", true, 0) == files.hiOverride,
          "missing sibling leaves Hi untouched");
    files.missing = false;
    files.shared = corrected;
    prepare(cache, files, "mods/missing", true, 2);
    check(files.reads == 5, "missing sibling is retried");
    checkPair(stock, "// no recognised height expression\n", 0);
    checkPair(stock, std::string(corrected) + "\n" + stock, 0);
    checkPair(stock, std::string(corrected) + "\nwPos.yw = unknownHeight;", 0);
    checkPair(std::string(stock) + "\nwPos.yw = unknownHeight;", corrected, 0);
    checkPair(stock, std::string("// ") + stock + "\n" + corrected, 1);

    const auto prepareParent = [&](const std::string& includes, const std::string& sharedPath) {
        std::string text(stock);
        unsigned int size = static_cast<unsigned int>(text.size());
        TerrainShaderPairCache pairs;
        return pairs.prepare("mods/custom", "a/TerrainShader_Hi.fx", &text[0], size, false,
            includes, [&](const std::string& path, std::string& bytes) {
                if (path != sharedPath) return false;
                bytes = corrected; return true;
            });
    };
    check(prepareParent("#include \"a/TerrainShader_Hi.fx\"\n"
                        "#include \"b/TerrainShader_Shared.fx\"\n", "b/TerrainShader_Shared.fx") == 1,
          "pair uses the same parent's Shared include in another directory");
    check(prepareParent("#include \"a/TerrainShader_Hi.fx\"\n", "a/TerrainShader_Shared.fx") == 0,
          "parent including only Hi leaves it unchanged");
    check(prepareParent("#include \"b/TerrainShader_Shared.fx\"\n", "b/TerrainShader_Shared.fx") == 0,
          "parent including only Shared defines no pair");
    check(prepareParent("/* #include \"a/TerrainShader_Hi.fx\" */\n"
                        "#include \"b/TerrainShader_Shared.fx\"\n", "b/TerrainShader_Shared.fx") == 0,
          "commented include defines no pair");
    check(prepareParent("#include \"a/TerrainShader_Hi.fx\"\n"
                        "#include \"b/TerrainShader_Shared.fx\"\n"
                        "#include \"c/TerrainShader_Shared.fx\"\n", "b/TerrainShader_Shared.fx") == 0,
          "ambiguous parent leaves pair unchanged");

    TerrainShaderPairCache concurrent;
    unsigned int counts[2] = {};
    std::thread workers[2];
    for (int i = 0; i < 2; ++i)
        workers[i] = std::thread([&, i] {
            for (int repeat = 0; repeat < 100; ++repeat)
            {
                std::string text(stock);
                unsigned int size = static_cast<unsigned int>(text.size());
                counts[i] += concurrent.prepare("mods/threaded", "mods/bf2/Shaders/TerrainShader_Hi.fx",
                    &text[0], size, false, parent,
                    [](const std::string&, std::string& bytes) { bytes = corrected; return true; });
                concurrent.clear();
            }
        });
    for (auto& worker : workers) worker.join();
    check(counts[0] == 100 && counts[1] == 100, "concurrent prepare and reload keep complete decisions");
}

void checkParents()
{
    using dice::hfe::dx9rend::ShaderSourceParents;
    for (int kind = 0; kind < 3; ++kind)
    {
        std::string root(parent), copy(parent), hi(stock);
        ShaderSourceParents context(root.data());
        TerrainShaderPairCache cache;
        const auto read = [](const std::string&, std::string& bytes) { bytes = corrected; return true; };
        unsigned int size = static_cast<unsigned int>(root.size());
        context.prepare(cache, "mods/bf2", "TerrainShader.fx", reinterpret_cast<unsigned char*>(&root[0]),
                        size, false, nullptr, read);
        size = static_cast<unsigned int>(hi.size());
        const void* pointer = kind == 0 ? nullptr : kind == 1 ? root.data() : copy.data();
        context.prepare(cache, "mods/bf2", "TerrainShader_Hi.fx", reinterpret_cast<unsigned char*>(&hi[0]),
                        size, false, pointer, read);
        check(context.corrections == 1 && hi.substr(0, size) == corrected,
              "null, owned and foreign parent pointers all resolve the root pair");
        check(std::string(context.parentKind()) == (kind == 0 ? "null" : kind == 1 ? "own" : "foreign"),
              "parent provenance counters");
        check(context.parents.at(pointer && kind == 1 ? pointer : root.data()).path == "TerrainShader.fx",
              "record includes originating source path");
    }
    std::string root("#include \"wrapper.fx\""), nested(parent), hi(stock);
    ShaderSourceParents context(root.data());
    TerrainShaderPairCache cache;
    const auto read = [](const std::string&, std::string& bytes) { bytes = corrected; return true; };
    unsigned int size = static_cast<unsigned int>(root.size());
    context.prepare(cache, "mods/bf2", "root.fx", reinterpret_cast<unsigned char*>(&root[0]), size, false, nullptr, read);
    size = static_cast<unsigned int>(nested.size());
    context.prepare(cache, "mods/bf2", "wrapper.fx", reinterpret_cast<unsigned char*>(&nested[0]), size, false, root.data(), read);
    size = static_cast<unsigned int>(hi.size());
    context.prepare(cache, "mods/bf2", "TerrainShader_Hi.fx", reinterpret_cast<unsigned char*>(&hi[0]), size, false, nested.data(), read);
    check(context.corrections == 1, "owned nested parent supplies pair independent of root");
}

void checkIncludeHandler()
{
    using namespace dice::hfe::dx9rend;
    for (int kind = 0; kind < 3; ++kind)
    {
        std::string root(parent), foreign(parent);
        ShaderSourceParents context(root.data());
        context.parents[root.data()] = {"TerrainShader.fx", root};
        TerrainShaderPairCache cache;
        unsigned int releases = 0;
        ShaderIncludeHandler handler(
            [](const char* name, const void** data, unsigned int* size) -> long {
                if (std::strcmp(name, "TerrainShader_Hi.fx")) return -2005530522;
                char* buffer = new char[sizeof(stock)];
                std::memcpy(buffer, stock, sizeof(stock));
                *data = buffer; *size = sizeof(stock) - 1; return 0;
            }, [&](const char* name, unsigned char* data, unsigned int& size, const void* pointer) {
                context.prepare(cache, "mods/bf2", name, data, size, false, pointer,
                    [](const std::string&, std::string& bytes) { bytes = corrected; return true; });
            }, [&](const void* data) {
                context.parents.erase(data); delete[] static_cast<const char*>(data); ++releases;
            });
        ID3DXInclude* callback = &handler;
        const void* data = nullptr;
        unsigned int size = 0;
        const void* pointer = kind == 0 ? nullptr : kind == 1 ? root.data() : foreign.data();
        check(callback->Open(D3DXINC_LOCAL, "TerrainShader_Hi.fx", pointer, &data, &size) == 0,
              "production include Open");
        check(context.corrections == 1 && std::string(static_cast<const char*>(data), size) == corrected,
              "production include forwards null, owned and foreign parents through preparation");
        check(callback->Close(data) == 0 && releases == 1 && context.parents.size() == 1,
              "production include Close releases buffer and parent record");
        check(callback->Open(D3DXINC_LOCAL, "missing.fx", nullptr, &data, &size) < 0,
              "production include preserves read failure");
        check(callback->Open(D3DXINC_LOCAL, nullptr, nullptr, &data, &size) < 0
              && callback->Close(nullptr) < 0, "production include rejects invalid arguments");
    }
}

void checkShipped(const char* const* paths)
{
    std::string source[6];
    for (unsigned int i = 0; i < 6; ++i)
    {
        std::ifstream stream(paths[i], std::ios::binary);
        source[i].assign(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
        check(!source[i].empty(), "shipped decoded source read");
        if (source[i].empty()) return;
    }
    checkPair(source[0], source[1], 2); // base: two full-detail assignments
    checkPair(source[3], source[4], 0); // Special Forces: five Hi, seven Shared; byte-identical
    unsigned int sharedSize = static_cast<unsigned int>(source[4].size());
    check(dice::hfe::dx9rend::shaderSourceDetail::heightAssignments(&source[4][0], sharedSize, false).addend == 7,
          "shipped Special Forces Shared contains seven additive assignments");
    checkPair(source[3], source[1], 5); // Hi override; Shared inherited from the base layer
    TerrainShaderPairCache cache;
    PairFiles files{source[0], source[1], source[3]};
    std::string expected = source[3];
    unsigned int size = static_cast<unsigned int>(expected.size());
    check(correctTerrainShaderHeight("TerrainShader_Hi.fx", &expected[0], size, true) == 5,
          "shipped Special Forces Hi contains five additive assignments");
    expected.resize(size);
    check(prepare(cache, files, "mods/hi-only", true, 5) == expected,
          "shipped Hi-only override with inherited base Shared");
    check(prepare(cache, files, "mods/hi-only", false, 0) == source[1], "inherited Shared remains shipped");
    // A mod correcting its own Hi already has a consistent pair.
    checkPair(expected, source[1], 0);
    using namespace dice::hfe::dx9rend;
    for (unsigned int mod = 0; mod < 2; ++mod)
    for (bool openHi : {false, true})
    {
        const unsigned int base = mod * 3;
        std::string root(source[base + 2]), shared(source[base + 1]), hi(source[base]);
        std::string includes[2];
        check(terrainShaderIncludes(root, includes), "shipped root names both terrain members");
        ShaderSourceParents context(root.data());
        TerrainShaderPairCache pairs;
        const auto read = [&](const std::string& path, std::string& bytes) {
            const int member = shaderSourceDetail::terrainHeightFile(path.c_str());
            if (!member) return false;
            bytes = source[base + member - 1];
            return true;
        };
        unsigned int bytes = static_cast<unsigned int>(root.size());
        context.prepare(pairs, mod ? "mods/xpack" : "mods/bf2", "TerrainShader.fx",
            reinterpret_cast<unsigned char*>(&root[0]), bytes, false, nullptr, read);
        TerrainShaderPreparation report;
        bytes = static_cast<unsigned int>(shared.size());
        context.prepare(pairs, mod ? "mods/xpack" : "mods/bf2", includes[1].c_str(),
            reinterpret_cast<unsigned char*>(&shared[0]), bytes, false, root.data(), read, &report);
        const auto expectedPair = mod ? TerrainShaderPairDecision::Consistent : TerrainShaderPairDecision::Inconsistent;
        check(report.pair == expectedPair && report.replacements == 0
              && std::strcmp(report.action, "shared-preserved") == 0,
              "Shared reports the production pair decision even if Hi is never opened");
        check(shared == source[base + 1] && context.corrections == 0, "Shared-only compilation rewrites no buffer");
        if (openHi)
        {
            bytes = static_cast<unsigned int>(hi.size());
            context.prepare(pairs, mod ? "mods/xpack" : "mods/bf2", includes[0].c_str(),
                reinterpret_cast<unsigned char*>(&hi[0]), bytes, false, root.data(), read, &report);
            check(report.pair == expectedPair && report.replacements == (mod ? 0u : 2u),
                  "Hi reports the production decision and assignment count");
            check(context.corrections == (mod ? 0u : 1u), "corrections counts rewritten buffers");
            check(!mod || hi == source[base], "Special Forces Hi is byte-identical");
        }
    }
    std::puts("shipped terrain pairs: base, Special Forces, Hi-only override, neither addend passed");
}

#if defined(BF2_SHADER_SOURCE_CACHE_CHECK)
struct Include final : bf2fx::IncludeResolver
{
    std::string text = stock;
    std::string filename = "TerrainShader_Shared.fx";
    bool open(std::uint32_t, const std::string& name, const void*, const void*& data, std::size_t& size) override
    {
        const auto slash = name.find_last_of("/\\");
        if (name.substr(slash == std::string::npos ? 0 : slash + 1) != filename) return false;
        data = text.data(); size = text.size(); return true;
    }
    void close(const void*) override {}
};

void checkPairRequest(const std::string& hi, const std::string& shared,
                      const std::string& preparedHi, bool changed)
{
    struct PairInclude final : bf2fx::IncludeResolver
    {
        std::string hi, shared;
        bool open(std::uint32_t, const std::string& name, const void*,
                  const void*& data, std::size_t& size) override
        {
            const std::string* text = name == "TerrainShader_Shared.fx" ? &shared
                                    : name == "TerrainShader_Hi.fx" ? &hi : nullptr;
            if (!text) return false;
            data = text->data(); size = text->size(); return true;
        }
        void close(const void*) override {}
    } include;
    include.shared = shared;
    const std::string parentEffect = "#include \"TerrainShader_Shared.fx\"\n"
                                     "#include \"TerrainShader_Hi.fx\"\n";
    bf2fx::Request before, after, repeated;
    const auto capture = [&](const std::string& text, bf2fx::Request& request) {
        include.hi = text;
        return bool(bf2fx::capture(parentEffect.data(), parentEffect.size(), {}, 0, std::string(64, 'a'),
                                  "source-fix-check", &include, request));
    };
    check(capture(hi, before) && capture(preparedHi, after),
          "capture resolved pair before and after preparation");
    check((bf2fx::cacheKey(before) != bf2fx::cacheKey(after)) == changed,
          "native key reflects pair decision, consistent pairs keep shipped identity");
    check(after.includes.size() >= 1 && after.includes[0].bytes == bf2fx::Bytes(shared.begin(), shared.end()),
          "captured Shared bytes remain shipped");
    check(capture(preparedHi, repeated) && bf2fx::cacheKey(repeated) == bf2fx::cacheKey(after),
          "pair request cache identity is stable");
}

void checkCache(const char* filename)
{
    // Synthetic include directive; no game-derived shader content or compiler/GPU is needed.
    const std::string root = std::string("#include \"") + filename + "\"\n";
    Include include;
    include.filename = filename;
    bf2fx::Request before, after, unchanged, rootBefore, rootAfter;
    auto capture = [&](const std::string& source, bf2fx::Request& request) {
        return bool(bf2fx::capture(source.data(), source.size(), {}, 0, std::string(64, 'a'),
                                  "source-fix-check", &include, request));
    };
    check(capture(root, before), "capture original include");
    unsigned int size = static_cast<unsigned int>(include.text.size());
    check(correctTerrainShaderHeight(filename, &include.text[0], size, true) == 1,
          "correct included source before capture");
    include.text.resize(size);
    check(capture(root, after), "capture corrected include");
    check(after.includes.size() == 1 && after.includes[0].bytes == bf2fx::Bytes(corrected, corrected + sizeof(corrected) - 1),
          "request holds corrected include bytes");
    check(bf2fx::cacheKey(before) != bf2fx::cacheKey(after), "old include cache key cannot match");
    check(capture(root, unchanged) && bf2fx::cacheKey(unchanged) == bf2fx::cacheKey(after),
          "corrected include cache key is stable");
    check(capture(stock, rootBefore) && capture(corrected, rootAfter)
          && bf2fx::cacheKey(rootBefore) != bf2fx::cacheKey(rootAfter), "root source changes cache key");
}
#endif

} // namespace

int main(int argc, char** argv)
{
    checkText("two stock lines", "TerrainShader_Hi.fx", std::string(stock) + "\r\n\t" + stock + "\n",
              std::string(corrected) + "\r\n\t" + corrected + "\n", 2);
    checkText("compact tokens", "mods/custom/shaders/TERRAINSHADER_HI.FX",
              "wPos.yw=(indata.Pos1.xw*vScaleTransY.xy)+vScaleTransY.zw;", corrected, 1);
    checkText("spaces and tabs between tokens", "mods\\custom\\Shaders\\TerrainShader_Hi.fx",
              "wPos \t. yw\t =\t( indata . Pos1\t. xw\t * vScaleTransY . xy )\t+ vScaleTransY . zw ;",
              corrected, 1);
    checkText("shared depth and low detail", "TerrainShader_Shared.fx", stock, stock, 0);
    checkText("shared path and case", "mods\\xpack\\Shaders\\TERRAINSHADER_SHARED.FX", stock, stock, 0);
    checkText("shared prefix", "OtherTerrainShader_Shared.fx", stock, stock, 0);
    checkText("shared suffix", "TerrainShader_Shared.fx.backup", stock, stock, 0);
    checkText("another file", "OtherShader.fx", stock, stock, 0);
    checkText("filename prefix", "MyTerrainShader_Hi.fx", stock, stock, 0);
    checkText("filename suffix", "TerrainShader_Hi.fx.backup", stock, stock, 0);
    checkText("rewritten source", "TerrainShader_Hi.fx", corrected, corrected, 0);
    checkText("unrelated text", "TerrainShader_Hi.fx", "unchanged\tbytes\r\n", "unchanged\tbytes\r\n", 0);
    checkText("empty source", "TerrainShader_Hi.fx", "", "", 0);
    checkText("identifier boundary", "TerrainShader_Hi.fx", std::string("other") + stock,
              std::string("other") + stock, 0);
    const std::string comments = std::string("// ") + stock + "\n/* " + stock + " */\n\"" + stock + "\"\n";
    checkText("comments and strings", "TerrainShader_Hi.fx", comments + stock, comments + corrected, 1);
    for (std::size_t n = 0; n < sizeof(stock) - 1; ++n)
    {
        const std::string truncated(stock, n);
        checkText("truncated assignment", "TerrainShader_Hi.fx", truncated, truncated, 0);
    }
    const std::string binary = std::string("before\0", 7) + stock + std::string("\0after", 6);
    checkText("bounded bytes and surrounding text", "TerrainShader_Hi.fx", binary,
              std::string("before\0", 7) + corrected + std::string("\0after", 6), 1);
    checkPairCache();
    checkParents();
    checkIncludeHandler();
    if (argc == 7) checkShipped(argv + 1);
    else if (argc != 1) { std::fprintf(stderr, "expected six decoded shader paths or no arguments\n"); return 2; }
#if defined(BF2_SHADER_SOURCE_CACHE_CHECK)
    checkCache("TerrainShader_Hi.fx");
#endif
    if (failures) return 1;
    std::printf("terrain shader source: %u checks passed\n", checks);
    return 0;
}
