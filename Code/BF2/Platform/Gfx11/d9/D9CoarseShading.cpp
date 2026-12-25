// [CHOSEN, not recovered] See D9CoarseShading.h.
#include "D9CoarseShading.h"
#include "../fx/Sm5Compiler.h"
#include <algorithm>
#include <cstdio>
#include <string>

namespace bf2d9 {
namespace {

// x = the largest difference of two pixels beside each other in the square, y = above each other. The last row and column are compared with the first of the next square.
const char kMeasure[] = R"(
cbuffer Values : register(b0) { uint2 size; uint tile; uint frame; float limit; };
Texture2D<float4> picture : register(t0);
RWTexture2D<float2> differences : register(u0);
float3 at(uint2 p) { return picture.Load(int3(min(p, size - 1), 0)).rgb * float3(0.6, 1.0, 0.4); }     // the eye sees a step in blue and red less well than one in green
float step3(float3 a, float3 b) { const float3 d = abs(a - b); return max(d.r, max(d.g, d.b)); }
[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID)
{
    const uint2 corner = id.xy * tile;
    if (any(corner >= size)) return;
    float3 above[17];
    float2 most = 0;
    uint x, y;
    [loop] for (x = 0; x < tile; ++x) above[x] = at(corner + uint2(x, 0));
    [loop] for (y = 0; y < tile; ++y) {
        [loop] for (x = 0; x < tile; ++x) {
            const float3 here = above[x];
            const float3 next = at(corner + uint2(x + 1, y)), below = at(corner + uint2(x, y + 1));
            most = max(most, float2(step3(here, next), step3(here, below)));
            above[x] = below;
        }
    }
    differences[id.xy] = most;
})";

// D3D12_SHADING_RATE: 1 = one colour for two pixels above each other, 4 = beside each other, 5 = 2 x 2.
const char kChoose[] = R"(
cbuffer Values : register(b0) { uint2 size; uint tile; uint frame; float limit; };
Texture2D<float2> differences : register(t0);
RWTexture2D<uint> rates : register(u0);
[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID)
{
    const int2 count = int2((size + tile - 1) / tile), here = int2(id.xy);
    if (any(here >= count)) return;
    float2 most = 0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            most = max(most, differences.Load(int3(clamp(here + int2(x, y), 0, count - 1), 0)));
    const bool turn = ((id.x & 3) + (id.y & 3) * 4) == (frame * 5 & 15);
    rates[id.xy] = turn ? 0 : (most.x <= limit ? 4 : 0) | (most.y <= limit ? 1 : 0);
})";

struct Values { uint32_t width, height, tile, frame; float limit, none[3]; };

void say(const char* text) { std::fprintf(stderr, "[coarse shading] %s\n", text); std::fflush(stderr); }

} // namespace

std::atomic<int>& coarseShading() { static std::atomic<int> level{ 0 }; return level; }

std::atomic<int>& coarseSmoke() { static std::atomic<int> level{ 0 }; return level; }
std::atomic<int>& coarseWater() { static std::atomic<int> level{ 0 }; return level; }

bool CoarseShading::prepare(bf2rhi::Device& gpu, uint32_t width, uint32_t height)
{
    if (width == width_ && height == height_) return !failed_;
    width_ = width;
    height_ = height;
    failed_ = true;
    differences_.reset();
    made_.reset();
    tile_ = gpu.shadingRateTile();
    if (!tile_ || tile_ > 16 || !gpu.supportsTextureCompute()) {
        say("this card or renderer cannot do it: every pixel keeps its own colour");
        return false;
    }
    if (!measure_ || !choose_) {
        const char* const sources[2] = { kMeasure, kChoose };
        bf2rhi::PipelineRef* const pipelines[2] = { &measure_, &choose_ };
        for (int i = 0; i < 2; ++i) {
            bf2fx::Bytes code;
            std::string error;
            if (bf2gfx11::compileComputeSm5(sources[i], "main", code, error)) *pipelines[i] = gpu.createTextureComputePipeline(code.data(), code.size());
            if (!*pipelines[i]) { say(error.empty() ? "a pipeline could not be made: off" : error.c_str()); return false; }
        }
    }
    bf2rhi::TextureDesc d;
    d.width = (width + tile_ - 1) / tile_;
    d.height = (height + tile_ - 1) / tile_;
    d.format = bf2rhi::Format::RG32F;
    d.usage = bf2rhi::UsageSampled | bf2rhi::UsageStorage;
    differences_ = gpu.createTexture(d);
    d.format = bf2rhi::Format::R8Uint;
    d.usage |= bf2rhi::UsageShadingRate;
    made_ = gpu.createTexture(d);
    failed_ = !differences_ || !made_;
    char text[160];
    std::snprintf(text, sizeof text, "%s for %ux%u, squares of %u pixels", failed_ ? "the textures could not be made: off" : "ready", width, height, tile_);
    say(text);
    return !failed_;
}

bool CoarseShading::look(bf2rhi::Device& gpu, bf2rhi::CommandList& list, const bf2rhi::TextureRef& picture)
{
    static const float limits[3] = { 3.0f / 255.0f, 5.0f / 255.0f, 8.0f / 255.0f };
    const int forSolid = coarseShading().load(std::memory_order_relaxed), forSmoke = coarseSmoke().load(std::memory_order_relaxed), forWater = coarseWater().load(std::memory_order_relaxed);
    kinds_ = static_cast<uint8_t>((forSolid > 0 ? bf2rhi::CoarseSolid : 0) | (forSmoke > 0 ? bf2rhi::CoarseSmoke : 0) | (forWater > 0 ? bf2rhi::CoarseWater : 0));
    const int level = (std::min)(forSolid > 0 ? forSolid : forSmoke > 0 ? forSmoke : forWater, 3);
    rates_.reset();
    if (level <= 0 || !picture || picture->samples > 1 || !prepare(gpu, picture->width, picture->height)) return false;
    // half a step more: a stored colour is a whole number of steps
    const Values values = { width_, height_, tile_, frame_++, limits[level - 1] + 0.5f / 255.0f, { 0, 0, 0 } };
    const uint32_t across = (made_->width + 7) / 8, down = (made_->height + 7) / 8;
    bf2rhi::ComputeTextureBindings b;
    b.constants[0] = &values;
    b.constantSize[0] = sizeof values;
    b.read[0] = picture;
    b.write[0] = differences_;
    list.dispatchTextures(measure_, b, across, down, 1);
    b.read[0] = differences_;
    b.write[0] = made_;
    list.dispatchTextures(choose_, b, across, down, 1);
    rates_ = made_;
    return true;
}

} // namespace bf2d9
