// [CHOSEN, not recovered] openbf2.gfx.enhanced.manyLights: which lights reach which tile of the picture. Built 2026-12-23 (x64), this form not yet seen in the game.
//
// The ball of each light is tested against the four sides of the tile. A rectangle round the light on the screen would be too large for most lights and too small for one far from the middle.
// The compute shader tools/gfx11/enhanced-shaders/openbf2_lighttiles.hlsl does the same test. Change both together.
#pragma once
#include "../Platform/Gfx11/d9/D9LightList.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace dice { namespace hfe { namespace geom {

namespace enhancedtiles {
// One side of a tile in the world: value() is the distance in metres, 0 or more inside.
struct Side
{
    float x, y, z, w;
    float value(const float* p) const { return x * p[0] + y * p[1] + z * p[2] + w; }
};
// a * first + b * second for two rows of the matrix, with a normal of length 1
inline Side side(float a, const float* first, float b, const float* second)
{
    Side s = { a * first[0] + b * second[0], a * first[1] + b * second[1], a * first[2] + b * second[2], a * first[3] + b * second[3] };
    const float scale = 1.0f / std::max(std::sqrt(s.x * s.x + s.y * s.y + s.z * s.z), 1e-12f);
    s.x *= scale; s.y *= scale; s.z *= scale; s.w *= scale;
    return s;
}
}

// Fills the masks of `data`, which comes from packTextureData with the same frame.
inline void enhancedLightTiles(const ::bf2gfx11::lights::Frame& frame, ::bf2gfx11::lights::TextureData& data)
{
    using namespace enhancedtiles;
    const std::uint32_t tilesX = data.tilesX, tilesY = data.tilesY;
    const float width = static_cast<float>(frame.viewWidth), height = static_cast<float>(frame.viewHeight), pixels = static_cast<float>(data.tilePixels);
    const float* const rowX = frame.viewProj;
    const float* const rowY = frame.viewProj + 4;
    const float* const rowW = frame.viewProj + 12;
    // The sides of the columns and rows of tiles, with one pixel more on each side, so that rounding never drops a light. y runs down on the screen and up in clip space.
    std::vector<Side> left(tilesX), right(tilesX), top(tilesY), bottom(tilesY);
    for (std::uint32_t x = 0; x < tilesX; ++x)
    {
        left[x] = side(1.0f, rowX, -((x * pixels - 1.0f) / width * 2.0f - 1.0f), rowW);
        right[x] = side(-1.0f, rowX, ((x + 1) * pixels + 1.0f) / width * 2.0f - 1.0f, rowW);
    }
    for (std::uint32_t y = 0; y < tilesY; ++y)
    {
        top[y] = side(-1.0f, rowY, -((y * pixels - 1.0f) / height * 2.0f - 1.0f), rowW);
        bottom[y] = side(1.0f, rowY, ((y + 1) * pixels + 1.0f) / height * 2.0f - 1.0f, rowW);
    }
    const Side front = side(1.0f, rowW, 0.0f, rowW);
    std::vector<unsigned char> column(tilesX);
    for (std::uint32_t i = 0; i < data.lightCount; ++i)
    {
        const float* const p = frame.lights[i].position;
        const float reach = -1.001f * frame.range[i];
        if (front.value(p) < reach) continue;
        for (std::uint32_t x = 0; x < tilesX; ++x) column[x] = left[x].value(p) >= reach && right[x].value(p) >= reach;
        for (std::uint32_t y = 0; y < tilesY; ++y)
        {
            if (top[y].value(p) < reach || bottom[y].value(p) < reach) continue;
            for (std::uint32_t x = 0; x < tilesX; ++x)
                if (column[x]) data.chunk(x, y, i) += static_cast<float>(1u << (i % 16));           // each light comes once, so adding sets its bit
        }
    }
}

} } }
