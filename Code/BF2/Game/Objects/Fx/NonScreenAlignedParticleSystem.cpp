// NonScreenAlignedParticleSystem.cpp is the attested ELF translation unit; directory placement is [INFERRED].
#include "NonScreenAlignedParticleSystem.h"
#include "ParticleSystemTemplates.h"
#include "../../../Core/ClassManager.h"
#include "../../../Core/Ids.h"
#include "../../../Geom/ParticleSystem/ParticleSystemManager.h"

namespace dice { namespace hfe {
extern ClassManager* classManager;
namespace world {

// ELF 8204AA0 / 8204B50: the singleton-name temporary dies before the null test.
NonScreenAlignedParticleSystem::NonScreenAlignedParticleSystem(const NonScreenAlignedParticleSystemTemplate* objectTemplate)
    : ParticleSystemBase(objectTemplate)
{
    geom::IParticleSystemManager* manager = geom::asParticleSystemManager(
        classManager->getSingleton(std::string("ParticleSystemManager")));
    if (manager)
        m_instance = manager->createInstance(objectTemplate->m_impl);
}

// ELF 8204C00 / 8204C30 / 8204C60: only base teardown; instance removal belongs to destroy().
NonScreenAlignedParticleSystem::~NonScreenAlignedParticleSystem() {}

// ELF 8204D20.
unsigned int NonScreenAlignedParticleSystem::getClassID() const { return CID_NonScreenAlignedParticleSystem; }

static_assert(sizeof(NonScreenAlignedParticleSystem) == sizeof(ParticleSystemBase),
              "NonScreenAlignedParticleSystem adds no fields to ParticleSystemBase");
} } }
