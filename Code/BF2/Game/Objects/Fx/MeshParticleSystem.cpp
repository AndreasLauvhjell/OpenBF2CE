// MeshParticleSystem.cpp is the attested ELF translation unit; directory placement is [INFERRED].
#include "MeshParticleSystem.h"
#include "ParticleSystemTemplates.h"
#include "../../../Core/ClassManager.h"
#include "../../../Core/Ids.h"
#include "../../../Geom/ParticleSystem/ParticleSystemManager.h"

namespace dice { namespace hfe {
extern ClassManager* classManager;
namespace world {

// ELF 8203640 / 82036F0: the singleton-name temporary dies before the null test.
MeshParticleSystem::MeshParticleSystem(const MeshParticleSystemTemplate* objectTemplate)
    : ParticleSystemBase(objectTemplate)
{
    geom::IParticleSystemManager* manager = geom::asParticleSystemManager(
        classManager->getSingleton(std::string("ParticleSystemManager")));
    if (manager)
        m_instance = manager->createInstance(objectTemplate->m_impl);
}

// ELF 82037A0 / 82037D0 / 8203800: only base teardown; instance removal belongs to destroy().
MeshParticleSystem::~MeshParticleSystem() {}

// ELF 82038D0.
unsigned int MeshParticleSystem::getClassID() const { return CID_MeshParticleSystem; }

static_assert(sizeof(MeshParticleSystem) == sizeof(ParticleSystemBase),
              "MeshParticleSystem adds no fields to ParticleSystemBase");
} } }
