// World-side renderer-instance owner. Header placement beside NonScreenAlignedParticleSystem.cpp is [INFERRED].
#ifndef GAME_OBJECTS_FX_NONSCREENALIGNEDPARTICLESYSTEM_H
#define GAME_OBJECTS_FX_NONSCREENALIGNEDPARTICLESYSTEM_H

#include "ParticleSystemBase.h"

namespace dice { namespace hfe { namespace world {
class NonScreenAlignedParticleSystemTemplate;

// ELF construction and teardown access only the base, including m_instance at +0x12C.
// [INFERRED] No additional storage: no allocation site or own-field access exists in this ELF.
class NonScreenAlignedParticleSystem : public ParticleSystemBase
{
public:
    explicit NonScreenAlignedParticleSystem(const NonScreenAlignedParticleSystemTemplate* objectTemplate);
    virtual ~NonScreenAlignedParticleSystem();
    virtual unsigned int getClassID() const;
};
} } }
#endif
