#ifndef BF2_RENDDX9_MODERNTEXTURES_H
#define BF2_RENDDX9_MODERNTEXTURES_H

// [CHOSEN, not recovered] Textures in the formats BC4, BC5, BC6H and BC7 (Platform/Gfx/BlockFormats.h), for the DX11 and DX12 renderer.
//
// A texture file can have one of these formats itself; then Direct3D 9 cannot show it. So a mod can also put a second file beside the first, <texture>_dx12.dds. DX11 and DX12
// take the second file, Direct3D 9 goes on with the first one. openbf2.gfx.dx12Textures 0 = the second files are not used.

#include "../Platform/Gfx/BlockFormats.h"
#include "../Platform/Gfx11/Switch.h"
#include <atomic>
#include <string>

namespace dice {
namespace hfe {
namespace dx9rend {
namespace moderntextures {

inline std::atomic<bool>& setting()
{
    static std::atomic<bool> on(true);
    return on;
}

// The name of the second file for a file that was found. Empty = there can be none.
inline std::string nameBeside(const std::string& path)
{
    static const char kEnd[] = "_dx12";
    if (!setting().load(std::memory_order_relaxed) || !::bf2gfx11::active())
        return std::string();
    const std::string::size_type dot = path.find_last_of("./\\");
    const std::string base = dot != std::string::npos && path[dot] == '.' ? path.substr(0, dot) : path;
    const std::string::size_type length = sizeof(kEnd) - 1;
    if (base.empty() || (base.size() >= length && base.compare(base.size() - length, length, kEnd) == 0))
        return std::string();
    return base + kEnd + ".dds";
}

// Reasons why a file with the longer DDS header cannot be used, null = it can. Needs the first bf2blocks::LongHeader bytes.
inline const char* refusal(const unsigned char* header)
{
    if (!::bf2gfx11::active())
        return "Direct3D 9 cannot show this file (DDS with a DX10 header). Start with DX11 or DX12, or save it as DXT1 or DXT5";
    if (!bf2blocks::readDx10(header).format)
        return "this DXGI format is not supported. Save it as BC7, BC5, BC4, BC6H or DXT";
    return 0;
}

} // namespace moderntextures
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif
