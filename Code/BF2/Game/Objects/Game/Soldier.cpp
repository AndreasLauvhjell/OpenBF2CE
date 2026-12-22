// Path: attested by __FILE__; recovered from the symbolized ELF.
// Infantry lifecycle, input, equipment, movement and animation. Read Soldier.h for layout.
// Server animation feeds collision skeletons. Item index 0 is deliberately not returned.
// Keep camera, kit and animation order; remaining [FRONTIER] bodies stay explicit.


#include "Soldier.h"
#include "../../../Platform/X87Compat.h"
#include "../../../Physics/SoldierArithmetic.h"
#include "../../../Physics/SoldierAnimationArithmetic.h"
#include "../../../Physics/SoldierInputArithmetic.h"
#include "../../../Physics/SoldierPlayerInputArithmetic.h"
#include "../../../Physics/SoldierContactArithmetic.h"
#include "../../../Physics/DragArithmetic.h"
#include "../GeometryPartAccess.h"   // named geometry operations (non-MSVC)

#include <cmath>
#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "../../../Core/FreeAimSources.h"          // free aim: where the turn came from
#include "SoldierTemplate.h"
#include "Kit.h"
#include "KitTemplate.h"                   // addWeapon's m_defaultWeaponIndex match
#include "../Item.h"                       // IItemObject faces - addItem / enableItem / setActiveWeapon
#include "../GenericFireArmTemplate.h"     // isSelectable / the gas-mask + NVG device flags
#include "../Weapons/GenericFireArm.h"     // primary-vtable firearm calls
#include <typeinfo>
#include "../Weapons/BipodComponents/DefaultBipodComp.h"   // [CHOSEN, not recovered] bipod deploy
#include "../IItemTemplate.h"              // addWeapon's default-weapon match
#include "../../../Core/Debug.h"           // the four attested Soldier.cpp Debug lines
#include "../../../Scene/Object/ObjectUtil.h"   // world::updateFlagsRecursive
#include "../../../Physics/PhysicsUtil.h"  // isPhysicsDisabled / disablePhysics
#include "../../Python/PythonHost.h"       // buildArgs + handleEvent(PlayerChangeWeapon)
#include "../../Python/PyRef.h"
#include "../../Utility/Vars.h"            // the tuning farm - the _0ii_172 var registrations
#include "../../../Sound/SoldierSound.h"   // the ctor makes one
#include "../../../Sound/NullSound.h"
#include "../../../Animation/BoneAnimation/Skeleton.h"   // initAnimation makes two
#include "../../../Animation/BoneAnimation/RagDoll.h"
#include "../../../Animation/BoneAnimation/AnimationSystem.h"   // the manager at ds:0x8AB0F88
#include "../../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"   // "fallingWeapon"
#include "../ICameraObject.h"
#include "../../../Core/TempFpPoseCamLog.h"   // [TEMP] BF2_LOG_FPPOSECAM
#include "../IObject.h"
#include "../IAnimatedBundle.h"         // getCollisionSkeleton restores the active item's rig
#include "../IWeaponObject.h"
#include "../IObjectTemplate.h"
#include "../IPlayerControlObjectTemplate.h"
#include "../IPlayer.h"
#include "TempBotAimLog.h"                       // [TEMP] BF2_LOG_BOTAIM
#include "../Base/SimpleObjectTemplate.h"
#include "../ObjectLayoutAccess.h"
#include <string>                                             // playDamageAnimations' trigger names
#include <map>                                                // [CHOSEN, not recovered] the kit ghosts
#include <set>                                                // [CHOSEN, not recovered] dropped weapons
#include <cctype>                                             // [CHOSEN, not recovered] sibling item names
#include "../GameLogicComp/IArmorGLComp.h"                     // getLastHitDirection / getLastHitBoneIndex
#include "../../IGameLogic.h"                    // gameLogic - addPco (+0x194)
#include "../../../Core/EventManager.h"          // eventManager - enter()'s AI event
#include "../GameLogicComp/ArmorGLComp.h"        // handleMessage reads the armor status
#include "../../../AI/AIInterface/AIInstance.h"  // the AI singleton, ds:0x8AC37F8
#include "../../../Core/BotSkillSettings.h"   // [CHOSEN, not recovered] openbf2.sv.bot.*FollowsTickrate
#if !DEDICATED
#include "../Fx/EffectBundle.h"
#include "../Fx/GroundBlood.h"                    // [CHOSEN, not recovered] blood pools under bodies
#include "../../../Math/Plane3.h"
#include "../../../Core/Random.h"
#include "../../../Geom/IGeometryTemplate.h"
#include "../../../Physics/CollisionMesh.h"
#include "SoldierHapticProfile.h"                // ledger N2: the control-box profile switch (HapticSettings)
#include "../PlayerControlObjectTemplate.h"       // onEnter's unchecked +0x22C template view
#include "../../HapticSettings.h"
#include "../../Main/BF2ClientSeams.h"           // g_hapticSettings ds:0x987394, hudManager ds:0xA10890
#include "../../../Menu/BF2HudManager.h"         // onManDown, BF2HudManager +0x350
#include "../../../Menu/HudVehicleInformation.h" // the revive's updateHudMode (0x78B870)
#include "../../../Menu/Bf2MenuMapNode.h"
#endif
#include "../../../AI/AIInterface/BFKnowledge/IAIObject.h"   // init()'s lock bracket, the revive's init()
#include "../../GameServer/ServerSettings.h"     // serverSettings - the man-down time
#include "../../GameLogic/ServerGameLogic.h"     // the kit handout on revive
#include "../../../Scene/Object/PlayerManager.h" // playerManager - the medic call
#include "../../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../../Core/Ids.h"
#include "../../../Physics/PointPhysicsNode.h"
#include "../../../Physics/SoldierResponse.h"
#include "../../../Physics/HeightmapCluster.h"   // getWaterLevelInWorldCoords
#include "../../../Physics/MaterialManager.h"    // handleCollision's barbwire lookup
#include "../../../Physics/Material.h"           // Material::getIsBarbwire (IMaterial slot 27)
#include "../../IGame.h"                         // game->queryInterface(IID_IGameServer)
#include "../ISpawnPoint.h"     // setProneOnSpawn - updateSoldierSpawnPoint
#include "../../../Core/System.h"                // WorldPref::getTickCount
#include "../../../Core/TempVoiceLog.h"          // [TEMP] voice loop log
#include "../../../Math/Mat4.h"
#include "../../../Scene/Object/ObjectManager.h"     // intersectLine / postMessage - dropKit, exitPlayer
#include "../../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h" // handleFrameUpdate's active-weapon reconciliation
#include "../../../Scene/Object/ObjectPredicator.h"  // ProjectileVsTargetPredicator - dropKit's ray
#include "../../../Sound/BfSound.h"                  // g_bfSound - stopTinnitus
#include "../../SingletonServer.h"                   // m_iNametagManager - stopManDownEffect's client arm
#include "../../Main/Game.h"                         // isDedicated() - the same arm (inline true on the server)
#include "../../../Scene/Object/WorldObjTemplPortal/PortalManager.h"   // purgePortalPassingObject (SimpleObject)
#include "../../../Scene/Object/ObjectUtil.h"    // setNetworkableComp
#include "../../../Core/SimulationTickRate.h"   // [CHOSEN, not recovered] shared simulation tick-rate constants
#include "../../../Core/TickWindowSettings.h"   // [CHOSEN] openbf2.sv.tickrate.fixes
#include "../../../Core/RecoilSettings.h"       // [CHOSEN, not recovered] openbf2.sv.recoil.*
#include "../../Common/HeadMaterial.h"           // [CHOSEN, not recovered] the helmet drop's head test
#include "HelmetDrop.h"                          // armHeadKillHelmetDrop
#include "../Fx/DroppedGear.h"                   // holdDroppedHeadwear
#include "../../../Core/TempHelmetLog.h"         // [TEMP] helmet drop log
#include "PortholeSeat.h"                        // [CHOSEN, not recovered] porthole seats
#include "../../../Core/TempPortholeLog.h"       // [TEMP] porthole-seats-tested
#include "../../../Geom/GeometryInstanceData.h"  // [TEMP] helmet log: the two opacity factors
#include <chrono>                                // [TEMP] helmet log: sample times
#include "../../../Core/TempFallWeaponLog.h"     // [TEMP] falling weapon log
#include "../../../Core/TempRecoilKickLog.h"    // [TEMP] BF2_LOG_RECOILKICK
#include "RagdollDeath.h"                        // [CHOSEN, not recovered] ragdoll_death::forget

namespace dice {
namespace hfe {
namespace world {

// Object-hierarchy discovery helpers shared with controlled vehicles.
void findCameras(IObject* root, int pcoId, std::map<int, ICameraObject*>& out);
// written in PlayerControlObjectHelpers.cpp (0x81200E0, 485 B); declared at file scope in
// world the way that file's neighbours are, because the tree has no header for them.
void findSpawnPoints(IObject* root, std::vector<IObject*>& out);

} // namespace world


namespace world {
ICameraObject* getCommanderCameraForPlayer(const IPlayer* player);   // written in Player.cpp
void postInitCameras(IObject* root);
void findPlayerInputObjects(IObject* root, std::list<IObject*>& out, bool stopAtMatchingRoot);

// Shared services used by soldier movement, collision and presentation.
extern IBase* heightmapCluster;                  // ds:0x8ABAF24 - Core/Globals.cpp
extern IBase* materialManager;                   // ds:0x8AD2820 - Core/Globals.cpp

// Console-backed soldier tuning. Pose and speed tables capture values at static initialization.
// Swim pose rows reuse sprint variable names, so their values alias the sprint row.
namespace {

#if !DEDICATED
// BF2.exe 0x854340..0x8543B1: client footstep tuning, in registration order.
float* const g_footstepCullDistance = Vars::getFloat("soldier-footstep-effect-cull-distance", 20.0f);
float* const g_footstepOffsetY = Vars::getFloat("soldier-footstep-offset-y", -0.99f);
float* const g_footstepOffsetStand = Vars::getFloat("soldier-footstep-offset-dof-stand", 0.13f);
float* const g_footstepOffsetProne = Vars::getFloat("soldier-footstep-offset-dof-prone", 0.0f);
// BF2.exe 0x85B0D0..0x85B184; client effect tuning, absent from the dedicated bodies.
float* const g_throwHelmetVar = Vars::getFloat("soldier_throwHelmet", 0.025f);
// [CHOSEN, not recovered] The helmet's extra throw in metres per second: along the killing shot, and
// straight up. Retail has neither; its throw is the 0.001 m/s of soldier_throwHelmet.
float* const g_throwHelmetKickVar = Vars::getFloat("soldier_throwHelmetKick", 8.0f);
float* const g_throwHelmetLiftVar = Vars::getFloat("soldier_throwHelmetLift", 3.0f);
float* const g_throwGunVar = Vars::getFloat("soldier_throwGun", 0.025f);
float* const g_throwGunForwardVar = Vars::getFloat("soldier_throwGunForward", 1.0f);
float* const g_dropMinVar = Vars::getFloat("soldier-drop-min", 0.5f);
float* const g_dropMaxVar = Vars::getFloat("soldier-drop-max", 1.5f);   // BF2.exe 0x85B150 registers min 0.5

// BF2.exe 0x440030, inlined at 0x61D04B/0x61D089/0x61D0C7.
// [INFERRED] Helper name. Keep the shared Rand state and the signed shift before scaling.
double fallingFxRandom(float lower, float upper)
{
    const int value = (static_cast<int>(Rand.getRaw() | 0x80u) >> 7) + 1;
    return static_cast<double>(value) * (static_cast<double>(upper) - lower)
        * (1.0 / 16777216.0) + lower;
}

// BF2.exe 0x61D02C..0x61D143 / 0x61D2BB..0x61D38B. Draw x, y, z in order;
// x/y are materialized floats, whereas z remains an intermediate until the final vector store.
Vec3 fallingFxSpin()
{
    float extent = *g_dropMaxVar - *g_dropMinVar;
    const float x = static_cast<float>(fallingFxRandom(-extent, extent));
    extent = *g_dropMaxVar - *g_dropMinVar;
    const float y = static_cast<float>(fallingFxRandom(-extent, extent));
    extent = *g_dropMaxVar - *g_dropMinVar;
    const double z = fallingFxRandom(-extent, extent);
    const Vec3 spin = {
        x + (x > 0.0f ? *g_dropMinVar : -*g_dropMinVar),
        y + (y > 0.0f ? *g_dropMinVar : -*g_dropMinVar),
        static_cast<float>(z + (z > 0.0 ? *g_dropMinVar : -*g_dropMinVar))
    };
    return spin;
}

// [CHOSEN, not recovered] Bodies that have already dropped their weapon in this life, by object id. The
// parachute drop happens at death; a later die animation or kit drop must not drop a second one.
std::set<unsigned int> s_weaponGone;

#if !DEDICATED
// The parachute this object hangs under, or null.
IObject* parachuteAbove(IObject* object)
{
    for (IObject* parent = object->getParent(); parent; parent = parent->getParent())
        if (parent->getTemplate()->getClassID() == CID_ParachuteTemplate)
            return parent;
    return 0;
}
#endif

// [CHOSEN, not recovered] Head-kill shot directions by soldier object id, from KilledByData. A gunner in a
// seat gets no lastHitDirection on his armor, so the drop reads it from here.
std::map<unsigned int, Vec3> s_headShotDirection;

// The same cross product PhysicsNode::getTangentSpeed uses for w x r.
Vec3 crossVec(const Vec3& a, const Vec3& b)
{
    const Vec3 c = { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
    return c;
}

float dotVec(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// [CHOSEN, not recovered] Spin of headwear knocked off by a bullet travelling along `direction` (world
// space, any length). Rotational speed is a world-space vector here.
//   Pitch: up x d. The front edge (the side the bullet comes from) moves up, so a shot from the front lifts the
//   forehead and turns the helmet over backwards.
//   Yaw: r x d / 0.12 m, with r the impact point minus the head centre, minus its parts along d and up. The hit
//   side moves away from the shooter: a hit left of centre spins the helmet to the left. Without an impact this
//   client saw, a small random yaw.
// Returns false when the shot is too steep to give a pitch axis.
bool headwearShotSpin(const Vec3& direction, bool hasImpact, const Vec3& impact, const Vec3& headCentre,
                      Vec3& spin)
{
    const float length = sqrtf(dotVec(direction, direction));
    if (length < 0.001f)
        return false;
    const Vec3 d = { direction.x / length, direction.y / length, direction.z / length };
    const Vec3 up = { 0.0f, 1.0f, 0.0f };
    Vec3 pitchAxis = crossVec(up, d);
    const float pitchLength = sqrtf(dotVec(pitchAxis, pitchAxis));
    if (pitchLength < 0.2f)                         // within about 12 degrees of straight up or down
        return false;
    const float pitch = droppedHeadwearSpin() / pitchLength;
    spin.x = pitchAxis.x * pitch;
    spin.y = pitchAxis.y * pitch;
    spin.z = pitchAxis.z * pitch;

    const float yawSpin = droppedHeadwearSpinYaw();
    if (hasImpact)
    {
        Vec3 r = { impact.x - headCentre.x, impact.y - headCentre.y, impact.z - headCentre.z };
        const float alongD = dotVec(r, d);
        r.x -= d.x * alongD; r.y -= d.y * alongD; r.z -= d.z * alongD;
        const float alongUp = dotVec(r, up);
        r.x -= up.x * alongUp; r.y -= up.y * alongUp; r.z -= up.z * alongUp;
        const float side = sqrtf(dotVec(r, r));
        const float kHeadRadius = 0.12f;
        const float clampedSide = side > 0.15f ? 0.15f : side;
        if (side > 0.001f)
        {
            const Vec3 yaw = crossVec(r, d);        // |r x d| = side; tangent at r points along d
            const float scale = yawSpin * clampedSide / (side * kHeadRadius);
            spin.x += yaw.x * scale;
            spin.y += yaw.y * scale;
            spin.z += yaw.z * scale;
        }
    }
    else
    {
        spin.y += static_cast<float>(fallingFxRandom(-0.3f * yawSpin, 0.3f * yawSpin));
    }

    const float total = sqrtf(dotVec(spin, spin));
    const float cap = droppedHeadwearSpinMax();
    if (total > cap)
    {
        spin.x *= cap / total;
        spin.y *= cap / total;
        spin.z *= cap / total;
    }
    return true;
}
#endif

float* const g_soldierTimeToEnableWeaponVar =
    Vars::getFloat("soldier-timeToEnableWeapon", 1.25f);
float* const g_lookFactorXVar          = Vars::getFloat("phy-soldier-look-factor-x", 5.0f);
float* const g_lookFactorYVar          = Vars::getFloat("phy-soldier-look-factor-y", 5.0f);
float* const g_speedToVelocityVar     = Vars::getFloat("phy-soldier-speed-factor", 1.0f);
float* const g_jumpFactorVar          = Vars::getFloat("phy-soldier-jump-factor", 1.0f);
float* const g_jumpLengthFactorVar    = Vars::getFloat("phy-soldier-jump-length-factor", 0.98f); // raw 0x3F7AE148
float* const g_inputPressRateVar      = Vars::getFloat("phy-soldier-acceleration", 0.2f);
float* const g_inputReleaseRateVar    = Vars::getFloat("phy-soldier-deceleration", 0.2f);
// Prone crushing uses the drowning damage rate and damage type.
float* const g_skydiveAtSpeedVar      = Vars::getFloat("phy-soldier-skydiveat-speed", -10.0f);
float* const g_skydiveSpeedVar        = Vars::getFloat("phy-soldier-skydive-speed", 15.0f);
float* const g_soldierDrownDamageVar  = Vars::getFloat("soldier-drown-damage", 8.0f);
float* const g_sprintSpeedVar         = Vars::getFloat("phy-soldier-sprint-speed", 7.0f);
float* const g_runSpeedVar            = Vars::getFloat("phy-soldier-run-speed", 3.9f);
float* const g_walkSpeedVar           = Vars::getFloat("phy-soldier-walk-speed", 1.5f);
float* const g_crouchSpeedVar         = Vars::getFloat("phy-soldier-crouch-speed", 2.0f);
float* const g_crawlSpeedVar          = Vars::getFloat("phy-soldier-crawl-speed", 0.8f);
float* const g_swimSpeedVar           = Vars::getFloat("phy-soldier-swim-speed", 2.0999999f);
float* const g_swimCrawlSpeedVar      = Vars::getFloat("phy-soldier-swimcrawl-speed", 3.6450002f);  // raw 0x406947AE
float* const g_jumpSpeedFactorVar     = Vars::getFloat("phy-soldier-inair-speed", 2.0f);
float* const g_maxTurnRatePerTickVar  = Vars::getFloat("soldier-lookSideRestore", 4.0f);
float* const g_proneWaterClearanceVar = Vars::getFloat("soldier-prone-inwater-limit", 1.1f);
float* const g_fireDelayAfterJumpVar  = Vars::getFloat("fire-delay-after-jump", 1.0f);
float* const g_proneDelayAfterJumpVar = Vars::getFloat("prone-delay-after-jump", 1.0f);
float* const g_poseUpTimerAVar        = Vars::getFloat("jump-delay-after-prone", 1.0f);
float* const g_poseDownTimerVar       = Vars::getFloat("stand-delay-from-prone", 1.0f);
float* const g_poseUpTimerBVar        = Vars::getFloat("prone-delay-from-stand", 1.0f);
float* const g_sprintRechargeDelayAfterJumpVar =
    Vars::getFloat("sprint-recharge-delay-after-jump", 1.0f);
float* const g_poseUpTimerCVar        = Vars::getFloat("fire-delay-from-prone", 0.6f);
float* const g_cameraFollowProneVar   = Vars::getFloat("camera-movement-speed-on-prone", 0.5f);
float* const g_cameraFollowCrouchVar  = Vars::getFloat("camera-movement-speed-on-crouch", 0.5f);
float* const g_cameraFollowDefaultVar = Vars::getFloat("camera-movement-speed-on-stand", 0.5f);

Vec3 lookMaxAngleDefault()
{
    Vec3 v; v.x = 40.0f; v.y = 85.0f; v.z = 0.0f;    // raw 0x42200000 / 0x42AA0000 / 0
    return v;
}
Vec3* const g_lookAngleLimitsVar = Vars::getVec3("soldier-lookMaxAngle", lookMaxAngleDefault());
float* const g_soldierStandingHeightVar =
    Vars::getFloat("coll-soldier-stand-height", 1.7f);                        // raw 0x3FD9999A
float* const g_soldierRadiusVar =
    Vars::getFloat("coll-soldier-radius", 0.25f);
// handleFrameUpdate's man-down smoothing pair. Both ports register these consecutively, speed
// first: ELF pointer slots 0x8AAD8B8 / 0x8AAD8BC, PE 0x885924 / 0x88592C.
float* const g_soldierManDownSpeedVar =
    Vars::getFloat("soldier-mandown-speed", 3.0f);
float* const g_soldierManDownRotSpeedVar =
    Vars::getFloat("soldier-mandown-rotspeed", 1.4f);                       // raw 0x3FB33333

// The two value tables (.bss 0x8AAD920 / 0x8AAD9E4) and the static-init fill that assembles them.
float g_poseTransitionTableStorage[49];              // diagonal stays zero, as the .bss original
float g_soldierSpeedsStorage[7];

struct SoldierTuningTableFill
{
    SoldierTuningTableFill()
    {
        // the 42 pose vars, in the ELF's registration order (row-major, diagonal skipped) -
        // including the shipped pose-sprint-* rows 5 and 6. {name, default} per slot.
        static const struct { const char* name; float fallback; } kPose[42] = {
            {"pose-crawl-crouch",0.5f},{"pose-crawl-walk",0.5f},{"pose-crawl-run",0.5f},{"pose-crawl-sprint",0.5f},{"pose-crawl-swim",0.5f},{"pose-crawl-swimCrawl",0.5f},
            {"pose-crouch-crawl",0.5f},{"pose-crouch-walk",0.25f},{"pose-crouch-run",0.25f},{"pose-crouch-sprint",0.25f},{"pose-crouch-swim",0.5f},{"pose-crouch-swimCrawl",0.5f},
            {"pose-walk-crawl",0.5f},{"pose-walk-crouch",0.25f},{"pose-walk-run",0.25f},{"pose-walk-sprint",0.25f},{"pose-walk-swim",0.5f},{"pose-walk-swimCrawl",0.5f},
            {"pose-run-crawl",0.5f},{"pose-run-crouch",0.25f},{"pose-run-walk",0.25f},{"pose-run-sprint",0.25f},{"pose-run-swim",0.5f},{"pose-run-swimCrawl",0.5f},
            {"pose-sprint-crawl",0.5f},{"pose-sprint-crouch",0.25f},{"pose-sprint-walk",0.25f},{"pose-sprint-run",0.25f},{"pose-sprint-swim",0.5f},{"pose-sprint-swimCrawl",0.5f},
            // rows 5 and 6 - the copy-pasted sprint names, second/third defaults ignored by Vars
            {"pose-sprint-crawl",0.5f},{"pose-sprint-crouch",0.5f},{"pose-sprint-walk",0.5f},{"pose-sprint-run",0.5f},{"pose-sprint-swim",0.5f},{"pose-sprint-swimCrawl",0.5f},
            {"pose-sprint-crawl",0.5f},{"pose-sprint-crouch",0.5f},{"pose-sprint-walk",0.5f},{"pose-sprint-run",0.5f},{"pose-sprint-swim",0.5f},{"pose-sprint-swimCrawl",0.5f},
        };
        int var = 0;
        for (int row = 0; row < 7; ++row)
            for (int col = 0; col < 7; ++col)
            {
                if (row == col)
                    continue;                        // the diagonal stays zero
                g_poseTransitionTableStorage[7 * row + col] =
                    *Vars::getFloat(kPose[var].name, kPose[var].fallback);
                ++var;
            }

        // the speed table, index order crawl(0)..swimCrawl(6) - the copies at 0x8AAD9E4..
        g_soldierSpeedsStorage[0] = *g_crawlSpeedVar;
        g_soldierSpeedsStorage[1] = *g_crouchSpeedVar;
        g_soldierSpeedsStorage[2] = *g_walkSpeedVar;
        g_soldierSpeedsStorage[3] = *g_runSpeedVar;
        g_soldierSpeedsStorage[4] = *g_sprintSpeedVar;
        g_soldierSpeedsStorage[5] = *g_swimSpeedVar;
        g_soldierSpeedsStorage[6] = *g_swimCrawlSpeedVar;
    }
} g_soldierTuningTableFill;

} // anonymous namespace

// The reader-facing aliases - every movement body below keeps its original spelling, and every
// read goes through the live var, exactly as the ELF's pointer-deref sites do.
const float& g_proneWaterClearance = *g_proneWaterClearanceVar;   // ds:0x8AAD8D0
const float& g_poseUpTimerA        = *g_poseUpTimerAVar;          // ds:0x8AAD8E0
const float& g_poseDownTimer       = *g_poseDownTimerVar;         // ds:0x8AAD8E4
const float& g_poseUpTimerB        = *g_poseUpTimerBVar;          // ds:0x8AAD8E8
const float& g_poseUpTimerC        = *g_poseUpTimerCVar;          // ds:0x8AAD8F0
const float& g_inputPressRate      = *g_inputPressRateVar;        // ds:0x8AAD7C4
const float& g_inputReleaseRate    = *g_inputReleaseRateVar;      // ds:0x8AAD7C8
const float& g_soldierTimeToEnableWeapon =
    *g_soldierTimeToEnableWeaponVar;                               // ds:0x8AAD7AC
const float& g_speedToVelocity     = *g_speedToVelocityVar;       // ds:0x8AAD7B8
const float& g_jumpFactor          = *g_jumpFactorVar;            // ds:0x8AAD7BC
const float& g_jumpLengthFactor    = *g_jumpLengthFactorVar;      // ds:0x8AAD7C0
const float& g_skydiveSpeed        = *g_skydiveSpeedVar;          // ds:0x8AAD7D0
const float& g_lookFactorX         = *g_lookFactorXVar;            // ds:0x8AAD7B0
const float& g_lookFactorY         = *g_lookFactorYVar;            // ds:0x8AAD7B4
const float& g_jumpSpeedFactor     = *g_jumpSpeedFactorVar;       // ds:0x8AAD7F0
const float& g_fireDelayAfterJump  = *g_fireDelayAfterJumpVar;    // ds:0x8AAD8D8
const float& g_proneDelayAfterJump = *g_proneDelayAfterJumpVar;   // ds:0x8AAD8DC
const float& g_sprintRechargeDelayAfterJump =
    *g_sprintRechargeDelayAfterJumpVar;                            // ds:0x8AAD8EC
// A pair, not a scalar: [0] is the yaw limit and [1] the pitch limit (Vec3 x/y; z unused).
const float* const g_lookAngleLimits = &g_lookAngleLimitsVar->x;  // ds:0x8AAD8AC
const float& g_soldierStandingHeight = *g_soldierStandingHeightVar; // ds:0x8AAD8B0
// Keep this console-variable alias local; Object.cpp defines a separate global with the same name.
static const float& g_soldierRadius  = *g_soldierRadiusVar;         // ds:0x8AAD8B4
const float& g_cameraFollowProne   = *g_cameraFollowProneVar;     // ds:0x8AAD8F4
const float& g_cameraFollowCrouch  = *g_cameraFollowCrouchVar;    // ds:0x8AAD8F8
const float& g_cameraFollowDefault = *g_cameraFollowDefaultVar;   // ds:0x8AAD8FC
const float& g_maxTurnRatePerTick  = *g_maxTurnRatePerTickVar;    // ds:0x8AAD8A8
const float* const g_soldierSpeeds        = g_soldierSpeedsStorage;        // ds:0x8AAD9E4
const float* const g_poseTransitionTable  = g_poseTransitionTableStorage;  // ds:0x8AAD920

namespace {

// Typed weapon recoil accessors; the enable predicate gates reads of both values.
inline bool  weaponHasRecoil(void* w)      { return static_cast<IWeaponObject*>(w)->getHasRecoilForce(); }
inline float weaponGetPitchRecoil(void* w) { return static_cast<IWeaponObject*>(w)->getPitchRecoil(); }
inline float weaponGetYawRecoil(void* w)   { return static_cast<IWeaponObject*>(w)->getYawRecoil(); }
inline bool  weaponIsZoomed(void* w)       { return static_cast<IWeaponObject*>(w)->getZoom() != 0; }
inline float weaponSpeedMod(void* w)       { return static_cast<IWeaponObject*>(w)->getMouseSpeedMod(); }

// The two raw hooks that used to live here are retired. IItemObject::enableItem/disableItem and
// IAnimationSystem::clearTriggerMessage are recovered typed interfaces. This matters across ports:
// IAnimationSystem's clear slot is ELF +0x38 but PE +0x34 because Itanium has two destructor slots.

// Camera transformation retains the second yaw-limit query even though its result is unused.

// Retail +0x44/+0x48 are the inherited physics/response fields. Use their recovered names so
// these same reads follow the native pointer layout as well as the shipped x86 layout.
inline PointPhysicsNode* soldierPhysicsNode(IObject* o)
{
    return static_cast<PointPhysicsNode*>(static_cast<IPhysicsNode*>(
        object_detail::LayoutAccess::physicsNode(o)));
}
inline SoldierResponsePhysics* soldierResponsePhysics(IObject* o)
{
    return static_cast<SoldierResponsePhysics*>(static_cast<IResponsePhysics*>(
        object_detail::LayoutAccess::responsePhysics(o)));
}

// Clamps to [-1, 1], applies a sign-preserving square, then a 0.001 output deadzone.
inline float conditionAxis(float v)
{
    if (v < -1.0f)      v = -1.0f;
    else if (v > 1.0f)  v =  1.0f;

    const float sign = (v > 0.0f) ? 1.0f : ((v < 0.0f) ? -1.0f : 0.0f);
    float out = sign * (v * v);
    if (fabsf(out) < 0.001f)
        out = 0.0f;
    return out;
}

// PIAction and PILie take only the final 0.001 deadzone. Retail does not run either through the
// movement axes' clamp/square response curve (ELF 0x81A8C43..0x81A8D04).
inline float deadzoneAction(float v)
{
    return (fabsf(v) < 0.001f) ? 0.0f : v;
}

// An input is only read when the control map says it is bound - the 64-bit mappingFlags word, bit
// per index. An unbound axis reads as a hard zero rather than as whatever is in the array.
inline float mappedInput(const io::PlayerInput& in, int index)
{
    return ((in.mappingFlags >> index) & 1ull) ? in.inputs[index] : 0.0f;
}

// A movement axis is one ROW of the movement matrix flattened into XZ and normalised. The ELF's
// normalise has the same two epsilons everywhere in this class: already-unit is left alone, and a
// degenerate vector is zeroed rather than divided.
inline Vec3 normalisedXZ(float x, float z)
{
    Vec3 v; v.x = x; v.y = 0.0f; v.z = z;
    const float lenSq = x * x + z * z;
    if (fabsf(lenSq - 1.0f) >= 1.1920929e-7f)
    {
        if (fabsf(lenSq) >= 1.1920929e-7f)
        {
            const float inv = 1.0f / sqrtf(lenSq);
            v.x *= inv; v.z *= inv;
        }
        else { v.x = 0.0f; v.z = 0.0f; }
    }
    return v;
}


// SprintState - embedded at +0x300 and unrecovered. It owns the stamina meter and writes +0x30C.
void  sprintStateSetStamina(SprintState* state, float stamina);

// Clears all skeleton inverse-kinematics goals.
void  skeletonClearAllIk(anim::Skeleton* skeleton) { skeleton->clearAllIk(); }


// The five typed IWeaponObject reads used by calcAmmoStatus. Keeping the source-level calls here
// avoids the ELF-vtable-offset/MSVC-vtable-offset mismatch that the former raw hooks introduced.
inline bool weaponObjectCanBeRefilled(IWeaponObject* w)         { return w->canBeRefilled(); }
inline int  weaponObjectGetAmmoInMag(IWeaponObject* w, int mag) { return w->getAmmoInMag(static_cast<unsigned int>(mag)); }
inline int  weaponObjectGetMaxNrOfMags(IWeaponObject* w)        { return w->getMaxNrOfMags(); }
inline int  weaponObjectGetCurrentNrOfMags(IWeaponObject* w)    { return w->getCurrentNrOfMags(); }
inline int  weaponObjectGetMagSize(IWeaponObject* w)            { return w->getMagSize(); }


// ELF 81AB798 / PE 553021: the queried camera's +18 takes (mode, IObject*, bool).
// Keep the native interface receiver and discard the shipped bool result.
void cameraObjectSetViewMode(ICameraObject* camera, CameraViewMode mode, IObject* object, bool reset)
{
    camera->setViewMode(mode, object, reset);
}

// GenericFireArm's getFireInput delegates to Fire and has the shipped PINone null default. The
// typed interface call keeps this portable across the ELF and MSVC vtable layouts.
inline io::PlayerInputMap weaponObjectGetFireInput(IWeaponObject* w) { return w->getFireInput(); }

// Creates an animation-system instance from a registered template.
anim::IAnimationSystem* animationSystemCreateInstance(void* animationSystemTemplate) // slot +0x14
{
    return static_cast<anim::AnimationSystemTemplate*>(animationSystemTemplate)->makeInstance();
}

// Forwards field of view to the renderer-owned geometry.
// Uses the PE calling convention and slot because the full geometry interface is not declared here.
#if defined(_MSC_VER)
void geometrySlot10(void* geometry, float fov)
{
    typedef void(__thiscall* SetFovFn)(void*, float);
    reinterpret_cast<SetFovFn>(
        (*reinterpret_cast<void***>(geometry))[0x10 / 4])(geometry, fov);
}

void geometrySlotD8(void* geometry, bool flag)
{
    typedef void(__thiscall* Fn)(void*, unsigned int);
    reinterpret_cast<Fn>(
        (*reinterpret_cast<void***>(geometry))[0xD4 / 4])(
            geometry, flag ? 1u : 0u);
}
#else
// Non-MSVC: the named geometry_part operations (PE +0x10 / +0xD4).
void geometrySlot10(void* geometry, float fov) { geometry_part::setFov(geometry, fov); }
void geometrySlotD8(void* geometry, bool flag) { geometry_part::setFirstPerson(geometry, flag ? 1u : 0u); }
#endif

// Registers animation templates by name; file loading is deferred to the core event.
void* animationSystemManagerGet(const std::string& name)
{
    return anim::animationSystemTemplateManager->load(name);
}
void  animationSystemManagerRelease(void* systemTemplate)
{
    anim::animationSystemTemplateManager->release(
        static_cast<anim::AnimationSystemTemplate*>(systemTemplate));
}

// Supplies a borrowed bone-transform palette to the kit geometry through its renderer interface.
#if defined(_MSC_VER)
void geometrySetBoneTransforms(void* geometry, const Mat4* transforms, int boneCount)  // PE +0x54
{
    typedef void(__thiscall* SetBonesFn)(void*, const Mat4*, unsigned int);
    reinterpret_cast<SetBonesFn>(
        (*reinterpret_cast<void***>(geometry))[0x54 / 4])(
            geometry, transforms, static_cast<unsigned int>(boneCount));
}

void geometrySlot7C(void* geometry, int a)                                             // PE +0x78
{
    typedef void*(__thiscall* SetLodFn)(void*, int);
    reinterpret_cast<SetLodFn>(
        (*reinterpret_cast<void***>(geometry))[0x78 / 4])(geometry, a);
}
#else
void geometrySetBoneTransforms(void* geometry, const Mat4* transforms, int boneCount)
{ geometry_part::setBoneTransforms(geometry, transforms, boneCount); }                 // PE +0x54
void geometrySlot7C(void* geometry, int a) { geometry_part::setLod(geometry, a); }    // PE +0x78
#endif

// AI events are available only when a published AI instance reports a bots game.
inline bool aiConnectionIsUp()
{
    return ai::g_aiInstance != 0 && ai::aiInstance()->isBotsGame();
}

// The ECAI 1/2 (entered/exited vehicle) payload this body posts for itself: retail stores five
// dwords - this soldier's AI object (Object +0x34, IObject::m_aiObject), a null second AI object,
// team, id and a zero trailing word. PlayerControlObject's AiEnterNote/AiExitNote give the same
// events this shape; the pointer members keep it whole on native x64. The x86 layout is retail's.
struct SoldierAiSeatPayload
{
    void* aiObject;         // +0x00 this soldier's AI object
    void* otherAiObject;    // +0x04 always null here
    int   team;             // +0x08
    int   id;               // +0x0C
    int   trailing;         // +0x10 the trailing flag byte, stored as a whole dword
};
// The ECAI 6/7 (man down / revived) payload: this soldier's AI object, then the player id.
struct SoldierAiPlayerPayload
{
    void* aiObject;         // +0x00 Object +0x34
    int   playerId;         // +0x04
};
#if defined(_M_IX86)
static_assert(sizeof(SoldierAiSeatPayload) == 20, "retail five-dword ECAI 1/2 payload");
static_assert(sizeof(SoldierAiPlayerPayload) == 8, "retail two-dword ECAI 6/7 payload");
#endif

// Retail Object +0x3C, read directly by handleMessage and enter. LayoutAccess names the same
// cached armor component without depending on the shipped pointer width.
inline ArmorGLComp* objectArmorComp(IObject* object)
{
    return static_cast<ArmorGLComp*>(object_detail::LayoutAccess::armorComponent(object));
}

// ELF 81ACFFE / PE 54F57D: IGame +D4/+D0 is the typed specialist radio call.
void gameCallForSpecialist(IPlayer* player, HudNodeTypes specialist)
{
    game->callForSpecialist(player, specialist);
}

// The idle-time source at ds:0x8AADA2C is outside Soldier.cpp's recovered static-initializer block
// and remains unresolved. The three collision/weapon globals that used to stand beside it as zero
// placeholders are now bound above to their exact Vars names and defaults from both shipped ports.
float g_soldierLookIdleTimeSource  = 0.0f;   // ds:0x8AADA2C

} // anonymous namespace

// Initializes soldier state, item slots and the player-control map, including this soldier at id 0.
Soldier::Soldier(const SoldierTemplate* objectTemplate)
    : Bundle(reinterpret_cast<const BundleTemplate*>(objectTemplate))
    , m_refCount(1)
    , m_soldierTemplate(objectTemplate)
    , m_occupyingPlayerWeak(0)
    , m_weapon1(0)
    , m_weapon2(0)
    , m_isOccupied(false)
    , m_team(0)
    , m_activeItemIndex(0)
    , m_kit(0)
    , m_kitBeingPickedUp(0)
    , m_usedVehicleWeak(0)
    , m_refBlock1D8(0)
    , m_hitByVehicleSpeedTicks(0)
    , m_dword1EC(0)
    , m_facingDegrees(0.0f)
    , m_smoothedStrafe(0.0f)
    , m_smoothedForward(0.0f)
    , m_pose(0)
    , m_requestedPose(0)
    , m_lookUpDownAngle(0.0f)
    , m_cameraPitch(0.0f)
    , m_lookLeftRightAngle(0.0f)
    , m_cameraYaw(0.0f)
    , m_float214(0)
    , m_poseInputLatch(0)
    , m_voiceSound(0)
    , m_ragDoll(0)
    , m_dword224(0)
    , m_timeToEnableWeapon(0.0f)
    , m_helmetTime(0.0f)
    , m_float230(0.0f)
    , m_soldierLookIdleTime(0.0f)
    , m_explosionForceTime(0.0f)
    , m_animSkeleton(0)
    , m_animationSystem1P(0)
    , m_collisionSkeleton(0)
    , m_float274(0.0f)
    , m_float278(0.0f)
    , m_byte27C(false)
    , m_byte27D(false)
    , m_inverseKinematicDisabled(false)
    , m_characterMode(0)
    , m_isSwimming(false)
    , m_soldierSpeedIndex(0)
    , m_poseChangeProgress(0.0f)
    , m_poseChangeDuration(0.0f)
    , m_soldierSpeed(0.0f)
    , m_isManDown(0)
    , m_soldierSound(0)
    , m_isSkyDiving(false)
    , m_lastContactMaterial(0)
    , m_medicCalled(0)
    , m_float2C8(0.0f)
    , m_currentAbility(0.0f)
    , m_dword2D0(0)
    , m_dword2D4(0)
    , m_dword2D8(0)
    , m_dword2DC(0)
    , m_dword2E0(0)
    , m_ladderId(0)
    , m_ziplineId(0)
    , m_grapplingHookId(0)
    , m_readyToClimbTime(0.0f)
    , m_byte315(false)
    , m_float318(0.0f)
    , m_float324(0.0f)
    , m_float330(0.0f)
    , m_byte37C(false)
    , m_deployAnimationActive(false)
    , m_deployAnimationTimer(0.0f)
    , m_byte384(false)
    , m_byte385(false)
    , m_dword388(0)
    , m_weaponStowed(false)
    , m_byte38D(false)
    , m_ammoStatus(0)
    , m_inputSuppressTimer(0.0f)
    , m_byte398(false)
    , m_byte399(false)
    , m_fireDelayAfterJump(0.0f)
    , m_float3B4(0.0f)
    , m_diveFireBlock(0.0f)
    , m_tempDiveShotLogged(false)
{
    m_activeWeapons[0] = 0;
    m_activeWeapons[1] = 0;
    m_activeWeapons[2] = 0;

    m_hitByVehicleSpeed.x = 0.0f;
    m_hitByVehicleSpeed.y = 0.0f;
    m_hitByVehicleSpeed.z = 0.0f;

    m_headPosition.x = 0.0f;
    m_headPosition.y = 0.0f;
    m_headPosition.z = 0.0f;

    m_explosionForce.x = 0.0f;
    m_explosionForce.y = 0.0f;
    m_explosionForce.z = 0.0f;

    m_animationSystem3P = 0;
    m_ikObject = 0;
    m_ikTemplateComponent = 0;
    m_dword26C = 0;
    m_dword270 = 0;
    for (int i = 0; i < 5; ++i)  m_byte27F[i] = false;
    m_cameraSpringDisplacement.x = 0.0f;
    m_cameraSpringDisplacement.y = 0.0f;
    m_cameraSpringDisplacement.z = 0.0f;
    m_yawDeltaThisTick = 0.0f;
    m_pitchDeltaThisTick = 0.0f;
    m_dword29C = 0;
    for (int i = 0; i < 2; ++i)  m_float31C[i] = 0.0f;
    for (int i = 0; i < 2; ++i)  m_float328[i] = 0.0f;
    for (int i = 0; i < 2; ++i)  m_float334[i] = 0.0f;
    for (int i = 0; i < 5; ++i)  m_poseTimers[i] = 0.0f;

    // this is ONE Mat4 set to the identity, not four blocks. The stores
    // land at +0x33C, +0x350, +0x364 and +0x378 - 0, 20, 40 and 60 bytes apart, a matrix diagonal.
    for (int i = 0; i < 16; ++i)
        m_mat33C.m[i] = 0.0f;
    m_mat33C.m[0]  = 1.0f;
    m_mat33C.m[5]  = 1.0f;
    m_mat33C.m[10] = 1.0f;
    m_mat33C.m[15] = 1.0f;


    // A soldier IS IN ITS OWN PCO MAP, at key 0.
    m_playerControlObjects.insert(std::make_pair(
        0, static_cast<IPlayerControlObject*>(
               const_cast<Soldier*>(this)->queryInterface(IID_IPlayerControlObject))));

    Object::updateFlags(0x3800u, 0u);            // three bits, [UNRESOLVED] which

    // The item list, sized from the template and blanked. Slot 0 is never handed out - getItem's
    // guard is `index > 0` - so the first usable index is 1.
    m_itemObjects.assign(static_cast<size_t>(m_soldierTemplate->getInventorySize()),
                         static_cast<IObject*>(0));

    // Dedicated sound creation returns no audible resources.
    m_soldierSound = new SoldierSound(this);      // operator new(0x38) + its ctor

    m_soldierTemplate->resolveTemplateCache();
    initAnimation();                             // [FRONTIER]
#if !DEDICATED
    // BF2.exe 0x5AC764..0x5AC90B (ledger N2): the local player's Soldier puts the control box on the
    // SOLDIER profile. A fresh Soldier has no occupant, so this compares null with the local player, as
    // retail does. Retail also flags the Falcon's control box for a rebuild (archived device,
    // Code/Archive/NovintFalcon).
    if (getOccupingPlayer() == playerManager->getLocalHumanPlayer())         // +0x168 weak, +0x30
        applyHapticProfile(static_cast<IHapticSettings*>(g_hapticSettings), HapticProfileSoldier);
#endif
    resetInstance();                             // [FRONTIER]
}

// . [FRONTIER] - it unwinds the animation systems, the sound voice, the item
// vector and the two maps, and every one of those is unwritten here. Declared so the class is
// destructible in the type system; a real delete faults by name.

// Soldier owns the reference count used by its IBase interface.
void Soldier::addRef()
{
    ++m_refCount;
}

int Soldier::getRef()
{
    return m_refCount;
}

// . It decrements first and tests the PRE-decrement value against 1, so the
// delete happens on the transition to zero. The `&& this` in the ELF is a null check on `this`
// that can never fire - reproduced as the plain form.
int Soldier::release()
{
    const int remaining = m_refCount - 1;
    const bool wasLast = (m_refCount == 1);
    m_refCount = remaining;
    if (wasLast)
        delete this;
    return remaining;
}

// Exposes object, soldier, console, item-container, and controlled-object interfaces.
void* Soldier::queryInterface(unsigned int classId) const
{
    Soldier* self = const_cast<Soldier*>(this);
    if (classId == IID_IBase || classId == IID_IObject)
        return static_cast<IObject*>(self);
    if (classId == IID_ISoldier)
        return static_cast<ISoldier*>(self);
    if (classId == io::IID_IConsoleSaveable)
        return static_cast<io::IConsoleSaveable*>(self);
    if (classId == IID_IItemContainerObject)
        return static_cast<IItemContainerObject*>(self);
    if (classId == IID_IPlayerControlObject)
        return static_cast<IPlayerControlObject*>(self);
    return 0;
}

// Initializes soldier components with AI initialization locked, then unlocks and initializes AI.
// Only a parented soldier runs the hierarchy-wide camera initialization pass.
void Soldier::init()
{
    SimpleObject::aiObjectCreate();

    hfe::ai::IAIObject* const aiObject = static_cast<hfe::ai::IAIObject*>(
        object_detail::LayoutAccess::aiObject(this));                   // Object +0x34
    if (aiObject)
        aiObject->lockInit();

    Bundle::init();

    findCameras(this, getPcoId(), m_ownCameras);
    findPlayerInputObjects(this, m_playerInputs, true);

    if (getParent())
        postInitCameras(this);

    gameLogic->addPco(this);                                            // IGameLogic +0x194
    m_medicCalled = 0;

    if (aiObject)
    {
        aiObject->unlockInit();
        aiObject->init();
    }
}

// . Blank the instance, then let SimpleObject tear the object down.
void Soldier::destroy(bool force)
{
    resetInstance();                             // [FRONTIER]
    SimpleObject::destroy(force);
}

// Parks physics throughout the subtree and clears soldier movement input.
// Adds response bodies to collision group 3 and clears their surface velocity. [INFERRED] Source placement.
void disablePhysicsOnSoldier(IObject* object)
{
    typedef object_detail::LayoutAccess L;

    if (L::objectTemplate(object)->getClassID() == CID_SoldierTemplate)
    {
        Soldier* const soldier = static_cast<Soldier*>(object);
        soldier->m_smoothedForward = 0.0f;           // +0x1F8
        soldier->m_smoothedStrafe  = 0.0f;           // +0x1F4
    }
    IPhysicsNode* const node = static_cast<IPhysicsNode*>(L::physicsNode(object));   // +0x44
    if (node)
        node->setHasSeparatePhysicsUpdate(true);     // +0x100
    IResponsePhysics* const response = static_cast<IResponsePhysics*>(
        object->queryComponent(IID_IResponsePhysics, IID_IResponsePhysics));
    if (response)
    {
        response->addToCollisionGroup(3);            // +0x4C
        Vec3 zero; zero.x = 0.0f; zero.y = 0.0f; zero.z = 0.0f;
        response->setSurfacePositionalSpeed(zero);   // +0x88
    }
    for (IObject* child = const_cast<IObject*>(object->getChild());
         child; child = child->getSibling())
        disablePhysicsOnSoldier(child);
}

void reenablePhysicsOnSoldier(IObject* object)
{
    typedef object_detail::LayoutAccess L;

    IPhysicsNode* const node = static_cast<IPhysicsNode*>(L::physicsNode(object));   // +0x44
    if (node)
        node->setHasSeparatePhysicsUpdate(false);    // +0x100
    IResponsePhysics* const response = static_cast<IResponsePhysics*>(
        object->queryComponent(IID_IResponsePhysics, IID_IResponsePhysics));
    if (response)
    {
        response->removeFromCollisionGroup(3);       // +0x50
        Vec3 zero; zero.x = 0.0f; zero.y = 0.0f; zero.z = 0.0f;
        response->setSurfacePositionalSpeed(zero);   // +0x88
    }
    for (IObject* child = const_cast<IObject*>(object->getChild());
         child; child = child->getSibling())
        reenablePhysicsOnSoldier(child);
}

// Aborts if still in a vehicle, then drops the kit and aborts if it remains before caching.
void Soldier::disableCachedObject()
{
    if (getUsedVehicle())
        abort();
    m_helmetTime = 0.0f;                         // [CHOSEN, not recovered] teardown drops no helmet
    dropKit();
    if (m_kit)
        abort();

    resetInstance();                             // [FRONTIER]
    reenablePhysicsOnSoldier(this);              // ghost - Physics side, unrecovered
    SimpleObject::disableCachedObject();
}

// Recreates AI state, re-enables the object, registers its PCO, and restores full stamina.
void Soldier::enableCachedObject()
{
    SimpleObject::aiObjectCreate();
    hfe::ai::IAIObject* const aiObject =
        static_cast<hfe::ai::IAIObject*>(object_detail::LayoutAccess::aiObject(this));

    Bundle::enableCachedObject();

    if (aiObject)
        aiObject->init();

    gameLogic->addPco(this);
    setSprintStamina(1.0f);
}

// . A straight forward to Object's, and it exists only so the slot carries Soldier's
// symbol - there is no behaviour of its own.
void Soldier::removeChild(IObject* child)
{
    Object::removeChild(child);
}

// Requires nonempty networkable info; aborts otherwise, then rechecks before attaching replication.
void Soldier::initNetworkableComp()
{
    const IObjectTemplate* t = getTemplate();
    if (!t)
        return;

    if (t->getNetworkableInfo().empty())
        abort();

    if (!t->getNetworkableInfo().empty())
        setNetworkableComp(this, CID_SoldierNetworkable);
}


// Releases the occupant, updates ragdoll and AI state, stops tinnitus and clears portal tracking.
// BF2.exe 0x005A7180; dedicated PE 0x0054EF80; ELF 0x081A8090.
void Soldier::exit()
{
    m_isOccupied = false;                                                    // +0x1B0
    if (m_ragDoll)                                                           // +0x220
    {
        m_ragDoll->setIsClient(false);
#if !DEDICATED
        // BF2.exe 0x5A71A2..0x5A71B5: released client ragdolls keep simulating.
        if (isDedicated())
#endif
        m_ragDoll->m_exited = true;                                        // byte +0x5C = 1
    }
    stopTinnitus();

    if (aiConnectionIsUp() && getOccupingPlayer())
    {
        SoldierAiSeatPayload payload;
        payload.aiObject = object_detail::LayoutAccess::aiObject(this);      // +0x34
        payload.otherAiObject = 0;
        payload.team = getOccupingPlayer()->getTeam();                       // +0xE8
        payload.id = getOccupingPlayer()->getId();                           // +0x54
        payload.trailing = 0;                                                // the trailing byte
        eventManager->postEvent(ECAI, 2, &payload, 0.0f);                   // +0x14
    }

    if (getOccupingPlayer())
        getOccupingPlayer()->setVehicle(0, -1);                              // +0x4C

    setOccupyingPlayerWeak(0);                                               // release + null
    purgePortalPassingObject();
}

// Drops the kit, destroys soldier armor and releases the player from this body.
// Clears man-down state and portal tracking; requires an armor component.
// BF2.exe 0x005A9860; dedicated PE 0x00551020; ELF 0x081A8210.
void Soldier::exitPlayer()
{
    typedef object_detail::LayoutAccess L;

    // [TEMP] death sound log: the local player leaves this body (respawn or give up).
    // [RETIRE-WHEN: voice-loop-diagnosed]
    if (tempvoice::on() && getOccupingPlayer()
        && getOccupingPlayer() == playerManager->getLocalHumanPlayer())
        tempvoice::write(tempvoice::Game, tempvoice::text(
            "[exit-player] soldier=%u manDown=%d tick=%d",
            static_cast<unsigned int>(L::objectId(this)),
            getOccupingPlayer()->getIsManDown() ? 1 : 0, static_cast<int>(WorldPref::getTickCount())));

    Kit* const kit = m_kit;                                                  // +0x1C0 captured
    const bool dropped = dropKit();
    if (kit && (L::parent(this) || !dropped))                                // +0x28
    {
        if (gameLogic->isServer())                                           // +0x13C
            objectManager->postMessage(kit, static_cast<TemplateMessage>(29), 0.0f);   // +0xD0
        kit->updateFlags(0u, 2u);                                            // +0x60
    }

    m_isOccupied = false;                                                    // +0x1B0
    if (m_ragDoll)                                                           // +0x220
    {
        m_ragDoll->setIsClient(false);
#if !DEDICATED
        // BF2.exe 0x5A98D6..0x5A98E9; setIsClient(false) remains unconditional.
        if (isDedicated())
#endif
        m_ragDoll->m_exited = true;
    }
    stopTinnitus();

    static_cast<IArmorGLComp*>(getArmorComponent())->fullDestroy();          // +0x3C > +0x100, unchecked
    sendMessageToItem(m_activeItemIndex, static_cast<TemplateMessage>(24), getOccupingPlayer(), false);
    setCharacterMode(1);

    if (getOccupingPlayer())
    {
        getOccupingPlayer()->setVehicle(0, -1);                              // +0x4C
        getOccupingPlayer()->setIsManDown(false);                            // +0xFC
    }

    setOccupyingPlayerWeak(0);                                               // release + null
    purgePortalPassingObject();
}

// Removes vehicle kit bonuses and IK attachments after leaving a vehicle, then refreshes weapon state.
// BF2.exe 0x005AB490.
void Soldier::onExit()
{
    typedef object_detail::LayoutAccess L;

    if (m_collisionSkeleton)                                                 // +0x25C
        m_collisionSkeleton->clearAllIk();

    if (m_kit)                                                               // +0x1C0
    {
        if (IObject* const used = getUsedVehicle())                          // +0x1D4 block -> +4
        {
            IObject* const root = getRootParent(used);
            IPlayerControlObject* pco = 0;
            for (IObject* o = root; o; o = L::parent(o))
            {
                pco = static_cast<IPlayerControlObject*>(
                    o->queryInterface(IID_IPlayerControlObject));            // +0x0C
                if (pco)
                    break;
            }
#if !DEDICATED
            // BF2.exe 0x5AB4E4..0x5AB52F: remove the root radar before kit bonuses.
            // The root PCO's seat-map copy lives across the HUD call (0x4CF410/0x4CF430).
            if (!isDedicated() && L::abilityGLComponent(used)
                && findOwningPlayerControlObject(used))
            {
                const std::map<int, IPlayerControlObject*> pcos(*pco->getPcos());
                hudManager->getMap()->removeVehicleRadar(root);
            }
#endif
            const std::string& rootName = L::objectTemplate(root)->getName();   // +0x14 > +0x2C, root unchecked
            if (pco)
            {
                std::vector<std::pair<std::string, VehicleMod> >* const mods = m_kit->getKitVehicleMods();
                for (unsigned int i = 0; i < mods->size(); ++i)
                {
                    if ((*mods)[i].first == rootName)
                        pco->removeVehicleMod((*mods)[i].second);            // +0xE0
                }
            }
        }
    }

    if (m_usedVehicleWeak)                                                   // +0x1D4
    {
        int* const count = static_cast<int*>(m_usedVehicleWeak);
        if ((*count)-- == 1)
            operator delete(m_usedVehicleWeak);
    }
    m_usedVehicleWeak = 0;

    m_ikObject = 0;                                                          // +0x264
    m_ikTemplateComponent = 0;                                               // +0x268
    m_inverseKinematicDisabled = false;                                      // +0x27E
    m_lookLeftRightAngle = 0.0f;                                             // +0x20C
    m_byte38D = false;                                                       // +0x38D
    updateWeaponIsActiveState();
#if !DEDICATED
    // BF2.exe 0x5AB5E6..0x5AB83A (ledger N2): back on foot, the local player's control box takes the
    // SOLDIER profile. Retail also zeroes the Falcon's force effects and flags its control box for a
    // rebuild (archived device, Code/Archive/NovintFalcon).
    if (getOccupingPlayer() && getOccupingPlayer() == playerManager->getLocalHumanPlayer())   // +0x10 twice
        applyHapticProfile(static_cast<IHapticSettings*>(g_hapticSettings), HapticProfileSoldier);
#endif
}

// Stops tinnitus for the local human occupant and posts the updated tinnitus setup event.
void Soldier::stopTinnitus()
{
    if (getOccupingPlayer() == playerManager->getLocalHumanPlayer())         // +0x180 +0x30
    {
        g_bfSound->stopTinnitus();                                           // +0x7C
        eventManager->postEvent(ECGameLogic, 13, g_bfSound->getTinnitusSetup(), 0.0f);   // +0x74 > +0x14
    }
}

// resetWeaponAnimations - ELF 0x81B6400, 99 B. The active item, if any, gets hackSetFov(-1, once)
// and - when it carries a geometry (+0x38) - that geometry's bone transforms cleared (slot +0x58
// with (0, 0)).
void Soldier::resetWeaponAnimations()
{
    typedef object_detail::LayoutAccess L;

    IObject* const item = getItem(m_activeItemIndex);                        // +0x25C
    if (!item)
        return;
    hackSetFov(item, -1.0f, true);
    if (void* const geometry = L::geometry(item))                            // +0x38
        geometrySetBoneTransforms(geometry, 0, 0);                           // slot +0x58
}

// Sets field of view on geometry throughout the object subtree.
// When once is false, also processes the root object's siblings.
void hackSetFov(IObject* object, float fov, bool once)
{
    typedef object_detail::LayoutAccess L;

    while (object)
    {
        if (void* const geometry = L::geometry(object))                      // +0x38
        {
            geometrySlot10(geometry, fov);                                  // slot +0x10
            geometrySlotD8(L::geometry(object), fov > -1.0f);                // slot +0xD8; reread receiver
        }
        hackSetFov(object->getChild(), fov, false);                          // +0xF0
        if (once)
            break;
        once = false;
        object = L::sibling(object);                                         // +0x2C
    }
}

// THE accessors. Everything below is read end to end from the ELF; the surprises are marked.

// . A weak block, dropped the way Player::getFreeCamera drops its own: `block ? block[+4] : 0`
// with no staleness test.
IPlayer* Soldier::getOccupingPlayer() const
{
    const WeakPtr<IPlayer>::Ctrl* block = static_cast<const WeakPtr<IPlayer>::Ctrl*>(m_occupyingPlayerWeak);
    if (!block)
        return 0;
    return block->target;
}

bool Soldier::isOccupied() const                 { return m_isOccupied; }

// Soldier PCO ID is always zero; attempts to change it are ignored.
int  Soldier::getPcoId() const                   { return 0; }
void Soldier::setPcoId(int)                      { }

// getCameras and getOwnCameras hand OUT THE same MAP. A soldier owns every camera it can see.
std::map<int, ICameraObject*>* Soldier::getCameras()      { return &m_ownCameras; }
std::map<int, ICameraObject*>* Soldier::getOwnCameras()   { return &m_ownCameras; }

void Soldier::nextCamera()                       { }
void Soldier::setActiveCamera(int)               { }

// Returns the first soldier camera. Requires a nonempty camera map populated during initialization.
ICameraObject* Soldier::getSoldierCamera()
{
    return m_ownCameras.begin()->second;
}

// Prefers the local commander's camera over the soldier camera.
ICameraObject* Soldier::getActiveCamera()
{
    ICameraObject* commander = getCommanderCameraForPlayer(getOccupingPlayer());
    if (commander)
        return commander;
    return getSoldierCamera();
}

std::map<int, IPlayerControlObject*>* Soldier::getPcos()  { return &m_playerControlObjects; }

// (118 B) / PE 0x552430 (68 B): one shared function-static vector,
// constructed with count zero and value zero, with a process-exit destructor. An empty
// list permits any seat present in the root PCO map.
const std::vector<int>* Soldier::getPcoPosId()
{
    static std::vector<int> dummy(0, 0);
    return &dummy;
}

void* Soldier::getWeapons()                      { return &m_weaponVec; }
void* Soldier::getWeapons(int index)             { return &m_weapons[index]; }

// . NO bounds check on an array of three.
IObject* Soldier::getActiveWeapon(int index) const
{
    return m_activeWeapons[index];
}

// . The same weak-block drop as getOccupingPlayer.
IObject* Soldier::getUsedVehicle() const
{
    const WeakPtr<IObject>::Ctrl* block = static_cast<const WeakPtr<IObject>::Ctrl*>(m_usedVehicleWeak);
    if (!block)
        return 0;
    return block->target;
}

int  Soldier::getActiveItemIndex()               { return m_activeItemIndex; }
void Soldier::toggleOnWeaponLock(IObject*)       { }

// Infantry has no vehicle sub-position, sonar position, or artillery position.
int  Soldier::getSubPos()                        { return 0; }
int  Soldier::getSonarPos()                      { return 0; }
int  Soldier::getArtPos()                        { return 0; }

void Soldier::setTeam(int team)                  { m_team = team; }
int  Soldier::getTeam()                          { return m_team; }
void Soldier::setDefaultTeam(int)                { }

// (116 B) / PE 0x5520E0 (167 B). Pointer equality suppresses duplicates;
// otherwise append, including null. No callbacks or reference ownership changes occur.
// PE implements this directly on the ipco face (+0x154), whose +0x90 is the native list.
void Soldier::addPlayerInputObject(IObject* object)
{
    for (std::list<IObject*>::const_iterator it = m_playerInputs.begin();
         it != m_playerInputs.end(); ++it)
    {
        if (*it == object)
            return;
    }
    m_playerInputs.insert(m_playerInputs.end(), object);
}

// (121 B) / PE 0x5503D0 (81 B): erase only the first matching node.
void Soldier::removePlayerInputObject(IObject* object)
{
    for (std::list<IObject*>::iterator it = m_playerInputs.begin();
         it != m_playerInputs.end(); ++it)
    {
        if (*it == object)
        {
            m_playerInputs.erase(it);
            return;
        }
    }
}
void Soldier::setTimeToLiveUnused(float)         { }

// Soldier does not support object-spawner association or holding.
void Soldier::setObjectSpawnerId(int)            { }
int  Soldier::getObjectSpawnerId() const         { return -1; }
void Soldier::setObjectSpawnerHolding(bool)      { }
bool Soldier::getObjectSpawnerHolding() const    { return false; }

// The three "how do I ride / where is my name tag" answers all come from the template, so they are
// per-soldier-type content rather than per-instance state.
const Vec3& Soldier::getNameTagOffset()          { return m_soldierTemplate->getNameTagOffset(); }
const Vec3& Soldier::getRidingWithOffset()       { return m_soldierTemplate->getRidingWithOffset(); }
float Soldier::getRidingWithDistMod()            { return m_soldierTemplate->getRidingWithDistMod(); }
const std::string& Soldier::getSoundFilter() const { return m_soldierTemplate->getSoundFilter(); }
int  Soldier::getItemContainerType() const       { return m_soldierTemplate->getItemContainerType(); }

// THE vehicle-MOD trio IS inert TOO - add and remove are empty and get is a constant 0. Kits
// register vehicle mods (KitTemplate::addKitVehicleMod); the soldier itself carries none.
void Soldier::addVehicleMod(VehicleMod)          { }
void Soldier::removeVehicleMod(VehicleMod)       { }
int  Soldier::getVehicleMod(VehicleMod)          { return 0; }

// constants, not state: a soldier's camera never shakes by more than the default and its sprint
// factor is reported as zero however fast it is running. Both are real fields on vehicles.
float Soldier::getShakeFactor() const            { return 1.0f; }
float Soldier::getSprintFactor()                 { return 0.0f; }

// Access the embedded sprint state.
bool  Soldier::getIsSprinting() const            { return m_sprintState.m_isSprinting; }
void  Soldier::setIsSprinting(bool sprinting)    { m_sprintState.m_isSprinting = sprinting; }
float Soldier::getSprintStamina() const          { return m_sprintState.m_stamina; }

void Soldier::setSprintStamina(float stamina)
{
    m_sprintState.setStamina(stamina);
}

void Soldier::setSprintStaminaDissipationFactor(float f)
{ m_sprintState.m_staminaDissipationFactor = f; }

// . SoldierSound is constructed unconditionally with the soldier;
// retail therefore forwards without a null guard, just as the destructor does.
// BF2.exe 0x005A8300: tail forward through SoldierSound at +2EC.
void Soldier::stopDrowningSound()
{
    m_soldierSound->stopDrowningSound();
}

// Adds mouse deltas to camera angles after applying speed and per-axis sensitivity.
void Soldier::increaseSoldierCameraTransformation(float dx, float dy)
{
    const float mod = getMouseSpeedMod();
#if DEDICATED && !defined(_MSC_VER)
    using namespace bf2x87;
    // ELF 081AA1B0..081AA1D8: neither product is narrowed before the angle store.
    m_cameraYaw=soldier_arithmetic::cameraAngle(dx,mod,g_lookFactorX,m_cameraYaw);
    m_cameraPitch=soldier_arithmetic::cameraAngle(mod,dy,g_lookFactorY,m_cameraPitch);
#else
    m_cameraYaw   += dx * mod * g_lookFactorX;
    m_cameraPitch += mod * dy * g_lookFactorY;
#endif
    // [CHOSEN, not recovered] bipod deploy: the between-tick view stays inside the arc too.
    if (IWeaponBipodComp* const bipod = findBipodComp(getActiveWeapon(0)))
    {
        bipod->limitLook(WorldPref::getTickCount(), m_facingDegrees + m_lookLeftRightAngle,
                         m_lookUpDownAngle, m_cameraYaw, m_cameraPitch);
    }
    updateCameraTransformation();
}

int  Soldier::getAmmoStatus()                    { return m_ammoStatus; }
void Soldier::setAmmoStatus(int status)          { m_ammoStatus = status; }

// Returns null for index 0 and out-of-range indices.
IObject* Soldier::getItem(int index)
{
    if (index > 0 && static_cast<size_t>(index) < m_itemObjects.size())
        return m_itemObjects[index];
    return 0;
}

// Removes and returns the item at index, stowing it and restoring physics.
// Requires a valid index: the original bounds check does not reject positive out-of-range values.
// An item parented elsewhere is removed from the slot without changing that parent.
IObject* Soldier::removeItem(int index)
{
    if (index <= 0 && index >= static_cast<int>(m_itemObjects.size()))
    {
        Debug(DEBUGTYPE_6, "Game/Objects/Game/Soldier.cpp", 2513)
            << "TBM: removeItem() wrong index:" << index;
        return 0;                                                    // see the note above
    }

    IObject* const item = m_itemObjects[index];
    if (!item)
        return 0;

    if (item->getParent() == this)                                   // +0x28
        removeChild(item);
    else if (item->getParent())
        Debug(DEBUGTYPE_6, "Game/Objects/Game/Soldier.cpp", 2525) << "TBM: Item have wrong parent";

    m_itemObjects[index] = 0;
    static_cast<IItemObject*>(item->queryInterface(IID_IItemObject))
        ->disableItem();                                             // +0x2C unchecked, as shipped
    reenablePhysics(item, false);
    if (item->queryInterface(IID_IWeaponObject))
        removeWeapon(item);
    return item;
}

// . Scan for the pointer and forward to the index form. IT starts AT 1, matching getItem's
// guard - slot 0 is not even looked at.
IObject* Soldier::removeItem(IObject* item)
{
    for (size_t i = 1; i < m_itemObjects.size(); ++i)
    {
        if (m_itemObjects[i] == item)
            return removeItem(static_cast<int>(i));
    }
    return 0;
}

// / 62 B. Both are kit dispatchers, and they are NOT symmetric: pickup tests the incoming
// object's class id, drop treats a NULL object as "drop the kit" too.
void Soldier::handlePickupOnItem(IPlayer* player, IObject* item)
{
    if (item->getTemplate()->getClassID() == CID_KitTemplate)
        pickupKit(player, item);                             // ; result discarded
}

void Soldier::handleDropOnItem(IPlayer*, IObject* item)
{
    if (!item || item->getTemplate()->getClassID() == CID_KitTemplate)
        dropKit();
}

// Temporarily changes pose for the physics validity test, then restores it.
// Requires a response-physics component.
bool Soldier::testIfValidTransformation(SoldierPose pose, const Mat4& transform, bool flag)
{
    const int saved = m_pose;
    m_pose = static_cast<int>(pose);
    IResponsePhysics* const responsePhysics = static_cast<IResponsePhysics*>(
        object_detail::LayoutAccess::responsePhysics(this));
    const bool ok = responsePhysics->testIfValidTransformation(transform, flag);
    m_pose = saved;
    return ok;
}

SoldierPose Soldier::getPose() const             { return static_cast<SoldierPose>(m_pose); }
SoldierPose Soldier::getRequestedPose() const    { return static_cast<SoldierPose>(m_requestedPose); }
void Soldier::setRequestedPose(SoldierPose pose) { m_requestedPose = static_cast<int>(pose); }
bool Soldier::getIsNewPoseRequested() const      { return m_pose != m_requestedPose; }

// . OUT OF range IS abort(), not a clamp and not a null: four poses, and asking for a fifth
// kills the process. The positions live on the template as three floats each.
const Vec3& Soldier::getPoseCameraPosition(int pose) const
{
    if (pose > 3)
        abort();
    return m_soldierTemplate->getPoseCameraPosition(pose);
}

// Soldiers always permit this weapon-selection gate.
bool Soldier::isNotFireingOrHaveRecoil()         { return true; }

Kit* Soldier::getKit()                           { return m_kit; }

// . thirteen IS THE NO-KIT answer, not zero and not -1.
int Soldier::getKitType() const
{
    if (m_kit)
        return m_kit->getType();                             // Kit's one own virtual, +0x1B8
    return 13;
}

int Soldier::getLastContactMaterial() const      { return m_lastContactMaterial; }

// (49 B) / PE 0x54FD10 (36 B, ISoldier face). Cache the sound receiver,
// then read the projectile material through IObject (ELF +0xD0 / PE +0xCC). The former
// objectSlot164 seam confused Hex-Rays' virtual41 label with a byte offset and remained
// declaration-only, faulting before a near-miss could continue into the hit-capsule test.
// The third argument is unused; neither shipped body adds a null guard.
void Soldier::bulletFlyBy(IObject* projectile, const Vec3& at, const Vec3&)
{
    SoldierSound* const sound = m_soldierSound;
    sound->bulletFlyBy(projectile->getMaterial(), at);
}

// Underwater queries return false and normalized time 1; swimming remains a separate state.
bool  Soldier::getIsUnderwater() const           { return false; }
bool  Soldier::getIsSwimming() const             { return m_isSwimming; }
float Soldier::getNormalizedUnderwaterTime() const { return 1.0f; }

// Soldier dimensions come from live console variables shared by all instances.
float Soldier::getSoldierRadius() const          { return g_soldierRadius; }
float Soldier::getStandingHeight() const         { return g_soldierStandingHeight; }

// . grabbing A ladder stops YOU swimming, and re-evaluates whether your weapon is usable.
void Soldier::setLadderId(unsigned int id)
{
    m_isSwimming = false;
    m_ladderId = id;
    updateWeaponIsActiveState();
}

unsigned int Soldier::getLadderId() const        { return m_ladderId; }
void Soldier::setZiplineId(unsigned int id)      { m_ziplineId = id; }
unsigned int Soldier::getZiplineId() const       { return m_ziplineId; }
void Soldier::setGrapplingHookId(unsigned int id){ m_grapplingHookId = id; }
unsigned int Soldier::getGrapplingHookId() const { return m_grapplingHookId; }
void Soldier::setReadyToClimbTime(float t)       { m_readyToClimbTime = t; }

bool  Soldier::getIsSkyDiving() const            { return m_isSkyDiving; }
// [CHOSEN, not recovered] Physics takes a falling object's inertia from layer 1 of its collision mesh and
// ends the game when the mesh lacks it. usrif_m203 has only layer 0, so it takes the mesh of its launcher
// item: the carried item with the same name ending (usrgl_m203) that has layer 1.
IObject* Soldier::fallingWeaponCollisionSource(IObject* weapon) const
{
    typedef object_detail::LayoutAccess L;
    if (L::collisionMesh(weapon) && weapon->hasCollisionLod(1))
        return weapon;
    const std::string& name = weapon->getTemplate()->getName();
    const std::string::size_type split = name.find('_');
    if (split == std::string::npos)
        return 0;
    const std::string::size_type length = name.size() - split;
    for (unsigned int i = 0; i < m_itemObjects.size(); ++i)
    {
        IObject* const item = m_itemObjects[i];
        if (!item || item == weapon || !L::collisionMesh(item) || !item->hasCollisionLod(1))
            continue;
        const std::string& other = item->getTemplate()->getName();
        if (other.size() < length)
            continue;
        std::string::size_type at = 0;
        while (at < length
               && std::tolower(static_cast<unsigned char>(other[other.size() - length + at]))
                      == std::tolower(static_cast<unsigned char>(name[split + at])))
            ++at;
        if (at == length)
            return item;
    }
    return 0;
}

// BF2.exe 0x61CF60..0x61D20A; dedicated PE 0x5BC650 / ELF 0x81B6E50 are empty.
void Soldier::dropWeaponFx(bool useVelocity, Vec3& velocity, int lod)
{
#if !DEDICATED
    typedef object_detail::LayoutAccess L;
    if (m_activeItemIndex == -1 || isDedicated() || !m_soldierTemplate->m_weapObjTemplate)
        return;

    IObject* const weapon = getItem(m_activeItemIndex);
    IObject* const fallingWeapon = m_soldierTemplate->m_weapObjTemplate->createObject();
    fallingWeapon->init();
    noteDroppedWeapon(L::objectId(fallingWeapon), weapon->getTemplate()->getName());   // bipod rest pose
    setGeometry(fallingWeapon, static_cast<geom::IGeometryTemplate*>(
        geometry_part::getTemplate(L::geometry(weapon))));
    if (L::geometry(fallingWeapon))
        geometry_part::setLod(L::geometry(fallingWeapon), lod);

    // [CHOSEN, not recovered] A silenced pistol is the plain pistol mesh plus a child "silencer" object. The
    // falling weapon takes the mesh only, so it gets its own copy of that child at the same place.
    for (IObject* child = weapon->getChild(); child; child = child->getSibling())
    {
        if (child->getTemplate()->getName() != "silencer")
            continue;
        IObject* const copy = child->getTemplate()->createObject();
        copy->init();
        fallingWeapon->addChild(copy);
        copy->setRelativeTransformation(child->getRelativeTransformation());
        if (tempfallweapon::on())               // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
            tempfallweapon::write("silencer weapon=%s copy=%u geometry=%p", weapon->getTemplate()->getName().c_str(),
                                  L::objectId(copy), static_cast<void*>(L::geometry(copy)));
    }

    // [CHOSEN, not recovered] Retail takes the weapon's own mesh; see fallingWeaponCollisionSource.
    IObject* const collisionSource = fallingWeaponCollisionSource(weapon);
    ICollisionMesh* const weaponCollision =
        collisionSource ? static_cast<ICollisionMesh*>(L::collisionMesh(collisionSource)) : 0;
    if (weaponCollision)
    {
        CollisionMeshTemplate* const meshTemplate = weaponCollision->getTemplate();
        if (meshTemplate)
        {
            // BF2.exe 0x61CFF7..0x61D029, CollisionMesh constructor 0x6E9DF0.
            // setComponent retains the new handle; the weapon's shared template is borrowed.
            CollisionMesh* const collision = new CollisionMesh(meshTemplate);
            fallingWeapon->setComponent(IID_ICollisionMesh, collision);
            if (collision)
                collision->release();
        }
    }

    IPhysicsNode* const physics = static_cast<IPhysicsNode*>(L::physicsNode(fallingWeapon));
    physics->addRotationalSpeed(fallingFxSpin());
    if (!useVelocity)
    {
        if (m_ragDoll)
        {
            const Vec3& speed = m_ragDoll->getParticleSpeed(34);
            const float scale = *g_throwGunVar;
            const Vec3 thrown = { speed.x * scale, speed.y * scale, speed.z * scale };
            physics->addPositionalSpeed(thrown);
        }
        else
        {
            physics->addPositionalSpeed(static_cast<IPhysicsNode*>(m_physicsNode)->getPositionalSpeed());
        }

        const Mat4& transform = getAbsoluteTransformation();
        const float scale = *g_throwGunForwardVar;
        const Vec3 forward = { transform.m[8] * scale, transform.m[9] * scale, transform.m[10] * scale };
        physics->addPositionalSpeed(forward);
    }
    else
    {
        physics->addPositionalSpeed(velocity);
    }

    fallingWeapon->setAbsoluteTransformation(weapon->getAbsoluteTransformation());
    // BF2.exe 0x61D1F8..0x61D204: ISoldier +0x1A8 == Soldier +0x304 (ELF +0x2D0).
    m_dword2D0 = static_cast<int>(L::objectId(fallingWeapon));
#endif
}

// [CHOSEN, not recovered] Retail ships the falling weapon, with a branch of dropWeaponFx for a thrown-away
// weapon without a given velocity, and calls it only for single-use launchers. Client only: no server,
// protocol or game data change. reviveAnimations already removes the object again.
void Soldier::dropWeaponOnDeath()
{
#if !DEDICATED
    typedef object_detail::LayoutAccess L;
    if (isDedicated() || m_activeItemIndex == -1 || s_weaponGone.count(L::objectId(this)) || !droppedWeaponOnDeath())
        return;
    IObject* const weapon = getItem(m_activeItemIndex);
    if (!weapon || !L::geometry(weapon))        // dropWeaponFx reads both without a test
    {
        if (tempfallweapon::on())               // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
            tempfallweapon::write("skip soldier=%u item=%d weapon=%p reason=no-item-or-geometry",
                                  L::objectId(this), static_cast<int>(m_activeItemIndex),
                                  static_cast<void*>(weapon));
        return;
    }

    // An item with no usable collision mesh at all (FN2000, gas mask) would fall through the ground: it stays.
    if (!fallingWeaponCollisionSource(weapon))
    {
        if (tempfallweapon::on())               // [TEMP]
            tempfallweapon::write("skip soldier=%u weapon=%s reason=no-collision-layer", L::objectId(this),
                                  weapon->getTemplate()->getName().c_str());
        return;
    }

    m_dword2D0 = -1;
    Vec3 unused = { 0.0f, 0.0f, 0.0f };
    dropWeaponFx(false, unused, 0);
    s_weaponGone.insert(L::objectId(this));

    // A new geometry instance shows geometry 0, the first-person model. Show the third-person one.
    IObject* const dropped = m_dword2D0 != -1
        ? objectManager->getObjectFromGrid(static_cast<unsigned int>(m_dword2D0)) : 0;
    if (dropped && L::geometry(dropped) && geometry_part::getSubgeomCount(L::geometry(dropped)) > 1)
    {
        geometry_part::setSubgeom(L::geometry(dropped), 1);
        geometry_part::setLod(L::geometry(dropped), 0);
    }

    if (tempfallweapon::on())                   // [TEMP]
    {
        void* const geometry = dropped ? L::geometry(dropped) : 0;
        const Vec3 zero = { 0.0f, 0.0f, 0.0f };
        IPhysicsNode* const node = dropped ? static_cast<IPhysicsNode*>(L::physicsNode(dropped)) : 0;
        const Vec3& speed = node ? node->getPositionalSpeed() : zero;
        const Vec3& at = dropped ? dropped->getAbsolutePosition() : zero;
        const Vec3& hands = weapon->getAbsolutePosition();
        const Vec3& soldierAt = getAbsolutePosition();
        tempfallweapon::write("drop soldier=%u weapon=%s falling=%d geometry=%p geoms=%d geom=%d collision=%p "
                              "at=%.2f/%.2f/%.2f weaponAt=%.2f/%.2f/%.2f soldierAt=%.2f/%.2f/%.2f speed=%.2f/%.2f/%.2f",
                              L::objectId(this), weapon->getTemplate()->getName().c_str(), m_dword2D0, geometry,
                              geometry ? geometry_part::getSubgeomCount(geometry) : -1,
                              geometry ? geometry_part::getSubgeom(geometry) : -1,
                              dropped ? L::collisionMesh(dropped) : 0, at.x, at.y, at.z, hands.x, hands.y, hands.z,
                              soldierAt.x, soldierAt.y, soldierAt.z, speed.x, speed.y, speed.z);
        IObject* const source = fallingWeaponCollisionSource(weapon);
        tempfallweapon::write("collision-from soldier=%u weapon=%s from=%s falling-layer1=%d", L::objectId(this),
                              weapon->getTemplate()->getName().c_str(),
                              source ? source->getTemplate()->getName().c_str() : "-",
                              dropped && dropped->hasCollisionLod(1) ? 1 : 0);
    }
#endif
}
float Soldier::getCurrentAbility() const         { return m_currentAbility; }
void  Soldier::setCurrentAbility(float a)        { m_currentAbility = a; }

// . spend, NOT SET: it refuses and changes nothing when the meter is short, and the caller
// learns that from the bool. The comparison is `>=`, so spending exactly the remainder succeeds.
bool Soldier::taxAbility(float amount)
{
    if (m_currentAbility >= amount)
    {
        m_currentAbility -= amount;
        return true;
    }
    return false;
}

float Soldier::getFireDelayAfterJump() const     { return m_fireDelayAfterJump; }

// . TWO timers, both must BE expired, and the second one (+0x3B4) has no named accessor at
// all - it is only ever read here. Firing is blocked after a jump AND after whatever +0x3B4 counts.
bool Soldier::getCanFireWeapon() const
{
#if DEDICATED && !defined(_MSC_VER)
    if (bf2x87::greaterOrUnordered(bf2x87::wide(m_fireDelayAfterJump),bf2x87::wide(0)))
#else
    if (m_fireDelayAfterJump > 0.0f)
#endif
        return false;
    return m_float3B4 <= 0.0f;
}

// The non-virtual small members.

// . (1, 0, 0) and the current world time - the head starts looking straight ahead.
void Soldier::resetHeadMovements()
{
    m_headPosition.x = 1.0f;
    m_headPosition.y = 0.0f;
    m_headPosition.z = 0.0f;
    m_soldierLookIdleTime = g_soldierLookIdleTimeSource;
}

// . asymmetric: turning IK OFF also clears whatever the skeleton is already solving; turning
// it back ON only lowers the latch.
void Soldier::disableInverseKinematic(bool disable)
{
    if (disable)
    {
        m_inverseKinematicDisabled = true;
        if (m_collisionSkeleton)
            skeletonClearAllIk(m_collisionSkeleton);         // ghost - dice::anim is unrecovered
    }
    else
    {
        m_inverseKinematicDisabled = false;
    }
}

// Look changes are ignored while ragdolling.
void Soldier::setLookUpDownAngle(float angle)
{
    if (m_ragDoll)
        return;
    m_lookUpDownAngle = angle;
    updateCameraTransformation();                            // / BF2.exe 5A8630
}

void Soldier::setLookLeftRightAngle(float angle)
{
    if (m_ragDoll)
        return;
    m_lookLeftRightAngle = angle;
    updateCameraTransformation();                            // / BF2.exe 5A8630
}

// . NO camera IS abort(). The movement basis is the soldier camera's absolute transformation,
// and a soldier without one kills the process rather than falling back to its own transform.
const Mat4& Soldier::getMovementMatrix()
{
    ICameraObject* camera = getSoldierCamera();
    if (!camera)
        abort();
    IObject* cameraObject = static_cast<IObject*>(camera->queryInterface(IID_IObject));
    return cameraObject->getAbsoluteTransformation();
}

// Plays a third-person flinch selected by hit bone and camera-relative shot direction.
// Requires armor; ragdolls and other character modes do not play a flinch.
void Soldier::playDamageAnimations()
{
    typedef object_detail::LayoutAccess L;

    if (m_ragDoll)                                   // +0x220 a ragdolling soldier does not flinch
        return;
    if (!L::geometry(this))
        return;
    if (!m_characterMode)                            // +0x284
        return;
    if (getParent())                                 // +0x28 a soldier in a vehicle does not flinch
        return;

    IArmorGLComp* const armor = static_cast<IArmorGLComp*>(getArmorComponent());
    if (armor->isDestroyed())                        // +0x54 unguarded armor pointer, as shipped
        return;

    const Vec3& hitDirection = armor->getLastHitDirection();       // +0xC0
    const int   bone         = armor->getLastHitBoneIndex();       // +0xB8
    const Mat4& movement     = getMovementMatrix();

#if DEDICATED && !defined(_MSC_VER)
    const bool frontHit=soldier_animation_arithmetic::hitFromFront(movement.m+8,hitDirection);
#else
    const float alongForward = movement.m[8]  * hitDirection.x
                             + movement.m[9]  * hitDirection.y
                             + movement.m[10] * hitDirection.z;
#endif

    const char* front;
    const char* back;
    switch (bone)
    {
    case 15:
    case 17: front = "hitFrontLeft";  back = "hitBackLeft";  break;
    case 31:
    case 33: front = "hitFrontRight"; back = "hitBackRight"; break;
    case 47: front = "hitFrontHead";  back = "hitBackHead";  break;
    default: front = "hitFrontBody";  back = "hitBackBody";  break;
    }

    // >= 0 is back - see the header block.
#if DEDICATED && !defined(_MSC_VER)
    const char* const trigger=frontHit ? front : back;
#else
    const char* const trigger = (alongForward >= 0.0f) ? back : front;
#endif

    if (m_characterMode == 1)
        m_animationSystem3P->playPostTrigger(std::string(trigger), false);   // +0x20
}

// ELF / 50 B PE. "Is weapon slot 0 present and enabled" - bit 0 of the IObject +0x04 flags
// word is its disable flag. Retail deliberately calls getActiveWeapon(0) twice.
bool Soldier::hasHandWeaponActive()
{
    if (!getActiveWeapon(0))
        return false;
    return (getActiveWeapon(0)->getFlags() & 1u) == 0;
}

// . changing SKY-diving state forces A pose change - but only if the soldier is holding
// something (activeItemIndex != -1). The requested pose is hard-set to 0 rather than computed.
void Soldier::setIsSkyDiving(bool skyDiving)
{
    if (m_isSkyDiving == skyDiving)
        return;
    const bool hadNoItem = (m_activeItemIndex == -1);
    m_isSkyDiving = skyDiving;
    if (!hadNoItem)
    {
        m_requestedPose = 0;
        executePoseChange();                                 // [FRONTIER]
    }
}

// Soldier::getWeaponFromIndex - ELF 0x81AE810, 133 B / PE 0x550F70, 111 B.
// This scans only m_weapons[0], the primary-fire bucket, NOT the flat m_weaponVec and not the
// 1-based item array. Null objects and objects without IItemObject are skipped. The matching object
// is deliberately re-read from the vector after getItemIndex(), preserving retail's access order.
IObject* Soldier::getWeaponFromIndex(int index) const
{
    for (unsigned int i = 0; i < m_weapons[0].size(); ++i)
    {
        IObject* const weapon = m_weapons[0][i];
        if (!weapon)
            continue;

        IItemObject* const item = static_cast<IItemObject*>(
            weapon->queryInterface(IID_IItemObject));
        if (item && item->getItemIndex() == index)
            return m_weapons[0][i];
    }
    return 0;
}

// [CHOSEN, not recovered] Contract at the declaration.
void Soldier::selectPortholeWeapon()
{
    // Taking over a bot's seat resolves the bot's cameras in onEnter, which stows the weapon as
    // for a seat with its own camera. A porthole occupant is armed.
    if (m_byte38D)
    {
        m_byte38D = false;
        updateWeaponIsActiveState();
    }

    if (hasHandWeaponActive() && isPortholeWeapon(getWeaponFromIndex(m_activeItemIndex)))
        return;

    // the primary weapon, then the pistol, then whatever else carries the component
    static const int preferred[] = { 3, 2, 1, 4, 5, 6, 7, 8, 9 };
    for (unsigned int i = 0; i < sizeof(preferred) / sizeof(preferred[0]); ++i)
    {
        IObject* const weapon = getWeaponFromIndex(preferred[i]);
        if (!isPortholeWeapon(weapon))
            continue;
        setActiveWeapon(weapon, 0);
        if (m_activeItemIndex == preferred[i])
            return;
    }

    m_byte38D = true;               // stowed, as in a seat with its own camera; onExit clears it
    updateWeaponIsActiveState();
}

// [CHOSEN, not recovered] Contract at the declaration.
void Soldier::placePortholeWeapon(IObject* weapon)
{
    if (!weapon || m_characterMode != 1 || !getPortholeSeatOf(this))
        return;
    const DefaultPortholeCompTemplate* const porthole = getPortholeComp(weapon);
    if (!porthole)
        return;

    IObject* muzzle = 0;
    for (IObject* child = const_cast<IObject*>(weapon->getChild()); child && !muzzle;
         child = child->getSibling())
    {
        if (child->getTemplate()->getName().compare(0, 6, "e_muzz") == 0)
            muzzle = child;
    }
    if (!muzzle)
        return;

    Mat4 pitch = Mat4::getIdentity();
    setRotateXDeg(pitch, m_lookUpDownAngle);
    Mat4 yaw = Mat4::getIdentity();
    setRotateYDeg(yaw, m_lookLeftRightAngle);
    Mat4 held = Mat4::getIdentity();
    held.rotMult(pitch, yaw);                    // the aim, in the soldier's frame

    // The muzzle stays on one point of the port: straight out from the pivot of
    // updateCameraTransformation, whatever the aim. Only the direction of the weapon, and with it
    // the cone of its muzzle effects, follows the aim.
    // A seat may move this point (porthole.flashOffset on the seat template) without moving the
    // eye: the soldier's frame here is the port camera's frame.
    const Vec3& eye = getPoseCameraPosition(1);
    const DefaultPortholeCompTemplate* const seat = getPortholeSeatComp(getPortholeSeatOf(this));
    const Vec3 zero = { 0.0f, 0.0f, 0.0f };
    const Vec3& shift = seat ? seat->getFlashOffset() : zero;
    const Vec3 point = { eye.x + shift.x, eye.y + shift.y,
                         eye.z + porthole->getPivotDistance() + porthole->getFlashDistance()
                             + shift.z };
    const Vec3& offset = muzzle->getRelativePosition();
    held.m[12] = point.x - (offset.x * held.m[0] + offset.y * held.m[4] + offset.z * held.m[8]);
    held.m[13] = point.y - (offset.x * held.m[1] + offset.y * held.m[5] + offset.z * held.m[9]);
    held.m[14] = point.z - (offset.x * held.m[2] + offset.y * held.m[6] + offset.z * held.m[10]);
    weapon->setRelativeTransformation(held);
}

// . "Previous" is a two-slot preference, not a history: weapon1 if it is still selectable,
// weapon2 otherwise. Retail dispatches GenericFireArm::isSelectable through the object's primary
// vtable, so keep that direct product-class call rather than reducing it to a template flag.
IObject* Soldier::getPreviousWeapon() const
{
    if (m_weapon1 && static_cast<GenericFireArm*>(m_weapon1)->isSelectable())
        return m_weapon1;
    return m_weapon2;
}

// . Ask the item at `index`, skip it if its IObject disable bit is set, then forward the
// message through the typed IObject virtual.
void Soldier::sendMessageToItem(int index, TemplateMessage message, IPlayer* player, bool flag)
{
    IObject* item = getItem(index);
    if (!item)
        return;
    if (item->getFlags() & 1u)
        return;
    item->handleMessage(message, player, flag);              // ELF +0x104 / typed MSVC slot
}

// . THE HIT lasts sixteen ticks. The speed is stored and a deadline stamped at
// getTickCount() + 16 - roughly half a second at 30 Hz.
void Soldier::setHitByVehicleSpeed(const Vec3& speed)
{
    m_hitByVehicleSpeed.x = speed.x;
    m_hitByVehicleSpeed.y = speed.y;
    m_hitByVehicleSpeed.z = speed.z;
    m_hitByVehicleSpeedTicks = WorldPref::getTickCount() + tick_window_settings::window(16);
}

#if !DEDICATED
// [TEMP] [RETIRE-WHEN: helmet-drop-verified] One line with the state of a dropped helmet object: is it
// found, does it have a geometry, where is it (object and drawn position), how fast, how far from the
// camera, and the two opacity factors. Read only.
static void logHelmetState(const char* tag, unsigned int soldierId, int helmetId, IObject* helmet)
{
    typedef object_detail::LayoutAccess L;
    if (!helmet)
    {
        temphelmet::write("helmet-state %s soldier=%u helmet=%d found=0", tag, soldierId, helmetId);
        return;
    }
    void* const geometry = L::geometry(helmet);
    const Vec3& at = helmet->getAbsolutePosition();
    const Mat4& visual = helmet->getVisualAbsoluteTransformation();
    IPhysicsNode* const node = static_cast<IPhysicsNode*>(L::physicsNode(helmet));
    const Vec3 zero = { 0.0f, 0.0f, 0.0f };
    const Vec3& speed = node ? node->getPositionalSpeed() : zero;
    Mat4 camera = Mat4::getIdentity();
    objectManager->getCameraInfo(&camera, 0, 0);
    const float dx = camera.m[12] - at.x;
    const float dy = camera.m[13] - at.y;
    const float dz = camera.m[14] - at.z;
    float radius = -1.0f;
    float alpha = -1.0f;
    float opacity = -1.0f;
    void* geometryTemplate = 0;
    if (geometry)
    {
        radius = geometry_part::getBoundingRadius(geometry);
        geometryTemplate = geometry_part::getTemplate(geometry);
        const geom::GeometryInstanceData* const instance = static_cast<const geom::GeometryInstanceData*>(geometry);
        alpha = instance->m_float28;
        opacity = instance->m_float2C;
    }
    temphelmet::write("helmet-state %s soldier=%u helmet=%d found=1 flags=0x%x destroyed=%d geometry=%p "
                      "geometryTemplate=%p collision=%p physics=%p radius=%.3f alpha=%.3f opacity=%.3f "
                      "at=%.2f/%.2f/%.2f drawnAt=%.2f/%.2f/%.2f speed=%.2f/%.2f/%.2f cameraDistance=%.1f",
                      tag, soldierId, helmetId, helmet->getFlags(), helmet->isObjectDestroyed() ? 1 : 0, geometry,
                      geometryTemplate, L::collisionMesh(helmet), static_cast<void*>(node), radius, alpha, opacity,
                      at.x, at.y, at.z, visual.m[12], visual.m[13], visual.m[14], speed.x, speed.y, speed.z,
                      std::sqrt(dx * dx + dy * dy + dz * dz));
}

// [TEMP] Samples a dropped helmet at 0, 0.5, 1, 2 and 3.5 s after this soldier first reports it (wall clock),
// once per stage. Called from handleUpdate while the soldier still holds its kit.
static void pollHelmetLog(unsigned int soldierId, int helmetId)
{
    struct Watch { long long startUs; int stage; };
    static std::map<int, Watch> watches;
    static const long long kStageUs[5] = { 0, 500000, 1000000, 2000000, 3500000 };
    static const char* const kStageTag[5] = { "t+0s", "t+0.5s", "t+1s", "t+2s", "t+3.5s" };
    const long long now = static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
    std::map<int, Watch>::iterator it = watches.find(helmetId);
    if (it == watches.end())
    {
        Watch fresh;
        fresh.startUs = now;
        fresh.stage = 0;
        it = watches.insert(std::make_pair(helmetId, fresh)).first;
    }
    Watch& watch = it->second;
    if (watch.stage >= 5 || now - watch.startUs < kStageUs[watch.stage])
        return;
    logHelmetState(kStageTag[watch.stage], soldierId, helmetId,
                   objectManager->getObjectFromGrid(static_cast<unsigned int>(helmetId)));
    ++watch.stage;
}
#endif

// BF2.exe 0x61D210..0x61D3EC. Dedicated PE 0x5BC660 / ELF 0x81B6E60 only clear the timer.
void Soldier::dropHelmetFx()
{
    m_helmetTime = 0.0f;
#if !DEDICATED
    typedef object_detail::LayoutAccess L;
    if (isDedicated() || !m_kit)
    {
        if (temphelmet::on())                        // [TEMP] [RETIRE-WHEN: helmet-drop-verified]
            temphelmet::write("drop-skip soldier=%u reason=no-kit", L::objectId(this));
        return;
    }

    const KitTemplate* const kitTemplate = static_cast<const KitTemplate*>(L::objectTemplate(m_kit));
    if (kitTemplate->m_dropHeadwear.empty())
    {
        if (temphelmet::on())                        // [TEMP]
            temphelmet::write("drop-skip soldier=%u reason=no-dropHeadwear kit=%s", L::objectId(this),
                              L::objectTemplate(m_kit)->getName().c_str());
        return;
    }
    IObjectTemplate* const helmetTemplate = objectTemplateManager->getTemplate(kitTemplate->m_dropHeadwear);
    if (!helmetTemplate)
    {
        if (temphelmet::on())                        // [TEMP]
            temphelmet::write("drop-skip soldier=%u reason=no-template kit=%s headwear=%s", L::objectId(this),
                              L::objectTemplate(m_kit)->getName().c_str(), kitTemplate->m_dropHeadwear.c_str());
        return;
    }
    throwHeadwear(helmetTemplate);
#endif
}

// [CHOSEN, not recovered] See Soldier.h. Requires m_kit.
void Soldier::throwHeadwear(IObjectTemplate* helmetTemplate)
{
#if !DEDICATED
    typedef object_detail::LayoutAccess L;
    if (!droppedHeadwearOnDeath())                 // openbf2.drop.headwearOnDeath 0: it stays on the head
        return;
    IObject* const helmet = helmetTemplate->createObject();
    helmet->init();
    IPhysicsNode* const physics = static_cast<IPhysicsNode*>(L::physicsNode(helmet));
    const Mat4& worldTransform = getAbsoluteTransformation();
    if (m_ragDoll)
    {
        const Vec3& speed = m_ragDoll->getParticleSpeed(47);
        const float scale = *g_throwHelmetVar;
        const Vec3 thrown = { speed.x * scale, speed.y * scale, speed.z * scale };
        physics->addPositionalSpeed(thrown);
        if (droppedHeadwearSpin() <= 0.0f)
            physics->addRotationalSpeed(fallingFxSpin());   // retail spin; the shot spin is added below
    }

    // [CHOSEN, not recovered] Retail adds only the ragdoll head speed (metres per ragdoll step, about
    // 0.03) times soldier_throwHelmet, so the helmet drops straight down. Kick it along the killing shot
    // and lift it a little.
    {
        Vec3 kick = { 0.0f, *g_throwHelmetLiftVar, 0.0f };
        IArmorGLComp* const armor = static_cast<IArmorGLComp*>(getArmorComponent());
        if (armor)
        {
            const Vec3& shot = armor->getLastHitDirection();
            const float length = sqrtf(shot.x * shot.x + shot.y * shot.y + shot.z * shot.z);
            if (length > 0.001f)
            {
                const float scale = *g_throwHelmetKickVar / length;
                kick.x += shot.x * scale;
                kick.y += shot.y * scale;
                kick.z += shot.z * scale;
            }
        }
        physics->addPositionalSpeed(kick);
    }

    // BF2.exe 0x61D38E..0x61D3C1: head bone 47, then soldier world. 0x6D9620 multiplies all sixteen
    // entries, including the fourth column.
    // [CHOSEN, not recovered] Retail picks the rig of the character mode. Bone 47 is the head only on the
    // third-person rig (it is a finger on the first-person rig), and a man-down local player is in first
    // person, so the third-person rig is used in both modes.
    Mat4 transform = Mat4::getIdentity();
    transform.fullMult(m_collisionSkeleton->m_transforms[47], worldTransform);
    helmet->setAbsoluteTransformation(transform);

    // [CHOSEN, not recovered] Spin from the killing shot (headwearShotSpin), or retail's random spin.
    if (droppedHeadwearSpin() > 0.0f)
    {
        Vec3 direction = { 0.0f, 0.0f, 0.0f };
        const std::map<unsigned int, Vec3>::iterator shot = s_headShotDirection.find(L::objectId(this));
        const bool fromKillEvent = shot != s_headShotDirection.end();   // [TEMP] log only
        if (shot != s_headShotDirection.end())
        {
            direction = shot->second;
            s_headShotDirection.erase(shot);
        }
        else if (IArmorGLComp* const armor = static_cast<IArmorGLComp*>(getArmorComponent()))
        {
            direction = armor->getLastHitDirection();
        }
        IObject* const root = getRootParent(this);
        Vec3 impact = { 0.0f, 0.0f, 0.0f };
        const bool hasImpact = findHeadImpact(L::objectId(root ? root : this), impact);
        const Vec3 headCentre = { transform.m[12], transform.m[13], transform.m[14] };
        Vec3 spin = { 0.0f, 0.0f, 0.0f };
        const bool fromShot = headwearShotSpin(direction, hasImpact, impact, headCentre, spin);
        if (!fromShot)
            spin = fallingFxSpin();
        physics->addRotationalSpeed(spin);
        if (temphelmet::on())                        // [TEMP] [RETIRE-WHEN: headwear-spin-verified]
            temphelmet::write("spin soldier=%u headwear=%s source=%s dir=%.2f/%.2f/%.2f impact=%d "
                              "offset=%.3f/%.3f/%.3f fromShot=%d spin=%.2f/%.2f/%.2f",
                              L::objectId(this), helmetTemplate->getName().c_str(),
                              fromKillEvent ? "kill" : "armor", direction.x, direction.y,
                              direction.z, hasImpact ? 1 : 0, impact.x - headCentre.x, impact.y - headCentre.y,
                              impact.z - headCentre.z, fromShot ? 1 : 0, spin.x, spin.y, spin.z);
    }
    m_dword2D4 = static_cast<int>(L::objectId(helmet));  // client Soldier +0x308 / ELF +0x2D4
    holdDroppedHeadwear(helmet);                 // [CHOSEN, not recovered] it stays as long as this soldier

    if (L::geometry(m_kit))
        geometry_part::setExcludedPart(L::geometry(m_kit), 47, true);

    if (temphelmet::on())                            // [TEMP]
    {
        const Vec3 zero = { 0.0f, 0.0f, 0.0f };
        const Vec3& head = m_ragDoll ? m_ragDoll->getParticleSpeed(47) : zero;
        temphelmet::write("drop soldier=%u helmet=%u kit=%s headwear=%s kitGeometry=%d ragdoll=%d mode=%d "
                          "ragdollHeadSpeed=%.2f/%.2f/%.2f at=%.2f/%.2f/%.2f soldierAt=%.2f/%.2f/%.2f "
                          "helmetSpeed=%.2f/%.2f/%.2f",
                          L::objectId(this), L::objectId(helmet), L::objectTemplate(m_kit)->getName().c_str(),
                          helmetTemplate->getName().c_str(), L::geometry(m_kit) ? 1 : 0, m_ragDoll ? 1 : 0,
                          static_cast<int>(m_characterMode), head.x, head.y, head.z, transform.m[12],
                          transform.m[13], transform.m[14], worldTransform.m[12], worldTransform.m[13],
                          worldTransform.m[14], physics->getPositionalSpeed().x,
                          physics->getPositionalSpeed().y, physics->getPositionalSpeed().z);
        logHelmetState("drop", L::objectId(this), m_dword2D4, helmet);
    }
#endif
}

void Soldier::dropHeadwearInVehicle(int crewKitIndex)
{
#if !DEDICATED
    typedef object_detail::LayoutAccess L;
    if (isDedicated() || !m_kit || m_dword2D4 != -1)
        return;
    std::string name;
    if (crewKitIndex == 7)
    {
        const std::string& soldierName = L::objectTemplate(this)->getName();    // "us_light_soldier"
        name = soldierName.substr(0, soldierName.find('_')) + "_headwear_crew";
    }
    else if (crewKitIndex == -1)
    {
        name = static_cast<const KitTemplate*>(L::objectTemplate(m_kit))->m_dropHeadwear;
    }
    IObjectTemplate* const headwear = name.empty() ? 0 : objectTemplateManager->getTemplate(name);
    if (temphelmet::on())                            // [TEMP] [RETIRE-WHEN: helmet-drop-verified]
        temphelmet::write("vehicle-drop soldier=%u crewKitIndex=%d headwear=%s template=%p", L::objectId(this),
                          crewKitIndex, name.c_str(), static_cast<void*>(headwear));
    if (headwear)
        throwHeadwear(headwear);
#endif
}

void Soldier::dropGearUnderParachute(bool headKill, IObject* chute)
{
#if !DEDICATED
    typedef object_detail::LayoutAccess L;
    if (isDedicated())
        return;
    const IPhysicsNode* const chuteNode = chute ? static_cast<const IPhysicsNode*>(L::physicsNode(chute)) : 0;
    const Vec3 drift = chuteNode ? chuteNode->getPositionalSpeed() : Vec3();
    if (temphelmet::on())                            // [TEMP] [RETIRE-WHEN: parachute-drop-verified]
        temphelmet::write("parachute-death soldier=%u headKill=%d weaponKey=%d headwearKey=%d item=%d "
                          "drift=%.2f/%.2f/%.2f",
                          L::objectId(this), headKill ? 1 : 0, parachuteWeaponDropOnDeath(),
                          parachuteHeadwearDropOnDeath(), static_cast<int>(m_activeItemIndex), drift.x, drift.y,
                          drift.z);

    if (parachuteWeaponDropOnDeath())
    {
        const int before = m_dword2D0;
        dropWeaponOnDeath();
        IObject* const weapon = m_dword2D0 != -1 && m_dword2D0 != before
            ? objectManager->getObjectFromGrid(static_cast<unsigned int>(m_dword2D0)) : 0;
        if (weapon && L::physicsNode(weapon) && chuteNode)
            static_cast<IPhysicsNode*>(L::physicsNode(weapon))->addPositionalSpeed(drift);
    }
    else
    {
        s_weaponGone.insert(L::objectId(this));       // 0: the weapon stays for the rest of this death
    }

    if (headKill && parachuteHeadwearDropOnDeath() && m_dword2D4 == -1)
    {
        dropHeadwearInVehicle(-1);
        IObject* const headwear = m_dword2D4 != -1
            ? objectManager->getObjectFromGrid(static_cast<unsigned int>(m_dword2D4)) : 0;
        if (headwear && L::physicsNode(headwear) && chuteNode)
            static_cast<IPhysicsNode*>(L::physicsNode(headwear))->addPositionalSpeed(drift);
    }
#endif
}

// [CHOSEN, not recovered] Retail has the whole helmet drop but never starts m_helmetTime.
void Soldier::armHelmetDrop()
{
#if !DEDICATED
    if (isDedicated() || m_dword2D4 != -1)       // this body's helmet has already dropped
        return;
    // The short delay lets the new ragdoll form first, so the drop sees its head speed and pose.
    m_helmetTime = 0.1f;
#endif
}

// [CHOSEN, not recovered] Head kills only. Client side: no server, protocol or game data change.
void armHeadKillHelmetDrop(IPlayer* victim, unsigned int material, const Vec3& shotDirection)
{
#if !DEDICATED
    if (isDedicated() || !victim)
        return;
    IObject* const body = victim->getVehicle();
    if (temphelmet::on())                            // [TEMP] [RETIRE-WHEN: helmet-drop-verified]
    {
        const bool onFoot = body && body->getTemplate()->getClassID() == CID_SoldierTemplate;
        IArmorGLComp* const armor = onFoot
            ? static_cast<IArmorGLComp*>(static_cast<Soldier*>(body)->getArmorComponent()) : 0;
        temphelmet::write("kill player=%d local=%d material=%u head=%d onFoot=%d soldier=%u bone=%d "
                          "controlled=%s class=%d",
                          static_cast<int>(victim->getId()),
                          playerManager->getLocalHumanPlayer() == victim ? 1 : 0, material,
                          isHeadMaterial(material) ? 1 : 0, onFoot ? 1 : 0,
                          body ? object_detail::LayoutAccess::objectId(body) : 0u,
                          armor ? armor->getLastHitBoneIndex() : -1,
                          body ? body->getTemplate()->getName().c_str() : "-",
                          body ? static_cast<int>(body->getTemplate()->getClassID()) : -1);
    }
    // [CHOSEN, not recovered] Killed under a parachute: the controlled object is the chute, or a soldier that
    // is still its child. Weapon and headwear fall there (openbf2.drop.parachute*).
    IObject* chute = 0;
    for (IObject* object = body; object && !chute; object = object->getParent())
        if (object->getTemplate()->getClassID() == CID_ParachuteTemplate)
            chute = object;
    if (chute)
    {
        IObject* const rider = victim->getDefaultVehicle();
        if (rider && rider->getTemplate()->getClassID() == CID_SoldierTemplate)
        {
            s_headShotDirection[object_detail::LayoutAccess::objectId(rider)] = shotDirection;
            static_cast<Soldier*>(rider)->dropGearUnderParachute(isHeadMaterial(material), chute);
        }
        return;
    }
    if (!isHeadMaterial(material))
        return;
    if (body && body->getTemplate()->getClassID() == CID_SoldierTemplate)
    {
        s_headShotDirection[object_detail::LayoutAccess::objectId(body)] = shotDirection;
        static_cast<Soldier*>(body)->armHelmetDrop();
        return;
    }
    // [CHOSEN, not recovered] A head kill on a seat that shows its gunner (a cupola, an open gunner): the
    // victim's own soldier sits in it. Aircraft seats (crew kit 8 and 9) drop nothing.
    IObject* const soldier = victim->getDefaultVehicle();
    if (!body || !soldier || soldier->getTemplate()->getClassID() != CID_SoldierTemplate
        || body->getTemplate()->getClassID() != CID_PlayerControlObjectTemplate)
        return;
    const int crewKit = static_cast<const PlayerControlObjectTemplate*>(body->getTemplate())->getCrewKitIndex();
    s_headShotDirection[object_detail::LayoutAccess::objectId(soldier)] = shotDirection;
    static_cast<Soldier*>(soldier)->dropHeadwearInVehicle(crewKit);
#endif
}

// BF2.exe 0x5A7A50..0x5A7C08; dedicated ELF 0x81AD580 is empty.
void Soldier::triggerFootStepEffect(int material, int footMaterial)
{
#if !DEDICATED
    if (isDedicated() || footMaterial < 0 || m_pose != 0)
        return;
    IPlayerControlObject* const control = static_cast<IPlayerControlObject*>(this);
    if (!control->getOccupingPlayer() || control->getOccupingPlayer()->hasFirstPersonView())
        return;

    Mat4 camera = Mat4::getIdentity();
    objectManager->getCameraInfo(&camera, 0, 0);
    const Vec3& position = getAbsolutePosition();
    const Vec3 distance = {camera.m[12] - position.x, camera.m[13] - position.y,
                           camera.m[14] - position.z};
    if (std::sqrt(distance.x * distance.x + distance.y * distance.y + distance.z * distance.z)
        > *g_footstepCullDistance)
        return;

    IObjectTemplate* const effectTemplate = static_cast<IObjectTemplate*>(
        static_cast<MaterialManager*>(materialManager)->getEffectTemplate(material, footMaterial, 0));
    if (!effectTemplate)
        return;
    IObject* const effect = effectTemplate->createObject();
    if (!effect)
        return;

    // Retail re-reads pose after creation, even though the entry gate requires standing.
    const float offset = m_pose == 0 ? *g_footstepOffsetStand : *g_footstepOffsetProne;
    Mat4 transform = getAbsoluteTransformation();
    transform.m[12] += 0.0f;
    transform.m[13] += *g_footstepOffsetY;
    transform.m[14] += 0.0f;
    const Vec3& speed = static_cast<IPhysicsNode*>(
        object_detail::LayoutAccess::physicsNode(this))->getPositionalSpeed();
    const Vec3 displacement = {speed.x * offset, speed.y * offset, speed.z * offset};
    transform.m[12] += displacement.x;
    transform.m[13] += displacement.y;
    transform.m[14] += displacement.z;

    if (object_detail::LayoutAccess::objectTemplate(effect)->getClassID() == CID_EffectBundleTemplate ||
        object_detail::LayoutAccess::objectTemplate(effect)->getClassID() == CID_GroundEffectBundleTemplate)
    {
        const Plane3 plane = {{transform.m[4], transform.m[5], transform.m[6]},
            -(transform.m[14] * transform.m[6] + transform.m[13] * transform.m[5]
              + transform.m[12] * transform.m[4])};
        static_cast<EffectBundle*>(effect)->setCollisionPlane(plane);
    }
    effect->setTransformation(transform);
    effect->init();
    effect->handleMessage(static_cast<TemplateMessage>(0), 0, false);
#endif
}

#if !DEDICATED
namespace {

// [CHOSEN, not recovered] Retail clears a kit's look from the body the moment the kit drops. Here the body
// keeps it: one client-side copy of the kit geometry per dropped kit, keyed by the kit's object id. The copy
// is a child of the body and reads the body's bone palette the same way a carried kit does (pickupKit), so
// it follows the ragdoll with no per-frame work. Only the body and the kit can end it. Under a parachute the
// kit is destroyed at once (exitPlayer, a kit that leaves a child object), so there only the body ends it.
struct KitGhost
{
    Soldier* soldier;
    IObject* ghost;
};
std::map<unsigned int, KitGhost> s_kitGhosts;
std::vector<KitGhost> s_bodyGhosts;        // ghosts that outlive their kit (parachute deaths)
const Soldier* s_soldierTearingDown = 0;   // the destructor's own dropKit leaves no ghost

void destroyKitGhost(const KitGhost& entry, const char* reason)
{
    for (IObject* child = entry.soldier->getChild(); child; child = child->getSibling())
    {
        if (child != entry.ghost)
            continue;
        // The palette belongs to the body: unhook it before the body can free or reuse it.
        if (void* const geometry = object_detail::LayoutAccess::geometry(child))
            geometry_part::setBoneTransforms(geometry, 0, 0);
        entry.soldier->removeChild(child);
        child->destroy(true);
        if (temphelmet::on())                                               // [TEMP] [RETIRE-WHEN: kit-geometry-verified]
            temphelmet::write("kit-ghost release soldier=%u reason=%s",
                              object_detail::LayoutAccess::objectId(entry.soldier), reason);
        return;
    }
}

void releaseKitGhostsOf(const Soldier* soldier, const char* reason)
{
    for (std::map<unsigned int, KitGhost>::iterator it = s_kitGhosts.begin(); it != s_kitGhosts.end();)
    {
        if (it->second.soldier != soldier)
        {
            ++it;
            continue;
        }
        const KitGhost entry = it->second;
        s_kitGhosts.erase(it++);
        destroyKitGhost(entry, reason);
    }
    for (std::size_t i = 0; i < s_bodyGhosts.size();)
    {
        if (s_bodyGhosts[i].soldier != soldier)
        {
            ++i;
            continue;
        }
        const KitGhost entry = s_bodyGhosts[i];
        s_bodyGhosts.erase(s_bodyGhosts.begin() + i);
        destroyKitGhost(entry, reason);
    }
}

} // namespace

void forgetSoldierDroppedGear(unsigned int soldierObjectId, unsigned int gearObjectId)
{
    IObject* const object = objectManager->getObjectFromGrid(soldierObjectId);
    if (object && object->getTemplate()->getClassID() == CID_SoldierTemplate)
        static_cast<Soldier*>(object)->forgetDroppedGear(static_cast<int>(gearObjectId));
}

void releaseKitGhost(unsigned int kitObjectId)
{
    const std::map<unsigned int, KitGhost>::iterator it = s_kitGhosts.find(kitObjectId);
    if (it == s_kitGhosts.end())
        return;
    const KitGhost entry = it->second;
    s_kitGhosts.erase(it);
    destroyKitGhost(entry, "kit");
}

// The ghost uses the same "<army>_Kits" name the pickup gives the carried kit (Kit::handlePickup), here as the
// SimpleObject template of that name the kit .con files define, and the sub-geometry the kit shows now.
void Soldier::leaveKitGhost(Kit* kit)
{
    typedef object_detail::LayoutAccess L;
    void* const kitGeometry = L::geometry(kit);
    if (!kitGeometry || !m_collisionSkeleton || !droppedKitGhost())
        return;
    const std::string& soldierName = getTemplate()->getName();
    const std::string ghostName = soldierName.substr(0, soldierName.find('_') + 1) + "Kits";
    IObjectTemplate* const ghostTemplate = objectTemplateManager->getTemplate(ghostName);
    IObject* const ghost = ghostTemplate ? ghostTemplate->createObject() : 0;
    if (ghost)
        ghost->init();
    void* const geometry = ghost ? L::geometry(ghost) : 0;
    const int subgeom = geometry_part::getSubgeom(kitGeometry);
    if (temphelmet::on())                                                   // [TEMP] [RETIRE-WHEN: kit-geometry-verified]
        temphelmet::write("kit-ghost create soldier=%u kit=%u template=%s found=%d geometry=%d subgeom=%d "
                          "bones=%d helmetDropped=%d",
                          L::objectId(this), L::objectId(kit), ghostName.c_str(), ghostTemplate ? 1 : 0,
                          geometry ? 1 : 0, subgeom, static_cast<int>(m_collisionSkeleton->m_boneCount),
                          m_dword2D4);
    if (!geometry)
    {
        if (ghost)
            ghost->destroy(true);
        return;
    }
    geometry_part::setSubgeom(geometry, subgeom);
    geometry_part::setBoneTransforms(geometry, m_collisionSkeleton->m_transforms,
                                     static_cast<int>(m_collisionSkeleton->m_boneCount));
    geometry_part::setLod(geometry, 0);                                     // as pickupKit does
    if (m_dword2D4 != -1)
        geometry_part::setExcludedPart(geometry, 47, true);                // the helmet part already fell
    addChild(ghost);
    ghost->setRelativeTransformation(Mat4::getIdentity());
    releaseKitGhost(L::objectId(kit));
    KitGhost entry = { this, ghost };
    if (parachuteAbove(this))
    {
        s_bodyGhosts.push_back(entry);
        if (temphelmet::on())                                // [TEMP] [RETIRE-WHEN: parachute-suicide-verified]
            temphelmet::write("kit-ghost keep soldier=%u kit=%u reason=parachute", L::objectId(this),
                              L::objectId(kit));
    }
    else
        s_kitGhosts[L::objectId(kit)] = entry;
}
#endif

// Dedicated bodies for the breath-holding meter and ladder exit are empty.
void Soldier::updateHoldBreathUnderwaterTime(float) { }
void Soldier::removeFromLadder()                 { }

// Resets an unoccupied soldier, releasing ragdoll, occupant references and animation state.
// Aborts if this soldier or its parent control object is occupied, then unregisters the reset soldier.
void Soldier::resetInstance()
{
#if !DEDICATED
    // [CHOSEN, not recovered] A despawned body is not updated again, so its blood pool is told here.
    ground_blood::onSoldierGone(this);
#endif
    m_float274 = -1.0f;
    m_float278 = -1.0f;
    m_dword26C = 0;                              // +0x26C
    m_dword270 = 4;                              // +0x270 four, not zero

    // Two refcounted blocks, released identically.
    if (m_refBlock1D8)
    {
        int* count = static_cast<int*>(m_refBlock1D8);
        if ((*count)-- == 1)
            operator delete(m_refBlock1D8);
    }
    m_refBlock1D8 = 0;

    if (m_occupyingPlayerWeak)
    {
        int* count = static_cast<int*>(m_occupyingPlayerWeak);
        if ((*count)-- == 1)
            operator delete(m_occupyingPlayerWeak);
    }
    m_occupyingPlayerWeak = 0;

    m_isOccupied = false;
    m_pose = 0;
    m_activeItemIndex = -1;                      // nothing held
    m_poseInputLatch = 0;
    m_requestedPose = 0;
    m_kit = 0;
    m_kitBeingPickedUp = 0;
    m_facingDegrees = 0.0f;
    m_dword1EC = 0;
    m_smoothedStrafe = 0.0f;
    m_smoothedForward = 0.0f;
    m_isManDown = 0;                              // the ELF writes only its LOW byte
    m_lookUpDownAngle = 0.0f;
    m_lookLeftRightAngle = 0.0f;
    m_cameraPitch = 0.0f;
    m_cameraYaw = 0.0f;
    m_float214 = 0;

    m_cameraSpringDisplacement.x = 0.0f;          // +0x288
    m_cameraSpringDisplacement.y = 0.0f;          // +0x28C
    m_cameraSpringDisplacement.z = 0.0f;          // +0x290
    m_yawDeltaThisTick = 0.0f;                   // +0x294
    m_pitchDeltaThisTick = 0.0f;                 // +0x298
    m_dword29C = 0;                             // +0x29C
    m_ikObject = 0;                              // +0x264
    m_ikTemplateComponent = 0;                   // +0x268

    m_soldierSpeedIndex = 3;                     // three, not zero
    m_lastContactMaterial = -1;
    m_dword2D0 = -1;
    m_isSwimming = false;
    m_poseChangeProgress = 0.0f;
    m_poseChangeDuration = 0.0f;
    m_poseCamera.reset();                    // [CHOSEN, not recovered] PoseCameraTransition.h
    m_diveFireBlock = 0.0f;
    m_soldierSpeed = 0.0f;
    m_timeToEnableWeapon = 0.0f;
#if !DEDICATED
    releaseDroppedHeadwear(m_dword2D4);          // [CHOSEN, not recovered] the soldier is gone for good
    releaseKitGhostsOf(this, "reset");           // [CHOSEN, not recovered] the body leaves with its kit look
    s_weaponGone.erase(object_detail::LayoutAccess::objectId(this));
#endif
    m_dword2D4 = -1;
    m_weapon2 = 0;
    m_medicCalled = 0;
    m_weapon1 = 0;
    m_ladderId = 0;
    m_isSkyDiving = false;
    m_thirdSpeedOnce = false;                           // +0x314
    m_helmetTime = 0.0f;

    m_explosionForce.x = 0.0f;
    m_explosionForce.y = 0.0f;
    m_explosionForce.z = 0.0f;
    m_ammoStatus = 15;                           // 0b1111 - full
    m_explosionForceTime = 0.0f;

    m_byte27C = false;
    m_byte27D = false;
    m_float230 = 0.0f;
    m_headPosition.x = 0.0f;
    m_headPosition.y = 0.0f;
    m_headPosition.z = 0.0f;
    m_inverseKinematicDisabled = false;
    m_byte27F[0] = false;                        // +0x27F
    m_byte27F[1] = false;                        // +0x280

    m_byte37C = false;
    m_characterMode = 1;                         // one, not zero
    m_byte38D = false;
    m_inputSuppressTimer = 0.0f;
    m_weaponStowed = false;
    m_deployAnimationActive = false;
    m_deployAnimationTimer = 0.0f;
    m_byte384 = false;
    m_byte385 = false;
    m_dword388 = 0;
    m_ziplineId = 0;
    m_grapplingHookId = 0;
    m_readyToClimbTime = 0.0f;
    m_byte399 = false;

    // The ragdoll is destroyed outright, not just dropped.
    if (m_ragDoll)
    {
        delete m_ragDoll;               // ghost - ~RagDoll + operator delete
        m_ragDoll = 0;
    }

    if (m_collisionSkeleton)
        skeletonClearAllIk(m_collisionSkeleton); // ghost - dice::anim is unrecovered

    // Both animation-system instances, walked as a stride-2 array: +0x258 and +0x260.
    if (m_animationSystem1P)
        m_animationSystem1P->reset();
    if (m_animationSystem3P)
        m_animationSystem3P->reset();

    // THE invariant. Two questions, either one fatal.
    IPlayerControlObject* parentPco = 0;
    for (IObject* node = getParent(); node; node = node->getParent())
    {
        parentPco = static_cast<IPlayerControlObject*>(
            node->queryInterface(IID_IPlayerControlObject));
        if (parentPco)
            break;
    }
    if (parentPco)
    {
        // The ELF walks the chain a second time here rather than reusing what it just found.
        IPlayerControlObject* again = 0;
        for (IObject* node = getParent(); node; node = node->getParent())
        {
            again = static_cast<IPlayerControlObject*>(
                node->queryInterface(IID_IPlayerControlObject));
            if (again)
                break;
        }
        if (again->getOccupingPlayer())
            abort();
    }
    if (getOccupingPlayer())
        abort();

    say(0, 0);                                   // stop any speech - see say()
    gameLogic->removePco(this);                  // IGameLogic +0x19C
}

// Soldier rig setters use the console property names without a set prefix.

// Clears animation pointers and marks an existing fallingWeapon template with flag 0x40.
void SoldierTemplate::initAnimation()
{
    m_skeleton1P = 0;
    m_animationSystem1P = 0;
    m_animationSystem3P = 0;
    m_skeleton3P = 0;

    IObjectTemplate* weapon = objectTemplateManager->getTemplate(std::string("fallingWeapon"));
    m_weapObjTemplate = weapon;
    if (weapon)
        weapon->updateFlags(0x40u, 0u);          // IObjectTemplate +0x4C
}

// Deletes both skeletons and releases both animation templates; manager release accepts null.
void SoldierTemplate::releaseAnimation()
{
    if (m_skeleton1P)
        delete m_skeleton1P;
    if (m_skeleton3P)
        delete m_skeleton3P;

    animationSystemManagerRelease(m_animationSystem1P);      // unguarded, see above
    animationSystemManagerRelease(m_animationSystem3P);
}

// Drops the kit and releases animation, sound and weak occupant references.
Soldier::~Soldier()
{
    ragdoll_death::forget(this);                 // [CHOSEN, not recovered] SW_BLAST_ONCE / SW_SEAT_EXIT
    m_helmetTime = 0.0f;                         // [CHOSEN, not recovered] teardown drops no helmet
#if !DEDICATED
    s_soldierTearingDown = this;
#endif
    dropKit();
#if !DEDICATED
    s_soldierTearingDown = 0;
    releaseDroppedHeadwear(m_dword2D4);          // [CHOSEN, not recovered] the headwear leaves with the body
    releaseKitGhostsOf(this, "destroy");         // before releaseAnimation frees the palette the ghost reads
    s_weaponGone.erase(object_detail::LayoutAccess::objectId(this));
#endif
    releaseAnimation();
    m_soldierSound->stopDrowningSound();

    if (m_soldierSound)
        delete m_soldierSound;

    if (m_refBlock1D8)
    {
        int* count = static_cast<int*>(m_refBlock1D8);
        if ((*count)-- == 1)
            operator delete(m_refBlock1D8);
    }
    if (m_usedVehicleWeak)
    {
        int* count = static_cast<int*>(m_usedVehicleWeak);
        if ((*count)-- == 1)
            operator delete(m_usedVehicleWeak);
    }
    if (m_occupyingPlayerWeak)
    {
        int* count = static_cast<int*>(m_occupyingPlayerWeak);
        if ((*count)-- == 1)
            operator delete(m_occupyingPlayerWeak);
    }
}

// Deletes the ragdoll and both owned skeleton/animation-system pairs, clearing their pointers.
// BF2.exe 0x0061C9D0; bf2_w32ded.exe 0x005BC150; ELF 0x081B25C0.
void Soldier::releaseAnimation()
{
#if !DEDICATED
    releaseShadowProxy();                                    // [CHOSEN, not recovered]
    ground_blood::onSoldierGone(this);           // [CHOSEN, not recovered] see resetInstance
#endif
    if (m_ragDoll)
    {
        delete m_ragDoll;                                   // ~RagDoll + operator delete
        m_ragDoll = 0;
    }

    if (m_animSkeleton)                                              // +0x254
    {
        delete static_cast<anim::Skeleton*>(m_animSkeleton);
        m_animSkeleton = 0;
    }
    if (m_animationSystem1P)                                         // +0x258
    {
        delete m_animationSystem1P;
        m_animationSystem1P = 0;
    }
    if (m_collisionSkeleton)                                         // +0x25C
    {
        delete m_collisionSkeleton;
        m_collisionSkeleton = 0;
    }
    if (m_animationSystem3P)                                         // +0x260
    {
        delete m_animationSystem3P;
        m_animationSystem3P = 0;
    }
}

// Applies animation for the visual frame, updating ragdoll bones on clients and in bot games.
// The incoming distance argument is unused.
void Soldier::handleVisualUpdate(float deltaTime, float)
{
    if (m_ragDoll)                                                        // +0x220
    {
        // aiConnectionIsUp() is exactly the shipped first arm: the null test AND slot +0x1C.
        if (aiConnectionIsUp() || (gameLogic && !gameLogic->isServer()))  // +0x13C
            m_ragDoll->applyOnSkeleton();
    }

    applyAnimationsOnSkeleton(deltaTime, true);                           // tail call, 0x81B5D60
#if !DEDICATED
    updateShadowProxy(deltaTime);                            // [CHOSEN, not recovered]
#endif
}

// Updates ragdoll presentation, animation, device deployment and movement cooldowns.
// Cooldowns may finish negative; device deployment completes on the following frame.
void Soldier::handleFrameUpdate(float deltaTime)
{
    typedef object_detail::LayoutAccess L;

    if (m_ragDoll)
    {
        Mat4 transformation = Mat4::getIdentity();
        transformation.m[12] = m_ragDoll->m_position.x;
        transformation.m[13] = m_ragDoll->m_position.y;
        transformation.m[14] = m_ragDoll->m_position.z;
        setAbsoluteTransformation(transformation);

        // The binary writes null directly; it does not delete the interpolation matrix here.
        L::interpolationTransformation(this) = 0;
        if (m_ragDoll->m_awake)
            updateGeometry();

        // The layout is skeleton / animation system / skeleton / animation system. Character mode
        // selects the skeleton at a two-pointer stride, with no range or null check in retail.
        anim::Skeleton* const skeleton =
            static_cast<anim::Skeleton*>(*reinterpret_cast<void**>(
                reinterpret_cast<unsigned char*>(&m_animSkeleton)
                + 2 * sizeof(void*) * m_characterMode));
        const Vec3 local = {
            skeleton->m_transforms[47].m[12],
            skeleton->m_transforms[47].m[13],
            skeleton->m_transforms[47].m[14]
        };
        const Mat4& absolute = getAbsoluteTransformation();
#if DEDICATED && !defined(_MSC_VER)
        // ELF 081AA9C3..081AAAEA multiplies by the identity scratch frame, with only
        // translation copied from the queried absolute transform. Zero products remain observable.
        Mat4 frame=Mat4::getIdentity();
        frame.m[12]=absolute.m[12]; frame.m[13]=absolute.m[13]; frame.m[14]=absolute.m[14];
        const auto world=soldier_contact_arithmetic::transformed(frame.m,local);
#else
        Vec3 world;
        world.x = local.z * absolute.m[8]  + local.y * absolute.m[4]
                + local.x * absolute.m[0]  + absolute.m[12];
        world.y = local.z * absolute.m[9]  + local.y * absolute.m[5]
                + local.x * absolute.m[1]  + absolute.m[13];
        world.z = local.z * absolute.m[10] + local.y * absolute.m[6]
                + local.x * absolute.m[2]  + absolute.m[14];
#endif

        if (m_ragDoll->m_awake)
        {
#if DEDICATED && !defined(_MSC_VER)
            const auto factor=bf2x87::mul(bf2x87::wide(deltaTime),bf2x87::wide(*g_soldierManDownSpeedVar));
            m_float318=soldier_animation_arithmetic::blend(world.x,m_float318,factor);
            m_float31C[0]=soldier_animation_arithmetic::blend(world.y,m_float31C[0],factor);
            m_float31C[1]=soldier_animation_arithmetic::blend(world.z,m_float31C[1],factor);
#else
            const float factor = deltaTime * *g_soldierManDownSpeedVar;
            m_float318     = (world.x - m_float318)     * factor + m_float318;
            m_float31C[0] = (world.y - m_float31C[0]) * factor + m_float31C[0];
            m_float31C[1] = (world.z - m_float31C[1]) * factor + m_float31C[1];
#endif
        }

#if DEDICATED && !defined(_MSC_VER)
        const auto rotationFactor=bf2x87::mul(bf2x87::wide(deltaTime),bf2x87::wide(*g_soldierManDownRotSpeedVar));
        m_float324=soldier_animation_arithmetic::blend(bf2x87::wide(m_float330),m_float324,rotationFactor);
        m_float328[0]=soldier_animation_arithmetic::blend(bf2x87::wide(m_float334[0]),m_float328[0],rotationFactor);
        m_float328[1]=soldier_animation_arithmetic::blend(bf2x87::wide(m_float334[1]),m_float328[1],rotationFactor);
#else
        const float rotationFactor = deltaTime * *g_soldierManDownRotSpeedVar;
        m_float324     = (m_float330     - m_float324)     * rotationFactor + m_float324;
        m_float328[0] = (m_float334[0] - m_float328[0]) * rotationFactor + m_float328[0];
        m_float328[1] = (m_float334[1] - m_float328[1]) * rotationFactor + m_float328[1];
#endif

        if (m_ragDoll->m_settled && m_dword224 == 0)
            m_dword224 = WorldPref::getTickCount();
    }

    updateAnimationSystems(deltaTime);

    if (m_deployAnimationActive)
    {
        if (m_deployAnimationTimer > 0.0f)
        {
            m_deployAnimationTimer -= deltaTime;
        }
        else
        {
            const bool gasMaskOn = getOccupingPlayer()->getIsGasMaskOn();
            getOccupingPlayer()->setGasMaskHudItem(gasMaskOn);
            const bool nightVisionOn = getOccupingPlayer()->getNightVision();
            getOccupingPlayer()->setVisualNightVision(nightVisionOn);
            m_deployAnimationActive = false;
            m_byte384 = false;

            IPlayerControlObject* pco = 0;
            for (IObject* node = this; node; node = node->getParent())
            {
                pco = static_cast<IPlayerControlObject*>(
                    node->queryInterface(IID_IPlayerControlObject));
                if (pco)
                    break;
            }
            if (pco)
            {
                IObject* const weapon = pco->getActiveWeapon(0);
                if (weapon)
                {
                    const IObjectTemplate* const weaponTemplate = L::objectTemplate(weapon);
                    if (weaponTemplate
                        && weaponTemplate->getClassID() == CID_GenericFireArmTemplate)
                    {
                        static_cast<GenericFireArm*>(weapon)->m_pendingActiveWeapon =
                            getPreviousWeapon();
                    }
                }
            }
        }
    }

    if (m_fireDelayAfterJump > 0.0f)
        m_fireDelayAfterJump -= deltaTime;
    if (m_poseTimers[0] > 0.0f)
        m_poseTimers[0] -= deltaTime;
    if (m_poseTimers[1] > 0.0f)
        m_poseTimers[1] -= deltaTime;
    if (m_poseTimers[2] > 0.0f)
        m_poseTimers[2] -= deltaTime;
    if (m_poseTimers[3] > 0.0f)
        m_poseTimers[3] -= deltaTime;
    if (m_poseTimers[4] > 0.0f)
        m_poseTimers[4] -= deltaTime;
    if (m_float3B4 > 0.0f)
        m_float3B4 -= deltaTime;
    if (m_diveFireBlock > 0.0f)
        m_diveFireBlock -= deltaTime;       // [CHOSEN, not recovered] dive fire block
}

// [TEMP] Porthole log: did the occupant have something to shoot at? Every kSampleMs, looks for
// living enemy soldiers on foot with a clear line from the aim pivot to their body (the own vehicle
// does not block) and sorts them into inside and outside the port's aim range. Geometry only: it
// says nothing about what a bot's AI has sensed. Enemy vehicles are not counted.
// [RETIRE-WHEN: porthole-seats-tested]
namespace {

void tempPortholeSampleTargets(Soldier& soldier, IPlayer& player)
{
    if (!tempporthole::enabled())
        return;
    tempporthole::Stay* const stay = tempporthole::stay(true, player.getId());
    const IPlayerControlObject* const seat = getPortholeSeatOf(&soldier);
    if (!stay || !seat)
        return;
    const long long now = tempporthole::nowMs();
    if (stay->sampled && now - stay->sampled < tempporthole::kSampleMs)
        return;
    const long long elapsed = stay->sampled ? std::min(now - stay->sampled, 2000ll) : 0;
    stay->sampled = now;

    Vec3 low, high;
    if (!getPortholeLookLimits(seat, low, high))
        return;
    IObject* const root = getRootParent(&soldier);
    const Mat4& frame = soldier.getAbsoluteTransformation();
    const DefaultPortholeCompTemplate* const held =
        getPortholeComp(soldier.getWeaponFromIndex(soldier.getActiveItemIndex()));
    const Vec3& eye = soldier.getPoseCameraPosition(1);
    const float ahead = eye.z + (held ? held->getPivotDistance() : 0.0f);
    Vec3 from;
    from.x = frame.m[12] + eye.x * frame.m[0] + eye.y * frame.m[4] + ahead * frame.m[8];
    from.y = frame.m[13] + eye.x * frame.m[1] + eye.y * frame.m[5] + ahead * frame.m[9];
    from.z = frame.m[14] + eye.x * frame.m[2] + eye.y * frame.m[6] + ahead * frame.m[10];

    const Vec3& at = root->getAbsolutePosition();
    float moved = 0.0f;
    if (elapsed > 0)
    {
        const float x = at.x - stay->lastX, y = at.y - stay->lastY, z = at.z - stay->lastZ;
        moved = std::sqrt(x * x + y * y + z * z) * 1000.0f / static_cast<float>(elapsed);
    }
    stay->lastX = at.x;
    stay->lastY = at.y;
    stay->lastZ = at.z;

    bool outside = false;
    float nearest = 0.0f;                        // nearest visible enemy inside the arc
    const std::list<IPlayer*>& players = playerManager->getPlayers();
    for (std::list<IPlayer*>::const_iterator it = players.begin(); it != players.end(); ++it)
    {
        IPlayer* const other = *it;
        if (!other || other->getTeam() == player.getTeam() || !other->getIsAlive()
            || other->getIsManDown())
            continue;
        IObject* const body = other->getDefaultVehicle();
        if (!body || body->getParent())
            continue;
        Vec3 to = body->getAbsolutePosition();
        const float dx = to.x - from.x, dy = to.y - from.y, dz = to.z - from.z;
        const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (distance > tempporthole::kMaxTarget)
            continue;
        const float right = dx * frame.m[0] + dy * frame.m[1] + dz * frame.m[2];
        const float up = dx * frame.m[4] + dy * frame.m[5] + dz * frame.m[6];
        const float forward = dx * frame.m[8] + dy * frame.m[9] + dz * frame.m[10];
        const float toDegrees = 57.29578f;
        const bool inArc = forward > 0.0f
            && std::fabs(std::atan2(right, forward)) * toDegrees <= high.x
            && std::fabs(std::atan2(up, std::sqrt(right * right + forward * forward))) * toDegrees
                   <= high.y;
        if (inArc ? (nearest > 0.0f && distance >= nearest) : outside)
            continue;                            // cannot change the result: skip the ray
        IObject* hit = 0;
        bool blocked = checkIfRayHitAnyObjectOrGround(from, to, root, hit, true, false, true, 0);
        if (blocked)
        {
            to.y += 0.6f;                        // second try, higher on the body
            blocked = checkIfRayHitAnyObjectOrGround(from, to, root, hit, true, false, true, 0);
        }
        if (blocked)
            continue;
        if (inArc)
            nearest = distance;
        else
            outside = true;
    }

    stay->targetState = nearest > 0.0f ? 1 : outside ? 2 : 0;
    if (stay->targetState == 1)
    {
        stay->inArcMs += elapsed;
        if (nearest <= tempporthole::kNearTarget)
            stay->inArcNearMs += elapsed;
        if (moved > tempporthole::kMovingSpeed)
            stay->inArcMovingMs += elapsed;
        if (stay->nearestInArc == 0.0f || nearest < stay->nearestInArc)
            stay->nearestInArc = nearest;
    }
    else if (stay->targetState == 2)
        stay->outArcMs += elapsed;
    else
        stay->noEnemyMs += elapsed;
}

} // anonymous namespace

// Updates soldier input, sprint, pose, kit, camera and sound for a simulation tick.
// Flag 4 suppresses simulation side effects while retaining positional updates.
void Soldier::handleUpdate(float deltaTime, unsigned int flags)
{
    // 1. the fire-button debounce pair
    if ((flags & 4u) == 0)
    {
        for (int i = 0; i <= 1; ++i)
            m_fireButtonState[i].handleUpdate();
    }

    // 2. the sprint model
    bool sprintBlocked = false;
    if (isWalking() || getParent() || m_pose == 2 || m_pose == 1
        || (getOccupingPlayer() && getOccupingPlayer()->getBlurValue() > 0.0f))     // IPlayer +0x2B8
        sprintBlocked = true;

    float sprintFactor;
    if (getOccupingPlayer())
    {
        if (getOccupingPlayer()->getDefaultVehicle() == getOccupingPlayer()->getVehicle())
        {
            sprintFactor = m_poseTimers[4];                                          // +0x3B0
        }
        else
        {
            sprintFactor = 0.0f;
            if (m_poseTimers[4] <= 0.0f)
                sprintFactor = m_poseTimers[4];
            else
                m_poseTimers[4] = 0.0f;
        }
    }
    else
    {
        sprintFactor = m_poseTimers[4];
    }
    m_sprintState.handleUpdate(sprintBlocked, sprintFactor, deltaTime);

    // 3. the one-shot die-animation latch
    // THE LOW byte only, as compiled - the field is a dword but only its first byte is touched.
    unsigned char* const dieLatch = reinterpret_cast<unsigned char*>(&m_isManDown);
    if (*dieLatch && (flags & 4u) == 0)
    {
        *dieLatch = 0;
        triggerDieAnimation();
    }

    // 4. the explosion force
    if (m_explosionForceTime > 0.0f && (flags & 4u) == 0)
    {
#if DEDICATED && !defined(_MSC_VER)
        const auto remaining=bf2x87::sub(bf2x87::wide(m_explosionForceTime),bf2x87::wide(deltaTime));
        m_explosionForceTime=bf2x87::store(remaining);
        if (bf2x87::greaterEqual(bf2x87::wide(0),remaining))
#else
        m_explosionForceTime -= deltaTime;
        if (m_explosionForceTime <= 0.0f)
#endif
        {
            m_explosionForce.x = 0.0f;
            m_explosionForce.y = 0.0f;
            m_explosionForce.z = 0.0f;
            m_explosionForceTime = 0.0f;
        }
    }
    if (m_ragDoll)
    {
#if DEDICATED && !defined(_MSC_VER)
        using namespace bf2x87;
        const Real square=add(add(mul(wide(m_explosionForce.x),wide(m_explosionForce.x)),
            mul(wide(m_explosionForce.y),wide(m_explosionForce.y))),mul(wide(m_explosionForce.z),wide(m_explosionForce.z)));
        if (greater(square,wide(0)))
#else
        if (m_explosionForce.x * m_explosionForce.x + m_explosionForce.y * m_explosionForce.y
            + m_explosionForce.z * m_explosionForce.z > 0.0f)
#endif
        {
            m_ragDoll->addForce(-2, m_explosionForce);      // ghost - see the hooks
            m_explosionForce.x = 0.0f;
            m_explosionForce.y = 0.0f;
            m_explosionForce.z = 0.0f;
        }
    }

#if !DEDICATED
    // [CHOSEN, not recovered] openbf2.effects.groundblood: a blood pool under a resting body.
    if ((flags & 4u) == 0)
        ground_blood::onSoldierUpdate(
            this, m_ragDoll && (getFlags() & 1u) == 0 ? &m_ragDoll->m_position : 0);
#endif

    const bool parented = getParent() != 0;
    const bool isLocalPlayersSoldier =
        (playerManager->getLocalHumanPlayer() == getOccupingPlayer());

    // 5. an unparented soldier is levelled, sky-dive-tested and crush-tested
    if (!parented)
    {
        // RE-level about world UP: row 1 is forced to (0,1,0) and the frame rebuilt around it, so
        // a soldier keeps his facing but never tilts. makeOrthonormalBasis writes all three rows.
        Mat4 levelled = getAbsoluteTransformation();
        Vec3* const rows = reinterpret_cast<Vec3*>(&levelled.m[0]);   // rows 0,1,2 at m[0], m[4], m[8]
        Vec3& right   = *reinterpret_cast<Vec3*>(&levelled.m[0]);
        Vec3& up      = *reinterpret_cast<Vec3*>(&levelled.m[4]);
        Vec3& forward = *reinterpret_cast<Vec3*>(&levelled.m[8]);
        (void)rows;
        up.x = 0.0f;
        up.y = 1.0f;
        up.z = 0.0f;
        right.makeOrthonormalBasis(up, forward);
        setAbsoluteTransformation(levelled);

        const float verticalSpeed = soldierPhysicsNode(this)->getPositionalSpeed().y;
        setIsSkyDiving(verticalSpeed < *g_skydiveAtSpeedVar);

        if (m_pose == 2 && !soldierCanGoProne())
        {
            if (static_cast<unsigned int>(m_requestedPose) <= 1u)
            {
                // crushed: prone somewhere prone is illegal pays drown damage every tick until he
                // moves or dies. only while both pose timers are spent.
                if (gameLogic && m_poseTimers[0] <= 0.0f && m_poseTimers[3] <= 0.0f)
                {
#if DEDICATED && !defined(_MSC_VER)
                    const float damage=bf2x87::store(bf2x87::mul(bf2x87::div(bf2x87::wide(100),
                        bf2x87::wide(*g_soldierDrownDamageVar)),bf2x87::wide(deltaTime)));
#else
                    // BF2.exe 005ABB88..005ABBAE; dedicated PE 00552E58..00552E7E.
                    const float damage = (deltaTime / *g_soldierDrownDamageVar) * 100.0f;
#endif
                    Vec3 at = getAbsolutePosition();
                    Vec3 zero;
                    zero.x = 0.0f; zero.y = 1.0f; zero.z = 0.0f;
                    gameLogic->giveDamage(this, damage, 0, 0, 0, -1, 0, 0, at, zero, 78,
                                          false, true, false);
                }
            }
            else
            {
                m_requestedPose = 0;
            }
        }
    }

    // 6. the gas-mask / character-mode ladder
    bool poseHeld = false;
    bool holdingDevice = false;
    {
        IPlayerControlObject* pco = 0;
        for (IObject* node = this; node; node = node->getParent())
        {
            pco = static_cast<IPlayerControlObject*>(
                node->queryInterface(IID_IPlayerControlObject));
            if (pco)
                break;
        }
        if (pco)
        {
            if (IObject* const active = pco->getActiveWeapon(0))               // ipco +0x70
            {
                if (const IObjectTemplate* const t = active->getTemplate())
                {
                    if (t->getClassID() == CID_GenericFireArmTemplate
                        && static_cast<const GenericFireArmTemplate*>(t)->m_isGasMask)
                        holdingDevice = true;
                }
            }
        }
    }

    if (isLocalPlayersSoldier && getOccupingPlayer()
        && (holdingDevice || !hasHandWeaponActive() || m_weaponStowed))
    {
        getOccupingPlayer()->getCamera();                                       // result discarded
        if (getOccupingPlayer()->hasFirstPersonView())
        {
            poseHeld = true;
            updateFlags(0, 2);
        }
    }

    // [CHOSEN, not recovered] SW_OWN_POSE: the man-down branch below forces prone.
    if (getOccupingPlayer() && getOccupingPlayer() == playerManager->getLocalHumanPlayer())
        rememberOwnPose(objectArmorComp(this)->getStatus() == 1 && getOccupingPlayer()->getIsManDown());

    if (!getOccupingPlayer()
        || getOccupingPlayer() != playerManager->getLocalHumanPlayer())
    {
        if (getOccupingPlayer() && m_characterMode != 1)
            std::abort();                                                       // as shipped
    }
    else
    {
        // ELF 081AB679..081AB6A5 queries the view before the armor status.
        const bool firstPerson=getOccupingPlayer()->hasFirstPersonView();
        if (objectArmorComp(this)->getStatus()!=1) {
            setCharacterMode(firstPerson ? 0 : 1);
        } else if (!getOccupingPlayer()->getIsManDown()) {
            setCharacterMode(1);
        } else {
        if (m_characterMode)
        {
            if (ICameraObject* const camera = getOccupingPlayer()->getCamera())
                cameraObjectSetViewMode(camera, static_cast<CameraViewMode>(1), 0, false);
            setCharacterMode(0);
            m_requestedPose = 2;
            executePoseChange();
        }
        updateFlags(0, 2);
        poseHeld = true;
        m_pose = 2;
        m_requestedPose = 2;
        updateSoldierSpawnPoint(static_cast<SoldierPose>(2));
        }
    }

    // 7. the kit
    if (m_kit)
    {
        if (m_characterMode == 1)
            m_kit->updateFlags(0, 1);
        else
            m_kit->updateFlags(1, 0);

        if ((flags & 4u) == 0)
        {
            if (m_currentAbility >= 0.0f)
            {
#if DEDICATED && !defined(_MSC_VER)
                const auto ability=bf2x87::add(bf2x87::wide(m_kit->getAbilityUpdate()),bf2x87::wide(m_currentAbility));
                m_currentAbility=bf2x87::store(bf2x87::greater(ability,bf2x87::wide(1)) ? bf2x87::wide(1) : ability);
#else
                float ability = m_kit->getAbilityUpdate() + m_currentAbility;
                if (ability > 1.0f)
                    ability = 1.0f;
                m_currentAbility = ability;
#endif
            }
            if (m_helmetTime > 0.0f)
            {
#if DEDICATED && !defined(_MSC_VER)
                const auto remaining=bf2x87::sub(bf2x87::wide(m_helmetTime),bf2x87::wide(deltaTime));
                m_helmetTime=bf2x87::store(remaining);
                if (bf2x87::greaterEqual(bf2x87::wide(0),remaining))
#else
                m_helmetTime -= deltaTime;
                if (m_helmetTime <= 0.0f)
#endif
                    dropHelmetFx();
            }
#if !DEDICATED
            if (m_dword2D4 != -1 && temphelmet::on())                // [TEMP] [RETIRE-WHEN: helmet-drop-verified]
                pollHelmetLog(object_detail::LayoutAccess::objectId(this), m_dword2D4);
#endif
            if (m_timeToEnableWeapon > 0.0f)
            {
#if DEDICATED && !defined(_MSC_VER)
                const auto remaining=bf2x87::sub(bf2x87::wide(m_timeToEnableWeapon),bf2x87::wide(deltaTime));
                m_timeToEnableWeapon=bf2x87::store(remaining);
                if (bf2x87::greaterEqual(bf2x87::wide(0),remaining))
#else
                m_timeToEnableWeapon -= deltaTime;
                if (m_timeToEnableWeapon <= 0.0f)
#endif
                {
                    m_timeToEnableWeapon = 0.0f;
                    if (m_activeItemIndex != -1)
                    {
                        IObject* const item = getItem(m_activeItemIndex);
                        IItemObject* face = 0;
                        if (item)
                            face = static_cast<IItemObject*>(
                                item->queryInterface(IID_IItemObject));
                        face->enableItem();                    // +0x28 unchecked, as shipped
                    }
                }
            }
        }

        if (gameLogic->isServer() && getOccupingPlayer()
            && getOccupingPlayer()->getIsManDown() && hasRagdollLanded())
        {
            gameLogic->handleDrop(m_kit, getOccupingPlayer(), this, true);
        }
    }

    // [TEMP] Porthole log: the periodic stay report. [RETIRE-WHEN: porthole-seats-tested]
    if ((flags & 4u) == 0 && getOccupingPlayer() && getPortholeSeatOf(this))
    {
        if (gameLogic->isServer())
            tempPortholeSampleTargets(*this, *getOccupingPlayer());
        tempporthole::stayTick(gameLogic->isServer(), getOccupingPlayer()->getId());
    }

#if !DEDICATED
    // [CHOSEN, not recovered] A porthole occupant is inside the hull: draw it only for the local
    // player's own first-person view.
    IPlayer* const viewer = playerManager->getLocalHumanPlayer();
    const IPlayerControlObject* const portholeSeat = viewer ? getPortholeSeatOf(this) : 0;
    const bool ownPortholeView = isLocalPlayersSoldier && viewer && viewer->hasFirstPersonView();
    if (portholeSeat && !ownPortholeView)
    {
        updateFlags(0, 2);
        poseHeld = true;
    }
    // The view key acts on the soldier's camera, which does not switch the vehicle's geometry.
    if (isLocalPlayersSoldier && viewer)
        updatePortholeGeometry(portholeSeat, ownPortholeView && !viewer->getFreeCameraEnabled());
#endif

    if (!poseHeld)
        updateFlags(2, 0);

    // 8. the base update, the camera, and the sound
    if ((getFlags() & 1u) != 0)
        return;                                                     // disabled - nothing below runs

    SimpleObject::handleUpdate(deltaTime, flags);

    if (m_isOccupied)
    {
        ICameraObject* const camera = getSoldierCamera();
        if (IObject* const cameraObject =
                static_cast<IObject*>(camera->queryInterface(IID_IObject)))   // camera unchecked
            cameraObject->handleUpdate(deltaTime, flags);                     // slot 44
    }

    if (m_ragDoll)
    {
        if ((flags & 4u) == 0)
        {
            float volume = 0.0f;
            if (const anim::RagDoll::ParticleCollision* const collision = m_ragDoll->getParticleCollision())
            {
                volume = collision->m_strength < 0.0f ? 0.0f
                       : (collision->m_strength > 1.0f ? 1.0f : collision->m_strength);
                m_soldierSound->dieHit(collision->m_material, volume);
            }
            m_soldierSound->update(deltaTime, 0);
        }
        return;
    }

    if (!parented)
    {
        // Re-level after SimpleObject::handleUpdate may have changed the transform.
        Mat4 levelled = getAbsoluteTransformation();
        Vec3& right   = *reinterpret_cast<Vec3*>(&levelled.m[0]);
        Vec3& up      = *reinterpret_cast<Vec3*>(&levelled.m[4]);
        Vec3& forward = *reinterpret_cast<Vec3*>(&levelled.m[8]);
        up.x = 0.0f;
        up.y = 1.0f;
        up.z = 0.0f;
        right.makeOrthonormalBasis(up, forward);
        setAbsoluteTransformation(levelled);
    }

    if ((flags & 4u) == 0)
    {
        int material = -1;
        m_soldierSound->update(deltaTime, &material);
#if !DEDICATED || !defined(_MSC_VER)
        if (!getLadderId() && !getGrapplingHookId())
            // Client PE 005AC08C..005AC094; ELF 081ABB90. Dedicated PE omits the call.
            triggerFootStepEffect(5500, material);
#else
        // Dedicated PE 00553336..0055334F retains just the two queries.
        if (!getLadderId())
            (void)getGrapplingHookId();
#endif
    }

    if (SoldierResponsePhysics* const response = soldierResponsePhysics(this))
        response->reset();

    if (!m_grapplingHookId && m_readyToClimbTime > 0.0f)
        m_readyToClimbTime -= deltaTime;

    if (gameLogic->isServer())
        m_ammoStatus = calcAmmoStatus();
}

// Handles soldier contact and forwards ordinary collisions to Bundle.
// Returns false for ragdolls and consumed barbed-wire hits; null object denotes terrain.
// Barbed wire slows movement and applies server damage.
bool Soldier::handleCollision(IObject* object, const Vec3& speed, const Vec3& normal,
                              const Vec3& relative, int ownMaterial, int otherMaterial,
                              CollisionFaceInfo* faceInfo1, CollisionFaceInfo* faceInfo2)
{
    m_byte398 = false;
    if (m_ragDoll)
        return false;

    bool result = true;
    if (object)
    {
        Material* const material =
            static_cast<MaterialManager*>(materialManager)
                ->getMaterialPtr(static_cast<unsigned int>(otherMaterial));       // +0x24
        if (material && material->getIsBarbwire())                                // slot 27 +0x6C
        {
            m_thirdSpeedOnce = true;
            object->handleMessage(static_cast<TemplateMessage>(0), 0, false);     // slot 65
            if (game->queryInterface(IID_IGameServer))
            {
                Vec3 up;
                up.x = 0.0f;
                up.y = 1.0f;
                up.z = 0.0f;
                Vec3 at = getAbsolutePosition();                                  // slot 27
                // [CHOSEN, not recovered] 0.5 per 30 Hz tick, not per tick (TickWindowSettings.h).
                gameLogic->giveDamage(this, 0.5f * tick_window_settings::amountFactor(), 0, 0, 0, -1, 0, 0, at, up, -1,
                                      false, true, false);                        // IGameLogic +0xE4
            }
            result = false;
        }

        IObject* const root = getRootParent(object);
        if (object->getTemplate()->getClassID() == CID_PlayerControlObjectTemplate
            || (object->getTemplate()->getClassID() == CID_SoldierTemplate && object != this)
            || root->getTemplate()->getClassID() == CID_PlayerControlObjectTemplate
            || (root->getTemplate()->getClassID() == CID_SoldierTemplate && object != this))
            m_byte398 = true;
    }

    m_lastContactMaterial = otherMaterial;
    Bundle::handleCollision(object, speed, normal, relative, ownMaterial, otherMaterial,
                            faceInfo1, faceInfo2);
    return result;
}

// Returns the 0..15 ammunition gauge from refillable primary weapons' magazine counts.
// Empty loaded magazines reduce the count; gas-mask and night-vision items are excluded.
int Soldier::calcAmmoStatus()
{
    float current = 0.0f;
    float maximum = 0.0f;

#if DEDICATED && !defined(_MSC_VER)
    // ELF 081AF7D1 calls the no-argument flat-vector accessor (+0x1C4).
    std::vector<IObject*>& primary=*static_cast<std::vector<IObject*>*>(getWeapons());
#else
    std::vector<IObject*>& primary = m_weapons[0];                  // getWeapons(0), +0x1D0
#endif
    for (std::vector<IObject*>::iterator it = primary.begin(); it != primary.end(); ++it)
    {
        IWeaponObject* const weaponObject = static_cast<IWeaponObject*>(
            (*it)->queryInterface(IID_IWeaponObject));
        if (!weaponObject)
            continue;
        if (!weaponObjectCanBeRefilled(weaponObject))               // +0x74
            continue;
        if (weaponObjectGetMagSize(weaponObject) <= 0)              // +0xA8
            continue;

        const GenericFireArmTemplate* const weaponTemplate =
            static_cast<const GenericFireArmTemplate*>((*it)->getTemplate());
        if (weaponTemplate->m_isNightVision || weaponTemplate->m_isGasMask)   // NVG tested first
            continue;

        const float mags    = static_cast<float>(weaponObjectGetCurrentNrOfMags(weaponObject));  // +0xA0
        const float maxMags = static_cast<float>(weaponObjectGetMaxNrOfMags(weaponObject));      // +0x98
        if (!(mags > 0.5f) || !(maxMags > 0.5f))
            continue;

        current += mags;
        maximum += maxMags;
        if (!weaponObjectGetAmmoInMag(weaponObject, 0))             // +0x94 the loaded mag is empty
            current -= 1.0f;
    }

#if DEDICATED && !defined(_MSC_VER)
    return soldier_arithmetic::ammoGauge(current,maximum);
#else
    if (maximum < 1.0f)
        return 0;

    float bar = current / maximum * 15.0f;
    if (bar < 0.0f)
        bar = 0.0f;
    else if (bar > 15.0f)
        bar = 15.0f;
    return static_cast<int>(std::floor(bar));
#endif
}

bool Soldier::isDeadInParachute() const
{
    IArmorGLComp* const armor = static_cast<IArmorGLComp*>(getArmorComponent());
    if (!armor || !armor->isDestroyed())
        return false;
    for (const IObject* parent = getParent(); parent; parent = parent->getParent())
        if (parent->getTemplate()->getClassID() == CID_ParachuteTemplate)
            return true;
    return false;
}

bool Soldier::isHungInHarness() const
{
    return m_ragDoll && m_ragDoll->hasPins();
}

// Returns true without a ragdoll; otherwise requires settlement and the configured tick delay.
bool Soldier::hasRagdollLanded() const
{
    if (!m_ragDoll)
        return true;
    if (!m_ragDoll->m_settled)                              // RagDoll +0x5F
        return false;
    const SoldierTemplate* const objectTemplate =
        static_cast<const SoldierTemplate*>(getTemplate());
#if DEDICATED && !defined(_MSC_VER)
    using namespace bf2x87;
    // ELF 081B73EF..081B7439: saved unsigned tick narrows; current unsigned tick stays exact.
    const float landedTick=soldier_arithmetic::landedThreshold(static_cast<unsigned int>(m_dword224),objectTemplate->m_ragdollLandedDelay);
    return greater(wide(static_cast<unsigned int>(WorldPref::getTickCount())),wide(landedTick));
#else
    const float landedTick = tickrate::ticksPerSecondF() * objectTemplate->m_ragdollLandedDelay   // template +632
                           + static_cast<float>(m_dword224);
    return static_cast<float>(WorldPref::getTickCount()) > landedTick;
#endif
}

// Creates and initializes an item from templateName. The index argument is unused.
// Returns -1 on failure, 0 for a kit, or the created item's index.
int Soldier::addItem(const std::string& templateName, int /*index*/)
{
    IObjectTemplate* const objectTemplate = objectTemplateManager->getTemplate(templateName);
    if (!objectTemplate)
        return -1;
    IObject* const item = objectTemplate->createObject();
    if (!item)
        return -1;
    item->init();
    item->updateFlags(0, 0x100u);
    world::updateFlagsRecursive(item, 0, 0x100u);
    if (item->getTemplate()->getClassID() == CID_KitTemplate)
    {
        pickupKit(0, item);
        return 0;
    }
    IItemObject* const itemObject = static_cast<IItemObject*>(item->queryInterface(IID_IItemObject));
    itemObject->handlePickup(getOccupingPlayer(), this);
    return itemObject->getItemIndex();
}

bool Soldier::addItem(IObject* item, int index)
{
    if (!item)
        return false;

    IItemObject* const itemFace =
        static_cast<IItemObject*>(item->queryInterface(IID_IItemObject));
    if (!itemFace)
    {
        Debug(DEBUGTYPE_6, "Game/Objects/Game/Soldier.cpp", 2453)
            << "TBM: addItem(), not an item: " << item->getTemplate()->getName();
        return false;
    }

    int itemIndex = index;
    if (index == -1)
        itemIndex = itemFace->getItemIndex();                       // IItemObject +0x30

    if (itemIndex <= 0 || itemIndex >= static_cast<int>(m_itemObjects.size()))
    {
        Debug(DEBUGTYPE_6, "Game/Objects/Game/Soldier.cpp", 2462)
            << "illegal item index, item->getItemIndex() = " << itemIndex;
        return false;
    }
    if (m_itemObjects[itemIndex])
    {
        Debug(DEBUGTYPE_6, "Game/Objects/Game/Soldier.cpp", 2469)
            << "TBM: force remove item! check that the Kits are correct!!";
        return false;
    }

    m_itemObjects[itemIndex] = item;
    // A soldier whose own physics is off hands that state to everything it picks up, so an item
    // taken by a soldier in a vehicle does not start simulating in the world.
    if (isPhysicsDisabled(this))
        disablePhysics(item, true);
    if (item->queryInterface(IID_IWeaponObject))
        addWeapon(item);                                            // +0x1C0
    item->updateFlags(0, 256);
    ::dice::hfe::world::updateFlagsRecursive(item, 0, 0x100u);      // qualified - see Kit.cpp
    return true;
}

// Draws the item in a positive slot, returning whether it accepted activation.
// A refusal leaves the previous item active; ragdolls always refuse.
bool Soldier::enableItem(char index)
{
    if (m_ragDoll)                                                  // +0x220
        return false;
    if (index == -1)
        return true;

    // [CHOSEN, not recovered] A porthole occupant may hold only weapons with DefaultPortholeComp.
    if (getPortholeSeatOf(this) && !isPortholeWeapon(getWeaponFromIndex(index)))
    {
        tempporthole::line("%s refused item %d p%d",             // [TEMP] porthole log
                           gameLogic->isServer() ? "server" : "client", static_cast<int>(index),
                           getOccupingPlayer() ? getOccupingPlayer()->getId() : -1);
        return false;
    }

    const int previousActive = m_activeItemIndex;
    if (index == m_activeItemIndex)
        return true;

    if (index <= 0 || index >= static_cast<int>(m_itemObjects.size()))
    {
        Debug(DEBUGTYPE_6, "Game/Objects/Game/Soldier.cpp", 2615)
            << "enableItem(), wrong index:" << static_cast<int>(index);
    }
    else if (IObject* const item = m_itemObjects[index])
    {
        IItemObject* const itemFace =
            static_cast<IItemObject*>(item->queryInterface(IID_IItemObject));
        if (!itemFace->enableItem())                                // +0x28 unchecked query
            return false;
        if (m_activeItemIndex != -1)
            disableItem(static_cast<char>(m_activeItemIndex));      // +0x294
        m_activeItemIndex = index;
    }

    // Whatever ended up active - only when it actually changed - is un-disabled and re-parented
    // onto the soldier if it is not already a child of something.
    if (m_activeItemIndex != -1 && previousActive != m_activeItemIndex)
    {
        IObject* const active = getItem(m_activeItemIndex);         // +0x25C
        if (!active)
            return true;
        if (!active->getParent())                                   // +0x28
        {
            active->updateFlags(0, 1);                              // +0x60 clear the disable bit
            addChild(active);
        }
    }
    return true;
}

// Stows and detaches the item in a positive slot.
// Negative indices do nothing; zero and out-of-range indices report an error.
void Soldier::disableItem(char index)
{
    if (index < 0)
        return;                                                      // silent, unlike index 0

    if (index > 0 && index < static_cast<int>(m_itemObjects.size()))
    {
        if (IObject* const item = m_itemObjects[index])
        {
            if (item->getParent())                                   // +0x28
                removeChild(m_itemObjects[index]);                   // re-read, as compiled
            static_cast<IItemObject*>(item->queryInterface(IID_IItemObject))
                ->disableItem();                                     // +0x2C unchecked, as shipped
        }
        return;
    }

    Debug(DEBUGTYPE_6, "Game/Objects/Game/Soldier.cpp", 2656)
        << "disableItem(), wrong index:" << static_cast<int>(index);
}

// Soldier::removeWeapon(IObject*) - 0x81AE060, 200 B. Remove the first flat-list occurrence,
// clear all three active slots unconditionally, then remove the first occurrence from each
// fire-button bucket. The broad active-slot clear is retail behavior, even when another weapon
// remains in that bucket.
void Soldier::removeWeapon(IObject* weapon)
{
    std::vector<IObject*>::iterator flat =
        std::find(m_weaponVec.begin(), m_weaponVec.end(), weapon);
    if (flat != m_weaponVec.end())
        m_weaponVec.erase(flat);

    for (int slot = 0; slot <= 2; ++slot)
    {
        m_activeWeapons[slot] = 0;
        std::vector<IObject*>::iterator found =
            std::find(m_weapons[slot].begin(), m_weapons[slot].end(), weapon);
        if (found != m_weapons[slot].end())
            m_weapons[slot].erase(found);
    }
}

// Returns the collision skeleton after evaluating a temporary third-person pose.
// Pose values 0..3 override the live pose during evaluation; other values preserve it.
// Restores the live pose, character mode and held item's animation selection before returning.
anim::Skeleton* Soldier::getCollisionSkeleton(int pose)
{
    const int savedPose = m_pose;
    m_byte27F[1] = true;
    if (static_cast<unsigned int>(pose) < 4u)
        m_pose = pose;

    const int savedCharacterMode = m_characterMode;
    if (savedCharacterMode != 1)
    {
        m_characterMode = 1;
        updateAnimationSystems(tickrate::tickSeconds());
    }

    anim::Skeleton* const skeleton = m_collisionSkeleton;
    if (gameLogic && gameLogic->isServer()
        && (m_dword26C != static_cast<int>(WorldPref::getTickCount())
            || m_dword270 != m_pose))
    {
        applyAnimationsOnSkeleton(tickrate::tickSeconds(), false);
    }

    m_characterMode = savedCharacterMode;
    m_pose = savedPose;

    IObject* const item = getItem(m_activeItemIndex);
    if (item && (item->getFlags() & 1u) == 0)
    {
        IAnimatedBundle* const animated = static_cast<IAnimatedBundle*>(
            item->queryInterface(IID_IAnimatedBundle));
        if (animated)
            animated->setActiveAnimationSystem(m_characterMode);
    }

    m_byte27F[1] = false;
    return skeleton;
}

// Soldier::getSkeletonRayTestPoint - ELF 0x81AF440, 316 B / PE 0x54E890. Both ports return a
// Vec3 by value. The nested enum selects one of three collision-skeleton bones (47, 11, 3); any
// out-of-range value deliberately falls back to bone 11. The bone's absolute skeleton translation
// is transformed through the soldier's absolute matrix. A missing collision skeleton falls back
// to the soldier's absolute position.
Vec3 Soldier::getSkeletonRayTestPoint(SkeletonRayTestPoint point)
{
    anim::Skeleton* const skeleton = getCollisionSkeleton(getPose());
    if (!skeleton)
        return getAbsolutePosition();

    int boneIndex = 11;
    if (point == SkeletonRayTestPointHead)
        boneIndex = 47;
    else if (point == SkeletonRayTestPointFeet)
        boneIndex = 3;

    const Mat4& bone = skeleton->m_transforms[boneIndex];
    const float x = bone.m[12];
    const float y = bone.m[13];
    const float z = bone.m[14];
    const Mat4& absolute = getAbsoluteTransformation();

#if DEDICATED && !defined(_MSC_VER)
    return soldier_arithmetic::skeletonPoint(absolute.m,Vec3{x,y,z});
#else
    Vec3 result;
    result.x = absolute.m[0] * x + absolute.m[4] * y + absolute.m[8]  * z + absolute.m[12];
    result.y = absolute.m[1] * x + absolute.m[5] * y + absolute.m[9]  * z + absolute.m[13];
    result.z = absolute.m[2] * x + absolute.m[6] * y + absolute.m[10] * z + absolute.m[14];
    return result;
#endif
}

// Registers a weapon and groups it by primary, alternate or flare input.
// During kit pickup, a matching primary weapon becomes the default fallback weapon.
void Soldier::addWeapon(IObject* weapon)
{
    m_weaponVec.push_back(weapon);                                   // +0x160 and it is NOT gated

    IWeaponObject* const weaponObject = weapon
        ? static_cast<IWeaponObject*>(weapon->queryInterface(IID_IWeaponObject)) : 0;
    if (!weaponObject)
        return;

    // The shipped code deliberately re-fetches this virtual for every comparison, and once more
    // for the fatal diagnostic. Both ELF 0x81AE130 and PE 0x552480 preserve all four calls.
    if (weaponObjectGetFireInput(weaponObject) == io::PIFire)         // +0x38 fetch #1
    {
        m_weapons[0].push_back(weapon);
        if (!m_kitBeingPickedUp)                                     // +0x1C4
            return;
        if (!getOccupingPlayer())
        {
            m_weapon2 = weapon;
            return;
        }
        IPlayer* const player = getOccupingPlayer();
        const int kit  = player->getKit();                           // +0x170
        const int team = getOccupingPlayer()->getTeam();             // +0xE8 re-fetched, as compiled
        IObjectTemplate* const kitTemplate = gameLogic->getKitTemplate(team, kit);   // +0x144
        IItemTemplate* const itemTemplate = static_cast<IItemTemplate*>(
            weapon->getTemplate()->queryInterface(IID_IItemTemplate));
        if (kitTemplate
            && itemTemplate->getItemIndex()                          // +0x14 unchecked, as shipped
                   == static_cast<const KitTemplate*>(kitTemplate)->m_defaultWeaponIndex)
            m_weapon2 = weapon;
        return;
    }
    if (weaponObjectGetFireInput(weaponObject) == io::PIAltFire)     // fetch #2
    {
        m_weapons[1].push_back(weapon);
        return;
    }
    if (weaponObjectGetFireInput(weaponObject) == io::PIFlareFire)   // fetch #3
    {
        m_weapons[2].push_back(weapon);
        return;
    }
    Debug(DEBUGTYPE_6, "Game/Objects/Game/Soldier.cpp", 3323)
        << "Unknown weapon fire button for weapon, button : "
        << weaponObjectGetFireInput(weaponObject);                    // fetch #4
}

// Selects a weapon in a firing slot after reconciling skydiving and item activation.
// Notifies scripts with (player, previous weapon, new weapon); device weapons start their deploy animation.
void Soldier::setActiveWeapon(IObject* weapon, int slot)
{
    if (!weapon)
        return;
    if (m_ragDoll)
        return;

    IItemObject* const weaponFace =
        static_cast<IItemObject*>(weapon->queryInterface(IID_IItemObject));
    if (!weaponFace)
        return;
    const int itemIndex = weaponFace->getItemIndex();               // +0x30

    if (itemIndex > 8 || !getActiveWeapon(0) || hasHandWeaponActive())
    {
        if (!m_byte315)
            setIsSkyDiving(false);
    }
    else if (!m_byte315)
    {
        return;
    }

    for (unsigned int i = 0; i < m_weapons[slot].size(); ++i)
    {
        if (m_weapons[slot][i] != weapon)
            continue;

        // Do not reduce this to m_isSelectable: live Fire/Ammo components add two more retail
        // gates. The direct call is the shipped GenericFireArm primary-vtable dispatch.
        if (!static_cast<GenericFireArm*>(weapon)->isSelectable() && gameLogic->isServer())
            return;

        const GenericFireArmTemplate* const weaponTemplate =
            static_cast<const GenericFireArmTemplate*>(weapon->getTemplate());

        if (!enableItem(static_cast<char>(itemIndex)))              // +0x290
            return;

        if (slot == 0 && !m_deployAnimationActive)
            m_weapon1 = m_activeWeapons[0];                         // the previous-weapon memory

        if (gameLogic->isServer() && getOccupingPlayer())
        {
            IPlayer* const player = getOccupingPlayer();
            // buildArgs<IPlayer*, IObject*, IObject*>: ELF call 0x81AE766 to 0x81B0F60,
            // BF2.exe 0x5A93CD to 0x5A62D0, dedicated PE 0x550DCD to 0x553990.
            python::PyRef args = python::buildArgs(player, m_activeWeapons[slot], weapon);
            python::pythonHost()->handleEvent(static_cast<ScriptEvent>(6), args.get());   // PlayerChangeWeapon
        }

        const bool deviceAllowed = !m_deployAnimationActive;        // read before the store
        m_activeWeapons[slot] = weapon;

        if (deviceAllowed)
        {
            if (weaponTemplate->m_isGasMask && !getOccupingPlayer()->getIsGasMaskOn())   // +0x2C0
            {
                m_deployAnimationActive = true;
                m_deployAnimationTimer = weaponTemplate->m_deployAnimationTime;
                const bool on = !getOccupingPlayer()->getIsGasMaskOn();   // re-queried, as compiled
                getOccupingPlayer()->setIsGasMaskOn(on, false);           // +0x2C4
                getOccupingPlayer()->setNightVision(false, false);        // +0x2DC the other one off
                m_byte384 = false;
            }
            if (weaponTemplate->m_isNightVision && !getOccupingPlayer()->getNightVision())  // +0x2E8
            {
                m_deployAnimationActive = true;
                m_deployAnimationTimer = weaponTemplate->m_deployAnimationTime;
                const bool on = !getOccupingPlayer()->getNightVision();
                getOccupingPlayer()->setNightVision(on, false);
                getOccupingPlayer()->setIsGasMaskOn(false, false);
                m_byte384 = false;
            }
        }

        if (playerManager->getLocalHumanPlayer() == getOccupingPlayer())
        {
            int payload[2];
            payload[0] = itemIndex;
            payload[1] = slot;
            eventManager->postEvent(static_cast<EventCategory>(2), 31, this, 0.0f);
            eventManager->postEvent(static_cast<EventCategory>(2), 32, payload, 0.0f);
        }
        return;
    }
}

// Transfers the kit's items to this soldier and draws the first available slot from 3 upward.
// Falls back to a slot below 3 when necessary. Returns true; invalid kit or active-item state aborts.
bool Soldier::pickupKit(IPlayer* player, IObject* kit)
{
    if (m_kit)
    {
        dropKit();
        if (m_kit)
            std::abort();                                       // as shipped
    }
    if (!kit)
        std::abort();                                           // as shipped
#if !DEDICATED
    releaseKitGhostsOf(this, "pickup");                         // [CHOSEN, not recovered] revive or new kit: the real kit shows
    s_weaponGone.erase(object_detail::LayoutAccess::objectId(this));
#endif

    m_kitBeingPickedUp = kit;                                   // +0x1C4 the re-entrancy latch
    IItemObject* const item =
        static_cast<IItemObject*>(kit->queryInterface(IID_IItemObject));
    item->handlePickup(player, this);                           // +0x10 unchecked, as shipped
    if (m_activeItemIndex != -1)
        std::abort();                                           // as shipped

    bool drawn = false;
    for (int i = 3; i < static_cast<int>(m_itemObjects.size()); ++i)
    {
        if (!m_itemObjects[i])
            continue;
        enableItem(static_cast<char>(i));                       // +0x290
        IObject* const drawnItem = m_itemObjects[i];            // re-read, as compiled
        if (drawnItem && drawnItem->queryInterface(IID_IWeaponObject))
            setActiveWeapon(m_itemObjects[i], 0);               // +0x1C8
        drawn = true;
        break;
    }
    if (!drawn)
    {
        // the limit is min(3, size) - slots 0, 1 and 2 only, never 3.
        const int size = static_cast<int>(m_itemObjects.size());
        const int limit = size < 4 ? size : 3;
        for (int i = 0; i < limit; ++i)
        {
            if (m_itemObjects[i])
            {
                enableItem(static_cast<char>(i));
                break;                                          // no weapon test on this arm
            }
        }
    }

    m_kitBeingPickedUp = 0;
    m_kit = static_cast<Kit*>(kit);
    m_currentAbility = m_kit->getCurrentAbility();              // +0x2CC <- the kit's meter

    // gated on the AI object existing, not on aiConnectionIsUp() as the other AI posts in this
    // file are. Category 3 is the AI category; 5 is "kit picked up".
    if (void* const aiObject = object_detail::LayoutAccess::aiObject(this))   // +0x34
        eventManager->postEvent(static_cast<EventCategory>(3), 5, aiObject, 0.0f);   // +0x14

    // Bind this soldier's collision skeleton to the kit's geometry, then slot +0x7C with 0.
    // unreachable in this build - the kit's Object +0x38 is null everywhere (see the ghost hooks).
    if (void* const geometry = object_detail::LayoutAccess::geometry(m_kit))  // +0x38
    {
        geometrySetBoneTransforms(geometry, m_collisionSkeleton->m_transforms,
                                  m_collisionSkeleton->m_boneCount);          // slot +0x58
        geometrySlot7C(geometry, 0);                                          // slot +0x7C
    }
    m_kit->setGeomIndex(-1);                                    // -1 = the template default
    return true;
}

// Drops the kit and its items, notifying scripts and placing it on nearby geometry or terrain.
// Returns false with no kit or unsuitable placement. Requires item callbacks to clear their parents.
bool Soldier::dropKit()
{
    typedef object_detail::LayoutAccess L;

    if (!m_kit)                                                              // +0x1C0
        return false;
    bool result = true;

#if !DEDICATED
    if (temphelmet::on())                                                    // [TEMP] [RETIRE-WHEN: kit-geometry-verified]
        temphelmet::write("kit-drop soldier=%u kit=%u kitTemplate=%s manDown=%d ragdoll=%d helmetDropped=%d",
                          L::objectId(this), L::objectId(m_kit), L::objectTemplate(m_kit)->getName().c_str(),
                          static_cast<int>(m_isManDown), m_ragDoll ? 1 : 0, m_dword2D4);
    // [CHOSEN, not recovered] A soldier killed outright (suicide, or any kill without man down) loses his kit
    // here, through killPlayer and exitPlayer, before his die animation runs. The kit takes the weapons, so
    // the weapon falls now. A living soldier who swaps kits drops nothing; after man down the die animation
    // has already made the ragdoll and dropped the weapon.
    const bool deadBody = s_soldierTearingDown != this
                          && (m_ragDoll || m_isManDown || (getOccupingPlayer() && !getOccupingPlayer()->getIsAlive()));
    // Under a parachute the soldier is still its child here. A kill has already dropped the gear
    // (armHeadKillHelmetDrop); a suicide has no kill notification and drops it now.
    if (s_soldierTearingDown != this && !m_ragDoll && getOccupingPlayer() && !getOccupingPlayer()->getIsAlive())
    {
        IObject* const chute = parachuteAbove(this);
        if (!L::parent(this))
            dropWeaponOnDeath();
        else if (chute && !s_weaponGone.count(L::objectId(this)))
        {
            if (temphelmet::on())                            // [TEMP] [RETIRE-WHEN: parachute-suicide-verified]
                temphelmet::write("suicide-chute soldier=%u item=%d", L::objectId(this),
                                  static_cast<int>(m_activeItemIndex));
            dropGearUnderParachute(false, chute);
        }
    }
    // [CHOSEN, not recovered] A kit can leave a dead soldier before the helmet timer ends, so a pending
    // helmet drops now. The kit then reaches the ground and its next owner with its headgear shown again;
    // retail restores it only on revive.
    if (temphelmet::on() && (m_helmetTime > 0.0f || m_dword2D4 != -1))       // [TEMP]
        temphelmet::write("kit-leaves soldier=%u pending=%.3f droppedHelmet=%d ragdoll=%d", L::objectId(this),
                          m_helmetTime, m_dword2D4, m_ragDoll ? 1 : 0);
    if (m_helmetTime > 0.0f)
        dropHelmetFx();
    if (m_dword2D4 != -1 && L::geometry(m_kit))
        geometry_part::setExcludedPart(L::geometry(m_kit), 47, false);
#endif

    IPlayer* const player = getOccupingPlayer();                             // +0x180
    if (player)
    {
        IPlayer* const local = playerManager->getLocalHumanPlayer();         // +0x30
        if (local == player && !local->getIsAIPlayer())                      // +0x64 on the local pointer
        {
            int playerId = player->getId();                                  // +0x54
            eventManager->postEvent(ECHud, 69, &playerId, 0.0f);             // +0x14
        }
    }

    if (gameLogic->isServer())                                               // +0x13C
    {
        IObject* const kitObject = m_kit;
        python::PyRef args = python::buildArgs(player, kitObject);           // <IPlayer*, IObject*>
        python::pythonHost()->handleEvent(static_cast<ScriptEvent>(5), args.get());
    }

    IItemObject* const kitItem =
        m_kit ? static_cast<IItemObject*>(m_kit->queryInterface(IID_IItemObject)) : 0;
    if (!kitItem)
        std::abort();                                                        // as shipped

    resetWeaponAnimations();
    m_kit->setCurrentAbility(m_currentAbility);                              // +0x2CC
    m_currentAbility = -1.0f;
    if (m_activeItemIndex != -1)                                             // +0x1B8
        disableItem(static_cast<char>(m_activeItemIndex));                   // +0x294 virtual

    for (unsigned int i = 0; i < m_itemObjects.size(); ++i)                  // +0x1C8
    {
        IObject* const item = m_itemObjects[i];
        if (!item)
            continue;
        IItemObject* const itemFace =
            static_cast<IItemObject*>(item->queryInterface(IID_IItemObject));   // unchecked
        itemFace->handleDrop(getOccupingPlayer(), this);                     // +0x14
        itemFace->disableItem();                                             // +0x2C
        if (L::parent(item))                                                 // +0x28
            std::abort();                                                    // as shipped
        m_kit->addChild(item);                                               // +0xF4
    }

    Kit* const kit = m_kit;
#if !DEDICATED
    if (deadBody)
    {
        leaveKitGhost(kit);                                                  // [CHOSEN, not recovered] before the drop geometry
        // [CHOSEN, not recovered] Whoever takes this kit takes the body's dropped weapon too.
        const unsigned int weaponLeft = m_dword2D0 != -1 && s_weaponGone.count(L::objectId(this))
            ? static_cast<unsigned int>(m_dword2D0) : 0;
        const unsigned int headwearLeft = m_dword2D4 != -1 ? static_cast<unsigned int>(m_dword2D4) : 0;
        if (kit && (weaponLeft || headwearLeft))
            noteKitGear(L::objectId(kit), L::objectId(this), weaponLeft, headwearLeft);
    }
#endif
    m_kit = 0;
    kitItem->handleDrop(getOccupingPlayer(), this);                          // +0x14

    Mat4 transform = getAbsoluteTransformation();                            // +0x84 copied
    IObject* hitObject = 0;
    Vec3 hitPoint;  hitPoint.x  = hitPoint.y  = hitPoint.z  = 0.0f;
    Vec3 hitNormal; hitNormal.x = hitNormal.y = hitNormal.z = 0.0f;
    int hitPart;
    Vec3 from; from.x = transform.m[12]; from.y = transform.m[13]; from.z = transform.m[14];
    Vec3 to;   to.x = 0.0f; to.y = -1000.0f; to.z = 0.0f;
    ProjectileVsTargetPredicator predicator(0x100u, 8u, this, 0);
    if (objectManager->intersectLine(hitObject, hitPoint, hitNormal, hitPart, from, to,
                                     &predicator, true, false, false, true, 0))   // +0x68
    {
        kit->setAbsolutePosition(hitPoint);                                  // +0x70
        if (L::objectTemplate(hitObject)->getClassID() == CID_LadderTemplate)
            result = false;
    }
    else
    {
#if DEDICATED && !defined(_MSC_VER)
        transform.m[13] = bf2x87::store(reinterpret_cast<IHeightmapCluster*>(heightmapCluster)
                              ->getHeightInWorldCoords(transform.m[12], transform.m[14])); // ELF 081ADECB
#else
        transform.m[13] = static_cast<float>(reinterpret_cast<IHeightmapCluster*>(heightmapCluster)
                              ->getHeightInWorldCoords(transform.m[12], transform.m[14]));   // +0x6C
#endif
        kit->setAbsoluteTransformation(transform);                           // +0x8C
    }

    m_activeItemIndex = -1;                                                  // +0x1B8
    m_weapon2 = 0;                                                           // +0x1A0
    m_weapon1 = 0;                                                           // +0x19C
    if (!m_weaponVec.empty())                                                // +0x160
        std::abort();                                                        // as shipped
    for (int i = 0; i <= 2; ++i)
    {
        if (!m_weapons[i].empty())                                           // +0x16C + 12 i
            std::abort();                                                    // as shipped
        if (m_activeWeapons[i])                                              // +0x190 + 4 i
            std::abort();                                                    // as shipped
    }
    return result;
}

// Stores the manager's template result without a null check.
// BF2.exe 0x005F4270.
void SoldierTemplate::animationSystem1P(const std::string& name)
{
    m_animationSystem1P = animationSystemManagerGet(name);
}

// BF2.exe 0x005F4290.
void SoldierTemplate::animationSystem3P(const std::string& name)
{
    m_animationSystem3P = animationSystemManagerGet(name);
}

// Loads the first-person skeleton and caches the inverse bind transform of its root bone.
// A failed load still stores the returned skeleton; the parser's loaded flag is unused.
void SoldierTemplate::skeleton1P(const std::string& name)
{
    bool loaded = false;
    anim::Skeleton* skeleton = new anim::Skeleton(name, &loaded, 0);   // `loaded` is never read
    m_skeleton1P = skeleton;

    // cache THE bind-pose inverse: the inverse of the first bone's transform.
    m_bone0InverseTransform.setInverse(skeleton->m_bones[0].m_transform);
}

void SoldierTemplate::skeleton3P(const std::string& name)
{
    bool loaded = false;
    m_skeleton3P = new anim::Skeleton(name, &loaded, 0);               // likewise
}

// Creates owned first- and third-person skeleton copies and animation-system instances.
// Uses the third-person rig for collision. Requires all four rig fields in the soldier template.
void Soldier::initAnimation()
{
    m_ragDoll = 0;
    m_hitByVehicleSpeedTicks = 0;
    m_helmetTime = 0.0f;

    m_explosionForce.x = 0.0f;
    m_explosionForce.y = 0.0f;
    m_explosionForce.z = 0.0f;
    m_explosionForceTime = 0.0f;

    m_byte27C = false;
    m_byte27D = false;
    m_float230 = 0.0f;

    // ALL three zero here, where resetHeadMovements puts 1.0f in x.
    m_headPosition.x = 0.0f;
    m_headPosition.y = 0.0f;
    m_headPosition.z = 0.0f;
    m_soldierLookIdleTime = g_soldierLookIdleTimeSource;

    m_inverseKinematicDisabled = false;
    m_byte27F[0] = false;                        // +0x27F
    m_byte27F[1] = false;                        // +0x280

    // the first-person rig
    anim::Skeleton* skeleton1P = new anim::Skeleton();
    m_animSkeleton = skeleton1P;
    *skeleton1P = *m_soldierTemplate->getSkeleton1P();

    // the third-person rig, which is also the collision skeleton
    anim::Skeleton* skeleton3P = new anim::Skeleton();
    m_collisionSkeleton = skeleton3P;
    *skeleton3P = *m_soldierTemplate->getSkeleton3P();

    m_animationSystem1P =
        animationSystemCreateInstance(m_soldierTemplate->getAnimationSystem1P());    // +0x258
    m_animationSystem3P =
        animationSystemCreateInstance(m_soldierTemplate->getAnimationSystem3P());    // +0x260

    m_characterMode = 1;
}

// getPlayingAnimationInfo - ELF 0x81B6470, 496 B / PE 0x5BDA10, 385 B. Select the soldier's
// first/third-person animation system, allowing an occupied vehicle or active item to replace it.
// A negative animation length falls back to a 0.9-second traversal cycle for ladders, grappling
// hooks and ziplines; otherwise both outputs are reset to zero.
void Soldier::getPlayingAnimationInfo(float& length, float& time)
{
    time = 0.0f;
    length = 0.0f;
    if (m_ragDoll)
        return;

    // The recovered mode is 0 (first person) or 1 (third person); the retail pair stride is
    // two pointers, not eight native bytes.
    anim::IAnimationSystem* system = m_characterMode == 0 ? m_animationSystem1P : m_animationSystem3P;

    if (m_characterMode == 1)
    {
        const WeakPtr<IObject>::Ctrl* const weak = static_cast<const WeakPtr<IObject>::Ctrl*>(m_usedVehicleWeak);
        IObject* const used = weak ? weak->target : 0;
        if (used)
        {
            IObject* const usedAgain = weak ? weak->target : 0;
            IAnimatedBundle* animated = static_cast<IAnimatedBundle*>(
                usedAgain->queryInterface(IID_IAnimatedBundle));
            if (animated)
            {
                animated->setActiveAnimationSystem(m_characterMode);
                system = static_cast<anim::IAnimationSystem*>(
                    animated->getActiveAnimationSystem());
            }
        }
    }

    if (m_characterMode == 0)
    {
        IObject* const item = getItem(m_activeItemIndex);
        if (item && (item->getFlags() & 1u) == 0)
        {
            IAnimatedBundle* animated = static_cast<IAnimatedBundle*>(
                item->queryInterface(IID_IAnimatedBundle));
            if (animated)
            {
                animated->setActiveAnimationSystem(m_characterMode);
                system = static_cast<anim::IAnimationSystem*>(
                    animated->getActiveAnimationSystem());
                if (length < 0.0f)
                {
                    system = m_characterMode == 0 ? m_animationSystem1P : m_animationSystem3P;
                }
            }
        }
    }

    if (system)
        system->getPlayingAnimationLength(length, time, true);

    if (length < 0.0f)
    {
        if (getLadderId() || getGrapplingHookId() || getZiplineId())
        {
            length = 0.9f;
            time = ::fmodf(static_cast<float>(g_system->getExactTime()), length);
        }
        else
        {
            time = 0.0f;
            length = 0.0f;
        }
    }
}

// . A NO-OP when THE mode IS unchanged, and a full skeleton re-apply when it is not.
void Soldier::setCharacterMode(int mode)
{
    if (mode == m_characterMode)
        return;
    m_characterMode = mode;
    applyAnimationsOnSkeleton(0.0f, true);                   // [FRONTIER]
}

// Returns the soldier-template implementation for its class id, otherwise delegates to BundleTemplate.
void* SoldierTemplate::queryImplementation(unsigned int classId)
{
    if (classId == CID_SoldierTemplate)
        return this;
    return BundleTemplate::queryImplementation(classId);
}

// Identifies this template as a soldier for gameplay and serialization dispatch.
unsigned int SoldierTemplate::getClassID() const
{
    return CID_SoldierTemplate;
}

IObject* SoldierTemplate::createObject() const
{
    return new Soldier(this);
}

// Rearms the alternate-fire latch for a man-down player receiving a fire message.
// Primary fire and other messages have no effect.
void Soldier::handleManDownActions(TemplateMessage message, IPlayer* player)
{
    if (static_cast<int>(message) != 6)
        return;

    switch (player->getCurrentFiringButton())     // IPlayer vslot ELF +0x208 / PE +0x204
    {
    case io::PIFire:                              // 8
#if !DEDICATED
        // BF2.exe 0x5A5BF7..0x5A5C3B: on the client, the local player's first primary-fire press
        // while down calls for a medic (IGame +0xD0, HudNodeTypes 49), at most three times per
        // man-down (m_medicCalled, PE +0x2F8, already 1 after the automatic call in "die"). The
        // dedicated ELF keeps this case empty.
        if (!isDedicated() && player == playerManager->getLocalHumanPlayer()
            && m_fireButtonState[0].translateMessage(message) == 7     // PE this+0x32C
            && m_medicCalled < 3)
        {
            gameCallForSpecialist(player, static_cast<HudNodeTypes>(49));
            ++m_medicCalled;
        }
#endif
        break;

    case io::PIAltFire:                           // 31
        m_fireButtonState[1].translateMessage(message);   // ELF this+0x2F8 / PE this+0x330
        break;
    }
}

// Starts camera, sound, and tinnitus effects only for the local human occupant.
// [UNRESOLVED] camera-mode name; mode 1 is used.
void Soldier::startManDownEffect()
{
    if (getOccupingPlayer() != playerManager->getLocalHumanPlayer())         // +0x180 +0x30
        return;
    ICameraObject* const camera = getOccupingPlayer()->getCamera();           // IPlayer +0x180
    if (camera)
        camera->setViewMode(static_cast<CameraViewMode>(1), 0, false);        // +0x18
    g_bfSound->startManDown();                                                // +0x80
    eventManager->postEvent(ECGameLogic, 13, g_bfSound->getTinnitusSetup(), 0.0f);   // +0x74 > +0x14
}

// Stops the local occupant's man-down effect and refreshes client nametag tracking.
void Soldier::stopManDownEffect()
{
    if (getOccupingPlayer() == playerManager->getLocalHumanPlayer())         // +0x180 +0x30
    {
        g_bfSound->stopManDown();                                             // +0x84
        eventManager->postEvent(ECGameLogic, 13, g_bfSound->getTinnitusSetup(), 0.0f);
    }
    if (!isDedicated())
    {
        INametagManager* const nametags = SingletonServer::m_iNametagManager; // ds:9A5970
        if (nametags)
            nametags->addTouchItem(getOccupingPlayer());                      // PE +0x30
    }
}

// Replaces the soldier's voice channel with the requested speech sample.
// Stops and detaches the previous sound before releasing it; a null sound silences the channel.
void Soldier::say(ISound* sound, int sample)
{
    if (tempvoice::on() && (sound || m_voiceSound))                        // [TEMP] voice loop log
        tempvoice::write(tempvoice::Game, tempvoice::text(
            "[say] player=%d sound=%p sample=%d previous=%p previousPlaying=%d tick=%d",
            getOccupingPlayer() ? getOccupingPlayer()->getId() : -1, static_cast<const void*>(sound),
            sample, static_cast<const void*>(m_voiceSound),
            m_voiceSound && m_voiceSound->isPlaying() ? 1 : 0, static_cast<int>(WorldPref::getTickCount())));
    if (m_voiceSound)
    {
        m_voiceSound->stop();
        m_voiceSound->setParent(0);
        m_voiceSound->release();
        m_voiceSound = 0;
    }

    if (!sound)
        return;

    m_voiceSound = sound;
    sound->addRef();
    m_voiceSound->setParent(m_soldierSound);
    m_voiceSound->playSample(sample, 1);
}


// Retains the new weak block before releasing the old one, allowing self-assignment.
void Soldier::setOccupyingPlayerWeak(void* block)
{
    if (block)
        ++*static_cast<int*>(block);

    if (m_occupyingPlayerWeak)
    {
        int* count = static_cast<int*>(m_occupyingPlayerWeak);
        if ((*count)-- == 1)
            operator delete(m_occupyingPlayerWeak);
    }
    m_occupyingPlayerWeak = block;
}

// Attempts to assign player to this soldier. Returns false for null or rejected players.
// A rejected assignment rolls back occupancy before other state changes.
bool Soldier::enter(IPlayer* player)
{
    if (!player)
        return false;

    // 1. claim the player. The weak block is refcounted by hand - addRef the new one, release the
    // old one, and release the temporary. Three counted operations for one assignment.
    // getWeakPtr hands back a counted handle; the field holds its block. The temporary the
    // ELF builds is released immediately after the store, which the helper's add-then-release
    // order already accounts for.
    setOccupyingPlayerWeak(player->getWeakPtr().m_ctrl);
    m_isOccupied = true;
    m_weapon1 = 0;

    // 2. ask the player to accept us. A soldier is a PCO, so this is the vehicle call.
    if (!player->setVehicle(this, getPcoId()))
    {
        setOccupyingPlayerWeak(0);          // the rollback
        m_isOccupied = false;
        return false;
    }

    // 3..5. flags, team, and hide the kit's geometry.
    updateFlags(2u, 0u);
    m_team = getOccupingPlayer()->getTeam();
    if (m_kit)
        m_kit->setGeomIndex(-1);

    // 6. the facing angle - see the block above.
    const Mat4& t = getAbsoluteTransformation();
    Vec3 forward;
    forward.x = t.m[8];       // row 2, x - the forward axis
    forward.y = 0.0f;
    forward.z = t.m[10];      // row 2, z

#if DEDICATED && !defined(_MSC_VER)
    // ELF 081A7E02..081A7EF9: the normalization test spills, but its
    // squared length and inverse do not. ACOSF takes a binary32 dot.
    using namespace bf2x87;
    forward=soldier_player_input_arithmetic::flattened(forward.x,forward.z,true);
    Real dot=add(add(mul(wide(0),wide(forward.y)),mul(wide(0),wide(forward.x))),wide(forward.z));
    if (greater(wide(-1),dot)) dot=wide(-1);
    else if (greater(dot,wide(1))) dot=wide(1);
    Real degrees=mul(wide(bf2x87::libAcosf(store(dot))),wide(57.295776f)); // ELF calls 081A7ECD
    if (!greater(wide(forward.x),wide(0))) degrees=-degrees;
    m_facingDegrees=store(degrees);
#else
    const float lenSq = forward.x * forward.x + forward.z * forward.z;
    if (fabsf(lenSq - 1.0f) >= 1.1920929e-7f)      // already unit? leave it alone
    {
        if (fabsf(lenSq) >= 1.1920929e-7f)
        {
            const float inv = 1.0f / sqrtf(lenSq);
            forward.x *= inv;
            forward.y *= inv;
            forward.z *= inv;
        }
        else
        {
            forward.x = 0.0f;
            forward.z = 0.0f;
        }
    }

    float dot = forward.z;                          // dotted against (0, 0, 1)
    if (dot < -1.0f) dot = -1.0f;
    else if (dot > 1.0f) dot = 1.0f;

    float degrees = acosf(dot) * 57.295776f;        // not the same constant getSpawnRotation uses
    if (forward.x <= 0.0f)
        degrees = -degrees;
    m_facingDegrees = degrees;
#endif

    // 7. tell the AI, if there is one listening.
    if (aiConnectionIsUp() && getOccupingPlayer())
    {
        SoldierAiSeatPayload payload;
        payload.aiObject = object_detail::LayoutAccess::aiObject(this);   // +0x34
        payload.otherAiObject = 0;
        payload.team = getOccupingPlayer()->getTeam();
        payload.id = getOccupingPlayer()->getId();
        payload.trailing = 0;                       // a trailing byte in the ELF
        eventManager->postEvent(static_cast<EventCategory>(3), 1, &payload, 0.0f);
    }

    // 8. reset the per-body input latches.
    // ELF 081A7F15 and both PEs (005A712B / 0054EF2B) visit the lower
    // address first, then advance one FireButtonState.
    for (int i=0;i!=2;++i)
        m_fireButtonState[i].reset();

    // THE argument order IS THE ELF'S: +0x1E4 first, then +0x1E0, then +0x1E8 - not the
    // template's declaration order. Named accessors so the transposition is visible.
    m_sprintState.setConstants(m_soldierTemplate->getSprintDissipationTime(),
                               m_soldierTemplate->getSprintRecoverTime(),
                               m_soldierTemplate->getSprintLimit());
    m_sprintState.reset();
    return true;
}


// Handles death, revive, fire, sprint and landing messages and forwards applicable input to the held item.
// Disabled soldiers accept only death and revive; man-down fire uses its separate handler.
void Soldier::handleMessage(TemplateMessage message, IPlayer* player, bool remote)
{
    const int m = static_cast<int>(message);

    // THE gate - see above.
    if ((getFlags() & 1u) != 0 && m != 25 && m != 24)
        return;

    ArmorGLComp* armor = objectArmorComp(this);
    // status 1 = destroyed. See the corrected note above.
    bool destroyed = false;
#if DEDICATED && !defined(_MSC_VER)
    // ELF 081ACDD7..081ACDE3 requires the component before dispatching any message.
    if (armor->getStatus() == 1)
#else
    if (armor && armor->getStatus() == 1)
#endif
        destroyed = m_isOccupied;

    bool forwardToItem = false;

    switch (m)
    {
    case 6:                                       // fire
    case 10:
        if (destroyed)
        {
            if (!remote)
                handleManDownActions(message, player);
        }
        else if (!getIsSprinting() || m != 6)     // sprint+fire is dropped
        {
            forwardToItem = true;
        }
        break;

    case 24:                                      // die
    {
        if (!armor)
            abort();                              // dice's - the component is not optional here

        // [TEMP] death sound log: every die message of the local player's soldier, also when it
        // plays no sound. [RETIRE-WHEN: voice-loop-diagnosed]
        if (tempvoice::on() && getOccupingPlayer()
            && getOccupingPlayer() == playerManager->getLocalHumanPlayer())
            tempvoice::write(tempvoice::Game, tempvoice::text(
                "[die-message] soldier=%u remote=%d status=%d occupied=%d damageType=%d medicCalled=%d tick=%d",
                static_cast<unsigned int>(object_detail::LayoutAccess::objectId(this)), remote ? 1 : 0,
                static_cast<int>(gameLogic->getGameStatus()), m_isOccupied ? 1 : 0,
                static_cast<int>(armor->getLastDamageType()), static_cast<int>(m_medicCalled),
                static_cast<int>(WorldPref::getTickCount())));

        if (!remote && gameLogic->getGameStatus() == 1)
            m_soldierSound->die(armor->getLastDamageType() == 1);

        IPlayer* occupant = getOccupingPlayer();
        if (occupant && occupant->getVehicle() == occupant->getDefaultVehicle())
        {
            if (destroyed)
            {
                startManDownEffect();
                occupant->setIsManDown(true);
#if DEDICATED && !defined(_MSC_VER)
                const int delay=soldier_input_arithmetic::manDownDelay(serverSettings->getManDownTime());
                const unsigned tick=WorldPref::getTickCount();
                occupant->setSpawnAtTick(soldier_input_arithmetic::manDownDeadline(delay,tick));
#else
                // seconds TO ticks: the setting is multiplied by 30 and added to the current tick.
                occupant->setSpawnAtTick(
                    static_cast<int>(serverSettings->getManDownTime() * tickrate::ticksPerSecondF()
                                     + WorldPref::getTickCount()));
#endif
                if (aiConnectionIsUp())
                {
                    SoldierAiPlayerPayload payload;
                    payload.aiObject = object_detail::LayoutAccess::aiObject(this);   // +0x34
                    payload.playerId = getOccupingPlayer()->getId();
                    eventManager->postEvent(static_cast<EventCategory>(3), 6, &payload, 0.0f);
                }
            }

            // trace THE killer - but never yourself.
#if DEDICATED && !defined(_MSC_VER)
            armor=objectArmorComp(this);
            IPlayer* killer = armor ? armor->getLastHitPlayer() : nullptr;
#else
            IPlayer* killer = armor->getLastHitPlayer();
#endif

            if (killer && killer->getIsAlive() && occupant != killer)
                occupant->setTracePlayerId(armor->getLastHitPlayer()->getId());

            // call FOR A medic, once per death, and only for an AI body on the server or for the
            // local human player.
            if (destroyed && !m_medicCalled
                && ((gameLogic->isServer() && occupant->getIsAIPlayer())
                    || occupant == playerManager->getLocalHumanPlayer()))
            {
                gameCallForSpecialist(occupant, static_cast<HudNodeTypes>(50));
                ++m_medicCalled;
#if !DEDICATED
                // BF2.exe 0x5A779A..0x5A77B5: the local player's man-down also tells the HUD,
                // through BF2HudManager +0x350 (onManDown, 0x751460), which slides the soldier
                // panels away and shows the man-down text. The dedicated ELF keeps only the
                // local-player query.
                if (occupant == playerManager->getLocalHumanPlayer() && hudManager)
                    hudManager->onManDown();
#else
                playerManager->getLocalHumanPlayer();   // discarded - the HUD call's remnant
#endif
            }
        }
#if DEDICATED && !defined(_MSC_VER)
        // ELF 081ACF0E writes only the low byte of +2B4.
        reinterpret_cast<unsigned char*>(&m_isManDown)[0]=1;
#else
        m_isManDown = 1;
#endif
        break;
    }

    case 25:                                      // revive
        stopManDownEffect();
        if (!remote)
            m_soldierSound->revive();
#if DEDICATED && !defined(_MSC_VER)
        // ELF 081AD185 likewise preserves the other three bytes.
        reinterpret_cast<unsigned char*>(&m_isManDown)[0]=0;
#else
        m_isManDown = 0;
#endif
        reviveAnimations();
        m_medicCalled = 0;
        m_timeToEnableWeapon = g_soldierTimeToEnableWeapon;      // ds:0x8AAD7AC
        if (gameLogic->isServer())
        {
            // TEN metres: a revived soldier grabs the nearest kit, or is issued a fresh one.
            // THE same object AS `gameLogic` - the ELF calls both through ds:0x8ACBFA0.
            ServerGameLogic* sgl = static_cast<ServerGameLogic*>(gameLogic);
            if (!sgl->pickUpClosestKit(getOccupingPlayer(), this, 10.0f))
                sgl->getNewKit(getOccupingPlayer());

            if (getOccupingPlayer() && aiConnectionIsUp())
            {
                SoldierAiPlayerPayload payload;
                payload.aiObject = object_detail::LayoutAccess::aiObject(this);   // +0x34
                payload.playerId = getOccupingPlayer()->getId();
                eventManager->postEvent(static_cast<EventCategory>(3), 7, &payload, 0.0f);
            }
        }
#if !DEDICATED
        // BF2.exe 0x5A790D..0x5A796A: on the client, the local player's revive brings the soldier
        // panels back through HudVehicleInformation::updateHudMode (0x78B870, reached through
        // BF2HudManager +0x24C), which clears KilledState and so also hides the man-down text that
        // onManDown set. The dedicated ELF has no such tail.
        if (!isDedicated() && playerManager->getLocalHumanPlayer() == getOccupingPlayer()
            && hudManager && hudManager->getVehicleInformation())
            hudManager->getVehicleInformation()->updateHudMode();
#endif
        break;

    case 28:
        forwardToItem = true;
        break;

    case 41:                                      // sprint on
    case 42:                                      // sprint off
        m_sprintState.handleTMSprint(m == 41);
        break;

    case 54:                                      // landed
        if (!m_byte27F[1] && !remote)             // +0x280
            m_soldierSound->trigger3PLanding();
        break;

    default:
        Bundle::handleMessage(message, player, remote);
        break;
    }

    // THE double veto - see above.
    if (m_ragDoll || !hasHandWeaponActive())
        forwardToItem = false;
    if (forwardToItem)
        sendMessageToItem(m_activeItemIndex, message, player, remote);
}


// Returns the active weapon's yaw recoil, or zero with no active item or disabled recoil.
// An active item must implement IWeaponObject.
float Soldier::getYawRecoil()
{
    if (m_activeItemIndex == -1)
        return 0.0f;
    IObject* item = getItem(m_activeItemIndex);
    if (!item)
        return 0.0f;
    void* weapon = item->queryInterface(IID_IWeaponObject);     // NOT null-checked below
    if (!weaponHasRecoil(weapon))                               // +0xDC
        return 0.0f;
    return weaponGetYawRecoil(weapon);                          // +0xFC
}

float Soldier::getPitchRecoil()
{
    if (m_activeItemIndex == -1)
        return 0.0f;
    IObject* item = getItem(m_activeItemIndex);
    if (!item)
        return 0.0f;
    void* weapon = item->queryInterface(IID_IWeaponObject);     // same missing check
    if (!weaponHasRecoil(weapon))                               // +0xDC
        return 0.0f;
    return weaponGetPitchRecoil(weapon);                        // +0xF8
}

#if DEDICATED && !defined(_MSC_VER)
bf2x87::Real Soldier::getRecoilExtended(bool pitch)
{
    // ELF 0x081AF120/0x081AF190 forward the weapon result without a store.
    if (m_activeItemIndex==-1) return bf2x87::wide(0);
    IObject* item=getItem(m_activeItemIndex);
    if (!item) return bf2x87::wide(0);
    auto* weapon=static_cast<IWeaponObject*>(item->queryInterface(IID_IWeaponObject));
    if (!weaponHasRecoil(weapon)) return bf2x87::wide(0);
    // [CHOSEN, not recovered] Native width dispatch; GenericFireArm is the
    // shipped weapon implementation. Preserve the float API for other types.
    if (typeid(*weapon)==typeid(GenericFireArm))
        return static_cast<GenericFireArm*>(weapon)->getRecoilExtended(pitch);
    return bf2x87::wide(pitch ? weapon->getPitchRecoil() : weapon->getYawRecoil());
}
#endif

// Returns the configured movement speed for speedState; 7 selects the current state.
// Requires a valid table index. An occupied soldier in pose 1 also applies the mouse-speed modifier.
float Soldier::getSoldierSpeed(int speedState) const
{
    const int index = (speedState == 7) ? m_soldierSpeedIndex : speedState;
    float speed = g_soldierSpeeds[index];                       // ds:0x8AAD9E4  unbounded
    if (m_pose == 1 && const_cast<Soldier*>(this)->getOccupingPlayer())
        speed *= const_cast<Soldier*>(this)->getMouseSpeedMod();
    return speed;
}


// Returns whether the active primary weapon is zoomed, selecting walking movement speed.
// An active weapon must implement IWeaponObject.
bool Soldier::isWalking() const
{
    Soldier* self = const_cast<Soldier*>(this);
    if (!self->getActiveWeapon(0))
        return false;

    IObject* weapon = self->getActiveWeapon(0);              // asked a second time
    void* iw = 0;
    if (weapon)
        iw = weapon->queryInterface(IID_IWeaponObject);
    return weaponIsZoomed(iw);                               // iw NOT null-checked - +0x108
}

// Selects one of seven speed states from pose, sprint and weapon zoom.
// Aborts for poses outside 0..3; sprint takes precedence over zoom.
void Soldier::updateSpeedState()
{
    int index;

    switch (m_pose)                                          // +0x1FC
    {
    case 0:
        if (getIsSprinting())                                // sprint is tested before zoom
            index = 4;
        else
            index = isWalking() ? 2 : 3;
        break;

    case 1:
        index = 1;
        break;

    case 2:
        index = 0;
        break;

    case 3:
        index = getIsSprinting() ? 6 : 5;                    // swimming
        break;

    default:
        abort();                                             // dice's - no default, no clamp
    }

    m_soldierSpeedIndex = index;                             // +0x2A4
}


// Sets descendant spawn points prone when pose is Prone.
// Every found object must expose ISpawnPoint.
void Soldier::updateSoldierSpawnPoint(SoldierPose pose)
{
    std::vector<IObject*> spawnPoints;
    findSpawnPoints(this, spawnPoints);

    for (size_t i = 0; i < spawnPoints.size(); ++i)
    {
        ISpawnPoint* point = static_cast<ISpawnPoint*>(
                                 spawnPoints[i]->queryInterface(IID_ISpawnPoint));
        point->setProneOnSpawn(pose == SoldierPose_Prone);       // point NOT null-checked, +0x44
    }
}

// Commits the pending pose and selects its transition duration from the old/new speed states.
// Sends notifications before and after the pose change and retains the outgoing movement speed.
void Soldier::executePoseChange()
{
    // both captured before the pose moves
    const float outgoingSpeed = getSoldierSpeed(7);
    const int   fromIndex     = m_soldierSpeedIndex;            // +0x2A4

    m_poseChangeProgress = 0.0f;                                // +0x2A8
    m_soldierSpeed = outgoingSpeed;                             // +0x2B0

    updateSoldierSpawnPoint(static_cast<SoldierPose>(m_requestedPose));

    handleMessage(static_cast<TemplateMessage>(66), getOccupingPlayer(), false);   // before
    m_pose = m_requestedPose;                                   // +0x1FC <- +0x200
    handleMessage(static_cast<TemplateMessage>(67), getOccupingPlayer(), false);   // after

    updateWeaponIsActiveState();
    updateSpeedState();                                         // recomputes m_soldierSpeedIndex

    // [from][to] in a 7x7 matrix - the stride of seven is what confirms the index range.
    m_poseChangeDuration = g_poseTransitionTable[7 * fromIndex + m_soldierSpeedIndex];
}


// Returns the field-of-view and weapon modifier for movement and mouse input.
// Returns 1 for an unoccupied soldier; an occupant must have a camera.
float Soldier::getMouseSpeedMod()
{
    if (!getOccupingPlayer())
        return 1.0f;

    if (!getOccupingPlayer()->getCamera())                       // IPlayer +0x180
        abort();                                                 // dice's

    const float playerFov = getOccupingPlayer()->getFov();       // IPlayer +0x90
    ICameraObject* camera = getOccupingPlayer()->getCamera();
    const float activeFov = camera->getActiveFOV();              // ICameraObject +0x58

    float mod = 1.0f;
    if (activeFov > playerFov)                                   // only when the camera is wider
        mod = playerFov / activeFov;

    IObject* item = getItem(m_activeItemIndex);
    if (item)
    {
        void* weapon = item->queryInterface(IID_IWeaponObject);
        if (weapon)                                              // checked here - see above
            return weaponSpeedMod(weapon) * mod;                 // +0x10C
    }
    return mod;
}

// Stows or activates the held item when swimming, ladder, skydiving or forced-stow state changes.
// With no active item, updates the HUD without changing the stored stow state.
void Soldier::updateWeaponIsActiveState()
{
    if (m_activeItemIndex == -1)
    {
        int payload[2] = { -1, 0 };
        eventManager->postEvent(static_cast<EventCategory>(2), 31, this, 0.0f);
        eventManager->postEvent(static_cast<EventCategory>(2), 32, payload, 0.0f);
        return;                                                  // the latch is left alone
    }

    // the five reasons, ORed
    const bool stow = (m_byte38D
                       || m_isSkyDiving
                       || m_pose == SoldierPose_Swim
                       || m_ladderId
                       || m_isSwimming);

    if (m_weaponStowed)
    {
        if (!stow)                                               // the edge back to armed
        {
            m_animationSystem3P->clearTriggerMessage(0xFFFFu);
            IObject* item = getItem(m_activeItemIndex);
            IItemObject* io = item
                ? static_cast<IItemObject*>(item->queryInterface(IID_IItemObject))
                : 0;
            io->enableItem();                                    // io NOT checked; bool ignored
        }
    }
    else if (stow)                                               // the edge into stowed
    {
        m_animationSystem3P->clearTriggerMessage(0xFFFFu);
        IObject* item = getItem(m_activeItemIndex);
        IItemObject* io = item
            ? static_cast<IItemObject*>(item->queryInterface(IID_IItemObject))
            : 0;
        io->disableItem();                                       // io NOT checked
    }
    m_weaponStowed = stow;

    // client-side only: tell the local player's HUD which item is active.
    if (playerManager->getLocalHumanPlayer() == getOccupingPlayer())
    {
        int payload[2] = { m_activeItemIndex, 0 };
        eventManager->postEvent(static_cast<EventCategory>(2), 31, this, 0.0f);
        eventManager->postEvent(static_cast<EventCategory>(2), 32, payload, 0.0f);
    }
}


// Requires shallow enough water and expired pose timers 0 and 3 before allowing prone.
bool Soldier::soldierCanGoProne()
{
    const Vec3 here = getAbsolutePosition();
    const float radius = getSoldierRadius();

    IHeightmapCluster* cluster = reinterpret_cast<IHeightmapCluster*>(heightmapCluster);
    const float water = cluster->getWaterLevelInWorldCoords(here);          // slot 39 +0x9C

#if DEDICATED && !defined(_MSC_VER)
    return soldier_arithmetic::canGoProne(radius,here.y,g_proneWaterClearance,
        bf2x87::wide(water),m_poseTimers[0],m_poseTimers[3]);
#else
    if (water <= radius + here.y - g_proneWaterClearance && m_poseTimers[0] <= 0.0f)
        return m_poseTimers[3] <= 0.0f;
    return false;
#endif
}

// Updates stance from prone-toggle and crouch-hold input, arming transition timers.
// Ignores pose input while swimming or skydiving and checks whether prone placement is allowed.
void Soldier::updateSoldierPose(bool prone, bool crouch)
{
    if (m_isSwimming || m_isSkyDiving)
        return;                                              // no pose changes in water or air

    if (prone)
    {
        if (m_poseInputLatch & 2)
            return;                                          // already handled this press

        int pose = m_pose;
        const int fallback = (
#if DEDICATED && !defined(_MSC_VER)
            static_cast<unsigned int>(pose)<2u
#else
            pose < 2
#endif
            ) ? pose : 0;          // prone -> stand, otherwise keep
        int requested = fallback;

        if (pose != 2 ||
#if DEDICATED && !defined(_MSC_VER)
            !bf2x87::greaterEqual(bf2x87::wide(0),bf2x87::wide(m_poseTimers[2])))
#else
            m_poseTimers[2] > 0.0f)
#endif
        {
            if (soldierCanGoProne())
                requested = 2;
#if DEDICATED && !defined(_MSC_VER)
            // ELF 081AEEEF..081AEEF7 reloads pose after the prone query.
            pose=m_pose;
#endif
        }

        m_requestedPose = requested;

        if (pose == 2 && requested == 0)                     // getting UP: three timers
        {
            m_poseTimers[1] = g_poseUpTimerA;
            m_poseTimers[3] = g_poseUpTimerB;
            m_float3B4      = posecamera::getUpFireDelay(g_poseUpTimerC);   // [CHOSEN, not recovered]
        }
        if (pose == 0 && m_requestedPose == 2)               // going down: one timer
            m_poseTimers[2] = g_poseDownTimer;

        // [CHOSEN, not recovered] Dive fire block: no firing until the body is down, from stand or crouch.
        // Set from predicted input, so the client and the server block the same shots. Getting up again
        // ends it; the retail get-up block takes over.
        if (pose != 2 && m_requestedPose == 2 && posecamera::blockDiveFire())
        {
            m_diveFireBlock = posecamera::proneDownSeconds(m_poseCamera.moveSpeed, m_poseCamera.moveX,
                                                           m_poseCamera.moveZ);
            m_tempDiveShotLogged = false;                       // [TEMP]
            // [TEMP] once per dive: prediction replay sets the block again many times
            if (tempfpposecam::on() && getOccupingPlayer() && !getOccupingPlayer()->getIsAIPlayer()
                && posecamera::now() - m_poseCamera.tempDiveAt > 0.5)
            {
                m_poseCamera.tempDiveAt = posecamera::now();
                tempfpposecam::write("dive block fromPose=%d seconds=%.2f speed=%.2f moveX=%.2f moveZ=%.2f mode=%s",
                                     static_cast<int>(pose), m_diveFireBlock, m_poseCamera.moveSpeed,
                                     m_poseCamera.moveX, m_poseCamera.moveZ,
                                     posecamera::headCurve() ? "curve" : "fixed");
            }
        }
        else if (m_requestedPose != 2)
            m_diveFireBlock = 0.0f;

        m_poseInputLatch |= 2;                               // latch the press
        return;
    }

    m_poseInputLatch &= ~2;                                  // prone released

    if (crouch)
    {
        if (!(m_poseInputLatch & 1))                         // the crouch press edge
        {
            m_poseInputLatch = (m_poseInputLatch & ~3) | 1;
            m_requestedPose = 1;
            m_diveFireBlock = 0.0f;         // [CHOSEN, not recovered] no longer going prone
        }
        if (m_pose == 2 && m_requestedPose == 1)             // prone -> crouch, same three timers
        {
            m_poseTimers[1] = g_poseUpTimerA;
            m_poseTimers[3] = g_poseUpTimerB;
            m_float3B4      = posecamera::getUpFireDelay(g_poseUpTimerC);   // [CHOSEN, not recovered]
        }
    }
    else
    {
        const bool wasCrouching = (m_pose == 1);
        m_poseInputLatch &= ~3;                              // both released
        if (wasCrouching)
            m_requestedPose = 0;                             // releasing crouch stands YOU UP
    }
}

// Applies facing relative to the vehicle seat, or in world space for an unparented soldier.
// Ragdolls retain their physics-driven transform.
void Soldier::updateTransformation()
{
    if (m_ragDoll)
        return;                                              // the ragdoll owns the transform

    // [CHOSEN, not recovered] A porthole occupant is placed behind the port, not by facing.
    if (const IPlayerControlObject* const porthole = getPortholeSeatOf(this))
    {
        setRelativeTransformation(
            getPortholeSoldierTransform(porthole, getPoseCameraPosition(1)));
        return;
    }

    Mat4 yaw = Mat4::getIdentity();
    setRotateYDeg(yaw, m_facingDegrees);                     // +0x1F0 [FRONTIER]

    IObject* vehicle = getUsedVehicle();
    if (vehicle)
    {
        IPlayerControlObjectTemplate* pcoTemplate =
            static_cast<IPlayerControlObjectTemplate*>(
                vehicle->getTemplate()->queryInterface(IID_IPlayerControlObjectTemplate));
        if (pcoTemplate)
        {
            Mat4 seated = Mat4::getIdentity();
            seated.mult(yaw, pcoTemplate->getSeatTransformation());       // +0xE8
            setRelativeTransformation(seated);
        }
        // no else - a vehicle without a PCO template silently does nothing
    }
    else if (!getParent())
    {
        const Vec3& here = getAbsolutePosition();
        yaw.m[12] = here.x;                                  // keep the position, replace the rotation
        yaw.m[13] = here.y;
        yaw.m[14] = here.z;
        setAbsoluteTransformation(yaw);
    }
    // no else - a parented soldier not in a vehicle silently does nothing
}


// Smooths movement input and blends speed across pose changes.
// Ground movement sets surface velocity; airborne steering cannot increase horizontal speed.
// Requires response physics and suppresses strafing while sprinting or swimming.
void Soldier::updateSoldierSpeed(bool inAir, float forwardInput, const Vec3& forwardAxis,
                                 float strafeInput, const Vec3& strafeAxis, float dt)
{
#if DEDICATED && !defined(_MSC_VER)
    using namespace bf2x87;
    // ELF 081AE980..081AEE87. The pose blend and grounded speed stay live;
    // the airborne node query spills speed before making the virtual call.
    if (getIsSprinting() || m_isSwimming) strafeInput=0;
    Real speed=wide(getSoldierSpeed(7));
    if (greater(wide(m_poseChangeDuration),wide(m_poseChangeProgress))) {
        const Real progress=add(wide(m_poseChangeProgress),wide(dt));
        speed=soldier_arithmetic::poseSpeed(store(speed),m_soldierSpeed,progress,m_poseChangeDuration,m_poseChangeProgress);
    }
    float jumpSpeed=0;
    if (inAir && m_float274<0 && m_float278>0) {
        speed=mul(mul(wide(m_float278),wide(0.5f)),wide(g_jumpSpeedFactor));
        jumpSpeed=store(speed);
    }
    // [CHOSEN, not recovered] the rates are per 30 Hz tick (see the other arm); identity at 30 Hz
    const float fRate=tickrate::perTickBlend(forwardInput==0 ? g_inputReleaseRate : g_inputPressRate);
    m_smoothedForward=store(soldier_arithmetic::smoothedInput(forwardInput,m_smoothedForward,fRate));
    if (less(bf2x87::abs(wide(m_smoothedForward)),wide(0.001f))) m_smoothedForward=0;
    const float sRate=tickrate::perTickBlend(strafeInput==0 ? g_inputReleaseRate : g_inputPressRate);
    const Real strafe=soldier_arithmetic::smoothedInput(strafeInput,m_smoothedStrafe,sRate);
    m_smoothedStrafe=store(strafe);
    if (less(bf2x87::abs(strafe),wide(0.001f))) m_smoothedStrafe=0;
    Vec3 dir=soldier_arithmetic::direction(forwardAxis,m_smoothedForward,strafeAxis,m_smoothedStrafe);
    const Real directionSq=add(mul(wide(m_smoothedForward),wide(m_smoothedForward)),
        mul(wide(m_smoothedStrafe),wide(m_smoothedStrafe)));
    Real mag=squareRoot(directionSq);
    if (isNaN(mag)) {
        // ELF 081AEE30..081AEE4A spills speed across the SQRTF fallback.
        speed=wide(store(speed));
        mag=wide(::sqrtf(store(directionSq)));
    }
    if (greater(mag,wide(1))) {
        const Real inverse=div(wide(1),mag);
        dir.x=store(mul(wide(dir.x),inverse)); dir.y=store(mul(wide(dir.y),inverse)); dir.z=store(mul(wide(dir.z),inverse));
    }
    SoldierResponsePhysics* response=soldierResponsePhysics(this);
    if (!response) abort();
    if (inAir) {
        if (m_float274<0 && m_float278>0) {
            const float savedSpeed=store(speed);
            PointPhysicsNode* node=soldierPhysicsNode(this);
            const Vec3 before=node->getPositionalSpeed();
            const float beforeHoriz=store(drag_arithmetic::root(add(add(mul(wide(before.z),wide(before.z)),wide(0)),
                mul(wide(before.x),wide(before.x)))));
            const float steerScale=tickrate::retailTickScale();   // [CHOSEN] per-tick steering, 1.0f at 30 Hz
            Vec3 added{store(mul(mul(mul(wide(dir.x),wide(savedSpeed)),wide(g_speedToVelocity)),wide(steerScale))),
                store(mul(mul(wide(0),wide(savedSpeed)),wide(g_speedToVelocity))),
                store(mul(mul(mul(wide(dir.z),wide(savedSpeed)),wide(g_speedToVelocity)),wide(steerScale)))};
            node->addPositionalSpeed(added);
            const Vec3 after=node->getPositionalSpeed();
            const Real afterHoriz=drag_arithmetic::root(add(add(mul(wide(after.z),wide(after.z)),wide(0)),
                mul(wide(after.x),wide(after.x))));
            if (beforeHoriz>jumpSpeed && greater(afterHoriz,wide(beforeHoriz))) {
                const Real k=div(wide(beforeHoriz),afterHoriz);
                const Vec3 capped{store(mul(wide(after.x),k)),before.y,store(mul(wide(after.z),k))};
                node->setPositionalSpeed(capped);
            }
        }
    } else {
        const Vec3 surface{store(mul(mul(wide(dir.x),speed),wide(g_speedToVelocity))),
            store(mul(mul(wide(dir.y),speed),wide(g_speedToVelocity))),
            store(mul(mul(wide(dir.z),speed),wide(g_speedToVelocity)))};
        response->setSurfacePositionalSpeed(surface);
    }
#else
    if (getIsSprinting() || m_isSwimming)
        strafeInput = 0.0f;                                  // no strafing while sprinting/swimming

    float speed = getSoldierSpeed(7);

    // ease from the outgoing pose's speed to the incoming one
    if (m_poseChangeDuration > m_poseChangeProgress)
    {
        const float from = m_soldierSpeed;
        m_poseChangeProgress += dt;
        speed = (speed - from) * m_poseChangeProgress / m_poseChangeDuration + from;
    }

    float jumpSpeed = 0.0f;
    if (inAir && m_float274 < 0.0f && m_float278 > 0.0f)
    {
        jumpSpeed = m_float278 * 0.5f * g_jumpSpeedFactor;
        speed = jumpSpeed;
    }

    // two rates: one to press, one to release
    // [CHOSEN, not recovered] Retail (Soldier::updateSoldierSpeed, PE 0x5A7C50; the press/release
    // rate read at 0x5A7D4B) applies phy-soldier-acceleration / phy-soldier-deceleration once per
    // tick with no dt, so the cvars mean "per 30 Hz tick". tickrate::perTickBlend keeps the same
    // ramp per second at other tick rates (identity at 30 Hz); the cvars stay the tuning knobs.
    const float fRate = tickrate::perTickBlend((forwardInput == 0.0f) ? g_inputReleaseRate : g_inputPressRate);
    m_smoothedForward += fRate * (forwardInput - m_smoothedForward);
    if (fabsf(m_smoothedForward) < 0.001f)
        m_smoothedForward = 0.0f;

    const float sRate = tickrate::perTickBlend((strafeInput == 0.0f) ? g_inputReleaseRate : g_inputPressRate);
    m_smoothedStrafe += sRate * (strafeInput - m_smoothedStrafe);
    if (fabsf(m_smoothedStrafe) < 0.001f)
        m_smoothedStrafe = 0.0f;

    // combine, then clamp the combined direction to unit length
    Vec3 dir;
    dir.x = forwardAxis.x * m_smoothedForward + strafeAxis.x * m_smoothedStrafe;
    dir.y = forwardAxis.y * m_smoothedForward + strafeAxis.y * m_smoothedStrafe;
    dir.z = forwardAxis.z * m_smoothedForward + strafeAxis.z * m_smoothedStrafe;

    const float mag = sqrtf(m_smoothedForward * m_smoothedForward
                          + m_smoothedStrafe  * m_smoothedStrafe);
    if (mag > 1.0f)
    {
        const float inv = 1.0f / mag;
        dir.x *= inv; dir.y *= inv; dir.z *= inv;
    }

    SoldierResponsePhysics* response = soldierResponsePhysics(this);      // Soldier +0x48
    if (!response)
        abort();                                             // dice's

    if (inAir)
    {
        if (m_float274 < 0.0f && m_float278 > 0.0f)
        {
            PointPhysicsNode* node = soldierPhysicsNode(this);            // Object +0x44

            const Vec3 before = node->getPositionalSpeed();
            const float beforeHoriz = sqrtf(before.x * before.x + before.z * before.z);

            // [CHOSEN, not recovered] retail (PE 0x5A7C50) adds this steering velocity once per tick
            // with no dt; tickrate::retailTickScale (1.0f at 30 Hz) keeps the steering per second.
            const float steerScale = tickrate::retailTickScale();
            Vec3 add;
            add.x = dir.x * speed * g_speedToVelocity * steerScale;
            add.y = 0.0f;                                    // the vertical is left to gravity
            add.z = dir.z * speed * g_speedToVelocity * steerScale;
            node->addPositionalSpeed(add);

            const Vec3 after = node->getPositionalSpeed();
            const float afterHoriz = sqrtf(after.x * after.x + after.z * after.z);

            // steer, DO NOT accelerate: if the horizontal speed grew, scale it back to what it was.
            if (beforeHoriz > jumpSpeed && afterHoriz > beforeHoriz)
            {
                const float k = beforeHoriz / afterHoriz;
                Vec3 capped;
                capped.x = after.x * k;
                capped.y = before.y;                         // the fall is carried through untouched
                capped.z = after.z * k;
                node->setPositionalSpeed(capped);
            }
        }
    }
    else
    {
        // on the ground the velocity is a surface speed - which is what rides moving platforms.
        Vec3 surface;
        surface.x = dir.x * speed * g_speedToVelocity;
        surface.y = dir.y * speed * g_speedToVelocity;
        surface.z = dir.z * speed * g_speedToVelocity;
        response->setSurfacePositionalSpeed(surface);        // slot +0x88
    }
#endif
}

// Blends the camera toward the pose's eye height and applies clamped look angles.
// Parented soldiers use the seated pose; ragdolls are skipped. Requires a camera.
void Soldier::updateCameraTransformation()
{
    if (m_ragDoll)
        return;                                              // the ragdoll owns the view

    // clamp the persistent angles to the global pair
    if (m_lookLeftRightAngle < -g_lookAngleLimits[0])      m_lookLeftRightAngle = -g_lookAngleLimits[0];
    else if (m_lookLeftRightAngle > g_lookAngleLimits[0])  m_lookLeftRightAngle =  g_lookAngleLimits[0];

    if (m_lookUpDownAngle < -g_lookAngleLimits[1])         m_lookUpDownAngle = -g_lookAngleLimits[1];
    else if (m_lookUpDownAngle > g_lookAngleLimits[1])     m_lookUpDownAngle =  g_lookAngleLimits[1];

    // [CHOSEN, not recovered] A porthole seat also limits both angles to the port camera's range.
    Vec3 portMin, portMax;
    const IPlayerControlObject* const porthole = getPortholeSeatOf(this);
    const bool portLimited = porthole && getPortholeLookLimits(porthole, portMin, portMax);
    if (portLimited)
    {
        m_lookLeftRightAngle = std::max(portMin.x, std::min(portMax.x, m_lookLeftRightAngle));
        m_lookUpDownAngle = std::max(portMin.y, std::min(portMax.y, m_lookUpDownAngle));
    }

    // the per-tick deltas ride on top of the stored angles
    float yaw   = m_cameraYaw + m_lookLeftRightAngle;                    // +0x210
#if DEDICATED && !defined(_MSC_VER)
    auto livePitch=bf2x87::add(bf2x87::wide(m_lookUpDownAngle),bf2x87::wide(m_cameraPitch));
    if (bf2x87::greater(bf2x87::wide(-g_lookAngleLimits[1]),livePitch)) livePitch=bf2x87::wide(-g_lookAngleLimits[1]);
    else if (bf2x87::greater(livePitch,bf2x87::wide(g_lookAngleLimits[1]))) livePitch=bf2x87::wide(g_lookAngleLimits[1]);
    const float pitch=bf2x87::store(livePitch);
#else
    float pitch = m_lookUpDownAngle + m_cameraPitch;                     // +0x208
    if (pitch < -g_lookAngleLimits[1])     pitch = -g_lookAngleLimits[1];
    else if (pitch > g_lookAngleLimits[1]) pitch =  g_lookAngleLimits[1];
#endif

    if (portLimited)                    // [CHOSEN, not recovered] recoil stays inside it too
    {
        yaw = std::max(portMin.x, std::min(portMax.x, yaw));
        pitch = std::max(portMin.y, std::min(portMax.y, pitch));
    }

    // a ridden vehicle keeps the yaw inside its own limits
    IObject* vehicle = portLimited ? 0 : getUsedVehicle();
    if (vehicle)
    {
        IPlayerControlObjectTemplate* pcoTemplate =
            static_cast<IPlayerControlObjectTemplate*>(
                vehicle->getTemplate()->queryInterface(IID_IPlayerControlObjectTemplate));
        if (pcoTemplate)
        {
            const float vehicleYawMin = pcoTemplate->getSeatLeftRotationLimit();   // +0xB8
            const float vehicleYawMax = pcoTemplate->getSeatRightRotationLimit();  // +0xC0

            const float lim = g_lookAngleLimits[0];
#if DEDICATED && !defined(_MSC_VER)
            // ELF 081AA7A3..081AA824 retains over for both the facing test and correction.
            if (yaw>lim) {
                const auto over=bf2x87::sub(bf2x87::wide(yaw),bf2x87::wide(lim));
                if (bf2x87::greater(bf2x87::add(over,bf2x87::wide(m_facingDegrees)),bf2x87::wide(vehicleYawMax)))
                    yaw=bf2x87::store(bf2x87::sub(bf2x87::wide(yaw),over));
            } else if (yaw < -lim) {
                const auto over=bf2x87::add(bf2x87::wide(lim),bf2x87::wide(yaw));
                if (bf2x87::greater(bf2x87::wide(vehicleYawMin),bf2x87::add(over,bf2x87::wide(m_facingDegrees))))
                    yaw=bf2x87::store(bf2x87::sub(bf2x87::wide(yaw),over));
            }
#else
            bool withinVehicle = true;
            float over = 0.0f;

            if (yaw > lim)
            {
                over = yaw - lim;
                withinVehicle = (over + m_facingDegrees <= vehicleYawMax);
            }
            else if (yaw < -lim)
            {
                over = lim + yaw;
                withinVehicle = (vehicleYawMin <= over + m_facingDegrees);
            }
            if (!withinVehicle)
                yaw -= over;
#endif
        }
    }

    ICameraObject* camera = getSoldierCamera();
    if (!camera)
        abort();                                             // dice's
    IObject* cameraObject = static_cast<IObject*>(camera->queryInterface(IID_IObject));

    // a parented soldier is treated as pose 1 whatever his real pose is
    const int pose = getParent() ? 1 : m_pose;

    Vec3 here = cameraObject->getRelativePosition();                     // slot 56
    // [CHOSEN, not recovered] bipod deploy: ease from the camera position without the pivot shift.
    IWeaponBipodComp* const bipod = findBipodComp(getActiveWeapon(0));
    if (bipod)
        bipod->removeEyeShift(here);

    Mat4 pitchM = Mat4::getIdentity();  setRotateXDeg(pitchM, pitch);
    Mat4 yawM   = Mat4::getIdentity();  setRotateYDeg(yawM,   yaw);
    Mat4 out    = Mat4::getIdentity();
    out.rotMult(pitchM, yawM);                               // rotation only - see the note above

    const float retailFollow = (pose == 1) ? g_cameraFollowCrouch
                             : (pose == 2) ? g_cameraFollowProne
                                           : g_cameraFollowDefault;
    // [CHOSEN, not recovered] camera-movement-speed-on-* is a per-tick blend factor tuned at 30 Hz;
    // away from 30 Hz it becomes 1 - (1 - f) ^ (30 / rate), so the eye moves as fast per second.
    const float follow = tickrate::isRetailRate()
        ? retailFollow
        : 1.0f - tickrate::perTickFactor(1.0f - retailFollow);

    // THE tree already HAD this accessor, and it carries dice's own guard: getPoseCameraPosition
    // aborts on pose > 3. Using it rather than indexing the template directly keeps that guard.
    const Vec3& target = getPoseCameraPosition(pose);      // SoldierTemplate +424 + 12 * pose

    // [CHOSEN, not recovered] Timed pose camera (PoseCameraTransition.h): on foot, a stand, crouch or
    // prone change moves the eye over a fixed time. Otherwise, and between changes, the retail ease.
    Vec3 eye;
    bool timed = false;

    // [TEMP] the pose camera log is for human soldiers (client: the own one).
    bool tempHuman = false;
    if (tempfpposecam::on() && getOccupingPlayer())
    {
#if DEDICATED
        tempHuman = !getOccupingPlayer()->getIsAIPlayer();
#else
        tempHuman = getOccupingPlayer() == playerManager->getLocalHumanPlayer();
#endif
    }
    if (tempHuman)                          // [TEMP] switch values: once per soldier and on every change
    {
        const posecamera::Settings& s = posecamera::settings();
        const int signature = (s.enabled ? 1 : 0) | (s.getUpCurve ? 2 : 0) | (s.headCurve ? 4 : 0)
                            | (s.blockDiveFire ? 8 : 0) | (static_cast<int>(s.proneSeconds * 100.0f) << 4)
                            | (static_cast<int>(s.crouchSeconds * 100.0f) << 16);
        if (signature != m_poseCamera.tempSettings)
        {
            m_poseCamera.tempSettings = signature;
            tempfpposecam::write("settings poseTransitionTime=%d prone=%.2f crouch=%.2f "
                                 "headCurve=%d blockFire=%d getUpCurve=%d",
                                 s.enabled ? 1 : 0, s.proneSeconds, s.crouchSeconds,
                                 s.headCurve ? 1 : 0, s.blockDiveFire ? 1 : 0, s.getUpCurve ? 1 : 0);
        }
    }

    if (posecamera::enabled() && !getParent() && pose >= 0 && pose <= 2)
    {
        const double time = posecamera::now();
        const double switchedBefore = m_poseCamera.switchedAt;      // [TEMP]
        const int poseBefore = m_poseCamera.hasCurrent ? m_poseCamera.current.pose : -1;   // [TEMP]
        timed = posecamera::update(m_poseCamera, pose, here, target, time, eye);

        // [TEMP] one start line per change that moves the eye, one end line when that change really ends
        // (prediction replay swaps the old pose in and out within one frame).
        if (tempHuman)
        {
            if (timed)
                ++m_poseCamera.tempCalls;
            if (m_poseCamera.switchedAt != switchedBefore && m_poseCamera.current.start == time
                && fabsf(target.y - here.y) > 0.05f)
            {
                m_poseCamera.tempStartedAt = time;
                m_poseCamera.tempCalls = 1;
                m_poseCamera.tempRunning = true;
                tempfpposecam::write("start from=%d to=%d eyeY=%.3f targetY=%.3f seconds=%.2f tickStep=%.3f mode=%s",
                                     poseBefore, pose, here.y, target.y, m_poseCamera.current.duration, follow,
                                     m_poseCamera.current.head.count > 0 ? "curve" : "fixed");
            }
            else if (m_poseCamera.tempRunning && m_poseCamera.current.start == m_poseCamera.tempStartedAt
                     && !(m_poseCamera.current.duration > 0.0f))
            {
                m_poseCamera.tempRunning = false;
                const double measured = time - m_poseCamera.current.start;
                const double callsPerSecond = measured > 0.0 ? m_poseCamera.tempCalls / measured : 0.0;
                tempfpposecam::write("end pose=%d eyeY=%.3f measured=%.3f calls=%d callsPerSecond=%.0f dtMs=%.2f mode=%s",
                                     pose, timed ? eye.y : here.y, measured, m_poseCamera.tempCalls,
                                     callsPerSecond, callsPerSecond > 0.0 ? 1000.0 / callsPerSecond : 0.0,
                                     m_poseCamera.current.head.count > 0 ? "curve" : "fixed");
            }
        }
    }
    else
        m_poseCamera.reset();

    if (timed)
    {
        out.m[12] = eye.x;
        out.m[13] = eye.y;
        out.m[14] = eye.z;
    }
    else
    {
        // ease the camera towards this pose's eye position
#if DEDICATED && !defined(_MSC_VER)
        out.m[12]=soldier_animation_arithmetic::blend(bf2x87::wide(target.x),here.x,bf2x87::wide(follow));
        out.m[13]=soldier_animation_arithmetic::blend(bf2x87::wide(target.y),here.y,bf2x87::wide(follow));
        out.m[14]=soldier_animation_arithmetic::blend(bf2x87::wide(target.z),here.z,bf2x87::wide(follow));
#else
        out.m[12] = here.x + (target.x - here.x) * follow;
        out.m[13] = here.y + (target.y - here.y) * follow;
        out.m[14] = here.z + (target.z - here.z) * follow;
#endif
    }

    // [CHOSEN, not recovered] A porthole occupant aims about a pivot in the port, ahead of the
    // straight-ahead eye: the eye goes back from the pivot along the view direction. The weapon
    // stays centred on the port and every shot passes through the pivot.
    if (porthole)
    {
        const DefaultPortholeCompTemplate* const held =
            getPortholeComp(getWeaponFromIndex(m_activeItemIndex));
        const float pivot = held ? held->getPivotDistance() : 0.0f;
        out.m[12] = target.x - pivot * out.m[8];
        out.m[13] = target.y - pivot * out.m[9];
        out.m[14] = target.z + pivot - pivot * out.m[10];
    }
    // [CHOSEN, not recovered] bipod deploy: a deployed weapon turns the eye about a pivot ahead.
    if (bipod)
        bipod->applyEyeShift(m_facingDegrees, this, out);

    cameraObject->setRelativeTransformation(out);            // slot 59
}


// Processes a copy of input for look, movement, stance and firing without modifying the caller's input.
// Destroyed bodies retain camera look updates. Active movement paths require camera, armor and physics components.
void Soldier::handlePlayerInput(IPlayer* player, const io::PlayerInput& input,
                                float dt, unsigned int flags)
{
    // 1. two decay timers, unless the caller asks for them to be held
    if (!(flags & 4u))
    {
#if DEDICATED && !defined(_MSC_VER)
        soldier_player_input_arithmetic::decay(m_float274,dt);
        soldier_player_input_arithmetic::decay(m_float278,dt);
#else
        if (m_float274 > 0.0f) { m_float274 -= dt; if (m_float274 <= 0.0f) m_float274 = -1.0f; }
        if (m_float278 > 0.0f) { m_float278 -= dt; if (m_float278 <= 0.0f) m_float278 = -1.0f; }
#endif
    }

    // 2. the delay gate: the entire rest of the tick is suppressed while it runs
    if (m_inputSuppressTimer > 0.0f)
    {
        m_inputSuppressTimer -= dt;
        return;
    }

    // 3. the per-tick camera deltas are cleared before anything can add to them
    IObject* parent = getParent();
    const bool parented = (parent != 0);                        // setnz
    m_cameraYaw   = 0.0f;                                    // +0x210
    m_cameraPitch = 0.0f;                                    // +0x208

    // 4. a parented soldier only steers if he actually has a hand weapon out
    if (parented && !hasHandWeaponActive())
        return;

    // 5. no camera aborts - the result is used with no second chance
    ICameraObject* camera = getSoldierCamera();
    if (!camera)
        abort();
    camera->queryInterface(IID_IObject);

    // 6. work on a copy; the caller's input is never touched
    io::PlayerInput filtered = input;

    // 7. the +0x399 latch drops as soon as the use key reads zero
    if (m_byte399 && mappedInput(filtered, io::PIUse) == 0.0f)
        m_byte399 = false;

    // 8. no armour component aborts
    ArmorGLComp* armor = objectArmorComp(this);
    if (!armor)
        abort();

    // Status 1 is destroyed: update camera look, then return.
    if (armor->getStatus() == 1)
    {
#if DEDICATED && !defined(_MSC_VER)
        // ELF 081A9C25..081A9D08: a destroyed body still accepts camera input.
        // X compares its stored product; Y compares its live product.
        using namespace bf2x87;
        Real x=mul(wide(mappedInput(filtered,io::PIMouseLookX)),wide(g_lookFactorX));
        Real y=mul(wide(mappedInput(filtered,io::PIMouseLookY)),wide(g_lookFactorY));
        if (greater(wide(0.001f),bf2x87::abs(wide(store(x))))) x=wide(0);
        if (greater(wide(0.001f),bf2x87::abs(y))) y=wide(0);
#else
        // BF2.exe 005AF525..005AF5CE: X spills before its deadzone and addition.
        float x=mappedInput(filtered,io::PIMouseLookX)*g_lookFactorX;
        float y=mappedInput(filtered,io::PIMouseLookY)*g_lookFactorY;
        if (std::fabs(x)<0.001f) x=0;
        if (std::fabs(y)<0.001f) y=0;
#endif
        m_yawDeltaThisTick=0;
        m_pitchDeltaThisTick=0;
        m_facingDegrees=0;
        m_float214=0;
#if DEDICATED && !defined(_MSC_VER)
        m_lookLeftRightAngle=store(add(x,wide(m_lookLeftRightAngle)));
        m_lookUpDownAngle=store(add(y,wide(m_lookUpDownAngle)));
#else
        m_lookLeftRightAngle+=x;
        m_lookUpDownAngle+=y;
#endif
        updateCameraTransformation();
        return;
    }

    // Forward input to registered child objects. Null list entries are invalid.
    for (std::list<IObject*>::iterator it = m_playerInputs.begin();
         it != m_playerInputs.end(); ++it)
    {
        IObject* child = *it;
        if (!child)
            abort();                                         // dice's - a NULL entry
        child->handlePlayerInput(player, input, dt, flags);
    }

    // 9. condition the action and movement axes
    float jumpAxis   = deadzoneAction(mappedInput(filtered, io::PIAction));    // bit 9
    float proneAxis  = deadzoneAction(mappedInput(filtered, io::PILie));       // bit 37
#if DEDICATED && !defined(_MSC_VER)
    float forwardAxis=soldier_player_input_arithmetic::axis(mappedInput(filtered,io::PIThrottle));
    float strafeAxis=soldier_player_input_arithmetic::axis(mappedInput(filtered,io::PIYaw));
#else
    float forwardAxis = conditionAxis(mappedInput(filtered, io::PIThrottle));  // bit 3
    float strafeAxis  = conditionAxis(mappedInput(filtered, io::PIYaw));       // bit 0
#endif

    // A ONE-shot third-scaling: while +0x314 is set the forward axis is divided by three, and the
    // flag is cleared - so it costs exactly one tick and then stops.
    if (m_thirdSpeedOnce)
    {
        forwardAxis /= 3.0f;
        m_thirdSpeedOnce = false;
    }

    // Retail suppresses the jump intent while the post-prone timer is armed or while the previous
    // tick still says we are swimming. This happens before the pose check: a prone Action press is
    // retained as an intent for the get-up arm below, but its physical jump axis is cleared.
    if (m_poseTimers[1] > 0.0f)
        jumpAxis = 0.0f;
    if (m_isSwimming)
        jumpAxis = 0.0f;

    bool wantsJump  = false;
    bool wantsProne = false;
    if (jumpAxis != 0.0f)
    {
        wantsJump = true;
        if (m_pose)                                          // only a standing soldier jumps
            jumpAxis = 0.0f;
    }
    if (proneAxis != 0.0f)
        wantsProne = true;

    // A parented soldier has no on-foot movement - every axis and both intents are dropped.
    if (parented)
    {
        wantsJump = false;
        wantsProne = false;
        strafeAxis = 0.0f;
        forwardAxis = 0.0f;
        jumpAxis = 0.0f;
    }
    // [CHOSEN, not recovered] bipod deploy, experimental lock: a deployed weapon holds the soldier
    // in place; jump, prone, crouch or the aim press still lift it.
    else if (IWeaponBipodComp* const bipod = findBipodComp(getActiveWeapon(0)))
    {
        if (bipod->locksMovement(WorldPref::getTickCount()))
        {
            strafeAxis = 0.0f;
            forwardAxis = 0.0f;
        }
        // Only WASD and prone lift a deployed bipod: the jump key does nothing (jumpSprintLifts 0).
        if (bipod->holdsJump(WorldPref::getTickCount()))
        {
            wantsJump = false;
            jumpAxis = 0.0f;
        }
    }

    // 10. mouse scaling, then recoil
    // Mouse axes do not use conditionAxis: no clamp and no sign-preserving square. The ELF
    // multiplies each raw mapped axis by its live factor, then applies only this deadzone.
    float lookX = mappedInput(filtered, io::PIMouseLookX) * g_lookFactorX;
    float lookY = mappedInput(filtered, io::PIMouseLookY) * g_lookFactorY;
    if (std::fabs(lookX) < 0.001f) lookX = 0.0f;
    if (std::fabs(lookY) < 0.001f) lookY = 0.0f;

    // An occupied body additionally gets the FOV and active-weapon mouse-speed modifier. Retail
    // tests the occupant here even though getMouseSpeedMod repeats that lookup internally.
    if (getOccupingPlayer())
    {
        const float mouseSpeedMod = getMouseSpeedMod();
#if DEDICATED && !defined(_MSC_VER)
        lookX=bf2x87::store(bf2x87::mul(bf2x87::wide(lookX),bf2x87::wide(mouseSpeedMod)));
        lookY=bf2x87::store(bf2x87::mul(bf2x87::wide(lookY),bf2x87::wide(mouseSpeedMod)));
#else
        lookX *= mouseSpeedMod;
        lookY *= mouseSpeedMod;
#endif
    }

    // [CHOSEN, not recovered] A human's look axis holds the mouse counts of one tick, so the per-tick
    // turn follows the tick length by itself. A bot writes its aim as a held level every AI update
    // (ai::mouseControlLookAtDirection), and the AI updates every tick, so off 30 Hz a bot turned
    // rate / 30 times as fast as at 30 Hz. Its look is scaled by 30 / rate, so a bot turns as fast per
    // second as at 30 Hz while it still thinks at the full rate. Exactly retail at 30 Hz.
    if (IPlayer* const lookPlayer = getOccupingPlayer())
    {
        if (lookPlayer->getIsAIPlayer())
        {
            // openbf2.sv.bot.lookTurnFollowsTickrate 1 leaves the look unscaled (a bot turns rate / 30 times as fast).
            const float rawLookX = lookX;                                       // [TEMP] BF2_LOG_BOTAIM
            const float rawLookY = lookY;                                       // [TEMP] BF2_LOG_BOTAIM
            if (!tickrate::isRetailRate() && !bot_skill_settings::lookTurnFollows())
            {
                const float botLookScale = tickrate::retailTickScale();
                lookX *= botLookScale;
                lookY *= botLookScale;
            }
            if (tempbotaim::enabled())                                          // [TEMP] BF2_LOG_BOTAIM
                tempbotaim::line(this, lookPlayer->getName().c_str(), rawLookX, rawLookY,
                                 tickrate::retailTickScale(), lookX, lookY);
        }
    }

#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x081A8F81..0x081A8FD0: yaw spills across pitch query;
    // pitch's FSTS copy does not narrow the following angle addition.
    float yawDelta;
    bf2x87::Real pitchDeltaRegister;
    {
        // [CHOSEN, not recovered] openbf2.sv.recoil.*: this is the read that turns the aim.
        const recoil_settings::AimReadScope aimRead;
        temprecoilkick::replayedTick() = (flags & 4u) != 0;      // [TEMP] BF2_LOG_RECOILKICK
        yawDelta=bf2x87::store(bf2x87::add(getRecoilExtended(false),bf2x87::wide(lookX)));
        pitchDeltaRegister=bf2x87::add(getRecoilExtended(true),bf2x87::wide(lookY));
    }
    float pitchDelta=bf2x87::store(pitchDeltaRegister);
#else
    float yawRecoil;
    float pitchRecoil;
    {
        // [CHOSEN, not recovered] openbf2.sv.recoil.*: this is the read that turns the aim.
        const recoil_settings::AimReadScope aimRead;
        temprecoilkick::replayedTick() = (flags & 4u) != 0;      // [TEMP] BF2_LOG_RECOILKICK
        yawRecoil = getYawRecoil();
        pitchRecoil = getPitchRecoil();
    }
    float yawDelta   = yawRecoil   + lookX;
    float pitchDelta = pitchRecoil + lookY;
#endif
    // [CHOSEN, not recovered] bipod deploy: a deployed weapon keeps the aim inside its arc. Also
    // applies to replayed ticks, which fall inside the stored deploy interval.
    if (!parented)
    {
        if (IWeaponBipodComp* const bipod = findBipodComp(getActiveWeapon(0)))
        {
            bipod->limitLook(WorldPref::getTickCount(), m_facingDegrees + m_lookLeftRightAngle,
                             m_lookUpDownAngle, yawDelta, pitchDelta);
        }
    }
    // BF2.exe 0x5AE335..0x5AE72B (ledger N2 17b) feeds the Falcon's "Recoil" force here; it needs a
    // device (archived, Code/Archive/NovintFalcon).
    m_pitchDeltaThisTick = pitchDelta;                                // +0x298
    m_yawDeltaThisTick = yawDelta;                                    // +0x294
    // [CHOSEN, not recovered] Free aim: how much of this live tick's turn was recoil or added look
    // input (Core/FreeAimSources.h). Reads only; the aim is unchanged.
    if ((flags & 4u) == 0 && getOccupingPlayer()
        && getOccupingPlayer() == playerManager->getLocalHumanPlayer())
    {
        freeaim_sources::noteLook(WorldPref::getTickCount(), lookX, lookY,
                                  mappedInput(filtered, io::PIMouseLookX),
                                  mappedInput(filtered, io::PIMouseLookY),
                                  yawDelta - lookX, pitchDelta - lookY);
    }
#if DEDICATED && !defined(_MSC_VER)
    m_lookUpDownAngle=bf2x87::store(bf2x87::add(pitchDeltaRegister,bf2x87::wide(m_lookUpDownAngle)));
#else
    m_lookUpDownAngle += pitchDelta;
#endif
#if !defined(_WIN32)
    {
        // [TEMP] BF2_LOOK_TRACE=1: per-call pitch inputs (sustained-fire view climb diagnosis).
        // [RETIRE-WHEN: view-climb-diagnosed]
        static const bool lookTrace = std::getenv("BF2_LOOK_TRACE") != 0;
        if (lookTrace && getOccupingPlayer() && (pitchDelta != 0.0f || yawDelta != 0.0f))
        {
            std::fprintf(stderr, "[LOOK] tick=%d flags=%u lookY=%.4f recoilP=%.4f lookX=%.4f recoilY=%.4f -> upDown=%.3f camPitch=%.3f\n",
                         (int) WorldPref::getTickCount(), flags, (double) lookY, (double) (pitchDelta - lookY),
                         (double) lookX, (double) (yawDelta - lookX), (double) m_lookUpDownAngle, (double) m_cameraPitch);
            std::fflush(stderr);
        }
    }
#endif

    // 11. the yaw pipeline
    // the vehicle's own yaw limits, if he is riding one
    float vehicleYawMin = -9999.0f;
    float vehicleYawMax =  9999.0f;
    IObject* vehicle = getUsedVehicle();
    if (vehicle)
    {
        IPlayerControlObjectTemplate* pcoTemplate =
            static_cast<IPlayerControlObjectTemplate*>(
                vehicle->getTemplate()->queryInterface(IID_IPlayerControlObjectTemplate));
        if (pcoTemplate)
        {
            vehicleYawMin = pcoTemplate->getSeatLeftRotationLimit();   // +0xB8
            vehicleYawMax = pcoTemplate->getSeatRightRotationLimit(); // +0xC0
        }
    }

    float appliedYaw = yawDelta;
    const float lookLimit = g_lookAngleLimits[0];
    const float lookBefore = m_lookLeftRightAngle;           // [CHOSEN, not recovered] porthole

    // Moving drives the body immediately and transfers an existing stationary side-look into the
    // restoration accumulator. Stationary input moves only the camera until the side limit is met.
    if (std::fabs(forwardAxis) > 0.01f)
    {
        if (m_lookLeftRightAngle != 0.0f)
            m_float214 = m_lookLeftRightAngle;
    }
    else
    {
#if DEDICATED && !defined(_MSC_VER)
        // ELF 081A9B05..081A9B7C: FSTS publishes the side look, but both
        // limit tests and the pending-turn assignment retain its live value.
        const auto side=bf2x87::add(bf2x87::wide(yawDelta),bf2x87::wide(m_lookLeftRightAngle));
        m_lookLeftRightAngle=bf2x87::store(side);
        if (bf2x87::greaterEqual(side,bf2x87::wide(lookLimit))) {
            if (vehicle) m_lookLeftRightAngle=lookLimit;
            else m_float214=bf2x87::store(side);
        } else if (bf2x87::greaterEqual(-bf2x87::wide(lookLimit),side)) {
            if (vehicle) m_lookLeftRightAngle=-lookLimit;
            else m_float214=bf2x87::store(side);
        } else appliedYaw=0;
#else
        m_lookLeftRightAngle += yawDelta;
        if (m_lookLeftRightAngle >= lookLimit)
        {
            if (vehicle)
                m_lookLeftRightAngle = lookLimit;
            else
                m_float214 = m_lookLeftRightAngle;
        }
        else if (m_lookLeftRightAngle <= -lookLimit)
        {
            if (vehicle)
                m_lookLeftRightAngle = -lookLimit;
            else
                m_float214 = m_lookLeftRightAngle;
        }
        else
        {
            appliedYaw = 0.0f;
        }
#endif
    }

    // PAY OUT THE pending turn AT A capped rate. The strict positive magnitude test also
    // preserves the retail NaN skip.
    if (std::fabs(m_float214) > 0.0f)
    {
#if DEDICATED && !defined(_MSC_VER)
        // ELF 081A9088..081A90DB: keep the rate product and selected step live.
        using namespace bf2x87;
        const Real pending=wide(m_float214);
        const Real requested=mul(greater(pending,wide(0)) ? wide(1) : wide(-1),wide(g_maxTurnRatePerTick));
        const Real step=greater(requested,wide(0))
            ? (!greater(requested,pending) ? requested : pending)
            : (greater(requested,pending) ? requested : pending);
        m_float214=store(sub(pending,step));
        m_lookLeftRightAngle=store(sub(wide(m_lookLeftRightAngle),step));
        appliedYaw=store(add(step,wide(appliedYaw)));
#else
        const float sign = (m_float214 > 0.0f) ? 1.0f : -1.0f;
        const float requestedStep = sign * g_maxTurnRatePerTick;
        // never overshoot what is pending. The sign test is deliberately on the requested
        // step, preserving retail's odd zero-rate arm (it pays a positive pending turn in full).
        const float step = requestedStep > 0.0f
                               ? std::min(requestedStep, m_float214)
                               : std::max(requestedStep, m_float214);

        m_float214           -= step;
        m_lookLeftRightAngle -= step;
        appliedYaw           += step;
#endif
    }

    // the facing angle Soldier::enter seeds - advanced, wrapped, then clamped to the vehicle
#if DEDICATED && !defined(_MSC_VER)
    m_facingDegrees=soldier_player_input_arithmetic::facing(m_facingDegrees,appliedYaw,vehicleYawMin,vehicleYawMax);
#else
    m_facingDegrees += appliedYaw;                           // +0x1F0
    while (m_facingDegrees >=  360.0f) m_facingDegrees -= 360.0f;
    while (m_facingDegrees <= -360.0f) m_facingDegrees += 360.0f;

    if (m_facingDegrees < vehicleYawMin)      m_facingDegrees = vehicleYawMin;
    else if (m_facingDegrees > vehicleYawMax) m_facingDegrees = vehicleYawMax;
#endif

    // [CHOSEN, not recovered] In a porthole seat the body is fixed to the port and the camera
    // takes all of the yaw; updateCameraTransformation limits it.
    if (getPortholeSeatOf(this))
    {
        m_lookLeftRightAngle = lookBefore + yawDelta;
        m_float214 = 0.0f;
        m_facingDegrees = 0.0f;
    }

    updateCameraTransformation();

    // 12. movement and pose
    if (parented)
    {
        // A seated soldier does not run on-foot physics, but retail still reconciles a pending pose
        // and then reaches the common transformation and weapon-deviation tail below.
        m_isSwimming = false;
        if (m_pose != m_requestedPose)
            executePoseChange();
    }
    else
    {
        PointPhysicsNode* node = soldierPhysicsNode(this);
        SoldierResponsePhysics* response = soldierResponsePhysics(this);
        if (!node)
            abort();                                         // dice's

        // the swim state is the response physics' answer, not the soldier's own idea
        // ELF 081A91BB; client PE 005AE98E; dedicated PE 00551841.
        m_isSwimming=response->m_isFloating; // The response is required here.
        if (m_isSwimming && m_pose != SoldierPose_Swim)
        {
            m_requestedPose = SoldierPose_Swim;
            executePoseChange();
        }
        else if (!m_isSwimming &&
                 (m_pose == SoldierPose_Swim || m_requestedPose == SoldierPose_Swim))
        {
            m_requestedPose = SoldierPose_Stand;
            executePoseChange();
        }

        // Retail reads the current velocity before asking for the movement matrix. The jump arm
        // below projects this value independently onto the matrix's forward and strafe axes.
        const Vec3& currentSpeed = node->getPositionalSpeed();

        // the two movement axes come out of the movement matrix, flattened and normalised
        const Mat4& move = getMovementMatrix();
#if DEDICATED && !defined(_MSC_VER)
        Vec3 forwardDir=soldier_player_input_arithmetic::flattened(move.m[8],move.m[10],false);
        Vec3 strafeDir=soldier_player_input_arithmetic::flattened(move.m[0],move.m[2],true);
#else
        Vec3 forwardDir = normalisedXZ(move.m[8], move.m[10]);
        Vec3 strafeDir  = normalisedXZ(move.m[0], move.m[2]);
#endif

        updateSpeedState();

        const bool hasGroundUnderFoot = response && response->m_byteFA; // retail +0xFA
        if (hasGroundUnderFoot && jumpAxis != 0.0f)
        {
            // THE retail jump impulse. It arms all three post-jump delays first, then preserves
            // only the current horizontal velocity projected onto the soldier's two movement axes.
            m_fireDelayAfterJump = g_fireDelayAfterJump;
            m_poseTimers[0]      = g_proneDelayAfterJump;
            m_poseTimers[4]      = g_sprintRechargeDelayAfterJump;
            m_float278           = 2.0f;
            if (response->m_feetContactNormal.y < 0.80000001f) // retail +0xC8
                m_float274 = 0.5f;

#if DEDICATED && !defined(_MSC_VER)
            auto jump=soldier_player_input_arithmetic::jump(currentSpeed,forwardDir,strafeDir,g_jumpLengthFactor);
            const float speed=getSoldierSpeed(7);
            soldier_player_input_arithmetic::clipJump(jump,speed,g_jumpLengthFactor);
            Vec3 jumpVelocity=jump.velocity;
            jumpVelocity.y=bf2x87::store(bf2x87::mul(bf2x87::wide(6),bf2x87::wide(g_jumpFactor)));
#else
            const float alongForward =
                (currentSpeed.x * forwardDir.x + currentSpeed.y * forwardDir.y
                 + currentSpeed.z * forwardDir.z) * g_jumpLengthFactor;
            const float alongStrafe =
                (currentSpeed.x * strafeDir.x + currentSpeed.y * strafeDir.y
                 + currentSpeed.z * strafeDir.z) * g_jumpLengthFactor;

            Vec3 jumpVelocity;
            jumpVelocity.x = forwardDir.x * alongForward + strafeDir.x * alongStrafe;
            jumpVelocity.y = forwardDir.y * alongForward + strafeDir.y * alongStrafe;
            jumpVelocity.z = forwardDir.z * alongForward + strafeDir.z * alongStrafe;

            const float jumpLength = sqrtf(jumpVelocity.x * jumpVelocity.x
                                         + jumpVelocity.y * jumpVelocity.y
                                         + jumpVelocity.z * jumpVelocity.z);
            const float maxJumpLength = getSoldierSpeed(7) * g_jumpLengthFactor;
            if (jumpLength > maxJumpLength)
            {
                const float scale = maxJumpLength / jumpLength;
                jumpVelocity.x *= scale;
                jumpVelocity.y *= scale;
                jumpVelocity.z *= scale;
            }

            jumpVelocity.y = 6.0f * g_jumpFactor;
#endif
            node->setLocalLinearSpeed(Vec3::getZero());
            node->setPositionalAcceleration(jumpVelocity);
            node->setPositionalSpeed(jumpVelocity);

#if DEDICATED && !defined(_MSC_VER)
            auto remaining=bf2x87::sub(bf2x87::wide(m_sprintState.m_stamina),bf2x87::wide(m_soldierTemplate->m_sprintLossAtJump));
            if (!bf2x87::greater(remaining,bf2x87::wide(0))) remaining=bf2x87::wide(0);
            const float stamina=bf2x87::store(remaining);
#else
            float stamina = m_sprintState.m_stamina - m_soldierTemplate->m_sprintLossAtJump;
            if (stamina <= 0.0f)
                stamina = 0.0f;
#endif
            m_sprintState.setStamina(stamina);
        }

        // Grounded and swimming motion is a response-physics surface speed. Unsupported motion
        // uses the in-air steering arm. Skydiving is a third, distinct acceleration path.
        if ((response && response->m_byteFA) || m_isSwimming)
        {
            updateSoldierSpeed(false, forwardAxis, forwardDir,
                               strafeAxis, strafeDir, dt);
        }
        else if (m_isSkyDiving)
        {
            Vec3 skydiveDirection;
            skydiveDirection.x = move.m[8];
            skydiveDirection.y = move.m[9];
            skydiveDirection.z = move.m[10];
            if (skydiveDirection.y > 0.0f)
#if DEDICATED && !defined(_MSC_VER)
                skydiveDirection=soldier_player_input_arithmetic::flattened(skydiveDirection.x,skydiveDirection.z,true);
#else
                skydiveDirection = normalisedXZ(skydiveDirection.x, skydiveDirection.z);
#endif

            Vec3 acceleration;
            acceleration.x = skydiveDirection.x * g_skydiveSpeed;
            acceleration.y = skydiveDirection.y * g_skydiveSpeed;
            acceleration.z = skydiveDirection.z * g_skydiveSpeed;
            node->addAccelerationAtRelativePosition(Vec3::getZero(), acceleration);
        }
        else
        {
            updateSoldierSpeed(true, forwardAxis, forwardDir,
                               strafeAxis, strafeDir, dt);
        }

        // the rotational speed is the applied yaw expressed per second
        Vec3 rotation;
        rotation.x = 0.0f;
        rotation.y = appliedYaw / dt;
        rotation.z = 0.0f;
        // SoldierPhysicsNode consumes only Y; typed dispatch preserves each platform's vtable ABI.
#if DEDICATED && !defined(_MSC_VER)
        soldierPhysicsNode(this)->setRotationalSpeed(rotation);
#else
        node->setRotationalSpeed(rotation);
#endif
        // BF2.exe 0x5AECE8..0x5AF3F6 (ledger N2 17b) feeds the Falcon's "CraftPhysics" forces here; they
        // need a device (archived, Code/Archive/NovintFalcon).

        // pose input, but only once the go-prone timer has expired
        bool proneReady = false;
        if (wantsJump && m_pose == SoldierPose_Prone
#if DEDICATED && !defined(_MSC_VER)
            && bf2x87::greaterEqual(bf2x87::wide(0),bf2x87::wide(m_poseTimers[2])))
#else
            && m_poseTimers[2] <= 0.0f)
#endif
        {
            proneReady = true;
            m_poseTimers[1] = g_poseUpTimerA;
            m_float3B4      = posecamera::getUpFireDelay(g_poseUpTimerC);   // [CHOSEN, not recovered]
        }
        const bool crouchHeld = (mappedInput(filtered, io::PICrouch) != 0.0f) || proneReady;
        // ELF 081A9772..081A97AA and PEs 005AF488..005AF4B1 /
        // 00551C3C..00551C65 read the mapped prone axis again, without a deadzone.
        updateSoldierPose(mappedInput(filtered,io::PILie)!=0.0f,crouchHeld);
    }

    // Common to both on-foot and parented paths in ELF 0x81A97AF onward.
    updateTransformation();

    // 13. the weapon, unless the caller asked us not to
    if (!(flags & 4u))
    {
        IObject* weapon = getActiveWeapon(0);
        if (weapon)
        {
            // [CHOSEN, not recovered] bipod deploy: run its state machine before the deviation
            // update reads it.
            if (IWeaponBipodComp* const bipod = findBipodComp(weapon))
            {
                SoldierResponsePhysics* const response = soldierResponsePhysics(this);
                BipodSoldierState state;
                state.soldier = this;
                state.tick = WorldPref::getTickCount();
                state.pose = m_pose;
                state.onFoot = !parented && !m_isSwimming && !m_isSkyDiving;
                state.grounded = response && response->m_byteFA;
                state.sprinting = getIsSprinting();
                state.disturbed = wantsJump || wantsProne || forwardAxis != 0.0f
                                  || strafeAxis != 0.0f;
                state.poseSettled = m_pose == m_requestedPose;
                state.prone = m_pose == SoldierPose_Prone;
                state.position = getAbsolutePosition();
                state.view = static_cast<IObject*>(camera->queryInterface(IID_IObject))
                                 ->getAbsoluteTransformation();
                state.aimYaw = m_facingDegrees + m_lookLeftRightAngle;
                state.aimPitch = m_lookUpDownAngle;
                bipod->updateBipod(state, dt);
            }

            IWeaponObject* iw = static_cast<IWeaponObject*>(
                weapon->queryInterface(IID_IWeaponObject));
            if (iw)
            {
                // The complete filtered copy reaches the deviation component. The second
                // argument is the retail jump/prone disturbance gate, not another input axis.
                iw->updateDeviation(filtered, wantsJump || wantsProne);
            }
        }
    }
}


// Prepares this soldier to ride entering: stows equipment, resets aim and applies kit vehicle bonuses.
// Null does nothing. Existing vehicle use, self-entry and entering another soldier are invalid.
// BF2.exe 0x005AC9F0.
void Soldier::onEnter(IObject* entering)
{
    typedef object_detail::LayoutAccess L;

    if (!entering)
        return;

    // all three are abort(), not Debug - see the header block.
    if (getUsedVehicle())                                              // [S] +0x1D4
        abort();
    if (entering == static_cast<IObject*>(this))
        abort();
    if (L::objectTemplate(entering)->getClassID() == CID_SoldierTemplate)   // raw +0x14
        abort();

    setIsSkyDiving(false);

    // 1. m_usedVehicleWeak = entering->getWeakPtr()
    // The same hand-spelled block accounting Player::setDefaultVehicle uses: retain the incoming
    // block, release the old one, store, then release the returned temporary (its destructor).
    void* incoming = 0;
    {
        WeakPtr<IObject> handle = entering->getWeakPtr();              // IObject slot 7, +0x1C
        incoming = handle.m_ctrl;
        handle.m_ctrl = 0;                                             // the steal
        if (incoming)
            ++(*reinterpret_cast<int*>(incoming));
    }
    if (m_usedVehicleWeak)
    {
        int* const old = reinterpret_cast<int*>(m_usedVehicleWeak);
        if (--(*old) == 0)
            ::operator delete(m_usedVehicleWeak);
    }
    m_usedVehicleWeak = incoming;
    if (incoming)
    {
        int* const temp = reinterpret_cast<int*>(incoming);
        if (--(*temp) == 0)
            ::operator delete(incoming);
    }

    // 2. does the thing being entered have a camera?
    // the walk is UP the parent chain (+0x28), not down the children.
    IPlayerControlObject* seat = 0;
    for (IObject* node = entering; node; node = L::parent(node))
    {
        seat = static_cast<IPlayerControlObject*>(
                   node->queryInterface(IID_IPlayerControlObject));    // +0x0C
        if (seat)
            break;
    }

#if !DEDICATED
    // BF2.exe 0x5ACADE..0x5ACB58: a friendly soldier entering an ability-equipped
    // object registers its radar. PCO +0x98 / IPlayer +0xE4 are the team getters.
    IPlayer* const local = playerManager->getLocalHumanPlayer();
    if (!isDedicated() && L::abilityGLComponent(entering) && local)
    {
        const int team = getTeam();
        if (team == local->getTeam() && seat)
        {
            const std::map<int, IPlayerControlObject*> pcos(*seat->getPcos());
            hudManager->getMap()->addVehicleRadar(entering);
        }
    }
#endif

    if (seat && !seat->getCameras()->empty())                          // +0x38 then the node count
    {
        if (m_activeItemIndex != -1)                                   // +0x1B8
        {
            IObject* const item = getItem(m_activeItemIndex);          // [S] +0x25C
            IItemObject* active = 0;
            if (item)
                active = static_cast<IItemObject*>(
                             item->queryInterface(IID_IItemObject));   // +0x0C
            active->disableItem();                                     // unguarded, +0x2C
        }
        m_byte38D = true;                                              // +0x38D
        if (m_kit)
            m_kit->updateFlags(1, 0);                                  // IObject +0x60
    }
    else
    {
        m_byte38D = false;
    }

    if (m_collisionSkeleton)
        m_collisionSkeleton->removeAllPostAbsoluteBoneTransforms();

    // 3. blank the aim and the pose
    m_pose              = 0;                                            // +0x1FC
    m_lookLeftRightAngle = 0.0f;                                        // +0x20C
    m_lookUpDownAngle    = 0.0f;                                        // +0x204
    m_facingDegrees      = 0.0f;                                        // +0x1F0
    m_requestedPose      = 0;                                           // +0x200
    updateSoldierSpawnPoint(static_cast<SoldierPose>(0));
    // retail also zeroes twelve bytes of dead stack here (the WeakPtr temp's slot, reused as a
    // Vec3 that is never read). Nothing observable; not reproduced.
    m_yawDeltaThisTick   = 0.0f;                                        // +0x294
    m_pitchDeltaThisTick = 0.0f;                                        // +0x298
    m_dword29C           = 0;                                           // +0x29C
    updateCameraTransformation();

    // 4. the kit's vehicle mods
    if (m_kit)
    {
        IObject* root = getRootParent(entering);
        // the template is read raw and dereferenced before root's own null test below, as compiled.
        const std::string& rootName = L::objectTemplate(root)->getName();   // +0x2C

        IPlayerControlObject* rootPco = 0;
        for (IObject* node = root; node; node = L::parent(node))            // +0x28
        {
            rootPco = static_cast<IPlayerControlObject*>(
                          node->queryInterface(IID_IPlayerControlObject));
            if (rootPco)
                break;
        }

        std::vector<std::pair<std::string, VehicleMod> >* const mods =
            m_kit->getKitVehicleMods();
        for (unsigned int i = 0; i < mods->size(); ++i)
        {
            if ((*mods)[i].first.compare(rootName) == 0)
                rootPco->addVehicleMod((*mods)[i].second);                  // unguarded, +0xDC
        }
#if !DEDICATED
        // BF2.exe 0x5ACC99..0x5ADE14 (ledger N2): for the local player, the control box takes the
        // profile of what was entered. Both templates are taken as player-control templates unchecked
        // (+0x22C), as compiled. Retail then flags the Falcon's control box for a rebuild and zeroes
        // its force effects (archived device, Code/Archive/NovintFalcon).
        if (getOccupingPlayer() && getOccupingPlayer() == playerManager->getLocalHumanPlayer())
        {
            IPlayerControlObjectTemplate* const entered = static_cast<PlayerControlObjectTemplate*>(
                const_cast<IObjectTemplate*>(L::objectTemplate(entering)));
            IPlayerControlObjectTemplate* const rootTemplate = static_cast<PlayerControlObjectTemplate*>(
                const_cast<IObjectTemplate*>(L::objectTemplate(root)));
            applyHapticProfile(static_cast<IHapticSettings*>(g_hapticSettings),
                               hapticProfileForEntered(entered, rootTemplate));
        }
#endif
    }

    // 5.
    m_isSwimming = false;                                               // +0x2A0
    updateWeaponIsActiveState();
    if (!hasHandWeaponActive())
        findInverseKinamaticObject();                                   // [FRONTIER]
}


// Finds the first object with an IK template component in the sibling/child traversal, or null.
// Encountering a player-control object or parachute ends that level's search, including later siblings.
IObject* findIkObject(IObject* object)
{
    typedef object_detail::LayoutAccess L;

    for (; object; object = L::sibling(object))                        // raw +0x2C
    {
        // both OF these abandon THE search - see the header block.
        if (L::objectTemplate(object)->getClassID() == CID_PlayerControlObjectTemplate)
            return 0;
        if (L::objectTemplate(object)->getClassID() == CID_ParachuteTemplate)
            return 0;

        // +0x5C and it is NOT const - the raw template read has to lose its constness here.
        if (const_cast<IObjectTemplate*>(L::objectTemplate(object))
                ->queryComponent(IID_IIkTemplateComponent))
            return object;

        if (IObject* const found = findIkObject(const_cast<IObject*>(object->getChild())))  // +0xF0
            return found;
    }
    return 0;
}

IObjectTemplateComponent* Soldier::findInverseKinamaticObject()
{
    // the weak block is read twice, and its target is dereferenced unguarded both times.
    const WeakPtr<IObject>::Ctrl* const weak = static_cast<const WeakPtr<IObject>::Ctrl*>(m_usedVehicleWeak); // +0x1D4
    IObject* const used = weak ? weak->target : 0;

    m_ikObject = findIkObject(const_cast<IObject*>(used->getChild()));               // +0xF0

    if (!m_ikObject)
    {
        const WeakPtr<IObject>::Ctrl* const weakAgain = static_cast<const WeakPtr<IObject>::Ctrl*>(m_usedVehicleWeak);
        IObject* const usedAgain = weakAgain ? weakAgain->target : 0;
        // the sibling, not the parent - see the header block.
        m_ikObject = findIkObject(object_detail::LayoutAccess::sibling(usedAgain));  // raw +0x2C
    }

    if (!m_ikObject)
        return 0;

    m_ikTemplateComponent = const_cast<IObjectTemplate*>(
        object_detail::LayoutAccess::objectTemplate(m_ikObject))
            ->queryComponent(IID_IIkTemplateComponent);                              // +0x5C
    return m_ikTemplateComponent;
}
} // namespace world
} // namespace hfe
} // namespace dice
