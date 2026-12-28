// [CHOSEN, not recovered] What Windows says about the light of a screen (openbf2.gfx.hdr). DXGI and the display settings of Windows, nothing of Direct3D 12.
#pragma once
#include "../Rhi.h"
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <cwchar>
#include <vector>

namespace bf2rhi {

// Draw thread. `monitor` is a HMONITOR.
class HdrScreen {
public:
    // The answer stays true until this says so: a screen was added or removed, or HDR was turned on or off in Windows.
    bool changed() const { return !factory_ || !factory_->IsCurrent(); }

    ScreenLight look(void* monitor)
    {
        ScreenLight out;
        factory_.Reset();       // one factory never learns of a change
        using Create = HRESULT(WINAPI*)(REFIID, void**);
        const HMODULE dxgi = GetModuleHandleA("dxgi.dll");
        const Create create = dxgi ? reinterpret_cast<Create>(GetProcAddress(dxgi, "CreateDXGIFactory1")) : nullptr;
        if (!create || FAILED(create(IID_PPV_ARGS(&factory_)))) return out;
        // all cards: in a laptop the screen can belong to another card than the one that draws
        Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
        for (UINT a = 0; SUCCEEDED(factory_->EnumAdapters1(a, adapter.ReleaseAndGetAddressOf())); ++a) {
            Microsoft::WRL::ComPtr<IDXGIOutput> output;
            for (UINT o = 0; SUCCEEDED(adapter->EnumOutputs(o, output.ReleaseAndGetAddressOf())); ++o) {
                Microsoft::WRL::ComPtr<IDXGIOutput6> output6;
                DXGI_OUTPUT_DESC1 d = {};
                if (FAILED(output.As(&output6)) || FAILED(output6->GetDesc1(&d)) || d.Monitor != static_cast<HMONITOR>(monitor)) continue;
                out.known = true;
                out.hdr = d.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
                out.brightest = d.MaxLuminance;
                out.white = out.hdr ? whiteOf(d.DeviceName) : 0.0f;
                return out;
            }
        }
        return out;
    }

private:
    // The brightness of white of normal programs on an HDR screen, in nits: the slider in the display settings of Windows. 0 = not known.
    static float whiteOf(const wchar_t* device)
    {
        UINT32 pathCount = 0, modeCount = 0;
        std::vector<DISPLAYCONFIG_PATH_INFO> paths;
        std::vector<DISPLAYCONFIG_MODE_INFO> modes;
        LONG result = ERROR_INSUFFICIENT_BUFFER;
        for (int i = 0; i < 4 && result == ERROR_INSUFFICIENT_BUFFER; ++i) {       // the number can grow between the two calls
            if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &pathCount, &modeCount) != ERROR_SUCCESS) return 0.0f;
            paths.resize(pathCount + 1);
            modes.resize(modeCount + 1);
            pathCount = static_cast<UINT32>(paths.size());
            modeCount = static_cast<UINT32>(modes.size());
            result = QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &pathCount, paths.data(), &modeCount, modes.data(), nullptr);
        }
        if (result != ERROR_SUCCESS) return 0.0f;
        for (UINT32 i = 0; i < pathCount; ++i) {
            DISPLAYCONFIG_SOURCE_DEVICE_NAME name = {};
            name.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
            name.header.size = sizeof name;
            name.header.adapterId = paths[i].sourceInfo.adapterId;
            name.header.id = paths[i].sourceInfo.id;
            if (DisplayConfigGetDeviceInfo(&name.header) != ERROR_SUCCESS || std::wcscmp(name.viewGdiDeviceName, device)) continue;
            // DISPLAYCONFIG_SDR_WHITE_LEVEL: declared here, older headers do not have it
            struct { DISPLAYCONFIG_DEVICE_INFO_HEADER header; ULONG level; } white = {};
            white.header.type = static_cast<DISPLAYCONFIG_DEVICE_INFO_TYPE>(11);
            white.header.size = sizeof white;
            white.header.adapterId = paths[i].targetInfo.adapterId;
            white.header.id = paths[i].targetInfo.id;
            if (DisplayConfigGetDeviceInfo(&white.header) == ERROR_SUCCESS) return white.level * 80.0f / 1000.0f;
        }
        return 0.0f;
    }

    Microsoft::WRL::ComPtr<IDXGIFactory1> factory_;
};

} // namespace bf2rhi
