// [CHOSEN, not recovered] See Sm6Compiler.h. Compiled 2026-12-22; no code calls it yet.
// Needs <dxcapi.h> (Windows SDK 10.0.20348 or newer). dxcompiler.dll and dxil.dll are loaded at run time, so the game
// starts without them; nothing links against dxcompiler.lib.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "Sm6Compiler.h"
#include "../EnhancedSwitches.h"
#include <windows.h>
#include <dxcapi.h>
#include <wrl/client.h>
#include <cstdio>
#include <mutex>

namespace bf2gfx11 {

namespace {

using Microsoft::WRL::ComPtr;

struct Dxc {
    HMODULE dll = nullptr;
    HMODULE dxil = nullptr;
    DxcCreateInstanceProc create = nullptr;
    ComPtr<IDxcUtils> utils;
    ComPtr<IDxcCompiler3> compiler;
    bool ok = false;
};

Dxc& dxc()
{
    static Dxc d;
    static std::once_flag once;
    std::call_once(once, [] {
        // dxil.dll first: DXC signs the container through it; unsigned DXIL is rejected by the D3D12 runtime.
        d.dxil = LoadLibraryW(L"dxil.dll");
        d.dll = LoadLibraryW(L"dxcompiler.dll");
        if (!d.dll || !d.dxil) {
            std::fprintf(stderr, "bf2sm6: dxcompiler.dll / dxil.dll not found next to the game; SM6 off\n");
            return;
        }
        d.create = reinterpret_cast<DxcCreateInstanceProc>(GetProcAddress(d.dll, "DxcCreateInstance"));
        if (!d.create || FAILED(d.create(CLSID_DxcUtils, IID_PPV_ARGS(d.utils.GetAddressOf()))) ||
            FAILED(d.create(CLSID_DxcCompiler, IID_PPV_ARGS(d.compiler.GetAddressOf())))) {
            std::fprintf(stderr, "bf2sm6: DxcCreateInstance failed; SM6 off\n");
            return;
        }
        d.ok = true;
    });
    return d;
}

std::wstring widen(const std::string& s) { return std::wstring(s.begin(), s.end()); } // ASCII only (names, defines)

} // namespace

bool sm6Available()
{
    if (!enhanced::settings().sm6.load(std::memory_order_relaxed)) return false;
    return dxc().ok;
}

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

bool compileSm6(const std::string& source, const std::string& entry, Sm6Stage stage, int minor,
                const std::vector<std::string>& defines, std::vector<uint8_t>& dxil, std::string& error)
{
    Dxc& d = dxc();
    if (!d.ok) { error = "SM6 unavailable (switch off or dxcompiler.dll missing)"; return false; }

    const std::wstring wEntry = widen(entry);
    const std::wstring wProfile = widen(sm6Profile(stage, minor));
    std::vector<std::wstring> keep;                     // storage for the argument strings
    keep.push_back(L"-E"); keep.push_back(wEntry);
    keep.push_back(L"-T"); keep.push_back(wProfile);
    keep.push_back(L"-Gis");                            // IEEE strictness, as the FXC path
    keep.push_back(L"-Zpr");                            // row-major matrices, as the FXC path (default there)
    keep.push_back(L"-O3");
    for (const std::string& def : defines) { keep.push_back(L"-D"); keep.push_back(widen(def)); }
    std::vector<LPCWSTR> args;
    for (const std::wstring& a : keep) args.push_back(a.c_str());

    DxcBuffer buffer = {};
    buffer.Ptr = source.data();
    buffer.Size = source.size();
    buffer.Encoding = DXC_CP_UTF8;

    ComPtr<IDxcResult> result;
    const HRESULT hr = d.compiler->Compile(&buffer, args.data(), static_cast<UINT32>(args.size()), nullptr,
                                           IID_PPV_ARGS(result.GetAddressOf()));
    if (FAILED(hr) || !result) { error = "IDxcCompiler3::Compile failed"; return false; }

    ComPtr<IDxcBlobUtf8> log;
    if (SUCCEEDED(result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(log.GetAddressOf()), nullptr)) && log &&
        log->GetStringLength() > 0)
        error.assign(log->GetStringPointer(), log->GetStringLength());

    HRESULT status = E_FAIL;
    result->GetStatus(&status);
    if (FAILED(status)) { if (error.empty()) error = "DXC compile failed"; return false; }

    ComPtr<IDxcBlob> blob;
    if (FAILED(result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(blob.GetAddressOf()), nullptr)) || !blob ||
        blob->GetBufferSize() == 0) { error = "DXC returned no object"; return false; }
    const uint8_t* begin = static_cast<const uint8_t*>(blob->GetBufferPointer());
    dxil.assign(begin, begin + blob->GetBufferSize());
    return true;
}

} // namespace bf2gfx11
