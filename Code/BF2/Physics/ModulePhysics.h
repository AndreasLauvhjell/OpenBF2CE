// Physics-module helpers. Header placement [INFERRED] beside ModulePhysics.cpp.
#ifndef PHYSICS_MODULEPHYSICS_H
#define PHYSICS_MODULEPHYSICS_H

namespace dice { namespace hfe { namespace world {

// Release the current manager before creating the requested class; failure leaves null.
void setPhysicsNodeManager(unsigned int classId);
void setResponsePhysicsManager(unsigned int classId);

} } }
#endif
