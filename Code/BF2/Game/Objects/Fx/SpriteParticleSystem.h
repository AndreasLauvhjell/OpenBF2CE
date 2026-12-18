// World-side renderer-instance owner. Header placement beside SpriteParticleSystem.cpp is [INFERRED].
#ifndef GAME_OBJECTS_FX_SPRITEPARTICLESYSTEM_H
#define GAME_OBJECTS_FX_SPRITEPARTICLESYSTEM_H

#include "ParticleSystemBase.h"

namespace dice { namespace hfe { namespace world {
class SpriteParticleSystemTemplate;

// ELF construction and teardown access only the base, including m_instance at +0x12C.
// [INFERRED] No additional storage: no allocation site or own-field access exists in this ELF.
class SpriteParticleSystem : public ParticleSystemBase
{
public:
    explicit SpriteParticleSystem(const SpriteParticleSystemTemplate* objectTemplate);
    virtual ~SpriteParticleSystem();
    virtual unsigned int getClassID() const;
};
} } }
#endif
