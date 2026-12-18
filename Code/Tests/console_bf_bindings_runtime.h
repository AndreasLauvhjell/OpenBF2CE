// [TEMP] [CHOSEN, not recovered] Content-free checks of the BF object-template and portal bindings.
// Real templates hold authored values; the component-owner observer counts lookup side effects.
#ifndef TESTS_CONSOLE_BF_BINDINGS_RUNTIME_H
#define TESTS_CONSOLE_BF_BINDINGS_RUNTIME_H
#include "../BF2/Core/ConsoleObjectMacro.h"
#include "../BF2/Core/Modules.h"
#include "../BF2/Core/Ids.h"
#include "../BF2/Game/Objects/Game/SoldierTemplate.h"
#include "../BF2/Game/Objects/ItemTemplate.h"
#include "../BF2/Game/Objects/PlayerControlObjectTemplate.h"
#include "../BF2/Game/Objects/Projectiles/ProjectileCompTemplates.h"
#include "../BF2/Game/Objects/TemplateLeaves.h"
#include "../BF2/Game/Utility/Vars.h"
#include "../BF2/Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../BF2/Scene/Object/WorldObjTemplPortal/PortalManager.h"
#include <cstdlib>
#include <initializer_list>
#include <vector>

namespace console_bf_bindings {
using namespace dice::hfe;
using namespace dice::hfe::world;
struct Pco : PlayerControlObjectTemplate
{
    using PlayerControlObjectTemplate::m_damageForBeingOutSideWorld;
    using PlayerControlObjectTemplate::m_regWhenMinInput;
    using PlayerControlObjectTemplate::m_pcoPosIds;
};
struct ComponentOwner : SimpleObjectTemplate
{
    unsigned queries = 0;
    IObjectTemplateComponent* queryComponent(unsigned id) override
    { ++queries; return SimpleObjectTemplate::queryComponent(id); }
};

template<class Check> void run(Check check)
{
    IObjectTemplate* previous = objectTemplateManager->getActiveObjectTemplate();
    IBase* previousPortal = portalManager;
    portalManager = nullptr;
    ObjTemplPortalModule portalModule;
    check(portalModule.init(), "portal module registers its bindings");

    struct Entry { const char* object; const char* name; const char* type; int category; bool dynamic; };
    const Entry entries[] = {
        {"portal", "showStats", "bool", 0, true},
        {"portal", "debugLevel", "int", 0, true},
        {"renderer", "soldier.debugDrawSkeletons", "bool", 0, false},
        {"renderer", "soldier.debugDrawCollision", "bool", 0, false},
        {"renderer", "soldier.debugCharacterMode", "int", 0, false},
        {"objectTemplate", "manDownCameraOffsetInDof", "float", 0, true},
        {"objectTemplate", "manDownCameraOffsetInUp", "float", 0, true},
        {"objectTemplate", "teamChange", "bool", 0, true},
        {"objectTemplate", "detonation.invisibleAtEndEffect", "bool", 20, true},
        {"objectTemplate", "detonation.stopAtEndEffect", "bool", 20, true},
        {"objectTemplate", "windowSizeVector", "Vec3", 0, true},
        {"objectTemplate", "damageForBeingOutSideWorld", "float", 15, true},
        {"objectTemplate", "vehicleFov", "float", 15, true},
        {"objectTemplate", "regWhenMinInput", "float", 15, true},
        {"objectTemplate", "neverDrawAs1p", "bool", 15, true},
        {"objectTemplate", "ziplineSoldierHeight", "float", 15, true},
        {"objectTemplate", "pcoFlags", "int", 9, true},
        {"objectTemplate", "artPos", "bool", 9, true},
        {"objectTemplate", "addPcoPosId", "void", 9, false}
    };
    // The two portal and seventeen BF bindings have exactly one registered spelling each.
    for (const Entry& entry : entries)
    {
        ConsoleObject* binding = nullptr;
        unsigned count = 0;
        for (ConsoleObject* candidate : mainConsoleObjects->getConsoleObjects())
            if (std::string(candidate->getObjectName()) == entry.object &&
                std::string(candidate->getFunctionName()) == entry.name)
            { binding = candidate; ++count; }
        check(count == 1, entry.name);
        if (!binding) std::abort();
        const bool method = std::string(entry.type) == "void";
        check(binding->getAccess() == 2 && binding->getCategory() == entry.category &&
              binding->isDynamic() == entry.dynamic && binding->isSetGet() == !method &&
              binding->getMinNoArgs() == (method ? 1 : 0) && binding->getMaxNoArgs() == 1 &&
              !binding->hasRange() && std::string(binding->getReturnType()) == entry.type &&
              std::string(binding->getArgType(0)) == (method ? "int" : entry.type),
              "BF binding metadata matches the shipped constructor and hooks");
    }
    auto binding = [](const char* object, const char* name) {
        ConsoleObject* found = mainConsoleObjects->getConsoleObject(object, name);
        if (!found) std::abort();
        return found;
    };
    auto call = [binding](const char* object, const char* name, std::initializer_list<std::string> values) {
        std::vector<std::string> args(values);
        return binding(object, name)->execute(args.data(), static_cast<int>(args.size()));
    };
    auto property = [&call, &check](const char* object, const char* name, const char* value) {
        check(call(object, name, {value}).empty(), "property writes return no text");
        check(call(object, name, {}) == value, name);
    };

    objectTemplateManager->setActiveObjectTemplate(nullptr);
    for (const Entry& entry : entries)
        if (entry.dynamic)
            check(!mainConsoleObjects->getConsoleObject(entry.object, entry.name), "unavailable receiver hides property");
    property("Renderer", "soldier.debugDrawSkeletons", "1");
    property("Renderer", "soldier.debugDrawCollision", "1");
    property("Renderer", "soldier.debugCharacterMode", "-7");
    check(SoldierTemplate::m_drawSkeleton && SoldierTemplate::m_drawCollision &&
          SoldierTemplate::m_debugCharacterMode == -7, "renderer properties use shared SoldierTemplate data");
    property("Renderer", "soldier.debugDrawSkeletons", "0");
    check(SoldierTemplate::m_drawCollision, "renderer flags use independent bytes");
    property("Renderer", "soldier.debugDrawCollision", "0");
    property("Renderer", "soldier.debugCharacterMode", "0");

    auto* portal = new PortalManager;
    portalManager = portal;
    property("Portal", "showStats", "1");
    property("Portal", "debugLevel", "-9");
    check(portal->getShowStats() && portal->getDebugLevel() == -9, "portal setters reach the singleton");
    property("Portal", "showStats", "0");
    property("Portal", "debugLevel", "0");

    auto* soldier = new SoldierTemplate;
    objectTemplateManager->setActiveObjectTemplate(soldier);
    property("ObjectTemplate", "manDownCameraOffsetInDof", "-2.5");
    property("ObjectTemplate", "manDownCameraOffsetInUp", "3.25");
    check(soldier->getManDownCameraOffsetInDof() == -2.5f && soldier->getManDownCameraOffsetInUp() == 3.25f,
          "man-down camera offsets remain independent and unclamped");

    auto* item = new ItemTemplate;
    objectTemplateManager->setActiveObjectTemplate(item);
    // The constructor leaves teamChange unwritten, so the first operation must be a write.
    property("ObjectTemplate", "teamChange", "1");
    check(item->getTeamChange(), "team-change binding reaches the item byte");
    property("ObjectTemplate", "teamChange", "0");
    item->setRank(-3); item->setTeam(4);
    check(item->getRank() == -3 && item->getTeam() == 4 && !item->getTeamChange(),
          "item primary-tail accessors use independent rank, team and flag fields");

    auto* owner = new ComponentOwner;
    auto* detonation = new DefaultDetonationCompTemplate;
    owner->setComponent(IID_IProjectileDetonationCompTemplate, static_cast<IProjectileCompTemplate*>(detonation));
    objectTemplateManager->setActiveObjectTemplate(owner);
    for (const char* name : {"detonation.invisibleAtEndEffect", "detonation.stopAtEndEffect"})
    {
        ConsoleObject* command = binding("ObjectTemplate", name);
        for (const char* value : {"1", "0"})
        {
            unsigned before = owner->queries;
            std::string argument(value);
            check(command->execute(&argument, 1).empty() && owner->queries == before + 1,
                  "obsolete detonation write still selects its component");
            before = owner->queries;
            check(command->execute(nullptr, 0) == "0" && owner->queries == before + 1,
                  "obsolete detonation read selects its component and returns false");
        }
    }
    owner->setComponent(IID_IProjectileDetonationCompTemplate, nullptr);
    check(!mainConsoleObjects->getConsoleObject("ObjectTemplate", "detonation.stopAtEndEffect"),
          "detonation binding refuses an absent component");

    auto* windows = new DestroyableWindowsBundleTemplate;
    objectTemplateManager->setActiveObjectTemplate(windows);
    property("ObjectTemplate", "windowSizeVector", "-1/2.5/3.25");
    check(windows->windowSizeVector.x == -1 && windows->windowSizeVector.y == 2.5f &&
          windows->windowSizeVector.z == 3.25f, "window size uses the recovered vector field");

    auto* pco = new Pco;
    objectTemplateManager->setActiveObjectTemplate(pco);
    property("ObjectTemplate", "damageForBeingOutSideWorld", "-4.5");
    property("ObjectTemplate", "vehicleFov", "123.5");
    property("ObjectTemplate", "regWhenMinInput", "-6.25");
    check(pco->m_damageForBeingOutSideWorld == -4.5f && pco->m_regWhenMinInput == -6.25f &&
          pco->getVehicleFov() == 123.5f, "PCO floats reach distinct fields without clamping");
    for (const char* value : {"1", "0"})
    {
        property("ObjectTemplate", "neverDrawAs1p", value);
        property("ObjectTemplate", "artPos", value);
        check(pco->getNeverDrawAs1p() == (value[0] == '1') && pco->getArtPos() == (value[0] == '1'),
              "PCO Boolean properties reach typed virtual accessors");
    }
    property("ObjectTemplate", "pcoFlags", "1");
    check(call("ObjectTemplate", "pcoFlags", {"4"}).empty() && call("ObjectTemplate", "pcoFlags", {}) == "5",
          "PCO flags accumulate bits");
    check(call("ObjectTemplate", "pcoFlags", {"0"}).empty() && pco->getPcoFlags() == 5,
          "zero does not clear PCO flags");
    property("ObjectTemplate", "pcoFlags", "-1");
    for (const char* value : {"-2", "7", "7"})
        check(call("ObjectTemplate", "addPcoPosId", {value}).empty(), "PCO position append returns void");
    check(pco->m_pcoPosIds == std::vector<int>({-2, 7, 7}), "PCO position IDs preserve signs, order and duplicates");

    auto* zipline = new ZiplineTemplate;
    objectTemplateManager->setActiveObjectTemplate(zipline);
    property("ObjectTemplate", "ziplineSoldierHeight", "-1.75");
    check(zipline->m_ziplineSoldierHeight == -1.75f && *Vars::getFloat("zipline-soldier-height", 1.49f) == -1.75f,
          "zipline console setter updates both the shared rider height and template");

    objectTemplateManager->setActiveObjectTemplate(owner);
    for (const Entry& entry : entries)
        if (std::string(entry.object) == "objectTemplate")
            check(!mainConsoleObjects->getConsoleObject(entry.object, entry.name), "wrong template class hides BF binding");
    check(portalModule.close(), "portal module unregisters its bindings");
    check(!mainConsoleObjects->getConsoleObject("Portal", "showStats") &&
          !mainConsoleObjects->getConsoleObject("Portal", "debugLevel"), "portal bindings withdraw together");
    portalManager = previousPortal;
    objectTemplateManager->setActiveObjectTemplate(previous);
}
}
#endif
