// [CHOSEN, not recovered] Gives the D3D9 device and the Bink player to the modern menu in the
// executable (Code/BF2/Menu/Modern). Looked up with GetProcAddress, so no import library is needed.
#if defined(BF2_IMAGE_RENDDX9)
#include "RendDX9Base.h"
#include "../Core/IBase.h"

#include <d3d9.h>

namespace dice { namespace hfe { namespace geom {
// GeomMisc/MenuRend/Video.cpp
void* videoCreateAndOpen(const char* path);
void  videoDoFrame(void* video);
void* videoFrameD3DTexture(void* video);
void  videoSize(void* video, unsigned int* width, unsigned int* height);
} } }

extern "C" __declspec(dllexport) void* bf2GetRenderDevice()
{
    return ::dice::hfe::dx9rend::renderDevice();
}

// A movie by its path below a mod or the game folder. Null when it is not there.
extern "C" __declspec(dllexport) void* bf2ModernVideoOpen(const char* path)
{
    return ::dice::hfe::geom::videoCreateAndOpen(path);
}

extern "C" __declspec(dllexport) void bf2ModernVideoClose(void* video)
{
    if (video)
        static_cast<::dice::hfe::IBase*>(video)->release();
}

// Advances the movie when its clock says so and returns the IDirect3DTexture9 that holds it.
extern "C" __declspec(dllexport) void* bf2ModernVideoFrame(void* video, int* width, int* height,
                                                           float* u, float* v)
{
    namespace geom = ::dice::hfe::geom;
    geom::videoDoFrame(video);
    IDirect3DTexture9* texture = static_cast<IDirect3DTexture9*>(geom::videoFrameD3DTexture(video));
    D3DSURFACE_DESC desc = {};
    if (!texture || FAILED(texture->GetLevelDesc(0, &desc)) || !desc.Width || !desc.Height)
        return nullptr;
    unsigned int w = 0, h = 0;
    geom::videoSize(video, &w, &h);
    *width = static_cast<int>(w);
    *height = static_cast<int>(h);
    *u = static_cast<float>(w) / desc.Width;           // the texture may be rounded up
    *v = static_cast<float>(h) / desc.Height;
    return texture;
}
#endif
