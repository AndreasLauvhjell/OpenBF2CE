// [CHOSEN, not recovered] Gives the D3D9 device to the modern menu in the executable
// (Code/BF2/Menu/Modern). Looked up with GetProcAddress, so no import library is needed.
#if defined(BF2_IMAGE_RENDDX9)
#include "RendDX9Base.h"

extern "C" __declspec(dllexport) void* bf2GetRenderDevice()
{
    return ::dice::hfe::dx9rend::renderDevice();
}
#endif
