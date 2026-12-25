// [CHOSEN, not recovered] See EnhancedMirrors.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedMirrors.h"
#include "EnhancedRealLight.h"
#include "EnhancedShaderRedirect.h"             // enhancedTierRealism
#include "XpLightManager.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../RendDX9/RendDX9Base.h"
#include "../RendDX9/Texture.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/EngineFile.h"
#include "../../RendDX9Abi/Frontier.h"          // logf
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace dice { namespace hfe { namespace geom {

extern LightManager* g_LightManager;            // ModuleGeom.cpp

namespace {

struct MirrorHead                               // the first 100 bytes of the file
{
    char magic[8];
    std::int32_t width, height;                 // of the texture
    std::int32_t cellsX, cellsZ;                // list of the places: one row for each cellsZ, 4 texels for each cell
    std::int32_t size, levels;                  // texels on a side of the sharpest picture; blurred ones after it
    std::int32_t blockX, blockY, perRow;        // room of one place in the texture, and places side by side
    std::int32_t places;
    float lowX, lowZ, cell, lowY;               // metres
    float toSun[3], sun[3], sky[3];             // the light that the pictures were made with
};
static_assert(sizeof(MirrorHead) == 100, "file format");
const int kTexel = 8;                           // four half floats
const int kList = 4;                            // places for each cell
const int kLevels = 5;                          // OpenBF2_LocalMirror.hlsli knows only this number

dx9rend::EngineTexture* g_texture = 0;          // draw thread only, like all below
MirrorHead g_head = {};
std::string g_name;                             // level that was looked for, also when it has no file
const void* g_sky = 0;
unsigned int g_counter = 0;

// A whole number 0..2047 as a half float
std::uint16_t halfOf(unsigned int number)
{
    if (!number) return 0;
    unsigned int power = 0;
    while (number >> (power + 1)) ++power;
    return static_cast<std::uint16_t>(((power + 15) << 10) | ((number << (10 - power)) & 1023u));
}

// For each cell, which of the cells round it and itself have the same picture in their lists: bit 4 + x + 3 z, one value for each of the four pictures, 0 = no picture. The shader needs it near the border of a cell
// (obf2MirrorKnown in OpenBF2_LocalMirror.hlsli) and compared the lists itself before, with 16 reads for each pixel.
std::vector<std::uint16_t> whoElseKnows(const MirrorHead& head, const std::vector<unsigned char>& data)
{
    std::vector<std::uint16_t> known(static_cast<std::size_t>(head.width) * 4 * static_cast<std::size_t>(head.cellsZ), 0);
    const auto number = [&](int x, int z, int i) {
        std::uint16_t half;                     // no picture = below 0: the highest bit is set
        std::memcpy(&half, data.data() + (static_cast<std::size_t>(z) * static_cast<std::size_t>(head.width) + static_cast<std::size_t>(x * kList + i)) * kTexel + 6, sizeof(half));
        return half;
    };
    for (int z = 0; z < head.cellsZ; ++z)
        for (int x = 0; x < head.cellsX; ++x)
            for (int i = 0; i < kList; ++i)
            {
                const std::uint16_t own = number(x, z, i);
                if (own & 0x8000u) continue;
                unsigned int bits = 0;
                for (int dz = -1; dz <= 1; ++dz)
                    for (int dx = -1; dx <= 1; ++dx)
                    {
                        if (x + dx < 0 || z + dz < 0 || x + dx >= head.cellsX || z + dz >= head.cellsZ) continue;
                        for (int j = 0; j < kList; ++j)
                            if (number(x + dx, z + dz, j) == own) bits |= 1u << (4 + dx + 3 * dz);
                    }
                known[(static_cast<std::size_t>(z) * static_cast<std::size_t>(head.width) + static_cast<std::size_t>(x)) * 4 + static_cast<std::size_t>(i)] = halfOf(bits);
            }
    return known;
}

// 0 when the file fits, else the reason for the log. `found` tells apart a level without a file, which is no fault.
const char* readMirrors(const std::string& path, const float* light, bool& found)
{
    ::renddx9abi::EngineStream stream;
    found = stream.open(path, 2, 0, 0);
    if (!found) return "no file";
    MirrorHead head;
    const int size = stream.getSize();
    if (size < static_cast<int>(sizeof(head)) || stream.read(&head, sizeof(head)) != sizeof(head) || std::memcmp(head.magic, "MIRROR01", 8) != 0) return "not a file of mirror pictures";
    if (head.width < 64 || head.height < 64 || head.width > 16384 || head.height > 16384 || head.cellsX < 1 || head.cellsZ < 1 || head.cellsX > head.width / kList || head.cellsZ > head.height ||
        head.size < 32 || head.size > 1024 || (head.size & (head.size - 1)) != 0 || head.levels != kLevels || head.places < 1 || head.places > 2048 || head.perRow < 1 || head.perRow > 512) return "bad size";
    int column = 0;                             // the blurred pictures stand on each other, right of the sharp one
    for (int i = 1; i < kLevels; ++i) column += (head.size >> i) + 2;
    if (head.blockX < head.size + 2 + head.size / 2 + 2 || head.blockY < (std::max)(head.size + 2, column) || head.blockX > 4096 || head.blockY > 4096 || head.perRow * head.blockX > head.width ||
        head.cellsZ + (head.places + head.perRow - 1) / head.perRow * head.blockY > head.height || head.height + head.cellsZ > 16384) return "bad size";
    const std::size_t row = static_cast<std::size_t>(head.width) * kTexel, bytes = row * static_cast<std::size_t>(head.height);
    if (static_cast<unsigned long long>(size) != sizeof(head) + static_cast<unsigned long long>(bytes)) return "cut off";
    const float* const numbers = &head.lowX;
    for (std::size_t i = 0; i < (sizeof(MirrorHead) - offsetof(MirrorHead, lowX)) / sizeof(float); ++i)
        if (!std::isfinite(numbers[i])) return "bad numbers";
    if (head.cell < 1.0f || !(head.sun[0] > 0.0f && head.sun[1] > 0.0f && head.sun[2] > 0.0f)) return "bad numbers";
    if (head.toSun[0] * light[24] + head.toSun[1] * light[25] + head.toSun[2] * light[26] < 0.995f) return "made for another sun";
    std::vector<unsigned char> data(bytes);
    if (stream.read(data.data(), static_cast<unsigned int>(bytes)) != bytes) return "cut off";

    const int managed = dx9rend::textureManagerSwapManaged(0);
    g_texture = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(head.width, head.height + head.cellsZ, D3DFMT_A16B16G16R16F, 1, D3DUSAGE_DYNAMIC, 0));
    dx9rend::textureManagerSwapManaged(managed);
    IDirect3DTexture9* const target = g_texture ? static_cast<IDirect3DTexture9*>(g_texture->baseTexture) : 0;
    D3DLOCKED_RECT rect;
    if (!target || FAILED(target->LockRect(0, &rect, 0, D3DLOCK_DISCARD))) return "no texture";
    for (int y = 0; y < head.height; ++y)
        std::memcpy(static_cast<unsigned char*>(rect.pBits) + static_cast<std::ptrdiff_t>(y) * rect.Pitch, data.data() + static_cast<std::size_t>(y) * row, row);
    const std::vector<std::uint16_t> known = whoElseKnows(head, data);
    for (int z = 0; z < head.cellsZ; ++z)       // below the pictures
        std::memcpy(static_cast<unsigned char*>(rect.pBits) + static_cast<std::ptrdiff_t>(head.height + z) * rect.Pitch, known.data() + static_cast<std::size_t>(z) * static_cast<std::size_t>(head.width) * 4, row);
    target->UnlockRect(0);
    g_head = head;
    return 0;
}

} // namespace

const dx9rend::EngineTexture* enhancedMirrors(const float* light, float (&values)[kMirrorFloats])
{
    std::fill(values, values + kMirrorFloats, 0.0f);
    const void* const sky = g_LightManager ? g_LightManager->getSkyLight() : 0;
    if (!sky || ::bf2gfx11::enhanced::get().localMirror.load(std::memory_order_relaxed) == 0 || enhancedTierRealism() == 0) return 0;
    if (sky != g_sky || (++g_counter & 63u) == 0)               // another level has another sun; its name costs a search
    {
        g_sky = sky;
        const std::string name = enhancedLevelName();
        if (name != g_name)
        {
            g_name = name;
            if (g_texture) dx9rend::textureReleaseRef(g_texture);
            const char* fault = 0;
            for (const char* const where : { "objects/mirrors/", "common/mirrors/" })
            {
                bool found = false;
                fault = readMirrors(where + name + ".mirrors", light, found);
                if (!fault || found) break;
            }
            if (fault && g_texture) dx9rend::textureReleaseRef(g_texture);
            ::renddx9abi::logf("[enhanced light] mirror pictures of %s: %s, %d place(s)", name.c_str(), fault ? fault : "read", fault ? 0 : static_cast<int>(g_head.places));
        }
    }
    if (!g_texture) return 0;
    values[0] = g_head.lowX; values[1] = g_head.lowZ; values[2] = 1.0f / g_head.cell; values[3] = static_cast<float>(g_head.height);       // the first row of whoElseKnows()
    values[4] = static_cast<float>(g_head.cellsX); values[5] = static_cast<float>(g_head.cellsZ); values[6] = 1.0f / static_cast<float>(g_head.width); values[7] = 1.0f / static_cast<float>(g_head.height + g_head.cellsZ);
    values[8] = static_cast<float>(g_head.size); values[9] = static_cast<float>(g_head.perRow); values[10] = static_cast<float>(g_head.blockX); values[11] = static_cast<float>(g_head.blockY);
    for (int i = 0; i < 3; ++i) values[12 + i] = light[i] / g_head.sun[i];      // the white balance: the file was made with the numbers of the study
    values[15] = g_head.lowY;
    values[16] = 2.0f - static_cast<float>((std::min)((std::max)(::bf2gfx11::enhanced::get().mirrorDetail.load(std::memory_order_relaxed), 0), 3));
    return g_texture;
}

} } }
#endif
