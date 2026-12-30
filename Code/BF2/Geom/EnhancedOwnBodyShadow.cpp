// [CHOSEN, not recovered] See EnhancedOwnBodyShadow.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedOwnBodyShadow.h"
#include "EnhancedSunMap.h"
#include "../Game/Objects/Game/SoldierShadowProxy.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../../RendDX9Abi/HfeAbi.h"
#include "../../RendDX9Abi/PluginAbi.h"
#include "../../RendDX9Abi/PluginEntry.h"       // classManager
#include <atomic>

namespace dice { namespace hfe { namespace geom {

static std::atomic<bool> g_ownBodyDrawn{false};

void enhancedNoteOwnBody(bool drawn) { g_ownBodyDrawn.store(drawn, std::memory_order_relaxed); }
bool enhancedOwnBodyDrawn() { return g_ownBodyDrawn.load(std::memory_order_relaxed) && enhancedOwnBodyShadowOn(); }

bool enhancedOwnBodyShadowOn()
{
    const ::bf2gfx11::enhanced::Switches& s = ::bf2gfx11::enhanced::get();
    return s.ownBodyShadow.load(std::memory_order_relaxed) && s.sunMap.load(std::memory_order_relaxed) && s.thingShadows.load(std::memory_order_relaxed);
}

bool enhancedOwnBodyInThings()
{
    return enhancedOwnBodyShadowOn() && enhancedSunMapAnswers().things;
}

unsigned int enhancedOwnBodyGeometry(const void* soldier, void** out, unsigned int capacity)
{
    if (!soldier || !out || !capacity || !classManager || !enhancedOwnBodyShadowOn())
        return 0;
    const openbf2::SoldierShadowService* const service = static_cast<const openbf2::SoldierShadowService*>(
        classManager->getSimpleSingleton(::renddx9abi::HostString(openbf2::soldierShadowServiceName)));
    if (!service || !service->collectForced)                               // the client has not ticked a soldier yet
        return 0;
    return service->collectForced(soldier, out, capacity);
}

} } }
#endif
