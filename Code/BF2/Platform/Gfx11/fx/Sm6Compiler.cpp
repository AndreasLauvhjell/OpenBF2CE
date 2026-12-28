// [CHOSEN, not recovered] See Sm6Compiler.h.
// Needs <dxcapi.h> (Windows SDK 10.0.20348 or newer). Nothing links against dxcompiler.lib.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "Sm6Compiler.h"
#include <windows.h>
#include <d3d12shader.h>
#include <dxcapi.h>
#include <wrl/client.h>
#include <cstdio>
#include <mutex>

namespace bf2gfx11 {
namespace {

using Microsoft::WRL::ComPtr;

struct Dxc {
    DxcCreateInstanceProc create = nullptr;
    std::string version;
    bool ok = false;
};

// Beside the program of the game and nowhere else, as the library of FSR 4 (upscale/Fsr4.cpp). It stays loaded.
HMODULE beside(const wchar_t* name)
{
    wchar_t path[1024];
    const DWORD length = GetModuleFileNameW(nullptr, path, 1024);
    if (!length || length >= 1024) return nullptr;
    std::wstring file(path, length);
    file = file.substr(0, file.find_last_of(L"\\/") + 1) + name;
    return LoadLibraryExW(file.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
}

const Dxc& dxc()
{
    static Dxc& d = *new Dxc;           // never destroyed: a thread may still compile while the process ends
    static std::once_flag once;
    std::call_once(once, [] {
        // dxil.dll first: the compiler signs through it
        const HMODULE signs = beside(L"dxil.dll"), compiles = beside(L"dxcompiler.dll");
        if (!signs || !compiles) {
            std::fprintf(stderr, "bf2sm6: no %s beside the game: shader model 5 stays\n", signs ? "dxcompiler.dll" : "dxil.dll");
            return;
        }
        d.create = reinterpret_cast<DxcCreateInstanceProc>(reinterpret_cast<void*>(GetProcAddress(compiles, "DxcCreateInstance")));
        ComPtr<IDxcCompiler3> compiler;
        if (!d.create || FAILED(d.create(CLSID_DxcCompiler, __uuidof(IDxcCompiler3), reinterpret_cast<void**>(compiler.GetAddressOf())))) {
            std::fprintf(stderr, "bf2sm6: dxcompiler.dll does not start: shader model 5 stays\n");
            return;
        }
        ComPtr<IDxcVersionInfo> info;
        UINT32 high = 0, low = 0;
        if (SUCCEEDED(compiler.As(&info)) && info) info->GetVersion(&high, &low);
        d.version = std::to_string(high) + "." + std::to_string(low);
        ComPtr<IDxcVersionInfo2> more;
        UINT32 commits = 0;
        char* hash = nullptr;
        if (SUCCEEDED(compiler.As(&more)) && more && SUCCEEDED(more->GetCommitInfo(&commits, &hash))) {
            d.version += "." + std::to_string(commits);
            CoTaskMemFree(hash);
        }
        d.ok = true;
        std::fprintf(stderr, "bf2sm6: dxcompiler.dll %s\n", d.version.c_str());
    });
    return d;
}

// A compiler object belongs to one thread.
struct Tools { ComPtr<IDxcCompiler3> compiler; ComPtr<IDxcUtils> utils; };
Tools* tools()
{
    static thread_local Tools t;
    const Dxc& d = dxc();
    if (!d.ok) return nullptr;
    if (!t.compiler && FAILED(d.create(CLSID_DxcCompiler, __uuidof(IDxcCompiler3), reinterpret_cast<void**>(t.compiler.GetAddressOf())))) return nullptr;
    if (!t.utils && FAILED(d.create(CLSID_DxcUtils, __uuidof(IDxcUtils), reinterpret_cast<void**>(t.utils.GetAddressOf())))) return nullptr;
    return &t;
}

std::wstring widen(const std::string& s) { return std::wstring(s.begin(), s.end()); } // ASCII only (names, defines)

} // namespace

bool sm6Compiler() { return dxc().ok; }
const std::string& sm6CompilerVersion() { return dxc().version; }

const char* sm6Profile(Sm6Stage stage, int minor)
{
    static const char* const table[6][9] = {
        { "vs_6_0", "vs_6_1", "vs_6_2", "vs_6_3", "vs_6_4", "vs_6_5", "vs_6_6", "vs_6_7", "vs_6_8" },
        { "ps_6_0", "ps_6_1", "ps_6_2", "ps_6_3", "ps_6_4", "ps_6_5", "ps_6_6", "ps_6_7", "ps_6_8" },
        { "cs_6_0", "cs_6_1", "cs_6_2", "cs_6_3", "cs_6_4", "cs_6_5", "cs_6_6", "cs_6_7", "cs_6_8" },
        { "ms_6_5", "ms_6_5", "ms_6_5", "ms_6_5", "ms_6_5", "ms_6_5", "ms_6_6", "ms_6_7", "ms_6_8" },
        { "as_6_5", "as_6_5", "as_6_5", "as_6_5", "as_6_5", "as_6_5", "as_6_6", "as_6_7", "as_6_8" },
        { "lib_6_3", "lib_6_3", "lib_6_3", "lib_6_3", "lib_6_4", "lib_6_5", "lib_6_6", "lib_6_7", "lib_6_8" } };
    if (minor < 0) minor = 0;
    if (minor > 8) minor = 8;
    return table[static_cast<int>(stage)][minor];
}

bool compileSm6(const std::string& source, const std::string& entry, Sm6Stage stage, int minor, const std::vector<std::string>& defines, bool strict, std::vector<uint8_t>& dxil, std::string& error)
{
    error.clear();
    Tools* const t = tools();
    if (!t) { error = "no dxcompiler.dll"; return false; }
    // -HV 2018: the language of the effects ("a ? b : c" and && on vectors). return-type: a function that ends without a return is an error for DXC and a warning for d3dcompiler.
    std::vector<std::wstring> keep = { L"-E", widen(entry), L"-T", widen(sm6Profile(stage, minor)), L"-HV", L"2018", L"-Wno-return-type", L"-no-warnings", L"-O3" };
    if (strict) keep.push_back(L"-Gis");
    for (const std::string& define : defines) { keep.push_back(L"-D"); keep.push_back(widen(define)); }
    std::vector<LPCWSTR> arguments;
    for (const std::wstring& a : keep) arguments.push_back(a.c_str());

    DxcBuffer buffer = {};
    buffer.Ptr = source.data();
    buffer.Size = source.size();
    buffer.Encoding = DXC_CP_UTF8;
    ComPtr<IDxcResult> result;
    const HRESULT hr = t->compiler->Compile(&buffer, arguments.data(), static_cast<UINT32>(arguments.size()), nullptr, __uuidof(IDxcResult), reinterpret_cast<void**>(result.GetAddressOf()));
    if (FAILED(hr) || !result) { error = "IDxcCompiler3::Compile failed"; return false; }

    ComPtr<IDxcBlobUtf8> log;
    if (SUCCEEDED(result->GetOutput(DXC_OUT_ERRORS, __uuidof(IDxcBlobUtf8), reinterpret_cast<void**>(log.GetAddressOf()), nullptr)) && log && log->GetStringLength() > 0)
        error.assign(log->GetStringPointer(), log->GetStringLength());
    HRESULT status = E_FAIL;
    result->GetStatus(&status);
    if (FAILED(status)) { if (error.empty()) error = "DXC compile failed"; return false; }

    ComPtr<IDxcBlob> blob;
    if (FAILED(result->GetOutput(DXC_OUT_OBJECT, __uuidof(IDxcBlob), reinterpret_cast<void**>(blob.GetAddressOf()), nullptr)) || !blob || blob->GetBufferSize() == 0) { error = "DXC returned no object"; return false; }
    const uint8_t* const begin = static_cast<const uint8_t*>(blob->GetBufferPointer());
    dxil.assign(begin, begin + blob->GetBufferSize());
    return true;
}

bool sm6Facts(const std::vector<uint8_t>& dxil, ShaderFacts& facts)
{
    Tools* const t = tools();
    if (!t || dxil.empty()) return false;
    DxcBuffer buffer = {};
    buffer.Ptr = dxil.data();
    buffer.Size = dxil.size();
    ComPtr<ID3D12ShaderReflection> reflection;
    if (FAILED(t->utils->CreateReflection(&buffer, __uuidof(ID3D12ShaderReflection), reinterpret_cast<void**>(reflection.GetAddressOf()))) || !reflection) return false;
    return readShaderFacts<D3D12_SHADER_DESC, D3D12_SHADER_INPUT_BIND_DESC, D3D12_SHADER_BUFFER_DESC, D3D12_SHADER_VARIABLE_DESC, D3D12_SIGNATURE_PARAMETER_DESC>(*reflection.Get(), facts);
}

} // namespace bf2gfx11
