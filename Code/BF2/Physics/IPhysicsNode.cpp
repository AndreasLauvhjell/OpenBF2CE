// Shared physics-node interface lifecycle. [INFERRED] Source placement beside its header.

#include "IPhysicsNode.h"

#include <cstdlib>                     // abort() - yes, really; see the destructor
#if defined(_MSC_VER)
#include <intrin.h>
#endif

#include "PhysicsNodeManager.h"        // physicsNodeManager, getPhysicsNodeList

namespace dice {
namespace hfe {
namespace world {

extern PhysicsNodeManager* physicsNodeManager;   // ds:0x8B27844, Core/Globals.cpp - attested

// `m_listPosition = end()` = "not in any manager list".
// physicsNodeManager is read unguarded, as shipped - the manager exists from initSingletons on.
IPhysicsNode::IPhysicsNode()
{
    m_listPosition = physicsNodeManager->getPhysicsNodeList().end();
}

// Requires removal from the manager list before destruction.
// BF2.exe 0x70A3B0 / dedicated PE 0x6B8FF0 compare the end sentinel and trap
// at 0x70A3CF / 0x6B900F. ELF D0 0x835BF10 aborts at 0x835BF4B.
IPhysicsNode::~IPhysicsNode()
{
    if (m_listPosition != physicsNodeManager->getPhysicsNodeList().end())
    {
#if defined(_MSC_VER)
        __debugbreak();
#else
        abort();
#endif
    }
}

} // namespace world
} // namespace hfe
} // namespace dice
