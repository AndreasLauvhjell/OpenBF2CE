// [CHOSEN, not recovered] openbf2.gfx.enhanced.sixWaySmoke, see SixWayPictures.h.

#ifdef BF2_IMAGE_RENDDX9

#include "SixWayPictures.h"
#include "../../RendDX9/Texture.h"
#include "../../RendDX9/RendDX9Base.h"
#include "../../../RendDX9Abi/EngineFile.h"
#include "../../Platform/Gfx11/EnhancedSwitches.h"

#include <cstdio>
#include <map>

namespace dice { namespace hfe { namespace geom { namespace sixway {

namespace {

// Each entry holds a reference on the texture too, so its address is not used again while the entry lives.
std::map<const void*, Pictures> s_pictures;

bool on() { return ::bf2gfx11::enhanced::smokeNow(&::bf2gfx11::enhanced::Switches::sixWaySmoke) != 0; }

} // anonymous namespace

void load(dx9rend::EngineTexture* texture, const std::string& name)
{
    if (!texture || name.empty() || !::bf2gfx11::enhanced::get().sixWaySmoke.load(std::memory_order_relaxed) || s_pictures.count(texture))
        return;
    const std::string a = name + "_6a", b = name + "_6b";
    if (!::renddx9abi::engineFileExists(a + ".dds") || !::renddx9abi::engineFileExists(b + ".dds"))
        return;
    // The texture manager gives one reference to the caller.
    const Pictures found = { static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerGetTexture(a)),
                             static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerGetTexture(b)) };
    if (found.a && found.b)
    {
        dx9rend::textureAddRef(texture);
        s_pictures[texture] = found;
        std::fprintf(stderr, "[sixWaySmoke] %s has light pictures\n", name.c_str());
        return;
    }
    dx9rend::EngineTexture* half = found.a ? found.a : found.b;
    dx9rend::textureReleaseRef(half);
}

const Pictures* find(const void* texture)
{
    if (s_pictures.empty() || !on())
        return 0;
    const std::map<const void*, Pictures>::const_iterator entry = s_pictures.find(texture);
    return entry == s_pictures.end() ? 0 : &entry->second;
}

void clear()
{
    for (std::map<const void*, Pictures>::iterator entry = s_pictures.begin(); entry != s_pictures.end(); ++entry)
    {
        dx9rend::EngineTexture* texture = static_cast<dx9rend::EngineTexture*>(const_cast<void*>(entry->first));
        dx9rend::textureReleaseRef(texture);
        dx9rend::textureReleaseRef(entry->second.a);
        dx9rend::textureReleaseRef(entry->second.b);
    }
    s_pictures.clear();
}

} } } }

#endif // BF2_IMAGE_RENDDX9
