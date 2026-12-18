// World-side renderer-instance owner. Header placement beside TrailSystem.cpp is [INFERRED].
#ifndef GAME_OBJECTS_FX_TRAILSYSTEM_H
#define GAME_OBJECTS_FX_TRAILSYSTEM_H

#include "ParticleSystemBase.h"

namespace dice { namespace hfe { namespace world {
class TrailSystemTemplate;

// ELF construction and teardown access only the base, including m_instance at +0x12C.
// [INFERRED] No additional storage: no allocation site or own-field access exists in this ELF.
class TrailSystem : public ParticleSystemBase
{
public:
    explicit TrailSystem(const TrailSystemTemplate* objectTemplate);
    virtual ~TrailSystem();
    virtual unsigned int getClassID() const;
};
} } }
#endif
