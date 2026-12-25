// [CHOSEN, not recovered] The graphics card that the DX11/DX12 renderer uses.
//
// DXGI lists the card first that the monitor hangs on. On most laptops that is the slow one in the processor (seen 2026-12-25: an Intel UHD 630 in place of
// the GTX 1060 beside it). The one with the most memory of its own is used here; with equal ones the first.
// BF2_GFX_ADAPTER=0, 1, 2 ... takes the card with that number in the list of DXGI.
#pragma once
#include <dxgi1_2.h>
#include <wrl/client.h>
#include <cstdlib>

namespace bf2rhi {

// Null when there is none; the caller then lets the system choose.
inline Microsoft::WRL::ComPtr<IDXGIAdapter> bestAdapter(IDXGIFactory1* factory)
{
    Microsoft::WRL::ComPtr<IDXGIAdapter1> best, next;
    if (const char* const number = std::getenv("BF2_GFX_ADAPTER"))
        if (*number >= '0' && *number <= '9' && SUCCEEDED(factory->EnumAdapters1(static_cast<UINT>(std::atoi(number)), &best))) return best;
    SIZE_T most = 0;
    for (UINT i = 0; SUCCEEDED(factory->EnumAdapters1(i, next.ReleaseAndGetAddressOf())); ++i) {
        DXGI_ADAPTER_DESC1 desc = {};
        if (FAILED(next->GetDesc1(&desc)) || (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) continue;
        if (best && desc.DedicatedVideoMemory <= most) continue;
        most = desc.DedicatedVideoMemory;
        best = next;
    }
    return best;
}

} // namespace bf2rhi
