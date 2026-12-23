// [CHOSEN, not recovered] See EffectCacheFile.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EffectCacheFile.h"
#include "../ShaderSet.h"
#include "../../../RendDX9Abi/EngineFile.h"

#include <cstdio>
#include <cstring>
#include <mutex>
#include <set>

namespace dice {
namespace hfe {
namespace dx9rend {
namespace Ra {

namespace {

struct Header
{
    char               magic[8];
    unsigned long long content;      // shaderset::contentHash()
    unsigned int       size;         // bytes behind the header
    unsigned int       check;        // effectCacheNumber of the effect
};
static_assert(sizeof(Header) == 24, "the header is written as it is in memory");
const char kMagic[8] = { 'O', 'B', 'F', '2', 'C', 'F', 'X', '1' };

std::mutex            g_lock;
std::set<std::string> g_known;       // files whose header was right, all for g_content
unsigned long long    g_content = 0;

bool known(const std::string& path, unsigned long long content, bool add)
{
    std::lock_guard<std::mutex> guard(g_lock);
    if (g_content != content)
    {
        g_known.clear();
        g_content = content;
    }
    if (add)
        g_known.insert(path);
    return g_known.count(path) != 0;
}

void turn(char* data, std::size_t size)
{
    for (std::size_t i = 0; i < size; ++i)
        data[i] = static_cast<char>(data[i] ^ static_cast<char>(i));
}

} // namespace

bool readEffectCacheFile(const std::string& path, std::vector<char>* effect)
{
    const unsigned long long content = shaderset::contentHash();
    if (!effect && known(path, content, false))
        return true;

    ::renddx9abi::EngineStream file;
    Header header;
    if (!file.open(path, 2, 0, 0) || file.read(&header, sizeof(header)) != sizeof(header)
        || std::memcmp(header.magic, kMagic, sizeof(kMagic)) != 0 || header.content != content || header.size == 0
        || static_cast<unsigned long long>(file.getSize()) != sizeof(header) + static_cast<unsigned long long>(header.size))
        return false;
    if (effect)
    {
        effect->resize(header.size);
        if (file.read(&(*effect)[0], header.size) != header.size)
            return false;
        turn(&(*effect)[0], header.size);
        if (effectCacheNumber(&(*effect)[0], header.size) != header.check)
            return false;
    }
    return known(path, content, true);
}

bool writeEffectCacheFile(const std::string& path, const void* effect, std::size_t size)
{
    std::vector<char> bytes(sizeof(Header) + size);
    Header header;
    std::memcpy(header.magic, kMagic, sizeof(kMagic));
    header.content = shaderset::contentHash();
    header.size    = static_cast<unsigned int>(size);
    header.check   = effectCacheNumber(static_cast<const char*>(effect), size);
    std::memcpy(&bytes[0], &header, sizeof(header));
    if (size != 0)
    {
        std::memcpy(&bytes[sizeof(header)], effect, size);
        turn(&bytes[sizeof(header)], size);
    }
    ::renddx9abi::EngineStream file;
    if (!file.open(path, 0, 2, 0))       // FileManager +0x18, the write pair of PE 0x10033170
        return false;
    return static_cast<unsigned int>(file.stream()->write(&bytes[0], static_cast<unsigned int>(bytes.size()))) == bytes.size();
}

unsigned int effectCacheNumber(const char* data, std::size_t size)
{
    unsigned int hash = 2166136261u;
    for (std::size_t i = 0; i < size; ++i)
        hash = (hash ^ static_cast<unsigned char>(data[i])) * 16777619u;
    return hash;
}

std::string effectCacheName(const std::string& stem)
{
    if (stem.size() <= 56)
        return stem;
    char rest[12];
    std::snprintf(rest, sizeof(rest), "-%08x", effectCacheNumber(stem.data(), stem.size()));
    return stem.substr(0, 47) + rest;
}

} // namespace Ra
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
