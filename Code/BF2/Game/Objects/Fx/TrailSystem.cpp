// TrailSystem.cpp is the attested ELF translation unit; directory placement is [INFERRED].
#include "TrailSystem.h"
#include "ParticleSystemTemplates.h"
#include "../../../Core/ClassManager.h"
#include "../../../Core/Ids.h"
#include "../../../Geom/ParticleSystem/ParticleSystemManager.h"

namespace dice { namespace hfe {
extern ClassManager* classManager;
namespace world {

// ELF 8213B80 / 8213C30: the singleton-name temporary dies before the null test.
TrailSystem::TrailSystem(const TrailSystemTemplate* objectTemplate)
    : ParticleSystemBase(objectTemplate)
{
    geom::IParticleSystemManager* manager = geom::asParticleSystemManager(
        classManager->getSingleton(std::string("ParticleSystemManager")));
    if (manager)
        m_instance = manager->createInstance(objectTemplate->m_impl);
}

// ELF 8213CE0 / 8213D10 / 8213D40: only base teardown; instance removal belongs to destroy().
TrailSystem::~TrailSystem() {}

// ELF 8213E00.
unsigned int TrailSystem::getClassID() const { return CID_TrailSystem; }

static_assert(sizeof(TrailSystem) == sizeof(ParticleSystemBase),
              "TrailSystem adds no fields to ParticleSystemBase");
} } }
