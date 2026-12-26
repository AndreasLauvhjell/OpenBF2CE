// [CHOSEN, not recovered] See Fsr3.h. The order of the passes, the sizes, the first values and the constants follow sdk/src/components/fsr3upscaler/ffx_fsr3upscaler.cpp of the FidelityFX SDK v1.1.4
// (Copyright (C) 2024 Advanced Micro Devices, Inc., MIT, see External/FidelityFX/LICENSE.txt). Left out: other sizes than the one of the screen, frame generation, 16-bit numbers and wave operations.
#include "Fsr3.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>

namespace bf2gfx11 {

namespace {
std::mutex& linesLock() { static std::mutex& m = *new std::mutex; return m; }       // never destroyed: a compile thread may end late
std::deque<std::string>& lines() { static std::deque<std::string>& d = *new std::deque<std::string>; return d; }
}

void upscaleTell(const std::string& text)
{
    std::fprintf(stderr, "[upscale] %s\n", text.c_str());
    std::fflush(stderr);
    const std::lock_guard<std::mutex> lock(linesLock());
    if (lines().size() < 64) lines().push_back(text);
}

bool upscaleTold(std::string& text)
{
    const std::lock_guard<std::mutex> lock(linesLock());
    if (lines().empty()) return false;
    text = lines().front();
    lines().pop_front();
    return true;
}

namespace fsr3 {

using bf2rhi::Format;
using bf2rhi::TextureRef;

const char* const kFiles[] = {
    "ffx_core.h", "ffx_common_types.h", "ffx_core_hlsl.h", "ffx_core_gpu_common.h", "ffx_core_gpu_common_half.h", "ffx_core_portability.h", "ffx_fsr1.h", "ffx_spd.h",
    "ffx_fsr3upscaler_accumulate.h", "ffx_fsr3upscaler_callbacks_hlsl.h", "ffx_fsr3upscaler_common.h", "ffx_fsr3upscaler_luma_instability.h", "ffx_fsr3upscaler_luma_pyramid.h",
    "ffx_fsr3upscaler_prepare_inputs.h", "ffx_fsr3upscaler_prepare_reactivity.h", "ffx_fsr3upscaler_rcas.h", "ffx_fsr3upscaler_reproject.h", "ffx_fsr3upscaler_resources.h",
    "ffx_fsr3upscaler_sample.h", "ffx_fsr3upscaler_shading_change.h", "ffx_fsr3upscaler_shading_change_pyramid.h", "ffx_fsr3upscaler_upsample.h",
    "ffx_fsr3upscaler_accumulate_pass.hlsl", "ffx_fsr3upscaler_luma_instability_pass.hlsl", "ffx_fsr3upscaler_luma_pyramid_pass.hlsl", "ffx_fsr3upscaler_prepare_inputs_pass.hlsl",
    "ffx_fsr3upscaler_prepare_reactivity_pass.hlsl", "ffx_fsr3upscaler_rcas_pass.hlsl", "ffx_fsr3upscaler_shading_change_pass.hlsl", "ffx_fsr3upscaler_shading_change_pyramid_pass.hlsl",
};
const unsigned kFileCount = sizeof kFiles / sizeof kFiles[0];

namespace {

struct PassFile { const char* name; bool hdr, sharpen; };
const PassFile kPassFile[] = {
    { "prepare_inputs", false, false }, { "luma_pyramid", false, false }, { "shading_change_pyramid", false, false }, { "shading_change", false, false },
    { "prepare_reactivity", false, false }, { "luma_instability", false, false },
    { "accumulate", false, false }, { "accumulate", false, true }, { "accumulate", true, false }, { "accumulate", true, true }, { "rcas", false, false },
};
static_assert(sizeof kPassFile / sizeof kPassFile[0] == ClearFloat, "one line for each pass of AMD");

const char* const kClearFloat = "cbuffer Value : register(b0) { float4 value; };\nRWTexture2D<float4> to : register(u0);\n[numthreads(8, 8, 1)] void CS(uint3 id : SV_DispatchThreadID) { to[id.xy] = value; }\n";
const char* const kClearWord = "cbuffer Value : register(b0) { uint4 value; };\nRWTexture2D<uint> to : register(u0);\n[numthreads(8, 8, 1)] void CS(uint3 id : SV_DispatchThreadID) { to[id.xy] = value.x; }\n";

uint32_t groups(uint32_t size, uint32_t group) { return (size + group - 1u) / group; }

} // namespace

bool compile(const Files& files, Code& code, std::string& error)
{
    for (unsigned i = 0; i < PassCount; ++i) {
        ComputeSource source;
        source.entry = "CS";
        if (i >= ClearFloat) {
            source.text = i == ClearFloat ? kClearFloat : kClearWord;
        } else {
            const PassFile& pass = kPassFile[i];
            const auto found = files.find(std::string("ffx_fsr3upscaler_") + pass.name + "_pass.hlsl");
            if (found == files.end()) { error = std::string("no file for the pass ") + pass.name; return false; }
            source.text = found->second;
            source.defines = {
                { "FFX_GPU", "1" }, { "FFX_HLSL", "1" }, { "FFX_HLSL_SM", "50" }, { "FFX_HALF", "0" }, { "FFX_SPD_NO_WAVE_OPERATIONS", "1" },
                { "FFX_FSR3UPSCALER_OPTION_UPSAMPLE_SAMPLERS_USE_DATA_HALF", "0" }, { "FFX_FSR3UPSCALER_OPTION_ACCUMULATE_SAMPLERS_USE_DATA_HALF", "0" },
                { "FFX_FSR3UPSCALER_OPTION_REPROJECT_SAMPLERS_USE_DATA_HALF", "0" }, { "FFX_FSR3UPSCALER_OPTION_POSTPROCESSLOCKSTATUS_SAMPLERS_USE_DATA_HALF", "0" },
                { "FFX_FSR3UPSCALER_OPTION_UPSAMPLE_USE_LANCZOS_TYPE", "2" }, { "FFX_FSR3UPSCALER_OPTION_REPROJECT_USE_LANCZOS_TYPE", "0" },
                { "FFX_FSR3UPSCALER_OPTION_LOW_RESOLUTION_MOTION_VECTORS", "1" }, { "FFX_FSR3UPSCALER_OPTION_JITTERED_MOTION_VECTORS", "0" }, { "FFX_FSR3UPSCALER_OPTION_INVERTED_DEPTH", "0" },
                { "FFX_FSR3UPSCALER_OPTION_HDR_COLOR_INPUT", pass.hdr ? "1" : "0" }, { "FFX_FSR3UPSCALER_OPTION_APPLY_SHARPENING", pass.sharpen ? "1" : "0" },
            };
            source.include = [&files](const std::string& name, std::string& text) {
                const size_t slash = name.find_last_of("/\\");
                const auto file = files.find(slash == std::string::npos ? name : name.substr(slash + 1));
                if (file == files.end()) return false;
                text = file->second;
                return true;
            };
        }
        std::string log;
        if (!compileComputeStored(source, code.pass[i], log)) {
            error = std::string(i < ClearFloat ? kPassFile[i].name : "clear") + ": " + log.substr(0, 600);
            return false;
        }
    }
    return true;
}

bool Pipelines::step(bf2rhi::Device& gpu, const Code& code)
{
    if (made < PassCount && error.empty()) {
        pass[made] = gpu.createTextureComputePipeline(code.pass[made].data(), code.pass[made].size());
        if (pass[made]) ++made;
        else error = "a pipeline failed: " + gpu.lastError();
    }
    return made == PassCount;
}

bool Upscaler::prepare(bf2rhi::Device& gpu, uint32_t width, uint32_t height, uint32_t outWidth, uint32_t outHeight)
{
    if (width_ == width && height_ == height && outWidth_ == outWidth && outHeight_ == outHeight) return true;
    width_ = height_ = 0;
    if (width < 128 || height < 128) { error_ = "the picture is too small"; return false; }       // the pyramid needs six levels of half the size
    bool made = true;
    const auto create = [&](TextureRef& texture, Format format, uint32_t w, uint32_t h, uint32_t levels = 1) {
        bf2rhi::TextureDesc d;
        d.width = w; d.height = h; d.levels = levels; d.format = format;
        d.usage = bf2rhi::UsageSampled | bf2rhi::UsageStorage;
        texture = gpu.createTexture(d);
        made = made && texture;
    };
    for (unsigned i = 0; i < 2; ++i) {
        create(accumulation_[i], Format::R8, width, height);
        create(luma_[i], Format::R16F, width, height);
        create(lumaHistory_[i], Format::RGBA16F, width, height);
        create(upscaled_[i], Format::RGBA16F, outWidth, outHeight);
    }
    create(dilatedDepth_, Format::R32F, width, height);
    create(dilatedMotion_, Format::RG16F, width, height);
    create(previousNearestDepth_, Format::R32Uint, width, height);
    create(farthestDepth_, Format::R16F, width, height);
    create(farthestDepthHalf_, Format::R16F, width / 2, height / 2);
    create(shadingChange_, Format::R8, width / 2, height / 2);
    create(newLocks_, Format::R8, outWidth, outHeight);
    create(spdMips_, Format::RG16F, width / 2, height / 2, 6);
    create(spdCounter_, Format::R32Uint, 1, 1);
    create(reactiveMasks_, Format::RGBA8, width, height);
    create(frameInfo_, Format::RGBA32F, 1, 1);
    create(noMask_, Format::R8, 1, 1);
    create(whiteExposure_, Format::RG32F, 1, 1);
    create(output_, Format::RGBA16F, outWidth, outHeight);
    if (!made) { error_ = "no memory for the textures"; return false; }
    width_ = width;
    height_ = height;
    outWidth_ = outWidth;
    outHeight_ = outHeight;
    first_ = true;
    return true;
}

void Upscaler::clear(bf2rhi::CommandList& list, const TextureRef& texture, float x, float y, float z, float w)
{
    const float value[4] = { x, y, z, w };
    for (uint32_t level = 0; level < texture->levels; ++level) {
        bf2rhi::ComputeTextureBindings b;
        b.write[0] = texture;
        b.writeLevel[0] = level;
        b.constants[0] = value;
        b.constantSize[0] = sizeof value;
        list.dispatchTextures(pipelines_->pass[ClearFloat], b, groups((std::max)(texture->width >> level, 1u), 8), groups((std::max)(texture->height >> level, 1u), 8), 1);
    }
}

void Upscaler::clearWord(bf2rhi::CommandList& list, const TextureRef& texture, uint32_t word)
{
    const uint32_t value[4] = { word, 0, 0, 0 };
    bf2rhi::ComputeTextureBindings b;
    b.write[0] = texture;
    b.constants[0] = value;
    b.constantSize[0] = sizeof value;
    list.dispatchTextures(pipelines_->pass[ClearWord], b, groups(texture->width, 8), groups(texture->height, 8), 1);
}

bool Upscaler::run(bf2rhi::Device& gpu, bf2rhi::CommandList& list, const Pipelines& pipelines, const Input& in)
{
    static_assert(sizeof(Constants) == 160, "the layout of cbFSR3Upscaler");
    if (!in.color || !in.depth || !in.motion || in.depth->width != in.color->width || in.depth->height != in.color->height || in.motion->width != in.color->width || in.motion->height != in.color->height) {
        error_ = "an input is missing or has another size";
        return false;
    }
    if (in.width < in.color->width || in.height < in.color->height || in.width > 3u * in.color->width || in.height > 3u * in.color->height) { error_ = "the finished picture has a size that does not fit"; return false; }
    if (pipelines.made != PassCount) { error_ = "the pipelines are not ready"; return false; }
    pipelines_ = &pipelines;
    if (!prepare(gpu, in.color->width, in.color->height, in.width, in.height)) return false;
    const uint32_t width = width_, height = height_;
    const bool reset = in.reset || first_;
    const unsigned odd = frame_ & 1u;                       // read [odd], write [1 - odd]; the luma of now is [odd], the one before [1 - odd]

    Constants& c = constants_;
    const int32_t size[2] = { int32_t(width), int32_t(height) }, outSize[2] = { int32_t(outWidth_), int32_t(outHeight_) };
    for (int i = 0; i < 2; ++i) {
        c.previousRenderSize[i] = first_ ? size[i] : c.renderSize[i];
        c.previousUpscaleSize[i] = first_ ? outSize[i] : c.upscaleSize[i];
        c.renderSize[i] = c.maxRenderSize[i] = size[i];
        c.upscaleSize[i] = c.maxUpscaleSize[i] = outSize[i];
        c.previousJitter[i] = first_ ? in.jitter[i] : c.jitter[i];
        c.jitter[i] = in.jitter[i];
        c.motionScale[i] = 1.0f;                            // the motion is in parts of the picture already
        c.downscaleFactor[i] = float(size[i]) / float(outSize[i]);
        c.motionJitterCancellation[i] = 0.0f;
    }
    const float aspect = float(width) / float(height), q = in.farPlane / (in.nearPlane - in.farPlane);
    c.deviceToViewDepth[0] = -q;
    c.deviceToViewDepth[1] = q * in.nearPlane;
    c.deviceToViewDepth[2] = in.tangentY * aspect;
    c.deviceToViewDepth[3] = in.tangentY;
    c.tanHalfFov = in.tangentY * aspect;
    c.jitterSequenceLength = std::floor(8.0f / (c.downscaleFactor[0] * c.downscaleFactor[0]) + 0.5f);     // as enhancedJitterBegin
    c.deltaTime = (std::min)((std::max)(in.milliseconds / 1000.0f, 0.0f), 1.0f);
    c.deltaPreExposure = 1.0f;
    c.viewSpaceToMeters = 1.0f;
    c.frameIndex = reset ? 0.0f : c.frameIndex + 1.0f;
    c.velocityFactor = c.reactivenessScale = c.shadingChangeScale = 1.0f;
    c.accumulationAddedPerFrame = 1.0f / 3.0f;
    c.minDisocclusionAccumulation = -1.0f / 3.0f;

    if (first_) {
        for (unsigned i = 0; i < 2; ++i) { clear(list, accumulation_[i], 0, 0, 0, 0); clear(list, luma_[i], 0, 0, 0, 0); clear(list, lumaHistory_[i], 0, 0, 0, 0); clear(list, upscaled_[i], 0, 0, 0, 0); }
        clear(list, noMask_, 0, 0, 0, 0);
        clear(list, whiteExposure_, 1, 1, 0, 0);
        clear(list, newLocks_, 0, 0, 0, 0);
    } else if (reset) {
        clear(list, accumulation_[odd], 0, 0, 0, 0);
    }
    if (reset) clear(list, frameInfo_, -1, 1, 0, 0);
    clearWord(list, previousNearestDepth_, 0x3f800000u);    // 1.0 as bits: the far plane
    clearWord(list, spdCounter_, 0);
    // AMD's code also clears spdMips_ here. Without it: ShadingChangePyramid writes every texel of all six levels before anything reads them.

    struct Pyramid { uint32_t levels, groups, offset[2], size[2], unused[2]; };
    const uint32_t tilesX = (width - 1u) / 64u + 1u, tilesY = (height - 1u) / 64u + 1u;
    const Pyramid pyramid = { (std::min)(uint32_t(std::floor(std::log2(float((std::max)(width, height))))), 12u), tilesX * tilesY, { 0, 0 }, { width, height }, { 0, 0 } };
    const uint32_t eightX = groups(width, 8), eightY = groups(height, 8);
    const uint32_t outX = groups(outWidth_, 8), outY = groups(outHeight_, 8);
    // A scene without light above white is as bright as the eye should see it; the measured exposure would only move the thresholds of the shaders from place to place.
    const TextureRef& exposure = in.hdr ? frameInfo_ : whiteExposure_;
    const TextureRef& mask = in.mask ? in.mask : noMask_;

    const auto dispatch = [&](Pass pass, std::initializer_list<TextureRef> read, std::initializer_list<TextureRef> write, uint32_t x, uint32_t y, const void* second = nullptr, uint32_t secondSize = 0) {
        bf2rhi::ComputeTextureBindings b;
        std::copy(read.begin(), read.end(), b.read);
        std::copy(write.begin(), write.end(), b.write);
        if (pass == LumaPyramid) b.writeLevel[7] = 5;
        if (pass == ShadingChangePyramid) for (uint32_t i = 0; i < 6; ++i) b.writeLevel[i + 1] = i;
        b.constants[0] = &c;
        b.constantSize[0] = sizeof c;
        b.constants[1] = second;
        b.constantSize[1] = secondSize;
        list.dispatchTextures(pipelines_->pass[pass], b, x, y, 1);
    };
    // The places are those of the FSR3UPSCALER_BIND_ lines in External/FidelityFX/passes.
    dispatch(PrepareInputs, { in.motion, in.depth, in.color }, { dilatedMotion_, dilatedDepth_, previousNearestDepth_, farthestDepth_, luma_[odd] }, eightX, eightY);
    dispatch(LumaPyramid, { luma_[odd], farthestDepth_ }, { spdCounter_, frameInfo_, farthestDepthHalf_, nullptr, nullptr, nullptr, nullptr, spdMips_ }, tilesX, tilesY, &pyramid, sizeof pyramid);
    dispatch(ShadingChangePyramid, { luma_[odd], luma_[1 - odd], dilatedMotion_, exposure }, { spdCounter_, spdMips_, spdMips_, spdMips_, spdMips_, spdMips_, spdMips_ }, tilesX, tilesY, &pyramid, sizeof pyramid);
    dispatch(ShadingChange, { spdMips_ }, { shadingChange_ }, groups(width / 2, 8), groups(height / 2, 8));
    dispatch(PrepareReactivity, { previousNearestDepth_, dilatedMotion_, dilatedDepth_, mask, noMask_, accumulation_[odd], shadingChange_, luma_[odd], exposure },
             { reactiveMasks_, newLocks_, accumulation_[1 - odd] }, eightX, eightY);
    dispatch(LumaInstability, { exposure, reactiveMasks_, dilatedMotion_, frameInfo_, lumaHistory_[odd], farthestDepthHalf_, luma_[odd] }, { lumaHistory_[1 - odd], farthestDepth_ }, eightX, eightY);
    const bool sharpen = in.sharpness > 0.0f;
    const Pass accumulate = in.hdr ? (sharpen ? AccumulateHdrSharpen : AccumulateHdr) : (sharpen ? AccumulateSharpen : Accumulate);
    // farthestDepth_ holds the luma instability by now, as in AMD's code.
    dispatch(accumulate, { exposure, reactiveMasks_, dilatedMotion_, upscaled_[odd], nullptr, farthestDepthHalf_, luma_[odd], farthestDepth_, in.color }, { upscaled_[1 - odd], output_, newLocks_ }, outX, outY);
    if (sharpen) {
        const float stops = std::exp2(-(2.0f - 2.0f * (std::min)(in.sharpness, 1.0f)));
        uint32_t rcas[4] = {};
        std::memcpy(rcas, &stops, sizeof stops);            // the second word is for 16-bit shaders only
        dispatch(Sharpen, { exposure, upscaled_[1 - odd] }, { output_ }, groups(outWidth_, 16), groups(outHeight_, 16), rcas, sizeof rcas);
    }
    ++frame_;
    first_ = false;
    return true;
}

} // namespace fsr3
} // namespace bf2gfx11
