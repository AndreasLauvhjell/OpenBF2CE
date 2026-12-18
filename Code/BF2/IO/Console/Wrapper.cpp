// Wrapper.cpp is attested by the ELF FILE symbols. Directory [INFERRED].
#include "Wrapper.h"
#include "Manager.h"
namespace dice { namespace hfe { namespace console {
// ELF 0x084644F0 / 0x08464520 / 0x08464550.
Wrapper::~Wrapper() { delete m_object; }
// ELF 0x08464590.
void* Wrapper::getActiveObject() const
{
    if (m_object->getFlags() & 1)
    {
        Object* property = manager->getObjectProperty(m_object->m_type);
        if (property && !(property->getFlags() & 1))
            return property->getReturnObjectPtr(nullptr);
    }
    return nullptr;
}
// ELF 0x08464600 calls the converter even for a null active object.
bool Wrapper::isActive() const
{
    if (!(m_object->getFlags() & 1)) return true;
    void* object = getActiveObject();
    if (m_object->applyConverter(object)) return true;
    return object != nullptr;
}
// ELF 0x08464670 passes a null receiver regardless of getActiveObject().
std::string Wrapper::execute(std::string* args, int count) { return m_object->execute(args, count, nullptr); }
// ELF 0x084646C0.
int Wrapper::getType() const
{
    const unsigned int flags = m_object->getFlags();
    if ((flags & 0x18) == 0x18) return 1;
    if (flags & 8) return 2;
    return (flags & 0x10) ? 3 : 0;
}
// ELF 0x08464700 / 0x08464760 repeat the type-name call on a registry miss.
const char* Wrapper::getReturnType() const
{
    const char* name = manager->getNameForType(m_object->getArgTypeName(0));
    return name ? name : m_object->getArgTypeName(0);
}
const char* Wrapper::getArgType(int index) const
{
    const char* name = manager->getNameForType(m_object->getArgTypeName(index + 1));
    return name ? name : m_object->getArgTypeName(index + 1);
}
// ELF 0x08464840..0x084648D0.
void* Wrapper::getObject() const { return m_object; }
const char* Wrapper::getObjectName() const { return m_object->m_type; }
const char* Wrapper::getFunctionName() const { return m_object->m_name; }
int Wrapper::getAccess() const { return 0; }
unsigned char Wrapper::getCategory() const { return 0; }
int Wrapper::getMinNoArgs() const { return m_object->getMinNumArgs(); }
int Wrapper::getMaxNoArgs() const { return m_object->getMaxNumArgs(); }
bool Wrapper::hasRange() const { return false; }
// ELF 0x084648E0..0x084649E0: these empty values are the shipped metadata defaults.
std::pair<const void*, const void*> Wrapper::getRange() const { return {nullptr, nullptr}; }
std::pair<std::string, std::string> Wrapper::getRangeAsString() const
{
    std::string first("");
    std::string second("");
    return std::pair<std::string, std::string>(first, second);
}
std::string Wrapper::getDeltaAsString() const { return {}; }
bool Wrapper::hasReturnValue() const { return !(m_object->getFlags() & 0x20); }
// ELF 0x08464A10..0x08464A40.
bool Wrapper::isDynamic() const { return false; }
bool Wrapper::isSetGet() const { return false; }
bool Wrapper::hasBundledType() const { return false; }
std::string Wrapper::getTypeDescription() const { return ""; }
} } }
