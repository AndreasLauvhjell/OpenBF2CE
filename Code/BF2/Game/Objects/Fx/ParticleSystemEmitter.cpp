// ParticleSystemEmitter.cpp is the attested ELF translation unit; directory placement is [INFERRED].
#include "ParticleSystemEmitter.h"
#include "ParticleSystemTemplates.h"
#include "../../../Core/ClassManager.h"
#include "../../../Core/Ids.h"
#include "../../../Geom/ParticleSystem/ParticleSystemManager.h"

namespace dice { namespace hfe {
extern ClassManager* classManager;
namespace world {

// ELF 820CF00 / 820CFB0: the singleton-name temporary dies before the null test.
ParticleSystemEmitter::ParticleSystemEmitter(const ParticleSystemEmitterTemplate* objectTemplate)
    : ParticleSystemBase(objectTemplate)
{
    geom::IParticleSystemManager* manager = geom::asParticleSystemManager(
        classManager->getSingleton(std::string("ParticleSystemManager")));
    if (manager)
        m_instance = manager->createInstance(objectTemplate->m_impl);
}

// ELF 820D060 / 820D090 / 820D0C0: only base teardown; instance removal belongs to destroy().
ParticleSystemEmitter::~ParticleSystemEmitter() {}

// ELF 820D180.
unsigned int ParticleSystemEmitter::getClassID() const { return CID_ParticleSystemEmitter; }

static_assert(sizeof(ParticleSystemEmitter) == sizeof(ParticleSystemBase),
              "ParticleSystemEmitter adds no fields to ParticleSystemBase");
} } }
