// Nonvirtual menu adapters; source placement and names [INFERRED].
#ifndef MENU_BFMENUHELPERS_H
#define MENU_BFMENUHELPERS_H
#include "../External/BFMeme/Object.h"
#if !DEDICATED
#include <string>
namespace dice { namespace meme {
TextureHandle __stdcall loadMenuTexture(System*, std::string name);
} }
#endif
#endif
