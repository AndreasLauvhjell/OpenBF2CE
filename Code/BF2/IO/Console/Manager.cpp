// Path: [INFERRED] IO/Console/Manager.cpp; see Manager.h for TU/path provenance.
#include "Manager.h"
#include "Object.h"
#include "Wrapper.h"
#include "../../Core/ConsoleObjects.h"
#include "../../Core/StringUtil.h"

namespace dice { namespace hfe { namespace console {

// ELF 0x08456890 / 0x08456A20: default-constructs the four registry containers.
// BF2VoipServer.dll 0x1001F320
// BF2VoipServer.exe 0x0041EB30
Manager::Manager() = default;

// ELF 0x08456B00 / 0x08456C30: ordinary reverse-order member destruction.
// Pointer values are non-owning here; there is no delete of Object/ObjectsInfo.
Manager::~Manager() = default;

// ELF 0x08456D60; metadata, objects and the newly allocated wrappers remain registered.
void Manager::registerObjects(std::vector<Object*>* objects, const char* metadata0, const char* metadata4)
{
    ObjectsInfo* info = new ObjectsInfo{metadata0, metadata4, objects};
    m_objectsInfo.push_back(info);
    const unsigned int group = static_cast<unsigned int>(m_objectsInfo.size() - 1);
    std::list<ConsoleObject*> wrappers;
    unsigned int index = 0;
    for (auto it = objects->begin(); it != objects->end(); ++it, ++index)
    {
        Object* object = *it;
        object->m_id = (group >> 16) + index;
        addObjectToObjectVecMap(object);
        const unsigned int flags = object->getFlags();
        if (!(flags & 4)) wrappers.push_back(new Wrapper(object));
        else if (!(flags & 1)) m_objectProperties[std::string(object->getReturnObjectName())] = object;
    }
    mainConsoleObjects->registerConsoleObjects(wrappers);
}

// ELF 0x08457360 preserves insertion order and borrowed type-name keys, including null.
void Manager::addObjectToObjectVecMap(Object* object)
{
    m_objectsByType[object->m_type].push_back(object);
}

// ELF 0x08457590 returns the first case-insensitive name match in the selected group.
Object* Manager::getObject(const char* name, const char* type) const
{
    const auto* objects = getObjects(type);
    if (objects)
        for (auto it = objects->begin(); it != objects->end(); ++it)
            if (compareIgnoreCase(name, (*it)->m_name) == 0) return *it;
    return nullptr;
}

// ELF 0x08457080 is a five-byte empty body; registration is never undone.
void Manager::unregisterObjects(std::vector<Object*>*)
{
}

// ELF 0x08457090 uses a left shift, including for the vector bound check.
// Preserve that shipped arithmetic rather than interpreting the ID as two right-shifted halves.
Object* Manager::getObjectOfId(unsigned int id) const
{
    const unsigned int group = id << 16;
    const unsigned int index = id & 0xffff;
    if (group < m_objectsInfo.size())
    {
        const auto* objects = m_objectsInfo[group]->objects;
        if (index < objects->size())
            return (*objects)[index];
    }
    return nullptr;
}

// ELF 0x084572C0.
Object* Manager::getFunctionObjectProperty(const char* name) const
{
    const auto entry = m_objectProperties.find(std::string(name));
    return entry == m_objectProperties.end() ? nullptr : entry->second;
}

// ELF 0x08457350 is a tail call to getFunctionObjectProperty.
Object* Manager::getObjectProperty(const char* name) const
{
    return getFunctionObjectProperty(name);
}

// ELF 0x08457550 returns a borrowed vector and never inserts a missing key.
const std::vector<Object*>* Manager::getObjects(const char* type) const
{
    const auto entry = m_objectsByType.find(type);
    return entry == m_objectsByType.end() ? nullptr : &entry->second;
}

// Maps a case-insensitive type key to a borrowed display-name pointer, replacing any prior value.
void Manager::registerNameForType(const char* type, const char* displayName)
{
    m_namesForTypes[std::string(type)] = displayName;
}

// ELF 0x8457230 / dedicated PE 0x679CE0: find without insertion, return null
// on a miss and the original pointer on a hit (not the map's key storage).
// BF2VoipServer.dll 0x1001F2D0
// BF2VoipServer.exe 0x0041EAE0
const char* Manager::getNameForType(const char* type) const
{
    const auto entry = m_namesForTypes.find(std::string(type));
    return entry == m_namesForTypes.end() ? nullptr : entry->second;
}

// Process-lifetime console manager, allocated during static initialization.
Manager* manager = new Manager;

} } }
