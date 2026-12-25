// [CHOSEN, not recovered] See ../DepthPicture.h.
#include "D9Device.h"
#include "D9Internal.h"
#include "../DepthPicture.h"
#include "../Switch.h"
#include "../fx/Sm5Compiler.h"
#include <algorithm>
#include <cmath>
#include <mutex>
#include <string>

namespace bf2d9 {
namespace {

enum : uint32_t { Across = 128, Places = 4 };

// GatherRed reads four pixels at once. A pixel at the border of two squares counts in both.
const char kSource[] = R"(
cbuffer Values : register(b0) { float2 cell; float2 size; uint samples; };
#if SAMPLES
Texture2DMS<float> depth : register(t0);
#else
Texture2D<float> depth : register(t0);
SamplerState point0 : register(s0);
#endif
float4 vs(uint id : SV_VertexID) : SV_Position { return float4(float2((id << 1) & 2, id & 2) * float2(2, -2) + float2(-1, 1), 0, 1); }
float2 ps(float4 at : SV_Position) : SV_Target
{
    const int2 last = int2(size) - 1;
    const int2 begin = int2(floor((at.xy - 0.5) * cell)), end = min(int2(ceil((at.xy + 0.5) * cell)), last + 1);
    float low = 1, high = 0;
#if SAMPLES
    [loop] for (int y = begin.y; y < end.y; ++y)
        [loop] for (int x = begin.x; x < end.x; ++x)
            [loop] for (uint s = 0; s < samples; ++s) {
                const float d = depth.Load(int2(x, y), s);
                low = min(low, d);
                high = max(high, d);
            }
#else
    [loop] for (int y = begin.y; y < end.y; y += 2)
        [loop] for (int x = begin.x; x < end.x; x += 2) {
            const float4 d = depth.GatherRed(point0, float2(x + 1, y + 1) / size);
            low = min(low, min(min(d.x, d.y), min(d.z, d.w)));
            high = max(high, max(max(d.x, d.y), max(d.z, d.w)));
        }
#endif
    return float2(low, high);
}
)";

struct Place {
    bf2rhi::QueryRef query;
    std::shared_ptr<bf2gfx11::DepthPicture> picture;   // empty: free
    bool reversed = false;
};

std::mutex g_lock;                                     // guards g_newest
std::shared_ptr<const bf2gfx11::DepthPicture> g_newest;

void say(const char* text) { std::fprintf(stderr, "[depth picture] %s\n", text); std::fflush(stderr); }

} // namespace

// Of the device that draws the world. Its draw thread only.
struct DepthPictures {
    bf2rhi::ShaderRef vertex, pixel[2];
    bf2rhi::SamplerRef sampler;
    bf2rhi::TextureRef target;
    Place places[Places];
    long long last = 0;
    bool failed = false;
};

namespace {
bool prepare(bf2rhi::Device& gpu, DepthPictures& p, uint32_t down, bool samples)
{
    const auto shader = [&](const char* entry, bf2rhi::Stage stage, uint32_t kind) -> bf2rhi::ShaderRef {
        bf2fx::Bytes code;
        std::string error;
        if (!bf2gfx11::compileSm5(std::string(samples ? "#define SAMPLES 1\n" : "#define SAMPLES 0\n") + kSource, entry, kind, code, error)) { say(error.c_str()); return nullptr; }
        return gpu.createShader(stage, code.data(), code.size());
    };
    if (!p.vertex) p.vertex = shader("vs", bf2rhi::Stage::Vertex, bf2fx::VertexShader);
    if (!p.pixel[samples]) p.pixel[samples] = shader("ps", bf2rhi::Stage::Pixel, bf2fx::PixelShader);
    if (!p.sampler) {
        bf2rhi::SamplerState s;
        s.u = s.v = s.w = bf2rhi::Address::Clamp;
        p.sampler = gpu.createSampler(s);
    }
    if (!p.target || p.target->height != down) {
        bf2rhi::TextureDesc d;
        d.width = Across;
        d.height = down;
        d.format = bf2rhi::Format::RG32F;
        d.usage = bf2rhi::UsageSampled | bf2rhi::UsageRenderTarget;
        p.target = gpu.createTexture(d);
        for (Place& place : p.places) {
            place.picture.reset();
            place.query = gpu.createPictureQuery(Across, down, bf2rhi::Format::RG32F);
            if (!place.query) return false;
        }
    }
    return p.vertex && p.pixel[samples] && p.sampler && p.target;
}

} // namespace

void Device::collectDepthPictures()
{
    if (!depthPictures_) return;
    std::shared_ptr<bf2gfx11::DepthPicture> best;
    for (Place& place : depthPictures_->places) {
        if (!place.picture) continue;
        const int ready = gpuRef_->queryPoll(place.query);
        if (!ready) continue;
        bf2gfx11::DepthPicture& picture = *place.picture;
        picture.depths.resize(static_cast<size_t>(picture.across) * picture.down * 2);
        const uint32_t bytes = static_cast<uint32_t>(picture.depths.size() * sizeof(float));
        if (ready > 0) {
            if (!gpuRef_->queryData(place.query, picture.depths.data(), bytes, false)) continue;
        } else {                                       // DX11: the context belongs to the submit thread
            std::unique_lock<std::mutex> gpu(gpuMutex(), std::try_to_lock);
            if (!gpu.owns_lock() || !gpuRef_->queryData(place.query, picture.depths.data(), bytes, false)) continue;
        }
        if (place.reversed)
            for (size_t i = 0; i < picture.depths.size(); i += 2) {
                const float low = 1.0f - picture.depths[i + 1];
                picture.depths[i + 1] = 1.0f - picture.depths[i];
                picture.depths[i] = low;
            }
        if (!best || picture.asked > best->asked) best = place.picture;
        place.picture.reset();
    }
    if (!best) return;
    std::lock_guard<std::mutex> lock(g_lock);
    if (!g_newest || g_newest->asked < best->asked) g_newest = best;
}

bool Device::askDepthPicture(const float worldToClip[16], unsigned serial)
{
    if (owner_ || t_context_) return false;
    D9_DEVICE_LOCK();
    if (!depthPictures_) depthPictures_ = std::make_shared<DepthPictures>();
    DepthPictures& p = *depthPictures_;
    collectDepthPictures();
    const long long now = bf2rhi::Query::now();
    if (p.failed || now - p.last < 4000000) return false;
    const bf2rhi::TextureRef depth = depth_.image ? depth_.image->texture : nullptr;
    if (!depth || depth->width < Across) return false;
    const bool samples = depth->samples > 1;
    if (samples && !gpuRef_->supportsCompute()) {      // DX11 makes a multisampled depth buffer without a view for shaders
        p.failed = true;
        say("off: DX11 with multisampling cannot read the depth buffer");
        return false;
    }
    const uint32_t down = std::max(1u, (depth->height * Across + depth->width / 2) / depth->width);
    if (!prepare(*gpuRef_, p, down, samples)) {
        p.failed = true;
        say("off: a shader, texture or query could not be made");
        return false;
    }
    Place* place = nullptr;
    for (Place& each : p.places)
        if (!each.picture) { place = &each; break; }
    if (!place) return false;
    bf2rhi::PipelineDesc d;
    d.vertex = p.vertex;
    d.pixel = p.pixel[samples];
    d.raster.cull = bf2rhi::Cull::None;
    d.depth.test = d.depth.write = false;
    d.colorFormats[0] = bf2rhi::Format::RG32F;
    const bf2rhi::PipelineRef pipeline = pipelines_.get(*gpuRef_, d);
    if (!pipeline) return false;
    place->picture = std::make_shared<bf2gfx11::DepthPicture>();
    place->picture->across = Across;
    place->picture->down = down;
    place->picture->serial = serial;
    place->picture->asked = p.last = now;
    std::memcpy(place->picture->worldToClip, worldToClip, sizeof place->picture->worldToClip);
    place->reversed = bf2rhi::formatIsReversedDepth(depth->format);
    const struct { float cell[2], size[2]; uint32_t samples, none[3]; } values = {
        { static_cast<float>(depth->width) / Across, static_cast<float>(depth->height) / down }, { static_cast<float>(depth->width), static_cast<float>(depth->height) }, depth->samples, { 0, 0, 0 } };
    bf2rhi::PassDesc pass;
    pass.colorCount = 1;
    pass.color[0].texture = p.target;
    usePass(pass);
    bf2rhi::Viewport v;
    v.width = static_cast<float>(Across);
    v.height = static_cast<float>(down);
    invalidateEmitted();   // as Device::blit: this writes its own state into the list
    list_.setViewport(v);
    list_.setPipeline(pipeline);
    list_.setConstants(bf2rhi::Stage::Pixel, 0, &values, sizeof values);
    list_.setTexture(bf2rhi::Stage::Pixel, 0, depth);
    if (!samples) list_.setSampler(bf2rhi::Stage::Pixel, 0, p.sampler);
    list_.draw(3, 0);
    list_.setTexture(bf2rhi::Stage::Pixel, 0, nullptr);
    list_.readTexture(place->query, p.target);
    return true;
}

} // namespace bf2d9

namespace bf2gfx11 {

bool askDepthPicture(IDirect3DDevice9* owner, const float worldToClip[16], unsigned serial)
{
    return owner && active() && static_cast<bf2d9::Device*>(owner)->askDepthPicture(worldToClip, serial);
}

std::shared_ptr<const DepthPicture> newestDepthPicture()
{
    std::lock_guard<std::mutex> lock(bf2d9::g_lock);
    return bf2d9::g_newest;
}

void forgetDepthPictures()
{
    std::lock_guard<std::mutex> lock(bf2d9::g_lock);
    bf2d9::g_newest.reset();
}

} // namespace bf2gfx11
