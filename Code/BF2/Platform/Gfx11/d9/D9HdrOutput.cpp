// [CHOSEN, not recovered] See D9HdrOutput.h.
#include "D9Device.h"
#include "D9Internal.h"
#include "../HdrOutput.h"
#include <algorithm>
#include <cstdio>

namespace bf2d9 {
namespace {

const char kWholeScreen[] = "float4 main(uint id : SV_VertexID) : SV_Position { return float4(id == 1 ? 3.0 : -1.0, id == 2 ? -3.0 : 1.0, 0.0, 1.0); }\n";

float limited(float value, float low, float high) { return std::min(std::max(value, low), high); }

// The picture of the passes, if it can be used with this back buffer.
bf2rhi::TextureRef givenPicture(IDirect3DBaseTexture9* texture, const bf2rhi::Texture& like)
{
    BaseTexture* const base = texture ? fromInterface(texture) : nullptr;
    const bf2rhi::TextureRef found = base && base->image ? base->image->texture : nullptr;
    const bool usable = found && found->width == like.width && found->height == like.height && found->samples == 1 && !found->cube && (found->usage & bf2rhi::UsageSampled);
    return usable ? found : nullptr;
}

} // namespace

HdrWish& hdrWish() { static HdrWish one; return one; }

bf2rhi::PipelineRef Device::hdrPipeline()
{
    HdrState& h = hdr_;
    if (!h.vertex || !h.pixel) {
        bf2fx::Bytes vertex, pixel;
        std::string error;
        if (!bf2gfx11::compileSm5(kWholeScreen, "main", bf2fx::VertexShader, vertex, error) || !bf2gfx11::compileSm5(bf2gfx11::kHdrOutputShader, "main", bf2fx::PixelShader, pixel, error)) {
            log("HDR shader: %s", error.c_str());
            return nullptr;
        }
        h.vertex = gpuRef_->createShader(bf2rhi::Stage::Vertex, vertex.data(), vertex.size());
        h.pixel = gpuRef_->createShader(bf2rhi::Stage::Pixel, pixel.data(), pixel.size());
        if (!h.vertex || !h.pixel) return nullptr;
    }
    bf2rhi::PipelineDesc d;
    d.vertex = h.vertex;
    d.pixel = h.pixel;
    d.raster.cull = bf2rhi::Cull::None;
    d.depth.test = d.depth.write = false;
    d.colorFormats[0] = bf2rhi::Format::RGB10A2;
    return pipelines_.get(*gpuRef_, d);
}

void Device::followHdr()
{
    HdrState& h = hdr_;
    const bool wish = hdrWish().on.load(std::memory_order_relaxed);
    if (!swapTexture_ || (!wish && !h.wished && h.white == 0.0f)) return;
    if (hidden_ || newChain_) return;                   // the thread of the window makes a chain, or will
    char line[320] = "";
    const unsigned long long now = GetTickCount64();
    if (wish != h.wished || now >= h.nextLook) {
        h.nextLook = now + 1000;
        void* const monitor = MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST);
        const bool again = wish && (!h.wished || monitor != h.monitor);
        const bf2rhi::ScreenLight before = h.light;
        if (wish && gpuRef_->screenLight(monitor, again || !h.light.known, h.light)) {      // not known: a screen that is just changing its mode
            if (again || before.hdr != h.light.hdr || before.known != h.light.known) {
                h.refused = false;
                if (!h.light.hdr)
                    std::snprintf(line, sizeof line, "HDR off: %s", h.light.known ? "the screen has no HDR, or it is turned off in the display settings of Windows" : "Windows does not say what the screen can do");
            }
        } else if (wish && again) {
            h.light = bf2rhi::ScreenLight();
            std::snprintf(line, sizeof line, "HDR off: it needs Direct3D 12");
        }
        h.monitor = monitor;
        h.wished = wish;
    }
    const bool want = wish && h.light.hdr && !h.refused;
    if (want != (swapTexture_->format == bf2rhi::Format::RGB10A2)) {
        if (want && !hdrPipeline()) {
            h.refused = true;
            std::snprintf(line, sizeof line, "HDR off: its shader could not be made");
        } else if (!parameters_.Windowed) {
            gpuRef_->setHdrOutput(want);
            newChain_ = true;
            if (focus_ && focus_->again()) return;      // turnFullScreen comes on the thread of the window
            newChain_ = false;
            gpuRef_->setHdrOutput(!want);
            h.refused = true;
            if (want) std::snprintf(line, sizeof line, "HDR off: in full screen it needs the watch over the window (BF2_DX_FULLSCREENFOCUS)");
        } else {
            joinPending();
            D9_DEVICE_LOCK();
            flush("HDR");
            syncGpu();
            swapTexture_.reset();
            passCache_ = bf2rhi::PassDesc();
            passCacheValid_ = false;
            gpuRef_->setHdrOutput(want);
            swapTexture_ = gpuRef_->resizeSwapChain(parameters_.BackBufferWidth, parameters_.BackBufferHeight, false);
            if (!swapTexture_) {                        // Present and TestCooperativeLevel ask the engine for a Reset
                gpuRef_->setHdrOutput(false);
                turnFailed_ = true;
                h.refused = true;
                std::snprintf(line, sizeof line, "HDR off: no swap chain, %.200s", gpuRef_->lastError().c_str());
            }
        }
    }
    hdrArrived(line);
}

// After a new swap chain: the numbers for the shaders, and one line for the log. `line`: something else to say.
void Device::hdrArrived(const char* line)
{
    HdrState& h = hdr_;
    char text[320];
    const bool shown = swapTexture_ && swapTexture_->format == bf2rhi::Format::RGB10A2;
    if (!shown) {
        h.resolved.reset();
        if (h.wished && h.light.hdr && !h.refused) {
            h.refused = true;
            if (!*line) line = "HDR off: Windows did not take the HDR10 picture";
        }
        if (h.white > 0.0f && !*line) line = "HDR off";
        h.white = h.brightest = 0.0f;
    } else {
        const float wishedWhite = hdrWish().white.load(std::memory_order_relaxed), wishedBrightest = hdrWish().brightest.load(std::memory_order_relaxed);
        // 203 nits is the white that ITU-R BT.2408 names for HDR10; 1000 is a common HDR screen
        const float white = limited(wishedWhite > 0.0f ? wishedWhite : h.light.white > 0.0f ? h.light.white : 203.0f, 40.0f, 1000.0f);
        const float brightest = limited(wishedBrightest > 0.0f ? wishedBrightest : h.light.brightest > 0.0f ? h.light.brightest : 1000.0f, white, 10000.0f);
        if (white != h.white || brightest != h.brightest) {
            std::snprintf(text, sizeof text, "HDR on: white %.0f nits (Windows: %.0f), brightest light %.0f nits (screen: %.0f)", white, h.light.white, brightest, h.light.brightest);
            line = text;
        }
        h.white = white;
        h.brightest = brightest;
    }
    bf2gfx11::hdrOutput().room.store(shown ? h.brightest / h.white : 0.0f, std::memory_order_relaxed);
    if (*line) tellRenderer(line);
}

void Device::showPicture()
{
    bf2gfx11::HdrOutput& given = bf2gfx11::hdrOutput();
    IDirect3DBaseTexture9* const gain = given.gainMap;
    IDirect3DBaseTexture9* const before = given.beforeHud;
    given.gainMap = given.beforeHud = nullptr;
    if (!swapTexture_) return;
    const bf2rhi::Region all;
    bf2rhi::TextureRef picture = backBuffer_->image->texture;
    if (swapTexture_->format != bf2rhi::Format::RGB10A2) {
        list_.copyTexture(swapTexture_, all, picture, all);
        return;
    }
    if (picture->samples > 1) {
        bf2rhi::TextureRef& plain = hdr_.resolved;
        if (!plain || plain->width != picture->width || plain->height != picture->height || plain->format != picture->format) {
            bf2rhi::TextureDesc d;
            d.width = picture->width;
            d.height = picture->height;
            d.format = picture->format;
            d.usage = bf2rhi::UsageSampled | bf2rhi::UsageRenderTarget;
            plain = gpuRef_->createTexture(d);
        }
        if (!plain) return;
        list_.copyTexture(plain, all, picture, all);
        picture = plain;
    }
    const bf2rhi::PipelineRef pipeline = hdrPipeline();
    if (!pipeline) return;
    bf2rhi::TextureRef gainMap = givenPicture(gain, *picture), beforeHud = givenPicture(before, *picture);
    const bool both = gainMap && beforeHud;
    const float numbers[4] = { hdr_.white, hdr_.brightest, both ? 1.0f : 0.0f, static_cast<float>(hdr_.frame++ % 64u) };
    bf2rhi::PassDesc pass;
    pass.colorCount = 1;
    pass.color[0].texture = swapTexture_;
    usePass(pass);
    bf2rhi::Viewport v;
    v.width = static_cast<float>(swapTexture_->width);
    v.height = static_cast<float>(swapTexture_->height);
    invalidateEmitted();   // as Device::blit: this writes its own state into the list
    list_.setViewport(v);
    list_.setPipeline(pipeline);
    list_.setConstants(bf2rhi::Stage::Pixel, 0, numbers, sizeof numbers);
    list_.setTexture(bf2rhi::Stage::Pixel, 0, picture);
    list_.setTexture(bf2rhi::Stage::Pixel, 1, both ? gainMap : black_);
    list_.setTexture(bf2rhi::Stage::Pixel, 2, both ? beforeHud : black_);
    list_.draw(3, 0);
    for (uint32_t i = 0; i < 3; ++i) list_.setTexture(bf2rhi::Stage::Pixel, i, nullptr);
    list_.endPass();
    pass_ = bf2rhi::PassDesc();     // it would keep the swap chain texture
}

} // namespace bf2d9
