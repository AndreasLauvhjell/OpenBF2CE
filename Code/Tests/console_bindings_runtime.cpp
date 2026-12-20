// [TEMP] [CHOSEN, not recovered] Real console/receiver checks without engine startup.
// Models input availability and authored descriptor state; it does not construct the GPU-owning
// particle manager or exercise particle collection. Unused observer methods abort. Services live until exit.
// This fixture is selected by the macOS console checks and uses POSIX process/file APIs.
#if !defined(_WIN32)
#include "../BF2/Core/ConsoleObjectMacro.h"
#include "../BF2/Core/ConsoleVectorCopy.h"
#include "../BF2/Game/Objects/FireCompTemplate.h"
#include "../BF2/Game/Objects/ThrownFireCompTemplate.h"
#include "../BF2/Game/Objects/MaskObjectTemplate.h"
#include "../BF2/Game/Objects/RotationalBundleLeaves.h"
#include "../BF2/Game/Objects/ControlPointTemplate.h"
#include "../BF2/Game/GameEvents/RadioMessageEvent.h"
#include "../BF2/External/BFMeme/NodeState.h"
#include "../BF2/External/BFMeme/RuntimeStrings.h"
#include "../BF2/Core/OverTimeDistribution.h"
#include "../BF2/Math/Math.h"
#include "../BF2/IO/Stream/MemStream.h"
#include "../BF2/Menu/ISwiffHost.h"
#include "../BF2/Physics/SoldierPhysicsNode.h"
#include "../BF2/Game/Objects/Game/Engine.h"
#include "../BF2/Core/ClassManager.h"
#include "../BF2/Core/EventManager.h"
#include "../BF2/Core/Ids.h"
#include "../BF2/Core/SettingsRepostitory.h"
#include "../BF2/IO/SettingsManager.h"
#include "../BF2/Core/Modules.h"
#include "../BF2/IO/Console/Console.h"
#include "../BF2/IO/File/FileManager.h"
#include "../BF2/IO/File/UnixFileSystem.h"
#include "../BF2/IO/Input/NullInputDeviceManager.h"
#include "../BF2/IO/Input/ControlMap.h"
#include "../BF2/IO/Input/ControlMapManager.h"
#include "../BF2/IO/Input/GameInput.h"
#include "../BF2/AI/AIInterface/BFKnowledge/AITemplateControlInfo.h"
#include "../BF2/Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../BF2/Scene/Object/ObjectManager.h"
#include "../BF2/Scene/Object/PlayerManager.h"
#include "../BF2/Game/Objects/IPlayer.h"
#include "../BF2/Game/Objects/Base/SimpleObjectTemplate.h"
#include "../BF2/Game/Objects/PlayerControlObjectTemplate.h"
#include "../BF2/Game/Objects/ToggleCameraCompTemplate.h"
#include "../BF2/Game/Objects/TemplateLeaves.h"
#include "../BF2/Game/Objects/VehicleHudCompTemplate.h"
#include "../BF2/Game/Objects/WeaponHudCompTemplate.h"
#include "../BF2/Game/Objects/StrategicObjectCompTemplate.h"
#include "../BF2/Game/Objects/GrapplingHookRopeTemplate.h"
#include "../BF2/Game/Objects/DestroyableObjectTemplate.h"
#include "../BF2/Game/Objects/Game/PlayerControlObject.h"
#include "../BF2/Game/Objects/Game/GroundContactSound.h"
#include "../BF2/Game/Objects/Game/KitPart.h"
#include "../BF2/Game/Objects/Game/ObjectSpawner.h"
#include "../BF2/Game/Objects/ObjectSpawnerTemplate.h"
#include "../BF2/Game/Objects/ObjectLayoutAccess.h"
#include "../BF2/Game/GameLogic/SquadManager/SquadManager.h"
#include "../BF2/Game/GameLogic/SpawnSystem/SpawnManager.h"
#include "../BF2/Game/Main/Game.h"
#include "../BF2/Game/Main/BF2ClientSeams.h"
#include "../BF2/Game/Main/BF2Engine.h"
#include "../BF2/Game/AudioSettings.h"
#include "../BF2/Game/VideoSettings.h"
#include "../BF2/Game/GeneralSettings.h"
#include "../BF2/Game/HapticSettings.h"
#include "../BF2/Game/GameServerSettings.h"
#include "../BF2/Game/LocalProfileManager.h"
#include "../BF2/Game/GlobalSettings.h"
#include "../BF2/Menu/ISwiffHost.h"
#include "../BF2/Game/Utility/Vars.h"
#include "../BF2/Physics/PhysicsUtil.h"
#include "../BF2/Physics/BasicPhysicsSystem.h"
#include "../BF2/Physics/PointPhysicsNode.h"
#include "../BF2/Physics/PhysicsNodeManager.h"
#include "../BF2/Physics/CollisionManager.h"
#include "../BF2/Physics/HeightmapCluster.h"
#include "../BF2/Physics/Heightmap.h"
#include "../BF2/Sound/NullSound.h"
#include "../BF2/Game/Objects/Fx/ParticleSystemTemplates.h"
#include "../BF2/Game/Objects/Fx/ParticleTemplate.h"
#include "../BF2/Game/Objects/Base/BundleTemplate.h"
#include "../BF2/Game/Objects/EngineTemplate.h"
#include "../BF2/Game/GameLogic/CombatAreaManager.h"
#include "../BF2/Game/Objects/Object.h"
#include "../BF2/Game/Objects/Game/PlayerControlObjectUtils.h"
#include "../BF2/Game/Objects/RotationalBundleTemplate.h"
#include "../BF2/Game/Objects/Game/SoldierTemplate.h"
#include "../BF2/Game/Objects/Projectiles/ProjectileCompTemplates.h"
#include "../BF2/Game/Objects/Weapons/RecoilComponents/SoldierBasedRecoilComp.h"
#include "../BF2/Game/Objects/Weapons/AnimationComponents/DefaultAnimationComp.h"
#include "../BF2/Game/Objects/Weapons/TargetComponents/SimpleTargetComp.h"
#include "../BF2/Game/Objects/ForceObjectTemplate.h"
#include "../BF2/Game/Objects/CameraTemplate.h"
#include "../BF2/Game/Objects/RotationalBundleLeaves.h"
#include "../BF2/Game/Objects/Fx/EffectBundle.h"
#include "../BF2/Game/Objects/Fx/EffectBundleTemplate.h"
#include "../BF2/Game/Objects/Fx/AirDraftEffectBundleTemplate.h"
#include "../BF2/Game/Objects/Fx/WheelEffectBundleTemplate.h"
#include "../BF2/Game/Objects/TemplateLeaves.h"
#include "../BF2/Game/Objects/Game/AreaObject.h"
#include "../BF2/Game/Objects/Visual/LightSource.h"
#include "../BF2/Game/Objects/Visual/LightSourceTemplate.h"
#include "../BF2/Platform/X87Compat.h"
#include "../BF2/Geom/ParticleSystem/ParticleSystemManager.h"
#include <template_save_descriptors.h>
#include <cstdio>
#include <cfenv>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <cfloat>
#include <cmath>
#include <limits>
#include <type_traits>
#include <initializer_list>
#include <sys/stat.h>
#include <console_game_probe.h>
#include "../BF2/Game/IGameLogic.h"
#include <console_game_logic_probe.h>
#include <console_effect_probe.h>
#include <console_player_probe.h>
#include <console_settings_probes.h>
#include "console_tool_bindings_runtime.h"
#include "console_bf_bindings_runtime.h"
#include "../BF2/Core/Module.h"
#include "../BF2/Core/System.h"
#include "../BF2/GeomMisc/IDebugTextDrawer.h"
#include "../BF2/Game/MatchMaking/Server/MatchMakingServer.h"
#include <cstdint>
#include <cstring>

namespace dice { namespace hfe { extern ClassManager* classManager;
extern IBase* squadManager;
extern IBase* spawnManager;
namespace io { extern IBase* inputDeviceManager; }
namespace io { extern IBase* controlMapManager; }
namespace io { extern IBase* networkableInfoManager; }
namespace world { extern IBase* heightmapCluster; }
namespace world { extern PhysicsNodeManager* physicsNodeManager; }
namespace world {
ConsoleObjectList& objTemplFxConsoleObjects();
}
} }
using namespace dice::hfe;
using namespace dice::hfe::world;
#include "retail_record_checks.h"

static int checks, failures;
static_assert(std::is_same<decltype(&VehicleHudCompTemplate::getVehicleIconPos),
                          Vec2 (VehicleHudCompTemplate::*)()>::value,
              "ELF and PE vehicle icon positions return an owned Vec2");
static void check(bool value, const char* text)
{ ++checks; if (!value) { ++failures; std::fprintf(stderr, "FAIL %s\n", text); } }
static ConsoleObject* row(const char* object, const char* method)
{
    auto* result = mainConsoleObjects->getConsoleObject(object, method);
    check(result != 0, method);
    if (!result) std::abort();
    return result;
}
static ConsoleObject* declared(const char* tag, const char* name)
{
    for (auto* binding : consoleBindingList(tag))
        if (std::string(binding->getFunctionName()) == name) return binding;
    check(false, name); std::abort();
}
static std::string call(const char* object, const char* method, std::initializer_list<std::string> values = {})
{
    std::string args[10]; unsigned int i = 0;
    for (const auto& value : values) args[i++] = value;
    return row(object, method)->execute(args, static_cast<int>(i));
}
struct Simple : SimpleObjectTemplate { unsigned int grip() const { return m_grip; } };
// [TEMP] Inspect stored camera angles independently of the console's degree formatting.
struct CameraAngles : CameraTemplate
{
    float& sway(unsigned index)
    {
        float* values[] = {&m_cameraSwayDofMin, &m_cameraSwayDofMax,
                           &m_cameraSwayRightMin, &m_cameraSwayRightMax};
        return *values[index];
    }
};
// [TEMP] Injects a floating-point edge case into the already-converted argument slot.
// A pointer-to-member accesses the real base object without a downcast or layout assumption.
struct ConsoleConvertedArguments : ConsoleObjectBaseImpl
{
    static void setString(ConsoleObjectBaseImpl& binding, unsigned oneBasedIndex, const std::string& value)
    {
        const auto arguments = &ConsoleConvertedArguments::m_args;
        *((binding.*arguments)[oneBasedIndex - 1]) = value;
    }
    static void setFloat(ConsoleObjectBaseImpl& binding, float value)
    {
        const auto arguments = &ConsoleConvertedArguments::m_args;
        *reinterpret_cast<float*>((binding.*arguments)[0]) = value;
    }
    static void setDistributionSeed(ConsoleObjectBaseImpl& binding, unsigned value)
    {
        const auto arguments = &ConsoleConvertedArguments::m_args;
        reinterpret_cast<RandomDistribution*>((binding.*arguments)[0])->random.m_seed = value;
    }
    static void setVec(ConsoleObjectBaseImpl& binding, unsigned index, const Vec3& value)
    {
        const auto arguments = &ConsoleConvertedArguments::m_args;
        *reinterpret_cast<Vec3*>((binding.*arguments)[index]) = value;
    }
};

// [TEMP] Generated-executor scaffolding: targets overwrite the raw slots before reading inputs.
namespace argumentSnapshots {
ConsoleObjectBaseImpl* binding;
std::string observed;
int selectedSize;
bool append(const std::string& name, const std::string& mode, int size)
{
    ConsoleConvertedArguments::setString(*binding, 1, "overwritten name");
    ConsoleConvertedArguments::setString(*binding, 2, "overwritten mode");
    observed = name + "/" + mode;
    selectedSize = size;
    return true;
}
bool insert(int, const std::string& name, const std::string& mode, int size)
{
    ConsoleConvertedArguments::setString(*binding, 2, "overwritten name");
    ConsoleConvertedArguments::setString(*binding, 3, "overwritten mode");
    observed = name + "/" + mode;
    selectedSize = size;
    return true;
}
std::string setStatus(const std::string& value)
{
    ConsoleConvertedArguments::setString(*binding, 1, "overwritten status");
    observed = value;
    return std::string();
}
int voice(const std::string& first, const std::string& second, const std::string& third,
          const std::string& local, int flags)
{
    for (unsigned index = 1; index <= 3; ++index)
        ConsoleConvertedArguments::setString(*binding, index, "overwritten voice");
    observed = first + "/" + second + "/" + third + "/" + local;
    selectedSize = flags;
    return 7;
}
BF2_CONSOLE_OBJECT("ArgumentSnapshotFixture", 1, 0)
BF2_CONSOLE_METHOD_2_3_RET_ACTIVE(append, append, bool, true, std::string, std::string, int, 0, "test.argumentSnapshots")
BF2_CONSOLE_METHOD_3_4_RET_ACTIVE(insert, insert, bool, true, int, std::string, std::string, int, 0, "test.argumentSnapshots")
BF2_CONSOLE_GETSET_1(status, std::string, true, observed, setStatus, "test.argumentSnapshots")
BF2_CONSOLE_METHOD_3_5_RET_ACTIVE(voice, voice, int, true, std::string, std::string, std::string,
                               std::string, int, std::string(), 0, "test.argumentSnapshots")
void run()
{
    for (int sizeCount : {0, 1})
    {
        binding = static_cast<ConsoleObjectBaseImpl*>(declared("test.argumentSnapshots", "append"));
        std::string appendArgs[] = {"selected map", "selected mode", "32"};
        check(binding->execute(appendArgs, 2 + sizeCount) == "1" && binding->hasReturnValue()
              && observed == "selected map/selected mode" && selectedSize == (sizeCount ? 32 : 0),
              "optional append executor owns both strings and supplies its default");
        binding = static_cast<ConsoleObjectBaseImpl*>(declared("test.argumentSnapshots", "insert"));
        std::string insertArgs[] = {"1", "selected map", "selected mode", "64"};
        check(binding->execute(insertArgs, 3 + sizeCount) == "1" && binding->hasReturnValue()
              && observed == "selected map/selected mode" && selectedSize == (sizeCount ? 64 : 0),
              "optional insert executor owns both strings and supplies its default");
    }
    binding = static_cast<ConsoleObjectBaseImpl*>(declared("test.argumentSnapshots", "status"));
    std::string status = "selected status";
    check(binding->execute(&status, 1).empty() && binding->hasReturnValue() && observed == "selected status",
          "status-returning executor owns its SET argument");
    check(binding->execute(nullptr, 0) == "selected status", "status-returning executor GET reads live state");
    binding = static_cast<ConsoleObjectBaseImpl*>(declared("test.argumentSnapshots", "voice"));
    for (int count : {3, 4, 5})
    {
        std::string args[] = {"first voice", "second voice", "third voice", "local voice", "9"};
        check(binding->execute(args, count) == "7" && binding->hasReturnValue()
              && observed == std::string("first voice/second voice/third voice/") + (count > 3 ? "local voice" : "")
              && selectedSize == (count == 5 ? 9 : 0), "voice executor owns strings and supplies both defaults");
    }
}
}

// [TEMP] The receiver changes caller-owned strings before inspecting its references.
// PE 414913/414B4E/414D6D/424B05 protect those references with executor-local copies.
struct SettingsArgumentObserver
{
    ConsoleObjectBaseImpl* binding = nullptr;
    std::string first, second;
    int number = 0, last = 0;
    void observe(const std::string& value)
    {
        ConsoleConvertedArguments::setString(*binding, 1, "replaced setting");
        first = value;
    }
    void observePair(const std::string& address, int port, const std::string& name, int count)
    {
        ConsoleConvertedArguments::setString(*binding, 1, "replaced address");
        ConsoleConvertedArguments::setString(*binding, 3, "replaced name");
        first = address; second = name; number = port; last = count;
    }
};
struct ConsoleGeneralSettings : ConsoleGeneralSettingsProbe, SettingsArgumentObserver
{
    void addFavouriteServer(const std::string& address, int port, const std::string& name) override
    { observePair(address, port, name, 0); }
    void addServerHistory(const std::string& address, int port, const std::string& name, int count) override
    { observePair(address, port, name, count); }
    void setPlayedVOHelp(const std::string& value) override { observe(value); }
    void setSortKey(std::string value) override { observe(value); }
    void setServerFilter(std::string value) override { observe(value); }
    void setBFTVSaveDirectory(std::string value) override { observe(value); }
};
struct ConsoleHapticSettings : ConsoleHapticSettingsProbe, SettingsArgumentObserver
{
    void addWeaponClassMap(const std::string& value, int id) override
    { observe(value); number = id; }
};
struct ConsoleAudioSettings : ConsoleAudioSettingsProbe, SettingsArgumentObserver
{
    void setProvider(std::string value) override { observe(value); }
    void setSoundQuality(std::string value) override { observe(value); }
};
struct ConsoleVideoSettings : ConsoleVideoSettingsProbe, SettingsArgumentObserver
{
    void setResolution(std::string value) override { observe(value); }
    void setAntialiasing(std::string value) override { observe(value); }
};
struct ConsoleGameServerSettings : ConsoleGameServerSettingsProbe, SettingsArgumentObserver
{
#define OBSERVE_SETTING(method) void method(std::string value) override { observe(value); }
    OBSERVE_SETTING(setServerName)
    OBSERVE_SETTING(setPassword)
    OBSERVE_SETTING(setGameMode)
    OBSERVE_SETTING(setVoipServerRemoteIP)
    OBSERVE_SETTING(setVoipSharedPassword)
    OBSERVE_SETTING(setInterfaceIP)
    OBSERVE_SETTING(setDemoIndexURL)
    OBSERVE_SETTING(setDemoDownloadURL)
    OBSERVE_SETTING(setDemoHook)
    OBSERVE_SETTING(setAdminScript)
    OBSERVE_SETTING(setSponsorText)
    OBSERVE_SETTING(setSponsorLogoURL)
    OBSERVE_SETTING(setField1D8)
#undef OBSERVE_SETTING
};
struct ConsoleLocalProfiles : ConsoleLocalProfileManagerProbe, SettingsArgumentObserver
{
    bool encoded = false;
    std::vector<std::string> bookmark;
    void setName(const std::string& value) override { observe(value); }
    void setNick(const std::string& value) override { observe(value); }
    void setGamespyNick(const std::string& value) override { observe(value); }
    void setEmail(const std::string& value) override { observe(value); }
    void setPassword(const std::string& value, bool isEncoded) override
    { observe(value); encoded = isEncoded; }
    void addDemoBookmark(const std::string& a, const std::string& b,
                         const std::string& c, const std::string& d) override
    {
        for (unsigned i = 1; i != 5; ++i)
            ConsoleConvertedArguments::setString(*binding, i, "replaced bookmark");
        bookmark = {a, b, c, d};
    }
};
struct ConsoleImageHost : ui::ConsoleSwiffHostProbe, SettingsArgumentObserver
{
    bool preloadTexture(const std::string& name) override { observe(name); return false; }
};
namespace dice { namespace hfe {
struct BF2EngineFixture
{
    static bool queuedMovie(const BF2Engine& engine, const std::string& name, int flag)
    { return engine.movies.size() == 1 && engine.movies.front().name == name
                 && engine.movies.front().flag == flag; }
};
} }

static void settingsArgumentSnapshots()
{
    auto* general = new ConsoleGeneralSettings;
    auto* haptic = new ConsoleHapticSettings;
    auto* audio = new ConsoleAudioSettings;
    auto* video = new ConsoleVideoSettings;
    auto* server = new ConsoleGameServerSettings;
    g_generalSettings = general; g_hapticSettings = haptic;
    g_audioSettings = audio; g_videoSettings = video; g_gameServerSettings = server;
    auto single = [](SettingsArgumentObserver* owner, const char* object, const char* method)
    {
        owner->binding = static_cast<ConsoleObjectBaseImpl*>(row(object, method));
        std::string input("setting value");
        check(owner->binding->execute(&input, 1).empty() && owner->first == "setting value",
              "settings string survives receiver mutation of console storage");
    };
    for (const char* method : {"setPlayedVOHelp", "setSortKey", "setServerFilter", "setBFTVSaveDirectory"})
        single(general, "GeneralSettings", method);
    for (const char* method : {"provider", "soundQuality"}) single(audio, "AudioSettings", method);
    for (const char* method : {"setResolution", "setAntialiasing"}) single(video, "VideoSettings", method);
    for (const char* method : {"setServerName", "setPassword", "setGameMode", "setVoipServerRemoteIP",
            "setVoipSharedPassword", "setInterfaceIP", "setDemoIndexURL", "setDemoDownloadURL",
            "setDemoHook", "setAdminScript", "setSponsorText", "setSponsorLogoURL", "setCommunityLogoURL"})
        single(server, "GameServerSettings", method);
    for (const char* method : {"addFavouriteServer", "addServerHistory"})
    {
        general->binding = static_cast<ConsoleObjectBaseImpl*>(row("GeneralSettings", method));
        std::string input[] = {"original address", "-7", "original name", "-1"};
        const int arity = std::string(method) == "addServerHistory" ? 4 : 3;
        check(general->binding->execute(input, arity).empty() && general->first == "original address"
                  && general->second == "original name" && general->number == -7
                  && (arity == 3 || general->last == -1),
              "server-list settings own both names and preserve signed numeric arguments");
    }
    haptic->binding = static_cast<ConsoleObjectBaseImpl*>(row("HapticSettings", "addWeaponClassMap"));
    std::string input[] = {"original weapon class", "-9"};
    check(haptic->binding->execute(input, 2).empty() && haptic->first == "original weapon class"
              && haptic->number == -9, "haptic mapping owns its name across virtual dispatch");
    g_generalSettings = nullptr; g_hapticSettings = nullptr;
    g_audioSettings = nullptr; g_videoSettings = nullptr; g_gameServerSettings = nullptr;

    auto* profiles = new ConsoleLocalProfiles;
    g_localProfileManager = profiles;
    for (const char* method : {"setName", "setNick", "setGamespyNick", "setEmail", "setPassword"})
        single(profiles, "LocalProfile", method);
    check(profiles->encoded, "profile password input retains the encoded-text flag");
    profiles->binding = static_cast<ConsoleObjectBaseImpl*>(row("LocalProfile", "addDemoBookmark"));
    std::string bookmark[] = {"a", "b", "c", "d"};
    check(profiles->binding->execute(bookmark, 4).empty()
              && profiles->bookmark == std::vector<std::string>({"a", "b", "c", "d"}),
          "bookmark dispatch owns all four original strings");
    g_localProfileManager = nullptr;
    auto* globals = new GlobalSettings;
    g_globalSettings = globals;
    for (const char* method : {"setDefaultUser", "setNamePrefix"})
    {
        auto* binding = row("GlobalSettings", method);
        std::string input("sample");
        check(binding->execute(&input, 1).empty(), "global setting command discards its result");
        check((std::string(method) == "setDefaultUser" ? globals->getDefaultUser() : globals->getNamePrefix())
                  == "sample", "global setting forwards the captured string value");
    }
    g_globalSettings = nullptr;
    auto* host = new ConsoleImageHost;
    g_swiffHost = host;
    single(host, "SwiffHost", "loadImage");
    check(!host->binding->hasReturnValue(), "image preload discards the receiver's false result");
    g_swiffHost = nullptr;

    // Constructor and queue only: no init, main loop, playback, window or audio device.
    // The instance lock stays in this fixture's isolated working directory until exit.
    auto* savedClasses = classManager;
    auto* savedEngine = bf2Engine;
    auto* engine = new BF2Engine(nullptr);
    classManager = savedClasses;
    settings->boolSet("skipMovies", false);
    mainConsoleObjects->registerConsoleObjects(consoleBindingList("hfe.game"));
    auto* lock = row("Game", "lockFps");
    std::string fps("73");
    check(lock->getAccess() == 1 && lock->execute(&fps, 1).empty() && !lock->hasReturnValue(),
          "frame limiter write uses access one and publishes no result");
    check(engine->getLockFPS() == 73 && lock->execute(nullptr, 0) == "73" && lock->hasReturnValue(),
          "frame limiter read publishes the engine integer");
    auto* movie = row("bf2Engine", "playMovie");
    std::string movieArguments[] = {"queued movie", "-3"};
    check(movie->execute(movieArguments, 2).empty()
              && BF2EngineFixture::queuedMovie(*engine, "queued movie", -3),
          "movie command captures the name and signed flag without starting playback");
    mainConsoleObjects->unregisterConsoleObjects(consoleBindingList("hfe.game"));
    bf2Engine = savedEngine;
}
// The fixtures expose only the fields needed to observe these nonvirtual setters.
static void templateSetterChecks()
{
#if !DEDICATED
    // [TEMP] Access only the base's argument slots; execute the real generated
    // virtual hook with a typed argument, bypassing text's inability to retain sNaNs.
    struct Arguments : ConsoleObjectBaseImpl {
        using ConsoleObjectBaseImpl::m_args;
        using ConsoleObjectBaseImpl::m_argCount;
    };
    const auto argumentSlots = &Arguments::m_args;
    const auto argumentCount = &Arguments::m_argCount;
    const auto executeVector = [&](const char* name, ObjectTemplate* object, const Vec3& input) {
        IObjectTemplate* const previous = objectTemplateManager->getActiveObjectTemplate();
        objectTemplateManager->setActiveObjectTemplate(object);
        auto* binding = static_cast<ConsoleObjectBaseImpl*>(row("ObjectTemplate", name));
        auto& slots = binding->*argumentSlots;
        std::string* const saved = slots[0];
        const int savedCount = binding->*argumentCount;
        slots[0] = reinterpret_cast<std::string*>(const_cast<Vec3*>(&input));
        binding->*argumentCount = 1;
        binding->executeObjectMethod();
        slots[0] = saved;
        binding->*argumentCount = savedCount;
        objectTemplateManager->setActiveObjectTemplate(previous);
    };
    struct Fields : SimpleObjectTemplate
    {
        Vec3* vectors[6] = {&m_dragOffset, &m_dragModifier, &m_centerOfMassOffset,
            &m_centerOfCollisionOffset, &m_inertiaModifier, &m_portalPassingPosition};
        const Vec2& scale() const { return m_animatedUVRotationScale; }
    };
    auto bits = [](const float& value) { std::uint32_t result; std::memcpy(&result, &value, 4); return result; };
    const std::uint32_t raw[] = {0x7f812345, 0xff812345, 0x80000000};
    Vec3 input; std::memcpy(&input, raw, sizeof(input));
    // BF2.exe 50FE49/5119DE copy by-value argument words without x87 loads.
    auto* thrown = new ThrownFireCompTemplate;
    FireCompTemplate* fire = thrown;
    fire->setProjectileStartPosition(input);
    thrown->setProjectileStartRotation(input);
    check(std::memcmp(&fire->getProjectileStartPosition(), raw, sizeof(input)) == 0,
          "PE50FE49 copies all three argument words");
    check(std::memcmp(&thrown->getProjectileStartRotation(), raw, sizeof(input)) == 0,
          "PE5119DE copies the leaf's rotation words");
    // Their callers 50FE06..50FE27 / 51199B..5119BC quiet x/y, retain z bits.
    const Vec3 valueCopy = copyConsoleValueVector(input);
    check(bits(valueCopy.x) == 0x7fc12345 && bits(valueCopy.y) == 0xffc12345 &&
          bits(valueCopy.z) == 0x80000000, "PE50FE06 and PE51199B argument materialization");
    auto* windows = new DestroyableWindowsBundleTemplate;
    const std::uint32_t rawValue[] = {0x7f812345, 0xff812345, 0x7f854321};
    const std::uint32_t expectedValue[] = {0x7fc12345, 0xffc12345, 0x7f854321};
    Vec3 argument; std::memcpy(&argument, rawValue, sizeof(argument));
    executeVector("windowSizeVector", windows, argument);
    check(std::memcmp(&windows->windowSizeVector, expectedValue, sizeof(argument)) == 0,
          "PE52353B executor quiets x/y and copies z bits");
    auto* fireOwner = new SimpleObjectTemplate;
    fireOwner->setComponent(thrown->getInterfaceID(), static_cast<IObjectTemplateComponent*>(thrown));
    executeVector("fire.projectileStartPosition", fireOwner, argument);
    check(std::memcmp(&fire->getProjectileStartPosition(), expectedValue, sizeof(argument)) == 0,
          "PE50FE06 executor copy reaches FireComp setter");
    executeVector("fire.projectileStartRotation", fireOwner, argument);
    check(std::memcmp(&thrown->getProjectileStartRotation(), expectedValue, sizeof(argument)) == 0,
          "PE51199B executor copy reaches ThrownFire setter");
    std::memcpy(&windows->windowSizeVector, raw, sizeof(input));
    const Vec3 windowValue = windows->getWindowSizeVector();
    check(bits(windowValue.x) == 0x7fc12345 && bits(windowValue.y) == 0xffc12345 &&
          bits(windowValue.z) == 0x80000000 &&
          std::memcmp(&windows->windowSizeVector, raw, sizeof(input)) == 0,
          "PE523596 loads all three components without changing the template");
    struct CPFields : ControlPointTemplate { const Vec2& offset() const { return minimapNameOffset; } };
    auto* controlPoint = new CPFields;
    Vec2 offset; std::memcpy(&offset, raw, sizeof(offset));
    controlPoint->setMinimapNameOffsetValue(offset);
    check(bits(controlPoint->offset().x) == raw[0] &&
          bits(controlPoint->offset().y) == 0xffc12345, "PE50CC31 integer x and x87 y");
    auto* detonation = new DefaultDetonationCompTemplate;
    detonation->setEffectRotation(input);
    check(bits(detonation->getEffectRotation(0)) == raw[0] &&
          bits(detonation->getEffectRotation(1)) == 0xffc12345 &&
          bits(detonation->getEffectRotation(2)) == raw[2], "PE51F68B reference component stores");
    const Vec3 detonationValue = detonation->getEffectRotation();
    check(bits(detonationValue.x) == 0x7fc12345 && bits(detonationValue.y) == 0xffc12345 &&
          bits(detonationValue.z) == raw[2], "PE51F6AF hidden-result component loads");
    auto vectorResult = [&](const Vec3& value, const char* address) {
        check(bits(value.x) == 0x7f812345, address);
        check(bits(value.y) == 0xffc12345, address);
        check(bits(value.z) == 0x80000000, address);
    };
    auto* simple = new Fields;
    using SimpleSetter = void (SimpleObjectTemplate::*)(const Vec3&);
    const SimpleSetter simpleSetters[] = {&SimpleObjectTemplate::setDragOffset,
        &SimpleObjectTemplate::setDragModifier, &SimpleObjectTemplate::setCenterOfMassOffset,
        &SimpleObjectTemplate::setCenterOfCollisionOffset, &SimpleObjectTemplate::setInertiaModifier,
        &SimpleObjectTemplate::setPortalPassingPosition};
    const char* simpleAddresses[] = {"PE5525EB", "PE55277D", "PE552A35", "PE552BD0", "PE552D6B", "PE55492F"};
    // Each cited body loads z/y through x87, copies x as bits, then stores y/x/z.
    for (unsigned i = 0; i < 6; ++i) {
        (simple->*simpleSetters[i])(input);
        vectorResult(*simple->vectors[i], simpleAddresses[i]);
        std::memcpy(simple->vectors[i], raw, sizeof(input));
        (simple->*simpleSetters[i])(*simple->vectors[i]);
        vectorResult(*simple->vectors[i], simpleAddresses[i]);
    }
    Vec2 pair; std::memcpy(&pair, raw, sizeof(pair));
    simple->setAnimatedUVRotationScale(pair);
    // PE553F95 copies x as bits and loads/stores y through x87.
    check(bits(simple->scale().x) == 0x7f812345 && bits(simple->scale().y) == 0xffc12345, "PE553F95");

    auto* rotation = new RotationalBundleTemplate;
    using RotationSetter = void (RotationalBundleTemplate::*)(const Vec3&);
    const RotationSetter rotationSetters[] = {&RotationalBundleTemplate::setMinRotation,
        &RotationalBundleTemplate::setPivotPosition, &RotationalBundleTemplate::setMaxSpeed,
        &RotationalBundleTemplate::setMaxResetSpeed, &RotationalBundleTemplate::setDeAcceleration,
        &RotationalBundleTemplate::setContinousRotationSpeed};
    Vec3* rotationFields[] = {&rotation->m_minRotation, &rotation->m_pivotPosition, &rotation->m_maxSpeed,
        &rotation->m_maxResetSpeed, &rotation->m_deAcceleration, &rotation->m_continousRotationSpeed};
    const char* rotationAddresses[] = {"PE55595F", "PE555C74", "PE555E0F", "PE555FAA", "PE5562BF", "PE55645A"};
    // The six cited bodies use the same z/y/x load and y/x/z store order.
    for (unsigned i = 0; i < 6; ++i) {
        (rotation->*rotationSetters[i])(input);
        vectorResult(*rotationFields[i], rotationAddresses[i]);
        std::memcpy(rotationFields[i], raw, sizeof(input));
        (rotation->*rotationSetters[i])(*rotationFields[i]);
        vectorResult(*rotationFields[i], rotationAddresses[i]);
    }
    rotation->setRegulateYaw(pair); rotation->setRegulatePitch(pair); rotation->setRegulateRoll(pair);
    // PE5573B8/55752C/5576A0 load y through x87 before copying x as bits.
    check(bits(rotation->m_regulateYaw.x) == 0x7f812345 && bits(rotation->m_regulateYaw.y) == 0xffc12345, "PE5573B8");
    check(bits(rotation->m_regulatePitch.x) == 0x7f812345 && bits(rotation->m_regulatePitch.y) == 0xffc12345, "PE55752C");
    check(bits(rotation->m_regulateRoll.x) == 0x7f812345 && bits(rotation->m_regulateRoll.y) == 0xffc12345, "PE5576A0");

    auto* particle = new ParticleTemplate;
    using ParticleSetter = void (ParticleTemplate::*)(const Vec3&);
    const ParticleSetter particleSetters[] = {&ParticleTemplate::setDragOffset,
        &ParticleTemplate::setCenterOfMassOffset, &ParticleTemplate::setCenterOfCollisionOffset,
        &ParticleTemplate::setInertiaModifier, &ParticleTemplate::setSizeModifier};
    Vec3* particleFields[] = {&particle->m_dragOffset, &particle->m_centerOfMassOffset,
        &particle->m_centerOfCollisionOffset, &particle->m_inertiaModifier, &particle->m_sizeModifier};
    const char* particleAddresses[] = {"PE566046", "PE5662FE", "PE566499", "PE56669E", "PE5671D9"};
    // Each cited particle setter uses the same z/y/x loads and y/x/z stores.
    for (unsigned i = 0; i < 5; ++i) {
        (particle->*particleSetters[i])(input);
        vectorResult(*particleFields[i], particleAddresses[i]);
        std::memcpy(particleFields[i], raw, sizeof(input));
        (particle->*particleSetters[i])(*particleFields[i]);
        vectorResult(*particleFields[i], particleAddresses[i]);
    }
    struct ControlFields : PlayerControlObjectTemplate
    {
        Vec2* pairs[4] = {&m_regulateYaw, &m_regulatePitch, &m_regulateRoll, &m_regulateVerticalPos};
        Vec3& exit() { return m_altSoldierExitPosition; }
    };
    auto* control = new ControlFields;
    using ControlSetter = void (PlayerControlObjectTemplate::*)(const Vec2&);
    const ControlSetter controlSetters[] = {&PlayerControlObjectTemplate::setRegulateYaw,
        &PlayerControlObjectTemplate::setRegulatePitch, &PlayerControlObjectTemplate::setRegulateRoll,
        &PlayerControlObjectTemplate::setRegulateVerticalPos};
    const char* controlAddresses[] = {"PE52AE12", "PE52AF89", "PE52B100", "PE52B5E5"};
    // Each cited regulation setter loads x as bits and y through x87.
    for (unsigned i = 0; i < 4; ++i) {
        (control->*controlSetters[i])(pair);
        check(bits(control->pairs[i]->x) == 0x7f812345, controlAddresses[i]);
        check(bits(control->pairs[i]->y) == 0xffc12345, controlAddresses[i]);
    }
    std::memcpy(&control->exit(), raw, sizeof(input));
    const Vec3 exit = control->getAltSoldierExitPosition();
    // PE529771 loads all three components through x87 before copying the result.
    check(bits(exit.x) == 0x7fc12345 && bits(exit.y) == 0xffc12345
          && bits(exit.z) == 0x80000000, "PE529771");

    auto* camera = new CameraTemplate;
    executeVector("nosePos", camera, argument);
    check(std::memcmp(&camera->getNosePos(), expectedValue, sizeof(argument)) == 0,
          "PE5585ED executor quiets x/y and copies z bits");
    executeVector("chaseOffset", camera, argument);
    check(std::memcmp(&camera->getChaseOffset(), expectedValue, sizeof(argument)) == 0,
          "PE558AE5 executor quiets x/y and copies z bits");
    struct MaskFields : MaskObjectTemplate { const Vec3& offset() const { return m_maskOffset; } };
    auto* mask = new MaskFields;
    executeVector("maskOffset", mask, argument);
    check(std::memcmp(&mask->offset(), expectedValue, sizeof(argument)) == 0,
          "PE526888 executor quiets x/y and copies z bits");
    auto* wing = new WingTemplate;
    executeVector("positionOffset", wing, argument);
    check(std::memcmp(&wing->m_positionOffset, expectedValue, sizeof(argument)) == 0,
          "PE57DFD1 executor quiets x/y and copies z bits");
    camera->setNosePos(input); camera->setChaseOffset(input);
    // PE55862D/558B25 copy three stack dwords without x87 loads.
    check(std::memcmp(&camera->getNosePos(), raw, sizeof(input)) == 0, "PE55862D");
    check(std::memcmp(&camera->getChaseOffset(), raw, sizeof(input)) == 0, "PE558B25");
    const Vec3 output = camera->getChaseOffsetValue();
    // PE558B42 loads all three components through x87: both signaling NaNs quiet.
    check(bits(output.x) == 0x7fc12345 && bits(output.y) == 0xffc12345
          && bits(output.z) == 0x80000000, "PE558B42");
#endif
}

static void gameInputReaderChecks()
{
#if !DEDICATED
    io::GameInput input{};
    input.mappingFlags = 1ULL | (1ULL << 63);
    input.inputs[0] = 0.5f;
    // PE404580: FCOMP0.5 then TEST AH,41 rejects equality and unordered values.
    check(!input.getInputAsBool(static_cast<io::GameInputMap>(0)), "PE404580 equality");
    input.inputs[0] = 0.500000059604644775390625f;
    check(input.getInputAsBool(static_cast<io::GameInputMap>(0)), "PE404580 above threshold");
    const std::uint32_t nan = 0x7fc12345;
    std::memcpy(&input.inputs[0], &nan, sizeof(nan));
    std::feclearexcept(FE_ALL_EXCEPT);
    check(!input.getInputAsBool(static_cast<io::GameInputMap>(0)), "PE404580 unordered");
    check(std::fetestexcept(FE_INVALID) != 0, "PE4045B0 FCOMP signals invalid for quiet NaN");
    input.inputs[63] = 1.0f;
    check(input.getInputAsBool(static_cast<io::GameInputMap>(63)), "PE404580 high mask word");
    input.inputs[64] = input.inputs[73] = 1.0f;
    // PE83D6A0 clears both result words for CL>=64; these cannot alias bit0/9.
    check(!input.getInputAsBool(static_cast<io::GameInputMap>(64)), "PE404580/83D6A0 bit64");
    check(!input.getInputAsBool(static_cast<io::GameInputMap>(73)), "PE404580/83D6A0 bit73");
    check(!input.getInputAsBool(static_cast<io::GameInputMap>(74)), "PE404580 upper bound");
    check(!input.getInputAsBool(static_cast<io::GameInputMap>(-1)), "PE404580/83D6A0 CL255");
    input.mappingFlags = 0;
    check(!input.getInputAsBool(static_cast<io::GameInputMap>(63)), "PE404580 unmapped");
#endif
}

static void controlCoefficientChecks()
{
#if !DEDICATED
    auto* control = new dice::hfe::ai::AITemplateControlInfo;
    const std::uint32_t raw = 0xff812345;
    std::memcpy(&control->m_proportionalConstant, &raw, sizeof(raw));
    std::memcpy(&control->m_derivativeConstant, &raw, sizeof(raw));
    const float p = control->getProportionalConstant();
    const float d = control->getDerivativeConstant();
    std::uint32_t pBits, dBits;
    std::memcpy(&pBits, &p, sizeof(pBits)); std::memcpy(&dBits, &d, sizeof(dBits));
    // PE804364/80447B each FLD the coefficient: the returned NaN quiets, while
    // the original member is read only and keeps its signaling payload bits.
    check(pBits == 0xffc12345, "PE804364 signaling NaN");
    check(dBits == 0xffc12345, "PE80447B signaling NaN");
    check(std::memcmp(&control->m_proportionalConstant, &raw, sizeof(raw)) == 0, "PE804364 read only");
    check(std::memcmp(&control->m_derivativeConstant, &raw, sizeof(raw)) == 0, "PE80447B read only");
#endif
}
struct Sprite : SpriteParticleSystemTemplate
{ void attach(geom::IParticleSystemTemplate* value) { m_impl = value; } };
// [TEMP] Mutates converted inputs during virtual dispatch to distinguish owned snapshots
// from references into the console's reusable argument storage. No filesystem is accessed.
struct FileArguments : io::FileManager
{
    ConsoleObjectBaseImpl* binding = nullptr;
    std::string first, second;
    bool flag = false;
    void observe(const std::string& a)
    {
        ConsoleConvertedArguments::setString(*binding, 1, "replaced first");
        first = a;
    }
    void observe(const std::string& a, const std::string& b)
    {
        ConsoleConvertedArguments::setString(*binding, 1, "replaced first");
        ConsoleConvertedArguments::setString(*binding, 2, "replaced second");
        first = a; second = b;
    }
    void addPath(const std::string& a) override { observe(a); }
    bool fileExists(const std::string& a) override { observe(a); return true; }
    bool deleteFile(const std::string& a) override { observe(a); return false; }
    bool moveFile(const std::string& a, const std::string& b) override
    { observe(a, b); return true; }
    bool copyFile(const std::string& a, const std::string& b, bool value) override
    { observe(a, b); flag = value; return false; }
    io::IArchive* mountArchive(const std::string& a, const std::string& b, bool value) override
    { observe(a, b); flag = value; return nullptr; }
};

static void fileArgumentSnapshots()
{
    // ELF 0x8523810..0x8525710 and BF2.exe 0x697A38..0x698223 own string inputs.
    auto* saved = io::fileManager;
    auto* probe = new FileArguments;
    io::fileManager = probe;
    for (const char* name : {"addPath", "fileExists", "deleteFile", "moveFile", "copyFile", "mountArchive"})
    {
        probe->binding = static_cast<ConsoleObjectBaseImpl*>(row("FileManager", name));
        const bool two = std::string(name) == "moveFile" || std::string(name) == "copyFile"
                      || std::string(name) == "mountArchive";
        const std::string result = two ? call("FileManager", name, {"first", "second"})
                                       : call("FileManager", name, {"first"});
        check(probe->first == "first" && (!two || probe->second == "second"),
              "file command owns inputs across virtual dispatch");
        const std::string expected = std::string(name) == "fileExists" || std::string(name) == "moveFile"
                                   ? "1" : std::string(name) == "deleteFile" || std::string(name) == "copyFile"
                                   ? "0" : "";
        check(result == expected, "file command retains return publication");
        if (std::string(name) == "copyFile" || std::string(name) == "mountArchive")
            check(probe->flag, "file command supplies literal/default true");
    }
    call("FileManager", "mountArchive", {"archive", "mount", "0"});
    check(probe->first == "archive" && probe->second == "mount" && !probe->flag,
          "mount command snapshots inputs and forwards explicit false");
    io::fileManager = saved;
    delete probe;
}
struct SkyLight : LightSource
{
    explicit SkyLight(const LightSourceTemplate* value) : LightSource(value) {}
    using LightSource::m_lightDirty;
    using LightSource::m_absoluteDirectionDirty;
    mutable unsigned nameReads = 0;
    const std::string& getName() const override { ++nameReads; return Object::getName(); }
    int selections = 0;
    void setAsSkyLight() override { ++selections; }
};
static std::vector<int> arrowCalls;
struct Arrow : Bundle
{
    Arrow(const BundleTemplate* value, AreaObject* owner) : Bundle(value), area(owner) {}
    AreaObject* area;
    Vec3 position;
    void init() override { arrowCalls.push_back(1); area->setAbsolutePosition(Vec3{10, 11, 12}); }
    void setAbsolutePosition(const Vec3& value) override { arrowCalls.push_back(2); position = value; }
};
struct ArrowTemplate : BundleTemplate
{
    AreaObject* area = 0;
    mutable Arrow* arrow = 0;
    IObject* createObject() const override
    { arrowCalls.push_back(0); arrow = new Arrow(this, area); return arrow; }
};
struct Templates : ObjectTemplateManager
{
    using ObjectTemplateManager::getTemplate;
    IObjectTemplate* directionArrow = 0;
    ConsoleObjectBaseImpl* argumentBinding = nullptr;
    mutable std::string argument0, argument1;
    IObjectTemplate* argumentResult = nullptr;
    IObjectTemplate* createTemplate(const std::string& type, const std::string& name) override
    {
        if (!argumentBinding) return ObjectTemplateManager::createTemplate(type, name);
        ConsoleConvertedArguments::setString(*argumentBinding, 1, "replaced class");
        ConsoleConvertedArguments::setString(*argumentBinding, 2, "replaced name");
        argument0 = type; argument1 = name;
        return argumentResult;
    }
    void writeBinary(const std::string& name) const override
    {
        if (!argumentBinding) { ObjectTemplateManager::writeBinary(name); return; }
        ConsoleConvertedArguments::setString(*argumentBinding, 1, "replaced file");
        argument0 = name;
    }
    void readBinary(const std::string& name) override
    {
        if (!argumentBinding) { ObjectTemplateManager::readBinary(name); return; }
        ConsoleConvertedArguments::setString(*argumentBinding, 1, "replaced file");
        argument0 = name;
    }
    IObjectTemplate* getTemplate(const std::string& name) const override
    { return name == "DirectionArrow" ? directionArrow : ObjectTemplateManager::getTemplate(name); }
};
struct Grappling : GrapplingHookRopeTemplate
{
    float length() const { return m_maxRopeLength; }
    int links() const { return m_numberOfLinks; }
};
struct Pco : PlayerControlObjectTemplate
{
    using PlayerControlObjectTemplate::m_groundContactVolume;
    using PlayerControlObjectTemplate::m_damagedAmbientSoundLimit;
    std::function<void()> onQuery;
    void* queryImplementation(unsigned cid) override
    { if (onQuery) onQuery(); return PlayerControlObjectTemplate::queryImplementation(cid); }
};

// Scaffolding: allow receiver selection to overwrite the executor's persistent argument slots.
template<class Base> struct SelectingTemplate : Base
{
    std::function<void()> onQuery;
    void* queryImplementation(unsigned int cid) override
    { if (onQuery) onQuery(); return Base::queryImplementation(cid); }
};
struct Vehicle : PlayerControlObject
{
    explicit Vehicle(PlayerControlObjectTemplate* value) : PlayerControlObject(value) {}
    void initGroundContact()
    {
        // The copied member reads use this same template with fixture-visible fields.
        const Pco* const m_template = static_cast<const Pco*>(PlayerControlObject::m_template);
#include <console_ground_contact_init.h>
    }
    GroundContactSound* groundContact() const { return m_groundContactSound; }
    void attachTo(IObject* parent) { m_parent = parent; }
};
struct RetainedSound : NullSound
{
    int retains = 0;
    int addRef() override { return ++retains; }
    int release() override { return --retains; }
};
struct Spawner : ObjectSpawner
{
    explicit Spawner(ObjectSpawnerTemplate* value) : ObjectSpawner(value) {}
    int writes = 0, liveTeam = 0;
    void setTeam(int value) override { ++writes; liveTeam = value; }
};
template<class Template> struct Particle : Template
{ void attach(geom::IParticleSystemTemplate* value) { this->m_impl = value; } };
template<class Descriptor> struct LightDescriptor : Descriptor
{
    unsigned writes = 0, refreshes = 0;
    std::function<void()> onWrite;
    void setLightAffectionFactor(float value) override
    {
        Descriptor::setLightAffectionFactor(value);
        ++writes;
        if (onWrite) onWrite();
    }
    void refreshDerivedState() override
    {
        check(writes == refreshes + 1, "light affection setter precedes refresh");
        ++refreshes;
    }
};
static void propertyMetadata(const char* name, int category, const char* type)
{
    auto* binding = row("ObjectTemplate", name);
    check(binding->getAccess() == 2 && binding->getCategory() == category && binding->isDynamic()
          && binding->isSetGet() && !binding->hasRange() && binding->getMinNoArgs() == 0
          && binding->getMaxNoArgs() == 1 && std::string(binding->getReturnType()) == type,
          name);
}
template<class Template, class Descriptor> static void particleLight()
{
    auto* particle = new Particle<Template>;
    // Dedicated templates can lack descriptors: the shipped setter must accept that state.
    particle->setLightAffectionFactor(0.75f);
    auto* descriptor = new LightDescriptor<Descriptor>;
    particle->attach(descriptor); objectTemplateManager->setActiveObjectTemplate(particle);
    propertyMetadata("LightAffectionFactor", 19, "float");
    for (const char* value : {"0.25", "-1", "2"})
    {
        call("ObjectTemplate", "LightAffectionFactor", {value});
        check(std::stof(call("ObjectTemplate", "LightAffectionFactor")) == std::stof(value)
              && descriptor->valueLightAffectionFactor == std::stof(value), "light affection typed round trip");
    }
    check(descriptor->writes == 3 && descriptor->refreshes == 3, "one refresh per light affection write");
    descriptor->onWrite = [particle] { particle->attach(0); };
    call("ObjectTemplate", "LightAffectionFactor", {"0.5"});
    check(descriptor->writes == 4 && descriptor->refreshes == 3, "light affection rechecks descriptor after setter");
    particle->attach(descriptor);
    propertyMetadata("isStaticSystem", 21, "bool");
    call("ObjectTemplate", "isStaticSystem", {"1"});
    check(call("ObjectTemplate", "isStaticSystem") == "1", "all four particle classes accept static flag");
}

template<class Template> static void particleReadRefusal()
{
    auto* particle = new Template;
    objectTemplateManager->setActiveObjectTemplate(particle);
    // ELF 0x0820DF10/0x0820E000 initialize +0x3C to null. The leaf initializers
    // only replace it when ParticleSystemManager exists; no renderer is constructed here.
    check(!particle->hasParticleSystemDescriptor(), "particle template starts without a descriptor");
    for (const char* name : {"timeToLive", "randomTimeToLive", "emitSpeed", "QualityLevel",
                             "LodDistance", "preWarmTime", "gravity", "gasCloudType"})
    {
        check(call("ObjectTemplate", name) == "Method is not active!",
              "descriptor-less particle read uses the inactive console answer");
        std::string output;
        io::mainConsole->executeLine(std::string("ObjectTemplate.") + name, output,
                                    false, false, false, false, true);
        check(output == "Method is not active!", "particle read refusal reaches console dispatch");
    }
    check(call("ObjectTemplate", "timeToLive", {"3"}).empty(), "descriptor-less setter still accepts input");
    check(call("ObjectTemplate", "emitterType") == "Standard", "local emitter type remains readable");
}
struct Device : io::IAdvancedInputDevice
{
    io::InputDeviceAxes axis = io::IDAxis_None; bool inverted = false; unsigned int writes = 0;
    float scale = 0;
    void setInvertAxis(io::InputDeviceAxes a, bool b) override { axis = a; inverted = b; ++writes; }
    void addRef() override { std::abort(); }
    int getRef() override { std::abort(); }
    int release() override { std::abort(); }
    void* queryInterface(unsigned int) const override { std::abort(); }
    io::InputDeviceTypes getType() const override { std::abort(); }
    bool setCooperativeMode(io::InputDeviceMode) override { std::abort(); }
    io::InputDeviceMode getCooperativeMode() const override { std::abort(); }
    bool activate() override { std::abort(); }
    bool deActivate() override { std::abort(); }
    void update(float) override { std::abort(); }
    bool isActive() const override { std::abort(); }
    bool getNextInput(io::InputDeviceAxes&, io::InputDeviceButtons&, io::InputDeviceKeys&, bool&) override { std::abort(); }
    int getNumAxes() const override { std::abort(); }
    float readAxis(io::InputDeviceAxes, bool) const override { std::abort(); }
    bool getInvertAxis(io::InputDeviceAxes) const override { std::abort(); }
    void setAxisScale(io::InputDeviceAxes a, float value) override { axis = a; scale = value; }
    float getAxisScale(io::InputDeviceAxes) const override { std::abort(); }
    void setAxisAdd(io::InputDeviceAxes, float) override { std::abort(); }
    float getAxisAdd(io::InputDeviceAxes) const override { std::abort(); }
    int getNumButtons() const override { std::abort(); }
    bool buttonDown(io::InputDeviceButtons) const override { std::abort(); }
    bool buttonPressed(io::InputDeviceButtons) const override { std::abort(); }
    bool buttonReleased(io::InputDeviceButtons) const override { std::abort(); }
    float buttonPressedSampleLatency(io::InputDeviceButtons) const override { std::abort(); }
};
struct Devices : io::NullInputDeviceManager
{
    Device* device = 0;
    io::IInputDevice* getInputDevice(io::InputDeviceFlags flags) const override
    { check(flags == io::IDFGameController_0, "device flags forwarded"); return device; }
};

// [TEMP] Records console dispatch without grid membership, camera queries or mesh content.
struct ConsoleWorldObject : Bundle
{
    explicit ConsoleWorldObject(BundleTemplate* value) : Bundle(value) {}
    IObject* child = 0;
    std::vector<std::pair<unsigned, unsigned>> writes;
    std::function<void()> onWrite;
    const std::string& getName() const override { static const std::string name = "receiver"; return name; }
    IObject* getChild() const override { return child; }
    void updateFlags(unsigned set, unsigned clear) override
    { writes.emplace_back(set, clear); m_flags = (m_flags | set) & ~clear; if (onWrite) onWrite(); }
};
// [TEMP] Only the transform calls made by ObjectTemplateAdm::createObject are modeled.
struct CreatedObject : ConsoleWorldObject
{
    explicit CreatedObject(BundleTemplate* value) : ConsoleWorldObject(value), matrix(Mat4::getIdentity()) {}
    Vec3 position{};
    Mat4 matrix;
    void setAbsolutePosition(const Vec3& value) override { position = value; }
    const Mat4& getAbsoluteTransformation() const override { return matrix; }
    void setAbsoluteTransformation(const Mat4& value) override { matrix = value; }
    void init() override {}
};
struct CreatingTemplate : BundleTemplate
{
    ConsoleObjectBaseImpl* binding = nullptr;
    CreatedObject* result = nullptr;
    int arguments = 0;
    IObject* createObject() const override
    {
        if (arguments >= 2) ConsoleConvertedArguments::setVec(*binding, 1, Vec3{9, 9, 9});
        if (arguments >= 3) ConsoleConvertedArguments::setVec(*binding, 2, Vec3{40, 50, 60});
        return result;
    }
};
struct ConsoleWorldManager : ObjectManager
{
    IObject* named = 0;
    int terrainRefreshes = 0;
    void refreshTerrainSampling() override { ++terrainRefreshes; }
    mutable int activeQueries = 0;
    mutable std::function<void()> onActive;
    int gridCalls = 0, cells = 0;
    int gridRefreshes = 0;
    Vec2 minimum{}, maximum{}; Vec3 offset{};
    void initGrid(const Vec2& a, const Vec2& b, int c, const Vec3& d) override
    { ++gridCalls; minimum = a; maximum = b; cells = c; offset = d; }
    void updateObjectsInGrid() override { ++gridRefreshes; }
    IObject* getObjectFromNameHash(const std::string& name) override
    { return name == "receiver" ? named : 0; }
    IObject* getActiveObject() const override
    {
        ++activeQueries;
        if (onActive) { auto callback = onActive; onActive = {}; callback(); }
        return ObjectManager::getActiveObject();
    }
};
struct ConsolePlayers : PlayerManager
{
    std::list<IPlayer*> players;
    std::string saved;
    bool accepted = true;
    mutable int activeQueries = 0;
    const std::list<IPlayer*>& getPlayers() override { return players; }
    bool saveAllPlayers(const std::string& path) override { saved = path; return accepted; }
    IPlayer* getActivePlayer() const override { ++activeQueries; return PlayerManager::getActivePlayer(); }
};
struct ConsoleCollision : CollisionManager
{
    int last = 0, integer = 0; unsigned first = 0, second = 0;
    float scalar = 0; Vec3 vector{}; std::string name;
    void create(const std::string& value) override { last = 1; name = value; }
    void setActiveLod(int value) override { last = 2; integer = value; CollisionManager::setActiveLod(value); }
    void setGeometry(bool value) override { last = 3; integer = value; CollisionManager::setGeometry(value); }
    void setDrawDistance(float value) override { last = 4; scalar = value; CollisionManager::setDrawDistance(value); }
    void drawOnlyRoot(bool value) override { last = 5; integer = value; CollisionManager::drawOnlyRoot(value); }
    void drawMeshes(bool value) override { last = 6; integer = value; CollisionManager::drawMeshes(value); }
    void drawBoundingBoxes(bool value) override { last = 7; integer = value; CollisionManager::drawBoundingBoxes(value); }
    void drawPivots(bool value) override { last = 8; integer = value; CollisionManager::drawPivots(value); }
    void drawNormals(bool value) override { last = 9; integer = value; CollisionManager::drawNormals(value); }
    void drawTestedFaces(bool value) override { last = 10; integer = value; CollisionManager::drawTestedFaces(value); }
    void drawIntersectFaces(bool value) override { last = 11; integer = value; CollisionManager::drawIntersectFaces(value); }
    void drawSoldierMesh(bool value) override { last = 12; integer = value; CollisionManager::drawSoldierMesh(value); }
    void drawPrimitives(bool value) override { last = 13; integer = value; CollisionManager::drawPrimitives(value); }
    void drawForces(bool value) override { last = 14; integer = value; CollisionManager::drawForces(value); }
    void updateFlagsOfObjectInFocus(unsigned a, unsigned b) override { last = 15; first = a; second = b; }
    void setSleepinessOfObjectInFocus(int value) override { last = 16; integer = value; }
    void rotateObjectInFocusAroundAxis(unsigned axis, float degrees) override { last = 17; first = axis; scalar = degrees; }
    void rotateObjectInFocusAroundVector(const Vec3& axis, float degrees) override { last = 18; vector = axis; scalar = degrees; }
};
struct ConsoleWaterTile : Heightmap
{
    ConsoleWorldManager* objects = 0;
    ConsoleWorldObject* water = 0;
    int calls = 0, expectedRefreshes = 0;
    std::vector<IObject*>* collected = 0;
    void compileWaterMeshesIntoHeightmap(std::vector<IObject*>& result) override
    {
        check(objects->gridRefreshes == expectedRefreshes, "water bake refreshes grid before tile dispatch");
        check(water->writes.empty(), "water collision remains enabled until all tiles finish");
        ++calls; collected = &result; result.push_back(water);
    }
};
struct ConsoleWaterCluster : HeightmapCluster
{
    int side = 3;
    ConsoleWaterTile* tile = 0;
    mutable std::vector<std::pair<int, int>> sectors;
    ConsoleObjectBaseImpl* argumentBinding = nullptr;
    std::string authoredName;
    int sectorX = 0, sectorZ = 0;
    void addHeightmap(const std::string& name, int x, int z) override
    {
        ConsoleConvertedArguments::setString(*argumentBinding, 1, "replaced heightmap");
        authoredName = name; sectorX = x; sectorZ = z;
    }
    int getClusterSize() const override { return side; }
    IHeightmap* getHeightmapInSector(int x, int z) const override
    { sectors.emplace_back(x, z); return tile; }
};
static void consoleWorldPhysicsBindings()
{
    auto* oldObjects = objectManager;
    auto* oldPlayers = playerManager;
    auto* oldCollision = collisionManager;
    auto* oldPhysics = basicPhysicsSystem;
    auto* oldCluster = heightmapCluster;
    auto* objects = new ConsoleWorldManager; objectManager = objects;
    auto* players = new ConsolePlayers; playerManager = players;
    auto* collision = new ConsoleCollision; collisionManager = collision;
    auto* physics = new BasicPhysicsSystem; basicPhysicsSystem = physics;
    auto metadata = [](const char* object, const char* name, int kind, bool dynamic,
                       int min, int max, const char* result, bool range = false) {
        auto* binding = row(object, name);
        check(binding->getAccess() == 2 && binding->getCategory() == 0 && binding->getType() == kind
              && binding->isDynamic() == dynamic && binding->getMinNoArgs() == min
              && binding->getMaxNoArgs() == max && binding->hasRange() == range
              && std::string(binding->getReturnType()) == result, "world/physics binding metadata");
    };
    metadata("ObjectManager", "drawStats", 1, true, 0, 1, "int");
    call("ObjectManager", "drawStats", {"-3"});
    check(call("ObjectManager", "drawStats") == "-3" && objects->getDrawStats() == -3, "draw stats integer round trip");
    metadata("Object", "initGrid", 0, false, 4, 4, "void");
    check(std::string(row("Object", "initGrid")->getArgType(0)) == "Vec2"
          && std::string(row("Object", "initGrid")->getArgType(1)) == "Vec2"
          && std::string(row("Object", "initGrid")->getArgType(2)) == "int"
          && std::string(row("Object", "initGrid")->getArgType(3)) == "Vec3", "grid argument types");
    check(call("Object", "initGrid", {"-2/3", "4/5", "7", "1/2/3"}).empty()
          && objects->gridCalls == 1 && objects->minimum.x == -2 && objects->minimum.y == 3
          && objects->maximum.x == 4 && objects->maximum.y == 5 && objects->cells == 7
          && objects->offset.z == 3, "grid arguments dispatch to manager");

    auto* light = new LightSource(new LightSourceTemplate);
    objectManager->setActiveObject(light);
    for (const char* name : {"direction", "scale", "color"})
    {
        metadata("Object", name, 1, true, 0, 1, "Vec3");
        check(std::string(row("Object", name)->getArgType(0)) == "Vec3", "light vector argument type");
        const char* value = std::string(name) == "direction" ? "0/0/1" : "2/3/4";
        check(call("Object", name, {value}).empty() && call("Object", name) == value, "light vector round trip");
        auto* binding = static_cast<ConsoleObjectBaseImpl*>(row("Object", name));
        objects->onActive = [binding] { binding->setArgFromString(1, "1/0/0"); };
        std::string args[] = {value}; binding->execute(args, 1);
        check(call("Object", name) == value, "light vector is copied before receiver selection");
    }
    for (const char* name : {"attenuationRange1", "attenuationRange2", "HDRIntensity", "coneAngle1", "coneAngle2", "fov"})
    {
        metadata("Object", name, 1, true, 0, 1, "float");
        check(std::string(row("Object", name)->getArgType(0)) == "float", "light scalar argument type");
        check(call("Object", name, {"12.5"}).empty() && call("Object", name) == "12.5", "light scalar round trip");
        auto* binding = static_cast<ConsoleObjectBaseImpl*>(row("Object", name));
        objects->onActive = [binding] { binding->setArgFromString(1, "99"); };
        std::string args[] = {"12.5"}; binding->execute(args, 1);
        check(call("Object", name) == "12.5", "light scalar is copied before receiver selection");
    }
    auto* object = new ConsoleWorldObject(new BundleTemplate);
    auto* child = new ConsoleWorldObject(new BundleTemplate); object->child = child;
    objects->named = object; objects->setActiveObject(object);
    for (const char* name : {"direction", "scale", "color", "attenuationRange1", "attenuationRange2",
                             "HDRIntensity", "coneAngle1", "coneAngle2", "fov"})
        check(!mainConsoleObjects->getConsoleObject("Object", name), "light properties reject other object classes");
    metadata("Object", "absolutePositionSecondary", 1, true, 0, 1, "Vec3", true);
    auto* position = row("Object", "absolutePositionSecondary");
    check(position->getRangeAsString() == std::make_pair(std::string("-4096/-4096/-4096"), std::string("4096/4096/4096"))
          && position->getDeltaAsString() == "0.001/0.001/0.001", "secondary position informational range");
    auto bounds = position->getRange();
    check(static_cast<const Vec3*>(bounds.first)->y == -4096 && static_cast<const Vec3*>(bounds.second)->z == 4096,
          "secondary position range pointers hold vectors");
    call("Object", "absolutePositionSecondary", {"5000/-6000/7"});
    objects->onActive = [position] { static_cast<ConsoleObjectBaseImpl*>(position)->setArgFromString(1, "9/9/9"); };
    std::string secondary[] = {"5000/-6000/7"}; position->execute(secondary, 1);
    static_cast<ConsoleObjectBaseImpl*>(position)->checkObjectRange(true);
    check(call("Object", "absolutePositionSecondary") == "5000/-6000/7"
          && object->getAbsolutePositionSecondary().y == -6000, "secondary position does not clamp");
    metadata("Object", "rotationSecondary", 1, true, 0, 1, "Vec3");
    call("Object", "rotationSecondary", {"12/-23/34"});
    check(call("Object", "rotationSecondary") == "12/-23/34" && object->getRotationSecondary().z == 34,
          "secondary rotation round trip");
    const char* flagNames[] = {"isVisible", "hasUpdate", "hasCollision", "isInGrid", "isSaveable"};
    const unsigned masks[] = {2, 0x800, 0x100, 0x400, 0x20000};
    for (int i = 0; i < 5; ++i)
    {
        metadata("Object", flagNames[i], 1, true, 0, 1, "bool");
        auto* binding = row("Object", flagNames[i]);
        std::string args[] = {"1"}; objects->activeQueries = 0;
        binding->execute(args, 1);
        check(objects->activeQueries == 2, "object flag setter repeats active query");
        objects->activeQueries = 0; binding->execute(args, 0);
        check(objects->activeQueries == 2, "object flag getter repeats active query");
        for (const char* value : {"1", "0"})
        {
            call("Object", flagNames[i], {value});
            check(call("Object", flagNames[i]) == value, "object flag round trip");
            check(object->writes.back() == (value[0] == '1' ? std::make_pair(masks[i], 0u) : std::make_pair(0u, masks[i])),
                  "object property uses exact set/clear masks");
        }
    }
    const char* recursive[] = {"setIsInTweakModeRecursive", "setIsVisibleRecursive", "setIsSaveableRecursive",
                               "setIsDisabledRecursive"};
    const unsigned recursiveMasks[] = {0x10000, 2, 0x20000, 1};
    for (int i = 0; i < 4; ++i)
    {
        metadata("Object", recursive[i], 0, false, 1, 1, "void");
        for (const char* value : {"1", "0"})
        {
            check(call("Object", recursive[i], {value}).empty(), "recursive flags publish no result");
            const auto expected = value[0] == '1' ? std::make_pair(recursiveMasks[i], 0u) : std::make_pair(0u, recursiveMasks[i]);
            check(object->writes.back() == expected && child->writes.back() == expected, "recursive flags reach root and child");
        }
        auto* binding = row("Object", recursive[i]);
        auto* collision = row("Object", "hasCollision");
        objects->onActive = [objects, collision] {
            objects->onActive = [collision] { collision->isActive(); };
        };
        objects->activeQueries = 0;
        std::string clear[] = {"0"};
        binding->execute(clear, 1);
#if !DEDICATED || defined(_WIN32)
        const unsigned expectedMask = recursiveMasks[i];
#else
        const unsigned expectedMask = 0x100;
#endif
        check(objects->activeQueries == 3
              && object->writes.back() == std::make_pair(0u, expectedMask)
              && child->writes.back() == std::make_pair(0u, expectedMask),
              "recursive clear preserves the image's selector capture around the second query");
    }

    auto* cluster = new ConsoleWaterCluster;
    auto* tile = new ConsoleWaterTile;
    cluster->tile = tile; tile->objects = objects; tile->water = object;
    heightmapCluster = cluster;
    cluster->argumentBinding = static_cast<ConsoleObjectBaseImpl*>(row("HeightmapCluster", "addHeightmap"));
    call("HeightmapCluster", "addHeightmap", {"authored tile", "-2", "3"});
    check(cluster->authoredName == "authored tile" && cluster->sectorX == -2 && cluster->sectorZ == 3,
          "heightmap binding owns its name and preserves signed sector indices");
    metadata("HeightmapCluster", "compileWaterMeshesIntoHeightmap", 0, false, 0, 0, "void");
    for (int side : {3, 0, -3})
    {
        cluster->side = side; cluster->sectors.clear(); tile->calls = 0;
        tile->expectedRefreshes = objects->gridRefreshes + 1;
        object->writes.clear(); child->writes.clear();
        object_detail::LayoutAccess::flags(object) = 0x102;
        object->onWrite = [tile, child] { tile->collected->push_back(child); };
        check(call("HeightmapCluster", "compileWaterMeshesIntoHeightmap").empty(), "water bake has no console result");
        const int expected = side == 3 ? 9 : side == 0 ? 1 : 0;
        std::vector<std::pair<int, int>> sectors;
        if (side >= 0)
            for (int z = -(side / 2); z <= side / 2; ++z)
                for (int x = -(side / 2); x <= side / 2; ++x) sectors.emplace_back(x, z);
        check(tile->calls == expected && cluster->sectors == sectors, "water bake visits every sector in row order");
        check(object->writes == std::vector<std::pair<unsigned, unsigned>>(expected, {0, 0x100})
              && child->writes.empty(), "water bake clears collision using the collected count before callbacks");
        check(object->getFlags() == (expected ? 2u : 0x102u), "water bake preserves unrelated flags");
    }
    object->onWrite = {}; heightmapCluster = 0;
    check(!mainConsoleObjects->getConsoleObject("HeightmapCluster", "compileWaterMeshesIntoHeightmap"), "water bake requires cluster");

    auto* first = new ConsolePlayerProbe; first->name = "first";
    auto* second = new ConsolePlayerProbe; second->name = "second";
    metadata("Player", "list", 0, false, 0, 0, "std::string");
    check(call("Player", "list").empty(), "empty player list");
    players->players = {second, first};
    check(call("Player", "list") == "second\nfirst\n", "player list preserves registry order");
    metadata("Player", "saveAll", 0, false, 0, 1, "bool");
    check(call("Player", "saveAll") == "1" && players->saved == "level/players.con", "default player save path");
    players->accepted = false;
    check(call("Player", "saveAll", {"custom.con"}) == "0" && players->saved == "custom.con", "explicit player save path and failure result");
    players->setActivePlayer(first);
    for (const char* name : {"isAi", "isNetwork"})
    {
        metadata("Player", name, 1, true, 0, 1, "bool");
        auto* binding = row("Player", name);
        std::string args[] = {"1"}; players->activeQueries = 0;
        binding->execute(args, 1);
        check(players->activeQueries == 2, "player flag setter repeats active query");
        players->activeQueries = 0; binding->execute(args, 0);
        check(players->activeQueries == 2, "player flag getter repeats active query");
        for (const char* value : {"1", "0"})
        {
            call("Player", name, {value});
            const unsigned mask = std::string(name) == "isAi" ? 1 : 2;
            check(call("Player", name) == value && first->writes.back()
                  == (value[0] == '1' ? std::make_pair(mask, 0u) : std::make_pair(0u, mask)), "player flag exact mask round trip");
        }
    }
    metadata("Player", "name", 2, true, 0, 0, "std::string");
    check(call("Player", "name") == "first", "read-only active player name");
    metadata("Player", "vehicle", 1, true, 0, 1, "IObject_ptrproxy");
    call("Player", "vehicle", {"receiver"});
    check(first->vehicle == object && first->inputId == -1 && call("Player", "vehicle") == "receiver", "vehicle proxy and default input id");
    metadata("Player", "setVehicleWithInputId", 0, true, 2, 2, "bool");
    first->accepted = false;
    check(call("Player", "setVehicleWithInputId", {"receiver", "3"}) == "0" && first->inputId == 3,
          "vehicle command preserves false result and explicit input id");
    first->accepted = true;
    check(call("Player", "setVehicleWithInputId", {"NoObject", "-2"}) == "1" && !first->vehicle && first->inputId == -2,
          "vehicle command passes null proxy and negative input id");

    metadata("physics", "wind", 1, true, 0, 1, "Vec3");
    call("physics", "wind", {"2/3/4"});
    check(call("physics", "wind") == "0/0/0", "wind preserves distinct setter and getter storage");
    metadata("CollisionManager", "useDeferredLoading", 1, true, 0, 1, "bool");
    for (const char* value : {"0", "1"})
    { call("CollisionManager", "useDeferredLoading", {value}); check(call("CollisionManager", "useDeferredLoading") == value, "deferred loading round trip"); }
    const char* commands[] = {"create", "setActiveLod", "setGeometry", "setDrawDistance", "drawOnlyRoot",
        "drawMeshes", "drawBoundingBoxes", "drawPivots", "drawNormals", "drawTestedFaces", "drawIntersectFaces",
        "drawSoldierMesh", "drawPrimitives", "drawForces", "updateFlagsOfObjectInFocus", "setSleepinessOfObjectInFocus",
        "rotateObjectInFocusAroundAxis", "rotateObjectInFocusAroundVector"};
    const char* types[] = {"std::string", "int", "bool", "float", "float", "bool", "bool", "bool", "bool", "bool",
        "bool", "bool", "bool", "bool", "U32", "int", "uint", "Vec3"};
    for (int i = 0; i < 18; ++i)
    {
        const int argc = i == 14 || i >= 16 ? 2 : 1;
        metadata("CollisionManager", commands[i], 0, false, argc, argc, "void");
        check(std::string(row("CollisionManager", commands[i])->getArgType(0)) == types[i], "collision argument type");
        if (argc == 1)
        {
            const char* value = i == 0 ? "mesh" : i == 1 || i == 15 ? "-7" : i == 3 ? "-12.5" : i == 4 ? "-0.25" : "1";
            check(call("CollisionManager", commands[i], {value}).empty() && collision->last == i + 1, "collision void dispatch");
            check(i == 0 ? collision->name == "mesh" : i == 3 ? collision->scalar == -12.5f
                  : i == 1 || i == 15 ? collision->integer == -7 : collision->integer == 1, "collision forwarded value");
        }
        else
        {
            check(std::string(row("CollisionManager", commands[i])->getArgType(1)) == (i == 14 ? "U32" : "float"), "collision second argument type");
            check(call("CollisionManager", commands[i], {i == 17 ? "1/2/3" : "4294967295", i == 14 ? "2147483648" : "-12.5"}).empty()
                  && collision->last == i + 1, "collision two-argument dispatch");
            check(i == 14 ? collision->first == 0xffffffffu && collision->second == 0x80000000u
                  : collision->scalar == -12.5f && (i == 17 ? collision->vector.z == 3 : collision->first == 0xffffffffu),
                  "collision unsigned/vector/float values");
        }
    }
    call("CollisionManager", "drawOnlyRoot", {"0"}); check(collision->integer == 0, "zero float clears root-only draw");
    objects->setActiveObject(0); players->setActivePlayer(0); basicPhysicsSystem = 0; collisionManager = 0;
    for (const char* name : flagNames) check(!mainConsoleObjects->getConsoleObject("Object", name), "object flags require active object");
    for (const char* name : recursive) check(!mainConsoleObjects->getConsoleObject("Object", name), "recursive flags require active object");
    for (const char* name : {"name", "isAi", "isNetwork", "vehicle", "setVehicleWithInputId"})
        check(!mainConsoleObjects->getConsoleObject("Player", name), "player properties require active player");
    for (const char* name : commands) check(!mainConsoleObjects->getConsoleObject("CollisionManager", name), "collision command requires singleton");
    check(!mainConsoleObjects->getConsoleObject("physics", "wind"), "wind requires singleton");
    objectManager = 0;
    check(!mainConsoleObjects->getConsoleObject("ObjectManager", "drawStats")
          && !mainConsoleObjects->getConsoleObject("Object", "initGrid"), "manager properties require singleton");
    objectManager = oldObjects; playerManager = oldPlayers; collisionManager = oldCollision; basicPhysicsSystem = oldPhysics;
    heightmapCluster = oldCluster;
}

// [TEMP] Exposes the actual receiver fields and records virtual dispatch; no engine startup.
struct EngineFields : EngineTemplate
{
    using EngineTemplate::m_heatIncrement;
    using EngineTemplate::m_coolingFactor;
    using EngineTemplate::m_inverseHeatBar;
    using EngineTemplate::m_heatBarType;
    using EngineTemplate::m_trackTurnLowAmplitude;
    using EngineTemplate::m_trackTurnLowOffset;
    using EngineTemplate::m_trackTurnHighAmplitude;
    using EngineTemplate::m_trackTurnHighOffset;
    using EngineTemplate::m_sprintGear1Dampen;
    using EngineTemplate::m_sprintGear2Dampen;
    using EngineTemplate::m_sprintGear3Dampen;
    using EngineTemplate::m_sprintGear4Dampen;
    using EngineTemplate::m_sprintGear5Dampen;
    using EngineTemplate::m_dampenSprintRotationalForceInAirMod;
    using EngineTemplate::m_alwaysPlaySound;
};
struct ForceFields : ForceObjectTemplate
{
    using ForceObjectTemplate::rotationalForce;
    using ForceObjectTemplate::isCounterForce;
};
struct OvergrowthTemplate : SimpleObjectTemplate
{
    bool value = false;
    int writes = 0;
    void setIsOvergrowth(bool input) override { value = input; ++writes; }
    bool getIsOvergrowth() const override { return value; }
};
struct WheelEffectTemplate : WheelEffectBundleTemplate
{
    int writes = 0;
    void setEmitDirectionZFromSpeedDof(bool input) override
    { ++writes; WheelEffectBundleTemplate::setEmitDirectionZFromSpeedDof(input); }
};
struct EffectFields : EffectBundle
{
    explicit EffectFields(const EffectBundleTemplate* value) : EffectBundle(value) {}
    void attach(geom::IParticleSystemInstance* value) { m_instances.push_back(value); }
    float soundIntensity() const { return m_soundIntensity; }
};
static void commandMetadata(const char* object, const char* name, int category, const char* type)
{
    auto* binding = row(object, name);
    check(binding->getAccess() == 2 && binding->getCategory() == category && !binding->isDynamic()
          && !binding->isSetGet() && !binding->hasRange() && binding->getMinNoArgs() == 1
          && binding->getMaxNoArgs() == 1 && std::string(binding->getReturnType()) == "void"
          && std::string(binding->getArgType(0)) == type, "template command metadata");
}
// [TEMP] Only model the hierarchy links the ELF engine search reads. Never publish these
// objects to a manager or run object lifecycle callbacks; the fixture owns them until exit.
struct EngineSearchObject : Object
{
    explicit EngineSearchObject(const IObjectTemplate* t) : Object(nullptr)
    { m_template = t; m_sibling = nullptr; }
    IObject* child = nullptr;
    IObject* getChild() const override { return child; }
    void sibling(IObject* value) { m_sibling = value; }
    void objectTemplate(const IObjectTemplate* value) { m_template = value; }
};

static void templateBindingChecks(SimpleObjectTemplate* simple)
{
    auto* engine = new EngineFields;
    // ELF 0x082A61F4..0x082A6201 and table 0x088C1C38: adjusted IBase + seven pairs.
    auto* face = static_cast<IEngineTemplate*>(engine->queryInterface(0x8C230));
    check(face == static_cast<IEngineTemplate*>(engine), "engine query returns its secondary interface");
    const int originalType = engine->getEngineType();
    if (face) {
        face->setEngineType(33);
        check(face->getEngineType() == 33 && engine->getEngineType() == 33,
              "secondary engine setter/getter dispatch to the real template fields");
        // ELF 0x081A3B90: self first, sibling recursion before virtual child lookup.
        auto* root = new EngineSearchObject(nullptr);
        auto* sibling = new EngineSearchObject(engine);
        auto* child = new EngineSearchObject(engine);
        root->sibling(sibling); root->child = child;
        check(!findHelicopterMainEngineObject(nullptr), "engine search accepts null");
        check(findHelicopterMainEngineObject(root) == sibling, "engine search visits sibling before child");
        root->sibling(nullptr);
        check(findHelicopterMainEngineObject(root) == child, "engine search falls through to child");
        root->objectTemplate(engine);
        check(findHelicopterMainEngineObject(root) == root, "engine search prefers self");
        face->setEngineType(1);
        check(!findHelicopterMainEngineObject(root), "engine search requires type 33");
        face->setEngineType(originalType);
    }
    objectTemplateManager->setActiveObjectTemplate(engine);
    check(std::string(row("ObjectTemplate", "accumulate")->getArgType(0)) == "bool",
          "accumulate parses Boolean despite its float target signature");
    call("ObjectTemplate", "accumulate", {"1"});
    check(call("ObjectTemplate", "accumulate") == "1" && engine->getAccumulate() == 1,
          "accumulate formats its Boolean result");
    call("ObjectTemplate", "accumulate", {"0.5"});
    check(call("ObjectTemplate", "accumulate") == "0" && engine->getAccumulate() == 0,
          "accumulate reads the integer Boolean prefix of a fractional token");
    check(std::string(row("ObjectTemplate", "remoteEngineInput")->getArgType(0)) == "int",
          "remote engine input parses integers");
    call("ObjectTemplate", "remoteEngineInput", {"9"});
    check(call("ObjectTemplate", "remoteEngineInput") == "9", "remote input formats an integer");
    call("ObjectTemplate", "remoteEngineInput", {"PIThrottle"});
    check(call("ObjectTemplate", "remoteEngineInput") == "9", "remote input rejects named input tokens");
    const struct { const char* name; float EngineFields::*member; } floats[] = {
        {"heatIncrement", &EngineFields::m_heatIncrement},
        {"coolingFactor", &EngineFields::m_coolingFactor},
        {"trackTurnLowAmplitude", &EngineFields::m_trackTurnLowAmplitude},
        {"trackTurnLowOffset", &EngineFields::m_trackTurnLowOffset},
        {"trackTurnHighAmplitude", &EngineFields::m_trackTurnHighAmplitude},
        {"trackTurnHighOffset", &EngineFields::m_trackTurnHighOffset},
        {"sprintGear1Dampen", &EngineFields::m_sprintGear1Dampen},
        {"sprintGear2Dampen", &EngineFields::m_sprintGear2Dampen},
        {"sprintGear3Dampen", &EngineFields::m_sprintGear3Dampen},
        {"sprintGear4Dampen", &EngineFields::m_sprintGear4Dampen},
        {"sprintGear5Dampen", &EngineFields::m_sprintGear5Dampen},
        {"dampenSprintRotationalForceInAirMod", &EngineFields::m_dampenSprintRotationalForceInAirMod}
    };
    for (const auto& entry : floats)
    {
        propertyMetadata(entry.name, 1, "float");
        check(std::string(row("ObjectTemplate", entry.name)->getArgType(0)) == "float", "float argument metadata");
        for (const char* value : {"-2.5", "3.75"})
        {
            check(call("ObjectTemplate", entry.name, {value}).empty(), "float setter publishes no result");
            check(engine->*entry.member == std::stof(value)
                  && std::stof(call("ObjectTemplate", entry.name)) == std::stof(value), "unclamped engine float round trip");
        }
    }
    propertyMetadata("inverseHeatBar", 1, "bool");
    for (const char* value : {"1", "0"})
    {
        call("ObjectTemplate", "inverseHeatBar", {value});
        check(engine->m_inverseHeatBar == (value[0] == '1')
              && call("ObjectTemplate", "inverseHeatBar") == value, "inverse heat byte round trip");
    }
    commandMetadata("ObjectTemplate", "setHeatBarType", 1, "heatBarType");
    // ELF ConsoleClass57 / BF2.exe 577278 and 439A64 use integer streams here;
    // EngineType's named writer belongs to makeScript, not this property query.
    propertyMetadata("engineType", 1, "int");
    for (const char* value : {"1", "2", "6", "9", "17", "25", "33", "66", "70", "194", "0"})
    {
        call("ObjectTemplate", "engineType", {value});
        check(call("ObjectTemplate", "engineType") == value, "engine binding retains integer text");
    }
    for (const auto& entry : {std::make_pair("r", 5), {"R", 5}, {"0", 4}, {"4", 4},
                              {"g", 4}, {"G", 4}, {"1", 4}, {"5", 4},
                              {"b", 4}, {"B", 4}, {"2", 4}, {"6", 4}, {"unknown", 4}, {"R", 5}, {"", 4}})
    {
        call("ObjectTemplate", "setHeatBarType", {entry.first});
        check(engine->m_heatBarType == entry.second && !row("ObjectTemplate", "setHeatBarType")->hasReturnValue(),
              "retail heat colour comparison branches");
    }
    objectTemplateManager->setActiveObjectTemplate(simple);
    for (const auto& entry : floats)
        check(!mainConsoleObjects->getConsoleObject("ObjectTemplate", entry.name), "engine float class gate");
    check(!mainConsoleObjects->getConsoleObject("ObjectTemplate", "inverseHeatBar")
          && !mainConsoleObjects->getConsoleObject("ObjectTemplate", "setHeatBarType"), "engine heat class gate");

    auto* spring = new SpringTemplate;
    objectTemplateManager->setActiveObjectTemplate(spring);
    for (const char* name : {"setPositionalFixation", "setAxisFixation"})
    { commandMetadata("ObjectTemplate", name, 1, "Math::Vec3"); call("ObjectTemplate", name, {"-2/3.5/4"}); }
    check(spring->m_positionalFixation.x == -2 && spring->m_positionalFixation.y == 3.5f
          && spring->m_positionalFixation.z == 4 && spring->m_axisFixation.x == -2
          && spring->m_axisFixation.y == 3.5f && spring->m_axisFixation.z == 4, "spring vector field writes");
    auto* force = new ForceFields;
    objectTemplateManager->setActiveObjectTemplate(force);
    propertyMetadata("rotationalForce", 1, "Vec3");
    call("ObjectTemplate", "rotationalForce", {"-1/2.5/3"});
    check(call("ObjectTemplate", "rotationalForce") == "-1/2.5/3"
          && force->rotationalForce[0] == -1 && force->rotationalForce[1] == 2.5f
          && force->rotationalForce[2] == 3, "force vector round trip");
    propertyMetadata("isCounterForce", 1, "bool");
    for (const char* value : {"1", "0"})
    {
        call("ObjectTemplate", "isCounterForce", {value});
        check(force->isCounterForce == (value[0] == '1')
              && call("ObjectTemplate", "isCounterForce") == value, "counter force byte round trip");
    }
    check(!mainConsoleObjects->getConsoleObject("ObjectTemplate", "setPositionalFixation")
          && !mainConsoleObjects->getConsoleObject("ObjectTemplate", "setAxisFixation"), "spring class gate");
    auto* camera = new CameraAngles;
    objectTemplateManager->setActiveObjectTemplate(camera);
    propertyMetadata("pcoId", 8, "int");
    for (const char* value : {"-27", "42"})
    {
        call("ObjectTemplate", "pcoId", {value});
        check(camera->getDefaultPcoId() == std::stoi(value) && call("ObjectTemplate", "pcoId") == value, "camera pcoId round trip");
    }
    // ELF 0x08695A60/0x08695ED0/0x08696340/0x086967B0, including each GET arm.
    const char* swayNames[] = {"cameraSwayDofMin", "cameraSwayDofMax",
                              "cameraSwayRightMin", "cameraSwayRightMax"};
    for (unsigned index = 0; index != 4; ++index)
    {
        for (unsigned other = 0; other != 4; ++other) camera->sway(other) = 0;
        check(call("ObjectTemplate", swayNames[index], {"90"}).empty()
              && std::fabs(camera->sway(index) - 1.57079637f) < 0.000001f,
              "camera sway SET converts degrees to stored radians");
        for (unsigned other = 0; other != 4; ++other)
            if (other != index) check(camera->sway(other) == 0, "camera sway preserves the other angle fields");
        camera->sway(index) = 2.0f;
        check(std::fabs(std::stof(call("ObjectTemplate", swayNames[index])) - 114.591553f) < 0.001f,
              "camera sway GET converts an independently stored radian value");
        check(call("ObjectTemplate", swayNames[index], {"-180"}).empty()
              && std::fabs(camera->sway(index) + 3.14159274f) < 0.000001f,
              "camera sway retains negative angles without clamping");
    }
    auto* bundleList = static_cast<ConsoleObjectBaseImpl*>(declared("world.objTemplBase", "listTemplates"));
    auto* wingList = static_cast<ConsoleObjectBaseImpl*>(declared("world.objTemplVehicle", "listTemplates"));
    check(bundleList != wingList && bundleList->isObjectActive() && !wingList->isObjectActive(),
          "Wing listing has its own registration and rejects a camera template");
    auto* wing = new WingTemplate;
    objectTemplateManager->setActiveObjectTemplate(wing);
    check(bundleList->isObjectActive() && wingList->isObjectActive()
          && wingList->execute(nullptr, 0).empty() && wingList->hasReturnValue(),
          "Wing listing returns the empty child list through its own binding");
    auto* overgrowth = new OvergrowthTemplate;
    objectTemplateManager->setActiveObjectTemplate(overgrowth);
    // ELF ConsoleClass113: defaults 0x08672FF5, category 0.
    propertyMetadata("isOvergrowth", 0, "bool");
    call("ObjectTemplate", "isOvergrowth", {"1"});
    check(overgrowth->writes == 1 && call("ObjectTemplate", "isOvergrowth") == "1", "overgrowth virtual dispatch");
    objectTemplateManager->setActiveObjectTemplate(simple);
    call("ObjectTemplate", "isOvergrowth", {"1"});
    check(call("ObjectTemplate", "isOvergrowth") == "0", "base overgrowth setter remains a no-op");
    check(!mainConsoleObjects->getConsoleObject("ObjectTemplate", "pcoId")
          && !mainConsoleObjects->getConsoleObject("ObjectTemplate", "rotationalForce")
          && !mainConsoleObjects->getConsoleObject("ObjectTemplate", "isCounterForce"), "camera and force class gates");

    auto* air = new AirDraftEffectBundleTemplate;
    objectTemplateManager->setActiveObjectTemplate(air);
    // ELF ConsoleClass437: defaults 0x086B750C, category 1.
    propertyMetadata("alignEffectTransformation", 1, "bool");
    for (const char* value : {"1", "0"})
    {
        call("ObjectTemplate", "alignEffectTransformation", {value});
        check(air->m_byte2D0 == (value[0] == '1')
              && call("ObjectTemplate", "alignEffectTransformation") == value, "air-draft alignment round trip");
    }
    auto* wheel = new WheelEffectTemplate;
    objectTemplateManager->setActiveObjectTemplate(wheel);
    // ELF ConsoleClass483: defaults 0x086B4A1A, category 25.
    propertyMetadata("emitDirectionZFromSpeedDof", 25, "bool");
    for (const char* value : {"0", "1"})
    {
        call("ObjectTemplate", "emitDirectionZFromSpeedDof", {value});
        check(call("ObjectTemplate", "emitDirectionZFromSpeedDof") == value
              && wheel->m_emitDirectionZFromSpeedDof == (value[0] == '1'), "wheel direction round trip");
    }
    check(wheel->writes == 2 && !mainConsoleObjects->getConsoleObject("ObjectTemplate", "alignEffectTransformation"),
          "wheel setter dispatch and air-draft gate");
    objectTemplateManager->setActiveObjectTemplate(air);
    check(!mainConsoleObjects->getConsoleObject("ObjectTemplate", "emitDirectionZFromSpeedDof"), "wheel class gate");

    objectTemplateManager->setActiveObjectTemplate(0);
    auto* sound = row("Sound", "startEngines");
    check(!sound->isDynamic() && sound->isSetGet() && !sound->hasRange() && sound->getAccess() == 2
          && sound->getCategory() == 0 && sound->getMinNoArgs() == 0 && sound->getMaxNoArgs() == 1
          && std::string(sound->getArgType(0)) == "bool" && std::string(sound->getReturnType()) == "bool", "static engine sound flag metadata");
    for (const char* value : {"1", "0"})
    {
        call("Sound", "startEngines", {value});
        check(EngineFields::m_alwaysPlaySound == (value[0] == '1') && call("Sound", "startEngines") == value,
              "static engine sound flag round trip without an active template");
    }

    auto* effectTemplate = new EffectBundleTemplate;
    auto* effect = new EffectFields(effectTemplate);
    auto* first = new geom::ConsoleEffectProbe;
    auto* second = new geom::ConsoleEffectProbe;
    effect->attach(first); effect->attach(second);
    objectManager->setActiveObject(effect);
    const char* methods[] = {"setAlphaIntensityForAllEffects", "setEmitScaleFactorForAllEffects",
        "setEmitSpeedScaleFactorForAllEffects", "setAgeScaleFactorForAllEffects", "setStartAgeForAllEffects"};
    const int slots[] = {22, 24, 26, 30, 32};
    for (unsigned int i = 0; i < 5; ++i)
    {
        commandMetadata("effectTweak", methods[i], 0, "float");
        check(call("effectTweak", methods[i], {"-2.5"}).empty()
              && !row("effectTweak", methods[i])->hasReturnValue(), "effect tweak returns void");
        check(first->writes.back() == std::make_pair(slots[i], -2.5f)
              && first->writes == second->writes && first->writes.size() == i + 1, "effect tweak reaches every instance in its list");
    }
    commandMetadata("effectTweak", "setSoundIntensity", 0, "float");
    for (const auto& entry : {std::make_pair("-2", 0.0f), {"0.375", 0.375f}, {"2", 1.0f}})
    {
        call("effectTweak", "setSoundIntensity", {entry.first});
        check(effect->soundIntensity() == entry.second && !row("effectTweak", "setSoundIntensity")->hasReturnValue(), "sound intensity clamps without playing sound");
    }
    auto* intensity = static_cast<ConsoleObjectBaseImpl*>(row("effectTweak", "setSoundIntensity"));
    ConsoleConvertedArguments::setFloat(*intensity, std::numeric_limits<float>::quiet_NaN());
    intensity->executeObjectMethod();
#if !DEDICATED || defined(_WIN32)
    check(effect->soundIntensity() == 0.0f, "PE sound intensity selects zero for unordered input");
#else
    check(std::isnan(effect->soundIntensity()), "ELF sound intensity preserves unordered input");
#endif
    check(!intensity->hasReturnValue(), "unordered sound intensity SET has no result");
    objectManager->setActiveObject(new Bundle(new BundleTemplate));
    for (const char* name : methods)
        check(!mainConsoleObjects->getConsoleObject("effectTweak", name), "effect tweak exact template gate");
    check(!mainConsoleObjects->getConsoleObject("effectTweak", "setSoundIntensity"), "sound intensity exact template gate");
    objectManager->setActiveObject(0);
    objectTemplateManager->setActiveObjectTemplate(simple);
}

// [TEMP] Typed receivers for mixed input mappings and isolated component properties.
struct ShapeControlMap : io::ControlMap
{
    int writes = 0, input = 0;
    io::InputDeviceFlags second = io::IDFNone;
    bool alternate = false;
    bool addAxisMapping(int id, io::InputDeviceFlags device, io::InputDeviceKeys key,
                        io::InputDeviceFlags device2, io::InputDeviceButtons button, bool alt) override
    {
        check(device == io::IDFKeyboard && key == io::IDKey_W && button == io::IDButton_0,
              "key/button mapping preserves argument types");
        ++writes; input = id; second = device2; alternate = alt; return false;
    }
    bool addAxisMapping(int id, io::InputDeviceFlags device, io::InputDeviceButtons button,
                        io::InputDeviceFlags device2, io::InputDeviceKeys key, bool alt) override
    {
        check(device == io::IDFMouse && button == io::IDButton_0 && key == io::IDKey_W,
              "button/key mapping preserves argument types");
        ++writes; input = id; second = device2; alternate = alt; return false;
    }
};
struct ShapeComponentOwner : SimpleObjectTemplate
{
    unsigned int iid = 0;
    IObjectTemplateComponent* component = 0;
    std::function<void()> onQuery;
    IObjectTemplateComponent* queryComponent(unsigned int value) override
    { if (onQuery) onQuery(); return value == iid ? component : 0; }
};
static void hudBindingChecks()
{
    auto* owner = new ShapeComponentOwner;
    auto* saved = objectTemplateManager->getActiveObjectTemplate();
    objectTemplateManager->setActiveObjectTemplate(owner);
    auto* vehicle = new VehicleHudCompTemplate;
    owner->iid = IID_IVehicleHudCompTemplate; owner->component = vehicle;
    call("ObjectTemplate", "vehicleHud.vehicleIconPos", {"3/4"});
    const Vec2 iconPosition = vehicle->getVehicleIconPos();
    vehicle->setVehicleIconPos(Vec2{9, 10});
    check(iconPosition.x == 3 && iconPosition.y == 4
              && call("ObjectTemplate", "vehicleHud.vehicleIconPos") == "9/10",
          "HUD position GET copies both components into an independent value");
    for (const char* name : {"vehicleHud.vehicleIcon", "vehicleHud.AbilityIcon"})
    {
        auto* binding = static_cast<ConsoleObjectBaseImpl*>(row("ObjectTemplate", name));
        owner->onQuery = [binding] { ConsoleConvertedArguments::setString(*binding, 1, "replaced icon"); };
        std::string args[] = {"first icon"};
        check(binding->execute(args, 1).empty(), "HUD icon setter publishes no result");
        owner->onQuery = {};
        check(call("ObjectTemplate", name) == "first icon", "HUD icon input survives component query");
    }
    call("ObjectTemplate", "vehicleHud.addVehicleIcon", {"second icon"});
    call("ObjectTemplate", "vehicleHud.addAbilityIcon", {"second ability"});
    check(vehicle->getVehicleIconNumber() == 2 && vehicle->getAbilityIconNumber() == 2,
          "HUD append bindings preserve indexed vectors");
    auto* weapon = new WeaponHudCompTemplate;
    for (bool isVehicle : {true, false})
    {
        owner->iid = isVehicle ? IID_IVehicleHudCompTemplate : IID_IWeaponHudCompTemplate;
        owner->component = isVehicle ? static_cast<IObjectTemplateComponent*>(vehicle)
                                     : static_cast<IObjectTemplateComponent*>(weapon);
        const std::string prefix = isVehicle ? "vehicleHud." : "weaponHud.";
        call("ObjectTemplate", (prefix + "showOnCamMode").c_str(), {"-7"});
        call("ObjectTemplate", (prefix + "addShowOnCamMode").c_str(), {"123"});
        check(call("ObjectTemplate", (prefix + "getShowOnCamMode").c_str(), {"-7"}) == "1"
              && call("ObjectTemplate", (prefix + "getShowOnCamMode").c_str(), {"123"}) == "1",
              "HUD camera modes preserve raw integers and append");
        call("ObjectTemplate", (prefix + "showOnCamMode").c_str(), {"9"});
        check(call("ObjectTemplate", (prefix + "getShowOnCamMode").c_str(), {"-7"}) == "0",
              "HUD camera-mode setter clears earlier entries");
    }
    owner->iid = IID_IStrategicObjectCompTemplate;
    owner->component = new StrategicObjectCompTemplate;
    for (const char* name : {"strategicObject.strategicObjectName", "strategicObject.destroyedIcon", "strategicObject.intactIcon"})
    {
        auto* binding = static_cast<ConsoleObjectBaseImpl*>(row("ObjectTemplate", name));
        owner->onQuery = [binding] { ConsoleConvertedArguments::setString(*binding, 1, "replaced strategic string"); };
        std::string args[] = {"authored string"};
        binding->execute(args, 1);
        owner->onQuery = {};
        check(call("ObjectTemplate", name) == "authored string", "strategic string survives component query");
    }
    objectTemplateManager->setActiveObjectTemplate(saved);
}
static void bindingShapeChecks()
{
    // Numeric bounds/text and borrowed member pointers, from the original getObjectRange hooks.
    struct Range { const char* tag; const char* name; int maximum; bool floating; int count; };
    const Range ranges[] = {
        {"world.objTemplBase", "physicsType", 4, false, 1},
        {"world.objTemplBase", "inputToYaw", 64, false, 1},
        {"world.objTemplBase", "inputToPitch", 64, false, 1},
        {"world.objTemplBase", "inputToRoll", 64, false, 1},
        {"world.objTemplFx", "physicsType", 4, false, 1},
        {"world.objTemplVehicle", "remoteEngineInput", 64, false, 1},
        {"world.objTemplVehicle", "input", 64, false, 1},
        {"world.objectManager", "layer", 20, false, 1},
        {"world.objTemplGame", "sprintLimit", 1, true, 1},
        {"world.objTemplGame", "fire.fireInput", 64, false, 1},
        {"world.objTemplGame", "fire.altFireInput", 64, false, 1},
        {"world.objTemplGame", "fire.ignoreFireButton", 64, false, 1},
        {"world.objTemplGame", "ammo.replenishingType", 2, false, 1},
        {"world.objTemplGame", "zoom.zoomInput", 64, false, 1},
        {"world.objTemplGame", "recoil.recoilGraphExponent", 10, true, 1},
        {"world.objTemplGame", "target.targetInput", 64, false, 1},
        {"world.objTemplGame", "target.targetSystem", 6, false, 1},
        {"world.objTemplGame", "detonation.triggerType", 4, false, 1},
        {"world.objTemplGame", "seek.targetType", 4, false, 2},
        {"world.objTemplGame", "seek.directionBonus", 1, true, 1},
        {"world.objTemplGame", "vehicleCategory", 3, false, 1},
        {"world.objTemplGame", "controlsCategory", 4, false, 1}
    };
    for (const auto& expected : ranges)
    {
        int found = 0;
        for (auto* binding : consoleBindingList(expected.tag))
        {
            if (binding->getFunctionName() != std::string(expected.name) || !binding->hasRange()) continue;
            ++found;
            check(binding->getType() == 1 && binding->isDynamic() && binding->getMinNoArgs() == 0
                  && binding->getMaxNoArgs() == 1, "ranged property shape");
            check(binding->getRangeAsString() == std::make_pair(std::string("0"), std::to_string(expected.maximum)),
                  expected.name);
            const auto bounds = binding->getRange();
            if (expected.floating)
                check(*static_cast<const float*>(bounds.first) == 0
                      && *static_cast<const float*>(bounds.second) == expected.maximum, "float range pointers");
            else
                check(*static_cast<const int*>(bounds.first) == 0
                      && *static_cast<const int*>(bounds.second) == expected.maximum, "numeric enum/int range pointers");
        }
        check(found == expected.count, expected.name);
    }
    auto* savedTemplate = objectTemplateManager->getActiveObjectTemplate();
    auto* savedObject = objectManager->getActiveObject();
    auto* rotation = new SelectingTemplate<RotationalBundleTemplate>;
    objectTemplateManager->setActiveObjectTemplate(rotation);
    auto* minimum = static_cast<ConsoleObjectBaseImpl*>(row("ObjectTemplate", "minRotation"));
    rotation->onQuery = [minimum] { ConsoleConvertedArguments::setVec(*minimum, 0, Vec3{9, 9, 9}); };
    std::string minimumArgs = "1/2/3";
    minimum->execute(&minimumArgs, 1);
    rotation->onQuery = {};
    check(minimum->execute(nullptr, 0) == "1/2/3", "field executor owns its vector across receiver selection");
    call("ObjectTemplate", "inputToYaw", {"PIFire"});
    check(rotation->getInputToYaw() == io::PIFire, "ranged field retains enum token conversion");
    call("ObjectTemplate", "inputToPitch", {"unknown-input"});
    check(static_cast<int>(rotation->getInputToPitch()) == 64, "input range includes the unknown-name sentinel");
    check(call("Console", "getRange", {"ObjectTemplate", "inputToYaw"}) == "0 64",
          "console reflection publishes numeric enum bounds");

    auto* componentOwner = new ShapeComponentOwner;
    auto* animation = new DefaultAnimationCompTemplate;
    componentOwner->iid = IID_IWeaponAnimationCompTemplate;
    componentOwner->component = animation;
    objectTemplateManager->setActiveObjectTemplate(componentOwner);
    check(std::string(row("ObjectTemplate", "animation.loopingFire")->getArgType(0)) == "float",
          "loopingFire parses float despite its Boolean target");
    call("ObjectTemplate", "animation.loopingFire", {"0.25"});
    check(animation->getLoopingFire() && call("ObjectTemplate", "animation.loopingFire") == "1",
          "nonzero loopingFire float becomes true and formats numerically");
    call("ObjectTemplate", "animation.loopingFire", {"0"});
    check(!animation->getLoopingFire(), "zero loopingFire float becomes false");
    auto* seek = new SeekClosestTargetCompTemplate;
    auto* recoil = new SoldierBasedRecoilCompTemplate;
    auto* soldier = new SoldierTemplate;
    struct FloatRange { const char* name; IObjectTemplate* owner; unsigned int iid;
                        IObjectTemplateComponent* component; float maximum; };
    const FloatRange floats[] = {
        {"seek.directionBonus", componentOwner, IID_IProjectileSeekCompTemplate, seek, 1},
        {"recoil.recoilGraphExponent", componentOwner, IID_IWeaponRecoilCompTemplate, recoil, 10},
        {"sprintLimit", soldier, 0, 0, 1}
    };
    for (const auto& entry : floats)
    {
        componentOwner->iid = entry.iid; componentOwner->component = entry.component;
        objectTemplateManager->setActiveObjectTemplate(entry.owner);
        auto* binding = static_cast<ConsoleObjectBaseImpl*>(row("ObjectTemplate", entry.name));
        for (const auto& test : {std::make_pair("-2", 0.0f), std::make_pair("0.25", 0.25f),
                                 std::make_pair("100", entry.maximum)})
        {
            check(call("ObjectTemplate", entry.name, {test.first}).empty() && !binding->hasReturnValue(),
                  "clamped float write publishes no value");
            check(std::stof(call("ObjectTemplate", entry.name)) == test.second && binding->hasReturnValue(),
                  "float range clamps both ends and retains interior values");
        }
        // The hook's false arm leaves the persistent parsed argument untouched; true clamps it.
        call("ObjectTemplate", entry.name, {"0.5"});
        binding->setArgFromString(1, "-2"); binding->checkObjectRange(false); binding->executeObjectMethod();
        check(std::stof(call("ObjectTemplate", entry.name)) == -2, "false range check does not clamp");
        call("ObjectTemplate", entry.name, {"0.5"});
        binding->setArgFromString(1, "-2"); binding->checkObjectRange(true); binding->executeObjectMethod();
        check(std::stof(call("ObjectTemplate", entry.name)) == 0, "true range check clamps parsed storage");
    }
    {
    // loopingFire is a float command over the bool accessor pair (ELF 0x85EE020).
    auto* animation = new DefaultAnimationCompTemplate;
    componentOwner->iid = IID_IWeaponAnimationCompTemplate; componentOwner->component = animation;
    objectTemplateManager->setActiveObjectTemplate(componentOwner);
    check(std::string(row("ObjectTemplate", "animation.loopingFire")->getArgType(0)) == "float",
          "loopingFire argument type");
    call("ObjectTemplate", "animation.loopingFire", {"0.5"});
    check(animation->getLoopingFire() && call("ObjectTemplate", "animation.loopingFire") == "1",
          "a nonzero float sets loopingFire");
    call("ObjectTemplate", "animation.loopingFire", {"0"});
    check(!animation->getLoopingFire() && call("ObjectTemplate", "animation.loopingFire") == "0",
          "zero clears loopingFire");
    }
    // ELF 0x85F0740/0x85F0BC0/0x85F1040 and both PE images ignore the SET argument.
    auto* target = new SimpleTargetCompTemplate;
    componentOwner->iid = IID_IWeaponTargetCompTemplate; componentOwner->component = target;
    struct EnableFlag {
        const char* name;
        void (TargetCompTemplate::*reset)(bool);
        bool (TargetCompTemplate::*get)() const;
    };
    const EnableFlag enables[] = {
        {"target.connectionEffectOnlyWhenZoomed", &TargetCompTemplate::setConnectionEffectOnlyWhenZoomed,
            &TargetCompTemplate::getConnectionEffectOnlyWhenZoomed},
        {"target.useCameraDirectionToTarget", &TargetCompTemplate::setUseCameraDirectionToTarget,
            &TargetCompTemplate::getUseCameraDirectionToTarget},
        {"target.sendVehicleLockWarning", &TargetCompTemplate::setSendVehicleLockWarning,
            &TargetCompTemplate::getSendVehicleLockWarning}
    };
    for (const auto& entry : enables)
    {
        auto* binding = row("ObjectTemplate", entry.name);
        check(binding->getType() == 1 && binding->isDynamic() && binding->getMinNoArgs() == 0
              && binding->getMaxNoArgs() == 1 && std::string(binding->getArgType(0)) == "bool"
              && std::string(binding->getReturnType()) == "bool", "target enable metadata");
        for (const char* input : {"0", "1"})
        {
            (target->*entry.reset)(false);
            check(call("ObjectTemplate", entry.name) == "0", "target enable reads the stored false flag");
            check(call("ObjectTemplate", entry.name, {input}).empty() && !binding->hasReturnValue(),
                  "target enable SET publishes no result");
            check((target->*entry.get)() && call("ObjectTemplate", entry.name) == "1"
                  && binding->hasReturnValue(), "target enable ignores false and stores true");
        }
    }
    objectManager->setActiveObject(new ConsoleWorldObject(new BundleTemplate));
    auto* position = row("Object", "absolutePosition");
    check(position->hasRange() && position->getRangeAsString() == std::make_pair(
        std::string("-4096/-4096/-4096"), std::string("4096/4096/4096"))
        && position->getDeltaAsString() == "0.001/0.001/0.001", "absolute position range and delta text");
    call("Object", "absolutePosition", {"5000/-6000/7000"});
    check(call("Object", "absolutePosition") == "5000/-6000/7000", "absolute position range is informational");
    call("Object", "layer", {"-1"}); check(call("Object", "layer") == "0", "layer clamps low");
    call("Object", "layer", {"999"}); check(call("Object", "layer") == "20", "layer clamps high");
    check(row("Object", "layer")->getDeltaAsString() == "1", "layer delta text");
    objectTemplateManager->setActiveObjectTemplate(savedTemplate); objectManager->setActiveObject(savedObject);

    mainConsoleObjects->registerConsoleObjects(consoleBindingList("hfe.game"));
    check(call("Console", "isDynamic", {"Vars", "set"}) == "0", "static method flag reaches console reflection");
    check(call("Console", "isDynamic", {"FileManager", "copyFile"}) == "1", "returning dynamic method is preserved");
#if DEDICATED
    auto* host = declared("hfe.game", "hostServer");
    check(!host->isDynamic() && std::string(host->getReturnType()) == "bool"
          && host->getMinNoArgs() == 1 && host->getMaxNoArgs() == 2 && !host->hasReturnValue(),
          "hostServer advertises bool without publishing a result");
#else
    bool hasHostCommand = false;
    for (auto* binding : consoleBindingList("hfe.game"))
        if (std::string(binding->getFunctionName()) == "hostServer") hasHostCommand = true;
    check(!hasHostCommand, "client omits the dedicated hostServer console command");
#endif
    for (auto* binding : consoleBindingList("sound.bfsound"))
        if (binding->getType() == 0 && std::string(binding->getFunctionName()) != "getAllSoundTemplates")
            check(!binding->isDynamic(), "sound methods are static even when they advertise discarded results");

    auto* savedFiles = io::fileManager; io::fileManager = 0;
    check(!declared("io.FileManager", "mountArchive")->isActive(), "archive mounting requires the file manager");
    io::fileManager = savedFiles;
    auto* savedCluster = heightmapCluster; heightmapCluster = 0;
    for (auto* binding : consoleBindingList("world.physics.heightmap"))
        if (std::string(binding->getFunctionName()) != "create")
            check(!binding->isActive(), "heightmap methods require the cluster or active tile");
    heightmapCluster = savedCluster;

    auto* savedMaps = io::controlMapManager;
    auto* maps = new io::ControlMapManager; auto* map = new ShapeControlMap;
    io::controlMapManager = maps; maps->setActive(map);
    auto* mixed = row("ControlMap", "addKeyAndButtonToAxisMapping");
    check(std::string(mixed->getArgType(3)) == "InputDeviceFlags" && !mixed->isDynamic(), "fourth mapping argument is device flags");
    call("ControlMap", "addKeyAndButtonToAxisMapping", {"4", "IDFKeyboard", "IDKey_W", "IDFMouse", "IDButton_0"});
    check(map->writes == 1 && map->input == 4 && map->second == io::IDFMouse && !map->alternate,
          "key/button mapping parses device flags and supplies the omitted false");
    call("ControlMap", "addButtonAndKeyToAxisMapping", {"5", "IDFMouse", "IDButton_0", "IDFKeyboard", "IDKey_W", "1"});
    check(map->writes == 2 && map->input == 5 && map->second == io::IDFKeyboard && map->alternate,
          "button/key mapping parses device flags and forwards explicit bool");
    io::controlMapManager = savedMaps;
    auto* savedDevices = io::inputDeviceManager;
    auto* devices = new Devices; devices->device = new Device; io::inputDeviceManager = devices;
    auto* scale = row("InputDevices", "setAxisScale");
    check(!scale->isDynamic() && std::string(scale->getReturnType()) == "bool", "axis scale is a static returning method");
    check(call("InputDevices", "setAxisScale", {"IDFGameController_0", "IDAxis_7", "0.75"}) == "1"
          && scale->hasReturnValue() && devices->device->scale == 0.75f && devices->device->axis == io::IDAxis_7,
          "static flag retains bool result publication and typed dispatch");
    io::inputDeviceManager = savedDevices;
}

#include "console_receiver_bindings_runtime.h"

static void bindingModuleOwnership()
{
    // ELF 0x0852592F/0x085259B7 owns the whole 0x08ACC02C list, including setKit.
    auto* kitBinding = declared("hfe.gameLogic", "setKit");
    const auto& registered = mainConsoleObjects->getConsoleObjects();
    const auto kitBefore = std::count(registered.begin(), registered.end(), kitBinding);
    ModuleGameLogic logicModule;
    logicModule.init();
    check(std::count(registered.begin(), registered.end(), kitBinding) == kitBefore + 1,
          "ModuleGameLogic publishes the gameLogic kit binding");
    logicModule.close();
    check(std::count(registered.begin(), registered.end(), kitBinding) == kitBefore,
          "ModuleGameLogic withdraws the same gameLogic kit binding");

    for (const char* tag : {"world.objTemplGame", "world.objectManager"})
        for (auto* binding : consoleBindingList(tag))
            check(std::string(binding->getFunctionName()) != "maxTriggerDistance"
                  && std::string(binding->getFunctionName()) != "refreshTerrainSampling",
                  "moved bindings are absent from the former module lists");

    auto* savedObjects = objectManager;
    auto* objects = new ConsoleWorldManager;
    objectManager = objects;
    auto* terrain = declared("world.object", "refreshTerrainSampling");
    check(!terrain->isDynamic() && terrain->getAccess() == 2 && terrain->getCategory() == 0
          && terrain->getMinNoArgs() == 0 && terrain->getMaxNoArgs() == 0
          && std::string(terrain->getReturnType()) == "void", "terrain binding metadata");
    ObjectModule objectModule;
    check(!mainConsoleObjects->getConsoleObject("Terrain", "refreshTerrainSampling"),
          "terrain binding waits for ObjectModule init");
    objectModule.init();
    check(row("Terrain", "refreshTerrainSampling") == terrain, "ObjectModule publishes its terrain binding");
    check(call("Terrain", "refreshTerrainSampling").empty() && objects->terrainRefreshes == 1,
          "terrain binding dispatches to ObjectManager");
    objectManager = 0;
    check(!mainConsoleObjects->getConsoleObject("Terrain", "refreshTerrainSampling"),
          "terrain binding requires ObjectManager");
    objectManager = savedObjects;
    objectModule.close();
    check(!mainConsoleObjects->getConsoleObject("Terrain", "refreshTerrainSampling"),
          "ObjectModule close withdraws the terrain binding");

    auto* savedTemplates = objectTemplateManager;
    auto* templates = new ObjectTemplateManager;
    objectTemplateManager = templates;
    auto* ground = new GroundEffectBundleTemplate;
    templates->setActiveObjectTemplate(ground);
    GameLogicObjTemplFxModule fxModule;
    check(!mainConsoleObjects->getConsoleObject("ObjectTemplate", "maxTriggerDistance"),
          "ground-effect binding waits for FX module init");
    fxModule.init();
    check(row("ObjectTemplate", "maxTriggerDistance") == declared("world.objTemplFx", "maxTriggerDistance"),
          "FX module publishes the ground-effect binding");
    propertyMetadata("maxTriggerDistance", 1, "float");
    check(call("ObjectTemplate", "maxTriggerDistance") == "3", "ground-effect distance default");
    call("ObjectTemplate", "maxTriggerDistance", {"12.5"});
    check(ground->m_maxTriggerDistance == 12.5f && call("ObjectTemplate", "maxTriggerDistance") == "12.5",
          "ground-effect distance reads and writes its template field");
    templates->setActiveObjectTemplate(new AirDraftEffectBundleTemplate);
    check(!mainConsoleObjects->getConsoleObject("ObjectTemplate", "maxTriggerDistance"),
          "ground-effect distance rejects another effect family");
    templates->setActiveObjectTemplate(ground);
    fxModule.close();
    check(!mainConsoleObjects->getConsoleObject("ObjectTemplate", "maxTriggerDistance"),
          "FX module close withdraws the ground-effect binding");
    objectTemplateManager = savedTemplates;
}

// [TEMP] Observe lookup filtering and the executor's independent second activity query.
struct ActivityBinding : ConsoleObjectBaseImpl
{
    mutable int queries = 0;
    int activeQueries = 0, executions = 0;
    ActivityBinding()
    {
        m_objectName = "fixtureActivity"; m_functionName = "call";
        m_access = 2; m_category = 0; m_type = 0;
        m_minNoArgs = m_maxNoArgs = 0; m_isDynamic = false;
        m_returnType = "void"; m_hasReturnValue = false;
    }
    bool isObjectActive() const override { return ++queries <= activeQueries; }
    void executeObjectMethod() override { ++executions; m_hasReturnValue = false; }
};

static void activityLookupChecks(io::OldConsole& console)
{
    ActivityBinding binding;
    ConsoleObjects::ConsoleObjectList list{&binding};
    mainConsoleObjects->registerConsoleObjects(list);
    std::string unknown, inactive;
    const AccessType access = static_cast<AccessType>(2);
    const int unknownStatus = console.handleCommand("fixtureActivity.missing", unknown, access);
    const int inactiveStatus = console.handleCommand("fixtureActivity.call", inactive, access);
    check(inactiveStatus == unknownStatus && inactive == unknown && binding.executions == 0
              && binding.queries == 1, "inactive lookup takes the unknown-binding exit");
    binding.queries = 0; binding.activeQueries = 1;
    console.handleCommand("fixtureActivity.call", inactive, access);
    check(binding.queries == 2 && binding.executions == 0 && inactive != unknown,
          "activity changing after lookup reaches the executor refusal");
    binding.queries = 0; binding.activeQueries = 2;
    console.handleCommand("fixtureActivity.call", inactive, access);
    check(binding.queries == 2 && binding.executions == 1,
          "binding active at both queries executes once");
    mainConsoleObjects->unregisterConsoleObjects(list);
}
namespace dice { namespace hfe {
void auth_cb_(int, int, int, char*, void*);
void refresh_cb_(int, int, int, char*, void*);
} }
// [TEMP] Drive both production callbacks without starting GameSpy or a server.
static void authenticationStatusChecks()
{
    struct Seen { int id, result, calls; } seen{};
    GameSpyCDKeyAuthenticator auth(false);
    auth.setStatusCallback([](int id, AuthResult result, void* data) {
        auto* seen = static_cast<Seen*>(data);
        seen->id = id; seen->result = static_cast<int>(result); ++seen->calls;
    }, &seen);
    for (auto callback : {&dice::hfe::auth_cb_, &dice::hfe::refresh_cb_}) {
        char disabled[] = "yOuR CD Key is disabled. Contact customer service.";
        char other[] = "invalid";
        char empty[] = "";
        // PE 66C5E6 ->0; 66C5CD ->3; NEG/SBB/AND/ADD at66C5B0 ->4/2.
        // ELF 80BF2A3..80BF2AA and 80BF313..80BF31A agree.
        for (auto sample : {std::pair<int, char*>{1, other}, {0, nullptr}, {0, empty}, {0, disabled}, {0, other}}) {
            const int expected = sample.first ? 0 : !sample.second || !*sample.second ? 3 : sample.second == disabled ? 4 : 2;
            int calls = seen.calls;
            callback(1059, 17, sample.first, sample.second, &auth);
            check(seen.calls == calls + 1 && seen.id == 17 && seen.result == expected,
                  "authentication callback preserves retail result and context");
        }
    }
}

// [TEMP] The wind callback mutates velocity to expose the recovered read order.
// Uses the real node manager and constructor without registering a simulated node.
static void positionalDragChecks()
{
    auto* savedManager = physicsNodeManager;
    auto* savedSystem = basicPhysicsSystem;
    PhysicsNodeManager manager;
    physicsNodeManager = &manager;
    {
        struct Node : PointPhysicsNode {
            Vec3 applied{};
            int applications = 0;
            void prime() { m_positionalSpeed = {3, 4, 5}; m_drag = 2; m_mass = 4; }
            void changeSpeed() { m_positionalSpeed = {30, 40, 50}; }
            void addAccelerationAtAbsolutePosition(const Vec3& position, const Vec3& value) override
            {
                check(position.x == 0 && position.y == 0 && position.z == 0,
                      "positional drag applies acceleration at zero");
                applied = value;
                ++applications;
            }
        } node;
        struct Wind : BasicPhysicsSystem {
            Node* node;
            int calls = 0;
            Vec3 getWind() override { ++calls; node->changeSpeed(); return {1, 2, 3}; }
        } wind;
        node.prime();
        wind.node = &node;
        basicPhysicsSystem = &wind;
        node.updatePositionalDragSimple(2, 2);
        const float pi = 3.1415927f;
        check(wind.calls == 1 && node.applications == 1
              && std::fabs(node.applied.x + 10 * pi) < 0.0001f
              && std::fabs(node.applied.y + 12 * pi) < 0.0001f
              && std::fabs(node.applied.z + 14 * pi) < 0.0001f,
              "positional drag scales velocity before asking for wind");
        node.setEnabled(false);
        node.updatePositionalDragSimple(2, 2);
        check(wind.calls == 1 && node.applications == 1,
              "disabled positional drag does not query wind or apply acceleration");
        basicPhysicsSystem = savedSystem;
    }
    physicsNodeManager = savedManager;
}

// [TEMP] Supplies only the report's borrowed drawer and clock. No renderer or audio device.
static void memoryReportChecks()
{
#if (defined(__i386__) || defined(__x86_64__)) && !defined(_MSC_VER)
    // [TEMP] Retail main-thread PC24, as left by D3D9 without FPU_PRESERVE.
    struct Precision {
        unsigned short saved;
        Precision() {
            asm volatile("fnstcw %0" : "=m"(saved));
            const unsigned short control = static_cast<unsigned short>(saved & ~0x300);
            asm volatile("fldcw %0" : : "m"(control));
        }
        ~Precision() { asm volatile("fldcw %0" : : "m"(saved)); }
    } precision;
#endif
    struct Drawer : geom::IDebugTextDrawer {
        std::vector<std::string> lines;
        std::vector<int> ys;
        void addRef() override { std::abort(); }
        int getRef() override { std::abort(); }
        int release() override { std::abort(); }
        void* queryInterface(unsigned int) const override { std::abort(); }
        void drawText(int x, int y, const std::string& text) override
        { check(x == 10, "memory report x"); lines.push_back(text); ys.push_back(y); }
    } drawer;
    struct Clock : System {
        double now = 1.00000006;
        int calls = 0;
        double getWallClockTime() override { ++calls; return now; }
        double getExactTime() override { std::abort(); }
    } clock;
    System* saved = g_system;
    g_system = nullptr;
    drawMemoryInfo(); // No drawer must return before accessing the system.
    g_system = &clock;
    IBase* slot = &drawer;
    classManager->registerSingleton(SingletonRegInfo{"DebugTextDrawer", &slot, 80038, 0, 4});
    clock.increaseFpuErrorCount();
    drawMemoryInfo();
    check(clock.calls == 2 && clock.getFpuErrorCount() == 0, "memory report repeats time and resets FPU count");
    check(drawer.lines.size() == 3 && drawer.ys == std::vector<int>({0, 10, 20}), "memory report line placement");
    check(drawer.lines[1] == "FPU errors per sec:0", "memory report reset precedes count read");
    check(drawer.lines[2] == "Memory.dll Ver:1.01 Date:2005/01/10 - Final", "memory report Final metadata");
    clock.now = 2.0;
    clock.increaseFpuErrorCount();
    drawMemoryInfo();
    check(clock.calls == 3 && clock.getFpuErrorCount() == 1, "memory report deadline comparison is strict");

    // [TEMP] Drive the actual frame manager to check immediate delivery, next-update
    // scheduling, repeated enable, ignored IDs and unregistration with an event pending.
    EventManager* savedFrameManager = frameEventManager;
    frameEventManager = new EventManager;
    enableMemoryInfo(true);
    check(drawer.lines.size() == 9, "memory overlay draws immediately when enabled");
    enableMemoryInfo(true);
    frameEventManager->postEvent(ECCore, 1, 0, 0.0f);
    check(drawer.lines.size() == 9, "memory overlay repeated enable and other IDs do not draw");
    frameEventManager->processEvents(0.0f);
    check(drawer.lines.size() == 12, "memory overlay draws once on next update");
    frameEventManager->processEvents(0.0f);
    check(drawer.lines.size() == 15, "memory overlay reposts after each update");
    enableMemoryInfo(false);
    enableMemoryInfo(false);
    frameEventManager->processEvents(0.0f);
    check(drawer.lines.size() == 15, "memory overlay disables with queued event pending");
    delete frameEventManager;
    frameEventManager = savedFrameManager;
    // 68CFD1 FADD at PC24 rounds 1.00000006 + 1 to exactly 2; FSTP qword
    // does not recover those lost bits. A double-only deadline would still wait.
    const int previousCalls = clock.calls;
    clock.now = 2.00000003;
    drawMemoryInfo();
#if defined(_MSC_VER) && !defined(_M_IX86) && !defined(BF2_TEST_CLIENT_FLOAT)
    // The current MSVC x64 binary64 policy retains the unrounded deadline.
    check(clock.calls == previousCalls + 1,
          "memory report retains the current MSVC x64 deadline precision");
#else
    check(clock.calls == previousCalls + 2 && clock.getFpuErrorCount() == 0,
          "memory report deadline rounds the addition at client PC24");
#endif
    classManager->unregisterSingleton("DebugTextDrawer");
    g_system = saved;
}

int main()
{
    argumentSnapshots::run();
#if !DEDICATED
    {
        char bytes[] = "0123456789";
        dice::meme::copyRuntimeBytes(bytes + 1, bytes, 7);
        check(std::strcmp(bytes, "0012333389") == 0,
              "PE737D91/737D98 forward dword copy followed by byte remainder");
        dice::meme::copyRuntimeBytes(nullptr, nullptr, 0);
        char text[32];
        dice::meme::copyRuntimeString(text, "a");
        dice::meme::appendRuntimeString(text, "bcde");
        check(std::strcmp(text, "abcde") == 0 && dice::meme::runtimeStringLength(text) == 5 &&
              dice::meme::runtimeStringLength("") == 0,
              "PE737E00/737E40/737DA0 terminated copy, append and narrow length");
        check(dice::meme::compareRuntimeStrings("\xff", "\x01") == 1 &&
              dice::meme::compareRuntimeStrings("a", "z") == -1 &&
              dice::meme::compareRuntimeStrings("same", "same") == 0,
              "PE737EA9 unsigned-byte compare returns exactly minus one or plus one");
        check(dice::meme::runtimeWideStringLength(nullptr) == 0 &&
              dice::meme::runtimeWideStringLength(L"") == 0 &&
              dice::meme::runtimeWideStringLength(L"abc") == 3,
              "PE737F00 nullable wide-character length");
        check(signedModulo(-20, 10) == 10 && signedModulo(-11, 10) == 9 &&
              signedModulo(20, 10) == 0 && signedModulo(21, 10) == 1,
              "PE464640 negative exact multiples retain the divisor");
        SwiffLeaderboardRisingStarRow row;
        check(row.pid == 0 && row.nick.empty() && row.weeklyScore.empty() && row.date.empty() && row.countryCode.empty(),
              "PE486830 four empty strings and zero pid");
        io::MemStream stream;
        io::DummySyncResult<unsigned int> token(0xfedcba98u);
        check(stream.endRead(&token) == 0xfedcba98u && stream.endWrite(&token) == 0xfedcba98u && token.getRef() == 1,
              "PE6CBBA0 both completion slots read the full word without releasing the token");
        // PE6EA330 first stores all sums, then independently compares with EPS.
        // The real node constructor/destructor require a live manager end iterator.
        {
            PhysicsNodeManager manager;
            auto* savedManager = physicsNodeManager;
            physicsNodeManager = &manager;
            {
                struct AccelerationProbe : SoldierPhysicsNode {
                    void seed(Vec3 value) { m_positionalAcceleration = value; }
                } acceleration;
                acceleration.seed(Vec3{0, 0, 0});
                acceleration.addPositionalAcceleration(Vec3{0.5e-6f, -1e-6f, 2});
                const Vec3& sum = acceleration.getPositionalAcceleration();
                check(sum.x == 0 && !std::signbit(sum.x) && sum.y == -1e-6f && sum.z == 2,
                      "PE6EA330 strict epsilon comparison and positive-zero snap");
            }
            physicsNodeManager = savedManager;
        }
        struct FrictionProbe : Engine {
            explicit FrictionProbe(const EngineTemplate* value) : Engine(value) {}
            void seed(float sum, int count) { m_dword210 = sum; m_dword214 = count; }
        };
        // [TEMP] Process-lifetime objects: this arithmetic check does not drive
        // the manager registration/destroy lifecycle required by Object's destructor.
        auto* frictionTemplate = new EngineTemplate;
        auto* friction = new FrictionProbe(frictionTemplate);
        friction->seed(9, -2);
        check(friction->getMeanTrackFriction() == 9, "PE680190 signed negative count clamps to one");
        friction->seed(9, 3);
        check(friction->getMeanTrackFriction() == 3, "PE680190 integer divisor");
        friction->seed(16777216.0f, 16777217);
        check(bf2x87::store(friction->getMeanTrackFriction()) == std::nextafter(1.0f, 0.0f),
              "PE6801A6 FILD keeps the full signed integer before division");
#if defined(BF2X87_NATIVE_EXTENDED)
        {
            unsigned short saved;
            asm volatile("fnstcw %0" : "=m"(saved));
            const unsigned short extended = static_cast<unsigned short>((saved & ~0x300) | 0x300);
            asm volatile("fldcw %0" : : "m"(extended));
            const bf2x87::Real mean = friction->getMeanTrackFriction();
            check(mean > bf2x87::wideQuiet(std::nextafter(1.0f, 0.0f)),
                  "PE6801B0 returns the ST0 quotient without a float store");
            asm volatile("fldcw %0" : : "m"(saved));
        }
#endif
        OverTimeDistribution curve;
        const unsigned int rawDefault = 0x7f812345;
        std::memcpy(&curve.m_field00, &rawDefault, sizeof(rawDefault));
        curve.setKey(32, 4);
        curve.reset();
        bool rawReset = true;
        for (const float& sample : curve.m_samples)
            rawReset = rawReset && std::memcmp(&sample, &rawDefault, sizeof(rawDefault)) == 0;
        check(rawReset && !curve.m_authored[0] && !curve.m_authored[1] && !curve.m_authored[2] && !curve.m_authored[3],
              "PE561F39 integer-bit reset and all mask words");
        OverTimeDistribution generated(1);
        generated.setKeyAndGenerate(32, 3);
        check(generated.m_authored[1] == 1 && generated.m_samples[16] == 2 && generated.m_samples[101] == 3,
              "PE561F5A stores the mask before regenerating the curve");
        // BF2.exe 4D1C10 initializes byte payloads first, then channel and type.
        RadioMessageEvent message(19, 4, 0xfe, 0xa5, 3, 0x80);
        check(message.m_channel == 19 && message.m_type == 4 && message.m_messageId == 0xfe &&
              message.m_senderId == 0xa5 && message.m_team == 3 && message.m_field0F == 0x80,
              "PE4D1C10 full radio payload constructor");
        // PE7CBC10 uses FUCOMPP: signed zero compares equal, qNaN stays quiet,
        // and a differing x prevents the y signalling NaN from being loaded.
        Vec2 first{0, -0.0f}, second{-0.0f, 0};
        check(first == second, "PE7CBC10 signed-zero equality");
        first.x = FLT_EPSILON;
        check(!first.differsBeyondEpsilon(second) && !(first == second), "PE5EA630 epsilon sum differs from exact equality");
        first.x = 2 * FLT_EPSILON;
        check(first.differsBeyondEpsilon(second), "PE5EA64A sum above epsilon is unequal");
        const std::uint32_t quiet = 0x7fc12345, signalling = 0x7f812345;
        std::memcpy(&first.x, &quiet, 4);
        std::feclearexcept(FE_ALL_EXCEPT);
        check(!(first == second) && !std::fetestexcept(FE_INVALID), "PE7CBC10 quiet unordered comparison");
        check(first.differsBeyondEpsilon(second) && std::fetestexcept(FE_INVALID), "PE5EA64A FCOMP signals invalid and returns unequal for qNaN");
        std::feclearexcept(FE_ALL_EXCEPT);
        first.x = 1;
        std::memcpy(&first.y, &signalling, 4);
        std::feclearexcept(FE_ALL_EXCEPT);
        check(!(first == second) && !std::fetestexcept(FE_INVALID), "PE7CBC10 x short circuit precedes y load");
        first.x = second.x;
        check(!(first == second) && std::fetestexcept(FE_INVALID), "PE7CBC10 signalling y load");
        // PE836360 retains the old current flag, and raw positive-arm bits.
        dice::meme::NodeState state{9, -2};
        state.setCurrent(3);
        check(state.target == 9 && state.current == -4, "PE836360 encoded negative arm");
        state.current = -0.0f;
        float value; std::memcpy(&value, &signalling, 4);
        state.setCurrent(value);
        check(std::memcmp(&state.current, &signalling, 4) == 0, "PE836360 signed zero selects raw copy");
        dice::meme::NodeState encoded(2, -0.0f, true);
        check(encoded.target == -3 && std::signbit(encoded.current), "PE838E70 encoded target and raw current sign");
        dice::meme::NodeState raw(value, value, false);
        check(std::memcmp(&raw.target, &signalling, 4) == 0 && std::memcmp(&raw.current, &signalling, 4) == 0,
              "PE838E70 unencoded constructor retains both signalling-NaN words");
    }
#endif
    {
        // BF2.exe 4110A6 and the thirteen module copies pass the list header
        // to insert410FFF, without rejecting null or deduplicating pointers.
        struct Owner { static ConsoleObjectList& list() { static ConsoleObjectList values; return values; } };
        ConsoleObject* identity = reinterpret_cast<ConsoleObject*>(std::uintptr_t(0x1234));
        appendConsoleBinding<Owner>(identity);
        appendConsoleBinding<Owner>(nullptr);
        appendConsoleBinding<Owner>(identity);
        check(Owner::list() == ConsoleObjectList({identity, nullptr, identity}),
              "PE4110A6 module registration preserves append order, null and duplicates");
    }
    checkRetailRecordChecks(check);
    console_tool_bindings::run(check);
    eventManager = new EventManager;
    settings = new SettingsRepostitory;
#if !DEDICATED
    {
        // BF2.exe 0x006948ED/0x00694B0C: receiver registry, unconditional write, change-only event.
        // [TEMP] Observe repository writes and the committed value at event publication.
        struct Repository : SettingsRepostitory {
            int writes = 0;
            void intSet(const std::string& key, const int& value) override
            { ++writes; SettingsRepostitory::intSet(key, value); }
            void floatSet(const std::string& key, const float& value) override
            { ++writes; SettingsRepostitory::floatSet(key, value); }
            void U32Set(const std::string& key, const unsigned int& value) override
            { ++writes; SettingsRepostitory::U32Set(key, value); }
        } repository;
        struct Events : EventManager {
            int posts = 0;
            std::string key;
            float value = 0;
            unsigned int postEvent(EventCategory category, unsigned int id, void* data, float delay) override
            {
                ++posts; key = *static_cast<std::string*>(data);
                value = settings->floatGet(key, -1.0f);
                check(category == ECCore && id == 1 && delay == 0.0f, "typed setting event identity");
                return 0;
            }
        } events;
        auto* savedRepository = settings; auto* savedEvents = eventManager;
        settings = &repository; eventManager = &events;
        io::SettingsManagerBase receiver;
        std::string key = "typedSetting";
        check(!receiver.floatSet(key, 2.0f) && repository.writes == 0 && events.posts == 0,
              "unregistered typed setter refuses without effects");
        receiver.m_registeredVars.insert(key);
        check(io::settingsManager->m_registeredVars.count(key) == 0 && receiver.floatSet(key, 2.0f),
              "typed setter uses receiver registry");
        check(repository.writes == 1 && events.posts == 1 && events.key == key && events.value == 2.0f,
              "typed setting event observes committed value");
        receiver.floatSet(key, 2.0f);
        check(repository.writes == 2 && events.posts == 1, "equal float still writes without event");
        receiver.U32Set(key, 7u); receiver.U32Set(key, 7u);
        check(repository.writes == 4 && events.posts == 2, "equal U32 still writes without event");
        // BF2.exe 0x00694E72/0x00694FE8/0x0069515E/0x006952DA: fixed missing-name fallbacks.
        check(!receiver.boolGet("absent") && receiver.intGet("absent") == -1 &&
              receiver.floatGet("absent") == -1.0f && receiver.U32Get("absent") == 0,
              "typed getters use retail missing-name fallbacks");
        check(receiver.floatGet(key) == 2.0f && receiver.U32Get(key) == 7,
              "typed getters use receiver registry and global repository");
        // BF2.exe 0x006946DD: receiver registry, unconditional write, change-only event.
        std::string absentName = "absent";
        check(!receiver.intSet(absentName, 3) && repository.writes == 4 && events.posts == 2,
              "6946DD: unregistered int setter refuses without effects");
        receiver.intSet(key, 3); receiver.intSet(key, 3);
        check(repository.writes == 6 && events.posts == 3 && receiver.intGet(key) == 3,
              "6946DD: receiver int setter writes equal values without another event");
        // BF2.exe 0x00694CD6: the receiver registry gates the copied string value.
        repository.stringSet(key, "copied"); repository.stringSet("absent", "hidden");
        check(receiver.stringGet(key) == "copied" && receiver.stringGet("absent") == "UnSet",
              "694CD6: receiver string getter and unregistered-name fallback");
        settings = savedRepository; eventManager = savedEvents;
    }
#endif
    classManager = new ClassManager;
    memoryReportChecks();
    positionalDragChecks();
    authenticationStatusChecks();
    classManager->registerServer(new ObjectModule);
    auto* templates = new Templates;
    objectTemplateManager = templates;
    objectManager = new ObjectManager;
    playerManager = new PlayerManager;
    auto* console = new io::OldConsole;
    io::mainConsole = console;
    io::fileManager = new io::FileManager;
    io::fileManager->setBaseSystem(new io::UnixFileSystem);
    activityLookupChecks(*console);
    bindingModuleOwnership();
    for (const char* tag : {"io.FileManager", "world.objTemplBase", "world.objTemplGame", "world.objTemplVehicle",
                            "world.objTemplFx", "world.object", "world.objectManager", "tool.moduleToolObject",
                            "world.physics", "world.physics.collisionManager", "world.physics.heightmap", "hfe.gameLogic",
                            "menu.swiffHost", "hfe.ai.kitTemplate", "world.hudComp"})
        mainConsoleObjects->registerConsoleObjects(std::string(tag) == "world.objTemplFx"
            ? world::objTemplFxConsoleObjects() : consoleBindingList(tag));

    console_bf_bindings::run(check);
    // ELF 0x08802EE0; client 0x007163AC; dedicated PE 0x006D1D90.
    auto* savedCreationTemplate = templates->getActiveObjectTemplate();
    auto* savedCreationObject = objectManager->getActiveObject();
    auto* creation = new CreatingTemplate;
    creation->setName("capturing template");
    creation->result = new CreatedObject(creation);
    templates->directionArrow = creation;
    creation->binding = static_cast<ConsoleObjectBaseImpl*>(row("Object", "create"));
    for (int count : {2, 3})
    {
        creation->arguments = count;
        std::string arguments[] = {"DirectionArrow", "1/2/3", "0/0/0"};
        creation->binding->execute(arguments, count);
        check(creation->result->position.x == 1 && creation->result->position.y == 2
              && creation->result->position.z == 3 && creation->result->matrix.m[0] == 1
              && creation->result->matrix.m[5] == 1 && creation->result->matrix.m[10] == 1,
              "object creation owns its vectors across the template factory callback");
    }
    templates->directionArrow = nullptr;
    objectManager->setActiveObject(savedCreationObject);
    templates->setActiveObjectTemplate(savedCreationTemplate);
    unsigned recursiveRegistrations = 0;
    for (auto* binding : consoleBindingList("world.objectManager"))
        if (std::string(binding->getFunctionName()) == "setIsInTweakModeRecursive") ++recursiveRegistrations;
    check(recursiveRegistrations == 2, "both retail recursive tweak-mode registrations remain published");
    fileArgumentSnapshots();
    hudBindingChecks();
    settingsArgumentSnapshots();
    // ELF 0x87F1C20/0x87F0C60/0x87F1060: names survive manager callbacks.
    auto* createdTemplate = new Simple;
    createdTemplate->setName("captured template");
    templates->argumentResult = createdTemplate;
    templates->argumentBinding = static_cast<ConsoleObjectBaseImpl*>(row("ObjectTemplate", "create"));
    call("ObjectTemplate", "create", {"SimpleObject", "created name"});
    check(templates->argument0 == "SimpleObject" && templates->argument1 == "created name",
          "template creation owns both inputs across virtual dispatch");
    for (const char* name : {"writeBinary", "readBinary"})
    {
        templates->argumentBinding = static_cast<ConsoleObjectBaseImpl*>(row("ObjectTemplate", name));
        check(call("ObjectTemplate", name, {"template.bin"}).empty() && templates->argument0 == "template.bin",
              "binary template command owns its filename and publishes no result");
    }
    templates->argumentBinding = nullptr;

    // ModuleGameLogic, ModuleGame and AIInterfaceModule register each spelling once.
    for (const char* name : {
            "squadManager.joinSquad", "squadManager.leaveSquad", "squadManager.makeMeCommander",
            "squadManager.popNextCommanderApplicant", "pythonHost.reinitialize", "kitTemplate.active",
            "kitTemplate.getStrategicStrength", "kitTemplate.getBattleStrength", "aiCheats.code",
            "gameLogic.togglePause", "gameLogic.reset", "gameLogic.refreshTriggerables",
            "gameLogic.becomeSquadLeader", "gameLogic.hitIndicationThreshold", "gameLogic.feslEnvironment",
            "gameLogic.teleport", "gameLogic.setAirMouseInverted", "gameLogic.setAirMouseSensitivity",
            "gameLogic.remoteCommand", "gameLogic.outputPlayerStats", "gameLogic.spawnPlayers",
            "gameLogic.spawnAtCameraPosition", "gameLogic.printCameraCoordToConsole",
            "gameLogic.getDefaultNumberOfTickets", "gameLogic.setNumberOfTickets",
            "gameLogic.defaultTimeToNextAIWave", "gameLogic.timeToNextAIWave", "gameLogic.getTicketLossPerMin",
            "gameLogic.damageForBeingOutSideWorld", "gameLogic.timeAllowedOutSideWorld", "gameLogic.roundNr",
            "gameLogic.spawnObjectSpeed", "player.isAlive", "player.team", "player.spawnGroup", "player.setFov"})
    {
        unsigned count = 0;
        for (auto* binding : mainConsoleObjects->getConsoleObjects())
            if (std::string(binding->getObjectName()) + "." + binding->getFunctionName() == name) ++count;
        check(count == 1, name);
    }
    consoleWorldPhysicsBindings();
    console_receivers::run();

    for (const char* name : {"workingPath", "echo", "echoErrors", "maxLineSize", "maxHistorySize",
                             "maxCommandHistorySize", "useRelativePaths", "listVariables", "listConstants",
                             "run", "bindKeyToConsoleScript"})
    {
        auto* binding = row("Console", name);
        check(binding->getAccess() == 2 && binding->getCategory() == 0 && !binding->isDynamic(), "Console metadata");
    }
    for (const char* name : {"echo", "echoErrors", "useRelativePaths"})
    {
        call("Console", name, {"0"}); check(call("Console", name) == "0", "bool set/get false");
        call("Console", name, {"1"}); check(call("Console", name) == "1", "bool set/get true");
    }
    call("Console", "workingPath", {"subdir/"});
    check(call("Console", "workingPath") == "subdir/", "working path round trip");
    call("Console", "workingPath", {""}); call("Console", "useRelativePaths", {"0"});
    for (const char* name : {"maxLineSize", "maxHistorySize", "maxCommandHistorySize"})
    { call("Console", name, {"321"}); check(call("Console", name) == "321", "integer state round trip"); }
    console->addVariable("v_fixture", "value"); console->addVariable("other", "second");
    console->addConstant("c_fixture", "constant");
    check(call("Console", "listVariables") == "v_fixture value\n", "default variable prefix");
    check(call("Console", "listVariables", {"oth"}) == "other second\n", "explicit variable prefix");
    check(call("Console", "listConstants") == "c_fixture constant\n", "default constant prefix");
    check(call("Console", "listConstants", {"missing"}).empty(), "empty constant selection");
    check(call("Console", "bindKeyToConsoleScript", {"1", "script.con"}) == "1", "bind first key");
    check(call("Console", "bindKeyToConsoleScript", {"12", ""}) == "1", "clear last key");
    check(call("Console", "bindKeyToConsoleScript", {"0", "script.con"}) == "0", "reject key below range");
    check(call("Console", "bindKeyToConsoleScript", {"13", "script.con"}) == "0", "reject key above range");

    mkdir("files", 0700);
    call("FileManager", "addPath", {"files/"});
    std::ofstream("files/source.txt") << "binding data";
    check(io::fileManager->fileExists("source.txt"), "added path reaches loose file");
    check(call("FileManager", "copyFile", {"source.txt", "copy.txt"}) == "1", "real file copy");
    check(call("FileManager", "copyFile", {"source.txt", "copy.txt"}) == "0", "existing destination refused");
    check(call("FileManager", "moveFile", {"copy.txt", "moved.txt"}) == "1", "real file move");
    check(!io::fileManager->fileExists("copy.txt") && io::fileManager->fileExists("moved.txt"), "move updates paths");
    check(call("FileManager", "deleteFile", {"moved.txt"}) == "1", "real file delete");
    check(call("FileManager", "deleteFile", {"moved.txt"}) == "0", "missing delete refused");
    std::ofstream("files/script.con") << "Console.maxLineSize v_arg1\n";
    check(call("Console", "run", {"script.con", "87"}) == std::string(1, '\1') && console->getMaxLineSize() == 87, "run forwards script arguments");
    check(call("Console", "run", {"missing.con"}) == std::string(1, '\0'), "run reports missing script");
    // ELF 0x0850D015..0x0850D042; BF2.exe 0x0069181A..0x00691820:
    // assigning the Boolean as char yields one raw byte, including NUL on failure.
    check(call("Console", "run", {"script.con", "87"}) == std::string(1,'\1') && console->getMaxLineSize() == 87, "run forwards script arguments");
    check(call("Console", "run", {"missing.con"}) == std::string(1,'\0'), "run reports missing script");

    io::inputDeviceManager = 0;
    check(call("InputDevices", "setInvertAxis", {"IDFGameController_0", "IDAxis_7", "1"}) == "0", "missing device manager");
    auto* devices = new Devices; io::inputDeviceManager = devices;
    check(call("InputDevices", "setInvertAxis", {"IDFGameController_0", "IDAxis_7", "1"}) == "0", "unavailable device");
    devices->device = new Device;
    check(call("InputDevices", "setInvertAxis", {"IDFGameController_0", "IDAxis_7", "1"}) == "1", "available device");
    check(devices->device->writes == 1 && devices->device->axis == io::IDAxis_7 && devices->device->inverted, "axis and inversion forwarded");

    auto* simple = new Simple; simple->setName("simple"); objectTemplateManager->setActiveObjectTemplate(simple);
    templateBindingChecks(simple);
    {
        // BF2.exe 525521..525527 inserts into the map at +234. Helper 45CDB0
        // compares signed keys and 45CE33 refuses duplicates without replacing.
        auto* kitPart = new KitPartTemplate;
        objectTemplateManager->setActiveObjectTemplate(kitPart);
        call("ObjectTemplate", "setTeamGeometry", {"1", "first"});
        call("ObjectTemplate", "setTeamGeometry", {"1", "replacement"});
        call("ObjectTemplate", "setTeamGeometry", {"-2", "negative"});
        check(kitPart->m_teamGeometry.size() == 2 && kitPart->m_teamGeometry.at(1) == "first"
              && kitPart->m_teamGeometry.at(-2) == "negative",
              "retail kit-part member preserves duplicate geometry and signed team keys");
        objectTemplateManager->setActiveObjectTemplate(simple);
    }
    const char* grips[] = {"PGFNoGrip", "PGFContactGrip", "PGFRollGrip", "PGFEngineGrip",
        "PGFRollGripWhenOccupied", "PGFDummyGrip", "PGFStaticFriction", "PGFEngineDummyGrip"};
    for (unsigned int i = 0; i < 8; ++i)
    {
        call("ObjectTemplate", "grip", {grips[i]});
        check(simple->grip() == (1u << i) && call("ObjectTemplate", "grip") == grips[i], "named grip round trip");
        call("ObjectTemplate", "grip", {std::string("c_") + grips[i]});
        check(simple->grip() == (1u << i), "constant grip spelling");
        call("ObjectTemplate", "grip", {std::to_string(1u << i)});
        check(simple->grip() == (1u << i), "numeric grip normalization");
    }
    call("ObjectTemplate", "grip", {"3"}); check(simple->grip() == 1, "unnamed numeric grip selects NoGrip");
    call("ObjectTemplate", "grip", {"pgfEngineGrip"}); check(simple->grip() == 1, "grip is case-sensitive");
    auto* grip = row("ObjectTemplate", "grip");
    check(grip->hasRange() && call("Console", "getRange", {"ObjectTemplate", "grip"}) == "0 7", "numeric grip reflection range");
    check(grip->getDeltaAsString() == "PGFNoGrip", "grip delta text");
    const auto range = grip->getRange();
    check(*static_cast<const unsigned int*>(range.first) == 0 && *static_cast<const unsigned int*>(range.second) == 7,
          "grip range pointers carry dword bounds");
    call("ObjectTemplate", "grip", {"128"});
    static_cast<ConsoleObjectBaseImpl*>(grip)->checkObjectRange(true);
    static_cast<ConsoleObjectBaseImpl*>(grip)->executeObjectMethod();
    check(simple->grip() == 128, "grip range metadata does not clamp valid flags");
    check(call("Console", "getEnumName", {"ObjectTemplate", "grip", "8"}) == "PGFEngineGrip"
          && simple->grip() == 128, "enum reflection restores the original grip");
    call("ObjectTemplate", "grip", {""}); check(simple->grip() == 1, "empty grip uses the reader fallback");

    auto* pco = new Pco; pco->setName("pco"); objectTemplateManager->setActiveObjectTemplate(pco);
    for (const char* name : {"anchorOffset", "portalPassingPosition"})
    {
        auto* binding = static_cast<ConsoleObjectBaseImpl*>(row("ObjectTemplate", name));
        pco->onQuery = [binding] {
            ConsoleConvertedArguments::setVec(*binding, 0, Vec3{9, 9, 9});
        };
        std::string argument = "1/2/3";
        binding->execute(&argument, 1);
        pco->onQuery = {};
        Vec3 actual;
        std::istringstream result(binding->execute(nullptr, 0)); result >> actual;
        check(actual.x == 1 && actual.y == 2 && actual.z == 3,
              "vector property owns its input across receiver selection");
    }
    // ELF 0x0862E9F0/0x0862F1D0: two separately registered executors own their inputs.
    std::vector<ConsoleObjectBaseImpl*> seatBindings;
    for (ConsoleObject* entry : mainConsoleObjects->getConsoleObjects())
        if (std::strcmp(entry->getObjectName(), "objectTemplate") == 0 &&
            std::strcmp(entry->getFunctionName(), "seatInformation") == 0)
            seatBindings.push_back(static_cast<ConsoleObjectBaseImpl*>(entry));
    check(seatBindings.size() == 2, "both seatInformation registrations are visible");
    for (ConsoleObjectBaseImpl* seat : seatBindings)
    {
        pco->onQuery = [seat] {
            ConsoleConvertedArguments::setString(*seat, 1, "replaced parent");
            ConsoleConvertedArguments::setVec(*seat, 1, Vec3{9, 9, 9});
            ConsoleConvertedArguments::setVec(*seat, 2, Vec3{9, 9, 9});
        };
        std::string seatArgs[] = {"seat parent", "1/2/3", "0/0/0"};
        seat->execute(seatArgs, 3);
        pco->onQuery = {};
        check(pco->getSeatParent() == "seat parent" && pco->getSeatPosition().x == 1
              && pco->getSeatPosition().y == 2 && pco->getSeatPosition().z == 3
              && pco->getSeatTransformation().m[0] == 1 && pco->getSeatTransformation().m[5] == 1,
              "seatInformation owns name and vectors across template selection");
    }
    auto* exitBinding = static_cast<ConsoleObjectBaseImpl*>(row("ObjectTemplate", "setSoldierExitLocation"));
    pco->onQuery = [exitBinding] {
        ConsoleConvertedArguments::setVec(*exitBinding, 0, Vec3{9, 9, 9});
        ConsoleConvertedArguments::setVec(*exitBinding, 1, Vec3{9, 9, 9});
    };
    std::string exitArgs[] = {"4/5/6", "0/0/0"};
    exitBinding->execute(exitArgs, 2);
    pco->onQuery = {};
    check(pco->getSoldierExitPosition().x == 4 && pco->getSoldierExitPosition().y == 5
          && pco->getSoldierExitPosition().z == 6 && pco->getSoldierExitRotation().x == 0
          && pco->getSoldierExitRotation().y == 0 && pco->getSoldierExitRotation().z == 0,
          "exit-location binding snapshots both vectors before template selection");
    // ELF 0x0844381B..0x08443873 / 0x08443398..0x084433F0 format
    // the second min/max metadata read, including the trailing exclamation.
    std::string arityText;
    check(console->handleCommand("ObjectTemplate.seatInformation",arityText,static_cast<AccessType>(2)) == 2 &&
          arityText == "Too few arguments, the min no of arguments is 3!", "seatInformation minimum text");
    check(console->handleCommand("ObjectTemplate.seatInformation a b c d",arityText,static_cast<AccessType>(2)) == 2 &&
          arityText == "Too many arguments, the max no of arguments is 3!", "seatInformation maximum text");
    // ELF string 0x088DBD63; no exit callback is installed by this fixture.
    check(console->handleCommand("quit",arityText,static_cast<AccessType>(2)) == 0 &&
          arityText == "*** Game will exit! ***", "quit reply text");
    // ELF 0x08805120 / 0x08811B60 bind Object / Editor; dedicated PE
    // constructors 0x006D26B0 / 0x006D66E0 agree on those owners.
    check(!mainConsoleObjects->getConsoleObject("ObjectTemplate","listObjectsOfTemplate"),
          "instance-list binding belongs to Object and Editor");
    call("ObjectTemplate", "setToolTipType", {"TTHeavyTank"}); check(pco->getToolTipType() == 0, "tooltip full name");
    call("ObjectTemplate", "setToolTipType", {"M3GMC"}); check(pco->getToolTipType() == 21, "tooltip short name");
    const char* const tooltipNames[] = {"HeavyTank", "LightTank", "Artillery", "Apc", "ScoutCar", "Fighter",
        "DiveBomber", "Bomber", "AAGun", "StationaryMG", "Destroyer", "Battleship", "Carrier", "Submarine",
        "Lcvp", "DefGun", "BF110", "Mosquito", "ATGun", "ArmoredCar", "SturmGeschutz", "M3GMC"};
    for (int i = 0; i < 22; ++i)
    {
        call("ObjectTemplate", "setToolTipType", {tooltipNames[i]});
        check(pco->getToolTipType() == i, "tooltip short-name binding");
        call("ObjectTemplate", "setToolTipType", {std::string("TT") + tooltipNames[i]});
        check(pco->getToolTipType() == i, "tooltip full-name binding");
    }
    call("ObjectTemplate", "setToolTipType", {"unknown"}); check(pco->getToolTipType() == 22, "unknown tooltip sentinel");
    call("ObjectTemplate", "setToolTipType", {"heavyTank"}); check(pco->getToolTipType() == 22, "tooltip is case-sensitive");
    call("ObjectTemplate", "setToolTipType", {""}); check(pco->getToolTipType() == 22, "empty tooltip uses the reader fallback");
    call("ObjectTemplate", "setToolTipType", {"0"}); check(pco->getToolTipType() == 22, "tooltip has no numeric arm");
    check(row("ObjectTemplate", "setToolTipType")->getCategory() == 9, "tooltip Hud category");
    for (int i = -1; i < 4; ++i)
    {
        call("ObjectTemplate", "vehicleCameraShake", {std::to_string(i)});
        check(pco->getVehicleCameraShake() == i, "numeric camera shake");
    }
    call("ObjectTemplate", "vehicleCameraShake", {"cstexplosion"});
    check(pco->getVehicleCameraShake() == 0 && call("ObjectTemplate", "vehicleCameraShake") == "CstExplosion", "camera shake name and display");
    call("ObjectTemplate", "vehicleCameraShake", {"unknown"}); check(pco->getVehicleCameraShake() == 0, "unknown shake retains parsed value");
    check(row("ObjectTemplate", "vehicleCameraShake")->getCategory() == 15, "shake PlayerControlObject category");
    propertyMetadata("shakeFactor", 15, "float");
    auto* vehicle = new PlayerControlObject(pco);
    for (const char* value : {"4", "3", "1", "-0.5"})
    {
        call("ObjectTemplate", "shakeFactor", {value});
        check(vehicle->getShakeFactor() == std::stof(value)
              && std::stof(call("ObjectTemplate", "shakeFactor")) == std::stof(value),
              "shake factor reaches live vehicle reader");
    }

    propertyMetadata("seatPosition", 15, "Vec3"); propertyMetadata("seatRotation", 15, "Vec3");
#if !DEDICATED
    {
        // BF2.exe CRT84B53A/84B550 and converters528F46/529128: two adapters with separate storage.
        std::vector<ConsoleObjectBaseImpl*> seats;
        for (auto* binding : consoleBindingList("world.objTemplGame"))
            if (std::string(binding->getFunctionName()) == "seatInformation")
                seats.push_back(static_cast<ConsoleObjectBaseImpl*>(binding));
        check(seats.size() == 2, "retail registers two seat-information adapters");
        if (seats.size() != 2) std::abort();
        std::string firstArgs[] = {"firstSeat", "1/2/3", "0/0/0"};
        std::string secondArgs[] = {"secondSeat", "4/5/6", "0/0/0"};
        seats[0]->execute(firstArgs, 3); seats[1]->execute(secondArgs, 3);
        seats[0]->executeObjectMethod();
        check(pco->getSeatParent() == "firstSeat" && pco->getSeatPosition().x == 1 &&
              pco->getSeatPosition().y == 2 && pco->getSeatPosition().z == 3,
              "second adapter conversion leaves first adapter arguments intact");
    }
#endif
    call("ObjectTemplate", "seatPosition", {"1/2/3"});
    check(call("ObjectTemplate", "seatPosition") == "1/2/3", "seat position round trip");
    call("ObjectTemplate", "seatRotation", {"10/20/30"});
    check(call("ObjectTemplate", "seatPosition") == "1/2/3", "seat rotation retains translation");
    const std::string firstRotation = call("ObjectTemplate", "seatRotation");
    call("ObjectTemplate", "seatRotation", {"40/50/60"});
    check(call("ObjectTemplate", "seatRotation") == firstRotation, "seat rotation retains shipped first-call cache");
    auto* secondSeat = new Pco; secondSeat->setSeatRotation(Vec3{0, 0, 0});
    objectTemplateManager->setActiveObjectTemplate(secondSeat);
    check(call("ObjectTemplate", "seatRotation") == firstRotation, "seat rotation cache is shared across templates");
    objectTemplateManager->setActiveObjectTemplate(pco);
    call("ObjectTemplate", "seatPosition", {"-4/5/-6"});
    check(pco->getSeatPosition().x == -4 && pco->getSeatPosition().z == -6, "seat position reaches matrix");
    for (const char* name : {"listenerObstruction", "groundContactVolume", "damagedAmbientSoundLimit"})
    {
        propertyMetadata(name, 15, "float");
        for (const char* value : {"-1", "0", "0.45", "1", "2", "-0"})
        {
            check(call("ObjectTemplate", name, {value}).empty(), "sound setter has no return");
            const float input = std::stof(value);
            const float expected = input < 0 ? 0 : (input > 1 ? 1 : input);
            check(std::stof(call("ObjectTemplate", name)) == expected, "sound property clamps to unit interval");
        }
    }
    check(std::signbit(pco->m_groundContactVolume) && std::signbit(pco->m_damagedAmbientSoundLimit)
          && std::signbit(pco->getListenerObstruction()), "sound setters preserve negative zero");
    auto* rootVehicle = new Vehicle(pco);
    auto* retainedSound = new RetainedSound;
    ISound* savedNullSound = g_nullSound; g_nullSound = retainedSound;
    rootVehicle->initGroundContact();
    check(!rootVehicle->groundContact(), "zero ground volume does not allocate");
    pco->m_groundContactVolume = FLT_EPSILON;
    rootVehicle->initGroundContact();
    check(!rootVehicle->groundContact(), "epsilon ground volume does not allocate");
    pco->m_groundContactVolume = std::numeric_limits<float>::quiet_NaN();
    rootVehicle->initGroundContact();
    check(!rootVehicle->groundContact(), "unordered ground volume does not allocate");
    call("ObjectTemplate", "groundContactVolume", {"1"});
    setDedicated(true); rootVehicle->initGroundContact(); setDedicated(false);
    check(!rootVehicle->groundContact(), "runtime dedicated mode does not allocate");
    rootVehicle->attachTo(vehicle); rootVehicle->initGroundContact(); rootVehicle->attachTo(0);
    check(!rootVehicle->groundContact(), "child vehicle does not allocate ground sound");
    rootVehicle->initGroundContact();
    check(rootVehicle->groundContact() && retainedSound->retains == 1,
          "authored positive volume constructs ground carrier and retains null sound");
    g_nullSound = savedNullSound;
    call("ObjectTemplate", "listenerObstruction", {"0.45"});
    call("ObjectTemplate", "damagedAmbientSoundLimit", {"0.15"});
    check(pco->getListenerObstruction() == 0.45f && pco->m_damagedAmbientSoundLimit == 0.15f,
          "vehicle sound reader inputs receive authored settings");

    auto* zipline = new ZiplineTemplate; objectTemplateManager->setActiveObjectTemplate(zipline);
    for (const char* name : {"MaxZiplineLength", "EntryRadius", "collisionStartRadius", "heightOffset", "distanceCannotEnter"})
        propertyMetadata(name, 15, "float");
    // Use the content spellings through the real console, including its set-prefix aliases.
    std::ofstream("files/rope.con") << "ObjectTemplate.setMaxZiplineLength 75.0\n"
        "ObjectTemplate.setEntryRadius 3.0\nObjectTemplate.collisionStartRadius 1.5\n"
        "ObjectTemplate.heightOffset -1.0\nObjectTemplate.distanceCannotEnter 3.5\n";
    check(call("Console", "run", {"rope.con"}) == std::string(1, '\1'), "zipline content script opens");
    check(call("Console", "run", {"rope.con"}) == std::string(1,'\1'), "zipline content script opens");
    check(zipline->m_searchRadius == 75 && zipline->m_entryRadius == 3
          && zipline->m_collisionStartRadius == 1.5f && zipline->m_creationHeightOffset == -1
          && zipline->m_minZiplineLength == 3.5f, "zipline script reaches placement and entry inputs");
    check(call("ObjectTemplate", "MaxZiplineLength") == "75"
          && call("ObjectTemplate", "heightOffset") == "-1", "zipline getters read authored values");
    call("ObjectTemplate", "EntryRadius", {"2.25"});
    check(zipline->m_entryRadius == 2.25f && call("ObjectTemplate", "EntryRadius") == "2.25", "entry radius changes from its default");
    float* const riderHeight = Vars::getFloat("zipline-soldier-height", 1.49f);
    zipline->setZiplineSoldierHeight(2.5f);
    check(*riderHeight == 2.5f && zipline->m_ziplineSoldierHeight == 2.5f,
          "zipline height setter updates shared rider handle and template");
    auto* secondZipline = new ZiplineTemplate;
    secondZipline->setZiplineSoldierHeight(-1.0f);
    check(*riderHeight == -1 && secondZipline->m_ziplineSoldierHeight == -1
          && zipline->m_ziplineSoldierHeight == 2.5f, "height Vars is shared while template heights remain independent");
    auto* ziplineRope = new ZiplineRopeTemplate; objectTemplateManager->setActiveObjectTemplate(ziplineRope);
    propertyMetadata("ropeScaleFactor", 15, "float");
    call("ObjectTemplate", "ropeScaleFactor", {"0.985"});
    check(ziplineRope->m_lengthScale == 0.985f, "rope scale reaches link geometry input");
    check(!mainConsoleObjects->getConsoleObject("ObjectTemplate", "MaxZiplineLength"), "zipline selector excludes rope template");
    auto* grappling = new Grappling; objectTemplateManager->setActiveObjectTemplate(grappling);
    propertyMetadata("MaxRopeLength", 15, "float"); propertyMetadata("NumberOfLinks", 15, "int");
    std::ofstream("files/rope.con") << "ObjectTemplate.setMaxRopeLength 14.0\nObjectTemplate.setNumberOfLinks 26\n";
    call("Console", "run", {"rope.con"});
    check(grappling->length() == 14 && grappling->links() == 26, "grappling script reaches simulation dimensions");
    call("ObjectTemplate", "MaxRopeLength", {"18"});
    check(grappling->length() == 18 && call("ObjectTemplate", "MaxRopeLength") == "18"
          && call("ObjectTemplate", "NumberOfLinks") == "26", "rope length and integer count getters");

    auto* dynamic = new DynamicBundleTemplate; objectTemplateManager->setActiveObjectTemplate(dynamic);
    propertyMetadata("respawnDelay", 14, "float");
    check(call("ObjectTemplate", "respawnDelay") == "-1", "dynamic respawn default");
    call("ObjectTemplate", "respawnDelay", {"3600"});
    check(dynamic->respawnDelay == 3600 && call("ObjectTemplate", "respawnDelay") == "3600", "dynamic bundle respawn input");
    auto* windows = new DestroyableWindowsBundleTemplate; objectTemplateManager->setActiveObjectTemplate(windows);
    propertyMetadata("respawnDelay", 0, "float");
    call("ObjectTemplate", "respawnDelay", {"12.5"});
    check(windows->respawnDelay == 12.5f && call("ObjectTemplate", "respawnDelay") == "12.5", "window respawn input");
    auto* destroyable = new DestroyableObjectTemplate; objectTemplateManager->setActiveObjectTemplate(destroyable);
    call("ObjectTemplate", "respawnDelay", {"9"});
    check(destroyable->respawnDelay == 9 && dynamic->respawnDelay == 3600 && windows->respawnDelay == 12.5f,
          "respawn overloads select distinct template storage");
    objectTemplateManager->setActiveObjectTemplate(simple);
    for (const char* name : {"MaxZiplineLength", "EntryRadius", "collisionStartRadius", "heightOffset",
                             "distanceCannotEnter", "ropeScaleFactor", "MaxRopeLength", "NumberOfLinks", "shakeFactor", "respawnDelay",
                             "seatPosition", "seatRotation", "listenerObstruction", "groundContactVolume", "damagedAmbientSoundLimit"})
        check(!mainConsoleObjects->getConsoleObject("ObjectTemplate", name), "gameplay bindings reject unrelated templates");

    auto* zoom = new ToggleCameraCompTemplate;
    simple->setComponent(zoom->getInterfaceID(), static_cast<IObjectTemplateComponent*>(zoom));
    objectTemplateManager->setActiveObjectTemplate(simple);
    const char* views[] = {"CVMFirstPerson", "CVMInside", "CVMNose", "CVMChase", "CVMFrontChase", "CVMFlyBy", "CVMTrace", "CVMExternTrace"};
    for (const char* name : {"zoom.startCameraViewMode", "zoom.changeCameraViewMode"})
        for (int i = 0; i < 8; ++i)
        {
            call("ObjectTemplate", name, {views[i]}); check(call("ObjectTemplate", name) == views[i], "camera view name round trip");
            call("ObjectTemplate", name, {std::to_string(i)}); check(call("ObjectTemplate", name) == views[i], "camera view numeric round trip");
        }

    auto* sprite = new Sprite; sprite->setName("sprite");
    auto* descriptor = new geom::SaveDescriptor0;
    sprite->attach(descriptor); objectTemplateManager->setActiveObjectTemplate(sprite);
    for (const char* name : {"nearCullingEnable", "isStaticSystem"})
    {
        auto* binding = row("ObjectTemplate", name);
        check(binding->getAccess() == 2 && binding->getCategory() == 21 && binding->isDynamic(), "particle metadata");
        call("ObjectTemplate", name, {"1"}); check(call("ObjectTemplate", name) == "1", "particle flag true");
        call("ObjectTemplate", name, {"0"}); check(call("ObjectTemplate", name) == "0", "particle flag false");
        call("ObjectTemplate", name, {"1"});
    }
    check(descriptor->getNearCullingEnable(), "near flag reaches typed renderer descriptor slot");
    check(descriptor->getIsStaticSystem(), "static flag reaches typed renderer descriptor slot");
    particleReadRefusal<ParticleSystemEmitterTemplate>();
    particleReadRefusal<SpriteParticleSystemTemplate>();
    particleReadRefusal<MeshParticleSystemTemplate>();
    particleReadRefusal<TrailSystemTemplate>();
    particleReadRefusal<NonScreenAlignedParticleSystemTemplate>();
    particleLight<SpriteParticleSystemTemplate, geom::SaveDescriptor0>();
    particleLight<MeshParticleSystemTemplate, geom::SaveDescriptor1>();
    particleLight<TrailSystemTemplate, geom::SaveDescriptor2>();
    particleLight<NonScreenAlignedParticleSystemTemplate, geom::SaveDescriptor4>();
    auto* emitter = new ParticleSystemEmitterTemplate; objectTemplateManager->setActiveObjectTemplate(emitter);
    check(!mainConsoleObjects->getConsoleObject("ObjectTemplate", "LightAffectionFactor")
          && !mainConsoleObjects->getConsoleObject("ObjectTemplate", "isStaticSystem"), "sprite-base properties exclude emitters");
    objectTemplateManager->setActiveObjectTemplate(simple);
    check(!mainConsoleObjects->getConsoleObject("ObjectTemplate", "nearCullingEnable"), "near culling rejects non-sprites");
    check(!mainConsoleObjects->getConsoleObject("ObjectTemplate", "LightAffectionFactor"), "light affection rejects unrelated templates");
    objectTemplateManager->setActiveObjectTemplate(0);
    check(!mainConsoleObjects->getConsoleObject("ObjectTemplate", "NumberOfLinks")
          && !mainConsoleObjects->getConsoleObject("ObjectTemplate", "LightAffectionFactor"), "new bindings reject missing active template");
    objectTemplateManager->setActiveObjectTemplate(simple);

    objectTemplateManager->registerTemplateClass(10, "First"); objectTemplateManager->registerTemplateClass(20, "Second");
    check(call("ObjectTemplate", "listTemplateClasses") == "First\nSecond\n", "template class listing");
    playerManager->registerPlayerClass(10, "PlayerFirst");
    // The module-ownership check registered retail's Player class (ELF CID 0xC3EA),
    // which sorts after this fixture's id 10 in PlayerManager's class map.
    check(call("Player", "listPlayerClasses") == "PlayerFirst\nPlayer\n", "player class listing");
    call("Terrain", "refreshTerrainSampling");
    check(call("Editor", "getActiveObjectTemplate") == "simple", "active template proxy");
    check(call("Editor", "getActiveObject") == "NoObject", "null active object proxy");
    for (const char* name : {"getNameOfObjectInFocus", "identityRotateObjectInFocus", "buildDebugCollisionMeshes"})
    {
        auto* binding = declared("world.physics.collisionManager", name);
        check(!binding->isDynamic() && binding->getMinNoArgs() == 0 && binding->getMaxNoArgs() == 0
              && std::string(binding->getReturnType()) == "void", "collision command metadata");
        check(!binding->isActive(), "collision command rejects missing manager");
    }
    auto* physics = declared("world.physics", "listProperties");
    check(physics->isDynamic() && std::string(physics->getReturnType()) == "std::string"
          && !physics->isActive(), "physics listing metadata and singleton guard");
    check(!mainConsoleObjects->getConsoleObject("Object", "setAsSkyLight")
          && !mainConsoleObjects->getConsoleObject("Object", "getLightSourceMask"), "object inspection requires an active object");
    check(!mainConsoleObjects->getConsoleObject("Object", "addAbsolutePoint"), "area editing needs an active object");
    auto* bundle = new SelectingTemplate<BundleTemplate>;
    bundle->setName("bundle"); objectTemplateManager->setActiveObjectTemplate(bundle);
    auto* childQuery = row("ObjectTemplate", "getTemplate");
    // ELF ConsoleClass186/195/196: defaults 0x0866EFB4, category 14.
    check(childQuery->getAccess() == 2 && childQuery->getCategory() == 14 && childQuery->isDynamic()
          && childQuery->getMinNoArgs() == 0 && childQuery->getMaxNoArgs() == 1
          && std::string(childQuery->getReturnType()) == "std::string", "child query metadata");
    check(call("ObjectTemplate", "getTemplate").empty(), "empty bundle child query");
    bundle->addTemplate("first"); bundle->addTemplate("second");
    bundle->setPosition(Vec3{1, -2, 3.5f}, 0);
    bundle->setPosition(Vec3{4, 5, -6}, 1);
    bundle->setRotation(Vec3{12, 23, 34}, 0);
    bundle->setRotation(Vec3{-11, 22, -33}, 1);
    for (const char* name : {"getPosition", "getRotation"})
    {
        auto* query = row("ObjectTemplate", name);
        check(query->getAccess() == 2 && query->getCategory() == 14 && query->isDynamic()
              && !query->isSetGet() && !query->hasRange() && query->getMinNoArgs() == 0
              && query->getMaxNoArgs() == 1 && std::string(query->getArgType(0)) == "int"
              && std::string(query->getReturnType()) == "Math::Vec3", "bundle vector query metadata");
        for (const char* index : {"0", "1"})
        {
            Vec3 parsed;
            std::istringstream input(call("ObjectTemplate", name, {index})); input >> parsed;
            const Vec3 expected = std::string(name) == "getPosition" ? bundle->getPosition(std::stoi(index))
                : bundle->getRotation(std::stoi(index));
            check(std::fabs(parsed.x - expected.x) < 0.001f && std::fabs(parsed.y - expected.y) < 0.001f
                  && std::fabs(parsed.z - expected.z) < 0.001f, "bundle indexed vector result");
        }
        check(call("ObjectTemplate", name) == call("ObjectTemplate", name, {"1"}), "omitted index follows child selection");
        for (const char* index : {"-1", "2"})
        {
            Vec3 parsed;
            std::istringstream input(call("ObjectTemplate", name, {index})); input >> parsed;
            check(parsed.x == 0 && parsed.y == 0 && parsed.z == 0, "invalid vector index returns zero");
        }
    }
    check(call("ObjectTemplate", "getTemplate") == "second", "child query follows addTemplate selection");
    check(call("ObjectTemplate", "getTemplate", {"0"}) == "first", "explicit child index");
    check(call("ObjectTemplate", "getTemplate") == "second", "explicit query does not change selection");
    bundle->setActiveTemplate(0);
    check(call("ObjectTemplate", "getPosition") == "1/-2/3.5"
          && call("ObjectTemplate", "getRotation") == call("ObjectTemplate", "getRotation", {"0"}), "vector query follows setActiveTemplate");
    check(call("ObjectTemplate", "getTemplate") == "first", "child query follows setActiveTemplate selection");
    check(call("ObjectTemplate", "getTemplate", {"-1"}).empty()
          && call("ObjectTemplate", "getTemplate", {"2"}).empty(), "invalid child indices return empty text");
    // ELF 0x08686900/0x08686EA0 reads the omitted index after selection; both PEs read it first.
    for (const char* name : {"setPosition", "setRotation"})
    {
        auto* binding = static_cast<ConsoleObjectBaseImpl*>(row("ObjectTemplate", name));
        for (int count : {1, 2})
        {
            bundle->setActiveTemplate(0);
            bundle->setPosition(Vec3{0, 0, 0}, 0); bundle->setPosition(Vec3{0, 0, 0}, 1);
            bundle->setRotation(Vec3{0, 0, 0}, 0); bundle->setRotation(Vec3{0, 0, 0}, 1);
            bundle->onQuery = [bundle, binding] {
                bundle->setActiveTemplate(1);
                ConsoleConvertedArguments::setVec(*binding, 0, Vec3{70, 80, 90});
            };
            std::string arguments[] = {"10/20/30", "0"};
            binding->execute(arguments, count);
            bundle->onQuery = {};
#if !DEDICATED || defined(_WIN32)
            const int expectedIndex = 0;
#else
            const int expectedIndex = count == 1 ? 1 : 0;
#endif
            const bool rotation = std::strcmp(name, "setRotation") == 0;
            const Vec3 actual = rotation ? bundle->getRotation(expectedIndex) : bundle->getPosition(expectedIndex);
            const Vec3 untouched = rotation ? bundle->getRotation(1 - expectedIndex) : bundle->getPosition(1 - expectedIndex);
            check(std::fabs(actual.x - 10) < 0.001f && std::fabs(actual.y - 20) < 0.001f
                  && std::fabs(actual.z - 30) < 0.001f && untouched.x == 0 && untouched.y == 0 && untouched.z == 0
                  && !binding->hasReturnValue(), "bundle setter snapshots its vector and selects the image's default index");
        }
    }
    objectTemplateManager->setActiveObjectTemplate(simple);
    check(!mainConsoleObjects->getConsoleObject("ObjectTemplate", "getTemplate"), "child query rejects simple template");
    check(!mainConsoleObjects->getConsoleObject("ObjectTemplate", "getPosition")
          && !mainConsoleObjects->getConsoleObject("ObjectTemplate", "getRotation"), "vector query rejects simple template");
    auto* engine = new EngineTemplate;
    engine->setName("engine"); objectTemplateManager->setActiveObjectTemplate(engine);
    for (const auto& value : std::vector<std::pair<const char*, float>>{
             {"-2", 0.1f}, {"0", 0.1f}, {"0.099", 0.1f}, {"0.1", 0.1f}, {"60", 60.0f}})
    {
        check(call("ObjectTemplate", "torque", {value.first}).empty()
              && engine->m_torque == value.second, "torque console enforces its minimum");
        check(std::fabs(std::stof(call("ObjectTemplate", "torque")) - value.second) < 0.000001f,
              "torque GET reads the stored value");
    }
    auto* torque = static_cast<ConsoleObjectBaseImpl*>(row("ObjectTemplate", "torque"));
    call("ObjectTemplate", "torque", {"1"});
    ConsoleConvertedArguments::setFloat(*torque, std::numeric_limits<float>::quiet_NaN());
    torque->executeObjectMethod();
    check(std::isnan(engine->m_torque), "torque console retains NaN");
    auto* heat = row("ObjectTemplate", "getHeatBarType");
    check(heat->getAccess() == 2 && heat->getCategory() == 1 && !heat->isDynamic()
          && heat->getMinNoArgs() == 0 && heat->getMaxNoArgs() == 0
          && std::string(heat->getReturnType()) == "int", "heat command metadata");
    check(call("ObjectTemplate", "getHeatBarType").empty() && !heat->hasReturnValue(), "retail heat command publishes no result");
    // numberOfGears clamps on SET to 1..5 (ELF ConsoleClass60 executor 0x8785FD0); GET reads back.
    for (const auto& gears : std::vector<std::pair<const char*, const char*>>{
             {"3", "3"}, {"0", "1"}, {"-4", "1"}, {"1", "1"}, {"5", "5"}, {"6", "5"}, {"40", "5"}})
    {
        check(call("ObjectTemplate", "numberOfGears", {gears.first}).empty(), "numberOfGears SET has no result");
        check(call("ObjectTemplate", "numberOfGears") == gears.second, "numberOfGears SET clamps to 1..5");
    }
    // accumulate is a bool command over the float accessor pair (ELF 0x878A0F0), remoteEngineInput
    // an int command that stores the clamped number (ELF 0x8793340).
    check(std::string(row("ObjectTemplate", "accumulate")->getArgType(0)) == "bool"
          && std::string(row("ObjectTemplate", "remoteEngineInput")->getArgType(0)) == "int",
          "engine input argument types");
    call("ObjectTemplate", "accumulate", {"1"});
    check(engine->getAccumulate() == 1.0f && call("ObjectTemplate", "accumulate") == "1", "accumulate 1 sets the flag");
    call("ObjectTemplate", "accumulate", {"0.5"});
    check(engine->getAccumulate() == 0.0f && call("ObjectTemplate", "accumulate") == "0",
          "accumulate reads a bool, so 0.5 clears the flag");
    call("ObjectTemplate", "remoteEngineInput", {"3"});
    check(call("ObjectTemplate", "remoteEngineInput") == "3", "remoteEngineInput answers the number");
    call("ObjectTemplate", "remoteEngineInput", {"PIFire"});
    check(call("ObjectTemplate", "remoteEngineInput") == "3", "remoteEngineInput reads no input names");
    call("ObjectTemplate", "remoteEngineInput", {"90"});
    check(call("ObjectTemplate", "remoteEngineInput") == "64", "remoteEngineInput clamps to 64");
    objectTemplateManager->setActiveObjectTemplate(simple);
    check(!mainConsoleObjects->getConsoleObject("ObjectTemplate", "getHeatBarType"), "heat command rejects non-engine template");

    auto* lightTemplate = new LightSourceTemplate;
    auto* light = new SkyLight(lightTemplate);
    objectManager->setActiveObject(light);
    light->m_lightDirty = false;
    call("Object", "attenuationRange1", {"7.5"});
    check(!light->m_lightDirty && call("Object", "attenuationRange1") == "7.5",
          "first attenuation range stores its value without dirtying the light");
    call("Object", "attenuationRange2", {"13.5"});
    check(light->m_lightDirty && call("Object", "attenuationRange2") == "13.5",
          "second attenuation range stores its value and dirties the light");
    const bool savedLightDebug = debugOn[DEBUGTYPE_6];
    debugOn[DEBUGTYPE_6] = false;
    for (const char* name : {"attenuationRange1", "attenuationRange2", "coneAngle1", "coneAngle2", "fov"})
    {
        const unsigned reads = light->nameReads;
        call("Object", name, {"200"});
        check(light->nameReads == reads + 1,
              "light cap diagnostic queries the object's virtual name once");
        check(call("Object", name) == (std::string(name).find("attenuation") == 0 ? "100" : "180"),
              "suppressed light cap diagnostic stores the upper bound");
    }
    debugOn[DEBUGTYPE_6] = savedLightDebug;
    auto* direction = static_cast<ConsoleObjectBaseImpl*>(row("Object", "direction"));
    std::string directionInput = "0/1/0";
    direction->execute(&directionInput, 1);
    ConsoleConvertedArguments::setFloat(*direction, std::numeric_limits<float>::quiet_NaN());
    light->m_lightDirty = light->m_absoluteDirectionDirty = false;
    direction->executeObjectMethod();
    const Vec3& invalidDirection = light->getDirection();
    check(std::isnan(invalidDirection.x) && std::isnan(invalidDirection.y) && std::isnan(invalidDirection.z),
          "light direction normalizes an unordered vector instead of retaining finite components");
    check(light->m_lightDirty && light->m_absoluteDirectionDirty,
          "unordered light direction dirties the light and absolute direction");
    call("Object", "direction", {"3/4/0"});
    check(std::fabs(light->getDirection().x - 0.6f) < 0.000001f
          && std::fabs(light->getDirection().y - 0.8f) < 0.000001f && light->getDirection().z == 0,
          "light direction normalizes a finite vector");
#if defined(BF2X87_CLIENT_FLOAT)
    // PE 0x004639BC..0x004639CC adds X squared, Y squared, then Z squared.
    // At binary32 precision that sum is 16777220; reversing the order gives 16777218.
    call("Object", "direction", {"4096/1.1/1.1"});
    check(light->getDirection().x == 0.99999988079071044921875f,
          "light direction preserves the squared-component addition order");
#endif
    call("Object", "direction", {"1e30/0/0"});
#if DEDICATED && !defined(_WIN32)
    check(std::fabs(light->getDirection().x - 1.0f) < 0.000001f
          && light->getDirection().y == 0 && light->getDirection().z == 0,
          "ELF extended squared length normalizes a large finite vector");
#else
    check(light->getDirection().x == 0 && light->getDirection().y == 0 && light->getDirection().z == 0,
          "client or PE binary32 squared length overflows and normalizes to zero");
#endif
    auto* sky = row("Object", "setAsSkyLight");
    check(sky->getAccess() == 2 && sky->getCategory() == 0 && !sky->isDynamic()
          && sky->getMinNoArgs() == 0 && sky->getMaxNoArgs() == 0
          && std::string(sky->getReturnType()) == "void", "sky command metadata");
    check(call("Object", "setAsSkyLight").empty() && light->selections == 1, "sky command dispatches typed light virtual");
    check(!mainConsoleObjects->getConsoleObject("Object", "addAbsolutePoint"), "area command rejects light template");
    auto* areaTemplate = new AreaObjectTemplate;
    areaTemplate->setTriggerRadius(2);
    auto* area = new AreaObject(areaTemplate);
    area->setAbsolutePosition(Vec3{4, 7, -9});
    objectManager->setActiveObject(area);
    check(!mainConsoleObjects->getConsoleObject("Object", "setAsSkyLight"), "sky command rejects non-light runtime class");
    auto* areaCommand = row("Object", "addAbsolutePoint");
    check(areaCommand->getAccess() == 2 && areaCommand->getCategory() == 0 && !areaCommand->isDynamic()
          && areaCommand->getMinNoArgs() == 0 && areaCommand->getMaxNoArgs() == 0
          && std::string(areaCommand->getReturnType()) == "void", "area command metadata");
    call("Object", "addAbsolutePoint");
    check(areaTemplate->m_linePoints.size() == 1 && areaTemplate->m_linePoints[0].x == -4
          && areaTemplate->m_linePoints[0].y == 9, "area command appends negative absolute x/z");
    auto* arrowTemplate = new ArrowTemplate;
    arrowTemplate->area = area; templates->directionArrow = arrowTemplate;
    call("Object", "addAbsolutePoint");
    check(areaTemplate->m_linePoints.size() == 2 && arrowCalls == std::vector<int>({0, 1, 2}),
          "area marker creation, initialization and position order");
    check(arrowTemplate->arrow->position.x == 6 && arrowTemplate->arrow->position.y == 11
          && arrowTemplate->arrow->position.z == 21, "area marker resamples position after init");
    objectManager->setActiveObject(0);
    check(!mainConsoleObjects->getConsoleObject("HeightmapCluster", "compileWaterMeshesIntoHeightmap"), "water bake requires a cluster");

    game = new ConsoleGameProbe;
    spawnManager = new SpawnManager;
    auto* squads = new SquadManager; squadManager = squads;
    for (const char* name : {"firstCommanderSelectDelay", "commanderSelectDelay"})
        check(!mainConsoleObjects->getConsoleObject("LocalPlayer", name), "election delays unavailable with absent server setting");
    settings->boolSet("GSIsServer", true);
    check(call("LocalPlayer", "firstCommanderSelectDelay") == "15"
          && call("LocalPlayer", "commanderSelectDelay") == "10", "election delay defaults");
    for (const char* name : {"firstCommanderSelectDelay", "commanderSelectDelay"})
    {
        auto* binding = row("LocalPlayer", name);
        check(binding->getAccess() == 2 && binding->getCategory() == 0 && binding->isDynamic()
              && binding->isSetGet() && !binding->hasRange() && binding->getMinNoArgs() == 0
              && binding->getMaxNoArgs() == 1 && std::string(binding->getReturnType()) == "float", "election delay metadata");
        for (const char* value : {"-2", "0", "3.5", "80"})
        {
            check(call("LocalPlayer", name, {value}).empty(), "election setter has no return");
            check(std::stof(call("LocalPlayer", name)) == std::stof(value), "election delay raw round trip");
        }
    }
    check(squads->getFirstCommanderSelectDelay() == 80 && squads->getCommanderSelectDelay() == 80,
          "election readers see authored settings");
    settings->boolSet("GSIsServer", false);
    check(!mainConsoleObjects->getConsoleObject("LocalPlayer", "firstCommanderSelectDelay"), "client setting hides election delays");
    settings->boolSet("GSIsServer", true); squadManager = 0;
    check(!mainConsoleObjects->getConsoleObject("LocalPlayer", "commanderSelectDelay"), "missing squad manager hides election delays");

    auto* spawnerTemplate = new ObjectSpawnerTemplate;
    auto* spawner = new Spawner(spawnerTemplate);
    objectManager->setActiveObject(spawner);
    auto* teamBinding = row("Object", "setTeam");
    check(teamBinding->getAccess() == 2 && teamBinding->getCategory() == 0 && !teamBinding->isDynamic()
          && !teamBinding->isSetGet() && teamBinding->getMinNoArgs() == 1 && teamBinding->getMaxNoArgs() == 1
          && std::string(teamBinding->getReturnType()) == "void", "live spawner team method metadata");
    call("Object", "team", {"1"});
    check(call("Object", "setTeam", {"2"}).empty() && spawner->writes == 1 && spawner->liveTeam == 2,
          "spawner method dispatches through typed secondary interface");
    check(call("Object", "team") == "1", "setTeam and team select distinct operations");
    objectManager->setActiveObject(vehicle);
    check(!mainConsoleObjects->getConsoleObject("Object", "setTeam"), "setTeam rejects non-spawner active object");
    objectManager->setActiveObject(0);
    check(!mainConsoleObjects->getConsoleObject("Object", "setTeam"), "setTeam rejects missing active object");

    // Combat-area vehicle categories go through VehicleCategory's reader (ELF ConsoleClass315/316
    // parsers 0x854F510 / 0x854FA70 call 0x857CE60): names, short names and one-digit numbers.
    const auto landCategory = static_cast<world::VehicleCategory>(0);
    const auto seaCategory = static_cast<world::VehicleCategory>(1);
    const auto airCategory = static_cast<world::VehicleCategory>(2);
    const auto helicopterCategory = static_cast<world::VehicleCategory>(3);
    const auto noVehicleCategory = static_cast<world::VehicleCategory>(4);
    auto* combatAreas = new CombatAreaManager;
    check(call("CombatAreaManager", "addVehicleDamage", {"VCAir", "7"}).empty()
          && combatAreas->m_vehicleDamage.count(airCategory) && combatAreas->m_vehicleDamage[airCategory] == 7.0f,
          "addVehicleDamage reads VCAir as category 2");
    call("CombatAreaManager", "addVehicleDamage", {"VCHelicopter", "9"});
    call("CombatAreaManager", "addVehicleDamage", {"Land", "3"});
    call("CombatAreaManager", "addVehicleDamage", {"1", "4"});
    check(combatAreas->m_vehicleDamage.count(helicopterCategory) && combatAreas->m_vehicleDamage[helicopterCategory] == 9.0f
          && combatAreas->m_vehicleDamage.count(landCategory) && combatAreas->m_vehicleDamage[landCategory] == 3.0f
          && combatAreas->m_vehicleDamage.count(seaCategory) && combatAreas->m_vehicleDamage[seaCategory] == 4.0f,
          "addVehicleDamage reads names, short names and digits");
    call("CombatAreaManager", "addVehicleDamage", {"Tank", "5"});
    check(combatAreas->m_vehicleDamage.count(noVehicleCategory) && combatAreas->m_vehicleDamage[noVehicleCategory] == 5.0f,
          "addVehicleDamage maps an unknown name to VCNoVehicleCategory");
    check(call("CombatAreaManager", "addVehicleTimer", {"VCHelicopter", "4"}).empty()
          && combatAreas->m_vehicleTimers.count(helicopterCategory) && combatAreas->m_vehicleTimers[helicopterCategory] == 4.0f
          && combatAreas->m_vehicleTimers[landCategory] == 10.0f && combatAreas->m_vehicleTimers[airCategory] == 10.0f,
          "addVehicleTimer reads VCHelicopter as category 3");
    check(std::string(row("CombatAreaManager", "addVehicleDamage")->getArgType(0)) == "world::VehicleCategory"
          && std::string(row("CombatAreaManager", "addVehicleTimer")->getArgType(0)) == "world::VehicleCategory",
          "combat-area category argument metadata");

    bindingShapeChecks();
    templateSetterChecks();
    gameInputReaderChecks();
    controlCoefficientChecks();
    std::remove("files/script.con"); std::remove("files/source.txt"); std::remove("files/rope.con");
    std::printf("console bindings: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
#endif
