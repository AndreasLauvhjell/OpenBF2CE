// ModulePhysics.cpp is attested by the ELF translation-unit symbol; directory [INFERRED].
#include "ModulePhysics.h"
#include "PhysicsNodeManager.h"
#include "ResponsePhysicsManager.h"
#include "HeightmapCluster.h"
#include "CollisionManager.h"
#include "CollisionMeshTemplate.h"
#include "../Core/ClassManager.h"
#include "../Core/Ids.h"
#include "../IO/Console/Console.h"

namespace dice { namespace hfe {
extern ClassManager* classManager;
namespace world {
extern PhysicsNodeManager* physicsNodeManager;
extern ResponsePhysicsManager* responsePhysicsManager;
extern IBase* heightmapCluster;

// ELF 0x08841550: strip from the last Editable occurrence, then register on a class-name hit.
// [CHOSEN, not recovered] Temporary lifetime spelling: ELF keeps the qualified class
// name as a local through registration, destroying it at 0x08841618; this expression
// destroys it after getClassID. No registration argument refers to that string.
void heightmapCluster_create(const std::string& className)
{
    std::string base;
    base = std::string(className, 0, className.rfind("Editable"));
    unsigned int cid;
    if (classManager->getClassID("dice.hfe.world." + base, cid))
    {
        SingletonRegInfo info{"HeightmapCluster", &heightmapCluster, IID_IHeightmapCluster, cid, 2};
        classManager->registerSingleton(info);
    }
}

// ELF 0x08841730.
IHeightmap* getActiveHeightmap()
{
    return heightmapCluster
        ? static_cast<IHeightmapCluster*>(heightmapCluster)->getActiveHeightmap() : 0;
}

// ELF 0x08841890: existing parts receive the current script directory; new templates use create.
void collisionManager_createTemplate(const std::string& name)
{
    CollisionMeshTemplate* const value = collisionManager->getCollisionMeshTemplate(name);
    if (value)
        value->m_directory = io::mainConsole->getWorkingPath() + std::string("Meshes/");
    else
        collisionManager->create(name);
}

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
