// [CHOSEN, not recovered] Contract in the header.

#include "SuppressionCompTemplates.h"

#include "../../Core/Ids.h"
#include "../../IO/Stream/IStream.h"

#include <sstream>
#include <string>

namespace dice {
namespace hfe {
namespace world {

namespace {

// Also turns a NaN into the minimum.
float atLeast(float value, float minimum)
{
    return value > minimum ? value : minimum;
}

bool writeText(io::IStream* stream, const std::string& text)
{
    return stream->write(text.c_str(), static_cast<int>(text.size())) == text.size();
}

} // namespace

// ---- ProjectileSuppressionCompTemplate ----

const float ProjectileSuppressionCompTemplate::kDefaultExplosionHold = 3.0f;

ProjectileSuppressionCompTemplate::ProjectileSuppressionCompTemplate()
    : m_refCount(1), m_nearMiss(0.0f), m_explosion(0.0f), m_explosionHold(kDefaultExplosionHold)
{
}

ProjectileSuppressionCompTemplate::~ProjectileSuppressionCompTemplate() {}

void ProjectileSuppressionCompTemplate::addRef() { ++m_refCount; }
int ProjectileSuppressionCompTemplate::getRef() { return m_refCount; }

int ProjectileSuppressionCompTemplate::release()
{
    const int remaining = --m_refCount;
    if (!remaining)
        delete this;
    return remaining;
}

void* ProjectileSuppressionCompTemplate::queryInterface(unsigned int iid) const
{
    ProjectileSuppressionCompTemplate* const self = const_cast<ProjectileSuppressionCompTemplate*>(this);
    if (iid == IID_IBase || iid == IID_IObjectTemplateComponent || iid == IID_IProjectileSuppressionCompTemplate)
        return static_cast<IObjectTemplateComponent*>(self);
    if (iid == io::IID_IConsoleSaveable)
        return static_cast<io::IConsoleSaveable*>(self);
    return 0;
}

unsigned int ProjectileSuppressionCompTemplate::getClassID() const { return CID_ProjectileSuppressionCompTemplate; }
unsigned int ProjectileSuppressionCompTemplate::getInterfaceID() { return IID_IProjectileSuppressionCompTemplate; }
IObjectComponent* ProjectileSuppressionCompTemplate::createComponent() { return 0; }
void ProjectileSuppressionCompTemplate::objectCreated(IObject*) {}
void ProjectileSuppressionCompTemplate::objectDestroyed(IObject*) {}
void ProjectileSuppressionCompTemplate::setTemplate(IObjectTemplate*) {}

void* ProjectileSuppressionCompTemplate::queryImplementation(unsigned int cid)
{
    return cid == CID_ProjectileSuppressionCompTemplate ? this : 0;
}

void ProjectileSuppressionCompTemplate::setNearMiss(float amount) { m_nearMiss = atLeast(amount, 0.0f); }
void ProjectileSuppressionCompTemplate::setExplosion(float amount) { m_explosion = atLeast(amount, 0.0f); }
void ProjectileSuppressionCompTemplate::setExplosionHold(float seconds) { m_explosionHold = atLeast(seconds, 0.0f); }

bool ProjectileSuppressionCompTemplate::makeScript(io::IStream* stream)
{
    std::ostringstream out;
    out << "ObjectTemplate.suppression.nearMiss " << m_nearMiss << std::endl;
    out << "ObjectTemplate.suppression.explosion " << m_explosion << std::endl;
    out << "ObjectTemplate.suppression.explosionHold " << m_explosionHold << std::endl;
    return writeText(stream, out.str());
}

// ---- SuppressionMeterCompTemplate ----

const float SuppressionMeterCompTemplate::kDefaultSize = 100.0f;
const float SuppressionMeterCompTemplate::kDefaultLockTime = 1.0f;
const int   SuppressionMeterCompTemplate::kDefaultReductionPerSecond = 20;

SuppressionMeterCompTemplate::SuppressionMeterCompTemplate()
    : m_refCount(1), m_size(kDefaultSize), m_lockTime(kDefaultLockTime),
      m_reductionPerSecond(kDefaultReductionPerSecond)
{
}

SuppressionMeterCompTemplate::~SuppressionMeterCompTemplate() {}

void SuppressionMeterCompTemplate::addRef() { ++m_refCount; }
int SuppressionMeterCompTemplate::getRef() { return m_refCount; }

int SuppressionMeterCompTemplate::release()
{
    const int remaining = --m_refCount;
    if (!remaining)
        delete this;
    return remaining;
}

void* SuppressionMeterCompTemplate::queryInterface(unsigned int iid) const
{
    SuppressionMeterCompTemplate* const self = const_cast<SuppressionMeterCompTemplate*>(this);
    if (iid == IID_IBase || iid == IID_IObjectTemplateComponent || iid == IID_ISuppressionMeterCompTemplate)
        return static_cast<IObjectTemplateComponent*>(self);
    if (iid == io::IID_IConsoleSaveable)
        return static_cast<io::IConsoleSaveable*>(self);
    return 0;
}

unsigned int SuppressionMeterCompTemplate::getClassID() const { return CID_SuppressionMeterCompTemplate; }
unsigned int SuppressionMeterCompTemplate::getInterfaceID() { return IID_ISuppressionMeterCompTemplate; }
IObjectComponent* SuppressionMeterCompTemplate::createComponent() { return 0; }
void SuppressionMeterCompTemplate::objectCreated(IObject*) {}
void SuppressionMeterCompTemplate::objectDestroyed(IObject*) {}
void SuppressionMeterCompTemplate::setTemplate(IObjectTemplate*) {}

void* SuppressionMeterCompTemplate::queryImplementation(unsigned int cid)
{
    return cid == CID_SuppressionMeterCompTemplate ? this : 0;
}

void SuppressionMeterCompTemplate::setSize(float size) { m_size = atLeast(size, 1.0f); }
void SuppressionMeterCompTemplate::setLockTime(float seconds) { m_lockTime = atLeast(seconds, 0.0f); }

void SuppressionMeterCompTemplate::setReductionPerSecond(int units)
{
    m_reductionPerSecond = units > 0 ? units : 0;
}

bool SuppressionMeterCompTemplate::makeScript(io::IStream* stream)
{
    std::ostringstream out;
    out << "ObjectTemplate.suppressionMeter.size " << m_size << std::endl;
    out << "ObjectTemplate.suppressionMeter.lockTime " << m_lockTime << std::endl;
    out << "ObjectTemplate.suppressionMeter.reductionPerSecond " << m_reductionPerSecond << std::endl;
    return writeText(stream, out.str());
}

} // namespace world
} // namespace hfe
} // namespace dice
