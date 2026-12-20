// [TEMP] [CHOSEN, not recovered] Match the fixture's supported image and platform.
#if !defined(_WIN32)
// [TEMP] [CHOSEN, not recovered] Synthetic curves, script lists and renderer inputs.
// Uses the production dedicated bodies without game startup, files, sockets or content.
#include "Core/Ids.h"
#include "Core/RandomSample.h"
#include "Core/ClassManager.h"
#include "Core/EventManager.h"
#include "Animation/BoneAnimation/AnimationSystem.h"
#include "Game/Objects/Base/SimpleSoundTemplate.h"
#include "Game/Objects/EngineTemplate.h"
#include "Game/Objects/Fx/ParticleTemplate.h"
#include "Game/Objects/Fx/ParticleSystemBase.h"
#include "Game/Objects/Fx/ParticleSystemTemplates.h"
#include "Game/Objects/Fx/EffectBundle.h"
#include "Game/Objects/Fx/EffectBundleTemplate.h"
#include "Game/Objects/Fx/EditableEnvMapObject.h"
#include "Game/Objects/Fx/EffectBundleTemplate.h"
#include "Game/Objects/Game/PlayerControlObject.h"
#include "Game/Objects/Game/TurnableRemoteControlledObject.h"
#include "Game/Objects/RemoteControlledObjectTemplate.h"
#include "Game/Objects/GameLogicComp/ArmorGLComp.h"
#include "Game/Objects/GameLogicComp/ArmorGLCompTemplate.h"
#include "Game/Objects/Visual/LightSource.h"
#include "Game/Objects/Visual/LightSourceTemplate.h"
#include "Game/Objects/ObjectLayoutAccess.h"
#include "Game/Objects/Game/EngineBase.h"
#include "Game/Objects/Game/SoldierTemplate.h"
#include "Game/Objects/Game/KitTemplate.h"
#include "Game/Objects/CameraTemplate.h"
#include "Game/Objects/Base/Camera.h"
#include "Game/Objects/ThrownFireCompTemplate.h"
#include "Game/Objects/Weapons/FireComponents/FireComp.h"
#include "Game/Objects/Weapons/FireComponents/ExplosivesFireComp.h"
#include "Game/Objects/Weapons/RecoilComponents/WeaponBasedRecoilComp.h"
#include "Game/Objects/ExplosivesFireCompTemplate.h"
#include "Game/Objects/Weapons/GenericFireArm.h"
#include "Game/Objects/GenericFireArmTemplate.h"
#include "Game/Objects/ObjectSpawnerTemplate.h"
#include "Game/Objects/Game/ObjectSpawner.h"
#include "Game/Objects/Game/ControlPoint.h"
#include "Game/Objects/Networkables/ControlPointNetworkable.h"
#include "Game/Objects/Networkables/Networkables.h"
#include "Game/Objects/Game/TargetObject.h"
#include "Game/GameLogic/Player.h"
#include "Game/GameLogic/SpawnSystem/SpawnGroup.h"
#include "Game/GameLogic/ScoreSystem/ScoreManager.h"
#include "Core/SettingsRepostitory.h"
#include "Game/IGame.h"
#include "Game/MapInfo.h"
#include "Game/Objects/GrapplingHookRopeTemplate.h"
#include "Game/Objects/Game/SupplyDepot.h"
#include "Game/Objects/Weapons/AmmoComponents/ReplenishingAmmoComp.h"
#include "Core/System.h"
// [TEMP] Expose constructor fields without adding production accessors.
// Its base and standard-library headers have already been included normally.
#define private public
#include "Game/Objects/Game/DropVehicle.h"
#include "Game/Objects/Game/GrapplingHookRopeContainer.h"
#include "Game/Objects/Game/OverheadCamera.h"
#include "Game/Objects/Game/UAVVehicle.h"
#include "Game/Objects/Weapons/RecoilComponents/SoldierBasedRecoilComp.h"
#include "Game/Objects/Weapons/FireComponents/ThrownFireComp.h"
#undef private
#include "Game/Objects/TemplateLeaves.h"
#include "Game/Objects/Projectiles/ProjectileCompTemplates.h"
#include "Geom/ParticleSystem/ParticleSystemManager.h"
#include "IO/Stream/IStream.h"
#include "Physics/CollisionMeshTemplate.h"
#include "Physics/Heightmap.h"
#include "Physics/ResponsePhysicsManager.h"
#include "Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "Scene/Object/ObjectManager.h"
#include "Scene/Object/BinTreeCuller.h"
#include "Scene/Object/QuadTreeCuller.h"
#include "retail_seams/collision_culler.h"
#include "Platform/X87Compat.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <csignal>
#include <execinfo.h>
#include <unistd.h>

namespace {
// [TEMP] Intercept only the expected record array while its real init runs.
// A 0x01 fill keeps bool representations valid while every checked field is nonzero.
std::size_t poisonedArraySize = 0;
void* poisonedArray = nullptr;
unsigned int poisonedArrayCount = 0;
}

void* operator new[](std::size_t size)
{
    void* storage = std::malloc(size ? size : 1);
    if (!storage) throw std::bad_alloc();
    if (poisonedArraySize && size == poisonedArraySize)
    {
        std::memset(storage, 0x01, size);
        poisonedArray = storage;
        ++poisonedArrayCount;
    }
    return storage;
}

void operator delete[](void* storage) noexcept { std::free(storage); }

namespace dice { namespace hfe { extern ClassManager* classManager; } }
namespace dice { namespace hfe { bf2x87::Real randomNormalExtended(Random& random); } }
namespace dice { namespace hfe { namespace world { extern ResponsePhysicsManager* responsePhysicsManager; } } }
using namespace dice::hfe;
using namespace dice::hfe::world;
int checkTailParticles();
namespace {
int checks = 0, failures = 0;
void check(bool condition, const char* text)
{
    ++checks;
    if (!condition) { ++failures; std::fprintf(stderr, "FAIL %s\n", text); }
}
struct PoisonRecordAllocation
{
    explicit PoisonRecordAllocation(std::size_t size)
    {
        poisonedArraySize = size;
        poisonedArray = nullptr;
        poisonedArrayCount = 0;
    }
    void verify(void* records)
    {
        check(poisonedArrayCount == 1 && poisonedArray == records,
              "the real record array was poisoned before initialization");
        poisonedArraySize = 0;
    }
    ~PoisonRecordAllocation() { poisonedArraySize = 0; }
};
struct Sink : io::IStream
{
    std::string text;
    unsigned int writes = 0;
    bool shortWrite = false;
    void addRef() override {}
    int getRef() override { return 1; }
    int release() override { return 1; }
    void* queryInterface(unsigned int) const override { return 0; }
    unsigned int read(void*, unsigned int) override { std::abort(); }
    unsigned int write(const void* data, unsigned int size) override
    {
        ++writes;
        const unsigned int count = shortWrite && size ? size - 1 : size;
        text.append(static_cast<const char*>(data), count);
        return count;
    }
    int skip(unsigned int) override { std::abort(); }
    int getAvailableBytes() override { return 0; }
    io::IStream* clone() override { std::abort(); }
    bool canRead() override { return false; }
    bool canWrite() override { return true; }
};
struct Paths : ObjectTemplateManager
{
    std::string file = "Objects/test/Object.con";
    mutable unsigned int lookups = 0;
    const std::string& getWorkingFolderAndFile(const std::string& name) const override
    { check(name == "test", "sound writer forwards template name"); ++lookups; return file; }
};
struct Scripts : SimpleSoundTemplate
{
    void add(const std::string& name) { m_soundScripts.push_back(name); }
    unsigned int count() const { return static_cast<unsigned int>(m_soundScripts.size()); }
};
struct EngineCurves : EngineTemplate
{
    using EngineTemplate::m_distributionA;
    using EngineTemplate::m_distributionB;
    using EngineTemplate::m_noPropellerEffectAtSpeed;
    using EngineTemplate::m_newCar2WheelInertia;
};
struct EngineDefaults : EngineBase
{
    explicit EngineDefaults(const EngineTemplate* definition) : EngineBase(definition) {}
    ~EngineDefaults()
    {
        // [TEMP] Constructor-only teardown, as for RopeDefaults below.
        m_parent = this;
        m_isObjectDestroyed = true;
    }
    using EngineBase::m_float1F4;
    using RotationalBundle::m_inputOwner;
};
struct ControlPointDefaults : ControlPoint
{
    explicit ControlPointDefaults(const ControlPointTemplate* definition) : ControlPoint(definition) {}
    void noFlagTemplates()
    {
        // [TEMP] Model addFlags resolving no templates, before its final setFlag call.
        for (IObject*& flag : m_flagObjects) flag = 0;
    }
    ~ControlPointDefaults()
    {
        // [TEMP] Same constructor-only teardown as EngineDefaults; no world init.
        m_parent = this;
        m_isObjectDestroyed = true;
    }
};
struct CaptureBaseline : ControlPointNetworkable
{
    int initialCaptureState() const { return m_baselines[0].capturingState; }
};
struct ReplicationPlayer : dice::hfe::Player
{
    ReplicationPlayer() : dice::hfe::Player(-1, 0) {}
    using dice::hfe::Player::m_netUpdateBuffer;
    bool commanderFieldsZero() const
    {
        return !m_fieldF8 && !m_fieldF9 && !m_fieldFA &&
               m_fieldFC == 0 && m_field100 == 0 && m_field104 == 0;
    }
};
struct ReplicationGroup : SpawnGroup
{
    using SpawnGroup::BaseLine;
    using SpawnGroup::m_baselines;
};
struct ReplicationScores : ScoreManager
{
    using ScoreManager::m_scoreBuffer;
};
struct TargetDefaults : TargetObject
{
    using TargetObject::TargetObject;
    ~TargetDefaults()
    {
        // [TEMP] Constructor-only teardown, with no target registration or queued messages.
        m_parent = this;
        m_isObjectDestroyed = true;
    }
};
struct PcoDefaults : PlayerControlObject
{
    explicit PcoDefaults(const PlayerControlObjectTemplate* definition) : PlayerControlObject(definition) {}
    ~PcoDefaults()
    {
        // [TEMP] Same constructor-only teardown as EngineDefaults.
        m_ownCameras.clear();
        m_parent = this;
        m_isObjectDestroyed = true;
    }
    using PlayerControlObject::_dword16C;
    using PlayerControlObject::m_activeCamera;
    using PlayerControlObject::m_ownCameras;
    using PlayerControlObject::m_unmannedInput;
    using PlayerControlObject::m_giveUnmannedInput;
    using PlayerControlObject::m_unresolved291;
    int selected = -1;
    void setActiveCamera(int id) override { selected = id; }
};
struct OverheadDefaults : OverheadCamera
{
    explicit OverheadDefaults(const OverheadCameraTemplate* definition) : OverheadCamera(definition) {}
    ~OverheadDefaults()
    {
        // [TEMP] Constructor-only teardown; no game registration occurred.
        m_parent = this;
        m_isObjectDestroyed = true;
    }
};
struct TurnableDefinition : TurnableRemoteControlledObjectTemplate
{
    using RemoteControlledObjectTemplate::rcType;
};
struct TurnableDefaults : TurnableRemoteControlledObject
{
    using TurnableRemoteControlledObject::TurnableRemoteControlledObject;
    using TurnableRemoteControlledObject::m_projectionAxis;
    using TurnableRemoteControlledObject::m_rotationAxis;
    using TurnableRemoteControlledObject::m_fixedAxis;
    void owner(IObject* object) { m_owner = object; }
    ~TurnableDefaults()
    {
        // [TEMP] Constructor-only teardown; no world registration occurred.
        m_parent = this;
        m_isObjectDestroyed = true;
    }
};
struct ArmorDefaults : ArmorGLComp
{
    using ArmorGLComp::ArmorGLComp;
    using ArmorGLComp::m_dword22C;
    using ArmorGLComp::m_dword230;
    using ArmorGLComp::m_byte25C;
    using ArmorGLComp::m_lastHitTimeout;
};
struct UavDefaults : UAVVehicle
{
    using UAVVehicle::UAVVehicle;
    ~UavDefaults()
    {
        // [TEMP] Same constructor-only teardown as EngineDefaults; no world registration.
        m_parent = this;
        m_isObjectDestroyed = true;
    }
};
struct DropDefaults : DropVehicle
{
    using DropVehicle::DropVehicle;
    using DropVehicle::m_vehicle;
    using DropVehicle::m_stationaryTime;
    ~DropDefaults()
    {
        // [TEMP] Same constructor-only teardown as EngineDefaults.
        m_parent = this;
        m_isObjectDestroyed = true;
    }
};
struct SpawnerDefaults : ObjectSpawner
{
    using ObjectSpawner::ObjectSpawner;
    using ObjectSpawner::m_spawnDelay;
    ~SpawnerDefaults()
    {
        // [TEMP] Same constructor-only teardown as EngineDefaults.
        m_parent = this;
        m_isObjectDestroyed = true;
    }
};
// [TEMP] Same complete typed IGame observer pattern as client_event_dispatch_runtime.
// The supported query selects client construction and position queries without server setup.
struct ConstructorGame : IGame
{
    void* queryInterface(unsigned int iid) const override
    {
        check(iid == IID_IGameServer, "construction and position queries use the server interface");
        return 0;
    }
#define UNUSED_GAME(ret, name, args, qualifier) ret name args qualifier override { std::abort(); }
    UNUSED_GAME(void, addRef, (), )
    UNUSED_GAME(int, getRef, (), )
    UNUSED_GAME(int, release, (), )
    UNUSED_GAME(bool, init, (), )
    UNUSED_GAME(void, shutdown, (), )
    UNUSED_GAME(bool, load, (), )
    UNUSED_GAME(bool, loadPath, (const std::string&), )
    UNUSED_GAME(bool, unload, (), )
    UNUSED_GAME(StatsMonitor*, getStatsMonitor, (), const)
    UNUSED_GAME(bool, update, (int, float), )
    UNUSED_GAME(bool, say, (const std::string&), )
    UNUSED_GAME(TargetChannel, getCurrentChannel, (), )
    UNUSED_GAME(void, setCurrentChannel, (TargetChannel), )
    UNUSED_GAME(int, getCurrentFlags, (), )
    UNUSED_GAME(void, setCurrentFlags, (int), )
    UNUSED_GAME(ChannelMessageType, getCurrentType, (), )
    UNUSED_GAME(void, setCurrentType, (ChannelMessageType), )
    UNUSED_GAME(MapInfo, getMapInfo, (), const)
    UNUSED_GAME(bool, radioMessage, (TargetChannel, const std::string&, world::IPlayer*, unsigned int, bool, bool), )
    UNUSED_GAME(bool, radioMessageFromPlayer, (TargetChannel, const std::string&, unsigned int, unsigned int, bool, bool), )
    UNUSED_GAME(bool, localRadioMessage, (TargetChannel, const std::string&), )
    UNUSED_GAME(bool, gameInfoMessage, (TargetChannel, const std::string&, unsigned int, unsigned int, bool), )
    UNUSED_GAME(bool, localGameInfoMessage, (TargetChannel, const std::string&), )
    UNUSED_GAME(void, addPlayerInput, (const io::PlayerInput&), )
    UNUSED_GAME(int, getCurrentInputIndex, (), )
    UNUSED_GAME(void, confirmGhost, (int, unsigned int), )
    UNUSED_GAME(void, confirmReset, (int), )
    UNUSED_GAME(IObject*, createObjectOnAllClients, (const IObjectTemplate*, Vec3, Vec3, bool, int, int), )
    UNUSED_GAME(IObject*, getObjectFromNetworkableId, (const unsigned short&), const)
    UNUSED_GAME(void, createAndDestroyObject, (const IObjectTemplate*), )
    UNUSED_GAME(void, sendGameEventToAllPlaying, (GameEvent*), )
    UNUSED_GAME(void, sendGameEventIfPlaying, (unsigned int, GameEvent*), )
    UNUSED_GAME(void, sendGameEventToAll, (GameEvent*), )
    UNUSED_GAME(void, sendGameEvent, (unsigned int, GameEvent*), )
    UNUSED_GAME(void, sendGameEventToAllConnected, (GameEvent*), )
    UNUSED_GAME(void, sendGameEventIfConnected, (unsigned int, GameEvent*), )
    UNUSED_GAME(void, sendMissileMessageToOccupyingPlayers, (IObject*, MissileLockMessage), )
    UNUSED_GAME(bool, destroyObject, (IObject*), )
    UNUSED_GAME(bool, enterVehicle, (world::IPlayer*, IObject*, bool), )
    UNUSED_GAME(bool, exitVehicle, (world::IPlayer*, bool, bool), )
    UNUSED_GAME(std::string, listPlayers, (), const)
    UNUSED_GAME(void, joinSquad, (int), )
    UNUSED_GAME(void, leaveSquad, (int), )
    UNUSED_GAME(std::string, listSquadMembers, (int, int), )
    UNUSED_GAME(std::string, listSquads, (int), )
    UNUSED_GAME(void, changeSquadName, (const std::string&, bool), )
    UNUSED_GAME(void, makeMeCommander, (), )
    UNUSED_GAME(void, popNextCommanderApplicant, (int), )
    UNUSED_GAME(std::string, getSpottedMessage, (unsigned short), )
    UNUSED_GAME(void, sendSpottedMessage, (world::IPlayer*, unsigned short, Vec2, VehicleType), )
    UNUSED_GAME(void, callForSpecialist, (world::IPlayer*, HudNodeTypes), )
    UNUSED_GAME(void, recordDemo, (DemoRecorder*), )
    UNUSED_GAME(void, stopRecording, (), )
    UNUSED_GAME(bool, isPlayingDemo, (), )
    UNUSED_GAME(void, setSimulationRate, (int), )
    UNUSED_GAME(int, getSimulationRate, (), )
    UNUSED_GAME(void, debugShowActiveGhosts, (int), )
    UNUSED_GAME(const std::string&, getCurrentMapName, (), const)
    UNUSED_GAME(const std::string&, getCurrentMapGameMode, (), const)
    UNUSED_GAME(const std::string&, getCurrentMapLevelPath, (), const)
    UNUSED_GAME(int, getCurrentMapMaxPlayers, (), const)
    UNUSED_GAME(int, getCurrentMapSize, (), const)
    UNUSED_GAME(void, setCurrentMapSize, (unsigned int), )
    UNUSED_GAME(const io::BasicNetworkStats*, getNetworkStats, (), const)
    UNUSED_GAME(void, sendUDPPacket, (const char*, unsigned short, void*, int), )
    UNUSED_GAME(void, addTextToChatWindow, (const char*), )
    UNUSED_GAME(void, failedExitVehicle, (int), )
    UNUSED_GAME(bool, isPunkBusterEnabled, (), const)
    UNUSED_GAME(bool, getAbortLoadLevel, (), const)
#undef UNUSED_GAME
};
struct MaskLight : LightSource
{
    using LightSource::LightSource;
    ~MaskLight()
    {
        // [TEMP] Borrowed armor, no component ownership or world registration.
        object_detail::LayoutAccess::armorComponent(this) = 0;
        m_parent = this;
        m_isObjectDestroyed = true;
    }
};
struct SeatDefaults : PlayerControlObjectTemplate
{
    using PlayerControlObjectTemplate::m_damageForBeingOutSideWorld;
    using PlayerControlObjectTemplate::m_disableInputWhileDucking;
};
struct HeightmapDefaults : Heightmap
{
    using Heightmap::m_rayHitKind;
};
struct SoldierDefaults : SoldierTemplate
{
    using SoldierTemplate::m_unresolved1F4;
    using SoldierTemplate::m_unresolved204;
    using SoldierTemplate::m_unresolved208;
    using SoldierTemplate::m_unresolved20C;
    using SoldierTemplate::resolveTemplateCache;
};
struct CameraDefaults : CameraTemplate
{
    using CameraTemplate::m_unresolved270;
};
struct CameraInstanceDefaults : Camera
{
    explicit CameraInstanceDefaults(const CameraTemplate* definition) : Camera(definition) {}
    ~CameraInstanceDefaults()
    {
        // [TEMP] Same constructor-only teardown as EngineDefaults; no world registration.
        m_parent = this;
        m_isObjectDestroyed = true;
    }
};
struct KitDefaults : KitTemplate
{
    using KitTemplate::_list1E0;
};
struct RopeTemplateDefaults : GrapplingHookRopeTemplate
{
    using GrapplingHookRopeTemplate::m_awakeTime;
};
struct ThrownDefaults : ThrownFireComp
{
    explicit ThrownDefaults(ThrownFireCompTemplate* definition) : ThrownFireComp(definition) {}
    using FireComp::m_reloadAtTick;
};
struct ExplosiveDefaults : ExplosivesFireComp
{
    using ExplosivesFireComp::ExplosivesFireComp;
    using FireComp::m_cachedMagazineCount;
};
struct ThrownTiming : ThrownDefaults
{
    explicit ThrownTiming(ThrownFireCompTemplate* definition) : ThrownDefaults(definition) {}
    unsigned int completedTick = 0;
    unsigned int completions = 0;
    void fireComplete(unsigned int tick) override { completedTick = tick; ++completions; }
};
struct ThrowOwner : GenericFireArm
{
    explicit ThrowOwner(const GenericFireArmTemplate* definition) : GenericFireArm(definition) {}
    ~ThrowOwner()
    {
        // [TEMP] Same constructor-only teardown as EngineDefaults; no live game registration.
        m_parent = this;
        m_isObjectDestroyed = true;
    }
    Mat4 transform = Mat4::getIdentity();
    unsigned int flagsSet = 0;
    unsigned int flagCalls = 0;
    float heat = 0;
    const Mat4& getAbsoluteTransformation() const override { return transform; }
    void updateFlags(unsigned int set, unsigned int) override { flagsSet = set; ++flagCalls; }
    void setHeat(float value) override { heat = value; }
};
template <class T> struct ConstructorStorage
{
    // [TEMP] Poison raw storage so an omitted constructor write cannot pass as zero.
    alignas(T) unsigned char bytes[sizeof(T)];
    template <class... Args> explicit ConstructorStorage(Args&&... args)
    { std::memset(bytes, 0xa5, sizeof(bytes)); new (bytes) T(std::forward<Args>(args)...); }
    ~ConstructorStorage() { get().~T(); }
    T& get() { return *reinterpret_cast<T*>(bytes); }
};
struct RopeDefaults : GrapplingHookRopeContainer
{
    explicit RopeDefaults(const GrapplingHookRopeContainerTemplate* value)
        : GrapplingHookRopeContainer(value) {}
    ~RopeDefaults()
    {
        // [TEMP] Constructor-only fixture: no GameLogic registration or gameplay teardown.
        m_parent = this;
        m_isObjectDestroyed = true;
    }
};
unsigned int floatBits(float value)
{
    static_assert(sizeof(value) == sizeof(unsigned int), "fixture requires binary32");
    unsigned int bits;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

// [TEMP] Complete renderer interface; only the lifecycle methods used below may run.
struct Instance : geom::IParticleSystemInstance
{
    bool running = false;
    unsigned int starts = 0, stops = 0, transforms = 0;
    const void* transform = 0;
    int reserved01() const override { std::abort(); }
    void reserved02() const override { std::abort(); }
    void reserved03(bool firstPerson) override { check(!firstPerson, "root system starts outside first-person view"); ++starts; running = true; }
    void reserved04() override { ++stops; running = false; }
    bool reserved05() const override { return running; }
    void setPaused(bool) override { std::abort(); }
    bool reserved07() const override { std::abort(); }
    void reserved08() override { std::abort(); }
    void reserved09(bool) override { std::abort(); }
    bool reserved10() const override { std::abort(); }
    void reserved11(intptr_t) override { std::abort(); }
    intptr_t reserved12() const override { std::abort(); }
    void reserved13(intptr_t) override { std::abort(); }
    void* reserved14(const void* value) override { ++transforms; transform = value; return 0; }
    const void* reserved15() const override { std::abort(); }
    void reserved16(const Vec3&) override { std::abort(); }
    const Vec3& reserved17() const override { std::abort(); }
    void reserved18(const void*) override { std::abort(); }
    void reserved19(float) override { std::abort(); }
    float reserved20() const override { std::abort(); }
    void reserved21(int, int) override { std::abort(); }
    void reserved22(float) override { std::abort(); }
    float reserved23() const override { std::abort(); }
    void reserved24(float) override { std::abort(); }
    float reserved25() const override { std::abort(); }
    void reserved26(float) override { std::abort(); }
    float reserved27() const override { std::abort(); }
    void reserved28(const Vec3&) override { std::abort(); }
    const Vec3& reserved29() const override { std::abort(); }
    void reserved30(float) override { std::abort(); }
    float reserved31() const override { std::abort(); }
    void reserved32(float) override { std::abort(); }
    float reserved33() const override { std::abort(); }
    int reserved34() const override { std::abort(); }
    geom::IParticleSystemTemplate* getTemplate() const override { std::abort(); }
    void reserved36(const Vec3&) override { std::abort(); }
    void reserved37() override { std::abort(); }
    float reserved38() const override { return 7.5f; }
    int reserved39() const override { std::abort(); }
    const Vec3& getPosition() const override { std::abort(); }
    void reserved41(float) override { std::abort(); }
    void reserved42(bool) override { std::abort(); }
    float getGasCloudRadius() const override { std::abort(); }
    void setPlayer(void*) override { std::abort(); }
    void* getPlayer() const override { std::abort(); }
    void setMaterial(int) override { std::abort(); }
    int getMaterial() const override { std::abort(); }
    void setEffectController(IEffectController*) override { std::abort(); }
    IEffectController* getEffectController() const override { std::abort(); }
    bool getWaterSide() const override { std::abort(); }
};
struct Services : ClassManager
{
    unsigned int instanceManagerLookups = 0;
    IBase* createInstance(unsigned int cid, unsigned int iid, IBase* outer) override
    {
        if (cid == CID_BinTreeCuller) return BinTreeCuller::create(iid, outer);
        if (cid == CID_QuadTreeCuller) return QuadTreeCuller::create(iid, outer);
        std::abort();
    }
    IBase* getSingleton(const std::string& name) override
    {
        if (name == "ParticleSystemManager") ++instanceManagerLookups;
        return 0;
    }
};
struct System : ParticleSystemBase
{
    explicit System(const ParticleSystemTemplateBase* value) : ParticleSystemBase(value) {}
    mutable geom::IParticleSystemInstance* replacement = 0;
    void attach(geom::IParticleSystemInstance* instance) { m_instance = instance; }
    void parent(IObject* object) { m_parent = object; }
    const Mat4& getRelativeTransformation() const override
    {
        if (replacement) const_cast<System*>(this)->m_instance = replacement;
        return Mat4::getIdentity();
    }
};

// [TEMP] Only the two virtual queries made by the positive-radius culler arm.
struct CullerPosition : Object
{
    explicit CullerPosition(const IObjectTemplate* t) : Object(t) {}
    Vec3 position = {1.0f, 0.0001220703125f, 0.0f};
    const Vec3& getAbsolutePosition() const override { return position; }
    bool isCreatedByLocalPlayer() const override { return false; }
};

// [TEMP] Expose only the constructor's sampled TTL for the instruction-derived case.
struct SampledBundle : EffectBundle
{
    explicit SampledBundle(const EffectBundleTemplate* t) : EffectBundle(t) {}
    float timeToLive() const { return m_timeToLive; }
};

void particleLifecycle(Services& services)
{
    ResponsePhysicsManager responses;
    responsePhysicsManager = &responses;
    ObjectManager manager;
    objectManager = &manager;
    {
        // [TEMP] As in player_shared_state_runtime, retain the real player until process exit.
        // ID -1 skips free-camera creation; poisoned storage exercises the six live fields.
        unsigned char* bytes = new unsigned char[sizeof(ReplicationPlayer)];
        std::memset(bytes, 0xA5, sizeof(ReplicationPlayer));
        PoisonRecordAllocation poison(sizeof(NetUpdateSlot) * kNetUpdateSlots);
        ReplicationPlayer* player = new (bytes) ReplicationPlayer;
        poison.verify(player->m_netUpdateBuffer);
        check(player->commanderFieldsZero(), "non-commanders start with defined commander-tool state");
        for (int slot = 0; slot < kNetUpdateSlots; ++slot)
            check(player->m_netUpdateBuffer[slot].isAlive == 0,
                  "each player record has a defined alive comparison byte");
        player->setIsAlive(true);
        unsigned int mask[3] = {};
        player->updateStateMask(mask);
        check((mask[0] & 1) != 0, "the first alive transition produces its replication bit");
        mask[0] = 0;
        player->updateStateMask(mask);
        check((mask[0] & 1) == 0, "the next unchanged alive state produces no alive bit");
    }
    {
        ReplicationScores scores;
        PoisonRecordAllocation poison(0x290);
        check(scores.init(0), "score history allocates without world initialization");
        poison.verify(scores.m_scoreBuffer);
        bool zero = true;
        for (int i = 0; i < 0x290; ++i) zero = zero && scores.m_scoreBuffer[i] == 0;
        check(zero, "all score history bytes are defined before comparison");
        scores.getTeamScore(1)->setTickets(123);
        unsigned int mask = 0;
        scores.updateStateMask(&mask);
        check((mask & 0x400) != 0, "the first score snapshot detects the live ticket count");
        mask = 0;
        scores.updateStateMask(&mask);
        check(mask == 0, "unchanged scores produce no second change mask");
    }
    {
        ConstructorGame observer;
        IGame* previousGame = game;
        game = &observer;
        SettingsRepostitory values;
        SettingsRepostitory* previousSettings = settings;
        settings = &values;
        ReplicationGroup group;
        PoisonRecordAllocation poison(sizeof(ReplicationGroup::BaseLine) * 4);
        check(group.init(0), "spawn history initializes without a loaded map");
        poison.verify(group.m_baselines);
        for (int slot = 0; slot < 4; ++slot)
            check(group.m_baselines[slot].onlyForAI == 0 &&
                  group.m_baselines[slot].posX == 0 && group.m_baselines[slot].posZ == 0 &&
                  group.m_baselines[slot].squad == 0,
                  "each spawn record has defined fields omitted by retail initialization");
        unsigned int mask = 0;
        group.updateStateMask(&mask);
        check(mask == 0x21, "the first empty spawn-group snapshot detects position and squad");
        mask = 0;
        group.updateStateMask(&mask);
        check(mask == 0, "an unchanged spawn group produces no second change mask");
        settings = previousSettings;
        game = previousGame;
    }
    {
        ConstructorGame observer;
        IGame* previousGame = game;
        game = &observer;
        ControlPointTemplate definition;
        {
            ConstructorStorage<ControlPointDefaults> storage(&definition);
            check(storage.get().getCapturingState() == 0,
                  "capture state is defined in reused storage before flag creation");
            CaptureBaseline baseline;
            check(baseline.init(&storage.get()) && baseline.initialCaptureState() == 0,
                  "control-point replication can seed capture state before addFlags");
            check(storage.get().getTeam() == -1,
                  "a client control point waits for its replicated team");
            storage.get().noFlagTemplates();
            // The invalid team still hides existing flags, then skips the state write.
            storage.get().setFlag(-1, true);
            check(storage.get().getCapturingState() == 0,
                  "client flag assignment leaves capture state neutral until replication");
            storage.get().setCapturingState(2);
            check(storage.get().getCapturingState() == 2,
                  "later capture-state updates replace the initial value");
        }
        game = previousGame;
    }
    {
        ConstructorStorage<AreaObjectTemplate> storage;
        AreaObjectTemplate& definition = storage.get();
        check(definition.getTriggerRadius() == 0.0f,
              "an area has a defined trigger radius in reused storage");
        definition.addLinePoint(Vec2{2.0f, -3.0f});
        check(definition.m_areaBounds.m_max.x == 2.0f &&
              definition.m_areaBounds.m_min.z == -3.0f,
              "adding a line before the radius property uses the defined zero");
        definition.setTriggerRadius(-4.0f);
        check(definition.getTriggerRadius() == 4.0f,
              "the authored radius still replaces the initial value");
    }
    {
        PlayerControlObjectTemplate definition;
        ConstructorStorage<PcoDefaults> storage(&definition);
        // [TEMP] Exercise the camera-seat branch; no camera is called by mask generation.
        storage.get().getOwnCameras()->emplace(0, nullptr);
        PlayerControlObjectNetworkable baseline;
        PoisonRecordAllocation poison(sizeof(PlayerControlObjectNetworkable::Record) * 4);
        check(baseline.init(&storage.get()), "seat baseline initializes without world startup");
        poison.verify(baseline.m_records);
        for (int slot = 0; slot < 4; ++slot)
        {
            const PlayerControlObjectNetworkable::Record& record = baseline.m_records[slot];
            check(record.weaponIndex[0] == 0 && record.weaponIndex[1] == 0 &&
                  record.weaponIndex[2] == 0,
                  "each seat record has defined weapon indices before the first snapshot");
            check(!record.isDucking,
                  "each seat record has a defined ducking byte before the first snapshot");
        }
        unsigned int mask = 0;
        baseline.updateStateMask(&mask);
        check(mask == 7, "the first seat snapshot compares empty weapon slots against defined zeros");
        mask = 0;
        baseline.updateStateMask(&mask);
        check(mask == 0, "an unchanged seat produces no second change mask");
    }
    {
        ConstructorStorage<SimpleObjectNetworkable::UPDATE> record;
        check(record.get().weaponIndex[0] == 0 && record.get().weaponIndex[1] == 0 &&
              record.get().weaponIndex[2] == 0 && record.get().parachuteAC == 0 &&
              record.get().pcoB4 == 0 && record.get().isDucking == 0,
              "simple-object seat and parachute comparison fields are defined in reused storage");
        check(record.get().exactTime == 0.0f && record.get().hitPoints == 0 &&
              !record.get().byte9C && !record.get().replicationState && record.get().supplyB0 == 0,
              "simple-object optional snapshot fields start defined");
        PlayerControlObjectTemplate definition;
        ConstructorStorage<PcoDefaults> storage(&definition);
        SimpleObjectNetworkable baseline;
        check(baseline.init(&storage.get()), "simple-object seat history initializes without physics");
        unsigned int mask = 0;
        baseline.updateStateMask(&mask);
        check((mask & 0x21800) == 0x21800,
              "the first simple-object seat snapshot detects all empty weapon sentinels");
        mask = 0;
        baseline.updateStateMask(&mask);
        check(mask == 0, "an unchanged simple-object seat produces no second change mask");
    }
    {
        TargetObjectTemplate definition;
        ConstructorStorage<TargetDefaults> storage(&definition);
        TargetObjectNetworkable baseline;
        PoisonRecordAllocation poison(sizeof(TargetObjectNetworkable::BaseLine) * 4);
        check(baseline.init(&storage.get()), "target baseline initializes without a heartbeat");
        poison.verify(baseline.m_baselines);
        for (int slot = 0; slot < 4; ++slot)
            check(baseline.m_baselines[slot].targetPlayerId == 0,
                  "each target record has a defined player id before the first snapshot");
        unsigned int mask = 0;
        baseline.updateStateMask(&mask);
        check(mask == 4, "the first target snapshot compares the live player sentinel against zero");
        mask = 0;
        baseline.updateStateMask(&mask);
        check(mask == 0, "an unchanged target produces no second change mask");
    }
    {
        DropVehicleTemplate definition;
        ConstructorStorage<DropDefaults> storage(&definition);
        check(storage.get().m_vehicle == 0 && floatBits(storage.get().m_stationaryTime) == 0,
              "new drop controllers have no vehicle and no stationary time in reused storage");
    }
    {
        ConstructorGame observer;
        IGame* previousGame = game;
        game = &observer;
        ObjectSpawnerTemplate definition;
        definition.setActiveOnStart(false);
        {
            ConstructorStorage<SpawnerDefaults> storage(&definition);
            check(floatBits(storage.get().m_spawnDelay) == 0,
                  "a spawner without server initialization has a defined pre-activation countdown");
        }
        game = previousGame;
    }
    {
        UAVVehicleTemplate definition;
        ConstructorStorage<UavDefaults> storage(&definition);
        check(storage.get().m_team == 0 && floatBits(storage.get().m_turnRate) == 0,
              "a UAV outside manager initialization has a defined team and turn rate");
    }
    {
        GenericFireArmTemplate ownerDefinition;
        ThrowOwner owner(&ownerDefinition);
        SoldierBasedRecoilCompTemplate definition;
        definition.setHasRecoilForce(true);
        definition.setTemplate(&ownerDefinition);
        ConstructorStorage<SoldierBasedRecoilComp> storage(&definition);
        SoldierBasedRecoilComp& value = storage.get();
        value.setObject(&owner);
        value.init(&owner);
        bool emptyHistory = true;
        for (unsigned int tick : value.m_recoilTicks)
            emptyHistory = emptyHistory && tick == 0;
        check(emptyHistory && value.m_currentRecoilIndex == -1,
              "all ten recoil history entries start at zero in reused storage");
        const unsigned int previousTick = WorldPref::mTickCount;
        WorldPref::mTickCount = 137;
        value.updateComponent(0, 4);
        check(!definition.getRecoilGraphGoBack().empty()
                  && value.getPitchRecoil() == 0 && value.getYawRecoil() == 0
                  && value.m_currentRecoilIndex == -1,
              "prediction can scan new recoil history before the first shot");
        WorldPref::mTickCount = previousTick;
    }
    {
        GenericFireArmTemplate ownerDefinition;
        ThrowOwner owner(&ownerDefinition);
        ExplosivesFireCompTemplate definition;
        ConstructorStorage<ExplosiveDefaults> storage(&definition);
        ExplosiveDefaults& value = storage.get();
        value.setObject(&owner);
        value.init(&owner);
        WeaponInitEvent initEvent = {&ownerDefinition, 0};
        value.initComponent(initEvent);
        const unsigned int previousTick = WorldPref::mTickCount;
        WorldPref::mTickCount = 137;
        // [TEMP] Restore the detonator mode before the first normal update samples ammo.
        value.setWeaponState(1);
        check(value.m_cachedMagazineCount == 0 && value.getWeaponState() == 1,
              "restoring detonator mode before an ammo sample leaves a defined zero count");
        check(!value.requestFire(false, true) && !value.busy(),
              "early alternate fire does not switch modes using reused heap bytes");
        value.setMaxShots(1, 1);
        check(value.m_cachedMagazineCount == 1, "ammo sampling overwrites the deterministic magazine cache");
        check(!value.requestFire(false, true) && value.busy(),
              "sampled rounds and magazines retain the original mode-switch threshold");
        value.updateComponent(0, 0);
        check(value.getWeaponState() == 0 && !value.busy(),
              "the accepted alternate-fire request switches back to the projectile mode");
        WorldPref::mTickCount = previousTick;
    }
    {
        ArmorGLCompTemplate definition;
        ConstructorStorage<ArmorDefaults> storage(&definition);
        ArmorDefaults& armor = storage.get();
        check(floatBits(armor.m_dword22C) == 0 && floatBits(armor.m_dword230) == 0,
              "armor side-damage totals start at zero even in reused storage");
        check(!armor.m_byte25C, "new armor does not suppress its first destroyed-state effect");
        check(floatBits(armor.m_lastHitTimeout) == 0, "new armor has no pending hit-attribution timeout");
        LightSourceTemplate lightDefinition;
        lightDefinition.setProjectorApplyMask(true);
        MaskLight light(&lightDefinition);
        object_detail::LayoutAccess::armorComponent(&light) = &armor;
        Vec4 mask = light.getProjectorMask();
        check(mask.x == 1 && mask.y == 1 && mask.z == 1 && mask.w == 1,
              "fresh armor keeps both damage-controlled projector channels enabled");
        armor.m_dword22C = 10;
        mask = light.getProjectorMask();
        check(mask.y == 0 && mask.z == 1, "left damage masks only the left projector channel");
        armor.m_dword230 = 11;
        mask = light.getProjectorMask();
        check(mask.y == 0 && mask.z == 0, "right damage masks the other projector channel");
    }
    {
        TurnableDefinition definition;
        ConstructorStorage<TurnableDefaults> storage(&definition);
        TurnableDefaults& value = storage.get();
        check(value.m_projectionAxis == 0 && value.m_rotationAxis == 0 && value.m_fixedAxis == 0,
              "remote-control axes are defined and in range even in reused storage");
        // [TEMP] The host supplies its ordinary initialized relative matrix.
        value.owner(&value);
        for (int type = 0; type <= 6; ++type)
        {
            definition.rcType = type;
            Vec3 direction = {1, 0, 1};
            value.initMission(direction);
            check(value.m_rotationAxis >= 0 && value.m_rotationAxis < 3
                  && value.m_fixedAxis >= 0 && value.m_fixedAxis < 3,
                  "mission projections remain inside the two Vec3 objects for every RC type");
            if (type == 4 || type == 5)
                check(value.m_projectionAxis == (type == 4 ? 1 : 0)
                      && value.m_rotationAxis == (type == 4 ? 0 : 1) && value.m_fixedAxis == 2,
                      "authored horizontal and vertical types keep the image axis triples");
            check(value.getStatus() == 1, "mission initialization enters the turning state");
        }
        value.owner(0);
    }
    {
        SeatDefaults definition;
        ConstructorStorage<PcoDefaults> storage(&definition);
        PcoDefaults& value = storage.get();
        check(value._dword16C == 0 && value.m_activeCamera == 0,
              "vehicle camera counter and cache start at zero in reused storage");
        // ELF 08196661..081966A9; BF2.exe 005FA473..005FA4CB;
        // dedicated PE 00597A23..00597A7B.
        check(!value.getIsDucking() && value.m_unresolved291 == 0 && !value.m_giveUnmannedInput,
              "ducking, adjacent byte and unmanned-input enable start cleared");
        bool zeroAxes = true;
        for (unsigned int i = 0; i < 64; ++i)
            zeroAxes = zeroAxes && floatBits(value.m_unmannedInput.inputs[i]) == 0;
        check(zeroAxes && value.m_unmannedInput.mappingFlags == 0
              && value.m_unmannedInput.dword0 == 0 && value.m_unmannedInput.dword1 == 0
              && value.m_unmannedInput.flag == 0,
              "vehicle owns a complete cleared input record including its mapping and state");
        check(value.m_unmannedInput.byte1 == 0 && value.m_unmannedInput.byte2 == 0
              && value.m_unmannedInput.byte3 == 0,
              "input-record constructor keeps its explicitly represented tail padding deterministic");
        value.setGiveUnmannedInput(true);
        check(value.m_giveUnmannedInput && value.m_unmannedInput.mappingFlags == 0,
              "unmanned-input setter changes the separate enable byte, preserving the mapping mask");
        value.m_unmannedInput.mappingFlags = ~0ULL;
        value.setGiveUnmannedInput(false);
        check(!value.m_giveUnmannedInput && value.m_unmannedInput.mappingFlags == ~0ULL,
              "disabling unmanned input preserves the complete input record");
        const unsigned int previousTick = WorldPref::mTickCount;
        const unsigned int previousSeed = Rand.m_seed;
        WorldPref::mTickCount = 137;
        Rand.m_seed = 12345;
        Random expected = Rand;
        for (int draw = 0; draw < 5; ++draw) expected.getRaw();
        value.m_unmannedInput.mappingFlags = 0;
        value.setGiveUnmannedInput(true);
        value.getUnmannedInput(value.m_unmannedInput);
        check(value.m_giveUnmannedInput && value.m_unmannedInput.mappingFlags == 15
              && Rand.m_seed == expected.m_seed,
              "unmanned input maps four axes with five RNG draws without overwriting its enable byte");
        check(std::fabs(value.m_unmannedInput.inputs[0]) == 1
              && value.m_unmannedInput.inputs[3] == 1
              && value.m_unmannedInput.flag == 0,
              "unmanned input preserves state while setting direction and throttle");
        value.getUnmannedInput(value.m_unmannedInput);
        check(Rand.m_seed == expected.m_seed,
              "unmanned input retains its record without fresh draws before the next input tick");
        WorldPref::mTickCount = previousTick;
        Rand.m_seed = previousSeed;
        definition.m_disableInputWhileDucking = true;
        value.setIsDucking(true);
        check(value.getIsDucking() && value.selected == 1 && value.m_unresolved291 == 0,
              "ducking changes its own byte and selects the ducking camera");
        value.regulateInput(value.m_unmannedInput, 1.0f / 30.0f);
        zeroAxes = true;
        for (int i = 0; i < 64; ++i)
            zeroAxes = zeroAxes && floatBits(value.m_unmannedInput.inputs[i]) == 0;
        check(zeroAxes && value.m_unmannedInput.mappingFlags == 15 && value.m_giveUnmannedInput,
              "ducking clears axes without changing mappings or unmanned-input enable");
        value.setIsDucking(false);
        check(!value.getIsDucking() && value.selected == 0,
              "leaving ducking selects the ordinary camera");
        check(value.getNonCommanderCamera() == 0,
              "vehicle without an occupant or initialized cameras returns a null fallback");
        // [TEMP] Only the map count matters to nextCamera; no camera receiver is invoked.
        value.m_ownCameras[0] = 0;
        value.m_ownCameras[1] = 0;
        value.nextCamera();
        check(value.selected == 1, "vehicle camera cycling starts at the original second entry");
        value.nextCamera();
        check(value.selected == 1 && value._dword16C == 0,
              "vehicle camera cycling preserves the original unchanged counter");
        value.m_ownCameras.erase(1);
        value.nextCamera();
        check(value.selected == 0, "vehicle camera cycling wraps with one entry");
    }
    {
        CameraTemplate definition;
        ConstructorStorage<CameraInstanceDefaults> storage(&definition);
        CameraInstanceDefaults& value = storage.get();
        check(value.m_closeVehicles.empty() && value._vector2DC.empty(),
              "camera constructs both owned vectors empty in reused storage");
        check(value._words2B4[0] == 0 && value._words2B4[1] == 0
              && value._words2B4[2] == 0 && !value._byte2C0
              && floatBits(value.m_speedShakeTime) == 0 && floatBits(value.m_speedShakeRoll) == 0
              && value.m_unresolved2CC == 0
              && value._words2E8[0] == 0 && value._words2E8[1] == 0,
              "camera scalars retain the image's cleared words and byte");
        // [TEMP] Exercise the now-typed member's teardown with allocated storage.
        value._vector2DC.push_back(7);
    }
    {
        OverheadCameraTemplate definition;
        ConstructorStorage<OverheadDefaults> storage(&definition);
        OverheadDefaults& value = storage.get();
        check(!value.isActive() && value.getCameraId() == 0 && value.getOwnCameras()->empty(),
              "overhead camera starts inactive with id zero and an empty camera map");
        value.setCameraId(17);
        value.setIsActive(true);
        check(value.isActive() && value.getCameraId() == 17,
              "overhead camera id and active flag retain their independent values");
        const unsigned char* bytes = value.m_unaccessed160;
        check(bytes[0] == 0 && bytes[1] == 0 && bytes[2] == 0 && bytes[3] == 0,
              "overhead camera gives its unread word deterministic storage");
    }
    {
        ConstructorStorage<ObjectSpawnerTemplate> storage;
        ObjectSpawnerTemplate& value = storage.get();
        IObjectSpawnerTemplate* properties = static_cast<IObjectSpawnerTemplate*>(
            value.queryInterface(IID_IObjectSpawnerTemplate));
        check(properties == static_cast<IObjectSpawnerTemplate*>(&value) && properties->getRef() == 1,
              "spawner constructs a callable adjusted property interface in reused storage");
        check(properties->getMinSpawnDelay() == 30.0f && properties->getMaxSpawnDelay() == 60.0f
              && properties->getTimeToLive() == 60.0f && properties->getTeam() == 0,
              "spawner property interface exposes the image constructor defaults");
        properties->setTeam(2);
        check(properties->getTeam() == 2 && value.getTeam() == 2,
              "spawner property interface dispatches to the complete object's storage");
        properties->setSpawnOffset(Vec3{2, 3, 5});
        const Vec3 offset = properties->getSpawnOffset();
        check(offset.x == 2 && offset.y == 3 && offset.z == 5,
              "spawner secondary interface preserves by-value vector arguments and results");
    }
    {
        EngineTemplate definition;
        ConstructorStorage<EngineDefaults> storage(&definition);
        check(floatBits(storage.get().m_float1F4) == 0,
              "new engine has no pending stop countdown even in reused storage");
        check(storage.get().m_inputOwner == 0,
              "new rotational bundle has no input owner even in reused storage");
    }
    {
        // ELF 0826F180..0826F820 and 0826FEF0..082700EE. Exercise the independent
        // reload/completion ticks and matrix using production component bodies.
        GenericFireArmTemplate weaponDefinition;
        ThrowOwner owner(&weaponDefinition);
        ThrownFireCompTemplate definition;
        definition.setShowWeaponAfterReloadDelay(0.2f); // six ticks
        definition.setProjectileStartPosition(Vec3{2, 3, 5});
        ThrownTiming value(&definition);
        value.init(&owner);
        owner.transform.m[0] = 2;
        owner.transform.m[5] = 3;
        owner.transform.m[10] = 4;
        owner.transform.m[12] = 10;
        owner.transform.m[13] = 20;
        owner.transform.m[14] = 30;
        const Mat4 origin = value.getProjectileOrigin();
        check(origin.m[12] == 14 && origin.m[13] == 29 && origin.m[14] == 50
              && origin.m[0] == 2 && origin.m[5] == 3 && origin.m[10] == 4,
              "thrown origin copies the weapon matrix and applies all three local offsets");
        const unsigned int savedTick = WorldPref::mTickCount;
        WorldPref::mTickCount = 100;
        value.m_fireCompleteAtTick = 777;
        value.reload(static_cast<ReloadState>(0));
        check(value.m_reloadStartedAtTick == 100 && value.m_reloadAtTick == 0
              && value.m_fireCompleteAtTick == 777
              && std::memcmp(&origin, &value.m_thrownProjectileOrigin, sizeof(origin)) == 0,
              "thrown reload changes neither base tick nor projectile matrix nor completion tick");
        WorldPref::mTickCount = 106;
        value.updateComponent(0, 0);
        check(value.m_reloading && owner.flagCalls == 0,
              "thrown reload show delay retains the strict comparison at its deadline");
        WorldPref::mTickCount = 107;
        value.updateComponent(0, 0);
        check(!value.m_reloading && owner.flagCalls == 1 && owner.flagsSet == 2,
              "thrown reload shows the weapon only after its own deadline");
        value.m_fireCompleteAtTick = 110;
        value.setFireState(static_cast<FireState>(4));
        WorldPref::mTickCount = 109;
        value.updateComponent(0, 0);
        check(value.completions == 0, "thrown completion waits for its independent tick");
        WorldPref::mTickCount = 110;
        value.updateComponent(0, 0);
        check(value.completions == 1 && value.completedTick == 110,
              "thrown completion forwards its recorded tick at the inclusive deadline");
        value.setFireState(static_cast<FireState>(0));
        check(value.fire(false, 0) == 1 && static_cast<int>(value.getFireState()) == 2,
              "thrown fire starts pullback with the original default delay");
        WorldPref::mTickCount = 115;
        check(!value.preUpdate(), "thrown pullback waits before its deadline");
        WorldPref::mTickCount = 116;
        check(value.preUpdate() && static_cast<int>(value.getFireState()) == 3
              && value.m_launchDelayStartedAtTick == 116,
              "thrown pullback transitions and records the launch tick at its deadline");
        check(value.preUpdate() && static_cast<int>(value.getFireState()) == 4,
              "thrown zero launch delay transitions on the next pre-update");
        value.reset();
        check(value.m_fireCompleteAtTick == 0 && value.m_fireStrength == 1
              && !value.m_pendingFireStop && owner.heat == 0 && !owner.getShowHudIcon()
              && value.m_thrownProjectileOrigin.m[12] == 14
              && value.m_thrownProjectileOrigin.m[13] == 29
              && value.m_thrownProjectileOrigin.m[14] == 50,
              "thrown reset clears completion and HUD state without aliasing the matrix");
        WorldPref::mTickCount = savedTick;
    }
    SpriteParticleSystemTemplate objectTemplate;
    {
        GrapplingHookRopeContainerTemplate ropeTemplate;
        RopeDefaults value(&ropeTemplate);
        // ELF 0817D713; BF2.exe 005D4350; dedicated PE 005748F0.
        check(floatBits(value._float3C0) == 0x3d088889u,
              "rope frame interval defaults to one thirtieth");
    }
    {
        const unsigned int saved = Rand.m_seed;
        Rand.m_seed = 12345;
        bf2x87::Real first = randomNormalExtended(Rand);
        if (Rand.m_seed == 12345) // Consume a pre-existing shared cached sample.
            first = randomNormalExtended(Rand);
        const double carrier = bf2x87::storeDouble(first);
        unsigned long long bits;
        std::memcpy(&bits, &carrier, sizeof(bits));
        Random other; other.m_seed = 77;
        const float second = other.getNormal();
        unsigned int cachedBits;
        std::memcpy(&cachedBits, &second, sizeof(cachedBits));
        // ELF 0x08166EE6..0x08166F31: double radius, float scale,
        // extended first product; float second product shared across instances.
        check(bits == 0x3fe7c56d006f6800ULL && cachedBits == 0x3f8ca43fu &&
              Rand.m_seed == 0x6227807au && other.m_seed == 77,
              "normal carrier retains the first product and shares the float cache");
        Rand.m_seed = saved;
    }
    {
        // ELF 0x08166CF3/0x08166D2D use SAR for state high halves.
        // Recorded original 0x08166D70 results, rounded only for this float check.
        const unsigned int seeds[] = {0x80000000u, 0xffffffffu};
        const unsigned int expected[] = {0xbf5ee730u, 0x3f777015u};
        for (unsigned int i = 0; i != 2; ++i)
        {
            Random random;
            random.m_seed = seeds[i];
            const float value = random.getNormal();
            unsigned int result;
            std::memcpy(&result, &value, sizeof(result));
            check(result == expected[i], "normal generator accepts high-bit seeds with arithmetic shifts");
            random.getNormal(); // Consume the shared cached float before the next seed.
        }
    }
    {
        Random random;
        random.m_seed = 12345;
        // ELF 0x08166F25..0x08166F31 returns the exact first product
        // 0x3FE7C56D006F6800 (binary64 carrier); 0x082845AB/AE multiply
        // by binary32 0.2 and add binary32 -0.1 before the first float store.
        const float sampled = bf2x87::store(normalSample(random, -0.1f, 0.2f));
        unsigned int result;
        std::memcpy(&result, &sampled, sizeof(result));
        check(result == 0x3d46f14d, "normal distribution keeps the extended return through multiply and add");
        random.getNormal();
    }
    {
        EffectBundleTemplate t;
        t.m_dist2E0.distribution = CRD_UNIFORM;
        t.m_dist2E0.value = 2; t.m_dist2E0.variation = 4; t.m_dist2E0.relative = true;
        const unsigned int saved = Rand.m_seed;
        Rand.m_seed = 12345;
        SampledBundle value(&t);
        unsigned int bits;
        const float ttl = value.timeToLive();
        std::memcpy(&bits, &ttl, sizeof(bits));
        // ELF 0x08166CE0: draws 0x57174B77 then 0x6227807A. C2
        // 0x081F9349..0x081F937E samples first, 0x081F913A draws the sign.
        check(bits == 0x4057174c && Rand.m_seed == 0x6227807a,
              "relative bundle sample rounds before its later sign draw");
        value.destroy(true);
        Rand.m_seed = saved;
    }
    {
        CullerPosition value(&objectTemplate);
        // ELF 0x08372B83..0x08372BA2 keeps 1 + 2^-26 above radius^2=1;
        // binary32 intermediate arithmetic rounds that sum to 1 and misses it.
        check(retail_seam::collisionCull(true, Vec3{0, 0, 0}, 0, &value, 1),
              "collision culler keeps extended squared distance");
        value.destroy(true);
    }
    {
        System value(&objectTemplate);
        check(!value.getParticleSystemInstance() && (value.getFlags() & 0x1802) == 0x1802,
              "world particle starts with no renderer instance and the shipped update flags");
        value.init();
        check(value.getVisualBoundingRadius() == 0, "null particle instance has zero visual radius");
        value.handleUpdate(1, 0); value.handleVisualUpdate(1, 0);
        value.handleMessage(static_cast<TemplateMessage>(64), 0, false);
        Instance first, second;
        value.attach(&first);
        value.handleMessage(static_cast<TemplateMessage>(64), 0, false);
        check(first.starts == 1 && !(value.getFlags() & 1) && value.getVisualBoundingRadius() == 7.5f,
              "start message enables a root particle and exposes its running radius");
        value.handleMessage(static_cast<TemplateMessage>(65), 0, false);
        check(first.stops == 1 && (value.getFlags() & 1) && value.getVisualBoundingRadius() == 0,
              "stop message disables the particle before stopping its instance");
        value.parent(&value);
        value.handleMessage(static_cast<TemplateMessage>(64), 0, false);
        check(first.starts == 1, "parented particle ignores root start message");
        value.parent(0);
        value.replacement = &second;
        value.handleUpdate(1, 0);
        check(first.transforms == 0 && second.transforms == 1 && second.transform == &Mat4::getIdentity(),
              "simulation update reloads the instance after the virtual transform query");
        value.attach(&first);
        value.handleVisualUpdate(1, 0);
        check(first.transforms == 0 && second.transforms == 2,
              "visual update also reloads the instance after the transform query");
        value.replacement = 0;
        const unsigned int before = services.instanceManagerLookups;
        value.destroy(false);
        check(value.isObjectDestroyed() && value.getParticleSystemInstance() == &second &&
              services.instanceManagerLookups == before + 1,
              "destroy tolerates missing renderer manager and retains the instance pointer");
    }
    objectManager = 0;
    Object::mObjectManager = 0;
    responsePhysicsManager = 0;
}

void scripts(Paths& paths)
{
    Scripts value;
    check(!value.getAttachToListener(), "sound listener attachment defaults false");
    value.setAttachToListener(true);
    Sink empty;
    check(value.makeScript(&empty, "test") && empty.text.empty() && empty.writes == 1 && paths.lookups == 1,
          "empty sound list still resolves provenance and performs a zero-length write");
    value.loadSoundScript("ignored"); value.reloadSoundScript(); value.releaseSoundScript();
    check(value.count() == 0 && value.getAttachToListener(), "dedicated script methods leave state untouched");
    value.add("Objects/test/z.con"); value.add("Objects/test/a.con");
    Sink out;
    check(value.makeScript(&out, "test") && out.text ==
          "ObjectTemplate.setAttachToListener 1\nObjectTemplate.loadSoundScript z.con\nObjectTemplate.loadSoundScript a.con\n",
          "sound scripts preserve insertion order and strip the defining directory");
    value.releaseSoundScript(); value.reloadSoundScript(); value.loadSoundScript("ignored");
    check(value.count() == 2, "empty shipped script methods do not clear an existing list");
    value.setAttachToListener(false);
    Sink shortOutput; shortOutput.shortWrite = true;
    check(!value.makeScript(&shortOutput, "test") && shortOutput.writes == 1,
          "sound writer rejects a short write");
    paths.file = "Object.con";
    Sink noSlash;
    check(value.makeScript(&noSlash, "test") && noSlash.text ==
          "ObjectTemplate.loadSoundScript Objects/test/z.con\nObjectTemplate.loadSoundScript Objects/test/a.con\n",
          "slash-free provenance keeps full script paths");
    paths.file = "Objects/test/Object.con";
    Scripts shortName; shortName.add("x");
    Sink refused;
    bool threw = false;
    try { shortName.makeScript(&refused, "test"); } catch (const std::out_of_range&) { threw = true; }
    check(threw && refused.writes == 0, "shorter script path retains the substring exception");
}

void distributions()
{
    ParticleTemplate p;
    p.m_timeToLive.random.m_seed = 17;
    p.setTimeToLive(CRD_UNIFORM, 4, -2, true);
    check(p.m_timeToLive.value == 2 && p.m_timeToLive.variation == 4 &&
          !p.m_timeToLive.relative && p.m_timeToLive.random.m_seed == 17,
          "lifetime normalizes and orders endpoints without reseeding");
    p.setSize(CRD_NORMAL, -4, -2, true);
    check(p.m_size.distribution == CRD_NORMAL && p.m_size.value == 0 && p.m_size.variation == 2 &&
          !p.m_size.relative, "size clips negative lower endpoint and ignores relative");
    const float nan = std::numeric_limits<float>::quiet_NaN();
    p.setSize(CRD_NONE, nan, 2, true);
    check(std::isnan(p.m_size.value) && p.m_size.variation == 2, "endpoint comparisons retain NaN");
    p.setDrag(CRD_NORMAL, -5, -7, true);
    check(p.m_drag.value == -5 && p.m_drag.variation == -7 && p.m_drag.relative,
          "drag retains signed parameters and relative flag");
    const unsigned int saved = Rand.m_seed;
    Rand.m_seed = 12345;
    p.setGravityModifier(CRD_NONE, -3, 8, false);
    check(p.m_sampledValue == -3 && Rand.m_seed == 12345, "constant gravity resamples without a random draw");
    Random expected; expected.m_seed = 12345;
    const unsigned int signDraw = expected.getRaw();
    p.setGravityModifier(CRD_NONE, 3, -4, true);
    const bool negative = static_cast<float>(static_cast<int>((signDraw >> 7 | 1u) + 1u)) /
                          16777216.0f <= 0.5f;
    check(p.m_sampledValue == (negative ? -3 : 3) && Rand.m_seed == expected.m_seed,
          "relative constant gravity consumes one sign draw");
    Rand.m_seed = expected.m_seed = 12345;
    const long double unit = static_cast<float>(static_cast<int>((expected.getRaw() >> 7 | 1u) + 1u)) /
                             16777216.0L;
    const float sample = static_cast<float>((9.0L - 2.0L) * unit + 2.0L);
    const bool sign = static_cast<float>(static_cast<int>((expected.getRaw() >> 7 | 1u) + 1u)) /
                      16777216.0L <= 0.5L;
    p.setGravityModifier(CRD_UNIFORM, 2, 9, true);
    check(p.m_sampledValue == (sign ? -sample : sample) && Rand.m_seed == expected.m_seed,
          "uniform gravity draws value before relative sign");
    p.setGravityModifier(static_cast<ContRandDist>(77), 2, 9, false);
    check(p.m_sampledValue == 0, "unknown gravity distribution produces the shipped zero sample");
    Rand.m_seed = saved;
}

void curves()
{
    ConstructorStorage<RopeTemplateDefaults> ropeTemplateStorage;
    check(ropeTemplateStorage.get().m_awakeTime == 0,
          "unset rope awake time is deterministic in reused storage");
    ConstructorStorage<ReplenishingAmmoCompTemplate> replenishStorage;
    ReplenishingAmmoCompTemplate& replenish = replenishStorage.get();
    check(replenish.getAbilityDrainPerTick() == 0,
          "unset replenishing drain cache is deterministic in reused storage");
    check(replenish.getAbilityStrengthPerTick() == 0 && replenish.getAbilityStrength() == 1,
          "unauthored replenishing strength keeps its zero cache independently of its public default");
    replenish.setAbilityMaterial(7);
    check(replenish.getAbilityDrainPerTick() == 0,
          "enabling replenishment without a drain keeps zero consumption");
    replenish.setAbilityDrain(30);
    check(replenish.getAbilityDrainPerTick() == 1 && replenish.getAbilityDrain() == 30,
          "authored replenishing drain replaces the cache through the production setter");
    ConstructorStorage<SupplyDepotTemplate> depotStorage;
    SupplyDepotTemplate& depot = depotStorage.get();
    check(depot.m_maxHealth == 0 && depot.m_initialHealth == -1,
          "depot health limit is deterministic while the unlimited sentinel remains active");
    depot.setHealth(60, 0.5f, 0.25f);
    check(depot.m_maxHealth == 60 && depot.m_initialHealth == 60,
          "depot health setter replaces both values together");
    ConstructorStorage<KitDefaults> kitStorage;
    check(kitStorage.get()._list1E0.empty()
          && kitStorage.get()._list1E0.begin() == kitStorage.get()._list1E0.end(),
          "kit constructs the original empty integer list");
    ThrownFireCompTemplate thrownDefinition;
    ConstructorStorage<ThrownDefaults> thrownStorage(&thrownDefinition);
    ThrownDefaults& thrown = thrownStorage.get();
    check(thrown.m_reloadStartedAtTick == 0,
          "thrown reload tick has deterministic storage before its first reload");
    check(!thrown.m_reloading && !thrown.m_requestingFire && !thrown.m_pendingFireStop
          && thrown.m_fireCompleteAtTick == 0,
          "thrown suffix flags and completion tick retain original defaults");
    check(std::memcmp(&thrown.m_thrownProjectileOrigin, &Mat4::getIdentity(), sizeof(Mat4)) == 0,
          "thrown projectile origin starts as identity");
    const unsigned int previousTick = WorldPref::mTickCount;
    WorldPref::mTickCount = 137;
    thrown.reload(static_cast<ReloadState>(0));
    check(thrown.m_reloadStartedAtTick == 137 && thrown.m_reloading && thrown.m_reloadAtTick == 0,
          "thrown reload records its own tick and preserves the base reload tick");
    WorldPref::mTickCount = previousTick;
    ConstructorStorage<SoldierDefaults> soldierStorage;
    SoldierDefaults& soldier = soldierStorage.get();
    const unsigned int soldierFirst[] = {0x41a00000u, 0x40a00000u, 0x3f000000u, 0x3e4ccccdu};
    const unsigned int soldierLast[] = {0x3ca3d70au, 0x3f733333u, 0x3e4ccccdu};
    for (int i = 0; i < 4; ++i)
        check(soldier.m_unresolved1F4[i] == soldierFirst[i], "soldier first scalar block retains image bits");
    check(soldier.m_unresolved204.empty(), "soldier unresolved template name starts empty");
    check(soldier.m_unresolved208 == 0, "soldier unresolved template cache starts null");
    {
        // [TEMP] Test only the production lookup block, without constructing a live
        // soldier or substituting its animation/physics lifecycle.
        struct Lookup : ObjectTemplateManager
        {
            mutable unsigned int calls = 0;
            mutable std::string name;
            IObjectTemplate* result = 0;
            IObjectTemplate* getTemplate(const std::string& value) const override
            { ++calls; name = value; return result; }
        } lookup;
        ObjectTemplateManager* const saved = objectTemplateManager;
        objectTemplateManager = &lookup;
        soldier.resolveTemplateCache();
        check(lookup.calls == 1 && lookup.name.empty() && !soldier.m_unresolved208,
              "soldier cache lookup forwards even an empty name and retains a null result");
        soldier.m_unresolved204 = "fixture";
        lookup.result = &kitStorage.get();
        soldier.resolveTemplateCache();
        check(lookup.calls == 2 && lookup.name == "fixture"
              && soldier.m_unresolved208 == lookup.result,
              "soldier cache retries a failed lookup and stores the borrowed result");
        lookup.result = 0;
        soldier.resolveTemplateCache();
        check(lookup.calls == 2 && soldier.m_unresolved208 == &kitStorage.get(),
              "soldier cache keeps a successful lookup without another manager call");
        objectTemplateManager = saved;
    }
    for (int i = 0; i < 3; ++i)
        check(soldier.m_unresolved20C[i] == soldierLast[i], "soldier final scalar block retains image bits");
    ConstructorStorage<CameraDefaults> cameraStorage;
    CameraDefaults& camera = cameraStorage.get();
    const unsigned int cameraBits[] = {0, 0, 0x3f800000u, 0x3f800000u,
        0, 0, 0xbf800000u, 0x3f800000u, 0, 0x3f800000u, 0, 0x3f800000u,
        0x3f800000u, 0, 0, 0x3f800000u, 0xbf800000u, 0, 0, 0x3f800000u};
    for (int i = 0; i < 20; ++i)
        check(floatBits(camera.m_unresolved270[i]) == cameraBits[i], "camera record retains image bits");
    HeightmapDefaults heightmap;
    // ELF 0837DD8F; BF2.exe 006F4A0B; dedicated PE 006A92DB.
    check(heightmap.m_rayHitKind == -1, "heightmap ray hit starts with the no-water sentinel");
#if !DEDICATED
    // BF2.exe 0x00561F39 copies the default as integer bits, including sNaNs.
    OverTimeDistribution resetCurve;
    const unsigned int resetBits = 0x7f812345;
    std::memcpy(&resetCurve.m_field00, &resetBits, sizeof(resetBits));
    resetCurve.setKey(32, 4);
    resetCurve.reset();
    bool resetMatches = true;
    for (float& sample : resetCurve.m_samples)
        resetMatches = resetMatches && std::memcmp(&sample, &resetBits, sizeof(resetBits)) == 0;
    check(resetMatches && resetCurve.m_authored[0] == 0 && resetCurve.m_authored[1] == 0 &&
          resetCurve.m_authored[2] == 0 && resetCurve.m_authored[3] == 0,
          "561F39 resets all samples as bits and clears all four mask words");
    // BF2.exe 0x00561F5A calls generateDistribution after the authored-bit store.
    OverTimeDistribution generated(1);
    generated.setKeyAndGenerate(32, 3);
    check(generated.m_authored[1] == 1 && generated.m_samples[16] == 2 && generated.m_samples[101] == 3,
          "561F5A stores a key, crosses the mask boundary and regenerates the tail");
#endif
    // ELF 0x082013A0 / BF2.exe 0x00561F8A: tail search and inclusive interpolation.
    OverTimeDistribution empty(3.0f);
    empty.m_samples[101] = 9;
    empty.generateDistribution();
    bool constant = true;
    for (float sample : empty.m_samples) constant = constant && sample == 3;
    std::ostringstream emptyText;
    emptyText << empty;
    check(constant && emptyText.str().empty() && empty.m_authored[3] == 0,
          "empty curve extends sample zero without authoring the tail");

    OverTimeDistribution single;
    std::istringstream singleText("50/2;");
    singleText >> single;
    bool tail = true;
    for (int i = 50; i <= 101; ++i) tail = tail && single.m_samples[i] == 2;
    std::ostringstream authoredText;
    authoredText << single;
    check(single.m_samples[0] == 1 && single.m_samples[25] == 1.5f && tail &&
          authoredText.str() == "50/2" && singleText.eof() == false && singleText.peek() == EOF,
          "one parsed key interpolates from zero and holds through 101 without serializing generated samples");

    OverTimeDistribution atZero;
    atZero.setKey(0, 2);
    atZero.generateDistribution();
    check(atZero.m_samples[1] == 2 && atZero.m_samples[101] == 2,
          "a lone key at zero fills the entire tail");

    OverTimeDistribution two;
    std::istringstream twoText("20/3|50/6;");
    twoText >> two;
    check(two.m_samples[10] == 2 && two.m_samples[20] == 3 && two.m_samples[35] == 4.5f &&
          two.m_samples[50] == 6 && two.m_samples[75] == 6 && two.m_samples[101] == 6,
          "two parsed keys retain both segments and extend the final value");

    OverTimeDistribution at100;
    at100.setKey(100, 5);
    at100.generateDistribution();
    check(at100.m_samples[50] == 3 && at100.m_samples[100] == 5 && at100.m_samples[101] == 1,
          "key 100 returns before the fallback can touch sample 101");
    at100.setKey(101, 7);
    at100.setKey(50, 3);
    at100.generateDistribution();
    check(at100.m_samples[100] == 5 && at100.m_samples[101] == 7 &&
          (at100.m_authored[3] & 32), "an authored 101 survives the return at key 100");

    OverTimeDistribution at101;
    at101.setKey(101, 102);
    at101.generateDistribution();
    check(at101.m_samples[0] == 1 && at101.m_samples[50] == 51 && at101.m_samples[101] == 102,
          "an authored 101 is an interpolation endpoint");
    at101.setKey(50, 51);
    at101.generateDistribution();
    check(at101.m_samples[75] == 76 && at101.m_samples[101] == 102,
          "the final segment preserves authored 101 instead of copying the preceding key");

    OverTimeDistribution rounded;
    rounded.setKey(0, 0.1f); rounded.setKey(99, 0.9f);
    rounded.generateDistribution();
    unsigned int bits;
    std::memcpy(&bits, &rounded.m_samples[1], sizeof(bits));
    check(bits == 0x3ddd5979u, "x87 products and quotient narrow only at the sample store");

    OverTimeDistribution infinite;
    infinite.setKey(0, std::numeric_limits<float>::infinity());
    infinite.setKey(1, 2);
    infinite.generateDistribution();
    check(std::isinf(infinite.m_samples[0]) && std::isnan(infinite.m_samples[1]) &&
          std::isnan(infinite.m_samples[101]),
          "inclusive endpoint arithmetic retains zero-times-infinity and propagates its NaN");
    OverTimeDistribution signedZero(-0.0f);
    signedZero.generateDistribution();
    check(std::signbit(signedZero.m_samples[0]) && std::signbit(signedZero.m_samples[101]),
          "inclusive empty-curve arithmetic preserves negative zero");

    EngineCurves engine;
    // ELF 0x82A3D20/0x82A3DA3; BF2.exe 0x652036/0x652078 and
    // dedicated PE 0x60A464/0x60A4AE pass 1.0f to the distribution constructor.
    check(engine.m_distributionA.m_field00 == 0x3f800000 &&
          engine.m_distributionB.m_field00 == 0x3f800000,
          "engine distribution default words retain binary32 one");
    // ELF 0x82A3E4A / BF2.exe 0x652089 / dedicated PE 0x60A55E.
    check(floatBits(engine.m_noPropellerEffectAtSpeed) == 0x42c80000u,
          "engine propeller effect speed defaults to 100");
#if !DEDICATED || defined(_WIN32)
    const unsigned int inertiaBits = 0x41440520u; // BF2.exe 0x6521A7 / dedicated PE 0x60A5ED.
#else
    const unsigned int inertiaBits = 0x4144051fu; // ELF 0x82A3EFA.
#endif
    check(floatBits(engine.m_newCar2WheelInertia) == inertiaBits,
          "engine wheel inertia retains the image-specific low bit");
    check(engine.m_distributionA.m_samples[100] == 0.7f && engine.m_distributionA.m_samples[101] == 0.85f &&
          engine.m_distributionB.m_samples[100] == 0.94f && engine.m_distributionB.m_samples[101] == 1.1f,
          "engine defaults retain the tail propagated before authoring key 100");

    // ELF 0x8294D41 / BF2.exe 0x61AFD6 / dedicated PE 0x5BA596.
    SeekClosestTargetCompTemplate seeker;
    check(floatBits(seeker.getMaxTargetDistance()) == 0x461c3c00u,
          "closest-target seek distance defaults to 9999");
    // ELF 0x819E958 / BF2.exe 0x5FBEEB / dedicated PE 0x597FAB.
    SeatDefaults seat;
    check(floatBits(seat.m_damageForBeingOutSideWorld) == 0x497423f0u,
          "player-control outside-world damage defaults to 999999");

    // ELF 0x81FBAC3 / BF2.exe 0x6436D9 / dedicated PE 0x5FAFA9: emitter LOD distance cap.
    EffectBundleTemplate effect;
    check(floatBits(effect.m_field308) == 0x43fa8000u,
          "effect bundle LOD distance defaults to 501");
    Sink defaultEffect;
    check(effect.makeScript(&defaultEffect)
          && defaultEffect.text.find("ObjectTemplate.lodDistance ") == std::string::npos,
          "effect writer omits the original 501 LOD distance");
    effect.m_field308 = 500.0f;
    Sink authoredEffect;
    check(effect.makeScript(&authoredEffect)
          && authoredEffect.text.find("ObjectTemplate.lodDistance 500\n") != std::string::npos,
          "effect writer retains an authored 500 LOD distance");

    ParticleTemplate p;
    p.setSizeOverTime(0, -2);
    check(p.m_sizeOverTime.m_samples[50] == 2 && p.m_sizeOverTime.m_samples[101] == 2,
          "a single particle key changes the full unauthored tail");
    p.setSizeOverTime(100, -6);
    check(p.m_sizeOverTime.m_samples[0] == 2 && p.m_sizeOverTime.m_samples[50] == 4 &&
          p.m_sizeOverTime.m_samples[100] == 6 && p.m_sizeOverTime.m_samples[101] == 2,
          "size curve stores absolute keys and leaves the previous tail at key 100");
    p.setSizeOverTime(101, -0.0f);
    check(!std::signbit(p.m_sizeOverTime.m_samples[101]), "size key clears negative-zero sign");
    p.setGravityModifierOverTime(31, -2); p.setGravityModifierOverTime(32, -3);
    check((p.m_gravityModifierOverTime.m_authored[0] & 0x80000000u) &&
          (p.m_gravityModifierOverTime.m_authored[1] & 1) &&
          p.m_gravityModifierOverTime.m_samples[32] == -3, "gravity curve crosses authored-mask word boundary");
    p.setDragOverTime(101, -7);
    check(p.m_dragOverTime.m_samples[101] == -7, "drag accepts signed key at upper boundary");
    const OverTimeDistribution before = p.m_dragOverTime;
    p.setDragOverTime(-1, 22); p.setDragOverTime(102, 33);
    p.clearDragOverTime(-1, 10); p.clearDragOverTime(10, 102); p.clearDragOverTime(10, 9);
    check(std::memcmp(&before, &p.m_dragOverTime, sizeof(before)) == 0, "invalid curve edits do nothing");
    p.clearGravityModifierOverTime(31, 32);
    check(p.m_gravityModifierOverTime.m_authored[0] == 0 && p.m_gravityModifierOverTime.m_authored[1] == 0 &&
          p.m_gravityModifierOverTime.m_samples[32] == 1, "clear restores the curve default and authored bits");
    p.clearDragOverTime(0, 101);
    check(p.m_dragOverTime.m_samples[101] == 1 && p.m_dragOverTime.m_authored[3] == 0,
          "clear includes upper endpoint");
    p.clearSizeOverTime(0, 100);
    check(p.m_sizeOverTime.m_samples[100] == 1.0f / 101.0f && p.m_sizeOverTime.m_samples[101] == 0 &&
          (p.m_sizeOverTime.m_authored[3] & 32), "each clear regenerates before removing the next key");
}

void envAndCollision()
{
    EnvMapTemplate value;
    value.setSize(7); value.setIsStatic(false);
    check(value.getSize() == 0 && value.getIsStatic(), "absent environment descriptor retains zero/static defaults");
    CollisionMeshTemplate mesh;
    mesh.debugInfoToLog(7);
    check(mesh.m_lods.empty(), "empty collision diagnostic walk leaves geometry untouched");
}
}

int main()
{
    std::signal(SIGSEGV, [](int) {
        void* frames[40];
        const int count = backtrace(frames, 40);
        backtrace_symbols_fd(frames, count, STDERR_FILENO);
        _exit(139);
    });
    std::fprintf(stderr, "fx/sound: fixture services\n");
    eventManager = new EventManager;
    // [TEMP] Match the template-save fixture's manager setup for SoldierTemplate teardown.
    dice::anim::animationSystemTemplateManager = new dice::anim::AnimationSystemTemplateManager;
    Services services;
    classManager = &services;
    Paths paths;
    ObjectTemplateManager* previous = objectTemplateManager;
    objectTemplateManager = &paths;
    std::fprintf(stderr, "fx/sound: scripts\n");
    scripts(paths);
    std::fprintf(stderr, "fx/sound: distributions\n");
    distributions();
    std::fprintf(stderr, "fx/sound: curves\n");
    curves();
    std::fprintf(stderr, "fx/sound: environment and collision\n");
    envAndCollision();
    std::fprintf(stderr, "fx/sound: particle lifecycle\n");
    particleLifecycle(services);
    const int particleFailures = checkTailParticles();
    objectTemplateManager = previous;
    std::printf("fx/sound: %d checks, %d failures\n", checks, failures);
    return failures || particleFailures ? 1 : 0;
}
#endif
