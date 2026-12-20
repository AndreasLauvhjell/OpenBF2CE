// [TEMP] [CHOSEN, not recovered] Receiver-selection checks without world or renderer startup.
// Real templates own authored fields; typed descriptor observers record renderer forwarding only.
#include "../BF2/Game/Objects/FreeCameraTemplate.h"
#include "../BF2/Game/Objects/ItemTemplate.h"
#include "../BF2/Game/Objects/GenericFireArmTemplate.h"
#include "../BF2/Game/Objects/ExplosivesFireCompTemplate.h"
#include "../BF2/Game/Objects/DefaultAmmoCompTemplate.h"
#include "../BF2/Game/Objects/Weapons/TargetComponents/LPTargetComp.h"
#include "../BF2/Game/Objects/RotationalBundleLeaves.h"
#include "../BF2/Game/Objects/ControlPointTemplate.h"
#include "../BF2/Game/Objects/SupplyObjectTemplate.h"
#include "../BF2/Game/Objects/Game/SupplyDepot.h"
#include "../BF2/Game/Objects/AntennaObjectTemplate.h"
#include "../BF2/Game/Objects/MaskObjectTemplate.h"
#include "../BF2/Game/Objects/SpawnPointTemplate.h"
#include "../BF2/Game/Objects/Projectiles/GenericProjectileTemplate.h"
#include "../BF2/Game/Objects/Weapons/DeviationComponents/SimpleDeviationComp.h"
#include "../BF2/Game/Objects/Weapons/DeviationComponents/TargetDeviationComp.h"
#include "../BF2/Game/Objects/Weapons/AnimationComponents/DefaultAnimationComp.h"
#include "../BF2/Game/Objects/Fx/DecalTemplate.h"
#include "../BF2/Game/Objects/Fx/ParticleTemplate.h"
#include "../BF2/RendMisc/EnvMapSystem/EnvMapObject.h"
#include "../BF2/Animation/BoneAnimation/AnimationSystem.h"
#include "../BF2/Animation/BoneAnimation/Trigger.h"
#include "../BF2/Animation/BoneAnimation/TriggerManager.h"
#include "../BF2/Animation/BoneAnimation/ValueHolder.h"
#include "../BF2/IO/Network/NetworkableInfo.h"
#include "../BF2/Game/GameLogic/Player.h"
#include "../BF2/Game/MapList.h"
#include "../BF2/Game/Main/Game.h"
#include "../BF2/Game/Common/GameEvent.h"
#include "../BF2/Core/System.h"
#include "../BF2/IO/Network/NetworkManager.h"
#include "../BF2/AI/AIInterface/BFKnowledge/AITemplateControlInfo.h"
#include "../BF2/AI/AIInterface/BFKnowledge/AITemplatePlugInManager.h"
#include "../BF2/Sound/SoundObjectTemplate.h"
#include "../BF2/Sound/BfSound.h"
#include "../BF2/Sound/NullSound.h"
#include <console_decal_probe.h>

namespace console_receivers {
struct ObjectSelections : ObjectManager
{
    IObject* first = nullptr;
    IObject* second = nullptr;
    mutable unsigned queries = 0;
    std::function<void()> onFirst;
    IObject* getActiveObject() const override
    {
        if (++queries == 1) { if (onFirst) onFirst(); return first; }
        return second;
    }
};
struct RotationReceiver : Object
{
    RotationReceiver() : Object(new SimpleObjectTemplate) {}
    Mat4 value = Mat4::getIdentity();
    unsigned writes = 0;
    bool overgrowth = false, excluded = false, childrenDisabled = false;
    std::string name;
    void setIsOvergrowth(bool value) override { overgrowth = value; }
    bool getIsOvergrowth() override { return overgrowth; }
    void setNotInAI(bool value) override { excluded = value; }
    bool getNotInAI() const override { return excluded; }
    void setDisableChildren(bool value) override { childrenDisabled = value; }
    bool getDisableChildren() override { return childrenDisabled; }
    void setName(const std::string& value) override { name = value; }
    const std::string& getName() const override { return name; }
    const Mat4& getAbsoluteTransformation() const override { return value; }
    void setAbsoluteTransformation(const Mat4& transform) override { value = transform; ++writes; }
};
static void objectQueries()
{
    auto* saved = objectManager;
    auto* manager = new ObjectSelections;
    auto* first = new RotationReceiver;
    auto* second = new RotationReceiver;
    manager->first = first; manager->second = second;
    objectManager = manager;
    for (const char* name : {"layer", "group"})
    {
        auto* binding = declared("world.objectManager", name);
        manager->queries = 0;
        std::string argument = "7";
        binding->execute(&argument, 1);
        check(manager->queries == 2, "object byte property SET queries both receivers");
        check((std::string(name) == "layer" ? first->getLayer() : first->getGroup()) == 0
              && (std::string(name) == "layer" ? second->getLayer() : second->getGroup()) == 7,
              "object byte property writes only the second receiver");
        manager->queries = 0;
        check(binding->execute(nullptr, 0) == "7" && manager->queries == 2,
              "object byte property GET publishes the second receiver");
        manager->second = nullptr; manager->queries = 0;
        check(binding->execute(nullptr, 0) == "0" && manager->queries == 2,
              "object byte property GET returns zero when the second receiver is absent");
        manager->second = second;
    }
    auto* rotation = static_cast<ConsoleObjectBaseImpl*>(declared("world.objectManager", "rotation"));
    manager->queries = 0;
    manager->onFirst = [rotation] { rotation->setArgFromString(1, "90/90/90"); };
    std::string argument = "0/0/0";
    rotation->execute(&argument, 1);
    check(manager->queries == 2 && first->writes == 0 && second->writes == 1,
          "object rotation uses the second receiver");
    check(second->value.m[0] == 1 && second->value.m[5] == 1 && second->value.m[10] == 1,
          "object rotation captures its vector before either receiver query");
    manager->onFirst = {}; manager->queries = 0;
    rotation->execute(nullptr, 0);
#if !DEDICATED
    // BF2.exe 0x00712499 has one manager query before the transformation getter.
    check(manager->queries == 1 && rotation->hasReturnValue(), "client object rotation GET queries one receiver");
#else
    check(manager->queries == 2 && rotation->hasReturnValue(), "object rotation GET queries both receivers");
#endif
    for (const char* name : {"isOvergrowth", "notInAI", "disableChildren", "name"})
    {
        auto* property = static_cast<ConsoleObjectBaseImpl*>(declared("world.objectManager", name));
        manager->queries = 0;
        manager->onFirst = [property, name] {
            if (std::string(name) == "name") ConsoleConvertedArguments::setString(*property, 1, "0");
            else property->setArgFromString(1, "0");
        };
        std::string input = std::string(name) == "name" ? "original" : "1";
        const std::string expected = input;
        property->execute(&input, 1);
        manager->onFirst = {}; manager->queries = 0;
        check(property->execute(nullptr, 0) == expected,
              "object property retains input across active-object selection");
    }
    auto* transform = static_cast<ConsoleObjectBaseImpl*>(declared("world.objectManager", "absoluteTransformation"));
    manager->queries = 0;
    manager->onFirst = [transform] { transform->setArgFromString(1, "[0/0/0/0][0/0/0/0][0/0/0/0][0/0/0/0]"); };
    std::string matrix = "[1/0/0/0][0/1/0/0][0/0/1/0][3/4/5/1]";
    transform->execute(&matrix, 1);
    manager->onFirst = {};
    check(first->value.m[0] == 1 && first->value.m[12] == 3 && first->value.m[15] == 1,
          "object transformation captures all sixteen words before selection");
    objectManager = saved;
}
static void aiControlMasks()
{
    auto* saved = ai::AITemplatePlugInManager::m_instance;
    auto* manager = new ai::AITemplatePlugInManager;
    manager->create("ControlInfo", "ConsoleControlMask");
    auto* info = static_cast<ai::AITemplateControlInfo*>(manager->getActiveTemplatePlugIn());
    const struct {
        const char* name;
        io::PlayerInputMap ai::AITemplateControlInfo::*field;
        unsigned long long ai::AITemplateControlInfo::*mask;
    } controls[] = {
        {"driveThrottleControl", &ai::AITemplateControlInfo::m_driveThrottleControl, &ai::AITemplateControlInfo::m_driveControls},
        {"driveTurnControl", &ai::AITemplateControlInfo::m_driveTurnControl, &ai::AITemplateControlInfo::m_driveControls},
        {"drivePitchControl", &ai::AITemplateControlInfo::m_drivePitchControl, &ai::AITemplateControlInfo::m_driveControls},
        {"driveRollControl", &ai::AITemplateControlInfo::m_driveRollControl, &ai::AITemplateControlInfo::m_driveControls},
        {"aimThrottleControl", &ai::AITemplateControlInfo::m_aimThrottleControl, &ai::AITemplateControlInfo::m_aimControls},
        {"aimVerticalControl", &ai::AITemplateControlInfo::m_aimVerticalControl, &ai::AITemplateControlInfo::m_aimControls},
        {"aimHorizontalControl", &ai::AITemplateControlInfo::m_aimHorizontalControl, &ai::AITemplateControlInfo::m_aimControls},
        {"aimRollControl", &ai::AITemplateControlInfo::m_aimRollControl, &ai::AITemplateControlInfo::m_aimControls},
        {"lookVerticalControl", &ai::AITemplateControlInfo::m_lookVerticalControl, &ai::AITemplateControlInfo::m_lookControls},
        {"lookHorizontalControl", &ai::AITemplateControlInfo::m_lookHorizontalControl, &ai::AITemplateControlInfo::m_lookControls},
    };
    const struct { const char* token; int value; unsigned long long bit; } inputs[] = {
        {"PIYaw", 0, 1ull}, {"PIPositionSelect8", 30, 0x40000000ull},
        {"PIAltFire", 31, 0xffffffff80000000ull}, {"PIReload", 32, 1ull},
        {"PICommunication", 62, 0x40000000ull}, {"PIShowScoreBoard", 63, 0xffffffff80000000ull},
        {"PINone", 64, 1ull}, {"unknown-control", 64, 1ull},
    };
    for (const auto& control : controls)
    {
        auto* binding = declared("hfe.ai.kitTemplate", control.name);
        check(binding->isActive(), "AI control property selects its ControlInfo plug-in");
        for (const auto& input : inputs)
        {
            info->m_driveControls = info->m_aimControls = info->m_lookControls = 0x200000004ull;
            std::string token = input.token;
            binding->execute(&token, 1);
            check(static_cast<int>(info->*control.field) == input.value, "AI control stores the parsed input unchanged");
            check(info->*control.mask == (0x200000004ull | input.bit),
                  "AI control preserves masked 32-bit shift and sign extension into the existing mask");
            check(!binding->hasReturnValue(), "AI control SET has no result");
            check(binding->execute(nullptr, 0) == (input.value == 64 ? "PINone" : input.token)
                  && binding->hasReturnValue(), "AI control GET publishes the stored input");
        }
    }
    ai::AITemplatePlugInManager::m_instance = saved;
}
static std::vector<ConsoleObject*> bindings(const char* name)
{
    std::vector<ConsoleObject*> result;
    for (auto* binding : mainConsoleObjects->getConsoleObjects())
        if (std::string(binding->getObjectName()) == "objectTemplate"
            && std::string(binding->getFunctionName()) == name) result.push_back(binding);
    return result;
}
static ConsoleObject* select(const char* name, unsigned expectedActive = 1)
{
    unsigned active = 0;
    ConsoleObject* selected = 0;
    for (auto* binding : bindings(name))
        if (binding->isActive()) { ++active; selected = binding; }
    check(active == expectedActive, name);
    if (expectedActive == 1) check(row("ObjectTemplate", name) == selected, "registry selects the active receiver");
    return selected;
}
static void inactive(const char* name)
{
    select(name, 0);
    check(!mainConsoleObjects->getConsoleObject("ObjectTemplate", name), "unrelated template has no matching registration");
}
struct FreeFields : FreeCameraTemplate { using FreeCameraTemplate::m_defaultFoV; using FreeCameraTemplate::m_activeFoV; };
struct SupplyFields : SupplyObjectTemplate { using SupplyObjectTemplate::team; };
struct ForceFields : ForceObjectTemplate { using ForceObjectTemplate::startDelay; };
struct DeviationFields : SimpleDeviationCompTemplate
{ using DeviationCompTemplate::m_fireDevMax; using DeviationCompTemplate::m_fireDevAdd; using DeviationCompTemplate::m_fireDevSub; };
struct SoldierDeviationFields : SoldierDeviationCompTemplate
{ using DeviationCompTemplate::m_fireDevMax; using DeviationCompTemplate::m_fireDevAdd; using DeviationCompTemplate::m_fireDevSub; };
struct PlayerSelections : PlayerManager
{
    std::function<void()> onSelect;
    IPlayer* getActivePlayer() const override
    {
        if (onSelect) onSelect();
        return PlayerManager::getActivePlayer();
    }
};
struct LevelNameLogic : ConsoleGameLogicProbe
{
    ConsoleObjectBaseImpl* binding = nullptr;
    std::string level;
    Vec4 fog{};
    int team = -1;
    void saveTeamString(int index, const std::string& value)
    {
        ConsoleConvertedArguments::setString(*binding, 2, "replaced");
        team = index; level = value;
    }
    void setTeamLanguage(int index, const std::string& value) override { saveTeamString(index, value); }
    void setTeamName(int index, const std::string& value) override { saveTeamString(index, value); }
    void setTeamFlag(int index, const std::string& value) override { saveTeamString(index, value); }
    void setTeamDropVehicle(int index, const std::string& value) override { saveTeamString(index, value); }
    const std::string& getTeamLanguage(int) const override { return level; }
    const std::string& getTeamName(int) override { return level; }
    const std::string& getTeamDropVehicle(int) const override { return level; }
    void setFogStartEndAndBase(const Vec4& value) override
    {
        binding->setArgFromString(1, "0/0/0/0");
        fog = value;
    }
    const Vec4& getFogStartEndAndBase() const override { return fog; }
    void setDefaultLevel(const std::string& value) override
    {
        ConsoleConvertedArguments::setString(*binding, 1, "replaced");
        level = value;
    }
    const std::string& getDefaultLevel() const override { return level; }
};
static void levelNameSnapshot()
{
    auto* saved = gameLogic;
    LevelNameLogic logic;
    gameLogic = &logic;
    logic.binding = static_cast<ConsoleObjectBaseImpl*>(declared("hfe.gameLogic", "defaultLevel"));
    std::string name = "original";
    logic.binding->execute(&name, 1);
    check(name == "replaced" && logic.level == "original" && logic.binding->execute(nullptr, 0) == "original",
          "default level owns its input throughout the virtual setter");
    for (const char* method : {"setTeamLanguage", "setTeamName", "setTeamFlag", "setTeamDropVehicle"})
    {
        logic.binding = static_cast<ConsoleObjectBaseImpl*>(declared("hfe.gameLogic", method));
        std::string arguments[] = {"2", "team-original"};
        logic.binding->execute(arguments, 2);
        check(logic.team == 2 && logic.level == "team-original" && !logic.binding->hasReturnValue(),
              "team setter owns its string across virtual dispatch");
    }
    for (const char* method : {"getTeamLanguage", "getTeamName", "getTeamDropVehicle"})
    {
        logic.binding = static_cast<ConsoleObjectBaseImpl*>(declared("hfe.gameLogic", method));
        std::string index = "2";
        check(logic.binding->execute(&index, 1) == "team-original" && logic.binding->hasReturnValue(),
              "team getter copies the borrowed string result");
    }
    logic.binding = static_cast<ConsoleObjectBaseImpl*>(declared("hfe.gameLogic", "fogStartEndAndBase"));
    std::string fog = "1/2/3/4";
    logic.binding->execute(&fog, 1);
    check(logic.fog.x == 1 && logic.fog.y == 2 && logic.fog.z == 3 && logic.fog.w == 4,
          "fog property captures all four components across virtual dispatch");
    gameLogic = saved;
}
static void mapListSnapshot()
{
    auto* savedList = mapList;
    MapList rotation;
    mapList = &rotation;
    auto* binding = row("MapList", "configFile");
    std::string input = "original-maplist.con";
    binding->execute(&input, 1);
    check(rotation.m_configFile == "original-maplist.con" && !binding->hasReturnValue(),
          "map-list filename SET publishes no result");
    check(binding->execute(nullptr, 0) == "original-maplist.con", "map-list getter copies the borrowed filename");
    check(binding->isActive(), "map-list read receiver uses the live global");
    mapList = nullptr;
    check(!binding->isActive(), "map-list read receiver requires the global");
    mapList = savedList;
}
struct MovePlayer : Player
{
    MovePlayer() : Player(1, nullptr) {}
    Vec3 position{};
    bool alive = false;
    int spawn = 0;
    float fov = 0, duration = 0;
    void setFov(float value, float time) override { fov = value; duration = time; }
    void setIsAlive(bool value) override { alive = value; }
    bool getIsAlive() const override { return alive; }
    void setSpawnGroup(int value) override { spawn = value; }
    int getSpawnGroup() const override { return spawn; }
    std::string moveTo(const Vec3& value) override { position = value; return "moved"; }
};
static void playerSnapshot()
{
    auto* savedPlayers = playerManager;
    auto* savedTemplates = objectTemplateManager;
    auto* savedSystem = g_system;
    auto* savedRegistry = gameEventRegistry;
    auto* savedNetwork = io::networkManager;
    const bool dedicated = isDedicated();
    // Same constructor services as client_player_actions_runtime.cpp. An empty template
    // manager skips free-camera creation; dedicated mode skips voice-over profile state.
    setDedicated(true);
    g_system = new System;
    gameEventRegistry = new GameEventRegistry;
    io::networkManager = new io::NetworkManager;
    objectTemplateManager = new ObjectTemplateManager;
    auto* player = new MovePlayer;
    auto* manager = new PlayerSelections;
    playerManager = manager;
    manager->setActivePlayer(player);
    setDedicated(dedicated);
    auto* binding = declared("hfe.gameLogic", "moveTo");
    manager->onSelect = [binding] {
        static_cast<ConsoleObjectBaseImpl*>(binding)->setArgFromString(1, "9/9/9");
    };
    std::string argument = "1/2/3";
    check(binding->execute(&argument, 1) == "moved" && binding->hasReturnValue(),
          "player move publishes its returned string");
    check(player->position.x == 1 && player->position.y == 2 && player->position.z == 3,
          "player move snapshots the vector before selecting the active player");
    for (const char* name : {"isAlive", "spawnGroup", "kit"})
    {
        auto* property = static_cast<ConsoleObjectBaseImpl*>(declared("hfe.gameLogic", name));
        manager->onSelect = [property] { property->setArgFromString(1, "0"); };
        std::string value = std::string(name) == "isAlive" ? "1" : "7";
        property->execute(&value, 1);
        manager->onSelect = {};
        check(property->execute(nullptr, 0) == value, "player property captures input before selection");
    }
    auto* fov = static_cast<ConsoleObjectBaseImpl*>(declared("hfe.gameLogic", "setFov"));
    manager->onSelect = [fov] { fov->setArgFromString(1, "0"); fov->setArgFromString(2, "0"); };
    std::string fovArguments[] = {"75", "2.5"};
    fov->execute(fovArguments, 2);
    check(player->fov == 75 && player->duration == 2.5f && !fov->hasReturnValue(),
          "player FOV captures both floats before selecting the player");
    manager->onSelect = {};
    playerManager = savedPlayers;
    objectTemplateManager = savedTemplates;
    g_system = savedSystem;
    gameEventRegistry = savedRegistry;
    io::networkManager = savedNetwork;
}
// Changes the caller-owned console argument during the receiver's virtual query.
struct ArgumentSelections : ObjectTemplateManager
{
    std::function<void()> onSelect;
    IObjectTemplate* getActiveObjectTemplate() const override
    {
        if (onSelect) onSelect();
        return ObjectTemplateManager::getActiveObjectTemplate();
    }
};
struct SoldierGeometry : SoldierTemplate
{ using SoldierTemplate::m_geometry1P; using SoldierTemplate::m_geometry3P; };
struct BundleName : BundleTemplate
{
    ConsoleObjectBaseImpl* binding = nullptr;
    std::string captured;
    void addTemplate(const std::string& value) override
    { ConsoleConvertedArguments::setString(*binding, 1, "replaced"); captured = value; }
};
struct ComponentFactory : ClassManager
{
    std::string requested;
    IBase* createInstance(std::string name, unsigned iid, IBase* outer) override
    {
        check(iid == IID_IObjectTemplateComponent && !outer, "component factory receives the component interface");
        requested = name;
        return nullptr; // Model a refused component request; no production success is supplied.
    }
};
static void vectorSnapshots()
{
    auto* saved = objectTemplateManager;
    auto* manager = new ArgumentSelections;
    objectTemplateManager = manager;
    auto* antenna = new AntennaObjectTemplate;
    auto* destroyable = new DestroyableObjectTemplate;
    auto* mask = new MaskObjectTemplate;
    const struct { const char* name; IObjectTemplate* object; const char* input; } cases[] = {
        {"antenna.maxSwayAngle", antenna, "2/3"},
        {"minCorner", destroyable, "2/3/4"}, {"maxCorner", destroyable, "5/6/7"},
        {"maskOffset", mask, "8/9/10"},
    };
    for (const auto& entry : cases)
    {
        manager->setActiveObjectTemplate(entry.object);
        auto* binding = static_cast<ConsoleObjectBaseImpl*>(declared("world.objTemplGame", entry.name));
        manager->onSelect = [binding] { binding->setArgFromString(1, "0/0/0"); };
        std::string input = entry.input;
        binding->execute(&input, 1);
        manager->onSelect = {};
        check(binding->execute(nullptr, 0) == input, "template vector captures every component before selection");
    }
    auto* soldier = new SoldierGeometry;
    manager->setActiveObjectTemplate(soldier);
    for (const char* name : {"geometry1P", "geometry3P"})
    {
        auto* binding = static_cast<ConsoleObjectBaseImpl*>(declared("world.objTemplGame", name));
        manager->onSelect = [binding] { ConsoleConvertedArguments::setString(*binding, 1, "replaced"); };
        std::string input = "original-geometry";
        binding->execute(&input, 1);
        manager->onSelect = {};
        check((std::string(name) == "geometry1P" ? soldier->m_geometry1P : soldier->m_geometry3P) == "original-geometry",
              "soldier geometry command owns its name before template selection");
    }
    auto* bundle = new BundleName;
    manager->setActiveObjectTemplate(bundle);
    bundle->binding = static_cast<ConsoleObjectBaseImpl*>(declared("world.objTemplBase", "addTemplate"));
    std::string member = "original-member";
    bundle->binding->execute(&member, 1);
    check(bundle->captured == "original-member" && !bundle->binding->isDynamic(),
          "bundle member command owns its string across the virtual setter");
    auto* savedClasses = classManager;
    ComponentFactory factory;
    classManager = &factory;
    manager->setActiveObjectTemplate(new SimpleObjectTemplate);
    auto* component = static_cast<ConsoleObjectBaseImpl*>(declared("world.objTemplBase", "createComponent"));
    manager->onSelect = [component] { ConsoleConvertedArguments::setString(*component, 1, "replaced"); };
    std::string kind = "original-component";
    component->execute(&kind, 1);
    manager->onSelect = {};
    check(factory.requested == "dice.hfe.world.TemplateComponent.original-component" && !component->isDynamic(),
          "component creation owns its name before template selection and factory refusal");
    classManager = savedClasses;
    objectTemplateManager = saved;
}
static void stringSnapshots()
{
    auto* saved = objectTemplateManager;
    auto* manager = new ArgumentSelections;
    objectTemplateManager = manager;
    auto* emitter = new EmitterTemplate;
    manager->setActiveObjectTemplate(emitter);
    unsigned count = 0;
    for (unsigned index : {0u, 4u, 2u, 1u, 3u})
    {
        const std::string name = "alternateTemplate" + std::to_string(index);
        auto* binding = declared("world.objTemplFx", name.c_str());
        std::string argument = "snapshot-" + std::to_string(index);
        const std::string expected = argument;
        manager->onSelect = [&argument] { argument = "selection-changed"; };
        check(binding->execute(&argument, 1).empty() && !binding->hasReturnValue(),
              "alternate name SET publishes no result");
        manager->onSelect = {};
        check(argument == "selection-changed" && emitter->m_alternateTemplates[index] == expected
              && binding->execute(0, 0) == expected,
              "alternate name snapshots the string before receiver selection");
        check(emitter->m_numAlternateTemplates == static_cast<int>(++count),
              "alternate name update counts nonempty slots across gaps");
    }
    auto* firearm = new GenericFireArmTemplate;
    manager->setActiveObjectTemplate(firearm);
    for (const char* name : {"projectileTemplate", "secondaryProjectileTemplate", "blockInputOnRotBundle"})
    {
        auto* binding = declared("world.objTemplGame", name);
        std::string argument = "snapshot-projectile";
        manager->onSelect = [&argument] { argument = "selection-changed"; };
        check(binding->execute(&argument, 1).empty() && !binding->hasReturnValue(),
              "projectile name SET publishes no result");
        manager->onSelect = {};
        check(argument == "selection-changed" && binding->execute(0, 0) == "snapshot-projectile",
              "projectile name snapshots the string before receiver selection");
    }
    auto* particle = new Particle<SpriteParticleSystemTemplate>;
    auto* descriptor = new geom::SaveDescriptor0;
    particle->attach(descriptor);
    manager->setActiveObjectTemplate(particle);
    const struct { const char* name; const char* input; const char* replacement; } inputs[] = {
        {"isLocalSystem", "1", "0"}, {"isStaticSystem", "1", "0"},
        {"radialDirection", "3", "9"}, {"randomRadialDirection", "4", "9"},
        {"emitRangeX", "CRD_NONE/2/0/0", "CRD_NONE/9/0/0"},
        {"emitRangeY", "CRD_NONE/3/0/0", "CRD_NONE/9/0/0"},
        {"emitRangeZ", "CRD_NONE/4/0/0", "CRD_NONE/9/0/0"}
    };
    for (const auto& entry : inputs)
    {
        auto* binding = declared("world.objTemplFx", entry.name);
        manager->onSelect = [binding, &entry] {
            static_cast<ConsoleObjectBaseImpl*>(binding)->setArgFromString(1, entry.replacement);
            if (std::string(entry.name).find("emitRange") == 0)
                ConsoleConvertedArguments::setDistributionSeed(*static_cast<ConsoleObjectBaseImpl*>(binding), 123);
        };
        std::string input = entry.input;
        check(binding->execute(&input, 1).empty() && !binding->hasReturnValue(),
              "particle property SET publishes no result");
        manager->onSelect = {};
        check(binding->execute(nullptr, 0) == entry.input,
              "particle property captures input before receiver selection");
    }
    check(descriptor->valueEmitRangeX.random.m_seed == 0x759DC150u
          && descriptor->valueEmitRangeY.random.m_seed == 0x759DC150u
          && descriptor->valueEmitRangeZ.random.m_seed == 0x759DC150u,
          "particle distribution snapshot includes the random generator word");
    particle->attach(nullptr);
    auto* type = declared("world.objTemplFx", "emitterType");
    std::string argument = "Radial";
    manager->onSelect = [&argument] { argument = "Box"; };
    check(type->execute(&argument, 1).empty() && !type->hasReturnValue(),
          "emitter type SET publishes no result");
    manager->onSelect = {};
    check(argument == "Box" && type->execute(0, 0) == "Radial",
          "emitter type snapshots the token before receiver selection");
    auto* legacyParticle = new ParticleTemplate;
    const struct {
        const char* name;
        IObjectTemplate* owner;
        OverTimeDistribution* value;
    } curves[] = {
        {"intensityOverTime", emitter, &emitter->m_intensityOverTime},
        {"sizeOverTime", legacyParticle, &legacyParticle->m_sizeOverTime},
        {"gravityModifierOverTime", legacyParticle, &legacyParticle->m_gravityModifierOverTime},
        {"dragOverTime", legacyParticle, &legacyParticle->m_dragOverTime},
        {"alphaOverTime", legacyParticle, &legacyParticle->m_alphaOverTime}
    };
    for (const auto& entry : curves)
    {
        manager->setActiveObjectTemplate(entry.owner);
        auto* binding = declared("world.objTemplFx", entry.name);
        std::string curve = "0/2|50/4";
        manager->onSelect = [binding] {
            static_cast<ConsoleObjectBaseImpl*>(binding)->setArgFromString(1, "0/9|50/8");
        };
        check(binding->execute(&curve, 1).empty() && !binding->hasReturnValue(),
              "curve SET publishes no result");
        manager->onSelect = {};
        check(entry.value->m_samples[0] == 2.0f && entry.value->m_samples[50] == 4.0f
              && (entry.value->m_authored[0] & 1u) && (entry.value->m_authored[1] & (1u << 18))
              && binding->execute(0, 0) == "0/2|50/4",
              "curve snapshots samples and authored keys before receiver selection");
    }
    auto* lightTemplate = new LightSourceTemplate;
    auto* simple = new SimpleObjectTemplate;
    manager->setActiveObjectTemplate(simple);
    for (const char* name : {"aiTemplate", "rotateAsAnimatedUVObject"})
    {
        auto* binding = declared("world.objTemplBase", name);
        std::string value = "snapshot-simple";
        manager->onSelect = [&value] { value = "selection-changed"; };
        check(binding->execute(&value, 1).empty() && !binding->hasReturnValue(),
              "simple string SET publishes no result");
        manager->onSelect = {};
        check(value == "selection-changed" && binding->execute(nullptr, 0) == "snapshot-simple",
              "simple string property captures input before template selection");
    }
    auto* draft = new AirDraftEffectBundleTemplate;
    auto* rotor = new RotorTemplate;
    auto* projectile = new GenericProjectileTemplate;
    const struct {
        const char* tag;
        const char* name;
        IObjectTemplate* owner;
        std::string* value;
    } fields[] = {
        {"world.objTemplBase", "geometry", lightTemplate, &lightTemplate->m_geometry},
        {"world.objTemplFx", "template", emitter, &emitter->m_template},
        {"world.objTemplFx", "collisionEffectName", legacyParticle, &legacyParticle->m_collisionEffectName},
        {"world.objTemplFx", "engineName", draft, &draft->m_string2C0},
        {"world.objTemplVehicle", "engineName", rotor, &rotor->m_engineName},
        {"world.objTemplGame", "trailEffectTemplate", projectile, &projectile->m_string208}
    };
    for (const auto& entry : fields)
    {
        manager->setActiveObjectTemplate(entry.owner);
        ConsoleObject* binding = nullptr;
        for (auto* candidate : consoleBindingList(entry.tag))
            if (entry.name == std::string(candidate->getFunctionName()) && candidate->isActive())
                binding = candidate;
        check(binding != nullptr, "raw string property selects its template class");
        if (!binding) std::abort();
        std::string value = "snapshot-field";
        manager->onSelect = [&value] { value = "selection-changed"; };
        check(binding->execute(&value, 1).empty() && !binding->hasReturnValue(),
              "raw string property SET publishes no result");
        manager->onSelect = {};
        check(value == "selection-changed" && *entry.value == "snapshot-field"
              && binding->execute(0, 0) == "snapshot-field",
              "raw string field snapshots input before template selection");
    }
    auto* componentOwner = new ShapeComponentOwner;
    manager->setActiveObjectTemplate(componentOwner);
    const struct {
        const char* name;
        unsigned iid;
        IObjectTemplateComponent* component;
    } components[] = {
        {"fire.detonatorObject", IID_IWeaponFireCompTemplate, new ExplosivesFireCompTemplate},
        {"ammo.magLinkWeapon", IID_IWeaponAmmoCompTemplate, new DefaultAmmoCompTemplate},
        {"target.connectionEffect", IID_IWeaponTargetCompTemplate, new SimpleTargetCompTemplate},
        {"target.targetObjectTemplate", IID_IWeaponTargetCompTemplate, new LPTargetCompTemplate}
    };
    for (const auto& entry : components)
    {
        componentOwner->iid = entry.iid;
        componentOwner->component = entry.component;
        auto* binding = declared("world.objTemplGame", entry.name);
        std::string value = "snapshot-component";
        manager->onSelect = [&value] { value = "selection-changed"; };
        check(binding->execute(&value, 1).empty() && !binding->hasReturnValue(),
              "weapon component name SET publishes no result");
        manager->onSelect = {};
        check(value == "selection-changed" && binding->execute(0, 0) == "snapshot-component",
              "weapon component name snapshots the string before receiver selection");
    }
    auto* detonation = new DefaultDetonationCompTemplate;
    componentOwner->iid = IID_IProjectileDetonationCompTemplate;
    componentOwner->component = detonation;
    detonation->setEndEffect(emitter);
    auto* endEffect = declared("world.objTemplGame", "detonation.endEffectTemplate");
    std::string endName = "snapshot-end-effect";
    manager->onSelect = [&endName] { endName = "selection-changed"; };
    check(endEffect->execute(&endName, 1).empty() && !endEffect->hasReturnValue(),
          "detonation end-effect SET publishes no result");
    manager->onSelect = {};
    check(endName == "selection-changed" && detonation->getEndEffectName() == "snapshot-end-effect"
          && endEffect->execute(nullptr, 0) == "snapshot-end-effect",
          "detonation end-effect name captures input before component selection");
    check(detonation->getEndEffect() == emitter,
          "detonation end-effect name assignment preserves the cached pointer");
    auto* effectRotation = static_cast<ConsoleObjectBaseImpl*>(declared("world.objTemplGame", "detonation.effectRotation"));
    manager->onSelect = [effectRotation] { effectRotation->setArgFromString(1, "0/0/0"); };
    std::string angles = "2/3/4";
    effectRotation->execute(&angles, 1);
    manager->onSelect = {};
    check(effectRotation->execute(nullptr, 0) == angles,
          "detonation rotation captures all coordinates before component selection");
    objectTemplateManager = saved;
}
// Observes the repeated virtual selections in the template-flag console executors.
struct FlagSelections : ObjectTemplateManager
{
    mutable unsigned queries = 0;
    IObjectTemplate* first = 0;
    IObjectTemplate* second = 0;
    std::function<void()> onFirst;
    IObjectTemplate* getActiveObjectTemplate() const override
    {
        ++queries;
        if (queries == 1 && onFirst) onFirst();
        return queries == 1 ? first : second;
    }
};
struct FlagReads : SimpleObjectTemplate
{
    mutable std::function<void()> onRead;
    unsigned int getFlags() const override
    {
        if (onRead) onRead();
        return SimpleObjectTemplate::getFlags();
    }
};
static void templateFlags()
{
    auto* saved = objectTemplateManager;
    auto* manager = new FlagSelections;
    auto* first = new SimpleObjectTemplate;
    auto* second = new FlagReads;
    manager->first = first; manager->second = second;
    objectTemplateManager = manager;
    const struct { const char* name; unsigned bit; } flags[] = {
        {"saveInSeparateFile", 1}, {"createNotInGrid", 2}, {"createInvisible", 4},
        {"createVisibleInEditor", 8}, {"isNotSaveable", 16}, {"templateHasBeenUsed", 32},
        {"createdInEditor", 128}, {"isDestructable", 512}, {"castsDynamicShadow", 2048},
        {"hasRelativeOffset", 4096}
    };
    for (const auto& flag : flags)
    {
        auto* binding = declared("world.objectManager", flag.name);
        first->updateFlags(0, ~0u); second->updateFlags(0, ~0u);
        manager->queries = 0;
        std::string value = "1";
        check(binding->execute(&value, 1).empty() && !binding->hasReturnValue(),
              "template flag SET has no result");
        check(manager->queries == 2 && first->getFlags() == 0 && second->getFlags() == flag.bit,
              "template flag SET uses the second active-template query");
        manager->queries = 0;
        check(binding->execute(0, 0) == "1" && manager->queries == 2,
              "template flag GET uses the second active-template query");
        manager->queries = 0; value = "0";
        binding->execute(&value, 1);
        check(manager->queries == 2 && second->getFlags() == 0, "template flag clears its selected bit");
    }
    auto* save = declared("world.objectManager", "saveInSeparateFile");
    auto* invisible = declared("world.objectManager", "createInvisible");
    manager->onFirst = [invisible] { invisible->isActive(); };
    manager->queries = 0;
    std::string value = "1";
    save->execute(&value, 1);
    manager->onFirst = {};
    check(manager->queries == 3 && second->getFlags() == 4,
          "nested activity query changes the shared template flag selector before SET");
    second->onRead = [invisible] { invisible->isActive(); };
    manager->queries = 0;
    check(save->execute(0, 0) == "1" && manager->queries == 3,
          "template flag GET reads the shared selector after virtual getFlags");
    second->onRead = {};
    objectTemplateManager = saved;
}
// Models a component exposing only the base animation CID; no component is created or run.
struct AnimationBaseOnly : DefaultAnimationCompTemplate
{
    void* queryImplementation(unsigned cid) override
    { return cid == CID_DefaultAnimationCompTemplate ? 0 : DefaultAnimationCompTemplate::queryImplementation(cid); }
};
template<class Component> static void attach(SimpleObjectTemplate* owner, Component* component)
{ owner->setComponent(component->getInterfaceID(), static_cast<IObjectTemplateComponent*>(component)); }
template<class Base> struct Frames : Base
{
    unsigned writes = 0, refreshes = 0;
    std::function<void()> onWrite;
    void setAnimationFrameWidth(unsigned value) override
    { ++writes; Base::setAnimationFrameWidth(value); if (onWrite) onWrite(); }
    void setAnimationFrameHeight(unsigned value) override
    { ++writes; Base::setAnimationFrameHeight(value); if (onWrite) onWrite(); }
    void refreshDerivedState() override { ++refreshes; }
};
template<class Template, class Descriptor> static void frames(std::vector<ConsoleObject*>& widths,
                                                             std::vector<ConsoleObject*>& heights)
{
    auto* value = new Particle<Template>;
    auto* descriptor = new Frames<Descriptor>;
    // Setter null guards are part of the recovered accessors; getters require the descriptor.
    value->setAnimationFrameWidth(7); value->setAnimationFrameHeight(9);
    value->attach(descriptor); objectTemplateManager->setActiveObjectTemplate(value);
    widths.push_back(select("animationFrameWidth")); heights.push_back(select("animationFrameHeight"));
    propertyMetadata("animationFrameWidth", 23, "int");
    propertyMetadata("animationFrameHeight", 23, "int");
    call("ObjectTemplate", "animationFrameWidth", {"37"});
    call("ObjectTemplate", "animationFrameHeight", {"41"});
    check(descriptor->valueAnimationFrameWidth == 37 && descriptor->valueAnimationFrameHeight == 41
          && call("ObjectTemplate", "animationFrameWidth") == "37"
          && call("ObjectTemplate", "animationFrameHeight") == "41", "frame dimensions reach the selected descriptor");
    check(descriptor->writes == 2 && descriptor->refreshes == 2, "frame writes refresh derived state");
    descriptor->onWrite = [value] { value->attach(0); };
    call("ObjectTemplate", "animationFrameWidth", {"43"});
    check(descriptor->writes == 3 && descriptor->refreshes == 2, "frame setter rechecks descriptor after dispatch");
    value->attach(descriptor);
}
template<class Template, class Descriptor> static ConsoleObject* particleGraph()
{
    auto* value = new Particle<Template>;
    auto* descriptor = new Descriptor;
    value->attach(descriptor); objectTemplateManager->setActiveObjectTemplate(value);
    auto* binding = select("transparencyGraph");
    call("ObjectTemplate", "transparencyGraph", {"1/2/3/4"});
    const Vec4& graph = descriptor->valueTransparencyGraph;
    check(graph.x == 1 && graph.y == 2 && graph.z == 3 && graph.w == 4,
          "particle graph writes all four descriptor components");
    check(!call("ObjectTemplate", "transparencyGraph").empty(), "particle graph read publishes a value");
    for (const char* name : {"showInFirstPerson", "showInThirdPerson"})
    {
        select(name); call("ObjectTemplate", name, {"0"});
        check(call("ObjectTemplate", name) == "0", "particle visibility round trip");
    }
    check(!value->m_byte40 && !value->m_byte41, "particle visibility uses its own flags");
    return binding;
}
struct HalfDistanceOutput : NullSoundTemplate
{
    float value = 0;
    unsigned writes = 0;
    void setHalfVolumeDistance(float input) override { value = input; ++writes; }
};
struct MinimumDistanceQueries : SoundObjectTemplate
{
    mutable unsigned reads = 0;
    bool countQueries = true;
    float getMinDistance() const override
    { return countQueries ? static_cast<float>(++reads * 3) : SoundObjectTemplate::getMinDistance(); }
};
struct SoundNameInputs : SoundObjectTemplate
{
    std::string filename, volume, pitch;
    void setFilename(const std::string& value) override { filename = value; }
    std::string getFilename() const override { return filename; }
    void setVolumeEnvelope(const std::string& value) override { volume = value; }
    std::string getVolumeEnvelope() const override { return volume; }
    void setPitchEnvelope(const std::string& value) override { pitch = value; }
    std::string getPitchEnvelope() const override { return pitch; }
};
static void soundHalfDistance()
{
    auto* savedAudio = g_bfSound;
    auto* savedManager = objectTemplateManager;
    auto* audio = new BfSoundNull;
    g_bfSound = audio;
    auto* sound = new MinimumDistanceQueries;
    auto* output = new HalfDistanceOutput;
    sound->m_impl = output;
    sound->m_minDistanceMultiplier = 2;
    sound->m_halfVolumeDistanceMultiplier = 4;
    auto* manager = new ArgumentSelections;
    objectTemplateManager = manager;
    auto* nameInputs = new SoundNameInputs;
    manager->setActiveObjectTemplate(nameInputs);
    for (const char* name : {"soundFilename", "volumeEnvelope", "pitchEnvelope"})
    {
        auto* property = declared("sound.bfsound", name);
        std::string input = "snapshot-sound";
        manager->onSelect = [&input] { input = "selection-changed"; };
        check(property->execute(&input, 1).empty() && !property->hasReturnValue(),
              "sound string SET publishes no result");
        manager->onSelect = {};
        check(property->execute(nullptr, 0) == "snapshot-sound",
              "sound string property captures input before receiver selection");
    }
    manager->setActiveObjectTemplate(sound);
    auto* binding = declared("sound.bfsound", "halfVolumeDistance");
    std::string argument = "0";
    check(binding->execute(&argument, 1).empty() && !binding->hasReturnValue(),
          "half-volume distance SET publishes no result");
    check(sound->reads == 1 && output->writes == 1 && output->value == 48
          && sound->m_halfVolumeDistance == 0 && binding->execute(0, 0) == "0",
          "near-zero half-volume distance queries minimum once and retains raw value");
    sound->reads = 0;
    argument = "5";
    binding->execute(&argument, 1);
    check(sound->reads == 0 && output->writes == 2 && output->value == 20
          && sound->m_halfVolumeDistance == 5,
          "nonzero half-volume distance skips the minimum query");
    sound->countQueries = false;
    const struct { const char* name; float SoundObjectTemplate::*member; } ranges[] = {
        {"minDistance", &SoundObjectTemplate::m_minDistance},
        {"halfVolumeDistance", &SoundObjectTemplate::m_halfVolumeDistance},
        {"volume", &SoundObjectTemplate::m_volume},
        {"pitch", &SoundObjectTemplate::m_pitch},
        {"reverbLevel", &SoundObjectTemplate::m_reverbLevel}
    };
    for (const auto& entry : ranges)
    {
        auto* property = declared("sound.bfsound", entry.name);
        argument = "0.5";
        property->execute(&argument, 1);
        auto* converted = static_cast<ConsoleObjectBaseImpl*>(property);
        ConsoleConvertedArguments::setFloat(*converted, std::numeric_limits<float>::quiet_NaN());
        converted->checkObjectRange(true);
        converted->executeObjectMethod();
        check(std::isnan(sound->*entry.member), "sound range hook preserves unordered input");
    }
    objectTemplateManager = savedManager;
    g_bfSound = savedAudio;
}
struct ScriptRunConsole : io::OldConsole
{
    bool answer = false;
    std::vector<std::string> received;
    std::string* output = nullptr;
    ConsoleObjectBaseImpl* binding = nullptr;
    std::string captured;
    int key = 0;
    void replaceInput(unsigned index)
    { if (binding) ConsoleConvertedArguments::setString(*binding, index, "replaced"); }
    void setWorkingPath(const std::string& value) override
    { replaceInput(1); captured = value; }
    const std::string& getWorkingPath() const override { return captured; }
    std::string listVariables(const std::string& value) override
    { replaceInput(1); captured = value; return captured; }
    std::string listConstants(const std::string& value) override
    { replaceInput(1); captured = value; return captured; }
    bool bindKeyToConsoleScript(int index, const std::string& value) override
    { replaceInput(2); key = index; captured = value; return true; }
    bool run(const std::string& file, const std::string& a1, const std::string& a2,
             const std::string& a3, const std::string& a4, const std::string& a5,
             const std::string& a6, const std::string& a7, const std::string& a8,
             std::string& out) override
    {
        received = {file, a1, a2, a3, a4, a5, a6, a7, a8};
        output = &out;
        out = "discarded script output";
        return answer;
    }
};
static void scriptResult()
{
    auto* saved = io::mainConsole;
    auto* observer = new ScriptRunConsole;
    io::mainConsole = observer;
    auto* binding = declared("io.FileManager", "run");
    std::string arguments[] = {"script", "first", "second", "third", "fourth"};
    for (int count = 1; count <= 5; ++count)
        for (bool answer : {false, true})
        {
            observer->answer = answer;
            const std::string result = binding->execute(arguments, count);
            check(binding->hasReturnValue() && result == std::string(1, static_cast<char>(answer)),
                  "script result is a single Boolean byte, including zero");
            check(observer->received.size() == 9 && observer->output == &io::Console::ignoredString_,
                  "script command supplies nine strings and discards output into the shared sink");
            for (int index = 0; index < 9; ++index)
                check(observer->received[index] == (index < count ? arguments[index] : std::string()),
                      "script command preserves supplied arguments and defaults omitted strings");
        }
    io::mainConsole = saved;
}
static void consoleStringSnapshots()
{
    auto* saved = io::mainConsole;
    ScriptRunConsole observer;
    io::mainConsole = &observer;
    for (const char* name : {"workingPath", "listVariables", "listConstants", "bindKeyToConsoleScript"})
    {
        observer.binding = static_cast<ConsoleObjectBaseImpl*>(declared("io.FileManager", name));
        std::string arguments[] = {"3", "original-script"};
        const bool bind = std::string(name) == "bindKeyToConsoleScript";
        if (!bind) arguments[0] = "original-prefix";
        observer.binding->execute(arguments, bind ? 2 : 1);
        check(observer.captured == (bind ? "original-script" : "original-prefix"),
              "console string operation owns input across virtual dispatch");
        if (bind) check(observer.key == 3, "console key binding captures its key before dispatch");
    }
    observer.binding = nullptr;
    check(declared("io.FileManager", "listVariables")->execute(nullptr, 0) == "v_"
          && declared("io.FileManager", "listConstants")->execute(nullptr, 0) == "c_",
          "console list commands preserve omitted prefix defaults");
    io::mainConsole = saved;
}
struct TriggerCalls : ::dice::anim::Trigger
{
    ConsoleObjectBaseImpl* binding = nullptr;
    std::string captured;
    void capture(const std::string& value) { ConsoleConvertedArguments::setString(*binding, 1, "replaced"); captured = value; }
    void addChild(const std::string& value) override { capture(value); }
    void removeChild(const std::string& value) override { capture(value); }
    void addBundle(const std::string& value) override { capture(value); }
    void removeBundle(const std::string& value) override { capture(value); }
};
static void triggerStringSnapshots()
{
    auto* savedConsole = io::mainConsole;
    auto* savedManager = ::dice::anim::animationSystemTemplateManager;
    auto* savedValues = ::dice::anim::valueHolderManager;
    ScriptRunConsole console;
    io::mainConsole = &console;
    auto* manager = new ::dice::anim::AnimationSystemTemplateManager;
    ::dice::anim::animationSystemTemplateManager = manager;
    ::dice::anim::valueHolderManager = new ::dice::anim::ValueHolderManager;
    auto* system = manager->load("console-animation.inc");
    // The console observer refuses both scripts; loadScript still initializes its real managers.
    check(!system->loadScript("console-animation.inc"), "animation setup refuses script execution without file access");
    auto* trigger = new TriggerCalls;
    system->getTriggerManager()->setActiveTrigger("", trigger);
    for (const char* name : {"addChild", "removeChild", "addBundle", "removeBundle"})
    {
        trigger->binding = static_cast<ConsoleObjectBaseImpl*>(declared("anim.boneAnimation", name));
        std::string input = "original-animation";
        trigger->binding->execute(&input, 1);
        check(trigger->captured == "original-animation" && !trigger->binding->isDynamic()
              && !trigger->binding->hasReturnValue(), "trigger command owns its name and preserves static metadata");
    }
    io::mainConsole = savedConsole;
    ::dice::anim::animationSystemTemplateManager = savedManager;
    ::dice::anim::valueHolderManager = savedValues;
}
struct HeightDataCalls : Heightmap
{
    ConsoleObjectBaseImpl* binding = nullptr;
    std::string captured;
    bool loadHeightData(const std::string& value) override
    { ConsoleConvertedArguments::setString(*binding, 1, "replaced"); captured = value; return false; }
    bool loadMaterialData(const std::string& value) override
    { ConsoleConvertedArguments::setString(*binding, 1, "replaced"); captured = value; return true; }
};
struct HeightDataCluster : HeightmapCluster
{
    IHeightmap* tile = nullptr;
    IHeightmap* getActiveHeightmap() const override { return tile; }
};
struct DeleteInfoCalls : io::NetworkableInfoManager
{
    ConsoleObjectBaseImpl* binding = nullptr;
    std::string captured;
    void deleteInfo(const std::string& value) override
    { ConsoleConvertedArguments::setString(*binding, 1, "replaced"); captured = value; }
};
static void serviceStringSnapshots()
{
    auto* savedCluster = heightmapCluster;
    auto* cluster = new HeightDataCluster;
    auto* heightmap = new HeightDataCalls;
    cluster->tile = heightmap; heightmapCluster = cluster;
    for (const char* name : {"loadHeightData", "loadMaterialData"})
    {
        heightmap->binding = static_cast<ConsoleObjectBaseImpl*>(declared("world.physics.heightmap", name));
        std::string input = "original-heightmap";
        heightmap->binding->execute(&input, 1);
        check(heightmap->captured == "original-heightmap" && !heightmap->binding->isDynamic()
              && !heightmap->binding->hasReturnValue(), "heightmap loader owns filename and discards the result");
    }
    heightmapCluster = savedCluster;
    auto* savedInfo = io::networkableInfoManager;
    auto* info = new DeleteInfoCalls; io::networkableInfoManager = info;
    info->binding = static_cast<ConsoleObjectBaseImpl*>(declared("io.network", "deleteInfo"));
    std::string name = "original-descriptor";
    info->binding->execute(&name, 1);
    check(info->captured == "original-descriptor" && !info->binding->isDynamic() && !info->binding->hasReturnValue(),
          "network descriptor deletion owns the name during the typed virtual call");
    io::networkableInfoManager = savedInfo;
}
static void run()
{
    objectQueries();
    aiControlMasks();
    playerSnapshot();
    levelNameSnapshot();
    mapListSnapshot();
    vectorSnapshots();
    stringSnapshots();
    soundHalfDistance();
    scriptResult();
    consoleStringSnapshots();
    triggerStringSnapshots();
    serviceStringSnapshots();
    templateFlags();
    auto* saved = objectTemplateManager->getActiveObjectTemplate();
    auto* savedAnimations = ::dice::anim::animationSystemTemplateManager;
    // The real manager defers script reads; no ECCore event is pumped by this fixture.
    ::dice::anim::animationSystemTemplateManager = new ::dice::anim::AnimationSystemTemplateManager;
    mainConsoleObjects->registerConsoleObjects(consoleBindingList("game.spawnSystem"));
    const struct { const char* name; unsigned count; } counts[] = {
        {"animationFrameWidth", 4}, {"animationFrameHeight", 4}, {"damage", 2},
        {"deviation.fireDevAdd", 2}, {"deviation.fireDevMax", 2}, {"deviation.fireDevSub", 2},
        {"engineName", 2}, {"insideFOV", 2}, {"isStatic", 2}, {"itemType", 2}, {"pcoId", 2},
        {"seatAnimationSystem", 2}, {"seek.targetType", 2}, {"setMinSpawnHeight", 2},
        {"showInFirstPerson", 2}, {"showInThirdPerson", 2}, {"soundFilter", 2},
        {"startDelay", 3}, {"team", 5}, {"transparencyGraph", 3}, {"worldFOV", 2}
    };
    for (const auto& entry : counts) check(bindings(entry.name).size() == entry.count, entry.name);

    auto* decal = new world::DecalTemplate;
    auto* decalDescriptor = new geom::ConsoleDecalProbe; decal->m_decal = decalDescriptor;
    objectTemplateManager->setActiveObjectTemplate(decal);
    std::vector<ConsoleObject*> widths{select("animationFrameWidth")}, heights{select("animationFrameHeight")};
    propertyMetadata("animationFrameWidth", 0, "int");
    propertyMetadata("animationFrameHeight", 0, "int");
    call("ObjectTemplate", "animationFrameWidth", {"11"}); call("ObjectTemplate", "animationFrameHeight", {"13"});
    check(decalDescriptor->width == 11 && decalDescriptor->height == 13
          && call("ObjectTemplate", "animationFrameWidth") == "11"
          && call("ObjectTemplate", "animationFrameHeight") == "13", "decal dimensions use the decal descriptor");
    auto* decalStatic = select("isStatic"); call("ObjectTemplate", "isStatic", {"0"});
    auto* env = new EnvMapTemplate;
    auto* envDescriptor = new Rend::EnvMapObjectTemplate("fixture"); env->m_envMap = envDescriptor;
    objectTemplateManager->setActiveObjectTemplate(env);
    check(select("isStatic") != decalStatic, "environment map has a separate static binding");
    call("ObjectTemplate", "isStatic", {"1"});
    check(envDescriptor->m_isStatic && !decalDescriptor->isStatic
          && call("ObjectTemplate", "isStatic") == "1", "static writes stay with the selected renderer template");
    frames<SpriteParticleSystemTemplate, geom::SaveDescriptor0>(widths, heights);
    frames<TrailSystemTemplate, geom::SaveDescriptor2>(widths, heights);
    frames<NonScreenAlignedParticleSystemTemplate, geom::SaveDescriptor4>(widths, heights);
    check(bindings("animationFrameWidth") == widths && bindings("animationFrameHeight") == heights,
          "frame registrations retain decal, sprite, trail, NSA declaration order");
    for (unsigned i = 0; i < widths.size(); ++i)
        for (unsigned j = i + 1; j < widths.size(); ++j)
            check(widths[i] != widths[j] && heights[i] != heights[j], "each frame class selects a distinct registration");
    check(decalDescriptor->width == 11 && decalDescriptor->height == 13, "other frame receivers leave decal state alone");

    auto* legacy = new ParticleTemplate; objectTemplateManager->setActiveObjectTemplate(legacy);
    auto* legacyGraph = select("transparencyGraph"); call("ObjectTemplate", "transparencyGraph", {"5/6/7/8"});
    const Vec4& graph = legacy->getTransparencyGraph();
    check(graph.x == 5 && graph.y == 6 && graph.z == 7 && graph.w == 8, "legacy particle graph uses its own storage");
    auto* spriteGraph = particleGraph<SpriteParticleSystemTemplate, geom::SaveDescriptor0>();
    check(spriteGraph != legacyGraph, "legacy and descriptor graph registrations differ");
    check(particleGraph<MeshParticleSystemTemplate, geom::SaveDescriptor1>() == spriteGraph
          && particleGraph<TrailSystemTemplate, geom::SaveDescriptor2>() == spriteGraph
          && particleGraph<NonScreenAlignedParticleSystemTemplate, geom::SaveDescriptor4>() == spriteGraph,
          "the four sprite-base classes share the original graph registration");
    auto* emitterGraph = particleGraph<ParticleSystemEmitterTemplate, geom::SaveDescriptor3>();
    check(emitterGraph != spriteGraph && emitterGraph != legacyGraph, "particle emitter has its own graph registration");
    auto* emitter = new EmitterTemplate; objectTemplateManager->setActiveObjectTemplate(emitter);
    for (const char* name : {"showInFirstPerson", "showInThirdPerson"})
    { select(name); call("ObjectTemplate", name, {"1"}); check(call("ObjectTemplate", name) == "1", "emitter visibility round trip"); }
    check(emitter->m_showInFirstPerson && emitter->m_showInThirdPerson, "emitter visibility uses emitter flags");

    auto* projectile = new GenericProjectileTemplate; objectTemplateManager->setActiveObjectTemplate(projectile);
    auto* projectileDamage = select("damage"); call("ObjectTemplate", "damage", {"23.5"});
    auto* projectileDelay = select("startDelay"); call("ObjectTemplate", "startDelay", {"1.5"});
    auto* obstacle = new ObstacleTemplate; objectTemplateManager->setActiveObjectTemplate(obstacle);
    check(select("damage") != projectileDamage, "obstacle has its own damage registration");
    call("ObjectTemplate", "damage", {"31.5"});
    check(obstacle->m_unknown17C == 31.5f && projectile->m_projectileDamage == 23.5f
          && call("ObjectTemplate", "damage") == "31.5", "damage fields stay independent");
    auto* wing = new WingTemplate; objectTemplateManager->setActiveObjectTemplate(wing);
    auto* wingDelay = select("startDelay"); call("ObjectTemplate", "startDelay", {"2.5"});
    auto* force = new ForceFields; objectTemplateManager->setActiveObjectTemplate(force);
    auto* forceDelay = select("startDelay"); call("ObjectTemplate", "startDelay", {"3.5"});
    check(wingDelay != forceDelay && wingDelay != projectileDelay && forceDelay != projectileDelay
          && wing->m_startDelay == 2.5f && force->startDelay == 3.5f && projectile->m_field1D4 == 1.5f,
          "all three start delays have independent registrations and fields");

    auto* rotor = new RotorTemplate; objectTemplateManager->setActiveObjectTemplate(rotor);
    auto* rotorName = select("engineName"); call("ObjectTemplate", "engineName", {"rotor-engine"});
    auto* air = new AirDraftEffectBundleTemplate; objectTemplateManager->setActiveObjectTemplate(air);
    check(select("engineName") != rotorName, "air draft has its own engine name registration");
    call("ObjectTemplate", "engineName", {"draft-engine"});
    check(rotor->m_engineName == "rotor-engine" && air->m_string2C0 == "draft-engine", "engine names stay independent");

    auto* camera = new CameraTemplate; objectTemplateManager->setActiveObjectTemplate(camera);
    auto* cameraWorld = select("worldFOV"); auto* cameraInside = select("insideFOV"); auto* cameraId = select("pcoId");
    call("ObjectTemplate", "worldFOV", {"1.75"}); call("ObjectTemplate", "insideFOV", {"2.75"});
    call("ObjectTemplate", "pcoId", {"17"});
    auto* freeCamera = new FreeFields; objectTemplateManager->setActiveObjectTemplate(freeCamera);
    check(select("worldFOV") != cameraWorld && select("insideFOV") != cameraInside, "free camera has separate FOV registrations");
    call("ObjectTemplate", "worldFOV", {"3.75"}); call("ObjectTemplate", "insideFOV", {"4.75"});
    check(camera->getWorldFOV() == 1.75f && camera->getInsideFOV() == 2.75f
          && freeCamera->m_defaultFoV == 3.75f && freeCamera->m_activeFoV == 4.75f, "camera FOV fields stay independent");

    auto* pco = new PlayerControlObjectTemplate; objectTemplateManager->setActiveObjectTemplate(pco);
    check(select("pcoId") != cameraId, "PCO has its own id registration"); call("ObjectTemplate", "pcoId", {"19"});
    auto* pcoSeat = select("seatAnimationSystem"); call("ObjectTemplate", "seatAnimationSystem", {"pco-seat"});
    auto* pcoSound = select("soundFilter"); call("ObjectTemplate", "soundFilter", {"pco-filter"});
    auto* ladder = new LadderTemplate; objectTemplateManager->setActiveObjectTemplate(ladder);
    check(select("seatAnimationSystem") != pcoSeat, "ladder has its own seat registration");
    call("ObjectTemplate", "seatAnimationSystem", {"ladder-seat"});
    auto* soldier = new SoldierTemplate; objectTemplateManager->setActiveObjectTemplate(soldier);
    check(select("soundFilter") != pcoSound, "soldier has its own sound filter registration");
    call("ObjectTemplate", "soundFilter", {"soldier-filter"});
    check(pco->getPcoId() == 19 && camera->getDefaultPcoId() == 17
          && pco->getSeatAnimationSystem() == "pco-seat" && ladder->getSeatAnimationSystem() == "ladder-seat"
          && pco->getSoundFilter() == "pco-filter" && soldier->getSoundFilter() == "soldier-filter", "id, seat and filter receivers keep independent storage");

    auto* simple = new SimpleObjectTemplate;
    auto* deviation = new DeviationFields; attach(simple, deviation);
    objectTemplateManager->setActiveObjectTemplate(simple);
    auto* deviationBinding = select("deviation.fireDevMax");
    for (const char* name : {"deviation.fireDevMax", "deviation.fireDevAdd", "deviation.fireDevSub"})
    { select(name); call("ObjectTemplate", name, {"0.25"}); check(call("ObjectTemplate", name) == "0.25", "simple deviation read/write"); }
    auto* soldierDeviation = new SoldierDeviationFields; attach(simple, soldierDeviation);
    check(select("deviation.fireDevMax") != deviationBinding, "soldier deviation has separate registrations");
    for (const char* name : {"deviation.fireDevMax", "deviation.fireDevAdd", "deviation.fireDevSub"})
    { select(name); call("ObjectTemplate", name, {"0.5"}); check(call("ObjectTemplate", name) == "0.5", "soldier deviation read/write"); }
    check(deviation->m_fireDevMax == 0.25f && deviation->m_fireDevAdd == 0.25f && deviation->m_fireDevSub == 0.25f
          && soldierDeviation->m_fireDevMax == 0.5f && soldierDeviation->m_fireDevAdd == 0.5f && soldierDeviation->m_fireDevSub == 0.5f,
          "deviation writes stay with the selected concrete component");
    auto* targetDeviation = new TargetDeviationCompTemplate; attach(simple, targetDeviation);
    for (const char* name : {"deviation.fireDevMax", "deviation.fireDevAdd", "deviation.fireDevSub"}) inactive(name);
    auto* animation = new DefaultAnimationCompTemplate; attach(simple, animation);
    select("animation.animateOnZoom"); call("ObjectTemplate", "animation.animateOnZoom", {"1"});
    check(animation->getAnimateOnZoom(), "default animation receives animate-on-zoom");
    auto* baseAnimation = new AnimationBaseOnly; attach(simple, baseAnimation);
    inactive("animation.animateOnZoom");

    auto* closest = new SeekClosestTargetCompTemplate; attach(simple, closest);
    auto* closestBinding = select("seek.targetType"); call("ObjectTemplate", "seek.targetType", {"TTHeat"});
    auto* fixed = new FixedTargetCompTemplate; attach(simple, fixed);
    check(select("seek.targetType") != closestBinding, "fixed target has a separate target-type registration");
    call("ObjectTemplate", "seek.targetType", {"TTLaser"});
    check(static_cast<int>(closest->getTargetType()) == 2 && static_cast<int>(fixed->getTargetType()) == 1,
          "seek target-type fields stay independent");

    auto* item = new ItemTemplate; objectTemplateManager->setActiveObjectTemplate(item);
    auto* itemTeam = select("team"); call("ObjectTemplate", "team", {"1"});
    // ELF 0x85C1E50 and both PE images have a separate ItemTemplate registration.
    auto* itemType = select("itemType");
    // The ItemTemplate row inherits category zero: PE defaults 0x8492DF/0x75C530,
    // copied at 0x50D0ED/0x4885B7; ELF instance 0x08AD7240 copies it at 0x085AE593.
    propertyMetadata("itemType", 0, "int");
    call("ObjectTemplate", "itemType", {"-7"});
    check(item->getItemType() == -7 && call("ObjectTemplate", "itemType") == "-7",
          "item identity reaches the ItemTemplate interface");
    auto* firearm = new GenericFireArmTemplate;
    objectTemplateManager->setActiveObjectTemplate(firearm);
    check(select("itemType") != itemType, "firearm item type keeps its own registration");
    propertyMetadata("itemType", 16, "int");
    call("ObjectTemplate", "itemType", {"9"});
    check(firearm->getItemType() == 9 && call("ObjectTemplate", "itemType") == "9"
          && item->getItemType() == -7, "item type writes remain with the selected receiver");
    auto* spawn = new ObjectSpawnerTemplate; objectTemplateManager->setActiveObjectTemplate(spawn);
    auto* spawnTeam = select("team"); call("ObjectTemplate", "team", {"2"});
    auto* depot = new SupplyDepotTemplate; objectTemplateManager->setActiveObjectTemplate(depot);
    auto* depotTeam = select("team"); call("ObjectTemplate", "team", {"3"});
    auto* supply = new SupplyFields; objectTemplateManager->setActiveObjectTemplate(supply);
    auto* supplyTeam = select("team"); call("ObjectTemplate", "team", {"4"});
    auto* point = new ControlPointTemplate; objectTemplateManager->setActiveObjectTemplate(point);
    auto* pointTeam = select("team"); call("ObjectTemplate", "team", {"5"});
    const std::vector<ConsoleObject*> teams{itemTeam, spawnTeam, depotTeam, supplyTeam, pointTeam};
    for (unsigned i = 0; i < teams.size(); ++i)
        for (unsigned j = i + 1; j < teams.size(); ++j) check(teams[i] != teams[j], "team receivers have distinct registrations");
    check(item->getTeam() == 1 && spawn->getTeam() == 2 && depot->m_team == 3 && supply->team == 4
          && point->getStartTeam() == 5 && !pointTeam->hasReturnValue(), "team writes reach all five receivers; control point is set-only");
    auto* spawnPoint = new SpawnPointTemplate; objectTemplateManager->setActiveObjectTemplate(spawnPoint);
    select("setMinSpawnHeight", 2);
    for (auto* binding : bindings("setMinSpawnHeight"))
    {
        std::string args[]{"6.5"}; binding->execute(args, 1);
        check(spawnPoint->m_minSpawnHeight == 6.5f && !binding->hasReturnValue(), "both identical spawn-height registrations write the same field");
        spawnPoint->m_minSpawnHeight = 0;
    }
    auto* unrelated = new SimpleObjectTemplate;
    for (IObjectTemplate* value : {static_cast<IObjectTemplate*>(unrelated), static_cast<IObjectTemplate*>(0)})
    {
        objectTemplateManager->setActiveObjectTemplate(value);
        for (const auto& entry : counts) inactive(entry.name);
        inactive("animation.animateOnZoom");
    }
    objectTemplateManager->setActiveObjectTemplate(saved);
    ::dice::anim::animationSystemTemplateManager = savedAnimations;
}
} // namespace console_receivers
