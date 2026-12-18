// Template lookup, pointer streams and player-entry utilities from the ELF Utils.cpp unit.
// [CHOSEN, not recovered] Consolidated filename; full original path is [INFERRED].

#include "ObjectTemplateUtil.h"
#include "ObjectManager.h"                       // the IObject_ptrproxy lookups
#include "ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../Core/StringUtil.h"                // compareIgnoreCase
#include "../../Game/Objects/IObject.h"
#include "../../Game/Objects/IObjectTemplate.h"
#include "../../Game/Objects/IObjectTemplateComponent.h"   // getActiveTemplateComponent
#include "../../Core/Ids.h"                             // IID_IObjectTemplateComponent
#include "../../Game/Objects/IPlayer.h"
#include "../../Game/Objects/IEntryPointObject.h"
#include "PlayerManager.h"

#include <cstdlib>                               // atoi
#include <istream>
#include <ostream>
#include <string>

namespace dice {
namespace hfe {
namespace world {

// Returns the active template's requested class face, or null for no active template/wrong class.
// Requires the template manager to be initialized; it is not null-checked.
IObjectTemplate* getActiveTemplate(unsigned int classId)
{
    IObjectTemplate* active = objectTemplateManager->getActiveObjectTemplate();   // +0x50
    if (!active)
        return 0;
    return static_cast<IObjectTemplate*>(active->queryImplementation(classId));   // +0x50 on the template
}

// Gets a component from an active template implementing CID_ObjectTemplate.
// The two-ID overload additionally queries IObjectTemplateComponent then the requested implementation;
// any failed step returns null.
IObjectTemplateComponent* getActiveTemplateComponent(unsigned int iid)
{
    IObjectTemplate* active = getActiveTemplate(CID_ObjectTemplate);              // the is-A gate
    if (!active)
        return 0;
    return active->queryComponent(iid);                                            // ELF +0x5C / PE +0x58
}

void* getActiveTemplateComponent(unsigned int iid, unsigned int cid)
{
    IObjectTemplateComponent* comp = getActiveTemplateComponent(iid);
    if (!comp)
        return 0;
    IObjectTemplateComponent* typed = static_cast<IObjectTemplateComponent*>(
        comp->queryInterface(IID_IObjectTemplateComponent));                       // +0x0C, 50379
    if (!typed)
        return 0;
    return typed->queryImplementation(cid);                                         // +0x28
}

// The pointer proxies' stream operators - see the header block. All four read end to end.

std::istream& operator>>(std::istream& in, IObjectTemplate_ptrproxy& proxy)
{
    std::string name;
    in >> name;
    proxy.ptr = objectTemplateManager->getTemplate(name);                     // +0x24
    return in;
}


std::ostream& operator<<(std::ostream& out, const IObjectTemplate_ptrproxy& proxy)
{
    if (proxy.ptr)
        out << proxy.ptr->getName();                                          // +0x2C
    else
        out << "NoObjectTemplate";
    return out;
}


std::istream& operator>>(std::istream& in, IObject_ptrproxy& proxy)
{
    std::string token;
    in >> token;
    if (compareIgnoreCase(token.c_str(), "id", 2) != 0)
        proxy.ptr = objectManager->getObjectFromNameHash(token);              // +0x24
    else
        proxy.ptr = objectManager->getObjectFromGrid(static_cast<unsigned int>(atoi(token.c_str() + 2)));   // +0x30
    return in;
}


std::ostream& operator<<(std::ostream& out, const IObject_ptrproxy& proxy)
{
    if (!proxy.ptr)
    {
        out << "NoObject";
        return out;
    }
    if (!proxy.ptr->getName().empty())                                       // +0x64
        out << proxy.ptr->getName();
    else
        out << "id" << proxy.ptr->getObjectId();                              // +0x10
    return out;
}

// ELF 0x0831F920, Utils.cpp.
std::ostream& operator<<(std::ostream& out, const IPlayer* player)
{
    if (player)
        out << player->getName();
    else
        out << "NoPlayer";
    return out;
}

// ELF 0x0831F970: the lookup also runs after failed extraction.
std::istream& operator>>(std::istream& in, IPlayer*& player)
{
    std::string name;
    in >> name;
    player = playerManager->getPlayerFromName(name);
    return in;
}

// ELF 0x0831F9F0.
IEntryPointObject* findEntryPoint(IPlayer* player, const Vec3& position, float radius)
{
    std::vector<IObject*> objects;
    const int inputId = player->getInputId();
    IObject* currentObject = objectTemplateManager->getObjectOfIIDAndInputId(
        player->getVehicle(), IID_IEntryPointObject, inputId);
    IEntryPointObject* current = currentObject ? static_cast<IEntryPointObject*>(
        currentObject->queryInterface(IID_IEntryPointObject)) : 0;

    objectManager->getObjectsFromGrid(position, radius, objects, 0);
    IEntryPointObject* best = 0;
    float bestDistance = 100000.0f;
    for (std::vector<IObject*>::iterator it = objects.begin(); it != objects.end(); ++it)
    {
        IEntryPointObject* entry = static_cast<IEntryPointObject*>(
            (*it)->queryInterface(IID_IEntryPointObject));
        if (entry && entry != current)
        {
            const Vec3& absolute = (*it)->getAbsolutePosition();
            Vec3 delta = {absolute.x - position.x, absolute.y - position.y,
                          absolute.z - position.z};
            const float distance = delta.x * delta.x + delta.y * delta.y + delta.z * delta.z;
            if (distance < bestDistance)
            {
                best = entry;
                bestDistance = distance;
            }
        }
    }
    return best;
}

// ELF 0x0831FB90. Null interfaces are not guarded on the differing-entry arm.
void togglePlayerEntryPoint(IPlayer* player, IEntryPointObject* entry, float radius)
{
    const int inputId = player->getInputId();
    IObject* currentObject = objectTemplateManager->getObjectOfIIDAndInputId(
        player->getVehicle(), IID_IEntryPointObject, inputId);
    IEntryPointObject* current = currentObject ? static_cast<IEntryPointObject*>(
        currentObject->queryInterface(IID_IEntryPointObject)) : 0;
    if (current == entry)
    {
        IObject* object = entry ? static_cast<IObject*>(entry->queryInterface(IID_IObject)) : 0;
        IObject* root = object ? getRootParent(object) : 0;
        IEntryPointObject* other = findEntryPoint(player, root->getAbsolutePosition(), radius);
        if (other && other != entry)
        {
            const int id = static_cast<signed char>(
                static_cast<IObject*>(other->queryInterface(IID_IObject))->getInputId());
            object = static_cast<IObject*>(other->queryInterface(IID_IObject));
            player->setVehicle(object ? getRootParent(object) : 0, id);
        }
        return;
    }

    IObject* previous = static_cast<IObject*>(current->queryInterface(IID_IObject));
    int id = -1;
    IObject* object = static_cast<IObject*>(entry->queryInterface(IID_IObject));
    if (object)
        id = static_cast<signed char>(object->getInputId());
    object = static_cast<IObject*>(entry->queryInterface(IID_IObject));
    player->setVehicle(object ? getRootParent(object) : 0, id);
    const Mat4& transformation = previous->getAbsoluteTransformation();
    player->getVehicle()->setAbsoluteTransformation(transformation);
}

} // namespace world
} // namespace hfe
} // namespace dice
