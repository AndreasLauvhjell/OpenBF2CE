// [INFERRED] directory placement; ELF FILE is PlayerControlObjectUtils.cpp.
#include "PlayerControlObjectUtils.h"
#include "../EngineTemplate.h"
#include "../IObject.h"
#include "../ObjectLayoutAccess.h"
#include "../../../Core/Ids.h"

namespace dice { namespace hfe { namespace world {
// ELF 0x081A3B90..0x081A3C08: sibling recursion precedes the virtual child lookup.
IObject* findHelicopterMainEngineObject(IObject* object)
{
    while (object)
    {
        const IObjectTemplate* t = object_detail::LayoutAccess::objectTemplate(object);
        if (t && t->getClassID() == CID_EngineTemplate)
        {
            IEngineTemplate* engine = static_cast<IEngineTemplate*>(t->queryInterface(0x8C230));
            if (engine->getEngineType() == 33)
                return object;
        }
        IObject* found = findHelicopterMainEngineObject(object_detail::LayoutAccess::sibling(object));
        if (found)
            return found;
        object = object->getChild();
    }
    return 0;
}
} } }
