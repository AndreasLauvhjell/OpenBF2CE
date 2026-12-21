// [CHOSEN, not recovered] Contract in the header.

#include "DefaultPortholeCompTemplate.h"

#include "../../../../Core/Ids.h"
#include "../../../../IO/Stream/IStream.h"

#include <sstream>
#include <string>

namespace dice {
namespace hfe {
namespace world {

namespace {

float limitDistance(float distance)
{
    if (!(distance > 0.0f))
        return 0.0f;
    return distance < 1.5f ? distance : 1.5f;
}

float limitOffset(float value)
{
    if (!(value > -1.5f))
        return value == value ? -1.5f : 0.0f;
    return value < 1.5f ? value : 1.5f;
}

} // namespace

int DefaultPortholeCompTemplate::s_loaded = 0;

DefaultPortholeCompTemplate::DefaultPortholeCompTemplate()
    : m_refCount(1), m_pivotDistance(0.1f), m_flashDistance(0.4f)
{
    m_flashOffset.x = 0.0f;
    m_flashOffset.y = 0.0f;
    m_flashOffset.z = 0.0f;
    ++s_loaded;
}

DefaultPortholeCompTemplate::~DefaultPortholeCompTemplate() { --s_loaded; }

void DefaultPortholeCompTemplate::addRef() { ++m_refCount; }
int DefaultPortholeCompTemplate::getRef() { return m_refCount; }

int DefaultPortholeCompTemplate::release()
{
    const int remaining = --m_refCount;
    if (!remaining)
        delete this;
    return remaining;
}

void* DefaultPortholeCompTemplate::queryInterface(unsigned int iid) const
{
    DefaultPortholeCompTemplate* const self = const_cast<DefaultPortholeCompTemplate*>(this);
    if (iid == IID_IBase || iid == IID_IObjectTemplateComponent || iid == IID_IPortholeCompTemplate)
        return static_cast<IObjectTemplateComponent*>(self);
    if (iid == io::IID_IConsoleSaveable)
        return static_cast<io::IConsoleSaveable*>(self);
    return 0;
}

unsigned int DefaultPortholeCompTemplate::getClassID() const { return CID_DefaultPortholeCompTemplate; }
unsigned int DefaultPortholeCompTemplate::getInterfaceID() { return IID_IPortholeCompTemplate; }
IObjectComponent* DefaultPortholeCompTemplate::createComponent() { return 0; }
void DefaultPortholeCompTemplate::objectCreated(IObject*) {}
void DefaultPortholeCompTemplate::objectDestroyed(IObject*) {}
void DefaultPortholeCompTemplate::setTemplate(IObjectTemplate*) {}

void* DefaultPortholeCompTemplate::queryImplementation(unsigned int cid)
{
    return cid == CID_DefaultPortholeCompTemplate ? this : 0;
}

void DefaultPortholeCompTemplate::setPivotDistance(float distance)
{
    m_pivotDistance = limitDistance(distance);
}

void DefaultPortholeCompTemplate::setFlashDistance(float distance)
{
    m_flashDistance = limitDistance(distance);
}

void DefaultPortholeCompTemplate::setFlashOffset(const Math::Vec3& offset)
{
    m_flashOffset.x = limitOffset(offset.x);
    m_flashOffset.y = limitOffset(offset.y);
    m_flashOffset.z = limitOffset(offset.z);
}

bool DefaultPortholeCompTemplate::makeScript(io::IStream* stream)
{
    std::ostringstream out;
    out << "ObjectTemplate.porthole.pivotDistance " << m_pivotDistance << std::endl;
    out << "ObjectTemplate.porthole.flashDistance " << m_flashDistance << std::endl;
    if (m_flashOffset.x != 0.0f || m_flashOffset.y != 0.0f || m_flashOffset.z != 0.0f)
        out << "ObjectTemplate.porthole.flashOffset " << m_flashOffset.x << "/" << m_flashOffset.y
            << "/" << m_flashOffset.z << std::endl;
    const std::string text = out.str();
    return stream->write(text.c_str(), static_cast<int>(text.size())) == text.size();
}

} // namespace world
} // namespace hfe
} // namespace dice
