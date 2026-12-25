// [CHOSEN, not recovered] DX11 renderer: SM5 shader backend. See Sm5Compiler.h.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "Sm5Compiler.h"
#include "Ps1Translate.h"
#include "ShaderKey.h"
#include "ShaderLater.h"
#include "ShaderPack.h"
#include "../../Gfx/Effect/D3DAsm.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d11shader.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace bf2gfx11 {

const char kEffectEnvelope[8] = { 'B', 'F', '2', 'F', 'X', '1', '1', '\0' };

const char* sm5Profile(uint32_t stage) { return stage == bf2fx::VertexShader ? "vs_5_0" : "ps_5_0"; }

namespace {

std::string g_cache;
std::string g_older;        // a store that is only read
std::atomic<unsigned> g_compiled{0}, g_shared{0}, g_waited{0}, g_differences{0};
const UINT kCompileFlags = D3DCOMPILE_ENABLE_BACKWARDS_COMPATIBILITY | D3DCOMPILE_IEEE_STRICTNESS;
// Without the optimiser of the compiler: a third to a quarter of the time for a large pixel shader (measured with the
// enhanced static mesh shader: 4.4 to 5.2 s against 1.2 to 1.5 s). Constants, samplers and registers come out the same.
const UINT kQuickFlags = kCompileFlags | D3DCOMPILE_SKIP_OPTIMIZATION;

// BF2_SHADER_FASTMATH=1 (off by default): optimised pixel shaders without the strict IEEE rules. Strict means that the compiler, and the driver of the
// card too (the byte code says so), may not join or reorder two sums. The effects of the original game were never compiled strictly by D3DX. Without it a
// large pixel shader has 9 % fewer instructions, and its compile takes a quarter less time. A colour can differ in its last bits. Vertex shaders stay strict: two passes
// must put a vertex at the same depth. The flags are part of the names in the store and in the shader pack, so both kinds can lie side by side.
bool fastMath()
{
    static const bool on = [] { const char* const v = std::getenv("BF2_SHADER_FASTMATH"); return v && v[0] == '1'; }();
    return on;
}
UINT fullFlags(uint32_t stage) { return stage != bf2fx::VertexShader && fastMath() ? kCompileFlags & ~static_cast<UINT>(D3DCOMPILE_IEEE_STRICTNESS) : kCompileFlags; }

// BF2_SHADER_QUICK: 0 = the optimiser runs for every shader; 1 = not for the pixel shader of an effect as it
// stands in the text, which is only read for its constants and samplers and never drawn with (Sm5Link.h), nor for a link that
// a draw waits for (its optimised form is made later, as with 3); 2 = not for the
// linked pixel shaders either: a short first start, and the graphics driver alone optimises them; 3 (default) = as 2, and the
// optimised shaders are made while the game runs, for the next level or start (ShaderLater.h).
int quickMode()
{
    static const int mode = [] {
        const char* const v = std::getenv("BF2_SHADER_QUICK");
        const int wanted = v && v[0] >= '0' && v[0] <= '3' ? v[0] - '0' : 3;
        return makesShaderPack() ? 1 : wanted;      // a pack holds optimised shaders
    }();
    return mode;
}

// Two FNV-1a runs with different offsets: the file name of one compile. `kind` is empty for the whole text. No flags = those of the optimised shader (fullFlags).
std::string cacheName(const std::string& source, const std::string& entry, uint32_t stage, const char* kind = "",
                      UINT flags = 0)
{
    const std::string key = std::string(kind) + sm5Profile(stage) + ' ' + entry + ' ' + std::to_string(flags ? flags : fullFlags(stage)) + ' ' +
                            std::to_string(D3D_COMPILER_VERSION) + '\n' + source;
    uint64_t a = 14695981039346656037ull, b = 0x9E3779B97F4A7C15ull;
    for (unsigned char c : key) {
        a = (a ^ c) * 1099511628211ull;
        b = (b ^ c) * 1099511628211ull;
    }
    char name[40];
    std::snprintf(name, sizeof name, "%016llx%016llx.dxbc", static_cast<unsigned long long>(a),
                  static_cast<unsigned long long>(b));
    return g_cache + "\\" + name;
}

bool readFile(const std::string& path, bf2fx::Bytes& bytecode)
{
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    bf2fx::Bytes data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    // a DXBC container carries its size at byte 24
    uint32_t size = 0;
    if (data.size() < 32 || std::memcmp(data.data(), "DXBC", 4) != 0) return false;
    std::memcpy(&size, data.data() + 24, 4);
    if (size != data.size()) return false;
    bytecode = std::move(data);
    return true;
}

// The file name of an entry of the store.
const char* nameOf(const std::string& path) { return path.c_str() + g_cache.size() + 1; }

void writeCached(const std::string& path, const bf2fx::Bytes& bytecode)
{
    notePacked(nameOf(path));
    // written under another name first: a killed game leaves no half file behind; one name per thread, because
    // shaders are compiled on several (RendDX9/Ra/ShaderPrecompile.h)
    const std::string temporary = path + "." + std::to_string(GetCurrentProcessId()) + "." +
                                  std::to_string(GetCurrentThreadId());
    {
        std::ofstream file(temporary, std::ios::binary);
        file.write(reinterpret_cast<const char*>(bytecode.data()), static_cast<std::streamsize>(bytecode.size()));
        if (!file) return;
    }
    if (!MoveFileExA(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) DeleteFileA(temporary.c_str());
}

// Reads an entry of the pack that came with the mod or of the store, or takes it over from the older store.
bool readCached(const std::string& path, bf2fx::Bytes& bytecode)
{
    if (readPacked(nameOf(path), bytecode) || readFile(path, bytecode)) { notePacked(nameOf(path)); return true; }
    if (g_older.empty() || !readFile(g_older + path.substr(g_cache.size()), bytecode)) return false;
    writeCached(path, bytecode);
    return true;
}

} // namespace

void setShaderCache(const std::string& folder, const std::string& older)
{
    g_cache = folder;
    g_older = older == folder ? std::string() : older;
    if (g_cache.empty()) return;
    CreateDirectoryA(g_cache.c_str(), nullptr);
    if (g_older.empty()) return;
    // the lists that earlier games learned (LinkAhead.h, ShaderPrecompile.h)
    for (const char* const list : { "\\links.txt", "\\effects.txt" })
        CopyFileA((g_older + list).c_str(), (g_cache + list).c_str(), TRUE);
}

void storeLines(const char* list, const std::function<void(const std::string&)>& take)
{
    packedLines(list, take);
    std::ifstream file(g_cache + "\\" + list);
    for (std::string line; std::getline(file, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty()) take(line);
    }
}

bool hasShaderCache() { return !g_cache.empty(); }
const std::string& shaderCacheFolder() { return g_cache; }

CompileCounts compileCounts() { return { g_compiled.load(), g_shared.load(), g_waited.load(), g_differences.load() }; }

namespace {

bool runCompiler(const std::string& source, const std::string& entry, uint32_t stage, bf2fx::Bytes& bytecode,
                 std::string& error, UINT flags = 0)
{
    ID3DBlob* code = nullptr;
    ID3DBlob* log = nullptr;
    // Backwards compatibility lets the SM1-SM3 source (tex2D, COLOR/POSITION semantics) compile as SM5.
    const HRESULT hr = D3DCompile(source.data(), source.size(), "effect", nullptr, nullptr, entry.c_str(),
                                  sm5Profile(stage), flags ? flags : fullFlags(stage), 0, &code, &log);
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
    ++g_compiled;
    return true;
}

// The compiler reads `text`, the part of the source that the shader depends on (ShaderKey.h), when there is one: an effect
// text of 90 to 150 KB takes 10 to 20 ms to read, its part for a vertex shader about 1 ms, and the byte code is the same. Only a
// small part is worth it: with several threads a large one was not faster (measured).
// If that text does not compile, the whole source is tried, so the messages name its lines.
bool runCompilerShort(const std::string& text, const std::string& source, const std::string& entry, uint32_t stage,
                      bf2fx::Bytes& bytecode, std::string& error, UINT flags = 0)
{
    if (!text.empty() && text.size() * 4 < source.size() && runCompiler(text, entry, stage, bytecode, error, flags)) return true;
    error.clear();
    return runCompiler(source, entry, stage, bytecode, error, flags);
}

thread_local bool t_doNotWait = false;

// Marks one store entry as "being compiled". A second thread that wants the same one waits for the file.
class Claim {
public:
    explicit Claim(const std::string& name) : name_(name)
    {
        std::unique_lock<std::mutex> lock(mutex());
        while (!busy().insert(name_).second) {
            if (t_doNotWait) throw ShaderBusy();
            waited_ = true;
            done().wait(lock);
        }
    }
    ~Claim()
    {
        { std::lock_guard<std::mutex> lock(mutex()); busy().erase(name_); }
        done().notify_all();
    }
    Claim(const Claim&) = delete;
    Claim& operator=(const Claim&) = delete;
    bool waited() const { return waited_; }

private:
    // never destroyed: a thread may still compile while the process ends
    static std::mutex& mutex() { static std::mutex& m = *new std::mutex; return m; }
    static std::condition_variable& done() { static std::condition_variable& c = *new std::condition_variable; return c; }
    static std::set<std::string>& busy() { static std::set<std::string>& s = *new std::set<std::string>; return s; }
    const std::string name_;
    bool waited_ = false;
};

// BF2_SHADER_SHARE: 1 (default) = shaders with the same key text (ShaderKey.h) are compiled once; 0 = the whole text is the
// key, as before; 2 = check: every shader found by its key text is compiled all the same and compared.
int shareMode()
{
    static const int mode = [] {
        const char* const v = std::getenv("BF2_SHADER_SHARE");
        return v && v[0] >= '0' && v[0] <= '2' ? v[0] - '0' : 1;
    }();
    return mode;
}

// The parts of a DXBC container that are not the same in both, e.g. " RDEF SHEX(1200/1234)". RDEF only holds names, SHEX is the program.
std::string differentParts(const bf2fx::Bytes& a, const bf2fx::Bytes& b)
{
    struct Part { char name[5]; const uint8_t* data; uint32_t size; };
    const auto parts = [](const bf2fx::Bytes& c) {
        std::vector<Part> out;
        uint32_t count = 0;
        if (c.size() < 32) return out;
        std::memcpy(&count, c.data() + 28, 4);
        for (uint32_t i = 0; i < count && 32 + size_t(i) * 4 + 4 <= c.size(); ++i) {
            uint32_t at = 0;
            std::memcpy(&at, c.data() + 32 + size_t(i) * 4, 4);
            if (size_t(at) + 8 > c.size()) break;
            Part p = {};
            std::memcpy(p.name, c.data() + at, 4);
            std::memcpy(&p.size, c.data() + at + 4, 4);
            p.data = c.data() + at + 8;
            if (size_t(at) + 8 + p.size > c.size()) break;
            out.push_back(p);
        }
        return out;
    };
    const std::vector<Part> left = parts(a), right = parts(b);
    if (left.size() != right.size()) return " (another number of parts)";
    std::string out;
    for (size_t i = 0; i < left.size(); ++i) {
        const Part& l = left[i];
        const Part& r = right[i];
        if (!std::memcmp(l.name, r.name, 4) && l.size == r.size && !std::memcmp(l.data, r.data, l.size)) continue;
        out += std::string(" ") + l.name + "(" + std::to_string(l.size) + "/" + std::to_string(r.size) + ")";
    }
    return out;
}

void compareShared(const std::string& source, const std::string& entry, uint32_t stage, const bf2fx::Bytes& shared)
{
    bf2fx::Bytes own;
    std::string error;
    const bool ok = runCompiler(source, entry, stage, own, error);
    if (ok && own == shared) return;
    const unsigned number = ++g_differences;
    std::fprintf(stderr, "[shader share] DIFFERENCE %s %s: %u bytes shared, %u bytes alone, parts that differ:%s\n", sm5Profile(stage),
                 entry.c_str(), static_cast<unsigned>(shared.size()), static_cast<unsigned>(own.size()), ok ? differentParts(shared, own).c_str() : " (did not compile)");
    std::fflush(stderr);
    if (number > 8) return;
    // the first pairs are kept for a look at the instructions
    const std::string folder = g_cache + "\\differences";
    CreateDirectoryA(folder.c_str(), nullptr);
    const std::string base = folder + "\\" + std::to_string(number) + "_" + entry;
    std::ofstream(base + "_shared.dxbc", std::ios::binary).write(reinterpret_cast<const char*>(shared.data()), static_cast<std::streamsize>(shared.size()));
    std::ofstream(base + "_alone.dxbc", std::ios::binary).write(reinterpret_cast<const char*>(own.data()), static_cast<std::streamsize>(own.size()));
    std::ofstream(base + ".hlsl", std::ios::binary) << source;
}

// A shader that does not compile gets a note with the message of the compiler beside its place in the store, so the next start
// does not spend the time again (an enhanced pixel shader with too many samplers: 13 s). The name of the entry holds
// the text, the flags and the compiler version. Only messages about the text itself count, not e.g. a lack of memory.
const char kBadSuffix[] = ".bad";

bool knownBad(const std::string& path, std::string& error)
{
    const std::string note = path + kBadSuffix;
    bf2fx::Bytes packed;
    std::string message;
    if (readPacked(nameOf(note), packed)) message.assign(packed.begin(), packed.end());
    else {
        std::ifstream file(note, std::ios::binary);
        if (!file) return false;
        message.assign((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    }
    if (message.find("error X") == std::string::npos) return false;
    notePacked(nameOf(note));
    error = message;
    return true;
}

void noteBad(const std::string& path, const std::string& error)
{
    if (error.find("error X") == std::string::npos) return;
    writeCached(path + kBadSuffix, bf2fx::Bytes(error.begin(), error.end()));
}

// runCompilerShort, unless the store says that the shader does not compile
bool runCompilerNoted(const std::string& path, const std::string& text, const std::string& source, const std::string& entry,
                      uint32_t stage, bf2fx::Bytes& bytecode, std::string& error, UINT flags = 0)
{
    if (knownBad(path, error)) return false;
    if (runCompilerShort(text, source, entry, stage, bytecode, error, flags)) return true;
    noteBad(path, error);
    return false;
}

// compileSm5 without the optimiser, for a shader that the store does not have in the optimised form. The entry has a name
// of its own (`path`), so an optimised one (`full`) is always preferred once it exists.
bool compileQuick(const std::string& path, const std::string& full, const std::string& text, const std::string& source, const std::string& entry,
                  uint32_t stage, bf2fx::Bytes& bytecode, std::string& error, bool orLeave)
{
    if (!readCached(path, bytecode)) {
        const Claim claim(path);
        if (claim.waited()) ++g_waited;
        if (!readCached(path, bytecode)) {
            // a shader that only compiles with the optimiser (loops it has to unroll) is made that way
            if (!runCompilerNoted(path, text, source, entry, stage, bytecode, error, kQuickFlags) &&
                (orLeave || !runCompilerNoted(full, text, source, entry, stage, bytecode, error))) return false;
            writeCached(path, bytecode);
            return true;
        }
    }
    ++g_shared;
    return true;
}

} // namespace

bool compileSm5(const std::string& source, const std::string& entry, uint32_t stage,
                bf2fx::Bytes& bytecode, std::string& error, unsigned how, size_t shared)
{
    const bool quick = (how & CompileQuick) != 0;
    if (g_cache.empty()) {
        if (quick && runCompiler(source, entry, stage, bytecode, error, kQuickFlags)) return true;
        return runCompiler(source, entry, stage, bytecode, error);
    }
    bytecode.clear();
    const int share = shareMode();
    const std::string text = share ? shaderKeyText(source, entry, shared) : std::string();
    const std::string& key = share ? text : source;
    const char* const kind = share ? "share1 " : "";
    const std::string path = cacheName(key, entry, stage, kind);
    if (quick && !readCached(path, bytecode)) {
        if (!compileQuick(cacheName(key, entry, stage, kind, kQuickFlags), path, text, source, entry, stage, bytecode, error, (how & CompileOrLeave) != 0)) return false;
        if (how & CompileLater) shaderLaterAdd(path, entry, stage, key);
        return true;
    }
    if (bytecode.empty() && !readCached(path, bytecode)) {
        const Claim claim(path);
        if (claim.waited()) ++g_waited;
        if (!readCached(path, bytecode)) {
            // a store from before the shared key names its files by the whole text
            const bool old = share && readCached(cacheName(source, entry, stage), bytecode);
            if (!old && !runCompilerNoted(path, text, source, entry, stage, bytecode, error)) return false;
            writeCached(path, bytecode);
            return true;
        }
    }
    ++g_shared;
    if (share == 2) compareShared(source, entry, stage, bytecode);
    return true;
}

namespace {

struct BuiltEffects {
    std::mutex mutex;           // guards both
    bool read = false;
    std::set<std::string> lines;
};
BuiltEffects& builtEffects() { static BuiltEffects& b = *new BuiltEffects; return b; }   // never destroyed, as the claims

// The optimised shaders and the quick ones are different entries of the store.
std::string builtLine(const std::string& text, bool quick)
{
    uint64_t a = 14695981039346656037ull, b = 0x9E3779B97F4A7C15ull;
    for (const unsigned char c : text) {
        a = (a ^ c) * 1099511628211ull;
        b = (b ^ c) * 1099511628211ull;
    }
    char line[40];
    std::snprintf(line, sizeof line, "%016llx%016llx%c", static_cast<unsigned long long>(a), static_cast<unsigned long long>(b), quick ? 'q' : fastMath() ? 'f' : 'o');
    return line;
}

} // namespace

bool effectBuilt(const std::string& text)
{
    if (g_cache.empty() || shareMode() != 1 || makesShaderPack()) return false;
    BuiltEffects& built = builtEffects();
    const std::string line = builtLine(text, quickMode() >= 2);
    std::lock_guard<std::mutex> lock(built.mutex);
    if (!built.read) {
        built.read = true;
        storeLines("built.txt", [&built](const std::string& l) { built.lines.insert(l); });
    }
    return built.lines.count(line) != 0;
}

void noteEffectBuilt(const std::string& text)
{
    if (g_cache.empty() || shareMode() != 1) return;
    BuiltEffects& built = builtEffects();
    const std::string line = builtLine(text, quickMode() >= 2);
    if (makesShaderPack()) {
        notePacked("built " + line);
        notePacked("built " + builtLine(text, true));
    }
    std::lock_guard<std::mutex> lock(built.mutex);
    if (built.lines.insert(line).second) std::ofstream(g_cache + "\\built.txt", std::ios::app) << line << '\n';
}

void shaderDoNotWait(bool on) { t_doNotWait = on; }

bool compileForStore(const std::string& path, const std::string& text, const std::string& entry, uint32_t stage, std::string& error)
{
    const Claim claim(path);
    bf2fx::Bytes bytecode;
    if (readCached(path, bytecode)) return true;
    if (!runCompiler(text, entry, stage, bytecode, error)) return false;
    writeCached(path, bytecode);
    return true;
}

bool compileComputeSm5(const std::string& source, const std::string& entry, bf2fx::Bytes& bytecode, std::string& error)
{
    ID3DBlob* code = nullptr;
    ID3DBlob* log = nullptr;
    const HRESULT hr = D3DCompile(source.data(), source.size(), "compute", nullptr, nullptr, entry.c_str(), "cs_5_0", D3DCOMPILE_IEEE_STRICTNESS, 0, &code, &log);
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

// Gives the files of a ComputeSource to the preprocessor. The texts live as long as this object.
class ComputeInclude : public ID3DInclude {
public:
    explicit ComputeInclude(const ComputeSource& source) : source_(source) {}
    HRESULT STDMETHODCALLTYPE Open(D3D_INCLUDE_TYPE, LPCSTR name, LPCVOID, LPCVOID* data, UINT* bytes) override
    {
        std::unique_ptr<std::string> text(new std::string);
        if (!source_.include || !source_.include(name, *text)) return E_FAIL;
        *data = text->data();
        *bytes = static_cast<UINT>(text->size());
        texts_.push_back(std::move(text));
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Close(LPCVOID) override { return S_OK; }

private:
    const ComputeSource& source_;
    std::vector<std::unique_ptr<std::string>> texts_;
};

// `out` = what the call left in `blob`, or its messages in `error`.
bool takeBlob(HRESULT hr, ID3DBlob* blob, ID3DBlob* log, const char* what, bf2fx::Bytes& out, std::string& error)
{
    Microsoft::WRL::ComPtr<ID3DBlob> blobHeld, logHeld;     // they release the two
    blobHeld.Attach(blob);
    logHeld.Attach(log);
    if (log) error.assign(static_cast<const char*>(log->GetBufferPointer()), log->GetBufferSize());
    if (FAILED(hr) || !blob) {
        if (error.empty()) error = std::string(what) + " failed";
        return false;
    }
    const uint8_t* const begin = static_cast<const uint8_t*>(blob->GetBufferPointer());
    out.assign(begin, begin + blob->GetBufferSize());
    return true;
}

} // namespace

bool compileComputeStored(const ComputeSource& source, bf2fx::Bytes& bytecode, std::string& error)
{
    error.clear();
    std::vector<D3D_SHADER_MACRO> macros;
    for (const auto& define : source.defines) macros.push_back({ define.first.c_str(), define.second.c_str() });
    macros.push_back({ nullptr, nullptr });
    ComputeInclude include(source);
    ID3DBlob* blob = nullptr;
    ID3DBlob* log = nullptr;
    HRESULT hr = D3DPreprocess(source.text.data(), source.text.size(), "compute", macros.data(), &include, &blob, &log);
    bf2fx::Bytes read;
    if (!takeBlob(hr, blob, log, "D3DPreprocess", read, error)) return false;
    // Without the #line lines: they hold the folder the game runs in, and the name in the store must be the same on every PC.
    std::string text;
    for (auto at = read.cbegin(); at != read.cend();) {
        const auto end = std::find(at, read.cend(), static_cast<uint8_t>('\n'));
        const std::string line(at, end);
        if (line.compare(0, 5, "#line") != 0 && !line.empty() && line[0]) text += line + '\n';
        at = end == read.cend() ? end : end + 1;
    }
    const UINT flags = D3DCOMPILE_OPTIMIZATION_LEVEL3 | (source.strict ? D3DCOMPILE_IEEE_STRICTNESS : 0u);
    const auto compile = [&] {
        blob = log = nullptr;
        hr = D3DCompile(text.data(), text.size(), "compute", nullptr, nullptr, source.entry.c_str(), "cs_5_0", flags, 0, &blob, &log);
        if (!takeBlob(hr, blob, log, "D3DCompile", bytecode, error)) return false;
        ++g_compiled;
        return true;
    };
    if (g_cache.empty()) return compile();
    // "compute " and the profile keep the name apart from those of drawing shaders
    const std::string path = cacheName(text, source.entry, bf2fx::PixelShader, "compute cs_5_0 ", flags);
    if (!readCached(path, bytecode)) {
        const Claim claim(path);
        if (claim.waited()) ++g_waited;
        if (!readCached(path, bytecode)) {
            if (knownBad(path, error)) return false;
            if (!compile()) {
                noteBad(path, error);
                return false;
            }
            writeCached(path, bytecode);
            return true;
        }
    }
    ++g_shared;
    return true;
}

namespace {
// D3D9 shader models evaluate pow(x, y) on |x|; SM5 returns NaN for a negative x, and d3dcompiler in compatibility
// mode does not add the abs() itself. Its preprocessor does not expand a macro that names itself, hence bf2_pow.
const std::string kD3d9Math =
    // D3D9 expands a literal exponent of 3 or 5 into multiplications, which keeps the sign of a negative base.
    "float bf2_pow(float a, float b) { return pow(abs(a), b) * ((b == 3 || b == 5) ? (float)sign(a) : (float)1); }\n"
    "float2 bf2_pow(float2 a, float2 b) { return pow(abs(a), b) * ((b == 3 || b == 5) ? (float2)sign(a) : (float2)1); }\n"
    "float2 bf2_pow(float2 a, float b) { return pow(abs(a), b) * ((b == 3 || b == 5) ? (float2)sign(a) : (float2)1); }\n"
    "float3 bf2_pow(float3 a, float3 b) { return pow(abs(a), b) * ((b == 3 || b == 5) ? (float3)sign(a) : (float3)1); }\n"
    "float3 bf2_pow(float3 a, float b) { return pow(abs(a), b) * ((b == 3 || b == 5) ? (float3)sign(a) : (float3)1); }\n"
    "float4 bf2_pow(float4 a, float4 b) { return pow(abs(a), b) * ((b == 3 || b == 5) ? (float4)sign(a) : (float4)1); }\n"
    "float4 bf2_pow(float4 a, float b) { return pow(abs(a), b) * ((b == 3 || b == 5) ? (float4)sign(a) : (float4)1); }\n"
    "#define pow(a, b) bf2_pow(a, b)\n"
    // SM5 would want a Texture1D; D3D9 samples the bound 2D texture with the coordinate in both axes.
    "float4 bf2_tex1D(sampler s, float x) { return tex2D(s, float2(x, x)); }\n"
    "#define tex1D(s, x) bf2_tex1D(s, x)\n";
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

// BF2_SHADER_QUICK=2 and 3: the pixel shader as it stands in the text is only read for its constants and samplers. The same function linked to the vertex shader of its pass, with the alpha test
// and fog of the pass, reads the same ones and is drawn with, so the first form is not compiled at all. Only when the vertex shader writes every input: a missing one becomes a constant, and what
// the compiler leaves out for that may be needed with another vertex shader.
bool Sm5Backend::linkInstead(const std::shared_ptr<const PixelSource>& source, bf2fx::Bytes& bytecode)
{
    std::vector<Varying> varyings;
    std::string error;
    // one of the forms that the pass is drawn with (LinkAhead.cpp: PassStates::likely), so it is not made for this alone
    PostProcess post;
    post.alphaFunc = source->job.passAlphaTest == 1 ? 5 : 0;      // D3DCMP_GREATER
    post.fog = source->job.passFog == 1 && source->job.profile.compare(0, 4, "ps_3") != 0 ? 1 : 0;
    return !lastVertex_.empty() && vertexOutputs(lastVertex_, varyings, error) &&
           linkPixelShader(*source, varyings, post, bytecode, error, true);
}

bool Sm5Backend::compile(const bf2fx::ShaderJob& job, const std::string& shaderText, bf2fx::Bytes& bytecode,
                         std::string& error)
{
    // A pack serves the players with every BF2_SHADER_QUICK: it gets the shaders of this way and of the one below.
    if (job.stage == bf2fx::PixelShader && job.asmText.empty() && (quickMode() >= 2 || makesShaderPack())) {
        auto source = std::make_shared<PixelSource>();
        source->job = job;
        if (!text_ || *text_ != shaderText) { text_ = std::make_shared<std::string>(shaderText); declarations_.reset(); }
        if (!declarations_) declarations_ = std::make_shared<TextDeclarations>();
        source->text = text_;
        source->declarations = declarations_;
        if (linkInstead(source, bytecode) && !makesShaderPack()) {
            pixels_[bytecode] = source;
            return true;
        }
    }
    if (!compileJob(job, shaderText, bytecode, error)) return false;
    if (job.stage == bf2fx::VertexShader) lastVertex_ = bytecode;
    static const bool keepVertex = std::getenv("BF2_DX_INSTANCE") != nullptr;
    if (job.stage != bf2fx::PixelShader) {
        if (keepVertex && job.stage == bf2fx::VertexShader && job.asmText.empty()) {
            auto vs = std::make_shared<PixelSource>();
            vs->job = job;
            if (!text_ || *text_ != shaderText) { text_ = std::make_shared<std::string>(shaderText); declarations_.reset(); }
            vs->text = text_;
            vertexes_[bytecode] = vs;
        }
        return true;
    }
    auto source = std::make_shared<PixelSource>();
    source->job = job;
    if (job.asmText.empty()) {
        if (!text_ || *text_ != shaderText) { text_ = std::make_shared<std::string>(shaderText); declarations_.reset(); }
        if (!declarations_) declarations_ = std::make_shared<TextDeclarations>();
        source->text = text_;
        source->declarations = declarations_;
    }
    pixels_[bytecode] = source;
    return true;
}

std::shared_ptr<const PixelSource> Sm5Backend::vertexSource(const bf2fx::Bytes& vertex) const
{
    const auto found = vertexes_.find(vertex);
    return found == vertexes_.end() ? nullptr : found->second;
}

std::shared_ptr<const PixelSource> Sm5Backend::source(const bf2fx::Bytes& pixel) const
{
    const auto found = pixels_.find(pixel);
    return found == pixels_.end() ? nullptr : found->second;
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
    return compileSm5(kD3d9Math + shaderText + job.wrapper, job.entry, job.stage, bytecode, error,
                      job.stage == bf2fx::PixelShader && quickMode() >= 1 ? CompileQuick : CompileFull,
                      kD3d9Math.size() + shaderText.size());
}

bool linkPixelShader(const PixelSource& source, const std::vector<Varying>& varyings, const PostProcess& post,
                     bf2fx::Bytes& linked, std::string& error, bool onlyComplete, bool inPlay)
{
    const bf2fx::ShaderJob& job = source.job;
    const bool soon = inPlay && quickMode() == 1 && !makesShaderPack();   // the optimiser needs up to 15 s for one large shader: a frame must not wait for that
    const unsigned how = (quickMode() >= 2 || soon ? CompileQuick : CompileFull) | (quickMode() == 3 || soon ? CompileLater : 0u) | (onlyComplete ? CompileOrLeave : 0u);
    if (!job.asmText.empty()) {
        bf2fx::Bytes d3d9;
        std::string hlsl;
        if (!assembleBlock(job.asmText, d3d9, error) || !translatePs1(d3d9, 0, hlsl, error, &varyings)) return false;
        if (post.none()) return compileSm5(hlsl, "main", job.stage, linked, error);
        return compileSm5(hlsl + postWrapper(post, varyings, "main", "float4", ""), "bf2_post", job.stage, linked,
                          error);
    }
    std::shared_ptr<const bf2fx::src::Effect> parsed;
    {
        std::lock_guard<std::mutex> lock(source.declarations->lock);
        if (!source.declarations->effect) {
            const auto effect = std::make_shared<bf2fx::src::Effect>();
            bf2fx::src::Error parseError;
            if (!bf2fx::src::parse(*source.text, *effect, parseError)) {
                error = "link: " + parseError.message;
                return false;
            }
            // linkWrapper and colorOutput read functions and structures only
            decltype(effect->globals)().swap(effect->globals);
            decltype(effect->techniques)().swap(effect->techniques);
            decltype(effect->effectOnly)().swap(effect->effectOnly);
            decltype(effect->reservations)().swap(effect->reservations);
            source.declarations->effect = effect;
        }
        parsed = source.declarations->effect;
    }
    std::string wrapper;
    bool complete = true;
    if (!linkWrapper(*parsed, job, varyings, wrapper, error, &complete)) return false;
    if (onlyComplete && !complete) return false;
    std::string entry = "bf2_link";
    if (!post.none()) {
        std::string returns, member;
        if (!colorOutput(*parsed, job, returns, member)) {
            error = "link: no colour output in " + job.function;
            return false;
        }
        wrapper += postWrapper(post, varyings, "bf2_link", returns, member);
        entry = "bf2_post";
    }
    return compileSm5(kD3d9Math + *source.text + job.wrapper + wrapper, entry, job.stage, linked, error, how, kD3d9Math.size() + source.text->size());
}

bool Sm5Backend::link(const bf2fx::Bytes& vertex, const bf2fx::Bytes& pixel, bf2fx::Bytes& linked, std::string& error)
{
    const auto found = source(pixel);
    if (!found) {
        error = "link: unknown pixel shader";
        return false;
    }
    std::vector<Varying> varyings;
    return vertexOutputs(vertex, varyings, error) && linkPixelShader(*found, varyings, PostProcess(), linked, error);
}

namespace {

// D3D_SHADER_VARIABLE_CLASS and _TYPE use the same numbers as the effect's Type::cls and Type::type.
bool describe(ID3D11ShaderReflectionType* from, const char* name, bf2fx::Type& to, int depth)
{
    D3D11_SHADER_TYPE_DESC d;
    if (depth > 4 || FAILED(from->GetDesc(&d))) return false;
    to.name = name;
    to.type = d.Type;
    to.cls = d.Class;
    to.rows = d.Rows;
    to.columns = d.Columns;
    to.elements = d.Elements;
    for (UINT i = 0; d.Class == D3D_SVC_STRUCT && i < d.Members; ++i) {
        to.members.emplace_back();
        if (!describe(from->GetMemberTypeByIndex(i), from->GetMemberTypeName(i), to.members.back(), depth + 1))
            return false;
    }
    return true;
}

// The effect runtime gives every struct member vector its own register, as Direct3D 9 did; SM5 packs members of a
// constant buffer. One uniform per vector moves the values to where the shader reads them.
bool structUniforms(ID3D11ShaderReflectionType* type, const bf2fx::Type& t, uint32_t offset, uint32_t& reg,
                    const char* name, std::vector<bf2fx::Uniform>& out)
{
    for (size_t m = 0; m < t.members.size(); ++m) {
        ID3D11ShaderReflectionType* memberType = type->GetMemberTypeByIndex(static_cast<UINT>(m));
        D3D11_SHADER_TYPE_DESC d;
        if (FAILED(memberType->GetDesc(&d)) || d.Class == D3D_SVC_STRUCT) return false; // no nested structs
        const bf2fx::Type& member = t.members[m];
        const bool columns = member.cls == D3D_SVC_MATRIX_COLUMNS;
        const uint32_t vectors = columns ? member.columns : member.rows;
        const uint32_t width = columns ? member.rows : member.columns;
        const uint32_t elements = std::max(1u, member.elements);
        for (uint32_t i = 0; i < elements * vectors; ++i, ++reg) {
            bf2fx::Uniform u;
            u.kind = member.type;
            u.index = offset + d.Offset + i * 16;
            u.count = width * 4;
            u.constant = reg;
            u.name = name;
            out.push_back(u);
        }
    }
    return true;
}

} // namespace

bool Sm5Backend::reflect(bf2fx::Shader& shader, const std::vector<bf2fx::SamplerSlot>&, std::string& error)
{
    Microsoft::WRL::ComPtr<ID3D11ShaderReflection> reflection;
    D3D11_SHADER_DESC desc;
    if (FAILED(D3DReflect(shader.bytecode.data(), shader.bytecode.size(), IID_ID3D11ShaderReflection,
                          reinterpret_cast<void**>(reflection.GetAddressOf()))) ||
        FAILED(reflection->GetDesc(&desc))) {
        error = "reflection failed";
        return false;
    }
    for (UINT i = 0; i < desc.BoundResources; ++i) {
        D3D11_SHADER_INPUT_BIND_DESC bind;
        if (FAILED(reflection->GetResourceBindingDesc(i, &bind)) || bind.Type != D3D_SIT_SAMPLER) continue;
        const std::string name = bind.Name;
        if (name.compare(0, 5, "bf2_s") == 0 || name.compare(0, 5, "bf2_t") == 0) continue; // asm blocks: by stage
        // the sampler register is the D3D9 stage; the texture register may differ and is read from the blob at bind
        bf2fx::Binding b;
        b.type.name = name;
        b.set = 3;
        b.index = bind.BindPoint;
        b.count = 1;
        shader.bindings.push_back(b);
    }
    uint32_t next = 0;
    for (UINT i = 0; i < desc.ConstantBuffers; ++i) {
        ID3D11ShaderReflectionConstantBuffer* buffer = reflection->GetConstantBufferByIndex(i);
        D3D11_SHADER_BUFFER_DESC bd;
        if (FAILED(buffer->GetDesc(&bd)) || std::strcmp(bd.Name, "$Globals") != 0) continue;
        for (UINT v = 0; v < bd.Variables; ++v) {
            ID3D11ShaderReflectionVariable* variable = buffer->GetVariableByIndex(v);
            D3D11_SHADER_VARIABLE_DESC vd;
            if (FAILED(variable->GetDesc(&vd)) || !(vd.uFlags & D3D_SVF_USED)) continue;
            bf2fx::Binding b;
            if (!describe(variable->GetType(), vd.Name, b.type, 0)) {
                error = std::string("unsupported constant ") + vd.Name;
                return false;
            }
            b.set = 2;
            b.index = next;
            if (b.type.cls == D3D_SVC_STRUCT) {
                uint32_t reg = next;
                const uint32_t elements = std::max(1u, b.type.elements);
                // elements of a struct array are 16 byte aligned
                const uint32_t stride = elements > 1 ? (vd.Size + 15) / elements / 16 * 16 : 0;
                for (uint32_t e = 0; e < elements; ++e) {
                    if (!structUniforms(variable->GetType(), b.type, vd.StartOffset + e * stride, reg, vd.Name,
                                        shader.uniforms)) {
                        error = std::string("unsupported struct constant ") + vd.Name;
                        return false;
                    }
                }
                b.count = reg - next;
                next = reg;
                shader.bindings.push_back(b);
                continue;
            }
            b.count = (vd.Size + 15) / 16;
            next += b.count;
            shader.bindings.push_back(b);
            bf2fx::Uniform u;
            u.kind = b.type.type;
            u.index = vd.StartOffset;
            u.count = vd.Size;
            u.constant = b.index;
            u.name = vd.Name;
            shader.uniforms.push_back(u);
        }
    }
    return true;
}

bool buildInstancedVertex(const PixelSource& source, const bf2fx::Bytes& original, const std::vector<uint32_t>& diffRows, InstanceVariant& out, std::string& error)
{
    if (!source.text || !source.job.asmText.empty()) { error = "no effect source"; return false; }
    Microsoft::WRL::ComPtr<ID3D11ShaderReflection> reflection;
    D3D11_SHADER_DESC desc;
    if (FAILED(D3DReflect(original.data(), original.size(), IID_ID3D11ShaderReflection, reinterpret_cast<void**>(reflection.GetAddressOf()))) || FAILED(reflection->GetDesc(&desc))) {
        error = "reflection failed";
        return false;
    }
    ID3D11ShaderReflectionConstantBuffer* globals = nullptr;
    D3D11_SHADER_BUFFER_DESC bd = {};
    for (UINT i = 0; i < desc.ConstantBuffers; ++i) {   // by name: the first buffer is not always $Globals
        ID3D11ShaderReflectionConstantBuffer* b = reflection->GetConstantBufferByIndex(i);
        D3D11_SHADER_BUFFER_DESC d;
        if (SUCCEEDED(b->GetDesc(&d)) && std::strcmp(d.Name, "$Globals") == 0) { globals = b; bd = d; }
        else if (SUCCEEDED(b->GetDesc(&d)) && std::strcmp(d.Name, "OBF2Inst") == 0) { error = "shader already instanced"; return false; }
    }
    if (!globals) { error = "no $Globals"; return false; }
    struct Affected { std::string name; uint32_t offset, firstRow, registers, cls, rows, columns; };
    std::vector<Affected> affected;
    std::vector<uint32_t> stored;
    auto isDiff = [&](uint32_t row) { return std::find(diffRows.begin(), diffRows.end(), row) != diffRows.end(); };
    for (UINT v = 0; v < bd.Variables; ++v) {
        ID3D11ShaderReflectionVariable* variable = globals->GetVariableByIndex(v);
        D3D11_SHADER_VARIABLE_DESC vd;
        if (FAILED(variable->GetDesc(&vd)) || !(vd.uFlags & D3D_SVF_USED)) continue;
        bool touches = false;
        for (uint32_t row = vd.StartOffset / 16; row <= (vd.StartOffset + std::max(1u, vd.Size) - 1) / 16; ++row) touches = touches || isDiff(row);
        if (!touches) continue;
        D3D11_SHADER_TYPE_DESC td;
        if (FAILED(variable->GetType()->GetDesc(&td))) { error = "type of " + std::string(vd.Name); return false; }
        if (td.Type != D3D_SVT_FLOAT || td.Elements != 0 || td.Class > D3D_SVC_MATRIX_COLUMNS) { error = "unsupported type of " + std::string(vd.Name); return false; }
        Affected a;
        a.name = vd.Name;
        a.offset = vd.StartOffset;
        a.firstRow = vd.StartOffset / 16;
        a.cls = td.Class;
        a.rows = td.Rows;
        a.columns = td.Columns;
        if (td.Class == D3D_SVC_SCALAR || td.Class == D3D_SVC_VECTOR) {
            a.registers = 1;
            if ((vd.StartOffset % 16) / 4 + td.Columns > 4) { error = "vector over a row: " + a.name; return false; }
        } else {
            if (vd.StartOffset % 16 || td.Rows < 2 || td.Columns < 2) { error = "matrix layout of " + a.name; return false; }
            a.registers = td.Class == D3D_SVC_MATRIX_COLUMNS ? td.Columns : td.Rows;
        }
        for (uint32_t r = 0; r < a.registers; ++r) stored.push_back(a.firstRow + r);
        affected.push_back(a);
    }
    if (affected.empty()) { error = "no used constant differs"; return false; }
    std::sort(stored.begin(), stored.end());
    stored.erase(std::unique(stored.begin(), stored.end()), stored.end());
    const uint32_t K = static_cast<uint32_t>(stored.size());
    if (K > 32) { error = "more than 32 rows differ"; return false; }
    const uint32_t maxInstances = std::min<uint32_t>(64, 4096 / K);   // 64: the backend fills the whole declared buffer per draw
    auto slot = [&](uint32_t row) { return static_cast<uint32_t>(std::find(stored.begin(), stored.end(), row) - stored.begin()); };
    auto row = [&](uint32_t r) { return "bf2_inst[bf2_base + " + std::to_string(slot(r)) + "u]"; };
    static const char* const lane = "xyzw";
    std::string assigns;
    for (const Affected& a : affected) {
        if (a.cls == D3D_SVC_SCALAR || a.cls == D3D_SVC_VECTOR) {
            std::string swizzle;
            for (uint32_t c = 0; c < a.columns; ++c) swizzle += lane[(a.offset % 16) / 4 + c];
            assigns += "    " + a.name + " = " + row(a.firstRow) + "." + swizzle + ";\n";
            continue;
        }
        const bool columns = a.cls == D3D_SVC_MATRIX_COLUMNS;
        const uint32_t width = columns ? a.rows : a.columns;   // floats per register
        std::string swizzle;
        for (uint32_t c = 0; c < width; ++c) swizzle += lane[c];
        std::string list;
        for (uint32_t r = 0; r < a.registers; ++r) list += (r ? ", " : "") + row(a.firstRow + r) + "." + swizzle;
        const std::string registersType = "float" + std::to_string(a.registers) + "x" + std::to_string(width);   // the registers as rows
        assigns += "    " + a.name + " = " + (columns ? "transpose(" + registersType + "(" + list + "))" : registersType + "(" + list + ")") + ";\n";
    }
    // the entry's parameters, as FxBuild::shaderJob makes them
    bf2fx::src::Effect effect;
    bf2fx::src::Error parseError;
    if (!bf2fx::src::parse(*source.text, effect, parseError)) { error = "parse: " + parseError.message; return false; }
    const bf2fx::src::Function* fn = effect.findFunction(source.job.function);
    if (!fn) { error = "unknown function " + source.job.function; return false; }
    std::string params, call;
    for (const bf2fx::src::Param& p : fn->params) {
        if (p.uniform()) continue;
        if (!params.empty()) { params += ", "; call += ", "; }
        params += source.text->substr(p.begin, p.end - p.begin);
        call += p.name;
    }
    std::string retType = source.text->substr(fn->begin, fn->nameBegin - fn->begin);
    for (const char* m : { "inline ", "static " }) { size_t at; while ((at = retType.find(m)) != std::string::npos) retType.erase(at, std::strlen(m)); }
    const bool isVoid = fn->returns.base == bf2fx::src::Base::Void;
    std::string wrapper = "\ncbuffer OBF2Inst : register(b3) { float4 bf2_inst[" + std::to_string(K * maxInstances) + "]; };\n";
    wrapper += retType + " bf2_vs_inst(" + params + (params.empty() ? "" : ", ") + "uint bf2_id : SV_InstanceID)" + (fn->semantic.empty() ? "" : " : " + fn->semantic) + "\n{\n";
    wrapper += "    uint bf2_base = bf2_id * " + std::to_string(K) + "u;\n" + assigns;
    wrapper += std::string("    ") + (isVoid ? "" : "return ") + source.job.entry + "(" + call + ");\n}\n";
    if (!compileSm5(kD3d9Math + *source.text + source.job.wrapper + wrapper, "bf2_vs_inst", bf2fx::VertexShader, out.code, error)) return false;
    out.rows = stored;
    out.maxInstances = maxInstances;
    return true;
}

std::vector<uint8_t> packConstantBuffer(const bf2fx::Shader& shader, const std::vector<float>& registers)
{
    std::vector<uint8_t> out;
    packConstantBuffer(shader, registers, out);
    return out;
}

uint32_t constantBufferSize(const bf2fx::Shader& shader)
{
    uint32_t size = 0;
    for (const bf2fx::Uniform& u : shader.uniforms) size = std::max(size, u.index + u.count);
    return (size + 15) & ~15u;
}

void packConstantBuffer(const bf2fx::Shader& shader, const std::vector<float>& registers, std::vector<uint8_t>& out)
{
    out.assign(constantBufferSize(shader), 0);
    packConstantBufferInto(shader, registers, out.data());
}

// Writes constantBufferSize(shader) bytes at `out` (zero-filled first). BF2_DX_FRAMEMEM: `out` is memory of the draw thread's job arena.
void packConstantBufferInto(const bf2fx::Shader& shader, const std::vector<float>& registers, uint8_t* out)
{
    std::memset(out, 0, constantBufferSize(shader));
    for (const bf2fx::Uniform& u : shader.uniforms) {
        if (u.kind == bf2fx::Float) {   // [CHOSEN, not recovered] one copy per float uniform (the loop below does it 4 bytes at a time); same bytes, same clamp at the end of the register file
            const size_t first = static_cast<size_t>(u.constant) * 4;
            if (first >= registers.size()) continue;
            const size_t bytes = std::min<size_t>(static_cast<size_t>(u.count) & ~3u, (registers.size() - first) * 4);
            std::memcpy(out + u.index, &registers[first], bytes);
            continue;
        }
        for (uint32_t at = 0; at + 4 <= u.count; at += 4) {
            const size_t source = static_cast<size_t>(u.constant) * 4 + at / 4;
            if (source >= registers.size()) break;
            uint32_t bits;
            if (u.kind == bf2fx::Float) {
                std::memcpy(&bits, &registers[source], 4);
            } else if (u.kind == bf2fx::Bool) {
                bits = registers[source] != 0.0f;
            } else {
                bits = static_cast<uint32_t>(static_cast<int32_t>(registers[source]));
            }
            std::memcpy(out + u.index + at, &bits, 4);
        }
    }
}

} // namespace bf2gfx11
