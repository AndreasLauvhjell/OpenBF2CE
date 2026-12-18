// World-side renderer-instance owner. Header placement beside ParticleSystemEmitter.cpp is [INFERRED].
#ifndef GAME_OBJECTS_FX_PARTICLESYSTEMEMITTER_H
#define GAME_OBJECTS_FX_PARTICLESYSTEMEMITTER_H

#include "ParticleSystemBase.h"

namespace dice { namespace hfe { namespace world {
class ParticleSystemEmitterTemplate;

// ELF construction and teardown access only the base, including m_instance at +0x12C.
// [INFERRED] No additional storage: no allocation site or own-field access exists in this ELF.
class ParticleSystemEmitter : public ParticleSystemBase
{
public:
    explicit ParticleSystemEmitter(const ParticleSystemEmitterTemplate* objectTemplate);
    virtual ~ParticleSystemEmitter();
    virtual unsigned int getClassID() const;
};
} } }
#endif
