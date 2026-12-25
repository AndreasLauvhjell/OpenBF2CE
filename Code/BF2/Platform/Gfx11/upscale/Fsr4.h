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
    // The size of the scene and the one of the finished picture.
    struct Size {
        uint32_t width, height, outWidth, outHeight;
        bool operator==(const Size& o) const { return width == o.width && height == o.height && outWidth == o.outWidth && outHeight == o.outHeight; }
    };
    // Draw thread, once per frame. Looks for the library and prepares it for this size, on a thread of its own: Working until that is done. A new size starts again, but only when it has stayed for
    // some frames: on the way from one mode to another the scene has full size for a moment, and the library needs hundreds of megabytes for each size. None is for good; it is in the log once.
    State state(bf2rhi::Device& gpu, const Size& size, bool hdr);
    // Only after Ready. Records the work of the library; the result (RGBA16F) is in output() for the next command. False: nothing was recorded, and state() is None from now on.
    bool run(bf2rhi::Device& gpu, bf2rhi::CommandList& list, const fsr3::Input& input);
    const bf2rhi::TextureRef& output() const { return output_; }
    // The library has taken its first frames without a failure, so output() can be shown. More frames than can wait between here and the card.
    bool proven() const { return frames_ >= kUnseen; }

private:
    enum : unsigned { kUnseen = 8, kSteady = 16 };
    struct Making;
    std::shared_ptr<Making> making_;            // shared with the thread that prepares it
    bf2rhi::TextureRef output_;
    Size size_ = { 0, 0, 0, 0 };
    unsigned steady_ = 0;                       // frames with this size, up to kSteady
    bool hdr_ = false, none_ = false, first_ = true;
    unsigned frames_ = 0;
};

} // namespace fsr4
} // namespace bf2gfx11
