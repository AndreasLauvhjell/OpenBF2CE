#include "BfMenuHelpers.h"
#if !DEDICATED
#include "../External/BFMeme/System.h"
namespace dice { namespace meme {
// BF2.exe 0x007C3170; caller owns the copied string until after the texture call.
TextureHandle __stdcall loadMenuTexture(System* system, std::string name)
{
    return system->loadTexture(name.c_str(), true);
}
} }
#endif
