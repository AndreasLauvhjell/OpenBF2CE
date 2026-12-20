// ParticleSystemBase.cpp, ELF 1.50. [INFERRED] directory placement.
#include "ParticleSystemBase.h"
#include "ParticleSystemTemplates.h"
#include "EffectBundle.h"
#include "../../../Core/ClassManager.h"
#include "../../../Core/Ids.h"
#include "../../../Geom/ParticleSystem/ParticleSystemManager.h"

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
            // ELF 0x0820CC8B..0x0820CCA0; the shared body at 0x081F9EE0
            // removes the first matching instance and its corresponding view mask.
            static_cast<EffectBundle*>(m_parent)->removeParticleSystemInstance(m_instance);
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
