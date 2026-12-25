// [CHOSEN, not recovered] The way from the renderer into an image upscaler that runs as compute shaders: FSR 3.1 (openbf2.gfx.enhanced.fsr, ../upscale/Fsr3.h),
// or FSR 4.1 from AMD's library when the player has put that beside the game (../upscale/Fsr4.h). D3D12 only. No engine types here.
//
// BF2_DX12_UPSCALECOPY [TEMP] tests the way without FSR. 1: the finished picture of temporalAA goes through a compute shader that only copies it; the picture must stay the same.
// 2: that copy stands in for FSR, so openbf2.gfx.enhanced.fsr 1 runs through all its steps; the picture is right but trembles by less than a pixel.
// RETIRE-WHEN: FSR runs in the game.
#pragma once
#include <map>
#include <string>

struct IDirect3DDevice9;
struct IDirect3DBaseTexture9;

namespace bf2gfx11 {

struct UpscaleInput {
    IDirect3DBaseTexture9* color = nullptr;     // the scene before exposure, bloom and HUD
    IDirect3DBaseTexture9* depth = nullptr;     // R32F, 0 near, 1 far, world and weapon in one projection
    IDirect3DBaseTexture9* motion = nullptr;    // G16R16F, from the place now to the place one frame ago, in parts of the screen, right and down, without the shift
    IDirect3DBaseTexture9* mask = nullptr;      // one number: 0 = the older frames are right here, 1 = they are not; may be null. Only FSR 3.1 uses it
    IDirect3DBaseTexture9* output = nullptr;    // A16B16G16R16F render target of the size of the finished picture
    float jitter[2] = { 0.0f, 0.0f };           // shift of this frame in pixels of the scene: pixel q shows the point q - shift
    float nearPlane = 0.1f, farPlane = 1000.0f; // metres
    float tangentY = 1.0f;                      // of half the vertical field of view
    float milliseconds = 0.0f;                  // since the last frame
    float sharpness = 0.0f;                     // 0..1
    bool  reset = false;                        // the older frames do not fit any more
    bool  builtIn = false;                      // FSR 3.1 also when AMD's library is there
    bool  hdr = false;                          // the scene holds light above white
};

// The shader files that FSR is made of, by name without a folder. True until upscalerGiveFiles was called; then nothing has to be read.
bool upscalerWantsFiles();
const char* const* upscalerFiles(unsigned& count);
// Compiles them on a thread of its own: seconds the first time, later they come from the shader store.
void upscalerGiveFiles(std::map<std::string, std::string>&& files);
// Draw thread. True when upscale() can work on this device now. False while the shaders are not ready, and for good after a failure, which is in the log once.
bool upscalerAvailable(IDirect3DDevice9* device);
// Draw thread, not while a drawing context records. False: nothing was written, and upscalerAvailable() is false until upscaleRelease(true).
bool upscale(IDirect3DDevice9* device, const UpscaleInput& input);
// Frees the textures and shaders; the next call makes them again. again = true: what failed before may work now (lost device, other render path).
void upscaleRelease(bool again);

// [TEMP] BF2_DX12_UPSCALECOPY=1: sends `texture` (a render target that is not selected) through the copy shader and back.
bool upscaleCopyTestOn();
void upscaleCopyTest(IDirect3DDevice9* device, IDirect3DBaseTexture9* texture);

} // namespace bf2gfx11
