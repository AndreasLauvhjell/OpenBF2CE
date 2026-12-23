// [CHOSEN, not recovered] Many dynamic lights: the per-frame scene light list and its tile binning.
// Branch ce/feature/dx12-enhanced. Built 2026-12-22 and run on one map, see docs/bf2ce/dx12-enhanced.md. Switch: openbf2.gfx.enhanced.manyLights (default 0).
//
// The engine feed (Geom/ManyLightsFeed.cpp) publishes every visible light once per frame. The renderer side reads the
// last published frame, bins the lights into screen tiles on the CPU and uploads two arrays that the enhanced shaders
// read (tools/gfx11/enhanced-shaders/OpenBF2_ManyLightsTex.hlsli). No engine types here: the file is shared by the d9
// layer and the offline tests.
#pragma once
#include <cstdint>
#include <vector>

namespace bf2gfx11 {
namespace lights {

// Layout shared with the HLSL struct `SceneLight` (three float4). static_assert below locks the size.
struct SceneLight {
    float position[3];  float invRangeSq;   // world space; 1 / range^2
    float color[3];     float spotScale;    // linear colour * intensity; spot: 1 / (cosInner - cosOuter), 0 = point light
    float direction[3]; float spotCosOuter; // spot axis (unit); cos of the outer half angle
};
static_assert(sizeof(SceneLight) == 48, "SceneLight must match the HLSL struct (3 x float4)");

constexpr uint32_t kMaxSceneLights = 1024;
constexpr uint32_t kTilePixels = 16;
constexpr uint32_t kMaxLightsPerTile = 64;

// One frame of lights as the engine saw it. `range` is the reach in metres (used for binning only).
struct Frame {
    float viewProj[16] = {};   // column-vector form (clip = M * float4(world, 1)); the feed transposes the engine's row-vector matrix
    uint32_t viewWidth = 0, viewHeight = 0;
    float nearPlane = 0.1f;
    std::vector<SceneLight> lights;
    std::vector<float> range;
    uint64_t number = 0;
};

// Engine thread: publishes a frame. The list keeps the newest frame per view size (up to 4 sizes), so a picture-in-picture or mirror
// view with its own size does not replace the main view's frame. Takes a short lock.
void publish(Frame&& frame);
// Render thread: copies the newest frame published for a view of exactly this size. False when there is none (then that draw is a
// view the feed did not publish: scope, mirror, minimap ... and gets no many-lights).
bool latestFor(uint32_t viewWidth, uint32_t viewHeight, Frame& out);
// Newest frame number published for this view size, 0 = none. Cheap (one lock, no copy).
uint64_t latestNumberFor(uint32_t viewWidth, uint32_t viewHeight);

// View data for the binning. `viewProj` is row-major, column vectors (clip = viewProj * float4(world, 1)).
struct View {
    float viewProj[16];
    uint32_t width = 0, height = 0;
    float nearPlane = 0.1f;
    uint32_t tilePixels = kTilePixels; // 0 = kTilePixels
};

// Result of the binning. tileOffset has tilesX*tilesY+1 entries; the lights of tile t are
// indices[tileOffset[t] .. tileOffset[t+1]). A tile that would exceed kMaxLightsPerTile keeps the nearest lights by list order
// (the engine feed sorts by distance to the camera) and counts one overflow.
struct TileGrid {
    uint32_t tilesX = 0, tilesY = 0;
    std::vector<uint32_t> tileOffset;
    std::vector<uint16_t> indices;
    uint32_t overflowTiles = 0;
};

// Projects each light's bounding sphere to a screen rectangle (conservative) and fills `grid`. Lights behind the near
// plane that still touch the view volume go to all tiles their sphere can reach (full rectangle clamp).
void binTiles(const Frame& frame, const View& view, TileGrid& grid);

// Packs the grid for upload as one uint buffer: [tilesX, tilesY, lightCount, 0][tileOffset...][indices (uint32 each)].
void packTileBuffer(const TileGrid& grid, uint32_t lightCount, std::vector<uint32_t>& out);

// ---- Binning into coarse tiles (the texture variant below is built from this; the old constant buffer upload was removed) ----
// Intermediate packing: 256 x SceneLight (12288 bytes) and a header uint4 {tilesX, tilesY, tilePixels, lightCount} followed by one 256-bit light mask
// (8 uints) per coarse tile, at most 40 x 24 tiles (30736 bytes). packTextureData converts this to the two textures. Names say Cbuffer for history.
constexpr uint32_t kCbufferMaxLights = 256;
constexpr uint32_t kCbufferMaxTilesX = 40, kCbufferMaxTilesY = 24;
constexpr uint32_t kCbufferMaxTiles = kCbufferMaxTilesX * kCbufferMaxTilesY;
struct CbufferData {
    std::vector<uint8_t> lights; // always kCbufferMaxLights * sizeof(SceneLight) bytes
    std::vector<uint8_t> tiles;  // always 16 + 32 * kCbufferMaxTiles bytes
    uint32_t lightCount = 0, tilePixels = 0;
};
// Fills `out` from the lights of `frame` (first 256) and the view size. False when the view is empty.
bool packCbufferData(const Frame& frame, const View& view, CbufferData& out);

// ---- Texture variant (needs no cbuffer, no parser change, no RHI change; the engine side only has to put two textures on the effect) ----
// Two RGBA32F textures with POINT sampling, height 1:
//   lights (width kTexLightsWidth = 1 + 3 * kCbufferMaxLights): texel 0 = header {tilesX, tilesY, tilePixels, lightCount} as floats;
//     texel 1 + 3 i + k (k = 0..2) = row k of SceneLight i (same 48 bytes as the cbuffer variant).
//   masks (width kTexMasksWidth = 4 * kCbufferMaxTiles): the 256 bit light mask of tile t is 16 chunks of 16 bits stored as exact float
//     integers (0..65535): texel 4 t + j holds chunks 4 j .. 4 j + 3 (x,y,z,w). Chunk c covers lights 16 c .. 16 c + 15.
// Float integers below 2^24 are exact in a 32 bit float texture, so no bit-pattern tricks are needed and D3D9 style sampling works.
constexpr uint32_t kTexLightsWidth = 1 + 3 * kCbufferMaxLights;
constexpr uint32_t kTexMasksWidth = 4 * kCbufferMaxTiles;
struct TextureData {
    std::vector<float> lights;   // kTexLightsWidth * 4 floats
    std::vector<float> masks;    // kTexMasksWidth * 4 floats
    uint32_t lightCount = 0, tilePixels = 0;
};
// Same input and binning as packCbufferData. False when the view is empty.
bool packTextureData(const Frame& frame, const View& view, TextureData& out);

} // namespace lights
} // namespace bf2gfx11
