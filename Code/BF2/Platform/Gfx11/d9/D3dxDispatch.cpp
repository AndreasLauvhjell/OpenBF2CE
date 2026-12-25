// [CHOSEN, not recovered] DX11 renderer: the D3DX functions that cannot work on the D3D9 layer with d3dx9_43.dll
// (they produce or read D3D9 shader byte code), and the rest of D3dx9_43.def, so that Direct3D 11 loads no
// d3dx9 DLL at all. The renderer's calls land here: with D3D9 they go on to
// d3dx9_25.dll or d3dx9_43.dll (d3dxGeneration), with D3D11 to the layer and the portable code of Platform/Gfx/Metal/D3DX*.cpp.
#include <atomic>
#include "D9Device.h"
#include "D9.h"
#include "D9Asm.h"
#include "../fx/Sm5Compiler.h"
#include "../Switch.h"
#include "../../../Core/DepthMode.h"   // BF2_DX_REVDEPTH
#include <cstdlib>
#include <cstring>

namespace bf2gfx11 {

namespace {

bool environmentSet(const char* name)
{
    char value[8] = {};
    const DWORD n = GetEnvironmentVariableA(name, value, sizeof value);
    return n == 1 && value[0] == '1';
}

bool wantsD3D12()
{
    static const bool on = environmentSet("BF2_GFX_DX12");
    return on;
}

} // namespace

bool active()
{
    static const bool on = wantsD3D12() || environmentSet("BF2_GFX_DX11");
    return on;
}

const char* rendererName()
{
    return !active() ? "dx9" : (wantsD3D12() ? "dx12" : "dx11");
}

namespace {

bool makeFolder(const std::string& path)
{
    CreateDirectoryA(path.c_str(), nullptr);
    const DWORD attributes = GetFileAttributesA(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

// The engine keeps paths as UTF-8; the store uses the code page of Windows. Empty when a character does not exist there.
std::string toCodePage(const char* utf8)
{
    wchar_t wide[MAX_PATH] = {};
    char path[MAX_PATH] = {};
    BOOL lost = FALSE;
    if (!MultiByteToWideChar(CP_UTF8, 0, utf8, -1, wide, MAX_PATH) ||
        !WideCharToMultiByte(CP_ACP, 0, wide, -1, path, MAX_PATH, nullptr, &lost) || lost)
        return std::string();
    return path;
}

// The store of compiled shaders. Its entries are named after the shader text, so mods and shader sets can share it.
void openShaderStore(const char* homeUtf8)
{
    const std::string home = homeUtf8 && *homeUtf8 ? toCodePage(homeUtf8) : std::string();
    std::string beside;                 // where it was before; still read
    char path[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameA(nullptr, path, sizeof path);
    if (length && length < sizeof path) {
        beside.assign(path, length);
        beside = beside.substr(0, beside.find_last_of("\\/")) + "\\" + rendererName() + "-shader-cache";
    }
    if (!home.empty()) {
        const std::string folder = home + "\\cache";
        if (makeFolder(home) && makeFolder(folder) && makeFolder(folder + "\\_shared") &&
            makeFolder(folder + "\\_shared\\" + rendererName())) {
            setShaderCache(folder + "\\_shared\\" + rendererName(), beside);
            return;
        }
    }
    if (!beside.empty()) setShaderCache(beside);
}

} // namespace

IDirect3D9* createDirect3D(unsigned sdkVersion, const char* home)
{
    if (active()) {
        const bool d3d12 = wantsD3D12();
        bf2d9::log("renderer: Direct3D %d", d3d12 ? 12 : 11);
        // [CHOSEN, not recovered] BF2_DX_REVDEPTH=1 (off by default): reversed float depth for the world, read once here, before any surface or projection exists (never for D3D9).
        { const char* const rev = std::getenv("BF2_DX_REVDEPTH"); bf2depth::setReversed(rev && rev[0] == '1'); if (bf2depth::reversed()) bf2d9::log("depth: reversed float (D32_FLOAT_S8X24)"); }
        openShaderStore(home);
        return bf2d9::createDirect3D9(environmentSet(d3d12 ? "BF2_GFX_DX12_DEBUG" : "BF2_GFX_DX11_DEBUG"), d3d12,
                                      d3d12 && environmentSet("BF2_GFX_DX12_GBV"));
    }
    return Direct3DCreate9(sdkVersion);
}

namespace {

// [CHOSEN, not recovered] The D3DX files of Direct3D 9, chosen once. The original game compiles the effects of meshes with d3dx9_24.dll, because the compiler of
// d3dx9_25.dll calls itself without end on some of them. So the old pair is used whole or not at all.
struct D3dxFiles {
    HMODULE     main = nullptr;         // d3dx9_25.dll or d3dx9_43.dll
    void*       compiler24 = nullptr;   // D3DXCreateEffectCompiler of d3dx9_24.dll, with the old pair only
    unsigned    generation = 0;
    std::string text;

    D3dxFiles()
    {
        if (active()) {
            text = "no D3DX file, the renderer compiles for itself";
            return;
        }
        char value[8] = {};
        const DWORD n = GetEnvironmentVariableA("BF2_DX9_D3DX", value, sizeof value);
        const bool wants43 = n == 2 && std::strcmp(value, "43") == 0;
        if (wants43 && (main = LoadLibraryA("d3dx9_43.dll")) != nullptr) {
            generation = 43;
            text = "d3dx9_43.dll with the compiler of d3dx9_31.dll (BF2_DX9_D3DX=43)";
            return;
        }
        const HMODULE old24 = LoadLibraryA("d3dx9_24.dll");
        const HMODULE old25 = LoadLibraryA("d3dx9_25.dll");
        compiler24 = old24 ? reinterpret_cast<void*>(GetProcAddress(old24, "D3DXCreateEffectCompiler")) : nullptr;
        if (compiler24 && old25) {
            main = old25;
            generation = 25;
            text = "d3dx9_25.dll and d3dx9_24.dll, as the original game";
            if (wants43) text += " (BF2_DX9_D3DX=43, but d3dx9_43.dll is missing)";
            return;
        }
        compiler24 = nullptr;
        main = LoadLibraryA("d3dx9_43.dll");
        generation = 43;
        text = std::string("d3dx9_43.dll with the compiler of d3dx9_31.dll, because ") +
               (old25 ? "d3dx9_24.dll" : old24 ? "d3dx9_25.dll" : "d3dx9_24.dll and d3dx9_25.dll") + " cannot be loaded";
    }
};

const D3dxFiles& d3dxFiles()
{
    static const D3dxFiles files;
    return files;
}

} // namespace

unsigned d3dxGeneration() { return d3dxFiles().generation; }
const char* d3dxGenerationText() { return d3dxFiles().text.c_str(); }
void* d3dx24CreateEffectCompiler() { return d3dxFiles().compiler24; }

} // namespace bf2gfx11

namespace {

template<class F> F d3dx(const char* name)
{
    const HMODULE dll = bf2gfx11::d3dxFiles().main;
    const F function = dll ? reinterpret_cast<F>(GetProcAddress(dll, name)) : nullptr;
    if (!function) {
        bf2d9::log("d3dx9_%u.dll: %s is missing", bf2gfx11::d3dxGeneration(), name);
        std::abort();
    }
    return function;
}
#define BF2_D3DX(name) d3dx<decltype(&name)>(#name)

class Buffer final : public ID3DXBuffer {
public:
    explicit Buffer(std::vector<uint8_t> b) : bytes_(std::move(b)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** out) override
    {
        if (out) *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG n = --references_;
        if (!n) delete this;
        return n;
    }
    void* STDMETHODCALLTYPE GetBufferPointer() override { return bytes_.data(); }
    DWORD STDMETHODCALLTYPE GetBufferSize() override { return static_cast<DWORD>(bytes_.size()); }

private:
    std::atomic<ULONG> references_{ 1 };
    std::vector<uint8_t> bytes_;
};

} // namespace

extern "C" {

HRESULT WINAPI D3DXCreateEffect(IDirect3DDevice9* device, LPCVOID source, UINT size, const D3DXMACRO* defines,
                                ID3DXInclude* include, DWORD flags, ID3DXEffectPool* pool, ID3DXEffect** effect,
                                ID3DXBuffer** errors)
{
    if (bf2gfx11::active())
        return bf2d9_D3DXCreateEffect(device, source, size, defines, include, flags, pool, effect, errors);
    return BF2_D3DX(D3DXCreateEffect)(device, source, size, defines, include, flags, pool, effect, errors);
}

HRESULT WINAPI D3DXCreateEffectPool(ID3DXEffectPool** pool)
{
    if (bf2gfx11::active()) return bf2d9_D3DXCreateEffectPool(pool);
    return BF2_D3DX(D3DXCreateEffectPool)(pool);
}

HRESULT WINAPI D3DXCreateEffectCompiler(LPCSTR source, UINT size, const D3DXMACRO* defines, ID3DXInclude* include,
                                        DWORD flags, ID3DXEffectCompiler** compiler, ID3DXBuffer** errors)
{
    if (bf2gfx11::active())
        return bf2d9_D3DXCreateEffectCompiler(source, size, defines, include, flags, compiler, errors);
    return BF2_D3DX(D3DXCreateEffectCompiler)(source, size, defines, include, flags, compiler, errors);
}

HRESULT WINAPI D3DXAssembleShader(LPCSTR source, UINT size, const D3DXMACRO* defines, LPD3DXINCLUDE include,
                                  DWORD flags, LPD3DXBUFFER* shader, LPD3DXBUFFER* errors)
{
    if (!bf2gfx11::active())
        return BF2_D3DX(D3DXAssembleShader)(source, size, defines, include, flags, shader, errors);
    if (shader) *shader = nullptr;
    if (errors) *errors = nullptr;
    if (!source || !shader) return D3DERR_INVALIDCALL;
    bf2fx::Bytes code;
    std::string error;
    if (!bf2d9::assembleShader(std::string(source, size), code, error)) {
        bf2d9::log("D3DXAssembleShader: %s", error.c_str());
        if (errors) *errors = new Buffer(std::vector<uint8_t>(error.c_str(), error.c_str() + error.size() + 1));
        return E_FAIL;
    }
    *shader = new Buffer(code);
    return D3D_OK;
}

DWORD WINAPI D3DXGetShaderVersion(const DWORD* function)
{
    if (!bf2gfx11::active()) return BF2_D3DX(D3DXGetShaderVersion)(function);
    bf2fx::Bytes code;
    std::shared_ptr<const bf2gfx11::PixelSource> source;
    if (!function || !bf2d9::findCompiled(function, code, source)) return 0;
    if (!source) return D3DVS_VERSION(3, 0); // vertex shaders keep no profile
    std::string p = source->job.profile; // ps_M_m
    // [CHOSEN, not recovered] An asm block of an effect has no profile; D3D9 reports the version named in its first token (ps_1_3 ...).
    // Answering ps_3_0 made the engine bind "Lights" instead of "Lights_1X" (doubled sun on leaves). BF2_DX_NOASMVERSION=1: the old answer.
    static const bool oldAnswer = std::getenv("BF2_DX_NOASMVERSION") != nullptr;
    if (p.size() < 6 && !oldAnswer) {
        const std::string& a = source->job.asmText;
        std::size_t i = 0;
        while (i < a.size() && (a[i] == ' ' || a[i] == '\t' || a[i] == '\r' || a[i] == '\n')) ++i;
        if (a.size() >= i + 6 && a.compare(i, 3, "ps_") == 0 && a[i + 4] == '_') p = a.substr(i, 6);
    }
    if (p.size() < 6) return D3DPS_VERSION(3, 0);
    return D3DPS_VERSION(p[3] - '0', p[5] >= '0' && p[5] <= '9' ? p[5] - '0' : 1);
}

HRESULT WINAPI D3DXDisassembleEffect(ID3DXEffect* effect, BOOL colour, ID3DXBuffer** out)
{
    if (!bf2gfx11::active()) return BF2_D3DX(D3DXDisassembleEffect)(effect, colour, out);
    if (out) *out = nullptr;
    bf2d9::log("D3DXDisassembleEffect is not available with Direct3D 11");
    return D3DERR_INVALIDCALL;
}

HRESULT WINAPI D3DXGetShaderConstantTable(const DWORD* function, ID3DXConstantTable** table)
{
    if (!bf2gfx11::active()) return BF2_D3DX(D3DXGetShaderConstantTable)(function, table);
    if (table) *table = nullptr;
    bf2d9::log("D3DXGetShaderConstantTable is not available with Direct3D 11");
    return D3DERR_INVALIDCALL;
}

#include "D3dxDispatch.inc"

} // extern "C"
