// [CHOSEN, not recovered] DX12 renderer: HDR10 (openbf2.gfx.hdr). The switches and the side of the screen; the picture above white comes from the shaders (../HdrOutput.h).
//
// The game draws into its common back buffer of 8 bits, with HUD, menus and films. Only the last step changes: Present draws the back buffer into a swap chain of 10 bits instead of copying it,
// and kHdrOutputShader makes nits of the numbers. So screenshots, picture in picture and upscaling stay as they are.
// - The screen is asked, never forced: HDR must be on in Windows for the screen that shows the most of the window. When that changes, the game follows within a second.
// - In full screen another swap chain is made on the thread of the window, in the way of Alt+Tab (D9FullScreen.h). In a window the draw thread changes the buffers.
// - Switch off, no HDR screen, DX9, DX11 or Windows refuses: Present copies as always, and the log says why once.
#pragma once
#include "../rhi/Rhi.h"
#include <atomic>

namespace bf2d9 {

// Live, any thread.
struct HdrWish {
    std::atomic<bool> on{ false };
    std::atomic<float> white{ 0.0f };           // nits of the white of the picture and the HUD. 0 = as normal programs in Windows
    std::atomic<float> brightest{ 0.0f };       // nits of the brightest light. 0 = what the screen says
};
HdrWish& hdrWish();

// Of the device that presents. Its draw thread only.
struct HdrState {
    void* monitor = nullptr;
    bf2rhi::ScreenLight light;                  // of that screen
    unsigned long long nextLook = 0;            // milliseconds
    bool wished = false;                        // the switch at the last look
    bool refused = false;                       // it was tried on this screen; not again until something changes
    float white = 0.0f, brightest = 0.0f;       // nits that the picture gets now
    bf2rhi::ShaderRef vertex, pixel;
    unsigned frame = 0;                         // for the pattern that hides the steps of 10 bits
    bf2rhi::TextureRef resolved;                // the back buffer without multisampling
};

} // namespace bf2d9
