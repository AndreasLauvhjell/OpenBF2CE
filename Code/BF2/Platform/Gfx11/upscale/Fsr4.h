// [CHOSEN, not recovered] FSR 4.1 from AMD's own library, which the PLAYER puts beside the game: amd_fidelityfx_upscaler_dx12.dll (64-bit, signed, from the FidelityFX SDK 2.x). The library is not part
// of this project and is never shipped with it. Without it, or on a card that it has no FSR 4 for, state() is None and FSR 3.1 (Fsr3.h) draws. D3D12 only.
#pragma once
#include "Fsr3.h"
#include <memory>

namespace bf2gfx11 {
namespace fsr4 {

class Upscaler {
public:
    enum State { Working, Ready, None };
    // Draw thread. Looks for the library and prepares it for this size, on a thread of its own: Working until that is done. A new size starts again. None is for good; it is in the log once.
    State state(bf2rhi::Device& gpu, uint32_t width, uint32_t height, bool hdr);
    // Only after Ready. Records the work of the library; the result (RGBA16F) is in output() for the next command. False: nothing was recorded, and state() is None from now on.
    bool run(bf2rhi::Device& gpu, bf2rhi::CommandList& list, const fsr3::Input& input);
    const bf2rhi::TextureRef& output() const { return output_; }

private:
    struct Making;
    std::shared_ptr<Making> making_;            // shared with the thread that prepares it
    bf2rhi::TextureRef output_;
    uint32_t width_ = 0, height_ = 0;
    bool hdr_ = false, none_ = false, first_ = true;
};

} // namespace fsr4
} // namespace bf2gfx11
