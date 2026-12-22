// [CHOSEN, not recovered] OpenBF2 mod: auto-baked top-down minimap. Not retail.
//
// Retail 1.50 shows a hand-made texture, Levels/<map>/Hud/Minimap/ingameMap.dds, as the HUD minimap. With
// openbf2.hud.minimapBake 1 the client instead renders the loaded level from above, once per map, and shows
// that picture. The retail renderer already has the tool: the console command
// renderer.makeTopWorldScreen (RendDX9 0x1002C5F0) draws the whole scene with an orthographic camera into a
// 2048x2048 target and writes a .dds. This system runs that command, stitches tiles, packs the result to DXT1
// with a mip chain, caches it on disk and hands the HUD map node a texture handle for it.
//
// Client console (object openbf2, bound in Game/Main/OpenBF2MinimapBakeConsole.cpp):
//   openbf2.hud.minimapBake <0|1>        Master switch. 0 (default) = the shipped ingameMap texture.
//   openbf2.hud.minimapBake.size <n>     1024, 2048 or 4096 (default 4096). 4096 = four 2048 tiles stitched.
//                                        2048 = one capture. 1024 = one capture, halved.
//   openbf2.hud.minimapBake.cache <0|1>  1 (default) = reuse the cached file of an earlier session.
//   openbf2.hud.minimapBake.height <m>   Camera height in metres. 0 (default) = highest terrain + 50 m.
//   openbf2.hud.minimapBake.rebake 1     Bake the current map again now and show it.
//   openbf2.hud.minimapBake.log <0|1>    Print what the bake does to the console.
//
// World to image (see META\notes\hud\modern-minimap-plan.md): the image covers the square [-W/2, W/2] in x and
// z, W = GLSWorldSizeX. u = x / W + 0.5, v = 0.5 - z / W, v grows downward, north (+z) is up. The retail map
// node stretches the whole texture over that square, so icons stay aligned.
//
// Any failure falls back to the shipped texture (the handle the node already has) and logs why.
#ifndef MENU_MINIMAPBAKE_H
#define MENU_MINIMAPBAKE_H
#include "../Core/BuildConfig.h"
#if !DEDICATED
#include <string>

namespace dice { namespace meme { class System; } }

namespace dice { namespace hfe { namespace hud {
namespace minimap_bake {

const int kDefaultSize = 4096;

// The settings. Setters clamp.
int enabled();
void setEnabled(int value);
int size();
void setSize(int value);
int cache();
void setCache(int value);
int height();
void setHeight(int value);
int logEnabled();
void setLogEnabled(int value);

// Console "rebake" property: any non-zero value bakes the current map again now.
int rebakeRequested();
void setRebakeRequested(int value);

// The hook (Bf2MenuMapNode::setMinimapTexture). `retailHandle` is the texture handle the node already
// holds. Answers the baked map's handle when the switch is on and the bake works, else `retailHandle`.
int textureFor(meme::System* system, int retailHandle);

} // namespace minimap_bake
} } }
#endif
#endif
