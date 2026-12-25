#ifndef BF2_RENDDX9_TEXTUREFIT_H
#define BF2_RENDDX9_TEXTUREFIT_H

// [CHOSEN, not recovered] openbf2.gfx.textureFit. Large textures of mods on a card with too little memory.
//
// When the textures of a map need more memory than the card has, Windows moves them between the card and the memory of the
// computer while the game runs, and the picture stops each time. With the switch on, the loader adds up the texture files
// before it opens them. If they do not fit, the largest ones start with a smaller mip, one step at a time, until all of them fit.
// This is the same step that the texture quality of the video options takes, but only where it is needed, and not for textures
// that the engine keeps out of that option. A map that fits is loaded as before.
//
// 0 = off. 1 = 65 % of the memory that Windows allows the game on this card; the rest is for render targets, meshes and
// shadow maps. 64 or more = that many MB, to try it out. Read when a map loads.

#include <atomic>
#include <stddef.h>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace dx9rend {
namespace texturefit {

std::atomic<int>& setting();

// The bytes that textures may use, 0 = no limit (the switch is off, or the system does not tell). Asks the system only when a map
// loads (`fresh`) or the switch has changed.
unsigned long long limit(bool fresh);

// What the plan has to know about one texture file.
struct File
{
    std::string path;
    unsigned long long bytes;       // of the picture data
    unsigned int width, height, mips;
    bool canSkip;                   // a flat texture with mips that takes part in the texture quality
    int skip;                       // answer: mips to leave out
};

enum { HeaderBytes = 128, SmallestSide = 512, SmallFile = 1 << 20 };

// Reads the start of a DDS file. False: no flat DDS texture with mips.
bool readHeader(const unsigned char* header, size_t size, File& file);

// Fills `skip` so that the files and the `used` bytes fit in `room`, as far as that is possible without a side below SmallestSide.
// The answer depends on the files only, not on their order. Returns the bytes that all of them need then, with `used`.
unsigned long long plan(std::vector<File>& files, unsigned long long used, unsigned long long room);

// The answers of the plan for the files that the loader opens next.
void remember(const std::vector<File>& files);
void forget();
// Mips to leave out of the file. -1 = the plan did not see it.
int planned(const std::string& path);

} // namespace texturefit
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif
