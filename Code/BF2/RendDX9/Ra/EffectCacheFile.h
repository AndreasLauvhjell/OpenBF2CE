// [CHOSEN, not recovered] One compiled Ra effect in the cache (.cfx file).
//
// Retail writes the bytes of the effect, each XORed with its index, and trusts the file when it is newer than its source. A source in a zip has
// no time stamp, so a changed shader zip was never noticed. Here a header stands in front: the content number of the shader files the effect was
// made from (ShaderSet.h), its size and a check sum. A file with another content number, a file that a killed game cut off and a file of retail
// are not used, and the effect is built again. The folder is shaderset::cacheFolder(); retail's own cache folder is never read or written.
#ifndef BF2_RENDDX9_RA_EFFECTCACHEFILE_H
#define BF2_RENDDX9_RA_EFFECTCACHEFILE_H

#include <cstddef>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace dx9rend {
namespace Ra {

/// True when the file holds a whole effect that was made from the shader files the game sees now. Its bytes go to `effect`. With a null `effect`
/// only the header is read, and only once per file: the warm-up asks for about 1330 of them at every level load.
/// Called on the thread that builds effects.
bool readEffectCacheFile(const std::string& path, std::vector<char>* effect);
/// False when the file cannot be written.
bool writeEffectCacheFile(const std::string& path, const void* effect, std::size_t size);

/// A 32-bit number made from a text: a short name for the graphics card, the end of a long file name.
unsigned int effectCacheNumber(const char* data, std::size_t size);
/// The file name (without folder and extension) for an effect: its own name, cut when it is long. The names of the longest permutations and a
/// folder with the names of a mod and a shader set would not fit in the 260 characters of a Windows path.
std::string effectCacheName(const std::string& stem);

} // namespace Ra
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif
