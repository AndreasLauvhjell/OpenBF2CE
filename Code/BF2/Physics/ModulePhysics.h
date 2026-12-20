// Physics-module helpers. Header placement [INFERRED] beside ModulePhysics.cpp.
#ifndef PHYSICS_MODULEPHYSICS_H
#define PHYSICS_MODULEPHYSICS_H

#include <string>

namespace dice { namespace hfe { namespace world {
class IHeightmap;
void heightmapCluster_create(const std::string& className);
IHeightmap* getActiveHeightmap();
void collisionManager_createTemplate(const std::string& name);

// Release the current manager before creating the requested class; failure leaves null.
void setPhysicsNodeManager(unsigned int classId);
void setResponsePhysicsManager(unsigned int classId);

} } }
#endif
