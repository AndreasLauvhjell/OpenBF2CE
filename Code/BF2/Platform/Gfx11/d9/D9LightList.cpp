// [CHOSEN, not recovered] See D9LightList.h. Built 2026-12-22 and run on one map, see docs/bf2ce/dx12-enhanced.md.
#include "D9LightList.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>
#include <cstdio>
#include "../EnhancedSwitches.h"

namespace bf2gfx11 {
namespace lights {

namespace {
std::mutex g_lock;
constexpr size_t kViewSlots = 4;
Frame g_frames[kViewSlots];
bool g_used[kViewSlots] = {};
} // namespace

void publish(Frame&& frame)
{
    if (frame.lights.size() > kMaxSceneLights) {
        frame.lights.resize(kMaxSceneLights);
        frame.range.resize(kMaxSceneLights);
        frame.shadow.resize(size_t(kMaxSceneLights) * 4);
    }
    std::lock_guard<std::mutex> guard(g_lock);
    size_t slot = kViewSlots, oldest = 0;
    for (size_t i = 0; i < kViewSlots; ++i) {
        if (g_used[i] && g_frames[i].viewWidth == frame.viewWidth && g_frames[i].viewHeight == frame.viewHeight) { slot = i; break; }
        if (!g_used[i]) { if (slot == kViewSlots) slot = i; }
        else if (g_frames[i].number < g_frames[oldest].number || !g_used[oldest]) oldest = i;
    }
    if (slot == kViewSlots) slot = oldest;
    g_frames[slot] = std::move(frame);
    g_used[slot] = true;
}

bool latestFor(uint32_t w, uint32_t h, Frame& out)
{
    std::lock_guard<std::mutex> guard(g_lock);
    for (size_t i = 0; i < kViewSlots; ++i)
        if (g_used[i] && g_frames[i].viewWidth == w && g_frames[i].viewHeight == h) { out = g_frames[i]; return true; }
    return false;
}

uint64_t latestNumberFor(uint32_t w, uint32_t h)
{
    std::lock_guard<std::mutex> guard(g_lock);
    for (size_t i = 0; i < kViewSlots; ++i)
        if (g_used[i] && g_frames[i].viewWidth == w && g_frames[i].viewHeight == h) return g_frames[i].number;
    return 0;
}

namespace {
struct Clip { float x, y, z, w; };
inline Clip transform(const float* m, const float* p)
{
    return { m[0] * p[0] + m[1] * p[1] + m[2] * p[2] + m[3], m[4] * p[0] + m[5] * p[1] + m[6] * p[2] + m[7],
             m[8] * p[0] + m[9] * p[1] + m[10] * p[2] + m[11], m[12] * p[0] + m[13] * p[1] + m[14] * p[2] + m[15] };
}
} // namespace

namespace {
struct TileRect { int32_t x0, y0, x1, y1; bool valid; };

// Screen rectangle per light, in tile units. Conservative: a world sphere of radius r around p is covered by a clip-space box
// of half size r * (scale of each axis row) / wMin at the sphere centre (wMin = nearest w the sphere reaches). A sphere that
// reaches the near plane covers the whole screen.
void projectRects(const Frame& frame, const View& view, uint32_t tilesX, uint32_t tilesY, std::vector<TileRect>& rects)
{
    rects.assign(frame.lights.size(), TileRect{ 0, 0, int32_t(tilesX) - 1, int32_t(tilesY) - 1, true });
    const float* m = view.viewProj;
    const float rowLenX = std::sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
    const float rowLenY = std::sqrt(m[4] * m[4] + m[5] * m[5] + m[6] * m[6]);
    const float rowLenW = std::sqrt(m[12] * m[12] + m[13] * m[13] + m[14] * m[14]);
    const float tile = static_cast<float>(view.tilePixels);
    for (size_t i = 0; i < frame.lights.size(); ++i) {
        const float r = frame.range[i];
        const Clip c = transform(m, frame.lights[i].position);
        TileRect rc = rects[i];
        const float wMin = c.w - r * rowLenW;
        if (wMin > view.nearPlane) {
            const float invW = 1.0f / c.w;
            const float cx = c.x * invW, cy = c.y * invW;
            const float hx = r * rowLenX / wMin, hy = r * rowLenY / wMin;
            const float x0 = (cx - hx) * 0.5f + 0.5f, x1 = (cx + hx) * 0.5f + 0.5f;
            const float y0 = 0.5f - (cy + hy) * 0.5f, y1 = 0.5f - (cy - hy) * 0.5f;
            if (x1 < 0.0f || y1 < 0.0f || x0 > 1.0f || y0 > 1.0f) rc.valid = false;
            else {
                rc.x0 = std::max(0, int32_t(std::floor(x0 * view.width / tile)));
                rc.x1 = std::min(int32_t(tilesX) - 1, int32_t(std::floor(x1 * view.width / tile)));
                rc.y0 = std::max(0, int32_t(std::floor(y0 * view.height / tile)));
                rc.y1 = std::min(int32_t(tilesY) - 1, int32_t(std::floor(y1 * view.height / tile)));
            }
        }
        rects[i] = rc;
    }
}
} // namespace

void binTiles(const Frame& frame, const View& view, TileGrid& grid)
{
    const uint32_t px = view.tilePixels ? view.tilePixels : kTilePixels;
    View v = view;
    v.tilePixels = px;
    grid.tilesX = (v.width + px - 1) / px;
    grid.tilesY = (v.height + px - 1) / px;
    const uint32_t tileCount = grid.tilesX * grid.tilesY;
    grid.overflowTiles = 0;
    grid.tileOffset.assign(tileCount + 1, 0);
    grid.indices.clear();
    if (tileCount == 0 || frame.lights.empty()) return;

    std::vector<TileRect> rects;
    projectRects(frame, v, grid.tilesX, grid.tilesY, rects);

    // Count per tile, prefix sum, fill. Light order is preserved inside a tile.
    std::vector<uint32_t> counts(tileCount, 0);
    for (const TileRect& rc : rects) {
        if (!rc.valid) continue;
        for (int32_t y = rc.y0; y <= rc.y1; ++y)
            for (int32_t x = rc.x0; x <= rc.x1; ++x) {
                uint32_t& n = counts[size_t(y) * grid.tilesX + size_t(x)];
                if (n < kMaxLightsPerTile) ++n;
            }
    }
    uint32_t sum = 0;
    for (uint32_t t = 0; t < tileCount; ++t) { grid.tileOffset[t] = sum; sum += counts[t]; }
    grid.tileOffset[tileCount] = sum;
    grid.indices.assign(sum, 0);
    std::vector<uint32_t> fill(tileCount, 0);
    for (size_t i = 0; i < rects.size(); ++i) {
        const TileRect& rc = rects[i];
        if (!rc.valid) continue;
        for (int32_t y = rc.y0; y <= rc.y1; ++y)
            for (int32_t x = rc.x0; x <= rc.x1; ++x) {
                const size_t t = size_t(y) * grid.tilesX + size_t(x);
                if (fill[t] < counts[t]) grid.indices[grid.tileOffset[t] + fill[t]++] = uint16_t(i);
                else if (fill[t] == counts[t] && counts[t] == kMaxLightsPerTile) { ++grid.overflowTiles; ++fill[t]; }
            }
    }
}

bool packTextureData(const Frame& frame, const View& view, TextureData& out)
{
    out = TextureData();
    if (view.width == 0 || view.height == 0) return false;
    // Tile size: a multiple of 8 pixels, 16 or more, so that the grid is not larger than the texture.
    uint32_t px = std::max((view.width + kTexMaxTilesX - 1) / kTexMaxTilesX, (view.height + kTexMaxTilesY - 1) / kTexMaxTilesY);
    px = std::max<uint32_t>(16, (px + 7) & ~7u);
    out.tilePixels = px;
    out.tilesX = (view.width + px - 1) / px;
    out.tilesY = (view.height + px - 1) / px;
    out.lightCount = static_cast<uint32_t>(std::min<size_t>(std::min(frame.lights.size(), frame.range.size()), kTexMaxLights));
    out.rows = kTexFirstMaskRow + (out.lightCount + 255) / 256;
    out.texels.assign(size_t(out.rows) * kTexWidth * 4, 0.0f);
    out.texels[0] = float(out.tilesX); out.texels[1] = float(out.tilesY);
    out.texels[2] = float(px); out.texels[3] = float(out.lightCount);
    if (!out.lightCount) return true;
    std::memcpy(out.texels.data() + 4, frame.lights.data(), size_t(out.lightCount) * sizeof(SceneLight));
    float* const shadow = out.texels.data() + size_t(kTexWidth) * 4;
    if (frame.shadow.size() >= size_t(out.lightCount) * 4) std::memcpy(shadow, frame.shadow.data(), size_t(out.lightCount) * 16);
    else for (uint32_t i = 0; i < out.lightCount; ++i) shadow[i * 4 + 3] = -1.0f;
    return true;
}

void packTileBuffer(const TileGrid& grid, uint32_t lightCount, std::vector<uint32_t>& out)
{
    out.clear();
    out.reserve(4 + grid.tileOffset.size() + grid.indices.size());
    out.push_back(grid.tilesX);
    out.push_back(grid.tilesY);
    out.push_back(lightCount);
    out.push_back(0);
    out.insert(out.end(), grid.tileOffset.begin(), grid.tileOffset.end());
    for (uint16_t i : grid.indices) out.push_back(i);
}

} // namespace lights
} // namespace bf2gfx11
