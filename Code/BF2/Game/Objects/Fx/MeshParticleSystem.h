// World-side renderer-instance owner. Header placement beside MeshParticleSystem.cpp is [INFERRED].
#ifndef GAME_OBJECTS_FX_MESHPARTICLESYSTEM_H
#define GAME_OBJECTS_FX_MESHPARTICLESYSTEM_H

#include "ParticleSystemBase.h"

namespace dice { namespace hfe { namespace world {
class MeshParticleSystemTemplate;

// ELF construction and teardown access only the base, including m_instance at +0x12C.
// [INFERRED] No additional storage: no allocation site or own-field access exists in this ELF.
class MeshParticleSystem : public ParticleSystemBase
{
public:
    explicit MeshParticleSystem(const MeshParticleSystemTemplate* objectTemplate);
    virtual ~MeshParticleSystem();
    virtual unsigned int getClassID() const;
};
} } }
#endif
