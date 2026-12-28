// [CHOSEN, not recovered] DX12 renderer: one colour for two or four pixels where the picture is even (openbf2.gfx.coarseShading, variable rate shading of D3D12, tier 2).
//
// The heavy pixel shaders of the enhanced shaders work out light, shadow and mirrors for each pixel, also in a dark corner or on a plain wall where the neighbours get the same colour.
// - After a frame two small compute draws look at the finished picture, as the player sees it: how much do neighbours differ in each square of 8 x 8 pixels, beside each other and above
//   each other. The next frame uses one colour for two pixels beside each other, above each other, or for 2 x 2, where that is below the limit in the square and in the eight round it.
// - Dark places need no rule of their own: there the differences on the screen are small. The finished picture has the exposure in it, so a dark hangar with an open eye counts as bright.
// - Only solid things count (rhi: DrawFacts::coarse), and smoke and water, each behind its own switch. Leaves, grass, fences, glass, the HUD and every draw over the whole screen stay fine, and so do the edges of all triangles.
// - One square of sixteen is drawn fine in each frame, in turn: detail that a coarse square cannot show is found again.
// Cards: Radeon RX 6000, GeForce RTX 20, GTX 16, Arc and newer. The others, DX11 and a multisampled picture: nothing happens, and the log says so once.
#pragma once
#include "../rhi/Rhi.h"
#include <atomic>

namespace bf2d9 {

// 0 = off (the default), 1 to 3 = neighbours may differ by at most 3, 5 or 8 steps of the 255 of the screen. Live, any thread.
std::atomic<int>& coarseShading();
// The same for smoke and dust of the 2026 shaders: each layer of a cloud works out light and shadow for each pixel, and a thick cloud has many layers and little detail. Both on: the level of
// coarseShading counts for both, there is one picture.
std::atomic<int>& coarseSmoke();
// The same for water: its shader is as heavy as that of a wall, and calm water or a flat mirror of the bank has little detail. Glitter and foam stay fine. Its level counts last.
std::atomic<int>& coarseWater();

// A target with a depth picture was drawn into. The largest one that has nearly the size of the back buffer is the picture of the world: look() takes it from here. Any thread.
void coarseTargetSeen(uint32_t width, uint32_t height);
// An upscaler made the picture of this frame from a world of this size (UpscaleInput::color). That world gets the rates of the next frame, also when it is much smaller than the screen. Once per frame, any thread.
void coarseWorldUpscaled(uint32_t width, uint32_t height);

// Of the device that presents. Its thread only.
class CoarseShading {
public:
    // At the end of a frame, outside a pass: records the two draws that look at `picture`. False: off, or not possible.
    // The target that the world is drawn into (coarseTargetSeen) can be larger than the picture: when Windows makes a window smaller than the resolution that was asked for, the back buffer has
    // the size of the window and the world keeps the resolution. With an upscaler it is smaller (coarseWorldUpscaled).
    bool look(bf2rhi::Device& gpu, bf2rhi::CommandList& list, const bf2rhi::TextureRef& picture);
    // The rates for the next frame, for a target of the size of the world. Empty: all fine.
    const bf2rhi::TextureRef& rates() const { return rates_; }
    uint8_t kinds() const { return kinds_; }  // bf2rhi::CoarseKind: what they count for
    void forget();

private:
    bool prepare(bf2rhi::Device& gpu, uint32_t width, uint32_t height, uint32_t targetWidth, uint32_t targetHeight);
    bf2rhi::PipelineRef measure_, choose_;
    bf2rhi::TextureRef differences_, made_, rates_;
    uint32_t width_ = 0, height_ = 0, targetWidth_ = 0, targetHeight_ = 0, tile_ = 0, frame_ = 0;
    uint8_t kinds_ = 0;
    bool failed_ = false;
};

} // namespace bf2d9
