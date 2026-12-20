// Win32 host/plugin ABI declarations. File organization [CHOSEN, not recovered].
// [PLATFORM] MSVC uses one deleting-destructor slot where Itanium uses two; ClassManager has
// 26 PE slots, so methods after its destructor sit four bytes below their ELF counterparts.
// Keep this boundary's declaration order; its containers are the shared std types (issue #7).

#ifndef RENDDX9ABI_HFEABI_H
#define RENDDX9ABI_HFEABI_H

#include "PluginAbi.h"

namespace dice {
namespace hfe {


// Eight-slot module interface. init and close return bool; preserve inherited slot order.
class IModule : public IClassServer
{
public:
    virtual bool init() = 0;                                     // +0x18
    virtual bool close() = 0;                                    // +0x1C

protected:
    ~IModule() {}
};

// IClassManager is declared by Core/ClassManager.h (included through PluginAbi.h).
// Keep one canonical interface: its real virtual destructor supplies one MSVC slot
// and two Itanium slots without reserved placeholder methods.


} // namespace hfe
} // namespace dice

#endif // RENDDX9ABI_HFEABI_H
