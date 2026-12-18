// ModulePhysics.cpp is attested by the ELF translation-unit symbol; directory [INFERRED].
#include "ModulePhysics.h"
#include "PhysicsNodeManager.h"
#include "ResponsePhysicsManager.h"
#include "../Core/ClassManager.h"
#include "../Core/Ids.h"

namespace dice { namespace hfe {
extern ClassManager* classManager;
namespace world {
extern PhysicsNodeManager* physicsNodeManager;
extern ResponsePhysicsManager* responsePhysicsManager;

// ELF 0x088417D0: clear the old singleton after release, before the factory call.
void setPhysicsNodeManager(unsigned int classId)
{
    if (physicsNodeManager)
    {
        physicsNodeManager->release();
        physicsNodeManager = 0;
    }
    physicsNodeManager = static_cast<PhysicsNodeManager*>(
        classManager->createInstance(classId, IID_IPhysicsNodeManager, 0));
}

// ELF 0x08841830: the response manager follows the same ownership sequence.
void setResponsePhysicsManager(unsigned int classId)
{
    if (responsePhysicsManager)
    {
        responsePhysicsManager->release();
        responsePhysicsManager = 0;
    }
    responsePhysicsManager = static_cast<ResponsePhysicsManager*>(
        classManager->createInstance(classId, IID_IResponsePhysicsManager, 0));
}

} } }
