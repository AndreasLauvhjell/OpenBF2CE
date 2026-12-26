// [CHOSEN, not recovered] FSR 3.1 (openbf2.gfx.enhanced.fsr): the passes of AMD's upscaler over bf2rhi. It takes the place of the host code of the FidelityFX SDK; the shaders are AMD's own
// (External/FidelityFX, MIT). D3D12 only (Device::supportsTextureCompute). The finished picture has the size of the scene (Native AA) or a larger one. No engine and no D3D9 types here.
#pragma once
#include "../fx/Sm5Compiler.h"
#include "../rhi/Rhi.h"
#include <map>
#include <string>

namespace bf2gfx11 {

// What the player should know: which FSR draws, and why not another. Any thread. The engine takes the lines for its own log (upscalerNews in ../d9/D9Upscale.h).
void upscaleTell(const std::string& text);
bool upscaleTold(std::string& text);            // the oldest line that nobody has taken; false: none

namespace fsr3 {

// The shader files by name, without folders ("ffx_core.h").
typedef std::map<std::string, std::string> Files;
extern const char* const kFiles[];
extern const unsigned kFileCount;

enum Pass : unsigned { PrepareInputs, LumaPyramid, ShadingChangePyramid, ShadingChange, PrepareReactivity, LumaInstability,
                       Accumulate, AccumulateSharpen, AccumulateHdr, AccumulateHdrSharpen, Sharpen, ClearFloat, ClearWord, PassCount };
struct Code { bf2fx::Bytes pass[PassCount]; };
// Compiles all passes, or takes them from the shader store. The first time it takes seconds: any thread but the one that draws.
bool compile(const Files& files, Code& code, std::string& error);

// The passes on the card. Making one takes the driver a moment, so they are made one by one, a frame each, and the first picture of FSR does not wait for all of them.
struct Pipelines {
    bf2rhi::PipelineRef pass[PassCount];
    unsigned made = 0;
    std::string error;                          // not empty: it will not work
    bool step(bf2rhi::Device& gpu, const Code& code);       // makes the next one; true when all are there
};

struct Input {
    uint32_t width = 0, height = 0;             // of the finished picture: as `color` or larger, up to three times
    bf2rhi::TextureRef color, depth, motion;    // one size. Depth: 0 near, 1 far. Motion: from now to one frame ago, in parts of the picture, right and down, without jitter
    bf2rhi::TextureRef mask;                    // how little the older frames say about this place: 0 = trust them, 1 = only this frame counts; may be null
    float jitter[2] = { 0.0f, 0.0f };           // pixel q shows the point q - jitter
    float nearPlane = 0.1f, farPlane = 1000.0f, tangentY = 1.0f, milliseconds = 16.0f, sharpness = 0.0f;
    bool reset = false, hdr = false;
};

class Upscaler {
public:
    // Records the passes. The result (RGBA16F, alpha 1) is in output() for the next command. False with error(): nothing was recorded.
    bool run(bf2rhi::Device& gpu, bf2rhi::CommandList& list, const Pipelines& pipelines, const Input& input);
    const bf2rhi::TextureRef& output() const { return output_; }
    const std::string& error() const { return error_; }

private:
    // As the cbuffer cbFSR3Upscaler of ffx_fsr3upscaler_callbacks_hlsl.h
    struct Constants {
        int32_t renderSize[2], previousRenderSize[2], upscaleSize[2], previousUpscaleSize[2], maxRenderSize[2], maxUpscaleSize[2];
        float   deviceToViewDepth[4];
        float   jitter[2], previousJitter[2];
        float   motionScale[2], downscaleFactor[2];
        float   motionJitterCancellation[2], tanHalfFov, jitterSequenceLength;
        float   deltaTime, deltaPreExposure, viewSpaceToMeters, frameIndex;
        float   velocityFactor, reactivenessScale, shadingChangeScale, accumulationAddedPerFrame;
        float   minDisocclusionAccumulation, unused[3];
    };
    bool prepare(bf2rhi::Device& gpu, uint32_t width, uint32_t height, uint32_t outWidth, uint32_t outHeight);
    void clear(bf2rhi::CommandList& list, const bf2rhi::TextureRef& texture, float x, float y, float z, float w);
    void clearWord(bf2rhi::CommandList& list, const bf2rhi::TextureRef& texture, uint32_t value);

    std::string error_;
    const Pipelines* pipelines_ = nullptr;      // during run()
    // Names as in AMD's code. The pairs change places each frame.
    bf2rhi::TextureRef accumulation_[2], luma_[2], lumaHistory_[2], upscaled_[2];
    bf2rhi::TextureRef dilatedDepth_, dilatedMotion_, previousNearestDepth_, farthestDepth_, farthestDepthHalf_, shadingChange_, newLocks_, spdMips_, spdCounter_, reactiveMasks_, frameInfo_, noMask_, whiteExposure_, output_;
    Constants constants_ = {};
    uint32_t width_ = 0, height_ = 0, outWidth_ = 0, outHeight_ = 0;     // of the scene and of the finished picture
    unsigned frame_ = 0;
    bool first_ = true;
};

} // namespace fsr3
} // namespace bf2gfx11
