// ParticleSystemBase.cpp, ELF 1.50. [INFERRED] directory placement.
#include "ParticleSystemBase.h"
#include "ParticleSystemTemplates.h"
#include "EffectBundle.h"
#include "../../../Core/ClassManager.h"
#include "../../../Core/Ids.h"
#include "../../../Geom/ParticleSystem/ParticleSystemManager.h"
#include <cstdio>
#include <cstdlib>

namespace dice { namespace hfe {
extern ClassManager* classManager;
namespace world {

// ELF 820CA50 / 820CAB0.
ParticleSystemBase::ParticleSystemBase(const ParticleSystemTemplateBase* objectTemplate)
    : Object(objectTemplate), m_instance(0)
{
    Object::updateFlags(0x1802, 0);
}

// ELF 820CB10 / 820CB40 / deleting 820CB70: only Object teardown.
ParticleSystemBase::~ParticleSystemBase() {}

// ELF 820CBB0.
void ParticleSystemBase::init() { Object::init(); }

// ELF 820CBC0: parent removal precedes singleton lookup and manager removal.
void ParticleSystemBase::destroy(bool force)
{
    if (m_instance)
    {
        if (m_parent && m_parent->getTemplate()->getClassID() == CID_EffectBundleTemplate)
        {
#if DEDICATED
            // [TEMP] [CHOSEN, not recovered] The dedicated EffectBundle TU omits
            // this body. [RETIRE-WHEN: particle-parent-instance-removal] Replace this
            // stop with the call below after ELF 81F9EE0 is available in the server
            // image, and validate parent-list removal before manager removal.
            std::fprintf(stderr, "[FRONTIER] dice::hfe::world::ParticleSystemBase::destroy: "
                "dice::hfe::world::EffectBundle::removeParticleSystemInstance unavailable\n");
            std::fflush(stderr);
            std::abort();
#else
            static_cast<EffectBundle*>(m_parent)->removeParticleSystemInstance(m_instance);
#endif
        }
        geom::IParticleSystemManager* manager = static_cast<geom::IParticleSystemManager*>(
            classManager->getSingleton(std::string("ParticleSystemManager")));
        if (manager) manager->removeInstance(m_instance);
    }
    Object::destroy(force);
}

// ELF 820CCB0.
bool ParticleSystemBase::makeScript(io::IStream* stream) { return Object::makeScript(stream); }

// ELF 820CCE0: ELF +0x3C is PE +0x38 after the additional Itanium destructor slot.
void ParticleSystemBase::handleUpdate(float, unsigned int)
{
    if (m_instance)
    {
        const Mat4& transform = getRelativeTransformation();
        m_instance->reserved14(&transform);
    }
}

// ELF 820CD30: only root objects receive start/stop messages; both flag calls are virtual.
void ParticleSystemBase::handleMessage(TemplateMessage message, IPlayer*, bool)
{
    if (m_instance && !m_parent)
    {
        if (message == static_cast<TemplateMessage>(64))
        {
            updateFlags(0, 1);
            m_instance->reserved03(false);
        }
        if (message == static_cast<TemplateMessage>(65))
        {
            updateFlags(1, 0);
            m_instance->reserved04();
        }
    }
}

// ELF 820CDD0.
void ParticleSystemBase::handleVisualUpdate(float, float)
{
    if (m_instance)
    {
        const Mat4& transform = getRelativeTransformation();
        m_instance->reserved14(&transform);
    }
}

// ELF 820CE20: re-read the instance after the virtual running-state query.
float ParticleSystemBase::getVisualBoundingRadius() const
{
    if (!(m_flags & 1) && m_instance && m_instance->reserved05())
        return m_instance->reserved38();
    return 0.0f;
}

// ELF 82038C0.
geom::IParticleSystemInstance* ParticleSystemBase::getParticleSystemInstance() { return m_instance; }
} } }
