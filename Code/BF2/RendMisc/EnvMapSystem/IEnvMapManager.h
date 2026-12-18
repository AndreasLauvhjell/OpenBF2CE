// Shared environment-map manager contract (IID 820202).
// Header placement and method names are [INFERRED]; slot order is RendDX9 table 0x102224FC.
#ifndef BF2_REND_IENVMAPMANAGER_H
#define BF2_REND_IENVMAPMANAGER_H

#include "../../Core/IBase.h"
#include <string>

namespace dice { namespace hfe {
namespace world { class EditableEnvMapObject; }
namespace Rend {
class EnvMapObject;
class EnvMapObjectTemplate;

class IEnvMapManager : public IBase
{
public:
    virtual void reset() = 0;                                      // +0x10
    // ELF 0x082019BD/0x08201A7D pass the world object's unchanged this pointer.
    // PE 0x101BFA10 forwards it to 0x101C4150, which stores it at object +0x08.
    virtual EnvMapObject* createObject(world::EditableEnvMapObject* owner) = 0; // +0x14
    virtual void queueRemoval(EnvMapObject*) = 0;                   // +0x18
    virtual EnvMapObjectTemplate* getTemplate(const std::string&) = 0; // +0x1C
    virtual void removeTemplate(EnvMapObjectTemplate*) = 0;         // +0x20
    virtual void setEnabled(bool) = 0;                             // +0x24
    virtual bool getEnabled() const = 0;                           // +0x28
    virtual void setPerPixelEnabled(bool) = 0;                     // +0x2C
    virtual bool getPerPixelEnabled() const = 0;                    // +0x30
    virtual bool loadInfo(const std::string&) = 0;                 // +0x34
    virtual void clear() = 0;                                      // +0x38
};
} } }

#endif
