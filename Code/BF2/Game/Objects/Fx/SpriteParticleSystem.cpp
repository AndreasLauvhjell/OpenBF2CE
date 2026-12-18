// SpriteParticleSystem.cpp is the attested ELF translation unit; directory placement is [INFERRED].
#include "SpriteParticleSystem.h"
#include "ParticleSystemTemplates.h"
#include "../../../Core/ClassManager.h"
#include "../../../Core/Ids.h"
#include "../../../Geom/ParticleSystem/ParticleSystemManager.h"

namespace dice { namespace hfe {
extern ClassManager* classManager;
namespace world {

// ELF 8212060 / 8212110: the singleton-name temporary dies before the null test.
SpriteParticleSystem::SpriteParticleSystem(const SpriteParticleSystemTemplate* objectTemplate)
    : ParticleSystemBase(objectTemplate)
{
    geom::IParticleSystemManager* manager = geom::asParticleSystemManager(
        classManager->getSingleton(std::string("ParticleSystemManager")));
    if (manager)
        m_instance = manager->createInstance(objectTemplate->m_impl);
}

// ELF 82121C0 / 82121F0 / 8212220: only base teardown; instance removal belongs to destroy().
SpriteParticleSystem::~SpriteParticleSystem() {}

// ELF 82122E0.
unsigned int SpriteParticleSystem::getClassID() const { return CID_SpriteParticleSystem; }

static_assert(sizeof(SpriteParticleSystem) == sizeof(ParticleSystemBase),
              "SpriteParticleSystem adds no fields to ParticleSystemBase");
} } }
